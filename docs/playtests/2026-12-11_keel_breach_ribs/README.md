# Keel Breach Rib Bay — Blender Modeling, Lighting & Unreal QA Handoff (2026-12-11)

**Branch:** `night/keel-visuals` (built directly atop `c6e00098` *"Keel canopy lighting and material depth pass"*, which remains intact)  
**Task:** `t_72bd7511` (`shieldbreak-visuals`) → Downstream QA verification: `t_023aee35` (`shieldbreak-qa`)  
**Editable Master Scene:** `Art/blender/keel_breach_rib_bay.blend` (reproducible via `Art/blender/build_keel_breach_rib_bay.py`)  
**Exported Unreal Kit FBXs:** `Art/Export/MapKit/SM_SB_Kit_KeelShell_TornRib.fbx`, `Art/Export/MapKit/SM_SB_Kit_KeelShell_CatwalkTruss.fbx`

---

## 1. Visual Goal & Legacy Root Cause

In the 2026-12-08 desktop run (`docs/playtests/2026-12-08_keel_canopy_ribs/`), hero view `22_hero_ribs` showed an unreadable black mass and the Breach's torn ribs + catwalk underside lacked material depth and silhouette detail from floor level.

Two root causes were identified and fixed:

1. **Camera occlusion root cause:** Legacy `22_hero_ribs` in `Source/Shieldbreak/Test/ShieldbreakSelfTest.cpp` (`(-2000, 2300, 250) → (0, 2700, 1250)`) was placed **25 cm inside** the western Breach `TallColumn_400x300x1500` shell (`X -2025..-1575, Y 2275..2625, Z 0..1500`), literally shooting from inside a solid column.
2. **Silhouette, bevel, and fixture-light deficit:** The previous `TornRib` (2.9k tris) and `CatwalkTruss` (1.8k tris) had un-beveled primitive edges, flat `M_SB_Surface` hull shading, and no recessed luminaire fixtures seated in the ribs or catwalk fascia.

---

## 2. Material & Lighting References

### Project-Internal Art Direction & Precedents
- **`docs/ART_DIRECTION.md` & `docs/VISUAL_QUALITY_TARGET.md`:** Covenant/deep-space alloy interior identity — deep plum-violet structural hull (`#1A0B2A`–`#241138`), cooler titanium-slate machined steel (`#2C2538`), dark anthracite grated recesses, high-contrast directional grazing light, and readable silhouettes for fast FPS target acquisition.
- **`docs/KEEL_SHELL_KIT.md` (Keel Light Language, 2026-12-07):** Every light must sit inside a visible structural fixture; nothing floats. Warm white (`M_ShellLamp`, `1.0 / 0.86 / 0.68`, ~3400K) is used for linear architectural strips; single cool blue (`M_ShellGlowBlue`) for structural edge veins; warm amber (`M_ShellGlowAmber`) strictly for exposed machinery/cores.
- **`docs/playtests/2026-11-25_keel_shell/keel_shell_corridor.jpg` & `docs/playtests/2026-12-08_keel_canopy_ribs/README.md`:** Target specular wrap on curved ribs, controlled manual exposure (avoiding blown-out emissives), and clean dark-recess framing.
- **Commit `c6e00098` (`CommandCanopy` depth pass):** Precedent for upgrading flat `M_SB_Surface` shell slots on hero pieces to Keel's world-projected triplanar brushed metallic relief (`MI_SB_KeelFrame` / `MI_SB_KeelPlate`) with an opt-out CLI switch for A/B FPS verification.

