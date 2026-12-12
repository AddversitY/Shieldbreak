# Keel Lighter Approach Tread Mesh Prototype (Offline Only)

Offline low-triangle alternate original Keel floor tile geometry prototype (`SM_SB_Kit_KeelShell_FloorPlate_Lite`) under `docs/playtests/keel_tread_lite/` only. **No live product assets, fallback meshes, defaults, or runtime gates were modified.**

![Matched Wireframe and Profile Comparison](keel_tread_lite_comparison.png)

---

## 1. Provenance & Scope

| Field | Value |
|---|---|
| **Branch / Worktree** | `visuals/keel-tread-lite` (private WSL sparse checkout) |
| **Base commit** | `460010034bbdc48e8674a901eb8844e14804bcb0` (`docs/playtests/keel_deck_fit/` oracle atop `c91559ef1c7d29367ad0064d3cd1bf9396abd9c8`) |
| **Authored reference** | `Art/blender/build_keel_shell_kit.py:457–470` (`build_floor_plate`), `Art/Export/palette.json`, `Art/Export/MapKit/SM_SB_Kit_KeelShell_FloorPlate.fbx`, `Art/Export/MapKit/SM_H_FloorMetal.fbx` |
| **Fit reference** | `docs/playtests/keel_deck_fit/keel_deck_fit_manifest.json` (`7×10` mirrored approach slabs, `140` tiles, `+0.6 cm` lift) |
| **Live product edits** | **None** (`Source/`, `Art/`, `Design/`, `Content/`, `Config/`, `docs/COORDINATION.md`, and `docs/playtests/keel_deck_fit/` untouched) |

---

## 2. Exact Source Triangle Cost Comparison (Parsed FBX 7400 vs Exported OBJ)

All counts below are parsed directly from the actual binary FBX 7400 `PolygonVertexIndex` records and the exported triangulated OBJ mesh (`SM_SB_Kit_KeelShell_FloorPlate_Lite.obj`).

| Mesh / Variant | `M_ShellGrate` / Base | `M_ShellHull` / Plates | `M_ShellSteel` / Treads | Tris / Tile | Verts | Closed Pieces | 140 Tiles (`7×10` Mirrored) | Delta vs Fallback (140 Tiles) |
|---|---:|---:|---:|---:|---:|---:|---:|---:|
| **`SM_H_FloorMetal.fbx`** *(existing fallback)* | `12` (`M_HullFrame`) | `176` (`M_HullDeck`) | `0` | **`188`** | `104` | `5` | `26,320` | `0` (baseline) |
| **`SM_SB_Kit_KeelShell_FloorPlate.fbx`** *(existing shell kit)* | `12` | `3,456` (`4 × 864`) | `704` (`16 × 44`) | **`4,172`** | `2,128` | `21` | `584,080` | `+557,760` *(exp. `3c51b02`)* |
| **`SM_SB_Kit_KeelShell_FloorPlate_Lite.obj`** *(offline prototype)* | **`12`** | **`176`** (`4 × 44`) | **`320`** (`16 × 20`) | **`508`** | **`296`** | **`21`** | **`71,120`** | **`+44,800`** *(`-91.97%` of delta)* |

* **Per-tile budget (`<= 800`):** **`508` tris** (`292` tris / `36.5%` headroom below cap; **`-3,664` tris / `-87.82%` / `8.21×` lighter** than original `SM_SB_Kit_KeelShell_FloorPlate.fbx`).
* **140-tile mirrored approach decks:** **`512,960` fewer source triangles** than original `FloorPlate` (`584,080 → 71,120`).
* **Caveat:** Source triangle count is **not** proof of Unreal Engine, Nanite, Lumen, GPU, or FPS cost.

---

## 3. Preserved Geometric, Material & Fit Contract

Verified independently on the exported `SM_SB_Kit_KeelShell_FloorPlate_Lite.obj` + `.mtl`:

