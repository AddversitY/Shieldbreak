# 40 cm curb fixture: attribute the top support to the spawned curb (t_f7e010f9)

OFFLINE MODEL ONLY. Nothing here ran Unreal, a game build or the Windows desktop. Results are from g++ builds of the real
fixture code (cut verbatim from `ShieldbreakSelfTest.cpp`) inside a stub world. They are not UE evidence and do not
clear movement, runtime or release.

## Defect (Lead t_dc63ec5f / QA t_3f7b8ec3 RETURN of b744d60)

b744d60's witness counted any frame that was past the curb's front, short of its edge, 37-43 cm up and not falling. It
never asked what held the pawn up. A separate 40 cm shelf beside the lane (pawn at Y=300) and a same-lane, same-height
substitute actor both scored 4 PASS / 0 FAIL at 30/60/120 Hz with zero curb contacts.

## Fix (Source: BuildFeelSteps 40 cm curb step only)

* `FCurbSlide` keeps `TWeakObjectPtr<AActor> Curb`, the actor `SpawnTestBlock` returned. `bCurb` and its null guard
  are unchanged.
* A frame counts toward `TopFrames` only when the old conditions hold (before clearing, X band, gap 40 +/- 3 cm, not
  falling) and a fresh `Move->FindFloor(Loc, Support, false)` taken that frame returns a walkable blocking floor
  (`IsWalkableFloor()`). Its hit actor must be the live spawned curb, and its impact point must lie 40 +/- 3 cm above
  the runway floor. The cached `CurrentFloor` is never read.
* Unchanged: the four checks, MinChecks 4, the 8 s timeout, the press, timing, the INFO lines, the thresholds and the
  cvars. The witness check still records only when it fails. Only its failure detail text names the new requirement.
* `FindFloor` is the public const `UCharacterMovementComponent` query; the movement component already calls it with
  this signature. Whether it compiles under UE was not checked here (no UE build), so QA's exact-head build must confirm it.

## Harness

`attribution.py` reuses `../harness/verify.py` and `../harness/harness_main.inc` unchanged. It cuts the step runner and
the whole curb step verbatim, then extends only the stub world by exact text replacement. The additions are a pawn Y,
`TWeakObjectPtr`, `FHitResult`/`FFindFloorResult`, `FindFloor`/`CurrentFloor`, and a rectangle floor oracle: the
highest active box under the capsule circle within 47.4 cm wins, with the ground always present. All 60 t_3f5978c8
scenarios still run at 6 world-clock origins with their old expectations. Replays must reproduce the six recorded
b951fbe reports byte for byte. 13 worlds per rate (36 runs) are added on the recorded 'on' traces; only the support
changes. A true zero-press timeout is added at each rate, with the hitch in phase 0.

| world | what supports the pawn after the press |
|---|---|
| shelf | separate 40 cm shelf, pawn at Y=300 (QA's case) |
| swap | same-lane substitute, identical box; spawned curb has no collision (Lead's case) |
| stale | swap, but `CurrentFloor` still holds the pre-press curb hit |
| preonly | curb before the press, substitute after |
| nocollide | ground only (no curb hit) |
| unwalkable / invalid / nullactor | curb hit not walkable / not blocking / no actor |
| destroyed / destroyed_null | curb actor dies at the press; substitute (with / without an actor) |
| lowcurb | walkable curb hit at 20 cm while the pawn reads 40 cm |
| hover | pawn reads 46.09 cm over the real 40 cm curb |

Every world must FAIL at every rate and origin, and only on "crossed the 40 cm curb top before clearing its edge" (the
other four checks still PASS). Mutants a1-a5 each remove one part of the attribution; m1-m5 are t_3f5978c8's.

## Commands (repo root, WSL, one CPU at nice 19, serial; new output directories)

```
# RED first, Source at exact b744d60 (blob 48576de):
taskset -c 1 nice -n 19 timeout 300s python3 -I -B docs/playtests/curb_height_witness/attribution/attribution.py \
  $S/red_v3 b744d60=Source/Shieldbreak/Test/ShieldbreakSelfTest.cpp b951fbe=$S/src/b951fbe.cpp
taskset -c 1 nice -n 19 timeout 16s nice -n 19 python3 -I -B $X/lead_support.py $S/lead_red
taskset -c 1 nice -n 19 timeout 28s python3 -I -B $X/qa/qa_independent.py \
  Source/Shieldbreak/Test/ShieldbreakSelfTest.cpp docs/playtests/curb_height_witness/harness $S/qa_red
# GREEN, Source = fix:
taskset -c 1 nice -n 19 timeout 300s python3 -I -B docs/playtests/curb_height_witness/attribution/attribution.py \
  $S/green_v3 b744d60=$S/src/b744d60.cpp b951fbe=$S/src/b951fbe.cpp \
  cand=Source/Shieldbreak/Test/ShieldbreakSelfTest.cpp --cand cand
```

`$S/src/*.cpp` = `git show <sha>:Source/Shieldbreak/Test/ShieldbreakSelfTest.cpp` (b951fbe blob 45e1c30, b744d60 blob
48576de). `$X` = the Lead archive lead-curb-return.tar.gz (sha256 17cd3596...cb3b7), copied and extracted privately;
`sha256sum --check SHA256SUMS` exit 0. Each variant build is `nice -n 19 timeout 180 g++ -std=c++17 -O0 -Wall -Wextra`
and each run is `nice -n 19 timeout 60 <bin> scenarios.txt`. Without `--cand` the script always exits 1, so read its
report.

## Results (13:49-13:51 EST, 2026-12-12)

RED, b744d60 exact:
* attribution.py: exit 1, 0m1.6s. 33 of 36 support worlds pass 4/0 at 30/60/120. All 60 old scenarios and the 3
  zero-press timeouts behave as expected. Only 'hover' fails, through the old gap band. b951fbe: 66 wrong (36 worlds
  + 30 old must-fails).
* Lead lead_support.py: exit 1, `FALSE GREEN: ['swap_30_on', 'swap_60_on', 'swap_120_on']`. Curb 0, substitute 16/32/64,
  fixture output identical to the control.
* QA qa_independent.py: exit 1. The candidate is 30 as expected / 3 unexpected (the Y=300 shelf at 30/60/120: 4/0,
  curb 0, other 12/24/49), which matches the archive.

GREEN, fix: see `evidence/green_*` (exit 0).
