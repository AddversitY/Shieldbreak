#!/usr/bin/env python3
"""Offline controls for full-suite coverage in Tools/SelfTestReport.py and the launch-boundary
refusal in Tools/SelfTest.bat (stdlib only). Never runs cmd.exe, Build.bat, UnrealEditor or any
deletion on disk.

Reuses the cmd-subset model of Tools/tests/selftest_result_controls.py (loaded by path, unchanged)
through an extended copy, run_bat_hooked, that can also place a report on the in-memory disk
right after the build stub (a prior report reappearing between cleanup and editor start) or
right after the editor stub (the residual window before the validator). Without hooks the copy is
checked to match the original model exactly on every original bat case, on both wrappers.

Usage: python3 -I -B selftest_scope_controls.py [--bat FILE] [--validator FILE] [--reports DIR]
           [--scope DIR] [--qa DIR] [--old-validator FILE] [--base-bat FILE] [--mutants]
--reports   extracted t_0285e303 attachment #48 (passed.txt 218/0, failed.txt 208/1, filtered.txt 4/0)
--scope     "probe in spaces" folder of t_a6820469 attachment #52 (the RED mutants, hashes checked)
--qa        .qa-selftest folder of t_d80d4e63 attachment #54 (failure-row-removed.txt, minimum-incomplete.txt)
--old-validator / --base-bat  the pre-change helper and wrapper (git show 04482d7:...), for the
            pinned historical behaviour (what they accepted) and the RED of the new bat case.
--prev-validator  the a078c44 helper (git show a078c44:Tools/SelfTestReport.py), before the restored
            'No recharge before the delay' requirement (t_b9b6de5d): pinned to accept the historical
            218/0 and its re-totalled equivalent, which the current helper refuses.
The restored check never ran in any real report, so the full-report positives here are MODELED: the
real 218/0 with one made-up row added (restore_row, 219/0). That is an offline edit, not a game run.
Exit 0 = every control matched its expectation. Reports built here are offline edits of real or
made-up reports, never game results.
"""
import argparse
import hashlib
import importlib.util
import ntpath
import os
import re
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


R = load("selftest_result_controls", os.path.join(HERE, "selftest_result_controls.py"))
CAMERA = R.CAMERA
edit_once, recount, run_validator, mutate = R.edit_once, R.recount, R.run_validator, R.mutate
Unsupported = R.Unsupported


def sha(b):
    return hashlib.sha256(b).hexdigest()


# ---------------------------------------------------------------- SelfTest.bat model with hooks
def run_bat_hooked(script, validator, tmp, root, userprofile, build_rc=0, editor_rc=0, report=None,
                   old_report=None, del_fails=False, python_present=True, after_build=None, after_editor=None):
    """R.run_bat plus two hooks: after_build / after_editor put bytes at the report path right after
    that stub returns (whatever its code). Everything else is R.run_bat line for line."""
    lines = script.replace("\r\n", "\n").split("\n")
    script_dir = root + "\\Tools\\"
    st: dict = {"el": 0, "env": {"USERPROFILE": userprofile}, "stack": [], "log": [], "build": False,
          "editor": False, "python": False, "fs": {}}
    fs = st["fs"]

    def norm(p):
        return ntpath.normpath(p).lower()

    report_path = norm(root + r"\Saved\Logs\SelfTest.txt")
    if old_report is not None:
        fs[report_path] = old_report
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
            st["deletes"] = st.get("deletes", 0) + 1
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
            if after_build is not None:
                fs[report_path] = after_build
            return None
        if body.startswith('"') and body.split('"')[1].lower().endswith(r"\engine\binaries\win64\unrealeditor.exe"):
            st["editor"] = True
            st["editor_cmd"] = body
            emit(target, mode, ["<UnrealEditor output>"])
            if report is not None:
                fs[report_path] = report
            if after_editor is not None:
                fs[report_path] = after_editor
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


# ---------------------------------------------------------------- reports
def full_synth(V, nl="\n", info=True):
    """A made-up report that lists every REQUIRED section and check once (not a game result)."""
    rows = []
    for name, checks in V.REQUIRED:
        rows.append("-- " + name)
        if info and name == "Bot match sanity (75 s)":
            rows.append("INFO  average 120.0 FPS over 76 real seconds with 4 bots")
        for c in checks:
            rows.append("PASS  %s  -- synthetic" % c)
    rows.append(CAMERA)
    return R.synth(rows, nl=nl)


def lines_of(text):
    assert text.endswith("\n")
    return text[:-1].split("\n")


def join(lines):
    return "\n".join(lines) + "\n"


def recount_lines(lines):
    lines = list(lines)
    p = sum(1 for r in lines if r.startswith("PASS  "))
    f = sum(1 for r in lines if r.startswith("FAIL  "))
    lines[-1] = "RESULT %d passed, %d failed" % (p, f)
    return lines


def row_index(lines, section, check):
    """Index of the PASS row named check inside section (exactly one)."""
    s = lines.index("-- " + section)
    e = next((k for k in range(s + 1, len(lines)) if lines[k].startswith("-- ") or lines[k].startswith("RESULT ")), len(lines))
    hits = [k for k in range(s + 1, e) if lines[k].startswith("PASS  ") and lines[k][6:].split("  -- ", 1)[0] == check]
    assert len(hits) == 1, (section, check, hits)
    return hits[0]


def block(lines, section):
    s = lines.index("-- " + section)
    e = next(k for k in range(s + 1, len(lines)) if lines[k].startswith("-- ") or lines[k].startswith("RESULT ")
             or lines[k] == CAMERA)
    return s, e


