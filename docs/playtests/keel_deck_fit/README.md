# Keel Mirrored Approach-Deck Fit Oracle (No Fab Packs)

Independent offline map-art fit reference for replacing fallback `SM_H_FloorMetal` plating on **just the two mirrored horizontal Keel approach slabs** (`Source/Shieldbreak/Game/ShieldbreakMapsData.cpp:46–47`, style `metal`, collision top `Z = 350.0 cm`) using the existing committed original mesh `SM_SB_Kit_KeelShell_FloorPlate` (`Art/blender/build_keel_shell_kit.py:457–470`) and the existing fallback `CladTop` grid (`Source/Shieldbreak/Game/ShieldbreakMapArt.cpp:330–353`), without local Fab packs.

Derived strictly from repository layout data, authored geometry scripts, and the View 6 visual reference (`docs/playtests/2026-12-07_keel_lights/keel_after_6_hero_deck.jpg`) — **not** from any Engine branch.

---

## 1. Provenance, Repro Parity & Scope

| Field | Value |
|---|---|
| **Base commit** | `c91559ef1c7d29367ad0064d3cd1bf9396abd9c8` |
| **Branch / Worktree** | `visuals/keel-deck-fit` (WSL sparse checkout) |
| **Repro reference** | `t_97bce31f #73` — `0` Fab pieces, **`13 kinds / 5,686` fallback instances** |
| **Offline repro parity** | **Exact match:** `13 kinds / 5,686 instances` (`FloorMetal = 225`, `140` on target slabs + `85` elsewhere) using UE `FMath::RoundToInt(x) = floor(x + 0.5)` |
| **In-scope blocks** | `Layout.Blocks[26]` (line 46, Red `-X`) and `Layout.Blocks[27]` (line 47, Blue `+X`), both `style = metal`, `Z = 0..350 cm` |
| **Out of scope** | Bridge `red`/`blue` slabs (`|X| > 3900`), Cradle pod (`Block 28`, `Z = 650`), all `22` ramps, underside `FloorDark` tiles, the remaining `85` `FloorMetal` tiles elsewhere on Keel, Creekbed |

**Why View 6 was plain while View 25 had Keel shell art:** When local git-ignored Fab packs are absent, `BuildKeelPackKit()` (`Source/Shieldbreak/Game/ShieldbreakArena.cpp:1448`) returns `false`, skipping all `ShellFloors` (`SM_SB_Kit_KeelShell_FloorPlate`, lines 1662 and 2077–2081) even though `FloorPlate` is an original committed project mesh. `BuildCladding()` falls back to `SM_H_FloorMetal`, where `ApplyKitSurfaces()` (`ShieldbreakArena.cpp:747–751`) maps both `M_HullFrame` and `M_HullDeck` onto the same matte `MI_SB_KeelMauveDark`. Meanwhile `BuildMapArt()` (portals) and `BuildKeelDepth()` (reactor cells/crown in View 25) do not depend on Fab packs.

---

## 2. Target Slab Fit, Coverage, Symmetry & Alignment

| Metric | Red Slab (`-X`, L46, Block 26) | Blue Slab (`+X`, L47, Block 27) | Combined |
|---|---:|---:|---:|
| **World XY bounds (cm)** | `[-3900, -1300] × [-2000, +2000]` | `[+1300, +3900] × [-2000, +2000]` | `2600 × 4000` each |
| **Footprint area** | `1,040.0 m²` | `1,040.0 m²` | `2,080.0 m²` |
| **`CladTop` grid (`TileSize = 400`)** | `7 (X) × 10 (Y)` | `7 (X) × 10 (Y)` | **`140` tiles (`0` skipped)** |
| **Tile XY footprint (cm)** | `371.428571 × 400.0` | `371.428571 × 400.0` | `0.0 cm` gap / overlap / overhang |
| **Tile XY scale** | `13/14 = 0.928571` (`-7.14%` X) × `1.0` | `13/14 = 0.928571` (`-7.14%` X) × `1.0` | `Scale.Z = 1.0` |
| **Scaled seam trough (X / Y)** | `7.4286 cm` / `8.0 cm` | `7.4286 cm` / `8.0 cm` | Nominal `8.0 cm` |
| **Mirror symmetry error (`X=0`, `Y=0`)** | `0.000 cm` | `0.000 cm` | Exact `Y=0` seam aligns with bridge ramps |

