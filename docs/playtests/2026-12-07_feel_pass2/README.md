# Feel pass 2: desktop test (2026-12-07)

Claude ran this on DESKTOP-888HMR5 (UE 5.8). It tests branch `claude/project-thread-lhufb5` (PR #26) at `c549878` against its base, main at `b9312bd`.
The results and fixes are on branch `claude/project-thread-lhufb5-desktop`.

The runs used a clean worktree, with the local-only content folders (Megascans, MSPresets, Custom, PhysicalMaterials, Meshes and the two Fab packs) junctioned in from the main checkout. Builds used `-MaxParallelActions=2`.

## Numbers

| | Baseline (`b9312bd`) | Branch as authored (`c549878`) | Branch with desktop fixes |
|---|---|---|---|
| Self-test | 194 / 198 | 202 / 205 | **204 / 205** (two runs) |
| Self-test, 4-bot FPS | 97.2 | 124.1 | 122.2, 117.7 |
| Keel first-person fixed view FPS (`VisualShots.bat FP`) | 91.3 | 99.7 | not rerun (fixes are a seeded value and test code) |

- **Baseline failures:** the known `Hands never pass through guns`, plus three reload-sampling checks (`release pose not sampled`, `fresh grasp not sampled`, `carry pose was not sampled`). The baseline was the first game run in a fresh worktree (first-load hitches), and these checks passed in every branch run, so they look like timing flakes. That is not confirmed.
- **Only failure left:** `Hands never pass through guns`. It lists Sidearm 3 and third-person BR 1, as before. The final run also listed Sniper `index_03_l`, which feel pass 1 also saw now and then.
- **FPS:** the branch is not slower. The gap in its favour is desktop noise, not a speed-up: the blast flinch loops over characters only when a grenade goes off, and the sprint carry is a lerp per character.

## The new checks (final run)

All pass:
- A grenade blast 3 m away rocks the body: peak 6.87 degrees (idle difference 0.00)
- A shield break staggers the body and dips the knees: peak 5.85 degrees, knee dip -4.31 cm
- A sprinting soldier carries the rifle low, leaned into the run: carry 1.00, rifle pitch -29.95 degrees, lean 4.99 degrees
- Starting a run leans the body forward: peak 4.29 degrees; a steady run is upright again (0.00)
- A shield hit while zoomed descopes: zoomed before 1, after 0
- ...and so does a health hit with the shield down: health 44 -> 39, zoomed after 0

## Fixes made on the desktop

1. **The first hit after every spawn never descoped.** `UShieldHealthComponent::BeginPlay` sets full shield and health and broadcasts them. That runs inside the character's `Super::BeginPlay()`, before the character binds `HandleShieldChanged`/`HandleHealthChanged`. So `LastShieldValue` and `LastHealthValue` stayed at -1, and the first hit only recorded the value. After that, descopes worked. This bug was already on main for shield hits, and players would have hit it in real games: the first shot taken in each life didn't descope. Both values are now seeded from the component when the character binds (`ShieldbreakCharacter.cpp`).
2. **The blast/stagger test's calm reference stood off the floor.** The reference soldier C was at RangeB + 14 m on Y, past the arena's +Y side, and its spine read 32 degrees from B's at idle. The blast check passed only on top of that offset. The stagger check took its reference mid-reel and failed (peak 32.9 against 32.0). C now stands at `RunwayStart`, which is clear floor about 48 m from the blast. The idle difference is 0.00, and both checks pass on their own terms: 6.9 and 5.9 degrees.
3. **Shots added** to the self-test (fixed `FeelCam`, removed after each step): `tp_blast_reel` and `tp_shield_break_stagger` 0.12 s after the blast and after the stagger, and `tp_sprint_carry` 0.9 s into the sprint, from ahead and to the side.

## Shots (Crucible test range)

- `tp_sprint_carry`: the rifle is down across the chest, muzzle low, and the body leans forward into a running stride. It reads as a sprint carry, not an aimed run. The camera ended up level with the soldier rather than ahead of it, so the lean is seen side-on.
- `tp_blast_reel`: the blast's light pools on the floor to the soldier's side. The soldier is still upright and aiming; the 7 degree reel barely shows in a still.
- `tp_shield_break_stagger`: the scorch mark is on the floor. The stagger, like the flinch in feel pass 1, is too small to see in a still and needs judging in motion.
- Every shot shows "RESPAWN IN" on the HUD (the local player is dead during these steps). It's harmless.

## Reports

The self-test and shot reports from this run (`SelfTest-baseline.txt`, `SelfTest-branch.txt`, `SelfTest-branch-fix1.txt`, `SelfTest-branch-final.txt`, `SelfTest-Shots-Keel-fp-*.txt`) and build logs are in the worktree's `Saved/Logs/feel2/` on the desktop. They aren't committed.
