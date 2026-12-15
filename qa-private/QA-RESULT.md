# Keel ramp pack lookup — independent PASS-offline

Task `t_303d2fcc`; private WSL sparse tree `/home/addversity/projects/Shieldbreak-fps-precision/ramp-probe-qa`. No tracked files edited. All paths below are relative to `qa-private/` unless stated otherwise.

## Provenance and scope

- Clean starting base verified in run #137: `c91559ef1c7d29367ad0064d3cd1bf9396abd9c8`, `Source/Shieldbreak/Game/ShieldbreakArena.cpp` blob `b21d999b667a0766ef0f40d6034f7d174055382d`.
- Base → code/evidence `ad95685f62e0c1b60923ad4bd02cda0554009db7` → final `7d558315dbb5b889e10e2b035067851f2eb3cc14`. Local Engine ref `engine/keel-ramp-probe` and detached test HEAD both resolve to the final SHA. Final Arena.cpp blob `4d96d2f4bf17e57e5d85dc3fc3084e26cb4e7434`.
- `git diff --check BASE HEAD` exited 0 at final (scoped evidence attributes exclude generated cut whitespace); name-only allowlist: Arena.cpp, `docs/COORDINATION.md`, `docs/playtests/keel_ramp_probe/**`. Both cached and worktree tracked diffs empty after QA. The only production hunk is `ApplySurface`: evaluate the unchanged short-circuited pack predicate only in the `-SBNoKeelAlienSlice` ramp/slide arm, no `static`/memoization, no change to path, warnings, pack choice, style mapping or fallback. `SBNoKeelPacks` and `SBNoKeelPackKit` still independently short-circuit the package query.

## Parent harness replay against actual cuts

Run #137, 10:12:37–10:12:48 EST. From workspace, `qa-private/parent_replay.sh` runs `timeout -k 2 55 taskset -c 15 nice -n 19 chrt --idle 0 bash docs/playtests/keel_ramp_probe/harness/verify_all.sh "$PWD" c91559ef1c7d29367ad0064d3cd1bf9396abd9c8 rev 7d558315dbb5b889e10e2b035067851f2eb3cc14` with `OUTROOT="$PWD/qa-private/parent"`, no lazy fetch, ulimits CPU 65 s and virtual memory 1 GiB. g++ 15.2.0, `-O0`, serial. Output `parent-replay.log` (SHA-256 `b9481ff18dd3d39bcae086286444b22d73eb550ac29026f287190a394e9465f7`); wrapper exit 0.

- Old RED (exit 1), with 2,240 probes on unused branches. Candidate GREEN (exit 0), with zero probes on unused branches and exactly one at the correct path in 128/128 required cases. `bad_path=0`, `spot_fail=0`.
- `cmp parent/{base,candidate}/dumps/behavior.txt` exit 0, both 38,912 rows, both SHA-256 `f156a05e2759f0ce3ac5768c86aada3fbba95cb0cc66309fbcb166a86b06934b`. Matrix covers 19 styles including floor/wall/team/cover/ramp/slide/unknown/glow, both maps, all 16 legacy/alien/pack/kit flag combinations, package and hull MI presence, world materials, MID creation failure and two tile scales.
- Six mutants rejected: eager lookup, double lookup, dropped lookup, ignored pack-kit flag, swapped Frame/Hazard, removed MauveDark choice. Each test exited 1 as required.
- `parent/base/cut/applysurface.inc` SHA-256 `98ada77e617274ef80246c8978b2c9f893966ebf54016c1936b674e70114e480`; candidate `2d696b0fafc15f06aac8d6b6d5dc84d7df84ccbae2e7259ae612f0675cc62f91`. Both `surfacekind.inc` SHA-256 `b56b4f96f42b4eda910f4e3d7636ed160332b734ccf375c0fef41217424a25f8`.

## Discriminating QA driver

