# SelfTest: refuse incomplete full runs that still have valid totals and a camera footer

Kanban `t_14cfab7b` (shieldbreak-engine), branch `engine/selftest-scope` from
`04482d7c191908af3df3535a5b141d31bdf8e2d8` (`engine/selftest-result`). Offline only: nothing here ran
cmd.exe, Build.bat, UnrealEditor, PowerShell or anything else on Windows. No new gameplay results.
Every report used below is either an archived real report or an offline edit of one (or a
made-up report), never a new game run.

## Problem (RED)

`Tools/SelfTestReport.py` at 04482d7 counted row prefixes. It only required `-- Main menu launch
rules` plus one final camera row. The game writes each `-- <step>` heading before the step runs
(`ShieldbreakSelfTest.cpp:364`) and adds the camera row to every run (`:377`), so these were accepted:

- Lead `t_a6820469` #52 (`selftest-scope-04482d7.zip`, SHA256 `ab360b84…9119`, 15/15 OK), reproduced
  here with its own `scope.py` (exit 0, same 12 verdicts): camera-only 1/0, menu+camera 7/0, bot
  match omitted 215/0, the menu check duplicated in place of its neighbour, an empty `PASS  ` row,
  and the capacity check replaced by a copy of the next row (each 218/0).
- QA `t_d80d4e63` run 315 (#54, `0d6832ab…6a93`, 15/15 OK): the archived 208/1 with its one FAIL row
  removed and RESULT recounted to 208/0 (`failure-row-removed.txt`), and `minimum-incomplete.txt`.
  The model also showed a prior report reappearing after the delete (during the build) being
  judged as the new one when the editor writes nothing (`audit.log:46`).

These inputs are deliberate offline edits of archived reports. They do not show the game skipping checks.

## Fix

### `Tools/SelfTestReport.py`: required coverage

The earlier checks are unchanged: size, encoding, line endings, header, `-- Settle`, a well-formed
final RESULT, PASS/FAIL counts that match it, no failures, no filter row, and exactly one final
camera row as the last line before RESULT. New: a `REQUIRED` table holds the 75 sections of the
default suite in run order. For each section it lists the checks a passing run emits there: 217
section/check pairs, 216 distinct names. `The local player has first-person arms` is required in
two sections, which is a real repetition. The table covers checks before the menu (front end,
capacity, art, first-person, hands, death camera …), within `Main menu launch rules` (7 checks) and
after it (mechanics, weapons, `Teams and friendly fire` with all 4 team checks, `Bot match sanity
(75 s)` with stuck/joined/fight). Refused:

- a required section that is missing, repeated or out of order;
- a required check that is missing from its section, repeated there, or present in another section.
  This includes a check whose heading survives, e.g. the 208/1 minus its FAIL row is refused with
  `mandatory check missing from section 'Hands never pass through guns': Hands never pass through
  guns (first person, reload, third person)`;
- a check row or section heading with a blank name (`PASS  `, `PASS    -- detail`, `--  `).

Accepted: different detail text after `  -- ` (or none), extra or missing INFO rows, and extra
sections or checks not in the table, repeated or not. There are no totals and no minimum count;
218/0 passes because it contains every required row. Messages name only table entries, line
numbers and bounded integers, never report text.

The table is generated, not hand-written. `derive.py SOURCE REPORT` takes the sections and
checks of a real all-pass default report written by the same C++ source blob: the archived 218/0
from fed2dad. `ShieldbreakSelfTest.cpp` there is blob `b7dbcdb`, the same as at 04482d7 and 73a39b0.
It then grounds every entry in that source: each section must be exactly one literal `Steps.Add({
TEXT("…")`, and each check a literal `Check(TEXT("…")`. The only non-literal names allowed are the five `Weapon_X uses its
own model` rows, whose classes must be in the literal `Weapons[]` list of `Original art is in
place`. Anything else stops the derivation. `derive.log` shows the block in the validator matches
byte for byte. It also lists the 81 literal `Check` names this run did not emit: FAIL-only guards
(`… has a local pawn`, timeouts), other modes (CTF/KOTH/Oddball, map tours, Feel/Phys7 watches) and
one silently skipped check (below).

### `Tools/SelfTest.bat`: launch boundary

After a successful build has been logged (`BUILDCODE=0`) and `=== Run ===` is written, and
immediately before `UnrealEditor.exe`: if `Saved\Logs\SelfTest.txt` exists, the script logs
`REPORT=FAIL a SelfTest.txt appeared before the editor started, left in place` and exits 1. The
editor is not started, the validator does not run, and the file is not deleted (no new `del`).
A failed build still returns its own code (5) first. Everything else is unchanged, byte for byte
(CRLF kept, 5 lines added). The earlier refusal of a report that survives `del` before the build
is unchanged.

## Controls (`Tools/tests/selftest_scope_controls.py`)

The controls load the earlier model (`Tools/tests/selftest_result_controls.py`, unchanged) by path.
They use a copy of its cmd-subset runner with two hooks: a report placed right after the build stub,
and one placed right after the editor stub. Without hooks the copy gives the same exit, ran-flags,
log and file set as the original on all 84 original runs, for both the new and the 04482d7 wrapper.
The validator always runs as a real child process on a temp file under `Saved Logs (x86) & …`.

`python3 -I -B docs/playtests/selftest_scope/run_evidence.py OUTDIR --reports DIR --scope DIR --qa DIR`
regenerates `evidence/`. The archives are not copied into git; the runner checks their hashes.
Recorded run, 2026-12-13, WSL Python 3.14.9, `timeout -k 2s 1700s nice -n 19`:

| log | exit | result |
|---|---|---|
| `derive.log` | 0 | 75 sections, 217 requirements (216 distinct), 5 weapon classes; validator block matches byte for byte; 81 literal checks not emitted listed |
| `scope.log` (real + synthetic + pinned, `--mutants`) | 0 | model copy = original on 84 runs; 174 validator cases (17 pass, 157 refuse), 23 bat cases × 2 roots; 9/9 bat and 24/24 validator mutants killed, 2 documented verdict-equivalent; 17 PINNED rows; RED base wrapper 0 on the reappearing report; RESIDUAL 0 |
| `scope_synthetic.log` (made-up reports only) | 0 | model copy = original on 52 runs; 97 validator cases, 17 bat cases × 2 roots; same 9/9 and 24/24 |
| `result_pinned.log` (earlier controls, pinned 04482d7 helper, new wrapper, `--mutants`) | 0 | 50 validator cases, 21 bat cases × 2 roots, 6/6 + 17/17 earlier mutants: earlier behaviour unchanged |
| `result_red_base.log` (earlier controls, `--expect-red`, ef01505 wrapper) | 0 | the same false successes as before |
| `result_new_helper.log` (earlier controls, new helper) | 1 (expected) | fails exactly the 5 synthetic minimal validator passes and `synth_pass`/`crlf_pass` on both roots, checked in `inputs.txt` |

`inputs.txt` has the SHA256 of every input. Among them: the pinned helper `5f05c996…`, the pinned
wrappers `472442e7…` (04482d7) and `bcf756f2…` (ef01505), the reports 218/0 `7e3c14fc…`,
208/1 `6923fe04…` and 4/0 `6c6b1fa1…`, all #52 files, and the #54 `a59a04da…`/`7de25250…`.
`sha256sum --strict -c SHA256SUMS` returns OK after the run; a copy with one log byte added fails.
`result_pinned.log` and `result_red_base.log` are byte-identical (`cmp`) to the committed
`docs/playtests/selftest_result/evidence/green.log` and `red_base.log`.

Validator cases cover:

- **Real reports:** 218/0 (LF, CRLF, UTF-16LE BOM) passes. 208/1, its CRLF copy and the 4/0
  filtered report (renamed to the full name) are refused.
- **#52 RED mutants:** all nine are rebuilt exactly (SHA256 equal to #52's `scope.log` and files)
  and every one is refused.
- **QA #54:** `failure-row-removed.txt` (which equals this folder's rebuild byte for byte) and
  `minimum-incomplete.txt` are refused.
- **Per-phase edits:** for one required check before the menu (capacity), within it (game
  instance), and after it (friendly fire, `4 bots joined`), on both the real 218/0 and the full
  synthetic report:
  - dropped, with totals kept and with totals recounted;
  - a neighbour duplicated in its place (same totals);
  - duplicated and recounted;
  - an empty `PASS  ` row in its place;
  - a blank name that keeps the detail;
  - a trailing space added to the name;
  - moved to another section (same totals);
  - all of the block's checks removed while its heading is kept;
  - the heading removed while the rows are kept;
  - the whole block removed.
- **Structure:** two sections swapped, an empty repeated heading, a blank heading, a copy of a
  required check in another section, an extra blank PASS row, and the free-for-all
  `INFO  free-for-all mode: team checks skipped` in place of the 4 team checks.
- **Legitimate variation, all accepted:** digits in details changed, details dropped, INFO rows
  removed, an extra section with a repeated extra check, an extra menu check.
- **Earlier refusals,** rebased on the full synthetic report: encodings, NUL, CR, truncation,
  RESULT forms, failures, filter row, unknown row kind, camera guard missing/failed/not
  last/duplicated, oversized, and an INFO row before Settle.

Seven identity-specific cases also check the exact refusal text. Bat cases (both install roots),
new helper + new wrapper:

- pass and fail rows, missing report, stale report that survives `del` (no build), stale report
  deleted, old pass then a new fail;
- build 5 (no editor), editor 17 and crash code (no validator), missing interpreter, a directory
  at the report path, CRLF report;
- the earlier minimal synthetic report, now refused;
- **a report appearing after the build**: when the editor writes nothing, or would write a fail,
  or with a real 218/0, the result is 1 with the editor not started and the file left in place.
  The same case after build 5 returns 5. A report deleted, then reappearing, returns 1.

RED: the 04482d7 wrapper returns 0 for the reappearing report on both roots.

Mutants (judged by verdict, not message text):

- **Wrapper:** 9/9 killed. Three are for the new boundary (removed, code not set, deletes the
  file) and six are the earlier ones.
- **Validator:** 24/24 killed. Eight are new coverage guards and 16 are the earlier ones; the
  earlier `no_full_suite_check` no longer applies, since the menu section is in the table.
- **Documented verdict-equivalent, both LIVE:** `no_zero_check` (a zero-check report misses every
  required check). `no_missing_section_check`: a missing section's required checks are then
  reported missing instead, since every section except Settle has some and line 2 must be Settle.

Pinned historical behaviour:

- **Unchanged:** the earlier controls run unchanged with the pinned 04482d7 helper and the new
  wrapper, `--mutants` included (`result_pinned.log`, exit 0). Their RED on the ef01505 wrapper
  is unchanged too (`result_red_base.log`, exit 0).
- **The earlier synthetic minimal pass:** the 4-row `synth()` report and the 3-row
  "totals not hardcoded" report were accepted by the old helper and are now refused on purpose.
  `result_new_helper.log` runs the earlier controls against the new helper (exit 1, expected).
  Its only failures are those five validator cases and the two bat cases that used that report
  (both roots); `inputs.txt` checks that this is exactly that list. `scope.log` `PINNED` lines show
  old vs new verdicts per input.

## Separate findings (not changed here)

- **`No recharge before the delay` is never emitted.** The 218/0 and 208/1 real runs both lack it.
  `Recharge delay and refill` checks it only `if (Phase == 0 && …)`, and neither that step nor
  `Shield absorbs damage` (nor `Main menu launch rules`) resets `Phase`, so the step starts with
  whatever an earlier step left. In both runs that was evidently 1: the refill and health checks
  ran and this one did not. No row and no failure is written, so it is skipped silently. Not
  required by the table.
  A C++ fix (reset `Phase` in the step's Begin) is out of scope here (no C++ changes).
- **Residual, not fixed:** if the report is replaced after the editor exits and before the validator
  reads it, the wrapper still returns 0. `scope.log` `RESIDUAL` shows a failing report replaced by a
  full passing one: exit 0 on both roots.
- **Finish writes but does not check the save:** `Finish` (`:383`) ignores
  `SaveStringToFile`'s result and quits either way.

## Limitations: coverage, not authenticity

- **The helper does not prove who wrote the file.** It checks that a report is complete and
  internally coherent for this revision's default suite. Any complete all-pass report of the same
  suite passes, including an older one copied into place, or a hand-written one. The launch-boundary
  refusal only shows that no file was present when the editor started. That absence, and timestamps,
  are not proof that this editor invocation wrote the bytes judged later. Binding the report to the
  invocation (a per-run nonce or receipt that the engine writes and the wrapper checks, with the save
  result) needs C++ and a separate approval. It is not part of this change.
- **The table is pinned to this BuildSteps.** Adding, renaming or dropping a default step or check
  makes the wrapper refuse until `derive.py` is rerun against a new real all-pass report. Some
  required checks only run when an optional object exists (impact FX subsystem, character audio,
  medal player state). A build where one is missing now refuses instead of passing quietly.
- **One run as evidence.** That every table row is emitted on a passing run rests on one real
  all-pass report of this blob (218/0) plus the source reading. It has not been shown over several
  desktop runs. Known failing or flaky checks still make the run exit nonzero, as before.

## Not verified (Windows)

- No real cmd.exe ran the new line. Not checked natively: its parsing, `if exist` timing, and a file
  created by another process between that check and the editor start. That last window is
  inherent and cannot be closed by any pre-launch check.
- The validator ran only under WSL Python 3.14.9 (grammar checked as 3.8), not under the engine's
  bundled 3.11 `python.exe`.
- No desktop run of the full suite against the new helper: the 218/0 is archived (fed2dad, 2026-12-11).
