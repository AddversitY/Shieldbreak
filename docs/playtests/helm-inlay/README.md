# Keel Bridge Cover Top-Face Instrument Inlay — Offline Concept & Geometric Feasibility Study (`t_f66c1526`)

- **Verdict:** **RETURN (offline concept feasibility)** — do **not** adopt into runtime, do **not** edit meshes/materials/C++, and do **not** schedule a Windows/Unreal test on this concept.
- **Branch / Base:** `visuals/helm-inlay` atop unchanged base `c91559ef1c7d29367ad0064d3cd1bf9396abd9c8` (docs-only commit under `docs/playtests/helm-inlay/` and `docs/COORDINATION.md`).
- **Upstream references verified:**
  - `t_aa1c8e7b` `#51` `helm-lead-return.tar.gz` SHA256 `3be6c6e495f44f6ab6682612dd432d556477a34552b0d9b85a0b312ebb060a72` (31/31 internal `SHA256SUMS` OK; `qa/QA-README.md`, `independent.log`, and `check.log` establish all 28 stock console treatments/sites lose a previously clear eye-level line).
  - Docs-only reference `0f5c05dd5e6c59bfa3fec318919a7bcf67491a32` and `t_b440b92e` `#45` (`keel-helm-c91559e.zip` SHA256 `97256b98b656f3cb6ddcd6001743b0ca9197b943eff730416c757c16b54a8560`).

---

## 1. Executive Summary — Why This Concept Returns Offline

While constraining an inlay strictly to the existing upward plate faces of `SM_H_FloorMetal.fbx` preserves **zero geometry delta** (retaining all `8/8` `200.000 cm` solid corridor clearances, `4/4` `Z=506` eye-level lines, and `74/74` peek sweep heights per site that were broken by all `28/28` console treatments in `#51`), real FBX inspection, C++ source-route proof, and exact `1280×720` perspective projections establish **four independent blockers**:

1. **Inconspicuous at standing approach (grazing collapse):** At the mirrored standing bridge approach `(±3300, ±750, 506) -> (±4500, ±750, 460)` (`1200.8 cm`, `2.15°` grazing), the entire `200×300 cm` cover top collapses to **`215.4 × 5.0 px`** (`987.6 px²`, `0.107%` of 720p) at `78°` HFOV and **`174.4 × 4.0 px`** (`647.6 px²`, `0.070%` of 720p) at `90°` HFOV. Minimum quadrant height is `1.77–2.18 px`, the real `4 cm` world-X center seam is sub-pixel (`0.08–0.10 px`), and a `12 cm` telemetry bar depth is `0.24–0.30 px`. Even in elevated View 21 (`9.16°` grazing on near `#80`), the top occupies only `0.850%` (`78°`) / `0.557%` (`90°`) of the frame (`292.8×51.5 px` / `237.1×41.7 px`, `399/400` clear, `1` sample clipped by `ramp_2`); opposite-Y `#78` collapses to `86.3×7.7 px` / `69.9×6.2 px` (`0.049%` / `0.032%`), and far `#79`/`#81` are out of frame (`0/400`).
2. **Zero UVs and 4-quad flat-top topology ceiling:** Real binary `Art/Export/MapKit/SM_H_FloorMetal.fbx` (`1451c388e4f5f8f30b7ae6fd4422a159571a19272ae0f6eb86f39a49b3523683`, `104` verts, `188` tris, `2` slots `M_HullFrame`/`M_HullDeck`) contains **zero UV channels** (`LayerElementUV` absent; `uv_layer_count = 0`). Only **`8` triangles (`4` rectangular quads: `q0` `[50,51]`, `q1` `[94,95]`, `q2` `[138,139]`, `q3` `[182,183]`)** form the flat upward top at local `Z = 0.0` (`world Z = 461.0`), and they share `M_HullDeck` with `168` bevel/side/bottom triangles. Without adding triangles or authoring UVs/textures, the finest possible flush pattern is a coarse 2×2 quadrant split — an actual subdued instrument motif (Panel C of [`inlay_plan_dimensioned.svg`](inlay_plan_dimensioned.svg)) cannot be represented on unchanged geometry.
3. **Unintended global blast radius (`98.22%` spill):** Keel spawns **`225` `SM_H_FloorMetal` instances across `48` blocks** (`42` `"metal"` + `6` `"cover"`, all falling back to `CladRecipe("stone")`) in one shared ISMC. Only **`4` instances (`1.78%`)** sit on bridge covers `#78–#81`; **`221` instances (`98.22%`)** cover `44` other floors/platforms/cover blocks across the map. Modifying `SM_H_FloorMetal` in place causes massive unintended global spillover.
4. **`ApplyKitSurfaces` overwrite & non-mirrored `CladTop` Yaw:** On default Keel (`CladKit="H"`, `bForerunner=true`), `AShieldbreakArena::BuildCladding()` calls `ApplyKitSurfaces()` (`ShieldbreakArena.cpp:2962`), which overwrites **both** `M_HullDeck` and `M_HullFrame` to `MI_SB_KeelMauveDark` (`ShieldbreakArena.cpp:746-751`) and skips `TeamTint`/`CladTint` (`M_Trim` MID path is bypassed at `:2965` via empty `Slots`). Only un-matched slots such as `M_ShellScreen` (`[0.10, 0.32, 0.95]`, emissive `0.06` in `Art/Export/palette.json`) and `M_ShellSteel` (`[0.10, 0.07, 0.125]`, emissive `0.0`) survive `ApplyKitSurfaces`. Moreover, `CladTop()` (`ShieldbreakMapArt.cpp:330-353`) emits identical `Yaw = +90°`, `Scale = (0.75, 0.50, 1.0)`, `Z = 461.0` on both Red (`#78/#80`) and Blue (`#79/#81`), so any asymmetric arena-facing vs window-facing slot assignment flips backwards on Blue unless `CladTop` orientation is also changed.

