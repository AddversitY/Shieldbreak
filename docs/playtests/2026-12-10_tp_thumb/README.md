# Third-person rifle thumb (`thumb_01_r`): offline analysis and candidate fix (2026-12-10)

Shieldbreak Engine, kanban task `t_bee6f1bb`, branch `engine/t_bee6f1bb-tp-thumb` from main `73a39b0`.
**No Unreal build or game run.** The fix is authored and checked offline only. The desktop QA card `t_7c22b59a` must
build it and run the self-test before anyone calls the defect fixed.

## Why the thumb and not something else

Vincent's override asked for a comparison against other recent movement, hit-feedback and readability evidence first.
Committed evidence on `73a39b0`:

- **Movement/response:** the slide step-down A/B passed (5.13 cm with the fix, 90.82 cm without; parent card
  `t_b8b909a2`). `The eye trails the step` passed in all three physics pass 7 runs (20.9 / 19.4 / 17.7 cm trail).
- **Hit confirmation:** near-miss cracks 2/2 in the live desktop step (feel pass 6). Only one detail was noted: two of
  three burst rounds cracked, which that run called acceptable. `A hit jolts the first-person gun` failed once
  (0.45 degrees against 0.5) and passed at 0.81 and 0.69 in the other runs. It is frame-rate dependent, and tuning it
  would change the hit jolt, which this card rules out.
- **Readability:** the side-on white soldier was fixed in soldier pass 2 (`SuitTint`). The HUD crown nits from
  2026-12-07 (label touching the slash, plate contrast) are small visual notes with no playtest ranking.

None of these is a larger, measured, open gap. The thumb is the only failure of `Hands never pass through guns`
that happens on every run: in every full self-test since 2026-11-12, and in 13 of the 14 2026-12-09 hands/AB logs
listed below. The one exception is the `sb.GripPalmGap 2.4` experiment, which moved the rifle about 6 cm.
The sniper `index_03_l` failure is intermittent and is tracked separately. So this card stays on the thumb. It is a
low-visibility defect: the 2026-12-09 side shots don't show the trigger thumb at all.

## What crosses, measured from the real geometry

The 2026-12-09 gun_grips session ran twelve `-SBGripDebug` hands runs and two full A/B runs. Their logs survive in the original worktree's
`Saved/Logs` (`.claude/worktrees/quirky-hypatia-cfaeeb/Saved/Logs/Hands_*.log`, `AB_hands*.log`; read-only). Each
GripDebug run logged the crossing bone in `SM_SB_BattleRifle` space. With the default config (`Hands_w100`,
`Hands_fore`; `AB_hands1` shows the same fit, offset (-0.47, 0.16, 10.82)):

    thumb_01_r (-1.26, -4.85, -8.15) -> thumb_02_r (1.86, -2.27, -6.49), first hit (-0.30, -4.06, -7.64), face 5228

`tools/calibrate.py` reads the committed `Art/Export/Weapons/SM_SB_BattleRifle.fbx` (sha256 `f7ee2480...e407`) with
its own small FBX reader. With the raw mesh coordinates it reproduces **all six logged first hits to within 0.006 cm**
(`calibrate_out.txt`), so the offline mesh is the game's collision mesh. The bone enters the top of the back strap 31%
of the way along and leaves the far (+X) grip face at 95%. That is about 2.8 cm of the thumb's metacarpal inside the
grip. thumb_02 sits only 0.16 cm outside the far face. The thumb base is just behind the back strap and runs forward
too early, through the corner where the grip meets the receiver.

`tools/sweep_base.py` (`sweep_base_out.txt`) turns only thumb_01 about the servo's own curl axis (bone x palm normal).
The palm normal is about +X here but isn't logged for third person, so tilts of up to 20 degrees were swept. The bone
clears at **+18 to +36 degrees in most of those tilts, up to +64 at the extreme**. The old servo can't reach that
reliably:

1. Its escape range for the thumb base stops at `RightMaxCurls` = 40 degrees. That leaves less than the needed bend
   when the joint already carries some curl.
2. It ranks a bend by the number of crossing thumb bones and needs a strictly lower count. A bend that clears the
   base but puts thumb_02/03 on the receiver ties with no bend, so it is rejected. This matches the 2026-11-21 note that
   "closing or opening its base 20 degrees did not help": 20 is short of every clearing angle above.

## The change (`ShieldbreakBodyAnimator.cpp`, third-person right thumb only)

