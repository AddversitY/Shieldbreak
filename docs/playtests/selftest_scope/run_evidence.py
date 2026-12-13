#!/usr/bin/env python3
"""Regenerate the offline evidence for full-suite coverage (stdlib + git only).

Usage (from the repo root, WSL/Linux):
  python3 -I -B docs/playtests/selftest_scope/run_evidence.py OUTDIR --reports DIR --scope DIR --qa DIR [--base SHA]

--reports  extracted t_0285e303 attachment #48 (passed.txt 218/0, failed.txt 208/1, filtered.txt 4/0)
--scope    "probe in spaces" folder of extracted t_a6820469 attachment #52
--qa       .qa-selftest folder of extracted t_d80d4e63 attachment #54
Pinned inputs (`git show <base>:Tools/SelfTestReport.py` and `:Tools/SelfTest.bat`, base default
04482d7) are written to a fresh temporary folder outside OUTDIR. Each run is a child with its own log:
  derive.log            derive.py: the REQUIRED block equals the derivation from the C++ source + 218/0
  scope.log             Tools/tests/selftest_scope_controls.py, real + synthetic + pinned, --mutants
  scope_synthetic.log   the same without real reports (made-up reports only), --mutants
  result_pinned.log     the earlier controls (selftest_result_controls.py, unchanged) with the
                        PINNED earlier helper and the NEW wrapper, --mutants: earlier behaviour kept
  result_red_base.log   the earlier controls, --expect-red on the base-of-base wrapper (ef01505)
  result_new_helper.log the earlier controls with the NEW helper: expected exit 1, and the only
                        failures are the earlier synthetic minimal passes (now refused on purpose)
Then inputs.txt (SHA256 of every input, exit codes) and SHA256SUMS, written after every log is
closed. Never runs cmd.exe, Build.bat, UnrealEditor or PowerShell. OUTDIR must not exist yet.
"""
import argparse
import hashlib
import os
import re
import subprocess
import sys
import tempfile

