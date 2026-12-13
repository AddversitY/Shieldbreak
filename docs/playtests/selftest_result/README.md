# SelfTest.bat: exit 0 only for a fresh, complete, all-pass full report

Kanban `t_06d761bd` (shieldbreak-engine), branch `engine/selftest-result` from
`ef01505be635e2c5560b57ca3993f0028d1475a6`. Offline only: nothing here ran cmd.exe, Build.bat,
UnrealEditor, PowerShell or anything else on Windows. No new gameplay results.

## Problem (RED)

`Tools/SelfTest.bat` at the base (blob `9d4b76adbb6b28abb6f27f51e605e54e6b385fe3`, SHA256
`bcf756f2…5aa6`, the same at 333f058, fed2dad, 73a39b0, b951fbe and c91559e) deleted the old
report without checking it was gone, logged the build and editor codes, and never read the report.
`AShieldbreakSelfTest::Finish` writes the report and calls `QuitGame` whatever the verdict, so the
editor exits 0 on a failed suite. Real history: the archived 333f058 `-SBSelfTest` child exited 0
with `RESULT 208 passed, 1 failed`. Lead's inert native cmd replay (t_0285e303 attachment #48,
`selftest-verdict-ef01505.zip`, SHA256 `efe5e008…811c`, 39/39 `SHA256SUMS` OK) returned 0 for the
208/1 report, for no report and for the 4/0 filtered report under the full name; build 5 and editor
17 came through.

The model in this folder reproduces exactly that on the base blob (`evidence/red_base.log`): same
log lines (`=== Build === `, `BUILDCODE=0 `, … `DONE `) and exits 0/0/0/0/17/5. It also shows the
base accepts a stale report that survived `del`, a report with the camera guard removed, a
directory in place of the report and a missing interpreter.

## Fix

`Tools/SelfTest.bat` keeps its names, build/editor command lines, log file and log lines, and its
`del` line. Added:

- right after the log is started: if `Saved\Logs\SelfTest.txt` still exists, log
  `REPORT=FAIL old SelfTest.txt survived deletion` and exit 1 without building or running;
- the build and editor codes go into `CODE`; a nonzero one ends the script with that code
  (the editor is not started after a failed build; the report is not judged after a failed run);
- after a clean run: `=== Report ===`, then the engine's bundled Python
  (`%UE%\Engine\Binaries\ThirdParty\Python3\Win64\python.exe`, part of the UE install the
  script already requires) runs `Tools\SelfTestReport.py` on the report with `-I -B`; its single
  `REPORT=PASS|FAIL …` line and `REPORTCODE=` go to the log. Missing interpreter: `REPORT=FAIL`;
- `endlocal & exit /b %CODE%`: 0 only for build 0, editor 0 and `REPORT=PASS`; a report refusal is 1.

The report is only ever read by the validator (bytes, no shell). Nothing from the report reaches
cmd; the validator prints fixed messages and bounded integers only. No `( … )` blocks, so a `)`
in a path cannot end a block early.

`Tools/SelfTestReport.py` (stdlib, Python 3.8 grammar) accepts only:

- a readable file of at most 16 MiB, ASCII, or UTF-16LE with BOM (what
  `FFileHelper::SaveStringToFile` AutoDetect writes; checked in `FileHelper.cpp`); no NUL or stray BOM;
- a final newline (no partial write); LF, or CRLF on every line (mixed endings refused);
- line 1 `Shieldbreak self-test, YYYY.MM.DD-HH.MM.SS`, line 2 `-- Settle`;
- the last line exactly `RESULT <p> passed, <f> failed` (no leading zeros, at most 9 digits), every
  other line a `PASS  `, `FAIL  `, `INFO  ` row or `-- ` section (so a second RESULT or text after
  RESULT is refused);
- PASS and FAIL row counts equal to the RESULT numbers, 0 failed, at least one check;
- no `Requested test filter matches a step` row (a `-SBTestFilter` run), and the
  `-- Main menu launch rules` section, which only the default Crucible Slayer suite (the one run that
  writes `SelfTest.txt`) adds;
