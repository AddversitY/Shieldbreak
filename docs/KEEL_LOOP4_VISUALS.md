# Keel Loop 4 windows, treads and fan rims (L4-T2)

## Window selection

**PhotoSpace stays off until explicitly requested.** Vincent has yet to choose the final stills. The existing selector in `AShieldbreakArena::BuildMapArt` already gates the photo load. The selection log now shows the material name and photo opt-in state.

| Launch | Expected result |
| --- | --- |
| No window switch | `M_SB_KeelDeepSpace`, photo opt-in off, no photo load |
| `-SBKeelPhotoSpace` with valid assets | `M_SB_KeelPhotoSpace`, photo opt-in on |
| `-SBKeelPhotoSpace` with missing or unusable photos | `M_SB_KeelDeepSpace` with a `FALLBACK` warning and reason |

If DeepSpace is also unavailable, the existing flat panorama is the last resort. The [window flags and precedence](KEEL_SPACE_WINDOWS.md) are unchanged. Importing photos with `Tools/MakeKeelPhotoSpace.bat` never opts a launch in. No assets were regenerated.

## Instanced details

The pass runs by default during each local Keel build. **`-SBNoKeelLoop4Treads` removes both cleats and rims** while retaining Loop 3. The [Loop 3](KEEL_LOOP3_VISUALS.md) guards also apply, including `-SBNoKeelLoop3Visuals` and dedicated server exclusion. Window selection is independent.

- Each of 20 smooth `SM_H_FloorMetal2` flights gets six graphite cleats between its rails. The ramp's resolved endpoints and width set the slope and span, including descending runs. Each 10 cm strip sits halfway into the cladding, with 0.6 cm exposed above the surface to prevent depth fighting. Crane arms and modeled stairs stay clear.
- Four 2 cm platinum strips follow the inside of each existing fan housing, clear of the grille and top stencil. Without housings or an existing platinum batch there are no rims.
- Loop 4 appends transforms before Loop 3 registers its static cube instances. The groups disable collision, overlaps, navigation influence, shadow casting, distance-field lighting and ray tracing visibility. There are no new materials, lights, ticks or components. With 24 portal faces, six fans and the default hull layout, expect 216 graphite, 134 platinum and 182 amber instances. The increase is 144 cubes or 1,728 triangles before culling.

## Checks and desktop acceptance

Standalone C++20 checks with substitute engine types passed for all 128 layout flag combinations, including cleat positions, orientation, rail clearance, fan placement and batch settings. Separate cases covered modeled steps, absent fans, disable switches, other maps and dedicated servers. The extracted window selector passed 48 cases across all flag combinations with valid photos, a missing material or a missing Moon texture. The offline artifact checker passed. Includes were checked against Epic's UE 5.8 references for [instanced meshes](https://dev.epicgames.com/documentation/unreal-engine/API/Runtime/Engine/UInstancedStaticMeshComponent?application_version=5.8), [static meshes](https://dev.epicgames.com/documentation/unreal-engine/API/Runtime/Engine/UStaticMesh?application_version=5.8), [command line](https://dev.epicgames.com/documentation/unreal-engine/API/Runtime/Core/FCommandLine?application_version=5.8) and [parsing](https://dev.epicgames.com/documentation/unreal-engine/API/Runtime/Core/FParse?application_version=5.8).

**Unreal compilation, visual inspection, draw counts and the 0.1 FPS budget remain unverified.** On the UE 5.8.4 desktop, run sequentially with hydrated LFS assets.

1. Build with `-MaxParallelActions=2`. Run the full self-test, Keel tour and traversal. Inspect both directions of the flights for shimmer or buried strips. Check `14_hero_fans` for stencil clearance and black armour contrast.
2. Follow [Keel measuring](KEEL_MEASURING.md) at 1920×1080. Warm shaders and alternate at least three pairs of the same build with default flags and with only `-SBNoKeelLoop4Treads` added. Use `-SBSelfTest -SBShots -SBCleanShots` and unique shot tags. Repeat with the four-bot match. Check actual draws and GPU time. Target a fixed-view median loss of at most 0.1 FPS. Repeat if noise obscures that difference.
3. Separately run `Tools/MeasureKeelWindows.ps1 -Mode Windows -SpaceShots` and inspect the bridge and parallax views. Check `Keel window material resolves` and the selected material in the log. Exclude `FALLBACK` runs from photo comparisons.
