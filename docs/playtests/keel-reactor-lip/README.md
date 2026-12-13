# Keel ReactorCell Plinth: Offline Tighter Bevel Profile Proposal

- **Task:** `t_82c1ab24` (downstream QA: `t_94ca8bfd`)
- **Branch / Base:** `visuals/keel-reactor-lip` atop unchanged base `c91559ef1c7d29367ad0064d3cd1bf9396abd9c8`
- **Status / Verdict:** **OFFLINE PROPOSAL READY FOR QA (`PASS-offline` candidate, reversible docs/runner/evidence only)** — NOT a live defect report, NOT runtime, visual, performance, packaging, or integration acceptance, and NOT a recommendation based solely on a capsule or View 25. Zero production code, Blender scripts, FBX/uasset files, collision, lighting, doorways, or other art modified.

---

## 1. Exact Inputs & Lead #61 Reproduction

All inputs were verified on a clean checkout of `c91559ef1c7d29367ad0064d3cd1bf9396abd9c8`:

| Input | Path / Origin | Bytes | SHA256 |
| --- | --- | ---: | --- |
| Raw `ReactorCell` FBX (disk & `git show c91559ef:...`) | `Art/Export/MapKit/SM_SB_Kit_KeelShell_ReactorCell.fbx` | 320,268 | `7ffa382b2ddafb352a7199e43e469290d645f8939ecca4db34cf6410f5079ff3` |
| Lead #61 attachment zip (`t_d414fbe4`) | `~/.hermes/kanban/boards/shieldbreak/attachments/t_d414fbe4/keel-reactor-point-c91559e.zip` | 3,215 | `fb3a3c65156a68abe241f7bbaddb8e11cedde4008654971633e199729d2bea52` |
| `#61` member `reactor-point0445.py` | unpacked in scratch | 1,909 | `77d65cbf046b83e689381f4364cfdfa354a44d267a0255cd0636d08646f58554` |
| `#61` member `reactor-point0445.log` | unpacked in scratch | 1,540 | `314b2edc1d8826f8c4d6c76e761eda5028755b53c4d0a63ff5ccb68004989073` |
| `#61` member `reactor-point0445-readme.txt` | unpacked in scratch | 1,636 | `cc77e98fb0e6afec3844e0f36e7f5825c15cef3414ccc7fa7f26a8927e810032` |

- **Replay command:** `timeout -k 1s 10s nice -n 19 python3 -I -B <scratch>/keel_reactor_lip_replay/reactor-point0445.py` (from repo root) — **exit 0**.
- **Byte comparison:** Replayed stdout is `1,541` bytes vs archived `reactor-point0445.log` `1,540` bytes (`replayed == archived + b"\n"`, differing ONLY by the trailing LF as documented in `reactor-point0445-readme.txt`).
- **Confirmed `#61` witness:** At `gap = 0.5 cm`, `lift = 2.4 cm`, vertex `561` on `+X` `(104.050255, 0.0, 29.681982)` is inside the modeled upright `R = 40 cm`, `HH = 92 cm` rounded capsule by **`+1.395201 cm`**.
- **Key modeling caveat (matching `#61`):** `MIN_FLOOR_DIST = 1.9f` and `MAX_FLOOR_DIST = 2.4f` (UE 5.8 `CharacterMovementComponent.cpp:98-99`) are **modeling inputs, not observed play**. Point `561` is a single vertex — NOT the mesh maximum (exact swept face/edge penetration at `(0.5, 2.4)` is **`+1.466218 cm`**, `+0.071017 cm` deeper than point `561`), NOT a gameplay obstruction, NOT visible boot clipping, and NOT proof of runtime placement.

---

## 2. Exported Geometry, Transforms, Material Slots, Route/Mesh Gates & Layout Solids

