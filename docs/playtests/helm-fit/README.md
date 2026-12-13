# Keel Bridge Helm Offline Fit Audit (`t_0cca25d9`)

## Verdict: **UNSAFE — RETURN**

**No reversible no-pack placement of the existing unmodified `SM_SB_Kit_KeelShell_BridgeConsole` mesh safely fits Keel's four `200 × 300 × 110 cm` bridge cover blocks.** Every affine transform family tested (unmodified with cladding, unmodified bare, unmodified with hidden collision block, Z-lift, uniform scale-up, anisotropic scale-up, X-shifted scale-up, and pitch-leveling) fails **3 to 4 of 7 hard safety gates** (`0/7` pass). Rather than recommending a speculative placement or assuming hidden collision blocks are safe, this report returns discriminating geometric, cladding, clearance, sightline, View 21, and negative-control evidence.

- **Base Commit:** `c91559ef1c7d29367ad0064d3cd1bf9396abd9c8` (branch `visuals/helm-fit`)
- **Scope:** Map art offline geometry audit only. Zero runtime, C++, asset, `Design/`, `Content/`, `Config/`, Windows, UE, Blender, GPU, network, push, or merge changes.
- **No FPS or Appearance Claims:** All measurements are pure offline geometry/raytracing counts; no frame-rate, draw-call timing, or subjective appearance claims are made.

![Keel Bridge Helm Offline Fit Technical Diagram](helm_fit_diagram.svg)

---

## 1. Verified Inputs, Binary FBX Ground Truth & Repro Provenance

### Parent Attachment `#45` Repro (`t_b440b92e`)
- Archive: `keel-helm-c91559e.zip` — verified SHA256 `97256b98b656f3cb6ddcd6001743b0ca9197b943eff730416c757c16b54a8560` (exact match).
- Extracted with `python3 -m zipfile -e`, inner `sha256sum -c SHA256SUMS` PASS (`witness.py`, `commands.txt`, `source.log`, `full.log` all OK).
- Replayed `witness.py` in source mode against `/home/addversity/projects/Shieldbreak-fps-precision/offline.git` (`timeout -k 2s 25s nice -n 19 python3 -I -B`) → `exit=0`; raw output saved to `witness_source.log` and confirmed byte-identical (`cmp -s`, `exit=0`) to attachment `source.log`.

### Real Binary FBX Verification (Parsed Directly from Binary FBX v7400)
| Asset | Bytes | SHA256 | Verts / Tris | Material Slots | Local Bounds (cm) |
|---|---:|---|---:|---|---|
| `Art/Export/MapKit/SM_SB_Kit_KeelShell_BridgeConsole.fbx` | 177,420 | `e2faaa19e16ba6f17569625da7245b94b5e8563bebb6a8c29d6d44bc9905188e` | 3,198 / 6,336 | `M_ShellSteel` (2492), `M_ShellHull` (3808), `M_ShellScreen` (24), `M_ShellGlowCyan` (12) | `(-111.082, -161.017, 0.025) .. (110.924, 161.017, 159.000)` |
| `Art/Export/MapKit/SM_H_FloorMetal.fbx` | 17,916 | `1451c388e4f5f8f30b7ae6fd4422a159571a19272ae0f6eb86f39a49b3523683` | 104 / 188 | `M_HullFrame` (12), `M_HullDeck` (176) | `(-200.000, -200.000, -6.000) .. (200.000, 200.000, 0.000)` |
| `Art/Export/MapKit/SM_H_BandAccent.fbx` | 18,620 | `1c0579887763c4eba7e02f81258d401799a27d2ceed47ae7772caabb1f5f4dce` | 64 / 112 | `M_HullFrame` (56), `M_HullPlate` (44), `M_HullAmber` (12) | `(0.000, -200.000, 0.000) .. (10.000, 200.000, 100.000)` |

