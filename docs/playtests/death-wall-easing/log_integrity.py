"""Regression proof for card t_8aec937a: run.py must hash the finished commands.log.

Usage (from the repository root): python3 -I -B docs/playtests/death-wall-easing/log_integrity.py OUTDIR [OLD_REV]
OUTDIR must not exist. OLD_REV (default ab3a0b8) supplies the unfixed run.py + model.cpp for the RED control.

Each runner is executed as its own process. Only after it exits are its outputs judged, from the bytes on disk:
  - `sha256sum --strict -c SHA256SUMS` exits 0 (every listed file matches, no malformed line);
  - the manifest lists exactly the 26 expected names (executables are excluded by run.py);
  - commands.log is nonempty and holds 13 "$ argv" lines, each followed by "exit=N", in the expected order;
  - raw model outputs and verdict.txt equal the committed evidence from Engine #254.
On a disposable copy of each fixed run, a one-byte edit of commands.log, a one-byte edit of verdict.txt and a
truncation of commands.log must each make sha256sum exit nonzero. The original run directories are never touched.
The unfixed runner must FAIL the manifest check (RED); the fixed runner must pass it in a plain and a spaced path.
Exit 0 only if every expectation holds.
"""
import os, re, shutil, subprocess, sys

HERE = os.path.dirname(os.path.abspath(__file__))
REL = "docs/playtests/death-wall-easing"
EVID = os.path.join(HERE, "evidence")
VARIANTS = ("base", "cand", "mut")
PROGS = ("model", "harness")
EXPECTED = sorted(["commands.log", "verdict.txt"] + [
    "%s/%s" % (v, f) for v in VARIANTS for f in
    ("decl.inc", "solve.inc") + tuple("%s%s" % (p, s) for p in PROGS for s in (".cpp", ".build.txt", ".txt"))])
CMD_ORDER = ["git show"] + ["%s %s/%s" % (k, v, p) for v in VARIANTS for p in PROGS for k in ("build", "run")]

results = []
def check(ok, what):
    results.append(("PASS " if ok else "FAIL ") + what)
    return ok

def run(log, argv, **kw):
    r = subprocess.run(argv, capture_output=True, text=True, **kw)
    log.append("$ %s\nexit=%d\n" % (" ".join(argv), r.returncode))
    return r

def shacheck(log, d):
    return run(log, ["sha256sum", "--strict", "-c", "SHA256SUMS"], cwd=d).returncode

def classify(argv):
    if argv.startswith("git show "): return "git show"
    m = re.search(r"/(base|cand|mut)/(model|harness)(\.cpp -o .+)?$", argv)
    if not m: return "?"
    return ("build " if m.group(3) else "run ") + m.group(1) + "/" + m.group(2)

def judge(log, tag, d, expect_ok):
    code = shacheck(log, d)
    names = sorted(l.split("  ", 1)[1].rstrip("\n") for l in open(os.path.join(d, "SHA256SUMS"), encoding="utf-8"))
    text = open(os.path.join(d, "commands.log"), encoding="utf-8").read()
    pairs = re.findall(r"^\$ (.*)\nexit=(-?\d+)$", text, re.M)
    if not expect_ok:
        check(code != 0, "%s: sha256sum --strict -c exits nonzero (%d) on the unfixed runner" % (tag, code))
        return
    check(code == 0, "%s: sha256sum --strict -c exits 0 (got %d)" % (tag, code))
    check(names == EXPECTED, "%s: manifest lists exactly the %d expected names" % (tag, len(EXPECTED)))
    check(len(text) > 0 and text.count("\n$ ") + text.startswith("$ ") == 13 and len(pairs) == 13,
          "%s: commands.log nonempty (%d B), 13 commands with 13 exits" % (tag, len(text)))
    check([classify(a) for a, _ in pairs] == CMD_ORDER, "%s: commands in expected order" % tag)
    check(all(e == "0" for _, e in pairs), "%s: every recorded exit is 0 %s" % (tag, [e for _, e in pairs]))
    check(all(d in a for a, _ in pairs[1:]), "%s: build/run argv name this run's own output directory" % tag)
    for v in VARIANTS:
        same = open(os.path.join(d, v, "model.txt"), "rb").read() == open(os.path.join(EVID, "model-%s.txt" % v), "rb").read()
        check(same, "%s: raw %s/model.txt equals evidence/model-%s.txt (#254)" % (tag, v, v))
    vt = open(os.path.join(d, "verdict.txt"), "rb").read()
    check(vt == open(os.path.join(EVID, "verdict.txt"), "rb").read() and vt.endswith(b"checks=260 failed=0\n"),
          "%s: verdict.txt equals evidence/verdict.txt (#254), checks=260 failed=0" % tag)

def tamper(log, tag, d, scratch):
    for what, fn, op in (("one byte of commands.log", "commands.log", "flip"),
                         ("one byte of verdict.txt", "verdict.txt", "flip"),
                         ("truncation of commands.log", "commands.log", "trunc")):
        c = os.path.join(scratch, "%s-%s-%s" % (tag, fn.replace(".", "_"), op))
        shutil.copytree(d, c)
        p = os.path.join(c, fn)
        b = bytearray(open(p, "rb").read())
        if op == "flip": b[len(b) // 2] ^= 0x01
        else: b = b[:-1]
        open(p, "wb").write(bytes(b))
        code = shacheck(log, c)
        check(code != 0, "%s: disposable copy with %s rejected (sha256sum exit %d)" % (tag, what, code))
    code = shacheck(log, d)
    check(code == 0, "%s: original run still verifies after tamper tests (exit %d)" % (tag, code))

def main():
    out = os.path.abspath(sys.argv[1]); old = sys.argv[2] if len(sys.argv) > 2 else "ab3a0b8"
    os.makedirs(out)
    log = []
    # RED control: the unfixed runner from OLD_REV with its own model.cpp beside it (run.py reads model.cpp from HERE).
    oldsrc = os.path.join(out, "old-runner")
    os.makedirs(oldsrc)
    for f in ("run.py", "model.cpp"):
        r = run(log, ["git", "show", "%s:%s/%s" % (old, REL, f)])
        check(r.returncode == 0, "git show %s:%s" % (old, f))
        open(os.path.join(oldsrc, f), "w").write(r.stdout)
    runs = [("old", os.path.join(oldsrc, "run.py"), os.path.join(out, "old run"), False),
            ("fixed-plain", os.path.join(HERE, "run.py"), os.path.join(out, "fixed-plain"), True),
            ("fixed-spaced", os.path.join(HERE, "run.py"), os.path.join(out, "fixed spaced path"), True)]
    for tag, runner, d, ok in runs:
        r = run(log, [sys.executable, "-I", "-B", runner, d])
        open(os.path.join(out, tag + ".console.txt"), "w").write(r.stdout + r.stderr)
        check(r.returncode == 0, "%s: runner process exited 0 (%d)" % (tag, r.returncode))
        judge(log, tag, d, ok)
        if ok:
            tamper(log, tag, d, os.path.join(out, "disposable"))
    fails = sum(1 for l in results if l.startswith("FAIL"))
    report = "\n".join(results) + "\nchecks=%d failed=%d\n" % (len(results), fails)
    open(os.path.join(out, "proof-commands.log"), "w").write("".join(log))
    open(os.path.join(out, "proof-verdict.txt"), "w").write(report)
    print(report, end="")
    return 1 if fails else 0

if __name__ == "__main__":
    sys.exit(main())
