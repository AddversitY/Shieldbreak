#!/usr/bin/env python3
"""Offline controls for the run binding in Tools/SelfTest.bat + Tools/SelfTestReport.py (stdlib only).

Never runs cmd.exe, Build.bat, UnrealEditor or any deletion on disk. The SelfTest.bat model is
selftest_scope_controls.run_bat_hooked (loaded by path, unchanged) copied with these additions:
  * the `for /f ... --new-run-id` line runs the REAL validator's --new-run-id as a child and
    assigns each non-empty output line (for /f "usebackq delims=": last line wins; ';' lines skipped)
  * the editor stub sees its command line: `report` may be a function of the run ID the game
    would parse from it (sbrunid_from_cmdline, a port of SelfTestRunId in ShieldbreakSelfTest.cpp);
    `finish(bytes)` returns such a function that stamps the marker the way Finish() does
  * the validator line may carry `--run-id "<ID>"`; the REAL validator runs as a child either way
  * hooks may also be functions of the model state (e.g. another launch's report)
The copy is first checked to equal the original model on every original case of the a078c44 bat.
stamp() itself is checked against the real Finish() in docs/playtests/selftest_receipt/run.py.

Usage: python3 -I -B selftest_receipt_controls.py --reports DIR [--bat FILE] [--validator FILE]
           [--old-bat FILE] [--old-validator FILE] [--mutants]
--reports        extracted t_0285e303 attachment #48 (passed.txt 218/0, failed.txt 208/1, filtered.txt 4/0)
--old-bat / --old-validator  the a078c44 wrapper and helper (git show a078c44:...), for the model
                 parity check and the RED of the new cases (what they accepted).
Exit 0 = every control matched its expectation. Reports built here are offline edits of real or
made-up reports, never game results.
"""
import argparse
import hashlib
import importlib.util
import ntpath
import os
import re
import subprocess
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
TOOLS = os.path.dirname(HERE)


def load(name, path):
    spec = importlib.util.spec_from_file_location(name, path)
    assert spec is not None and spec.loader is not None, path
    mod = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(mod)
    return mod


SC = load("selftest_scope_controls", os.path.join(HERE, "selftest_scope_controls.py"))
R = SC.R
Unsupported = R.Unsupported
CAMERA = R.CAMERA
MARKER = "INFO  SelfTest run ID "
HEX32 = re.compile(r"[0-9a-f]{32}")
ID_A = "0123456789abcdef0123456789abcdef"
ID_B = "fedcba9876543210fedcba9876543210"


def sha(b):
    return hashlib.sha256(b).hexdigest()


# ---------------------------------------------------------------- the game side (models)
def sbrunid_from_cmdline(tail):
    """SelfTestRunId(): FParse::Value(cmdline, "SBRunId=") then exactly 32 lowercase hex digits, else None.
    FParse::Value: case-insensitive first match outside quotes; a quoted value, or up to ",) \\r\\n\\t"."""
    q, pos = False, -1
    for i, c in enumerate(tail):
        if c == '"':
            q = not q
            continue
        if not q and tail[i:i + 8].lower() == "sbrunid=":
            pos = i + 8
            break
    if pos < 0:
        return None
    rest = tail[pos:]
    if rest.startswith('"'):
        end = rest.find('"', 1)
        val = rest[1:] if end < 0 else rest[1:end]
    else:
        rest = rest.lstrip(" \r\n\t")
        val = re.split(r"[,) \r\n\t]", rest, maxsplit=1)[0]
    return val if HEX32.fullmatch(val) else None


def stamp(data, rid):
    """Finish() with a valid -SBRunId: the marker row goes right before the final camera row, i.e.
    third line from the end. Keeps the copy's encoding and line endings (ASCII LF is what Finish writes)."""
    utf16 = data[:2] == b"\xff\xfe"
    text = data[2:].decode("utf-16-le") if utf16 else data.decode("ascii")
    nl = "\r\n" if "\r\n" in text else "\n"
    lines = text.split(nl)
    assert lines[-1] == "" and lines[-2].startswith("RESULT ") and len(lines) >= 4
    lines.insert(len(lines) - 3, MARKER + rid)
    out = nl.join(lines)
    return b"\xff\xfe" + out.encode("utf-16-le") if utf16 else out.encode("ascii")


def stamp_loose(data, rid):
    """stamp() for arbitrary control inputs: the marker goes third from the end when the bytes decode
    (ASCII, or UTF-16LE with BOM) and split into enough lines; otherwise the input is returned as is."""
    if not isinstance(data, bytes):
        return data
    utf16 = data[:2] == b"\xff\xfe"
    try:
        text = data[2:].decode("utf-16-le") if utf16 else data.decode("ascii")
    except UnicodeDecodeError:
        return data
    nl = "\r\n" if "\r\n" in text else "\n"
    lines = text.split(nl)
    if len(lines) < 4:
        return data
    lines.insert(len(lines) - 3, MARKER + rid)
    out = nl.join(lines)
    return b"\xff\xfe" + out.encode("utf-16-le") if utf16 else out.encode("ascii")


