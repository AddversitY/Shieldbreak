#!/usr/bin/env python3
"""Offline controls for the "Recharge delay and refill" self-test step (stdlib + git + g++ only).

Usage (repo root, WSL/Linux):
  python3 -I -B docs/playtests/recharge-step/run.py OUTDIR [--base REV] [--candidate REV]

Cuts, fresh from each source revision, the real AShieldbreakSelfTest::Tick body, the whole recharge
Steps.Add statement (its Begin AND Update), BuildSteps' ShieldOf/HealthOf getters, Num() and the
default tuning values, and compiles them with harness.cpp (stubs, a scripted previous step,
deterministic shield/health stimuli). --candidate defaults to the working tree; give a commit to test
exactly that commit. Everything here is a model: NOT Unreal, NOT a game run, no shield-timing claim.

Requirement checked on every case (30/60/120 Hz, entry Phase 0 and the default route's inherited 1):
  * the three named checks appear exactly once each, in order, and no timeout row;
  * their PASS/FAIL flags equal the case's expectation (premature gain, a missed pre-delay window,
    missing setup, late refill and failed health each fail the right check);
  * the first check's detail logs the original time since the hit ("at <SinceHit>s"), with
    ", first sample after the delay" exactly when that sample was at or past the delay;
  * the next step starts with Phase 2, and the step kept A and Mark and cleared no dummies.
The base revision must fail this requirement in exactly the expected cases (RED), the candidate must
pass all of them, and every mutant of the candidate's recharge statement must fail at least one.
OUTDIR must not exist; binaries are built in a temporary folder outside it. Writes cases.log, family.log, summary.log, then SHA256SUMS after closing them.
"""
import argparse
import hashlib
import os
import re
import shutil
import subprocess
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.abspath(os.path.join(HERE, "..", "..", ".."))
CPP = "Source/Shieldbreak/Test/ShieldbreakSelfTest.cpp"
TUNING = "Source/Shieldbreak/Shield/ShieldTuningData.h"
NAMES = ["No recharge before the delay", "Shield refills after delay + duration",
         "Health regenerates once the shield is full"]
SUFFIX = ", first sample after the delay"
STIM = {"valid": 0, "premature": 1, "undamaged": 2, "late_refill": 3, "failed_health": 4, "late_start": 5}
DELAY = 4.5

# name, stimulus, setup (0 normal, 1 no dummy, 2 Mark never set), sched args, expected PASS flags
CASES = [
    ("valid", "valid", 0, [0], (1, 1, 1)),
    ("premature_gain", "premature", 0, [0], (0, 1, 1)),
    ("missing_setup_undamaged_dummy", "undamaged", 0, [0], (0, 1, 1)),
    ("missing_setup_no_dummy", "valid", 1, [0], (0, 0, 0)),
    ("missing_setup_mark_unset", "valid", 2, [0], (0, 0, 0)),
    ("late_refill", "late_refill", 0, [0], (1, 0, 1)),
    ("failed_health", "failed_health", 0, [0], (1, 1, 0)),
    # One frame gap beyond UE's 0.4 s frame clamp (time dilation, a disabled clamp): the first sample
    # lands after the delay while the shield still reads 0 (recharge starting 0.2 s late).
    ("hitch_missed_window_zero_shield", "late_start", 0, [1, "4.0", "0.55"], (0, 1, 1)),
    ("hitch_lands_just_after_delay", "valid", 0, [1, "4.09", "0.42"], (0, 1, 1)),
    # Clamped 0.4 s hitches across the window start still sample inside it.
    ("hitch_clamped_from_just_before_window", "valid", 0, [1, "4.0999", "0.4"], (1, 1, 1)),
    ("hitch_clamped_into_window_start", "valid", 0, [1, "3.70005", "0.4"], (1, 1, 1)),
]
RATES = (30, 60, 120)
ENTRIES = (0, 1)

