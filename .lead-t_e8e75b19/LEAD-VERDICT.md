# PASS-offline only | 40 cm curb support | t_e8e75b19

Decision: the test-only correction closes the two zero-contact false greens in the model. It does not demonstrate a working game build, real collisions, movement correctness, frame cost or readiness to launch or adopt. This is the review of t_dc63ec5f → t_f7e010f9 → t_69133c34 (#195); triage stays with the routine.

## Provenance and scope

Private detached `2121bcf1c43a9d02a90e3f32a70ae0732065c42e`, tracked status clean; only `.lead-t_e8e75b19/` untracked. Both `git diff --check` comparisons returned 0. Source changed only in the 40 cm step of `Source/Shieldbreak/Test/ShieldbreakSelfTest.cpp`: +15/−4 vs `b744d60a7a4506f772b0c8b8110a648485dd4a11`, +27/−1 vs `b951fbe32615f186dabb29a1b6701e8e0a8d2c37`. Other differences are coordination and `docs/playtests/curb_height_witness/` only. Checked against Git blobs, not just the notes' earlier implementation SHA. The rest of the file is identical after excising that step. The press and its gates, sample timing, four original checks (entry, one start/scrape and never airborne, landing/slide/speed, penetration), thresholds, MinChecks 4 and 8 s are unchanged. No camera, filter, cvar, movement, config or tool delta.

| SHA-256 input or cut | Digest |
|---|---|
| HEAD SelfTest (blob `f5ce7a5c71cf06171669af62f1090a8ab9f2488d`) | `9c753acc1591dd6ed6e02f03e2fa3da59e3ab06e9c88a2195b0557eb6531ac7e` |
| `../curb-witness-qa/.qa-t_69133c34/QA-VERDICT.md` | `106ad1717c07c2d4298c8107e0c5816f48779b8a750b8368f6356247c653a534` |
| HEAD curb block | `6777b8855281060c9d4ec1719a115b6eec63d5cc73728203f9210b23b8653b2c` |
| Runner, all three revisions | `d5a97b9ac727035e02f5fceb30b4ea81a54ff5d5845f0615c62d52b92f33608c` |

## Why a fresh hit matters

SelfTest:279–312 returns the scaled BlockAll cube actor or null; FloorZ ignores spawned actors. The weak handle is captured on spawn and resolved again at the eligible frame. Lines 5192–5205 press once and return before sampling. Lines 5235–5245 keep the pre-clear X, 40 ± 3 cm pawn gap and nonfalling gates, then use local `FFindFloorResult Support` via `Move->FindFloor(Loc, Support, false)`. A live curb, walkable blocking result, exact actor equality and impact Z 40 ± 3 cm above the runway must coincide on at least one frame. No cached `CurrentFloor` supplies the witness. This is a floor-query witness, not a measured physical contact impulse.

`ShieldbreakMovementComponent.h:7,17` inherits the engine API. `ShieldbreakMovementComponent.cpp:402–406,436–444` uses this three-argument form internally, notes that slide can leave CurrentFloor stale, and refreshes it conditionally. That corroborates call shape, not external visibility. The model treats false as a fresh query, true as deliberately returning the cache, and `IsWalkableFloor()` as blocking AND walkable. It does not prove UE 5.8.4 public access, default arguments, weak-handle lifetime, sweep/line/perch hit identity or impact data. An exact build and runtime evidence remain necessary.

## Replays (step PASS/FAIL counts; not process exits)

Lead ran verbatim Git fixture and runner cuts in Engine's report-derived stub world, adding a competing cache on valid fresh support and a cache-sensitive stub. A separate raw scorer with no Engine parser imports verified case coverage, source cuts, one-edit mutants, press counts, each named verdict and invariant non-witness output. **612/612 HEAD cases matched**: 34 scenarios × 30/60/120 Hz × six clock origins. The two counterexamples keep on-trace frame records, not just nominal FPS. The physical contacts below are modeled support classifications, not UE observations.

| Situation at every rate and origin | b744d60 | HEAD | HEAD minus actor equality | Cache-forced model |
|---|---|---|---|---|
| Y=300 separate shelf, zero curb | 4/0 | 4/1 | 4/0 | 4/1 |
| Same lane, same height, different actor, zero curb | 4/0 | 4/1 | 4/0 | 4/1 |
| Cached curb / fresh other | 4/0 | 4/1 | 4/0 | 4/0 |
| Cached other / fresh curb | 4/0 | 4/0 | 4/0 | 4/1 |

Every 4/1 above failed only “crossed the 40 cm curb top before clearing its edge.” Each shelf/swap run had one press, zero curb supports and 16/32/64 alternate eligible frames respectively at 30/60/120. QA's independent shelf trace counted 12/24/49 alternate frames; these are different model inputs, not conflicting verdicts. The actor-only mutant restores 90 false greens across the larger matrix (shelf, swap, stale, pre-press-only, null hit actor). The cache mutant flips 36 cases in opposite directions. See `check1.txt` for exact one-line diffs, rates, counts and 198 baseline verdict differences.

- Clean on, no sample in the final 20 cm before the edge, and valid 37.5/42.5 cm tops: 4/0. Off: 2/2, only never-airborne and landing/slide/speed, no witness failure. All six recorded arms had an exact summary + checks match for at least one clock origin; the verdicts, not every numeric detail, agree across origins.
- Pre-press-only, post-clear-only, flat, wrong/NaN pawn heights, absent curb collision, unwalkable, nonblocking, null hit actor, destroyed curb (including null/null), low hit and hover: 4/1. Falling-only top: 3/2 (witness and airborne). Null spawn or pawn: no press, 0/2 including 1 of 4 guard.
- Early end on top: 3/1 (landing). No slide despite a press: 1/3. Both hitches: 0/2 with 8 s timeout and 0 of 4, no fresh queries. `timeout_hitch` pressed once; `zero_press_timeout` never pressed.

## Execution and reproducibility

Read-only board gate first. Keel released; Grip 22:00 EST and Keel 22:15 EST scheduled. The initial run1 gate exited 1 before compilation when an unrelated ready card appeared. Verified it was unreserved private WSL-only RC review; the scratch guard then allowed only that exception, retaining the >300 s reservation buffer and checks before every cut. Run2 began 21:52:59 EST on 2026-12-12; last compile gate 21:53:02 EST. No compile during or near a reservation. One CPU, nice 19, serial. No Windows/UE/desktop, GPU, lease, network, credits, publication or tracked edit.

From `$HERMES_KANBAN_WORKSPACE` with `d=.lead-t_e8e75b19` (run2 was fresh; do not overwrite or bypass the live card guard):

- `nice -n 19 taskset -c 15 timeout 30s python3 -I -B .lead-t_e8e75b19/replay.py run2` → 0. `run2.txt` contains the gates and child commands. For each `base`, `head`, `noactor`, `cached`, `timeout 6s g++ -std=c++17 -O0 -Wall -Wextra NAME.cpp -o NAME` then `timeout 2s ./NAME cases` → 0 each. Compiler g++ 15.2.0. Negative controls are detected in fixture output, not process failures.
- `nice -n 19 taskset -c 15 timeout 5s python3 -I -B .lead-t_e8e75b19/check.py run2` → 0. This is readback only. `run2/*.log`, `run2/cases` and generated C++ are included; no binaries needed to audit.
- `audit.txt` records the exact `nice -n 19 taskset -c 15 timeout 6s bash -ec ...` status, SHA-256, scope, diff and `replay.py --audit` command → 0. Individual evidence fingerprints are in `SHA256SUMS`.

**Holds unchanged:** b951fbe full smoke 223/1, FPS and instrumented pilot held. Any proposed head needs a new independent exact UE build, `-SBTestFilter="over a 40 cm curb"` at 30/60/120 with same-binary `sb.SlideKeepsStepDown 0` controls against on, green full smoke, and matched fixed-view and four-bot timings. No launch, adoption or merge decision.
