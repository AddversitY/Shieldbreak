# Keel space windows: choosing and checking the view (2026-12-28)

**Not built or run in Unreal yet.** Follows `KEEL_FINISH_PLAN.md` 3.3.

## Where the material is assigned

`AShieldbreakArena::BuildMapArt` (`Source/Shieldbreak/Game/ShieldbreakArena.cpp`) is the only place. It builds three window
panels (Breach north wall, both bridge end walls) and a glass pane in front of each.

Before this change, the photo view became the default as soon as `M_SB_KeelPhotoSpace` existed, so running
`Tools/MakeKeelPhotoSpace.bat` alone would have changed the shipping look and its cost. It is now opt-in.

## Flags

| Flag | Windows show |
|---|---|
| none | The shipping view: painted deep space (`M_SB_KeelDeepSpace`) |
| `-SBKeelPhotoSpace` | NASA photos (`M_SB_KeelPhotoSpace`) |
| `-SBKeelPaintedSpace` | Painted deep space, whatever ships |
| `-SBKeelSpaceOff` | Plain near-black panels, for the frame-time floor. The glass stays |
| `-SBKeelFlatSpace` | The first flat panorama, without glass (older flag) |

If several are given, the first in this order wins and a warning is logged: Photo, Painted, Off, Flat.

Photo view only, no re-import needed: `-SBSpaceBrightness=`, `-SBSpaceStars=`, `-SBSpacePlanet=`, `-SBSpaceMoon=`,
`-SBSpaceNebula=` (0 to 0.35), `-SBSpacePlanetScale=` (0.73 is the smaller planet of decision D3).

**When Vincent approves the photos:** change `KeelShippingSpace` to `EKeelSpace::Photo` near the top of `ShieldbreakArena.cpp`.

## When the photos can't be shown

The windows keep the painted view if the photo material is missing, if any of its three photos is missing, an engine
placeholder or under 1024 pixels wide, or if it did not compile. The log says why: `Keel windows: the requested view is
unavailable, showing M_SB_KeelDeepSpace (FALLBACK: ...)`. The compile check runs in uncooked runs only (`UnrealEditor.exe -game`,
which is what the test scripts use). A photo run may pause at load while its shaders compile.

**Check the `INFO  Keel windows:` line under every fixed-view FPS figure.** If it says `FALLBACK`, that run did not measure the photos.

## Checks

- Self-test: `Keel window material resolves` (Keel only, so its total goes up by one).
- `-SBShots -SBSpaceShots` adds these views before the spawn view. The FPS camera is unchanged.

| View | Plan check | Shows |
|---|---|---|
| `31_space_hero` | V1 | Planet and moon together, from the red overwatch |
| `32_space_empty` | V2 | Sky only, from the red bridge deck. Repeat with `-SBSpaceNebula=0.2` |
| `33_space_seam` | V3 | Both lines where the star map could show a join |
| `34` to `36_space_walk_a/b/c` | V4 | Three stops 16 m apart; only the moon and planet should shift against the stars |

The cameras were placed with an offline ray cast of the map's blocks and the shader's planet, moon and seam maths. Dressing
meshes (canopy, mullion shapes) were not in it, so check the first shots for anything in the way. Stills can't show star
shimmer; that still needs a walk in game. Views 13, 18, 7 and 23 (plan V5, V6) come from `-SBHeroShots`.
