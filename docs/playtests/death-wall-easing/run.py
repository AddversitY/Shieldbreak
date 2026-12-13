"""Death-camera pillar crossing regression (card t_56ed66f8).

Usage: python3 -I -B run.py OUTDIR [BASE_REV]   (run from the repository root; OUTDIR must not exist)

Slices are never frozen: decl.inc and solve.inc are cut fresh by text markers from
  base: `git show BASE_REV:Source/Shieldbreak/Player/ShieldbreakCharacter.cpp` (default bb5da589d0b8...)
  cand: the working-tree Source/Shieldbreak/Player/ShieldbreakCharacter.cpp
  mut:  cand with the new cut removed (must go RED again).
Each is compiled with model.cpp (this directory) and the old walk/stand harness.cpp, against the existing
docs/playtests/2026-12-10_deathcam_soldiers/harness/stubs.h. Exit 0 only if every expectation holds.
"""
import hashlib, os, re, subprocess, sys

SRC = "Source/Shieldbreak/Player/ShieldbreakCharacter.cpp"
HERE = os.path.dirname(os.path.abspath(__file__))
OLD = "docs/playtests/2026-12-10_deathcam_soldiers/harness"
CUT = "\t\t\tLocation = Desired;\n\t\t}\n\t}\n\tfloat SoldierTop = 0.f;"
CXX = ["g++", "-std=c++20", "-Wall", "-Wextra", "-Wshadow", "-Werror", "-O0",
       "-fsanitize=undefined", "-fno-sanitize-recover=undefined"]


def slices(text):
    lines = text.splitlines(keepends=True)
    d0 = [i for i, l in enumerate(lines) if "constexpr float DeathCameraBack =" in l]
    d1 = [i for i, l in enumerate(lines) if "constexpr float DeathCameraSoldierLookahead =" in l]
    f0 = [i for i, l in enumerate(lines) if l.startswith("void AShieldbreakCharacter::UpdateDeathCamera(float DeltaSeconds)")]
    assert len(d0) == len(d1) == len(f0) == 1 and d0[0] < d1[0], "markers not unique"
    f1 = next(i for i in range(f0[0], len(lines)) if lines[i] == "}\n")
    return "".join(lines[d0[0]:d1[0] + 1]), "".join(lines[f0[0]:f1 + 1])


def sh(log, argv, **kw):
    r = subprocess.run(argv, capture_output=True, text=True, **kw)
    log.write("$ %s\nexit=%d\n" % (" ".join(argv), r.returncode))
    return r


def main():
    out = os.path.abspath(sys.argv[1]); base = sys.argv[2] if len(sys.argv) > 2 else "bb5da589d0b86c927382cd60f4a045278044bbcb"
    os.makedirs(out)
    log = open(os.path.join(out, "commands.log"), "w")
    base_text = sh(log, ["git", "show", "%s:%s" % (base, SRC)]).stdout
    cand_text = open(SRC).read()
    assert CUT in cand_text and cand_text.count(CUT) == 1, "candidate cut not found"
    variants = {"base": base_text, "cand": cand_text, "mut": cand_text.replace(CUT, "\t\t\t(void)0;\n\t\t}\n\t}\n\tfloat SoldierTop = 0.f;")}
    res = {}
    for name, text in variants.items():
        d = os.path.join(out, name); os.makedirs(d)
        decl, fn = slices(text)
        open(os.path.join(d, "decl.inc"), "w").write(decl)
        open(os.path.join(d, "solve.inc"), "w").write(fn)
        for prog, srcfile in (("model", os.path.join(HERE, "model.cpp")), ("harness", os.path.join(OLD, "harness.cpp"))):
            exe = os.path.join(d, prog)
            # Compile a copy placed next to the fresh slices: #include "decl.inc" searches the including file's own
            # directory first, so the frozen copies beside the old harness can never be picked up.
            copy = exe + ".cpp"
            open(copy, "w").write(open(srcfile).read())
            c = sh(log, ["nice", "-n", "19", "timeout", "60"] + CXX + ["-I", OLD, copy, "-o", exe])
            open(exe + ".build.txt", "w").write(c.stdout + c.stderr)
            assert c.returncode == 0, (name, prog, c.stderr)
            r = sh(log, ["nice", "-n", "19", "timeout", "30", exe])
            open(exe + ".txt", "w").write(r.stdout + r.stderr)
            assert r.returncode == 0, (name, prog, r.returncode)
            res[(name, prog)] = r.stdout
    # Every command has run: finish the log so SHA256SUMS below hashes its final bytes, not an unflushed buffer.
    log.close()
    def rows(name):
        o = {}
        for line in res[(name, "model")].splitlines():
            kv = dict(p.split("=", 1) for p in line.split())
            o[(kv["hz"], kv["on"], kv["wall"], kv["pawn"])] = kv
        return o
    B, C, M = rows("base"), rows("cand"), rows("mut")
    checks = []
    def check(ok, what): checks.append(("PASS" if ok else "FAIL") + " " + what)
    i = lambda r, k: int(r[k])
    for key in sorted(B):
        hz, on, wall, pawn = key; b, c, m = B[key], C[key], M[key]; tag = "hz=%s on=%s wall=%s pawn=%s" % key
        crossing = on == "1" and wall == "1" and pawn == "1"
        if crossing:
            check(i(b, "eye_in_box") > 0, tag + " base RED eye_in_box=%s sphere_overlap=%s" % (b["eye_in_box"], b["sphere_overlap"]))
            check(i(m, "eye_in_box") == i(b, "eye_in_box"), tag + " mutant (cut removed) RED again eye_in_box=%s" % m["eye_in_box"])
            check(c["path"] != b["path"], tag + " cand path differs from base (cut taken)")
        else:
            check(c["path"] == b["path"] and c["end"] == b["end"] and c["side"] == b["side"], tag + " cand path identical to base")
        for k in ("eye_in_box", "sphere_overlap", "eye_in_pawn"):
            check(i(c, k) == 0, tag + " cand %s=0 (base %s)" % (k, b[k]))
        check(i(c, "sight_blocked") <= i(b, "sight_blocked"), tag + " cand sight_blocked %s <= base %s" % (c["sight_blocked"], b["sight_blocked"]))
        check(c["settle_sweeps"] == b["settle_sweeps"], tag + " settle sweeps identical %s" % b["settle_sweeps"])
        extra = i(c, "run_sweeps") - i(b, "run_sweeps")
        want = 1 if (on == "1" and pawn == "1") else 0
        check(extra == want, tag + " extra sweeps %d (want %d; side changes base %s cand %s)" % (extra, want, b["side_changes"], c["side_changes"]))
    check(res[("cand", "harness")] == res[("base", "harness")], "old walk-through/stand-over harness output byte-identical base vs cand")
    check(res[("base", "harness")] == open(os.path.join(os.path.dirname(OLD), "harness_out.txt")).read(),
          "base old harness output equals archived harness_out.txt")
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
