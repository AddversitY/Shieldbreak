# Feel pass 1: desktop test (2026-12-07)

Claude ran this on DESKTOP-888HMR5 (UE 5.8). It tests branch `claude/project-thread-lhufb5` (PR #24) against its base, main at `43c00bf`.
The results and fixes are on branch `claude/project-thread-lhufb5-desktop`.

## Numbers

| | Baseline (`43c00bf`) | Branch as authored (`3ef0fbb`) | Branch with desktop fixes |
|---|---|---|---|
| Self-test | 180 / 181 | 196 / 200 | **199 / 200** |
| Self-test, 4-bot FPS | 88.6 | 122.8 | 113.9 |
| Keel first-person fixed view FPS (`VisualShots.bat FP`) | 94.9 (rerun; the first two runs gave 22.5 and 28.1 under load) | not run | 107.1 |

- The only failure left is the known `Hands never pass through guns`. In the baseline and the first branch run it listed Sidearm 3 and third-person BR 1. In the final run it also listed Sniper 1 (`index_03_l`). Nothing in this branch touches hand poses, so that finger is most likely run-to-run variation. Treat it as unconfirmed.
- FPS on this desktop varied a lot today: the baseline ran during a slow spell. A rerun of the Keel shots on a quieter desktop gave baseline 94.9 against branch 107.1. That gap is noise, not a speed-up. None of the branch's per-frame work (foot traces, flinch springs, FOV ease) costs anything measurable.

## Fixes made on the desktop

1. **The slide didn't ride up curbs.** A slide's sweep includes a small downward glue bias, so almost every frame it stops on the floor first (t = 0, a walkable hit). The new step-up code only looked at that first hit, so it never ran. The curb was then hit inside `SlideAlongSurface`, and the slide stopped dead at its face (1076 to 371 uu/s, then the slide ended).
   `PhysSlide` now follows the floor and sweeps again (up to 3 passes), so the riser is met head on and `StepUp` runs. A 20 cm curb is now climbed at full speed: 1086 uu/s before and 1076 after, the same loss as flat ground.
2. **The curb test measured the wrong heights.** It took its start height before the slide's crouch lowered the capsule, so a correct step-up still read "rose 0 cm". It now takes the height, and the speed, just before the curb. It reads the speed once the capsule is on the curb, not 230 cm later, where it mostly measured slide friction.
3. **The first-person hit jolt was too small to see.** A Battle Rifle hit gave a 0.41 degree jolt, a third of the lightest recoil kick, and the check wants more than 0.5. The jolt is now 1.8x: about 0.75-0.8 degrees for a Battle Rifle round and about 2.5 for a sniper round. The aim still never moves.
4. A C4701 warning in the death camera: `Desired` could be used unset if every side was blocked. It now falls back to the first side.

## The feel-pass checks (final run)

All pass:
- slide rides up a curb: rose 20.97 cm, 1008 of 1115 uu/s kept
- landing eye dip: -3.92 cm, back in 0.7 s
- sprint FOV: +2.99 degrees, eases back
- sniper hit rocks the torso: 7.7 degrees, settles
- head hit snaps the head (14.9 degrees) more than the chest (2.4)
- small turn leaves the feet planted (2.3 cm, legs -35.7 degrees)
- big turn steps round
- foot at a step's edge reaches down: -22 cm, feet 20 cm apart in height
- 2.3 m drop crouches the body 7.1 cm, then stands back up
- sprint start leans 5.6 degrees, then upright
- hit jolts the gun 0.75 degrees with the aim unchanged

## Shots (Crucible test range)

- `tp_feet_step`: one boot on the 20 cm block, the other down on the floor in front of it. Both soles sit on their surfaces, with no float and no sinking. The raised leg's knee bends forward. The camera is low and close, so the torso is cut off at the chest; the shot needs a wider framing to judge the hips.
- `tp_land`: a deep landing crouch. Both feet are flat on the floor, both knees bend forward, and the body is pitched forward over the gun. It reads as a heavy landing, and it looks deeper than the 7 cm the check measures, so it is probably the landing pose layered on the crouch. Nothing clips, and no knee bends backward.
- `tp_flinch_chest` / `tp_flinch_head`: two soldiers aiming. The flinch is hard to see in a still; the hit frames look almost the same as idle, so it needs judging in motion. No clipping or broken limbs.
- `tp_turn_planted`: the upper body is turned to the left of the legs, and both feet are still planted where they were. The legs aren't twisted; the twist is taken in the spine.
- `tp_turn_step`: mid-step. The near foot is lifted with the toe down while the far foot stays planted. The legs scissor a little, which reads as a step, not a cross-through. No sinking.
- `tp_slide`: both soldiers lean back with the front leg extended and the back knee bent. Both feet are on the floor.
- `fp_slide_entry`, `fp_slide_mid`, `fp_sprint`: the first-person gun settles into the slide hold. The support hand isn't visible in these frames, which is a separate open item.

## Reports

The self-test and shot reports from this run (`SelfTest-baseline.txt`, `SelfTest-branch.txt`, `SelfTest-branch-fixed.txt`, `Shots-Keel-fp-*.txt`) are in `Saved/Logs/feel1/` on the desktop. They aren't committed.
