# Keel canopy depth A/B at c6e0009 (runs complete; resumed inspection 2026-12-11)

Shieldbreak QA, isolated worktree `C:\Users\addve\Documents\ChatGPT\Shieldbreak-keel-hero`, branch `art/keel-hero-sightline`, HEAD `c6e00098aa9190eed810af370fd578d02e652736`. No art edits, no rebuild, no push, no new Unreal launch on resume. Binary already present: `Saved\Logs\BuildEditor-c6e0009.log` Result Succeeded, EXITCODE=0. LFS sample 2409 content files, 0 pointers.

The maintenance pause left the in-flight sequence to exit. On resume every matched shot set and every FPS log was already on disk, so nothing was re-run. Original editor PID 35460 was still open and was not closed or used.

## Launch

Same binary, 1280x720 windowed, `-game -Unattended -nosplash -SBSelfTest`, Keel Slayer.

Shot runs: `-SBShots -SBHeroShots -SBCleanShots -csvCaptureFrames=200000`.

Flat runs add `-SBNoKeelCanopyDepth`. Default runs do not.

Reports landed in `C:\Users\addve\AppData\Local\UnrealEngine\5.8\Saved\` because this `-game` launch resolved ProjectSavedDir there. Copies of the text reports are also under this worktree `Saved\Logs\`.

Screenshots: `C:\Users\addve\AppData\Local\UnrealEngine\5.8\Saved\Screenshots\Shots\`.

Order: warmup_default (discard), a1_default, b1_flat, a2_default, b2_flat. Then the same order for the four-bot fixture.

Background load was not controlled. The original editor stayed open and many desktop apps were running. Treat FPS as noisy.

## Fixed spawn view (scripted 20 s counter)

| Run | Flag | Fixture FPS | Window |
| --- | --- | --- | --- |
| warmup_default | default | 145.3 | 20.2 s, discard |
| a1_default | default | 121.2 | 19.7 s |
| b1_flat | -SBNoKeelCanopyDepth | 136.8 | 21.0 s |
| a2_default | default | 112.3 | 19.2 s |
| b2_flat | -SBNoKeelCanopyDepth | 144.8 | 20.4 s |

CSV `FrameTime` slice (drop last 2.5 s, previous 20 s; still includes a hitch, so this is not the fixture number):

| Run | median ms | p95 ms | p99 ms | max ms | mean FPS of that slice |
| --- | --- | --- | --- | --- | --- |
| a1_default | 8.189 | 10.092 | 11.821 | 158.767 | 118.3 |
| b1_flat | 6.855 | 8.268 | 9.007 | 137.726 | 142.7 |
| a2_default | 8.932 | 12.335 | 13.929 | 157.640 | 106.7 |
| b2_flat | 6.681 | 8.004 | 8.939 | 141.769 | 146.4 |

Both scored pairs are slower with canopy depth on, but the gap is 16 FPS then 33 FPS and the warmup default run was 145.3. That is not a clean cost measurement. No gain is claimed.

## Four-bot fixture

Keel Slayer self-test, 4 bots, scripted ~75 s window, chase camera (not the canopy camera). 0 stuck bots. Only failure each run is the known hands-through-guns check.

| Run | Flag | Average FPS |
| --- | --- | --- |
| bot_a1_default | default | 143.2 over 76 s |
| bot_b1_flat | flat | 144.2 over 76 s |
| bot_a2_default | default | 144.9 over 76 s |
| bot_b2_flat | flat | 149.0 over 74 s |

Spread is about 6 FPS. Noise, not a measured canopy cost. b2's hands line omitted the sniper finger; still the same known check.

## Look (a2 default vs b2 flat, matched cameras)

Views 13, 18, 21 and 22 exist for both repeats at 1280x720.

- View 21 canopy: depth on, the canopy inner panel is a cloudy mottled purple. Flat off, it is a cleaner dark recess. Four small lamp dots show in both. No pink blow-out. Floor, ramp and arch stay readable either way.
- View 18 overwatch: same canopy difference. The long wall light is the bright element, not the canopy. Sightline across the bridge stays readable.
- View 13 bridge: planet window and bridge read clearly in both. Canopy edge is the top-right bay with four dots. No blow-out. Difference is slight mottling, not a new sightline.
- View 22 ribs: still not a readable row of hanging ribs. The frame is a dark vertical opening with two purple light strips and faint diagonals in the shadow. Depth on and flat look effectively the same. This camera was already a bad rib angle before c6e0009.

The depth pass does not make the canopy a clearer dark recess from these cameras, and it does not fix rib readability. It also does not restore a blown-out lens; neither side is blown out here.

## Validation on resume (2026-12-11, no new launch)

HEAD was still `c6e0009`. The project module `Binaries/Win64/UnrealEditor-Shieldbreak.dll` and `Saved/Logs/BuildEditor-c6e0009.log` (Result Succeeded, EXITCODE=0) were already present, so nothing was rebuilt. `MI_SB_KeelFrame`, `MI_SB_KeelPlate` and `SM_SB_Kit_KeelShell_CommandCanopy` are binary assets, not LFS pointers, and a content search found no `git-lfs` pointer text. No UnrealEditor, UnrealEditor-Cmd, Live Coding, UnrealBuildTool or ShaderCompileWorker process was running. The old desktop claim file still says released. This pass did not launch or close an editor.

Every labeled view 13/18/21/22 for warmup, a1, b1, a2 and b2 is a real PNG at 1280x720. Both repeats are copied into this folder. a1 and a2 show the same cloudy canopy; b1 and b2 show the same dark recess.

The CSV slice above was recomputed from `C:\Users\addve\AppData\Local\UnrealEngine\5.8\Saved\Profiling\CSV\Profile(20261210_22*.csv)` by dropping the last 2.5 s and keeping the previous 20 s. Mean FPS and max match the earlier note. b2's previously written 6.831 ms is the mean frame time (1000/146.4), not the median. That does not change the verdict: the fixed-view gap is unstable, and the four-bot fixture spread is about 6 FPS. No cost or gain is claimed. No contact sheet. Not pushed.
