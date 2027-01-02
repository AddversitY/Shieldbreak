# Server-side lag compensation (hitscan)

**Status, 2027-01-01: uncompiled and never run.** Written by Claude Opus 5.6 from Gemini 4 Neon's plan. **Off by
default** until the desktop comparison below shows that it helps. Vincent approved the rule: the server checks shots
against what the shooter saw, capped near 120-150 ms.

## The problem

With 60 ms of delay each way, a player aims at a target whose position is already 60 ms old, and the shot takes another
60 ms to reach the server. A target strafing at 660 cm/s has moved about 79 cm by then, and the body is 80 cm wide. The
server accepts the shot, checks it against where the target is now, and it misses.

## What it does

With `sb.LagComp 1` on the server:

1. The server samples every living character's three weapon hitboxes (body capsule, head sphere, Aegis barrier) each
   frame, at most once every 10 ms of real time. A full ring of 24 samples covers at least 230 ms.
2. When a remote player's hitscan shot passes the usual checks (rate, ammo, reload, origin, direction), the server
   rewinds by that player's whole ping, up to the cap.
3. One ordinary weapon trace finds cover, with the rewound characters ignored. The shot is then tested against their old
   hitboxes with plain ray maths, and the nearest thing wins. Nobody's collision is moved.
4. Damage goes to the target's shield and health **as they are now**.

| Rule | Behaviour |
|---|---|
| Weapons | Battle Rifle, Sidearm, Sniper, Rail Lance. Rockets, grenades, melee and Break Pulse never rewind. |
| Who | Remote human shooters only. The host's and bots' shots use the same live trace as before. |
| Cover | Never rewound. A wall that is there now stops the shot. |
| Aegis | Rewound with its owner. If it was up on the shooter's screen it takes the shot; if it has dropped since, the shot does nothing. |
| Dead targets | Can't be hit in the past. A shot from someone already dead on the server is still dropped, as before. |
| Fresh spawns | A character with no history that far back is traced live. |
| Teleports | Never blended, so there is no hitbox halfway along one. |
| Clients | Nothing new is sent in either direction. |

The cost to the other player: someone who has just reached cover can still be hit. At the 150 ms cap that is up to
99 cm of movement at 660 cm/s, and 79 cm at 120 ms. Sprinting and sliding cover more.

## Settings (server only)

| Variable | Default | Meaning |
|---|---:|---|
| `sb.LagComp` | 0 | 1 turns it on. 0 records nothing and runs the original trace. Can be changed mid-match. |
| `sb.LagCompMaxMs` | 150 | Furthest rewind. Values outside 0-150 are clamped. |
| `sb.LagCompBiasMs` | 0 | Added to the ping before the cap, for tuning (-50 to 50). Clients run targets slightly ahead between updates, so a small negative value may fit best. |

To ship it on, change the default of `sb.LagComp` in `Source/Shieldbreak/Game/ShieldbreakLagComp.cpp` once the results
are in.

## Desktop test plan

Everything here is **local simulated lag**: two processes on one PC. Report it that way. It says nothing about internet
play, NAT or eight people. Run the steps one at a time.

1. **Build:** `Tools\BuildEditor.bat`.
2. **Self-tests:** `Tools\SelfTest.bat -SBTestFilter=LagComp`, and read the RESULT line in
   `Saved\Logs\SelfTest-Filtered.txt`. Then run the full `Tools\SelfTest.bat`. "Hitboxes match the live ones" matters
   most: it fires the same rays at the real collision and at the recorded shapes, standing, crouched and with Aegis up.
3. **Baseline, lag comp off.** Do this first and keep a copy of `Saved\Logs\LagHits-Summary.txt`, because the next run
   overwrites it:

   ```powershell
   powershell -ExecutionPolicy Bypass -Command "& .\Tools\TestLagHits.ps1 -LagMs 0,60,75,120"
   ```

4. **120 and 150 ms caps:**

   ```powershell
   powershell -ExecutionPolicy Bypass -Command "& .\Tools\TestLagHits.ps1 -LagMs 0,60,75,120 -LagCompMs 120,150"
   ```

   Use `-Command`, not `-File`: `-File` passes `0,60,75,120` as one piece of text instead of a list. `-LagCompMs 0,120,150`
   does steps 3 and 4 together. The lag values are each way, so 60 is about 120 ms of ping. The script verifies the
   server's settings for every run. It also checks that off runs have zero rewind attempts, enabled runs with
   simulated lag have a positive rewind, and every logged rewind respects the cap.
