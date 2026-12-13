#!/usr/bin/env python3
"""Regenerate the offline evidence for t_b9b6de5d (stdlib + git + g++ only). Never runs cmd.exe,
Build.bat, UnrealEditor, PowerShell or anything on Windows.

Usage (repo root, clean tree, WSL/Linux):
  python3 -I -B docs/playtests/recharge-step/run_evidence.py OUTDIR --candidate SHA \
      --reports DIR --scope DIR --qa DIR [--red56 DIR]

--candidate  the commit under test; the tree must be clean and HEAD must equal it (the helper controls
             read the working files, the fixture harness reads git show SHA:...).
--reports    extracted t_0285e303 attachment #48 (passed.txt 218/0, failed.txt 208/1, filtered.txt 4/0)
--scope      "probe in spaces" folder of extracted t_a6820469 attachment #52
--qa         .qa-selftest folder of extracted t_d80d4e63 attachment #54
--red56      optional folder holding the #56 RED replay output (run.log, run.exit, run/slice.cpp),
             copied into OUTDIR/red56 as the original failure record
Each check is a child process with its own log and exit file in OUTDIR:
  fixture/            run.py: recharge step harness, base a078c44 RED, candidate, family, mutants
  derive              derive.py on the candidate source + real 218/0: block matches, 1 restored entry
  derive_base_source  derive.py on the a078c44 source (no restoring fix): expected exit 1
  derive_no_restored  derive.py with RESTORED emptied: expected exit 1 (validator block differs)
  scope               selftest_scope_controls.py, real + synthetic + pinned 04482d7 + prev a078c44, --mutants
  scope_synthetic     the same without real reports, --mutants
  result_pinned       selftest_result_controls.py with the PINNED 04482d7 helper, --mutants (expect 0;
                      compared byte for byte with docs/playtests/selftest_scope/evidence/result_pinned.log)
  result_red_base     selftest_result_controls.py --expect-red on the ef01505 wrapper (expect 0; compared
                      with docs/playtests/selftest_scope/evidence/result_red_base.log)
  result_new_helper   selftest_result_controls.py with the CURRENT helper: expected exit 1, failing exactly
                      the earlier synthetic minimal passes and the historical 218/0 positives
Then inputs.txt and SHA256SUMS, written after every log is closed. OUTDIR must not exist, unless
--resume is given: then stages whose .exit file exists are kept and the rest are (re)run.
--gate CMD  run CMD (split on spaces) before each stage; if it exits nonzero, stop with exit 3 and
            no summary (used to yield the machine to other scheduled work between stages).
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
SCOPE = os.path.join(REPO, "Tools", "tests", "selftest_scope_controls.py")
RESULT = os.path.join(REPO, "Tools", "tests", "selftest_result_controls.py")
DERIVE = os.path.join(REPO, "docs", "playtests", "selftest_scope", "derive.py")
VALIDATOR = os.path.join(REPO, "Tools", "SelfTestReport.py")
SOURCE = os.path.join(REPO, "Source", "Shieldbreak", "Test", "ShieldbreakSelfTest.cpp")
OLD_EVIDENCE = os.path.join(REPO, "docs", "playtests", "selftest_scope", "evidence")
FIXTURE = os.path.join(HERE, "run.py")
BASE = "a078c441457d109e906f3875cf4f519c79caef76"      # previous helper (t_14cfab7b), RED source
PINNED = "04482d7c191908af3df3535a5b141d31bdf8e2d8"    # helper/wrapper before the coverage table
RESULT_BASE = "ef01505be635e2c5560b57ca3993f0028d1475a6"
INTENDED_V = ["synth_pass_lf", "synth_pass_crlf", "synth_pass_utf16le_bom_nonascii", "synth_pass_utf16le_bom_ascii",
              "synth_three_rows_not_hardcoded", "real_218_0", "real_218_0_crlf", "real_218_0_utf16le_bom"]
INTENDED_B = sorted(["synth_pass", "crlf_pass", "real_218_0", "real_218_0_utf16le_bom"])


def sha(path):
    with open(path, "rb") as f:
        return hashlib.sha256(f.read()).hexdigest()


def git(*args):
    return subprocess.run(["git", "-C", REPO] + list(args), check=True, capture_output=True, timeout=60).stdout


def run(outdir, name, argv, limit):
    log = os.path.join(outdir, name + ".log")
    with open(log, "wb") as f:
        p = subprocess.run([sys.executable, "-I", "-B"] + argv, stdout=f, stderr=subprocess.STDOUT, cwd=REPO,
                           timeout=limit)
    with open(os.path.join(outdir, name + ".exit"), "w") as f:
        f.write("%d\n" % p.returncode)
    print(name, "exit", p.returncode, flush=True)
    return p.returncode


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("outdir")
    ap.add_argument("--candidate", required=True)
    ap.add_argument("--reports", required=True)
    ap.add_argument("--scope", required=True)
    ap.add_argument("--qa", required=True)
    ap.add_argument("--red56")
    ap.add_argument("--resume", action="store_true")
    ap.add_argument("--gate")
    a = ap.parse_args()
    head = git("rev-parse", "HEAD").decode().strip()
    cand = git("rev-parse", a.candidate + "^{commit}").decode().strip()
    status = git("status", "--porcelain", "--untracked-files=all").decode()
    if a.resume:  # this run's own earlier output is the only thing allowed to be there
        own = "?? " + os.path.relpath(os.path.abspath(a.outdir), REPO).replace(os.sep, "/") + "/"
        status = "".join(ln + "\n" for ln in status.splitlines() if not ln.startswith(own))
    if head != cand or status:
        print("refused: HEAD %s, candidate %s, status %r" % (head, cand, status[:200]))
        return 2
    os.makedirs(a.outdir, exist_ok=a.resume)
    pin = tempfile.mkdtemp(prefix="recharge-step pinned ")

    def show(rev, path, name):
        out = os.path.join(pin, name)
        with open(out, "wb") as f:
            f.write(git("show", rev + ":" + path))
        return out
    old_validator = show(PINNED, "Tools/SelfTestReport.py", "old_SelfTestReport.py")
    base_bat = show(PINNED, "Tools/SelfTest.bat", "base_SelfTest.bat")
    prev_validator = show(BASE, "Tools/SelfTestReport.py", "prev_SelfTestReport.py")
    result_base_bat = show(RESULT_BASE, "Tools/SelfTest.bat", "result_base_SelfTest.bat")
    base_source = show(BASE, "Source/Shieldbreak/Test/ShieldbreakSelfTest.cpp", "base_ShieldbreakSelfTest.cpp")
    with open(DERIVE, encoding="utf-8") as f:
        dsrc = f.read()
    m = re.search(r"\nRESTORED = \(\n.*?\n\)\n", dsrc, re.S)
    assert m is not None, "derive.py has no RESTORED block"
    no_restored = os.path.join(pin, "derive_no_restored.py")
    with open(no_restored, "w", encoding="utf-8") as f:
        f.write(dsrc[:m.start()] + "\nRESTORED = ()\n" + dsrc[m.end():])
    passed = os.path.join(a.reports, "passed.txt")
    real = ["--reports", a.reports, "--scope", a.scope, "--qa", a.qa]
    pinned = ["--old-validator", old_validator, "--base-bat", base_bat, "--prev-validator", prev_validator]

    if a.red56 and not os.path.isdir(os.path.join(a.outdir, "red56")):
        os.makedirs(os.path.join(a.outdir, "red56", "run"))
        for n in ("run.log", "run.exit", os.path.join("run", "slice.cpp")):
            shutil.copyfile(os.path.join(a.red56, n), os.path.join(a.outdir, "red56", n))

    fixture_dir = os.path.join(a.outdir, "fixture")
    stages = [
        ("fixture", [FIXTURE, fixture_dir, "--candidate", cand], 900),
        ("derive", [DERIVE, SOURCE, passed], 60),
        ("derive_base_source", [DERIVE, base_source, passed, "--validator=" + VALIDATOR], 60),
        ("derive_no_restored", [no_restored, SOURCE, passed, "--validator=" + VALIDATOR], 60),
        ("scope", [SCOPE, "--mutants"] + real + pinned, 1500),
        ("scope_synthetic", [SCOPE, "--mutants", "--old-validator", old_validator, "--base-bat", base_bat], 1500),
        ("result_pinned", [RESULT, "--validator", old_validator, "--reports", a.reports, "--mutants"], 900),
        ("result_red_base", [RESULT, "--bat", result_base_bat, "--expect-red", "--reports", a.reports], 600),
        ("result_new_helper", [RESULT, "--reports", a.reports], 600),
    ]
    codes = {}
    for name, argv, limit in stages:
        done = os.path.join(a.outdir, name + ".exit")
        if os.path.exists(done):
            with open(done) as f:
                codes[name] = int(f.read())
            print(name, "kept from an earlier pass, exit", codes[name], flush=True)
            continue
        if a.gate and subprocess.run(a.gate.split(), capture_output=True, timeout=60).returncode != 0:
            print("gate busy before stage", name, "- stopping; rerun with --resume", flush=True)
            return 3
        if name == "fixture" and os.path.isdir(fixture_dir):
            os.rename(fixture_dir, os.path.join(tempfile.mkdtemp(prefix="recharge-step stale fixture "), "fixture"))
        codes[name] = run(a.outdir, name, argv, limit)
    expect = {"derive_base_source": 1, "derive_no_restored": 1, "result_new_helper": 1}
    checks = {k: v == expect.get(k, 0) for k, v in codes.items()}

    def log(n):
        with open(os.path.join(a.outdir, n + ".log"), encoding="utf-8") as f:
            return f.read()
    checks["derive restored exactly one entry"] = re.findall(r"(?m)^restored: .*$", log("derive")) == [
        "restored: Recharge delay and refill / No recharge before the delay (position 1 of 3, absent from the report)"]
    checks["derive_base_source names the missing fix"] = "DERIVE-FAIL restoring fix not in SOURCE exactly once: Recharge delay and refill / No recharge before the delay" in log("derive_base_source")
    checks["derive_no_restored: block differs"] = "DERIVE-FAIL validator REQUIRED block differs from the derived one" in log("derive_no_restored")
    for n in ("result_pinned", "result_red_base"):
        with open(os.path.join(OLD_EVIDENCE, n + ".log"), "rb") as f, open(os.path.join(a.outdir, n + ".log"), "rb") as g:
            checks[n + " byte-identical to selftest_scope/evidence"] = f.read() == g.read()
    rl = log("result_new_helper")
    m_v = re.search(r"^validator cases: \d+, failures: (.*)$", rl, re.M)
    m_b = re.search(r"^bat cases: \d+ x \d+ roots, failures: (.*)$", rl, re.M)
    vfail = re.findall(r"'([^']+)'", m_v.group(1)) if m_v else None
    bfail = sorted(set(re.findall(r"\('([^']+)', '", m_b.group(1)))) if m_b else None
    checks["result_new_helper fails exactly the intended cases"] = vfail == INTENDED_V and bfail == INTENDED_B

    inputs = [("pinned Tools/SelfTestReport.py (git show %s)" % PINNED, old_validator),
              ("pinned Tools/SelfTest.bat (git show %s)" % PINNED, base_bat),
              ("prev Tools/SelfTestReport.py (git show %s)" % BASE, prev_validator),
              ("pinned Tools/SelfTest.bat (git show %s)" % RESULT_BASE, result_base_bat),
              ("base ShieldbreakSelfTest.cpp (git show %s)" % BASE, base_source)]
    for rel in ("Tools/SelfTest.bat", "Tools/SelfTestReport.py", "Tools/tests/selftest_scope_controls.py",
                "Tools/tests/selftest_result_controls.py", "docs/playtests/selftest_scope/derive.py",
                "Source/Shieldbreak/Test/ShieldbreakSelfTest.cpp", "Source/Shieldbreak/Shield/ShieldTuningData.h",
                "docs/playtests/recharge-step/run.py", "docs/playtests/recharge-step/harness.cpp",
                "docs/playtests/recharge-step/run_evidence.py"):
        inputs.append((rel, os.path.join(REPO, rel)))
    for n in ("passed.txt", "failed.txt", "filtered.txt"):
        inputs.append(("#48 " + n, os.path.join(a.reports, n)))
    for n in sorted(os.listdir(a.scope)):
        inputs.append(("#52 " + n, os.path.join(a.scope, n)))
    for n in ("failure-row-removed.txt", "minimum-incomplete.txt"):
        inputs.append(("#54 " + n, os.path.join(a.qa, n)))
    ok = all(checks.values())
    with open(os.path.join(a.outdir, "inputs.txt"), "w") as f:
        f.write("python %s\ncandidate %s (HEAD, clean tree)\n" % (sys.version.split()[0], cand))
        f.write("g++ %s\n" % subprocess.run(["g++", "-dumpfullversion"], capture_output=True).stdout.decode().strip())
        for label, p in inputs:
            f.write("%s  %s\n" % (sha(p), label))
        for k, v in codes.items():
            f.write("exit %s %d (expected %d)\n" % (k, v, expect.get(k, 0)))
        f.write("result_new_helper failures: validator %s; bat %s\n" % (vfail, bfail))
        for k, v in checks.items():
            f.write("check %s: %s\n" % (k, "ok" if v else "FAILED"))
        f.write("OVERALL %s\n" % ("PASS" if ok else "FAIL"))
    names = []
    for root, _, files in os.walk(a.outdir):
        names += [os.path.relpath(os.path.join(root, n), a.outdir) for n in files]
    with open(os.path.join(a.outdir, "SHA256SUMS"), "w") as f:
        for n in sorted(names):
            if n != "SHA256SUMS":
                f.write("%s  %s\n" % (sha(os.path.join(a.outdir, n)), n))
    print(codes, checks, "OVERALL", "PASS" if ok else "FAIL")
    return 0 if ok else 1


if __name__ == "__main__":
    sys.exit(main())
