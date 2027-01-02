# Keel loop 4: gravity-lift pad and black finish

Two fixes from the loop 3 audit: the gravity lifts still used engine cylinders, and the Black side's set pieces got lost on the
dark walls. They follow the [loop 3 set pieces](KEEL_LOOP3_ARTIFACTS.md). Made by Claude Opus 5.6 on
`mm/loop4/grav-black-opus`, 2027-01-02.

**Status: the mesh is built and checked in Blender 5.3.1 on Linux. The C++ has not been compiled in Unreal. Nothing has been
imported or run in the game, and the frame cost is not measured.** See [what was checked](#what-was-checked).

| Flag | Effect |
|---|---|
| `-SBNoKeelLoop4GravLift` | The old cyan disc and pole |
| `-SBNoKeelLoop4BlackRim` | The loop 3 black finish |
| `-SBNoMapArt` | Also brings back the old lift shapes |

## Gravity-lift pad

`SM_SB_Kit_KeelLoop4_GravLiftPad`: 780 triangles, 180 x 180 x 30 cm, two on the map at (0, ±1700, 0).

- A chamfered floor ring round a shallow eight-vane turbine, with six low fins. Each fin has a lit amber chevron pointing up, and
  amber arcs run round the ring between them.
- One fin is taller and has two chevrons. The game turns it toward the landing spot, so the pad shows which way it throws you.
- The cyan pole is hidden, and nothing stands over the middle. The tallest part is 30 cm, at the rim.
- The pad covers the same floor as the old disc. The trigger, launch and prediction code is unchanged.
- Slots: `M_HullPlate` and `M_HullFrame` use `MI_SB_KeelPlate` and `MI_SB_KeelFrame`. `M_HullAmber` keeps the imported `MI_SB_HullAmber`.
- No collision, shadow, navigation or lights, and it is out of Lumen's scene.

Only Keel gets it. The lifts on Bastion and Spire keep the old shapes, because the pad is made of Keel's hull. If the mesh is not
imported, Keel keeps the old shapes too and logs one warning.

The weapon and power-up pads also use flat discs. They are in other classes (`ShieldbreakWeaponPickup`, `ShieldbreakPowerup`)
and are unchanged.

## Black finish

This covers the Black half's `M_Ivory` slot: the Figurehead, the Fairleads and the Loom shuttles. White is unchanged.

| Parameter | Loop 3 | Loop 4 |
|---|---:|---:|
| BaseColor | 0.012, 0.0125, 0.014 | 0.032, 0.032, 0.033 |
| Metallic | 0.35 | 0.82 |
| RoughnessMin / RoughnessMax | 0.24 / 0.42 | 0.16 / 0.30 |
| ReliefDepth | 0.0014 (from `MI_SB_KeelPlate`) | 0.0004 |

Lower relief keeps the plate scan from breaking up the highlight along a strake.

**Judge this one on screen.** Most of the gain comes from the smoother surface. By the standard metal formula the head-on reflectance only
goes from about 0.030 to 0.033, and the diffuse part falls from about 0.008 to 0.006. So the bevels should glint more, but a
face with nothing bright to reflect will be as dark as before, or slightly darker. If it still gets lost, raise BaseColor first,
toward 0.05 to 0.06: at this Metallic, BaseColor is most of the reflectance. Keep the three channels equal.

Smoother surfaces can also cost more in Lumen reflections, so include this flag in the frame-rate runs.

## Desktop steps

From the checkout, one after another:

```bat
Tools\ImportKeelLoop4Artifacts.bat
set "UE=%USERPROFILE%\Epic Games\UE_5.8\Engine"
call "%UE%\Build\BatchFiles\Build.bat" ShieldbreakEditor Win64 Development -Project="%CD%\Shieldbreak.uproject" -WaitMutex -NoHotReload -MaxParallelActions=2
```

1. The FBX is committed. Run `Tools\BuildKeelLoop4Artifacts.ps1` only after changing the Blender script. It also runs the checker.
2. Check that `Saved\Logs\MapArtImport.txt` says RESULT OK with one mesh, and that `KeelShellNanite.txt` lists one. Leave any
   re-saved `MI_SB_Hull*` materials out of the commit.
3. Run the full self-test and the Keel tour. On Keel, the `gravity lifts` step checks that both lifts still land you on target, and
   `Keel loop 4 artifacts: gravity-lift pads` (also `-SBTestFilter=artifacts`) fails if the pad is missing or the pole shows.
4. Look at `7_hero_trench`, `12_hero_galleries`, `17_hero_mouth` and `a06_choir_mouth` for the pad. Check that the amber reads at range now
   that the pole is gone, and that the double chevron points at the pod.
5. Look at `11_hero_breach` and `a09_semaphore_window` for the black finish, with and without `-SBNoKeelLoop4BlackRim`.
6. Fixed view at 1080p, three alternating runs with and without both flags. Compare medians.
7. Commit `SM_SB_Kit_KeelLoop4_GravLiftPad.uasset` through Git LFS. Until then the map shows the old lifts.

## What was checked

| Check | Result |
|---|---|
| Blender 5.3.1 build: outward faces, no degenerate faces, triangle budget, size limits, open middle | Passed |
| `check_keel_loop4_artifacts.py`, in system Python and in Blender's own | RESULT OK |
| The same checker on seven deliberately broken copies | Failed all seven, as it should |
| `check_keel_loop3_artifacts.py` and `check_keel_artifacts.py` | RESULT OK |
| The two real `.cpp` files compiled against small stand-in Unreal types and run: default, each flag off, mesh missing, another map, dedicated server | Passed |
| Draft Blender render looked at by eye | Ring, vanes and chevrons read clearly |
| `BuildKeelLoop4Artifacts.ps1`, `ImportKeelLoop4Artifacts.bat` | Not run (no PowerShell or Unreal here) |
| Unreal C++ build, in-game look, frame rate | Not done |

## Files

- `Art/blender/build_keel_loop4_artifacts.py`
- `Art/Export/MapKit/SM_SB_Kit_KeelLoop4_GravLiftPad.fbx`, `keel_loop4_artifacts_report.txt`
- `Tools/BuildKeelLoop4Artifacts.ps1`, `ImportKeelLoop4Artifacts.bat`, `check_keel_loop4_artifacts.py`
- `Source/Shieldbreak/Game/ShieldbreakGravLift.h/.cpp`, `ShieldbreakKeelLoop3Artifacts.cpp`
