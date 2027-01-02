# Keel FPS benchmarking and shot-comparison workflow

**UNCOMPILED AND UNTESTED in Unreal.** The cloud checks used synthetic profiles and simulated launches.
On the desktop, check the VS 2022 toolchain, LFS content and local Keel packs first. From the checkout
root in Command Prompt, run each step separately. These commands limit build parallelism even on a
checkout where the batch wrappers omit the limit.

```bat
set "UE=%USERPROFILE%\Epic Games\UE_5.8\Engine"
call "%UE%\Build\BatchFiles\Build.bat" ShieldbreakEditor Win64 Development -Project="%CD%\Shieldbreak.uproject" -WaitMutex -NoHotReload -MaxParallelActions=2
start "" /wait "%UE%\Binaries\Win64\UnrealEditor.exe" "%CD%\Shieldbreak.uproject" -game -windowed -ResX=1280 -ResY=720 -log -SBSelfTest
```

Check the new `RESULT` in `Saved\Logs\SelfTest.txt` before measuring. Run a Keel tour with
`"/Engine/Maps/Entry?Map=Keel?Mode=Slayer"` after the project argument and check `SelfTest-Keel.txt`.

This guide covers trustworthy Keel FPS measurement (`Tools/MeasureKeelWindows.ps1` + UE CSV profiler), noisy-run
diagnostics, optional white/black armour-visibility views, and before/after screenshot triage (`Tools/CompareShots.ps1`
and `Tools/contact_sheet.ps1`).

## 1. What `ShieldbreakSelfTest` captures on Keel

Running Keel with `-SBSelfTest -SBShots -SBHeroShots -SBCleanShots` captures:

