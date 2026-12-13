# SelfTest: bind the full report to the launch that wrote it

Kanban `t_7b4f2909` (shieldbreak-engine), branch `engine/selftest-receipt` from
`a078c441457d109e906f3875cf4f519c79caef76` (`engine/selftest-scope`). Offline only: nothing here ran
cmd.exe, Build.bat, UnrealEditor, PowerShell or anything else on Windows. No new game results.
Every report used below is an archived real report (t_0285e303 #48) or an offline edit of one, or a
made-up report.

## Problem (RED)

At a078c44, `Tools/SelfTest.bat` deletes `Saved\Logs\SelfTest.txt`, refuses a report that reappears
before the editor starts, runs the editor, then judges whatever file is at the path. The helper checks
that the report is complete and all-pass; it cannot tell which run wrote it. QA `t_7f567d37` #57
(`qa-selftest-a078c44.zip`, SHA256 `0e683faa…8230`, SHA256SUMS 15/15 OK) modelled the gap: the editor
writes a failed report, then a prior 218/0 report is put in its place before the validator runs, and the
wrapper exits 0 (rows `residual-after-editor-prior-all-pass-replacement`, both roots, flags 111).
`Finish()` also ignored the return value of `FFileHelper::SaveStringToFile` (a078c44 `:383`), so a
failed or partial save was logged as a written report.

Reproduced before any edit (this run, 2026-12-13 05:05:53 EST) at clean a078c44 with the pinned probe,
on its own inputs only (`D/48` = #48 passed/failed/filtered, `D/base.bat` and `D/red/SelfTestReport.py`
= `git show 04482d7:…`, empty `D/tmp`):

    timeout -k 2s 20s nice -n 19 python3 -I -B <#57>/wrapper_probe.py <a078c44 worktree> D
    -> exit 0, 24/24 rows; rows and input hashes identical to the archived wrapper.log;
       both residual-after-editor rows exit 0 (flags 111)

`evidence/red57.meta`, `red57.log`, `cmp57.log` hold the command, revision, exit and hashes. The pinned
probe verifies the a078c44 wrapper only; it is not run against the new wrapper (its model has no
`for /f` support and it was written for the old one).

## Fix (one invocation consistency check, not an overhaul)

1. `Tools/SelfTest.bat`: before the editor starts, gets a fresh run ID from the engine's bundled
   Python (`SelfTestReport.py --new-run-id`, `secrets.token_hex(16)`: 32 lowercase hex digits).
   `RUNID` is cleared first, so a value in the caller's environment is never used. No ID -> exit 1,
   editor not started. The editor gets `-SBRunId=<ID>`; the validator gets `--run-id "<ID>"` and the
   report path. The ID only travels from the wrapper to the game and the validator; it is never read
   back from the report or the log, and no path is built from it. The engine-Python check now happens
   before the launch (the ID needs it); everything else, including the launch-boundary refusal, the
   build/editor exit codes and `setlocal`/`endlocal`, is unchanged.
2. `ShieldbreakSelfTest.cpp` `Finish()` (report publication only):
   - `SelfTestRunId()` takes `-SBRunId=` from the command line and keeps it only if it is exactly 32
     lowercase hex digits. With such an ID, Finish adds `INFO  SelfTest run ID <ID>` right before the
     final camera check. Without one (ordinary runs, `-SBTestFilter=`, other modes) the report is
     byte-for-byte what a078c44 wrote.
   - The report is written to a new, uniquely named file next to it (`<report>.<GUID>.tmp`,
     `FILEWRITE_NoReplaceExisting`) and moved over the report only if the save returned true. If
     the save or the move fails, nothing from this run is at the report path, the success line is
     not logged, an Error line names the step, and the temp file is left as is (no extra deletion).
3. `Tools/SelfTestReport.py`: new strict form `--run-id <ID> <report>`: the ID must be 32 lowercase
   hex digits, the report must contain exactly one marker row, as the third line from the end, equal
   to the wrapper's ID; then all the a078c44 checks run unchanged. The legacy form `SelfTestReport.py
   <report>` is unchanged (same exit and output as the a078c44 helper on every selftest_scope case) and
   still cannot tell who wrote a report; it stays documented as the offline parser.

## Controls (`Tools/tests/selftest_receipt_controls.py`, `run.py`, `run_evidence.py`)

- Validator: strict accepts own 218/0 (LF, CRLF copy, UTF-16LE BOM, full synthetic, every earlier
  legitimate variation) and refuses: the historical unmarked 218/0 (#57 residual), the same valid
  report with another invocation's ID (both directions), duplicated, moved, malformed, uppercase,
  31/33-digit, trailing-space and recounted-as-PASS markers, cut after the marker, a bad expected ID,
  208/1, the filtered 4/0, absent/empty/directory. Every selftest_scope validator case (camera,
  CRLF, encodings, truncation, #52/#54 mutants) keeps its accept/refuse verdict in strict form with
  the marker inserted.
- Wrapper model (the selftest_scope `run_bat_hooked` model, extended for the `for /f` line and
  checked equal to the original on every a078c44 case first), both roots: own pass 0, own fail 1;
  #57 rows (prior 218/0 over current 208/1 or synthetic fail) 1; another launch's marked report over
  ours (interleaved writers, pass or fail) 1; wrong replacement (filtered, unmarked synthetic) 1;
  explicit save=false (nothing at the path), save=false then a prior 218/0 appears, partial file,
  an old game binary that writes no marker, a report directory 1; no ID / malformed ID from Python 1;
  build 5 and editor 17 / crash code propagated; reappearance before launch refused with the editor
  not started. Two launches with identical valid reports: each accepts its own, the second refuses the
  first's (different IDs, byte-identical bodies apart from the marker). The a078c44 bat + helper accept
  the #57 row, the interleaved row and save=false-then-prior (RED, exit 0).
- `run.py`: `Check` and `Finish` (+`SelfTestRunId`) cut verbatim from base and candidate source into a
  g++ harness with stubs (FString/TArray, an FParse::Value approximation, FGuid, an in-memory file
  system with save/move faults). The rest of the candidate file equals a078c44 apart from one
  `#include`. Base reproduces #48 passed.txt byte for byte and shows the RED (partial file at the path
  and success logged when the save fails). Candidate: stamps only valid IDs, leaves filtered/mode
  files unmarked, publishes via temp + move, and on save=false (nothing / half / all written), a failed
  move or a taken temp name leaves no report from this run at the path and logs an error. The model
  tie: real Finish() output equals `stamp()` used by the wrapper model.