### Exported FBX (`SM_SB_Kit_KeelShell_ReactorCell.fbx`, FBX 7400)
- **Units & transform:** `UnitScaleFactor = 1.0`, `UpAxis = +Z`, single `Geometry` node under `Model "ReactorCell"` with identity local transform (`Lcl Translation = (0,0,0)`, `Lcl Rotation = (0,0,0)`, `Lcl Scaling = (1,1,1)` — no baked scale/rotation distortion).
- **Totals:** `7,460` vertices, `7,328` polygons, `14,752` triangles, `42` connected components, `7` material slots:
  - `M_ShellSteel`: `2,654` polys / `5,332` tris (includes **plinth comp 0**: `754` verts / `752` polys / `1,504` tris — 100% `M_ShellSteel`)
  - `M_ShellHull`: `3,488` polys / `6,976` tris
  - `M_ShellGrate`: `480` polys / `960` tris
  - `M_ShellPlate`: `416` polys / `704` tris
  - `M_ShellGlowAmber`: `238` polys / `644` tris
  - `M_ShellGlowCyan`: `42` polys / `108` tris
  - `M_ShellGlowBlue`: `10` polys / `28` tris
- **Plinth isolation & joins:** Connected component `0` (`Z in [0.033403, 61.967598] cm`, `X,Y in [-111.887482, +111.887482] cm`) is completely isolated topologically from all `41` non-plinth components. The `5` components reaching below `Z = 65 cm` are:
  - `comp 1` (central core): `X,Y in [-55.9885, +55.9885]`, `Z_min = 60.0148 cm`
  - `comp 13, 18, 23, 28` (4 corner struts): `|X|,|Y| in [60.1607, 95.8393]`, `Z_min = 60.0250 cm`
- **Blender source cross-check (read-only):** `Art/blender/build_keel_depth.py:798-799` builds the stock plinth as a Catmull-Clark level-1 loft (`bevel=2.0`, `ShellSteel`) over `_ring(112,112,34,0)`, `_ring(112,112,34,14)`, `_ring(104,104,30,26)`, `_ring(96,96,28,62)`.

### Current Route, Mesh Gates, Placement & Fallback (`c91559ef`)
- `Source/Shieldbreak/Player/ShieldbreakCharacter.cpp:98`: `GetCapsuleComponent()->InitCapsuleSize(40.f, 92.f)` -> upright capsule radius `40 cm`, half-height `92 cm`, vertical spine segment `Z in [40 + lift, 144 + lift]`.
- `Source/Shieldbreak/Game/ShieldbreakArena.cpp:103-106`: `KeelShellOn("Keel")` requires `!-SBNoKeelShell && !-SBNoKeelAlienSlice && LoadKeelShell("WallBay") != nullptr`.
- `Source/Shieldbreak/Game/ShieldbreakArena.cpp:2459-2486, 2597-2626`: `BuildKeelDepth` runs on non-dedicated server when `KeelShellOn("Keel") && !-SBNoKeelDepth`. Places `6` identity-rotation, unit-scale instances of `SM_SB_Kit_KeelShell_ReactorCell` at `(±500, -2800, 0)`, `(±250, -2367, 0)`, `(±250, -3233, 0)` with `ECollisionEnabled::NoCollision`, `SetCastShadow(false)`, `bAffectDistanceFieldLighting = false`. When `ReactorCell` loads, the `6` matching `200 x 200 x 600 cm` solid blocks in `ShieldbreakMapsData.cpp` are hidden (`SetVisibility(false)`, `bAffectIndirectLightingWhileHidden = true`) while keeping their full gameplay collision; `Dressed` (`L1667-1674`) skips wall cladding on those 6 blocks.
- `Source/Shieldbreak/Game/ShieldbreakMapArt.cpp:755-771`: When `ReactorCell` is absent or `-SBNoKeelDepth` / `-SBNoKeelShell` / `-SBNoKeelAlienSlice` is set, `bDepthCells` is false and Keel falls back to `AlienPylon` (or `ReactorPylon` with `-SBNoKeelAlienPylons`) while the 6 solid blocks stay visible.

### Generated Layout & Nearby Solids
- `Design/maps/shieldbreak_maps.py --check` -> **exit 0** (`Keel OK: 109 blocks, 41 cover-pass, 22 ramps, 2 lifts, 10 spawns; 2% exposed`).
- All `6` hidden solid `200 x 200 x 600 cm` blocks sit on `FloorZ = 0.0 cm`.
- **Minimum inter-cell clear gap** between adjacent `200 x 200` reactor blocks: **`238.30 cm`** (well above two `80 cm` capsule diameters).
- **Nearest non-reactor solids within `400 cm`:** metal columns `#107/#108` at `229.98 cm` XY gap, upper band wall blocks `#59/#60` (`Z >= 450 cm`) at `237.00 cm` XY gap, south wall `#2` at `267.00 cm` XY gap. None interact with the `<= 11.89 cm` plinth lip.

