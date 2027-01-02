# Keel artifacts

Six original hanging pieces, one silhouette per zone, so a player can name where they are from the ceiling line alone.
Made by Claude Opus 5.6 on `mm/keel-loop2/artifacts-opus`, 2027-01-02; fitted to the finished B1 to B5 layout on `mm/keel-loop2/merged`.

**Status: meshes built and checked in Blender 5.3.1. The C++ is uncompiled. Nothing has been imported or run in Unreal, and
the frame cost is not measured.** See [what was checked](#what-was-checked).

They are visual only: no collision, shadows, lights, navigation, tick or gameplay. `-SBNoKeelArtifacts` removes them.

## The six

Coordinates are Unreal cm from the map's floor origin. Yaw is 0 unless given.

| Artifact | Zone | Placed at (x, y, z) | Triangles | Lowest point |
|---|---|---|---:|---:|
| **Keelstone** | Cradle and Trench | (0, 0, 1528) | 1,976 | 1176 |
| **Tourniquet** | North Breach | (0, 2650, 1500) | 1,536 | 1037 |
| **Choir** | South Galleries | (0, -3600, 700) | 1,556 | 700 |
| **Astrolabe** x2 | Command Bridges | (-4300, 0, 1236), (4300, 0, 1236) yaw 180 | 1,668 | 1115 |
| **Semaphore** x2 | Approach Decks | (-2100, 0, 1170), (2100, 0, 1170) yaw 180 | 1,296 | 998 |
| **Mooring Winch** x4 | Corner Docks | (±4400, 2860, 1500), (±4400, -2860, 1500) yaw 180 | 1,532 | 977 |

Eleven placed pieces, 17,124 triangles before Nanite. Each kind is one instanced component: 6 components, 20 material slots.

### Design intent

- **Keelstone.** The ship's spine breaks through the ceiling over the pod: two keel blades, ribs that reach out and down, and
  an amber eye in the middle. It is the only wide shape on the centreline, so it marks mid from both decks and the trench.
- **Tourniquet.** The crew clamped the torn centre rib to stop the hull tearing further. Two crescent jaws and their screws
  grip the real rib of the shell kit. The two sides differ on purpose: the damage was not tidy.
- **Choir.** Nine resonator pipes of different heights on the hull behind the reactor ring, with lit mouths. The shared pulse
  material runs in world X, so the mouths light one after another. The only tall upright rhythm on the map.
- **Astrolabe.** Nested tilted rings and a pointer under the canopy lens, over the flag: the bridge's navigation instrument.
- **Semaphore.** A signal beam socketed between the two approach-deck pillars, with a ring dial in the middle and hanging signal vanes on each side. It frames the way
  from the bridge to the middle.
- **Mooring Winch.** Drum, cable and hanging grapple over each corner dock. The grapple hangs on the far side of each dock.

Both halves get the same pieces in the same finish, so an artifact names a zone and not a team.

## Materials

No new materials or textures. Every surface is opaque.

| Mesh slot | Material in the map | Used for |
|---|---|---|
| `M_HullPlate` | `MI_SB_KeelPlate` | Main bodies |
| `M_HullFrame` | `MI_SB_KeelFrame` | Darker structure |
| `M_HullAmber` | Imported `MI_SB_HullAmber`; on the Choir, one tinted copy of `MI_SB_KeelPulse` | Accent trim |
| `M_ShellLamp` | Imported `MI_SB_ShellLamp` | Warm white lamp faces (Astrolabe, Semaphore) |

They are bound in `ShieldbreakKeelArtifacts.cpp` and not through `ApplyKitSurfaces`, which turns `M_HullAmber` violet on Keel.
With `-SBNoKeelPulse` the Choir keeps the plain amber.

UVs are box projected, one tile per 4 m. Each pivot is at the mount: the top for hanging pieces, the wall for the Choir.

## Clearance

`Tools/check_keel_artifacts.py` (plain Python, no Unreal or Blender) reads the placements from the C++ and the blocks, ramps and
lifts from `ShieldbreakMapsData.cpp`, and the real B1 to B5 numbers from `BuildKeelLayout` in `ShieldbreakArena.cpp`. It checks the
layout with B1 to B5 on and with them off, and that no screenshot camera stands inside the map.

| Artifact | Headroom to spare over a Power Jump (cm) | Nearest doorway (cm) |
|---|---:|---:|
| Keelstone | 34 | 1515 |
| Tourniquet | 463 | 614 |
| Choir | 129 | 1439 |
| Astrolabe | 92 | 1098 |
| Semaphore | 75 | 1561 |
| Mooring Winch | 53 | 694 |

- Headroom uses a 387 cm Power Jump plus a 184 cm soldier. A normal jump is 258 cm.
- The Keelstone's 34 cm is over a lift rider, whose head peaks at 1224 along x = 0; its middle ends at 1258. Its rails sit 28 cm up
  inside the solid ceiling (1500 to 1600), which hides them. The lower rib tips stay at |x| of 190 or more, clear of that path.
- B1's top landing (|x| 4600 to 4900, z 700) reaches further in than the brief said and ran under the first Astrolabe, 374 cm below
  its rim. The Astrolabe is now three quarters of that size: its rim ends 59 cm short of the landing.
- A player who jumps off that landing toward the flag still passes close under the Astrolabe; at the top of a normal jump the eyes
  are level with its lowest point. A Power Jump there goes through it.
- A Power Jump from low cover, such as a pod lip or the flag dais, can still put a head inside a piece. Nothing blocks the player,
  but the camera may clip through for a moment.

## Frame cost

Not measured. The budget is under 1.5 FPS, with Keel at 78.1 or above in the 1080p fixed view. To keep the cost low:

- no lights, shadow casting, collision, navigation, overlap events or tick,
- left out of Lumen's distance field,
- opaque shared materials, one instanced component per kind,
- Nanite, as on the shell kit, which takes the place of hand-made LODs. `ImportKeelArtifacts.bat` turns it on,
- not built on a dedicated server.

If the cost is too high, remove the Mooring Winch first: it is four of the eleven pieces and 36% of the triangles.

## Flags

| Flag | Effect |
|---|---|
| `-SBNoKeelArtifacts` | No artifacts |
| `-SBNoMapArt`, `-SBNoKeelDepth`, `-SBNoKeelShell`, `-SBNoKeelAlienSlice` | Also leave them out, because the parts they hang from are gone |
| `-SBTestFilter=artifacts` | Runs only the artifact checks |
| `-SBArtifactShots` | Adds the twelve screenshots below |

If a mesh is not imported, it is skipped and the log warns once. The self-test writes an INFO line for it, not a failure.

## Cameras

Every camera is at standing eye height. The same list runs with `-SBNoKeelArtifacts`, for the "before" set.

| Camera | From | Look at |
|---|---|---|
| `a01_keelstone_deck` | (-1500, 1100, 506) | (0, 0, 1060) |
| `a02_keelstone_trench` | (-300, -1550, 156) | (0, 0, 1040) |
| `a03_tourniquet_floor` | (-1250, 2230, 156) | (0, 2650, 950) |
| `a04_tourniquet_catwalk` | (-620, 3400, 806) | (0, 2650, 1090) |
| `a05_choir_ring` | (0, -2540, 156) | (0, -3600, 960) |
| `a06_choir_mouth` | (0, -1500, 156) | (0, -3600, 800) |
| `a07_astrolabe_deck` | (-4200, -750, 506) | (-4300, 0, 1090) |
| `a08_astrolabe_overwatch` | (-4950, 500, 856) | (-4300, 0, 1100) |
| `a09_semaphore_window` | (-3250, 250, 506) | (-2100, 0, 1080) |
| `a10_semaphore_arm` | (-1150, -50, 581) | (-2100, 0, 1110) |
| `a11_winch_spawn` | (-5000, 2400, 506) | (-4400, 2860, 1100) |
| `a12_winch_south` | (-4050, -2250, 506) | (-4400, -2860, 1150) |

[Blender previews](playtests/2027-01-02_keel_artifacts/) from these cameras show shape and framing only, with the B1 to B5 layout.
The blocks are plain, the lights are stand-ins, and the wall shell bays are not drawn. They are not game screenshots.

## Desktop steps

From the checkout, one after another:

```bat
powershell -ExecutionPolicy Bypass -File Tools\BuildKeelArtifacts.ps1
Tools\ImportKeelArtifacts.bat
set "UE=%USERPROFILE%\Epic Games\UE_5.8\Engine"
call "%UE%\Build\BatchFiles\Build.bat" ShieldbreakEditor Win64 Development -Project="%CD%\Shieldbreak.uproject" -WaitMutex -NoHotReload -MaxParallelActions=2
```

1. The FBX files are committed, so the first line is only needed after changing the Blender script.
2. Check that `Saved\Logs\MapArtImport.txt` says RESULT OK with six meshes, and `KeelShellNanite.txt` lists six with Nanite on.
   The importer also re-saves some `MI_SB_Hull*` materials with the same values. Leave those out of the commit.
3. Checks and "after" shots, then the "before" set:

```bat
start "" /wait "%UE%\Binaries\Win64\UnrealEditor.exe" "%CD%\Shieldbreak.uproject" "/Engine/Maps/Entry?Map=Keel?Mode=Slayer" -game -log -SBSelfTest -SBTestFilter=artifacts -SBArtifactShots -SBCleanShots -windowed -ResX=1920 -ResY=1080 -ForceRes -SBShotTag=artafter
start "" /wait "%UE%\Binaries\Win64\UnrealEditor.exe" "%CD%\Shieldbreak.uproject" "/Engine/Maps/Entry?Map=Keel?Mode=Slayer" -game -log -SBSelfTest -SBTestFilter=artifacts -SBArtifactShots -SBCleanShots -windowed -ResX=1920 -ResY=1080 -ForceRes -SBNoKeelArtifacts -SBShotTag=artbefore
```

4. Run the full self-test, the Keel tour and `-SBTestFilter=traversal`.
5. Fixed view at 1080p, three alternating runs with and without `-SBNoKeelArtifacts`, as in [Keel measuring](KEEL_MEASURING.md).
   `MeasureKeelWindows.ps1` has no mode for this pair yet. Compare medians. That view may not show every piece, so also read the
   four-bot average.
6. Commit the six imported `.uasset` files through Git LFS. Until then the map shows no artifacts.

Look for: glare from the Keelstone eye, the clamp sitting on the rib, lamp spill on the winches, and both armour colours still
reading clearly against the pieces.

## What was checked

| Check | Result |
|---|---|
| Blender 5.3.1 (Linux) build: outward faces, no degenerate faces, 600 to 2,200 triangles, mesh inside its declared boxes | Passed, all six |
| FBX read back: one mesh, same triangles, bounds and slots as the report, no zero-area UVs | Passed, all six |
| `Tools/check_keel_artifacts.py` | RESULT OK |
| Preview images looked at by eye | All six silhouettes read |
| `BuildKeelArtifacts.ps1`, `ImportKeelArtifacts.bat` | Not run (no PowerShell or Unreal here) |
| C++ build, self-tests, in-game look, frame rate | Not done |

## Files

- `Art/blender/build_keel_artifacts.py`, `render_keel_artifacts.py`
- `Art/Export/MapKit/SM_SB_Kit_KeelArtifact_*.fbx`, `keel_artifacts_report.txt`
- `Tools/BuildKeelArtifacts.ps1` (`-Render` also draws the previews), `ImportKeelArtifacts.bat`, `check_keel_artifacts.py`
- `Source/Shieldbreak/Game/ShieldbreakKeelArtifacts.h/.cpp`, `Source/Shieldbreak/Test/ShieldbreakKeelArtifactSteps.cpp`

To move a piece, change its line in `Pieces()` and run the checker. To change its shape, edit the Blender script: the build stops if
the mesh leaves its boxes in `Pieces()`.
