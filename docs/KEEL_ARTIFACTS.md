# Keel artifacts

Six original hanging pieces, one silhouette per zone, so a player can name where they are from the ceiling line alone.
Made by Claude Opus 5.6 on `mm/keel-loop2/artifacts-opus`, 2027-01-02; fitted to the finished B1 to B5 layout on `mm/keel-loop2/merged`.

PR #50 and all six imported meshes are in `main` at `6ae68555`. The final loop 2 desktop run used `ade54176` in UE 5.8.4.
See [what was checked](#what-was-checked) for the recorded results and the review fixes awaiting desktop verification.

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

The mirrored east and west placements use the same meshes and finishes.

## Materials

No new materials or textures. Every surface is opaque.

| Mesh slot | Material in the map | Used for |
|---|---|---|
| `M_HullPlate` | `MI_SB_KeelPlate` | Main bodies |
| `M_HullFrame` | `MI_SB_KeelFrame` | Darker structure |
| `M_HullAmber` | Imported `MI_SB_HullAmber`; on the Choir, one tinted copy of `MI_SB_KeelPulse` | Accent trim |
| `M_ShellLamp` | Imported `MI_SB_ShellLamp` | Warm white lamp faces (Astrolabe, Semaphore) |

`ShieldbreakKeelArtifacts.cpp` binds these materials directly. The Keelstone's shared amber slot uses emissive strength `1.1`.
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

The final loop 2 desktop run alternated three 1080p fixed-view samples per variant. The median was **98.3 FPS with artifacts**
and **98.1 FPS without**. The 0.2 FPS difference was within run-to-run variation and both medians met the 78.1 FPS target.
See the loop 2 results in [COORDINATION.md](COORDINATION.md).

The artifact budget is 1.5 FPS. The implementation uses the following settings.

- no lights, shadow casting, collision, navigation, overlap events or tick,
- left out of Lumen's distance field,
- opaque shared materials, one instanced component per kind,
- Nanite, as on the shell kit, which takes the place of hand-made LODs. `ImportKeelArtifacts.bat` turns it on,
- not built on a dedicated server.

If the cost is too high, remove the Mooring Winch first: it is four of the eleven pieces and 36% of the triangles.

## Flags

| Flag | Effect |
|---|---|
| `-SBNoKeelArtifacts` | No artifacts, and none of the [loop 3 set](KEEL_LOOP3_ARTIFACTS.md) (`-SBNoKeelLoop3Artifacts` removes only that) |
| `-SBNoMapArt`, `-SBNoKeelDepth`, `-SBNoKeelShell`, `-SBNoKeelAlienSlice` | Also leave them out, because the parts they hang from are gone |
| `-SBTestFilter=artifacts` | Selects the artifact steps in a Keel self-test |
| `-SBArtifactShots` | Adds the twelve cameras below and suppresses the controls panel |
| `-SBCleanShots` | Hides the HUD at capture setup and suppresses the controls panel from startup |

Normal map construction skips missing meshes and logs a warning. The Keel self-test requires each exact mesh asset to load,
have LOD 0 triangles and nonzero bounds, and be assigned to its registered instance set with the expected instance count.
Use the default art flags for this check. With `-SBNoKeelArtifacts`, the test requires zero artifact components.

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

Build from the checkout after pulling the six Git LFS meshes.

```bat
set "UE=%USERPROFILE%\Epic Games\UE_5.8\Engine"
call "%UE%\Build\BatchFiles\Build.bat" ShieldbreakEditor Win64 Development -Project="%CD%\Shieldbreak.uproject" -WaitMutex -NoHotReload -MaxParallelActions=2
```

For a reimport, check `Saved/Logs/MapArtImport.txt` for `RESULT OK, 6 meshes` and `Saved/Logs/KeelShellNanite.txt`
for six meshes with Nanite enabled. See [the desktop checklist](KEEL_LOOP2_CHECKLIST.md#2-ue-58-import-optional) for the import command.

Run checks and the "after" shots, then the "before" set.

```bat
start "" /wait "%UE%\Binaries\Win64\UnrealEditor.exe" "%CD%\Shieldbreak.uproject" "/Engine/Maps/Entry?Map=Keel?Mode=Slayer" -game -log -SBSelfTest -SBTestFilter=artifacts -SBArtifactShots -SBCleanShots -windowed -ResX=1920 -ResY=1080 -ForceRes -SBShotTag=artafter
start "" /wait "%UE%\Binaries\Win64\UnrealEditor.exe" "%CD%\Shieldbreak.uproject" "/Engine/Maps/Entry?Map=Keel?Mode=Slayer" -game -log -SBSelfTest -SBTestFilter=artifacts -SBArtifactShots -SBCleanShots -windowed -ResX=1920 -ResY=1080 -ForceRes -SBNoKeelArtifacts -SBShotTag=artbefore
```

Use [the desktop checklist](KEEL_LOOP2_CHECKLIST.md) for the full suite, Keel tour, traversal and alternating 1080p runs.
`Tools/VerifyKeelLoop2.ps1` runs the artifact FPS comparison and reports both medians. Also record the Keel tour's four-bot FPS,
since the fixed camera may see only some of the pieces.

Look for: glare from the Keelstone eye, the clamp sitting on the rib, lamp spill on the winches, and both armour colours still
reading clearly against the pieces.

## What was checked

| Check | Result |
|---|---|
| Blender 5.3.1 (Linux) build: outward faces, no degenerate faces, 600 to 2,200 triangles, mesh inside its declared boxes | Passed, all six |
| FBX read back: one mesh, same triangles, bounds and slots as the report, no zero-area UVs | Passed, all six |
| `Tools/check_keel_artifacts.py` | RESULT OK |
| Preview images looked at by eye | All six silhouettes read |
| UE 5.8.4 desktop import and build | Succeeded in loop 2 with the VS 2022 AutoSDK workaround for the build |
| Final loop 2 desktop tests (`ade54176`) | Full suite 229/229, Keel tour 77/77, traversal 24/24, artifacts 4/4. The earlier `d86aec8b` run also passed the artifacts-off check at 3/3. |
| Final 1080p fixed view (`ade54176`) | 98.3 FPS with artifacts, 98.1 FPS without (three-run medians) |
| Final loop 2 screenshots | Captured in game. The controls panel obscured parts of `a01_keelstone_deck` and `a03_tourniquet_floor`. |
| Review fixes | Desktop build, strict artifact test in both modes and fresh captures pending |

## Files

- `Art/blender/build_keel_artifacts.py`, `Art/blender/render_keel_artifacts.py`
- `Art/Export/MapKit/SM_SB_Kit_KeelArtifact_*.fbx`, `keel_artifacts_report.txt`
- `Content/Shieldbreak/Art/MapKit/SM_SB_Kit_KeelArtifact_*.uasset` (six Git LFS assets, under `/Game/Shieldbreak/Art/MapKit` in Unreal)
- `Tools/BuildKeelArtifacts.ps1` (`-Render` also draws the previews), `ImportKeelArtifacts.bat`, `check_keel_artifacts.py`
- `Source/Shieldbreak/Game/ShieldbreakKeelArtifacts.h/.cpp`, `Source/Shieldbreak/Test/ShieldbreakKeelArtifactSteps.cpp`

To move a piece, change its line in `Pieces()` and run the checker. To change its shape, edit the Blender script: the build stops if
the mesh leaves its boxes in `Pieces()`.
