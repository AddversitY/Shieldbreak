#!/usr/bin/env python3
"""Evidence runner for t_7b4f2909 (offline, WSL, stdlib + g++). Writes logs and a SHA256SUMS manifest.

Usage: python3 -I -B run_evidence.py OUTDIR --reports DIR --pins DIR --red DIR [--gate CMD] [--resume]
  OUTDIR   evidence folder (created; with --resume, stages that already have an .exit file are kept)
  --reports extracted t_0285e303 #48 (passed.txt, failed.txt, filtered.txt)
  --pins   folder with a078_SelfTest.bat, a078_SelfTestReport.py (git show a078c44:...) and
           04482d7_SelfTest.bat, 04482d7_SelfTestReport.py (git show 04482d7:...)
  --red    folder holding the pre-edit #57 RED run (red57.meta, red57.log, cmp57.log); copied as is
  --gate   shell-free command (split on spaces) that must exit 0 before each stage (slot gate)
Stages (each: command line, exit code, closed log):
  receipt   Tools/tests/selftest_receipt_controls.py --mutants (wrapper model + validator, both roots)
  harness   docs/playtests/selftest_receipt/run.py --mutants (verbatim Finish() harness, base a078c44)
  scope_new / scope_old  Tools/tests/selftest_scope_controls.py on the a078c44 bat with the new helper
            (legacy form) and with the a078c44 helper; their logs must match apart from temp paths
  derive    docs/playtests/selftest_scope/derive.py on the candidate source + #48 218/0 report
"""
import hashlib
import os
import re
import shutil
import subprocess
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.abspath(os.path.join(HERE, "..", "..", ".."))
PY = [sys.executable, "-I", "-B"]


def main():
    a = sys.argv[1:]
    out = a[0]
    resume = "--resume" in a
    rest = [x for x in a[1:] if x != "--resume"]
    opt = dict(zip(rest[0::2], rest[1::2]))
    assert len(rest) % 2 == 0 and set(opt) <= {"--reports", "--pins", "--red", "--gate"}, rest
    os.makedirs(out, exist_ok=resume)
    pins, reports = opt["--pins"], opt["--reports"]
    scratch = tempfile.mkdtemp(prefix="selftest receipt evidence ")
    stages = [
        ("receipt", PY + [os.path.join(REPO, "Tools/tests/selftest_receipt_controls.py"), "--reports", reports,
                          "--old-bat", os.path.join(pins, "a078_SelfTest.bat"),
                          "--old-validator", os.path.join(pins, "a078_SelfTestReport.py"), "--mutants"]),
        ("harness", PY + [os.path.join(HERE, "run.py"), os.path.join(scratch, "harness"), "--reports", reports,
                          "--base", "a078c44", "--cand", "worktree", "--mutants"]),
    ]
    for tag, helper in [("scope_new", os.path.join(REPO, "Tools/SelfTestReport.py")), ("scope_old", os.path.join(pins, "a078_SelfTestReport.py"))]:
        stages.append((tag, PY + [os.path.join(REPO, "Tools/tests/selftest_scope_controls.py"),
                                  "--bat", os.path.join(pins, "a078_SelfTest.bat"), "--validator", helper,
                                  "--reports", reports, "--old-validator", os.path.join(pins, "04482d7_SelfTestReport.py"),
                                  "--base-bat", os.path.join(pins, "04482d7_SelfTest.bat"), "--mutants"]))
    stages.append(("derive", PY + [os.path.join(REPO, "docs/playtests/selftest_scope/derive.py"),
                                   os.path.join(REPO, "Source/Shieldbreak/Test/ShieldbreakSelfTest.cpp"),
                                   os.path.join(reports, "passed.txt"), "--validator", os.path.join(REPO, "Tools/SelfTestReport.py")]))
    env = dict(os.environ, TMPDIR=scratch)
    for name, cmd in stages:
        if resume and os.path.exists(os.path.join(out, name + ".exit")):
            print("kept", name)
            continue
        if "--gate" in opt and subprocess.run(opt["--gate"].split(" ")).returncode != 0:
            print("gate closed before", name)
            return 3
        shown = " ".join(c.replace(REPO, "<repo>").replace(reports, "<#48>").replace(pins, "<pins>").replace(scratch, "<scratch>") for c in cmd)
        with open(os.path.join(out, name + ".log"), "w", encoding="utf-8", newline="\n") as log:
            log.write("$ timeout 1200 nice -n 19 " + shown + "\n")
            log.flush()
            p = subprocess.run(["timeout", "-k", "5s", "1200s", "nice", "-n", "19"] + cmd, stdout=subprocess.PIPE,
                               stderr=subprocess.STDOUT, env=env, cwd=REPO)
            text = p.stdout.decode("utf-8", "replace").replace(REPO, "<repo>").replace(reports, "<#48>").replace(pins, "<pins>").replace(scratch, "<scratch>")
            log.write("\n".join(ln.rstrip() for ln in text.splitlines()) + "\n")
            log.write("exit %d\n" % p.returncode)
        with open(os.path.join(out, name + ".exit"), "w") as f:
            f.write("%d\n" % p.returncode)
        print(name, "exit", p.returncode)

    # scope_new vs scope_old: identical apart from temporary folder names
    def norm(path):
        with open(path, encoding="utf-8") as f:
            t = f.read()
        t = re.sub(r"selftest scope controls [a-z0-9_]{8}", "<tmp>", t)
        t = re.sub(r"^\$ .*\n", "", t, count=1)
        return t
    same = norm(os.path.join(out, "scope_new.log")) == norm(os.path.join(out, "scope_old.log"))
    with open(os.path.join(out, "scope_compare.log"), "w", encoding="utf-8", newline="\n") as f:
        f.write("selftest_scope_controls on the a078c44 bat: new helper (legacy form) log == a078c44 helper log, apart from temp folder names and the command line: %s\n" % same)

    if "--red" in opt:
        for n in ("red57.meta", "red57.log", "cmp57.log"):
            shutil.copy(os.path.join(opt["--red"], n), os.path.join(out, n))
    names = sorted(n for n in os.listdir(out) if n != "SHA256SUMS" and os.path.isfile(os.path.join(out, n)))
    with open(os.path.join(out, "SHA256SUMS"), "w", encoding="ascii", newline="\n") as f:
        for n in names:
            with open(os.path.join(out, n), "rb") as g:
                f.write("%s  %s\n" % (hashlib.sha256(g.read()).hexdigest(), n))
    codes = {n[:-5]: open(os.path.join(out, n)).read().strip() for n in names if n.endswith(".exit")}
    overall = all(v == "0" for v in codes.values()) and same
    print("exits", codes, "scope logs equal", same, "OVERALL", "PASS" if overall else "FAIL")
    return 0 if overall else 1


if __name__ == "__main__":
    sys.exit(main())