- `SolveGripContact` takes an optional `ThumbBaseEscapeMax` (default 0 = unchanged). Only
  `UpdateThirdPersonGrip`'s right-hand call passes it, from the new `sb.GripThumbBaseEscape` (default 65).
- When the right thumb's base bone crosses the gun, its escape may curl to 65 degrees (closing stays capped at 40). It
  ranks a bend by that bone first (weight 4, more than the other thumb bones can add). The distal joints then escape in
  the same pass, as before.
- Not touched: the gun fit and palm gap (no 6 cm rifle offset), first-person arms and the support hand (their calls
  pass 0), left hands, other fingers, recoil, timing and every check and threshold.
- `-SBGripDebug` also logs the third-person right thumb curls when the hands check runs, so a failure shows what the
  servo actually reached.
- `sb.GripThumbBaseEscape 0` restores the old behaviour exactly. That is the A/B control.

## Offline result: the edited C++ itself, not a re-implementation

`harness/` compiles `SolveGripContact` exactly as it is in the edited file (`decl.inc` and `solve.inc` are line
ranges cut from it) against small Unreal stand-ins (`stubs.h`). It runs on the real rifle triangles. `g++ -std=c++20
-Wall -Wextra -Wshadow` gives no warnings in the extracted engine code. thumb_03 and the tip are reconstructed from the
logged `MM_Rifle_Idle_Hipfire` joints (they are not logged for third person). Cases cover 25 palm-normal tilts x 2
normal choices x a starting base curl of 0/16/32 degrees, with 25 solves 0.1 s apart (2.5 s, as the self-test waits):

| | thumb clear |
|---|---|
| `sb.GripThumbBaseEscape 0` (shipped) | **115 / 150** |
| `sb.GripThumbBaseEscape 65` (this change) | **148 / 150** |

The shipped servo's typical failure (`harness_out.txt`) is the one the game shows: the base stuck at its starting curl
with `thumb_01_r` still crossing. The two cases the change doesn't clear are both at the extreme tilt (y+20, z+20):
one leaves thumb_01, the other trades it for thumb_02.

**Limits:** this model has only the thumb, a guessed palm normal and a reconstructed distal thumb. Its sphere sweep
uses 12 parallel lines. It is evidence for the mechanism, not proof that the game passes. The final base curl is
often 32-65 degrees: the metacarpal wraps behind the back strap, and that pose still has to be judged by eye.

## Reproduce (WSL or any machine with Python 3 and g++)

    git show 73a39b0:Art/Export/Weapons/SM_SB_BattleRifle.fbx > /tmp/br.fbx
    python3 -I tools/calibrate.py /tmp/br.fbx
    python3 -I tools/sweep_base.py /tmp/br.fbx
    python3 -I tools/export_tris.py /tmp/br.fbx harness/tris.txt
    python3 -I tools/make_cases.py harness/cases.txt
    # decl.inc / solve.inc are lines 875-878 and 1786-1900 of the edited ShieldbreakBodyAnimator.cpp
    g++ -std=c++20 -O2 -Wall -Wextra -Wshadow -o harness/harness harness/harness.cpp
    harness/harness harness/tris.txt harness/cases.txt

## Desktop acceptance (for QA, `t_7c22b59a`)

1. Build `Tools\BuildEditor.bat` in an isolated tree at this branch's SHA.
2. Run the hands step with the fix, then the control, each with `-SBGripDebug`:
   `-SBSelfTest -SBTestFilter=Hands -SBGripDebug`, then the same with `-ExecCmds="sb.GripThumbBaseEscape 0"`.
   Pass criteria: the fix has no `third-person BR: ... thumb_01_r` and no new third-person thumb bone. The control
   still lists `thumb_01_r`, which proves the check isn't weakened. `trigger hand third-person BR` stays within 2 cm
   with its grip surface at 0-3 cm (no rifle offset). FP grip lines are unchanged from the 2026-12-09 report.
3. Record the new `GripDebug ... TP right thumb curls` lines from both runs.
4. Full `Tools\SelfTest.bat`: expect the 2026-12-09 baseline (217/218) or one better. Record the sniper
   `index_03_l` separately.
5. Matched FPS: 4-bot match and the Keel first-person fixed view, fix and control.
6. Shots `tp_grip_br`, `tp_grip_br_right` and `tp_grip_br_left` with fix and control. Judge whether the thumb pose
   reads as a hold.
