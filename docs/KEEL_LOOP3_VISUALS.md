# Keel Loop 3 visuals (T5)

Keel enables this local pass by default. Launch with `-SBNoKeelLoop3Visuals` for the same build without the pass. The switch controls the strips **and** the fallback hull material changes. It is independent of `-SBNoKeelPass3`, the FPS settings, artifact switches and replicated layout bits. No import is needed.

## What to look for

| Location | White half (−X) | Black half (+X) |
| --- | --- | --- |
| Lintel and sill | One continuous platinum bar with amber end stops | Two separated amber bars on graphite |
| Outer jambs | Long platinum inserts below eye level | Short amber inserts with more exposed obsidian backing |
| Stair ends and balcony turns | Platinum | Warm amber |

The repeated pattern gives a second clue when exposure or distance makes the colour hard to see. The existing amber arch remains the exit cue on both sides. The centre of the opening stays clear.

- **Doors.** Both faces of the 12 shell portals supply their actual transforms, including bridge door moves and compressed cowls. The header starts 365 cm above deck level. Jamb inserts stay at least 267 cm from the centre, outside the 250 cm half-opening. The sill inlay sits on the existing steel at local Y 34 and tops out at 3.5 cm, level with the authored light at Y 10.
- **Stairs.** The 20 flights use the resolved ramp endpoints, including the reversed climbs and B1–B3 variants. With the AlienStep mesh the first riser and last tread get paired end marks. With the fallback hull's smooth FloorMetal2 slopes, thin rails follow the incline with short marks at each end. The two crane arms stay clear. On B2, a 6 cm strip turns along the outer balcony edge, 28 cm inboard of the drop and clear of the Breach curb cap.
- **Sightlines.** In the Loop 2 spawn and door-out captures, a bright band crosses the view behind the approach cover. The fallback hull now uses the subdued platinum finish on the existing light slots of WallBand, WallPlate and BandAccent. Check the effect across the whole hull, including dark corners that previously received more bounce. Lamps, exposure, armour, team materials and the underlying assets stay unchanged.

## Implementation and cost

`AShieldbreakArena::BuildLayout` calls `ShieldbreakKeelLoop3Visuals::Apply` after spawn points, so a server-directed layout rebuild also recreates the inlays. The arena owns the components and clears them with the other dressing. The pass skips dedicated servers, other maps, missing cube or surface assets, `-SBNoMapArt`, `-SBNoKeelShell` and `-SBNoKeelAlienSlice`. Absent shell portals get no door bars. Other stair kits, including the optional pack stair mesh, get no marks fitted to a different profile.

Three static instanced mesh groups share the arena's 100 cm cube and use three opaque instances of `M_SB_Surface`. Graphite has no emission. Platinum emits linear RGB (0.24, 0.24, 0.23) and amber (0.48, 0.21, 0.04), both below the existing door line. Roughness is 0.52, above the [Keel reflection cutoff](KEEL_FPS_RECOVERY.md). New components have no collision, overlaps, navigation influence, shadows, distance-field lighting or ray tracing visibility. No new lights, decals, ticks, textures or renderer settings.

Expected counts with all B options, 24 shell faces and the indicated cladding follow. The log prints `Keel Loop 3 visuals on` and group counts, or the disabling switch.

| Flight surface | Graphite | Platinum | Amber | Total cubes | Triangles at 12 per cube |
| --- | ---: | ---: | ---: | ---: | ---: |
| Hull slopes | 96 | 110 | 182 | 388 | 4,656 |
| AlienStep | 96 | 90 | 162 | 348 | 4,176 |

**Target at 1920×1080 is at least ~98 FPS and at most 0.3 FPS loss**, about 0.031 ms at 98 FPS. The expectation of a small cost rests on three single-section instance groups and narrow opaque surfaces. Actual draws depend on passes and culling. Screen traces, bloom, shading and the changed hull emission can still affect frame time. The [Loop 2 result](COORDINATION.md) of 98.3 FPS on `ade54176` is historical. No T5 frame time or recognition time has been measured.

## Verification

- A standalone C++20 harness compiled the module logic with substitute engine types and exercised original, landing and B1–B5 layouts with both flight surfaces. Checks passed for 144 portal faces, 120 flight placements, 12 crane-arm exclusions, component counts and the off, dedicated-server and other-map guards. It uses the layout data from [the offline checker](../Tools/check_keel_artifacts.py). It cannot verify actual imported geometry or Unreal compilation.
- The mesh names and light slots matched the export reports under `Art/Export/MapKit`. The material parameters matched `Tools/import_art.py`. Checked the construction pattern against the arena, artifacts and traversal code and Epic's UE 5.8 references for [instances](https://dev.epicgames.com/documentation/unreal-engine/API/Runtime/Engine/UInstancedStaticMeshComponent?application_version=5.8), [primitive flags](https://dev.epicgames.com/documentation/unreal-engine/API/Runtime/Engine/UPrimitiveComponent?application_version=5.8) and [dynamic materials](https://dev.epicgames.com/documentation/unreal-engine/API/Runtime/Engine/UMaterialInstanceDynamic?application_version=5.8).
- `python3 -B Tools/check_keel_artifacts.py` passed. It checks existing artifact clearance separately.

### Desktop checks still required

1. Build once with UE 5.8.4 and `-MaxParallelActions=2` using [Keel measuring](KEEL_MEASURING.md). Run the full self-test and Keel tour sequentially. Keep content, graphics, other switches and background load fixed.
2. Warm shaders. Alternate at least three pairs on the **same binary** using the arguments below after the project path. Give each run a unique shot tag. Save each log and CSV before the next run. Compare fixed-view medians, GPU and render thread time, 1% lows and Lumen passes. Repeat noisy pairs. Run a second paired test replacing the shot switches with `-SBTestFilter="Bot match sanity"` for four bots.
3. Separately add `-SBHeroShots -SBArmorShots` to the fixed-view cases for views 3, 16, 26, 27 and 37–39. Check both suits, particularly black shoulders against the dimmer hull. For traversal use `-SBTestFilter=traversal -SBTraversalShots -SBCleanShots` instead of `-SBShots`. Inspect t01–t13 and t16–t26 for shimmer, unsupported strips, blocked views and the four balcony turns. Walk and slide through in both directions. Check `-SBNoKeelB1` and `-SBNoKeelB2` separately.
4. Show randomized, HUD-free views from both halves for 200 ms each. Record correct side calls and misses by location before signing off on side recognition.

```text
"/Engine/Maps/Entry?Map=Keel?Mode=Slayer" -game -windowed -ResX=1920 -ResY=1080 -log -SBSelfTest -SBShots -SBCleanShots -SBShotTag=t5off1 -SBNoKeelLoop3Visuals
"/Engine/Maps/Entry?Map=Keel?Mode=Slayer" -game -windowed -ResX=1920 -ResY=1080 -log -SBSelfTest -SBShots -SBCleanShots -SBShotTag=t5on1
```
