"""Death-camera view-identity controls (offline model, NOT a UE run).

usage: python3 -I -B run_controls.py --base BASE.cpp --cand CAND.cpp --out NEW_EMPTY_DIR

BASE/CAND are exact ShieldbreakSelfTest.cpp copies (e.g. `git show <sha>:Source/Shieldbreak/Test/ShieldbreakSelfTest.cpp`).
For each: cut.py extracts the three death-camera steps (+ IsOwnDeathView) verbatim, g++ builds harness.cpp around them
with -Wall -Wextra -Wshadow, and the scenarios run at 30/60/144 fps. Then:
  1. base must reproduce the false greens (RED) and candidate must meet every expectation (GREEN);
  2. base and candidate must agree on step names, count, timeouts, end times and check counts on the scenarios where
     identity is not in question (valid and the geometry negatives);
  3. every guard mutant of the candidate is killed by at least one scenario, except those declared EQUIVALENT
     (each with the reason), which must change no result.
Exit 0 only if all three hold.
"""
import argparse
import hashlib
import os
import pathlib
import re
import subprocess
import sys

HERE = pathlib.Path(__file__).resolve().parent
FPS = (30, 60, 144)
NAMES = (
    "Death camera",
    "The death camera stays out of a soldier who walks into it",
    "The death camera stays out of a soldier standing over the body",
)

# scenario -> (candidate expectation, base expectation); one letter per step (outside, walker, stander) per pass.
EXPECT = {
    "valid": ("PPP", "PPP"),
    "foreign_same_class": ("FFF", "PPP"),
    "other_soldier_death_camera": ("FFF", "PPP"),
    "overview": ("FFF", "FPP"),
    "chase": ("FFF", "FPP"),
    "null_deathcam_controller_view": ("FFF", "FPP"),
    "null_null_adversarial": ("FFF", "FPP"),
    "null_deathcam_own_slot": ("FFF", "FPP"),
    "no_manager": ("FFF", "FFP"),
    "no_controller": ("FFF", "FFP"),
    "sub1_outside_check_frame": ("FPP", "PPP"),
    "sub1_walk_reference_frame": ("PFP", "PPP"),
    "sub1_walk_mid": ("PFP", "PPP"),
    "sub1_walk_mid_controller": ("PFP", "PPP"),
    "sub1_walk_verdict_frame": ("PFP", "PPP"),
    "sub1_stand_first_frame": ("PPF", "PPP"),
    "sub1_stand_mid": ("PPF", "PPP"),
    "sub1_stand_mid_no_manager": ("PPF", "PPP"),
    "sub1_stand_verdict_frame": ("PPF", "PPP"),
    "repeat_sub1_walk_then_clean": ("PFPPPP", "PPPPPP"),
    "repeat_sub1_stand_then_clean": ("PPFPPP", "PPPPPP"),
    "alive_subject": ("FFF", "FFF"),
    "real_inside_cvar_off": ("PFF", "PFF"),
    "bad_distance_100": ("FPF", "FPF"),
    "walker_misses_spot": ("PFP", "PFP"),
    "stander_not_over_body": ("PPF", "PPF"),
}
# Identity is not in question here: base and candidate must time and count identically.
SAME_TIMING = ("valid", "alive_subject", "real_inside_cvar_off", "bad_distance_100", "walker_misses_spot", "stander_not_over_body")

