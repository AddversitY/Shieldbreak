# Keel No-Pack Ceiling Light Inset Rim — Offline Prototype (`t_7599bd1c`)

> **Scope & Framing:** Offline geometry/verification prototype on local branch `visuals/keel-lamp-inset` (base commit `c91559ef1c7d29367ad0064d3cd1bf9396abd9c8`). This explores a low-cost framing **opportunity** around the existing `160 × 50 × 6 cm` no-pack fallback glow slab when optional Fab pack `SM_LAMP_01` is absent. It is **not** a proven visibility bug, makes **zero changes** to active Keel (`Source/`, `Art/`, `Content/`, `Tools/`, `Config/` are untouched), and makes **no claim** of aesthetic improvement or runtime FPS acceptance from offline geometry alone.

![Keel No-Pack Ceiling Light Inset Rim Dimensioned Diagram](keel_lamp_inset_diagram.png)

## 1. Grounding & Observed Counts

| Reference | Grounding Value |
|---|---|
| Base commit | `c91559ef1c7d29367ad0064d3cd1bf9396abd9c8` |
| QA smoke log (`t_97bce31f` #63) | `Saved/QA/c91559ef1c7d29367ad0064d3cd1bf9396abd9c8/20261212-054414-500827/KeelSmoke.engine.log` (lines `:1406,1442-44`), SHA-256 `2d084acfcdc5f6385eca95f783c641659adedb52950b6f8647b05c8504b5802e` |
| Observed missing optional pack mesh | `SM_LAMP_01` (`/Game/Modular_Scifi_Mechanic_Base/Mesh/SM/PROP/LAMP/SM_LAMP_01.SM_LAMP_01`) |
| Observed interior spots | **10** (`4 × 3` grid at `2600 × 2400 cm` pitch minus 2 cells excluded by `bInside` and `bUnderCanopy` at `(-3900, 0)` and `(+3900, 0)`): **5 at `Yaw = 0°`**, **5 at `Yaw = 90°`** |
| Separate depth lamps (unchanged) | **28** (`BuildKeelDepth`, distinct from the 10 interior spots) |
| Arena source | `Source/Shieldbreak/Game/ShieldbreakArena.cpp` blob `b21d999b667a0766ef0f40d6034f7d174055382d` lines `3134-3220` |
| Layout source | `Source/Shieldbreak/Game/ShieldbreakMapsData.cpp` blob `99cb43958be36d9d6f56d9a3c844c4fb61b3548d` (`HalfExtent = (5200, 3600) cm`, `CeilingZ = 1500 cm`) |
| Existing fallback glow slab | `160 × 50 × 6 cm` (`/Engine/BasicShapes/Cube.Cube`, scale `(1.6, 0.5, 0.06)`, center `CeilingZ - 6 cm`, local `[-80,+80] × [-25,+25] × [-9,-3] cm`) |
| Existing downward SpotLight | `CeilingZ - 40 cm` (`1460 cm` world), `-90°` pitch, `28°/58°` cones, `SourceRadius = 60 cm`, `250 cd`, `Reach = 1800 cm`, `CastShadows = false` |

## 2. Original Prototype Mesh (`SM_SB_Kit_KeelShell_LampRim`)

Authored from scratch in pure single-core Python ([`keel_lamp_inset_gen.py`](keel_lamp_inset_gen.py)) — does **not** clone Fab pack `SM_LAMP_01` or Spire `SM_SB_Spire_LampHousing`.

- **Axes & Units:** Unreal Engine centimeters (`1 unit = 1 cm`); `+X` fixture length (`160 cm` slab axis at `Yaw = 0°`), `+Y` fixture width (`50 cm` slab axis at `Yaw = 0°`), `+Z` up toward ceiling.
- **Pivot & Mount:** `(0, 0, 0)` at ceiling underside `(At.X, At.Y, CeilingZ = 1500 cm)`, matching `BuildKeelDepth` ceiling meshes (`VaultTruss`, `LouvrePanel`, `CommandCanopy`). Mount rotation: `FRotator(0.f, (IX + IY) % 2 ? 90.f : 0.f, 0.f)`, scale `(1, 1, 1)`.
- **Silhouette & Clearances:** Closed watertight chamfered-octagonal open bezel collar (`5` concentric 8-gon rings × `8` corners = **40 vertices, 80 triangles**):
  - **Outer upper armour skirt:** `184.0 × 74.0 cm` (`out_hx = 92`, `out_hy = 37`, `out_d = 122`, `7.0 cm` outer chamfer, `9.0 cm` wall thickness), `Z ∈ [-7.0, -0.5] cm` (`6.5 cm` vertical skirt).
  - **Outer lower 45° bevel lip:** `176.0 × 66.0 cm` (`lip_hx = 88`, `lip_hy = 33`, `lip_d = 116`, `5.0 cm` bottom face width), tapering `4.0 cm` down to `Z = -11.0 cm` (`2.0 cm` below slab bottom `-9.0 cm`, `+29.0 cm` above SpotLight at `-40.0 cm`).
  - **Inner open aperture:** `166.0 × 56.0 cm` (`in_hx = 83`, `in_hy = 28`, `in_d = 109`, `2.0 cm` inner chamfer) — clears the `160 × 50 cm` glow slab by **`+3.0 cm` on `±X` and `±Y`** and **`+2.8284 cm`** perpendicular at the 45° corners in **both `Yaw = 0°` and `Yaw = 90°`**.
  - **Ceiling clearance:** `Z_max = -0.5 cm` (**`+0.5 cm`** strict non-coplanar gap below `CeilingZ = 1500.0 cm`).
  - **UV0:** Box-projected at `1 UV = 400 cm` (matches `docs/KEEL_SHELL_KIT.md`).
- **Single Shared Nonemissive Finish:** `M_ShellSteel` → existing `/Game/Shieldbreak/Art/Materials/MI_SB_ShellSteel.MI_SB_ShellSteel` (`Art/Export/palette.json` `ShellSteel`: linear `[0.1, 0.07, 0.125]`, Metallic `1.0`, Roughness `0.34`, EmissiveStrength `0.0`; `.mtl` `Ke 0 0 0`).
- **Budget & Total Cost at Observed Count:**
  - **80 tris / rim** (`<= 96` cap, `16` tris headroom)
  - **800 tris total** across the **10** observed interior spots (`<= 960` cap)
  - Future UE runtime intent: **1** `UInstancedStaticMeshComponent` draw call, **1** material slot, **0** dynamic MIDs, **0** added lights, `CastShadow = false`, `bAffectDistanceFieldLighting = false`, `ECollisionEnabled::NoCollision`.

## 3. Offline Verification & Negative Controls

All **16/16** offline assertions pass on [`SM_SB_Kit_KeelShell_LampRim.obj`](SM_SB_Kit_KeelShell_LampRim.obj), and both deliberate negative controls are deterministically **REJECTED**:

| Mesh | Verdict | Key Metrics |
|---|---|---|
| [`SM_SB_Kit_KeelShell_LampRim.obj`](SM_SB_Kit_KeelShell_LampRim.obj) | **PASS** (16/16) | `40` verts, `80` tris (`800` @ 10 spots), Euler `V-E+F = 0` (closed genus-1), `0` open/non-manifold/deg/dup faces, `0` deg UVs, `80/80` outward normals, exact signed volume `+40473.666667 cm³` (`0.00e+00` analytic err), `0/80` SAT hits (`Yaw 0°` & `90°`), min XY slab gap `2.8284 cm`, ceiling gap `+0.5 cm`, spot gap `+29.0 cm`, `Ke = [0,0,0]` |
| [`negative_controls/neg_ctrl_intersecting_rim.obj`](negative_controls/neg_ctrl_intersecting_rim.obj) | **REJECT** | Inner aperture shrunk to `152 × 44 cm` (`-4 cm X`, `-3 cm Y` slab clipping); rejected specifically on `opening_clears_slab_yaw_0` & `opening_clears_slab_yaw_90` (`16/80` SAT hits in both rotations) while passing manifold/ceiling/budget checks |
| [`negative_controls/neg_ctrl_degenerate_rim.obj`](negative_controls/neg_ctrl_degenerate_rim.obj) | **REJECT** | Contains an inverted-winding face, duplicate face, and zero-area collinear triangle; rejected on `no_degenerate_faces`, `no_duplicate_faces`, `no_degenerate_uv_faces`, and `watertight_closed_manifold` |

Additional synthetic mutations verified in [`test_keel_lamp_inset.py`](test_keel_lamp_inset.py): ceiling penetration (`z_top = +0.5 cm`), fully inverted winding (`signed_volume < 0`), emissive material (`Ke > 0`), over-budget mesh (`> 96` tris), and multi-material mesh (`2` slots) — all rejected.

## 4. Unchanged Invariants & Rollback Plan

- **Unchanged:** All 10 interior SpotLights (`CeilingZ - 40 cm`, `250 cd`, `28°/58°`, `1800 cm` reach, `1.5` volumetric scattering), all 10 `160 × 50 × 6 cm` glowing slabs (`EmissiveStrength 9.0`), optional Fab pack `SM_LAMP_01` path and `-SBNoKeelPacks` behavior, both CommandCanopy exclusions (`(-3900, 0)` and `(+3900, 0)`), the separate **28** `BuildKeelDepth` lamps, and all gameplay collision/movement/sightlines.
- **Rollback:** Zero active Keel files are edited on this branch; reverting this prototype is a single revert of the local commit. If a future promotion task ever wires the rim into `ShieldbreakArena.cpp`, it must gate the ISM component behind `!bPackLampFixtures && !FParse::Param(FCommandLine::Get(), TEXT("SBNoKeelLampRim"))` so a single CLI flag or one-block revert restores the exact `c91559e` fallback.

## 5. Future In-Engine Verification Checklist (Not Yet Performed)

Offline verification proves geometry fit, clearance, topology, outward normals, and triangle budget only. **Do not claim aesthetic improvement or runtime FPS parity** until a future in-engine pass verifies:

1. **Matched hero views:** Default no-pack Keel hero views (`6_hero_deck`, `12_hero_galleries`, `13_hero_bridge`, `18_hero_overwatch`, `22_hero_ribs`) A/B with and without the rim.
2. **Upward close-ups (both rotations):** Dedicated close-up of a `Yaw = 0°` spot (e.g., `(-1300, 0)`) and a `Yaw = 90°` spot (e.g., `(+1300, 0)`) verifying clean nonemissive `MI_SB_ShellSteel` framing, zero Z-fighting against `CeilingZ = 1500 cm`, zero slab clipping, and unobstructed slab glow.
3. **Canopy & pack-present checks:** `13_hero_bridge` / `21_hero_canopy` confirming `0` rims under excluded canopy cells `(±3900, 0)`, and a pack-present run confirming `SM_LAMP_01` still suppresses fallback rims.
4. **Logs & perf:** Exact log parity (`10` interior spots, `28` depth lamps, `47` total scene lights), zero static-mesh import warnings, A/B fixed-view and 4-bot CSV FPS/frame-time parity against `c91559e` (`+0` lights, `+0` dynamic MIDs, `<= 1` ISM draw call), and runtime confirmation of `NoCollision`, `CastShadow = false`, and `bAffectDistanceFieldLighting = false`.

## 6. Deliverables & Exact Reproduction Commands

| File | Purpose |
|---|---|
| `keel_lamp_inset_gen.py` | Deterministic single-core generator, OBJ/MTL writer, SAT/manifold verifier, SVG+PNG diagram renderer, and plan emitter |
| `test_keel_lamp_inset.py` | 14-test `unittest` verification suite (source parity, geometry, negative controls, synthetic mutations, byte-reproducibility) |
| `SM_SB_Kit_KeelShell_LampRim.obj` / `.mtl` | Original 80-tri closed watertight rim + single shared nonemissive `M_ShellSteel` material |
| `negative_controls/neg_ctrl_intersecting_rim.obj` | Deliberately intersecting negative control (`152 × 44 cm` inner hole) |
| `negative_controls/neg_ctrl_degenerate_rim.obj` | Deliberately degenerate/duplicate/inverted negative control |
| `keel_lamp_inset_diagram.svg` / `.png` | Dimensioned CPU engineering diagram (plan `Yaw 0°`/`90°`, `YZ` cross-section, 10-spot grid, negative-control summary) |
| `keel_lamp_inset_plan.json` | Machine-readable plan with axes, pivot, fit assertions, total cost @ 10 spots, rollback, future checks, and artifact SHA-256s |

```bash
# Regenerate all artifacts deterministically (from repo root)
python3 -B docs/playtests/keel_lamp_inset/keel_lamp_inset_gen.py

# Run full 14-test offline verification suite
python3 -B -m unittest discover -s docs/playtests/keel_lamp_inset -v
```