* **Rounding caution:** `2600 / 400 = 6.5`. Unreal's `FMath::RoundToInt(6.5)` returns **`7`** (`floor(6.5 + 0.5)`), whereas Python banker's `round(6.5)` returns `6` (which yields `5,195` total fallback instances instead of `5,686`).
* **Upper-block overlaps — zero tiles may be skipped:** `34/70` tiles per slab partially overlap standing blocks (band walls, window-wall sills, 4 crane masts, 4 deck crates, 2 center covers), and `4/70` have their centers inside an upper block at `Z = 380 cm`. However, **0 tiles are wholly covered** (max covered fraction is **`60.6%`** on crane masts and `49.0%` on crates). Applying `BuildKeelPackKit`'s `Inside(center + 30)` skip check on the 400 cm grid would leave up to `128.6 cm` bare-slab cutouts around obstacles. All `70` tiles per slab (`140` total) are required.
* **Tread-axis orientation (`D2` symmetry — both valid, flag choice):**
  * **`view6_yaw0` (canonical in manifest):** `Yaw = 0°`, `Scale = (13/14, 1.0, 1.0)` — 16 raised tread strips run along **World X** (perpendicular to trench edge `X = ±1300`), matching `docs/playtests/2026-12-07_keel_lights/keel_after_6_hero_deck.jpg` and `BuildKeelPackKit` (`ShieldbreakArena.cpp:2080`).
  * **`cladtop_yaw90` (also valid):** `Yaw = 90°`, `Scale = (1.0, 13/14, 1.0)` — treads run along **World Y** (parallel to trench edge), matching `CladTop` (`ShieldbreakMapArt.cpp:345`) verbatim.
  * Because `FloorPlate` is $D_2$-symmetric (invariant under $x \mapsto -x$ and $y \mapsto -y$), both orientations produce identical 2D tile footprints, extents, coverage, symmetry, Z envelope, and instance/tri budgets; `test_keel_deck_fit.py` verifies both pass.

---

## 3. Z Envelope & Tread Height Budget (`≤ 1.4 cm`)

Authored `FloorPlate` layers (`Art/blender/build_keel_shell_kit.py:457–470`): `_base` (`ShellGrate`, `Z ∈ [-16.0, -2.0]`), 4 chamfered sub-plates (`ShellHull`, `22 cm` 45° corners, `Z ∈ [-2.0, 0.0]`), 16 raised tread strips (`ShellSteel`, `150 × 6 × 0.8 cm`, `Z ∈ [0.0, +0.8]`).

