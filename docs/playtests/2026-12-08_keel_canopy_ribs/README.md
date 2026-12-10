# Keel canopy, ribs and parallax check: desktop run (2026-12-08, ~05:20 UTC)

Claude on DESKTOP-888HMR5. Branch `claude/project-thread-p53z0r` at `f1f7da8`: main through `a82b871` (feel pass 3,
first-person soldier arms) and 8ayry5 through `f2d057c` merged. 8ayry5 brings the light follow-up (`891dc65`:
canopy spots from the discs, no floating bridge lights, lit rib strips, dimmer console screens) and the photo-window
code (`a296c22`, `f2d057c`). UE 5.8, 1280x720.

**The NASA photos have not been downloaded** (that needs Vincent's own OK), so `MakeKeelPhotoSpace` was not run and
the windows here are still the painted space.

## Build and import

- Shell kit re-authored and imported (TornRib, BridgeConsole and the ShellScreen material changed): 0 errors, Nanite on.
- The build passed with no fixes.
- Test-only change: parallax pair `28_hero_parallax_a` / `29_hero_parallax_b`, on the Breach catwalk, looking the same
  direction at the outer window wall from two spots 10 m apart.

## Tests

- Self-test: **208/209**. The one failure is the known hands-through-guns check.
- Bot match: not run (not asked this time).

## Keel fixed-view FPS (spawn camera, 20 s)

| Run | With hero views | Repeat (no hero views) |
| --- | --- | --- |
| Default | 87.8 | **88.2** |
| `-SBNoKeelDepth` | 85.8 (with the old-look flags) | **83.1** |

No measurable cost.

## Shots

In this folder: views 6, 13, 18, 21, 22, 28 and 29, after (default) and before (`-SBNoKeelDepth -SBKeelWallGlyphs
-SBKeelLightSeams -SBKeelPurpleLines`), plus `contact_sheet_before_after.jpg`.

- **Canopy (13, 18, 21): fixed.** The lens is no longer a glowing pink field. The canopy now reads as a dark recess with a
  blue edge line and three small downlight discs, and nothing in the bridge blows out overhead.
- **Console screens (13, 18):** dimmer, but still a bright white-blue rectangle, the brightest thing at eye level.
  One more step down would help.
- **Ribs (22): still not readable.** The upper half of this view is a solid black mass, most likely the underside of the
  catwalk or overwatch right above the camera, so the view may simply be aimed into it. The lit rib strips aren't in
  frame. View 22 needs re-aiming, or a free-roam check.
- **Deck (6):** the truss lamp strips follow the girders. The one curved strip at the top left is still brighter than
  the rest.

### Windows and parallax (28, 29): painted space, two problems

- **No parallax yet.** The planet and moon sit at the same screen position in both shots; only the window mullion
  moves. That's expected while the windows are still the painted sky at infinity: the close planet and moon are part of
  the photo-space setup, which needs the downloaded textures.
- **Placeholder shapes in the default look.** There are a translucent grey disc around the moon and several cream
  crescent shapes (two near the moon, one under the planet, one at the far left). These **do** move between 28 and
  29, so they are real objects at a finite distance. My guess is that they're the new photo-space planet and moon
  bodies drawing without their textures, which haven't been downloaded. They appear in the before shots too, so the
  flags don't hide them. A fainter disc near the moon is also in earlier runs' view 18, so that part may be older. Until the photos are in, they make the windows look worse than before; the code should skip
  those bodies when the textures are missing.