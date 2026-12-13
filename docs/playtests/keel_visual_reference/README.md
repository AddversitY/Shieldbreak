# Keel Offline Visual Comparison Guide (Pre-QA Reference Kit for `t_97bce31f`)

**Prepared by:** `shieldbreak-visuals` (task `t_893c1efa`)  
**Branch & Base Commit:** `visuals/keel-qa-reference` @ `c91559ef1c7d29367ad0064d3cd1bf9396abd9c8`  
**Target QA Gate:** `t_97bce31f` (*Keel independent QA: corrected default, painted fallback and #25 follow-ups*)

> **Strict Evidence Boundary:** This directory is **offline preparation only**. It contains **no fresh `c91559ef` Unreal captures**, **no FPS measurements or verdicts**, and **no QA signoff**. No Windows tools, Unreal Editor, Blender rendering, game/asset/camera edits, or network operations were run. All fresh `c91559ef` comparison slots in `keel_visual_reference_sheet.jpg` and `keel_visual_checklist.json` remain intentionally empty for `t_97bce31f`.

---

## 1. Files in This Directory

| File | Role |
| --- | --- |
| `keel_visual_reference_sheet.jpg` | Annotated visual comparison sheet (2560×6269 px, RGB JPEG) mapping historical Unreal stills, Blender Cycles authored references, explicit missing/incomparable panels, normalized inspection ROIs, and empty fresh `c91559ef` QA capture slots. |
| `keel_visual_checklist.json` | Machine-readable single source of truth for `t_97bce31f`: exact camera coordinates (`ShieldbreakSelfTest.cpp`), runtime CLI controls (`ShieldbreakArena.cpp`), complete provenance/dimensions/SHA-256 inventory of all 20 checked-in source images, normalized `[x0, y0, x1, y1]` inspection ROIs (including Blender→Unreal X-mirror hints), empty fresh capture slots, and missing/incomparable evidence ledger. |
| `build_keel_visual_reference.py` | Local deterministic generator and strict validator (Python 3 + Pillow + DejaVu fonts). |
| `README.md` | This guide. |

---

## 2. Reproducible Generation & Validation

Run from the repository root:

```bash
# Regenerate keel_visual_reference_sheet.jpg and run full validation + reopen check
python3 docs/playtests/keel_visual_reference/build_keel_visual_reference.py

# Validate checklist, paths, dimensions, SHA-256s, ROI bounds, C++ cameras, and CLI flags only
python3 docs/playtests/keel_visual_reference/build_keel_visual_reference.py --verify-only
```

Validation enforces all of the following (and exits non-zero on any mismatch):
1. All 20 checked-in images across `docs/playtests/2026-12-08_keel_canopy_ribs/` and `docs/playtests/2026-12-11_keel_breach_ribs/` exist on disk and match recorded pixel dimensions, byte sizes, and SHA-256 digests.
2. All 12 view camera definitions (`from_cm`, `look_at_cm`, and exact line numbers) match `Source/Shieldbreak/Test/ShieldbreakSelfTest.cpp`.
3. All 6 CLI flag symbols (`SBKeelCanopyDepth`, `SBNoKeelCanopyDepth`, `SBKeelPaintedSpace`, `SBKeelFlatSpace`, `SBKeelLegacyDeepSpace`) exist in `Source/Shieldbreak/Game/ShieldbreakArena.cpp`.
4. All 59 normalized ROI bounding boxes satisfy `0.0 <= x0 < x1 <= 1.0`, `0.0 <= y0 < y1 <= 1.0`, finite coordinates, unique IDs per view, and exact `ue_mirrored_x_hint` symmetry (`x_ue = 1.0 - x_blender`) where applicable.
5. All 22 fresh `c91559ef` capture slots in `keel_visual_checklist.json` are empty (`captured_path: null`, `captured_sha256: null`).

### Reviewing Fresh Captures During `t_97bce31f` (Direct Evidence Only; `--fresh-*-dir` Refused)

The legacy `--fresh-default-dir`, `--fresh-flat-dir`, and `--fresh-painted-dir` options are **explicitly unsupported and refused** (exit code `2` with an actionable error before reading/writing any output, including under `--verify-only`), and the wildcard image loader has been removed from `build_keel_visual_reference.py`. Because this offline script cannot authenticate capture commit SHA, runtime CLI arm, camera coordinates, or engine logs, it will never composite or stamp unauthenticated or historical images as fresh captures.

During `t_97bce31f`, review fresh captures directly from the per-SHA QA archive instead of compositing them into this sheet:
1. Open the raw per-SHA `1280×720` PNGs directly for each arm (`default`, `-SBNoKeelCanopyDepth`, `-SBKeelPaintedSpace` / `-SBKeelFlatSpace`, and any opt-in diagnostic arms).
2. Pair every PNG with its recorded CLI arm flags, exact camera coordinates (`Source/Shieldbreak/Test/ShieldbreakSelfTest.cpp`), `events.txt` / engine log lines (e.g., `Keel depth: ... 28 lamps.` and `Keel windows: painted-fallback (M_SB_KeelSpace) (glass=off).`), and SHA-256 digests.
3. Use `keel_visual_checklist.json` and the unfilled historical `keel_visual_reference_sheet.jpg` strictly as read-only ROI, camera, and provenance reference. Both files remain preserved byte-identically with all 22 fresh capture slots empty (the preserved View 30 historical footer text on `keel_visual_reference_sheet.jpg` that mentions `--fresh-default-dir` is superseded by the script's explicit refusal). This offline guide must not block live QA using direct evidence.

---

## 3. View Checklist Summary (`Source/Shieldbreak/Test/ShieldbreakSelfTest.cpp`)

All ROI coordinates are normalized `[x0, y0, x1, y1]` with top-left origin `(0, 0)`.

| View | `SelfTest.cpp` Line | Camera (`From -> LookAt` cm) | Checked-In Reference (Rendered vs Authored) | Key Inspection Regions & Pass Criteria |
| --- | ---: | --- | --- | --- |
| **`13_hero_bridge`** | L4132 | `(-4000, 900, 520) -> (-5200, 0, 1000)` | **RENDERED — UE 5.8 Historical (`f1f7da8`, 1280×720):** `keel_after_13_hero_bridge.jpg` | Dark flat canopy recess (`C1`), 3 in-frustum `ShellLamp` discs (`F1..F3`), 0 vault hotspot (`H1`), foreground console dimmed from `0.15` white slab to `0.06` (`S1`), unchanged bridge sightlines (`G1`, `W1`). Default == `-SBNoKeelCanopyDepth`. |
| **`18_hero_overwatch`** | L4137 | `(-4000, -1000, 540) -> (-5000, 200, 760)` | **RENDERED — UE 5.8 Historical (`f1f7da8`, 1280×720):** `keel_after_18_hero_overwatch.jpg` | Dark flat canopy recess (`C1`), 2 in-frustum `ShellLamp` discs (`F1..F2`), 0 left-vault hotspot (`H1`), foreground console dimmed to `0.06` (`S1`), clean space viewport near moon (`W1`), unchanged archway sightline (`G1`). |
| **`21_hero_canopy`** | L4145 | `(-4000, -1600, 620) -> (-4500, 300, 820)` | **RENDERED — UE 5.8 Historical (`f1f7da8`, 1280×720):** `keel_after_21_hero_canopy.jpg` | **Primary 4-disc fixture check:** all 4 `ShellLamp` discs (`F1..F4`) visible inside dark flat recess (`C1`), 0 port-vault coffer uplight hotspot (`H1`), helm console screens `0.06` (`S1`), unchanged archway sightline (`G1`). |
| **`28_hero_parallax_a`** | L4161 | `(-500, 3150, 820) -> (-100, 4150, 1120)` | **RENDERED — UE 5.8 Historical Defects (`f1f7da8`, 1280×720):** `keel_after_28_hero_parallax_a.jpg` | **10 m translation Station A:** moving grey glare disc (`D1`, center `0.374, 0.500`), cream crescents (`D2..D3`), and blocky dark debris wedge over planet (`D4`) must be **100% absent** in Default, `-SBKeelPaintedSpace`, and `-SBKeelFlatSpace`. Log: `Keel windows: painted-fallback (M_SB_KeelSpace) (glass=off).` |
| **`29_hero_parallax_b`** | L4162 | `(500, 3150, 820) -> (900, 4150, 1120)` | **RENDERED — UE 5.8 Historical Defects (`f1f7da8`, 1280×720):** `keel_after_29_hero_parallax_b.jpg` | **10 m translation Station B (same orientation):** left-edge glare exit (`D1`), right-edge glare lobe (`D2`), shifted crescents (`D3..D4`), and wedge (`D5`) **100% absent**. Mullion (`M1`) shifts right; painted planet (`P1`) & moon (`P2`) stay stationary (**do NOT require parallax from painted sky**). |
| **`22_hero_ribs`** *(revised)* | L4148 | `(-580, 2400, 180) -> (1250, 2920, 880)` | **AUTHORED — Blender Cycles (`ad69b9ab`, 1600×900, X-mirrored):** `breach_01_view22_floor.jpg`<br>**INCOMPARABLE Legacy UE Still:** `keel_after_22_hero_ribs.jpg` (`(-2000,2300,250)` inside `TallColumn`) | Unobstructed floor shot; document exact camera vs BOTH older 22s (legacy `(-2000,2300,250)` and un-ported `81f21a2` `(-550,2200,170)`). Verify ceiling-hanging `TornRib` (6,360 tris, 7.14 m tip) vs floor-to-ceiling `TallColumns`, open `CatwalkTruss` (2,212 tris, 5.23 m headroom), and clean painted window. |
| **`11_hero_breach`** | L4130 | `(-700, 2500, 820) -> (1200, 3600, 1050)` | **MISSING Historical UE Still in repo.**<br>**AUTHORED — Blender Cycles (`ad69b9ab`, 1600×900, X-mirrored):** `breach_03_view11_matched.jpg` | Verify segmented ceiling-hanging `TornRibs`, open `CatwalkTruss` fascia/underside, catwalk pickup & floor aisle readability, 0 extra Breach practical glare, clean painted north window. |
| **`30_hero_breach_bridge`** *(new)* | L4164 | `(-3350, 3200, 810) -> (600, 2720, 840)` | **MISSING Historical UE Still (new camera in `c19d182`).**<br>**AUTHORED — Blender Cycles (`ad69b9ab`, 1600×900, X-mirrored):** `breach_02_bridge_catwalk.jpg` | Verify elevated catwalk-bridge vista, receding ceiling-hanging `TornRib` bays (distinct from `TallColumns`), and clean painted north window. |
| **`6_hero_deck`** | L4125 | `(-1800, 1400, 520) -> (0, 0, 520)` | **RENDERED — UE 5.8 Historical (`f1f7da8`, 1280×720):** `keel_after_6_hero_deck.jpg` | #25 recheck: girder truss lamp strips (`F1`), brighter top-left curved fixture strip (`H1`), far-right portal landmark (`G1`). |
| **`25_hero_reactor`** | L4154 | `(120, -2560, 170) -> (-80, -2950, 1250)` | **MISSING in repo** (recheck against archived #25 QA evidence) | #25 recheck: Galleries reactor crown & warm reactor cell lamps. |
| **`26_hero_door_in`** | L4157 | `(-3850, 1650, 520) -> (-4600, 1650, 480)` | **MISSING in repo** (recheck against archived #25 QA evidence) | #25 recheck: red bridge `+Y` side door inward clearance. |
| **`27_hero_door_out`** | L4158 | `(-4550, 1650, 520) -> (-3600, 1650, 480)` | **MISSING in repo** (recheck against archived #25 QA evidence) | #25 recheck: red bridge `+Y` side door outward clearance beside overwatch stairs. |

---

## 4. Missing & Incomparable Evidence Ledger

1. **Fresh `c91559ef` captures (all views):** Not yet captured; all 22 fresh slots remain intentionally empty awaiting `t_97bce31f`.
2. **`c6e0009` accepted flat / rejected default canopy pairs (`t_af219d3c` / `t_d414fbe4`):** External QA captures, **not checked into this repository**. Historical `2026-12-08` (`f1f7da8`) stills provide same-camera structural flat-canopy ROI anchors only (they predate `ShellScreen 0.06` and painted-window fallback).
3. **Three different View 22 cameras (INCOMPARABLE):**
   - Legacy `f1f7da8`/`c6e0009`: `(-2000, 2300, 250) -> (0, 2700, 1250)` — sat 25 cm inside `TallColumn_400x300x1500` (~80% dark occlusion).
   - Intermediate `81f21a2` (not ported, no still here): `(-550, 2200, 170) -> (0, 2600, 1150)`.
   - Current `c91559ef` revised camera: `(-580, 2400, 180) -> (1250, 2920, 880)`.
   Never cross-compare pixels or FPS across different cameras.
4. **Blender Cycles authored targets vs Unreal 5.8 renders (NOT DIRECTLY COMPARABLE AS QA EVIDENCE):**
   - `docs/playtests/2026-12-11_keel_breach_ribs/breach_01..05_*.jpg` are `1600×900` offline Blender 5.3 Cycles (96 samples, AgX) art/composition targets from `ad69b9ab`, **not** Unreal Engine `1280×720` deferred renders.
   - Horizontal screen chirality mirrors between Blender (RH Z-up) and Unreal (LH Z-up): `x_ue ≈ 1.0 - x_blender`. Both Blender boxes (`bbox`) and pre-mirrored Unreal hints (`ue_mirrored_x_hint`) are stored in `keel_visual_checklist.json`.
5. **Historical Unreal stills absent from checked-in playtests:** `11_hero_breach`, `30_hero_breach_bridge`, `25_hero_reactor`, `26_hero_door_in`, and `27_hero_door_out` have no checked-in Unreal stills in this repository.
6. **Legacy `-SBNoKeelDepth` `keel_before_*` stills:** Archived in `keel_visual_checklist.json` for completeness; they omit `CommandCanopy` entirely and are **not** a flat-canopy acceptance target (though `keel_before_28/29` confirm window defects persisted under `-SBNoKeelDepth` prior to `205bf90`).
7. **Photo-window parallax (`M_SB_KeelPhotoSpace` + NASA textures):** **Untested** without Vincent authorization; no photo assets are tracked.
8. **Untested symmetric mirrors:** Red-side cameras (`6, 13, 18, 21, 26, 27`) do not cover the `+X` blue bridge canopy/consoles or opposite doors; disclose explicitly in `t_97bce31f`.
9. **FPS & frame times:** Not measured here; repeated controlled fixed-view (`3_spawn`) and four-bot FPS/frame times with warmup and smoke failures belong exclusively to `t_97bce31f`.