| Z Layer / Variant | World Z (cm) | Height vs `Z=350` | Verdict / Behavior |
|---|---:|---:|---|
| `ShellGrate` base (`_base`) | `334.6 .. 348.6` | `-1.4 cm` top | Buried below solid slab (`350.0`), so `MI_SB_KeelMauveDark` slab fills the `8.0 / 7.43 cm` recessed seam troughs (matching View 6 reference grey seams) |
| Collision slab top | `350.0` | `0.0 cm` | Walkable physics surface (`FloorPlate` must be `NoCollision`) |
| **`FloorPlate` `ShellHull` top (`Lift = +0.6`)** | **`350.6`** | **`+0.6 cm`** | **PASS** — matches `ShieldbreakArena.cpp:2080`, clears collision cleanly |
| **`FloorPlate` `ShellSteel` tread top** | **`351.4`** | **`+1.4 cm`** | **PASS** — meets exact `≤ 1.4 cm` tread height budget |
| `KeelShellPortal` `sill` / `sillglow` | `353.0` / `353.5` | `+3.0` / `+3.5 cm` | **`+1.6 cm` / `+2.1 cm` vertical clearance** above max tread (`351.4 cm`) |
| `CladTop` verbatim `Lift = +1.0 cm` (`Z=351.0`) | `351.8` tread | `+1.8 cm` | **REJECT** — exceeds `≤ 1.4 cm` budget by `+0.4 cm` |
| Zero lift (`Z=350.0`) | `350.0` plate | `+0.8 cm` | **REJECT** — `ShellHull` coplanar with collision `350.0` (Z-fighting) |
| Double layer (retained `SM_H_FloorMetal`) | `351.0` old top | `+1.0 cm` | **REJECT** — old `FloorMetal` at `351.0` buries `FloorPlate` `ShellHull` (`350.6`) and doubles instances |

---

## 4. Ramp & Portal Interfaces

* **10 Ramp Interfaces (5 per slab):**
  * **2 upward crane-arm bridge ramps** (`L137–138`, `X = ±1300, Y = 0, W = 250 cm`): centered cleanly on the `Y = 0` tile seam; `AddRamp` `+15 cm` backward extension dips beneath slab to `Z = 343.29 cm`; ramp cladding (`350.89 cm`) meets `FloorPlate` (`350.6..351.4 cm`).
  * **4 downward trench ramps** (`L133–136`, `X = ±1300, Y = ±1250, W = 400 cm`): straddle the `Y = ±1200` seam. **Runtime flag:** `AddRamp`'s existing `+15 cm` backward collision bevel rises to `Z = 356.01 cm` at `X = ±1313.74 cm` — inspect this intersection visually at runtime for Z-fighting.
  * **4 downward band-wall flank ramps** (`L141–142, L145–146`, `X = ±2550, Y = ±2030, W = 500 cm`): separated from the slab boundary `Y = ±2000` by the `30 cm` `wall`-style door threshold under the band-wall portal sill (zero direct overlap with `FloorPlate`).
* **8 Inward `KeelShellPortal` Interfaces (4 per slab, active with `0` Fab packs):**
  * 4 band-wall portals at `(±2550, ±1970, 350)` and 4 window-wall portals at `(±3870, ±1650, 350)`.
  * Each portal `sill` (`500 × 100 × 3 cm`) overlaps `500 × 90 cm` onto the slab edge with top at `Z = 353.0 cm` and cyan `sillglow` at `Z = 353.5 cm` — **`+1.6 cm` / `+2.1 cm` clear** above `FloorPlate`'s `351.4 cm` treads (zero occlusion of cyan door guide).

---

## 5. Instance & Approximate Triangle Budget vs Old Fallback

| Configuration | Instances on Slabs | Map Fallback Total | Approx. Tris / Inst | Approx. Source Tris on Slabs |
|---|---:|---:|---:|---:|
| **Old fallback (`SM_H_FloorMetal`)** | `140` (of `225`) | `13 kinds / 5,686` | `~188` (est. `140–220`) | `~26.3k` (`19.6k–30.8k`) |
| **Target No-Fab (`FloorPlate`, `7×10`)** | **`140`** (`FloorMetal → 85`) | **`14 kinds / 5,686` (`0` delta, `+1` ISM)** | **`~4.2k`** (`docs/KEEL_SHELL_KIT.md:48`) | **`~588.0k` (`+~561.7k` pre-Nanite)** |
| *Reference: `BuildKeelPackKit` (`9×13`, `300 cm`)* | `220` (`+80` vs `7×10`) | N/A (Fab pack path) | `~4.2k` | `~924.0k` (`+~336k` vs `7×10`) |

---

## 6. Palette, Material Contract & Runtime Inspection Checklist

