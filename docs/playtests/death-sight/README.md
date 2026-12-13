# Death camera: near-pillar sight during a wall-driven turn (card t_00ff2e28)

This is an offline model only. It compiles the verbatim `UpdateDeathCamera` slice against the unchanged 2026-12-10
stubs, with fixed geometry. It says nothing about Chaos, camera blending, Unreal, Windows, footage, gameplay or FPS.

## Sampled vs analytic (read this first)
- **exact** (new) tests the closed segment Pivot..Eye against the closed box with the slab method, and nothing else.
  It is analytic.
- **sampled** is the `Blocked()` of `death-static-turn/model.cpp:64-69`: 499 interior points, each of which must be at
  distance 0 from the box. It is a sample, not analytic. `death-static-turn/README.md:3` calls the sight line
  analytic. That label is wrong, but the file is left as it is and is not rewritten.
- The model reports both, per box and per frame, and counts any frame where they disagree (`witness_disagree`). In
  all 84 fixture runs here, for base and for the candidate, they agree on every frame. Agreement here does not make
  the sampled test analytic in general.
- Camera sweeps keep the old sampled sphere stub (1000 steps), so paths can be compared with the old suites.
  "Eye" means the camera point is inside a box. "Radius-20" means the camera point is less than 20 cm from a box,
  which is exact point-box distance.

## Reproduction on 40af613 (base)
No living soldier. The body settles for 1 s on side 0, then the pelvis drifts Y 0 -> +24 cm at 60 cm/s. The near
pillar x[-145,-115] y[34,60] takes side 0 away, and the camera turns from side 0 (behind) to side 1 (135 deg) on
tick 8/15/29 at 30/60/120 Hz.
- Both spots are swept clear from the pivot, and the t_a280b3ae path sweep from Current to Desired is clear. The
  straight ease between them still looks at the body through the near pillar.
- At 30/60/120 Hz the base loses sight for **2/5/9 frames**, exact and sampled alike, with eye 0 and radius-20 0
  (ticks 9-10, 17-21 and 34-42).
- The same happens with the second pillar displaced to y[275,335] (`disp`). That row clears the camera but not the
  sight.

## Change (`UpdateDeathCamera` only, +5/-1)
The change applies on a non-snap side change with `sb.DeathCamClearSoldiers` on, and only when the existing path
sweep is clear.
- It makes one more radius-20 sweep (the existing `Sphere` and `PathParams`, so live soldiers are ignored). The sweep
  runs from the pivot to `Current + (Desired - Current) * 0.25`.
- On a hit it cuts to `Desired`, exactly like a blocked path.
- The new sweep short-circuits behind the path sweep, so a turn whose path is blocked costs nothing extra.
- Unchanged:
  - with the CVar off;
  - on steady frames;
  - on snap frames;
  - camera mode, controls, physics, soldier handling and the prior harnesses.

To revert it, delete the `||` line. `mut_sight` does exactly that and reproduces base byte for byte.

## Run
    python3 -I -B docs/playtests/death-sight/run.py OUTDIR [BASE_REV=40af613d8f96...]

Run it from a clean repository root. The runner does three things:
1. **Freezes the old suites.** `git archive BASE_REV` unpacks the unmodified `death-static-turn/run.py` and
   `death-wall-easing/run.py`, with their stubs and source, and runs them there with `GIT_DIR` set. They must give
   135/135 and 260/260. Their old expectations stay pinned to the old head, including the deliberate near-only
   baseline occlusion of 2/5/9.
2. **Cuts slices fresh** for these variants:
   - `base`;
   - `cand`;
   - `mut_sight`, which removes only the new sweep;
   - `mut_always`, which cuts on every side change;
   - `f015`/`f020`/`f030`/`f035`/`f050`, which change the fraction.
3. **Compiles and runs** `model.cpp`, `sensitivity.cpp`, the old static and wall models and the old walk/stand
   harness against those slices, with `-Wall -Wextra -Wshadow -Werror -fsanitize=undefined`.

Every command is logged with its UTC start and end times and its exit code. `commands.log` is closed before
`SHA256SUMS` is written.

## Results (evidence/run1, clean 85a43e7, 717/717)
- **Default, on, near and disp:** sight is exact 0 and sampled 0, eye is 0 and radius-20 is 0 at every rate (base
  2/5/9). The turn tick is the same, and the turn is cut on that tick by 222.84/222.41/222.19 cm. That is the same
  cut the far-pillar case already takes. It is the largest displacement in these rows; base eased at most
  37.14/18.53/9.26 cm per frame.
- **Queries:**
  - Turn frame: 4 -> 5 sweeps.
  - Steady frames: identical (59/119/239, at most 1 per frame).
  - Settle: identical.
  - On the turn frame the new sweep hits the near pillar.
- **Clear forced turn (`clear`).** The pillar is mirrored to y[-60,-34] and the drift is -Y, so the 0 -> 1 turn moves
  away from the pillar.
  - On base it is genuinely clear: eye, radius-20, exact and sampled sight are all 0.
  - The candidate still eases. Every raw frame equals base except the turn-frame query count (4 -> 5; that sweep is
    clear). The largest step is 34.39/17.21/8.61 cm.
  - `mut_always` (unconditional cut) is caught on it with a 206 cm jump.
