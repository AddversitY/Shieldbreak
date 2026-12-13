#!/usr/bin/env python3
"""Verbatim Finish() harness for the run marker and report publication (t_7b4f2909). Offline model:
g++ on WSL against stubs (harness/harness.cpp), never UE, never a build of the game.

Usage: python3 -I -B run.py OUTDIR --reports DIR [--base REV] [--cand REV|worktree] [--mutants]
  OUTDIR   new directory (must not exist)
  --reports extracted t_0285e303 #48 (passed.txt 218/0, failed.txt 208/1, filtered.txt 4/0)
  --base   revision for the RED/calibration build (default a078c44)
  --cand   revision for the candidate, or "worktree" for the checked-out file (default worktree)

Cuts AShieldbreakSelfTest::Check and Finish (and SelfTestRunId when present) by text anchors from
`git show <rev>:Source/Shieldbreak/Test/ShieldbreakSelfTest.cpp` into each build folder next to a
copy of harness.cpp, checks that the rest of the candidate file equals the base apart from one
#include line, compiles base, candidate and one mutant per guard, and runs the scenarios below.
The candidate's reports are also judged by the real Tools/SelfTestReport.py (strict and legacy),
and stamp() from Tools/tests/selftest_receipt_controls.py (the wrapper model's editor stub) must
equal what the real Finish() wrote. Exit 0 = every expectation held.
"""
import hashlib
import importlib.util
import os
import shutil
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.abspath(os.path.join(HERE, "..", "..", ".."))
SRC = "Source/Shieldbreak/Test/ShieldbreakSelfTest.cpp"
ID = "0123456789abcdef0123456789abcdef"
OTHER = "fedcba9876543210fedcba9876543210"
REPORT = "SelfTest.txt"


def sha(b):
    return hashlib.sha256(b).hexdigest()


def git_show(rev, path):
    return subprocess.run(["git", "-C", REPO, "show", "%s:%s" % (rev, path)], check=True, capture_output=True).stdout.decode("utf-8")


def cut(src, start, end_after):
    s = src.index(start)
    assert src.count(start) == 1, start
    e = src.index("\n}\n", src.index(end_after, s)) + 3
    return s, e


def slices(src):
    """(cut text, rest-of-file with the cuts replaced by placeholders)."""
    cs, ce = cut(src, "void AShieldbreakSelfTest::Check(const FString& What", "UE_LOG(LogShieldbreak, Log, TEXT(\"SelfTest: %s\"), *Line);")
    start = "// Tools/SelfTest.bat passes a fresh -SBRunId=" if "static FString SelfTestRunId()" in src else "void AShieldbreakSelfTest::Finish()"
    fs, fe = cut(src, start, "UKismetSystemLibrary::QuitGame(this, nullptr, EQuitPreference::Quit, false);")
    assert ce < fs
    text = src[cs:ce] + "\n" + src[fs:fe]
    rest = src[:cs] + "<<CHECK>>" + src[ce:fs] + "<<FINISH>>" + src[fe:]
    return text, rest


MUTANTS = [
    ("marker_dropped", '\t\tLines.Add(TEXT("INFO  SelfTest run ID ") + RunId);\n', ""),
    ("marker_after_camera_check",
     '\tif (!RunId.IsEmpty())\n\t{\n\t\tLines.Add(TEXT("INFO  SelfTest run ID ") + RunId);\n\t}\n\tCheck(',
     '\tCheck('),
    ("hex_check_dropped", "if (!((C >= TEXT('0') && C <= TEXT('9')) || (C >= TEXT('a') && C <= TEXT('f'))))", "if (false)"),
    ("length_check_dropped", " || Id.Len() != 32)", ")"),
    ("save_result_ignored", "const bool bPublished = bSaved && IFileManager", "const bool bPublished = IFileManager"),
    ("save_in_place", "*Temp,\n\t\tFFileHelper::EEncodingOptions::AutoDetect", "*Path,\n\t\tFFileHelper::EEncodingOptions::AutoDetect"),
    ("move_skipped", "bSaved && IFileManager::Get().Move(*Path, *Temp);", "bSaved;"),
    ("move_result_ignored", "bSaved && IFileManager::Get().Move(*Path, *Temp);", "bSaved && (IFileManager::Get().Move(*Path, *Temp) || true);"),
    ("temp_may_replace_existing", "FILEWRITE_NoReplaceExisting);", "FILEWRITE_None);"),
]
# The marker_after_camera_check mutant also needs the marker re-added after the camera check:
MUTANT_EXTRA = {
    "marker_after_camera_check": ('\tLines.Add(FString::Printf(TEXT("RESULT %d passed, %d failed"), Passed, Failed));',
                                  '\tif (!RunId.IsEmpty())\n\t{\n\t\tLines.Add(TEXT("INFO  SelfTest run ID ") + RunId);\n\t}\n'
                                  '\tLines.Add(FString::Printf(TEXT("RESULT %d passed, %d failed"), Passed, Failed));'),
}


