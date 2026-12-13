# Death camera: no easing through a pillar on a soldier-driven side change (card t_56ed66f8)

Offline model only (g++ on WSL, Unreal stand-ins). Not UBT/MSVC, not Unreal, no bots, no FPS.

## Defect (base `bb5da58`)
A soldier (capsule R40/H92) walks from y -180 to -60 at 240 cm/s into the settled side-0 spot (-280, 0, 160).
`InsideSoldier` rejects it and the camera picks side 1 (-198, 198, 160). Both radial sweeps from the pivot are
clear, but `VInterpTo` then eases along the straight chord between the two spots, which nothing sweeps. With a
pillar at x[-259,-219] y[70,130] z[0,400], the eye is inside solid for 3/7/15 frames at 30/60/120 Hz. The camera
sphere overlaps it for 6/13/27 frames, and the camera-to-pivot line is blocked for 4/7/16 frames.

## Change (`UpdateDeathCamera` only)
The change applies only when `sb.DeathCamClearSoldiers` is 1, the kept side was just rejected because its spot is
inside a living soldier, the side actually changed this frame, and the camera is not snapping. On that frame the
function makes one sphere sweep from the current camera spot to the new spot. That sweep uses the existing query
params, and also ignores living soldiers, because `InsideSoldier` already keeps the eye out of them. If the sweep
hits something, the camera cuts to the new spot instead of easing. That spot was already swept clear from the
pivot, so the cut adds no penetration and no blocked sightline.

- **CVar 0:** this code is never reached (`bLastInSoldier` stays false), so behaviour is identical to base.
- **Steady frames:** no extra cost. The only addition is one boolean store per `Clearance` call.

## Run
From the repository root (the output directory must not already exist):

    python3 -I -B docs/playtests/death-wall-easing/run.py Saved/Engine/t_56ed66f8/run1

The slices are cut fresh on every run. `decl.inc` and `solve.inc` are taken by text markers from both
`git show bb5da58:Source/...` and the working-tree source, and the expected cut string is asserted to occur
exactly once. Nothing is frozen, so a run cannot test a stale slice.

The base slices, the candidate slices and a mutant (the candidate with the cut removed) are each compiled
`-Wall -Wextra -Wshadow -Werror -O0` with UBSan, against two programs:

- `model.cpp`: 3 rates × CVar 0/1 × no wall / pillar / pillar displaced to y[270,330] × soldier absent/present;
- the old walk-through/stand-over `harness.cpp` from `2026-12-10_deathcam_soldiers`.

## Result (`evidence/verdict.txt`)
260/260 checks passed; `run.py` exit 0.

- **Base and mutant:** RED on the crossing, at 3/7/15 eye frames.
- **Candidate, crossing case:** 0 eye-in-box, 0 sphere-overlap, 0 eye-in-pawn and 0 blocked-sightline frames.
- **Candidate, all 33 other cases:** each case's camera path hash, end position and side are identical to base.
  - These include CVar 0, no wall, the displaced pillar and no soldier.
- **Sweeps:** settle sweeps are identical. There is exactly +1 sweep per run when CVar 1 and a soldier is
  present (one soldier-driven side change), and +0 otherwise.
- **Old walk/stand harness:** output is byte-identical between base and candidate, and equal to the archived
  `harness_out.txt`.
- **Lead's `native-size.cpp`:** source SHA256 c541972a…ff12, copied and compiled against the fresh slices.
  - Base: exit 2, byte-identical to the Lead's `native-size.txt`.
  - Candidate: exit 0, `models_with_eye_in_solid=0`, `failing_controls=0`.
  - Mutant: exit 2.

## Manifest integrity (card t_8aec937a)
Up to `ab3a0b8`, `run.py` wrote `SHA256SUMS` while `commands.log` was still open and unflushed, so the manifest
listed the empty-file digest and `sha256sum --strict -c SHA256SUMS` exited 1 on every run (Lead repro). `run.py`
now closes the log once the 13th command has run, before the verdict and manifest. Nothing else changed: same
commands, same entries, same verdict. `log_integrity.py OUTDIR` checks this after each runner process exits:

- the unfixed `ab3a0b8` runner still fails the manifest check (RED);
- the fixed runner, in a plain path and in a path with spaces, passes `sha256sum --strict -c`, lists exactly the
  26 expected names, and has a nonempty log with 13 commands and 13 exits (all 0) in the expected order;
- raw `model.txt` for base/cand/mut and `verdict.txt` (260/260) equal the committed evidence;
- on disposable copies, a one-byte edit of `commands.log` or `verdict.txt` and a truncated log are all rejected.

Result: `evidence/log-integrity-verdict.txt`, 34/34. Command hashes differ between paths, because each log
records its own output directory.

## Caveats
- **Model, not the engine.** Collision is point-sampled, the geometry is static, there is one soldier, and the
  body is still.
- **Wall-driven side changes:** a side change caused by geometry alone (the body rolling) still eases unswept,
  exactly as on base. That case is out of scope for this card.
- **Uncovered paths:** if the target spot moves later in an ease that was clear when it started, the path is
  not re-swept.
- **Not covered by this evidence:** Unreal builds, SelfTest, bot matches, FPS and live play.