### PBR Material & Architectural Lighting Engineering References
- **Brushed Anodized Hull Alloy & Machined Titanium Steel:** Physical metallic reflectance (`Metallic = 0.88–0.94`) with anisotropic brushed micro-grain (`Roughness 0.21–0.50`, `Anisotropic = 0.45–0.55` in Cycles; world-space triplanar `ReliefDepth 0.0020–0.0022`, `TileSize 140–170 cm` in Unreal) plus crevice AO darkening and chamfered edge specular catch (`Bevel` geometry + `Pointiness` edge wear in Cycles) so dark structural forms read by edge highlights rather than ambient grey lift.
- **Baffled Linear Luminaire Glare Control (IESNA / CIBSE Indirect Cove Principle):** Setting `M_ShellLamp` diffusers deeply into recessed housings with transverse louvers (`7` baffles along each `TornRib`'s `-Y` floor-facing trough; `50 cm` baffles along `CatwalkTruss`'s south fascia cove) hides raw emissive faces at shallow grazing angles while projecting warm downward pools onto adjacent beveled ribs and the Breach floor.
- **Three-Temperature Color Separation:** Cool celestial fill through the north panoramic Breach window (`~7500K` starlight/atmospheric bounce) contrasts against warm-white structural baffled luminaires (`~3400K`) and localized sheared-core machinery amber (`~2200K`), naturally separating foreground architecture, hero torn ribs, and background space vista without flat purple wash.

---

## 3. Exported Hero FBXs & Editable `.blend` Specification

All geometry is original hard-surface modeling authored in `Art/blender/build_keel_depth.py` using Keel's exact export pipeline (`sb_kit.export_fbx()`, `1 BU = 1 cm`, Unreal Y-mirror convention, single mesh per asset, `UVMap` verified, exact `M_Shell*` slot names).

| Asset / File | Triangles | Local Bounds (cm, Unreal scale) | Placement & Gameplay Clearance | Material Slots | Headless Verification |
| --- | ---: | --- | --- | --- | --- |
| `Art/Export/MapKit/SM_SB_Kit_KeelShell_TornRib.fbx` | 29,988 | `X -73.5..73.5`<br>`Y -90.0..90.0`<br>`Z -491.0..5.3` | 5× at `X = {-28, -13, 0, 13, 28} m`, `Y = 26 m`, `Z = 15 m`, scale `1.6×`. Lowest tip at **`Z = 714.4 cm` (`7.14 m`)** above floor (`>5 m` clear of jumps). | `M_ShellSteel`, `M_ShellGrate`, `M_ShellPlate`, `M_ShellHull`, `M_ShellGlowBlue`, `M_ShellLamp`, `M_ShellGlowAmber` | Blender 5.3 FBX 7400 round-trip PASS (`UVMap` OK, signed volume `+6.5199 m³`, outward normals) |
| `Art/Export/MapKit/SM_SB_Kit_KeelShell_CatwalkTruss.fbx` | 10,672 | `X -200.0..200.0`<br>`Y -227.0..227.0`<br>`Z -87.0..-1.0` | 16× at `X = -30..30 m` (4 m step, exact 400 cm X tiling), `Y = 33.5 m`, `Z = 610 cm`. Underside headroom **`523.0 cm` (`5.23 m`)**. | `M_ShellGrate`, `M_ShellHull`, `M_ShellSteel`, `M_ShellPlate`, `M_ShellGlowBlue`, `M_ShellLamp` | Blender 5.3 FBX 7400 round-trip PASS (`UVMap` OK, signed volume `+2.9618 m³`, outward normals) |
| `Art/blender/keel_breach_rib_bay.blend` | Master scene (4.5 MB, `1 BU = 1 m`) | Full Breach bay (`X -39..39 m`, `Y 19..37 m`, `Z 0..15 m`) | Imports real exported `SM_SB_Kit_KeelShell_*.fbx` meshes into 6 clean collections (`01_Hero_Breach_Ribs` .. `06_Cameras`). | 10 procedural AgX Cycles materials (`M_Shell*` + planet/space vista) | Blender 5.3 `--background` reopen PASS (`BLEND_OPEN_OK`, `ribs=5, catwalk_trusses=16, cameras=6`) |

### Key Hero Craftsmanship Upgrades
- **`TornRib` (29,988 tris):** Stepped octagonal ceiling anchor collar with 4 diagonal tension gussets; swept chamfered-octagonal structural spine with stepped diagonal shear fracture; twin steel flange rails with recessed `M_ShellGlowBlue` veins; 5 transverse stiffening yoke collars with bolt bosses; overlapping beveled armor cheeks; deeply recessed floor-facing `-Y` baffled warm luminaire trough (7 transverse louvers); peeled tear shards; dark internal bulkhead; containment collars around a multi-tube `M_ShellGlowAmber` core; and 4 curved sagging conduit cables with steel crimp ferrules.
- **`CatwalkTruss` (10,672 tris):** Multi-tiered chamfered box-girder fascia rails; recessed Warren truss pockets; beveled armor shrouds; recessed baffled warm-white `M_ShellLamp` luminaire coves (50 cm louvers); thin upper `M_ShellGlowBlue` structural veins; sculpted transverse yoke ribs; and slatted sub-deck service conduits.