# The restored first check of 'Recharge delay and refill' (t_b9b6de5d). No real report contains it;
# this row is MADE UP (its detail is the offline harness's 30 Hz value), to model a future full report.
RESTORED_SECTION = "Recharge delay and refill"
RESTORED = "No recharge before the delay"
RESTORED_ROW = "PASS  " + RESTORED + "  -- shield 0.00 at 4.13s"
RESTORED_SYNTH_ROW = "PASS  " + RESTORED + "  -- synthetic\n"


def restore_row(lines, row=RESTORED_ROW):
    """An all-pass report's lines with the restored row put first in its section, recounted."""
    k = row_index(lines, RESTORED_SECTION, "Shield refills after delay + duration")
    assert lines[k - 1] == "-- " + RESTORED_SECTION, "restored row goes first in its section"
    return recount_lines(lines[:k] + [row] + lines[k:])


# Mandatory checks before, within and after the menu, chosen from the real report's sections.
PHASES = [
    ("before_menu", "Front end and match capacity", "Session capacity is eight players", "Arena movement-base network references"),
    ("within_menu", "Main menu launch rules", "The game runs with the Shieldbreak game instance (menu routing)", "Shield absorbs damage"),
    ("after_menu_teams", "Teams and friendly fire", "Friendly fire is off by default", "Active Camo power-up"),
    ("after_menu_bots", "Bot match sanity (75 s)", "4 bots joined", "Teams and friendly fire"),
]


def mutations(lines, tag):
    """Coverage mutations of one all-pass report (list of lines). All are expected to be refused."""
    out = []
    for phase, sec, check, other in PHASES:
        k = row_index(lines, sec, check)
        row = lines[k]
        p = tag + "_" + phase
        out.append((p + "_drop_totals_kept", join(lines[:k] + lines[k + 1:])))
        out.append((p + "_drop_recounted", join(recount_lines(lines[:k] + lines[k + 1:]))))
        # duplicate a neighbour mandatory row in place of this one (same totals)
        s, e = block(lines, sec)
        nb = next(j for j in range(s + 1, e) if lines[j].startswith("PASS  ") and j != k)
        out.append((p + "_neighbour_duplicated_in_place", join(lines[:k] + [lines[nb]] + lines[k + 1:])))
        out.append((p + "_duplicated_recounted", join(recount_lines(lines[:k + 1] + [row] + lines[k + 1:]))))
        out.append((p + "_empty_pass_in_place", join(lines[:k] + ["PASS  "] + lines[k + 1:])))
        out.append((p + "_blank_name_with_detail_in_place", join(lines[:k] + ["PASS    -- " + row.split("  -- ", 1)[-1]] + lines[k + 1:])))
        out.append((p + "_trailing_space_in_name", join(lines[:k] + [row.split("  -- ", 1)[0] + " "] + lines[k + 1:])))
        # move the row into another section (totals unchanged)
        rest = lines[:k] + lines[k + 1:]
        os_, oe = block(rest, other)
        out.append((p + "_moved_to_" + other.split()[0].lower(), join(rest[:oe] + [row] + rest[oe:])))
        # keep the heading, remove every check of the block (recounted)
        s, e = block(lines, sec)
        kept = [x for x in lines[s + 1:e] if not x.startswith("PASS  ")]
        out.append((p + "_block_checks_removed_heading_kept", join(recount_lines(lines[:s + 1] + kept + lines[e:]))))
        # remove the heading only (its rows fall into the previous section; totals unchanged)
        out.append((p + "_heading_removed_rows_kept", join(lines[:s] + lines[s + 1:])))
        # whole block removed (recounted)
        out.append((p + "_whole_block_removed", join(recount_lines(lines[:s] + lines[e:]))))
    return out


def structure_mutations(lines, tag):
    out = []
    s1, e1 = block(lines, "Death camera")
    s2, e2 = block(lines, "Controller aim assist tracks a nearby enemy")
    assert e1 == s2
    out.append((tag + "_sections_swapped", join(lines[:s1] + lines[s2:e2] + lines[s1:e1] + lines[e2:])))
    out.append((tag + "_empty_heading_repeated", join(lines[:e1] + ["-- Death camera"] + lines[e1:])))
    out.append((tag + "_blank_heading_inserted", join(lines[:s2] + ["--  "] + lines[s2:])))
    out.append((tag + "_mandatory_copy_in_other_section", join(recount_lines(
        lines[:e2] + [lines[row_index(lines, "Death camera", "The death camera watches the body from outside it")]] + lines[e2:]))))
    out.append((tag + "_extra_blank_pass_recounted", join(recount_lines(lines[:e2] + ["PASS  "] + lines[e2:]))))
    t, te = block(lines, "Teams and friendly fire")
    out.append((tag + "_free_for_all_team_skip", join(recount_lines(
        lines[:t + 1] + ["INFO  free-for-all mode: team checks skipped"] + lines[te:]))))
    return out


