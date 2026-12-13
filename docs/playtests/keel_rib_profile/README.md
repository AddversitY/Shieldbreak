# Keel `TornRib` Suspect Plate Locator (`11_hero_breach` & `22_hero_ribs`)

**Role:** Offline map-art geometric inspection aid ONLY — **not** a new visual guide, **not** an acceptance test, **not** a runtime Unreal measurement, and **not** a bevel/asset experiment.

**Decision supported (`t_97bce31f` comment #256 / Lead `t_2d4eb221`):** Identify which exact `SM_SB_Kit_KeelShell_TornRib` suspect plate regions (audit v2 components `32..43` and witness face `1703`) existing `1280x720` Keel hero captures `11_hero_breach` and `22_hero_ribs` could geometrically resolve versus which are subpixel, absent/offscreen, or FOV/occlusion-uncertain, so QA can inspect the right crops on existing renders without altering active QA or inferring anything from occluded regions.

---

## 1. Executive Answer (Unoccluded Geometric Projection at `1280x720`)

1. **Absent bays vs. core-FOV (`78°..95°`) and wide-FOV (`106.26°` fallback) frustum exceptions (plates `32..43` vs. witness `1703`):**
   - **Absent across all tested FOVs (`78.0°..106.26°`, core and fallback):** `Bay0_W28` (`X = -2800`) and `Bay1_W13` (`X = -1300`) are **`behind_camera`** (`0/12` plates, `core_78_to_95_plates_union_bbox_px: null`, `full_78_to_106_plates_union_bbox_px: null`, `witness_1703_visible: false`) in both `11_hero_breach` and `22_hero_ribs`.
   - **`Bay2_C00` (`X = 0`) in `22_hero_ribs` (core `78.0°..95.0°` absent vs. `106.26°` `MaintainYFOV` fallback partial plates only):**
     - **Core FOV bracket (`78.0°..95.0°`, incl. nominal `90.0°`):** although the lower sheared rib tip enters the top edge at nominal `90°` (`[715.82, 0.0, 777.81, 135.68]`), **all 12 suspect plates (`32..43`) and witness `1703` are `offscreen` above `y = 0`** (`0/12`, `core_78_to_95_plates_union_bbox_px: null`, `witness_1703_visible: false`). Under the core `78°..95°` bracket, inspecting `Bay2_C00` in `22_hero_ribs` does **not** include components `32..43`.
     - **Wide-FOV fallback (`106.26°` `MaintainYFOV`):** partial plates `32..43` enter the top edge (`plates_status: in_frame_clipped`, `plates_bbox_px: [663.47, 0.0, 733.06, 63.23]`, `plates_size_px: [69.58, 63.23]`), while **witness `1703` remains `offscreen` (`witness_1703_visible: false`)** across all tested FOVs `78.0°..106.26°`. This is unoccluded frustum entry only — no inference of actual rendered visibility or occlusion on PNGs.
   - **Witness `1703` (`comp 32`, dorsal band 0) vs. plates `32..43` frustum presence by view:**
     - **`Bay2_C00`:** **`11_hero_breach` only** places witness `1703` inside the unoccluded frustum, and **only** under the `106.26°` `MaintainYFOV` fallback (`witness_1703_visible: true` at `106.26°`, `plates_bbox_px: [441.61, 0.0, 549.6, 275.51]`; `witness_1703_visible: false` across core `78.0°..95.0°`, even though `11/12` plates enter at nominal `90°`). In `22_hero_ribs`, `Bay2_C00` witness `1703` is `offscreen` (`false`) across all `78.0°..106.26°`.
     - **`Bay3_E13` and `Bay4_E28`:** both `11_hero_breach` and `22_hero_ribs` place all `12/12` plates and witness `1703` inside the unoccluded frustum (`in_frame_full`, `witness_1703_visible: true`) across all tested FOVs `78.0°..106.26°`, but witness `1703` is subpixel (`≤ 0.73 × 0.69 px`, pinched edge `≤ 4.49e-5 px` at nominal `90°`) and dorsal `+Y` occlusion is unmodeled.
2. **Macro plates (`32..43`) vs. affected faces (`144` `FLT_EPSILON` polys) vs. subpixel detail:**
   - **Best macro-plate view (Rank #1):** `11_hero_breach` `Bay2_C00` (`z = 6.6–7.8 m`). `11/12` plates enter frame (`[392.5, 0.0 .. 519.5, 247.4]`), with bands 1–3 (`comps 35..43`) spanning **`17.6–32.0 × 59.1–91.7 px`** per plate (clearly macro-resolvable if unoccluded). Band 0 is cut at `y = 0`: `comp 33` and **witness `1703` are offscreen** across core `HFOV ∈ [78°, 95°]` (`comp 32` is a `10.4 × 3.7 px` top sliver; `comp 34` is `5.7 × 0.6 px`); under the `106.26°` `MaintainYFOV` fallback only, `plates_bbox_px` shifts to `[441.61, 0.0, 549.6, 275.51]` and witness `1703` enters the unoccluded frustum (`witness_1703_visible: true`, occlusion unmodeled). Individual **8 corner-bevel quads/plate** are **borderline `1.96–2.73 px`** (median `2.08 px`); the **4 longitudinal bevel ribbons/plate** span up to `36.7 px` long but have true perpendicular thickness **`3.6e-4 .. 1.70e-3 px` (deeply subpixel)**.
   - **Mid-range unclipped views (Ranks #2–#3):** `Bay3_E13` has all `12/12` plates unclipped in both `11_hero_breach` (`z = 17.7–18.9 m`, `[307.0, 218.3 .. 365.7, 356.0]`, plates `6.9–12.5 × 23.8–34.7 px`) and `22_hero_ribs` (`z = 20.1–22.1 m`, `[536.1, 203.8 .. 581.5, 318.1]`, plates `5.4–8.6 × 20.6–32.4 px`). Macro plates are resolvable if unoccluded, **but every affected face is subpixel** (`corner_quad_max = 0.95 px` / `0.88 px`, bevel ribbon thickness `≤ 7.1e-4 px`, witness `1703` = `0.73 × 0.69 px` / `0.55 × 0.50 px`, pinched edge `4.5e-5 px` / `4.4e-5 px`).
   - **Far views (Ranks #4–#5):** `Bay4_E28` has all `12/12` plates unclipped in `11_hero_breach` (`z = 30.7–32.0 m`, plates `4.1–8.1 × 13.8–18.4 px`) and `22_hero_ribs` (`z = 33.8–35.9 m`, plates `3.2–6.8 × 12.8–18.0 px`); all affected faces are deeply subpixel (`corner_quad_max ≤ 0.56 px`, witness `1703 ≤ 0.42 px`).
3. **Uncertain without inspecting actual PNGs (occlusion & exact FOV):**
   - **Occlusion is NOT modeled here.** The 4 dorsal ridge plates (`32, 35, 38, 41`) sit on the far `+Y` side of each `TornRib` spine relative to the `Y = 2400/2500` cameras and may be self-occluded by the spine/collars, while `CatwalkTruss`, `TallColumns`, or ceiling bays can occlude any bay. Per `t_97bce31f` #256, any occluded plate or edge on the rendered PNG must be marked **`not visible / unresolved`** (never a clean bill).
   - **Camera FOV is assumed, not runtime-measured** (Section 2.3). QA should inspect the `78°..95°` FOV-envelope crop box whenever nominal `90°` framing appears shifted.

---

## 2. Provenance & Mathematical Derivations

### 2.1 Inputs & Frozen Baseline
- **Audit base vs. unchanged product baseline:**
  - **Audit base (`docs/playtests/keel_tangent_audit`):** `abaa470e517e0ae94e40e6789c88ed6098441d46` (`t_656ee8f8` / `t_38c9af52` audit v2). `docs/playtests/keel_tangent_audit` is **absent** at Keel product baseline `c91559ef1c7d29367ad0064d3cd1bf9396abd9c8` (`git ls-tree c91559ef1c7d29367ad0064d3cd1bf9396abd9c8 docs/playtests/keel_tangent_audit` returns empty); its git tree object is `f208a7bda2ae178abde92783a4f22cc0ea12a629` at both `abaa470e517e0ae94e40e6789c88ed6098441d46` and `1f8d91db73f690e4e985ce614de879c7523e5cec` (unchanged in this README-only follow-up).
  - **Unchanged product trees (`Art/`, `Source/`, `Tools/`):** identical to Keel product baseline `c91559ef1c7d29367ad0064d3cd1bf9396abd9c8` (`git diff --exit-code c91559ef1c7d29367ad0064d3cd1bf9396abd9c8 HEAD -- Art Source Tools` exits `0`).
- **Inspected FBX:** `Art/Export/MapKit/SM_SB_Kit_KeelShell_TornRib.fbx` (`206,620` bytes, binary FBX `7400`, SHA-256 `acb33e561c73ec9a609307ece6613b89f0da08cb0f98bce41d31eba98f8615ea`, `3,336` vertices, `3,302` polygons, `78` topological components).
- **Suspect geometry scope (recomputed directly from FBX, cross-checked against `docs/playtests/keel_tangent_audit/keel_tangent_audit_report.json`):**
  - Components `32..43` (all `M_ShellPlate`, `12` plates × `66` polys = `792` polys):
    - `4` dorsal ridge plates (`+Y` spine face): `32, 35, 38, 41` (bands `0..3`, top-to-bottom).
    - `4` west belly cheek plates (`-Y` spine face): `33, 36, 39, 42` (bands `0..3`).
    - `4` east belly cheek plates (`-Y` spine face): `34, 37, 40, 43` (bands `0..3`).
  - `144` `FLT_EPSILON` affected polygons (`12` per plate), decomposing into TWO geometrically distinct families:
    1. **`96` corner-bevel quads (`8` per plate, incl. witness `1703` in `comp 32`):** compact ~`1.6–1.8 cm` local quads (`~0.87–1.20 cm²`); witness `1703` corners `(6572..6575)`, verts `(1645, 1643, 1646, 1647)`, pinched edge `(1645, 1647) = 1.0695e-4 cm` local (`1.7112e-4 cm` world at `1.6x`).
    2. **`48` longitudinal bevel ribbons (`4` per plate):** ~`24 cm` long locally, **but `~0.004–0.023 cm²` area (`~1.6–9.5 µm` wide)** — they project as long lines (`up to 36.7 px`) whose screen thickness (`area_px2 / max_edge_px`) is `~10⁻⁴..10⁻³ px`.
  - Also matches audit v2 counts: `63` splitA `1e-8` polys, `32` UV-bowties, `32` both-split 3D folds.
- **Five `TornRib` world transforms:** `Source/Shieldbreak/Game/ShieldbreakArena.cpp:2581-2591`, with `CeilingZ = Layout.FloorZ + 1500.0` (`:2464`), `L.FloorZ = 0.0f` (`Source/Shieldbreak/Game/ShieldbreakMapsData.cpp:15`), `AShieldbreakArena` spawned at `FTransform::Identity` (`ShieldbreakArena.cpp:195`), uniform scale `1.6`, `Pitch = Roll = 0`:
  - `Bay0_W28`: `(-2800, 2600, 1500)`, `Yaw = +8°`
  - `Bay1_W13`: `(-1300, 2600, 1500)`, `Yaw = -14°`
  - `Bay2_C00`: `(0, 2600, 1500)`, `Yaw = +4°`
  - `Bay3_E13`: `(+1300, 2600, 1500)`, `Yaw = +14°`
  - `Bay4_E28`: `(+2800, 2600, 1500)`, `Yaw = -8°`

### 2.2 FBX → Unreal Axis, Unit, and Chirality Derivation
From binary FBX `GlobalSettings` and `Model` nodes plus `Art/blender/sb_kit.py:228-252` and `Tools/import_map_art.py:124-145`:
1. **Export (`sb_kit.py:228-252`):** Blender sets `obj.scale.y = -1` and `obj.data.flip_normals()` before `bpy.ops.export_scene.fbx(axis_forward="-Y", axis_up="Z", apply_unit_scale=True, apply_scale_options="FBX_SCALE_UNITS")`.
2. **Stored FBX metadata:** `UpAxis = +Z (2, +1)`, `FrontAxis = +Y (1, +1)`, `CoordAxis = -X (0, -1)`, `UnitScaleFactor = 0.9999999776482582` (`1.0 cm/unit`). Model TRS: `Lcl Rotation = (180.000005°, 0, 0)`, `Lcl Scaling = (-1, -1, -1)` → `M_model = R_x(180°) · S(-1,-1,-1) = diag(-1, +1, +1)` (`det = -1`). Raw `Geometry.Vertices` are in authored cm (`Art/blender/build_keel_depth.py`) with negative signed volume `-2.9471 m³` due to `flip_normals()`.
3. **Import (`Tools/import_map_art.py:145`):** Legacy UE FBX importer (`Interchange.FeatureFlags.Import.FBX 0`, `import_uniform_scale = 1.0`, stock `bConvertScene = true`, `bForceFrontXAxis = false`):
   - Scene axis conversion from FBX `(-X, +Y, +Z)` RH to UE intermediate `(+X, -Y, +Z)` RH: `M_axis_convert = R_z(180°) = diag(-1, -1, +1)` (`det = +1`).
   - UE `FFbxDataConverter::ConvertPos` RH→LH Y-negation: `M_rh_to_lh = diag(+1, -1, +1)` (`det = -1`).
   - Net linear map `M_fbx_to_ue = M_rh_to_lh · M_axis_convert · M_model = diag(+1, +1, +1) = I` (max entry diff `8.74e-8`, `det = +1`), and UE's RH→LH triangle winding reversal restores outward positive volume **`+2.9471 m³`**.
   - **Assumption note:** Assumes stock UE legacy FBX importer defaults (`bConvertScene = true`, `bForceFrontXAxis = false`). Sensitivity to an uncancelled mirror is explicitly bounded by `control_wrong_mirror_y_and_x` (Section 5).

### 2.3 Camera Basis & FOV Derivation + Sensitivity Bounds
- **Exact camera coordinates** (`Source/Shieldbreak/Test/ShieldbreakSelfTest.cpp:4130, 4148`, `Tools/KeelShellShots.bat` `-ResX=1280 -ResY=720`):
  - `11_hero_breach` (`:4130`): `From = (-700, 2500, 820)`, `LookAt = (1200, 3600, 1050)` → `Yaw = +30.0686°`, `Pitch = +5.9806°`.
  - `22_hero_ribs` (`:4148`): `From = (-580, 2400, 180)`, `LookAt = (1250, 2920, 880)` → `Yaw = +15.8627°`, `Pitch = +20.2010°`.
- **UE left-handed Z-up camera basis** (`Roll = 0`, `FRotationMatrix(LookAtRot)`):
  - `Forward = normalize(LookAt - Eye)`
  - `Right_LH = normalize(WorldUp ×_alg Forward) = (-sin(Yaw), cos(Yaw), 0)` (cross-checked against recorded live View 28 Starlight mirror in `docs/COORDINATION.md` line 3: `37.67%, 49.86%` vs live `37.2%, 50.0%`; wrong RH flips X to `62.33%`).
  - `Up = Forward ×_alg Right_LH`
  - Homogeneous 4D Sutherland–Hodgman clipping against near plane (`z_c ≥ 10 cm`, stock `GNearClippingPlane`) and all 4 frustum planes (`-w ≤ x_c ≤ w`, `-w ≤ y_c ≤ w`) before perspective divide into `1280×720` pixels (`x = 0` left, `y = 0` top).
- **FOV assumption (NOT runtime-verified):** `ChaseCamera` is spawned as bare `ACameraActor::StaticClass()` (`ShieldbreakSelfTest.cpp:4191-4200`) with no `SetFieldOfView` or `bConstrainAspectRatio` override in repo C++. Nominal projection assumes stock UE `UCameraComponent::FieldOfView = 90.0°` with `AspectRatio_MaintainXFOV` at `1280×720` (`VFOV = 58.7155°`), consistent with `Art/blender/build_keel_breach_rib_bay.py:764` (`18 mm / 36 mm = 90° HFOV`).
- **FOV sensitivity sweep:** Every bay is swept across **`HFOV ∈ {78.0°, 85.0°, 90.0°, 95.0°, 106.26°}`**, covering:
  - `78.0°`: `ShieldbreakSettings::DefaultFieldOfView` (if player FOV were ever inherited).
  - `85.0° / 95.0°`: `±5°` bracket around `90.0°`.
  - `106.26°`: exact HFOV equivalent if `AspectRatio_MaintainYFOV` at `90°` on `4:3 → 16:9` were active.

---

## 3. Compact Per-Bay Clipped Screen Bounds (`1280x720`, Nominal `HFOV = 90°`)

All bounding boxes are `[x0, y0, x1, y1]` in pixels (`0..1280`, `0..720`), **unoccluded geometric projections**.

### 3.1 `11_hero_breach` (`(-700, 2500, 820) → (1200, 3600, 1050)`)

| Bay | Whole Rib BBox | Plates `32..43` Union (`vis`) | Depth `z` | Indiv. Plate `W × H` (px) | Corner Quads (`96`) Max (px) | Ribbon Thick (`48`) Max (px) | Witness `1703` (`comp 32`) | FOV `78°..95°` Union BBox |
|---|---|---|---|---|---|---|---|---|
| `Bay0_W28` | `behind_camera` | **ABSENT** (`0/12`) | — | — | — | — | `behind_camera` | `None` |
| `Bay1_W13` | `behind_camera` | **ABSENT** (`0/12`) | — | — | — | — | `behind_camera` | `None` |
| `Bay2_C00` | `[387.0, 0.0, 527.8, 524.8]` (clipped) | **`[392.5, 0.0, 519.5, 247.4]`** (`11/12`, clipped) | `6.6–7.8 m` | `5.7–32.0 × 0.6–91.7` (`35..43`: `17.6–32.0 × 59.1–91.7`) | **`2.73`** (med `2.08`, borderline) | `1.70e-3` (subpixel; len `36.7`) | **OFFSCREEN** (core `78°..95°`; `106.26°` fallback: frustum-in, occlusion unmodeled) | `[349.4, 0.0, 529.6, 256.8]` (full `78°..106.26°`: `[349.4, 0.0, 549.6, 275.5]`) |
| `Bay3_E13` | `[257.7, 171.0, 378.5, 464.8]` (full) | **`[307.0, 218.3, 365.7, 356.0]`** (`12/12`, full) | `17.7–18.9 m` | `6.9–12.5 × 23.8–34.7` | **`0.95`** (med `0.78`, subpixel) | `7.10e-4` (subpixel; len `13.8`) | `[342.7, 218.5, 343.4, 219.2]` (`0.73×0.69 px`, pinch `4.49e-5 px`) | `[228.8, 185.0, 388.6, 356.3]` |
| `Bay4_E28` | `[263.1, 280.3, 334.8, 448.8]` (full) | **`[290.8, 306.2, 325.3, 385.5]`** (`12/12`, full) | `30.7–32.0 m` | `4.1–8.1 × 13.8–18.4` | **`0.56`** (med `0.45`, subpixel) | `4.24e-4` (subpixel; len `8.1`) | `[314.6, 306.3, 315.0, 306.7]` (`0.42×0.42 px`, pinch `3.36e-5 px`) | `[208.8, 293.5, 351.7, 391.4]` |

**`Bay2_C00` per-plate split in `11_hero_breach` (nominal `90°`):**
- **Camera-facing `-Y` belly cheeks (`36, 37, 39, 40, 42, 43`):** `x ∈ [394.7, 450.8]`, `y ∈ [0.0, 247.1]`, each **`17.6–23.8 × 59.1–80.9 px`** (`33` offscreen; `34` `0.6 px` top sliver).
- **Far-side `+Y` dorsal ridge (`35, 38, 41`):** `x ∈ [470.6, 519.5]`, `y ∈ [0.0, 247.4]`, each **`26.0–32.0 × 74.8–91.7 px`** (`32` clipped `10.4 × 3.7 px` top sliver; check PNG for spine self-occlusion).

### 3.2 `22_hero_ribs` (`(-580, 2400, 180) → (1250, 2920, 880)`)

| Bay | Whole Rib BBox | Plates `32..43` Union (`vis`) | Depth `z` | Indiv. Plate `W × H` (px) | Corner Quads (`96`) Max (px) | Ribbon Thick (`48`) Max (px) | Witness `1703` (`comp 32`) | FOV `78°..95°` Union BBox |
|---|---|---|---|---|---|---|---|---|
| `Bay0_W28` | `behind_camera` | **ABSENT** (`0/12`) | — | — | — | — | `behind_camera` | `None` |
| `Bay1_W13` | `behind_camera` | **ABSENT** (`0/12`) | — | — | — | — | `behind_camera` | `None` |
| `Bay2_C00` | `[715.8, 0.0, 777.8, 135.7]` (clipped) | **OFFSCREEN** (`0/12` core `78°..95°`; `106.26°` fallback: partial `in_frame_clipped`) | — | — | — | — | **OFFSCREEN** (all FOVs `78.0°..106.26°`) | `None` (core `78°..95°`; `106.26°` fallback: `[663.47, 0.0, 733.06, 63.23]`, `69.58×63.23 px`, frustum-only) |
| `Bay3_E13` | `[500.5, 166.7, 589.4, 408.3]` (full) | **`[536.1, 203.8, 581.5, 318.1]`** (`12/12`, full) | `20.1–22.1 m` | `5.4–8.6 × 20.6–32.4` | **`0.88`** (med `0.69`, subpixel) | `5.18e-4` (subpixel; len `10.9`) | `[563.5, 204.1, 564.1, 204.6]` (`0.55×0.50 px`, pinch `4.36e-5 px`) | `[511.7, 167.1, 586.3, 321.6]` |
| `Bay4_E28` | `[479.5, 332.6, 537.2, 486.4]` (full) | **`[500.8, 357.5, 528.0, 428.5]`** (`12/12`, full) | `33.8–35.9 m` | `3.2–6.8 × 12.8–18.0` | **`0.46`** (med `0.39`, subpixel) | `3.62e-4` (subpixel; len `7.0`) | `[520.4, 357.5, 520.8, 357.9]` (`0.35×0.33 px`, pinch `2.88e-5 px`) | `[468.1, 356.9, 537.3, 444.5]` |

---

## 4. Ranked Short Crop List for QA (`1280x720`)

Ranked by best individual-plate resolving power (largest minor-axis plate extent, then closest depth). Use **`Nominal 90° Crop (pad 16)`** first, or **`FOV 78°–95° Envelope (pad 12)`** if live camera FOV differs.

| Rank | View | Bay | Depth | Nominal `90°` Crop (`[x0,y0,x1,y1]`) | FOV `78°–95°` Envelope (`[x0,y0,x1,y1]`) | Geometric Resolution Verdict (if unoccluded) |
|---:|---|---|---:|---|---|---|
| **#1** | `11_hero_breach` | `Bay2_C00` | `6.6 m` | **`[376, 0, 536, 264]`** | `[337, 0, 542, 269]` | **Best macro-plate crop** (`11/12` plates; bands 1–3 `18–32 × 59–92 px`). Corner quads borderline (`2.0–2.7 px`); ribbon thickness (`≤0.0017 px`) subpixel; **witness `1703` offscreen in core `78°..95°`** (frustum-in only under `106.26°` fallback, occlusion unmodeled). Prioritize `-Y` belly cheeks (`x ≈ 395..451`) if spine occludes dorsal (`x ≈ 471..519`). |
| **#2** | `11_hero_breach` | `Bay3_E13` | `17.7 m` | **`[291, 202, 382, 372]`** | `[216, 173, 401, 369]` | **Full `12/12` macro plates** (`7–13 × 24–35 px`); all affected faces & witness `1703` (`0.73×0.69 px`) **subpixel**. |
| **#3** | `22_hero_ribs` | `Bay3_E13` | `20.1 m` | **`[520, 187, 598, 335]`** | `[499, 155, 599, 334]` | **Best View 22 crop** (`12/12` macro plates `5–9 × 21–32 px`; `Bay2_C00` plates are offscreen in View 22 across core `78°..95°`, with partial clipped frustum entry `[663.47, 0.0, 733.06, 63.23]` only at `106.26°` fallback and witness `1703` offscreen across all tested FOVs). All affected faces & witness `1703` (`0.55×0.50 px`) **subpixel**. |
| **#4** | `11_hero_breach` | `Bay4_E28` | `30.7 m` | `[274, 290, 342, 402]` | `[196, 281, 364, 404]` | Far/small macro plates (`4–8 × 14–18 px`); all affected faces **subpixel** (`≤0.56 px`). |
| **#5** | `22_hero_ribs` | `Bay4_E28` | `33.8 m` | `[484, 341, 544, 445]` | `[456, 344, 550, 457]` | Farthest/narrowest plates (`3–7 × 13–18 px`); all affected faces **subpixel** (`≤0.46 px`). |

---

## 5. Verification & Negative Controls (12/12 Passed)

All 12 built-in checks in `locate_tornrib_plates.py` run automatically on every full run (and the 6 standalone synthetic/chirality/clipping checks run under `--self-test-only`):
1. **Known-point center & LookAt checks:** Synthetic center (`error = 0.0 px`), `22_hero_ribs` LookAt (`error = 0.0 px`), `11_hero_breach` LookAt (`error = 1.14e-13 px`).
2. **Chirality check (synthetic + repo live known point):**
   - Synthetic UE LH `(x=+0.5, y=+0.5, z=1.0)` → `(960.0, 180.0)` vs wrong RH `(320.0, 180.0)`.
   - Repo View 28 (`ShieldbreakSelfTest.cpp:4161`) Breach Starlight mirror point `(0, 3834, 1050)` projects to **`X = 37.67%, Y = 49.86%`** at `90°` HFOV, matching recorded live Unreal `X = 37.2%, Y = 50.0%` (`docs/COORDINATION.md` line 3), while wrong RH flips to `62.33%`.
3. **Offscreen, behind-camera, near-plane, and viewport-edge clipping:**
   - Behind-camera quad → `behind_camera` (0 visible polys).
   - Offscreen front quad → `offscreen` (0 visible polys).
   - Near-plane straddling quad (`z ∈ [-100, +100] cm`) → clipped cleanly at `z = 10 cm` to finite `[320.0, 232.0, 960.0, 488.0]`.
   - Viewport-edge straddling quad → clipped to `[960.0, 0.0, 1280.0, 360.0]`, exact clipped area `115,200.0 px²`.
4. **FBX chirality & winding check:** Raw FBX signed volume `-2.9471 m³` → UE outward `+2.9471 m³`, `det(M_fbx_to_ue) = +1.0`.
5. **Wrong-mirror negative control (`control_wrong_mirror_y_and_x`):**
   - Applying an uncancelled `Y`-mirror shifts `Bay2_C00` `comp 38` in `11_hero_breach` by **`224.8 px`** horizontally (`[483.6..513.3] → [256.5..290.8]`) and shifts `Bay3_E13` witness `1703` in `22_hero_ribs` by **`39.19 px`** (`[563.7, 204.4] → [524.5, 203.7]`).
   - Applying an uncancelled `X`-mirror shifts `Bay3_E13` witness `1703` in `22_hero_ribs` by **`12.30 px`**.
6. **Stale-camera negative control (`control_stale_cameras_22`):**
   - Both legacy `22_hero_ribs` cameras — `c6e0009` (`(-2000, 2300, 250) → (0, 2700, 1250)`, `ShieldbreakSelfTest.cpp:4147`) and `81f21a2` (`(-550, 2200, 170) → (0, 2600, 1150)`, `docs/COORDINATION.md` line 4) — falsely place `Bay2_C00` plates right in the middle of the frame (`[605.1, 314.4 .. 651.0, 422.1]` and `[620.0, 277.1 .. 712.1, 440.1]`), whereas current `22_hero_ribs` (`:4148`) has `Bay2_C00` plates **offscreen** at nominal `90°` and across core `78°..95°` (only partial clipped top-edge frustum entry `[663.47, 0.0, 733.06, 63.23]` at the `106.26°` fallback, with witness `1703` still offscreen). Both legacy cameras are explicitly rejected as stale.

---

## 6. Reproducible Offline Commands

Zero external dependencies (Python 3 stdlib only, bounded serial `nice -n 19`, ~0.5 s runtime):

```bash
# 1. Synthetic clipping, chirality, and known-point self-tests only
timeout 20s nice -n 19 python3 -B docs/playtests/keel_rib_profile/locate_tornrib_plates.py --self-test-only

# 2. Full deterministic analysis + JSON report
timeout 30s nice -n 19 python3 -B docs/playtests/keel_rib_profile/locate_tornrib_plates.py \
  --repo-root . \
  --json-out docs/playtests/keel_rib_profile/keel_rib_profile_report.json
```

---

## 7. Explicit Non-Claims & Scope Limits

- **No occlusion claim:** Geometric frustum presence does not mean pixels are unoccluded in Unreal; any plate/edge blocked by the rib spine, collars, `CatwalkTruss`, columns, or ceiling in actual PNGs must be reported `not visible / unresolved`.
- **No shading, tangent, or UE cause claim:** This aid locates geometry only; it makes no claim about UE 5.8 MikkTSpace behavior, shading artifacts, visual quality, or whether any bevel change is warranted.
- **No FPS or performance claim:** Purely offline static geometry projection; no Unreal, Windows, Blender, or GPU execution was performed.
- **No exact live-pixel guarantee:** Nominal `90°` HFOV (`MaintainXFOV`) is derived from stock UE camera defaults and `build_keel_breach_rib_bay.py:764`, not runtime-measured; use the reported `78°..95°` sensitivity bounds when aligning to rendered PNGs.