---

## 4. Matched Reproducible Renders & Camera Table

All five renders below were rendered at **1600×900, 112 samples, Cycles OptiX GPU (RTX 2080 Ti), AgX Medium-High Contrast** directly from `Art/blender/keel_breach_rib_bay.blend` and visually verified via image inspection.

| Render File | Blender Camera (`keel_breach_rib_bay.blend`) | Matched Unreal View (`ShieldbreakSelfTest.cpp`) | Camera Position (Unreal cm / Blender m) | Look Target (Unreal cm / Blender m) | Purpose & Verification Result |
| --- | --- | --- | --- | --- | --- |
| `breach_01_view22_floor.jpg` | `Cam_View22_Floor_Matched` (26 mm) | **`22_hero_ribs`** *(updated)* | `(-580, 2400, 180)` cm / `(-5.80, 24.00, 1.80)` m | `(1250, 2920, 880)` cm / `(12.50, 29.20, 8.80)` m | **PASS.** Unobstructed floor-level hero shot replacing occluded legacy `(-2000, 2300, 250)`. Crisp `TornRib` silhouettes, `CatwalkTruss` underside, warm baffled luminaires, brushed metal speculars. |
| `breach_02_bridge_catwalk.jpg` | `Cam_Bridge_Catwalk` (24 mm) | **`30_hero_breach_bridge`** *(new)* | `(-3350, 3200, 810)` cm / `(-33.50, 32.00, 8.10)` m | `(600, 2720, 840)` cm / `(6.00, 27.20, 8.40)` m | **PASS.** Elevated Breach catwalk-bridge vista showing deck, north panoramic window + atmospheric planet, tall columns, and receding row of 5 `TornRib` bays. |
| `breach_03_view11_matched.jpg` | `Cam_View11_Breach_Matched` (24 mm) | **`11_hero_breach`** *(existing)* | `(-700, 2500, 820)` cm / `(-7.00, 25.00, 8.20)` m | `(1200, 3600, 1050)` cm / `(12.00, 36.00, 10.50)` m | **PASS.** Exact 1:1 coordinate match to Unreal's existing `11_hero_breach` hero camera looking across the torn ribs toward the panoramic window. |
| `breach_04_overhead_routing.jpg` | `Cam_Overhead_Routing` (23.5 mm) | `2_top` *(reference)* | `(0, 1350, 5600)` cm / `(0.00, 13.50, 56.00)` m | `(0, 2800, 300)` cm / `(0.00, 28.00, 3.00)` m | **PASS.** Ceiling/lintel cutaway confirming all 5 `TornRib` bays, full catwalk span, 4 tall columns, central low cover, ramps, and open door portals. |
| `breach_05_hero_closeup.jpg` | `Cam_Hero_Closeup` (18 mm) | *(Blender detail study)* | `(-560, 2180, 740)` cm / `(-5.60, 21.80, 7.40)` m | `(0, 2760, 1010)` cm / `(0.00, 27.60, 10.10)` m | **PASS.** Close-up inspection of central `TornRib` yoke collars, baffled warm luminaire trough, sheared amber core, dangling conduits, ceiling anchor collar, and `CatwalkTruss` fascia. |

> **Coordinate Chirality Note:** `keel_breach_rib_bay.blend` places every Unreal `(X, Y, Z)` point at `(X*0.01, Y*0.01, Z*0.01)` in Blender metres so artists can inspect exact numerical coordinates 1:1 and verify every occlusion distance identically. Because Blender is right-handed Z-up and Unreal is left-handed Z-up, horizontal left/right screen chirality mirrors between Cycles renders and Unreal captures while all distances, heights, clearances, and line-of-sight intersections remain strictly identical.

---

## 5. Gameplay, Collision & Clearance Preservation

