# Simulated-lag validation for `sb.LagComp`

`Tools/TestLagCompSim.ps1` runs four local, two-process listen matches on Crucible. It compares `sb.LagComp 0` and `1` at zero added delay and again at 60 ms of outgoing delay with ±10 ms of jitter **on each process**. The delayed round trip is roughly 120 ms plus scheduling time. The requested rewind cap is 150 ms and the bias is zero. The script sets these values for its test processes. The game default remains `sb.LagComp 0`.

## Run on the desktop

Use the UE 5.8.4 development editor and a checkout containing both the harness and the lag compensation implementation. From the repo root in PowerShell, build and run sequentially.

```powershell
$ue = Join-Path $env:USERPROFILE 'Epic Games\UE_5.8'
$project = (Resolve-Path .\Shieldbreak.uproject).Path
& "$ue\Engine\Build\BatchFiles\Build.bat" ShieldbreakEditor Win64 Development "-Project=$project" -WaitMutex -NoHotReload -MaxParallelActions=2
if ($LASTEXITCODE -ne 0) { throw 'ShieldbreakEditor build failed.' }
& .\Tools\TestLagCompSim.ps1 -EngineRoot $ue
```

`-LagMs` accepts 40–100 ms, `-JitterMs` accepts 0–30 ms, and `-Port` selects a free local UDP port (default 17979). For example, `-LagMs 60 -JitterMs 0` repeats the comparison with constant delay. The runner saves separate host and client logs and paired per-shot CSVs under `Saved/Logs/LagCompSim-*/`. `Summary.csv` holds the four comparisons. It returns an error if setup, the shot controls, or the comparison fails.

## What the fixture measures

The listen host strafes across a clear lane with overshield top-ups. The remote client waits for replication and ping to settle, stays in place, and fires 30 individual Battle Rifle rounds using the regular local shot function and reliable server RPC. It tracks the replicated collision capsule while the target is moving. Every fifth round deliberately goes high. The runner pairs client and server results by the round's order on the same weapon.

| Field | Meaning |
| --- | --- |
| `TrackDamage` / `TrackAccuracyPct` | Server damage on the 24 rounds aimed at the target, as a count and a percentage. |
| `Confirmed` / `ConfirmationPct` | Client traces that hit the target and produced server damage, as a count and a share of all client trace hits. |
| `GhostMisses` | Client trace hits the server accepted for processing but dealt no damage. |
| `GhostHits` | Server damage on rounds the client trace saw miss. |
| `Rejected` | RPCs that arrived but failed a shot guard before the hitscan trace. |
| `HistoricalDamage` / `MaxRewindMs` | Rounds that damaged the target through historical collision, and the largest applied rewind. |

Damage is a measured decrease in the target's combined shield, overshield and health during the RPC. The local trace is a measure of what the client collision showed when it shot. `GhostHits` and `GhostMisses` describe that collision/damage disagreement. The headless fixture has no visual hit-marker or defender experience measurement.

## Pass criteria

- Each match joins, confirms its emulation and host cvars, and pairs exactly 30 ordered results. All 30 reach the hitscan trace, at least 22 of 24 tracking shots hit on the client, and all six high shots miss on both sides.
- Mean authoritative ping is at most 50 ms in the zero-delay control and at least 1.5 times the configured one-way delay in each delayed case. Off runs report zero rewind. The delayed on run must apply positive rewind and deal some damage through historical collision. Every rewind is at most 150 ms.
- Each zero-delay run confirms at least 22 of 24 tracking shots and the two confirmed counts are within two shots of each other.
- At the delayed setting, turning compensation on confirms at least three more shots and produces at least three fewer ghost misses than turning it off. Ghost hits may stay level or decrease.

These thresholds define a pass for this fixture. Jitter varies between runs. Read the per-shot CSV and logs if the comparison fails, especially `Accepted`, `PingMs`, `RewindMs`, and `HistoricalHit`. This measures local strafing under emulated latency. Cover play, packet loss, internet reachability, and eight-human matches require their own tests.
