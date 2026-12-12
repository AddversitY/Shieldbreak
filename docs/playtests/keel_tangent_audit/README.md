# Keel FBX Near-Zero Tangent & Bi-Normal Source Audit (`c91559e`)

- **Task:** `t_716f006f` (referencing `t_97bce31f` #63 import and #91 `QA-HANDOFF`; downstream QA handoff `t_8213b9bb`)
- **Target commit:** `c91559ef1c7d29367ad0064d3cd1bf9396abd9c8` (branch `visuals/keel-tangents`, offline WSL worktree only)
- **Execution scope:** Offline Python 3 stdlib binary FBX 7400 audit on a single CPU. **No Unreal Engine, Blender, GPU, Windows execution, asset rewrites, or warning suppression.**
- **Deliverables in this folder:**
  - `audit_keel_tangents.py` — repeatable, zero-dependency offline FBX 7400 parser, warning-log deduplicator, geometry/UV0/tangent auditor, and synthetic broken/sound UV control suite.
  - `keel_tangent_audit_report.json` — machine-readable output generated directly by `audit_keel_tangents.py`.
  - `README.md` — this audit report.

---

## 1. Exact Inputs & SHA-256 Manifest

| Input | Role | Size (bytes) | SHA-256 |
|---|---|---:|---|
| `/mnt/c/Users/addve/Documents/ChatGPT/Shieldbreak-qa-c91559e/Saved/QA/c91559ef1c7d29367ad0064d3cd1bf9396abd9c8/20261212-054414-500827/import-warnings.txt` | Read-only UE 5.8 import warning excerpt | 3,280 | `4d9c26f9471c021393b62bcc13c211b39909819b04c2b68e625474dd3589f29d` |
| `Art/Export/MapKit/SM_SB_Kit_KeelShell_TornRib.fbx` | Warned target mesh | 206,620 | `acb33e561c73ec9a609307ece6613b89f0da08cb0f98bce41d31eba98f8615ea` |
| `Art/Export/MapKit/SM_SB_Kit_KeelShell_WallBayVent.fbx` | Warned target mesh | 1,054,540 | `da427ee74014660e4c0a04c19b329a4c3f22baed7bea7659f928fa494410d171` |
| `Art/Export/MapKit/SM_SB_Kit_KeelShell_WallBayWindow.fbx` | Warned target mesh | 863,388 | `49da4907cd0c35ec04afdd88d1577c30a42a497c0290d9f9a2420cc4446528fe` |
| `Art/Export/MapKit/SM_SB_Kit_KeelShell_CatwalkTruss.fbx` | Unwarned control mesh | 62,940 | `14de8d22c57b61aaae73c23b36cd93c0b67e5c988a85c7dd1af4d2e9cc3b1a53` |
| `Art/blender/sb_kit.py` | FBX export helper (`export_fbx`) | 12,473 | `d7870f6043930279d9e004dd05fa03eda8760647a36a26cb4ed9878808be563e` |
| `Art/blender/build_keel_shell_kit.py` | `WallBayVent`, `WallBayWindow`, `soft`, `box_uvs` | 36,061 | `348586f2b068d96c6713ef2b97da517e3a3b97024093c8e64e98e17cf1ad8673` |
| `Art/blender/build_keel_depth.py` | `TornRib`, `CatwalkTruss`, `bevel_hard`, `chamfer_box_section` | 54,707 | `18b63b2f367a9de02cc62f88f3c6332848665a7151e90f9a15a73cf34bdf557b` |
| `Tools/import_map_art.py` | Headless UE FBX importer | 9,443 | `bc4bee3d672fdf659c84b892dd9d6e98cb509b94ed2e6eeb5c596c9f4bcba4e2` |
| `Tools/ImportKeelShell.bat` (via `git show HEAD:`) | Keel shell batch driver | 902 | `d982a3ddf723b9657799e4ccaa758b207c0f869d8abdf87240dfb776d3ef8284` |
| `Tools/enable_keel_shell_nanite.py` (via `git show HEAD:`) | Post-import Nanite toggle | 1,283 | `263b5c7a5b5efe2383de3a2a671403d3b7e4aa1cf0e59d5094a96e0f329988cd` |

---

## 2. Deduplicated Warning Log Accounting

`import-warnings.txt` contains **12 non-empty lines** from `KeelShellImport.stdout.log`:
- **6 unique primary `FBXImport: Warning:` lines** across 3 meshes (`Tolerance of 1E-4`), affecting **both** `tangents` and `bi-normals` on each warned mesh.
- **6 `LogInit: Display: FBXImport: Warning:` lines** at `10.48.04:494`, which are exact end-of-run summary echoes (`repeats_match_primary_exactly = true`) and **not** additional failures.
- **0 `nearly zero normals` warnings** on any mesh.
- **`SM_SB_Kit_KeelShell_CatwalkTruss`** (and all other 21 `SM_SB_Kit_KeelShell_*` meshes in the 25-mesh import) emitted **0** warnings.

| Asset | Warning Kinds (`Tolerance of 1E-4`) | Primary Lines | `LogInit: Display:` Echoes | Normal Warnings |
|---|---|---:|---:|---:|
| `SM_SB_Kit_KeelShell_TornRib` | `tangents`, `bi-normals` | 2 | 2 | 0 |
| `SM_SB_Kit_KeelShell_WallBayVent` | `tangents`, `bi-normals` | 2 | 2 | 0 |
| `SM_SB_Kit_KeelShell_WallBayWindow` | `tangents`, `bi-normals` | 2 | 2 | 0 |
| `SM_SB_Kit_KeelShell_CatwalkTruss` (control) | *(none)* | 0 | 0 | 0 |

---

## 3. Author UV0, Normal/Export & UE Importer Pipeline Trace

1. **UV0 authoring (`Art/blender/build_keel_shell_kit.py` L640–653, called by `Art/blender/build_keel_depth.py` L900):**
   - `box_uvs(obj, scale=1.0 / 400.0)` creates a single UV channel (`UVMap`, 1 UV unit = 4 m) via world-axis planar projection per polygon (`XY`, `YZ`, or `XZ`), chosen solely by `max(abs(poly.normal.x), abs(poly.normal.y), abs(poly.normal.z))`.
   - It performs no UV unwrap, no seam relaxation, and no check for non-planar/folded quads or grazing triangle projections onto the selected axis plane.
2. **Mesh export (`Art/blender/sb_kit.py` L228–251):**
   - `export_fbx()` negates `obj.scale.y`, calls `obj.data.flip_normals()` to counteract Unreal's right-to-left-handed Y mirror, and exports binary FBX 7400 with:
     - `use_tspace=False` (**no tangent or binormal channels written to FBX**),
     - `mesh_smooth_type="FACE"`, `use_mesh_modifiers=True`, `axis_forward="-Y"`, `axis_up="Z"`, `apply_scale_options="FBX_SCALE_UNITS"`.
   - Binary inspection confirms all 4 FBX files contain:
     - `fbx_version = 7400`; `Model` transform `Lcl Rotation = (180, 0, 0)`, `Lcl Scaling = (-1, -1, -1)`.
     - `LayerElementUV` (`UVMap`, `ByPolygonVertex`, `IndexToDirect`), `LayerElementNormal` (`ByPolygonVertex`, `IndexToDirect`), `LayerElementSmoothing` (`ByPolygon`, `Direct`, values `0`/`1`), `LayerElementMaterial`.
     - **`LayerElementTangent = 0` and `LayerElementBinormal = 0`** on all 4 files (UE must always generate tangents/bi-normals at import time).
     - Creator strings: `Blender (stable FBX IO) - 5.3.0 - 5.15.0` on `TornRib` & `CatwalkTruss`; `Blender (stable FBX IO) - 4.5.15 LTS - 5.13.1` on `WallBayVent` & `WallBayWindow`.
3. **UE 5.8 headless import (`Tools/ImportKeelShell.bat` L9–11 & `Tools/import_map_art.py` L115–145):**
   - `Tools/ImportKeelShell.bat` runs `import_map_art.py` with `-SBMapArtPrefix=SM_SB_Kit_KeelShell`, then enables Nanite via `Tools/enable_keel_shell_nanite.py`.
   - `import_map_art.py` disables Interchange FBX (`Interchange.FeatureFlags.Import.FBX 0`, L145), routing imports through Unreal's legacy `FbxStaticMeshImport` path.
   - `_import_fbx()` sets `data.normal_import_method = unreal.FBXNormalImportMethod.FBXNIM_COMPUTE_NORMALS` (L137), `combine_meshes = True`, `generate_lightmap_u_vs = False`, `import_uniform_scale = 1.0`, and does **not** override `normal_generation_method` (leaving UE's default MikkTSpace + legacy `FBXImport` `1E-4` near-zero tangent/bi-normal validation).

---

## 4. Per-Asset FBX Geometry, UV0 & Offline Tangent Audit

All 4 FBX meshes pass basic binary/numerical integrity checks: **`0` non-finite vertices, `0` non-finite UV0s, `0` non-finite normals, `0` out-of-bounds vertex/UV/normal indices, `0` duplicate-vertex polygons, `0` non-manifold edges, and `0` near-zero stored normals** (`|n|` in `[0.9999998, 1.0000002]` on every asset).

| Metric | `TornRib` (Warned) | `WallBayVent` (Warned) | `WallBayWindow` (Warned) | `CatwalkTruss` (Control) |
|---|---:|---:|---:|---:|
| Vertices / Polygons / Corners | 3,336 / 3,302 / 12,964 | 22,014 / 21,828 / 87,352 | 18,038 / 17,878 / 71,524 | 1,268 / 1,220 / 4,652 |
| Triangles / Components / Boundary Edges | 6,360 / 78 / 0 | 43,696 / 36 / 192 | 35,768 / 30 / 192 | 2,212 / 81 / 0 |
| Tangent / Binormal Channels in FBX | `0 / 0` | `0 / 0` | `0 / 0` | `0 / 0` |
| Min 3D Edge (cm) / Edges `< 1e-3 cm` | **`1.069e-4` / `104`** | `0.1422` / `0` | `0.1008` / `0` | `0.5667` / `0` |
| Min UV0 Edge / UV0 Edges `< 1e-6` | **`1.843e-7` / `71`** | `2.535e-4` / `0` | `4.422e-5` / `0` | `1.388e-3` / `0` |
| Min Tri 3D Area splitA/B (cm²) / `< 1e-4` | **`9.006e-5` / `8.858e-5` (`2`)** | `0.0246` / `0.0158` (`0`) | `0.0246` / `0.0158` (`0`) | `0.8660` / `0.8660` (`0`) |
| Min `\|uv_det\|` splitA / splitB | **`7.037e-10` / `6.913e-10`** | `2.146e-7` / `1.435e-7` | `1.557e-7` / `1.435e-7` | `6.250e-6` / `6.250e-6` |
| Tris `\|uv_det\| <= 1e-8` (UE `SMALL_NUMBER`) (A/B/short) | **`63 / 62 / 62`** | `0 / 0 / 0` | `0 / 0 / 0` | `0 / 0 / 0` |
| Tris `\|f32(uv_det)\| <= FLT_EPSILON` (MikkT) (A/B/short) | **`182 / 182 / 182`** | `0 / 0 / 0` | `0 / 0 / 0` | `0 / 0 / 0` |
| Offline UE-Formula Near-Zero T & B Corners (`< 1e-4`, A/B/short) | **`189 / 186 / 186`** (`63/62` polys) | **`0 / 0 / 0`** *(no offline 1e-4 repro)* | **`0 / 0 / 0`** *(no offline 1e-4 repro)* | `0 / 0 / 0` |
| Offline MikkT-Cutoff Near-Zero T & B Corners (`< 1e-4`, A/B/short) | **`546 / 546 / 546`** (`144` polys) | `0 / 0 / 0` | `0 / 0 / 0` | `0 / 0 / 0` |
| 3D-Folded Quads (`cos(n1,n2) < 0`, splitA / **both splits**) | **`32 / 32`** (min `-1.0000`) | **`18 / 12`** (min `-0.9163`) | **`28 / 24`** (min `-0.9772`) | `0 / 0` (min `+1.0000`) |
| UV0-Bowtie Quads (`det1*det2 <= 0` in **both splits**) | **`32`** | **`10`** (+20 concave) | **`16`** (+20 concave) | `0` |
| Min `sin(angle(T, B))` (grazing UV collapse, splitA) | `0.8518` | **`0.0360`** (`poly=16663`) | **`0.0348`** (`poly=14623`) | `0.8660` |
| Collinear N-gons (naive-fan zero-area / zero-det tris) | `0` (`0 / 0`) | `4` (`1 / 12`) | `2` (`1 / 4`) | `0` (`0 / 0`) |
| **Offline Audit Classification** | **`direct_offline_repro`** | **`no_offline_1e4_repro_structural_uv_risk`** | **`no_offline_1e4_repro_structural_uv_risk`** | **`clean_control`** |

---

## 5. Per-Asset Diagnosis & One Traceable Face

### 5.1 `SM_SB_Kit_KeelShell_TornRib.fbx` — **Direct Offline Repro**

- **Root cause (`Art/blender/build_keel_depth.py` L205–213, L595–614):** All 12 `M_ShellPlate` armour plates (`4` `dorsal_plate` + `8` `belly_cheek`, connected components `#32..#43`, 66 polys each) loft thin `chamfer_box_section(..., 7.5, 2.5)` / `(..., 6.5, 1.8)` cross-sections and apply `bevel_hard(..., width=1.4 / 1.2, segments=1)`.
  - On `dorsal_plate`, `ch = min(2.5, 3.75 * 0.45) = 1.6875 cm`, giving a diagonal chamfer face width of `1.6875 * sqrt(2) = 2.386 cm`, while `2 * bevel_width = 2.8 cm > 2.386 cm`.
  - On `belly_cheek`, `ch = min(1.8, 3.25 * 0.45) = 1.4625 cm`, giving a diagonal chamfer face width of `2.068 cm`, while `2 * bevel_width = 2.4 cm > 2.068 cm`.
  - Blender's bevel clamp collides across the chamfer midpoint, pinching edges down to **`1.069e-4 cm` (1.07 µm)** and folding 32 corner quads into self-intersecting 3D/UV bowties. This creates `63`/`62` triangles with `|uv_det| <= 1e-8` and `182` triangles with `|f32(uv_det)| <= FLT_EPSILON`, directly zeroing tangents and bi-normals (`< 1e-4`) across **every** quad triangulation (`splitA`, `splitB`, `shortest_diag`) while leaving normals unit-length.
- **Traceable face (`TornRib`):**
  - **`poly_index = 1703`** (quad, `smoothing = 1`, material `M_ShellPlate`, component `#32`, 66 polys)
  - Mesh corners `6572..6575`:
    - `c0`: `v=1645`, `uv_idx=2352`, `P=(-23.323622, 40.446644, -58.721855)`, `UV=(-0.05830906, -0.14680463)`
    - `c1`: `v=1643`, `uv_idx=2286`, `P=(-23.003084, 41.515007, -57.255497)`, `UV=(-0.05750771, -0.14313874)`
    - `c2`: `v=1646`, `uv_idx=2306`, `P=(-22.014143, 40.550755, -57.475098)`, `UV=(-0.05503536, -0.14368774)`
    - `c3`: `v=1647`, `uv_idx=2348`, `P=(-23.323694, 40.446720, -58.721836)`, `UV=(-0.05830923, -0.14680459)`
  - Pinched edge `v1647–v1645 = 1.069e-4 cm`; `splitA` tri `(0,2,3)` has `area = 9.155e-5 cm²`, `uv_det = +7.037e-10` (vs tri `(0,1,2)` `uv_det = -9.503e-6`, `cos(n1,n2) = -0.99982`); `splitB` tri `(1,3,0)` has `area = 8.858e-5 cm²`, `uv_det = +6.913e-10` (`cos(n1,n2) = -0.99980`).

### 5.2 `SM_SB_Kit_KeelShell_WallBayVent.fbx` — **No Offline `1e-4` Single-Triangle Repro; Localized `_frame` UV-Bowtie & Folded-Quad Risk**

- **Explicit offline repro status:** Under clean collinear-safe ear-clipping and all 3 quad diagonal splits (`splitA`, `splitB`, `shortest_diag`), **0 triangles** have `|uv_det| <= 1e-8` or `<= FLT_EPSILON` (`min_|uv_det| = 1.435e-7`, `min_edge = 0.1422 cm`, `min_area = 0.0158 cm²`) and **0 corners** fall below `1e-4` in our offline single-triangle evaluators. We therefore report **no exact offline `1E-4` reproduction** without running Unreal 5.8's live FBX SDK / `FbxStaticMeshImport` C++ path.
- **Localized structural/UV anomaly isolated:** Component `#15` (`polys 15538..17713`, `2,176` quads, `M_ShellPlate`, `192` open boundary edges) is the custom open-backed `_frame` ring (`Art/blender/build_keel_shell_kit.py` L313–323, `soft(..., bevel=2.0)` = `Bevel(segments=2)` + `Subsurf(levels=2)` followed by `box_uvs`). Every single UV-bowtie (`10` quads), concave UV quad (`20`), 3D-folded quad (`18` in splitA, `12` in both splits, `cos` down to `-0.9163`), and near-collinear grazing T/B projection (`poly=16663`, `sin(angle(T,B)) = 0.0360`) resides in `_frame`.
- **Traceable face (`WallBayVent` — structural risk, not offline `< 1e-4` repro):**
  - **`poly_index = 16917`** (quad, `smoothing = 1`, material `M_ShellPlate`, component `#15` `_frame`, 2,176 polys)
  - Mesh corners `67700..67703`:
    - `c0`: `v=17410`, `uv_idx=8830`, `P=(62.813221, 151.729492, 263.631744)`, `UV=(0.37932372, 0.65907937)`
    - `c1`: `v=17413`, `uv_idx=8824`, `P=(62.558338, 151.793396, 263.553009)`, `UV=(0.37948349, 0.65888250)`
    - `c2`: `v=17414`, `uv_idx=8894`, `P=(63.365719, 148.365250, 266.697113)`, `UV=(0.37091312, 0.66674280)`
    - `c3`: `v=17411`, `uv_idx=8902`, `P=(63.698776, 146.959961, 267.090515)`, `UV=(0.36739990, 0.66772628)`
  - UV0 bowtie in **both** splits: `splitA` `uv_det = -4.314e-7` / `+1.865e-5`; `splitB` `uv_det = +1.919e-5` / `-9.660e-7` (opposite UV winding across the quad diagonal).

### 5.3 `SM_SB_Kit_KeelShell_WallBayWindow.fbx` — **No Offline `1e-4` Single-Triangle Repro; Localized `_frame` UV-Bowtie & Folded-Quad Risk**

- **Explicit offline repro status:** Identical to `WallBayVent`: **0 triangles** have `|uv_det| <= 1e-8` or `<= FLT_EPSILON` (`min_|uv_det| = 1.435e-7`, `min_edge = 0.1008 cm`, `min_area = 0.0158 cm²`) and **0 corners** fall below `1e-4` offline (**no exact offline `1E-4` reproduction**).
- **Localized structural/UV anomaly isolated:** Component `#17` (`polys 13818..15993`, `2,176` quads, `M_ShellPlate`, `192` open boundary edges) is the matching custom open-backed `_frame` ring (`Art/blender/build_keel_shell_kit.py` L350–363, `soft(..., bevel=3.0)` + `box_uvs`). It concentrates **`16` UV-bowtie quads**, `20` concave UV quads, `12` Newell-2D bowtie quads, `28` (`24` in both splits) 3D-folded quads (`cos` down to `-0.9772`), and grazing T/B collapse (`poly=14623`, `sin(angle(T,B)) = 0.0348`).
- **Traceable face (`WallBayWindow` — structural risk, not offline `< 1e-4` repro):**
  - **`poly_index = 15452`** (quad, `smoothing = 1`, material `M_ShellPlate`, component `#17` `_frame`, 2,176 polys)
  - Mesh corners `61820..61823`:
    - `c0`: `v=15827`, `uv_idx=4057`, `P=(53.021717, 139.435715, 173.874908)`, `UV=(0.34858930, 0.43468726)`
    - `c1`: `v=15830`, `uv_idx=4065`, `P=(53.101215, 140.756042, 174.576141)`, `UV=(0.35189012, 0.43644035)`
    - `c2`: `v=15831`, `uv_idx=4175`, `P=(55.136887, 148.934967, 182.345154)`, `UV=(0.37233743, 0.45586288)`
    - `c3`: `v=15828`, `uv_idx=4176`, `P=(55.236076, 148.949402, 182.355392)`, `UV=(0.37237349, 0.45588848)`
  - UV0 bowtie in **both** splits: `splitA` `uv_det = +2.826e-5` / `-1.557e-7`; `splitB` `uv_det = -1.769e-7` / `+2.829e-5` (min edge `0.1008 cm`).

### 5.4 `SM_SB_Kit_KeelShell_CatwalkTruss.fbx` — **Clean Unwarned Control**

- Completely clean across every integrity, geometry, UV0, quad-planarity, n-gon, and offline tangent metric: `min_edge = 0.5667 cm`, `min_area = 0.8660 cm²`, `min_|uv_det| = 6.250e-6`, `0` folded quads, `0` UV-bowties, `0` collinear n-gons, `0` near-zero tangent/bi-normal corners. **Traceable failing face:** `none`.

### 5.5 Read-Only Control Falsification Across Sibling `WallBay*` Meshes (Git `HEAD`)

Inspecting sibling `SM_SB_Kit_KeelShell_*` FBX blobs read-only via `git show HEAD:` provides two critical falsification checks:
1. **`hull_backing` collinear n-gons (`poly=8, 9`, `val=8`; `poly=24, 25`, `val=14`) are NOT the sole cause:** Unwarned `SM_SB_Kit_KeelShell_WallBay` and `SM_SB_Kit_KeelShell_WallBayMachine` contain the **identical** collinear `hull_backing` end caps without triggering UE warnings in `import-warnings.txt`. (Naive fan triangulation or naive ear-clipping without shape quality can produce collinear zero-area ears on `poly=9`/`poly=24`, which is why `audit_keel_tangents.py` uses quality-guided ear-clipping and reports naive-fan sensitivity separately.)
2. **`_frame` UV-bowtie count separates `WallBayVent`/`WallBayWindow` from `WallBay` (`0`) and `WallBayMachine` (`0`), with one honest caveat:** Across all 25 KeelShell FBX meshes, unwarned `Pylon` (`8` UV-bowties) and `VaultTruss` (`4` UV-bowties) also have smaller counts of UV-bowtie quads without warning in `import-warnings.txt` (and `CommandCanopy`'s `16` zero-det triangles are 100% zero-area 3D degenerate faces removed by UE's `bRemoveDegenerates`). That is why `WallBayVent`/`WallBayWindow` `_frame` is classified honestly as a **confirmed structural/UV defect & predicted tangent-basis risk** rather than a proven 1:1 offline trigger for UE 5.8's exact C++ branch.

---

## 6. Synthetic Control Verification

`audit_keel_tangents.py` builds 4 real binary FBX 7400 payloads in memory and feeds them through the exact same `extract_fbx_mesh()` + `audit_mesh()` pipeline:

| Control Case | Expected Outcome | Observed Outcome | Pass? |
|---|---|---|---|
| `synthetic_sound_cube` (box-projected valid cube) | **ALLOW** (`clean_control`, `0` zero T/B, `0` bowties) | `clean_control`, `0` zero T/B, `0` bowties | **PASS** |
| `synthetic_broken_collapsed_uv` (face 1 UV0 collapsed to line `v=0`, valid 3D & unit normals) | **REJECT** (`direct_offline_repro` on `poly=1`, `6` zero T/B corners, `0` zero normals) | `direct_offline_repro`, `poly=1`, `6` zero T/B, `0` zero normals | **PASS** |
| `synthetic_broken_uv_bowtie` (face 1 UV0 swapped to bowtie) | **FLAG/REJECT** (`uv_bowtie_quads_both_splits == 1` on `poly=1`) | `no_offline_1e4_repro_structural_uv_risk`, `poly=1`, `uv_bowtie=1` | **PASS** |
| `synthetic_broken_nonfinite_uv` (face 1 UV0 contains `NaN`) | **REJECT** (`corrupt_input_rejected`, `non_finite_uvs == 1`) | `corrupt_input_rejected`, `non_finite_uvs=1` | **PASS** |
| `CatwalkTruss` (real repo unwarned control) | **ALLOW** (`clean_control`) | `clean_control` | **PASS** |

---

## 7. Explicit Separation: Observed UE Warnings vs Offline Audit Risks vs Rendered Visuals

1. **Exact UE 5.8 importer warnings observed (`import-warnings.txt`):**
   - Verified facts from QA run `20261212-054414-500827`: 6 unique `FBXImport: Warning:` lines (`tangents` + `bi-normals`, `Tolerance of 1E-4`) on `TornRib`, `WallBayVent`, `WallBayWindow`; 6 `LogInit: Display:` echoes; 0 normal warnings; `CatwalkTruss` unwarned.
2. **Offline source audit findings & predicted risks (verified here):**
   - `TornRib`: **Direct offline mathematical reproduction** — `bevel_hard` clamp collision on the 12 thin `M_ShellPlate` armour plates (`build_keel_depth.py` L595–614) produces `1.069e-4 cm` pinched edges, `32` UV/3D bowtie quads, and `62–63` (`<= 1e-8`) / `182` (`<= FLT_EPSILON`) degenerate UV triangles that directly zero tangents & bi-normals.
   - `WallBayVent` & `WallBayWindow`: **No offline `1E-4` single-triangle determinant reproduction** (`min_|uv_det| = 1.435e-7`); confirmed localized structural/UV defect in the soft-subdivided open-backed `_frame` component (`Comp #15` / `Comp #17`: `10` / `16` UV-bowtie quads, `12` / `24` 3D-folded quads, grazing `sin(T,B)` down to `0.035`), which is the strongest candidate mechanism for UE 5.8's internal FBX SDK triangulation + `FStaticMeshOperations` tangent pass.
3. **Actual in-engine / rendered visual artifacts (NOT verified here):**
   - This offline audit **does not** run Unreal Engine, Nanite mesh build, or material/shader rendering and **makes no claim** about whether visible shading seams, specular breaks, or normal-map distortions actually appear on screen in Keel.
   - Note that `Tools/import_map_art.py` binds Keel's `M_Shell*` slots to `M_SB_Surface` palette instances (flat scalar/vector `BaseColor`, `Metallic`, `Roughness`, `Emissive`); any actual runtime visual impact (including any runtime material swaps such as triplanar/normal-mapped materials, Nanite tangent quantization, or specular grazing on `_frame` / `TornRib`) requires live Unreal inspection.

---

## 8. Smallest Justified Remedy Recommendation (No Changes Applied Here)

- **Do not suppress `FBXImport` warnings**, and **do not rewrite assets or importer settings in this audit pass.**
- **Recommended smallest justified follow-up (only if/when an asset-fix task is authorized):**
  1. **`TornRib` (high-confidence 2-line fix):** In `Art/blender/build_keel_depth.py` (`torn_rib`, L604 & L614), reduce `bevel_hard` width on `dorsal_plate` (`width=1.4` -> `<= 0.6`) and `belly_cheek` (`width=1.2` -> `<= 0.5`) — or widen the chamfer strip so `2 * width < 0.8 * chamfer_face_width`. This eliminates the bevel-clamp collision (`1.069e-4 cm`), all 32 UV/3D bowtie quads, and all 182 sub-epsilon UV triangles without altering silhouette, bounds, triangle budget, or material slots.
  2. **`WallBayVent` & `WallBayWindow` (no asset rewrite yet until live UE triage, or narrowest `_frame`-only test):** Because offline math did not reproduce `< 1E-4` single-triangle tangents on `WallBayVent`/`WallBayWindow`, **hold rewriting them** until QA (`t_8213b9bb` / future live UE pass) determines whether `_frame` shows any visible shading defect or whether warning-free import is required. If a fix is later requested, scope it strictly to `_frame` (`build_keel_shell_kit.py` L313–323 & L350–363: close/thicken the open-backed ring or adjust `soft(..., bevel=...)` to eliminate the `10`/`16` UV-bowtie & folded quads) and optionally verify in UE whether `FBXImport` warnings clear on a 1-asset reimport.
  3. **Importer (`Tools/import_map_art.py`) & Exporter (`Art/blender/sb_kit.py`):** Keep `FBXNIM_COMPUTE_NORMALS` unchanged (needed because `export_fbx` mirrors Y and flips normals). Optionally wire `audit_keel_tangents.py` as a fast offline post-export sanity check for future Keel Blender exports.

---

## 9. Commands, Exit Codes & Limitations

### Exact verification commands run in `/home/addversity/projects/Shieldbreak-fps-precision/keel-tangents`

```bash
python3 -m py_compile docs/playtests/keel_tangent_audit/audit_keel_tangents.py
# exit 0

python3 docs/playtests/keel_tangent_audit/audit_keel_tangents.py --self-test-only
# exit 0 (4/4 synthetic controls PASS)

python3 docs/playtests/keel_tangent_audit/audit_keel_tangents.py \
  --warnings-log /mnt/c/Users/addve/Documents/ChatGPT/Shieldbreak-qa-c91559e/Saved/QA/c91559ef1c7d29367ad0064d3cd1bf9396abd9c8/20261212-054414-500827/import-warnings.txt \
  --json-out docs/playtests/keel_tangent_audit/keel_tangent_audit_report.json
# exit 0 (4/4 synthetic controls PASS, CatwalkTruss real control PASS)
```

### Limitations

- Offline WSL Python inspection cannot execute Unreal Engine 5.8's proprietary Autodesk FBX SDK triangulator (`FbxGeometryConverter::Triangulate`) or internal C++ `FbxStaticMeshImport` / `FStaticMeshOperations` / Nanite builder; therefore, exact confirmation of which internal UE C++ branch emitted the `1E-4` warnings on `WallBayVent` and `WallBayWindow` (and any in-engine visual impact) remains outside offline scope.
- No assets, Blender scripts, importer scripts, configs, or live candidates were modified; all existing holds and runtime gates remain in place.