* **Preserve `MI_SB_Shell*` materials** from `Art/Export/palette.json` — **do NOT run `ApplyKitSurfaces()`** (which collapses slots onto `MI_SB_KeelMauveDark`):
  * `ShellHull` (`MI_SB_ShellHull`): linear `(0.100, 0.028, 0.150)` (`#59306b`), `Metallic = 0.90`, **`Roughness = 0.22`** (glossy), `Emissive = 0.0`.
  * `ShellSteel` (`MI_SB_ShellSteel`): linear `(0.100, 0.070, 0.125)` (`#594b62`), `Metallic = 1.00`, `Roughness = 0.34`, `Emissive = 0.0`.
  * `ShellGrate` (`MI_SB_ShellGrate`): linear `(0.018, 0.016, 0.024)` (`#24222a`), `Metallic = 0.80`, `Roughness = 0.45`, `Emissive = 0.0` (buried at `Z = 348.6`).
* **ISM component flags:** `NoCollision`, `bCastShadow = false`, `bAffectDistanceFieldLighting = false`.
* **What to inspect at runtime (QA `t_b9885d08`):**
  1. **View 6 (`6_hero_deck`, `(-1800, 1400, 520) → (0, 0, 520)`):** confirm chamfered purple-steel `ShellHull` plates + 16 `ShellSteel` treads on both Red foreground and Blue deck across the trench; record whether treads run along X (`Yaw = 0°`, matching View 6 reference) or Y (`Yaw = 90°`).
  2. **Views `8_hero_pod`, `9_hero_window`, `10_hero_landmark`:** verify symmetry across `X = 0`, zero obstacle-perimeter cutouts around crane masts/crates/covers, and clean crane-arm / trench ramp junctions (especially `X = ±1313.74` bevel).
  3. **Views `16_hero_door`, `26_hero_door_in`, `27_hero_door_out`:** verify all 8 portal sills (`353.0 cm`) + cyan `sillglow` (`353.5 cm`) sit cleanly above treads and that bridge `red`/`blue` floors (`|X| > 3900`) are untouched.
  4. **Performance / FPS vs `c91559e` baseline:** verify `0` net fallback instance increase (`5,686`), check Nanite cluster/draw overhead (`+~561.7k` source tris), and **explicitly check Lumen Reflections GPU cost** (`ShellHull` `Roughness = 0.22` glossy metal across `2,080 m²` vs matte `MI_SB_KeelMauveDark`).

---

## 7. Explicit Uncertainties (No Manufactured Proof)

1. **No Unreal / GPU / FPS execution:** This WSL task is strictly offline; runtime Nanite cluster count, visual appearance under Keel lighting, and Lumen glossy-reflection frametime delta (`Roughness = 0.22` over `2,080 m²`) are **unverified** and must be measured by QA.
2. **Old `SM_H_FloorMetal` tri count is an analytical estimate:** `Art/blender/build_forerunner_kit.py` is outside this sparse checkout (`~188 tris/inst`, plausible range `140–220`).
3. **`FloorPlate` source tri count (`~4.2k`):** Cited from `docs/KEEL_SHELL_KIT.md:48` and checked analytically (`12` base + `704` beveled treads + `~3,484` Catmull-Clark L1 sub-plates), not queried from a Blender/UE export during this run.
4. **Tread-axis orientation (`Yaw = 0°` vs `Yaw = 90°`):** Both are geometrically valid via $D_2$ symmetry; visual comparison against `keel_after_6_hero_deck.jpg` favors `Yaw = 0°` (X-axis treads), while `CladTop:345` verbatim uses `Yaw = 90°` (Y-axis treads).
5. **Trench ramp `+15 cm` collision bevel (`L133–136`):** Existing geometry rises to `Z = 356.01 cm` at `X = ±1313.74 cm`; requires runtime grazing-angle check for Z-fighting against `FloorPlate`.

---

## 8. Deliverables, Replay Commands, Verification & SHA-256 Hashes

