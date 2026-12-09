# Physics pass 7: desktop test (2026-12-08)

Claude ran this on DESKTOP-888HMR5 (UE 5.8), 2026-12-08 23:46 to 2026-12-09 about 00:35 UTC. It tests branch
`claude/project-thread-lhufb5` (PR #36) at `3526488` (main `db7a07e` plus frame-rate independent step smoothing and
ragdolls that pile up). The results are on branch `claude/project-thread-lhufb5-desktop`.

**Where it ran.** The baseline used the gun look pass worktree `.claude/worktrees/happy-sutherland-f37a0f`, whose
binaries are main `a35d388`'s code (`ce88f1a` has the same tree). The branch ran in this session's own worktree
`.claude/worktrees/happy-feistel-d8d4d0` (fresh, full build), with the local-only content folders junctioned in from
the main checkout. Builds used `-MaxParallelActions=2`. One Unreal process ran at a time and nothing else used Unreal.
The baseline has the gun look pass and the branch doesn't; that pass cost nothing measurable, so the FPS figures are
still comparable.

## Numbers

| | Main `a35d388` | Branch |
|---|---|---|
| Build | up to date | compiled as authored (122 s, fresh), no fixes |
| Self-test, normal | (pass 6: 215/217) | 211/216 run 1 (cold), **216/218** run 2 (with the test fix below) |
| Self-test, `t.MaxFPS 40` | | 216/218 (before the test fix) |
| Keel Team Slayer, 4 bots, 75 s | 108.9 / 113.6 | 111.5 / 114.4 |
| Keel first-person fixed view, 1280x720 | 110.3 | 116.0 |
| Self-test 4-bot match (Crucible) | | 106.1 run 1, 158.0 run 2 |

No measurable cost. Branch run 1 was the first game run in a fresh worktree (106 FPS in its bot match).

## Step smoothing: "The eye trails the step" passes at every frame rate

| Run | Frame rate | Largest eye change | Capsule frame | Largest trail | Result |
|---|---|---|---|---|---|
| Self-test run 1 | ~106-150 | 3.17 cm | 12.56 cm | **20.88 cm** | pass |
| Self-test, `t.MaxFPS 40` | 40 | 8.05 cm | 14.66 cm | **19.37 cm** | pass |
| Self-test run 2 | ~150 | 2.38 cm | 8.25 cm | **17.70 cm** | pass |

(The curb is 30 cm; the check needs a trail over 10 cm. Feel pass 6 failed it at 8.42 cm.) "...and settles back"
passed every time (0.00 cm after 0.6 s). The other movement checks that ride steps pass too (slide up a 20 cm curb,
crouch camera, feet on a step's edge).

**Desktop walk step** (`-SBPhys7Watch -SBTestFilter="Phys7 walk"`, new, see below). It walks a local soldier in first
person and logs every frame (capsule rise and run, the floor normal, eye height, step offset) to the CSVs here.

- **Keel ramps** (23.6 and 26.6 degrees, 800 and 700 cm long, up and down): **step offset 0.00 cm on every one of
  132-163 slope frames**, and the eye's vertical speed matched the capsule's to 0.01 cm/s. Same at 40 FPS (45-51 slope
  frames each). So no lag and no bob on slopes, including the flat-to-ramp and ramp-to-flat edges (the offset stayed
  0.00 for the whole walk).
- **Stairs and a curb** (spawned on Crucible's runway: four 15 cm steps up to a 60 cm landing and four down, and a
  30 cm curb):

| Walk | ~150-165 FPS: trail / eye frame / capsule frame | 40 FPS: trail / eye frame / capsule frame |
|---|---|---|
| Stairs up, 4 x 15 cm | 14.65 / 2.46 / 4.42 cm | 18.64 / 7.98 / 12.08 cm |
| Curb, 30 cm | 19.40 / 2.55 / 9.08 cm | 19.37 / 8.05 / 14.66 cm |
| Stairs down | 14.25 / 2.00 / 4.25 cm | 19.80 / 8.12 / 11.60 cm |

  Every frame of a step-up is caught at both rates (the eye rises in a smooth ease, never the capsule's jump), and the
  offset is back to 0.00 cm 0.6 s after each walk. At 40 FPS the eye moves more per frame simply because each frame is
  2.5 times longer.

## Pile-up

**The physics-asset copy works at runtime.** Every dead body in these runs reports `PA_Mannequin_Ragdoll_0` and
`DoesRagdollPileUp() == 1`; with `sb.RagdollPileUp 0` they keep `PA_Mannequin`.

**Bodies don't slide on their own.** "A dead body lies still once it is down" passes in all three self-tests (pelvis
moved 0.01 / 0.28 / 2.12 cm between 2 and 4 s). In a 4-bot Keel match (`-SBRagdollWatch`, 5 deaths, all running at
6.1-6.6 m/s): the bodies carried 3.2-4.1 m (two fell 2-2.7 m off a ledge) and **all five were at rest (pelvis speed
0-2 cm/s) by 1.3-2.5 s**. That is the same carry as feel pass 4's runners (2.3-4.2 m); nothing kept sliding.

**Why the new self-test check failed as authored.** It failed in both runs (upper pelvis -1.29 cm and -4.03 cm "above"
the lower one). The bodies do collide; the test's drop didn't show it. The upper soldier was spawned standing 2 m
over the lower one's pelvis and killed 0.3 s later. It knelt on the lower body for about half a second (shot
`pile_standing_on_050.png`) and then toppled sideways, so its pelvis ended on the floor 40-60 cm away. That happens
whether or not bodies collide (`pile_standing_off_050.png`: the knees go through instead), so the pelvis-over-pelvis
measure can't tell the two apart. A desktop variant with the same setup measured the same thing (`Pile-standing-on.txt`,
`Pile-standing-off.txt`).