MUTANTS = [
    ("reset_removed", "[this]() { Phase = 0; }", "nullptr"),
    ("window_guard_removed", "bBeforeDelay && ShieldOf(A) == 0.f", "ShieldOf(A) == 0.f"),
    ("window_widened", "SinceHit < T->RechargeDelay;", "SinceHit < T->RechargeDelay + 0.4f;"),
    ("missed_window_silently_skipped", "if (Phase == 0 && SinceHit >= T->RechargeDelay - 0.4f)",
     "if (Phase == 0 && SinceHit >= T->RechargeDelay - 0.4f && SinceHit < T->RechargeDelay)"),
    ("threshold_relaxed", "ShieldOf(A) == 0.f", "ShieldOf(A) <= 1.f"),
    ("begin_also_resets_mark", "[this]() { Phase = 0; }", "[this]() { Phase = 0; Mark = Now(); }"),
    ("begin_clears_dummies", "[this]() { Phase = 0; }", "[this]() { ClearDummies(); }"),
    ("time_not_logged", "*Num(SinceHit), bBeforeDelay", "*Num(T->RechargeDelay), bBeforeDelay"),
    ("missed_window_not_named", 'TEXT(", first sample after the delay")', 'TEXT("")'),
]


def git_show(rev, path):
    return subprocess.run(["git", "-C", REPO, "show", rev + ":" + path], check=True, capture_output=True,
                          timeout=30).stdout.decode("utf-8")


def read_rev(rev):
    if rev is None:
        with open(os.path.join(REPO, CPP), encoding="utf-8") as f:
            cpp = f.read()
        with open(os.path.join(REPO, TUNING), encoding="utf-8") as f:
            tuning = f.read()
        return cpp, tuning
    return git_show(rev, CPP), git_show(rev, TUNING)


def once(text, needle):
    assert text.count(needle) == 1, ("not exactly once", needle, text.count(needle))
    return text.index(needle)


def statement(cpp, name):
    """The whole Steps.Add({ TEXT("name") ... }, <timeout>f }); statement."""
    s = once(cpp, '\tSteps.Add({ TEXT("%s")' % name)
    m = re.compile(r"\n\t\t\}, [0-9.]+f \}\);\n").search(cpp, s)
    assert m, name
    return s, m.end()


def cut(cpp, tuning):
    t0 = once(cpp, "void AShieldbreakSelfTest::Tick(float DeltaSeconds)\n{\n")
    b0 = cpp.index("{\n", t0)
    tick = cpp[b0:cpp.index("\n}\n", b0) + 3]
    s, e = statement(cpp, "Recharge delay and refill")
    recharge = cpp[s:e]
    bs = once(cpp, "void AShieldbreakSelfTest::BuildSteps()\n{\n")
    getters = ""
    for g in ("\tauto ShieldOf = ", "\tauto HealthOf = "):
        k = cpp.index(g, bs)
        getters += cpp[k:cpp.index("\n", k) + 1]
    n0 = once(cpp, "\tFString Num(float Value)\n")
    num = cpp[n0:cpp.index("\n\t}\n", n0) + 4]
    vals = ""
    for v in ("MaxShield", "MaxHealth", "RechargeDelay", "RechargeDuration", "HealthRegenPerSecond"):
        m = re.findall(r"\bfloat " + v + r" = [0-9.]+f;", tuning)
        assert len(m) == 1, v
        vals += "\t" + m[0] + "\n"
    return {"tick.inc": tick, "recharge.inc": recharge, "getters.inc": getters, "num.inc": num, "tuning.inc": vals}


def route_facts(cpp):
    """The default route into the step, by anchors: the final first-person jolt sets Phase = 1, and
    "Main menu launch rules" and "Shield absorbs damage" neither touch Phase nor clear dummies."""
    facts = {}
    s, e = statement(cpp, "Being shot jolts the first-person gun, never the aim")
    facts["jolt_sets_phase_1"] = "Phase = 1;" in cpp[s:e]
    for n in ("Main menu launch rules", "Shield absorbs damage"):
        s, e = statement(cpp, n)
        facts[n + " touches Phase or ClearDummies"] = bool(re.search(r"\bPhase\b|ClearDummies\(", cpp[s:e]))
    s, e = statement(cpp, "Shield absorbs damage")
    facts["shield_setup_marks_hit"] = "Mark = Now();" in cpp[s:e]
    s, e = statement(cpp, "Recharge delay and refill")
    m = re.match(r'\tSteps\.Add\(\{ TEXT\("Recharge delay and refill"\), (.*),\n', cpp[s:e])
    facts["recharge_begin"] = m.group(1) if m else None
    return facts


def without_recharge(cpp):
    """Source with the recharge statement and the comment lines directly above it removed."""
    s, e = statement(cpp, "Recharge delay and refill")
    head = cpp[:s].split("\n")
    tail = head.pop()  # "" (statement starts a line)
    while head and head[-1].startswith("\t//"):
        head.pop()
    return "\n".join(head) + "\n" + tail + "<RECHARGE>" + cpp[e:]


