# Grip verification at fed2dad (2026-12-11)

QA task `t_7c22b59a`. Isolated tree `C:\Users\addve\Documents\ChatGPT\Shieldbreak-qa-grip-fed2dad`.
HEAD `fed2dadc2eaa5cf3034d6ae93f832d818a8b2a28`, parent `73a39b044a04f2c6bbe24acbae6895257d43a345`, detached, status clean before the runs.
Not the incomplete `.worktrees/t_7c22b59a` checkout. Nothing was merged, pushed, or published.

LFS: 2960 `.fbx/.uasset/.umap/.png/.wav/.exr/.tga/.psd/.hdr` files checked, 0 Git LFS pointers.
`Art/Export/Weapons/SM_SB_BattleRifle.fbx` is a Kaydara FBX, 349164 bytes.

Build: `Build.bat ShieldbreakEditor Win64 Development -MaxParallelActions=2 -NoHotReload`, no `-WaitMutex`.
`Saved/Logs/BuildEditor-qa.log`: Result Succeeded, 126.02 s, process exit 0. One existing C4996 in the self-test. No source edits.

## Hands A/B (`-SBTestFilter=Hands -SBGripDebug`)

Fix, default `sb.GripThumbBaseEscape` 65. `Saved/Logs/SelfTest-Filtered-hands-fix.txt`.

- PASS `Hands never pass through guns`. No `thumb_01_r` and no other third-person thumb bone.
- Third-person BR hold 1.06 cm, grip surface 1.2 cm (0-3), offset `(-0.47, 0.17, 10.82)`. Not a 6 cm rifle move.
- `GripDebug Weapon_BattleRifle TP right thumb curls -50.0 -36.0 36.0 (weight 1.00, sb.GripThumbBaseEscape 65)`

Control, log line `sb.GripThumbBaseEscape = "0"`. `Saved/Logs/SelfTest-Filtered-hands-control.txt`.

- FAIL `Hands never pass through guns` -- `third-person BR: 1 (thumb_01_r)` only. The check was not weakened.
- Same hold: 1.06 cm, surface 1.2 cm, offset `(-0.47, 0.17, 10.83)`.
- `GripDebug Weapon_BattleRifle TP thumb_01_r: A V(X=-1.26, Y=-4.85, Z=-8.16) ... face 5228`
- `GripDebug Weapon_BattleRifle TP right thumb curls 20.0 0.0 40.0 (weight 1.00, sb.GripThumbBaseEscape 0)`

The side cameras (`crucible_fix_tp_grip_br_right.png`, `_left.png`, and the control pair) show the support hand under the barrel. They do not show the trigger thumb clearly enough to call the pose a readable hold. The contact result is the log, not those frames. The fix base curl is -50 degrees, inside a 65 degree escape, not a photographed 32-65 degree wrap.

## Full self-test

`Saved/Logs/SelfTest-selftest-fix.txt`: **218 passed, 0 failed**. Baseline on 2026-12-09 was 217/218.
Hands passed. Third-person BR hold matches the line above. First-person grip lines match `docs/playtests/2026-12-09_gun_grips/SelfTest-grips.txt`:
sniper 0.67 cm, surface 0.1, offset `(-2.13, 0.30, 9.12)`; BR 0.33 cm; sidearm 1.05 cm; rail 0.71 cm; rocket 0.45 cm.
Sniper `index_03_l` did not fail on this run. It is not waived. Filtered hands runs, both fix and control, still say `FP Weapon_SniperRifle: grip not found`, which is the same line as the 2026-12-09 filtered `Hands_w100.log`, not a new full-suite failure.
4 bots in this suite: **125.9 FPS over 76 s**, 0 stuck, 34 kills+deaths.

## Matched FPS

Scripted fixture lines, 1280x720 windowed. No threshold changes.

| Fixture | Fix (escape 65) | Control (escape 0) |
|---|---|---|
| 4-bot match, filtered | 125.6 FPS / 76 s (`SelfTest-Filtered-bots-fix.txt`) | 122.4 FPS / 76 s (`SelfTest-Filtered-bots-control2.txt`) |
| Keel first person, 20 s, no bots | 121.8 FPS / 20.2 s (`SelfTest-Shots-keel-fp-fix.txt`) | 86.5 FPS / 20.0 s (`SelfTest-Shots-keel-fp-control.txt`) |

The 4-bot pair is about 3 FPS and is not a cost. The Keel control is not a clean match: the console was receiving input in the minutes before that launch, and 86.5 is slower than the fix, so it is not evidence that the thumb change costs frames. It is also not a measured gain.

The first control bot match crashed before a report (`Run-bots-control.log`, Niagara `NiagaraTypeRegistry.cpp:338` assertion, process exit 777004). One retry produced the 122.4 result. Not repeated. Not a grip failure.

## Other builds, not this fix

Do not waive these and do not treat them as fed2dad.

- `Shieldbreak-qa-move-b951` HEAD `b951fbe32615`, `Saved/Logs/Smoke-b951fbe.txt`: 223 passed, 1 failed, `third-person BR: 1 (thumb_01_r)`.
- `Shieldbreak-qa-v11b-ad69` HEAD `333f058979b5`, `Saved/Logs/Smoke-333f058.txt`: 208 passed, 1 failed, `Weapon_Sidearm: 3 (palm>index_01_r ring_03_r pinky_02_r); third-person BR: 1 (thumb_01_r)`.

## Shots

Hands tags `fix` and `control`: `Saved/Screenshots/Shots/crucible_*_grip_Weapon_*.png` and `crucible_*_tp_grip_br*.png`.
Full suite used the default tag `shot` and repeated the same grip set with the sniper settled.
Keel first-person set: `keel_fpfix_*.png` and `keel_fpcontrol_*.png`.

Desktop claim released. No Unreal process left.
