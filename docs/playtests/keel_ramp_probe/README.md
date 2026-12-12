# Keel: lazy SM_FLOOR_08 pack probe in ApplySurface (t_811a7749)

Offline-only check. No Unreal, Windows, Blender, asset, flag or gameplay changes. No FPS, visual or build acceptance.

## Symptom (base c91559ef1c7d29367ad0064d3cd1bf9396abd9c8, ShieldbreakArena.cpp blob b21d999b)
In `ApplySurface` (lines 317-333) Keel computes `bPackRamps` for every face, before style selection. Without
`-SBNoKeelPacks`/`-SBNoKeelPackKit` it calls
`FPackageName::DoesPackageExist(".../SM_FLOOR_08")` even for floor, wall, cover, team and so on, and for the default
alien ramps, which take `MauveDark` without reading it. Only a ramp/slide under `-SBNoKeelAlienSlice` reads the
answer, and only when both pack toggles are on. (#107 reuse.json records this pack mesh as missing locally.)

## Change (ApplySurface only)
`bPackRamps` becomes a capture-less lambda `PackRamps()`, called only in the `-SBNoKeelAlienSlice` ramp/slide arm
of the `Kind` ternary. The flags, their order and short-circuit, the package path and the Frame/Hazard and MauveDark
results are unchanged. There's no caching or static/cross-session state, and the probe still runs fresh on each such call.

## Harness (`harness/`)
- `cut.py` cuts `AShieldbreakArena::ApplySurface` and `ShieldbreakArenaPrivate::SurfaceKind` **verbatim** from
  `git show <rev>:path` or a working tree, using exact single-match anchors, and records the line ranges and sha256 in
  `cut/SOURCE.txt`. `--mutate` applies one named mutation, which must match exactly once.
- `ue_stub.h`: minimal UE stubs. `FPackageName::DoesPackageExist` is the **counted stub**: it records every call and
  path in the real source branch, with no rewritten oracle.
- `test_ramp_probe.cpp` matrix: maps {Keel, Spire (non-Keel)} × 16 flag sets over {SBLegacyKeelHull,
  SBNoKeelAlienSlice, SBNoKeelPacks, SBNoKeelPackKit} × pack asset present/absent × hull MIs present/absent ×
  glow material ± × world materials ± × MID-create failure ± × 19 styles (floor, wall, red, blue, dark, metal,
  bridge, cover, ramp, slide, team, glow, unknown, grass, rock, sand, stone, water, `<none>`) × tile scale 1/2.
  That gives **38,912 cases**. Per case it dumps the full behavior: material set and paths, loads, MID params, return value and
  fallback (`dumps/behavior.txt`), plus the probe calls and paths (`dumps/probes.txt`).
  - Required: Keel, non-legacy, ramp/slide, SBNoKeelAlienSlice. These must have exactly one call when both pack toggles are on and zero otherwise.
    Every other case must have zero calls. Each call must use the SM_FLOOR_08 path.
  - Fixed spot expectations with base semantics: MauveDark on default ramps; Frame only with the pack present and both toggles on; otherwise Hazard.
- `run.sh`: one cut, one `nice -n 19 g++ -std=c++20 -O0 -Wall -Wextra -Wshadow`, one run. Exit codes: 0 GREEN, 1 RED, 2 cut/build failure.
- `verify_all.sh`: base RED, then candidate GREEN, `cmp` of behavior.txt, then 6 mutants (eager, double,
  drop_probe, ignore_packkit, swap_frame_hazard, no_mauvedark_ramp). Each mutant must be RED or must change behavior.

## Result (run 2026-12-12 10:06:52-10:07:08 EST, g++ 15.2.0, WSL, serial, nice 19, `timeout 360`)
Command (repo root): `OUTROOT=$PWD/docs/playtests/keel_ramp_probe/run1 timeout 360 bash docs/playtests/keel_ramp_probe/harness/verify_all.sh $PWD c91559ef1c7d29367ad0064d3cd1bf9396abd9c8 tree $PWD`. Exit 0, full log in `verify_all.log`.
- base **RED** exit 1: `unused_cases_with_calls=2240 unused_calls=2240`, required 128/128 with exactly one call.
  Example: `map=Keel flags=- ... style=floor | calls=1 .../SM_FLOOR_08`.
- candidate **GREEN** exit 0: `unused_calls=0`, required 128/128 with exactly one call, `bad_path=0 spot_fail=0`.
- behavior.txt base == candidate: byte-identical, 38,912 scenarios, sha256 f156a05e….
- Mutants are all CAUGHT. eager: unused 2240. double: only 64/128 with exactly one call. drop_probe, ignore_packkit,
  swap_frame_hazard and no_mauvedark_ramp all change behavior or fail spot checks.
- Hashes of the cuts, logs, dumps (not committed, 14 MB each) and harness are in `hashes.txt`.
- The candidate was run from the working tree. Its cut (lines 300-384, sha256 2d696b0f…) is the content committed as
  the code commit (see `docs/COORDINATION.md`).

## Limitations
- This is a model: a verbatim cut compiled against stubs, not the UE build. MSVC/UE compilation, runtime adoption and any performance
  effect are unverified. No frame-rate cost or saving is claimed. Exact-head QA, smoke and matched evidence are still required.
- Warnings and the pack choice are untouched. Other ApplySurface consumers of the pack path are out of scope.

## Rollback
`git revert <code commit>` restores the eager `bPackRamps` (or apply the exported patch in reverse with `git apply -R`).