Verified programmatically against `Design/maps/shieldbreak_maps.py`:
- `door_clearance(keel())`: **0 issues** (`109` blocks, `22` ramps, `18` doors — `Design/` and `Source/Shieldbreak/Game/ShieldbreakMapsData.cpp` are 100% untouched).
- `TornRib` minimum Z: **`714.4 cm` (`7.14 m`)** above Breach floor (`Z = 0`), visual-only (`NoCollision`), strictly clear of all jumps and sightlines.
- `CatwalkTruss` minimum Z: **`523.0 cm` (`5.23 m`)** headroom under the `Z = 650 cm` catwalk deck, visual-only (`NoCollision`).
- Both new/updated Unreal cameras (`22_hero_ribs` and `30_hero_breach_bridge`) verified strictly clear (`>30 cm` margin) of all 109 gameplay blocks and column shells.

---

## 6. Turnkey Unreal Import, Build, Capture & FPS Runbook (`shieldbreak-qa` / `t_023aee35`)

> **Verification boundary:** Per role boundaries, Unreal Editor was **not** launched in this pass. Headless Blender FBX export, FBX round-trip, `.blend` reopen, 5 Cycles renders, and Python clearance checks are verified; Unreal import, C++ compile, Unreal shots, and FPS measurements below are ready for QA execution on desktop.

### Runtime Flags Added in `ShieldbreakArena.cpp`
- **Default (enabled):** Applies brushed-metal triplanar MIDs (`MI_SB_KeelFrame` / `MI_SB_KeelPlate`) to `TornRib` and `CatwalkTruss` hull/steel slots + spawns 15 lightweight unshadowed fixture-aligned practical lights (5 `CatwalkTruss` south-cove tube lights, 5 `TornRib` baffled-trough spots, 5 `TornRib` amber core point lights).
- **`-SBNoKeelBreachRibDepth`:** Disables ONLY this pass's Breach brushed-metal MIDs and 15 Breach practical lights (keeps `c6e0009` `CommandCanopy` and all other Keel depth passes enabled) for clean isolated A/B visual + FPS benchmarking.
- **`-SBKeelBreachRibCd=<float>`:** Optional candela override for Breach practical lights (defaults to `SBKeelDepthLightCd`, `30.0 cd`).
- **`-SBNoKeelCanopyDepth`:** Existing `c6e0009` toggle remains intact and independent.

### Exact Desktop QA Commands (Run from Repo Root)
1. **Re-import upgraded Breach hero FBXs (enables Nanite on `TornRib` & `CatwalkTruss`):**
   ```bat
   Tools\ImportKeelShell.bat
   ```
   Verify `0` import errors and that `SM_SB_Kit_KeelShell_TornRib` (29,988 tris) and `SM_SB_Kit_KeelShell_CatwalkTruss` (10,672 tris) bind their `MI_SB_Shell*` slots cleanly.
2. **Compile C++ (`c6e0009` + this commit):**
   ```bat
   Tools\BuildEditor.bat
   ```
   Confirm zero compile errors in `ShieldbreakArena.cpp` and `ShieldbreakSelfTest.cpp`.
3. **Capture matched hero views & default Fixed-View FPS (20 s):**
   ```bat
   Tools\KeelShellShots.bat
   ```
   Inspect `22_hero_ribs`, `30_hero_breach_bridge`, `11_hero_breach`, `21_hero_canopy`, and `2_top` against `breach_01..04_*.jpg` in this directory.
4. **A/B FPS & visual comparison (isolate Breach rib bay depth pass):**
   - Run Keel fixed-view FPS (20 s) with **default flags** (both `CommandCanopy` and `BreachRib` depth ON).
   - Run Keel fixed-view FPS (20 s) with **`-SBNoKeelBreachRibDepth`** (isolates the 15 unshadowed practicals + brushed-metal MIDs; expected delta ~0–2 FPS within run noise since all 15 lights have `SetCastShadows(false)` and Nanite handles the extra triangles).
   - Optionally capture `-SBNoKeelDepth` baseline to compare total depth-pass delta against the 2026-12-08 run (`88.2` vs `83.1` FPS).