5. **Regressions:** `Tools\Test4v4Network.ps1`, `Tools\TestArenaNetwork.ps1`, `Tools\TestConnectionRecovery.ps1`.
6. **FPS:** Keel's fixed view and a four-bot match, before and after, as in `docs/KEEL_MEASURING.md` on the Keel branch.
   Single-player never records, so the fixed view should not change. Also compare a listen server with `sb.LagComp` 0
   and 1.

### Reading the results

`Saw minus damage` is the difference between hits the client saw and rounds that did damage. `Avg rewind` shows the
average requested rewind in the shot traces. `Rewound hits` counts shots whose nearest hit was historical character
collision, including Aegis blocks.

| Lag each way | What should happen | If it doesn't |
|---:|---|---|
| 0 ms | On and off give about the same numbers. | Stop: it is hurting a good connection. |
| 60 ms | `Saw minus damage` falls a lot with either cap, toward the 0 ms row. | Compare `Avg rewind` with `Ping`, then try `sb.LagCompBiasMs` at -15 and 15. |
| 75 ms | The 150 cap does better than 120, as the ping is about 150. | If they are equal, prefer 120: it is kinder to the defender. |
| 120 ms | `Avg rewind` sits at the cap. Better than off, still short of the 0 ms row. | Expected: the ping is beyond the cap on purpose. |

Turn it on by default only if the 0 ms row is unchanged and the 60 ms row clearly improves. Then check by hand with
`Tools\ListenTest.bat` and `NetEmulation.PktLag 60` in both windows: strafing and crouched targets, sniper headshots, an
Aegis raised late, and how it feels to be hit just after reaching cover.

`-SBNetShotLog` on the server logs one `NetShot rewind ms=... hit=... head=...` line per rewound shot in ordinary play.

## Where this differs from the plan

The plan is `G5-lag-compensation-plan.md` in the job's notes, not in this repo. Its main idea is kept: record the
hitboxes, never move live characters, and use the server's own ping measurement. These parts changed:

- **Off by default.** The plan wanted it on, but nothing has been compiled or measured.
- **Sampling interval.** The plan kept 32 samples, one per frame, assuming 60 per second. The 60 tick setting is for
  dedicated servers as far as I know, and a listen host runs at its own frame rate. Above about 210 FPS, 32 samples
  hold less than 150 ms.
- **Crouched heads.** The plan's test put the crouched head 38 cm above the capsule centre. In the code it stays 72 cm
  above, so it sticks out of the shorter capsule and is often hit first. Both cases are handled and tested.
- **No client timestamp.** The plan also sent a time with each shot for a second clock mode, off by default. It would
  need a changed RPC and a clock nobody has measured, so it was left out.
- **No origin wall check.** Rejecting shots whose origin is across a wall from the server's view of the shooter would
  change shots with lag compensation off too, and spoil the baseline. The gap is real but older than this work: a
  modified client can already shift its origin by 150 cm or more.
- **Overcharge Vent and Break Pulse timing unchanged.** The plan is right that `ResolveInputTime` trusts any client time
  up to 250 ms old. Its fix allows half the ping plus 40 ms, but the client's clock probably runs behind the server's by
  the trip time, and more between clock updates. An honest press would then look a full ping old or older, and the limit
  would spoil good Vents. Log real press ages first, then pick a limit.

## Known limits

- Ping is an average, so a sudden spike is rewound by slightly the wrong amount.
- Past the cap, players still have to lead their shots a little.
- Players see the smoothed soldier, which can trail the hitbox for a moment after a sharp change of direction. This work
  matches the hitbox, as the client's own hit check does.
- Other players' tracers end where the target was, so impact sparks can be missing on a fast target. The shield flare
  still plays on the body.
- While on, the history takes about 40 KB for eight players, by estimate. No frame time has been measured.

## Code

- `Source/Shieldbreak/Game/ShieldbreakLagComp.h/.cpp`: the history, the ray maths, the rewind rule and the trace.
- `AShieldbreakWeapon::ServerFireShot_Implementation`: picks the rewound or the live trace.
- `Source/Shieldbreak/Test/ShieldbreakLagCompSteps.cpp`: the self-tests (`-SBTestFilter=LagComp`).
- `Tools/TestLagHits.ps1 -LagCompMs`: the comparison.