- exactly one camera guard row, and it is the last row before RESULT:
  `PASS  The camera never sits inside a character or draws the viewer's own body  -- checked every frame`.

Totals are never hardcoded (a three-row synthetic report passes).

## Controls (`Tools/tests/selftest_result_controls.py`)

A control-flow model of the cmd subset SelfTest.bat uses (whole-line `%` expansion as cmd does,
setlocal/endlocal, `if exist`, `if "a"=="b"`, goto, del, echo redirects; unknown lines raise),
over an in-memory file set with stubbed build/editor codes. The validator line runs the real
`SelfTestReport.py` as a child process (argv list) on a temp copy of the report under a path with
spaces and `(x86) &`. Two install roots, one with spaces and `(x86)`.

`python3 -I -B docs/playtests/selftest_result/run_evidence.py OUTDIR [--reports DIR]` regenerates
everything; `--reports` points at the extracted attachment (passed.txt 218/0, failed.txt 208/1,
filtered.txt 4/0), which is not copied into git. Recorded run, 2026-12-13, WSL python 3.14.9,
`timeout -k 2 600s nice -n 19`:

| log | exit | result |
|---|---|---|
| `red_base.log` (base blob, `--expect-red`) | 0 | 11 false successes: missing, stale-survived, stale-then-missing, old pass/new fail, 208/1, 4/0 renamed, camera guard removed, directory, missing interpreter … ; 5 and 17 preserved |
| `green.log` (fix, real + synthetic, `--mutants`) | 0 | 50 validator cases, 21 bat cases × 2 roots; 6/6 bat mutants and 17/17 validator mutants killed |
| `green_synthetic.log` (no real reports) | 0 | 40 validator cases, 13 bat cases × 2 roots; same 6/6 and 17/17 killed |

Validator cases include real 218/0 (LF, CRLF, UTF-16LE BOM) passing; real 208/1 (LF, CRLF), 4/0
renamed, 218/0 with the camera guard removed, cut in half, without the final newline and with a
UTF-8 BOM refused; synthetic absent, directory, empty, oversized, encodings, NUL, stray/mixed CR,
bad header, no Settle, duplicate/trailing/malformed/huge/leading-zero RESULT, RESULT over- or
under-counting, failed rows, failure count only, zero checks, unknown row kind, filter row, missing
full-suite section, camera guard removed/failed/not last/duplicated. Bat cases: pass, failed row,
missing, stale survives (no build), stale deleted, old pass + new fail, build 5 (no editor), editor
17/1/-1073741819 (no validator, code kept), missing interpreter, directory, CRLF report.

One documented equivalent mutant: removing the zero-check test changes nothing, because a report
with no checks has no camera PASS row and is refused by the camera check.

Hashes: `evidence/inputs.txt` (base blob `bcf756f2…`, report inputs equal witness.jsonl:
208/1 `6923fe04…`, 218/0 `7e3c14fc…`, 4/0 `6c6b1fa1…`) and `evidence/SHA256SUMS`
(`sha256sum --strict -c` OK after the run; a tampered copy fails).

## Not verified (Windows)

- No real cmd.exe ran the new script. Model only: cmd parsing of the new lines, `endlocal & exit
  /b %CODE%` returning the code through `cmd /c` and `call`, negative codes, `%~dp0` with spaces
  or `)`/`&`, and `del` on a locked or read-only file leaving the file (the stale branch).
- The engine's bundled `python.exe` exists at that path on DESKTOP-888HMR5 (seen read-only from
  WSL) but was not run. The validator ran only under WSL Python 3.14 (grammar checked as 3.8);
  Windows file locking/sharing while reading, and UTF-16 output from a real non-ASCII report.
- That cmd waits for `UnrealEditor.exe` and returns its code is unchanged base behaviour, not retested.
- Known failing or flaky checks in a full run (HANDOFF: 217/218, camera flake) now make the
  script exit nonzero. That is intended.
