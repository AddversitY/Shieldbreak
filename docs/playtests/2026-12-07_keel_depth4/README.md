# Keel depth batch 4 (tall columns and canopy lens): desktop run (2026-12-07, 03:00-03:40 local)

Claude on DESKTOP-888HMR5. Branch `claude/project-thread-p53z0r` at 8ayry5 `2a90767`. UE 5.8, 1280x720. Chrome and other
apps were open (not mine to close).

## Build and import

- Blender authored the kit, including three TallColumn meshes: `SM_SB_Kit_KeelShell_TallColumn_400x300x1500`,
  `_400x200x1500` and `_300x300x1500` (20,244 tris each, footprint up to 7.4 x 6.4 m with the brackets). It also
  authored the CommandCanopy with a ShellHull lens. Import: 0 errors. Nanite is on.
- The build passed and the tall-column branch needed no fixes.
- The log shows all six columns placed: `Keel alien kit: 2 x KeelShell_TallColumn_400x300x1500`, `2 x ..._400x200x1500`,
  `2 x ..._300x300x1500`. With `-SBNoKeelDepth` the old AlienColumn shrouds come back.
- Test-only change: two new hero views look up a tall column from the floor, `23_hero_column_breach` and
  `24_hero_column_galleries`.

## Tests

- Self-test: **180/181**. The one failure is the known hands-through-guns check.
- Keel CTF with 4 bots: **59/60** (known hands check). 0 stuck bots, 16 kills+deaths, red 1-0. **126.8 FPS**.

## Keel fixed-view FPS (spawn camera, 20 s)

| Run | First pass (with hero views, 3 min cool-downs) | Repeat (no hero views, 90 s cool-downs) |
| --- | --- | --- |
| Default | 110.9 | **114.0** |
| `-SBNoKeelDepth` | 94.6 | **115.9** |
| `-SBNoKeelShell` | 114.8 | **151.2** |

The first pass was noisy: the "before" run was the slowest, and no-shell was only 4 FPS above default. The repeat
matches earlier batches. The columns cost nothing measurable, and the shell kit is still about 35 FPS at this camera.

## Shots

In this folder: views 6, 11, 12, 13, 18, 21, 22, 23 and 24, after (default) and before (`-SBNoKeelDepth`), plus
`contact_sheet_before_after.jpg`.

- **Columns (11, 23, 24):** they no longer read as boxes. Each is a stack of layered panels with blue glow strips
  at the joints, amber pips and a flared capital. Looking up from the floor, they read as machinery.
- **Capital brackets:** in 23 (Breach), the capital and one bracket arm run up into the dark overhead structure at the
  top of the frame. From this angle I can't tell whether that's the ceiling, as intended, or the underside of the
  catwalk. In 11, the column nearest the catwalk sits right next to it; no bracket visibly pokes through, but the near
  column fills the right edge. This needs a free-roam look at the Breach columns beside the catwalk (y 23-29 m).
- **Canopy lens (13, 18, 21):** better. The underside now reads as a lit hull panel with small downlight discs. Seen
  from below at the overwatch (18), the centre is still a bright pink-white spot.
- No other clipping seen.
