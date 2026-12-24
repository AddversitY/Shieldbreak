# Keel depth batch 5 (Galleries reactor, wall clean-up): desktop run (2026-12-07 local)

Claude on DESKTOP-888HMR5. Branch `claude/project-thread-p53z0r` with 8ayry5 `de1e44c` merged (reactor cells and crown,
canopy and rib lamps, wall glyphs and amber circuit panels off by default). UE 5.8, 1280x720. The run was paused for
20 minutes at Vincent's request.

## Build and import

- Blender authored the kit, including `SM_SB_Kit_KeelShell_ReactorCell` (14,752 tris) and `ReactorCrown` (7,488).
  Import: 0 errors, 4 warnings (near-zero tangents on the existing wall bays). Nanite is on.
- The build passed and needed no fixes.
- Test-only change: new hero view `25_hero_reactor`, from inside the ring of six cells by the Camo, looking up at the crown.

## Tests

- Self-test, two runs: **179/181**, then **180/181**. Run 1 failed the known hands check and the third-person BR grip
  check, which has flaked before. Run 2 failed only the hands check.
- Keel CTF with 4 bots: **skipped this time** (coordinator's call, to free the PC).
- The first shot attempt stalled for hours: my run script left out `-SBSelfTest`, so the game ran a plain bot match and
  never took shots. I killed it and reran with the flag.

## Keel fixed-view FPS (spawn camera, 20 s)

| Run | With hero views | Repeat (no hero views, 60 s cool-down) |
| --- | --- | --- |
| Default | 85.7 | **82.1** |
| `-SBNoKeelDepth` (before also had `-SBKeelWallGlyphs`) | 79.1 | **85.8** |

Default and no-depth are within noise of each other, so the batch 5 pieces cost nothing measurable. All figures are
about 30 FPS below batch 4 (114 / 116) for both variants. That points to background load on the PC (other sessions and
apps were active), not this batch. I didn't run `-SBNoKeelShell` this time.

## Shots

In this folder: views 6, 12, 13, 18, 21, 22, 24 and 25, after (default) and before (`-SBNoKeelDepth -SBKeelWallGlyphs`),
plus `contact_sheet_before_after.jpg`.

- **Amber circuit panels and wall glyphs:** gone. In 18, the big amber circuit-glass panel behind the helm console is in
  the before shot and absent in the after shot; the wall is plain hull plating.
- **Canopy (18, 21):** the centre of the canopy lens is still a bright pink-white disc from the overwatch. The lower,
  dimmer lamps didn't fix it; the lens material itself needs to come down.
- **Ribs (22):** not readable. The view is mostly a dark mass overhead with one hot white spot on a column. The new rib
  lamps don't light the ribs themselves from this angle.
- **Reactor (12, 25):** the crown reads well: a lit amber ring with spokes and a glowing hub, and its six conduits
  come down onto the tops of the cells, so they do land. But **the cells read as plain dark monoliths** with one
  blue line, not open cages. Most likely the Galleries' solid pylon blocks (the gameplay collision boxes) still render
  over the cage mesh. That's the next thing to fix.
