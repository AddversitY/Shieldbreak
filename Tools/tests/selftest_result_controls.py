#!/usr/bin/env python3
"""Offline controls for Tools/SelfTest.bat and Tools/SelfTestReport.py (stdlib only).

Never runs cmd.exe, Build.bat, UnrealEditor or any deletion on disk. Two parts:

1. A control-flow model of the narrow cmd subset SelfTest.bat uses (setlocal/endlocal, set,
   if [not] exist, if "a"=="b", goto, mkdir, del, echo redirects, the build/editor/python lines,
   "endlocal & exit /b") over an in-memory file set. Lines are %-expanded whole before running,
   as cmd does. Unknown lines raise, so script drift fails loudly. Build and editor exit codes are
   stubbed; the editor stub may "write" report bytes. The python line runs the REAL validator as a
   child process (argv list, no shell) on a real temp copy of those bytes under a spaced path.
2. Validator controls: real reports (optional --reports DIR with passed.txt, failed.txt,
   filtered.txt) and synthetic ones, each with its expected verdict, plus one mutant per guard.

Usage: python3 -I -B selftest_result_controls.py [--bat FILE] [--validator FILE]
           [--reports DIR] [--expect-red] [--mutants]
--expect-red: the given --bat is the pre-fix wrapper; pass when it shows the false successes.
Exit 0 = every control matched its expectation.
"""
import argparse
import ntpath
import os
import re
import subprocess
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
TOOLS = os.path.dirname(HERE)


class Unsupported(Exception):
    pass


# ---------------------------------------------------------------- synthetic reports
CAMERA = "PASS  The camera never sits inside a character or draws the viewer's own body  -- checked every frame"


def synth(rows=None, header="Shieldbreak self-test, 2026.12.13-03.00.00", result=None, nl="\n", final_nl=True):
    """A small, made-up full-suite report in the game's format (not a game result)."""
    if rows is None:
        rows = ["-- Settle", "-- Front end and match capacity", "PASS  Session capacity is eight players",
                "-- Main menu launch rules", "PASS  Menu row one", "INFO  average 120.0 FPS", "PASS  Menu row two",
                CAMERA]
    lines = [header] + list(rows) if header is not None else list(rows)
    if result is None:
        p = sum(1 for r in rows if r.startswith("PASS  "))
        f = sum(1 for r in rows if r.startswith("FAIL  "))
        result = "RESULT %d passed, %d failed" % (p, f)
    if result is not False:
        lines.append(result)
    text = nl.join(lines) + (nl if final_nl else "")
    return text


def recount(text):
    """Rewrite the RESULT line to match the rows (keeps line ending style)."""
    nl = "\r\n" if "\r\n" in text else "\n"
    lines = text.split(nl)
    assert lines[-1] == "" and lines[-2].startswith("RESULT ")
    p = sum(1 for r in lines if r.startswith("PASS  "))
    f = sum(1 for r in lines if r.startswith("FAIL  "))
    lines[-2] = "RESULT %d passed, %d failed" % (p, f)
    return nl.join(lines)


def edit_once(text, old, new):
    assert text.count(old) == 1, (old, text.count(old))
    return text.replace(old, new)


