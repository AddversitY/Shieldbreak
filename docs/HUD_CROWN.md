# HUD: the Shield Crown (2026-12-07)

Vincent: "aesthetically change the interface, and the shield at the top should be unique and highly detailed."
Original design (Halo-inspired readability, no copied shapes). Palette: ivory cells on black smoked-glass plates,
amber accents, hot orange only for alarms; no red/blue team colours on the HUD (teams show as WHITE / BLACK).

Code: `Source/Shieldbreak/UI/ShieldbreakHUDCrown.cpp`. Mockups: `docs/playtests/2026-12-07_hud_crown/`
(`mockup.html` renders the same geometry in a browser).

## Shield Crown
- 12 bevelled, slanted cells per wing either side of a faceted keystone core with a twin-chevron crest. The wings
  taper and sweep up to pointed, amber-capped tips. Brow line, hatching, quarter ticks, core notches, fill rail.
- Drains from the tips toward the core. Lost shield leaves an amber afterimage that holds 0.45 s, then bleeds away.
- Recharging: a white sweep runs out along the lit cells and the leading cell flickers.
- Under 25%: cells and frame turn amber and pulse. Empty: hot-orange frame pulse; the health V appears under the core.
- Shield pop: shards burst off the core with a flash along the band, plus a soft white screen flash.
- Overshield: a thin gold row on top of the cells. Overcharge Vent: a rail under the crown with the amber sweet spot.

## Rest of the HUD
- Weapon panel (bottom right): angled plate, big magazine count, reserve, one tick per round, grenades as amber
  diamonds, heat as warming cells, holstered weapon.
- Motion tracker: one triangle-fan disc (the old disc was ~400 thick lines), bezel ticks, amber forward notch,
  diamond contacts with a small glow (allies amber, enemies hostile orange-red).
- Score plates (top right, team WHITE / BLACK, yours outlined amber) and kill feed plates that slide in and fade.

## Performance
Everything is flat Canvas triangles batched into one draw per texture/blend run, plus one 64x32 procedural glow
texture. No materials, no widgets, no new assets.

## Cvars
- `sb.HUDClassic 1`: the old HUD, for an FPS/look A/B.
- `sb.HUDCrownPreview <0-1>`: screenshots only, forces the crown's shield fraction (-1 = off).

Not changed here: crosshair, hit markers, scopes (the combat thread owns descope-on-damage), scoreboard, medals.
