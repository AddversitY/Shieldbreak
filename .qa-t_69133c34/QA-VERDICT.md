# PASS-offline — t_69133c34

Private sparse WSL worktree; started detached at `b744d60a7a4506f772b0c8b8110a648485dd4a11`, then detached at the exact corrected parent head with notes, `2121bcf1c43a9d02a90e3f32a70ae0732065c42e`. Corrected source blob `f5ce7a5c71cf06171669af62f1090a8ab9f2488d`, SHA-256 `9c753acc1591dd6ed6e02f03e2fa3da59e3ab06e9c88a2195b0557eb6531ac7e`. Base source blob `48576de0767bcca14306f183548953a0ea5cea7d`, SHA-256 `8ac635f821af00840bfe73b43ab9bc12df708c6d744cac5eb5039b1bb698d594`. Read Lead t_dc63ec5f `lead/REVIEW.md`; Lead archive SHA-256 `17cd35967214f6a2d6b2d2d340f1d031eeecd377b76cbca1c92cf56b099cb3b7`, inner manifest check exit 0. Read prior t_3f7b8ec3 QA return. Tracked status clean.

## Result

At 30/60/120 Hz the exact base gave 4/0 on both the Y=300 shelf (12/24/49 alternate contacts) and the same-lane substitute (16/32/64), with zero spawned-curb contacts. Both historical testers returned 1, not a process or compiler failure. On the corrected verbatim C++ fixture and runner, 156/156 expectations matched across the three rates and world clocks 10 and 100.9 s. Both old false greens now produce 4 PASS + one witness FAIL. A valid fresh hit works against a stale competing cache, and a cached curb cannot substitute for missing or other-actor fresh support. Nonblocking, unwalkable, absent, null-actor, destroyed curb and wrong/NaN-height hits all fail the witness; pre-press-only and post-clear-only hits do not count. A single fresh curb-attributed hit well inside the broad top window suffices. Clean traces without a near-edge top sample and recorded on traces stay 4/0. Recorded off traces stay 2/2, only the never-airborne and landing/speed assertions. Null spawn, flat, wrong/NaN pawn height, missing top samples, early replay end, and a press without a slide are rejected. A genuine zero-press runner timeout yields 0/2 (8 s timeout and 0 of 4 checks), with no floor queries.

The attribution-only mutant removes ` && Support.HitResult.GetActor() == CurbActor`. `diff -U0` confirms this is the only generated C++ edit. The mutant's tester returned 1, making 24 negative cases pass 4/0: the shelf, same-lane substitute, fresh other actor with stale cached curb, and missing hit actor at all rates and both clock origins. The sources still require an after-press, pre-clear, nonfalling frame with the existing pawn X/height bounds, fresh `FindFloor(..., false)` and a walkable blocking hit whose actor is the valid spawned curb and whose impact Z is 40 ± 3 cm above the floor. Diff audit (`git diff --check` exit 0) confirms the four original assertion expressions, MinChecks 4, 8 s, press path, camera/filter, timing, cvars, and existing thresholds are unchanged. Only the curb fixture in `Source/Shieldbreak/Test/ShieldbreakSelfTest.cpp` changes beside evidence/coordination docs; no production/config/tool edits.

## Reproduce from the private worktree

`d=.qa-t_69133c34`. Use new output directories. A fresh `taskset -c 1 nice -n 19 timeout 4s python3 -I -B "$d/gate.py"` must pass each time. `red.gate`, `green.gate`, `no-actor.gate` and `minimum.gate` record live WSL, scheduled work, and latest lease-release handoffs. All compiles serial, one CPU at nice 19.

- On the base: `taskset -c 1 nice -n 19 timeout 16s python3 -I -B "$d/lead/lead_support.py" "$d/red-lead-new"` and `taskset -c 1 nice -n 19 timeout 28s python3 -I -B "$d/oldqa/qa_independent.py" Source/Shieldbreak/Test/ShieldbreakSelfTest.cpp docs/playtests/curb_height_witness/harness "$d/red-qa-new"` — both testers 1; compilers 0 (10 s), replays 0 (3 s).
- On the corrected head: `taskset -c 1 nice -n 19 timeout 18s python3 -I -B "$d/independent.py" "$d/green-new" candidate` → 0; repeat with `"$d/no-actor-new" no_actor` → 1. Each build `timeout 10s g++ -std=c++17 -O0 -Wall -Wextra cut.cpp -o cut.bin` exits 0, no warnings; `timeout 3s ./cut.bin scenarios.txt` exits 0. Python scores fixture verdicts separately from the replay binary's process exit.
- Minimal 30 Hz reproductions: `taskset -c 1 nice -n 19 timeout 3s "$d/green/cut.bin" "$d/green/shelf_30_10.txt"` and `same_lane_30_10.txt`; repeat using `no-actor` paths from the executed mutant. Each process exits 0; inspect `passed`/`failed` and the witness line. Shelf input changes Y to 300 outside the spawned curb; substitute input preserves same-lane position and switches only the support actor in the model. Raw single-case outputs: `minimum.log`.

| Evidence | SHA-256 |
|---|---|
| `red.log` | `a5630994931f9afcadeb1d5027b77ea0fb38cd509e22cef18d59ddcec10439f6` |
| `green.log` | `60b26ab8eb3947ecaa2d00233ba01209e4204dcd9a6d6ad1076628aa67e8a42c` |
| `no-actor.log` | `364cd4c42109c16fed57753b31bf15811418666ebb1e102611324afd2a87b5d3` |
| `minimum.log` | `ce6caff5b1b41017fc8465e1556459fea913be5fcf8a06635cc2c7d27b62a689` |
| `independent.py` | `78bc0630d23d9b8dbacf83de5b417da7eab4107f3fa182151aa4067ad3e75cc6` |
| `green/curb.cut` | `6777b8855281060c9d4ec1719a115b6eec63d5cc73728203f9210b23b8653b2c` |
| `green/runner.cut` | `d5a97b9ac727035e02f5fceb30b4ea81a54ff5d5845f0615c62d52b92f33608c` |

Model only: synthetic or report-derived frames and stub floor/contact/weak-pointer behavior, not UE physics. Exact-head UE build (including API compatibility), filter matrix at 30/60/120 on/off, and full smoke remain unverified. No Windows, UE, GPU, or desktop was used; no tracked edit, gameplay/FPS inference, launch clearance, publication, or adoption.