def once(text, old, new):
    assert text.count(old) == 1, (old, text.count(old))
    return text.replace(old, new)


def build(out, name, inc):
    d = os.path.join(out, "build", name)
    os.makedirs(d)
    shutil.copy(os.path.join(HERE, "harness", "harness.cpp"), os.path.join(d, "harness.cpp"))
    with open(os.path.join(d, "finish.inc"), "w", encoding="utf-8") as f:
        f.write(inc)
    exe = os.path.join(d, "harness")
    p = subprocess.run(["g++", "-std=c++17", "-O1", "-Wall", "-Wextra", "-Wshadow", "-o", exe, os.path.join(d, "harness.cpp")],
                       capture_output=True, text=True, timeout=300)
    with open(os.path.join(d, "compile.txt"), "w", encoding="utf-8") as f:
        f.write("exit %d\n%s%s" % (p.returncode, p.stdout, p.stderr))
    return exe, p.returncode, (p.stdout + p.stderr).strip()


def scenarios(P, F, Fi):
    def body(data):
        lines = data.decode("ascii").split("\n")
        assert lines[-1] == "" and lines[-2].startswith("RESULT ") and lines[-3].startswith("PASS  The camera")
        return "\n".join(lines[:-3]) + "\n"
    pb, fb, fib = body(P), body(F), body(Fi)
    good = "-game -SBSelfTest -SBRunId=" + ID
    # name, lines, passed, failed, mode, save, move, preexist, cmdline
    return [
        ("ordinary_no_run_id", pb, 217, 0, "Bot", "ok", "ok", "0", "-game -SBSelfTest"),
        ("ordinary_no_run_id_old_report_present", pb, 217, 0, "Bot", "ok", "ok", "1", "-game -SBSelfTest"),
        ("run_id", pb, 217, 0, "Bot", "ok", "ok", "0", good),
        ("run_id_old_report_present", pb, 217, 0, "Bot", "ok", "ok", "1", good),
        ("run_id_failed_run", fb, 207, 1, "Bot", "ok", "ok", "0", good),
        ("run_id_quoted", pb, 217, 0, "Bot", "ok", "ok", "0", '-game -SBSelfTest -SBRunId="' + ID + '"'),
        ("run_id_lowercase_switch", pb, 217, 0, "Bot", "ok", "ok", "0", "-game -SBSelfTest -sbrunid=" + ID),
        ("run_id_first_of_two", pb, 217, 0, "Bot", "ok", "ok", "0", good + " -SBRunId=" + OTHER),
        ("invalid_uppercase", pb, 217, 0, "Bot", "ok", "ok", "0", "-game -SBSelfTest -SBRunId=" + ID.upper()),
        ("invalid_31_digits", pb, 217, 0, "Bot", "ok", "ok", "0", "-game -SBSelfTest -SBRunId=" + ID[:31]),
        ("invalid_33_digits", pb, 217, 0, "Bot", "ok", "ok", "0", "-game -SBSelfTest -SBRunId=" + ID + "0"),
        ("invalid_non_hex", pb, 217, 0, "Bot", "ok", "ok", "0", "-game -SBSelfTest -SBRunId=" + ID[:31] + "g"),
        ("invalid_empty", pb, 217, 0, "Bot", "ok", "ok", "0", "-game -SBSelfTest -SBRunId="),
        ("only_inside_quoted_path", pb, 217, 0, "Bot", "ok", "ok", "0", '"C:/p -SBRunId=' + ID + '/x.uproject" -game -SBSelfTest'),
        ("filtered_no_run_id", fib, 3, 0, "Filtered", "ok", "ok", "0", "-game -SBSelfTest -SBTestFilter=spawns"),
        ("filtered_run_id", fib, 3, 0, "Filtered", "ok", "ok", "0", good + " -SBTestFilter=spawns"),
        ("mode_ctf_no_run_id", pb, 217, 0, "CTF", "ok", "ok", "0", "-game -SBSelfTest"),
        ("save_false_open", pb, 217, 0, "Bot", "fail_open", "ok", "0", good),
        ("save_false_partial", pb, 217, 0, "Bot", "fail_partial", "ok", "0", good),
        ("save_false_after_full_write", pb, 217, 0, "Bot", "fail_close", "ok", "0", good),
        ("save_false_old_report_present", pb, 217, 0, "Bot", "fail_partial", "ok", "1", good),
        ("move_fails_keeps_destination", pb, 217, 0, "Bot", "ok", "fail_keep", "0", good),
        ("move_fails_old_report_kept", pb, 217, 0, "Bot", "ok", "fail_keep", "1", good),
        ("move_fails_after_deleting_old_report", pb, 217, 0, "Bot", "ok", "fail_after_delete", "1", good),
        ("temp_name_taken_by_another_file", pb, 217, 0, "Bot", "ok", "ok", "2", good),
    ]