All files live exclusively under `docs/playtests/keel_deck_fit/`:

* `keel_deck_fit_oracle.py` — deterministic pure-Python stdlib oracle, SVG/PNG plan generator, and manifest validator (`--generate`, `--verify`, `--check-manifest <path>`).
* `keel_deck_fit_manifest.json` — machine-readable fit manifest (all 140 tile transforms in both `view6_yaw0` and `cladtop_yaw90`, symmetry pairs, overlaps, 10 ramps, 8 portals, budgets, palette, cameras, provenance hashes).
* `keel_deck_fit_plan.svg` (`68.0 KB`) & `keel_deck_fit_plan.png` (`42.9 KB`) — lightweight `1600 × 1050` dimensioned 2D plan, enlarged single-tile inset, Z cross-section, and budget/palette summary (visually inspected).
* `test_keel_deck_fit.py` — `22` executable tests (`8` positive including byte-identical replay determinism + `14` negative mutation tests rejecting missing tiles, duplicate extra/swapped tiles, shifted gaps, overscaled overlaps, slab overhang, broken X/Y mirror symmetry, excess tread height `+1.8 cm`, zero-lift Z-fighting, retained double-layer `FloorMetal`, `NaN`/`Inf` transforms, out-of-scope placement, collapsed `MI_SB_KeelMauveDark` materials, and center-skipped cutouts).

### Exact Replay & QA Commands

```bash
# 1. Regenerate manifest, SVG, and PNG and verify all fit invariants (exit 0)
python3 docs/playtests/keel_deck_fit/keel_deck_fit_oracle.py --generate --verify

# 2. Run all 22 positive, determinism, and negative-mutation tests (exit 0, 22/22 OK)
python3 docs/playtests/keel_deck_fit/test_keel_deck_fit.py

# 3. Validate any candidate manifest JSON against the oracle invariants (exit 0 on pass, 1 on fail)
python3 docs/playtests/keel_deck_fit/keel_deck_fit_oracle.py --check-manifest docs/playtests/keel_deck_fit/keel_deck_fit_manifest.json
```

### SHA-256 Checksums

**Generated deliverables (byte-identical across replays):**
* `docs/playtests/keel_deck_fit/keel_deck_fit_oracle.py`: `9405b85042b5ed7dff84080adaa652e99e3b37fd96cd6f5bdf5aca1946af5a6c`
* `docs/playtests/keel_deck_fit/test_keel_deck_fit.py`: `c4e8b00579af773ddcc1f11cd0a8a7c1686ba0c12ea0768e7fc55d4f5af66fd4`
* `docs/playtests/keel_deck_fit/keel_deck_fit_manifest.json`: `644a867ceb7c6b0e34089492eed9e3ca57665368143befc688886c65375555e1`
* `docs/playtests/keel_deck_fit/keel_deck_fit_plan.svg`: `cbf0378ef9fb795f24ccc2471baba5a0da1e5f86c1660979276de529bbf84837`
* `docs/playtests/keel_deck_fit/keel_deck_fit_plan.png`: `325b3cd72966411ddcb6117c3e2c6be9ef6c7753de40fe45dc9f3ffa14cb8724`

*(Input file SHA-256 hashes for all 8 parsed repository inputs are embedded inside `keel_deck_fit_manifest.json` under `provenance.input_files`.)*

### Conflicts / Branch Isolation Notes for QA (`t_b9885d08`)

* **Zero conflicts:** This commit adds files exclusively under `docs/playtests/keel_deck_fit/` atop `c91559ef1c7d29367ad0064d3cd1bf9396abd9c8`. No files in `Source/`, `Art/`, `Design/`, `Content/`, `Config/`, or `docs/COORDINATION.md` were touched.
* QA can read the manifest and validator directly via `git show visuals/keel-deck-fit:docs/playtests/keel_deck_fit/<file>` without merging.
