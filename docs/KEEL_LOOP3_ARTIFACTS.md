# Keel loop 3 set pieces

Five original kinds of set dressing for the parts of Keel that were still blank wall or dark ceiling. They follow the
[loop 2 artifacts](KEEL_ARTIFACTS.md) pipeline. Made by Claude Opus 5.6 on `mm/loop3/blender-opus`, 2027-01-02.

**Status: meshes built and checked in Blender 5.3.1 on Linux. The C++ is uncompiled. Nothing has been imported or run in
Unreal, and the frame cost is not measured.** See [what was checked](#what-was-checked).

They are visual only: no collision, shadows, lights, navigation or tick. `-SBNoKeelLoop3Artifacts` removes them.

## The five

Coordinates are Unreal cm from the map's floor origin.

| Piece | Where | Placed at (x, y, z) | Triangles each | Placed total |
|---|---|---|---:|---:|
| **Figurehead** x2 | Bulkhead over each bridge window, facing mid | (±3870, 0, 930) | 1,048 | 2,096 |
| **Fairlead** x12 | Over the doors | (±3870, ±1500, 930), (±2550, ±1970, 930), (±2550, ±2030, 930) | 396 | 4,752 |
| **SoundingLine** x2 | Middle band, in front of each trench mouth | (0, ±1560, 1500) | 1,644 | 3,288 |
| **Floodgate** x2 | Flank side of each trench mouth | (0, ±2030, 1090) | 1,172 | 2,344 |
| **Loom** x2 | Galleries flanks | (±3210, -2760, 1500) | 1,360 | 2,720 |

Twenty placed pieces, 15,200 triangles of the 16,000 budget, before Nanite. Eight instanced components: one per kind, and one
per half for the three team pieces.

### Design intent

- **Figurehead.** A ship carries its figurehead at the bow. Two raked wings of hull strakes bracket the painted 01 / 02, joined by
  a low prow under the number. It names the base you are attacking, from the pod and the far deck.
- **Fairlead.** Two pairs of horns sweep down and in to a plumb on the door's centre line, so the wall above a door now
  points at it. It is on the mid side of the bridge doors, and on both sides of the flank doors, where the stairs and the
  balcony compete for attention. It takes no floor: its lowest point is 2.3 m above the opening.
- **SoundingLine.** Ten heavy lead lines on a yoke. They get longer toward the sides, so the lit band on each weight draws an
  arch over the trench mouth. The middle is open for lift riders.
- **Floodgate.** The trench mouth's watertight gate, drawn up and locked over the opening, with its teeth showing. It fills the
  flat wall between the leaning vault plates, above the two brain tanks.
- **Loom.** A cable loom under the darkest ceiling on the map: nine crossing warps through a tall reed, with lit shuttles.

### Team sides

The `M_Ivory` slot is painted satin white on the White half (-X) and polished black on the Black half (+X), with amber on both. That
covers the Figurehead's strakes, the Fairlead's horns and the Loom's shuttles, so each half shows its colour at the base, at
every marked door and in the Galleries. The SoundingLine and Floodgate are shared ground and stay graphite. There is no red or blue.

## Materials

No new materials, textures or palette colours. Every surface is opaque.

| Mesh slot | Material in the map |
|---|---|
| `M_Ivory` | One tinted copy of `MI_SB_KeelPlate` per half |
| `M_HullPlate`, `M_HullFrame` | `MI_SB_KeelPlate`, `MI_SB_KeelFrame` |
| `M_HullAmber`, `M_ShellLamp` | Imported `MI_SB_HullAmber`, `MI_SB_ShellLamp` |

The pieces do not receive decals, because the bridge numbers' decal boxes reach 45 cm out of the wall. They are also out of Lumen's
indirect light, so the amber lines show but do not light the wall behind them.

## Clearance

`Tools/check_keel_loop3_artifacts.py` reads the placements from the C++, the exported FBX files and the map data, and checks the
layout with B1 to B5 on and with them off.

| Piece | Headroom to spare over a Power Jump (cm) | Height over the nearest door opening (cm) |
|---|---:|---:|
| Figurehead | 9 | none near |
| Fairlead | 9 | 230 |
| SoundingLine | 86 | 860 |
| Floodgate | 519 | 640 |
| Loom | 19 | 240 |

- Nothing is below z 780, so landings, doorways, flag stands, lifts and bot lanes are untouched.
- The check also keeps the pieces out of the trusses, louvres, vault plates, columns, torn ribs, door cowls, brain tanks, fans,
  canopies and the loop 2 artifacts. Those sizes are written out by hand in `dressing()`, so update them if that art moves.
- A lift rider's head peaks at 1224. Everything within 1.6 m of the riders' line ends at 1310 or higher.
- As in loop 2, a Power Jump from low cover can still put the camera inside a piece for a moment.
- If B1 or B3 is switched off, the bridge doors move into the corner, where the vault plates leave no room. Those four Fairleads
  are then left out.

## Flags

| Flag | Effect |
|---|---|
| `-SBNoKeelLoop3Artifacts` | No loop 3 pieces. The loop 2 artifacts stay |
| `-SBNoKeelArtifacts` | Neither set |
| `-SBNoMapArt`, `-SBNoKeelDepth`, `-SBNoKeelShell`, `-SBNoKeelAlienSlice` | Also leave both out |

`-SBNoKeelArtifacts` now removes both sets, so for this set's own cost compare the default with `-SBNoKeelLoop3Artifacts`.

## Desktop steps

From the checkout, one after another:

```bat
powershell -ExecutionPolicy Bypass -File Tools\BuildKeelLoop3Artifacts.ps1
Tools\ImportKeelLoop3Artifacts.bat
set "UE=%USERPROFILE%\Epic Games\UE_5.8\Engine"
call "%UE%\Build\BatchFiles\Build.bat" ShieldbreakEditor Win64 Development -Project="%CD%\Shieldbreak.uproject" -WaitMutex -NoHotReload -MaxParallelActions=2
```

1. The FBX files are committed, so the first line is only needed after changing the Blender script. It runs the checker too. A
   rebuild rewrites the FBX time stamps, so Git shows them as changed even when the shapes are the same.
2. Check that `Saved\Logs\MapArtImport.txt` says RESULT OK with five meshes, and that `KeelShellNanite.txt` lists five. Leave any
   re-saved `MI_SB_Hull*` materials out of the commit.
3. In the game log, look for `Keel loop 3 artifacts: 5 of 5 kinds, 20 placed`. A missing mesh logs one warning and is skipped. `-SBTestFilter=artifacts` also covers this set:
   it fails if any of the five meshes is missing, so import before running the self-tests.
4. Run the full self-test and `-SBTestFilter=traversal`.
5. Fixed view at 1080p, three alternating runs with and without `-SBNoKeelLoop3Artifacts`. Compare medians.
6. Commit the five `SM_SB_Kit_KeelLoop3_*.uasset` files through Git LFS. Until then the map shows none of this.

The `-SBShots` views should catch four of the five: `10_hero_landmark` (Figurehead, Fairlead), `16_hero_door` (Fairlead),
`7_hero_trench` (SoundingLine) and `12_hero_galleries` (Floodgate). No fixed view faces the Loom. Stand at (-2350, -2250, 506) and look
toward (-3300, -2850, 1150).

Look for: the amber edges drowning out the white strakes, black horns getting lost on the dark wall, and the bridge number still reading
clearly between the wings.

If the cost is too high, remove the eight flank-door Fairleads first. They are 21% of the triangles.

## What was checked

| Check | Result |
|---|---|
| Blender 5.3.1 (Linux) build: outward faces, no degenerate faces, mesh inside its declared boxes | Passed, all five |
| `check_keel_loop3_artifacts.py`, in system Python and in Blender's own | RESULT OK |
| The checker's FBX reader on the six loop 2 files, which already import the right way round | Matches their report |
| `check_keel_artifacts.py` (loop 2) after the hook | RESULT OK |
| Draft Blender previews looked at by eye | Silhouettes read. The vault plates and brain tanks are not in that scene |
| `BuildKeelLoop3Artifacts.ps1`, `ImportKeelLoop3Artifacts.bat` | Not run (no PowerShell or Unreal here) |
| Real `.cpp` files and self-test step compiled against small stand-in UE types, run on the real map data (T9) | Passed with B1 to B5 on and off; a missing mesh fails the test |
| Unreal C++ build, in-game look, frame rate | Not done |

## Files

- `Art/blender/build_keel_loop3_artifacts.py`
- `Art/Export/MapKit/SM_SB_Kit_KeelLoop3_*.fbx`, `keel_loop3_artifacts_report.txt`
- `Tools/BuildKeelLoop3Artifacts.ps1`, `ImportKeelLoop3Artifacts.bat`, `check_keel_loop3_artifacts.py`
- `Source/Shieldbreak/Game/ShieldbreakKeelLoop3Artifacts.h/.cpp`, called from the end of `ShieldbreakKeelArtifacts::Build`

To move a piece, change its line in `Pieces()` and run the checker. To change its shape, edit the Blender script: the build stops if the
mesh leaves its boxes in `Pieces()`.
