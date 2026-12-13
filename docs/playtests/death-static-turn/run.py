"""Death-camera wall-driven turn past a second pillar, no living soldier (card t_a280b3ae).

Usage: python3 -I -B docs/playtests/death-static-turn/run.py OUTDIR [BASE_REV]
       (run from the repository root; OUTDIR must not exist; BASE_REV defaults to bce35f2970ec...)

decl.inc / solve.inc are cut fresh each run by text markers from
  base:     `git show BASE_REV:Source/Shieldbreak/Player/ShieldbreakCharacter.cpp`
  cand:     the working-tree source
  mut_cut:  cand with the path-sweep cut removed (the crossing must go RED again)
  mut_gate: cand with `bClearSoldiers && ` removed from the new gate (the off path must change)
and compiled with model.cpp (copied next to the slices) against the existing deathcam stubs.h.
Exit 0 only if every expectation holds. commands.log is closed before SHA256SUMS is written.
"""
import hashlib, os, subprocess, sys

SRC = "Source/Shieldbreak/Player/ShieldbreakCharacter.cpp"
HERE = os.path.dirname(os.path.abspath(__file__))
STUBS = "docs/playtests/2026-12-10_deathcam_soldiers/harness"
CUT = "\t\t\tLocation = Desired;\n\t\t}\n\t}\n\tfloat SoldierTop = 0.f;"
GATE = "if (!bSnap && bClearSoldiers && PreviousSide >= 0 && DeathCameraSide != PreviousSide)"
CXX = ["g++", "-std=c++20", "-Wall", "-Wextra", "-Wshadow", "-Werror", "-O0",
       "-fsanitize=undefined", "-fno-sanitize-recover=undefined"]
# Lead RED (#38) for the two-pillar crossing, identical with the CVar on or off.
LEAD = {"30": (3, 5), "60": (6, 10), "120": (12, 21)}
NEAR_SIGHT = {"30": 2, "60": 5, "120": 9}


def slices(text):
    lines = text.splitlines(keepends=True)
    d0 = [i for i, l in enumerate(lines) if "constexpr float DeathCameraBack =" in l]
    d1 = [i for i, l in enumerate(lines) if "constexpr float DeathCameraSoldierLookahead =" in l]
    f0 = [i for i, l in enumerate(lines) if l.startswith("void AShieldbreakCharacter::UpdateDeathCamera(float DeltaSeconds)")]
    assert len(d0) == len(d1) == len(f0) == 1 and d0[0] < d1[0], "markers not unique"
    f1 = next(i for i in range(f0[0], len(lines)) if lines[i] == "}\n")
    return "".join(lines[d0[0]:d1[0] + 1]), "".join(lines[f0[0]:f1 + 1])


def once(text, old, new):
    assert text.count(old) == 1, ("not exactly once", old)
    return text.replace(old, new)


def sh(log, argv):
    r = subprocess.run(argv, capture_output=True, text=True)
    log.write("$ %s\nexit=%d\n" % (" ".join(argv), r.returncode))
    log.flush()
    return r


