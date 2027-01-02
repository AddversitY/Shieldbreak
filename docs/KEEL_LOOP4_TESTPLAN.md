# Keel Loop 4 integration test plan

Run on the integrated checkout on DESKTOP-888HMR5 with UE 5.8.4, downloaded LFS assets and a free desktop test slot. Import the Loop 4 lift asset with `Tools\ImportKeelLoop4Artifacts.bat` and prepare PhotoSpace with `Tools\MakeKeelPhotoSpace.bat`. Keep an imported lift asset available for the positive check. Use the desktop AutoSDK setting and `-Compiler=VisualStudio2022` if the normal toolchain lookup fails. Build once with `-MaxParallelActions=2` and run the jobs sequentially.

From the checkout root in PowerShell:

```powershell
$ue = "$env:USERPROFILE\Epic Games\UE_5.8"
$editor = Join-Path $ue 'Engine\Binaries\Win64\UnrealEditor.exe'
$project = (Resolve-Path '.\Shieldbreak.uproject').Path
$logs = Join-Path (Get-Location).Path 'Saved\Logs'
New-Item -ItemType Directory -Force -Path $logs | Out-Null
& "$ue\Engine\Build\BatchFiles\Build.bat" ShieldbreakEditor Win64 Development "-Project=$project" -WaitMutex -NoHotReload -MaxParallelActions=2
if ($LASTEXITCODE -ne 0) { throw 'Editor build failed.' }

$keel = '/Engine/Maps/Entry?Map=Keel?Mode=Slayer'
function Run-KeelCheck([string]$Name, [string]$Url, [string]$Flags = '') {
    $log = Join-Path $logs "Loop4-$Name.log"
    $command = "`"$project`" $Url -game -windowed -ResX=1920 -ResY=1080 -nosound -unattended -SBSelfTest -abslog=`"$log`" $Flags"
    $run = Start-Process -FilePath $editor -ArgumentList $command -Wait -PassThru
    "Editor exit $($run.ExitCode) for $Name"
    Select-String -LiteralPath $log -Pattern 'SelfTest: .*passed, .*failed\. Report:' | Select-Object -Last 1
}
```

Read the `SelfTest:` assertion and result lines in each named engine log. A normal UE exit can accompany failed assertions. Require the final result and the intended named assertions, with zero failures except for the intentional missing-lift case. Filtered launches overwrite `Saved\Logs\SelfTest-Filtered.txt`. Tagged frames go to `Saved\Screenshots\Shots`.

## L4-T1 · Gravity lift asset and fallbacks

```powershell
Run-KeelCheck 'artifacts-on' $keel '-SBTestFilter=artifacts'
Run-KeelCheck 'artifacts-legacy-lift' $keel '-SBTestFilter=artifacts -SBNoKeelLoop4GravLift'
Run-KeelCheck 'lift-landings-on' $keel '-SBTestFilter=gravity'
Run-KeelCheck 'lift-landings-legacy' $keel '-SBTestFilter=gravity -SBNoKeelLoop4GravLift'
```

- The lift mesh step is `Keel loop 4 artifacts: gravity-lift pads`, in `BuildKeelArtifactSteps`. Confirm its one assertion appears in both artifact runs: `Keel gravity lifts all use the loop 4 floor emitter and show no pole`, or with the opt-out `Keel gravity lifts fall back to the old disc and pole when the loop 4 pad is turned off`. Loop 2 and 3 artifact assertions alone give no lift coverage.
- With Loop 4 lifts enabled, require both Keel lift actors to use the registered `/Game/Shieldbreak/Art/MapKit/SM_SB_Kit_KeelLoop4_GravLiftPad.SM_SB_Kit_KeelLoop4_GravLiftPad` visual. Check nonempty geometry and bounds, no visual collision or shadow and no visible placeholder pole. With the opt-out, require legacy visual references/visibility and zero active Loop 4 replacements.
- For the negative control, use a disposable desktop checkout with the imported pad asset omitted. Run `Run-KeelCheck 'artifacts-missing-lift' $keel '-SBTestFilter=artifacts'` there. Runtime must fall back without a crash, and the named Loop 4 mesh assertion must fail. Repeat with `-SBNoKeelLoop4GravLift` and require a pass. Keep the imported asset in the main test checkout.
- Both gameplay lift runs must report both landings. The existing checks require a grounded pawn within 300 cm horizontally and 120 cm vertically of each target.

## L4-T2 · PhotoSpace and stair cleats

```powershell
Run-KeelCheck 'space-default' $keel '-SBShots -SBSpaceShots -SBCleanShots -SBShotTag=l4_deep'
Run-KeelCheck 'space-photo' $keel '-SBShots -SBSpaceShots -SBCleanShots -SBShotTag=l4_photo -SBKeelPhotoSpace'
Run-KeelCheck 'treads-on' $keel '-SBTestFilter=traversal -SBTraversalShots -SBCleanShots -SBShotTag=l4_treads'
Run-KeelCheck 'treads-off' $keel '-SBTestFilter=traversal -SBTraversalShots -SBCleanShots -SBShotTag=l4_no_treads -SBNoKeelLoop4Treads'
```

- Match the active window-material log and the `31_space_hero` through `36_space_walk_c` frames to each launch. Default uses `M_SB_KeelDeepSpace`. Opt-in selects `M_SB_KeelPhotoSpace` with the asset installed. Repeat the opt-in in a disposable checkout without the PhotoSpace material and require graceful fallback to `M_SB_KeelDeepSpace` in the log and matching imagery.
- Compare the stair cameras `t01`–`t05`, `t10`, `t11` and `t13`. Require visible cleats by default and their absence with the opt-out. Both traversal reports must pass the same door/apron, ramp, spawn, bot-route and grounded-walk assertions. Check the cleats' instance component has no collision, shadows, navigation influence or distance-field lighting.
- For performance, use the same `-SBShots -SBCleanShots` fixed view at 1920×1080 for three alternating runs per condition. Record the 20-second fixed-view FPS samples and medians for default and `-SBNoKeelLoop4Treads` with other toggles held constant. Compare against T2's 0.1 FPS target and report the sample spread.

## L4-T3 · Sightlines and respawn text

```powershell
Run-KeelCheck 'layout-default' $keel '-SBTestFilter=traversal -SBTraversalShots -SBCleanShots -SBShotTag=l4_layout_default'
Run-KeelCheck 'layout-sightlines' $keel '-SBTestFilter=traversal -SBTraversalShots -SBCleanShots -SBShotTag=l4_sightlines -SBKeelLoop4Sightlines'
Run-KeelCheck 'door-default' $keel '-SBShots -SBHeroShots -SBCleanShots -SBShotTag=l4_door_default'
Run-KeelCheck 'door-sightlines' $keel '-SBShots -SBHeroShots -SBCleanShots -SBShotTag=l4_door_sightlines -SBKeelLoop4Sightlines'
Run-KeelCheck 'death-normal' '/Engine/Maps/Entry?Map=Crucible?Mode=Slayer' '-SBTestFilter=Death -SBNoHelp -SBShotTag=l4_death_normal'
Run-KeelCheck 'death-artifact' '/Engine/Maps/Entry?Map=Crucible?Mode=Slayer' '-SBTestFilter=Death -SBArtifactShots -SBShotTag=l4_death_artifact'
Run-KeelCheck 'death-clean' '/Engine/Maps/Entry?Map=Crucible?Mode=Slayer' '-SBTestFilter=Death -SBCleanShots -SBShotTag=l4_death_clean'
Run-KeelCheck 'clean-artifacts' $keel '-SBTestFilter=artifacts -SBArtifactShots -SBShotTag=l4_artifact'
```

- Compare default traversal with the Loop 3 baseline and require zero failures in both layout runs. Confirm the report covers standing clearance at both faces of each door, mirrored spawns and ramps, bot paths, and a soldier walking the doors and stairs. Check at least 280 cm of landing clearance at the changed bridge doors using the landing diagnostics or a floor measurement. The generic no-near-stairs assertion uses a 240 cm threshold.
- Compare `27_hero_door_out` plus `t08`, `t09`, `t11` and `t12`. Confirm more floor is visible on the diagonal out of the side doors and more space is available at both bridge ramp toes. Verify mirrored placements and stand/walk clearance on both team halves. If the change adds a layout mask bit, include an opt-in server/default client join and confirm that the client rebuilds to the server's mask, collision and movement-base names. The existing default 4v4 run covers the default layout only.
- The three `crucible_l4_death_*_death_camera.png` frames use the existing scripted death while the HUD is active. Require visible `RESPAWN IN N` in the normal frame and its absence with each capture flag. A missing countdown in the normal frame invalidates the comparison. Inspect the actual Keel `a01` and `a03` artifact frames for clear composition and absence of the help panel and countdown.

## L4-T4 · Local 4v4 and objective palette

```powershell
powershell.exe -NoProfile -ExecutionPolicy Bypass -File .\Tools\VerifyKeelLoop4Modes.ps1 -EngineRoot $ue
```

The script runs the local Slayer listen-server/client regression followed by separate Keel `Mode=KOTH` and `Mode=CTF` capture runs. It saves the exit codes, network summary lines, logs and five PNGs in the printed `Saved\Logs\KeelModes-*` folder. Require exit 0 and all five network PASS lines covering cap, authority, bot replacement, refill and roster settings.

Inspect `KOTH-hill_amber.png`, `KOTH-hill_white.png` and `KOTH-hill_black.png` for the neutral amber border and marker, then the White and Black controlled borders with readable corresponding HUD markers. Review `CTF-flag_white.png` and `CTF-flag_black.png` for both home banners and their corresponding markers. Both modes should show legible WHITE / BLACK scores and their own mode name. Black uses readable graphite grey in the HUD. Verify amber remains an accent and team/objective indicators use no legacy red or blue. Record visual acceptance separately from the automated capture result.

For broader integration coverage, run the full Crucible suite and the three Keel tours serially:

```powershell
Run-KeelCheck 'full' '/Engine/Maps/Entry?Map=Crucible?Mode=Slayer'
Run-KeelCheck 'keel-tour' $keel
Run-KeelCheck 'keel-koth' '/Engine/Maps/Entry?Map=Keel?Mode=KOTH'
Run-KeelCheck 'keel-ctf' '/Engine/Maps/Entry?Map=Keel?Mode=CTF'
```

Confirm KotH scoring and contesting, and CTF take, capture, death drop, touch return and timed return. Record the integrated SHA, counts and any failures or reruns with the desktop evidence. The network run exercises a local listen server and one joining client.