- Mutants: each bat, validator and Finish guard has a mutant that the controls kill.

## Scope and what is not proven

- Non-adversarial: the ID checks that the report and the launch belong together. It is not a secret;
  anything that can read the editor's command line (or a log that records it) can write a report
  carrying it. `RESIDUAL_substitute_carries_this_launchs_id` stays exit 0
  and is reported, not counted.
- Timing and execution of skipped checks are still not proven (unchanged from selftest_scope).
- Model only: the batch file was never run by cmd.exe (the `for /f` + `call "%PY%"` quoting, CRLF
  output of the engine Python, and `%RUNID%` expansion are modelled, not observed). The C++ was not
  built against UE; `FParse::Value`, `FFileHelper::SaveStringToFile` with `FILEWRITE_NoReplaceExisting`
  and `IFileManager::Move` replacing an existing file are stubs/approximations of UE 5.8 behaviour.
- Native steps still needed on the desktop: build the editor target; run `Tools\SelfTest.bat` once
  (expect exit 0 and the marker row in `Saved\Logs\SelfTest.txt`); then once with the report
  replaced by an earlier all-pass copy between the editor exit and the validator (expect exit 1); an
  ordinary `-SBSelfTest` run without the wrapper (no marker, old bytes); a filtered run; the bundled
  Python 3.11 for `--new-run-id`; and the usual full smoke / gameplay / network checks before any RC.

## Files

- `run.py`, `harness/harness.cpp`: verbatim Finish() harness (g++, WSL).
- `run_evidence.py`: runs every stage with `timeout` and `nice -n 19`, writes closed logs, exit
  files and `SHA256SUMS` into `evidence/`.
- `evidence/`: logs of the final run, the RED reproduction (`red57.*`) and `SHA256SUMS`.