def finish(data):
    """Editor stub for a rebuilt game: stamps the report when its command line carries a valid ID."""
    return lambda rid: data if rid is None else stamp(data, rid)


# ---------------------------------------------------------------- validator runner (with arguments)
def run_validator(validator, data, tmp, pre=()):
    d = tempfile.mkdtemp(prefix="Saved Logs (x86) & ", dir=tmp)
    path = os.path.join(d, "SelfTest.txt")
    if data == "DIR":
        os.mkdir(path)
    elif data is not None:
        with open(path, "wb") as f:
            f.write(data)
    p = subprocess.run([sys.executable, "-I", "-B", validator] + list(pre) + [path], capture_output=True, timeout=60)
    out = p.stdout.decode("utf-8", "replace").splitlines()
    return p.returncode, out + p.stderr.decode("utf-8", "replace").splitlines()


def new_run_id(validator):
    p = subprocess.run([sys.executable, "-I", "-B", validator, "--new-run-id"], capture_output=True, timeout=60)
    return p.returncode, p.stdout.decode("utf-8", "replace").splitlines() + p.stderr.decode("utf-8", "replace").splitlines()


# ---------------------------------------------------------------- SelfTest.bat model (run binding)
def run_bat_receipt(script, validator, tmp, root, userprofile, build_rc=0, editor_rc=0, report=None,
                    old_report=None, del_fails=False, python_present=True, after_build=None, after_editor=None,
                    newid=None, env=None):
    """SC.run_bat_hooked plus the run-ID lines (see the module docstring). Everything else is the same."""
    lines = script.replace("\r\n", "\n").split("\n")
    script_dir = root + "\\Tools\\"
    st: dict = {"el": 0, "env": {"USERPROFILE": userprofile}, "stack": [], "log": [], "build": False,
                "editor": False, "python": False, "fs": {}}
    if env:
        st["env"].update({k.upper(): v for k, v in env.items()})
    fs = st["fs"]

    def norm(p):
        return ntpath.normpath(p).lower()

    def val(x):
        return x(st) if callable(x) else x

    report_path = norm(root + r"\Saved\Logs\SelfTest.txt")
    if old_report is not None:
        fs[report_path] = old_report
    py = userprofile + r"\Epic Games\UE_5.8\Engine\Binaries\ThirdParty\Python3\Win64\python.exe"
    if python_present:
        fs[norm(py)] = b"exe"
    script_py = norm(root + r"\Tools\SelfTestReport.py")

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
            st["deletes"] = st.get("deletes", 0) + 1
            if not del_fails:
                fs.pop(norm(m.group(1)), None)
            return None
        m = re.fullmatch(r'for /f "usebackq delims=" %%I in \(`call "([^"]*)" -I -B "([^"]*)" --new-run-id`\) do set "([A-Za-z_]+)=%%I"', cmd)
        if m:
            if norm(m.group(1)) != norm(py) or norm(m.group(2)) != script_py:
                raise Unsupported("for /f line: " + cmd)
            st["newid_calls"] = st.get("newid_calls", 0) + 1
            if newid is None:
                _, out = new_run_id(validator)
            else:
                out = newid(st)
            for ln in out:
                if ln and not ln.startswith(";"):
                    st["env"][m.group(3).upper()] = ln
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
            if after_build is not None:
                fs[report_path] = val(after_build)
            return None
        if body.startswith('"') and body.split('"')[1].lower().endswith(r"\engine\binaries\win64\unrealeditor.exe"):
            st["editor"] = True
            st["editor_cmd"] = body
            st["game_run_id"] = sbrunid_from_cmdline(body.split('"', 2)[2])
            arg = re.search(r" -SBRunId=(\S*)", body)
            st["editor_runid_arg"] = arg.group(1) if arg else None
            emit(target, mode, ["<UnrealEditor output>"])
            if report is not None:
                fs[report_path] = report(st["game_run_id"]) if callable(report) else report
            if after_editor is not None:
                fs[report_path] = val(after_editor)
            st["el"] = editor_rc
            return None
        if body.startswith('"') and norm(body.split('"')[1]) == norm(py):
            m = re.fullmatch(r'"([^"]*)" -I -B "([^"]*)"(?: --run-id "([^"]*)")? "([^"]*)"', body)
            if not m or norm(m.group(2)) != script_py:
                raise Unsupported("python line: " + body)
            st["python"] = True
            pre = () if m.group(3) is None else ("--run-id", m.group(3))
            st["validator_args"] = pre
            rc, out = run_validator(validator, fs.get(norm(m.group(4))), tmp, pre)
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
    result = None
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
        ln = expand(raw)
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
            result = r[1]
            break
        if r and r[0] == "goto":
            i = labels[r[1]] + 1
    out = dict(exit=st["el"] if result is None else result, **st)
    out["report_left"] = fs.get(report_path)
    return out


