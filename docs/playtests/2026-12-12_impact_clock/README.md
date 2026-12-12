# ImpactShots "Firing FPS (20 s)": clock and frame precision (2026-12-12, offline only)

Kanban t_f0e42e83. Branch `engine/impact-clock` from `86c75799675981dc1907392282fe7f7ce43ec7cf` (which carries the
four-report fix `bebdf3c` of t_f92e0c3f). Measurement fix only: no simulation, effect, workload, timing, threshold,
output-format or other-report change. No Unreal run, no UBT/MSVC build.

## Defect

`-SBImpactShots`, step `Firing FPS (20 s)` (`Source/Shieldbreak/Test/ShieldbreakImpactFXShots.cpp`, was lines 205-215)
stored the window start in the shared float scratch: `Value0 = static_cast<float>(GFrameCounter)`,
`Value1 = static_cast<float>(FPlatformTime::Seconds())`, and printed `(GFrameCounter - Value0) / Seconds`. On Windows
`FPlatformTime::Seconds()` starts at 2^24 s, where a float steps 1-2 s, so the 20 s window printed 19.7-21 s and the FPS
moved with it. The frame difference was also done in float (`uint64 - float` converts the counter to float): frame IDs
past 2^24 lose frames, and at 2^40 the difference collapses to 0.

## Fix

The same pattern as the other four reports: use the existing header members `uint64 FpsStartFrame` / `double
FpsStartSeconds` (added in `bebdf3c`, no header change here):

```
FpsStartFrame = GFrameCounter;
FpsStartSeconds = FPlatformTime::Seconds();
...
const double Seconds = FPlatformTime::Seconds() - FpsStartSeconds;
... static_cast<double>(GFrameCounter - FpsStartFrame) / Seconds ...
```

4 lines changed in one file. Step label, format string `INFO  firing FPS %.1f over %.1f s (sb.ImpactFX %d)`, the
20 s boundary, the 25 s timeout, the 0.5 s trigger cadence, `LogFX("after firing")` and the `sb.ImpactFX` lookup are
unchanged. `Firing FPS` is the last ImpactShots step, so nothing later read the `Value0`/`Value1` it used to leave; the
`Value0 = 0.f` in `Face a wall` is untouched.

## Offline regression (`harness/`)

`cut_impact.py` cuts, by the anchor `TEXT("Firing FPS (20 s)")`, the header's own `Value0`/`Value1`/`FpsStart*`
declarations, the two Begin assignments that read `GFrameCounter`/`FPlatformTime::Seconds()`, and the report from
`const double Seconds =` through the FPS `Lines.Add(...)`. It exits 3 if the anchor, step end, assignments or report are
missing. `harness.cpp` compiles those statements verbatim against stubs (printf-checked `FString::Printf`, fake clock,
frame counter, `IConsoleManager` with `sb.ImpactFX` = 1, 0 or unregistered) and checks the exact printed line against
one computed in long double from the true elapsed time and frame count, plus exactly one cvar lookup.

Matrix: 7 clocks (controls 1.25 s and 4321.0625 s; 2^24-0.3; 2^24; 2^24+0.75 = lead's case; 2^24+1 h+0.37;
2^24+30 d+0.999) x 4 start frames (1000 control; 2^24+1; 123456789; 2^40+3) x 3 overshoots past 20 s (+0, +0.0031,
+0.0167) x 2 rates (110, 154.4 FPS) x 3 cvar states = 504 cases, 36 ordinary controls (small clock and frame 1000).

Commands (worktree root; `O=$TMPDIR/impclk1`, a new directory):

```
git show 86c7579:Source/Shieldbreak/Test/ShieldbreakSelfTest.h          > $O/old/ShieldbreakSelfTest.h
git show 86c7579:Source/Shieldbreak/Test/ShieldbreakImpactFXShots.cpp   > $O/old/ShieldbreakImpactFXShots.cpp
bash docs/playtests/2026-12-12_impact_clock/harness/run.sh old-86c7579 $O/old/ShieldbreakSelfTest.h $O/old/ShieldbreakImpactFXShots.cpp $O/oldgen
bash docs/playtests/2026-12-12_impact_clock/harness/run.sh new-worktree Source/Shieldbreak/Test/ShieldbreakSelfTest.h Source/Shieldbreak/Test/ShieldbreakImpactFXShots.cpp $O/newgen
bash docs/playtests/2026-12-12_fps_precision/harness/run.sh four-report-worktree Source/Shieldbreak/Test/ShieldbreakSelfTest.h Source/Shieldbreak/Test/ShieldbreakSelfTest.cpp $O/fourgen
git diff --check
```

Results (g++ 15.2, `-std=c++20 -Wall -Wextra -Wshadow -Wconversion -Werror=format`):

| Run | Exit | Matches | Controls | Compile warnings |
|---|---|---|---|---|
| ImpactFX, old 86c7579 | 1 | 126/504 | 36/36 | 1 (`uint64` to `float` in the FPS expression) |
| ImpactFX, new | 0 | 504/504 | 36/36 | 0 |
| Existing four-report harness, new tree | 0 | 360/360 | 24/24 | 0 |

`git diff --check`: clean. No tie skips.

Old failures by input (18 cases each cell): every clock at 2^24-0.3, 2^24+0.75, +1 h and +30 d fails 18/18 for every
start frame; at exactly 2^24 and with the two small control clocks, frame 1000 passes 18/18, 2^24+1 and 123456789 fail
6/18 (FPS off by 0.1), and 2^40+3 fails 18/18 (FPS 0.0).

Examples, old -> new:

- lead's case, 2^24+0.75, 2200 frames in 20.000 s: `firing FPS 106.0 over 20.8 s (sb.ImpactFX 1)` -> `110.0 over 20.0 s`
- 2^24-0.3, 154.4 FPS, 20.0167 s: `156.8 over 19.7 s (sb.ImpactFX 0)` -> `154.4 over 20.0 s`
- 2^24+30 d+0.999, frame 123456789, cvar missing: `104.8 over 21.0 s (sb.ImpactFX -1)` -> `110.0 over 20.0 s`
- small clock, frame 2^24+1, 20.0167 s: `110.1` -> `110.0`; frame 2^40+3: `0.0` -> `154.4`

## Limitations

- Offline model of the cut statements with stubbed UE types; not compiled by UBT/MSVC and not run in Unreal.
  Independent QA and an exact-head Windows build plus one `-SBImpactShots` run are still required. Expected: the
  firing window reads 20.0 s, not 19-21 s.
- Past `-SBImpactShots` firing-FPS figures (including sb.ImpactFX on/off comparisons) were printed with the old
  arithmetic; compare new figures only with new figures.
- Does not clear any movement, art, grip or integration hold.

## Rollback

`git revert <fix commit>` (or drop the branch). The change is one file plus this folder.