---

## 3. Reversible Offline Plinth-Only Profile Proposal

Tested strictly on an **in-memory copy** of the exported FBX vertices (`comp 0` only — no new production mesh):

- **Exact radial scale function** applied symmetrically to `(x, y)` of **plinth component `0` vertices only** (`z' = z`, all `41` non-plinth components bitwise identical):
  - `z <= 8.5 cm`: `s(z) = 1.0` (preserves full `±111.8875 cm` stepped base foot and floor contact)
  - `z >= 54.5 cm`: `s(z) = 1.0` (preserves upper collar and all strut/core join zones `Z >= 60.01 cm`)
  - `8.5 < z < 54.5 cm`: `s(z) = 1.0 - 0.045 * smoothstep(u)` where `u = (z - 8.5) / (22.0 - 8.5)` for `z <= 22.0` and `u = (54.5 - z) / (54.5 - 22.0)` for `z > 22.0`, `smoothstep(t) = t^2 * (3 - 2t)`.
  - Peak radial tuck: **`-4.5%`** at `z_pk = 22.0 cm` (`-4.6804 cm` on the `+X` mid-face at `Z = 20.4735 cm`, max 3D XY displacement `5.845813 cm` at the chamfered diagonal corner).
- **Offset / missed control (`control_offset_high`):** Same `-4.5%` smoothstep shifted `+18.0 cm` upward (`z_lo = 26.5, z_pk = 40.0, z_hi = 72.5 cm`). Deliberately misses the `Z in [12, 26] cm` lower shoulder while also undercutting the upper collar (`-1.42 cm` at `Z = 60.04 cm`).

### Dimensioned Before / After Section (`+X` Mid-Face Seam, `Y = 0 cm`)

See dimensioned vector diagram: [`plinth_section_before_after.svg`](plinth_section_before_after.svg).

| Height `Z` (cm) | Stock `X` (cm) | Proposed `X` (cm) | Proposed Delta (cm) | Offset Control `X` (cm) | Control Delta (cm) | Zone |
| ---: | ---: | ---: | ---: | ---: | ---: | --- |
| `0.1198` | `81.3934` | `81.3934` | `+0.0000` | `81.3934` | `+0.0000` | Floor base (unchanged) |
| `3.7591` | `111.8875` | `111.8875` | `+0.0000` | `111.8875` | `+0.0000` | Stepped foot lip (unchanged) |
| `8.2058` | `111.8212` | `111.8212` | `+0.0000` | `111.8212` | `+0.0000` | Stepped foot top (unchanged) |
| `13.9993` | `110.7152` | `108.9085` | `-1.8067` | `110.7152` | `+0.0000` | Lower shoulder (control misses) |
| `20.4735` | `107.8325` | `103.1521` | `-4.6804` | `107.8325` | `+0.0000` | Peak bevel tuck (control misses) |
| `29.6820` | `104.0503` | `100.0291` | `-4.0211` | `103.3925` | `-0.6577` | Lead `#61` `v561` height |
| `42.8051` | `100.3470` | `99.0136` | `-1.3333` | `95.9265` | `-4.4205` | Upper bevel taper |
| `54.6041` | `97.5309` | `97.5309` | `+0.0000` | `95.0042` | `-2.5267` | Upper collar (proposed unchanged) |
| `60.0372` | `96.1041` | `96.1041` | `+0.0000` | `94.6840` | `-1.4201` | Strut join height (proposed unchanged) |
| `61.9676` | `0.0000` | `0.0000` | `+0.0000` | `0.0000` | `+0.0000` | Plinth top cap (unchanged) |

---

## 4. Rounded-Capsule Clearance Matrix (Swept Faces, Edges & Vertices)

Evaluated with an **exact 3D analytic swept-face triangle-to-capsule distance solver (Method 1)** across the entire `t in [-100, +100] cm` block face on **all four sides (`+X`, `-X`, `+Y`, `-Y`)**, checking faces, edges, and vertices (not just vertices or AABB). **Four-side max spread is `0.000000 cm`** for all three variants (`stock`, `proposed`, `control_offset_high`).

