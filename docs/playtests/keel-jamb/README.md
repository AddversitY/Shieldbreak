# Keel Window-Wall Doors: Visual Jamb Encroachment Measurement (Offline)

**Task:** `t_0bb1c247` (`shieldbreak-visuals`, branch `visuals/keel-jamb`, base `c91559ef1c7d29367ad0064d3cd1bf9396abd9c8`)  
**Scope:** Docs-only offline geometry check of the four mirrored bridge window-wall doors (`X = ±3900`, `Y = ±1650`, `Z = 350..700 cm`) for the **base no-pack route** (default CLI flags, optional Fab Mechanic Base pack absent, `SM_SB_Kit_KeelShell_WallBay` and `SM_SB_Kit_KeelShell_Portal` present).  
**Status:** Offline modeled FBX triangle/slot check only. Zero art, generator, or C++ changes. Does **not** substitute for live walkthrough, views `26_hero_door_in` / `27_hero_door_out`, or native Unreal verification.

---

## 1. Executive Verdict & Recommendation

- **Visible vs solid opening (straight jamb, both faces):** Each solid window-wall door opening is **500.00 cm wide × 350.00 cm tall** (`Y_rel ∈ [-250, +250]`, `Z_local ∈ [0, 350]`, wall slab `60.00 cm` thick at `X_rel ∈ [-30, +30]`). In the base no-pack route, `AShieldbreakArena::BuildMapArt` places `SM_SB_Kit_KeelShell_Portal` (`NoCollision`) on **both** faces of each door at scale `(1, 1, 1)`. Actual FBX triangles narrow the clear visual opening at straight-jamb heights to:
  - **Standing torso (`Z_local = 100 cm`, world `Z = 450 cm`):** `M_ShellSteel` jamb **467.826 cm** (`16.087 cm`/side encroachment; `+0.087 cm` inward of generator's `234 cm` nominal half-width due to Catmull-Clark subsurf pull); `M_ShellGlowCyan` strip **462.000 cm** (`19.000 cm`/side encroachment).
  - **Standing eye height (`Z_local = 156 cm`, world `Z = 506 cm`, `92 + BaseEyeHeight 64`):** `M_ShellSteel` jamb **466.678 cm** (`16.661 cm`/side encroachment; `+0.661 cm` subsurf pull toward the `Z = 216` arch spring); `M_ShellGlowCyan` strip **462.000 cm** (`19.000 cm`/side encroachment); `M_ShellHull` surround **498.804 cm** (`0.598 cm`/side).
  - **Capsule top (`Z_local = 184 cm`, world `Z = 534 cm`):** `M_ShellSteel` jamb **465.454 cm** (`17.273 cm`/side); `M_ShellGlowCyan` **462.000 cm** (`19.000 cm`/side); `M_ShellHull` **497.518 cm** (`1.241 cm`/side).
- **Capsule path comparison (`R = 40 cm`, `HalfHeight = 92 cm`):**
  - **Center path (`y_rel = 0.0 cm`):** `210.0 cm` clear of solid wall, `193.91 cm` (torso) / `193.34 cm` (eye) clear of steel jamb, `191.00 cm` clear of cyan strip. **0 overlap.**
  - **Just-clear edge path (`y_rel = ±210.0 cm`, hugging solid wall at `±250.0 cm`):** `0.0 cm` solid penetration, **16.087–17.273 cm** lateral decorative overlap of the 40 cm capsule envelope into the non-colliding `M_ShellSteel` jamb (`x_rel ∈ [-55.974, +55.974]`) and **19.000 cm** overlap into the `M_ShellGlowCyan` strip (`x_rel ∈ [-52, -48]` and `[+48, +52]`) on both faces. However, the **first-person camera eye point** (`y_rel = ±210.0 cm, Z_local = 156.0 cm`) stays **21.000 cm clear** of the cyan strip and **23.339 cm clear** of the steel jamb.
  - **Outside-opening solid control (`y_rel = ±295.0 cm`):** Solidly blocked (`85.0 cm` penetration into the solid window-wall pier) and hits only `M_ShellHull`/`M_ShellPlate` surround (`0` straight-jamb/cyan hits).
  - **Missed-cowl controls (`x_rel ∈ [120, 200]` in room, or `y_rel = ±400 cm`):** `0` portal triangle hits.
  - **No-cowl control (`-SBNoKeelPortals` or `-SBNoKeelPacks`, Fab pack absent):** `0` portal instances, `0.000 cm` encroachment, visible opening = solid opening (`500.0 cm`).
- **Recommendation (no runtime change proposed):** **Do not modify art, generator, or C++.** The encroachment is strictly non-colliding decorative trim (`-7.6%` of the 500 cm opening width at cyan, `-6.7%` at eye-height steel), leaves `462 cm` of unobstructed doorway (`5.78×` the 80 cm capsule diameter), and keeps the first-person eye point `≥ 21.0 cm` clear even when pressed flush against the solid wall. A dedicated runtime fix is **not** merited without live visual evidence. Because existing hero cameras `26_hero_door_in` (`(-3850, 1650, 520) -> (-4600, 1650, 480)`) and `27_hero_door_out` (`(-4550, 1650, 520) -> (-3600, 1650, 480)`) sit on the doorway centerline (`y = 1650`, `Z_local = 170 cm`), only a low-priority visual check during an existing live Keel walk is warranted if third-person shoulder/weapon clipping while wall-hugging is ever observed.

---

## 2. Dimensioned Section Drawing & Reproducible Check

- **Original dimensioned section drawing (generated from actual FBX triangle slices):** [portal_jamb_section.svg](portal_jamb_section.svg)
- **Reproducible stdlib-only check script:** [check_portal_jamb_encroachment.py](check_portal_jamb_encroachment.py)
- **Structured metrics output:** [portal_jamb_metrics.json](portal_jamb_metrics.json)

Reproduce locally from repo root (`nice -n 19`, offline, zero dependencies beyond Python 3 stdlib):

```bash
nice -n 19 timeout 30 python3 docs/playtests/keel-jamb/check_portal_jamb_encroachment.py
```

---

## 3. Provenance, Evidence Classification & Source Anchors

| Source / Artifact | Classification | Verified Detail |
| --- | --- | --- |
| `Art/Export/MapKit/SM_SB_Kit_KeelShell_Portal.fbx` | **Local raw asset (verified)** | `559,196 B`, SHA256 `b87d619aa6686230184578d6c3440252fa658483e0755875da4769fb7a29dd38`, FBX binary v7400, `11,246` verts, `11,230` quads = `22,460` tris, 5 slots (`M_ShellHull`, `M_ShellPlate`, `M_ShellSteel`, `M_ShellGlowCyan`, `M_ShellGlowAmber`), raw bounds `(-339.841, -39.976, 0.000)..(339.841, 75.500, 469.929)` |
| `#63 MapArtImport.txt` + generated package | **Historical native UE import** | `22,460` tris, bounds `(-339.8, -40, 0)..(339.8, 75.5, 469.9)`; package SHA256 `c756d53283e3e37d03ef2d3445029f3e618d8563bf5511aeecf6a104c338e2a2` (not present in sparse WSL checkout; **loaded/imported is not proof of runtime placement**) |
| `Source/Shieldbreak/Game/ShieldbreakArena.cpp:103-107, 879-882, 1084-1244` | **Source anchor (verified)** | `KeelShellOn`, `BuildMapArt` gate (`!SBNoKeelPacks`), 4 window-wall `DoorFrames` at `X=±3900, Y=±1650, Z=350, Yaw=90`, both-faces `KeelShellPortal` placement (`Out * 30`, `scale (1,1,1)`, `NoCollision`), fallback to `SM_SB_Kit_AlienPortal_500x350` or Fab pack `SM_DOOR_FRAME_01_OUTSIDE` |
| `Design/maps/shieldbreak_maps.py:262-277` & `ShieldbreakMapsData.cpp:30-45` | **Source anchor (verified)** | Solid window-wall `wall_y(-2000, 2000, -3900, 350, 1500, [(-900,900,460,820), (-1900,-1400,350,700), (1400,1900,350,700)], sym=True)` with `t=60 cm`, `Layout.FloorZ = 0` |
| `Art/blender/build_keel_shell_kit.py:584-611` & `Art/blender/sb_kit.py:228-252` | **Source anchor (verified)** | Generator intent (`jamb = arch(234,216,334)` with `soft(..., bevel=2.0)`, `line = arch(231,215,331)` unsmoothed) and `export_fbx` Y-mirror + `flip_normals()` |
| `Source/Shieldbreak/Player/ShieldbreakCharacter.cpp:98-109, 189` | **Source anchor (verified)** | Capsule `R = 40 cm`, `HalfHeight = 92 cm` (`Z_local = 0..184 cm`), `BaseEyeHeight = 64 cm` (`FirstPersonCamera` at `+64 cm` above capsule center = `156 cm` above floor) |
| `Source/Shieldbreak/Test/ShieldbreakSelfTest.cpp:4155-4158` | **Source anchor (verified)** | `26_hero_door_in`: `(-3850, 1650, 520) -> (-4600, 1650, 480)`; `27_hero_door_out`: `(-4550, 1650, 520) -> (-3600, 1650, 480)` (centerline `Y=1650`, `Z_local=170 cm`) |
| This section analysis & SVG | **Modeled offline geometry** | Exact binary FBX triangle slicing under C++ `FTransform` math; no Unreal Engine or Blender execution |

---

## 4. Reflection, Handedness & Both-Faces Transform Audit

1. **FBX-to-Unreal axis and handedness cancellation:**
   - `Art/blender/sb_kit.py:238-247` sets `obj.scale.y = -1`, calls `obj.data.flip_normals()`, and exports with `axis_forward="-Y", axis_up="Z"`.
   - `SM_SB_Kit_KeelShell_Portal.fbx` records `GlobalSettings`: `UpAxis=(2,+1)`, `FrontAxis=(1,+1)`, `CoordAxis=(0,-1)` (`UnitScaleFactor=1.0`), and `Model` `Lcl Rotation=(180°, 0, 0)`, `Lcl Scaling=(-1, -1, -1)`.
   - Composing `M_fbx = R_x(180°) * S(-1,-1,-1) = diag(-1, +1, +1)` with Unreal legacy FBX import (`Interchange.FeatureFlags.Import.FBX 0`, `Tools/import_map_art.py:145`) `eMax` basis conversion `diag(-1, -1, +1)` and Unreal's right-to-left Y-flip `diag(+1, -1, +1)` yields the **exact identity `(+x, +y, +z)`** with positive net determinant `(-1)(+1)(-1) = +1`.
   - This is independently corroborated by historical native `#63 MapArtImport.txt` bounds `(-339.8, -40, 0)..(339.8, 75.5, 469.9)` matching raw FBX vertex bounds `(-339.841, -39.976, 0.000)..(339.841, 75.500, 469.929)` (no Y-inversion: `+Y` remains room-facing `+75.5 cm`, `-Y` remains wall-recess `-40.0 cm`).
   - All five closed material-slot submeshes have negative raw FBX signed volume (`-6.43e6` to `-320.0 cm³`) and the `+X` inner straight-jamb faces have raw normal `n_x = +0.9999` (`18` faces), confirming `flip_normals()` pre-compensates Unreal's mirror winding so imported inner jamb normals face `-X` into the doorway opening.
   - Left-right X-mirror vertex asymmetry across all `11,246` vertices is `≤ 0.0193 cm` (sub-millimeter Blender bevel/subsurf discretization).
2. **Exact both-faces transforms on the four mirrored window-wall doors (`ShieldbreakArena.cpp:1175-1203`):**
   - `DoorFrames` stores `FRotator(0, 90, 0)`, `FVector(±3900, ±1650, 350)`, `FrameScale(1.55, 1, 1)`.
   - `KeelShellPortal` ignores `FrameScale` (uses default scale `(1, 1, 1)` on line 1201) and computes `Across = RotateVector(Yaw=90, (0,1,0)) = (-1, 0, 0)`.
   - **`Side = -1.0`:** `Out = (+1, 0, 0)`, `Yaw = -90°` (`local +X -> world -Y`, `local +Y -> world +X`), origin `(X_door + 30, Y_door, 350)`. Local `Y ∈ [-40, +75.5]` maps to `X_rel ∈ [-10.0, +105.5]`.
   - **`Side = +1.0`:** `Out = (-1, 0, 0)`, `Yaw = +90°` (`local +X -> world +Y`, `local +Y -> world -X`), origin `(X_door - 30, Y_door, 350)`. Local `Y ∈ [-40, +75.5]` maps to `X_rel ∈ [-105.5, +10.0]`.
   - **Internal wall overlap:** Because the wall is `60 cm` thick (`X_rel ∈ [-30, +30]`) and each jamb extends `40 cm` behind its wall face (`Y_local = -39.974`), the two opposite cowls overlap by **`19.95 cm`** (`X_rel ∈ [-9.974, +9.974]`) inside the wall, creating one continuous decorative `M_ShellSteel` jamb sleeve from `X_rel = -55.974` to `+55.974` (`111.95 cm` deep), flanked by two `M_ShellGlowCyan` strips at `X_rel ∈ [-52, -48]` and `[+48, +52]`.
   - All four doors (`Red_South`, `Red_North`, `Blue_South`, `Blue_North`) produce identical door-local `(x_rel, y_rel)` encroachment and capsule-path results.

---

## 5. Actual FBX Triangle Cuts (Straight Jamb vs Sill & Arch)

| Cut Height (`Z_local` / World `Z`) | Feature Regime | `M_ShellHull` `|Y_rel|` min / encroach | `M_ShellSteel` jamb `|Y_rel|` min / encroach | `M_ShellGlowCyan` `|Y_rel|` min / encroach | Clear Visual Opening (Steel / Cyan) |
| --- | --- | --- | --- | --- | --- |
| `2.0 cm` / `352.0 cm` | Floor sill (`Z ≤ 3.5 cm`) | `251.251` (`0.000` cm) | Spans `0..249.926` (threshold sill) | `231.000` (`19.000` cm) | Sill step `3.0–3.5 cm` high |
| `92.0 cm` / `442.0 cm` | Capsule center (straight jamb) | `250.005` (`0.000` cm) | `233.948` (`16.052` cm) | `231.000` (`19.000` cm) | `467.896` / `462.000 cm` |
| **`100.0 cm` / `450.0 cm`** | **Standing torso (straight jamb)** | **`249.963` (`0.037` cm)** | **`233.913` (`16.087` cm)** | **`231.000` (`19.000` cm)** | **`467.826` / `462.000 cm`** |
| **`156.0 cm` / `506.0 cm`** | **Standing eye (straight jamb)** | **`249.402` (`0.598` cm)** | **`233.339` (`16.661` cm)** | **`231.000` (`19.000` cm)** | **`466.678` / `462.000 cm`** |
| `184.0 cm` / `534.0 cm` | Capsule top (straight jamb) | `248.759` (`1.241` cm) | `232.727` (`17.273` cm) | `231.000` (`19.000` cm) | `465.454` / `462.000 cm` |
| `215.0 cm` / `565.0 cm` | Arch spring onset (`> 184 cm`) | `247.309` (`2.691` cm) | `230.950` (`19.050` cm) | `231.000` (`19.000` cm) | Arch curve begins above standing capsule |

**Why actual FBX triangles differ from generator intent:** In `build_keel_shell_kit.py:596-603`, `jamb` (`234 cm`) and `surround` (`250 cm`) pass through `soft(..., bevel=2.0/4.0)` (Bevel + Catmull-Clark Subdivision), while `line` (`231 cm`, cyan) does not. Catmull-Clark smoothing pulls the straight steel jamb inward by `+0.087 cm` at torso (`Z=100`), `+0.661 cm` at eye (`Z=156`), and `+1.273 cm` at capsule top (`Z=184`), whereas the unsmoothed cyan strip stays exact at `231.000 cm` (`19.000 cm` encroachment) up to `Z=215 cm`. All torso/eye capsule hits are strictly straight-jamb triangles — **not** the floor sill (`Z ≤ 3.5 cm`), **not** the arch head (`Z ≥ 215 cm`), and **not** neighboring blocks (the outboard band wall at `|Y| = 1970..2030` embeds only the outer `19.84 cm` of `M_ShellHull` outside the opening; the inboard overwatch stair ramp at `|X| ∈ [4100, 4800], |Y| ∈ [1100, 1400]` sits `94.5 cm` clear in X of the cowl's `105.5 cm` protrusion).

---

## 6. Capsule Path & Control Matrix (`R = 40 cm`, `HalfHeight = 92 cm`)

Evaluated across `X_rel ∈ [-120, +120]` at both `Z_local = 100 cm` (torso) and `Z_local = 156 cm` (eye) on all four doors:

| Path / Control | `Y_rel` Center (Envelope) | Solid Wall (`|Y_rel| ≥ 250`) | Torso (`Z=100`) Portal Hits & Overlap | Eye (`Z=156`) Portal Hits & Overlap | Camera Eye Clearance (`Z=156`) |
| --- | --- | --- | --- | --- | --- |
| **Center** | `0.0` (`[-40, +40]`) | `210.0 cm` clear | `0` hits | `0` hits | `191.00 cm` cyan / `193.34 cm` steel |
| **Just-clear edge (`±210`)** | `±210.0` (`[±170, ±250]`) | `0.0 cm` (tangent, legal) | `M_ShellGlowCyan`: `19.000 cm`; `M_ShellSteel`: `16.087 cm`; `M_ShellHull`: `0.037 cm` | `M_ShellGlowCyan`: `19.000 cm`; `M_ShellSteel`: `16.661 cm`; `M_ShellHull`: `0.598 cm` | **`21.000 cm` cyan / `23.339 cm` steel** |
| **Outside-opening solid control** | `±295.0` (`[±255, ±335]`) | **BLOCKED** (`85.0 cm` pen.) | `M_ShellHull`, `M_ShellPlate` only (`0` jamb/cyan) | `M_ShellHull`, `M_ShellPlate` only (`0` jamb/cyan) | N/A (inside solid wall) |
| **Missed-cowl room control** | `0.0`, `X_rel ∈ [120, 200]` | Clear (in room) | `0` hits | `0` hits | N/A |
| **Missed-cowl lateral control** | `+400.0` (`[360, 440]`) | Clear of cowl (`> 339.84`) | `0` hits | `0` hits | N/A |
| **No-cowl control** (`-SBNoKeelPortals` / `-SBNoKeelPacks`, no Fab pack) | `±210.0` (`[±170, ±250]`) | `0.0 cm` (tangent, legal) | `0` hits (no cowl spawned) | `0` hits (no cowl spawned) | `40.000 cm` to solid wall |

---

## 7. Source Gate, Missing Asset & Alternate Mesh Audit (`ShieldbreakArena.cpp:103, 879, 1085-1244`)

- **Do NOT infer missing arches from missing optional Fab wall/floor packs:** Lines `1182–1240` sit inside `if (!FParse::Param(..., "SBNoKeelPacks"))`, NOT inside a Fab-pack asset check. When the optional Fab Mechanic Base pack is absent (base no-pack route, default flags), `Pack(...)` returns early on null meshes, while `KeelShellPortal` still spawns **24 instances** (`12` doors × `2` faces, including all `8` instances on the `4` window-wall doors) as long as `SM_SB_Kit_KeelShell_WallBay` and `SM_SB_Kit_KeelShell_Portal` exist.
- **Disabled flags & missing-asset matrix:**
  - `-SBNoMapArt` or `NM_DedicatedServer`: returns at line `881` → no portals/frames.
  - `-SBNoKeelPacks`: skips `1085–1255` completely → **no `KeelShellPortal`, no `AlienPortal`, no Fab frames** (even though `KeelShell_Portal` is a project shell asset, not a Fab pack asset).
  - `-SBNoKeelPortals`: skips `1183–1240`, falls through to Fab `SM_DOOR_FRAME_01_OUTSIDE` → **bare solid opening (no-cowl control)** in the no-pack route.
  - `-SBNoKeelAlienSlice`: `KeelShellOn` false + line `1183` false → falls through to Fab frame (**bare solid opening** in no-pack route).
  - `-SBNoKeelShell`, missing `SM_SB_Kit_KeelShell_WallBay`, or missing `SM_SB_Kit_KeelShell_Portal`: `ShellPortal = nullptr` → falls back at line `1208–1209` to alternate mesh **`SM_SB_Kit_AlienPortal_500x350`** (`keel_columns_report.txt`: `158 tris`, `X -340..340 Y -91..91 Z 0..440`, `M_AlienHull/Dark/Rose`, 1 instance/door at `At.Location`, NOT the 22,460-tri `KeelShell_Portal` cowl). Only if `AlienPortal_500x350` is also absent does it fall through to Fab `SM_DOOR_FRAME_01_OUTSIDE` / bare solid opening.

---

## 8. Explicit Distinctions & Open Assumptions

1. **Decorative overlap vs solid collision (`#59`):** `KeelShellPortal` sets `ECollisionEnabled::NoCollision` (`ShieldbreakArena.cpp:1191`) and imports with `auto_generate_collision = False` (`Tools/import_map_art.py:133`). Movement and weapon collision stay strictly on the solid `500 × 350 cm` blocks validated separately under `#59`.
2. **Capsule proxy vs real player skeletal/armor mesh:** This study uses the gameplay collision capsule (`R = 40 cm`, `H = 184 cm`, `ShieldbreakCharacter.cpp:98`). Actual third-person skeletal/armor mesh width, shoulder stance, weapon barrel protrusion, and first-person viewmodel geometry are **not** measured here.
3. **Modeled FBX vs verified in-game visibility:** Parsing `SM_SB_Kit_KeelShell_Portal.fbx` and checking C++ transforms proves geometry under the code's math, not that the cooked/imported `.uasset` was placed, shaded, lit, or culled identically at runtime (loaded is not proof of placement; views `26`/`27` and live walking were not executed).
4. **Open assumptions:** Assumes `AShieldbreakArena` actor scale is `(1, 1, 1)` with `Layout.FloorZ = 0` (`ShieldbreakMapsData.cpp:15`), `SM_SB_Kit_KeelShell_WallBay` and `SM_SB_Kit_KeelShell_Portal` are both present in `Content/Shieldbreak/Art/MapKit/` (not in this sparse checkout), and legacy FBX import (`Interchange.FeatureFlags.Import.FBX 0`) matches `#63 MapArtImport.txt` (`c756d53283e3e37d03ef2d3445029f3e618d8563bf5511aeecf6a104c338e2a2`).
