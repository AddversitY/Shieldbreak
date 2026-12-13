"""Death camera: near-pillar sight during a wall-driven turn (card t_00ff2e28).

Usage: python3 -I -B docs/playtests/death-sight/run.py OUTDIR [BASE_REV]
       (run from the repository root; OUTDIR must not exist; BASE_REV defaults to 40af613d8f96...)

Stages (all offline, serial, nice -n 19, every command timed out):
 1. Frozen old suites. `git archive BASE_REV` of the two old suites, their shared stubs and the runtime source is
    unpacked under OUTDIR/frozen and the UNMODIFIED old runners run there, so they judge the old head exactly as before:
    death-static-turn/run.py must give 135/135 and death-wall-easing/run.py 260/260.
 2. Slices (decl.inc / solve.inc) are cut fresh by text markers for these variants:
      base        `git show BASE_REV:<source>`
      cand        the working-tree source
      mut_sight   cand with only the new pivot sweep removed (must reproduce base byte for byte, i.e. RED)
      mut_always  cand cutting on every side change (an unconditional snap; the clear turn must catch it)
      f015..f050  cand with the 0.25 fraction replaced (sensitivity only)
 3. Programs per variant: this model.cpp (exact + sampled sight, per-frame raw lines), the old death-static-turn and
    death-wall-easing models, the old walk/stand harness.cpp, and sensitivity.cpp. All compile a copy placed next to
    the fresh slices against the unchanged 2026-12-10 stubs.h.
 4. Checks. Every intentional difference from base is listed explicitly; everything else must be identical.
commands.log (each command with start/end UTC timestamps and exit) is closed before SHA256SUMS is written.
"""
import collections, datetime, hashlib, os, subprocess, sys

SRC = "Source/Shieldbreak/Player/ShieldbreakCharacter.cpp"
HERE = os.path.dirname(os.path.abspath(__file__))
STUBS = "docs/playtests/2026-12-10_deathcam_soldiers/harness"
OLD_STATIC = "docs/playtests/death-static-turn"
OLD_WALL = "docs/playtests/death-wall-easing"
DEFAULT_BASE = "40af613d8f960ec68790ff2d70ea15ef248a5f6f"
PATH_SWEEP = "\t\tif (GetWorld()->SweepSingleByChannel(PathHit, Current, Desired, FQuat::Identity, ECC_Camera, Sphere, PathParams)"
SIGHT_SWEEP = ("\n\t\t\t|| GetWorld()->SweepSingleByChannel(PathHit, Pivot, Current + (Desired - Current) * 0.25f, FQuat::Identity, "
               "ECC_Camera, Sphere, PathParams))")
FRACTION = "(Desired - Current) * 0.25f"
CXX = ["g++", "-std=c++20", "-Wall", "-Wextra", "-Wshadow", "-Werror", "-O0",
       "-fsanitize=undefined", "-fno-sanitize-recover=undefined"]
CXX_SENS = [a if a != "-O0" else "-O1" for a in CXX]
NEAR_SIGHT = {"30": 2, "60": 5, "120": 9}   # Lead / t_a280b3ae baseline near-line occlusion (deliberate in the old 135)
FRACTIONS = {"f015": "0.15f", "f020": "0.2f", "f030": "0.3f", "f035": "0.35f", "f050": "0.5f"}


def utc():
    return datetime.datetime.now(datetime.timezone.utc).strftime("%Y-%m-%dT%H:%M:%S.%fZ")


def sh(log, argv, **kw):
    t0 = utc()
    r = subprocess.run(argv, capture_output=True, text=True, **kw)
    log.write("[%s .. %s] %s$ %s\nexit=%d\n" % (t0, utc(), ("(cwd=%s) " % kw["cwd"]) if "cwd" in kw else "",
                                                " ".join(argv), r.returncode))
    log.flush()
    return r


def once(text, old, new):
    assert text.count(old) == 1, ("not exactly once", old)
    return text.replace(old, new)


def slices(text):
    lines = text.splitlines(keepends=True)
    d0 = [i for i, l in enumerate(lines) if "constexpr float DeathCameraBack =" in l]
    d1 = [i for i, l in enumerate(lines) if "constexpr float DeathCameraSoldierLookahead =" in l]
    f0 = [i for i, l in enumerate(lines) if l.startswith("void AShieldbreakCharacter::UpdateDeathCamera(float DeltaSeconds)")]
    assert len(d0) == len(d1) == len(f0) == 1 and d0[0] < d1[0], "markers not unique"
    f1 = next(i for i in range(f0[0], len(lines)) if lines[i] == "}\n")
    return "".join(lines[d0[0]:d1[0] + 1]), "".join(lines[f0[0]:f1 + 1])


