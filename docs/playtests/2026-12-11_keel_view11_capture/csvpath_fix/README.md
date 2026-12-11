# View capture: CSV path fix (kanban t_f943c33c)

The fix is **not compiled and has not been run in Unreal.** QA's next build is the first compile, and QA owns all launches.
`Tools/validate_view_capture.py` is unchanged.

## Defect (QA t_78c631f8, attempts v11-b0-p1 and v11-c0-p1, not a performance pair)
Phase 3 waits for `!IsWritingFile() && !IsEndCapturePending()` and then reads `FCsvProfiler::GetOutputFilename()`.
UE 5.8 clears that string as soon as the file is written: `TryEndCaptureInternal` calls `OutputFilename.Reset()`
(Engine/Source/Runtime/Core/Private/ProfilingDebugging/CsvProfiler.cpp, around line 4290, after `FinalizeCsvFile`).
So every good capture reported `file=` and FAILed `View capture: CSV file written`, even though the CSV was on disk.
The engine log shows the real path: `Capture Ended. Writing CSV to file : ../../../../../Documents/ChatGPT/<tree>/Saved/Profiling/CSV/<CsvName>.csv`.

## Fix (Source/Shieldbreak/Test/ShieldbreakViewCapture.cpp only)
- Record `GetOutputFilename()` when the capture is first seen running. `BeginCaptureInternal` sets it in the same
  call that sets `IsCapturing`. If it is still empty, it is read again on each capture frame.
- Bind `OnCSVProfileFinished` (under a lock, using a weak state pointer) around the capture. The engine's finished
  path must equal the recorded one.
- `WrittenCsvProblem` fails closed on the file actually written. The basename must be exactly `<CsvName>.csv`
  (no rename, no `.csv.gz`) and the size must be > 0. The last line must be the `[HasHeaderRowAtEnd],1,...` metadata
  row with the exact cells `[sbinstrumentation],sb-viewcapture-1`, `[sbview],<view>` and `[sbframes],<frames>`
  (case-sensitive).
- `file=` is now the full path (`FPaths::ConvertRelativePathToFull`). The engine's path is relative to
  Engine/Binaries/Win64, and `Tools/CaptureViewFrameTime.ps1` passes `file=` to the validator as `--csv`.
  There is also a new line, `INFO viewcapture csvfile bytes=<n> finished=<engine path>`, which the validator ignores.
- The measured frames, warmup, hold checks and CSV columns are unchanged, and the instrumentation id stays `sb-viewcapture-1`.

## Commits and identity
| branch | head | on instrumented | product |
|---|---|---|---|
| wt/t_f943c33c (worktree `C:\Users\addve\Documents\ChatGPT\Shieldbreak-viewcapture-csvpath`) | e2d63084b72f4f59c1bc2ee6978fe87d07142c4f | 0a1d3f7 | c6e00098 |
| wt/t_f943c33c-c19d182 (no checkout) | efe71f1fbb19b3293c5b0a0f40634b754c6df6d6 | 407bbd5 | c19d1828 |
| wt/t_f943c33c-ad69b9a (no checkout; QA's cherry-pick tree) | 333f058979b55665f901307a2211b2895ab22173 | 85e523c | ad69b9ab |

The three branches share:
- fix patch-id `247686a091d1da7ab069533ea0756600c4d4e24f`;
- cumulative instrumentation patch-id `55f25e03329cb9520b92cb5585c741bc35a72dd5`, which is what the driver now
  prints (it was 2db05c1b, and the same method still reproduces 2db05c1b on the old commits);
- `ShieldbreakViewCapture.cpp` blob `1dcaa17d32e8b0badec88d780d1ed7680874b8e2`;
- the same set of six instrumentation files that differ from each product (outside docs/).

See `evidence/apply_and_identity.txt`. Nothing is pushed.

## Offline evidence (no Unreal)
- `harness/` cuts `WrittenCsvProblem` and `LastCsvLine` verbatim out of the source by text anchors and builds them
  with g++ `-Wall -Wextra -Wshadow -Werror` against small UE stubs. It runs them on QA's two real 9000-frame CSVs, read
  only: **30/30** (`evidence/harness_written_csv.txt`). Both real files pass. These all fail with a specific reason:
  - the old behaviour (empty path);
  - a missing finished signal, or a different finished file;
  - another or wrong-case CsvName, a wrong view, or a frame-count prefix (900 vs 9000);
  - a missing, empty or truncated file (no metadata row), other instrumentation, a suffixed view value, or `.csv.gz`.
- `harness/validator_run.sh` runs the **unchanged validator** (`evidence/validator_runs.txt`):
  - QA's original reports exit **1**, with the only error `report FAIL: View capture: CSV file written`.
  - EMULATED reports exit **0** with the real CSVs: the same capture rewritten in the fixed code's format
    (`harness/emulate_report.py`; diff = `file=` filled, the `csvfile` line, the PASS check, the RESULT count).
  - A wrong `file=` control exits **1**.
  - These are emulations of the report text, not game output.
- The validator unit tests pass **34/34** under WSL Python 3.14.9 and UE Python 3.11.8 (`evidence/validator_unit_tests.txt`).

## Not verified
- The C++ has not been compiled (MSVC or UHT). The UE APIs it uses were checked against the 5.8 headers:
  `ConstructFromPtrSize(const ANSICHAR*, int32)`, `FArchive::Seek/Serialize(void*, int64)`, `IFileManager::FileSize/CreateFileReader`,
  `FPaths::GetCleanFilename/ConvertRelativePathToFull` and `OnCSVProfileFinished`.
- No game run yet. QA's rerun is the acceptance test: on a good capture the fixed report should show `file=C:/.../<CsvName>.csv`
  and the validator should exit 0. Neither earlier attempt is a performance pair.