def positives(lines, tag):
    """Legitimate variation: all expected to pass."""
    out = []
    det = []
    for x in lines:
        if x.startswith("PASS  ") and "  -- " in x and x != CAMERA:
            name, detail = x.split("  -- ", 1)
            x = name + "  -- " + (re.sub(r"[0-9]", "7", detail) if re.search(r"[0-9]", detail) else detail + " (other)")
        elif x.startswith("INFO  "):
            x = re.sub(r"[0-9]", "7", x)
        det.append(x)
    out.append((tag + "_details_changed", join(det)))
    no_detail = [x.split("  -- ", 1)[0] if x.startswith("PASS  ") and x != CAMERA else x for x in lines]
    out.append((tag + "_details_dropped", join(no_detail)))
    no_info = [x for x in lines if not x.startswith("INFO  ")]
    out.append((tag + "_info_rows_removed", join(no_info)))
    s, e = block(lines, "Teams and friendly fire")
    extra = ["-- An extra step a later build adds", "INFO  extra info", "PASS  An extra check  -- 1",
             "PASS  An extra check  -- 2"]
    out.append((tag + "_extra_section_and_repeated_extra_check", join(recount_lines(lines[:s] + extra + lines[s:]))))
    s, e = block(lines, "Main menu launch rules")
    out.append((tag + "_extra_check_in_menu", join(recount_lines(lines[:e] + ["PASS  A further menu check  -- ok"] + lines[e:]))))
    return out


