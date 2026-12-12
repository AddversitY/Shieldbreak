# Pistol-grip measurement cache: a transient miss was kept for the whole run (offline, kanban t_310a50ea)

Shieldbreak Engine, 2026-12-12, WSL only. No Unreal, no Windows processes, no desktop. Base `fed2dadc2eaa5cf3034d6ae93f832d818a8b2a28`
(branch `engine/filtered-hands-fixture`).

## Evidence (QA t_7c22b59a, read-only, `C:\Users\addve\Documents\ChatGPT\Shieldbreak-qa-grip-fed2dad\Saved\Logs\`)

| Run | Log line | What it shows |
|---|---|---|
| `Run-hands-fix.log` | 1803 (frame 429) | `Pistol grip of SM_SB_Sniper_NoMag: ... NOT FOUND`, on the Sniper's draw frame |
| | 1808 (same frame 429, after it) | `LogStaticMesh: Waiting on static mesh .../SM_SB_Sniper_NoMag being ready before playing` |
| | 1870 | `FAIL Every gun's pistol grip sits in the trigger hand's palm -- FP Weapon_SniperRifle: SM_SB_Sniper_NoMag: grip not found` (report: `-1.00 cm`), 3/1 |
| `Run-hands-control.log` | 1696, 1701, 1760 | the same sequence at frame 629; 2/2 |
| `Run-selftest-fix.log` | 1741-1742 then 1743 | the "Waiting" lines come first (frame 801), the trace at frame 809 finds the grip: `half width 1.85 cm, valid`; full run 218/0, hold 0.67 cm |

There is exactly one `Pistol grip of SM_SB_Sniper_NoMag` line in each log: the mesh was never measured again. In the hands runs
the self-test read the hold 2.2 s later from the cache.

## Cause in the cache (proven offline)

`MeasurePistolGrip` (`Source/Shieldbreak/Visuals/ShieldbreakBodyAnimator.cpp`) kept every result, valid or not, in a static
per-mesh `TMap` for the life of the process. `FitTriggerHand` (each tick) and `MeasureTriggerHandHold` (the check) both read it.
So one miss on one frame decided the result for the whole run. The UE side (why that first trace missed) is **not proven here**:
the log order fits `FStaticMeshCompilingManager` finishing the mesh in the same frame, right after the trace, but that is a reading of
the log, not a test.

## Change

A found grip is still kept for good. A miss is kept for `PistolGripRetrySeconds` (1.0 s), then traced again, up to
`PistolGripMaxProbes` (4) traces per mesh in all; after that the miss is kept. Cost per frame for a cached entry: one map lookup and
one clock read (`FPlatformTime::Seconds`). A mesh with no grip is traced 4 times instead of once (about 30 line traces each), then
never again. The key is unchanged (`TWeakObjectPtr<const UStaticMesh>`), so no new object references are held. The log line gains
`(trace N of at most 4)`. Not touched: trace geometry, the 0.3 cm validity threshold, the hold thresholds, `FitTriggerHand`'s fit
cache, the self-test steps, timers and checks.

Expected in game with this change, not yet run: in a `-SBTestFilter=Hands` run, a second `Pistol grip of SM_SB_Sniper_NoMag ...
(trace 2 of at most 4)` line about 1 s after the first, and the Sniper's FP hold measured instead of `-1.00`.

## Test: production function compiled verbatim (`harness/`)

`cut.py` cuts `FPistolGrip` and `MeasurePistolGrip` from a given `ShieldbreakBodyAnimator.cpp` by text anchors. `harness.cpp`
compiles the cut against `stubs.h` (a 3.7 cm grip block behind the BR/Sniper trigger socket, a "not ready" flag that makes every trace
miss, a counted `LineTraceComponent`, a fake clock, a weak-pointer stand-in keyed by a per-object serial like the real one). It
then drives the function frame by frame at 60 FPS. `run.sh <cpp> <new-dir>` cuts, builds with `-Wall -Wextra -Wshadow -Werror`,
runs, and prints `exit N` (N = failed checks).

Checks: transient (not ready on the draw frame, ready from the next one, read at 2.2 s, no re-trace inside the 1 s gap, at most 2
traces); persistent miss (never valid, at most 4 traces in 30 s, none after 10 s); warm valid (found once, never re-traced for 30 s
even after its collision goes); unrelated assets interleaved each frame (valid, transient, miss, and a second object with the
transient's name); no mesh, no socket, null (invalid, untraced).

| Source | Result |
|---|---|
| `fed2dad` (before) | **exit 2**: `transient: same asset is valid by the self-test's 2.2 s read -- still NOT FOUND (cached miss)`, `unrelated: transient asset recovers beside the others -- NOT FOUND`; 12 other checks pass |
| this change | **exit 0**, 14/14 (transient: 2 probes; persistent miss: 4 probes; warm: 1 probe) |
| mutation `PistolGripRetrySeconds = 0.0` | exit 1: re-traced inside the gap (23 traces) |
| mutation `PistolGripMaxProbes = 1000000` | exit 3: 30 probes in 30 s, 580 traces after 10 s |
| mutation: valid results also retried | exit 3: warm valid re-traced (87 traces, 4 probes) |

Outputs: `out/old.txt`, `out/new.txt`, `out/mut_*.txt`.

A first harness version keyed the stand-in weak pointer by address; stack meshes in separate scopes reused addresses and aliased
each other. That was a stub bug (the real `TWeakObjectPtr` uses object index and serial), fixed before the results above.

## Still needed (not done here)

- Desktop: build, then `-SBSelfTest -SBTestFilter=Hands -SBGripDebug`, plus the full self-test, on this commit. The cache change is
  not a Unreal result until then.
- Why the draw-frame trace missed in UE is still open. A narrow check if wanted: log `GunAsset->IsCompiling()` (editor builds) and
  `Gun->GetBodySetup() != nullptr` next to the `Pistol grip of` line.
- Separate from this: the intermittent Sniper `index_03_l` failure.