---

## 2. Real FBX Topology & `CladTop` Transform

- **Mesh:** `Art/Export/MapKit/SM_H_FloorMetal.fbx` (`SHA256 1451c388e4f5f8f30b7ae6fd4422a159571a19272ae0f6eb86f39a49b3523683`, `23,360 B`, FBX 7400, `UpAxis=2`, `CoordAxisSign=-1`, `Lcl Rotation=(180,0,0)`, `Lcl Scaling=(-1,-1,-1)`).
- **Exact counts:** `104` vertices, `188` triangles, `0` UV channels (`LayerElementUV` absent), `2` material slots (`M_HullFrame`: `12` tris, `M_HullDeck`: `176` tris).
- **Face breakdown (outward UE local `+Z` normal after `det(Lcl Scaling) = -1`):**
  - `8` flat upward top-plate tris (`Z = 0.0`, `M_HullDeck`): 4 quads (`q0: [50,51]`, `q1: [94,95]`, `q2: [138,139]`, `q3: [182,183]`), each `192 × 192 cm` local → **`96.0 × 144.0 cm` world** under `CladTop`.
  - `48` top 1 cm bevel tris (`Z ∈ [-1.0, 0.0]`, `M_HullDeck`).
  - `2` upward backing seam tris (`Z = -1.0`, `M_HullFrame`, exposed in the `4.0 cm` world-X and `6.0 cm` world-Y center seams).
  - `130` side/lower-bevel/bottom tris (`Z ∈ [-6.0, -1.0]`).
- **Exact `CladTop` transform (`ShieldbreakMapArt.cpp:330-353`):** All four bridge cover blocks (`#78` Red `+Y (-4500,+750,350)`, `#79` Blue `+Y (+4500,+750,350)`, `#80` Red `-Y (-4500,-750,350)`, `#81` Blue `-Y (+4500,-750,350)`) have `Size = (200, 300, 110)` (`Style = "metal"` → `CladRecipe("stone")` fallback at `:247`) and receive:
  - `Location = (cx, cy, 461.0)` (`TopZ = 460.0 + Lift = 1.0`), `Yaw = +90°`, `Scale = (0.75, 0.50, 1.0)`.
  - World mapping: `(dx, dy, dz) = (-0.50 * ly, +0.75 * lx, lz)` -> exact `200.0 × 300.0 cm` cover top footprint, zero overhang.
- **Prototype face/colour assignment ([`face_colour_assignment.json`](face_colour_assignment.json)):** Reassigns ONLY the `8` flat top triangles (`0` vertex/tri/seam/cladding/collision/light delta):
  - `q0, q1` (tris `50, 51, 94, 95`; arena-facing half on Red `#78/#80`, window-facing on Blue `#79/#81`): `M_ShellScreen` (`[0.10, 0.32, 0.95]`, subdued emissive `0.06`).
  - `q2, q3` (tris `138, 139, 182, 183`): `M_ShellSteel` (`[0.10, 0.07, 0.125]`, emissive `0.0`).
  - All `180` other triangles: unchanged (`M_HullDeck`/`M_HullFrame` → `MI_SB_KeelMauveDark`).

