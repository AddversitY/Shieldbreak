"""Death camera late sight (#41) and low-pillar false cut (#42) on one side-change predicate (card t_3d9fb033).

Usage: python3 -I -B docs/playtests/death-sight-late/run.py OUTDIR
       (run from the repository root; OUTDIR must not exist)

Offline model only: compiles the verbatim UpdateDeathCamera slice of each variant against the unchanged 2026-12-10
stubs.h with g++ -fsanitize=undefined, serial, nice -n 19, every command timed out. Variants:
  base      git show 40af613:<source>                       (before the near-pillar sight sweep)
  head      git show 0354b5b:<source>                       (returned head; the `||` quarter sphere sweep)
  rev       head with the `||` line deleted                  (reversal; must equal base byte for byte)
  tree      the working-tree source                          (equals head unless a fix has been made)
  K-variants: head with ONLY the `||` sweep replaced by one candidate predicate (same place, same gate):
    line25    zero-radius line Pivot -> chord 0.25          (the 0354 probe with its 20 cm margin removed)
    r20_50    radius-20 sweep Pivot -> chord 0.5            (fraction swap)
    r20_fan3  radius-20 sweeps Pivot -> chord 0.25/0.5/0.75
    line_fan3 zero-radius lines Pivot -> chord 0.25/0.5/0.75
    line_fan7 zero-radius lines Pivot -> chord k/8, k=1..7
    cross50   radius-20 sweep across the sight triangle at half depth (Pivot+(C-P)/2 -> Pivot+(D-P)/2)
    oracle    REFERENCE ONLY, not an Unreal query: 1001 exact rays Pivot -> chord (the analytic turn-time fan)
Checks: RED controls (#41 late 4/8/16 on base/head/rev on and off; #42 sp123 cut 227.92/227.40/227.16 on head vs
37.99/18.95/9.47 ease on base/rev/off; sp400 base 0/1/2; sp90 no turn), the seven death-sight cases equal the frozen
0354b5b death-sight evidence byte for byte (base and head), then a gate matrix per K-variant. A variant failing a
gate is reported, not asserted: this runner judges candidates, it does not pick one.
commands.log (each command with start/end UTC and exit) is closed before SHA256SUMS is written.
"""
import collections, datetime, hashlib, json, os, subprocess, sys

SRC = "Source/Shieldbreak/Player/ShieldbreakCharacter.cpp"
HERE = os.path.dirname(os.path.abspath(__file__))
STUBS = "docs/playtests/2026-12-10_deathcam_soldiers/harness"
BASE = "40af613d8f960ec68790ff2d70ea15ef248a5f6f"
HEAD = "0354b5b62b2770e8b5481c7a7da7aaf3f17e1e87"
SHA = {"base": "0065c18f02db9445ace3a303df21782096d5e9bd6da958c6b99fad318b219f2d",
       "head": "4b4202aa84b8d73776518392d103c3125c3c5ba02b1ad788e3dd46e6efd649bd"}
PATH_SWEEP = "\t\tif (GetWorld()->SweepSingleByChannel(PathHit, Current, Desired, FQuat::Identity, ECC_Camera, Sphere, PathParams)"
SIGHT = ("\n\t\t\t|| GetWorld()->SweepSingleByChannel(PathHit, Pivot, Current + (Desired - Current) * 0.25f, FQuat::Identity, "
         "ECC_Camera, Sphere, PathParams))")
Q = "GetWorld()->SweepSingleByChannel(PathHit, %s, %s, FQuat::Identity, ECC_Camera, %s, PathParams)"
CHORD = "Current + (Desired - Current) * %s"


def fan(fracs, shape):
    return ("\n\t\t\t|| [&] { for (const float F : { %s }) { if (%s) { return true; } } return false; }())"
            % (", ".join(fracs), Q % ("Pivot", CHORD % "F", shape)))


K = {
    "line25": "\n\t\t\t|| " + Q % ("Pivot", CHORD % "0.25f", "FCollisionShape()") + ")",
    "r20_50": "\n\t\t\t|| " + Q % ("Pivot", CHORD % "0.5f", "Sphere") + ")",
    "r20_fan3": fan(["0.25f", "0.5f", "0.75f"], "Sphere"),
    "line_fan3": fan(["0.25f", "0.5f", "0.75f"], "FCollisionShape()"),
    "line_fan7": fan(["%d.f / 8.f" % k for k in range(1, 8)], "FCollisionShape()"),
    "cross50": "\n\t\t\t|| " + Q % ("Pivot + (Current - Pivot) * 0.5f", "Pivot + (Desired - Pivot) * 0.5f", "Sphere") + ")",
    "line_d40": ("\n\t\t\t|| [&] { const int32 N = int32(FVector::Dist(Current, Desired) / (2.f * Sphere.GetSphereRadius())) + 1; "
                 "for (int32 I = 1; I < N; ++I) { if (" + Q % ("Pivot", CHORD % "(float(I) / N)", "FCollisionShape()")
                 + ") { return true; } } return false; }())"),
    "oracle": "\n\t\t\t|| ShieldbreakOracleFan(Pivot, Current, Desired))",
}
CXX = ["g++", "-std=c++20", "-Wall", "-Wextra", "-Wshadow", "-Werror", "-O1", "-fsanitize=undefined",
       "-fno-sanitize-recover=undefined"]