def validator_cases(reports):
    """(name, bytes-or-None-or-'DIR', expect_pass). None = file absent."""
    S = synth()
    cases = [
        ("synth_pass_lf", S.encode(), True),
        ("synth_pass_crlf", S.replace("\n", "\r\n").encode(), True),
        ("synth_pass_utf16le_bom_nonascii", b"\xff\xfe" + S.replace("120.0 FPS", "120.0 FPS \u00b0").encode("utf-16-le"), True),
        ("synth_pass_utf16le_bom_ascii", b"\xff\xfe" + S.encode("utf-16-le"), True),
        ("synth_three_rows_not_hardcoded", synth(["-- Settle", "-- Main menu launch rules", "PASS  a", "PASS  b", CAMERA]).encode(), True),
        ("absent", None, False),
        ("directory_at_report_path", "DIR", False),
        ("empty", b"", False),
        ("oversized_otherwise_valid", edit_once(S, "INFO  average 120.0 FPS\n", ("INFO  " + "x" * 1000 + "\n") * 17000).encode(), False),
        ("utf8_bom", b"\xef\xbb\xbf" + S.encode(), False),
        ("utf16be_bom", b"\xfe\xff" + S.encode("utf-16-be"), False),
        ("utf16le_no_bom", S.encode("utf-16-le"), False),
        ("nonascii_without_bom", S.replace("120.0 FPS", "120.0 FPS \u00b0").encode("utf-8"), False),
        ("utf16le_odd_length", b"\xff\xfe" + S.encode("utf-16-le") + b"\x00", False),
        ("nul_byte", S.replace("PASS  Menu row one", "PASS  Menu\x00 row one").encode(), False),
        ("no_final_newline", S[:-1].encode(), False),
        ("truncated_mid_file", S[: S.index("-- Main menu")].encode(), False),
        ("truncated_mid_result", S[:-8].encode() + b"\n", False),
        ("mixed_crlf_lf", S.replace("\n", "\r\n", 2).encode(), False),
        ("stray_cr", S.replace("PASS  Menu row one", "PASS  Menu\rrow one").encode(), False),
        ("bad_header", S.replace("self-test, 2026.12.13-03.00.00", "self-test, today").encode(), False),
        ("no_settle", recount(edit_once(S, "-- Settle\n", "")).encode(), False),
        ("duplicate_result", (S + S.splitlines()[-1] + "\n").encode(), False),
        ("trailing_text_after_result", (S + "INFO  late\n").encode(), False),
        ("trailing_blank_line", (S + "\n").encode(), False),
        ("result_malformed", S.replace(" passed,", " passed;").encode(), False),
        ("result_huge_count", S.replace("RESULT 4 passed", "RESULT " + "9" * 5000 + " passed").encode(), False),
        ("result_leading_zero", S.replace("RESULT 4 passed", "RESULT 04 passed").encode(), False),
        ("result_overstates_passes", S.replace("RESULT 4 passed", "RESULT 5 passed").encode(), False),
        ("result_hides_fail_row", edit_once(S, "PASS  Menu row one", "FAIL  Menu row one").replace("RESULT 4 passed", "RESULT 3 passed").encode(), False),
        ("fail_row_consistent", recount(edit_once(S, "PASS  Menu row one", "FAIL  Menu row one")).encode(), False),
        ("failure_count_only", S.replace("0 failed", "1 failed").encode(), False),
        ("zero_assertions", synth(["-- Settle", "-- Main menu launch rules"]).encode(), False),
        ("unknown_line_kind", recount(edit_once(S, "INFO  average", "WARN  average")).encode(), False),
        ("filter_row", recount(edit_once(S, "-- Settle\n", "-- Settle\nPASS  Requested test filter matches a step  -- x\n")).encode(), False),
        ("no_full_suite_section", edit_once(S, "-- Main menu launch rules\n", "").encode(), False),
        ("camera_guard_removed", recount(edit_once(S, CAMERA + "\n", "")).encode(), False),
        ("camera_guard_failed", recount(edit_once(S, CAMERA, CAMERA.replace("PASS  ", "FAIL  ").replace("checked every frame", "20 frames, first: x"))).encode(), False),
        ("camera_guard_not_last", edit_once(S, "PASS  Menu row two\n" + CAMERA, CAMERA + "\nPASS  Menu row two").encode(), False),
        ("camera_guard_duplicated", recount(edit_once(S, "PASS  Menu row one", CAMERA)).encode(), False),
    ]
    if reports:
        def rd(n):
            with open(os.path.join(reports, n), "rb") as f:
                return f.read()
        P, F, Fi = rd("passed.txt"), rd("failed.txt"), rd("filtered.txt")
        Pt = P.decode("ascii")
        cases += [
            ("real_218_0", P, True),
            ("real_218_0_crlf", P.replace(b"\n", b"\r\n"), True),
            ("real_218_0_utf16le_bom", b"\xff\xfe" + Pt.encode("utf-16-le"), True),
            ("real_208_1", F, False),
            ("real_4_0_filtered_renamed", Fi, False),
            ("real_208_1_crlf", F.replace(b"\n", b"\r\n"), False),
            ("real_218_0_camera_guard_removed", recount(edit_once(Pt, CAMERA + "\n", "")).encode(), False),
            ("real_218_0_no_final_newline", P[:-1], False),
            ("real_218_0_cut_half", P[: len(P) // 2], False),
            ("real_218_0_utf8_bom", b"\xef\xbb\xbf" + P, False),
        ]
    return cases


# ---------------------------------------------------------------- validator runner
def run_validator(validator, data, tmp):
    """Run the validator as a child (argv list, no shell). Returns (exit, stdout lines)."""
    d = tempfile.mkdtemp(prefix="Saved Logs (x86) & ", dir=tmp)
    path = os.path.join(d, "SelfTest.txt")
    if data == "DIR":
        os.mkdir(path)
    elif data is not None:
        with open(path, "wb") as f:
            f.write(data)
    p = subprocess.run([sys.executable, "-I", "-B", validator, path], capture_output=True, timeout=60)
    out = p.stdout.decode("utf-8", "replace").splitlines()
    return p.returncode, out + p.stderr.decode("utf-8", "replace").splitlines()


# ---------------------------------------------------------------- SelfTest.bat model
def run_bat(script, validator, tmp, root, userprofile, build_rc=0, editor_rc=0, report=None,
            old_report=None, del_fails=False, python_present=True):
    lines = script.replace("\r\n", "\n").split("\n")
    script_dir = root + "\\Tools\\"
    st: dict = {"el": 0, "env": {"USERPROFILE": userprofile}, "stack": [], "log": [], "build": False,
          "editor": False, "python": False, "fs": {}}
    fs = st["fs"]

    def norm(p):
        return ntpath.normpath(p).lower()

    if old_report is not None:
        fs[norm(root + r"\Saved\Logs\SelfTest.txt")] = old_report
    py = userprofile + r"\Epic Games\UE_5.8\Engine\Binaries\ThirdParty\Python3\Win64\python.exe"
    if python_present:
        fs[norm(py)] = b"exe"

    def expand(s):
        s = s.replace("%~dp0", script_dir)

        def var(m):
            k = m.group(1).upper()
            if k == "ERRORLEVEL" and k not in st["env"]:
                return str(st["el"])
            return st["env"].get(k, "")
        return re.sub(r"%([A-Za-z_]+)%", var, s)

    def redirect(cmd):
        m = re.fullmatch(r'(.*?) (>>?) "([^"]*)"( 2>&1)?', cmd)
        if not m:
            return cmd, None, None
        return m.group(1), m.group(2), m.group(3)

    def emit(target, mode, text_lines):
        if target is None:
            return
        if norm(target) != norm(st["env"].get("LOG", "\0")):
            raise Unsupported("redirect to an unexpected file: " + target)
        if mode == ">":
            st["log"].clear()
        st["log"].extend(text_lines)

    def do(cmd):
        low = cmd.lower()
        if low in ("", "@echo off"):
            return None
        if low.startswith("rem ") or low == "rem":
            return None
        if low == "setlocal":
            st["stack"].append(dict(st["env"]))
            return None
        if low == "endlocal":
            if st["stack"]:
                st["env"] = st["stack"].pop()
            return None
        m = re.fullmatch(r'set "([A-Za-z_]+)=(.*)"', cmd)
        if m:
            st["env"][m.group(1).upper()] = m.group(2)
            return None
        m = re.fullmatch(r"exit /b ?(\S*)", cmd, re.I)
        if m:
            return ("exit", int(m.group(1)) if m.group(1) else st["el"])
        m = re.fullmatch(r"goto (:\S+)", cmd, re.I)
        if m:
            return ("goto", m.group(1).lower())
        m = re.fullmatch(r'mkdir "(.*)"', cmd)
        if m:
            fs[norm(m.group(1))] = "DIR"
            return None
        m = re.fullmatch(r'del "(.*)"', cmd)
        if m:
            if not del_fails:
                fs.pop(norm(m.group(1)), None)
            return None
        body, mode, target = redirect(cmd)
        if body.lower().startswith("echo "):
            emit(target, mode, [body[5:] + (" " if target else "")])
            return None
        if body.startswith("call ") and body.split('"')[1].lower().endswith(r"\engine\build\batchfiles\build.bat"):
            st["build"] = True
            st["build_cmd"] = body
            emit(target, mode, ["<Build.bat output>"])
            st["el"] = build_rc
            return None
        if body.startswith('"') and body.split('"')[1].lower().endswith(r"\engine\binaries\win64\unrealeditor.exe"):
            st["editor"] = True
            st["editor_cmd"] = body
            emit(target, mode, ["<UnrealEditor output>"])
            if report is not None:
                fs[norm(root + r"\Saved\Logs\SelfTest.txt")] = report
            st["el"] = editor_rc
            return None
        if body.startswith('"') and norm(body.split('"')[1]) == norm(py):
            m = re.fullmatch(r'"([^"]*)" -I -B "([^"]*)" "([^"]*)"', body)
            if not m or norm(m.group(2)) != norm(root + r"\Tools\SelfTestReport.py"):
                raise Unsupported("python line: " + body)
            st["python"] = True
            rc, out = run_validator(validator, fs.get(norm(m.group(3))), tmp)
            emit(target, mode, out)
            st["el"] = rc
            return None
        raise Unsupported(cmd)

    def cond(c):
        m = re.fullmatch(r'(not )?exist "(.*)"', c, re.I)
        if m:
            return (norm(m.group(2)) in fs) != bool(m.group(1))
        m = re.fullmatch(r'(not )?"(.*)"=="(.*)"', c, re.I)
        if m:
            return (m.group(2) == m.group(3)) != bool(m.group(1))
        raise Unsupported("if " + c)

    labels = {ln.strip().lower(): i for i, ln in enumerate(lines) if ln.strip().startswith(":")}
    i, steps = 0, 0
    while i < len(lines):
        steps += 1
        if steps > 1000:
            raise Unsupported("loop")
        raw = lines[i].strip()
        i += 1
        if raw.startswith(":"):
            continue
        if "(" in raw.split('"')[0] and raw.lower().startswith("if"):
            raise Unsupported("parenthesised block: " + raw)
        ln = expand(raw)  # cmd expands %vars% for the whole line before running any of it
        m = re.fullmatch(r'if ((?:not )?(?:exist "[^"]*"|"[^"]*"=="[^"]*")) (.*)', ln, re.I)
        if m:
            if not cond(m.group(1)):
                continue
            ln = m.group(2)
        r = None
        for part in ln.split(" & "):
            r = do(part.strip())
            if r:
                break
        if r and r[0] == "exit":
            return dict(exit=r[1], **st)
        if r and r[0] == "goto":
            i = labels[r[1]] + 1
    return dict(exit=st["el"], **st)


ROOTS = [
    (r"C:\Work Dir\Shield break (x86)", r"C:\Users\Test User"),
    (r"C:\Users\addve\Documents\ChatGPT\Shieldbreak", r"C:\Users\addve"),
]


def bat_cases(reports):
    S = synth().encode()
    bad = edit_once(synth(), "PASS  Menu row one", "FAIL  Menu row one")
    fail = recount(bad).encode()
    cases = [
        # name, kwargs, expect_exit (int, or "nonzero"), must_run (build, editor, python)
        ("synth_pass", dict(report=S), 0, (True, True, True)),
        ("synth_fail_row", dict(report=fail), "nonzero", (True, True, True)),
        ("missing_report", dict(report=None), "nonzero", (True, True, True)),
        ("old_report_survives_delete", dict(old_report=S, del_fails=True, report=None), "nonzero", (False, False, False)),
        ("old_report_deleted_then_missing", dict(old_report=S, report=None), "nonzero", (True, True, True)),
        ("old_pass_new_fail", dict(old_report=S, report=fail), "nonzero", (True, True, True)),
        ("build_exit_5", dict(build_rc=5, report=S), 5, (True, False, False)),
        ("editor_exit_17_good_report", dict(editor_rc=17, report=S), 17, (True, True, False)),
        ("editor_exit_1_good_report", dict(editor_rc=1, report=S), 1, (True, True, False)),
        ("editor_crash_code", dict(editor_rc=-1073741819, report=S), -1073741819, (True, True, False)),
        ("python_missing", dict(report=S, python_present=False), "nonzero", (True, True, False)),
        ("report_is_directory", dict(report="DIR"), "nonzero", (True, True, True)),
        ("crlf_pass", dict(report=synth().replace("\n", "\r\n").encode()), 0, (True, True, True)),
    ]
    if reports:
        def rd(n):
            with open(os.path.join(reports, n), "rb") as f:
                return f.read()
        P, F, Fi = rd("passed.txt"), rd("failed.txt"), rd("filtered.txt")
        cases += [
            ("real_218_0", dict(report=P), 0, (True, True, True)),
            ("real_208_1", dict(report=F), "nonzero", (True, True, True)),
            ("real_4_0_filtered_renamed", dict(report=Fi), "nonzero", (True, True, True)),
            ("real_218_0_camera_guard_removed", dict(report=recount(edit_once(P.decode(), CAMERA + "\n", "")).encode()), "nonzero", (True, True, True)),
            ("real_218_0_utf16le_bom", dict(report=b"\xff\xfe" + P.decode().encode("utf-16-le")), 0, (True, True, True)),
            ("real_218_0_editor_17", dict(report=P, editor_rc=17), 17, (True, True, False)),
            ("real_218_0_build_5", dict(report=P, build_rc=5), 5, (True, False, False)),
            ("real_218_0_old_survives", dict(old_report=P, del_fails=True, report=None), "nonzero", (False, False, False)),
        ]
    return cases


def exit_ok(got, want):
    return got != 0 if want == "nonzero" else got == want


# ---------------------------------------------------------------- mutants
BAT_MUTANTS = [
    ("no_stale_check", 'if exist "%REPORT%" goto :stale\r\n', ""),
    ("no_build_gate", 'echo BUILDCODE=%CODE% >> "%LOG%"\r\nif not "%CODE%"=="0" goto :done\r\n', 'echo BUILDCODE=%CODE% >> "%LOG%"\r\n'),
    ("no_run_gate", 'echo RUNCODE=%CODE% >> "%LOG%"\r\nif not "%CODE%"=="0" goto :done\r\n', 'echo RUNCODE=%CODE% >> "%LOG%"\r\n'),
    ("no_validator_code", 'set "CODE=%ERRORLEVEL%"\r\necho REPORTCODE', 'set "CODE=0"\r\necho REPORTCODE'),
    ("no_exit_code", "endlocal & exit /b %CODE%", "endlocal"),
    ("validator_skipped", 'if not exist "%PY%" goto :nopython\r\n', 'set "CODE=0"\r\ngoto :done\r\n'),
]

VALIDATOR_MUTANTS = [
    ("decode_utf8_with_bom", 'text = data.decode("ascii")', 'text = data.decode("utf-8-sig")'),
    ("decode_any_utf16", 'if data[:2] == b"\\xff\\xfe":\n            text = data[2:].decode("utf-16-le")',
     'if data[:2] in (b"\\xff\\xfe", b"\\xfe\\xff"):\n            text = data.decode("utf-16")'),
    # Dropping only the cap line is equivalent (the bounded read cuts RESULT off); lift the bound.
    ("no_size_bound", "MAX_BYTES = 16 * 1024 * 1024", "MAX_BYTES = 64 * 1024 * 1024"),
    ("nul_allowed", 'if "\\x00" in text or "\\ufeff" in text:', "if False:"),
    ("partial_allowed", 'if lines.pop() != "":\n        raise Refused("report does not end with a newline (partial write)")',
     'if lines[-1] == "":\n        lines.pop()'),
    ("strip_every_cr", 'if lines and all(ln.endswith("\\r") for ln in lines):\n        lines = [ln[:-1] for ln in lines]',
     'lines = [ln[:-1] if ln.endswith("\\r") else ln for ln in lines]'),
    ("stray_cr_allowed", 'if "\\r" in ln:', "if False:"),
    ("no_header_check", "if not lines or not HEADER.fullmatch(lines[0]):", "if not lines:"),
    ("no_settle_check", "if len(lines) < 2 or lines[1] != FIRST_SECTION:", "if len(lines) < 2:"),
    ("loose_result_parse", "m = RESULT.fullmatch(lines[-1])", 'm = re.search(r"(\\d+) passed, (\\d+) failed", lines[-1])'),
    ("unknown_lines_allowed", 'raise Refused("line %d is not a PASS/FAIL/INFO row or section" % n)', "pass"),
    ("no_count_check", "if pass_rows != passed or fail_rows != failed:", "if False:"),
    ("failures_allowed", "if failed != 0:", "if False:"),
    ("no_filter_check", 'if any(ln.startswith("PASS  " + FILTER_CHECK) for ln in body):', "if False:"),
    ("no_full_suite_check", "if FULL_SUITE_SECTION not in sections:", "if False:"),
    ("no_camera_count_check", "if len(camera) != 1:", "if False:"),
    ("no_camera_last_check", "if body[-1] != CAMERA_PASS:", "if False:"),
]
# Documented as equivalent (another guard always refuses first or as well):
EQUIVALENT = [
    ("no_zero_check", "if passed == 0:", "if False:",
     "a zero-check report has no camera PASS row, so the camera count check refuses it"),
]


def mutate(text, old, new):
    if text.count(old) != 1:
        raise SystemExit("mutant anchor not found exactly once: %r" % old)
    return text.replace(old, new)


# ---------------------------------------------------------------- main
def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--bat", default=os.path.join(TOOLS, "SelfTest.bat"))
    ap.add_argument("--validator", default=os.path.join(TOOLS, "SelfTestReport.py"))
    ap.add_argument("--reports")
    ap.add_argument("--expect-red", action="store_true")
    ap.add_argument("--mutants", action="store_true")
    a = ap.parse_args()
    with open(a.bat, "rb") as f:
        bat = f.read().decode("ascii")
    tmp = tempfile.mkdtemp(prefix="selftest result controls ")
    vcases, bcases = validator_cases(a.reports), bat_cases(a.reports)

    def run_vcases(validator, quiet=False):
        bad = []
        for name, data, want in vcases:
            rc, out = run_validator(validator, data, tmp)
            ok = (rc == 0) == want and len(out) == 1 and out[0].startswith("REPORT=PASS" if want else "REPORT=FAIL")
            if not quiet:
                print("%-4s validator %-40s exit=%d %s" % ("ok" if ok else "BAD", name, rc, out[0] if out else "<no output>"))
            if not ok:
                bad.append(name)
        return bad

    def run_bcases(script, validator, quiet=False):
        bad = []
        for root, up in ROOTS:
            for name, kw, want, must in bcases:
                r = run_bat(script, validator, tmp, root, up, **kw)
                ran = (r["build"], r["editor"], r["python"])
                ok = exit_ok(r["exit"], want) and ran == must
                if not quiet:
                    print("%-4s bat %-34s root=%-48s exit=%d ran(build,editor,validator)=%s log=%s"
                          % ("ok" if ok else "BAD", name, root, r["exit"], "".join("1" if x else "0" for x in ran), r["log"]))
                if not ok:
                    bad.append((name, root, r["exit"], ran))
        return bad

    if a.expect_red:
        # The pre-fix wrapper: show false successes (exit 0 on failed, filtered, absent and stale
        # reports) while child codes 5/17 still come through.
        red = []
        for root, up in ROOTS:
            for name, kw, want, must in bcases:
                r = run_bat(bat, a.validator, tmp, root, up, **kw)
                print("RED bat %-34s root=%-48s exit=%d log=%s" % (name, root, r["exit"], r["log"]))
                if want != 0 and r["exit"] == 0:
                    red.append(name)
        names = sorted(set(red))
        print("RED false successes:", names)
        need = {"missing_report", "synth_fail_row", "old_report_survives_delete"}
        if a.reports:
            need |= {"real_208_1", "real_4_0_filtered_renamed"}
        return 0 if need <= set(names) else 1

    vbad = run_vcases(a.validator)
    bbad = run_bcases(bat, a.validator)
    print("validator cases: %d, failures: %s" % (len(vcases), vbad))
    print("bat cases: %d x %d roots, failures: %s" % (len(bcases), len(ROOTS), bbad))
    fails = bool(vbad or bbad)

    if a.mutants:
        with open(a.validator, encoding="utf-8") as f:
            vsrc = f.read()
        mdir = tempfile.mkdtemp(prefix="mutants ", dir=tmp)
        for name, old, new in BAT_MUTANTS:
            killed = run_bcases(mutate(bat, old, new), a.validator, quiet=True)
            print("%-6s bat mutant %-26s caught by %s" % ("KILLED" if killed else "LIVE", name, sorted({k[0] for k in killed})))
            fails |= not killed
        for name, old, new in VALIDATOR_MUTANTS + [(n, o, w) for n, o, w, _ in EQUIVALENT]:
            p = os.path.join(mdir, name + ".py")
            with open(p, "w", encoding="utf-8") as f:
                f.write(mutate(vsrc, old, new))
            killed = run_vcases(p, quiet=True)
            equiv = [why for n, _, _, why in EQUIVALENT if n == name]
            if equiv:
                print("%-6s validator mutant %-26s (documented equivalent: %s)" % ("LIVE" if not killed else "KILLED", name, equiv[0]))
            else:
                print("%-6s validator mutant %-26s caught by %s" % ("KILLED" if killed else "LIVE", name, killed))
                fails |= not killed
    print("OVERALL", "FAIL" if fails else "PASS")
    return 1 if fails else 0


if __name__ == "__main__":
    sys.exit(main())