def kv(line):
    return dict(p.split("=", 1) for p in line.split()[1:] if "=" in p) if line.startswith("S ") else \
        dict(p.split("=", 1) for p in line.split())


def main():
    out = os.path.abspath(sys.argv[1])
    base = sys.argv[2] if len(sys.argv) > 2 else DEFAULT_BASE
    os.makedirs(out)
    log = open(os.path.join(out, "commands.log"), "w")
    log.write("runner start %s, cwd %s, base %s\n" % (utc(), os.getcwd(), base))
    head = sh(log, ["git", "rev-parse", "HEAD"]).stdout.strip()
    common = os.path.abspath(sh(log, ["git", "rev-parse", "--git-common-dir"]).stdout.strip())
    full_base = sh(log, ["git", "rev-parse", base]).stdout.strip()
    status = sh(log, ["git", "status", "--porcelain"]).stdout

    # 1. Frozen old suites at BASE_REV.
    frozen = os.path.join(out, "frozen")
    os.makedirs(frozen)
    tar = os.path.join(out, "frozen.tar")
    a = sh(log, ["git", "archive", "--format=tar", "-o", tar, full_base, SRC, OLD_STATIC, OLD_WALL,
                 os.path.dirname(STUBS)])
    assert a.returncode == 0, a.stderr
    assert sh(log, ["tar", "-xf", tar, "-C", frozen]).returncode == 0
    os.remove(tar)
    env = dict(os.environ, GIT_DIR=common)
    frozen_res = {}
    for name, suite in (("static", OLD_STATIC), ("wall", OLD_WALL)):
        r = sh(log, ["nice", "-n", "19", "timeout", "-k", "2", "300", sys.executable, "-I", "-B",
                     os.path.join(suite, "run.py"), os.path.join(out, "frozen-" + name)], cwd=frozen, env=env)
        open(os.path.join(out, "frozen-%s.stdout.txt" % name), "w").write(r.stdout + r.stderr)
        frozen_res[name] = (r.returncode, r.stdout.strip().splitlines()[-1] if r.stdout.strip() else "")

    # 2. Variants.
    base_text = sh(log, ["git", "show", "%s:%s" % (full_base, SRC)]).stdout
    cand = open(SRC).read()
    assert cand.count(PATH_SWEEP + SIGHT_SWEEP) == 1, "candidate sight sweep not found"
    variants = {
        "base": base_text,
        "cand": cand,
        "mut_sight": once(cand, PATH_SWEEP + SIGHT_SWEEP, PATH_SWEEP + ")"),
        "mut_always": once(cand, PATH_SWEEP + SIGHT_SWEEP, "\t\t(void)PathHit;\n\t\tif (true)"),
    }
    for k, f in FRACTIONS.items():
        variants[k] = once(cand, FRACTION, FRACTION.replace("0.25f", f))
    progs = {
        "sight": (os.path.join(HERE, "model.cpp"), ["base", "cand", "mut_sight", "mut_always"], CXX),
        "static": (os.path.join(OLD_STATIC, "model.cpp"), ["base", "cand", "mut_sight"], CXX),
        "wall": (os.path.join(OLD_WALL, "model.cpp"), ["base", "cand", "mut_sight"], CXX),
        "harness": (os.path.join(STUBS, "harness.cpp"), ["base", "cand", "mut_sight"], CXX),
        "sens": (os.path.join(HERE, "sensitivity.cpp"), ["base", "cand"] + list(FRACTIONS), CXX_SENS),
    }
    res = {}
    for name, text in variants.items():
        d = os.path.join(out, name)
        os.makedirs(d)
        decl, fn = slices(text)
        open(os.path.join(d, "decl.inc"), "w").write(decl)
        open(os.path.join(d, "solve.inc"), "w").write(fn)
        for prog, (srcfile, which, cxx) in progs.items():
            if name not in which:
                continue
            exe = os.path.join(d, prog)
            open(exe + ".cpp", "w").write(open(srcfile).read())
            c = sh(log, ["nice", "-n", "19", "timeout", "-k", "2", "120"] + cxx + ["-I", STUBS, exe + ".cpp", "-o", exe])
            open(exe + ".build.txt", "w").write(c.stdout + c.stderr)
            assert c.returncode == 0, (name, prog, c.stderr)
            r = sh(log, ["nice", "-n", "19", "timeout", "-k", "2", "120", exe])
            open(exe + ".txt", "w").write(r.stdout + r.stderr)
            assert r.returncode == 0, (name, prog, r.returncode)
            res[(name, prog)] = r.stdout
    log.write("runner end %s\n" % utc())
    log.close()

    checks = []
    def check(ok, what): checks.append(("PASS" if ok else "FAIL") + " " + what)
    i = lambda r, k: int(r[k])
    check(status == "", "working tree has no uncommitted changes (HEAD %s)" % head)
    for name, want in (("static", "checks=135 failed=0"), ("wall", "checks=260 failed=0")):
        rc, last = frozen_res[name]
        check(rc == 0 and last == want, "frozen old %s suite at %s: exit %d, '%s' (want %s)" % (name, full_base[:7], rc, last, want))

    # --- New model: exact and sampled sight, raw frames. ---
    def srows(v):
        o = {}
        for line in res[(v, "sight")].splitlines():
            if line.startswith("S "):
                r = kv(line); o[(r["mode"], r["case"], r["hz"], r["on"])] = (r, line)
        assert len(o) == 84, len(o)
        return o
    def frames(v, key):
        mode, case, hz, on = key
        p = "F %s,%s,%s,%s," % key
        return [l for l in res[(v, "sight")].splitlines() if l.startswith(p)]
    SB, SC, SA = srows("base"), srows("cand"), srows("mut_always")
    check(res[("mut_sight", "sight")] == res[("base", "sight")],
          "mut_sight (only the new sweep removed) reproduces base byte for byte: %d raw lines" % len(res[("base", "sight")].splitlines()))
    sweep_turns = 0
    for key in sorted(SB, key=lambda k: (k[0], int(k[2]), k[3], k[1])):
        (b, bl), (c, cl), (m, _) = SB[key], SC[key], SA[key]
        mode, case, hz, on = key
        tag = "mode=%s case=%s hz=%s on=%s" % key
        for v, r in (("base", b), ("cand", c), ("mut_always", m)):
            check(r["settle_side"] == "0" and r["settle_sweeps"] == b["settle_sweeps"] and r["view_miss"] == "0" and
                  (mode == "main" or (r["retake"] == "1" and r["foreign_moved"] == "0")),
                  tag + " %s: settles on side 0 with base settle sweeps %s, view owned on every scored frame%s" %
                  (v, b["settle_sweeps"], ", retakes from the controller, leaves a foreign view untouched" if mode == "own" else ""))
        check(b["witness_disagree"] == "0" and c["witness_disagree"] == "0",
              tag + " sampled and exact sight agree on every frame (base %s/%s, cand %s/%s)" %
              (b["sight_exact"], b["sight_sampled"], c["sight_exact"], c["sight_sampled"]))
        changed = on == "1" and case in ("near", "disp", "clear")
        if not changed:
            # CVar off, no turn (none/far) or a turn whose path sweep already hits (both/shifted): the new sweep never runs.
            check(cl == bl and frames("cand", key) == frames("base", key),
                  tag + " cand identical to base, every raw frame (sight exact %s, eye %s, turn sweeps %s)" %
                  (b["sight_exact"], b["eye_in_solid"], b["turn_sweeps"]))
        else:
            sweep_turns += 1
            check(c["side"] == b["side"] == "1" and c["side_changes"] == b["side_changes"] == "1" and c["change_tick"] == b["change_tick"],
                  tag + " same single 0->1 turn at tick %s" % b["change_tick"])
            check(i(c, "turn_sweeps") == i(b, "turn_sweeps") + 1 and c["steady_sweeps"] == b["steady_sweeps"] and
                  c["max_steady_frame_sweeps"] == b["max_steady_frame_sweeps"] and i(c, "max_frame_sweeps") <= i(b, "max_frame_sweeps") + 1,
                  tag + " exactly one extra query, on the turn frame (turn %s->%s, steady %s, max/frame %s->%s)" %
                  (b["turn_sweeps"], c["turn_sweeps"], b["steady_sweeps"], b["max_frame_sweeps"], c["max_frame_sweeps"]))
            if case == "clear":
                check(all(b[k] == "0" for k in ("eye_in_solid", "sphere_overlap", "sight_exact", "sight_sampled")),
                      tag + " clear control is genuinely clear on base: eye, radius-20, exact and sampled sight all 0")
                count_keys = ("turn_sweeps", "max_frame_sweeps")
                check({k: v for k, v in c.items() if k not in count_keys} == {k: v for k, v in b.items() if k not in count_keys} and
                      frames("cand", key) != [] and
                      [l.split(",")[:7] + l.split(",")[8:] for l in frames("cand", key)] == [l.split(",")[:7] + l.split(",")[8:] for l in frames("base", key)],
                      tag + " clear turn still eases: path and every raw frame equal base except the turn-frame count (max step %s cm)" % b["max_step"])
                check(m["path"] != c["path"] and float(m["max_step"]) > 200. and float(c["max_step"]) < 40.,
                      tag + " mut_always (unconditional cut) is caught: step %s cm vs eased %s cm" % (m["max_step"], c["max_step"]))
            else:
                if mode == "main":
                    check(i(b, "sight_exact") == NEAR_SIGHT[hz] and i(b, "sight_sampled") == NEAR_SIGHT[hz] and
                          b["eye_in_solid"] == b["sphere_overlap"] == "0",
                          tag + " base RED: near-line occlusion exact %s, sampled %s (Lead %d), eye 0, radius-20 0" %
                          (b["sight_exact"], b["sight_sampled"], NEAR_SIGHT[hz]))
                else:
                    check(i(b, "sight_exact") > 0, tag + " base RED with view takeovers: exact %s" % b["sight_exact"])
                check(c["sight_exact"] == c["sight_sampled"] == c["eye_in_solid"] == c["sphere_overlap"] == "0" and c["path"] != b["path"],
                      tag + " cand: sight exact 0, sampled 0, eye 0, radius-20 0 (path differs: cut taken)")
                check(float(c["turn_step"]) == float(c["max_step"]) and float(c["max_step"]) <= 230.,
                      tag + " largest displacement is the turn-frame cut %s cm (bound 230; eased base max %s)" % (c["max_step"], b["max_step"]))
        if on == "1":
            check(all(c[k] == "0" for k in ("eye_in_solid", "sphere_overlap", "sight_exact", "sight_sampled")),
                  tag + " cand default: blocked sight (exact and sampled), eye and radius-20 probe all 0")
        elif case in ("near", "disp") and mode == "main":
            check(i(c, "sight_exact") == NEAR_SIGHT[hz], tag + " CVar off unchanged: near-line occlusion %s stays" % c["sight_exact"])
    check(sweep_turns == 18, "intentional differences confined to on=1 near/disp/clear in both modes: %d rows (want 18)" % sweep_turns)

    # --- Old death-static-turn model (the 135 suite's program) against this candidate. ---
    def orows(v, prog, keys):
        o = {}
        for line in res[(v, prog)].splitlines():
            r = kv(line); o[tuple(r[k] for k in keys)] = (r, line)
        return o
    TB = orows("base", "static", ("hz", "on", "near", "far"))
    TC = orows("cand", "static", ("hz", "on", "near", "far"))
    check(len(TB) == 24 and res[("mut_sight", "static")] == res[("base", "static")],
          "old static model: 24 rows, mut_sight output equals base byte for byte")
    ALLOWED_STATIC = {"path", "end", "sight_blocked", "sight_near", "run_sweeps", "max_frame_sweeps", "sweep_hits"}
    for key in sorted(TB, key=lambda k: (int(k[0]), k[1:])):
        (b, bl), (c, cl) = TB[key], TC[key]
        tag = "old static model hz=%s on=%s near=%s far=%s" % key
        if key[1:] == ("1", "1", "0"):
            diff = {k for k in b if b[k] != c[k]}
            check(diff <= ALLOWED_STATIC and i(b, "sight_near") == NEAR_SIGHT[key[0]] and c["sight_blocked"] == c["sight_near"] == "0" and
                  i(c, "run_sweeps") == i(b, "run_sweeps") + 1 and i(c, "sweep_hits") == i(b, "sweep_hits") + 1 and
                  i(c, "max_frame_sweeps") <= i(b, "max_frame_sweeps") + 1 and c["eye_in_solid"] == c["sphere_overlap"] == "0",
                  tag + " INTENTIONAL: old '2/5/9 unchanged' expectation replaced; sampled near sight %s->0, one extra sweep "
                  "(hits the near pillar), cut taken; other fields equal (%s)" % (b["sight_near"], ",".join(sorted(diff))))
        else:
            check(cl == bl, tag + " identical to old head (sight %s, eye %s, run sweeps %s)" % (b["sight_blocked"], b["eye_in_solid"], b["run_sweeps"]))

    # --- Old death-wall-easing model (the 260 suite's program) and the walk/stand harness. ---
    WB = orows("base", "wall", ("hz", "on", "wall", "pawn"))
    WC = orows("cand", "wall", ("hz", "on", "wall", "pawn"))
    check(len(WB) == 36 and res[("mut_sight", "wall")] == res[("base", "wall")],
          "old wall model: 36 rows, mut_sight output equals base byte for byte")
    for key in sorted(WB, key=lambda k: (int(k[0]), k[1:])):
        (b, bl), (c, cl) = WB[key], WC[key]
        tag = "old wall model hz=%s on=%s wall=%s pawn=%s" % key
        for k in ("eye_in_box", "sphere_overlap", "eye_in_pawn"):
            check(c[k] == b[k], tag + " %s unchanged %s" % (k, b[k]))
        if key[1] == "1" and key[3] == "1" and key[2] in ("0", "2"):
            diff = {k for k in b if b[k] != c[k]}
            check(diff == {"run_sweeps"} and i(c, "run_sweeps") == i(b, "run_sweeps") + 1,
                  tag + " INTENTIONAL: soldier-driven turn with a clear path takes the one extra pivot sweep (%s->%s); "
                  "path, sight and every other field identical" % (b["run_sweeps"], c["run_sweeps"]))
        else:
            check(cl == bl, tag + " identical to old head (path %s, sight %s)" % (b["path"], b["sight_blocked"]))
    check(res[("cand", "harness")] == res[("base", "harness")] == res[("mut_sight", "harness")] ==
          open(os.path.join(os.path.dirname(STUBS), "harness_out.txt")).read(),
          "old walk-through/stand-over harness: base, cand and mut_sight byte-identical to archived harness_out.txt")

    # --- Sensitivity family (analytic sight only). ---
    def sens(v):
        o = {}
        for line in res[(v, "sens")].splitlines():
            f = line.split()
            o[tuple(f[:7])] = dict(changes=int(f[7]), sight=int(f[8]), eye=int(f[9]), sph=int(f[10]), step=float(f[11]),
                                   turn=int(f[12]), steady=int(f[13]))
        return o
    NB = sens("base")
    table = []
    for v in ["cand"] + list(FRACTIONS):
        NC = sens(v)
        assert NC.keys() == NB.keys()
        t = collections.Counter()
        for k, b in NB.items():
            c = NC[k]
            t["runs"] += 1
            t["turn_runs"] += b["changes"] > 0
            cut = c["step"] > b["step"] + 1.
            if b["sight"]:
                t["base_blocked_runs"] += 1; t["base_blocked_frames"] += b["sight"]
                t["fixed" if c["sight"] == 0 else "missed"] += 1; t["residual_frames"] += c["sight"]
            elif b["changes"]:
                t["unneeded_cut" if cut else "clear_eased"] += 1
            t["worse"] += c["sight"] > b["sight"] or c["eye"] > b["eye"] or c["sph"] > b["sph"]
            t["steady_diff"] += c["steady"] != b["steady"]
            t["changes_diff"] += c["changes"] != b["changes"]
            t["multi_turn_runs"] += c["changes"] > 1
            # At most one extra query per side change (each turn frame).
            t["extra_over_turns"] += not (0 <= c["turn"] - b["turn"] <= c["changes"])
            t["max_step"] = max(t["max_step"], c["step"])
            t["base_max_step"] = max(t["base_max_step"], b["step"])
            t["big_cand"] += c["step"] > 230.
            t["big_base"] += b["step"] > 230.
        table.append((v, t))
        frac = "0.25" if v == "cand" else FRACTIONS[v][:-1]
        line = ("fraction %s: runs %d (with turn %d, two or more turns %d), base blocked runs %d (%d frames); fixed %d, missed %d "
                "(residual %d frames); clear turns still eased %d, unneeded cuts %d; worse %d; side-change diffs %d; steady-count "
                "diffs %d; runs with more than one extra query per turn %d; largest step %.2f cm (base %.2f; bound 2*280+10); "
                "runs with a step over 230 cm %d (base %d)" %
                (frac, t["runs"], t["turn_runs"], t["multi_turn_runs"], t["base_blocked_runs"], t["base_blocked_frames"], t["fixed"],
                 t["missed"], t["residual_frames"], t["clear_eased"], t["unneeded_cut"], t["worse"], t["changes_diff"],
                 t["steady_diff"], t["extra_over_turns"], t["max_step"], t["base_max_step"], t["big_cand"], t["big_base"]))
        if v == "cand":
            check(t["missed"] == 0 and t["worse"] == 0 and t["steady_diff"] == 0 and t["changes_diff"] == 0 and
                  t["extra_over_turns"] == 0 and t["max_step"] <= 570., "sensitivity " + line)
        else:
            checks.append("INFO sensitivity " + line)

    report = "\n".join(checks) + "\n"
    fails = sum(1 for l in checks if l.startswith("FAIL"))
    report += "checks=%d failed=%d head=%s base=%s\n" % (sum(1 for l in checks if not l.startswith("INFO")), fails, head, full_base)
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