5. **Re-render Blender scenes anytime (optional):**
   ```powershell
   blender.exe --background --python-exit-code 1 --python Art\blender\build_keel_depth.py -- --only=CatwalkTruss,TornRib
   blender.exe --background --python-exit-code 1 --python Art\blender\build_keel_breach_rib_bay.py -- --render --samples=96
   ```

---

## 7. Perf-Cost Reduction Pass (`t_baca4177`, branch `wt/t_baca4177`, 2026-12-11)

QA (`t_edb4e592`) measured a repeatable **5.51–6.45 FPS** regression on `c19d182` versus `c6e0009` across three alternating four-bot Keel Slayer pairs (`[147.94, 141.49]`, `[147.92, 142.41]`, `[147.23, 141.39]` FPS; mean `+0.284 ms` FrameTime, `+0.288 ms` RenderThreadTime, `+0.260 ms` GPUTime), while View 11 visual quality (`segmented torn ribs`, `open catwalk truss`, `pickup readability`) improved.

### Hypothesized Cost Drivers (from `c6e0009` vs `c19d182` Unreal CSV Profiler Traces)
*Note: The drivers below are observed in the `c6e0009` vs `c19d182` QA CSVs; actual runtime FPS recovery of the revised candidate is **hypothesized and unproved until QA (`t_78c631f8`) runs Unreal**.*

1. **Primary — 15 unculled `Movable` Breach practical lights (`Keel depth: 36 -> 51 lamps`):**
   - `LightCount/All`, `LightCount/Batched`, and `DrawCall/Lights` jumped `55 -> 70` (`+15` in Bots=0 and Bots=4 P1/P2; `55 -> 69` in P3); `RDGCount/Passes` jumped `+15` (Bots=0) and `+16.7` avg (Bots=4); `Exclusive/RenderThread/RenderLighting` increased `+0.105 ms` (Bots=0: `0.857 -> 0.962 ms`) and `+0.091 ms` avg (Bots=4: `0.884 -> 0.975 ms`); `Exclusive/AllWorkers/RenderLighting` increased `+0.043 ms`.
   - Under `c19d182 -SBNoKeelBreachRibDepth`, `LightCount/All` returned to `55`, `DrawCall/Lights` to `55`, and `RenderThread/RenderLighting` dropped back to `0.853 ms`.
   - None of the 15 lights had `MaxDrawDistance`, all kept default `bAffectTranslucentLighting=true`, and 5 were `SourceLength=1000 cm` tube lights (`Radius=850`) plus 5 wide `Radius=1150` spots overlapping across the Breach (and producing unwanted white specular glare hotspots in Unreal View 11 / 22 / 30).
2. **Secondary — 4 per-component dynamic triplanar `M_SB_KeelHull` MIDs on `TornRib` and `CatwalkTruss`:**
   - Overriding slots with 4 dynamic `MI_SB_KeelFrame` / `MI_SB_KeelPlate` instances (3 triplanar texture taps + custom HLSL surface-gradient normal per pixel) added 4 dynamic MIDs / Nanite material bins where all other Keel shell pieces share static `MI_SB_ShellHull` / `MI_SB_ShellSteel` (0 texture taps).
3. **Secondary — 7.43× instanced triangle bloat (`43,160 -> 320,692` tris):**
   - `kit.soft(levels=1)` Catmull-Clark subdivision and multi-segment bevels on small/recessed parts inflated `TornRib` (`2,872 -> 29,988` tris) and `CatwalkTruss` (`1,800 -> 10,672` tris).

### Exact Changed Counts (`c6e0009` vs `c19d182` vs Revised Candidate)