---

## 3. Source-Route & `ApplyKitSurfaces` Proof

Verified directly against `Source/Shieldbreak/Game/ShieldbreakArena.cpp` and `ShieldbreakMapArt.cpp` at `c91559ef`:

| Route / Condition | Source Line(s) | `SM_H_FloorMetal` Placed | Outcome |
|---|---|---:|---|
| Default Keel (no pack assets present) | `Arena.cpp:1446` returns `false` before `:2867`; `MapArt.cpp:527` (`CladKit="H"`), `Arena.cpp:2888` (`bForerunner=true`) | `225` | Active H-kit route; `ApplyKitSurfaces` at `:2962`; `M_Trim` MID skipped at `:2965` |
| Pack walls-only OR floors-only | `Arena.cpp:1446` (`Walls.Num()==0 \|\| Floors.Num()==0`) | `225` | Falls back to default H-kit route |
| Pack walls + floors both present (without `-SBNoKeelPackKit`) | `Arena.cpp:2867` calls `BuildKeelPackKit()` -> returns early | `0` | H-kit cladding skipped completely |
| Non-H kit (`-SBQuaterniusClad` or `CladKit="Q"`) | `Arena.cpp:2888-2891, :2965` | `0` | Loads `SciFiKit/SM_Q_FloorMetal` + `M_Trim` MID tinting |
| `-SBNoCladding` or Dedicated Server | `Arena.cpp:2861` | `0` | Cladding disabled |
| Missing `SM_H_FloorMetal` asset (`Mesh == nullptr`) | `Arena.cpp:2892` (`if (!Mesh) continue;`) | `0` | Group skipped cleanly |

**`ApplyKitSurfaces` slot survival (`ShieldbreakArena.cpp:712-780`, default Keel `bKeelScanHull=true, bAlienHazard=true`):**
- Overwritten: `M_HullDeck` → `MI_SB_KeelMauveDark`, `M_HullFrame` → `MI_SB_KeelMauveDark`, `M_HullPlate` → `MI_SB_KeelMauve`, `M_HullLight`/`M_HullAmber` → `MI_SB_AlienViolet`.
- Survives authored material: `M_ShellScreen`, `M_ShellSteel`, `M_ShellHull`.

---

## 4. Matched 1280×720 Projections, Visibility & Occlusion

See [`inlay_plan_dimensioned.svg`](inlay_plan_dimensioned.svg) (dimensioned plan) and [`inlay_projections_1280x720.svg`](inlay_projections_1280x720.svg) (exact geometric projections, **not** an invented game still):

| View & Site | Dist (cm) | Grazing | 78° BBox (px) | 78° Area (% 720p) | 90° BBox (px) | 90° Area (% 720p) | Clear Rays | 4 cm X-Seam (78°/90°) | Min Quad H (78°/90°) | Occluders |
|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|---|
| Canon View 21 — `#80` (near) | 998.9 | 9.16° | 292.8 × 51.5 | 7835.8 px² (0.850%) | 237.1 × 41.7 | 5138.3 px² (0.557%) | 399 / 400 | 3.05 / 2.47 px | 20.14 / 16.31 px | `ramp_2` (1/400) |
| Canon View 21 — `#78` (opp-Y) | 2407.9 | 3.79° | 86.3 × 7.7 | 450.3 px² (0.049%) | 69.9 × 6.2 | 295.3 px² (0.032%) | 400 / 400 | 1.31 / 1.06 px | 3.41 / 2.76 px | none |
| Canon View 21 — `#79` / `#81` (far) | 8820.3 / 8543.9 | 1.03° / 1.07° | out of frame | 0.0 px² (0.000%) | out of frame | 0.0 px² (0.000%) | 0 / 0 | 0.00 / 0.00 px | 0.00 / 0.00 px | out of frustum |
| Mirrored View 21 — all 4 near sites (`#78–#81`) | 998.9 | 9.16° | 292.8 × 51.5 | 7835.8 px² (0.850%) | 237.1 × 41.7 | 5138.3 px² (0.557%) | 399 / 400 | 3.05 / 2.47 px | 20.14 / 16.31 px | matching `ramp_0..3` (1/400) |
| Mirrored Standing Approach — all 4 sites (`#78–#81`) | 1200.8 | 2.15° | 215.4 × 5.0 | 987.6 px² (0.107%) | 174.4 × 4.0 | 647.6 px² (0.070%) | 400 / 400 | 0.10 / 0.08 px | 2.18 / 1.77 px | none |
| Close Approach `#80` (`X=-4000`, `Z=506`) | 502.0 | 5.14° | 589.2 × 29.4 | 14444.4 px² (1.567%) | 477.1 × 23.8 | 9471.9 px² (1.028%) | 400 / 400 | 0.56 / 0.46 px | 11.28 / 9.13 px | none |
| Adjacent `#80` (`X=-4200`, `Z=506`) | 303.4 | 8.53° | 1159.6 × 86.5 | 75634.3 px² (8.207%) | 939.0 × 70.0 | 49597.2 px² (5.382%) | 400 / 400 | 1.55 / 1.25 px | 27.86 / 22.56 px | none |