**A limp drop does show it.** Killed a frame after appearing 3 m up, the upper body falls limp:

| `sb.RagdollPileUp` | Upper pelvis lowest, over the lower one's | At 3.4 s | Upper parts resting on lower parts | Upper body moved 1.5-3.4 s |
|---|---|---|---|---|
| 1 | **25.5 cm above** | 43.8 cm off the floor, 26.7 cm above the lower pelvis | 17 at 1.5 s, 16 at 3.4 s | 2.7 cm |
| 0 | 2.6 cm below | 17.5 cm off the floor (on it), 87 cm away | 3 at 1.5 s, 0 at 3.4 s | 47.4 cm (slid through) |

Shots: `pile_on_200.png` / `pile_on_220_above.png` (the white soldier draped over the black one) against
`pile_off_200.png` / `pile_off_220_above.png` (it sinks through; an arm sticks up out of the black body).

**Test fix (committed):** "A body killed over another dead body lands on it" now spawns the upper soldier 3 m up and
kills it after 0.02 s. With it the check passes: **upper pelvis stayed 30.86 cm above the lower one's** (self-test
run 2). `sb.RagdollPileUp` stays at 1.

## Other failures

- **`Hands never pass through guns`**: known, every run (Sidearm 3, third-person BR 1-2, Sniper 1 in two runs).
- **Run 1 only:** three reload pose-sampling checks ("release pose not sampled", etc.): the known cold-worktree
  hitch; they passed in the other two runs.
- **Run 2 only: `A hit jolts the first-person gun` (peak 0.45 deg, needs 0.5).** It passed at 0.81 (run 1, ~106 FPS)
  and 0.69 (40 FPS). It looks frame-rate dependent (run 2 was the fastest, 158 FPS in its bot match), not related to
  this branch, which doesn't touch the flinch. An earlier desktop run saw it at 0.41 once (see `COORDINATION.md`). Worth a look later, maybe sample the
  peak differently.

## Changed on the desktop branch

- `ShieldbreakSelfTest.cpp`:
  - The pile-up check's drop (3 m, killed after 0.02 s), as above.
  - New desktop-only steps behind `-SBPhys7Watch` (use with `-SBTestFilter=Phys7`): **"Phys7 walk"** (Keel's ramps, or
    on other maps spawned stairs and a curb; per-frame CSV in `Saved/Logs/Phys7Walk-<map>.csv`) and **"Phys7
    pile-up"** (the two-body drop, shot side-on and from above; `-SBPileDrop=`, `-SBPileDelay=` and `-SBPileYaw=` set
    the drop). On a map other than Crucible, `-SBPhys7Watch` also adds the feel steps to the map tour so the walk can
    run there. None of this changes the normal self-test.

## Files

- Self-tests: `SelfTest-branch-run1.txt`, `SelfTest-branch-40fps.txt`, `SelfTest-branch-run2-fixed.txt`.
- Walks: `Walk-Keel.txt`, `Walk-Keel-40fps.txt`, `Phys7-crucible-run1.txt` (stairs/curb, plus the first pile step, whose 3-6 s figures are wrong: dead bodies are removed 6 s after death, so it read removed bodies),
  `Walk-Crucible-40fps.txt`, and the per-frame `Phys7Walk-*.csv`.
- Pile: `Pile-standing-on/off.txt`, `Pile-limp-on/off.txt`; shots `pile_*.png`.
- Keel bot match: `RagdollWatch-Keel.txt`, shots `keel_ragdoll_1_300.png`, `keel_ragdoll_4_300.png` (3 s after death).
- FPS: `FPS-main-*.txt`, `FPS-branch-*.txt`.
- Build and run logs are in `Saved/Logs/` in this session's worktree on the desktop (not committed).