# ---------------------------------------------------------------- report helpers
def lines_of(text):
    return SC.lines_of(text)


def join(lines):
    return SC.join(lines)


def marker_variants(P, rid):
    """Stamped-report edits around the marker (ASCII LF), for the strict validator."""
    L = lines_of(stamp(P, rid).decode("ascii"))
    k = len(L) - 3
    assert L[k] == MARKER + rid
    no = L[:k] + L[k + 1:]
    return {
        "marker_duplicated_after_settle": join(L[:2] + [L[k]] + L[2:]),
        "marker_duplicated_in_place": join(L[:k] + [L[k]] + L[k:]),
        "marker_other_id_after_settle_plus_own_in_place": join(L[:2] + [MARKER + ID_B] + L[2:]),
        "marker_malformed_copy_after_settle_plus_own_in_place": join(L[:2] + [MARKER + "zz"] + L[2:]),
        "marker_moved_after_settle": join(no[:2] + [L[k]] + no[2:]),
        "marker_moved_after_camera": join(no[:-1] + [L[k]] + no[-1:]),
        "marker_uppercase": join(L[:k] + [MARKER + rid.upper()] + L[k + 1:]),
        "marker_31_digits": join(L[:k] + [MARKER + rid[:31]] + L[k + 1:]),
        "marker_33_digits": join(L[:k] + [MARKER + rid + "0"] + L[k + 1:]),
        "marker_trailing_space": join(L[:k] + [MARKER + rid + " "] + L[k + 1:]),
        "marker_prefix_one_space": join(L[:k] + [MARKER.replace("INFO  ", "INFO ") + rid] + L[k + 1:]),
        "marker_as_pass_row_recounted": join(SC.recount_lines(L[:k] + ["PASS  SelfTest run ID " + rid] + L[k + 1:])),
        "marker_removed": join(no),
        "stamped_cut_after_marker": join(L[:k + 1])[:-1] + "\n",
        "stamped_no_final_newline": join(L)[:-1],
    }


# ---------------------------------------------------------------- strict validator cases
def strict_cases(V, P, F, Fi):
    """(name, data, run_id_arg, expect_pass, expected_reason_or_None)."""
    S = SC.full_synth(V).encode()
    Pt = P.decode("ascii")
    sp = stamp(P, ID_A)
    cases = [
        ("own_218_0", sp, ID_A, True, "REPORT=PASS 218 passed, 0 failed, written by this run"),
        ("own_218_0_crlf_copy", stamp(P.replace(b"\n", b"\r\n"), ID_A), ID_A, True, None),
        ("own_218_0_utf16le_bom", stamp(b"\xff\xfe" + Pt.encode("utf-16-le"), ID_A), ID_A, True, None),
        ("own_synth_full", stamp(S, ID_A), ID_A, True, None),
        ("own_218_0_other_run_id_B", stamp(P, ID_B), ID_B, True, None),
        # the #57 residual: a prior real all-pass report in place of this run's report
        ("historical_218_0_unstamped", P, ID_A, False, "REPORT=FAIL no run marker: this report was not written by this run of the game"),
        ("historical_218_0_crlf_unstamped", P.replace(b"\n", b"\r\n"), ID_A, False, None),
        # same bytes apart from the ID: another launch's report (identical valid content)
        ("identical_report_other_launch", stamp(P, ID_B), ID_A, False, "REPORT=FAIL run marker is from a different run (the report was replaced or written by another launch)"),
        ("identical_report_other_launch_reverse", sp, ID_B, False, None),
        ("own_208_1", stamp(F, ID_A), ID_A, False, "REPORT=FAIL 1 checks failed"),
        ("own_filtered_4_0", stamp(Fi, ID_A), ID_A, False, "REPORT=FAIL line 1 is not the self-test header"),
        ("absent", None, ID_A, False, "REPORT=FAIL report missing"),
        ("directory", "DIR", ID_A, False, None),
        ("empty", b"", ID_A, False, None),
        ("expected_id_empty_marker_empty", join(lines_of(Pt)[:-2] + [MARKER] + lines_of(Pt)[-2:]).encode(), "", False,
         "REPORT=FAIL the wrapper's run ID is not 32 lowercase hex digits"),
        ("expected_id_uppercase_marker_uppercase", stamp(P, ID_A.upper()), ID_A.upper(), False, None),
        ("expected_id_short_marker_short", stamp(P, ID_A[:16]), ID_A[:16], False, None),
        ("expected_id_with_newline", sp, ID_A + "\n", False, None),
        ("expected_id_with_space", sp, " " + ID_A, False, None),
    ]
    reasons = {
        "marker_duplicated_after_settle": "REPORT=FAIL 2 run markers (expected 1)",
        "marker_moved_after_settle": "REPORT=FAIL run marker is not the row before the final camera check",
        "marker_uppercase": "REPORT=FAIL run marker is malformed",
        "marker_removed": "REPORT=FAIL no run marker: this report was not written by this run of the game",
    }
    for name, text in marker_variants(P, ID_A).items():
        cases.append((name, text.encode("ascii"), ID_A, False, reasons.get(name)))
    # earlier legitimate variation stays accepted once stamped (details, INFO rows, extra sections)
    for name, text in SC.positives(lines_of(Pt), "real"):
        cases.append(("own_" + name, stamp(text.encode("ascii"), ID_A), ID_A, True, None))
    return cases


