# Gun look pass (2026-12-08)

Vincent: the guns "look extremely dull", and the zoomed optic view should be "something really cool rather than the
dullness that it currently is". This pass is code and material only (no new models, no paid tools).

## Scope optics v2 (`Source/Shieldbreak/UI/ShieldbreakHUDScopes.cpp`)

Two original instruments in the Shield Crown family: ivory and graphite plates, amber light, no red or blue.

- **Marksman (Battle Rifle):** an amber holographic reticle with a soft bloom and a dark backing, so it holds on
  bright scenery. It has a lit centre over a small crown chevron, tapered posts in from the rim, holdover bars,
  chevron brackets and a ring of four arcs. Housing shoulders carry pulsing amber strips, and a keystone plate under
  the lens holds slanted round cells (live rounds are ivory). Readouts show the model and magnification on the left,
  and the range with a ten-cell range bar on the right.
- **LongRange (Sniper):** an etched black cross with heavy posts, a mil ladder of diamonds, a lit amber centre,
  rangefinder corners at zoom 2, a heading tape and side shrouds whose amber strips show the zoom level. An
  **iris shutter** snaps shut and open (0.2 s) when the zoom level changes.
- **Shared:**
  - The lens housing **drifts** a little against your turning and bobs with your stride (a spring). The reticle, and
    so the aim point, stays at the screen centre, and a dark eyebox crescent creeps in on the trailing side.
  - The **glass** has a knurled, key-lit bezel, a colour fringe at the rim, a faint coating and three glints that
    slide with the drift.
  - The **housing** has a hood, panel seams and four amber indicator lights.
  - **Boot-up** on scope-in: a scan line sweeps the glass, the stems draw out, the arc ring rotates into place and
    the readouts flicker on.
  - **Lock brackets:** red-orange brackets close in while an enemy is under the reticle. This is the same
    information as Halo's red reticle, and the reticle itself turns too.
  - **Lens grade:** the first-person camera adds chromatic fringing toward the edge, a vignette and a little
    contrast and saturation. Its weight follows the scope blend, so it is 0 at the hip.
- Cvars: `sb.ScopeClassic 1` brings back the flat 2026-11 overlays for an A/B, `sb.ScopeDrift` scales the drift
  (0 = locked), and `sb.ScopeGrade` (0-1) sets the lens grade.
- Cost: about 1.5k Canvas triangles a frame while scoped, batched like the crown, plus the camera post-process
  weight. Nothing is drawn at the hip.
- Offline mockup (browser port of the same drawing code over a Keel shot): `docs/playtests/2026-12-08_gun_look/mockup/`.

## Weapon material and light

- `M_SB_WeaponPBR` (built by `Tools/import_art.py`, so rerun `Tools\ImportArt.ps1 -Folders Weapons`):
  - `WhiteLift` 1.4 lifts the light paint only. The baked ceramic sits at 0.5 albedo and read as flat grey in game.
  - `RoughnessScale` now defaults to 0.75, for a glossier ceramic.
  - The glow mask is recoloured toward `EmissiveTint` (amber, the HUD's accent; `EmissiveRetint 0` gives back the
    baked cyan).
  - An **energy pulse** runs along the gun's length (`PulseStrength` 0.6, `PulseLength` 45 cm, `PulseSpeed` 0.4/s).
- `sb.FPSheen` (0.75 cd, default on; 1.5 flattened the top faces to paper white in the 2026-12-08 desktop shots): a big soft point light ahead of and above the first-person gun, on lighting
  channel 1 only (the first-person arms and gun), so the top faces and bevels catch a sheen in dark interiors.
  Set it to 0 for an A/B; it applies to new spawns.

## Not in this pass

Silhouettes are unchanged. If the gun models themselves are the next limit, test one Tripo Battle Rifle from a
concept on the current plan before buying credits (see the thread "Make the guns look better").