def main():
    out = os.path.abspath(sys.argv[1])
    base = sys.argv[2] if len(sys.argv) > 2 else "bce35f2970ec0d993965b0cf7f5e5533f26306f0"
    os.makedirs(out)
    log = open(os.path.join(out, "commands.log"), "w")
    g = sh(log, ["git", "show", "%s:%s" % (base, SRC)])
    assert g.returncode == 0
    cand = open(SRC).read()
    variants = {
        "base": g.stdout,
        "cand": cand,
        "mut_cut": once(cand, CUT, "\t\t\t(void)0;\n\t\t}\n\t}\n\tfloat SoldierTop = 0.f;"),
        "mut_gate": once(cand, GATE, GATE.replace("bClearSoldiers && ", "")),
    }
    res = {}
    for name, text in variants.items():
        d = os.path.join(out, name); os.makedirs(d)
        decl, fn = slices(text)
        open(os.path.join(d, "decl.inc"), "w").write(decl)
        open(os.path.join(d, "solve.inc"), "w").write(fn)
        exe = os.path.join(d, "model")
        open(exe + ".cpp", "w").write(open(os.path.join(HERE, "model.cpp")).read())
        c = sh(log, ["nice", "-n", "19", "timeout", "60"] + CXX + ["-I", STUBS, exe + ".cpp", "-o", exe])
        open(exe + ".build.txt", "w").write(c.stdout + c.stderr)
        assert c.returncode == 0, (name, c.stderr)
        r = sh(log, ["nice", "-n", "19", "timeout", "30", exe])
        open(exe + ".txt", "w").write(r.stdout + r.stderr)
        assert r.returncode == 0, (name, r.returncode)
        res[name] = r.stdout
    log.close()

    def rows(name):
        o = {}
        for line in res[name].splitlines():
            kv = dict(p.split("=", 1) for p in line.split())
            o[(kv["hz"], kv["on"], kv["near"], kv["far"])] = kv
        assert len(o) == 24
        return o
    B, C, MC, MG = rows("base"), rows("cand"), rows("mut_cut"), rows("mut_gate")
    checks = []
    def check(ok, what): checks.append(("PASS" if ok else "FAIL") + " " + what)
    i = lambda r, k: int(r[k])
    same = lambda a, b: all(a[k] == b[k] for k in ("path", "end", "side", "side_changes", "change_tick"))
    for key in sorted(B, key=lambda k: (int(k[0]), k[1:])):
        hz, on, near, far = key; b, c = B[key], C[key]
        tag = "hz=%s on=%s near=%s far=%s" % key
        crossing = near == "1" and far == "1"
        check(b["settle_side"] == "0" and c["settle_side"] == "0", tag + " settles on side 0")
        check(c["settle_sweeps"] == b["settle_sweeps"], tag + " settle (snap+steady) sweeps identical %s" % b["settle_sweeps"])
        if crossing:
            check((i(b, "eye_in_solid"), i(b, "sphere_overlap")) == LEAD[hz] and i(b, "eye_in_far") == i(b, "eye_in_solid"),
                  tag + " base RED eye=%s sphere=%s sight=%s (Lead %d/%d)" % ((b["eye_in_solid"], b["sphere_overlap"], b["sight_blocked"]) + LEAD[hz]))
        if on == "0" or near == "0":
            # Off path, and every case without a side change, must be byte-for-byte the base path and sweep count.
            check(same(c, b) and c["run_sweeps"] == b["run_sweeps"] and c["max_frame_sweeps"] == b["max_frame_sweeps"],
                  tag + " cand path/side/sweeps identical to base (run_sweeps %s)" % b["run_sweeps"])
            check(c["sight_blocked"] == b["sight_blocked"] and c["sight_near"] == b["sight_near"],
                  tag + " sight unchanged %s (near %s far %s)" % (b["sight_blocked"], b["sight_near"], b["sight_far"]))
        else:
            check(c["side"] == b["side"] == "1" and c["change_tick"] == b["change_tick"] and i(c, "side_changes") == 1,
                  tag + " same 0->1 turn at tick %s" % b["change_tick"])
            check(i(c, "run_sweeps") == i(b, "run_sweeps") + 1 and i(c, "max_frame_sweeps") <= i(b, "max_frame_sweeps") + 1,
                  tag + " exactly one extra sweep (base %s cand %s, max/frame %s->%s)" % (b["run_sweeps"], c["run_sweeps"], b["max_frame_sweeps"], c["max_frame_sweeps"]))
            if crossing:
                check(i(c, "eye_in_solid") == 0 and i(c, "sphere_overlap") == 0,
                      tag + " cand eye=0 sphere=0 (base %s/%s)" % (b["eye_in_solid"], b["sphere_overlap"]))
                check(i(c, "sight_blocked") == 0, tag + " cand subject sight clear 0 (base %s)" % b["sight_blocked"])
                check(c["path"] != b["path"], tag + " cand path differs (cut taken)")
                m = MC[key]
                check(same(m, b) and m["eye_in_solid"] == b["eye_in_solid"],
                      tag + " mut_cut reverts to base path, eye=%s" % m["eye_in_solid"])
            else:
                check(same(c, b) and c["sight_blocked"] == b["sight_blocked"] and c["sight_near"] == b["sight_near"],
                      tag + " near-only: clear easing identical, existing near-line occlusion %s unchanged" % b["sight_near"])
                check(i(b, "sight_near") == NEAR_SIGHT[hz], tag + " near-only base near-line occlusion = Lead %d" % NEAR_SIGHT[hz])
                check(i(c, "sweep_hits") == i(b, "sweep_hits"), tag + " path sweep clear (hits %s)" % b["sweep_hits"])
        if on == "1" and not crossing:
            check(i(c, "eye_in_solid") == 0 and i(c, "sphere_overlap") == 0, tag + " cand eye/sphere 0")
    for hz in LEAD:
        k = (hz, "0", "1", "1")
        check(not same(MG[k], B[k]), "hz=%s mut_gate (CVar gate removed) changes the off crossing path: gate is load-bearing" % hz)
    report = "\n".join(checks) + "\n"
    fails = sum(1 for l in checks if l.startswith("FAIL"))
    report += "checks=%d failed=%d\n" % (len(checks), fails)
    open(os.path.join(out, "verdict.txt"), "w").write(report)
    with open(os.path.join(out, "SHA256SUMS"), "w") as f:
        for root, _, files in sorted(os.walk(out)):
            for fn in sorted(files):
                p = os.path.join(root, fn)
                if fn != "SHA256SUMS" and not os.access(p, os.X_OK):
                    f.write("%s  %s\n" % (hashlib.sha256(open(p, "rb").read()).hexdigest(), os.path.relpath(p, out)))
    print(report, end="")
    return 1 if fails else 0


if __name__ == "__main__":
    sys.exit(main())
