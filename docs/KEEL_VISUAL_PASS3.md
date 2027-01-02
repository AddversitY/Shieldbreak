# Keel visual pass 3

**On by default. Built and run on the desktop as part of `5a2840c0` (2027-01-01); Vincent has not approved the look yet.** Launch with `-SBNoKeelPass3` to restore the
[pass 2](KEEL_VISUAL_PASS2.md) look with all other options held constant. To compare
against #41, disable both passes. The rough fixes, FPS trim and window selection are
independent. Painted space remains the default, with photos opt-in via `-SBKeelPhotoSpace`.
No import or palette rebuild is needed.

## What changed

In the [December captures](playtests/2026-12-23_keel_beauty/before_after.jpg), blue
rib and wall lights compete with the cyan door outline. The wide trench entrance has
no corresponding illuminated arch. Pass 3 puts a warm cue at the opening and lowers
the contrast of repeated lines behind moving players. The changes are local to arena
construction in `ShieldbreakArena.cpp`. RGB values below are linear.

| Area | Finish | Cost with the full kit |
|---|---|---|
| Deck doors and trench mouths | The existing arch and threshold inlay on both faces emits amber (1, 0.56, 0.20). The small amber pin above the arch stays. The wide trench mouths and fallback angular frames use their existing `M_AlienRose` keystones for the same cue. | One opaque material instance shared across openings. No added lights or surfaces. |
| Jambs and thresholds | The steel inside the arch is lighter (0.16, 0.16, 0.17), with metallic 0.72 and roughness 0.46. This should help black armour stand out in the opening and soften highlights crossing white boots. | One material instance shared by the entire arch set. Same steel slot and shader. |
| Bays, structural ribs and ledges | The shell’s blue and cyan slots become neutral guides at 0.44 per channel. The pearl wall-foot and column lines from pass 2 stay in place. | One opaque instance shared by five mesh sets, including the machine alcove. |
| Overhead structure and reactor | The equivalent slots on the canopy, louvres, trusses, torn ribs, cells and crown use a quieter 0.30 per channel. Warm lamps and amber cores keep their authored output. | One opaque instance shared by seven mesh sets. No extra texture samples. |
| Bridge lighting | The four existing upward canopy spots use neutral (0.64, 0.64, 0.64). The old blue tint had linear luminance 0.640 before exposure. Downlights stay warm. When the canopy kit is absent, the two existing bridge fills now match at neutral 0.85 and 60 cd each. | Colour and fallback intensity only. Light counts, positions, radii, cones and shadows stay fixed. |
| Bridge numbers | Both 01 and 02 use warm grey paint (0.48, 0.47, 0.44). Each keeps its own worn digit mask, opacity and projection. Legacy chevrons are untouched. | Two material instances for the existing decal components. No additional decal draws or translucent layers. |

The three line materials use the existing `M_SB_Surface` at roughness 0.45. Together
with the jambs, this moves the adjusted surfaces above the 0.38 and 0.40 reflection
cutoffs. The six additional dynamic material instances are constructed once. There
are no new meshes, per-frame updates, collision changes or layout edits. **Zero FPS
loss is a target.** Changes to reflected light and bloom still need measurement.

## Desktop comparison

1. Use the same LFS assets, local packs, graphics settings and idle desktop for both
   cases. Follow [Keel measuring](KEEL_MEASURING.md) for the editor build with
   `-MaxParallelActions=2`, full self-test and Keel tour. Warm shaders first.
2. From the checkout root run these commands sequentially. Each alternates
   `nopass3` (only `-SBNoKeelPass3`) and `pass3` (default) for three pairs. The new
   modes check the engine log for `Keel visual pass 3: off` or `on` to catch stale builds.

```powershell
powershell -ExecutionPolicy Bypass -File Tools\MeasureKeelWindows.ps1 -Mode Pass3 -Runs 3 -ArmorShots
powershell -ExecutionPolicy Bypass -File Tools\MeasureKeelWindows.ps1 -Mode Pass3Bots -Runs 3
```

3. Compare `runs.csv` and `medians.csv` under `Saved\Logs\Keel-Pass3-<timestamp>`
   (1920×1080 fixed spawn, zero bots) and `Keel-Pass3Bots-<timestamp>` (1280×720,
   four bots). Check the painted window report and matching shell, lamp and decal counts.
   Repeat noisy pairs. Reject a repeatable median FPS loss in either fixture. Also
   compare fixed-view 1% lows, GPU ms and ProfileGPU reflections. The 78.1 FPS
   fixed-view goal remains separate from the no-regression check.
4. Use a clean pair’s full `Tag` values from the fixed-view CSV with
   `Tools\CompareShots.ps1 -Src Saved\Screenshots\Shots -BeforeTag <nopass3-tag> -AfterTag <pass3-tag> -Out Saved\Pass3Review`.
   Check the following views at full size.

| Views | Check |
|---|---|
| 16, 17, 26, 27 | Read the deck arch from either side and find the amber keystone above the trench. Check the stair-side sightline. Walk through slowly and at sprint speed, looking down for shimmer where the two authored sill faces meet. |
| 8, 10 | Identify each bridge by its number across the Cradle. Check for lost strokes or coloured paint. |
| 7, 12, 18–25, 30 | Check the edge guides, canopy highlights, alcove and reactor against their surroundings. Retain the visible warm fixtures. |
| 37–39 | Confirm both helmet and shoulder outlines, separated white plates and distinct amber visors on deck, in the trench and on the bridge. |

## Checks completed here

The offline map validator passed all six maps. The exported slot reports match the
portal overrides and 16 seam slots across 12 shell and depth sets. PowerShell 7.4.19
passed 25 simulated launches across all six modes and rejected a simulated stale
build. The simulations used synthetic reports and CSV data.

Inspect the actual imported slots if a cue is missing. The two-sided portal meshes
and stair geometry are intact. Any visible overlap needs a separate geometry review.
No pass 3 engine captures, FPS results or visual approval yet.