def validator_cases(V, a):
    S = full_synth(V)
    L = lines_of(S)
    cases = [
        ("synth_full_pass_lf", S.encode(), True),
        ("synth_full_pass_crlf", S.replace("\n", "\r\n").encode(), True),
        ("synth_full_pass_utf16le_bom_nonascii", b"\xff\xfe" + S.replace("120.0 FPS", "120.0 FPS \u00b0").encode("utf-16-le"), True),
        ("synth_full_pass_no_info", full_synth(V, info=False).encode(), True),
        # The earlier synthetic minimal passes (pinned: the old helper accepted them) are now refused.
        ("old_synth_minimal_now_refused", R.synth().encode(), False),
        ("old_synth_three_rows_now_refused", R.synth(["-- Settle", "-- Main menu launch rules", "PASS  a", "PASS  b", CAMERA]).encode(), False),
        # Earlier refusals, re-based on the full synthetic report.
        ("absent", None, False),
        ("directory_at_report_path", "DIR", False),
        ("empty", b"", False),
        ("utf8_bom", b"\xef\xbb\xbf" + S.encode(), False),
        ("no_final_newline", S[:-1].encode(), False),
        ("truncated_mid_file", S[: S.index("-- Main menu")].encode(), False),
        ("mixed_crlf_lf", S.replace("\n", "\r\n", 2).encode(), False),
        ("bad_header", S.replace("self-test, 2026.12.13-03.00.00", "self-test, today").encode(), False),
        ("no_settle", recount(edit_once(S, "-- Settle\n", "")).encode(), False),
        ("result_overstates_passes", S.replace(" passed, 0 failed", "0 passed, 0 failed").encode(), False),
        ("fail_row_consistent", recount(edit_once(S, "PASS  4 bots joined", "FAIL  4 bots joined")).encode(), False),
        ("filter_row", recount(edit_once(S, "-- Settle\n", "-- Settle\nPASS  Requested test filter matches a step  -- x\n")).encode(), False),
        ("camera_guard_removed", recount(edit_once(S, CAMERA + "\n", "")).encode(), False),
        ("camera_guard_not_last", edit_once(S, "PASS  Bots find and fight each other  -- synthetic\n" + CAMERA,
                                            CAMERA + "\nPASS  Bots find and fight each other  -- synthetic").encode(), False),
        ("camera_guard_duplicated", recount(edit_once(S, "-- Bot match sanity (75 s)\n", "-- Bot match sanity (75 s)\n" + CAMERA + "\n")).encode(), False),
        ("zero_assertions", R.synth(["-- Settle", "-- Main menu launch rules"]).encode(), False),
        ("oversized_otherwise_valid", edit_once(S, "INFO  average 120.0 FPS over 76 real seconds with 4 bots\n", ("INFO  " + "x" * 1000 + "\n") * 17000).encode(), False),
        ("utf16be_bom", b"\xfe\xff" + S.encode("utf-16-be"), False),
        ("utf16le_no_bom", S.encode("utf-16-le"), False),
        ("nonascii_without_bom", S.replace("120.0 FPS", "120.0 FPS \u00b0").encode("utf-8"), False),
        ("utf16le_odd_length", b"\xff\xfe" + S.encode("utf-16-le") + b"\x00", False),
        ("nul_byte", edit_once(S, "120.0 FPS", "120.0\x00 FPS").encode(), False),
        ("truncated_mid_result", S[:-8].encode() + b"\n", False),
        ("stray_cr", edit_once(S, "120.0 FPS", "120.0\rFPS").encode(), False),
        ("info_before_settle", edit_once(S, "-- Settle\n", "INFO  early\n-- Settle\n").encode(), False),
        ("extra_fail_row_recounted", recount(edit_once(S, "-- Bot match sanity (75 s)\n", "FAIL  An extra check  -- x\n-- Bot match sanity (75 s)\n")).encode(), False),
        ("duplicate_result", (S + S.splitlines()[-1] + "\n").encode(), False),
        ("trailing_text_after_result", (S + "INFO  late\n").encode(), False),
        ("trailing_blank_line", (S + "\n").encode(), False),
        ("result_malformed", S.replace(" passed,", " passed;").encode(), False),
        ("result_huge_count", S.replace("RESULT 219 passed", "RESULT " + "9" * 5000 + " passed").encode(), False),
        ("result_leading_zero", S.replace("RESULT 219 passed", "RESULT 0219 passed").encode(), False),
        ("result_hides_fail_row", edit_once(S, "PASS  4 bots joined", "FAIL  4 bots joined").replace("RESULT 219 passed", "RESULT 218 passed").encode(), False),
        ("failure_count_only", S.replace("0 failed", "1 failed").encode(), False),
        ("unknown_line_kind", recount(edit_once(S, "INFO  average", "WARN  average")).encode(), False),
        ("camera_guard_failed", recount(edit_once(S, CAMERA, CAMERA.replace("PASS  ", "FAIL  ").replace("checked every frame", "20 frames, first: x"))).encode(), False),
    ]
    assert S.endswith("RESULT 219 passed, 0 failed\n"), "full synthetic report changed size; update the RESULT edits"
    # The restored check (t_b9b6de5d) dropped from a made-up full report, recounted.
    cases.append(("synth_restored_row_removed_recounted", recount(edit_once(S, RESTORED_SYNTH_ROW, "")).encode(), False))
    cases += [(n, t.encode(), False) for n, t in mutations(L, "synth") + structure_mutations(L, "synth")]
    cases += [(n, t.encode(), True) for n, t in positives(L, "synth")]

    if a.reports:
        def rd(n):
            with open(os.path.join(a.reports, n), "rb") as f:
                return f.read()
        P, F, Fi = rd("passed.txt"), rd("failed.txt"), rd("filtered.txt")
        assert sha(P) == "7e3c14fcf363a486f2aa42535e7a3caab1008f6e1870f63b76aa6ae4c6d0096e"
        assert sha(F) == "6923fe04e682273996767f7914bb62f8dd0970e45e559d7f29bef47268b7d2ca"
        assert sha(Fi) == "6c6b1fa10ee284ac1b103ea1b79ad3c82fea3a80000d000aae8ef210ac7d23ea"
        Pt, Ft = P.decode("ascii"), F.decode("ascii")
        PL, FL = lines_of(Pt), lines_of(Ft)
        hands = "FAIL  Hands never pass through guns (first person, reload, third person)"
        fk = [k for k, x in enumerate(FL) if x.startswith(hands)]
        assert len(fk) == 1
        f_removed = join(recount_lines(FL[:fk[0]] + FL[fk[0] + 1:]))
        hk = row_index(PL, "Hands never pass through guns", "Hands never pass through guns (first person, reload, third person)")
        # MODELED future full report: the real 218/0 plus the made-up restored row (219/0).
        ML = restore_row(PL)
        M = join(ML).encode()
        rk = row_index(ML, RESTORED_SECTION, RESTORED)
        omitted = join(recount_lines(ML[:rk] + ML[rk + 1:]))
        assert omitted.encode() == P, "re-totalled omission of the restored row is the historical 218/0 byte for byte"
        sk = row_index(ML, "Shield absorbs damage", "Overflow past a broken shield carries into health")
        cases += [
            # The historical 218/0 (blob b7dbcdb) never ran the restored check: refused now, by name.
            ("real_218_0", P, False),
            ("real_218_0_crlf", P.replace(b"\n", b"\r\n"), False),
            ("real_218_0_utf16le_bom", b"\xff\xfe" + Pt.encode("utf-16-le"), False),
            ("modeled_219_0", M, True),
            ("modeled_219_0_crlf", M.replace(b"\n", b"\r\n"), True),
            ("modeled_219_0_utf16le_bom", b"\xff\xfe" + M.decode().encode("utf-16-le"), True),
            ("modeled_219_0_restored_detail_dropped", join(ML[:rk] + ["PASS  " + RESTORED] + ML[rk + 1:]).encode(), True),
            ("modeled_219_0_restored_row_removed_recounted", omitted.encode(), False),
            ("modeled_219_0_restored_row_removed_totals_kept", join(ML[:rk] + ML[rk + 1:]).encode(), False),
            ("modeled_219_0_restored_row_failed_recounted", join(recount_lines(ML[:rk] + ["FAIL" + ML[rk][4:] + ", first sample after the delay"] + ML[rk + 1:])).encode(), False),
            ("modeled_219_0_restored_row_duplicated_recounted", join(recount_lines(ML[:rk + 1] + [ML[rk]] + ML[rk + 1:])).encode(), False),
            ("modeled_219_0_restored_row_moved_to_shield_absorbs", join(ML[:sk + 1] + [ML[rk]] + ML[sk + 1:rk] + ML[rk + 1:]).encode(), False),
            ("modeled_219_0_restored_row_empty_in_place", join(ML[:rk] + ["PASS  "] + ML[rk + 1:]).encode(), False),
            ("real_208_1", F, False),
            ("real_208_1_crlf", F.replace(b"\n", b"\r\n"), False),
            ("real_4_0_filtered_renamed", Fi, False),
            ("real_208_1_failure_row_removed_recounted", f_removed.encode(), False),
            ("real_218_0_hands_assertion_removed_heading_kept", join(recount_lines(PL[:hk] + PL[hk + 1:])).encode(), False),
            ("real_218_0_camera_guard_removed", recount(edit_once(Pt, CAMERA + "\n", "")).encode(), False),
            ("real_218_0_cut_half", P[: len(P) // 2], False),
            ("real_218_0_no_final_newline", P[:-1], False),
        ]
        # Coverage mutations and legitimate variations, on the modeled 219/0 (the real 218/0 is refused).
        cases += [(n, t.encode(), False) for n, t in mutations(ML, "modeled") + structure_mutations(ML, "modeled")]
        cases += [(n, t.encode(), True) for n, t in positives(ML, "modeled")]
        cases.append(("modeled_omit_bots_recounted", join(recount_lines(ML[:ML.index("-- Bot match sanity (75 s)")] + ML[-2:])).encode(), False))

        # #52 RED mutants, rebuilt exactly as scope.py builds them (hashes from its scope.log).
        a52 = {
            "camera-only": "7de2525011383ce836a519fa14355a8b94b86ad550154d2d5a6948acd818b460",
            "menu-and-camera-only": "7b27e4dd1ad782efecef2359357e63c9ade3647b1565fc391de75652e9d45430",
            "omit-bots": "d069404aa3582c97f0f8422ff19070ed01806934f0f4dd7752b16c042678bf91",
            "omit-bots-no-recount": "e16030b3afc52bd6146eb62fb6a97d2d395912d08775ae4becc3d0f34ef896ce",
            "duplicate-instead-of-menu-check": "e838fc4c08a6a32c69b29163ca9438334bc3e4ff832f24f3d98c554d5f55ca8a",
            "empty-menu-check": "db25d12c695093d1826a625803987a69c452abf93ace90c64bc33da8d0338f9d",
            "duplicate-instead-of-capacity": "0a91430b83e1b5a50841229cbc2060b8678aecb73753f0f6803f41c04e796c97",
            "no-menu-marker": "b0e8fbf7841baceb05700ef0ddd1905bfb7bb7e10b0ded45892e4dfb8fbc8fd5",
            "no-camera": "02ce062ece82ec538f073bd4d9b367f585620922030f0372b33098f2bfe090a3",
        }
        A = Pt.splitlines()
        idx = A.index("-- Main menu launch rules")
        bot = A.index("-- Bot match sanity (75 s)")

        def emit(ls, rc=False):
            ls = ls.copy()
            if rc:
                ls[-1] = "RESULT %d passed, 0 failed" % sum(x.startswith("PASS  ") for x in ls)
            return ("\n".join(ls) + "\n").encode("ascii")
        built = {
            "no-menu-marker": emit(A[:idx] + A[idx + 1:]),
            "no-camera": emit(A[:-2] + A[-1:], True),
            "camera-only": emit(A[:2] + [A[idx]] + A[-2:], True),
            "menu-and-camera-only": emit(A[:2] + A[idx:A.index("-- Shield absorbs damage")] + A[-2:], True),
            "omit-bots": emit(A[:bot] + A[-2:], True),
            "omit-bots-no-recount": emit(A[:bot] + A[-2:]),
            "duplicate-instead-of-menu-check": emit(A[:idx + 1] + [A[idx + 2]] + A[idx + 2:]),
            "empty-menu-check": emit(A[:idx + 1] + ["PASS  "] + A[idx + 2:]),
            "duplicate-instead-of-capacity": emit([A[i + 1] if x == "PASS  Session capacity is eight players" else x for i, x in enumerate(A)]),
        }
        for n, b in built.items():
            assert sha(b) == a52[n], ("#52 rebuild differs", n)
            if a.scope:
                with open(os.path.join(a.scope, n + ".txt"), "rb") as f:
                    assert f.read() == b, ("#52 file differs", n)
            cases.append(("a52_" + n, b, False))
        if a.qa:
            qa = {"failure-row-removed.txt": "a59a04da5a1293de747a51367614788eebc9fc37c06e51dc383982b28fdec4be",
                  "minimum-incomplete.txt": "7de2525011383ce836a519fa14355a8b94b86ad550154d2d5a6948acd818b460"}
            for n, h in qa.items():
                with open(os.path.join(a.qa, n), "rb") as f:
                    b = f.read()
                assert sha(b) == h, ("#54 file hash", n)
                cases.append(("qa315_" + n[:-4], b, False))
            with open(os.path.join(a.qa, "failure-row-removed.txt"), "rb") as f:
                assert f.read() == f_removed.encode(), "QA failure-row-removed differs from the rebuild"
    return cases


# Expected first refusal reasons for the identity-specific controls (checked, not just the exit).
EXPECT_REASON = {
    "real_208_1_failure_row_removed_recounted": "REPORT=FAIL mandatory check missing from section 'Hands never pass through guns': Hands never pass through guns (first person, reload, third person)",
    "real_218_0_hands_assertion_removed_heading_kept": "REPORT=FAIL mandatory check missing from section 'Hands never pass through guns': Hands never pass through guns (first person, reload, third person)",
    "qa315_failure-row-removed": "REPORT=FAIL mandatory check missing from section 'Hands never pass through guns': Hands never pass through guns (first person, reload, third person)",
    # Built from the historical 218/0, which lacks the restored check (an earlier section than the bots).
    "a52_omit-bots": "REPORT=FAIL mandatory check missing from section 'Recharge delay and refill': No recharge before the delay",
    "synth_restored_row_removed_recounted": "REPORT=FAIL mandatory check missing from section 'Recharge delay and refill': No recharge before the delay",
    "modeled_omit_bots_recounted": "REPORT=FAIL mandatory section missing: Bot match sanity (75 s)",
    "real_218_0": "REPORT=FAIL mandatory check missing from section 'Recharge delay and refill': No recharge before the delay",
    "real_218_0_crlf": "REPORT=FAIL mandatory check missing from section 'Recharge delay and refill': No recharge before the delay",
    "real_218_0_utf16le_bom": "REPORT=FAIL mandatory check missing from section 'Recharge delay and refill': No recharge before the delay",
    "modeled_219_0_restored_row_removed_recounted": "REPORT=FAIL mandatory check missing from section 'Recharge delay and refill': No recharge before the delay",
    "modeled_219_0_restored_row_duplicated_recounted": "REPORT=FAIL mandatory check repeated 2 times in section 'Recharge delay and refill': No recharge before the delay",
    "modeled_219_0_restored_row_moved_to_shield_absorbs": "REPORT=FAIL mandatory check missing from section 'Recharge delay and refill': No recharge before the delay",
    "a52_duplicate-instead-of-capacity": "REPORT=FAIL mandatory check missing from section 'Front end and match capacity': Session capacity is eight players",
    "modeled_after_menu_bots_neighbour_duplicated_in_place": "REPORT=FAIL mandatory check missing from section 'Bot match sanity (75 s)': 4 bots joined",
    "modeled_after_menu_bots_duplicated_recounted": "REPORT=FAIL mandatory check repeated 2 times in section 'Bot match sanity (75 s)': 4 bots joined",
    "modeled_after_menu_bots_moved_to_teams": "REPORT=FAIL mandatory check missing from section 'Bot match sanity (75 s)': 4 bots joined",
    "modeled_mandatory_copy_in_other_section": "REPORT=FAIL mandatory check outside its section: The death camera watches the body from outside it",
    "modeled_sections_swapped": "REPORT=FAIL mandatory section out of order: Controller aim assist tracks a nearby enemy",
    "modeled_empty_heading_repeated": "REPORT=FAIL mandatory section repeated (2 times): Death camera",
    "modeled_free_for_all_team_skip": "REPORT=FAIL mandatory check missing from section 'Teams and friendly fire': Team dummies resolve to the same team",
}


# ---------------------------------------------------------------- bat cases
def bat_cases(V, a):
    S = full_synth(V).encode()
    fail = recount(edit_once(full_synth(V), "PASS  4 bots joined", "FAIL  4 bots joined")).encode()
    cases = [
        # name, kwargs, expect_exit, must_run (build, editor, validator), report must be left in place
        ("synth_pass", dict(report=S), 0, (True, True, True), None),
        ("synth_fail_row", dict(report=fail), "nonzero", (True, True, True), None),
        ("missing_report", dict(report=None), "nonzero", (True, True, True), None),
        ("old_report_survives_delete", dict(old_report=S, del_fails=True, report=None), "nonzero", (False, False, False), S),
        ("old_report_deleted_then_missing", dict(old_report=S, report=None), "nonzero", (True, True, True), None),
        ("old_pass_new_fail", dict(old_report=S, report=fail), "nonzero", (True, True, True), None),
        ("build_exit_5", dict(build_rc=5, report=S), 5, (True, False, False), None),
        ("editor_exit_17_good_report", dict(editor_rc=17, report=S), 17, (True, True, False), None),
        ("editor_crash_code", dict(editor_rc=-1073741819, report=S), -1073741819, (True, True, False), None),
        ("python_missing", dict(report=S, python_present=False), "nonzero", (True, True, False), None),
        ("report_is_directory", dict(report="DIR"), "nonzero", (True, True, True), None),
        ("crlf_pass", dict(report=full_synth(V).replace("\n", "\r\n").encode()), 0, (True, True, True), None),
        ("old_minimal_synth_now_refused", dict(report=R.synth().encode()), "nonzero", (True, True, True), None),
        # New: a report at the path after a clean build, before the editor starts.
        ("reappears_after_build_editor_writes_nothing", dict(after_build=S), 1, (True, False, False), S),
        ("reappears_after_build_editor_would_write_fail", dict(after_build=S, report=fail), 1, (True, False, False), S),
        ("reappears_after_failed_build_keeps_5", dict(after_build=S, build_rc=5), 5, (True, False, False), S),
        ("old_deleted_then_reappears_after_build", dict(old_report=S, after_build=S), 1, (True, False, False), S),
    ]
    if a.reports:
        with open(os.path.join(a.reports, "passed.txt"), "rb") as f:
            P = f.read()
        with open(os.path.join(a.reports, "failed.txt"), "rb") as f:
            F = f.read()
        PL = restore_row(lines_of(P.decode()))  # MODELED 219/0, see validator_cases
        M = join(PL).encode()
        hk = row_index(PL, "Bot match sanity (75 s)", "4 bots joined")
        rk = row_index(PL, RESTORED_SECTION, RESTORED)
        cases += [
            ("real_218_0_now_refused", dict(report=P), "nonzero", (True, True, True), None),
            ("modeled_219_0", dict(report=M), 0, (True, True, True), None),
            ("modeled_219_0_restored_row_removed_recounted", dict(report=join(recount_lines(PL[:rk] + PL[rk + 1:])).encode()), "nonzero", (True, True, True), None),
            ("real_208_1", dict(report=F), "nonzero", (True, True, True), None),
            ("modeled_219_0_bots_check_removed_recounted", dict(report=join(recount_lines(PL[:hk] + PL[hk + 1:])).encode()), "nonzero", (True, True, True), None),
            ("real_218_0_editor_17", dict(report=P, editor_rc=17), 17, (True, True, False), None),
            ("real_218_0_build_5", dict(report=P, build_rc=5), 5, (True, False, False), None),
            ("real_218_0_reappears_after_build", dict(after_build=P), 1, (True, False, False), P),
        ]
    return cases


# Known and NOT fixed here (documented residual): a report replaced after the editor exits and
# before the validator reads it. Expected to still return 0; reported, not counted as a pass.
def residual_cases(V, a):
    S = full_synth(V).encode()
    fail = recount(edit_once(full_synth(V), "PASS  4 bots joined", "FAIL  4 bots joined")).encode()
    return [("RESIDUAL_replaced_after_editor_before_validator", dict(report=fail, after_editor=S), 0)]


# ---------------------------------------------------------------- mutants
BAT_MUTANTS = [
    ("no_launch_boundary_check", 'if exist "%REPORT%" goto :reappeared\r\n', ""),
    ("launch_boundary_code_kept", ':reappeared\r\necho REPORT=FAIL a SelfTest.txt appeared before the editor started, left in place >> "%LOG%"\r\nset "CODE=1"\r\n',
     ':reappeared\r\necho REPORT=FAIL a SelfTest.txt appeared before the editor started, left in place >> "%LOG%"\r\n'),
    ("launch_boundary_deletes", '\r\n:reappeared\r\n', '\r\n:reappeared\r\ndel "%REPORT%"\r\n'),
] + [m for m in R.BAT_MUTANTS]

VALIDATOR_MUTANTS = [
    ("no_blank_heading_check", 'if not ln[3:].strip():', "if False:"),
    ("no_blank_check_name_check", "if not name.strip():", "if False:"),
    ("no_repeated_section_check", "if len(found) > 1:", "if False:"),
    ("no_order_check", "if found and found[0] < last:", "if False:"),
    ("no_missing_check_check", "if check not in rows:", "if False:"),
    ("no_repeated_check_check", "if count > 1:", "if False:"),
    ("no_displaced_check", "if row in home and name not in home[row]:", "if False:"),
    ("coverage_skipped", "    coverage(body)\n", "\n"),
    ("restored_requirement_dropped", "        'No recharge before the delay',\n", ""),
] + [m for m in R.VALIDATOR_MUTANTS if m[0] != "no_full_suite_check"]
EQUIVALENT = [
    ("no_zero_check", "if passed == 0:", "if False:",
     "a zero-check report misses every required check, and has no camera PASS row"),
    ("no_missing_section_check", "if not found:", "if False:",
     "a missing section's required checks are then missing (every section but Settle has some; Settle is line 2)"),
]


def exit_ok(got, want):
    return got != 0 if want == "nonzero" else got == want


# ---------------------------------------------------------------- main
def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--bat", default=os.path.join(TOOLS, "SelfTest.bat"))
    ap.add_argument("--validator", default=os.path.join(TOOLS, "SelfTestReport.py"))
    ap.add_argument("--reports")
    ap.add_argument("--scope")
    ap.add_argument("--qa")
    ap.add_argument("--old-validator")
    ap.add_argument("--prev-validator")
    ap.add_argument("--base-bat")
    ap.add_argument("--mutants", action="store_true")
    a = ap.parse_args()
    with open(a.bat, "rb") as f:
        bat = f.read().decode("ascii")
    V = load("selftest_report_under_test", a.validator)
    tmp = tempfile.mkdtemp(prefix="selftest scope controls ")
    vcases, bcases = validator_cases(V, a), bat_cases(V, a)
    fails = False

    def run_vcases(validator, quiet=False, reasons=True):
        bad = []
        for name, data, want in vcases:
            rc, out = run_validator(validator, data, tmp)
            ok = (rc == 0) == want and len(out) == 1 and out[0].startswith("REPORT=PASS" if want else "REPORT=FAIL")
            if ok and reasons and name in EXPECT_REASON:
                ok = out[0] == EXPECT_REASON[name]
            if not quiet:
                print("%-4s validator %-62s exit=%d %s" % ("ok" if ok else "BAD", name, rc, out[0] if out else "<no output>"))
            if not ok:
                bad.append(name)
        return bad

    def run_bcases(script, validator, quiet=False):
        bad = []
        for root, up in R.ROOTS:
            for name, kw, want, must, left in bcases:
                r = run_bat_hooked(script, validator, tmp, root, up, **kw)
                ran = (r["build"], r["editor"], r["python"])
                ok = exit_ok(r["exit"], want) and ran == must and r.get("deletes", 0) <= 1
                if "reappears" in name and want == 1:
                    ok = ok and "REPORT=FAIL a SelfTest.txt appeared before the editor started, left in place " in r["log"]
                if left is not None:
                    ok = ok and r["report_left"] == left
                if not quiet:
                    print("%-4s bat %-46s root=%-40s exit=%d ran(build,editor,validator)=%s deletes=%d left=%s log=%s"
                          % ("ok" if ok else "BAD", name, root, r["exit"], "".join("1" if x else "0" for x in ran),
                             r.get("deletes", 0), "yes" if r["report_left"] is not None else "no", r["log"]))
                if not ok:
                    bad.append((name, root, r["exit"], ran))
        return bad

    # 1. The hooked model equals the original model on every original case (both wrappers).
    scripts = [("head", bat)]
    if a.base_bat:
        with open(a.base_bat, "rb") as f:
            scripts.append(("base", f.read().decode("ascii")))
    same = 0
    for label, script in scripts:
        for root, up in R.ROOTS:
            for name, kw, _, _ in R.bat_cases(a.reports):
                r1 = R.run_bat(script, a.old_validator or a.validator, tmp, root, up, **kw)
                r2 = run_bat_hooked(script, a.old_validator or a.validator, tmp, root, up, **kw)
                k1 = (r1["exit"], r1["build"], r1["editor"], r1["python"], r1["log"], r1["fs"])
                k2 = (r2["exit"], r2["build"], r2["editor"], r2["python"], r2["log"], r2["fs"])
                if k1 != k2:
                    print("BAD  model copy differs from the original:", label, name, root)
                    fails = True
                else:
                    same += 1
    print("model copy == original model on %d original runs (%s)" % (same, ", ".join(l for l, _ in scripts)))

    # 2. Validator and wrapper controls.
    vbad = run_vcases(a.validator)
    bbad = run_bcases(bat, a.validator)
    print("validator cases: %d (expect pass %d, refuse %d), failures: %s"
          % (len(vcases), sum(1 for c in vcases if c[2]), sum(1 for c in vcases if not c[2]), vbad))
    print("bat cases: %d x %d roots, failures: %s" % (len(bcases), len(R.ROOTS), bbad))
    fails |= bool(vbad or bbad)

    # 3. Documented residual (not fixed, not a pass).
    for name, kw, want in residual_cases(V, a):
        for root, up in R.ROOTS:
            r = run_bat_hooked(bat, a.validator, tmp, root, up, **kw)
            print("RESIDUAL bat %-46s root=%-40s exit=%d (still %s) log=%s"
                  % (name, root, r["exit"], "accepted" if r["exit"] == 0 else "refused", r["log"]))

    # 4. Pinned historical behaviour of the pre-change helper and wrapper.
    if a.old_validator:
        pinned = [("old_synth_minimal_now_refused", True), ("old_synth_three_rows_now_refused", True)]
        if a.reports:
            pinned += [("a52_camera-only", True), ("a52_menu-and-camera-only", True), ("a52_omit-bots", True),
                       ("a52_duplicate-instead-of-menu-check", True), ("a52_empty-menu-check", True),
                       ("a52_duplicate-instead-of-capacity", True), ("a52_omit-bots-no-recount", False),
                       ("a52_no-menu-marker", False), ("a52_no-camera", False),
                       ("real_208_1_failure_row_removed_recounted", True), ("real_218_0", True), ("real_208_1", False),
                       ("real_4_0_filtered_renamed", False)]
        if a.qa:
            pinned += [("qa315_failure-row-removed", True), ("qa315_minimum-incomplete", True)]
        data = {n: d for n, d, _ in vcases}
        for name, old_pass in pinned:
            rc_old, out_old = run_validator(a.old_validator, data[name], tmp)
            rc_new, out_new = run_validator(a.validator, data[name], tmp)
            want_new = False  # real_218_0 lacks the restored check (see the --prev-validator block)
            ok = (rc_old == 0) == old_pass and (rc_new == 0) == want_new
            print("%-4s PINNED %-46s old exit=%d %-40s new exit=%d %s" % ("ok" if ok else "BAD", name, rc_old, out_old[0][:40], rc_new, out_new[0]))
            fails |= not ok
    # 4b. Historical 218/0 vs a future full report: the a078c44 helper accepted the historical report and
    # its re-totalled omission; the current helper refuses both and accepts only the modeled 219/0.
    if a.prev_validator and a.reports:
        data = {n: d for n, d, _ in vcases}
        for name, prev_pass, new_pass in [("real_218_0", True, False), ("real_218_0_crlf", True, False),
                                          ("modeled_219_0_restored_row_removed_recounted", True, False),
                                          ("modeled_219_0", True, True), ("modeled_219_0_restored_detail_dropped", True, True),
                                          ("modeled_219_0_restored_row_removed_totals_kept", False, False),
                                          ("modeled_219_0_restored_row_failed_recounted", False, False),
                                          ("modeled_219_0_restored_row_duplicated_recounted", True, False),
                                          ("modeled_219_0_restored_row_moved_to_shield_absorbs", True, False),
                                          ("modeled_219_0_restored_row_empty_in_place", False, False)]:
            rc_prev, out_prev = run_validator(a.prev_validator, data[name], tmp)
            rc_new, out_new = run_validator(a.validator, data[name], tmp)
            ok = (rc_prev == 0) == prev_pass and (rc_new == 0) == new_pass
            print("%-4s PREV(a078c44) %-50s prev exit=%d %-40s new exit=%d %s" % ("ok" if ok else "BAD", name, rc_prev, out_prev[0][:40], rc_new, out_new[0]))
            fails |= not ok
    if a.base_bat:
        with open(a.base_bat, "rb") as f:
            base = f.read().decode("ascii")
        for root, up in R.ROOTS:
            r = run_bat_hooked(base, a.validator, tmp, root, up, after_build=full_synth(V).encode())
            ok = r["exit"] == 0 and r["editor"] and r["python"]
            print("%-4s RED base bat reappears_after_build root=%-40s exit=%d (base wrapper accepts) log=%s"
                  % ("ok" if ok else "BAD", root, r["exit"], r["log"]))
            fails |= not ok

    # 5. Mutants: each guard is needed.
    if a.mutants:
        with open(a.validator, encoding="utf-8") as f:
            vsrc = f.read()
        mdir = tempfile.mkdtemp(prefix="mutants ", dir=tmp)
        for name, old, new in BAT_MUTANTS:
            killed = run_bcases(mutate(bat, old, new), a.validator, quiet=True)
            print("%-6s bat mutant %-30s caught by %s" % ("KILLED" if killed else "LIVE", name, sorted({k[0] for k in killed})))
            fails |= not killed
        for name, old, new in VALIDATOR_MUTANTS + [(n, o, w) for n, o, w, _ in EQUIVALENT]:
            p = os.path.join(mdir, name + ".py")
            with open(p, "w", encoding="utf-8") as f:
                f.write(mutate(vsrc, old, new))
            killed = run_vcases(p, quiet=True, reasons=False)
            equiv = [why for n, _, _, why in EQUIVALENT if n == name]
            if equiv:
                by_reason = run_vcases(p, quiet=True)
                print("%-6s validator mutant %-28s (documented verdict-equivalent: %s; reason text differs in %d cases)"
                      % ("LIVE" if not killed else "KILLED", name, equiv[0], len(by_reason)))
                fails |= bool(killed)
            else:
                print("%-6s validator mutant %-28s caught by %d: %s" % ("KILLED" if killed else "LIVE", name, len(killed), killed[:6]))
                fails |= not killed
    print("OVERALL", "FAIL" if fails else "PASS")
    return 1 if fails else 0


if __name__ == "__main__":
    sys.exit(main())
