# Rejoin your own slot after a dropout

**Status: written on 2027-01-01, uncompiled and untested.** Nothing here has been run in Unreal. Online and
internet play are not verified.

## What it does

When a human who joined a match leaves it, the host holds their slot for **90 seconds**. If the same player
connects again in that time they get back:

- their team (free-for-all: their color, if nobody has taken it)
- kills, deaths and medal count
- their name
- their join order, which the between-match team balance uses

They respawn like any new arrival. Weapons, ammo, position, kill streaks and a carried flag or ball are not
restored. Team scores belong to the match and were never lost.

## Rules

- A bot can fill the empty place if the host's bot count allows it. A returning player replaces a bot on
  their team if that team is full.
- A held slot counts toward the eight. A new player is refused ("host may be full") only when connected humans
  plus held slots reach eight. Bots never block anyone.
- While a slot is held, a new player is not put in it if that would leave no room on that team.
- Reset balancing only moves humans into unreserved slots. A new round zeroes held stats and keeps the
  slot. A map change starts a new match: nothing is held.
- A spectator joins under the normal spectator limits and cannot claim or reserve a player slot.
- The host can't rejoin: when a listen host leaves, the match ends.
- Leaving on purpose holds the slot too. The host can't tell it from a dropout.
- **Reconnecting before the host has noticed the drop:** a crashed or disconnected game stays "connected" on the
  host until it times out. If a connection with the same token has sent nothing for 5 seconds, the host kicks it
  and gives its slot to the returning player. Someone back sooner than that joins as a new player; leaving and
  joining again after the host has dropped the old connection still gets the held slot.

## Host options

| Option | Default | Effect |
|---|---|---|
| `?Rejoin=0` | 1 | Turns all of this off |
| `?RejoinWindow=N` | 90 | Seconds a slot is held, 1 to 300. Zero also disables rejoin. |

They can also be set as `bAllowRejoin` and `RejoinWindow` under `[/Script/Shieldbreak.ShieldbreakGameMode]` in
`Config/DefaultGame.ini`. A map change from the menu keeps the launch URL's options.

## How a player is recognized

Each PC makes a random token on its first join and saves it as `RejoinToken` under `[Shieldbreak.Settings]` in
`GameUserSettings.ini`. It is sent with every join as the login option `SBRejoin`.

A token was chosen over the engine's unique net id because direct-address play has no online service: the
default subsystem's ids are not stable across a game restart, which is exactly the case rejoin is for. EOS ids
would be stable, but EOS is off by default.

Limits:

- The token is not a password. The host sees it, and the engine writes it to the **host's log** with the login
  URL. Someone who has it could take that player's held slot. Remove `SBRejoin=...` before sharing host logs.
- Deleting the settings file, or joining from another PC, makes a new player.
- Two games sharing one settings file (two clients on one PC) have the same token. While both are connected only
  the first can rejoin. Give test clients their own with `-SBRejoinToken=<8-64 letters, digits, - or _>`.
- Everyone needs a build with this feature. An older client sends no token and joins as before.

## Testing

Self-test (bookkeeping and team choice only, no networking):

    Tools\SelfTest.bat -SBTestFilter=Roadmap

Two clients on one desktop PC (local only). `$ue` and `$proj` are the editor and project paths:

    # host (7 bots fill the match by default)
    & $ue $proj "/Engine/Maps/Entry?listen?Map=Keel?Mode=Slayer?Teams=1" -game -windowed -ResX=960 -ResY=540 -log
    # client A and client B
    & $ue $proj 127.0.0.1 -game -windowed -ResX=960 -ResY=540 -log -SBRejoinToken=test-client-a
    & $ue $proj 127.0.0.1 -game -windowed -ResX=960 -ResY=540 -log -SBRejoinToken=test-client-b

Check each of these and read the host log's `Rejoin:` lines:

1. **Normal leave.** A gets some kills and deaths, then leaves from the Esc menu. A bot takes the place. Join
   again within 90 s: same team, same scoreboard numbers, still 4v4, no extra bot.
2. **Crash.** End A's process in Task Manager. Try once before five seconds of silence and again after five seconds.
   Before five seconds, the stale connection remains. After five seconds, the host logs "dropping their silent
   connection", then "is back". If the host already timed A out, only "is back" appears.
3. **Expired.** Leave, wait more than 90 s, join. A starts at zero.
4. **Off.** Repeat with `?Rejoin=0` and with `?RejoinWindow=0`. A starts at zero, and no `Rejoin:` lines appear.
5. **Other player.** While A is out, join B. B starts at zero and the teams stay at most four. A then returns.
6. **Between rounds.** Leave just before a match ends and return after the reset: same team, zero stats.
7. **Objective modes.** Repeat step 1 in CTF while carrying the flag. The flag drops and later returns.
8. Run `Tools\Test4v4Network.ps1` and `Tools\TestConnectionRecovery.ps1`. Joins and bot refills should be
   unchanged.

The full-server refusal (eight humans including held slots) can't be checked with two clients; only the pieces
behind it are covered by the self-test.