REPO = os.path.abspath(os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..", ".."))
SCOPE = os.path.join(REPO, "Tools", "tests", "selftest_scope_controls.py")
RESULT = os.path.join(REPO, "Tools", "tests", "selftest_result_controls.py")
DERIVE = os.path.join(REPO, "docs", "playtests", "selftest_scope", "derive.py")
SOURCE = os.path.join(REPO, "Source", "Shieldbreak", "Test", "ShieldbreakSelfTest.cpp")
# Earlier synthetic minimal passes; the new helper refuses them on purpose (pinned behaviour change).
INTENDED = ["synth_pass_lf", "synth_pass_crlf", "synth_pass_utf16le_bom_nonascii", "synth_pass_utf16le_bom_ascii",
            "synth_three_rows_not_hardcoded"]
INTENDED_BAT = ["synth_pass", "crlf_pass"]


def sha(path):
    h = hashlib.sha256()
    with open(path, "rb") as f:
        for chunk in iter(lambda: f.read(1 << 20), b""):
            h.update(chunk)
    return h.hexdigest()


def run(outdir, name, argv, limit):
    log = os.path.join(outdir, name + ".log")
    with open(log, "wb") as f:
        p = subprocess.run([sys.executable, "-I", "-B"] + argv, stdout=f, stderr=subprocess.STDOUT, cwd=REPO,
                           timeout=limit)
    with open(os.path.join(outdir, name + ".exit"), "w") as f:
        f.write("%d\n" % p.returncode)
    return p.returncode


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("outdir")
    ap.add_argument("--reports", required=True)
    ap.add_argument("--scope", required=True)
    ap.add_argument("--qa", required=True)
    ap.add_argument("--base", default="04482d7c191908af3df3535a5b141d31bdf8e2d8")
    ap.add_argument("--result-base", default="ef01505be635e2c5560b57ca3993f0028d1475a6")
    a = ap.parse_args()
    os.makedirs(a.outdir)
    pin = tempfile.mkdtemp(prefix="selftest scope pinned ")

    def show(rev, path, name):
        out = os.path.join(pin, name)
        with open(out, "wb") as f:
            f.write(subprocess.run(["git", "-C", REPO, "show", rev + ":" + path], check=True, capture_output=True).stdout)
        return out
    old_validator = show(a.base, "Tools/SelfTestReport.py", "old_SelfTestReport.py")
    base_bat = show(a.base, "Tools/SelfTest.bat", "base_SelfTest.bat")
    result_base_bat = show(a.result_base, "Tools/SelfTest.bat", "result_base_SelfTest.bat")
    real = ["--reports", a.reports, "--scope", a.scope, "--qa", a.qa]
    pinned = ["--old-validator", old_validator, "--base-bat", base_bat]
    codes = {
        "derive": run(a.outdir, "derive", [DERIVE, SOURCE, os.path.join(a.reports, "passed.txt")], 60),
        "scope": run(a.outdir, "scope", [SCOPE, "--mutants"] + real + pinned, 1500),
        "scope_synthetic": run(a.outdir, "scope_synthetic", [SCOPE, "--mutants"] + pinned, 1500),
        "result_pinned": run(a.outdir, "result_pinned", [RESULT, "--validator", old_validator, "--reports", a.reports, "--mutants"], 900),
        "result_red_base": run(a.outdir, "result_red_base", [RESULT, "--bat", result_base_bat, "--expect-red", "--reports", a.reports], 600),
        "result_new_helper": run(a.outdir, "result_new_helper", [RESULT, "--reports", a.reports], 600),
    }
    # result_new_helper must fail for exactly the intended cases (validator + bat, both roots).
    with open(os.path.join(a.outdir, "result_new_helper.log"), encoding="utf-8") as f:
        log = f.read()
    m_v = re.search(r"^validator cases: \d+, failures: (.*)$", log, re.M)
    m_b = re.search(r"^bat cases: \d+ x \d+ roots, failures: (.*)$", log, re.M)
    vfail = re.findall(r"'([^']+)'", m_v.group(1)) if m_v else None
    bfail = sorted(set(re.findall(r"\('([^']+)', '", m_b.group(1)))) if m_b else None
    intended_ok = (codes["result_new_helper"] == 1 and vfail == INTENDED and bfail == sorted(INTENDED_BAT))
    inputs = [("pinned Tools/SelfTestReport.py (git show %s)" % a.base, old_validator),
              ("pinned Tools/SelfTest.bat (git show %s)" % a.base, base_bat),
              ("pinned Tools/SelfTest.bat (git show %s)" % a.result_base, result_base_bat),
              ("Tools/SelfTest.bat", os.path.join(REPO, "Tools", "SelfTest.bat")),
              ("Tools/SelfTestReport.py", os.path.join(REPO, "Tools", "SelfTestReport.py")),
              ("Tools/tests/selftest_scope_controls.py", SCOPE),
              ("Tools/tests/selftest_result_controls.py", RESULT),
              ("docs/playtests/selftest_scope/derive.py", DERIVE),
              ("Source/Shieldbreak/Test/ShieldbreakSelfTest.cpp", SOURCE)]
    for n in ("passed.txt", "failed.txt", "filtered.txt"):
        inputs.append(("#48 " + n, os.path.join(a.reports, n)))
    for n in sorted(os.listdir(a.scope)):
        inputs.append(("#52 " + n, os.path.join(a.scope, n)))
    for n in ("failure-row-removed.txt", "minimum-incomplete.txt"):
        inputs.append(("#54 " + n, os.path.join(a.qa, n)))
    with open(os.path.join(a.outdir, "inputs.txt"), "w") as f:
        f.write("python %s\n" % sys.version.split()[0])
        for label, p in inputs:
            f.write("%s  %s\n" % (sha(p), label))
        for k, v in codes.items():
            f.write("exit %s %d\n" % (k, v))
        f.write("result_new_helper failures: validator %s; bat %s; exactly the intended synthetic minimal passes: %s\n"
                % (vfail, bfail, "yes" if intended_ok else "NO"))
    names = sorted(n for n in os.listdir(a.outdir) if n != "SHA256SUMS")
    with open(os.path.join(a.outdir, "SHA256SUMS"), "w") as f:
        for n in names:
            f.write("%s  %s\n" % (sha(os.path.join(a.outdir, n)), n))
    print(codes, "intended_ok", intended_ok)
    ok = intended_ok and all(v == 0 for k, v in codes.items() if k != "result_new_helper")
    return 0 if ok else 1


if __name__ == "__main__":
    sys.exit(main())