- **Unchanged rows.**
  - `both` and `shifted` (positive crossing control, y[145,205]): the path sweep hits, so they are byte-identical to
    base with no extra query.
  - `none` and `far`: no turn, so they are byte-identical.
  - Every CVar-off row is byte-identical, including off near/disp at 2/5/9.
- **View ownership.** The view is the death camera on every scored frame. In the `own` mode the controller resets
  the view to itself on tick 2, and it is taken back. A foreign camera holds the view on ticks 3-4, and it is left
  alone and the camera does not move. Base and candidate behave the same. With these takeovers the candidate still
  has 0 blocked sight in every on row.
- **Old programs against the candidate.** These are explicit, row by row:
  - Old static model (135 suite): only `on=1 near=1 far=0` changes, and that change is intentional. Sampled near
    sight goes 2/5/9 -> 0, with one extra sweep (a hit) and the cut. Only path, end, sight and the counts differ.
    The other 21 rows are byte-identical.
  - Old wall model (260 suite): soldier-driven turns with a clear path (`on=1 pawn=1 wall=0|2`) take the one extra
    query, and only `run_sweeps` differs. The other 30 rows are byte-identical. Eye, radius-20 and pawn counts are
    unchanged everywhere.
  - Walk/stand harness: byte-identical to `harness_out.txt`.
  - `mut_sight` equals base in all three.

## Tradeoff (sensitivity.cpp, analytic sight only, 3024 runs, each run turns at least once)
This is one pillar of varied x, width and depth, 34 cm from the body's line, on the drift side (crossing family) or
mirrored (clear family). The drift is 24 or 48 cm at 30-240 cm/s, at 30/60/120 Hz.

| fraction | fixed / base-blocked runs | missed (residual frames) | clear turns cut anyway | runs with a step > 230 cm (base 18) |
|---|---|---|---|---|
| 0.15 | 924/924 | 0 (0) | 78 / 2100 | 120 |
| 0.20 | 924/924 | 0 (0) | 78 / 2100 | 120 |
| **0.25** | **924/924** | **0 (0)** | **72 / 2100** | **114** |
| 0.30 | 924/924 | 0 (0) | 54 / 2100 | 102 |
| 0.35 | 900/924 | 24 (32) | 52 / 2100 | 100 |
| 0.50 | 730/924 | 194 (481) | 4 / 2100 | 80 |

- 0.25 is in the middle of the zero-miss band in this family. 0.30 sits next to its edge, and 0.35 already misses.
- At 0.25, no run gets worse in eye, radius-20 or sight. Side changes and steady query counts are identical, and
  there is at most one extra query per side change.
- The largest step in the family is 528.26 cm, against 403.45 cm on base. It is bounded by the chord between two
  candidate spots (2 x 280 cm).
- The cost is a cut instead of an ease in about 3.4 % of turns that were already clear, and more large cuts.
- The test is a sampled single ray with a 20 cm margin, not an exact test of the swept triangle. A probe of a
  zero-radius ray at the midpoint fixed nothing in the fixture, so the margin is what catches it.
- Outside this family it can miss, or cut when it doesn't need to. The size and comfort of the cut need on/off
  footage.

## Residuals (not covered by the passing authored checks)
The authored checks pass. These are real costs that the checks do not fail on, and they are reported separately.
The numbers are taken from `evidence/run1/{base,cand}/sens.txt`. Columns: hz xc w depth dir drift speed |
side_changes sight eye sphere max_step turn_sweeps steady_sweeps.
- **Clear two-turn witnesses (Lead pre-review).** These are clear on base, with no sight, eye or radius-20
  failures, and the candidate replaces an ease with a large cut:
  - `30 -50 60 26 1 48 60`: base `2 0 0 0 80.02 12 438`, cand `2 0 0 0 275.77 14 438`.
  - `60 -50 60 26 1 48 120`: base `2 0 0 0 85.62 12 798`, cand `2 0 0 0 317.23 14 798`.
- 42 of the 72 unneeded cuts in the family are runs like these: two side changes, clear on base, with the candidate
  making the larger step.
- This run is preserved as it is. The fraction was not re-tuned against these cases. Whether these cuts are
  acceptable is a footage and review question.

## Evidence
`evidence/run1/` is a byte-exact subset of the clean run at 85a43e7, together with that run's own `SHA256SUMS`, which
covers all 161 files.
- Verify it with `cd evidence/run1 && sha256sum --strict --ignore-missing -c SHA256SUMS`.
- `base/sight.txt` and `cand/sight.txt` are the raw per-frame lines (`F mode,case,hz,on,tick,side,turn,queries,eye
  xyz,pivotY,step,box0 eye/r20/exact/sampled,box1 ...`) followed by the `S` summaries.
- The `solve.inc` files are the exact slices that were compiled.
- The full run directory, including the frozen-suite outputs and the `mut_always` raw lines, is archived outside the
  repository with the board handoff.

## Limits
- WSL model only. There is no UBT/MSVC, SelfTest, bot match, footage or FPS evidence.
- It does not authorize adoption, merging or live work. The Windows, QA and review gates of the previous cards
  still apply.