def main():
    args = sys.argv[1:]
    out = args[0]
    rest = [a for a in args[1:] if a != "--mutants"]
    opt = dict(zip(rest[0::2], rest[1::2]))
    assert len(rest) % 2 == 0 and set(opt) <= {"--base", "--cand", "--reports"}, rest
    base_rev, cand_rev, reports = opt.get("--base", "a078c44"), opt.get("--cand", "worktree"), opt["--reports"]
    os.makedirs(out)
    spec = importlib.util.spec_from_file_location("receipt_controls", os.path.join(REPO, "Tools", "tests", "selftest_receipt_controls.py"))
    assert spec is not None and spec.loader is not None
    C = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(C)
    validator = os.path.join(REPO, "Tools", "SelfTestReport.py")

    def rd(p):
        with open(p, "rb") as f:
            return f.read()
    P, F, Fi = (rd(os.path.join(reports, n)) for n in ("passed.txt", "failed.txt", "filtered.txt"))
    assert sha(P) == "7e3c14fcf363a486f2aa42535e7a3caab1008f6e1870f63b76aa6ae4c6d0096e"
    assert sha(F) == "6923fe04e682273996767f7914bb62f8dd0970e45e559d7f29bef47268b7d2ca"
    assert sha(Fi) == "6c6b1fa10ee284ac1b103ea1b79ad3c82fea3a80000d000aae8ef210ac7d23ea"
    base_src = git_show(base_rev, SRC)
    if cand_rev == "worktree":
        with open(os.path.join(REPO, SRC), encoding="utf-8", newline="") as f:
            cand_src = f.read()
    else:
        cand_src = git_show(cand_rev, SRC)
    fails = False
    btext, brest = slices(base_src)
    ctext, crest = slices(cand_src)
    rest_same = once(crest, '#include "Misc/Guid.h"\n', "") == brest
    print("%-4s rest of %s outside Check/Finish(+SelfTestRunId) equals %s apart from one #include line: %s"
          % ("ok" if rest_same else "BAD", SRC, base_rev, rest_same))
    print("cut sha256 base %s cand %s" % (sha(btext.encode()), sha(ctext.encode())))
    fails |= not rest_same

    exes = {}
    for name, inc in [("base", btext), ("cand", ctext)]:
        exe, rc, msg = build(out, name, inc)
        print("%-4s compile %s exit %d %s" % ("ok" if rc == 0 and not msg else "BAD", name, rc, msg[:300]))
        fails |= rc != 0 or bool(msg)
        exes[name] = exe

    sc = scenarios(P, F, Fi)
    expected_path = {
        "Bot": "SelfTest.txt", "Filtered": "SelfTest-Filtered.txt", "CTF": "SelfTest-CTF.txt"}

    def run(exe, s, tag):
        name, lines, passed, failed, mode, save, move, pre, cmd = s
        d = os.path.join(out, "runs", tag, name)
        os.makedirs(d)
        lf = os.path.join(d, "lines.in")
        with open(lf, "w", encoding="ascii", newline="\n") as f:
            f.write(lines)
        outdir = os.path.join(d, "fs")
        os.makedirs(outdir)
        p = subprocess.run([exe, lf, str(passed), str(failed), mode, save, move, pre, outdir, cmd], capture_output=True, text=True, timeout=60)
        files = {n: rd(os.path.join(outdir, n)) for n in sorted(os.listdir(outdir))}
        return p.returncode, files, p.stdout.splitlines(), expected_path[mode]

    def expect(kind, s, files, log, path):
        name, _, _, _, mode, save, move, pre, cmd = s
        rep = files.get(path)
        temps = sorted(n for n in files if n.endswith(".tmp"))
        err = any(x.startswith("Error: SelfTest:") for x in log)
        okmsg = any(x.startswith("Log: SelfTest: ") and " Report: " in x for x in log)
        src = {"Bot": P, "Filtered": Fi, "CTF": P}[mode]
        if name == "run_id_failed_run":
            src = F
        if kind == "base":
            if save == "ok" and move == "ok":
                return rep == src and okmsg and not err, "report = unstamped real bytes (any ID ignored), success logged"
            if save == "fail_partial":
                return rep is not None and rep != src and len(rep) < len(src) and okmsg and not err, "RED: partial report left at the path, success logged"
            if save == "fail_open":
                return okmsg and not err, "RED: success logged though nothing was saved"
            if save == "fail_close":
                return rep == src and okmsg, "RED: complete bytes kept though the save returned false"
            return okmsg, "base never moves"
        valid = name in ("run_id", "run_id_old_report_present", "run_id_failed_run", "run_id_quoted",
                         "run_id_lowercase_switch", "run_id_first_of_two", "filtered_run_id") or (
            save != "ok" or move != "ok" or pre == "2")
        want = C.stamp(src, ID) if valid else src
        if save == "ok" and move == "ok" and pre != "2":
            extra = [n for n in files if n != path]
            return rep == want and okmsg and not err and not extra, "report = %s; nothing else on disk; success logged" % ("stamp(real, ID)" if valid else "real bytes, no marker")
        old = b"older report\n"
        if save != "ok" or pre == "2":
            want_rep = old if pre == "1" else None
            moves = [x for x in log if x.startswith("MOVE ")]
            ok = rep == want_rep and err and not okmsg and not moves
            if save == "fail_partial":
                ok = ok and len(temps) == 1 and files[temps[0]] != want
            if save == "fail_close":
                ok = ok and len(temps) == 1 and files[temps[0]] == want
            if pre == "2":
                ok = ok and len(temps) == 1 and files[temps[0]] == b"another writer's file\n"
            return ok, "no report from this run at the path (old one untouched), no move, error logged, temp left as is"
        if move == "fail_keep":
            want_rep = old if pre == "1" else None
            return rep == want_rep and err and not okmsg and len(temps) == 1 and files[temps[0]] == want, "path unchanged, complete temp left, error logged"
        if move == "fail_after_delete":
            return rep is None and err and not okmsg and len(temps) == 1, "old report gone, nothing published, error logged"
        return False, "no expectation"

    table = []
    for kind in ("base", "cand"):
        for s in sc:
            rc, files, log, path = run(exes[kind], s, kind)
            ok, what = expect(kind, s, files, log, path)
            ok = ok and rc == 0 and log[-1] == "QUIT" and "CLEAR_DUMMIES" in log
            rep = files.get(path)
            verdicts = ""
            if kind == "cand" and rep is not None and s[4] == "Bot":
                strict = C.run_validator(validator, rep, out, ("--run-id", ID))
                legacy = C.run_validator(validator, rep, out)
                verdicts = " strict=%d legacy=%d" % (strict[0], legacy[0])
                if s[0] in ("run_id", "run_id_old_report_present", "run_id_quoted", "run_id_lowercase_switch", "run_id_first_of_two"):
                    ok = ok and strict == (0, ["REPORT=PASS 218 passed, 0 failed, written by this run"]) and legacy[0] == 0
                elif s[0] == "ordinary_no_run_id" or s[0].startswith("invalid"):
                    ok = ok and strict[0] == 1 and legacy[0] == 0
                else:
                    ok = ok and strict[0] == 1
            print("%-4s %s %-40s files=%s path=%s%s :: %s" % ("ok" if ok else "BAD", kind, s[0], sorted(files),
                  sha(rep)[:12] if rep is not None else "absent", verdicts, what))
            table.append((kind, s[0], ok))
            fails |= not ok

    # model tie: the wrapper model's editor stub equals the real Finish() output
    tie = rd(os.path.join(out, "runs", "cand", "run_id", "fs", "SelfTest.txt")) == C.stamp(P, ID)
    tie_f = rd(os.path.join(out, "runs", "cand", "run_id_failed_run", "fs", "SelfTest.txt")) == C.stamp(F, ID)
    tie_0 = rd(os.path.join(out, "runs", "base", "ordinary_no_run_id", "fs", "SelfTest.txt")) == P
    print("%-4s model tie: real Finish() output == selftest_receipt_controls.stamp() for 218/0 and 208/1: %s %s; base Finish() reproduces #48 passed.txt byte for byte: %s"
          % ("ok" if tie and tie_f and tie_0 else "BAD", tie, tie_f, tie_0))
    fails |= not (tie and tie_f and tie_0)

    if "--mutants" in args:
        for mname, old, new in MUTANTS:
            inc = once(ctext, old, new)
            if mname in MUTANT_EXTRA:
                inc = once(inc, *MUTANT_EXTRA[mname])
            exe, rc, msg = build(out, "mutant_" + mname, inc)
            killed = []
            if rc != 0:
                killed.append("compile")
            else:
                for s in sc:
                    _, files, log, path = run(exe, s, "mutant_" + mname)
                    ok, _ = expect("cand", s, files, log, path)
                    rep = files.get(path)
                    if ok and rep is not None and s[4] == "Bot" and s[0] in ("run_id", "run_id_old_report_present"):
                        ok = C.run_validator(validator, rep, out, ("--run-id", ID))[0] == 0
                    if not ok:
                        killed.append(s[0])
            print("%-6s mutant %-28s caught by %d: %s" % ("KILLED" if killed else "LIVE", mname, len(killed), killed[:5]))
            fails |= not killed
    print("OVERALL", "FAIL" if fails else "PASS")
    return 1 if fails else 0


if __name__ == "__main__":
    sys.exit(main())