def build(outdir, name, slices, log):
    d = os.path.join(outdir, name)
    os.makedirs(d)
    shutil.copyfile(os.path.join(HERE, "harness.cpp"), os.path.join(d, "harness.cpp"))
    for k, v in slices.items():
        with open(os.path.join(d, k), "w", encoding="utf-8") as f:
            f.write(v)
    cmd = ["g++", "-std=c++17", "-Wall", "-Wextra", "-Werror", "-O1", "harness.cpp", "-o", "harness"]
    p = subprocess.run(cmd, cwd=d, capture_output=True, timeout=120)
    log.write("BUILD %s: %s -> exit %d\n" % (name, " ".join(cmd), p.returncode))
    if p.returncode:
        log.write(p.stderr.decode(errors="replace"))
        return None
    return os.path.join(d, "harness")


def run_case(exe, hz, entry, stim, setup, sched):
    argv = [exe, str(hz), str(entry), str(STIM[stim]), str(setup)] + [str(x) for x in sched]
    p = subprocess.run(argv, capture_output=True, timeout=20)
    assert p.returncode == 0, (argv, p.returncode)
    rows, end = [], None
    for ln in p.stdout.decode().splitlines():
        if ln.startswith("ROW|"):
            _, name, ok, since, since2, detail = ln.split("|", 5)
            rows.append((name, int(ok), float(since), since2, detail))
        elif ln.startswith("END "):
            end = dict(kv.split("=") for kv in ln[4:].split())
    return p.stdout.decode(), rows, end


def judge(rows, end, expect):
    """Problems with one case against the requirement (empty list = meets it)."""
    bad = []
    names = [r[0] for r in rows]
    if names != NAMES:
        bad.append("rows %s" % names)
    else:
        flags = tuple(r[1] for r in rows)
        if flags != expect:
            bad.append("flags %s, expected %s" % (flags, expect))
        first = rows[0]
        m = re.fullmatch(r"shield (-?[0-9]+\.[0-9]{2}) at (-?[0-9]+\.[0-9]{2})s(%s)?" % re.escape(SUFFIX), first[4])
        if not m:
            bad.append("first detail %r" % first[4])
        else:
            if m.group(2) != first[3]:
                bad.append("first detail time %s is not the sample's time since the hit %s" % (m.group(2), first[3]))
            if bool(m.group(3)) != (first[2] >= DELAY):
                bad.append("missed-window wording %s for a sample at %.9g s" % (bool(m.group(3)), first[2]))
    if end is None or end["next"] != "1":
        bad.append("next step never started")
    else:
        if end["phase_at_next"] != "2":
            bad.append("phase at next step %s" % end["phase_at_next"])
        if end["a_kept"] != "1" or end["mark_kept"] != "1" or end["cleared"] != "0":
            bad.append("A kept %s, Mark kept %s, dummies cleared %s" % (end["a_kept"], end["mark_kept"], end["cleared"]))
    return bad


def matrix(exe, log, label):
    failing = []
    for hz in RATES:
        for entry in ENTRIES:
            for name, stim, setup, sched, expect in CASES:
                out, rows, end = run_case(exe, hz, entry, stim, setup, sched)
                bad = judge(rows, end, expect)
                if log is not None:
                    log.write(out)
                    log.write(("%s %s %s hz=%d entry=%d %s" % ("MEETS" if not bad else "MISSES", label, name, hz, entry,
                                                              "; ".join(bad))).rstrip() + "\n")
                if bad:
                    failing.append((name, hz, entry))
    return failing


