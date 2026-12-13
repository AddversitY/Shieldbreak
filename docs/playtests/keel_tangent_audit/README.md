# Keel FBX Near-Zero Tangent & Bi-Normal Source Audit (`c91559e`) — Erratum v2

- **Erratum task:** `t_38c9af52` (bounded offline evidence correction for `t_716f006f` #94 / QA `t_8213b9bb` #118 / Lead `t_2d4eb221` #127; downstream QA verification `t_41678aae`)
- **Lineage preserved:** Local successor on branch `visuals/keel-tangents` atop original audit commit `a3e3cc62e6e710e2a0be8d45aae537a06f5f8fd3` and Keel baseline `c91559ef1c7d29367ad0064d3cd1bf9396abd9c8`. Both commits and original detached QA evidence (`/home/addversity/projects/Shieldbreak-fps-precision/keel-tangents-qa/qa_tangents_evidence.json`, SHA-256 `0da0833454433ca61ed7e777bec7dba606e6c6c4896fba5de9012fca5f7844c8`) are preserved untouched.
- **Core correction in this erratum:** The v1 audit (`a3e3cc62`) mislabeled `SM_SB_Kit_KeelShell_TornRib.fbx` as `direct_offline_repro`. In fact, **0 triangles** in `TornRib` (or any of the 4 audited FBX files) have an exact zero UV determinant or zero solved surface derivative; the script's imposed `|uv_det_f64| <= 1e-8` and `|uv_det_f32| <= FLT_EPSILON` cutoffs (originally `audit_keel_tangents.py` lines 808–833) **force simulated zero tangent/bi-normal vectors** on triangles whose pre-cutoff solved derivatives (`dP/du`, `dP/dv`) are finite and nonzero (minimum `>= 402.319 cm/UV` among epsilon-flagged triangles; `522.683 / 556.728 cm/UV` on witness face `1703` split `(0,2,3)`). Those counts are **offline heuristic cutoff flags** (`offline_cutoff_risk`), **not proof of MikkTSpace / Unreal Engine 5.8 C++ behavior or visible shading damage**.
- **Execution scope:** Offline Python 3 stdlib binary FBX 7400 audit on a single lightweight CPU (`taskset -c 0 nice -n 15`). **No Unreal Engine, Blender, GPU, Windows execution, asset rebuilds/substitutions, warning suppression, QA changes, or runtime acceptance.**
- **Deliverables in this folder (docs-only scope):**
  - `audit_keel_tangents.py` — repeatable, zero-dependency offline FBX 7400 parser, warning-log deduplicator, geometry/UV0/derivative auditor, heuristic cutoff flagger, 4-control synthetic FBX suite, and TornRib `1703` regression witness (`schema_version = 2`).
  - `keel_tangent_audit_report.json` — deterministic machine-readable v2 output generated directly by `audit_keel_tangents.py`.
  - `README.md` — this corrected audit report and schema v2 changelog.

---

## 1. Exact Inputs & SHA-256 Manifest (Unchanged from #94)

| Input | Role | Size (bytes) | SHA-256 |
|---|---|---:|---|
| `/mnt/c/Users/addve/Documents/ChatGPT/Shieldbreak-qa-c91559e/Saved/QA/c91559ef1c7d29367ad0064d3cd1bf9396abd9c8/20261212-054414-500827/import-warnings.txt` | Read-only UE 5.8 `#63` import warning excerpt | 3,280 | `4d9c26f9471c021393b62bcc13c211b39909819b04c2b68e625474dd3589f29d` |
| `Art/Export/MapKit/SM_SB_Kit_KeelShell_TornRib.fbx` | Warned target mesh | 206,620 | `acb33e561c73ec9a609307ece6613b89f0da08cb0f98bce41d31eba98f8615ea` |
| `Art/Export/MapKit/SM_SB_Kit_KeelShell_WallBayVent.fbx` | Warned target mesh | 1,054,540 | `da427ee74014660e4c0a04c19b329a4c3f22baed7bea7659f928fa494410d171` |
| `Art/Export/MapKit/SM_SB_Kit_KeelShell_WallBayWindow.fbx` | Warned target mesh | 863,388 | `49da4907cd0c35ec04afdd88d1577c30a42a497c0290d9f9a2420cc4446528fe` |
| `Art/Export/MapKit/SM_SB_Kit_KeelShell_CatwalkTruss.fbx` | Unwarned control mesh | 62,940 | `14de8d22c57b61aaae73c23b36cd93c0b67e5c988a85c7dd1af4d2e9cc3b1a53` |
| `Art/blender/sb_kit.py` | FBX export helper (`export_fbx`) | 12,473 | `d7870f6043930279d9e004dd05fa03eda8760647a36a26cb4ed9878808be563e` |
| `Art/blender/build_keel_shell_kit.py` | `WallBayVent`, `WallBayWindow`, `soft`, `box_uvs` | 36,061 | `348586f2b068d96c6713ef2b97da517e3a3b97024093c8e64e98e17cf1ad8673` |
| `Art/blender/build_keel_depth.py` | `TornRib`, `CatwalkTruss`, `bevel_hard`, `chamfer_box_section` | 54,707 | `18b63b2f367a9de02cc62f88f3c6332848665a7151e90f9a15a73cf34bdf557b` |
| `Tools/import_map_art.py` | Headless UE FBX importer | 9,443 | `bc4bee3d672fdf659c84b892dd9d6e98cb509b94ed2e6eeb5c596c9f4bcba4e2` |

---

## 2. Deduplicated Warning Log Accounting & Preset vs Observed Log Separation

`import-warnings.txt` contains **12 non-empty lines** from `KeelShellImport.stdout.log`:
- **6 primary `FBXImport: Warning:` lines** across 3 meshes (`Tolerance of 1E-4`), covering **both** `tangents` and `bi-normals` on each warned mesh.
- **6 `LogInit: Display: FBXImport: Warning:` lines** at `10.48.04:494`, which are exact end-of-run summary echoes (`repeats_match_primary_exactly = true`) and **not** additional failures.
- **0 `nearly zero normals` warnings** on any mesh.
- **`SM_SB_Kit_KeelShell_CatwalkTruss`** (and all other 21 `SM_SB_Kit_KeelShell_*` meshes in the 25-mesh import) emitted **0** warnings.

**Preset flags vs supplied-log observations (v2 fix):**
- `DEFAULT_TARGETS` encodes static preset expectations (`preset_expected_warned_in_ue_import_log`, CLI column `PresetW`) reflecting QA run `#63`.
- Observations from an actual log file are stored separately in `observed_in_supplied_warnings_log` and `observed_warning_kinds_in_supplied_log` (CLI column `LogObs`). When `--warnings-log` is omitted, `warnings_log_supplied = false`, `observed_in_supplied_warnings_log = null`, and `LogObs = n/a` — static preset flags are never misrepresented as observations from a supplied log.

| Asset | Preset (`PresetW`) | Supplied `#63` Log (`LogObs`) | Warning Kinds (`Tolerance of 1E-4`) | Primary Lines | `LogInit: Display:` Echoes | Normal Warnings |
|---|---|---|---|---:|---:|---:|
| `SM_SB_Kit_KeelShell_TornRib` | `yes` | `yes` | `tangents`, `bi-normals` | 2 | 2 | 0 |
| `SM_SB_Kit_KeelShell_WallBayVent` | `yes` | `yes` | `tangents`, `bi-normals` | 2 | 2 | 0 |
| `SM_SB_Kit_KeelShell_WallBayWindow` | `yes` | `yes` | `tangents`, `bi-normals` | 2 | 2 | 0 |
| `SM_SB_Kit_KeelShell_CatwalkTruss` (control) | `no` | `no` | *(none)* | 0 | 0 | 0 |

---

## 3. Author UV0, Normal/Export & UE Importer Pipeline Trace

1. **UV0 authoring (`Art/blender/build_keel_shell_kit.py` L640–653, called by `Art/blender/build_keel_depth.py` L900):**
   - `box_uvs(obj, scale=1.0 / 400.0)` creates one UV channel (`UVMap`, 1 UV unit = 400 cm) via world-axis planar projection per polygon (`XY`, `YZ`, or `XZ`) chosen by `max(abs(poly.normal.x), abs(poly.normal.y), abs(poly.normal.z))`.
2. **Mesh export (`Art/blender/sb_kit.py` L228–251):**
   - `export_fbx()` negates `obj.scale.y`, calls `obj.data.flip_normals()`, and exports binary FBX 7400 with `use_tspace=False`, `mesh_smooth_type="FACE"`, `use_mesh_modifiers=True`, `axis_forward="-Y"`, `axis_up="Z"`, `apply_scale_options="FBX_SCALE_UNITS"`.
   - Binary inspection confirms all 4 FBX files have `LayerElementTangent = 0` and `LayerElementBinormal = 0` (UE generates tangents/bi-normals at import time), `LayerElementUV` (`UVMap`, `ByPolygonVertex`, `IndexToDirect`), `LayerElementNormal` (`ByPolygonVertex`, `IndexToDirect`), `LayerElementSmoothing`, and `LayerElementMaterial`.
3. **UE 5.8 headless import (`Tools/ImportKeelShell.bat` L9–11 & `Tools/import_map_art.py` L115–145):**
   - `import_map_art.py` sets `Interchange.FeatureFlags.Import.FBX 0` (legacy `FbxStaticMeshImport`), `data.normal_import_method = FBXNIM_COMPUTE_NORMALS`, `combine_meshes = True`, `generate_lightmap_u_vs = False`, `import_uniform_scale = 1.0`, leaving UE's default tangent generation and `1E-4` near-zero tangent/bi-normal check active.

---

## 4. Per-Asset FBX Geometry, UV0, Measured Derivatives & Heuristic Cutoff Audit

All 4 FBX meshes pass numerical integrity checks: **`0` non-finite vertices, `0` non-finite UV0s, `0` non-finite normals, `0` out-of-bounds indices, `0` duplicate-vertex polygons, `0` non-manifold edges, and `0` near-zero stored normals** (`|n|` in `[0.9999998, 1.0000002]`).

**Critical distinction between measured values and heuristic cutoff flags:**
- Across **every** triangle of all 4 real FBX meshes under all three tested triangulations (`splitA`, `splitB`, `shortest_diag`), **exact zero UV determinants = `0`**, **exact zero raw numerators = `0`**, and **pre-cutoff solved derivatives (`||dP/du||`, `||dP/dv||`) are strictly nonzero** (`>= 399.977 cm/UV` globally; `>= 433.371 cm/UV` among `1e-8`-flagged triangles; `>= 402.319 cm/UV` among `FLT_EPSILON`-flagged triangles).
- The `1e-8` and `FLT_EPSILON` rows below are **offline heuristic cutoff counts** where `audit_keel_tangents.py` explicitly forces simulated zero vectors (`(0, 0, 0)`) whenever `|uv_det_f64| <= 1e-8` or `|uv_det_f32| <= FLT_EPSILON` (originally lines 808–833). They flag tiny-determinant pinched geometry (`offline_cutoff_risk`), **not** proven MikkTSpace/UE 5.8 output or visible rendering damage.

| Metric | `TornRib` (Warned) | `WallBayVent` (Warned) | `WallBayWindow` (Warned) | `CatwalkTruss` (Control) |
|---|---:|---:|---:|---:|
| Vertices / Polygons / Corners | 3,336 / 3,302 / 12,964 | 22,014 / 21,828 / 87,352 | 18,038 / 17,878 / 71,524 | 1,268 / 1,220 / 4,652 |
| Triangles / Components / Boundary Edges | 6,360 / 78 / 0 | 43,696 / 36 / 192 | 35,768 / 30 / 192 | 2,212 / 81 / 0 |
| Tangent / Binormal Channels in FBX | `0 / 0` | `0 / 0` | `0 / 0` | `0 / 0` |
| Min 3D Edge (cm) / Edges `< 1e-3 cm` | **`1.069e-4` / `104`** | `0.1422` / `0` | `0.1008` / `0` | `0.5667` / `0` |
| Min UV0 Edge / UV0 Edges `< 1e-6` | **`1.843e-7` / `71`** | `2.535e-4` / `0` | `4.422e-5` / `0` | `1.388e-3` / `0` |
| Min Tri 3D Area splitA/B (cm²) / `< 1e-4` | **`9.006e-5` / `8.858e-5` (`2`)** | `0.0246` / `0.0158` (`0`) | `0.0246` / `0.0158` (`0`) | `0.8660` / `0.8660` (`0`) |
| Min `\|uv_det\|` splitA / splitB (all **nonzero**) | **`7.037e-10` / `6.913e-10`** | `2.146e-7` / `1.435e-7` | `1.557e-7` / `1.435e-7` | `6.250e-6` / `6.250e-6` |
| **Measured:** Exact-Zero `uv_det` Tris (`f64` / `f32`, A/B/short) | **`0 / 0`** (`0/0/0`) | `0 / 0` (`0/0/0`) | `0 / 0` (`0/0/0`) | `0 / 0` (`0/0/0`) |
| **Measured:** Pre-Cutoff Solved `\|dP/du\|, \|dP/dv\| < 1e-4` Tris | **`0`** (`min 399.998 cm/UV`) | `0` (`min 399.977 cm/UV`) | `0` (`min 399.977 cm/UV`) | `0` (`min 399.998 cm/UV`) |
| **Measured:** Min Solved Deriv Length Among `1e-8` / `FLT_EPS` Flags | **`433.371` / `402.319 cm/UV`** | *(n/a — 0 flagged)* | *(n/a — 0 flagged)* | *(n/a — 0 flagged)* |
| **Heuristic:** Nonzero Tris `0 < \|uv_det\| <= 1e-8` (A/B/short) | **`63 / 62 / 62`** | `0 / 0 / 0` | `0 / 0 / 0` | `0 / 0 / 0` |
| **Heuristic:** Nonzero Tris `0 < \|f32(uv_det)\| <= FLT_EPSILON` (A/B/short) | **`182 / 182 / 182`** | `0 / 0 / 0` | `0 / 0 / 0` | `0 / 0 / 0` |
| **Heuristic:** `1e-8` Cutoff Forced-Zero T & B Corners (A/B/short) | **`189 / 186 / 186`** (`63/62` polys) | `0 / 0 / 0` | `0 / 0 / 0` | `0 / 0 / 0` |
| **Heuristic:** `FLT_EPSILON` Cutoff Forced-Zero T & B Corners (A/B/short) | **`546 / 546 / 546`** (`144` polys) | `0 / 0 / 0` | `0 / 0 / 0` | `0 / 0 / 0` |
| 3D-Folded Quads (`cos(n1,n2) < 0`, splitA / **both splits**) | **`32 / 32`** (min `-1.0000`) | **`18 / 12`** (min `-0.9163`) | **`28 / 24`** (min `-0.9772`) | `0 / 0` (min `+1.0000`) |
| UV0-Bowtie Crossings (`det1*det2 <= 0` in **both splits**) | **`32`** | **`10`** (+20 concave) | **`16`** (+20 concave) | `0` |
| Min `sin(angle(T, B))` (grazing UV collapse, splitA) | `0.8518` | **`0.0360`** (`poly=16663`) | **`0.0348`** (`poly=14623`) | `0.8660` |
| Collinear N-gons (naive-fan zero-area / zero-det tris) | `0` (`0 / 0`) | `4` (`1 / 12`) | `2` (`1 / 4`) | `0` (`0 / 0`) |
| **Offline Audit Classification (`schema_version = 2`)** | **`offline_cutoff_risk`** | **`no_offline_cutoff_repro_structural_uv_risk`** | **`no_offline_cutoff_repro_structural_uv_risk`** | **`clean_control`** |

---

## 5. Per-Asset Diagnosis, Traceable Faces & Regression Witness

### 5.1 `SM_SB_Kit_KeelShell_TornRib.fbx` — **`offline_cutoff_risk` (Measured Pinches/Folds + Heuristic Cutoff Flags; NOT Proven UE/MikkTSpace Repro)**

- **Measured offline geometry defect (`Art/blender/build_keel_depth.py` L205–213, L595–614):** All 12 `M_ShellPlate` thin armour plates (`4` `dorsal_plate` + `8` `belly_cheek`, connected components `#32..#43`, 66 polys each) loft thin `chamfer_box_section(..., 7.5, 2.5)` / `(..., 6.5, 1.8)` cross-sections and apply `bevel_hard(..., width=1.4 / 1.2, segments=1)`:
  - On `dorsal_plate`, `ch = min(2.5, 3.75 * 0.45) = 1.6875 cm` -> diagonal chamfer width `2.386 cm < 2 * 1.4 = 2.8 cm`.
  - On `belly_cheek`, `ch = min(1.8, 3.25 * 0.45) = 1.4625 cm` -> diagonal chamfer width `2.068 cm < 2 * 1.2 = 2.4 cm`.
  - Blender's clamped bevel pinches edges down to **`1.069e-4 cm` (1.07 µm)** and produces **`32` UV0-bowtie crossings** and **`32` both-split 3D-folded quads**, all confined to `M_ShellPlate` components `#32..#43`.
- **Why v1's `direct_offline_repro` claim was retracted (measured derivatives vs heuristic cutoffs):**
  - Across all 6,360 triangles (both quad diagonals and `shortest_diag`), **0 triangles** have `uv_det == 0.0` (exact zero) or zero raw derivative numerators.
  - Because `box_uvs` projects linearly at `1 / 400` (`400 cm/UV`), both the numerator (`raw_tx`, `raw_ty`) and denominator (`uv_det`) shrink together on pinched slivers, so the pre-cutoff solved derivatives `dP/du = raw_tx / det` and `dP/dv = raw_ty / det` remain finite and nonzero (`>= 433.371 cm/UV` across all `63`/`62` `1e-8`-flagged tris; `>= 402.319 cm/UV` across all `182` `FLT_EPSILON`-flagged tris).
  - The `189`/`186` (`1e-8`) and `546` (`FLT_EPSILON`) forced-zero corner counts arise **only** because the offline script imposes determinant cutoffs (originally lines 808–833) that zero out vectors before normalization. Those cutoffs are heuristic offline risk flags, **not** proof that Unreal Engine 5.8's C++ `FbxStaticMeshImport` / MikkTSpace path hits the same threshold or produces visible shading damage.
- **Traceable face & regression witness (`TornRib` `poly_index = 1703`, corners `6572..6575`):**
  - Quad (`smoothing = 1`, `M_ShellPlate`, component `#32`, 66 polys), pinched edge `v1647–v1645 = 1.069e-4 cm`:
    - `c0`: `corner=6572`, `v=1645`, `uv_idx=2352`, `P=(-23.323622, 40.446644, -58.721855)`, `UV=(-0.05830906, -0.14680463)`
    - `c1`: `corner=6573`, `v=1643`, `uv_idx=2286`, `P=(-23.003084, 41.515007, -57.255497)`, `UV=(-0.05750771, -0.14313874)`
    - `c2`: `corner=6574`, `v=1646`, `uv_idx=2306`, `P=(-22.014143, 40.550755, -57.475098)`, `UV=(-0.05503536, -0.14368774)`
    - `c3`: `corner=6575`, `v=1647`, `uv_idx=2348`, `P=(-23.323694, 40.446720, -58.721836)`, `UV=(-0.05830923, -0.14680459)`
  - **Both quad diagonals checked (regression witness enforced by `audit_keel_tangents.py`):**

| Diagonal Split | Local Corners | Mesh Corners | `area_cm2` | `uv_det_f64` (exact zero?) | Solved `\|dP/du\|` (cm/UV) | Solved `\|dP/dv\|` (cm/UV) | Nonzero Before Cutoff? | Flagged by `1e-8` / `FLT_EPS` Cutoff? |
|---|---|---|---:|---|---:|---:|---|---|
| `splitA` (`cos=-0.99982`) | `(0, 1, 2)` | `[6572, 6573, 6574]` | `1.179806` | `-9.503324298e-06` (`no`) | `506.210` | `537.644` | **yes** | `no / no` |
| **`splitA` witness** | **`(0, 2, 3)`** | **`[6572, 6574, 6575]`** | **`9.155e-05`** | **`+7.036892735e-10` (`no`)** | **`522.683`** | **`556.728`** | **yes (both nonzero)** | **`yes / yes` (heuristic cutoff)** |
| `splitB` (`cos=-0.99980`) | `(1, 2, 3)` | `[6573, 6574, 6575]` | `1.179803` | `-9.503311945e-06` (`no`) | `506.211` | `537.643` | **yes** | `no / no` |
| `splitB` witness | `(1, 3, 0)` | `[6573, 6575, 6572]` | `8.858e-05` | `+6.913359885e-10` (`no`) | `525.980` | `542.368` | **yes (both nonzero)** | `yes / yes` (heuristic cutoff) |

### 5.2 `SM_SB_Kit_KeelShell_WallBayVent.fbx` — **`no_offline_cutoff_repro_structural_uv_risk`**

- **Offline cutoff status:** **0 triangles** have exact zero `uv_det` or trigger either `<= 1e-8` or `<= FLT_EPSILON` under `splitA`, `splitB`, or `shortest_diag` (`min_|uv_det| = 1.435e-7`, `min_edge = 0.1422 cm`, `min_area = 0.0158 cm²`, `0` heuristic cutoff flags).
- **Retained structural/UV anomaly (`_frame`, Comp `#15`, `polys 15538..17713`, `2,176` quads, `M_ShellPlate`, `192` boundary edges):** Retains **`10` UV0-bowtie crossings** (`+20` concave UV quads), **`12` both-split 3D-folded quads** (`18` in `splitA`, `cos` down to `-0.9163`), and grazing `sin(angle(T,B)) = 0.0360` (`poly=16663`).
- **Traceable face:** **`poly_index = 16917`** (corners `67700..67703`, Comp `#15`, UV crossing in both splits: `splitA` `-4.314e-7` / `+1.865e-5`; `splitB` `+1.919e-5` / `-9.660e-7`; all solved derivatives finite and nonzero `~400–650 cm/UV`). Remains **inspection-only**.

### 5.3 `SM_SB_Kit_KeelShell_WallBayWindow.fbx` — **`no_offline_cutoff_repro_structural_uv_risk`**

- **Offline cutoff status:** **0 triangles** have exact zero `uv_det` or trigger either `<= 1e-8` or `<= FLT_EPSILON` under `splitA`, `splitB`, or `shortest_diag` (`min_|uv_det| = 1.435e-7`, `min_edge = 0.1008 cm`, `min_area = 0.0158 cm²`, `0` heuristic cutoff flags).
- **Retained structural/UV anomaly (`_frame`, Comp `#17`, `polys 13818..15993`, `2,176` quads, `M_ShellPlate`, `192` boundary edges):** Retains **`16` UV0-bowtie crossings** (`+20` concave UV quads), **`24` both-split 3D-folded quads** (`28` in `splitA`, `cos` down to `-0.9772`), and grazing `sin(angle(T,B)) = 0.0348` (`poly=14623`).
- **Traceable face:** **`poly_index = 15452`** (corners `61820..61823`, Comp `#17`, UV crossing in both splits: `splitA` `+2.826e-5` / `-1.557e-7`; `splitB` `-1.769e-7` / `+2.829e-5`; all solved derivatives finite and nonzero). Remains **inspection-only**.

### 5.4 `SM_SB_Kit_KeelShell_CatwalkTruss.fbx` — **Clean Unwarned Control (`clean_control`)**

- Clean across every integrity, geometry, UV0, quad-planarity, n-gon, derivative, and heuristic-cutoff metric on both diagonals: `min_edge = 0.5667 cm`, `min_area = 0.8660 cm²`, `min_|uv_det| = 6.250e-6`, `0` exact zero dets, `0` heuristic cutoff flags, `0` folded quads, `0` UV crossings, `0` collinear n-gons. **Traceable face:** `none`.

### 5.5 Sibling `WallBay*` Falsification Caveat (Retained from #94)

- Unwarned `SM_SB_Kit_KeelShell_WallBay` and `SM_SB_Kit_KeelShell_WallBayMachine` share the identical collinear `hull_backing` n-gons without warning, and unwarned `Pylon` (`8`) / `VaultTruss` (`4`) contain smaller UV-bowtie counts without warning in `import-warnings.txt`. This reinforces that offline geometry/UV heuristics do **not** establish a 1:1 proof of UE 5.8's internal warning trigger.

---

## 6. Synthetic Controls (All 4 Retained) & TornRib 1703 Regression Witness

`audit_keel_tangents.py` retains all **4** end-to-end binary FBX 7400 synthetic controls and adds the **TornRib `1703` regression witness** (both as a self-contained exact-coordinate FBX quad in `--self-test-only` and live against `SM_SB_Kit_KeelShell_TornRib.fbx` in full runs):

| Check | Expected Outcome (`schema_version = 2`) | Observed Outcome | Pass? |
|---|---|---|---|
| `synthetic_sound_cube` | **ALLOW** (`clean_control`, `0` exact-zero dets, `0` cutoff flags, `0` bowties) | `clean_control`, `0` exact-zero, `0` cutoff, `0` bowties | **PASS** |
| `synthetic_broken_collapsed_uv` | **REJECT** (`offline_exact_zero_uv_det` on `poly=1`, `2` exact-zero det tris, `0` nonzero cutoff tris, `6` heuristic forced-zero T/B corners, `0` zero normals) | `offline_exact_zero_uv_det`, `poly=1`, `2` exact-zero, `0` nonzero cutoff, `6` heuristic T/B | **PASS** |
| `synthetic_broken_uv_bowtie` | **FLAG/REJECT** (`no_offline_cutoff_repro_structural_uv_risk`, `uv_bowtie_quads_both_splits == 1` on `poly=1`) | `no_offline_cutoff_repro_structural_uv_risk`, `poly=1`, `uv_bowtie=1` | **PASS** |
| `synthetic_broken_nonfinite_uv` | **REJECT** (`corrupt_input_rejected`, `non_finite_uvs == 1`) | `corrupt_input_rejected`, `non_finite_uvs=1` | **PASS** |
| `tornrib_1703_standalone_fbx_witness` + `tornrib_1703_live_fbx_witness` | `offline_cutoff_risk`, corners `6572..6575`, both diagonals nonzero before cutoff (`splitA (0,2,3)` `det=+7.036892735e-10`, `522.683/556.728 cm/UV`; `splitB (1,3,0)` `det=+6.913359885e-10`, `525.980/542.368 cm/UV`), `0` exact-zero dets | All 8 diagonal assertions + counts match | **PASS** |
| `CatwalkTruss` (real unwarned control) | **ALLOW** (`clean_control`, `0` exact-zero, `0` cutoff flags, `0` bowties, `0` folds across both diagonals) | `clean_control` | **PASS** |

---

## 7. Explicit Separation: Observed UE Warnings vs Measured Offline Geometry/Derivatives vs Heuristic Cutoff Flags vs Rendered Visuals

1. **Observed UE 5.8 import warnings (`import-warnings.txt`, QA run `#63`):**
   - Verified facts: 6 primary `FBXImport: Warning:` lines (`tangents` + `bi-normals`, `Tolerance of 1E-4`) across `TornRib`, `WallBayVent`, `WallBayWindow`; 6 exact `LogInit: Display:` echoes; 0 normal warnings; `CatwalkTruss` unwarned. (Note: `#63` import/smoke is **not** visual or FPS clearance.)
2. **Measured offline FBX geometry, UV0, and pre-cutoff derivatives (verified here):**
   - All 4 meshes have `0` stored tangent/binormal channels, `0` exact zero UV determinants, and finite nonzero solved surface derivatives (`>= 399.977 cm/UV`) across all tested triangles/quads.
   - `TornRib` has localized clamped-bevel pinches (`1.069e-4 cm`), `32` UV crossings, and `32` both-split 3D folds on `M_ShellPlate` components `#32..#43`; `WallBayVent` and `WallBayWindow` have `10` and `16` UV crossings (`12` and `24` both-split folds) on open-backed `_frame` (`Comp #15`/`#17`); `CatwalkTruss` is clean.
3. **Offline heuristic determinant cutoff flags (simulated zeros, NOT UE/MikkTSpace proof):**
   - `audit_keel_tangents.py` imposes `|uv_det_f64| <= 1e-8` and `|uv_det_f32| <= FLT_EPSILON` cutoffs that force simulated zero vectors on `63/62` (`189/186` corners) and `182` (`546` corners) triangles of `TornRib` (`offline_cutoff_risk`) and `0` triangles on `WallBayVent`, `WallBayWindow`, and `CatwalkTruss`.
   - These simulated zeros are **offline heuristic risk flags only** — they do **not** prove how Autodesk FBX SDK triangulation, vertex welding, MikkTSpace, UE 5.8 `FbxStaticMeshImport`, or Nanite behaved in run `#63`.
4. **Actual in-engine / rendered visual damage (NOT verified here):**
   - This offline audit does **not** run Unreal Engine, Nanite mesh build, or shader rendering and makes **no claim** of visible shading artifacts or damage on `TornRib`, `WallBayVent`, or `WallBayWindow`. Any runtime visual or shading impact remains solely within live Unreal inspection (`t_97bce31f`).

---

## 8. Possible Later Isolated A/B Comparison (Not an Authorized Fix; No Changes Applied Here)

- **No changes are authorized or applied here.** Do **not** perform any bevel experiment, rebuild or substitute assets, suppress `FBXImport` warnings, or alter QA stages, candidates, or holds.
- **`TornRib` thin plates — possible later isolated A/B comparison only (NOT a proven fix):**
  - If separately authorized later, narrower bevel widths on TornRib's 12 thin `M_ShellPlate` armour plates (`Art/blender/build_keel_depth.py` L604 `dorsal_plate`: `width=1.4 -> 0.6`; L614 `belly_cheek`: `width=1.2 -> 0.5`) could be tested strictly as an **isolated A/B comparison**, not assumed to be a production fix.
  - **Untested goals that such an isolated A/B would have to verify before any production consideration:**
    - Whether narrower widths actually remove the 32 UV/3D folds and `1.069e-4 cm` bevel pinches,
    - Whether silhouette, bounding box, outward winding, material slots, and triangle budget are preserved, and
    - Whether live UE 5.8 import warnings and matched in-engine visuals/FPS are affected (never inferred from offline cutoffs alone).
- **`WallBayVent` & `WallBayWindow`:** Remain **inspection-only** for live Unreal QA (`t_97bce31f`); no asset rewrite is proposed or justified by this offline audit.
- **Importer (`Tools/import_map_art.py`) & Exporter (`Art/blender/sb_kit.py`):** Remain untouched (`FBXNIM_COMPUTE_NORMALS` unchanged).

---

## 9. Schema v1 -> v2 Changelog, Verification Commands & Limitations

### Schema v1 -> v2 Changes (`keel_tangent_audit_report.json`)
1. `schema_version`: `1` -> `2`, with top-level `schema_changes_from_v1`, `methodology_note`, and `warnings_log_supplied`.
2. `audit_status` / `traceable_face.classification`: removed `direct_offline_repro`; replaced with `offline_cutoff_risk` (nonzero determinants flagged only by imposed `1e-8`/`FLT_EPSILON` cutoffs) and `offline_exact_zero_uv_det` (exact zero determinant/raw derivative, e.g., `synthetic_broken_collapsed_uv`); renamed `no_offline_1e4_repro_structural_uv_risk` -> `no_offline_cutoff_repro_structural_uv_risk`.
3. Warning flags split: replaced ambiguous `warned_in_ue_import_log` with `preset_expected_warned_in_ue_import_log` (static `DEFAULT_TARGETS` preset) vs `observed_in_supplied_warnings_log`, `observed_warning_kinds_in_supplied_log`, and `preset_matches_supplied_warnings_log` (derived strictly from `--warnings-log`, or `null` when omitted), plus `ue_asset_name`.
4. `tangent_evaluation[mode]`: renamed cutoff counters from `ue_formula_*`/`mikkt_cut_*` to explicit heuristic names (`heuristic_1e8_cutoff_forced_zero_*`, `heuristic_flt_eps_cutoff_forced_zero_*`); added exact-zero vs nonzero determinant counters (`tris_exact_zero_uv_det_f64`, `tris_exact_zero_uv_det_f32`, `tris_exact_zero_raw_tangent`, `tris_exact_zero_raw_binormal`, `tris_nonzero_uv_det_le_1e8`, `tris_nonzero_uv_det_f32_le_flt_eps`) and pre-cutoff solved derivative metrics (`tris_solved_deriv_*_lt_1e4`, `min_solved_deriv_*_len_cm_per_uv`, `min_solved_deriv_len_among_*_flagged_cm_per_uv`).
5. `traceable_face.quad_splits` & `regression_witnesses`: added per-triangle pre-cutoff derivative measurements on both diagonals (`splitA` and `splitB`) and added `regression_witnesses` verifying TornRib `1703` (`6572..6575`, standalone + live FBX), clean `CatwalkTruss`, and retained `WallBayVent`/`WallBayWindow` counts.

### Exact Verification Commands (Single Lightweight CPU)

```bash
taskset -c 0 nice -n 15 python3 -B -m py_compile docs/playtests/keel_tangent_audit/audit_keel_tangents.py
# exit 0

taskset -c 0 nice -n 15 python3 -B docs/playtests/keel_tangent_audit/audit_keel_tangents.py --self-test-only
# exit 0 (4/4 synthetic controls PASS + TornRib 1703 standalone witness PASS)

taskset -c 0 nice -n 15 python3 -B docs/playtests/keel_tangent_audit/audit_keel_tangents.py \
  --warnings-log /mnt/c/Users/addve/Documents/ChatGPT/Shieldbreak-qa-c91559e/Saved/QA/c91559ef1c7d29367ad0064d3cd1bf9396abd9c8/20261212-054414-500827/import-warnings.txt \
  --json-out docs/playtests/keel_tangent_audit/keel_tangent_audit_report.json
# exit 0 (byte-identical on repeat replay; separate no-log replay sets LogObs=n/a and is byte-identical on repeat)

git diff --check
# exit 0
```

### Limitations

- Offline WSL Python inspection cannot execute Unreal Engine 5.8's Autodesk FBX SDK triangulator (`FbxGeometryConverter::Triangulate`), vertex welding, MikkTSpace implementation, `FbxStaticMeshImport` / `FStaticMeshOperations`, Nanite builder, or runtime shader/renderer path. Therefore, **no exact conclusions are claimed** about n-gon/SDK triangulation, welding, MikkTSpace behavior, Nanite tangent quantization, or rendered visuals for any of the audited meshes (including `TornRib`, `WallBayVent`, and `WallBayWindow`).
- The `1e-8` and `FLT_EPSILON` cutoffs in `audit_keel_tangents.py` force simulated zeros offline and serve solely as heuristic risk indicators, not runtime reproduction proofs.
- Run `#63` import/smoke is not visual or FPS clearance; sole Windows Unreal operator `shieldbreak-qa` retains matched views, `#25`, quiet/capacity, fixed/four-bot, and all other runtime gates.
- No files outside `docs/playtests/keel_tangent_audit/` were modified; `Art/`, `Content/`, `Source/`, `Tools/`, config, imports, QA stages, candidates, and holds remain untouched.