OLD_CASES = ("none", "near", "far", "both", "disp", "shifted", "clear")
ON_CLEAR = ("none", "far", "clear", "mirrorAlone", "innerAlone", "offset", "emptyNeg")  # must ease exactly like base


def utc():
    return datetime.datetime.now(datetime.timezone.utc).strftime("%Y-%m-%dT%H:%M:%S.%fZ")


def sh(log, argv, **kw):
    t0 = utc()
    r = subprocess.run(argv, capture_output=True, **kw)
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


def parse(text):
    S, F = {}, collections.defaultdict(list)
    for line in text.splitlines():
        if line.startswith("S "):
            s = dict(p.split("=", 1) for p in line.split()[1:])
            S[s["mode"], s["case"], int(s["hz"]), int(s["on"])] = s
        elif line.startswith("F "):
            f = line[2:].split(",")
            F[f[0], f[1], int(f[2]), int(f[3])].append(line)
    return S, F


def main():
    out = os.path.abspath(sys.argv[1])
    os.makedirs(out)
    log = open(os.path.join(out, "commands.log"), "w")
    log.write("runner start %s, cwd %s\n" % (utc(), os.getcwd()))
    rev_head = sh(log, ["git", "rev-parse", "HEAD"]).stdout.decode().strip()
    status = sh(log, ["git", "status", "--porcelain"]).stdout.decode()
    src = {"base": sh(log, ["git", "show", "%s:%s" % (BASE, SRC)]).stdout.decode(),
           "head": sh(log, ["git", "show", "%s:%s" % (HEAD, SRC)]).stdout.decode()}
    for k in src:
        assert hashlib.sha256(src[k].encode()).hexdigest() == SHA[k], k
    tree = open(SRC, newline="").read()
    old = {a: sh(log, ["git", "show", "%s:docs/playtests/death-sight/evidence/run1/%s/sight.txt" % (HEAD, a)]).stdout.decode()
           for a in ("base", "cand")}
    head = src["head"]
    assert head.count(PATH_SWEEP + SIGHT) == 1
    variants = {"base": src["base"], "head": head, "rev": once(head, PATH_SWEEP + SIGHT, PATH_SWEEP + ")"), "tree": tree}
    for k, v in K.items():
        variants[k] = once(head, PATH_SWEEP + SIGHT, PATH_SWEEP + v)
    res, sens = {}, {}
    for name, text in variants.items():
        d = os.path.join(out, name)
        os.makedirs(d)
        decl, fn = slices(text)
        open(os.path.join(d, "decl.inc"), "w").write(decl)
        open(os.path.join(d, "solve.inc"), "w").write(fn)
        for prog in ("model", "sensitivity"):
            exe = os.path.join(d, prog)
            open(exe + ".cpp", "w").write(open(os.path.join(HERE, prog + ".cpp")).read())
            cxx = CXX if prog == "model" else [a if a != "-O1" else "-O2" for a in CXX]
            c = sh(log, ["nice", "-n", "19", "timeout", "-k", "2", "120"] + cxx + ["-I", STUBS, exe + ".cpp", "-o", exe])
            open(exe + ".build.txt", "wb").write(c.stdout + c.stderr)
            assert c.returncode == 0, (name, prog, c.stderr.decode())
            r = sh(log, ["nice", "-n", "19", "timeout", "-k", "2", "240", exe])
            open(exe + ".txt", "wb").write(r.stdout + r.stderr)
            assert r.returncode == 0 and not r.stderr, (name, prog, r.returncode, r.stderr.decode())
            (res if prog == "model" else sens)[name] = r.stdout.decode()
            os.remove(exe)
    log.write("runner end %s\n" % utc())
    log.close()

    checks, lines = [], []

    def check(cond, what):
        checks.append((bool(cond), what))
        lines.append(("PASS " if cond else "FAIL ") + what)

    P = {n: parse(t) for n, t in res.items()}
    # Frozen anchor: the seven death-sight cases are byte-identical to that suite's evidence for base and head.
    for arm, ev in (("base", "base"), ("head", "cand")):
        mine, group = [], []
        for l in res[arm].splitlines():
            if l.startswith("Q "):
                continue  # query lines are new and printed after their run's S line
            group.append(l)
            if l.startswith("S "):
                if l.split()[2][5:] in OLD_CASES:
                    mine += group
                group = []
        assert not group
        check(mine == old[ev].splitlines(), "anchor %s: death-sight seven cases byte-identical to 0354b5b evidence/run1/%s "
              "(%d lines)" % (arm, ev, len(mine)))
    check(res["rev"] == res["base"], "reversal: deleting the || line reproduces base byte for byte")
    check(sens["rev"] == sens["base"], "reversal: sensitivity identical to base")
    # RED #41.
    for arm in ("base", "head", "rev"):
        for on in (0, 1):
            got = [int(P[arm][0]["main", "late", hz, on]["sight_exact"]) for hz in (30, 60, 120)]
            check(got == [4, 8, 16], "RED #41 %s on=%d late exact sight %s == 4/8/16" % (arm, on, got))
    # RED #42.
    for arm, want in (("base", ["37.99", "18.95", "9.47"]), ("rev", ["37.99", "18.95", "9.47"]),
                      ("head", ["227.92", "227.40", "227.16"])):
        got = [P[arm][0]["main", "sp123", hz, 1]["turn_step"] for hz in (30, 60, 120)]
        check(got == want, "RED #42 %s sp123 on turn step %s == %s" % (arm, got, want))
    for arm in ("base", "head"):
        got = [P[arm][0]["main", "sp123", hz, 0]["turn_step"] for hz in (30, 60, 120)]
        check(got == ["37.99", "18.95", "9.47"], "#42 %s sp123 off eases %s" % (arm, got))
    got = [int(P["base"][0]["main", "sp400", hz, 1]["sight_exact"]) for hz in (30, 60, 120)]
    check(got == [0, 1, 2], "#42 base sp400 (tall) real sight loss %s == 0/1/2" % got)
    for arm in ("base", "head"):
        check(all(P[arm][0]["main", "sp90", hz, on]["side_changes"] == "0" for hz in (30, 60, 120) for on in (0, 1)),
              "#42 %s sp90 no turn" % arm)

    # Gate matrix per variant (reported; the runner does not assert a candidate).
    def sensrows(text):
        r = {}
        for l in text.splitlines():
            f = l.split()
            r[tuple(f[:9])] = (int(f[9]), int(f[10]), int(f[11]), int(f[12]), float(f[13]), int(f[14]), int(f[15]), int(f[16]))
        return r
    SB = sensrows(sens["base"])
    matrix = {}
    for name in ["head", "tree"] + list(K):
        S = P[name][0]
        g = collections.OrderedDict()
        g["late41_sight0"] = all(S["main", "late", hz, 1]["sight_exact"] == "0" for hz in (30, 60, 120))
        g["sp123_eases_like_base"] = all(res_eq(P, name, "main", "sp123", hz, 1) for hz in (30, 60, 120))
        g["sp400_sight0"] = all(S["main", "sp400", hz, 1]["sight_exact"] == "0" for hz in (30, 60, 120))
        g["sp90_like_base"] = all(res_eq(P, name, m, "sp90", hz, 1) for m in ("main", "own") for hz in (30, 60, 120))
        g["near_disp_offgrid_0"] = all(S[m, c, hz, 1][k] == "0" for m in ("main", "own") for c in ("near", "disp", "offgrid")
                                       for hz in (30, 60, 120) for k in ("sight_exact", "eye_in_solid", "sphere_overlap"))
        g["clear_cases_ease_like_base"] = all(res_eq(P, name, m, c, hz, 1) for m in ("main", "own") for c in ON_CLEAR
                                              for hz in (30, 60, 120))
        g["both_shifted_like_head"] = all(P[name][1][m, c, hz, 1] == P["head"][1][m, c, hz, 1]
                                          for m in ("main", "own") for c in ("both", "shifted") for hz in (30, 60, 120))
        g["off_rows_like_base"] = all(P[name][1][k] == P["base"][1][k] and P[name][0][k] == P["base"][0][k]
                                      for k in P["base"][0] if k[3] == 0)
        g["no_eye_r20_view_any_on"] = all(s["eye_in_solid"] == s["sphere_overlap"] == s["view_miss"] == s["foreign_moved"] == "0"
                                          for k, s in S.items() if k[3] == 1)
        g["own_retake"] = all(S["own", c, hz, 1]["retake"] == "1" for c in ("near", "late", "sp123") for hz in (30, 60, 120))
        g["steady_settle_like_base"] = all(S[k]["steady_sweeps"] == P["base"][0][k]["steady_sweeps"]
                                           and S[k]["settle_sweeps"] == P["base"][0][k]["settle_sweeps"]
                                           and S[k]["max_steady_frame_sweeps"] == P["base"][0][k]["max_steady_frame_sweeps"]
                                           for k in S)
        extra = max(int(S[k]["turn_sweeps"]) - int(P["base"][0][k]["turn_sweeps"]) for k in S)
        g["extra_turn_queries_max"] = extra
        SV = sensrows(sens[name])
        assert SV.keys() == SB.keys()
        fam = {}
        for fname in ("single", "low", "late"):
            keys = [k for k in SB if k[0] == fname]
            fixed = sum(1 for k in keys if SB[k][1] > 0 and SV[k][1] == 0)
            missed = sum(1 for k in keys if SV[k][1] > 0)
            worse = sum(1 for k in keys if SV[k][1] > SB[k][1] or SV[k][2] > SB[k][2] or SV[k][3] > SB[k][3])
            clear = [k for k in keys if SB[k][1] == 0]
            cut = sum(1 for k in clear if SV[k][4] > SB[k][4] + 1.)
            fam[fname] = dict(runs=len(keys), base_blocked=sum(1 for k in keys if SB[k][1] > 0), fixed=fixed,
                              missed=missed, worse=worse, clear=len(clear), clear_cut=cut,
                              step230=sum(1 for k in keys if SV[k][4] > 230), max_step=max(SV[k][4] for k in keys),
                              max_turn_frame=max(SV[k][7] for k in keys))
        g["sens"] = fam
        matrix[name] = g
        gates = [v for kk, v in g.items() if isinstance(v, bool)]
        lines.append("MATRIX %s %s all_bool_gates=%s extra_turn_queries_max=%d" % (
            name, " ".join("%s=%d" % (kk, v) for kk, v in g.items() if isinstance(v, bool)), all(gates), extra))
        for fname, f in fam.items():
            lines.append("  SENS %s %s %s" % (name, fname, " ".join("%s=%s" % kv for kv in f.items())))
        for hz in (30, 60, 120):
            lines.append("  ROW %s hz=%d late_sight=%s/%s sp123_turn_step=%s sp400_sight=%s sp400_turn_step=%s near_turn_step=%s "
                         "clear_turn_step=%s turn_sweeps(late,sp123,near)=%s,%s,%s" % (
                             name, hz, S["main", "late", hz, 1]["sight_exact"], S["main", "late", hz, 1]["sight_sampled"],
                             S["main", "sp123", hz, 1]["turn_step"], S["main", "sp400", hz, 1]["sight_exact"],
                             S["main", "sp400", hz, 1]["turn_step"], S["main", "near", hz, 1]["turn_step"],
                             S["main", "clear", hz, 1]["turn_step"], S["main", "late", hz, 1]["turn_sweeps"],
                             S["main", "sp123", hz, 1]["turn_sweeps"], S["main", "near", hz, 1]["turn_sweeps"]))
    passing = [n for n in K if n != "oracle" and all(v for v in matrix[n].values() if isinstance(v, bool))
               and all(f["missed"] == 0 and f["worse"] == 0 for f in matrix[n]["sens"].values())]
    lines.append("CANDIDATES_PASSING_ALL_GATES %s" % (passing or "none"))
    lines.append("tree_equals_head %s" % (tree == head))
    lines.append("git HEAD %s, porcelain %s" % (rev_head, json.dumps(status)))
    ok = all(c for c, _ in checks)
    lines.append("RED/ANCHOR CHECKS %d/%d %s" % (sum(c for c, _ in checks), len(checks), "OK" if ok else "FAILED"))
    open(os.path.join(out, "verdict.txt"), "w").write("\n".join(lines) + "\n")
    json.dump(matrix, open(os.path.join(out, "matrix.json"), "w"), indent=1, sort_keys=True)
    names = []
    for root, _, files in os.walk(out):
        for f in files:
            names.append(os.path.relpath(os.path.join(root, f), out))
    with open(os.path.join(out, "SHA256SUMS"), "w") as m:
        for n in sorted(names):
            m.write("%s  %s\n" % (hashlib.sha256(open(os.path.join(out, n), "rb").read()).hexdigest(), n))
    print("\n".join(lines))
    return 0 if ok else 1


def res_eq(P, name, mode, case, hz, on):
    # Same camera on every scored frame as base; only the per-frame query count (field 8) may differ.
    a, b = P[name][1][mode, case, hz, on], P["base"][1][mode, case, hz, on]
    strip = lambda ls: [",".join(l.split(",")[:7] + l.split(",")[8:]) for l in ls]
    return len(a) == len(b) and strip(a) == strip(b)


if __name__ == "__main__":
    sys.exit(main())