# (id, old, new, occurrence, verdict). occurrence: index among exact matches (the count is asserted).
MUTANTS = [
    ("H1_no_null_deathcam_guard", "return IsValid(DeathCamera) && PC && ", "return PC && ", (0, 1), "killed"),
    ("H2_any_camera_identity", "PC->PlayerCameraManager->GetViewTarget() == DeathCamera;",
     "PC->GetViewTarget() && PC->GetViewTarget()->IsA<ACameraActor>();", (0, 1), "killed"),
    ("H3_no_dead_in_helper", "IsValid(Subject) && !Subject->IsAlive() ? ", "IsValid(Subject) ? ", (0, 1),
     "EQUIVALENT: every caller also requires A && !A->IsAlive() (outside, walker reference and both verdicts)"),
    ("S1_outside_no_identity", "const bool bDeathView = ShieldbreakSelfTestPrivate::IsOwnDeathView(A, PC);",
     "const bool bDeathView = PC != nullptr;", (0, 1), "killed"),
    ("S2_walker_reference_no_identity", " || !B || !IsOwnDeathView(A, PC))", " || !B)", (0, 1), "killed"),
    ("S3_walker_no_miss_count", "++*ViewMisses;", "(void)0;", (0, 2), "killed"),
    ("S4_walker_verdict_no_miss_term", "*InsideFrames == 0 && *ViewMisses == 0 && A && !A->IsAlive()",
     "*InsideFrames == 0 && A && !A->IsAlive()", (0, 1), "killed"),
    ("S5_stander_no_miss_count", "++*ViewMisses;", "(void)0;", (1, 2), "killed"),
    ("S6_stander_verdict_no_miss_term", "*InsideFrames == 0 && *ViewMisses == 0 && Distance > 150.f",
     "*InsideFrames == 0 && Distance > 150.f", (0, 1), "killed"),
    ("S7_walker_begin_no_reset", "*InsideFrames = 0;\n\t\t\t\t*ViewMisses = 0;", "*InsideFrames = 0;", (0, 2), "killed"),
    ("S8_stander_begin_no_reset", "*InsideFrames = 0;\n\t\t\t\t*ViewMisses = 0;", "*InsideFrames = 0;", (1, 2), "killed"),
    ("S9_walker_sample_any_view", "if (W && bOwnView)", "if (W)", (0, 1),
     "EQUIVALENT: a frame with !bOwnView already counts a miss that fails the verdict"),
    ("S10_stander_sample_any_view", "if (Capsule && bOwnView)", "if (Capsule)", (0, 1),
     "EQUIVALENT: a frame with !bOwnView already counts a miss that fails the verdict"),
]

LINE = re.compile(r'^scenario=(\S+) fps=(\d+) pass=(\d+) step=(\d+) name="([^"]*)" timeout=(\S+) end=(\S+) checks=(\d+) result=(PASS|FAIL)')


def sh(cmd, log):
    proc = subprocess.run(cmd, capture_output=True, text=True, timeout=300)
    log.write(f"$ {' '.join(cmd)}\nexit={proc.returncode}\n{proc.stdout}{proc.stderr}")
    return proc


def build_and_run(label, src_text, out, log):
    d = out / label
    d.mkdir(parents=True)
    src = d / "ShieldbreakSelfTest.cpp"
    src.write_text(src_text, encoding="utf-8")
    cut = sh([sys.executable, "-I", "-B", str(HERE / "cut.py"), str(src), str(d)], log)
    if cut.returncode:
        raise SystemExit(f"{label}: cut failed")
    (d / "cut.txt").write_text(cut.stdout, encoding="utf-8")
    exe = d / "harness"
    cc = sh(["timeout", "240", "nice", "-n", "19", "g++", "-std=c++20", "-Wall", "-Wextra", "-Wshadow", "-O1",
             f"-I{d}", f"-I{HERE}", "-o", str(exe), str(HERE / "harness.cpp")], log)
    warnings = cc.stderr.count("warning:")
    if cc.returncode:
        raise SystemExit(f"{label}: compile failed\n{cc.stderr}")
    run = sh(["timeout", "120", "nice", "-n", "19", str(exe)], log)
    (d / "run.log").write_text(run.stdout, encoding="utf-8")
    if run.returncode:
        raise SystemExit(f"{label}: harness exit {run.returncode}")
    rows = {}
    for line in run.stdout.splitlines():
        m = LINE.match(line)
        if not m:
            raise SystemExit(f"{label}: unparsed line {line!r}")
        sc, fps, pas, step, name, timeout, end, checks, result = m.groups()
        rows.setdefault((sc, int(fps)), []).append((int(pas), int(step), name, timeout, end, int(checks), result, line))
    return rows, warnings


def letters(rows, sc, fps):
    return "".join("P" if r[6] == "PASS" else "F" for r in rows.get((sc, fps), []))