- **Axes & Scale:** All three FBX files carry `UpAxis=2 (+Z)`, `FrontAxis=1 (+Y)`, `CoordAxis=0 (-X)`, `UnitScaleFactor=1.0`, `Lcl Rotation=(180, 0, 0)`, `Lcl Scaling=(-1, -1, -1)`.
- **UE Import Cross-Check:** `BridgeConsole` raw FBX bounds match UE `MapArtImport.txt` (in attachment `#45` `full.log` line 26: `tris 6336, bounds (-111.1, -161.0, 0.0) .. (110.9, 161.0, 159.0)`) to within **`0.0251 cm`** max error, confirming the exact `+X` asymmetry (`-111.082 .. +110.924`).
- **Key `BridgeConsole` Components (15 connected shells):**
  - `Comp 0` Pedestal (`M_ShellSteel`, 2,016 tris): `X=[-105.973, 105.973], Y=[-155.973, 155.973], Z=[0.025, 61.975]`. Shaft (`Z=16..62`) chamfered octagon has `max(|x|+|y|) = 236.041 cm` (`239.962 cm` at foot `Z<20`).
  - `Comp 1` Flared Body (`M_ShellHull`, 3,456 tris): `X=[-111.082, 110.924], Y=[-161.017, 161.017], Z=[62.049, 117.051]`, chamfer `max(|x|+|y|) = 246.760 cm`. Top surface `z(x, 0)` slopes from **`116.464 cm`** (`x=-100`) down to **`106.950 cm`** (`x=0`) and **`96.874 cm`** (`x=+99.5`).
  - **Pedestal–Body Air Gap:** Real FBX has a **`0.074 cm`** horizontal gap between `Comp 0` (`Z<=61.975`) and `Comp 1` (`Z>=62.049`).
  - `Comp 2–9` Flutes (`M_ShellHull`, 8 × 44 = 352 tris): `Y=±[153, 157], Z=[17, 59]`.
  - `Comp 10` **Sloped Desk Screen** (`M_ShellScreen`, 12 tris, 8 verts): top face runs from back `(-44.1705, ±90.0, 112.9583)` to front `(+65.3028, ±90.0, 102.2065)`, slope `dz/dx = -0.098214` (`5.6093°` down toward `+X`). **Origin-pivot bug discovered in real FBX:** `Art/blender/build_keel_depth.py:475-476` builds the screen at `z=107.6` with object pivot at `(0,0,0)` and applies `scr.rotation_euler = (0, atan2(22, 224), 0)`, shifting the entire screen **`+10.566 cm` forward (`+X`)** into the lowest, submerged front half of the console.
  - `Comp 11` Screen Frame (`M_ShellSteel`, 44 tris): `X=[-56.221, 77.177], Y=[-102, 102], Z=[99.580, 113.794]` (similarly shifted forward).
  - `Comp 12` Emitter Bar (`M_ShellSteel`, 432 tris): `X=[-106.952, -93.048], Y=[-74.952, 74.952], Z=[117.048, 124.952]`.
  - `Comp 13` **Vertical Holo Fin** (`M_ShellScreen`, 12 tris, 8 verts): `X=[-100.5, -99.5], Y=[-55, 55], Z=[125.0, 159.0]`.
  - `Comp 14` Cyan Fin Line (`M_ShellGlowCyan`, 12 tris, 8 verts): `X=[-99.75, -98.25], Y=[-55, 55], Z=[125.25, 126.75]` (occludes the bottom 1.5 cm = `6.7%` of the 34 cm fin from `+X`, yielding `93.3%` unoccluded fin samples in View 21).

---

## 2. Four Cover Blocks & Actual Generic No-Pack Cladding

Parsed directly from `Source/Shieldbreak/Game/ShieldbreakMapsData.cpp` (`BuildKeel`, 109 blocks, 22 ramps, 2 flags, 10 spawns) using the exact `BuildKeelPackKit()` predicate (`Source/Shieldbreak/Game/ShieldbreakArena.cpp:1716-1725`, yaw `BlockCenter.X > 0.0 ? 180.f : 0.f`):

| Block # | Side | World AABB Min .. Max (cm) | Origin (cm) | Size (cm) | Style | Orig Yaw |
|---:|---|---|---|---|---|---:|
| `#78` | Red `+Y` | `(-4600, 600, 350) .. (-4400, 900, 460)` | `(-4500, +750, 350)` | `200 × 300 × 110` | `metal` | `0°` (`+X` → window `-3930`) |
| `#79` | Blue `+Y` | `(4400, 600, 350) .. (4600, 900, 460)` | `(+4500, +750, 350)` | `200 × 300 × 110` | `metal` | `180°` (`+X` → window `+3930`) |
| `#80` | Red `-Y` | `(-4600, -900, 350) .. (-4400, -600, 460)` | `(-4500, -750, 350)` | `200 × 300 × 110` | `metal` | `0°` (`+X` → window `-3930`) |
| `#81` | Blue `-Y` | `(4400, -900, 350) .. (4600, -600, 460)` | `(+4500, -750, 350)` | `200 × 300 × 110` | `metal` | `180°` (`+X` → window `+3930`) |