| Metric | `c6e0009` (Base) | `c19d182` (Prior) | Revised Candidate (`t_baca4177`) | Delta vs `c19d182` |
| --- | ---: | ---: | ---: | ---: |
| `TornRib` tris / mesh (5× placed) | 2,872 (14,360) | 29,988 (149,940) | **6,360 (31,800)** | **-78.8%** (-118,140 inst.) |
| `CatwalkTruss` tris / mesh (16× placed) | 1,800 (28,800) | 10,672 (170,752) | **2,212 (35,392)** | **-79.3%** (-135,360 inst.) |
| Combined Breach instanced tris | 43,160 | 320,692 | **67,192** | **-79.0%** (-253,500 tris) |
| `TornRib.fbx` / `CatwalkTruss.fbx` bytes | 92,780 / 57,020 | 825,900 / 225,244 | **206,620 / 62,940** | **-75.0% / -72.1%** |
| Breach dynamic `M_SB_KeelHull` MIDs | 0 | 4 | **0** (shared static `MI_SB_Shell*`) | **-4** (parity w/ `c6e0009`) |
| Keel depth lamps (`BuildKeelDepth`) | 36 | 51 | **36** (0 extra Breach lights) | **-15** (parity w/ `c6e0009`) |
| Total Keel scene lights (`LightCount/All`) | 55 | 70 | **55** (expected) | **-15** (parity w/ `c6e0009`) |
| `ShieldbreakSelfTest.cpp` / `Config/` / `CommandCanopy` | — | — | **Untouched** | 0 edits |

### Local Offline Verification Results (No Unreal Launched)
- **Blender 5.3 selective FBX export (`--only=TornRib,CatwalkTruss`):** Exit 0; `Art/Export/palette.json` untouched; `keel_depth_report.txt` updated for `CatwalkTruss` (`2212`) and `TornRib` (`6360`) only.
- **FBX 7400 round-trip check:**
  - `SM_SB_Kit_KeelShell_CatwalkTruss.fbx`: `PASS` — `2,212 tris`, `1,268 verts`, `62,940 B`, bounds `X -200.0..200.0, Y -227.0..227.0, Z -87.0..-1.0 cm` (headroom `523.0 cm`), `UVMap`, exact 6 `M_Shell*` slots, signed volume `+6.4829 m³`, `0` NaN, `0` degenerate tris.
  - `SM_SB_Kit_KeelShell_TornRib.fbx`: `PASS` — `6,360 tris`, `3,336 verts`, `206,620 B`, bounds `X -73.6..73.6, Y -90.0..90.0, Z -491.0..5.5 cm` (1.6× lowest tip `714.4 cm`), `UVMap`, exact 7 `M_Shell*` slots, signed volume `+2.9445 m³`, `0` NaN.
- **Editable master `.blend` & visual inspection:** Rebuilt `Art/blender/keel_breach_rib_bay.blend` (`4,104,793 B`), verified headless reopen (`BLEND_OPEN_OK: ribs=5, catwalk_trusses=16, cameras=6`), re-rendered all 5 matched 1600×900 OptiX Cycles views (`96` samples), and visually inspected `view11`, `view22`, and `closeup` — segmented torn ribs, 5 yoke collars, baffled luminaire troughs, peeled shards, multi-tube amber core, dangling conduits, and open Warren catwalk truss bays are preserved without faceting, inverted normals, or z-fighting.
- **Gameplay clearance & C++ diff:** `door_clearance(keel()) == 0` issues (`109` blocks, `22` ramps, `18` doors). `git diff c6e0009 -- Source/Shieldbreak/Game/ShieldbreakArena.cpp` contains zero functional code delta vs `c6e0009` (comments only). `ShieldbreakSelfTest.cpp`, `Config/DefaultEngine.ini`, `Design/`, and `CommandCanopy` are untouched.

### QA Verification Handoff (`t_78c631f8` / `shieldbreak-qa`)
1. Run `Tools\ImportKeelShell.bat` (confirm `SM_SB_Kit_KeelShell_TornRib` `6,360` tris and `SM_SB_Kit_KeelShell_CatwalkTruss` `2,212` tris import cleanly with Nanite on and 0 errors).
2. Run `Tools\BuildEditor.bat` (confirm clean compile).
3. Capture matched View 11 (`11_hero_breach`) + View 22 (`22_hero_ribs`) + View 30 (`30_hero_breach_bridge`) shots and compare silhouette, segmented ribs, open catwalk truss, and pickup readability against `c6e0009` and `c19d182`.
4. Run fixed View 11 zero-bot CSV benchmarks and repeated alternating four-bot Keel Slayer spawn CSV benchmarks comparing `c6e0009` vs this candidate SHA to verify whether `LightCount/All` returns to `55` and the four-bot FPS regression is closed.

