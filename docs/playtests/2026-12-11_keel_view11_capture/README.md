# Keel view 11: identical fixed-view frame-time capture for base and candidate (t_c9a775ba)

Benchmark tooling only. No art, arena, movement or other product change. **Nothing was compiled and Unreal was
not launched.** The C++ has been read against the UE 5.8 headers but has not been built. Everything below marked
"verified" was checked offline.

## SHAs: product vs instrumentation

| Role | Commit | Branch |
|---|---|---|
| Product base (unmodified) | `c6e00098aa9190eed810af370fd578d02e652736` | — |
| Product candidate (unmodified) | `c19d1828ad935da34aa15394631809b7a7b493a0` | — |
| Base + instrumentation | `0a1d3f787620fbbb87a150a78a8de89e9a3b8570` (parent c6e0009) | `wt/t_c9a775ba~1` |
| Candidate + instrumentation | `407bbd5bc2a4763772fb143bf0c508361e1e1646` (parent c19d182) | `wt/t_c9a775ba-c19d182` |
| These docs | on top of `0a1d3f7` | `wt/t_c9a775ba` |

Instrumentation identity is patch-id `2db05c1bc4f2d395680e814735cc3f51e0d2a41a` (git `patch-id --stable` over
the six files below), the same on both. Instrumentation version string: `sb-viewcapture-1`.

Verified by `verify_instrumentation.sh` (output in `evidence/verify_instrumentation.txt`):

- each instrumented commit's parent is its product SHA;
- outside `docs/`, each differs from its product by exactly these six files:
  `Source/Shieldbreak/Test/ShieldbreakSelfTest.cpp` (+7), `ShieldbreakSelfTest.h` (+2),
  `ShieldbreakViewCapture.cpp` (new), `Tools/CaptureViewFrameTime.ps1`, `Tools/validate_view_capture.py`,
  `Tools/tests/test_validate_view_capture.py`;
- the four new files are the same blobs in both commits;
- `diff 0a1d3f7 407bbd5` equals `diff c6e0009 c19d182`, ignoring the `index` lines. So the only difference
  between the two benchmark builds is the product change;
- view 11 is `AddView("11_hero_breach", (-700, 2500, 820), (1200, 3600, 1050))` at line 4130 in both. c19d182
  changes view 22 and adds view 30. It does not change view 11.

## What the instrumentation does

`-SBViewCapture=<view>` is a self-test mode that starts after the existing `-SBShots` view table is built. It
does not take the shot tour. The steps run in this order:

1. The existing Settle, front-end and arena checks run, then "No bots" (bots 0, HUD off with `-SBCleanShots`,
   9 s). These are unchanged and identical on both SHAs.
2. `View capture 11_hero_breach`:
   - Several conditions are checked first. If any fails, the run FAILs and **no CSV is taken**:
     - the view must be in the table (no fallback to another view or to the spawn view);
     - `-SBViewFrom`/`-SBViewAt` must be given;
     - the table transform must equal `FTransform((At-From).Rotation(), From)` within 0.01 cm and 0.001°;
     - the CSV profiler must be compiled in.
   - The camera actor is placed on the pin and becomes the view target. The ceiling is shown, as the `-SBShots`
     loop does for non-overhead views. Then `SetBotCount(-SBCaptureBots)` is called.
   - The **hold check runs every frame from 0.5 s on**. The view target must be that camera. The camera actor
     must be on the pin within 0.01 cm and 0.001°. The camera manager's final POV must be within 0.1 cm and
     0.01°.
   - **Warmup** (`-SBCaptureWarmup`, default 30 s): any frame off the pin FAILs and aborts before the CSV. A
     screenshot `keel_<tag>_capture_11_hero_breach.png` is taken at 2.5 s as visual proof, well before the CSV.
   - **CSV**: `BeginCapture(-SBCaptureFrames, default 9000)` to `Saved/Profiling/CSV/ViewCapture_keel_<tag>_11_hero_breach_<time>.csv`.
     Before the capture, CSV metadata is set: `SBInstrumentation`, `SBView`, `SBViewLoc`, `SBViewRot`, `SBBots`,
     `SBWarmupSeconds`, `SBFrames`. Each captured frame records the custom columns `SBViewHold` (1/0),
     `SBViewErrMm`, `SBBotControllers` and `SBBotsAlive`. Events `SBViewHoldStart` (first frame) and
     `SBViewHoldBroken <why>` (any bad frame) are also written.
   - **Report** `Saved/Logs/SelfTest-ViewCapture.txt` has machine-readable `INFO  viewcapture …` lines:
     - pin, transform and FOV;
     - `t.MaxFPS`, `r.VSync` and `r.ScreenPercentage`;
     - planned bots, warmup and frames;
     - bots at capture start (game mode count, controllers, alive);
     - the **sampled interval**: GFrameCounter start and end, wall seconds and CSV path;
     - hold frames, bad frames, max error and the first bad reason;
     - bot controllers and alive bots (min..max) during the capture;
     - eight `View capture:` PASS/FAIL checks.

