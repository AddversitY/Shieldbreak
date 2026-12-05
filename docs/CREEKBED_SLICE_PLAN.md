# Creekbed AAA vertical slice: plan (2026-12-05)

Keel option B is merged (PR #19). Creekbed is the next map to take to the same level, one map at a time.

## Why Creekbed next

- **Most different from Keel.** Keel is a dark, enclosed alien ship. Creekbed is open, green and sunlit, so the
  second finished map shows range. Spire is enclosed like Keel and already had its own art pass; Bastion's colour
  (red snow tint) is still undecided.
- **Direction already approved.** Vincent's Beaver Creek reference (2026-11-02): a green creek valley, tan sandstone,
  grass, running water, a waterfall under the arch, trees on the rim, open pavilion outposts (no small enclosed
  base rooms), anything that raises the skill ceiling. No volumetric clouds.
- **Source assets are already on the desktop.** Electric Dreams (Epic, free; Megascans sandstone, boulders, foliage)
  already drives Creekbed's scanned terrain set ("Creek"). Nothing new to buy or download.
- **Layout is already done.** The 2026-11-02 competitive layout (120 x 80 m, power items on the centre line, open
  pavilions, the arch skill route) passed its bot tours. This slice is look, feel and performance on that layout,
  not another redesign. Layout changes only where the art would break a sightline or a jump.

## What "done" looks like

Creekbed should read like a real place at Halo Infinite fidelity, with an original look: from every spawn you see
sculpted sandstone, a silver Forerunner outpost with its cyan Forerunner light, moving water and the arch, never a box with a
texture on it. Halo-inspired (angled Forerunner metal, glowing trim, haze), nothing copied, no ring in the sky.

Acceptance, all on the desktop at 1280x720 fixed view and with 4 bots:

1. No visible gameplay box: every block is covered by a sculpted module or a fitted scan.
2. Fixed-view FPS at or above today's Creekbed figure (measured first, in step 0). Never below 120 with 4 bots.
3. Self-test passes (177/178 with the known hands check), Creekbed Slayer and CTF tours pass, no stuck bots.
4. A shot sheet from each spawn, the creek, the arch, the cave and both outposts, before vs after.

## How (the Keel method, adapted to an outdoor map)

**Step 0. Baseline.** Desktop run on main: fixed-view and 4-bot FPS, ProfileGPU, the shot sheet. Everything after
is measured against it.

**Step 1. Forerunner outposts (hand-sculpted Blender modules).** The outposts are the biggest boxes in view.
New `Art/blender/build_creekbed_outpost.py`: tapered pillars with a split blade top, a layered roof with a chamfered
lip and a glowing rim round the drop hole, waist-wall segments with angled caps, ramp fascia, and the crate as a
cast Forerunner block. Silver alloy with darker insets and the map's existing cyan Forerunner light (KitGlow), no team colour on the
architecture. Shared material, one atlas, LOD0-2 per piece, authored on the outpost's grid so collision stays
on the existing blocks (visual only, like Keel). `Tools/ImportCreekbedOutpost.bat` for a narrow import.
`-SBNoCreekbedOutpost` for the old look.

**Step 2. Sandstone that fits the layout.** Today the banks, mesas, hoodoos and cover are boxes in a sandstone skin.
Replace them with fitted Electric Dreams scans (boulders and ridges sized to each block, never stretched more than 2x)
plus a few sculpted pieces where a scan can't hold a shape: the arch (one hero mesh spanning the gorge, built on
the existing walkable top), the hoodoos (layered, wind-cut), the cave mouth and its pillars. Bank edges get a rounded
lip and grass overhang so the creek reads as cut into the ground, not a slot between boxes.

**Step 3. Water and the waterfall.** A proper creek material (depth tint, flow along the creek, foam on rocks), a
waterfall with two scrolling layers plus a mist card at the base, and wet darkening on the rocks at the waterline.
All translucent cards stay small on screen; no fluid sim.

**Step 4. Foliage that doesn't cost frames.** Trees on the rim and grass on the banks are already instanced with
cull distances. Add: ferns and reeds along the creek, moss on rock tops, all instanced, no shadows on grass, tree
impostors past 60 m, a hard cap on instance counts per map.

**Step 5. Light and atmosphere.** Warm low sun, 2 sun cascades over the arena plus distance-field shadows beyond,
height fog in the gorge, a bright sky without volumetric clouds. Exposure locked to a tested range so shade stays
shade.

**Step 6. Audio touch.** The ambience already has birds; add creek and waterfall loops placed on the water (original
audio only).

**Step 7. Test once, then show Vincent.** One desktop batch: import, build, self-test, both tours, fixed-view and
4-bot FPS, ProfileGPU, the shot sheet. Bisect only if FPS drops. Then a before/after sheet for Vincent.

## Performance rules for this slice

- Every new mesh: LOD0-2 (or Nanite where it is opaque and large), one shared Creekbed material family, no per-piece
  textures. Grass and small plants: no shadows, out of distance fields, cull at 30-45 m.
- No Nanite rock in more than 2 sun cascades (R14 lesson: 179 to 123 FPS). Cliffs past the barrier cast no shadow.
- No skyline crag row (it tore into flakes and cost 8 FPS, R19).
- Measure each step's on/off with its `-SBNo...` flag in the final batch.

## Order of work

Steps 1 to 5 are authored in the cloud (Blender scripts, C++ placement, materials by script) and pushed to one
branch. Step 0 and step 7 are the desktop runs, following `docs/COORDINATION.md`. Shots are shown to Vincent only from
the engine, never crude mockups.

## Open questions for Vincent (not blocking)

- Time of day: warm late afternoon (the current setting) or brighter midday like the reference?
- Keep the Electric Dreams trees, or swap to a different free tree set if they read too much like a forest?

## Progress

- **Step 1 authored (2026-12-05, cloud, not yet run in Unreal).** `Art/blender/build_creekbed_outpost.py` makes
  `SM_SB_Kit_CreekPillar_200x200x400` (~300 tris), `SM_SB_Kit_CreekWall_*x110` (112 tris each, three sizes) and
  `SM_SB_Kit_CreekRoof` (576 tris, one shell round the drop hole), slots Steel / Gunmetal / GlowCyan.
  `AShieldbreakArena::BuildCreekbedOutposts` puts them over the team pavilion blocks by exact size and hides the
  boxes (collision kept); the roof replaces each side's slabs only if they still measure 15 x 30 m. Shells cast
  shadows. Missing meshes leave the boxes as they are. `-SBNoCreekbedOutpost` for the old look.
  Desktop: `powershell -ExecutionPolicy Bypass -File Tools\BuildCreekbedOutpost.ps1`, then
  `Tools\ImportCreekbedOutpost.bat`, build, self-test, Creekbed tours, fixed-view FPS with and without the flag.
