# Death camera: late sight loss (#41) vs. the low-pillar false cut (#42), card t_3d9fb033

This is an offline model only. It compiles the verbatim `UpdateDeathCamera` slice against the unchanged 2026-12-10
stubs, with fixed geometry. It says nothing about Chaos, camera blending, Unreal, Windows, footage, gameplay or FPS.

**Outcome: RETURN, no runtime change.** None of the bounded predicates that were tried satisfies both the #41 and #42
gates while keeping the near-pillar fix of `0354b5b` and its 20 cm margin. The source on this branch is still
`0354b5b` (`ShieldbreakCharacter.cpp` SHA256 `4b4202aa…49bd`). This folder adds the two red controls, a
candidate matrix and the geometric reason for the result.

## Red controls (added before any edit, reproduced on 40af613 and 0354b5b)
- **#41 late sight** (`late`): the existing mirrored clear turn plus a second box x[-165,-145] y[65,85] z[0,400].
  - Pivot line exactly blocked for **4/8/16** frames at 30/60/120 Hz on base, head and the reversal, CVar on and off.
  - Eye, radius-20 and view are clean in every one of those runs.
  - The 0354b5b quarter sweep misses it: this is a pre-existing loss, not a regression.
- **#42 low pillar** (`sp123`): no living pawn, drift 240 cm/s to 24 cm, box x[-195,-185] y[34,44] z[0,123].
  - Head cuts **227.92/227.40/227.16 cm** on the turn tick. Base, the reversal and every off row ease by
    **37.99/18.95/9.47 cm**.
  - Sight, eye and radius-20 are clean on every arm.
- **Tall twin** (`sp400`, top 400): base has real sight loss of **0/1/2** frames. Head cuts and has 0.
  - The QA #279 geometry is therefore not a clear control: some cut here is needed.