---

## 5. Clearances, `#51` Sightlines & Negative Controls

- **Zero geometry delta:** `0` added/modified vertices, `0` triangles, `0` seams, `0` side cladding changes, `0` collision changes, `0` lights.
- **Corridor clearances:** All `8/8` solid gaps (`#78–#81` to overwatch wall and adjacent ramp) remain exact **`200.000 cm`**.
- **`#51` sightlines:** All `4/4` standing eye lines at `Z = 506 cm` clear (vs `0/28` in `#51`); all `4/4` `74`-height peek sweeps (`Z = 461..534 cm`) are `74/74` clear; flag lines match baseline (`12/16` clear; the `4` `flag_to_side_door` lines were already obstructed at baseline).
- **Negative controls (all `4/4` discriminate):**
  - `NC1` (no assignment): `0/400` assigned samples and `0.0 px²` in View 21 and standing approach.
  - `NC2` (wrong tile & wrong site): non-bridge `FloorMetal` block `#0` (`on_bridge_cover=False`) rejected; wrong site `#79` in Canonical View 21 returns `0/400` visible samples.
  - `NC3` (occluder baffle): midpoint baffle drops View 21 `399 -> 0` and standing approach `400 -> 0`; `+5000 Y` shift restores exact `399` and `400`.
  - `NC4` (missing asset & route gates): default H places `225`, while missing `SM_H_FloorMetal`, pack walls+floors, `-SBNoCladding`, and `-SBQuaterniusClad` all place `0` H-kit `FloorMetal` instances.

---

## 6. Material / Instance Tradeoffs (Reported Separately)

| Implementation Option | Geometry Delta | Extra ISMC / Draw Calls / MIDs | Defect / Cost |
|---|---:|---:|---|
| **Option 1: In-place edit of `SM_H_FloorMetal`** | `0` verts / `0` tris | `0` ISMC / `0` draws / `0` MIDs | **Fatal:** `98.22%` global blast radius (`221/225` non-bridge instances); `0` UVs; `ApplyKitSurfaces` overwrites `M_HullDeck`/`M_HullFrame` |
| **Option 2: Split ISMC for `#78–#81` only** | `0` if 4-quad slot split only; `+tris` or UVs for motif | `+1` ISMC, est. `+1..+2` draw calls (unmeasured in UE), `0` MIDs | Requires new mesh/slot override + `ShieldbreakMapArt` predicate + Blue Yaw mirror + UV/texture authoring; **still collapses to `4–5 px` height at `2.15°` standing approach** |

---

## 7. Scope Limits & Non-Claims

- Offline concept and geometric feasibility evidence ONLY on clean local branch `visuals/helm-inlay` atop `c91559ef1c7d29367ad0064d3cd1bf9396abd9c8`.
- **No** runtime adoption, **no** C++/asset/material/mesh/pack edits, **no** Windows/Unreal/Blender/GPU execution, **no** FPS/draw-call benchmark claim, **no** visual acceptance claim, and **no** substitution for `c91559ef`'s original console check.
- Reproducible command log, raw outputs, and closed-log checksums are in [`commands.txt`](commands.txt), [`inlay_verification.log`](inlay_verification.log), [`manifest_51_check.log`](manifest_51_check.log), and [`SHA256SUMS`](SHA256SUMS).