- **No Trim Strips:** `BuildTrim()` skips these blocks (`Size.Z = 110 < 120` and Keel low cover excluded).
- **Generic No-Pack Cladding (`Source/Shieldbreak/Game/ShieldbreakMapArt.cpp:222-353`):**
  - `"metal"` is absent from `CladRecipe` `Entries[]` (`stone, floor, wall, sand, red, blue, tower, dark, bridge, rock, ramp`), so it **falls through to `Entries[0]` (`"stone"`)**: `Top = "BandAccent"`, `Floor = {"FloorMetal", "FloorMetal"}`.
  - **`CladTop`:** 1× `SM_H_FloorMetal` per block at `Z = Max.Z + 1.0 = 461.0`, `Yaw = 90°`, `Scale = (0.75, 0.50, 1.0)` → real FBX bounds `X_local=[-100, 100], Y_local=[-150, 150], Z_local=[105.0, 111.0]` (`Z_world=[455, 461]`, surface `Z` varies `110.0..111.0 cm` over the screen footprint).
  - **`CladFace`:** `Height = 110 <= 150` → 1 row of `SM_H_BandAccent` on all 4 vertical faces (`Stretch = 1.1`, `Proud = 2.0`), real FBX bounds:
    - `±X` faces: `X_local = ±[102, 112], Y_local = [-150, 150], Z_local = [0, 110]` (upper rail protrudes **12 cm** past the block face).
    - `±Y` faces: `Y_local = ±[152, 162], X_local = [-100, 100], Z_local = [0, 110]` (upper rail protrudes **12 cm** past the block face).
- **All-4-Block Mirror Symmetry:** Exact `X=0` and `Y=0` mirror symmetry verified across all 4 blocks for corridor gaps (`0.0 cm` delta) and raytraced `Approach->PeekerEye` hit distance (`1312.3 cm` identically on `Red +Y`, `Blue +Y`, `Red -Y`, `Blue -Y`).

---

## 3. Unmodified Placement First (`C0a`, `C0b`, `C0c`)

Comparing the unmodified mesh (`Scale = (1, 1, 1)`, `Z = 350`, original yaw `0°/180°`) first:

1. **`C0a` — Unmodified + Generic Cladding Kept (Collision Block Visible):**
   - **Sloped desk screen is `81.44%` BURIED** inside the real `SM_H_FloorMetal` FBX mesh (`18.56%` exposed geometrically; `18.21%` above flat `111.0 cm`, crossing at `x = -24.231 cm`; `20.2%` unoccluded in View 21 raytrace, `20.5%` from Approach).
   - **`70.50%` of the real `FloorMetal` top pokes straight UP through the sloped console body** (console body front drops to `Z_local = 96.874 cm`, **`-14.13 cm` below** `FloorMetal` top `111.0 cm`).
   - **`672/672 (100.0%)` of `+X/+Y` `BandAccent` vertices stick OUTSIDE** the chamfered console (`|x|+|y| = 262.0` vs pedestal `236.04` and body `246.76`; upper rail `±112/±162` and plate `±108/±158` punch through both pedestal shaft `±103/±153` and flared body).
   - **All 4 sharp block corners (`|x|+|y| = 250.0`) protrude `9.87 cm` diagonally (`13.96 cm` L1) outside** the pedestal across `Z=0..62` and `2.29 cm` diagonally (`3.24 cm` L1) outside the flared body across `Z=62..110`.
   - **Sightline & corridor impact already present at 1.0×:** `VerticalHoloFin` top is `Z = 509.0 cm` (`+3.0 cm` above standing eye height `506.0 cm`), blocking **`66.2%` (`49/74 cm`)** of the behind-cover peek window (`Z=461..534`) including `Approach->PeekerEye`; flared lip trims both overwatch-wall (`188.9 cm` bare / `176.9 cm` clad) and overwatch-ramp (`189.0 cm`) gaps below `MIN_GAP = 200 cm`.

2. **`C0b` — Unmodified + Generic Cladding Skipped on the 4 Blocks (Collision Block Visible):**
   - Removing cladding does **not** fix penetration: **`72.49%` of the sloped screen is STILL BURIED** inside the bare `110.0 cm` cover block (`27.51%` exposed, crossing at `x = -14.050 cm`; `28.0%` unoccluded in View 21 and Approach).
   - **`65.50%` of the `200 × 300 × 110` collision block top pokes UP through the sloped front body** (up to **`+13.13 cm`** of bare metal block bursting through the console top), and all **4 sharp corners still poke `9.87 cm` diagonally outside** the pedestal.