- **`sp90`**: no turn on any arm.
- Lead archives #41 and #42, run unchanged from new empty directories against `offline.git`, exit 0. Their outputs
  match the above (#41: 4/8/16 on both revisions; #42: 227.92/227.40/227.16 vs 37.99/18.95/9.47, base z400 0/1/2).

## Candidates
Each candidate replaces only the `||` quarter sweep of 0354b5b. It keeps the place, the gate and the `PathParams`. A
hit cuts to Desired. Gates are scored by `run.py` (`evidence/run1/verdict.txt`, `matrix.json`).

| variant | predicate | #41 late 0 | #42 sp123 eases | sp400 0 | near family missed (single/low) | clear turns cut (single/low) | extra queries / turn |
|---|---|---|---|---|---|---|---|
| head (0354b5b) | radius-20, pivot→chord 0.25 | **no** 4/8/16 | **no** (cut) | yes | 0 / 0 | 72 / 862 | 1 |
| line25 | the same ray, zero radius | no | yes | yes | 200 / 642 | 28 / 56 | 1 |
| r20_50 | radius-20, chord 0.5 | yes | yes | **no** 0/1/2 | 194 / 272 | 4 / 392 | 1 |
| r20_fan3 | radius-20, chord ¼ ½ ¾ | yes | **no** (cut) | yes | 0 / 0 | 72 / 862 | ≤3 |
| line_fan3 | zero radius, chord ¼ ½ ¾ | no | yes | yes | 111 / 341 (late family: 4 worse) | 28 / 56 | ≤3 |
| line_fan7 | zero radius, chord k/8 | yes | yes | yes, see below | 64 / 162 | 28 / 56 | ≤7 |
| line_d40 | zero radius, rays ≤40 cm apart on the chord | yes | yes | **no** 0/1/2 | 90 / 234 | 4 / 8 | ≤14 by construction (+5 in model; family turn frame up to 15 queries vs 8 on head) |
| cross50 | radius-20 across the sight triangle at half depth | no | yes | no | 362 / 664 | 20 / 448 | 1 |
| oracle (reference, not a UE query) | 1001 exact rays, pivot→chord | yes | yes | yes | 12 / 36 | 30 / 58 | n/a |

Every candidate keeps these unchanged:
- off rows, steady and settle query counts;
- the clear cases (none, far, clear, mirrorAlone, innerAlone, offset, emptyNeg), which ease on base's exact path;
- view ownership and take-backs, `both`/`shifted`;
- the authored near/disp/offgrid rows (eye, radius-20 and sight all 0).

The families (`sensitivity.cpp`, single 3024 runs, low 9072, late 648) are where they differ.

## Why no bounded predicate passes (`fan_margin.py`, pure geometry)
- **sp123 vs. sp400.** At the 30 Hz turn of `sp123`/`sp400` the exact sight fan from the turn-time pivot is blocked by
  the tall box only for chord fractions 0.19-0.25. At every one of those fractions the low box is only 6.52-7.74 cm
  from the sight line.
  - A 20 cm margin probe that would see sp400 therefore also hits sp123: it hits at 31 fractions, 0.06-0.36. The one
    exception is a 1-2 cm knife edge near 0.37, which is box tuning.
  - Keeping the margin means sp123 cuts. Dropping it is margin removal, which the amendment forbids.
- **#41 needs the whole fan.** Its occlusion sits at chord 0.55-0.74, where the quarter probe never looks. Fixed rays
  at ½ and ¾ miss it by 7.04 and 0.81 cm. Covering the fan with rays is sampling: whether a ray happens to fall
  inside a box's window depends on the box. `line_fan7` sees sp400 only because its 0.25 ray touches the box's edge
  at distance 0.
- **Even an exact fan isn't enough.** The analytic turn-time fan (`oracle`) still loses 12 single and 36 low
  near-family runs that 0354b5b fixes. The body drifts during the ease. 0354b5b's radius-20 margin absorbs that
  drift, and a margin-free test cannot.
- **Conclusion.** One predicate in this place can either keep the margin, which false-cuts #42, or drop it, which
  loses drift cover in the near family and needs a sampled or dense fan for #41. It cannot do both without per-box
  tuning. A real fix needs a different approach, such as watching sight while easing or a continuous blend. That is
  outside this card's single-predicate scope and its "no extra steady work" rule.

## Run
    python3 -I -B docs/playtests/death-sight-late/run.py OUTDIR
    python3 -I -B docs/playtests/death-sight-late/fan_margin.py

`run.py` (repository root, clean tree) does the following:
- cuts slices fresh from 40af613, 0354b5b, the reversal, the working tree and each candidate;
- compiles `model.cpp` and `sensitivity.cpp` with `-Wall -Wextra -Wshadow -Werror -fsanitize=undefined` (model -O1,
  sensitivity -O2);
- runs every command under `nice -n 19` and `timeout`.

It checks the red controls and the anchor (base/head seven old cases byte-identical to
`death-sight/evidence/run1`), then scores the matrix. It exits 0 when all red and anchor checks pass. It does not pick
a candidate. `commands.log` is closed before `SHA256SUMS`.

## Evidence
`evidence/run1/` holds a subset of the clean run, with its own `SHA256SUMS` for the whole run directory. Verify it
with `cd evidence/run1 && sha256sum --strict --ignore-missing -c SHA256SUMS`.
- `verdict.txt` and `matrix.json` hold the gates per variant.
- `commands.log` records UTC start/end and exit for every command.
- `base/` and `head/` hold the full raw per-frame model output (`F`/`S`/`Q` lines) and the sensitivity rows.
- `*/solve.inc` holds every compiled slice.
- `fan_margin.txt` is the geometry table.
- `lead-repro/` holds the stdout of the unchanged Lead #41 and #42 `check.py` runs (2026-12-13 01:35 EST, both exit 0).

Run1 was made at clean `1d47ac0`, 07:04:48–07:12:09 UTC. It ran 54 commands, every one exit 0, and scored 18/18
red/anchor checks. Its manifest is 99 entries and verifies with `sha256sum --strict -c`; a one-byte tamper on a
copy is rejected. `SHA256SUMS` SHA256 is `c97cce35914e1b21d6a476ef23073cb9edc441cc62c906a8eb0623629a377e3a`.

The full run directory, including the raw output of every candidate, is attached to the board card.

## Limits
- WSL stub model only. The sweep stub samples spheres at 1000 steps; zero-radius queries use the exact slab test.
- Pivot drift is linear Y motion. The model has no ragdoll extent, floor, Chaos or blend.
- The families are the authored grids above and do not cover all geometry.
- No UBT/MSVC, SelfTest, bot match, footage or FPS evidence. Nothing here authorizes adoption.
