# Self-test aggregate FPS: clock and frame precision (2026-12-12, offline only)

Kanban t_f92e0c3f. Branch `engine/fixed-view-clock` from main `73a39b044a04f2c6bbe24acbae6895257d43a345`.
Measurement fix only: no gameplay, camera, observer, renderer, asset, threshold or workload change. No Unreal run.

## Defect

Four self-test FPS reports stored the window start in the shared scratch floats
(`Value0 = static_cast<float>(GFrameCounter)`, `Value1 = static_cast<float>(FPlatformTime::Seconds())`).
On Windows `FPlatformTime::Seconds()` starts at 2^24 s (`WindowsPlatformTime.h`, `GetSecondsTimeOffset()` returns
16777216.0), where a float steps 2 s, so a 20.000-20.006 s window printed anywhere from about 19 to 21 s and the FPS
moved with it. Frame IDs above 2^24 also lose whole frames in a float. The bot match also did the end-side
subtraction in float.

Affected sites (all in `Source/Shieldbreak/Test/ShieldbreakSelfTest.cpp`):

| Site | Step | Window | Line printed (unchanged) |
|---|---|---|---|
| bot | `Bot match sanity (75 s)` | 75 s | `INFO  average %.1f FPS over %.0f real seconds with 4 bots` |
| look | `GunLook FPS <what>` (LookFPS) | 10 s | `INFO  %s: %.1f FPS over %.1f s` |
| fixed | `Fixed-view FPS (20 s)` (spawn view) | 20 s | `INFO  fixed-view FPS %.1f over %.1f s` |
| fp | `First-person fixed-view FPS (20 s)` | 20 s | `INFO  fixed-view FPS %.1f over %.1f s (first person, no bots)` |

## Fix

New dedicated members in `ShieldbreakSelfTest.h`: `uint64 FpsStartFrame` and `double FpsStartSeconds`. The four sites
record the start there and compute `FPlatformTime::Seconds() - FpsStartSeconds` and
`static_cast<double>(GFrameCounter - FpsStartFrame)` (integer frame delta, then double). The bot match keeps its
`Max(1, seconds)` guard (now `FMath::Max(1.0, RealSeconds)`). `Value0`/`Value1` stay float and untouched for every
other step; none of the following steps read the values these steps used to leave there (checked by grep).
Labels, format strings, `Elapsed` boundaries (10/20/75 s), step timeouts and workloads are unchanged.

## Offline regression (`harness/`)

`cut_sites.py` cuts, by text anchor, the header's own declarations of `Value0`/`Value1`/`FpsStart*` and, for each of
the four sites, the Begin assignments that read `GFrameCounter`/`FPlatformTime::Seconds()` plus the report statements
through the FPS `Lines.Add(...)`. It exits 3 if a site, anchor or statement is missing. `harness.cpp` compiles those
statements verbatim against minimal stubs (printf-checked `FString::Printf`, fake clock and frame counter) and checks
the exact printed line against one computed in long double from the true elapsed time and frame count.

Matrix per site: 5 clocks (1.25 s control; 2^24; 2^24+0.75 = lead's case; 2^24+1 h+0.37; 2^24+30 d+0.999) x
3 start frames (1000 control; 2^24+1; 123456789) x 3 window overshoots (+0, +0.0031, +0.0167 s past 10/20/75 s) x
2 rates (110, 154.4 FPS) = 90 cases, 360 total, 24 of them ordinary controls (small clock and small frame ID).

Commands (from the worktree root; each step bounded by `timeout` 60-120 s):

```
git show 73a39b0:Source/Shieldbreak/Test/ShieldbreakSelfTest.h   > $TMPDIR/fpsprec2/old/ShieldbreakSelfTest.h
git show 73a39b0:Source/Shieldbreak/Test/ShieldbreakSelfTest.cpp > $TMPDIR/fpsprec2/old/ShieldbreakSelfTest.cpp
bash docs/playtests/2026-12-12_fps_precision/harness/run.sh old-73a39b0 $TMPDIR/fpsprec2/old/ShieldbreakSelfTest.h $TMPDIR/fpsprec2/old/ShieldbreakSelfTest.cpp $TMPDIR/fpsprec2/oldgen
bash docs/playtests/2026-12-12_fps_precision/harness/run.sh new-worktree Source/Shieldbreak/Test/ShieldbreakSelfTest.h Source/Shieldbreak/Test/ShieldbreakSelfTest.cpp $TMPDIR/fpsprec2/newgen
git diff --check
```

Results (g++ 15.2, `-std=c++20 -Wall -Wextra -Wshadow -Wconversion -Werror=format`):

| Source | Exit | Matches | Controls | Fails bot / look / fixed / fp | Compile warnings |
|---|---|---|---|---|---|
| old 73a39b0 | 1 | 94/360 | 24/24 | 76 / 66 / 62 / 62 | 3 (`uint64` to `float` in look/fixed/fp) |
| new | 0 | 360/360 | 24/24 | 0 / 0 / 0 / 0 | 0 |

Old failures by input: every case at 2^24+0.75, +1 h and +30 d fails (72/72 each); at exactly 2^24 6-14/24 fail
(only when the end time or the frame ID falls between floats); with the small control clock only high frame IDs fail
(2^24+1: 6/24, 123456789: 12/24, e.g. bot `154.3` vs `154.4`).

Examples, old -> new:

- fixed, lead's case (start 2^24+0.75, 2200 frames in 20.000 s): `fixed-view FPS 106.0 over 20.8 s` -> `110.0 over 20.0 s`
- bot, same clock, 75.000 s at 110 FPS: `average 108.6 FPS over 76 real seconds` -> `110.0 ... over 75`
- look, 2^24+30 d, 10.0167 s at 154.4 FPS: `140.4 FPS over 11.0 s` -> `154.4 FPS over 10.0 s`

`git diff --check`: clean.

## Limitations

- Offline model of the cut statements with stubbed UE types; not compiled by UBT/MSVC and not run in Unreal. A
  desktop build and one self-test pass are still needed to confirm it compiles and the lines print. Expected first
  run: windows read 10.0/20.0/75 s, not 19-21 s.
- Historical FPS figures in COORDINATION.md and archived logs were printed with the old arithmetic and are not
  corrected; compare new figures only with new figures (or log-reconstructed means, as in t_7460ac58).
- `ShieldbreakImpactFXShots.cpp` "Firing FPS (20 s)" has the same float pattern and was left alone (out of this
  card's four sites).
- This does not clear any movement, art, grip or integration hold.

## Rollback

`git revert <fix commit>` (or drop the branch); the change is self-contained to the two self-test files plus this
folder.
