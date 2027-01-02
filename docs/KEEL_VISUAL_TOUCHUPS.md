# Keel visual touch-ups

These are runtime changes for the [December beauty pass](playtests/2026-12-23_keel_beauty/README.md).
`-SBNoKeelRoughFix` restores all four previous settings while keeping the shell and any Lumen tuning enabled.
No asset import, Blender export or palette update is needed. Build, visual review and FPS measurements are pending.

| Camera | Change | What to check |
|---|---|---|
| 23, Breach column | Move the two inner flank lamps and housings from (±2080, 2400) to (±2400, 2600) cm. Reduce their outer cone from 72° to 54°, output from 420 to 336 cd and specular scale from 0.25 to 0.08. | Check the bright wall patch and column head. Check ramp and doorway visibility in 11 and 22. |
| 13 and 18, bridge | Reduce scan contrast and relief on the canopy lens and frame, which share `M_ShellHull`. Limit roughness to 0.41–0.49. | Check for grain around the four lights and preserve the steel bezels and blue strips. |
| 7, trench | Use the existing world panel texture at 80 cm plate spacing on the ramp fascia and tint the continuous band purple. Roughness is 0.44 on the plates and at least 0.42 on the band. | Check seam scale up close and the band on the far ramp. |
| 18, overwatch | Reduce contrast from 0.70 to 0.20 and narrow roughness to 0.41–0.52 on the graphite wall plates. | Check the wall behind the hologram and the left wall in 7. All four panel variants share this finish across Keel to preserve instancing. |

The wall and ramp overrides use the existing pack kit path. Use the desktop checkout with the local Fab packs
present, as in the original shots. The base `MI_SB_KeelMauve`, deck and other kit pieces keep their materials.
The default grid still yields 11 ceiling lamps by layout calculation. The new cone meets the Y=2030 wall plane
at about Z=1046 cm instead of 1340 cm at the lamp's X. Other lights and bounce can still illuminate that area.

## Desktop comparison

After Vincent approves and the desktop is claimed, run from the integrated checkout in Command Prompt.
Build once, then run each capture separately.

```bat
set "UE=%USERPROFILE%\Epic Games\UE_5.8\Engine"
call "%UE%\Build\BatchFiles\Build.bat" ShieldbreakEditor Win64 Development -Project="%CD%\Shieldbreak.uproject" -WaitMutex -NoHotReload -MaxParallelActions=2
set "GAME=/Engine/Maps/Entry?Map=Keel?Mode=Slayer"
set "SHOTS=-game -windowed -ResX=1920 -ResY=1080 -log -SBSelfTest -SBShots -SBHeroShots -SBCleanShots"
start "" /wait "%UE%\Binaries\Win64\UnrealEditor.exe" "%CD%\Shieldbreak.uproject" "%GAME%" %SHOTS% -SBNoKeelRoughFix -SBShotTag=prior
copy Saved\Logs\SelfTest-Shots.txt Saved\Logs\Keel-prior.txt
start "" /wait "%UE%\Binaries\Win64\UnrealEditor.exe" "%CD%\Shieldbreak.uproject" "%GAME%" %SHOTS% -SBShotTag=touchups
copy Saved\Logs\SelfTest-Shots.txt Saved\Logs\Keel-touchups.txt
```

Compare `Saved\Screenshots\Shots\keel_<tag>_*.png`. Alternate at least three runs per setting for
fixed-view FPS, using unique tags and report filenames for each repeat. After integrating
the Lumen trim, also compare views 13 and 18 with `-SBNoKeelFpsTrim` added to both commands and fresh tags.
For the four-bot comparison replace `%SHOTS%` in both commands with
`-game -windowed -ResX=1280 -ResY=720 -log -SBSelfTest -SBTestFilter="Bot match sanity"`.
Record the average FPS from `Saved\Logs\SelfTest-Filtered.txt` after each run.