* **Footprint & Z envelope:** Exact `400.0 × 400.0 cm` square (`X ∈ [-200.0, +200.0]`, `Y ∈ [-200.0, +200.0]`), `Z ∈ [-16.0, +0.8] cm`.
* **Four chamfered subplates (`M_ShellHull`):** Exact `192 × 192 cm` quadrants (`[-196, -4]` / `[4, 196]`) with `22.0 cm` 45° corner chamfers (`chamfer_rect(s0, s1, t0, t1, 22)`), `8.0 cm` nominal seam troughs, `Z ∈ [-2.0, 0.0] cm`, and planar `0.8 × 0.6 cm` top rim bevels (`44` tris/plate).
* **All 16 raised tread strips (`M_ShellSteel`):** Exact `150.0 × 6.0 × 0.8 cm` footprints centered at `X = ±100.0 cm`, `Y = ±36, ±76, ±116, ±156 cm` (`build_keel_shell_kit.py:466–469`), `Z ∈ [0.0, +0.8] cm`, with vertical `0.0..0.6 cm` skirts and 45° `0.2 × 0.2 cm` top bevels (`20` tris/strip).
* **Base slab (`M_ShellGrate`):** Exact `400.0 × 400.0 × 14.0 cm` box, `Z ∈ [-16.0, -2.0] cm` (`12` tris).
* **Topology, normals, UVs:** `21` closed watertight 2-manifold pieces (`0` open boundary edges, `0` non-manifold edges), strictly positive signed volume on every piece (`outward CCW`), `0` zero-area triangles (minimum triangle area `0.79196 cm²`), finite unit outward normals (`min dot = 1.0`), world-scale box-projected UV0 (`1 UV = 400 cm`, `[-0.5, +0.5]`, minimum UV triangle area `3.5e-06`), exact `D2` mirror symmetry (`x → -x`, `y → -y`).
* **Material separation & palette parity:** Three distinct materials (`M_ShellGrate`, `M_ShellHull`, `M_ShellSteel`) matching `Art/Export/palette.json` metallic/roughness/albedo values (`ShellGrate` `M=0.80/R=0.45`, `ShellHull` `M=0.90/R=0.22`, `ShellSteel` `M=1.00/R=0.34`).
* **`7×10` mirrored approach-deck fit (`4600100` oracle):** Scaled tile `371.428571 × 400.0 cm` (`Scale=(13/14, 1, 1)` at `Yaw=0°` or `(1, 13/14, 1)` at `Yaw=90°`), `2600 × 4000 cm` per slab (`0.0 cm` gap/overlap/overhang/symmetry error). Under `+0.6 cm` lift (`Z_pivot = 350.6 cm` atop `Z = 350.0 cm` collision): base top `348.6 cm` (`-1.4 cm`, buried), subplate top `350.6 cm` (`+0.6 cm`, clears collision), tread top `351.4 cm` (**`+1.4 cm <= 1.4 cm` budget**, `+1.6 cm` clear of portal sill `353.0 cm`, `+2.1 cm` clear of cyan `sillglow` `353.5 cm`).

---

## 4. Documented Silhouette & Bevel Tradeoff

1. **Subplates (`3,456 → 176` tris, `-94.9%`):**
   * *Original (`build_keel_shell_kit.py:463–464`):* 2-segment `0.8 cm` bevel on all 24 edges + Catmull-Clark level-1 subdivision (`864` tris/plate). Catmull-Clark pulls the outer perimeter inward slightly (`4.016..195.984 cm`) and gently pillows the top face (`Z = -0.013..-0.136 cm`), giving softly rolling highlights across the seam rim.
   * *Prototype (`44` tris/plate):* Replaces Catmull-Clark with a single planar `0.8 × 0.6 cm` (`36.9°`) top bevel rising from `Z_local = -0.6 cm` (the exact `Z_world = 350.0 cm` collision plane under `+0.6 cm` lift) to a dead-flat `Z_local = 0.0 cm` top cap, with a straight vertical skirt buried below collision (`-2.0..-0.6 cm`).
   * *Expected visual impact:* Identical 400 cm footprint, 22 cm corner chamfers, and 8 cm seam troughs from gameplay height, but close-up seam highlights on glossy `ShellHull` (`Roughness = 0.22`) will read as a sharper, narrower specular line than the original's softly rounded armour roll-off. The flat `Z = 0.0` top cap also eliminates the tiny Catmull-Clark pillow sag under tread strips.
2. **Tread strips (`704 → 320` tris, `-54.5%`):**
   * *Original (`build_keel_shell_kit.py:469`):* Full 12-edge `0.2 cm` bevel (`44` tris/strip), including bottom-edge bevels (`Z = 0.0..0.2 cm`) and 8 corner miter triangles.
   * *Prototype (`20` tris/strip):* Preserves the exact `Z = 0.6..0.8 cm` 45° top bevel (`0.2 × 0.2 cm` inset to `149.6 × 5.6 cm`) so top-edge grazing highlights match the original silhouette, while omitting the hidden bottom-edge bevel (`Z = 0.0..0.2 cm`) and corner miters.
   * *Expected visual impact:* Virtually indistinguishable from standing eye height (`170 cm`), with slightly crisper 90° vertical-to-plate seat junctions at extreme ground-level macro inspection.

---

## 5. Automated Red/Green Controls & Preview Inspection

`test_keel_tread_lite.py` executes **21** automated checks (`7` green + `14` red negative-mutation controls) directly against the exported files on disk:

* **Green controls (`7`):** Full OBJ+MTL invariant check, exact bounds/materials/normals/UVs, `7×10` mirrored fit & `+0.6 cm → +1.4 cm` lift clearance, binary FBX 7400 ground-truth counts (`188` vs `4,172` vs `508`), byte-identical deterministic replay across independent temp directories, SVG XML well-formedness + PNG header/dimensions (`1600×1120`), and CLI `--check-obj` exit `0`.
* **Red controls (`14`):** Missing tread strip (`TREAD_COUNT`/`MISSING_TREAD`/`SYMMETRY`), raised tread height `+1.0 cm → +1.6 cm` after lift (`Z_BOUNDS`/`TREAD_HEIGHT_BUDGET`), wrong base depth (`Z_BOUNDS`/`BASE_GEOMETRY`), exceeded triangle budget (`TRI_BUDGET` at both `808 > 800` and `--budget 500`), wrong XY footprint (`XY_FOOTPRINT`), inverted piece winding (`WINDING`/`INVALID_NORMAL`), open non-watertight piece (`NOT_CLOSED`), zero-area face (`ZERO_AREA_FACE`), `NaN` vertex (`NON_FINITE`), degenerate UV (`INVALID_UV`), collapsed material separation (`MATERIAL_SEPARATION`), broken `D2` symmetry (`SYMMETRY`/`TREAD_GEOMETRY`), missing 22 cm corner chamfer (`CHAMFER_GEOMETRY`), and non-zero (`exit 1`) subprocess CLI checks for missing strip, wrong height, and over-budget.
* **Visual inspection:** `keel_tread_lite_comparison.png` was visually inspected; an initial pass caught an overflowing lower isometric wireframe, label overlap in Panel 3, X-end bevel vertices creating concave notches in Panel 5's original tread YZ slice, and 3 missing bitmap-font glyphs (`&`, `;`, `*`). All issues were fixed and re-verified clean on the final rendered PNG.

---

## 6. Exact Replay & Verification Commands

```bash
# 1. Regenerate OBJ, MTL, JSON report, SVG, and PNG and verify all invariants (exit 0)
PYTHONDONTWRITEBYTECODE=1 python3 docs/playtests/keel_tread_lite/keel_tread_lite_gen.py --generate --verify

# 2. Independently validate the exported OBJ+MTL mesh (exit 0)
PYTHONDONTWRITEBYTECODE=1 python3 docs/playtests/keel_tread_lite/keel_tread_lite_gen.py --check-obj docs/playtests/keel_tread_lite/SM_SB_Kit_KeelShell_FloorPlate_Lite.obj

# 3. Run all 21 automated green + red negative-mutation controls (exit 0, 21/21 OK)
PYTHONDONTWRITEBYTECODE=1 python3 docs/playtests/keel_tread_lite/test_keel_tread_lite.py
```

---

## 7. Deliverables & SHA-256 Checksums

| File | Size | SHA-256 |
|---|---:|---|
| `docs/playtests/keel_tread_lite/keel_tread_lite_gen.py` | 89,081 B | `a57d55476765e9a80e020108ca10171a7385051b959e1f7ffdcf813faa9deb81` |
| `docs/playtests/keel_tread_lite/test_keel_tread_lite.py` | 16,382 B | `61e3e4144fa524397983947a04dfc27ee816e39dbc9de787656106ea64fd627e` |
| `docs/playtests/keel_tread_lite/SM_SB_Kit_KeelShell_FloorPlate_Lite.obj` | 33,948 B | `12ca11d1d74fb36d7e17cedf7179f0aa6f36c9cb952dd70ecdfabc30fc59126f` |
| `docs/playtests/keel_tread_lite/SM_SB_Kit_KeelShell_FloorPlate_Lite.mtl` | 1,142 B | `f7f5dd7c4c4099714984804436981c2a93dcaa49cb24421ad7a9fbb84cdbd0e8` |
| `docs/playtests/keel_tread_lite/keel_tread_lite_report.json` | 20,235 B | `7f29e2c730cb7c651545a065cc601ed03e090b41c47d940f1ae250a8b0ee6887` |
| `docs/playtests/keel_tread_lite/keel_tread_lite_comparison.svg` | 261,777 B | `df600388f8362415363bb8a27c0e43918f4f4be60bdfa9b4eacda7b27762dbd7` |
| `docs/playtests/keel_tread_lite/keel_tread_lite_comparison.png` | 81,965 B | `11f72c7c82ba4513544894f7cc74af2b0cfcf25336173a6ddd8b97f962b62142` |

---

## 8. Explicit Limitations (Preserved Gates)

1. **Offline WSL only:** No Unreal Engine compile, FBX import, Nanite cluster inspection, Lumen glossy-reflection profiling (`ShellHull` `Roughness = 0.22` across `2,080 m²`), Blender render, or GPU/FPS measurement was run.
2. **No FPS claims:** Cutting source triangles by `-87.82%` (`4,172 → 508` tris/tile; `-512,960` across 140 tiles) removes pre-Nanite geometry bloat, but runtime frametime impact (especially glossy Lumen reflections vs matte fallback) can only be established by an authorized desktop UE QA A/B run.
3. **Not a live asset swap:** `Art/Export/MapKit/SM_SB_Kit_KeelShell_FloorPlate.fbx`, `SM_H_FloorMetal.fbx`, and all engine code/defaults remain untouched. Any future adoption requires independent QA inspection (`t_b30268b4`) and explicit lead/user approval before authoring a Blender/UE FBX candidate.