def family(exe, log):
    """Clamped 0.4 s hitches from every pre-window sample time X in [3.7, 4.1) on a 0.5 ms grid, entry 1."""
    bad, n = [], 0
    for hz in RATES:
        for j in range(1, 801):
            x = "%.4f" % (4.1 - j * 0.0005)
            out, rows, end = run_case(exe, hz, 1, "valid", 0, [1, x, "0.4"])
            b = judge(rows, end, (1, 1, 1))
            n += 1
            first = rows[0][2] if rows and rows[0][0] == NAMES[0] else None
            log.write("hz=%d x=%s first_sample=%s %s\n" % (hz, x, "none" if first is None else "%.9g" % first,
                                                          "MEETS" if not b else "MISSES " + "; ".join(b)))
            if b:
                bad.append((hz, x))
    return n, bad


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("outdir")
    ap.add_argument("--base", default="a078c441457d109e906f3875cf4f519c79caef76")
    ap.add_argument("--candidate", default=None, help="commit to test (default: the working tree)")
    a = ap.parse_args()
    os.makedirs(a.outdir)
    ok = True
    cases_log = open(os.path.join(a.outdir, "cases.log"), "w")
    summary = open(os.path.join(a.outdir, "summary.log"), "w")

    def say(s):
        summary.write(s + "\n")
        print(s, flush=True)

    base_cpp, base_t = read_rev(a.base)
    cand_cpp, cand_t = read_rev(a.candidate)
    say("base %s; candidate %s" % (a.base, a.candidate or "working tree"))
    for label, cpp in (("base", base_cpp), ("candidate", cand_cpp)):
        say("sha256 %s %s = %s" % (label, CPP, hashlib.sha256(cpp.encode()).hexdigest()))
        say("route %s: %s" % (label, route_facts(cpp)))
    same_outside = without_recharge(base_cpp) == without_recharge(cand_cpp) and base_t == cand_t
    say("candidate identical to base outside the recharge statement (and its comment) and tuning header: %s" % same_outside)
    rf = route_facts(cand_cpp)
    route_ok = (rf["jolt_sets_phase_1"] and rf["shield_setup_marks_hit"] and rf["recharge_begin"] == "[this]() { Phase = 0; }"
                and not rf["Main menu launch rules touches Phase or ClearDummies"]
                and not rf["Shield absorbs damage touches Phase or ClearDummies"])
    ok &= same_outside and route_ok

    bdir = tempfile.mkdtemp(prefix="recharge-step build ")  # binaries stay outside OUTDIR
    base_exe = build(bdir, "base", cut(base_cpp, base_t), cases_log)
    cand_slices = cut(cand_cpp, cand_t)
    cand_exe = build(bdir, "candidate", cand_slices, cases_log)
    assert base_exe and cand_exe

    # Base: the pinned RED. Every inherited-Phase case misses the first check; at entry 0 a missed
    # window or a never-set Mark passes on a zero sample.
    base_fail = matrix(base_exe, cases_log, "base")
    want_base = sorted({(n, hz, 1) for n, *_ in CASES for hz in RATES}
                       | {(n, hz, 0) for n in ("missing_setup_mark_unset", "hitch_missed_window_zero_shield",
                                               "hitch_lands_just_after_delay") for hz in RATES})
    red_ok = sorted(base_fail) == want_base
    say("base misses the requirement in %d of %d cases; exactly the expected RED set: %s"
        % (len(base_fail), len(CASES) * len(RATES) * len(ENTRIES), red_ok))
    ok &= red_ok

    cand_fail = matrix(cand_exe, cases_log, "candidate")
    say("candidate misses the requirement in %d of %d cases: %s" % (len(cand_fail), len(CASES) * len(RATES) * len(ENTRIES), cand_fail))
    ok &= not cand_fail

    with open(os.path.join(a.outdir, "family.log"), "w") as fam:
        n, fbad = family(cand_exe, fam)
    say("candidate clamped-hitch family: %d runs, misses %d %s" % (n, len(fbad), fbad[:5]))
    ok &= not fbad

    for name, old, new in MUTANTS:
        sl = dict(cand_slices)
        assert sl["recharge.inc"].count(old) == 1, name
        sl["recharge.inc"] = sl["recharge.inc"].replace(old, new)
        exe = build(bdir, "mutant_" + name, sl, cases_log)
        if exe is None:
            say("MUTANT %-32s does not compile (counts as not killed)" % name)
            ok = False
            continue
        mf = matrix(exe, None, name)
        say("MUTANT %-32s %s by %d cases, e.g. %s" % (name, "KILLED" if mf else "LIVE", len(mf), mf[:3]))
        ok &= bool(mf)

    say("OVERALL %s" % ("PASS" if ok else "FAIL"))
    cases_log.close()
    summary.close()
    names = []
    for root, _, files in os.walk(a.outdir):
        names += [os.path.relpath(os.path.join(root, f), a.outdir) for f in files]
    with open(os.path.join(a.outdir, "SHA256SUMS"), "w") as f:
        for n in sorted(names):
            if n == "SHA256SUMS":
                continue
            with open(os.path.join(a.outdir, n), "rb") as g:
                f.write("%s  %s\n" % (hashlib.sha256(g.read()).hexdigest(), n))
    return 0 if ok else 1


if __name__ == "__main__":
    sys.exit(main())