def judge(label, rows, which, report):
    bad = 0
    for sc, exp in EXPECT.items():
        want = exp[which]
        for fps in FPS:
            got = letters(rows, sc, fps)
            ok = got == want
            r = rows.get((sc, fps), [])
            shape = all(x[5] == 1 for x in r) and [x[2] for x in r] == list(NAMES) * (len(want) // 3)
            bad += 0 if ok and shape else 1
            report.append(f"{label:5} {sc:32} fps={fps:<3} want={want:6} got={got:6} {'ok' if ok and shape else 'MISMATCH'}")
    return bad


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--base", required=True)
    ap.add_argument("--cand", required=True)
    ap.add_argument("--out", required=True)
    a = ap.parse_args()
    out = pathlib.Path(a.out)
    out.mkdir(parents=True, exist_ok=False)
    log = open(out / "commands.log", "w", encoding="utf-8")
    base_text = pathlib.Path(a.base).read_text(encoding="utf-8")
    cand_text = pathlib.Path(a.cand).read_text(encoding="utf-8")
    report = [f"base sha256 {hashlib.sha256(base_text.encode()).hexdigest()}",
              f"cand sha256 {hashlib.sha256(cand_text.encode()).hexdigest()}"]
    base, wb = build_and_run("base", base_text, out, log)
    cand, wc = build_and_run("cand", cand_text, out, log)
    report.append(f"compile warnings: base {wb}, cand {wc}")
    red = judge("base", base, 1, report)
    green = judge("cand", cand, 0, report)
    false_greens = sum(1 for sc, (c, b) in EXPECT.items() for i in range(len(c)) if b[i] == "P" and c[i] == "F")
    report.append(f"base reproduces its expected results incl. {false_greens} false-green step verdicts per fps: "
                  f"{'yes' if red == 0 else f'NO ({red} mismatches)'}")
    report.append(f"candidate meets every expectation: {'yes' if green == 0 else f'NO ({green} mismatches)'}")
    timing_bad = 0
    for sc in SAME_TIMING:
        for fps in FPS:
            tb = [r[:6] for r in base.get((sc, fps), [])]
            tc = [r[:6] for r in cand.get((sc, fps), [])]
            same = tb == tc and len(tb) == 3
            timing_bad += 0 if same else 1
            report.append(f"timing {sc:24} fps={fps:<3} " + ("same names/timeouts/end times/check counts" if same else f"DIFF base={tb} cand={tc}"))
    mut_bad = 0
    for mid, old, new, (occ, count), verdict in MUTANTS:
        hits = [m.start() for m in re.finditer(re.escape(old), cand_text)]
        if len(hits) != count:
            report.append(f"mutant {mid}: expected {count} matches, found {len(hits)}")
            mut_bad += 1
            continue
        pos = hits[occ]
        text = cand_text[:pos] + new + cand_text[pos + len(old):]
        rows, _ = build_and_run(f"mut_{mid}", text, out, log)
        diffs = [f"{sc}@{fps}:{letters(rows, sc, fps)}!={EXPECT[sc][0]}" for sc in EXPECT for fps in FPS
                 if letters(rows, sc, fps) != EXPECT[sc][0]]
        killed = bool(diffs)
        ok = killed if verdict == "killed" else not killed
        mut_bad += 0 if ok else 1
        report.append(f"mutant {mid}: {'KILLED' if killed else 'survived'} ({len(diffs)} scenario/fps diffs; first: "
                      f"{', '.join(diffs[:3]) or '-'}) expected {verdict} -> {'ok' if ok else 'BAD'}")
    report.append(f"RESULT red={'ok' if red == 0 else 'BAD'} green={'ok' if green == 0 else 'BAD'} "
                  f"timing={'ok' if timing_bad == 0 else 'BAD'} mutants={'ok' if mut_bad == 0 else 'BAD'}")
    text = "\n".join(report) + "\n"
    (out / "report.txt").write_text(text, encoding="utf-8")
    print(text, end="")
    log.close()
    return 0 if red == green == timing_bad == mut_bad == 0 else 1


if __name__ == "__main__":
    sys.exit(main())