1. All existing Keel map and hero views, ending on `3_spawn` (unchanged camera and shot names).
2. **20-second fixed-view FPS window** (`INFO  fixed-view FPS <val> over <sec> s` — exact format preserved for existing parsers).
3. **UE CSV profiler capture** (`csvprofile start` / `csvprofile stop` around the 20 s Keel fixed-view window):
   - Requests a per-frame `.csv` in `Saved\Profiling\CSV\`. Check the real 5.8.4 header and flush time on the desktop.
     The parser needs `FrameTime` in ms. It reads `GameThreadTime`, `RenderThreadTime` and `GPUTime` when available.
     Blank columns mean unavailable timings. The [UE 5.8 console reference](https://dev.epicgames.com/documentation/unreal-engine/unreal-engine-console-commands-reference?application_version=5.8)
     lists `CsvProfile`. The self-test records the requests, and the script checks the resulting file.
   - Enabled automatically on Keel fixed-view runs (no `Build.cs` changes). Opt out with `-SBNoCsvProfile`.
   - The following `ProfileGPU` step waits two seconds. Confirm the file is complete before relying on the values.
4. **Optional armour-visibility views** (`-SBArmorShots` or `-SBArmourShots`):
   - Runs *after* the 20 s FPS and `ProfileGPU` steps so spawned soldiers never perturb the fixed-view FPS benchmark or
     change existing shot names.
   - The self-test checks the camera, both full-body suits, team materials and team assignments. The measurement
     script requires all three tagged PNGs with `-ArmorShots`. Inspect white (legacy ID 0) and black (ID 1)
     armour and amber details by eye with the normal soldier settings.

| View | Zone | Purpose |
|---|---|---|
| `37_armor_deck` | Approach deck (mid-lit) | Baseline white vs black silhouette and visor contrast |
| `38_armor_trench` | Lower trench under pod (shaded) | Black-armour readability in darker areas |
| `39_armor_bridge` | Bridge interior near lamps/windows (bright) | White-armour clipping and highlight readability |

## 2. Running `Tools/MeasureKeelWindows.ps1`

```powershell
powershell -ExecutionPolicy Bypass -File Tools\MeasureKeelWindows.ps1 -Mode <Windows|Bisect|Pass2|Pass3|Pass3Bots|FpsPass3|FpsPass3Parts|Bots> [-Runs 3] [-ArmorShots] [-SpaceShots]
```

| Mode | Resolution | Cases measured |
|---|---|---|
| `Windows` | 1920x1080 | `default`, `photo` (`-SBKeelPhotoSpace`), `painted` (`-SBKeelPaintedSpace`), `off` (`-SBKeelSpaceOff`) |
| `Bisect` | 1920x1080 | `default`, `notrim` (`-SBNoKeelFpsTrim`), `prior` (`-SBNoKeelRoughFix`), `both`, `oldlamps`, `nopass2` (`-SBNoKeelPass2`) |
| `Pass2` | 1920x1080 | `pass2` (default / Pass 2 enabled) vs `nopass2` (`-SBNoKeelPass2`) |
| `Pass3` | 1920x1080 | `nopass3` (`-SBNoKeelPass3`) vs `pass3` (default), [visual comparison](KEEL_VISUAL_PASS3.md) |
| `Pass3Bots` | 1280x720 | Same visual comparison with four bots in `Bot match sanity` |
| `FpsPass3` | 1920x1080 | `pass3` (default) vs `nopass3` (`-SBNoKeelFpsPass3`) |
| `FpsPass3Parts` | 1920x1080 | The two above, `glass` (only pass 3's three settings), and the unshipped candidates `tsr` and `sky` ([details](KEEL_FPS_RECOVERY.md#fps-pass-3-2027-01-01)) |
| `Bots` | 1280x720 | `default` (`Bot match sanity`, 4 bots) |

Keep the `Fixture` and `Flags` columns when comparing runs. The visual and FPS modes both use the
label `nopass3` for different switches. The FPS modes require log entries for all three renderer
settings on enabled runs. Check the logged before and after values to see which actually changed.

Each batch writes to `Saved\Logs\Keel-<Mode>-<timestamp>\`:

- `<tag>.txt`: Self-test report (`fixed-view FPS`, `Keel windows`, `RESULT`).
- `<tag>.log`: Full engine log (including `ProfileGPU` tree).
- `<tag>.csv` holds the profiler capture when exactly one CSV was created or updated. Bots use the self-test average only.
- `runs.csv`: Per-run metrics (`FPS`, `CsvAvgFPS`, `Low1PctFPS`, `P99Ms`, `WorstMs`, `GameMs`, `RenderMs`, `GpuMs`, `CsvFrames`, `PreCpuPct`, `BgCpuAvgPct`, `BgCpuPeakPct`, `TopBgProc`, `Noisy`, `NoiseFlags`).
- `medians.csv`: Per-case medians (`Median`, `CleanMedian`, `Low1PctMed`, `WorstMsMed`, `GameMs`, `RenderMs`, `GpuMs`, `NoisyRuns`, `Notes`).

## 3. Noisy-run flags

`MeasureKeelWindows.ps1` samples Windows CPU activity before launch (1.5 s baseline) and polls non-Unreal background CPU
usage every 2 s during each run. **Noisy runs are flagged clearly in `runs.csv`, `medians.csv`, and the console summary
without aborting the batch.**

| Flag | Trigger | Meaning |
|---|---|---|
| `high-pre-cpu` | Pre-run total CPU >= 15% | Desktop was not idle before Unreal launched |
| `bg-cpu-load` | Non-Unreal CPU avg >= 12% or peak >= 25% | Background app (named in `TopBgProc`) competed with Unreal |
| `shader-compile` | `ShaderCompileWorker` accrued CPU time during sampling | Possible competition during startup or measurement. Repeat after warmup. |
| `csv-missing`, `csv-ambiguous`, `csv-unreadable` | Zero or multiple candidate files, or no usable frame times | Inspect the profiler output and rerun. |
| `csv-window-mismatch` | CSV duration or frame count differs from the reported window by over 5% | Check for a partial or unrelated capture. |
| `frame-hitch` | `WorstMs >= 50 ms` or `> 2.5x AvgFrameMs` | Single-frame stall occurred during the 20 s window |
| `high-spread` | `(MaxFPS - MinFPS) / Median > 5%` across runs | High run-to-run variance for that case |

The 5% check allows for capture boundaries and rounded FPS and duration. A flagged capture still contributes
its self-test FPS to `Median`. Only unflagged runs contribute to `CleanMedian`. Frame-time medians use all
valid profiles, including those with hitches. P99 uses nearest rank. The 1% low is 1000 divided by the
average duration in ms of the slowest 1% of frames. Repeat noisy pairs before accepting a result.

## 4. Pass 2 A/B workflow (`-SBNoKeelPass2`)

1. **Close heavy desktop apps** (browsers, capture tools, updates) and ensure the latest editor build succeeded.
2. **Run the interleaved 3-round Pass 2 A/B** (add `-ArmorShots` to also check white/black soldier readability):
   ```powershell
   powershell -ExecutionPolicy Bypass -File Tools\MeasureKeelWindows.ps1 -Mode Pass2 -ArmorShots
   ```
   - `pass2` runs with Pass 2 enabled (no toggle flag).
   - `nopass2` runs with `-SBNoKeelPass2` (Pass 2 disabled).
   - Alternating `pass2` and `nopass2` across 3 rounds reduces thermal/background drift bias.
3. **Check FPS & frame-time medians** in `Saved\Logs\Keel-Pass2-<timestamp>\medians.csv`:
   - Confirm `NoisyRuns` is `0/3` (or re-run if `shader-compile` / `bg-cpu-load` hit multiple runs).
   - Verify `pass2` does not regress `Median`, `Low1PctMed`, or `GpuMs` versus `nopass2`.
   - The 78.1 FPS recovery target applies to the 1080p spawn view. Keep profiling identical on both sides.
     For a comparison with older unprofiled runs, repeat both launches directly with `-SBNoCsvProfile`.
     Record the separate `-SBFPShots` first-person result and [four-bot pairs](KEEL_VISUAL_PASS2.md#paired-desktop-check)
     independently. Use fresh baselines because all these timers now preserve the platform clock's precision.
4. **Build the before/after comparison sheet & clipped-white triage** using the tags from run 1 (check the `Tag` column in `runs.csv`, e.g., `nopass211230150012` vs `pass211230150230`):
   ```powershell
   powershell -ExecutionPolicy Bypass -File Tools\CompareShots.ps1 `
     -Src Saved\Screenshots\Shots `
     -BeforeTag <nopass2_tag> `
     -AfterTag <pass2_tag> `
     -Out docs\playtests\keel_pass2_ab
   ```
   Or compare two separate folders. If several runs contain the same view, also supply the tags.
   ```powershell
   powershell -ExecutionPolicy Bypass -File Tools\CompareShots.ps1 `
     -BeforeDir <before_folder> `
     -AfterDir <after_folder> `
     -Out docs\playtests\keel_pass2_ab
   ```
   This writes:
   - `compare_<before>_vs_<after>.jpg`: side-by-side contact sheet ordered by view number, with per-view clip % and luma.
   - `comparison_report.txt`: paired count, any views missing in before or after, and flagged views.
   - `comparison_triage.csv`: per-view clipped-white %, pure-white %, mean luma, deltas, and status.
5. **Single-folder contact sheet with optional triage**:
   ```powershell
   powershell -ExecutionPolicy Bypass -File Tools\contact_sheet.ps1 `
     -Src Saved\Screenshots\Shots `
     -Filter "keel_<tag>_*.png" `
     -Out docs\playtests\keel_pass2_ab\sheet.jpg `
     -Cols 3 -ClipTriage
   ```

> **Triage caveat:** Clipped-white pixel % (`RGB >= 250` on 8-bit PNGs, warning at `>= 2.0%` or `>= +0.5%` delta) is a
> lightweight **sRGB PNG triage signal, not true HDR luminance measurement**. Because UE tonemaps and encodes screenshots
> to 8-bit sRGB, use these numbers to spot gross exposure regressions or blown-out highlights quickly, then inspect the
> paired frames (especially `37_armor_deck`, `38_armor_trench`, and `39_armor_bridge`) visually.