The bot count is proven by controllers, not by living pawns, because bots die and respawn. Alive bots are
reported as a range. The default is 0 bots, which matches the `-SBShots` fixed-view FPS fixture: nothing moves
through the frame. Use `-Bots 4` for a four-bot variant, and use the same value for both SHAs.

## Reproducible QA invocation

QA steps for each SHA, in its own tree, after the shared desktop claim:

1. Get the instrumented tree from the shared repo with `git.exe`. Use a new worktree, then run a local
   `git lfs checkout` (no fetch):

   ```
   git.exe -C <shared repo> worktree add <...>\Shieldbreak-qa-v11-base 0a1d3f787620fbbb87a150a78a8de89e9a3b8570
   git.exe -C <...>\Shieldbreak-qa-v11-base lfs checkout
   ```

   For the candidate, use `407bbd5bc2a4763772fb143bf0c508361e1e1646`. Alternatively, apply the same
   instrumentation commit onto any other product SHA. The patch-id must still be `2db05c1b…`.
2. Run `Tools\BuildEditor.bat`. This build is needed because the instrumentation is C++.
3. Capture:

   ```
   powershell -ExecutionPolicy Bypass -File Tools\CaptureViewFrameTime.ps1 -Tag c6e0009-base -ProductSha c6e00098aa9190eed810af370fd578d02e652736
   powershell -ExecutionPolicy Bypass -File Tools\CaptureViewFrameTime.ps1 -Tag c19d182-cand -ProductSha c19d1828ad935da34aa15394631809b7a7b493a0
   ```

   Alternate base and candidate for each pair (base, candidate, base, candidate, …).

   Before launching, the driver:
   - checks that the product is an ancestor of HEAD;
   - checks that the non-docs delta is exactly the six instrumentation files;
   - checks that the tree is clean (Source, Config, Tools, Content);
   - prints the patch-id, the DLL timestamp and the exact command line.

   `-DryRun` stops at this point. The command line the script builds is shown below. It was read from the
   script, not printed by a run:

   ```
   UnrealEditor.exe "<tree>\Shieldbreak.uproject" "/Engine/Maps/Entry?Map=Keel?Mode=Slayer" -game -windowed -ResX=1280 -ResY=720
     -unattended -NoSplash -log -abslog="<tree>\Saved\Logs\ViewCapture-<tag>.log" -SBSelfTest -SBShots -SBHeroShots
     -SBCleanShots -SBNoHelp -SBShotTag=<tag> -SBViewCapture=11_hero_breach -SBViewFrom=-700/2500/820
     -SBViewAt=1200/3600/1050 -SBCaptureBots=0 -SBCaptureWarmup=30 -SBCaptureFrames=9000 -RenderOffscreen
   ```

   A real run then:
   - waits up to `-TimeoutSeconds` (900) and kills the editor on timeout;
   - renames the report to `Saved\Logs\ViewCapture-<tag>.txt`;
   - validates it with Unreal's bundled Python. The JSON goes to `Saved\Logs\ViewCapture-<tag>.json`.

   The exit code is non-zero on any failure. The editor exits 0 even when checks FAIL, so use the driver's exit
   code, not the editor's.