def legacy_cases(P):
    """The legacy offline form: no binding (documented), and a stamped report is just an INFO row to it."""
    return [
        ("legacy_historical_218_0", P, True, "REPORT=PASS 218 passed, 0 failed"),
        ("legacy_stamped_218_0", stamp(P, ID_A), True, "REPORT=PASS 218 passed, 0 failed"),
        ("legacy_stamped_other_218_0", stamp(P, ID_B), True, "REPORT=PASS 218 passed, 0 failed"),
    ]


# ---------------------------------------------------------------- bat cases
def bat_cases(V, P, F, Fi):
    """(name, kwargs, expect_exit, must_run (build, editor, validator), left: bytes / None / callable / 'any')."""
    S = SC.full_synth(V).encode()
    fail = R.recount(R.edit_once(SC.full_synth(V), "PASS  4 bots joined", "FAIL  4 bots joined")).encode()
    other = lambda data: (lambda st: stamp(data, ID_B))  # another launch's report (ID_B is never generated)
    own = lambda data: (lambda st: stamp(data, st["env"]["RUNID"]))  # carries THIS launch's ID (forgery)
    cases = [
        # ordinary passing and failing runs
        ("own_pass_218_0", dict(report=finish(P)), 0, (1, 1, 1), "stamped"),
        ("own_fail_208_1", dict(report=finish(F)), 1, (1, 1, 1), "stamped"),
        ("own_pass_synth", dict(report=finish(S)), 0, (1, 1, 1), "stamped"),
        ("own_pass_crlf_copy", dict(report=finish(P.replace(b"\n", b"\r\n"))), 0, (1, 1, 1), "stamped"),
        # #57 RED rows: editor wrote a failure; a prior all-pass report replaced it after the editor exited
        ("RED57_prior_218_0_replaces_current_208_1", dict(report=finish(F), after_editor=P), 1, (1, 1, 1), P),
        ("RED57_prior_218_0_replaces_current_synth_fail", dict(report=finish(fail), after_editor=P), 1, (1, 1, 1), P),
        ("prior_marked_218_0_replaces_current_208_1", dict(report=finish(F), after_editor=other(P)), 1, (1, 1, 1), "other"),
        ("prior_synth_pass_replaces_current_fail", dict(report=finish(fail), after_editor=S), 1, (1, 1, 1), S),
        # interleaved writers: another launch publishes its (valid, all-pass) report in between
        ("interleaved_other_launch_pass_over_own_pass", dict(report=finish(P), after_editor=other(P)), 1, (1, 1, 1), "other"),
        ("interleaved_other_launch_pass_over_own_fail", dict(report=finish(F), after_editor=other(P)), 1, (1, 1, 1), "other"),
        ("interleaved_other_launch_fail_over_own_pass", dict(report=finish(P), after_editor=other(F)), 1, (1, 1, 1), "other"),
        # wrong replacement
        ("wrong_replacement_filtered", dict(report=finish(P), after_editor=Fi), 1, (1, 1, 1), Fi),
        ("wrong_replacement_unmarked_synth", dict(report=finish(P), after_editor=S), 1, (1, 1, 1), S),
        # failed publication: save=false (nothing at the path), a partial file, an old game binary
        ("save_false_nothing_published", dict(report=None), 1, (1, 1, 1), None),
        ("save_false_then_prior_218_0_appears", dict(report=None, after_editor=P), 1, (1, 1, 1), P),
        ("partial_publication_half_file", dict(report=lambda rid: stamp(P, rid)[: len(P) // 2]), 1, (1, 1, 1), "any"),
        ("partial_publication_cut_after_marker", dict(report=lambda rid: b"\n".join(stamp(P, rid).split(b"\n")[:-3]) + b"\n"), 1, (1, 1, 1), "any"),
        ("old_game_binary_writes_no_marker", dict(report=P), 1, (1, 1, 1), P),
        # the run ID itself
        ("no_run_id_from_python", dict(report=finish(P), newid=lambda st: []), 1, (1, 0, 0), None),
        ("no_run_id_but_stale_RUNID_in_environment", dict(report=finish(P), newid=lambda st: [], env={"RUNID": ID_B}), 1, (1, 0, 0), None),
        ("python_prints_a_non_hex_id", dict(report=finish(P), newid=lambda st: ["not-a-run-id"]), 1, (1, 1, 1), "any"),
        ("python_prints_an_uppercase_id", dict(report=finish(P), newid=lambda st: [ID_A.upper()]), 1, (1, 1, 1), "any"),
        ("environment_RUNID_ignored_when_python_works", dict(report=finish(P), env={"RUNID": ID_B}), 0, (1, 1, 1), "stamped"),
        # earlier coverage, re-run with a rebuilt game (stamping editor stub)
        ("python_missing", dict(report=finish(P), python_present=False), 1, (1, 0, 0), None),
        ("build_exit_5", dict(build_rc=5, report=finish(P)), 5, (1, 0, 0), None),
        ("editor_exit_17", dict(editor_rc=17, report=finish(P)), 17, (1, 1, 0), "any"),
        ("editor_crash_code", dict(editor_rc=-1073741819, report=finish(P)), -1073741819, (1, 1, 0), "any"),
        ("old_report_survives_delete", dict(old_report=P, del_fails=True, report=finish(P)), 1, (0, 0, 0), P),
        ("old_report_deleted_then_own_pass", dict(old_report=P, report=finish(P)), 0, (1, 1, 1), "stamped"),
        ("old_pass_deleted_then_own_fail", dict(old_report=P, report=finish(F)), 1, (1, 1, 1), "stamped"),
        ("reappears_after_build", dict(after_build=P, report=finish(P)), 1, (1, 0, 0), P),
        ("reappears_after_build_marked_other", dict(after_build=other(P), report=finish(P)), 1, (1, 0, 0), "other"),
        ("report_is_directory", dict(report="DIR"), 1, (1, 1, 1), "any"),
    ]
    return cases, own


def residual_cases(P, F, own):
    """Known and NOT closed (non-adversarial scope): a writer that copies THIS launch's ID from the
    command line into a substitute report. Expected to still return 0; reported, not counted."""
    return [("RESIDUAL_substitute_carries_this_launchs_id", dict(report=finish(F), after_editor=own(P)), 0)]


# ---------------------------------------------------------------- mutants
BAT_MUTANTS = [
    ("validator_not_given_run_id", ' --run-id "%RUNID%"', ""),
    ("editor_not_given_run_id", " -SBRunId=%RUNID%", ""),
    ("runid_not_cleared", 'set "RUNID="\r\n', ""),
    ("no_empty_runid_check", 'if "%RUNID%"=="" goto :norunid\r\n', ""),
    ("runid_constant", 'for /f "usebackq delims=" %%I in (`call "%PY%" -I -B "%~dp0SelfTestReport.py" --new-run-id`) do set "RUNID=%%I"\r\n',
     'set "RUNID=0123456789abcdef0123456789abcdef"\r\n'),
    ("boundary_check_after_editor", 'if exist "%REPORT%" goto :reappeared\r\n"%UE%', '"%UE%'),
] + list(SC.BAT_MUTANTS)
BAT_EQUIVALENT = [
    ("norunid_code_line", ':norunid\r\necho REPORT=FAIL no run ID from the engine Python >> "%LOG%"\r\nset "CODE=1"\r\n',
     ':norunid\r\necho REPORT=FAIL no run ID from the engine Python >> "%LOG%"\r\n',
     'CODE is already 1 there (set after the Run header, as the old :nopython path also relies on)'),
]
VALIDATOR_MUTANTS = [
    ("marker_check_skipped", "            run_marker(lines, expected)\n", "            pass\n"),
    ("marker_equality_dropped", "    if row != RUN_MARKER + expected:\n", "    if False:\n"),
    ("marker_count_dropped", "    if count != 1:\n", "    if False:\n"),
    ("expected_id_format_dropped", "if expected is not None and not RUN_ID.fullmatch(expected):", "if False:"),
    ("marker_row_index_wrong", 'row = lines[-3] if len(lines) >= 3 else ""', 'row = lines[-2] if len(lines) >= 2 else ""'),
    ("strict_form_not_parsed", 'if len(argv) == 4 and argv[1] == "--run-id":', "if False:"),
    ("new_run_id_too_short", "print(secrets.token_hex(16))", "print(secrets.token_hex(8))"),
    ("new_run_id_constant", "print(secrets.token_hex(16))", 'print("0" * 32)'),
    ("legacy_verdict_skipped_in_strict", "        passed = verdict(lines)\n", "        passed = 218 if expected is not None else verdict(lines)\n"),
]


def exit_ok(got, want):
    return got == want


# ---------------------------------------------------------------- main
def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--bat", default=os.path.join(TOOLS, "SelfTest.bat"))
    ap.add_argument("--validator", default=os.path.join(TOOLS, "SelfTestReport.py"))
    ap.add_argument("--reports", required=True)
    ap.add_argument("--old-bat")
    ap.add_argument("--old-validator")
    ap.add_argument("--mutants", action="store_true")
    a = ap.parse_args()

    def rd(p):
        with open(p, "rb") as f:
            return f.read()
    P, F, Fi = (rd(os.path.join(a.reports, n)) for n in ("passed.txt", "failed.txt", "filtered.txt"))
    assert sha(P) == "7e3c14fcf363a486f2aa42535e7a3caab1008f6e1870f63b76aa6ae4c6d0096e"
    assert sha(F) == "6923fe04e682273996767f7914bb62f8dd0970e45e559d7f29bef47268b7d2ca"
    assert sha(Fi) == "6c6b1fa10ee284ac1b103ea1b79ad3c82fea3a80000d000aae8ef210ac7d23ea"
    bat = rd(a.bat).decode("ascii")
    V = load("selftest_report_under_test", a.validator)
    tmp = tempfile.mkdtemp(prefix="selftest receipt controls ")
    fails = False

    # 0. --new-run-id: 32 lowercase hex digits, fresh per call (two calls differ; a sanity check, not a proof)
    ids = []
    for _ in range(3):
        rc, out = new_run_id(a.validator)
        ok = rc == 0 and len(out) == 1 and HEX32.fullmatch(out[0]) is not None
        ids.append(out[0] if out else "")
        fails |= not ok
    ok = len(set(ids)) == 3 and ID_A not in ids and ID_B not in ids
    print("%-4s --new-run-id: 3 calls, exit 0, 32 lowercase hex digits each, all distinct: %s" % ("ok" if ok else "BAD", ok))
    fails |= not ok

    # 1. Model copy == original model (selftest_scope_controls.run_bat_hooked) on the a078c44 bat.
    if a.old_bat:
        old_bat = rd(a.old_bat).decode("ascii")
        same = 0
        for root, up in R.ROOTS:
            for name, kw, _, _, _ in SC.bat_cases(V, argparse.Namespace(reports=a.reports)):
                for validator in [a.old_validator or a.validator]:
                    r1 = SC.run_bat_hooked(old_bat, validator, tmp, root, up, **kw)
                    r2 = run_bat_receipt(old_bat, validator, tmp, root, up, **kw)
                    k1 = (r1["exit"], r1["build"], r1["editor"], r1["python"], r1["log"], r1["fs"], r1.get("deletes", 0))
                    k2 = (r2["exit"], r2["build"], r2["editor"], r2["python"], r2["log"], r2["fs"], r2.get("deletes", 0))
                    if k1 != k2:
                        print("BAD  model copy differs from the original:", name, root)
                        fails = True
                    else:
                        same += 1
        print("model copy == selftest_scope_controls.run_bat_hooked on %d a078c44 runs (both roots)" % same)

    # 2. The game's ID parse (model of SelfTestRunId).
    parse = [
        ("-SBSelfTest -SBRunId=" + ID_A, ID_A),
        ("-SBSelfTest -sbrunid=" + ID_A, ID_A),
        ('-SBSelfTest -SBRunId="' + ID_A + '"', ID_A),
        ("-SBSelfTest -SBRunId=" + ID_A + " -log", ID_A),
        ("-SBSelfTest -SBRunId=" + ID_A.upper(), None),
        ("-SBSelfTest -SBRunId=" + ID_A[:31], None),
        ("-SBSelfTest -SBRunId=" + ID_A + "0", None),
        ("-SBSelfTest -SBRunId=", None),
        ("-SBSelfTest", None),
        ('"C:\\p -SBRunId=' + ID_A + '\\x.uproject" -SBSelfTest', None),
        ("-SBRunId=" + ID_A + " -SBRunId=" + ID_B, ID_A),
    ]
    pbad = [c for c, want in parse if sbrunid_from_cmdline(c) != want]
    print("%-4s game run-ID parse model: %d cases, failures %s" % ("ok" if not pbad else "BAD", len(parse), pbad))
    fails |= bool(pbad)

    # 3. Validator: strict form and legacy form.
    def run_strict(validator, quiet=False, reasons=True):
        bad = []
        for name, data, rid, want, reason in strict_cases(V, P, F, Fi):
            rc, out = run_validator(validator, data, tmp, ("--run-id", rid))
            ok = (rc == 0) == want and len(out) == 1 and out[0].startswith("REPORT=PASS" if want else "REPORT=FAIL")
            if ok and reasons and reason:
                ok = out[0] == reason
            if not quiet:
                print("%-4s strict %-58s exit=%d %s" % ("ok" if ok else "BAD", name, rc, out[0] if out else "<no output>"))
            if not ok:
                bad.append(name)
        return bad

    def run_legacy(validator, quiet=False):
        bad = []
        for name, data, want, reason in legacy_cases(P):
            rc, out = run_validator(validator, data, tmp)
            ok = (rc == 0) == want and out == [reason]
            if not quiet:
                print("%-4s legacy %-58s exit=%d %s" % ("ok" if ok else "BAD", name, rc, out[0] if out else "<no output>"))
            if not ok:
                bad.append(name)
        return bad

    sbad, lbad = run_strict(a.validator), run_legacy(a.validator)
    usage = [(["--run-id", ID_A], 1), (["--run-id"], 1), ([], 1), (["a", "b"], 1), (["--run-id", ID_A, "x", "y"], 1)]
    ubad = []
    for args, want in usage:
        p = subprocess.run([sys.executable, "-I", "-B", a.validator] + args, capture_output=True, timeout=60)
        out = p.stdout.decode().splitlines()
        if p.returncode != want or out != ["REPORT=FAIL usage: SelfTestReport.py [--run-id <ID>] <SelfTest.txt> | --new-run-id"]:
            ubad.append(args)
    print("%-4s usage errors: %d forms refused with the usage line, failures %s" % ("ok" if not ubad else "BAD", len(usage), ubad))
    print("strict cases: %d, failures %s; legacy cases: %d, failures %s" % (len(strict_cases(V, P, F, Fi)), sbad, len(legacy_cases(P)), lbad))
    fails |= bool(sbad or lbad or ubad)

    # 4. Legacy form unchanged: every selftest_scope validator case, old helper vs new helper (no --run-id).
    if a.old_validator:
        vcases = SC.validator_cases(V, argparse.Namespace(reports=a.reports, scope=None, qa=None))
        diff = []
        for name, data, _ in vcases:
            o = run_validator(a.old_validator, data, tmp)
            n = run_validator(a.validator, data, tmp)
            if o != n:
                diff.append(name)
        print("%-4s legacy form == a078c44 helper (exit + output) on all %d selftest_scope validator cases; differ: %s"
              % ("ok" if not diff else "BAD", len(vcases), diff))
        fails |= bool(diff)

    # 4b. Earlier strict coverage kept: every selftest_scope validator case (camera, CRLF, UTF-16,
    #     truncation, #52/#54 mutants, ...) with this run's marker inserted where Finish() puts it
    #     gets the same accept/refuse verdict from the strict form as from the legacy expectation.
    vcases = SC.validator_cases(V, argparse.Namespace(reports=a.reports, scope=None, qa=None))
    kbad, kmarked = [], 0
    for name, data, want in vcases:
        marked = stamp_loose(data, ID_A)
        kmarked += marked is not data
        rc, out = run_validator(a.validator, marked, tmp, ("--run-id", ID_A))
        if (rc == 0) != want or len(out) != 1 or (want and not out[0].endswith(", written by this run")):
            kbad.append(name)
    print("%-4s strict form keeps every selftest_scope verdict: %d cases (%d with the marker inserted), differ: %s"
          % ("ok" if not kbad else "BAD", len(vcases), kmarked, kbad))
    fails |= bool(kbad)

    # 5. Wrapper cases on both roots.
    bcases, own = bat_cases(V, P, F, Fi)

    def run_bcases(script, validator, quiet=False):
        bad = []
        for root, up in R.ROOTS:
            for name, kw, want, must, left in bcases:
                r = run_bat_receipt(script, validator, tmp, root, up, **kw)
                ran = (int(r["build"]), int(r["editor"]), int(r["python"]))
                ok = exit_ok(r["exit"], want) and ran == must and r.get("deletes", 0) <= 1
                rid = r["env"].get("RUNID")  # after endlocal: the caller's environment (never this run's ID)
                got = r["report_left"]
                if left == "stamped":
                    ok = ok and r.get("game_run_id") is not None and got is not None and (MARKER + r["game_run_id"]).encode() in got
                elif left == "other":
                    ok = ok and got is not None and (MARKER + ID_B).encode() in got
                elif left != "any":
                    ok = ok and got == left
                if r["editor"]:
                    # one fresh ID per launch; the validator is asked about exactly the ID the editor was given
                    ok = ok and r.get("newid_calls") == 1
                    if r["python"]:
                        ok = ok and r.get("validator_args") == ("--run-id", r["editor_runid_arg"])
                    if kw.get("newid") is None:
                        ok = ok and r.get("game_run_id") is not None and r["game_run_id"] == r["editor_runid_arg"]
                if name.startswith("no_run_id"):
                    ok = ok and "REPORT=FAIL no run ID from the engine Python " in r["log"]
                if not quiet:
                    print("%-4s bat %-48s root=%-40s exit=%d ran(build,editor,validator)=%s fresh_id=%s caller_RUNID=%s log=%s"
                          % ("ok" if ok else "BAD", name, root, r["exit"], "".join(map(str, ran)),
                             "yes" if r.get("game_run_id") else "no", "kept" if rid == (kw.get("env") or {}).get("RUNID") else "CHANGED",
                             [x for x in r["log"] if x.startswith("REPORT")]))
                if not ok:
                    bad.append((name, root, r["exit"], ran))
        return bad

    bbad = run_bcases(bat, a.validator)
    print("bat cases: %d x %d roots, failures: %s" % (len(bcases), len(R.ROOTS), bbad))
    fails |= bool(bbad)

    # 5b. Two launches of the same wrapper with identical valid reports: each accepts its own, the
    #     second refuses the first's report (different invocation IDs, byte-identical content).
    for root, up in R.ROOTS:
        r1 = run_bat_receipt(bat, a.validator, tmp, root, up, report=finish(P))
        first = r1["report_left"]
        r2 = run_bat_receipt(bat, a.validator, tmp, root, up, report=finish(P), after_editor=first)
        r3 = run_bat_receipt(bat, a.validator, tmp, root, up, report=finish(P))
        same_body = first.replace((MARKER + r1["game_run_id"]).encode(), b"") == r3["report_left"].replace((MARKER + r3["game_run_id"]).encode(), b"")
        ok = (r1["exit"], r2["exit"], r3["exit"]) == (0, 1, 0) and r1["game_run_id"] != r2["game_run_id"] != r3["game_run_id"] and same_body
        print("%-4s bat two_launches_identical_reports root=%-40s exits(first, second-reads-first, third)=%s ids distinct=%s bodies equal apart from the ID=%s %s"
              % ("ok" if ok else "BAD", root, (r1["exit"], r2["exit"], r3["exit"]), r1["game_run_id"] != r2["game_run_id"], same_body,
                 [x for x in r2["log"] if x.startswith("REPORT")]))
        fails |= not ok

    # 6. Documented residual (not fixed, not a pass).
    for name, kw, want in residual_cases(P, F, own):
        for root, up in R.ROOTS:
            r = run_bat_receipt(bat, a.validator, tmp, root, up, **kw)
            print("RESIDUAL bat %-46s root=%-40s exit=%d (still %s)" % (name, root, r["exit"], "accepted" if r["exit"] == 0 else "refused"))

    # 7. RED: the a078c44 wrapper and helper accept the substitution rows.
    if a.old_bat and a.old_validator:
        old_bat = rd(a.old_bat).decode("ascii")
        for root, up in R.ROOTS:
            for name, kw in [("RED57_prior_218_0_replaces_current_208_1", dict(report=F, after_editor=P)),
                             ("interleaved_other_launch_pass_over_own_fail", dict(report=F, after_editor=stamp(P, ID_B))),
                             ("save_false_then_prior_218_0_appears", dict(report=None, after_editor=P))]:
                r = run_bat_receipt(old_bat, a.old_validator, tmp, root, up, **kw)
                ok = r["exit"] == 0
                print("%-4s RED a078c44 bat+helper %-44s root=%-40s exit=%d (accepted) %s"
                      % ("ok" if ok else "BAD", name, root, r["exit"], [x for x in r["log"] if x.startswith("REPORT")]))
                fails |= not ok

    # 8. Mutants: each guard is needed.
    if a.mutants:
        with open(a.validator, encoding="utf-8") as f:
            vsrc = f.read()
        mdir = tempfile.mkdtemp(prefix="mutants ", dir=tmp)

        def two_launch_kill(script, validator):
            r1 = run_bat_receipt(script, validator, tmp, R.ROOTS[0][0], R.ROOTS[0][1], report=finish(P))
            r2 = run_bat_receipt(script, validator, tmp, R.ROOTS[0][0], R.ROOTS[0][1], report=finish(P), after_editor=r1["report_left"])
            return r2["exit"] == 0

        for name, old, new in BAT_MUTANTS:
            m = R.mutate(bat, old, new)
            killed = run_bcases(m, a.validator, quiet=True)
            if two_launch_kill(m, a.validator):
                killed.append(("two_launches_identical_reports",))
            print("%-6s bat mutant %-36s caught by %s" % ("KILLED" if killed else "LIVE", name, sorted({k[0] for k in killed})[:6]))
            fails |= not killed
        for name, old, new, why in BAT_EQUIVALENT:
            killed = run_bcases(R.mutate(bat, old, new), a.validator, quiet=True)
            print("%-6s bat mutant %-36s (documented equivalent: %s)" % ("KILLED" if killed else "LIVE", name, why))
            fails |= bool(killed)
        for name, old, new in VALIDATOR_MUTANTS:
            p = os.path.join(mdir, name + ".py")
            with open(p, "w", encoding="utf-8") as f:
                f.write(R.mutate(vsrc, old, new))
            killed = run_strict(p, quiet=True, reasons=False)
            if two_launch_kill(bat, p):
                killed.append("two_launches_identical_reports")
            print("%-6s validator mutant %-36s caught by %d: %s" % ("KILLED" if killed else "LIVE", name, len(killed), killed[:6]))
            fails |= not killed
    print("OVERALL", "FAIL" if fails else "PASS")
    return 1 if fails else 0


if __name__ == "__main__":
    sys.exit(main())