With `HERMES_KANBAN_WORKSPACE` set to the private tree, use `python3 qa-private/prepare_independent.py` after the parent replay to generate the private stub and mutation, then `timeout -k 1 50 bash -x qa-private/independent.sh '2026-12-12T10:29:00-05:00'` (replace historical cutoff with a freshly cleared future deadline only for a permitted rerun). The script compiled each real extracted branch in separate sequential invocations: `timeout -k 1 12 taskset -c 15 nice -n 19 chrt --idle 0 g++ -std=c++20 -O0 -Wall -Wextra -Werror -I<CUT> independent.cpp -o independent_<LABEL>`. Test executions had the same scheduling and 2 s wall timeout (+1 s kill grace); wrapper had 50 s (+1 s grace), CPU ulimit 35 s and virtual memory 1 GiB. Board gate at 10:24 EST: Keel parked to 10:45, Grip to 10:30, deck guard done, Engine curb work instructed to yield; checked WSL processes, released lease/claim files and cutoff immediately before each compile. Run 10:24:52–10:24:55 EST; exit 0 and base/candidate material-event comparison exit 0.

17 cases on the actual cut and counted package stub: default MauveDark, legacy/non-Keel, flags independently and jointly disabled with mesh present, plus present/absent/present/absent on one arena in one process (`Frame/Hazard/Frame/Hazard`, each with one probe). With only the selected MI absent (Frame with mesh present, Hazard with mesh absent), the alternate MI was available but not tried; both revisions used the same world-panel fallback, dynamic tint and scaled tile size. Smallest red: Keel, `floor`, no flags, package absent → old makes one unused probe and candidate makes zero; both set Keel Deck.

| Arm | Test exit | Count mismatches | Material mismatches | Raw log SHA-256 |
|---|---:|---:|---:|---|
| `independent_base.log` | 1 | 6 | 0 | `0a9209357ee3a5b185a49c37ac2331c6de96ccb761ab6f1c69c6a7fda4853258` |
| `independent_candidate.log` | 0 | 0 | 0 | `fc756342eacfb11172aaf2f9c5ac346a2ef907876b473a25b54480291ce85a0d` |
| `independent_mut_cached.log` | 2 | 6 | 3 | `d1cde357850aca2e3902a6a63bf331f287a3644b0402157834967ba29099b4cf` |

The cache mutant memorizes the first answer: an earlier disabled-pack invocation caches false; subsequent required cases undercount and present ramps select Hazard instead of Frame. The same-process sequence catches this without changing product source. Mutated cut SHA-256 `3da36a0b988f0bd3a26ff755d131598a0e9c2cb656a9926f1d73a21155e8a9ab`.

- `independent-run.log`: SHA-256 `5f5410564e6f8f3f134482dfa057bff181bf5e928a79295dfb04cfe20e92eb8f`.
- `independent.cpp`: SHA-256 `a1641ca9cb29c13cbc4ff5b0c47c3f80d17f067e6893c5da6e990ddc6d7791cf`; `ue_stub.h`: `7cab76dd3a70964b48ee1c99d44a0abf97070a68f5878578afb428237fa22ffa`; `independent.sh`: `9e1f6e744286fcab630c7e7b5f543a2a4509c47229ef8419d5db9c3242dd4559`.
- Preserved `independent-first-refused.*.log` (private unused variable rejected by `-Werror`) and `independent-oracle-correction.*.log` (private expectation initially missed the existing `SurfaceKind` default to Panel for unknown with the Panel material provided). Corrected only the QA driver before the final runs; no production edits or relaxed compiler flags.

## Limits and rollback

These are counted C++ stubs around source cuts, not a real package-system test, MSVC/UE build, smoke, visual proof, or an FPS result. No Windows executable, Unreal, Blender, network operation, push, merge or publication. #107's local missing package is context, not a claim about all installs or measured cost. Runtime adoption still needs exact-head QA, smoke and matched evidence under separate authorization. Rollback reference: `git revert ad95685f62e0c1b60923ad4bd02cda0554009db7` on an authorized integration branch (not executed here; review the follow-on coordination note separately).
