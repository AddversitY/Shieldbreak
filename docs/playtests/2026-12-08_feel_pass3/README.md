# Feel pass 3: desktop test (2026-12-08)

Claude ran this on DESKTOP-888HMR5 (UE 5.8), 2026-12-07 23:10 to 2026-12-08 00:20 local. It tests branch
`claude/project-thread-lhufb5` (PR #29) at `940473e` (main `bd91013` plus feel pass 3) against main `bd91013`.
The results and fixes are on branch `claude/project-thread-lhufb5-desktop`.

The runs used this session's worktree (`.claude/worktrees/wonderful-nash-701bc8`), with the local-only content folders
(Custom, Megascans, Meshes, Modular_Scifi_Mechanic_Base, MSPresets, PhysicalMaterials, StarterBundle) junctioned in
from the main checkout. SK_SB_Soldier2 came from Git (LFS) and was present. Builds used `-MaxParallelActions=2`.

**Desktop collision:** another session (first-person soldier arms, worktree `quirky-hypatia-cfaeeb`) claimed the
desktop at 23:15 without seeing this run's claim, which was then only a local commit. The first baseline self-test
ran alongside its Unreal (199/203, 4 bots at 59.7 FPS) and is discarded. Everything below ran after it released the
desktop at 23:37. This run's claim was then pushed to the `-desktop` branch.

## Numbers

| | Baseline (`bd91013`) | Branch as authored (`940473e` + compile fix) | Branch with desktop fixes |
|---|---|---|---|
| Self-test | 204 / 205 | 205 / 208 | **208 / 209** |
| Self-test, 4-bot FPS | 119.8 | 123.4 | 120.5, 121.4, 123.4 |
| Keel first-person fixed view FPS (`VisualShots.bat FP`) | 96.7 | not run | 95.7 |

- **Only failure left:** the known `Hands never pass through guns` (Sidearm 3, third-person BR 1; some runs also list
  Sniper `index_03_l`).
- **Branch as authored, other failures:** `A killing shot throws the body along it` (pelvis 21.1 cm, needs 25) and
  `The camera never sits inside a character` (13 frames in the bot match). The camera one did not repeat in the next
  three runs; it has been seen as an intermittent bot-match failure before (2026-11, 2026-12-05).
- **FPS:** no measurable cost. The differences are desktop noise.

## The new checks (final run)

- A running soldier's feet plant 2-5 times a second: **pass**, 7 plants in 1.5 s at 660 cm/s (4.7 a second, near the
  top of the range; it was 7 in every run).
- A killing shot throws the body along it: **pass**, pushed 1, pelvis 120.5 cm along the shot (chest 119.3 cm).
- ...and a body killed mid-sprint keeps going: **pass**, start speed 765 cm/s, pelvis moved 283 cm (283-339 over the runs).
- An off-screen runner's footsteps still play (new, desktop): **pass**, 7 steps in 1.5 s, all 7 on foot plants.
- The zoom checks from feel pass 2 still pass (shield hit while zoomed descopes; health hit with the shield down).

## Fixes made on the desktop

1. **Compile error:** `ShieldbreakBodyAnimator.cpp` declared a local `bWasFalling` in the foot-plant loop, which hides
   the class member of the same name (C4458, an error in this build). Renamed `bFootWasFalling`.
2. **The killing shot barely moved the body.** With the whole-body share at 0.45 of the hit speed, a 60-damage kill
   from behind left the soldier crumpling almost in place: pelvis 18.5-21.1 cm, chest 21.5 cm in 0.8 s, still upright
   at 0.3 s. A 12-damage Battle Rifle kill would move it even less. `ApplyDeathHit` now gives the whole body 0.8 of
   the hit speed (the struck bone unchanged). Runs after: pelvis 61.9 cm (the soldier pitched forward onto its hands
   and face) and 120.5 cm (it slid and sat down onto its back). Same code, very different outcomes: see below.
3. **Death shots were useless:** `tp_death_push` was taken from the dead local player's first-person view. The step
   now uses a fixed side-on camera, adds `tp_death_push_mid` 0.3 s after the kill, logs the chest's travel, and drops
   the camera only after the screenshot is captured (it is taken on a later frame).
4. **Off-screen footsteps check:** `UShieldbreakCharacterAudio` counts footstep sounds played and how many landed on a
   plant (`GetFootstepCount`, `GetPlantFootstepCount`, test-only reads). New self-test step runs a soldier behind a
   fixed camera with the pose at its game settings.

## Observations

- **Off-screen footsteps:** with the full-body soldier, the hidden mannequin is set to
  `AlwaysTickPoseAndRefreshBones` (it leads the shown mesh's pose), so `WasRecentlyRendered` is never needed: plants
  are seen and steps play on them whether the body is on screen or not. The branch's note said off-screen steps fall
  back to the distance cadence; that is only true for the old suit. Either way they sound. `docs/GAME_FEEL.md` updated.
- **Ragdoll outcome varies a lot.** The same 60-damage kill gave 62 cm and 120 cm of pelvis travel in two runs (physics
  at the frame rate of the moment). Nothing launched, flew or stretched in any shot, but 1.2 m of sliding on its back
  is at the edge of too much for a shotgun-strength hit. If it looks floaty in play, try `sb.DeathPush 0.7` or a
  whole-body share around 0.6, or more ragdoll friction/damping on the physics asset.
- **Sprint deaths:** the sprinter skids and tumbles on 2.8-3.4 m. Reads as momentum, not a launch.
- **Bot-match ragdolls:** not looked at in a live bot match this time (no camera set-up for it). The 4-bot matches
  ran clean apart from the one intermittent camera-inside report.

## Shots (Crucible test range, final run)

- `tp_death_push_mid.png` (0.3 s): the shot soldier (near, left) is stumbling forward with knees bent; the sprinter
  (far) is already down and sliding.
- `tp_death_push.png` (0.8 s): both down. In this run the shot soldier ended on its back about 1.2 m along the shot;
  in the run before it lay face-down.
- "RESPAWN IN" shows on the HUD: the local player is dead during these steps. Harmless.

## Reports

`SelfTest-baseline.txt`, `SelfTest-branch-as-authored.txt`, `SelfTest-branch-final.txt` here. Build logs and the
other runs are in the worktree's `Saved/Logs/feel3/` on the desktop (not committed).
