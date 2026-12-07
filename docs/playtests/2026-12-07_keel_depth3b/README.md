# Keel depth batch 3 fixes: desktop run (2026-12-07, 00:30-00:45 local)

Claude on DESKTOP-888HMR5. Branch `claude/project-thread-p53z0r` at 8ayry5 `78cc17f` (dimmer holo screens, lower canopy
lamps, bigger lit torn ribs, softer corbel lamps). UE 5.8, 1280x720. Other apps stayed open: Chrome, Cursor, several
agent apps, Task Manager. They weren't mine to close.

## Build and import

- Blender authored the kit. `BridgeConsole` now uses the `ShellScreen` slot (6,408 tris). Import: 0 errors.
  `Content/Shieldbreak/Art/Materials/MI_SB_ShellScreen.uasset` was created, and authoring added its entry to
  `Art/Export/palette.json`. Both are committed. In the shots the screens are tinted pale blue instead of pure white,
  so the slot is bound.
- The build passed with no fixes needed.
- View 21 was re-aimed: it now stands inside red's bridge, by the -y door, looking at the helm console with the canopy
  overhead.

## Tests

- Self-test, one run: **179/181**. The known hands check failed, and so did `A shot tips the first-person gun up` (peak
  pitch 0.64 deg). That second check is about gun feel, which this batch doesn't touch. It belongs to the same family
  as the grip and recoil checks that flaked in the batch 3 runs.
- Keel fixed-view FPS, back to back: default **119.6**, `-SBNoKeelDepth` **115.0**. No measurable cost.

## Shots (views 6, 11, 13, 18, 21, 22; after = default, before = `-SBNoKeelDepth`)

- **Screens:** dimmer, tinted blue instead of pure white, but still the brightest thing on each console (views 18, 21).
  Another step down would help.
- **Canopy lens:** still blown out at its centre (views 13 and 18). The lamps under it are lower, but the lens itself is
  the hot area.
- **Torn ribs (22):** now carry amber glows near the ceiling, so you can tell something hangs there. Seen from the
  floor they still read as dark verticals, not clearly as broken ribs.
- **Corbel lamps (6):** the band-wall spot is softer again. It's now a mild warm patch.
- **Flag stand:** these runs are Slayer, which spawns no flag, so I couldn't check the console against it. A CTF shot
  run would be needed.

## Breach floor-to-ceiling blocks (no code changed)

The blocks in views 11 and 22 that look like plain boxes are **already the AlienColumn shrouds**. The runtime log
(`Keel alien kit:` lines) shows every full-height Breach and Galleries block replaced:

| Block (Min to Max, cm) | Size | Shroud placed |
| --- | --- | --- |
| (-2000, 2300, 0) to (-1600, 2600, 1500) and its mirror at +x | 400x300x1500 | `SM_SB_Kit_AlienColumn_400x300x1500` x 2 |
| (-1000, 2700, 0) to (-600, 2900, 1500) and its mirror at +x | 400x200x1500 | `SM_SB_Kit_AlienColumn_400x200x1500` x 2 |
| (-2200, -2650, 0) to (-1900, -2350, 1500) and its mirror (Galleries) | 300x300x1500 | `SM_SB_Kit_AlienColumn_300x300x1500` x 2 |

All three sizes are in `build_keel_columns.py` `SIZES`. They pass the `bColumn` test (top at the 1500 ceiling, narrow side
of at least 150), are at most 600 wide, and `InSlice` is true for them. They read as plain because the shroud is a simple
chamfered shaft with two thin bands, in the mottled AlienHull material. At this scale (4 x 2-3 m footprint, 15 m tall) it
looks like a textured box. This is a mesh and material problem, not a placement one.

The other full-height blocks don't get shrouds. They are all only 60 cm thick: the 60x200x1500 Galleries fins at x
+-6 m, and the 60-wide bridge window walls and band walls. That is under the 150 cm minimum, so they get the wall
panels instead.
