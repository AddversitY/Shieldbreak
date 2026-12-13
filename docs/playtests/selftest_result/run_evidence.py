#!/usr/bin/env python3
"""Regenerate the offline evidence for the SelfTest.bat report gate (stdlib + git only).

Usage (from the repo root, WSL/Linux):
  python3 -I -B docs/playtests/selftest_result/run_evidence.py OUTDIR [--reports DIR] [--base SHA]

Runs Tools/tests/selftest_result_controls.py three times, each as a child with its own log:
  red_base.log         --expect-red against `git show <base>:Tools/SelfTest.bat` (the pre-fix wrapper)
  green.log            the working-tree wrapper + validator, with --mutants
  green_synthetic.log  the same without --reports (made-up reports only)
Then writes inputs.txt (SHA256 of every input) and SHA256SUMS after every log is closed.
Never runs cmd.exe, Build.bat, UnrealEditor or PowerShell. OUTDIR must not exist yet.
"""
import argparse
import hashlib
import os
import subprocess
import sys

REPO = os.path.abspath(os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..", ".."))
CONTROLS = os.path.join(REPO, "Tools", "tests", "selftest_result_controls.py")


def sha(path):
    h = hashlib.sha256()
    with open(path, "rb") as f:
        for chunk in iter(lambda: f.read(1 << 20), b""):
            h.update(chunk)
    return h.hexdigest()


def run(outdir, name, args):
    log = os.path.join(outdir, name + ".log")
    with open(log, "wb") as f:
        p = subprocess.run([sys.executable, "-I", "-B", CONTROLS] + args, stdout=f, stderr=subprocess.STDOUT,
                           cwd=REPO, timeout=600)
    with open(os.path.join(outdir, name + ".exit"), "w") as f:
        f.write("%d\n" % p.returncode)
    return p.returncode


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("outdir")
    ap.add_argument("--reports")
    ap.add_argument("--base", default="ef01505be635e2c5560b57ca3993f0028d1475a6")
    a = ap.parse_args()
    os.makedirs(a.outdir)
    base_bat = os.path.join(a.outdir, "base_SelfTest.bat")
    with open(base_bat, "wb") as f:
        f.write(subprocess.run(["git", "-C", REPO, "show", a.base + ":Tools/SelfTest.bat"], check=True,
                               capture_output=True).stdout)
    rep = ["--reports", a.reports] if a.reports else []
    codes = {
        "red_base": run(a.outdir, "red_base", ["--bat", base_bat, "--expect-red"] + rep),
        "green": run(a.outdir, "green", ["--mutants"] + rep),
        "green_synthetic": run(a.outdir, "green_synthetic", ["--mutants"]),
    }
    inputs = [("base_SelfTest.bat (git show %s)" % a.base, base_bat),
              ("Tools/SelfTest.bat", os.path.join(REPO, "Tools", "SelfTest.bat")),
              ("Tools/SelfTestReport.py", os.path.join(REPO, "Tools", "SelfTestReport.py")),
              ("Tools/tests/selftest_result_controls.py", CONTROLS)]
    if a.reports:
        for n in ("passed.txt", "failed.txt", "filtered.txt"):
            inputs.append(("reports/" + n, os.path.join(a.reports, n)))
    with open(os.path.join(a.outdir, "inputs.txt"), "w") as f:
        f.write("python %s\n" % sys.version.split()[0])
        for label, p in inputs:
            f.write("%s  %s\n" % (sha(p), label))
        for k, v in codes.items():
            f.write("exit %s %d\n" % (k, v))
    os.remove(base_bat)  # a copy of a tracked blob; its hash stays in inputs.txt
    names = sorted(n for n in os.listdir(a.outdir) if n != "SHA256SUMS")
    with open(os.path.join(a.outdir, "SHA256SUMS"), "w") as f:
        for n in names:
            f.write("%s  %s\n" % (sha(os.path.join(a.outdir, n)), n))
    print(codes)
    return 0 if all(v == 0 for v in codes.values()) else 1


if __name__ == "__main__":
    sys.exit(main())