Sign convention: **positive (`+`) = penetration inside the `R40 HH92` capsule; negative (`-`) = clear outside the capsule.**

| Gap (cm) | Floor Lift (cm) | Stock Plinth (cm) | Proposed Plinth (cm) | Proposed Full Mesh (cm) | Offset Control Plinth (cm) | Notes |
| ---: | ---: | ---: | ---: | ---: | ---: | --- |
| `0.0` | `0.0` | `+2.825837` (edge) | **`-0.154248`** (vert @ `t=±75.75`) | **`-0.016609`** (hoop `Z=100`) | `+2.544114` (edge) | Worst contact case; proposed clears everywhere |
| `0.0` | `1.9` | `+2.103967` (edge) | **`-0.794380`** | **`-0.016609`** (hoop `Z=100`) | `+1.718922` | `MIN_FLOOR_DIST` input |
| `0.0` | `2.4` | `+1.947424` (edge) | **`-0.832957`** | **`-0.016609`** (hoop `Z=100`) | `+1.501767` | `MAX_FLOOR_DIST` input |
| `0.5` | `0.0` | `+2.363330` (edge) | **`-0.536312`** | **`-0.516609`** (hoop `Z=100`) | `+2.093732` | `0.5 cm` solid clearance |
| `0.5` | `1.9` | `+1.641460` (edge) | **`-1.292890`** | **`-0.516609`** (hoop `Z=100`) | `+1.268541` | `MIN_FLOOR_DIST` input |
| `0.5` | `2.4` | `+1.466218` (edge) | **`-1.331467`** (edge) | **`-0.516609`** (hoop `Z=100`) | `+1.051385` | `#61` case (`v561` was `+1.395201`; edge is deeper) |
| `1.0` | `0.0` | `+1.900823` (edge) | **`-0.920919`** | **`-0.920919`** (plinth) | `+1.643351` | `1.0 cm` solid clearance |
| `1.0` | `1.9` | `+1.178953` (edge) | **`-1.791399`** | **`-1.016609`** (hoop `Z=100`) | `+0.818159` | `MIN_FLOOR_DIST` input |
| `1.0` | `2.4` | `+0.988987` (edge) | **`-1.829976`** | **`-1.016609`** (hoop `Z=100`) | `+0.601004` | `MAX_FLOOR_DIST` input |
| `13.0` | `0.0` | `-9.051136` (edge) | **`-10.722391`** | **`-10.722391`** | `-9.051136` | Far/separated control: all clear |
| `13.0` | `1.9` | `-9.921222` | **`-11.757319`** | **`-11.757319`** | `-9.949785` | Far/separated control: all clear |
| `13.0` | `2.4` | `-10.111188` | **`-12.029765`** | **`-12.029765`** | `-10.186271` | Far/separated control: all clear |

### Independent Controls & Challenges
1. **Second nearest-point method (Method 2 — Ericson 3D closest-point-on-triangle + 42-step golden-section spine refinement):** Cross-checked across all `3` variants x `4` sides x `4` key `(gap, lift)` cases (`48` checks) at both the exact Method-1 witness tangent `t` and fixed `Y = 0`:
   - Max absolute difference between Method 1 and Method 2 at witness `t`: **`0.000000000 cm`**.
   - **Notable finding:** At `proposed (gap=0, lift=0)`, a naive `Y = 0`-only section reports `-0.530324 cm` clear, whereas full swept 3D testing catches the Catmull-Clark bevel shoulder at `t = ±75.7477 cm` (`tri 200`, `X = 109.421, Z = 13.975`), which is still clear by **`-0.154248 cm`**.
2. **Deliberately wrong full-radius flat-bottom cylinder control (`Z in [lift, 2*HH + lift]`):** Reports **`+11.887482 cm`** penetration at `(gap=0, lift=0)` and **`+11.387482 cm`** at `(0.5, 2.4)` on **both stock and proposed** (hitting the preserved stepped base foot at `Z = 3.7591 cm, X = 111.8875 cm`). This confirms the proposal does not rely on flattening the stepped base foot and that a flat cylinder cannot substitute for the rounded capsule bottom hemisphere.
3. **45-degree block corner check (all 4 corners `(±1, ±1)`):** `-8.350680 cm` clear at `(gap=0, lift=0)` on both stock and proposed (generous clearance from the chamfered octagon corners; zero degradation).

