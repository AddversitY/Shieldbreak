# Keel beauty pass (2026-12-23)

Visual only: no layout, collision or gameplay code changed. `before_after.jpg` has matched cameras (left: main + the
merged Keel branches before this pass; right: after). `after_*.jpg` are full-size frames.

## What changed
- **Modelled again in Blender** (`Art/blender/keel_beauty_parts.py`, used by the existing `build_keel_*.py`): hanging pod,
  deck columns, all seven cover plinths, bridge consoles (glass displays, ship line hologram), four wall panels.
- **Colour:** graphite walls and deck; purple only on ribs, arches and inset plates. Rose capsules are gone.
- **Light:** fewer, softer warm lamps in the existing housings (`-SBKeelOldLamps` restores the old lamps only), lamp
  strips on the pod, no violet floor pools, locked exposure -4.1 (was -3).
- **Windows:** debris smears and the reflected disc are gone; nebula has more contrast.
- `Tools/ApplyKeelPalette.bat` pushes `Art/Export/palette.json` onto existing material instances (the importer only
  creates them) and turns Nanite on for the heavy pieces. Run it after any import that changes the palette.

## Results
| Check | Result |
|---|---|
| Editor build | PASS |
| Full self-test (Crucible) | 216/218; 158.8 FPS with 4 bots |
| Keel self-test, two runs | 49/50 both; **124.0 / 127.6 FPS** with 4 bots, 1280x720 |
| Keel fixed view, 1920x1080 | before 78.1; final 69.7 / 69.5 / 74.1; final with old lamps, sky and exposure 76.0 |

- **The fixed view is slower**, by roughly 5-11% (single "before" run, uncontrolled desktop load). The captured GPU
  frame went from 12.73 ms to 12.93-13.05 ms, mostly Lumen reflections.
- The 4-bot runs are after only. The ~110-115 in HANDOFF.md is from an earlier day, so this is not a measured gain.
- **Failures:** the known `Hands never pass through guns`, and `A body killed over another dead body lands on it`.
  The second is intermittent: failed in the full run, then 1 pass and 1 fail alone. This pass touches no physics code,
  but it was not rerun on main, so the cause is open.

## Still rough
Bright lamp hotspot on the Breach wall (view 23), speckle in the canopy lens (views 13, 18), plain ramp sides (view 7),
slightly mottled walls under the bridge windows.
