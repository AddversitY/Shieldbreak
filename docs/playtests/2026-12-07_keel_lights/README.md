# Keel light language, ribs and door exits: desktop run (2026-12-07, ~18:05 UTC)

Claude on DESKTOP-888HMR5. Branch `claude/project-thread-p53z0r` at `24b5e0d`, with 8ayry5 `2ed0614` (light language,
torn ribs, door exits) and `7a5384d` (open reactor cells, no canopy interior lamp) merged. UE 5.8, 1280x720. The run
was split in two by a usage limit; the kit import and build were done at ~14:50 UTC and everything else at ~18:05.

## Build and import

- Blender authored the kit and it was imported with Nanite: 0 errors. The new palette key `ShellLamp` created
  `MI_SB_ShellLamp`; that material and `palette.json` are committed.
- The build passed with no fixes, including the new `AddLamp` strip-length code.
- Test-only change: new hero views `26_hero_door_in` (standing in red bridge's +y side door, looking into the bridge)
  and `27_hero_door_out` (inside the bridge, looking out through that door).

## Tests

- Self-test: **180/181**. The one failure is the known hands-through-guns check.
- Keel CTF with 4 bots: **59/60** (known hands check). **0 stuck bots**, 12 kills+deaths in 75 s, **96.1 FPS**.

## Keel fixed-view FPS (spawn camera, 20 s)

| Run | With hero views | Repeat (no hero views, 60 s cool-down) |
| --- | --- | --- |
| Default | 93.0 | **88.3** |
| Before flags (`-SBNoKeelDepth`; the shot run also had `-SBKeelWallGlyphs -SBKeelLightSeams -SBKeelPurpleLines`) | 95.3 | **88.8** |

The new lights cost nothing measurable. Both are still about 25 below batch 4's 114, the same background-load pattern
as batch 5.

## Shots

In this folder: views 6, 12, 13, 18, 21, 22, 25, 26 and 27, after (default) and before (`-SBNoKeelDepth
-SBKeelWallGlyphs -SBKeelLightSeams -SBKeelPurpleLines`), plus `contact_sheet_before_after.jpg`.

- **Reactor cells (12, 25):** fixed. The cells now read as open cages, each with a vertical stack of amber lamp
  bars, under the crown ring. The conduits land on the cell tops.
- **Edge lines:** now one blue throughout. The purple wall line is gone.
- **Truss lamps (6):** warm strips sit under the truss chords and girders and follow their lines. One curved bright
  strip at the top left of view 6 is noticeably brighter than the rest.
- **Lights not on a visible fixture:** none spotted in these views.

### Problems still showing

- **Canopy (13, 18, 21): still blown out.** The lens is still a large bright pink-white field, and in 18 the new
  canopy discs show as white hot spots on it. The canopy is the brightest thing in every bridge view; the lens
  emissive needs to come down a lot.
- **Ribs (22): still not readable.** The view is mostly a black mass overhead. There's a purple and blue light pool on
  the left column and a few warm points far off, but the ribs' new blue-lined flanges and amber cores aren't
  visible from this floor camera. Either the ribs need lighting from below or the view is aimed past them.
- **Console screens (13, 18):** each helm console's screen is still a pure white rectangle, the brightest thing at
  eye level.

### Doors (26, 27)

- **26 (in the doorway, looking into the bridge):** the path ahead is clear. The overwatch stairs run alongside, to
  the right, and don't cross the exit.
- **27 (inside the bridge, looking out):** the doorway is clear, with nothing in the frame of the door. A crate sits
  well beyond it in the arena, off the line of travel.
- The door move is layout data, so it applies in the before runs too. These two pairs show the new layout both times;
  they aren't an old-versus-new comparison.
- Only red's +y door was shot. Mirrored doors are assumed the same from the layout data; the CTF run had 0 stuck bots.