4. Compare:

   ```
   "<UE>\Engine\Binaries\ThirdParty\Python3\Win64\python.exe" -I Tools\validate_view_capture.py compare <base>.json <cand>.json
   ```

   The comparison is refused unless both runs validated and every method field matches: instrumentation version
   and patch-id, map, view, location, rotation, FOV, bots, frames, warmup, `t.MaxFPS`, VSync,
   `r.ScreenPercentage`, clean shots, resolution, RHI, GPU and driver, CPU, device profile, config and engine
   build. It is also refused if both runs name the same product SHA. The output is median, p95, p99, mean and
   max FrameTime, median FPS, and the GameThread, RenderThread and GPU medians with deltas.

The CSV contains only held frames after the warmup. Statistics therefore use every row and do not drop the
first 30 s, unlike the earlier four-bot spawn method.

## What the validator rejects (offline tests)

`Tools/tests/test_validate_view_capture.py` has 34 tests and uses synthetic report/CSV pairs in the formats
above. It passes under WSL Python 3.14 (`evidence/tests_wsl_python3.14.txt`) and under Unreal's bundled Python
3.11.8 on Windows (`evidence/tests_ue_python3.11.txt`). The tests cover:

- **Wrong camera:**
  - wrong location or rotation in the report;
  - fallback view name (`3_spawn`);
  - wrong CSV `sbview` or rotation metadata;
  - a pin that does not match the expected view (`--from=`/`--at=` for the old view 22);
  - SBViewHold 0 rows with an `SBViewHoldBroken` event;
  - a game-reported fallback;
  - a warmup break;
  - a `View capture:` FAIL line.
- **Missing camera metadata:**
  - CSV without `sbview`, `sbviewloc` or `sbviewrot`;
  - CSV without an `SBViewHold` column;
  - report without pin or transform lines;
  - report without an interval;
  - an interior row without a hold sample;
  - no `SBViewHoldStart` event;
  - missing CSV;
  - an unknown view without a pin.
- **Counts and interval:**
  - wrong bot controllers in the CSV or the plan;
  - a short CSV;
  - FrameTime sum against the report interval off by more than 5%;
  - a frame-counter mismatch;
  - a command line without the capture flags;
  - the wrong instrumentation version.
- **Compare:**
  - same method gives a delta;
  - a method difference (GPU driver) is refused;
  - the same product SHA is refused;
  - an invalid run is refused.

Two checks ran against real UE 5.8 CSVs from QA's earlier spawn captures:

- `evidence/real_csv_parser_reproduces_qa_medians.txt`: the parser and percentile reproduce QA's published
  medians exactly (6.7602, 7.0220, 6.7593 ms, after the same 30 s drop). The CSV layout handling is therefore
  right: partial first header, header row at the end, metadata row.
- `evidence/real_csv_without_instrumentation_rejected.txt`: a real run-19 spawn CSV fails validation for missing
  camera metadata, missing hold and bot columns, and a missing hold-start event, as it should.

Portability fix found by the test run: Python ≤ 3.13 argparse reads `--from -700/…` as a missing value. The
driver and documentation use `--from=…`.

## Not verified / open

- **Not compiled.** `ShieldbreakViewCapture.cpp` was written against the UE 5.8 headers. The API used:
  - `FCsvProfiler::Get/BeginCapture/IsCapturing/IsWritingFile/IsEndCapturePending/GetOutputFilename/SetMetadata/RecordCustomStat`;
  - `CSV_EVENT_GLOBAL`;
  - `APlayerCameraManager::GetCameraLocation/GetCameraRotation`;
  - `FString::IsNumeric`;
  - `FRotator::GetManhattanDistance`.

  QA's build is the first compile. Expect possible warning fixes.
- **The PowerShell driver was not executed.** Headless `powershell.exe` is blocked in this agent run, so even
  `-DryRun` did not run. Its git logic was emulated with `git.exe` in `verify_instrumentation.sh`. Run `-DryRun`
  first on the desktop.
- Edge tolerances (not calibrated on the desktop):
  - up to 1 CSV row at each end may lack a custom stat;
  - the game-thread frame count may be N or N+1.

  The CSV row count must be exactly N. If a first real run shows a different boundary behaviour, adjust
  `EDGE_ROWS`/`FRAME_SLACK` in the validator. Do not relax the hold check.
- `-RenderOffscreen` is the default, to match the earlier performance runs. Use `-OnScreen` if the 2.5 s proof
  screenshot is blank offscreen. The validator does not depend on the PNG.
- No frame-time numbers exist yet for view 11. This change only supplies the method.