3. **`C0c` — Unmodified + Cladding Skipped + Collision Block Hidden (`SetVisibility(false)`) — PROVEN UNSAFE:**
   - Hiding the block visually leaves its `200 × 300 × 110` weapon/player collision (`ECC_Weapon = ECR_Block`) fully active at `Z = 350..460`:
     - Creates up to **`+13.13 cm` of INVISIBLE bullet-blocking & player-floating collision** directly above the visible console front (`Z = 446.87..460.0`), including **`+7.79 cm` of invisible collision directly above the front edge of the sloped desk screen** (`Z = 452.21..460.0`).
     - Creates **4 invisible protruding sharp collision corners (`9.87 cm` diagonal)** outside the visible chamfered pedestal (`Z=350..412`) and body (`Z=412..460`) on all 4 consoles (16 invisible snag edges).
     - **Removes all cover-block shadow casting:** `AddBox` blocks cast shadows, whereas every `BuildKeelPackKit` / `BuildKeelDepth` / `BuildCladding` ISMC sets `SetCastShadow(false)`.

---

## 4. All Candidate Transforms & Hard Safety Gate Matrix

Using exact 3-ray horizontal irrational parity (`ZIndexedMesh`) grounded at `Z = 350`, the mathematical minimum enclosure scales are:
- **Bare `200 × 300 × 110` block (cladding skipped):** min uniform `S = 1.1238` (tested with `+0.5%` margin as `C3u: S = 1.129`); min anisotropic `S = (1.08, 1.08, 1.1289)` (tested as `C3a: S = (1.08, 1.08, 1.134)`); even shifting `dX = +20.0 cm` still requires `S = (1.2039, 1.2039, 1.0973)` (`Fin Z = 524.5 cm`, `+18.5 cm > eye`).
- **Clad block (`Block + FloorMetal + 4× BandAccent`):** min uniform `S = 1.1343` (tested as `C2: S = 1.139`).
- **Z-lift only (`C1`):** `dZ >= +8.29 cm` (`+9.29 cm` clad) to expose screen or `+13.63 cm` to clear front body → levitates the pedestal base in mid-air while still failing all 4 chamfer corners.
- **Pitch-leveling (`+5.61°`):** tilts pedestal base `±10.36 cm` (sinks `-10.36 cm` into deck / floats `+10.36 cm` above deck), leaves leveled body top at `106.95 < 110.0 cm`, and still fails all 4 chamfer corners.

| Candidate | Transform | View 21 Scr Vis | OW Wall Gap (bare / clad) | OW Ramp Gap | Walkable Overhang (X / Y) | Fin World Z (vs Eye 506) | `15_hero_console` (Z=520) Clear | Peek Window Blocked (`Z=461..534`) | Hard Gates Failed |
|---|---|---:|---:|---:|---|---:|---:|---:|---|
| **`C0a`** Unmod + Clad | `S=(1,1,1), dZ=0` | `20.2%` | `188.9 / 176.9 cm` | `189.0 cm` | `+11.1 / ±11.0 cm` | `509.0 (+3.0)` | `+11.0 cm` | `49/74 (66.2%)` | **4/7 FAIL** (buried screen, corners/top, gaps<200, fin>506) |
| **`C0b`** Unmod Bare | `S=(1,1,1), dZ=0` | `28.0%` | `188.9 / 176.9 cm` | `189.0 cm` | `+11.1 / ±11.0 cm` | `509.0 (+3.0)` | `+11.0 cm` | `49/74 (66.2%)` | **4/7 FAIL** (buried screen, corners/top, gaps<200, fin>506) |
| **`C0c`** Hide Block | `S=(1,1,1), dZ=0` | `100.0%` | `188.9 / 176.9 cm` | `189.0 cm` | `+11.1 / ±11.0 cm` | `509.0 (+3.0)` | `+11.0 cm` | `49/74 (66.2%)` | **4/7 FAIL** (invisible +13.1 cm top & corners, shadow loss, gaps<200, fin>506) |
| **`C1`** Z-Lift Only | `S=(1,1,1), dZ=+8.3` | `100.0%` | `188.9 / 176.9 cm` | `189.0 cm` | `+11.1 / ±11.0 cm` | `517.3 (+11.3)` | `+2.7 cm` | `>75%` | **4/7 FAIL** (floats +8.3 cm, corners, gaps<200, fin>506) |
| **`C2`** Scale Clad | `S=(1.139)³, dZ=0` | `100.0%` | `173.5 / 161.5 cm` | `166.6 cm` | `+26.5 / ±33.4 cm` | `531.1 (+25.1)` | **`-11.1 cm`** | **`72/74 (97.3%)`** | **3/7 FAIL** (gaps<200, fin>506, above Cam15 Z520) |
| **`C3u`** Bare Unif | `S=(1.129)³, dZ=0` | `100.0%` | `174.6 / 162.6 cm` | `168.2 cm` | `+25.4 / ±31.8 cm` | `529.5 (+23.5)` | **`-9.5 cm`** | **`71/74 (95.9%)`** | **3/7 FAIL** (gaps<200, fin>506, above Cam15 Z520) |
| **`C3a`** Bare Aniso | `S=(1.08,1.08,1.134)` | `100.0%` | `180.0 / 168.0 cm` | `176.1 cm` | `+20.0 / ±23.9 cm` | `530.3 (+24.3)` | **`-10.3 cm`** | **`72/74 (97.3%)`** | **3/7 FAIL** (gaps<200, fin>506, above Cam15 Z520) |