---

## 5. Topology, Winding, Bounds, Joins & Non-Plinth Invariants

| Check | Stock | Proposed | Verdict |
| --- | --- | --- | --- |
| Total vertices / polys / tris / slots | `7,460 / 7,328 / 14,752 / 7` | `7,460 / 7,328 / 14,752 / 7` | Identical |
| Plinth (`comp 0`) verts / polys / tris / slot | `754 / 752 / 1,504 / ['M_ShellSteel']` | `754 / 752 / 1,504 / ['M_ShellSteel']` | Identical |
| Non-plinth vertices changed (`6,706` verts across `41` comps) | — | **`0`** (max delta `0.0 cm`) | Bitwise identical |
| Plinth base vertices changed (`Z <= 8.5 cm`) | — | **`0`** | Footprint preserved |
| Plinth collar/join vertices changed (`Z >= 54.5 cm`) | — | **`0`** | Strut/core joins untouched |
| Plinth vertices adjusted (`Z in [10.6768, 42.8540] cm`) | — | `320` (max XY `5.845813 cm`, max Z `0.0 cm`) | Strictly localized |
| Plinth Euler characteristic (`V - E + F`) | `2` | **`2`** | Closed genus-0 manifold |
| Plinth non-manifold edges / orientation mismatches | `0 / 0` | **`0 / 0`** | Clean manifold |
| Plinth signed volume (`cm^3`) / winding sign | `-2,570,922.674` | `-2,484,274.595` (`-3.3703%`, same sign) | Winding preserved |
| Plinth flipped triangles / min area / min normal dot | `0` | **`0`** / `0.492895 cm^2` / `0.866967` | Smooth, no folds |
| 8-fold symmetry max error (cm) | `<= 2.5e-5` | `2.4633e-05` | Symmetric |
| Full mesh & plinth AABB (`X, Y, Z` cm) | `[-111.8875, 111.8875]^2 x [0.0334, 602.0]` | `[-111.8875, 111.8875]^2 x [0.0334, 602.0]` | Identical bounds |

---

## 6. Limits, Non-Goals & Preserved Scope

- **Not a live defect:** Lead #61 and this study model the static exported FBX against the `R40 HH92` upright capsule and UE 5.8 `MIN/MAX_FLOOR_DIST` constants offline. No in-engine runtime play, boot visibility, or live placement was measured or claimed.
- **No production changes:** Collision blocks, lighting, doorways, `Art/blender/build_keel_depth.py`, `SM_SB_Kit_KeelShell_ReactorCell.fbx`, `.uasset` files, and C++ code are completely untouched.
- **No acceptance claims:** No Windows/Unreal/Blender/render execution, no FPS/visual/packaging/integration acceptance, no push, merge, or release.
- **Reversibility:** Everything lives strictly under `docs/playtests/keel-reactor-lip/` plus one entry in `docs/COORDINATION.md`.

---

## 7. Exact Commands, Exit Codes & Closed Artifact Hashes

```bash
nice -n 19 timeout -k 5s 120s python3 -I -B \
  docs/playtests/keel-reactor-lip/verify_reactor_plinth_proposal.py \
  --repo . \
  --out-dir docs/playtests/keel-reactor-lip \
  --scratch-dir "$TMPDIR/keel_reactor_lip_replay" \
  > docs/playtests/keel-reactor-lip/runner_output.log 2>&1
# Exit code: 0
```

| Artifact (`docs/playtests/keel-reactor-lip/...`) | SHA256 |
| --- | --- |
| `verify_reactor_plinth_proposal.py` | `7119da8e0bd94c7278d3ede87cf88b812706703b4e06b93263c44e5871eecdf4` |
| `reactor_plinth_study.json` | `27f744e8506ac7abb6bde42e2f8a2f7a08d0bea0499e7bf1504aeedb8fb212b7` |
| `plinth_section_before_after.svg` | `6a6003d04188729e997a0d5223bc969b6d68f74a08814b4e4cbea780df34b7d2` |
| `runner_output.log` | `c593a61ac445a8f96cffdb4f8faf2c5981ae7da4d1cd95ad11586b8542b294be` |
