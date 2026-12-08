# Feel pass 6: desktop test (2026-12-08)

Claude ran this on DESKTOP-888HMR5 (UE 5.8), 2026-12-08 12:26 to about 13:10 UTC. It tests branch
`claude/project-thread-lhufb5` (PR #34) at `784070b` (main `3f7c94c` plus the near-miss sound and the casing tuning)
against main `3f7c94c`. The results are on branch `claude/project-thread-lhufb5-desktop`.

**Where it ran.** The baseline ran in the feel pass 5 worktree `.claude/worktrees/hungry-ritchie-d938b5`, whose
binaries were built from main's code (`74978a1`, which differs from `3f7c94c` only in docs). The branch ran in this
session's own worktree `.claude/worktrees/elegant-bartik-dd18f8` (the session may not edit files in another worktree),
with the same local-only content folders junctioned in from the main checkout. Afterwards the feel pass 5 worktree was
put back as it was (detached at `74978a1`). The build used `-MaxParallelActions=2`. Nothing else used Unreal.

## Sound bank

`Tools\ImportSFX.bat`: **imported 191/191 waves, 50 banks, missing: none** (`RESULT PASS`). The 5 new assets
`SFX_NearMiss_01-05` are committed (LFS). As in pass 5, the import also re-saved the other 186 sound assets and added
an Android File Server block to `DefaultEngine.ini`; those were reverted, not committed.

## Numbers

| | Baseline (main `3f7c94c`) | Branch (`784070b`) |
|---|---|---|
| Build | up to date (pass 5's build of main's code) | succeeded as authored, no fixes |
| Self-test | 213 / 214 | **215 / 217** (run 2); 211 / 215 run 1 |
| Self-test, 4-bot FPS | 154.4 | 156.8 (run 2); 107.1 run 1 |
| Sound variations loaded | 186 | 191 |

- **The three new checks pass** in both branch runs: `A round 50 cm from your head cracks past`, `...one 4 m away is
  silent`, `...and one that hits you is not a near miss`.
- **Known failure, in both builds:** `Hands never pass through guns` (Sidearm 3, third-person BR 1), unchanged.
- **Run 2's other failure:** `The eye trails the step` (largest trail 8.42 cm, needs over 10; the eye change was 6.16 cm
  against a 30 cm curb, so the eye did trail). This check is frame-rate sensitive and has failed on and off before
  (see `COORDINATION.md`); nothing in this branch touches movement or the camera.
- **Run 1** was the first game run in a fresh worktree (cold caches, 107 FPS). Three reload checks failed with
  "pose not sampled" (`The extracted magazine releases...`, `A fresh magazine is carried...`, `The reload keeps the
  carried magazine and palm in frame`): a hitch skipped the frames they sample. They passed in run 2, and the branch
  doesn't touch reloads. The eye-trail check passed in run 1. Both reports are kept.
- **FPS:** 154.4 vs 156.8 is noise. A near miss is one short sound at most every 50 ms.

No new check failed, so there were no fix rounds.

## Near miss in a live run (desktop step)

The self-test calls `PlayNearMiss` directly, so it can't show that a real shot reaches it, or that the wave plays. I
added a desktop-only step (`-SBFeel6Watch -SBTestFilter=Feel6`): a soldier 15 m in front of the local player fires
Battle Rifle bursts (real server shots, drawn through `MulticastShotFX`), and the step counts the audio components
playing an `SFX_NearMiss_*` wave. `Feel6Watch.txt`, **2/2 pass**:

- Banks: 191 variants loaded, missing none.
- **A burst aimed 60 cm right of the player's eye:** 2 near misses counted, **2 `SFX_NearMiss` waves playing at
  once**, 0 damage taken.
- **A burst into the player's chest:** 19.5 damage taken (all three rounds hit), **0 near misses counted, 0
  `SFX_NearMiss` playing**.

One thing to know: the miss burst was three rounds but only two cracked. The burst spacing (55 ms) is close to
`PlayNearMiss`'s 50 ms limit, so a frame hitch that fires two rounds in one frame drops one. That seems fine (two
cracks still read as a burst), but if every round should crack, lower the limit to about 30 ms.

## Casings: Sidearm and Battle Rifle re-shot

The pass 5 casing step (`-SBFeel5Watch -SBTestFilter="Feel5 casing"`, with `-SBNoHelp` so the F1 overlay stays off)
fired each gun again (`CasingShots.txt`). Ports, in the gun's own space (Y along the barrel):

| Gun | Pass 5 port | Pass 6 port |
|---|---|---|
| Sniper | Y 25.0 | Y 25.0 (unchanged, as intended) |
| Sidearm | X -2.9, Y 7.0, Z 3.1 | X -2.9, Y 7.0, Z 3.1 (same port; only the throw changed) |
| Battle Rifle | Y 15.7 | **Y 11.1**: 4.6 cm further back |

- **Sidearm, lower throw** (`fp6_sidearm_0/100/200.png`, compare pass 5's `fp5_sidearm_100/200.png`): at 0.2 s the
  case is at about (1180, 350) on the 1280x720 screen, where pass 5's was at (1215, 152) near the top right. It's now a
  low flip that stays a little above the slide's top edge and drifts right. It reads as a pistol now. It only just
  clears the slide, so 0.65 is about as low as `CasingThrow` should go.
- **Battle Rifle, port further back** (`tp6_br_0.png`, 3x crops `tp6_br_0/100/200_zoom.png`; compare pass 5's
  `tp5_br_0_zoom.png`): at the first casing the case sits on the receiver's right face under the rear of the scope,
  about 18 screen pixels (4-5 cm) further back than pass 5's. By 0.2 s two cases climb above the scope's rear. That is
  closer to where a real ejection port sits.

## Changed on the desktop branch

- `Content/Shieldbreak/Audio/SFX/SFX_NearMiss_01-05` (5 new imported assets, LFS).
- `ShieldbreakSelfTest.cpp`: the near-miss desktop step above, behind `-SBFeel6Watch`. It doesn't change the normal
  self-test.

## Files

- Reports: `SelfTest-baseline.txt`, `SelfTest-branch.txt` (run 2), `SelfTest-branch-run1.txt`, `Feel6Watch.txt`,
  `CasingShots.txt`.
- Shots (Crucible): `fp6_sidearm_0/100/200.png`, `tp6_br_0/200.png`, crops `tp6_br_0/100/200_zoom.png`.
- Build and run logs are in `Saved/Logs/fp6/` in this session's worktree on the desktop (not committed).