### Why Even Minimal Bare-Block Enclosure (`C3a` / `C3u`) Is Unsafe
1. **95.9%–97.3% Phantom Visual Concealment Above Cover (`Z=461..534`):** Actual collision cover ends at `Z=460 cm` (`110 cm` above bridge deck `350`). `C3a`/`C3u` raise non-colliding solid metal (`FlaredBody` `Z=482.2..482.7`, `EmitterBar` `Z=491.1..491.7`) and opaque `VerticalHoloFin` (`Z=529.5..530.3`, nearly the `534 cm` capsule top!) across `71–72 cm` of the `74 cm` combat peek window. Standing players behind cover are visually obscured up to `+24.3 cm` above eye height while bullets pass straight through `70 cm` of phantom metal/screen.
2. **Corridor Narrowing Below `validate_fill` `MIN_GAP = 200 cm`:** All 4 cover blocks already sit at the exact `200.0 cm` bare minimum from both the overwatch wall (`X=±4800`, clad `±4788`) and overwatch ramps (`Y=±1100`). Scaling to `C3a`/`C3u`/`C2` cuts overwatch-wall gaps to **`161.5–180.0 cm`** and overwatch-ramp gaps to **`166.6–176.1 cm`**, with **`+20.0..+33.4 cm`** of horizontal non-colliding hull overhang beyond the walkable block edge.
3. **`15_hero_console` Eye-Height Intrusion:** Existing hero camera `15_hero_console` sits at `(-4500, 700, 520)` directly over the Red `+Y` cover block (`(-4500, 750, 350..460)`). Under `C3a`/`C3u`/`C2`, the holo fin top (`Z=529.5..531.1`) rises **`9.5–11.1 cm` above the camera eye**, and foreground screen samples inside `15_hero_console`'s frustum jump `2.5×` (`50 -> 125`).

---

## 5. View 21 (`21_hero_canopy`), Sightlines & Mandatory Negative Controls

Triangle-accurate raytracing against all 109 Keel blocks, 22 wedge ramps, real `SM_H_FloorMetal` + `SM_H_BandAccent` cladding, and real `BridgeConsole` triangles:

- **View 21 (`21_hero_canopy`, `(-4000, -1600, 620) -> (-4500, 300, 820)`, 16:9):**
  - All `425/425` sloped screen samples and `225/225` holo fin samples on Red `-Y` (`Block #80`) fall inside the frustum at **both `90°` HFOV (`ACameraActor` default) and `78°` HFOV (`DefaultFOV`)** with identical visibility ratios.
  - `C0a` (`90°`): screen `u=(59.30%, 69.20%)`, `v=(72.82%, 77.09%)`, **`20.2%` visible** (`337` occluded by `FloorMetal`, `2` by `cover_block_80`); fin `u=(67.41%, 70.81%)`, `v=(68.99%, 73.24%)`, `93.3%` visible (`15` occluded by `CyanFinLine`).
  - `C0b`: screen **`28.0%` visible** (`306` occluded by `cover_block_80`).
  - `C3u`: screen `u=(58.68%, 69.85%)`, `v=(71.38%, 75.90%)`, `100.0%` visible; fin `u=(67.74%, 71.63%)`, `v=(67.09%, 71.66%)`, `93.3%` visible.
