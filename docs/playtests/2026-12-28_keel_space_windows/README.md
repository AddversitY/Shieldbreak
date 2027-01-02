# Keel window comparison · desktop shot sheet

**Pending.** Fill in from the integrated build on DESKTOP-888HMR5. Leave D1–D3 to Vincent.
Use [the finish plan](../../KEEL_FINISH_PLAN.md#35-desktop-verification--the-single-batch-run-by-the-desktop-session-not-the-coders)
and [December 23 cameras and results](../2026-12-23_keel_beauty/README.md).

| Commit | Date | GPU / driver | Desktop load | Editor build | Full self-test / S1 | Import result |
|---|---|---|---|---|---|---|
| | | | | | | |

## Desktop order

After Vincent approves the batch, confirm VS 2022 works, sync main, check out the integrated change
and push the desktop claim in COORDINATION. Preserve local settings and fx1run. Run sequentially from
the project root in Command Prompt. Use the desktop build limit `-MaxParallelActions=2` for both builds.
Stop on errors and inspect the logs before continuing.

```bat
git lfs pull
powershell -ExecutionPolicy Bypass -File Tools\DownloadSpacePhotos.ps1
Tools\MakeKeelPhotoSpace.bat
type Saved\Logs\KeelPhotoSpace.txt
Tools\BuildEditor.bat
Tools\SelfTest.bat
```

Require a fresh `RESULT OK`. Check the generator and engine logs for import, fallback or shader errors.
Check the rendered desktop formats and full mip sizes independently of the generator estimate.
Stop for an LDR or uncompressed star map, absent mips or a total over 80 MiB.
Record all three sizes in COORDINATION. Keep downloaded source photos and unrelated import changes out of the patch.

| Texture | Expected | Imported dimensions | Desktop format | Full mips (MiB) |
|---|---|---|---|---|
| Stars | Linear HDR, BC6H, max 8192 | | | |
| Planet | sRGB, max 4096. The 3601×1801 source is stretched to a power of two, expect 4096×2048 | | | |
| Moon | sRGB, max 4096 | | | |
| Total | ≤ 80 MiB | | | |

## Performance

```bat
powershell -ExecutionPolicy Bypass -File Tools\MeasureKeelWindows.ps1
powershell -ExecutionPolicy Bypass -File Tools\MeasureKeelWindows.ps1 -Mode Bots
```

Each invocation runs three rounds, alternating selections within each fixed-view round. Preserve
`runs.csv`, `medians.csv`, tagged reports and the default and photo ProfileGPU logs from
`Saved\Logs\Keel-<mode>-<timestamp>\` here. Confirm the selected material in each engine log and frame.
Discard measurements that show a fallback or the wrong resolution. Compare GPU frame, Lumen reflections
and scene lighting with the December 23 capture (12.93–13.05 ms frame).

| Keel Slayer fixture | Selection | FPS 1 | FPS 2 | FPS 3 | Median | ProfileGPU / notes |
|---|---|---|---|---|---|---|
| Fixed 1920×1080 | Default | | | | | |
| Fixed 1920×1080 | `-SBKeelPhotoSpace` | | | | | |
| Fixed 1920×1080 | `-SBKeelPaintedSpace` | | | | | |
| Fixed 1920×1080 | `-SBKeelSpaceOff` | | | | | |
| Four bots 1280×720 | Default | | | | | |

PhotoSpace must reach **78.1 FPS** and stay within 1 FPS of default or faster. Compare the four-bot
median with 124.0 / 127.6 on the same fixture. Report regressions for the §1.3 fallback decision.
For the separate [trim](../../KEEL_FPS_RECOVERY.md) and [rough spots](../../KEEL_VISUAL_TOUCHUPS.md)
comparison, `-Mode Bisect` measures the default, each disable flag alone, both together and
`-SBKeelOldLamps` alone at 1080p. Keep those results separate from the window comparison.

## Engine shots

Use matching cameras and locked exposure −4.1. Start with `PlanetScale=1.0` and `NebulaGain=0.0`.
After timing, take the window stills (cameras: [KEEL_SPACE_WINDOWS](../../KEEL_SPACE_WINDOWS.md)) in three runs:

```bat
set "UE=%USERPROFILE%\Epic Games\UE_5.8\Engine\Binaries\Win64\UnrealEditor.exe"
set "KEEL="%CD%\Shieldbreak.uproject" "/Engine/Maps/Entry?Map=Keel?Mode=Slayer" -game -windowed -ResX=1920 -ResY=1080 -ForceRes -log -SBSelfTest -SBShots -SBHeroShots -SBSpaceShots -SBCleanShots"
start "" /wait "%UE%" %KEEL% -SBKeelPhotoSpace -SBShotTag=photo
start "" /wait "%UE%" %KEEL% -SBKeelPaintedSpace -SBShotTag=painted
start "" /wait "%UE%" %KEEL% -SBKeelPhotoSpace -SBSpaceNebula=0.2 -SBShotTag=nebula
```

Collect tagged stills from `Saved\Screenshots\Shots\`. Capture missing angles and motion manually.
Do not use the FPS figures from these runs; the extra cameras are not the timing fixture.
If the optional nebula was absent at import, mark the second V2 capture unavailable.

| Check | Capture and inspect | File(s) | Findings |
|---|---|---|---|
| V1 | `31_space_hero`. Bridge hero with both bodies, photo and painted. Check terminator, limb darkening, painted rim and pixelation at 1080p. | | |
| V2a | `32_space_empty`, tag `photo`. Neither body visible, gain 0.0. Does the starfield read clearly? | | |
| V2b | Same camera, gain 0.20 (tag `nebula`). Compare sky colour and depth. | | |
| V3 | `33_space_seam`. Cross the sky wrap at yaw 0.12. Look for a vertical line or sharp mip column. | | |
| V4 | `34` to `36_space_walk_a/b/c`, then in game. Walk the bridge window at normal speed. Record video or three frames. Check moon–planet–star parallax, planet swim and star crawl during sway. | | |
| V5 | Views 13 and 18 with photo behind unchanged glass. Check lens speckle, steel bezels and wall plates below the bridge windows. | | |
| V6 | Views 23 and 7. Check Breach hotspot, ramp sides and wall mottling. Check gloss and doorway visibility in 6, 8, 11 and 22. | | |
| V7 | Check planet clipping and grey sky. Record any PlanetGain correction in 0.1 steps in COORDINATION. Keep exposure fixed. | | |

## Vincent’s decisions

- **D1** · Pure starfield or a nebula gain of 0.10–0.25? ______
- **D2** · Keep the photographed bodies or pursue the art-directed planet fallback? ______
- **D3** · Keep planet scale 1.0 or reduce it to about 0.73? ______

Publish the engine sheet and raw runs. Record the actual results, remaining issues and desktop release
in COORDINATION, then add Vincent’s choices when available.