- **Gameplay Sightlines:**
  - `Flag->ApproachCtr`, `Flag->RampEntry+Y`, `Approach->OverwatchEye`, `Overwatch->WindowSill`, `Overwatch->ApproachDeck`, `PeekerEye->Flag`: **CLEAR** across all candidates (and `Flag->SideDoor±Y` is already blocked by the overwatch ramps in Baseline).
  - `Approach->PeekerEye` (`Z=506`), `Approach->PeekerNeck490`, `Approach->PeekerChest475`: **CLEAR** in Baseline (`0/74 cm` blocked), **BLOCKED** by `BridgeConsole` (`M_ShellScreen` / `M_ShellSteel`) in **every** candidate (`49/74 cm = 66.2%` unmodified; `71–72/74 cm = 95.9%–97.3%` scaled).
- **Mandatory Negative Controls (All PASS):**
  1. **Reversed-Transform Negative Control (`Yaw = 0° -> 180°` on Red `-Y` `C3u`):** Holo fin shifts left across View 21 from `u=(67.74%, 71.63%)` to `u=(57.45%, 60.20%)`; View 21 screen self-occludes (`100.0% -> 98.6%`); Approach screen visibility collapses from **`100.0%` (`facing_dot = +0.1265`) to `0.0%` (`facing_dot = -0.0694`, `425/425` blocked by console body)**.
  2. **Natural Occlusion Negative Control (View 21):** Strictly monotonic screen visibility `C0a (20.2%) < C0b (28.0%) < C0c (100.0%)`.
  3. **Synthetic Occluder Negative Control:** Opaque baffle at `X=[-4750,-3950], Y=[-1250,-1150], Z=[350,800]` across the View 21 sightline yields **`0.0%` screen (`425/425` blocked)** and **`0.0%` fin (`225/225` blocked)** — confirming zero raytracer leakage.

---

## 6. Added Geometry & Instance Budget (Offline Counts Only)

| Metric | Value |
|---|---:|
| Single `SM_SB_Kit_KeelShell_BridgeConsole` | `6,336` tris (`4` material slots, `0` lights, `0` dynamic MIDs, `CastShadow = false`) |
| `4×` `BridgeConsole` total | `+1` ISMC, `+4` instances, `+25,344` instanced tris |
| Existing generic cladding on the 4 cover blocks | `4× SM_H_FloorMetal` (`752` tris) + `16× SM_H_BandAccent` (`1,792` tris) = `20` instances, `2,544` tris |
| Net delta if cladding kept | `+1` ISMC, `+4` instances, `+25,344` instanced tris |
| Net delta if cladding skipped on the 4 blocks | `+1` ISMC, `-16` net instances (`+4` console / `-20` cladding), `+22,800` net instanced tris |

*Reminder: Offline geometry counts only — zero FPS, GPU-timing, or visual appearance claims.*

---

## 7. Requirements to Unblock a Future Safe No-Pack Bridge Helm (Out of Scope Here)

If Keel bridge helms are later pursued without a Fab pack grid, a **re-authored mesh** (not a transform hack on `e2faaa19...`) plus targeted skipping of generic cladding on blocks `#78..#81` is required:
1. **Top envelope `>= 110.5 cm` across the full `200 × 300` footprint** (no front dip to `96.87 cm`), keeping collision visible or tightly matched (`<= 2 cm` shell offset).
2. **Fix the origin-pivot screen rotation bug** (`build_keel_depth.py:475-476`) so the sloped desk screen rotates about its own center and sits entirely above `Z_local = 110.5 cm`.
3. **Un-chamfered or tighter corner envelope** enclosing `(±100, ±150)` (`|x|+|y| >= 250.5 cm`) while keeping total XY bounds within `±102 × ±152 cm` (preserving `>= 198 cm` bare corridor gaps and eliminating `0.074 cm` pedestal-body seam).
4. **Lower or remove the vertical holo fin** so maximum world `Z <= 490 cm` (`Z_local <= 140 cm`, well below `506 cm` standing eye height and `520 cm` `15_hero_console`), preserving `> 60%` of the `Z=461..534` behind-cover peek window.

---

## 8. Replay & Closed-Log Checksums

All commands, timeout/nice limits, and exit codes are recorded in `commands.txt`. Raw outputs (`verify_helm_fit.log`, `witness_source.log`, `helm_fit_results.json`, `helm_fit_diagram.svg`) were closed prior to hashing and verified via `sha256sum -c SHA256SUMS`.
