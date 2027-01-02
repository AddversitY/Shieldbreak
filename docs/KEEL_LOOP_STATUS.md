# Keel Finish Loop — Status & Desktop Test Plan

**Loop base:** `mm/keel-loop/base` at `02382331` (`#44` `26df4868` merged with `#41` desktop fixes `36a480d8`; upstream `main` at `43ea610b`).
**Integrated loop branch:** `mm/keel-loop/keel` at `7071763b`. `5a2840c0` and then `7071763b`, which adds the last two code changes (`8498724e`, `789109da`), were built and tested on the desktop (section 2a).
**Updated:** 2027-01-01, late evening (docs only; desktop results as reported by the loop coordinator).
**Target:** Finish Keel visually and fix the awkward doors/stairs minimally, with **no FPS regression** against the **78.1 FPS** pre-beauty 1080p fixed-view target.

---

## 1. What is already in the Keel base (`02382331`)

### From draft PR #41 (`69ef2bef` + desktop fixes `36a480d8`)

- **Lumen FPS trim** (on by default; `-SBNoKeelFpsTrim` disables):
  - Raises reflection roughness cutoff to `0.38` (was `0.40`, `-SBKeelReflectRough=`).
  - Sets Lumen scene lighting update speed to `0.5` (was `1.0`, `-SBKeelBounceSpeed=`).
  - Details: [KEEL_FPS_RECOVERY.md](KEEL_FPS_RECOVERY.md).
- **Four visual rough-spot fixes** (on by default; `-SBNoKeelRoughFix` disables):
  - Breach wall lamps moved/narrowed/dimmed (view 23), calmer canopy finish (views 13 & 18), panelled ramp sides with purple band (view 7), less mottled graphite wall panels (view 18).
  - Details: [KEEL_VISUAL_TOUCHUPS.md](KEEL_VISUAL_TOUCHUPS.md).
- **Photo-space windows (opt-in):**
  - Shipping default remains painted `M_SB_KeelDeepSpace`.
  - `-SBKeelPhotoSpace` opts in to `M_SB_KeelPhotoSpace` (NASA public-domain sources), falling back to `M_SB_KeelDeepSpace` with `FALLBACK` logged if missing/broken.
  - `-SBKeelPaintedSpace`, `-SBKeelSpaceOff`, `-SBKeelFlatSpace` select the other modes.
  - `Tools/create_keel_photo_space.py` uses derivative-aware mip sampling, brightness cap, optional `NebulaGain` (`-SBSpaceNebula=`) and `PlanetScale` (`-SBSpacePlanetScale=`).
  - `docs/KEEL_FINISH_PLAN.md` authored.
- **Desktop fixes (`36a480d8`):**
  - Moved the Keel window material check onto the map tour and fixed the Moon URL in `Tools/DownloadSpacePhotos.ps1`.
  - Imported opt-in NASA assets (LFS): `M_SB_KeelPhotoSpace`, `T_SB_SpaceStars` (BC6H 8192×4096, 43,712 KB), `T_SB_SpacePlanet` (DXT1 4096×2048, 5,504 KB), `T_SB_SpaceMoon` (DXT1 4096×2048, 5,504 KB) — **53.44 MiB total** (under the 80 MiB budget).
  - Added credits in [ASSET_CREDITS.md](ASSET_CREDITS.md) and recorded runs in [desktop-2026-12-30.csv](playtests/2026-12-28_keel_space_windows/desktop-2026-12-30.csv).

### From draft PR #44 (`26df4868`, `cursor/roadmap-batch-b-e7ba`)

- **Keel visual pass 2** (on by default; `-SBNoKeelPass2` restores `#41`):
  - Lighter, rougher shared graphite wall plates (tint `0.082/0.085/0.099` → `0.104/0.108/0.122`; roughness `0.41–0.52` → `0.46–0.56`).
  - Calmer brushed steel on canopy (`0.20 → 0.41`, contrast `1.15 → 0.55`), torn ribs and catwalk trusses (`0.21 → 0.41`, contrast `1.18 → 0.55`).
  - Neutral silver bridge trim (`0.44, 0.44, 0.44`, roughness `0.45`) replacing legacy team colours (`-SBKeelTeamTrim` + `-SBNoKeelPass2` restores old colours). Loop 3 made both sides amber at 44%.
  - Pearl wall/column seam lines (`0.125, 0.115, 0.145`, roughness `0.45`, `-SBKeelPurpleLines` restores old purple lines).
  - Details: [KEEL_VISUAL_PASS2.md](KEEL_VISUAL_PASS2.md).
- **FPS diagnostics & shot tooling:**
  - Automatic UE `CsvProfile` around the 20 s Keel fixed-view window (`-SBNoCsvProfile` disables).
  - Optional post-benchmark white/black armour visibility views (`-SBArmorShots` / `-SBArmourShots`: `37_armor_deck`, `38_armor_trench`, `39_armor_bridge`).
  - Fixed FPS timer clock precision in self-test, trench pair placement, capture checks, and CSV/noise statistics.
  - Updated `Tools/MeasureKeelWindows.ps1` (`-Mode Windows|Bisect|Pass2|Bots`), `Tools/CompareShots.ps1`, and `Tools/contact_sheet.ps1`.
  - Details: [KEEL_MEASURING.md](KEEL_MEASURING.md).
- **Status:** Written uncompiled. First built and tested in this loop as part of the base (section 2a). Not measured against `-SBNoKeelPass2`, and no visual approval.

---

## 2. This loop's changes (`mm/keel-loop/keel`)

All changes below sit on top of `mm/keel-loop/base` (`02382331`). They were written uncompiled in the cloud; section 2a says what the desktop has since verified. The per-change descriptions below are the authors' notes.

### Traversal fixes (Claude Opus 5.6, `8b055fd0`)

- **Toggle:** `-SBNoKeelTraversalFix` restores the old geometry and dressing. It changes collision. Since Keel loop 2 the server's setting wins: a client started with another one rebuilds its map to match.
- **Code:** `Source/Shieldbreak/Game/ShieldbreakArena.cpp` (blocks marked `Keel traversal fix begin/end`; overwatch stair foot adjustment applied at runtime in `WidenOverwatchStairFoot` so the toggle works — `Design/maps/shieldbreak_maps.py` and `ShieldbreakMapsData.cpp` still say `4100` until approved).
- **Two worst offenders fixed:**
  1. Leaning `78 cm` parapet/slab with a glow line crossed the full width of the top step of the Breach catwalk stairs and Galleries walkway stairs (plus a hull bay and two ribs standing on the catwalk steps).
  2. Flank doors opened straight onto stairs with a `6 cm` bump in the doorway, a raised edge strip across it, and a sill overhanging the steps.
- **Summary of fixes (offline Python check of placement and mesh bounds; no Unreal run):**
  - Ramp tops no longer overlap the landing by `5.9–6.7 cm` (`AddRamp`, all 22 Keel ramps; low end unchanged).
  - Removed 2 wall bays and 4 ribs standing on the Breach catwalk stairs (`x = ±3730..±3337`, replaced with plain wall panels) and removed the bay/rib `20 cm` outside each of the 4 bridge side doors.
  - Widened the overwatch stair foot turn area from `170 cm` to `240 cm` (foot `x = ±4100` → `±4170`, slope `26.6°` → `29.1°`; top, width, and overwatch unchanged).
  - Shortened flank door arches to `65%` depth on the stair face so the sill lies on the top step; cut back `20` edge-strip crossings across ramp ends.
  - Left door, window, and trench-mouth jambs bare (removed panels protruding `28.5 cm` into jambs, only where a lintel exists); removed skirting floating `8 cm` over the bridge window sill.
  - Removed the `78 cm` parapet across the top of the catwalk and walkway stairs (long edges keep it) and removed `3` brain tanks blocking stair flights (1 over `+X` Galleries walkway stairs, 2 half-buried in overwatch stairs).
  - **Not changed:** stair treads (up to `15 cm` over the collision ramp — requires hiding 20 ramp slabs and closing undersides in a separate visual pass); bridge door arch overlap (buried in wall, harmless).
- **Expected cost (not measured on its own):** No new mesh types, lights, or ticks. Wall bays `48 → 42`, ribs `72 → 64`, edge strips `82 → 76`, panels `694 → 676`, skirting slabs `254 → 216` (and matching glow strips), brain tanks `26 → 23`, tank lights `24 → 23`, vault plates `48 → 54` (`48` tris each).
- **Traversal self-tests & cameras:** New `Source/Shieldbreak/Test/ShieldbreakKeelTraversalSteps.cpp` (hooked into `ShieldbreakSelfTest.cpp` / `.h`). Keel only, part of the normal Keel map tour, filterable via `-SBTestFilter=traversal`: checks standing capsule clearance through all 12 deck doors and 22 ramps, threshold/ramp-end lip ≤ `1 cm`, dressing/strip crossings, and bot walks through flank door, catwalk stairs, and overwatch stairs. With `-SBNoKeelTraversalFix`, issues log as `INFO traversal fix off: ... NOT clear` instead of failing. `-SBTraversalShots` captures 15 cameras (`t01`–`t15`, red side; Galleries tank at `(1570, -3600, 562)` is on the blue side with no camera).
- **Open decisions for Vincent:** larger overwatch stair rework if `240 cm` still feels tight; whether to keep non-colliding edge parapets along catwalk/walkway edges.
- **Note:** The landings were added later (below). Some map-design items were addressed in the map fixes (below); see [KEEL_MAP_DESIGN_REVIEW.md](KEEL_MAP_DESIGN_REVIEW.md) for the rest of the review.

### Visual pass 3 (GPT-6.3 Astra, `691efff3`)

- **Toggle:** `-SBNoKeelPass3` restores [Visual pass 2](KEEL_VISUAL_PASS2.md) independently of `-SBNoKeelPass2`, `-SBNoKeelRoughFix`, `-SBNoKeelFpsTrim`, and window flags.
- **Scope (`Source/Shieldbreak/Game/ShieldbreakArena.cpp`, details in [KEEL_VISUAL_PASS3.md](KEEL_VISUAL_PASS3.md)):**
  - Deck doors & trench mouths: existing arch/threshold inlay and `M_AlienRose` keystones emit amber `(1, 0.56, 0.20)` so exits read warmly instead of competing with blue wall/rib lights.
  - Jambs & thresholds: lighter steel `(0.16, 0.16, 0.17)`, metallic `0.72`, roughness `0.46`.
  - Bays, structural ribs, and ledges: blue/cyan slots become neutral guides `(0.44, 0.44, 0.44)` (pearl wall-foot/column lines from pass 2 stay).
  - Overhead structure & reactor (canopy, louvres, trusses, torn ribs, cells, crown): quieter neutral `(0.30, 0.30, 0.30)` (warm lamps and amber cores unchanged).
  - Bridge lighting: 4 upward canopy spots become neutral `(0.64, 0.64, 0.64)`; fallback bridge fills (when canopy kit is absent) match at neutral `0.85` / `60 cd` each. Downlights stay warm.
  - Bridge numbers `01` / `02`: warm grey paint `(0.48, 0.47, 0.44)`.
- **Expected cost (not measured on its own):** 6 dynamic material instances created once on `M_SB_Surface` at roughness `0.45` (above `0.38`/`0.40` reflection cutoffs). No new meshes, lights, per-frame updates, collision changes, or layout edits.
- **Tooling:** Adds `Pass3` and `Pass3Bots` modes to `Tools/MeasureKeelWindows.ps1` (checking engine log for `Keel visual pass 3: off`/`on` to catch stale builds).

### FPS pass 3 (Claude Opus 5.6, `e6f632e9`)

- **Toggle:** `-SBNoKeelFpsPass3` turns all of FPS pass 3 off, independently of `-SBNoKeelFpsTrim`, `-SBNoKeelRoughFix`, and `-SBNoKeelPass2`.
- **Code:** `Keel FPS pass 3` block in `Source/Shieldbreak/Game/ShieldbreakArena.cpp`, `AShieldbreakArena::TrimKeelPickup` (`ShieldbreakArena.h`, `ShieldbreakWeaponPickup.cpp`, `ShieldbreakPowerup.cpp`), and Galleries vent fans in `BuildMapArt`. Details in [KEEL_FPS_RECOVERY.md](KEEL_FPS_RECOVERY.md#fps-pass-3-2027-01-01).
- **Changes (applied only while Keel is loaded and only if cheaper than current quality level; restored on unload):**
  - `r.Lumen.TranslucencyVolume.GridPixelSize`: `32 → 64` (High quality value; coarser bounce light on glass/smoke).
  - `r.Lumen.TranslucencyVolume.TraceFromVolume`: `1 → 0`.
  - `r.TranslucencyLightingVolume.Dim`: `64 → 48` (coarser lamp light on smoke puffs).
    - Renamed from `r.TranslucencyLightingVolumeDim` (deprecated in UE 5.7) after the desktop log `keel_keel1.log` showed the old name raising an engine error and a 3.9 s stall at Keel load (Claude Opus 5.6, A7; desktop-tested in `7071763b`).
  - Fan rotors, weapon pickups, and power-ups removed from Lumen's distance field (`bAffectDistanceFieldLighting = false`).
  - Galleries vent fan rotors stop updating when unrendered (`bUpdateOnlyIfRendered = true`).
- **Tooling:** Adds `FpsPass3` and `FpsPass3Parts` modes to `Tools/MeasureKeelWindows.ps1`. `FpsPass3Parts` also tests two **unshipped** candidates (`tsr`: `r.TSR.History.ScreenPercentage 100`; `sky`: `r.SkyLight.RealTimeReflectionCapture=0`).
- **Note:** Verify the High quality values against UE 5.8.4's installed `BaseScalability.ini` on the desktop.

### Door landings (Claude Opus 5.6, `ba4aa23f`; reviewed by GPT-6.3 Astra, `5a2840c0`)

- A flat landing `270 cm` deep outside each of the four flank doors (approach deck to Breach and Galleries). The stairs move out, and their slope goes to `26.6°`.
- Nearest stairs to any of the 14 checked openings is now `240 cm` or more.
- `-SBNoKeelDoorLandings` removes only the landings. It changes collision; the server's setting wins (see above).
- The change is applied when the map is built. `shieldbreak_maps.py` and `ShieldbreakMapsData.cpp` do not include it yet.

### Map fixes (GPT-6.2 Sol, `ec7e80b4`)

- Spawn selection checks sightlines out to `105 m` (**all maps**). `-SBNoSpawnFix` restores the old behaviour.
- Keel bot grid is centred so both crane arms are sampled (`-SBNoKeelCenteredNav`).
- Keel King of the Hill picks which home-deck hill comes first once per match (`-SBNoKeelHillShuffle`).

### Late fixes, desktop-tested in `7071763b` (Claude Opus 5.6)

- `8498724e`: the "camera never sits inside a character" check now reports the time, view and positions. Pass/fail is unchanged.
- `789109da`: FPS pass 3 uses the current translucency volume setting name.

### Loop documentation (Gemini Helium, `mm/keel-loop/docs`)

- `docs/KEEL_LOOP_STATUS.md` (`acfe3249`, updated here): loop status, recorded Dec 30 numbers, DoD audit, desktop test plan, and flag reference.
- `docs/KEEL_LAYOUT_NOTES.md` (`ae97a937`): player-facing Keel layout, doorway, ramp, and spawn notes.
- `docs/KEEL_MAP_DESIGN_REVIEW.md` (`d2883800`): merged map-design review from the A1 and A2 audits.
- Companion docs added/updated on `mm/keel-loop/keel`: [KEEL_VISUAL_PASS3.md](KEEL_VISUAL_PASS3.md), [KEEL_FPS_RECOVERY.md](KEEL_FPS_RECOVERY.md), and [KEEL_MEASURING.md](KEEL_MEASURING.md).

---

## 2a. Desktop results for this loop (Windows, UE 5.8.4, 2027-01-01 evening)

Reported by the loop coordinator. No human has played these builds, and no online or eight-player test was run.

**Builds:** integrated Keel `5a2840c0` and `7071763b`, Goal 2 `afc8d77e`, Goal 2 base `14e5e5c5` and Goal 2 review `9ec95815` all built. Goal 2 test results are in [COORDINATION.md](COORDINATION.md).

**Final Keel build `7071763b`:** full suite `229/229` (`111.3 FPS`, 4 bots); Keel tour `67/67` (`95.5 FPS`); traversal `16/16`; 1080p fixed view `83.5` and `83.5 FPS` (two runs). The log shows `r.TranslucencyLightingVolume.Dim` and no deprecated-setting error. The tables below are the earlier `5a2840c0` runs.

### Self-tests

| Run | Base (`02382331`) | Keel `b801a38c` (before landings) | Keel `5a2840c0` |
|---|---|---|---|
| Full suite | `223/227`, later `229/229` | `224/227` | `229/229` |
| Keel tour | `51/51` | `60/61` | `67/67`, twice |

- The first base full run failed three reload pose samples and the ragdoll pile-up check. The `b801a38c` full run failed the three reload samples.
- The `b801a38c` tour failure was "camera never sits inside a character" (4 frames). Analysis (Claude Opus 5.6) traces it to the self-test's own overview camera, 10 cm above a deck, a known intermittent failure. The centred bot grid may make it more frequent. It is **not fixed**.

### Traversal checks (`5a2840c0`)

| Setting | Result |
|---|---|
| Default | `16/16`, twice; nearest stairs to any of 14 openings `240 cm` |
| `-SBNoKeelDoorLandings` | 14 passed, 2 failed as intended (four flank doors `0 cm`) |
| `-SBNoKeelTraversalFix` | Failed as intended; bridge side doors `170 cm` |

### Frame rate

| Measure | Base | Keel `5a2840c0` |
|---|---|---|
| 1080p fixed view, three runs (FPS) | `79.8 / 79.4 / 78.6` (median `79.4`) | `84.3 / 83.4 / 83.3` (median `83.4`) |
| Bot match filter (5/5 checks on both) | `85.8` | `89.7` |
| Full suite, 4 bots | `112.3` | `113.3` |
| Keel tour, 4 bots | `93.5` (`b801a38c` session) | `97.7` and `97.3` |

- Keel with `-SBNoKeelTraversalFix -SBNoKeelPass3 -SBNoKeelFpsPass3` measured `79.0` in the 1080p fixed view.
- Four-bot figures moved widely between sessions (the base full suite read `70.8` in the first run and `112.3` later), so compare only runs from the same session.
- `5a2840c0` still used the deprecated `r.TranslucencyLightingVolumeDim`, which raised an engine error and a stall of about `3.9 s` at Keel load. `7071763b` includes the rename (`789109da`): no deprecated-setting error, `83.5 FPS` fixed view. The load time with the rename is not reported.

---

## 3. Recorded desktop numbers before this loop (from `COORDINATION.md` and CSV)

### Dec 30, 2026 desktop run for `#41` (`69ef2bef` vs `main` `43ea610b`, DESKTOP-888HMR5)

- **Build:** Editor build passed with AutoSDK workaround.
- **Full self-test (Crucible):**
  - `#41` run 1: `223` passed, `4` failed (included 3 missed reload samples).
  - `#41` run 2: **`228/229`** at **`155.8 FPS`** (4 bots).
  - `main` baseline: **`229/229`** at **`132.8 FPS`** (4 bots).
- **Keel self-test (4 bots, 1280×720):**
  - `#41`: **`51/51`** at **`127.9 FPS`**, zero stuck.
  - `main` baseline: **`50/50`** at **`115.0 FPS`**.
- **Known flake (`A body killed over another dead body lands on it`):**
  - Both full runs failed (`6.74` and `-0.52` cm).
  - Isolated drops alternated: `#41` (`13.19` pass, `11.03` fail); `main` (`20.96` pass, `9.88` fail). Cause remains open.
- **Window checks (map tour):**
  - Default, photo, repeat photo, and missing-photo fallback checks each passed **`3/3`**.
  - With all four imported packages unavailable, `-SBKeelPhotoSpace` logged `FALLBACK` and all three panels used `M_SB_KeelDeepSpace`.
  - All four SHA-256 hashes matched after restoration.

#### 1080p fixed spawn view, zero bots (3 runs per variant)

| Variant | Reported FPS (raw runs) | Reported median | Log-timed FPS (raw runs) | Log-timed median | Median GPU ms |
|---|---|---:|---|---:|---:|
| `main` (`control`) | 72.5 / 67.7 / 68.6 | **68.6** | 69.329 / 69.558 / 69.212 | **69.3** | 13.63 |
| `#41` default (`normal`) | 69.9 / 76.4 / 74.5 | **74.5** | 73.106 / 73.706 / 72.635 | **73.1** | 13.04 |
| `#41` trim off (`noTrim`) | 72.9 / 68.0 / 71.9 | **71.9** | 72.656 / 71.139 / 71.857 | **71.9** | — |
| `#41` rough fix off (`noRough`) | 75.0 / 74.6 / 75.8 | **75.0** | 72.3 / 72.467 / 72.532 | **72.5** | — |
| `#41` both off (`off`) | 66.3 / 67.5 / 68.2 | **67.5** | 69.312 / 69.683 / 69.493 | **69.5** | — |

- **Single extra space-window stills (1 run each, not medians):**
  - `-SBKeelPhotoSpace`: `75.2` reported / `72.56` log-timed (`12.73` GPU ms).
  - `-SBKeelPaintedSpace`: `71.8` reported / `72.493` log-timed (`12.77` GPU ms).
  - `-SBKeelPhotoSpace -SBSpaceNebula=0.2`: `70.9` reported / `73.143` log-timed (`12.89` GPU ms).
- **Timer caveat:** In `#41`, the start timestamp lost precision in a `float`, causing reported durations of `19.1–20.9 s` for ~20 s of wall time. `#44` fixes this clock precision (untested).
- **Still caveat:** The first `main`, default, and both-off runs included additional hero stills before the same spawn camera; other runs skipped them.
- **Earlier Dec 23 beauty-pass reference** ([2026-12-23_keel_beauty](playtests/2026-12-23_keel_beauty/README.md)):
  - Pre-beauty 1080p fixed view: **`78.1 FPS`** (`12.73` GPU ms).
  - Post-beauty 1080p fixed view: `69.7 / 69.5 / 74.1 FPS` (`12.93–13.05` GPU ms); old lamps/sky/exposure `76.0 FPS`.
  - Post-beauty 4-bot Keel (1280×720): `124.0 / 127.6 FPS`.

> **Note:** These are the numbers from before this loop. Section 2a has the loop's own results, where `#44` (pass 2 and diagnostics) is part of both base and Keel.

---

## 4. Keel Definition of Done (`docs/KEEL_FINISH_PLAN.md` §2.4)

| # | Criterion | Status | Evidence / Gap |
|---|---|---|---|
| 1 | **Performance:** 1080p fixed view 3-run median ≥ `78.1 FPS` with shipping windows; 4-bot Keel ≥ `124.0–127.6 FPS` (1280×720); ProfileGPU shows no new regression vs `12.93–13.05 ms` | **PARTIAL** | Fixed view median `83.4 FPS` on `5a2840c0` (base `79.4`): above target. 4-bot Keel `97.3–113.3 FPS` this loop is below `124.0`, but base also read lower this session (`93.5–112.3`). No ProfileGPU comparison reported. `7071763b`: fixed view `83.5 / 83.5 FPS`; 4-bot Keel tour `95.5 FPS`. |
| 2 | **Tests:** Editor build PASS via `Tools\BuildEditor.bat` on repaired VS 2022; full self-test ≥ `229/229` (or only documented §2.1-A9 flakes); no relaxed thresholds | **PARTIAL** | `5a2840c0` built; full `229/229`, Keel tour `67/67` twice. `7071763b` built; full `229/229`, Keel tour `67/67`. VS 2022 repair and use of `BuildEditor.bat` not confirmed. |
| 3 | **Visual sign-off:** Rough spots (views 23, 13, 18, 7 + under-bridge walls) approved by Vincent from matched engine stills (plus Pass 2 + door/stair fixes in this loop) | **OPEN** | Astra reviewed landing before/after stills and recommends keeping the landings. Vincent has not signed off. |
| 4 | **Windows sign-off:** One space approach chosen from engine stills + parallax walk as default with no flag; D1 (empty sky/nebula), D2 (Jupiter/Moon vs art-directed), D3 (planet size) recorded in `COORDINATION.md` | **OPEN** | Photo assets imported and fallback verified `3/3` on Dec 30; painted remains default. Vincent's D1/D2/D3 decisions are not yet recorded. |
| 5 | **Toolchain & repo state:** VS 2022 repaired; desktop checkout on `main`; desktop claimed/released in `COORDINATION.md`; all Keel work merged to `main` via PRs; real final numbers logged | **OPEN** | `#41` and `#44` are still draft PRs (not merged to `main`). Loop base `02382331` is local. VS 2022 repair not confirmed. |
| 6 | **Credits & docs:** `docs/ASSET_CREDITS.md` lists every external Keel asset (incl. NASA sources if photo ships); `docs/HANDOFF.md` top section updated to final state | **PARTIAL** | NASA photo credits are in [ASSET_CREDITS.md](ASSET_CREDITS.md). [HANDOFF.md](HANDOFF.md) top section is still dated 2026-12-09. |
| 7 | **Explicit exceptions written down:** Any deferred items (e.g., Tripo Battle Rifle A6, reload visuals A7) recorded in `HANDOFF.md` in Vincent's words | **OPEN** | Tripo BR and reload visuals remain deferred/unapproved; final sign-off exception note not yet written. |

---

## 5. Desktop test plan (checklist for this loop's changes)

Written before the first desktop run. See section 2a for what has been run; unticked boxes below do not track it.

Close heavy background apps before running FPS checks. Run expensive builds/tests **sequentially** (`-MaxParallelActions=2`). Claim the desktop in `docs/COORDINATION.md` and push the claim before starting Unreal; release with `"done, desktop released"`.

### Pre-flight
- [ ] Confirm checkout is on the integrated loop branch, `git status` is clean except known local `Config/DefaultEngine.ini` edit and untracked `fx1run/`.
- [ ] Verify LFS files (`Content/Shieldbreak/Art/Keel/*.uasset`) are real binaries, not pointers.
- [ ] Check whether VS 2022 instance list is repaired; if still empty, use the AutoSDK workaround (`UE_SDKS_ROOT`) as on Dec 23 / Dec 30.
- [ ] Confirm local Keel Fab packs are present (check engine log for `Keel shell kit:`).

### Build
- [ ] Build editor with `-MaxParallelActions=2`:
  ```bat
  set "UE=%USERPROFILE%\Epic Games\UE_5.8\Engine"
  call "%UE%\Build\BatchFiles\Build.bat" ShieldbreakEditor Win64 Development -Project="%CD%\Shieldbreak.uproject" -WaitMutex -NoHotReload -MaxParallelActions=2
  ```
- [ ] Record build pass/fail and any compiler errors/warnings (note `#44` has never been compiled on UE 5.8.4).

### Self-tests
- [ ] **Full self-test (Crucible, 1280×720):**
  ```bat
  start "" /wait "%UE%\Binaries\Win64\UnrealEditor.exe" "%CD%\Shieldbreak.uproject" -game -windowed -ResX=1280 -ResY=720 -log -SBSelfTest
  ```
  Verify `RESULT` in `Saved\Logs\SelfTest.txt` (expect ≥ `228/229`; note if ragdoll pile-up flake fires).
- [ ] **Keel map-tour self-test (1280×720):**
  ```bat
  start "" /wait "%UE%\Binaries\Win64\UnrealEditor.exe" "%CD%\Shieldbreak.uproject" "/Engine/Maps/Entry?Map=Keel?Mode=Slayer" -game -windowed -ResX=1280 -ResY=720 -log -SBSelfTest
  ```
  Verify `RESULT` in `Saved\Logs\SelfTest-Keel.txt` (includes window material check; expect zero stuck).
- [ ] **Traversal checks (with and without `-SBNoKeelTraversalFix`):** Run both commands on URL `"/Engine/Maps/Entry?Map=Keel?Mode=Slayer"` and copy `Saved\Logs\SelfTest-Filtered.txt` between runs:
  ```bat
  :: After (traversal fixes on, default)
  start "" /wait "%UE%\Binaries\Win64\UnrealEditor.exe" "%CD%\Shieldbreak.uproject" "/Engine/Maps/Entry?Map=Keel?Mode=Slayer" -game -log -SBSelfTest -SBTestFilter=traversal -SBTraversalShots -SBCleanShots -windowed -ResX=1920 -ResY=1080 -ForceRes -SBShotTag=travafter

  :: Before (traversal fixes off)
  start "" /wait "%UE%\Binaries\Win64\UnrealEditor.exe" "%CD%\Shieldbreak.uproject" "/Engine/Maps/Entry?Map=Keel?Mode=Slayer" -game -log -SBSelfTest -SBTestFilter=traversal -SBTraversalShots -SBCleanShots -windowed -ResX=1920 -ResY=1080 -ForceRes -SBNoKeelTraversalFix -SBShotTag=travbefore
  ```
  Verify every traversal check passes with the fix on (and logs `INFO traversal fix off: ... NOT clear` with it off), then inspect `Saved\Screenshots\Shots\keel_<tag>_t*.png` (`t01`–`t15`).
- [ ] **Verify UE 5.8.4 CSV profiler output:** Confirm `Saved\Profiling\CSV\` contains one flushed `.csv` with `FrameTime`, `GameThreadTime`, `RenderThreadTime`, and `GPUTime` columns.

### 1080p fixed-view FPS (3 runs per variant, alternating)
- [ ] **Visual pass 3 vs pass 2** (fixed view with armour shots, and 4-bot Keel):
  ```powershell
  powershell -ExecutionPolicy Bypass -File Tools\MeasureKeelWindows.ps1 -Mode Pass3 -Runs 3 -ArmorShots
  powershell -ExecutionPolicy Bypass -File Tools\MeasureKeelWindows.ps1 -Mode Pass3Bots -Runs 3
  ```
  Confirm logs print `Keel visual pass 3: off` / `on` (catches stale builds) and compare `Saved\Logs\Keel-Pass3-<timestamp>` and `Keel-Pass3Bots-<timestamp>`.
- [ ] **FPS pass 3 vs off, and individual parts / candidates** (`FpsPass3Parts` also tests unshipped `tsr` and `sky` candidates):
  ```powershell
  powershell -ExecutionPolicy Bypass -File Tools\MeasureKeelWindows.ps1 -Mode FpsPass3 -Runs 3
  powershell -ExecutionPolicy Bypass -File Tools\MeasureKeelWindows.ps1 -Mode FpsPass3Parts -Runs 3
  ```
- [ ] **Traversal fix FPS pair (1080p fixed view):** Run 3 alternating pairs comparing default vs `-SBNoKeelTraversalFix`.
- [ ] **Pass 2 vs `#41` baseline** (default vs `-SBNoKeelPass2`, with armour shots):
  ```powershell
  powershell -ExecutionPolicy Bypass -File Tools\MeasureKeelWindows.ps1 -Mode Pass2 -Runs 3 -ArmorShots
  ```
- [ ] **Bisect switches** (`default`, `-SBNoKeelFpsTrim`, `-SBNoKeelRoughFix`, `-SBNoKeelFpsTrim -SBNoKeelRoughFix`, `-SBKeelOldLamps`, `-SBNoKeelPass2`):
  ```powershell
  powershell -ExecutionPolicy Bypass -File Tools\MeasureKeelWindows.ps1 -Mode Bisect -Runs 3
  ```
- [ ] **Space windows comparison** (`default`, `-SBKeelPhotoSpace`, `-SBKeelPaintedSpace`, `-SBKeelSpaceOff`):
  ```powershell
  powershell -ExecutionPolicy Bypass -File Tools\MeasureKeelWindows.ps1 -Mode Windows -Runs 3 -SpaceShots
  ```
- [ ] Check `medians.csv` and `runs.csv` for `NoisyRuns` (`high-pre-cpu`, `bg-cpu-load`, `shader-compile`, `frame-hitch`, `high-spread`, `csv-window-mismatch`); repeat noisy runs.
- [ ] Compare `CleanMedian`, `Low1PctMed`, `GpuMs`, and `ProfileGPU` against **78.1 FPS** target and `#41` baseline (`73.1` log-timed FPS / `13.04 ms`). Keep each pass only if neither fixed-view nor 4-bot median regresses.

### 4-bot Keel FPS (1280×720, alternating 3 runs per variant)
- [ ] Alternate `default` and `-SBNoKeelPass2` (3 runs each):
  ```text
  "/Engine/Maps/Entry?Map=Keel?Mode=Slayer" -game -log -SBSelfTest -windowed -ResX=1280 -ResY=720 -ForceRes -SBTestFilter="Bot match sanity"
  ```
  Record the 4-bot average FPS from `Saved\Logs\SelfTest-Filtered.txt` after each launch (compare against `#41` `127.9` and Dec 23 `124.0–127.6`).

### Screenshots & visual review
- [ ] **Pass 3 / Pass 2 / rough spots visual review:** Build paired sheets with:
  ```powershell
  powershell -ExecutionPolicy Bypass -File Tools\CompareShots.ps1 -Src Saved\Screenshots\Shots -BeforeTag <nopass3_tag> -AfterTag <pass3_tag> -Out Saved\Pass3Review
  ```
  (and similarly for `<nopass2_tag>` vs `<pass2_tag>`). For Pass 3 check views `16, 17, 26, 27` (amber door/trench cues & stair sightlines), `8, 10` (01/02 bridge numbers), `7, 12, 18–25, 30` (edge guides, canopy, alcove, reactor), and `37–39` (armour readability).
- [ ] Inspect **armour readability** (`37_armor_deck`, `38_armor_trench`, `39_armor_bridge`) — white vs black suits, shoulder separation, clipped white plates, amber visor visibility.
- [ ] Inspect **rough-spot views**: `7` (ramp sides/wall), `13` & `18` (canopy/overwatch wall), `22` (Breach ribs), `23` (Breach column lamp hotspot).
- [ ] Inspect **doors & stairs**: `16_hero_door`, `26_hero_door_in`, `27_hero_door_out`, plus the 15 traversal cameras `t01`–`t15` (`keel_travbefore_t*.png` vs `keel_travafter_t*.png`). Check clearances, parapet removal, flank sill depth, bridge door ribs, overwatch stair foot turn space, and bare jambs.
- [ ] Inspect **space windows** (if changed or for Vincent's D1/D2/D3 call): hero planet/moon, planet-free view (`-SBSpaceNebula=0.0` vs `0.2`), seam view, parallax walk.
- [ ] Record all actual numbers and any remaining defects in `docs/COORDINATION.md`, then release the desktop.

---

## 6. Keel toggle flag reference (from `Source/`)

Gathered directly from `Source/Shieldbreak/Game/ShieldbreakArena.cpp`, `Source/Shieldbreak/Game/ShieldbreakMapArt.cpp`, and `Source/Shieldbreak/Test/ShieldbreakSelfTest.cpp` (plus `ShieldbreakKeelTraversalSteps.cpp` on `mm/keel-loop/keel` and related Keel benchmark/capture flags).

### Current loop / recent pass toggles (loop `mm/keel-loop/keel`, `#44`, `#41`)

| Flag | Default | Meaning |
|---|---|---|
| `-SBNoKeelTraversalFix` | off (fix **on**) | Restores Keel's old doors and stairs: raised ramp tops, dressing in doorways, 170 cm overwatch stair foot, and no door landings. Also turns off B1 and B2. Changes collision: the server's setting wins. |
| `-SBNoKeelDoorLandings` | off (landings **on**) | Removes the landings outside the four flank doors, and B2 with them. Changes collision: the server's setting wins. |
| `-SBNoKeelB1` | off (B1 **on**) | Old Overwatch: stairs toward the window wall, deck to \|y\| 1700. Also leaves the bridge side doors at \|y\| 1650. Changes collision: the server's setting wins. |
| `-SBNoKeelB2` | off (B2 **on**) | 270 cm flank landings with straight stairs in place of the balconies. Changes collision: the server's setting wins. |
| `-SBNoKeelB3` | off (B3 **on**) | Dock stairs back at \|y\| 2500 and bridge side doors at \|y\| 1650. Changes collision: the server's setting wins. |
| `-SBNoKeelB4` | off (B4 **on**) | Low deck crates, no flag table or screen. Changes collision: the server's setting wins. |
| `-SBNoKeelB5` | off (B5 **on**) | No pod lips, catwalk baffle or crane-foot steps. Changes collision: the server's setting wins. |
| `-SBNoSpawnFix` | off (fix **on**) | Restores the old spawn sightline selection (all maps). |
| `-SBNoKeelCenteredNav` | off (on) | Restores the old Keel bot waypoint grid. |
| `-SBNoKeelHillShuffle` | off (on) | Restores the fixed Keel hill order. |
| `-SBNoKeelArtifacts` | off (artifacts **on**) | Removes the six hanging artifacts ([KEEL_ARTIFACTS.md](KEEL_ARTIFACTS.md)). Visual only, no collision. |
| `-SBNoKeelPass3` | off (Pass 3 **on**) | Disables Visual Pass 3 (amber door/trench cues, lighter jambs, neutral edge/overhead guides, neutral bridge canopy lights, warm grey 01/02 decals), restoring Pass 2 look. |
| `-SBNoKeelFpsPass3` | off (FPS Pass 3 **on**) | Disables FPS Pass 3 (translucency lighting CVars, fan rotor/pickup Lumen distance-field opt-out, unrendered fan pause). |
| `-SBNoKeelPass2` | off (Pass 2 **on**) | Disables Visual Pass 2 (graphite plate tint/roughness, calmer steel, neutral silver bridge trim, pearl wall/column seams), restoring `#41` look. |
| `-SBNoKeelFpsTrim` | off (trim **on**) | Disables Keel Lumen FPS trim (restores engine default `0.40` reflection roughness and `1.0` bounce update speed). |
| `-SBKeelReflectRough=<x>` | `0.38` | Overrides `LumenMaxRoughnessToTraceReflections` when FPS trim is on. |
| `-SBKeelBounceSpeed=<x>` | `0.5` | Overrides `LumenSceneLightingUpdateSpeed` when FPS trim is on (`1.0` = engine default). |
| `-SBNoKeelRoughFix` | off (rough fix **on**) | Disables the four `#41` visual rough-spot fixes (restores Breach lamp placement/cone/cd, canopy finish, ramp fascia, wall contrast). |
| `-SBKeelPhotoSpace` | off | Forces NASA photo space windows (`M_SB_KeelPhotoSpace`; falls back to `M_SB_KeelDeepSpace` if missing). |
| `-SBKeelPaintedSpace` | off | Forces painted deep space windows (`M_SB_KeelDeepSpace`, also the current shipping default). |
| `-SBKeelSpaceOff` | off | Forces plain dark non-emissive window panels (frame-time diagnostic floor). |
| `-SBKeelFlatSpace` | off | Forces the first flat panorama material (`M_SB_KeelSpace`). |
| `-SBSpaceNebula=<x>` | `0.0` | Sets `NebulaGain` scalar parameter on `M_SB_KeelPhotoSpace`. |
| `-SBSpacePlanetScale=<x>` | `1.0` | Sets `PlanetScale` scalar parameter on `M_SB_KeelPhotoSpace`. |
| `-SBKeelOldLamps` | off | Restores the pre-beauty-pass ceiling lamp grid/intensity. |
| `-SBKeelTeamTrim` | off | Full-strength amber bridge trim (only with `-SBNoKeelPass2`). The red and blue trim is gone since loop 3. |
| `-SBKeelPurpleLines` | off | Keeps old purple wall-foot line and authored column glow slots. |

### Shell kit, depth & structural toggles

| Flag | Default | Meaning |
|---|---|---|
| `-SBNoKeelShell` | off (shell **on**) | Disables the Blender Keel shell kit (`WallBay`, etc.) and reverts to the previous look. |
| `-SBNoKeelDepth` | off (depth **on**) | Disables Keel depth pieces (machinery alcoves, trusses, reactor cells, etc.). |
| `-SBNoKeelDepthLights` | off (on) | Turns off depth fixture practical lights (for FPS comparisons). |
| `-SBKeelDepthLightCd=<x>` | `30.0` | Candela override for depth practical lights. |
| `-SBNoKeelCanopyDepth` | off (on) | Disables command canopy depth rework. |
| `-SBKeelCanopyUpCd=<x>` | code default | Candela override for canopy uplights. |
| `-SBNoKeelBreachRibDepth` | off (on) | Reverts Breach rib bay brushed-metal MIDs and 15 practical lights to flat palette + old rig. |
| `-SBKeelBreachRibCd=<x>` | `SBKeelDepthLightCd` | Candela override for Breach rib practical lights. |
| `-SBKeelShellSetback=<cm>` | code default | Sets the shell bays' wall line setback behind the block. |
| `-SBKeelShellDF` | off | Re-enables `bAffectDistanceFieldLighting` on Keel shell arches. |
| `-SBKeelShellEV=<EV100>` | `-4.1` | Overrides locked exposure EV100 on the Keel shell look. |
| `-SBKeelShellAutoExposure` | off | Keeps auto-exposure instead of locked EV100 on the Keel shell look. |
| `-SBNoKeelPacks` | off (on) | Disables Fab pack tiles/ceiling/ramp overrides on Keel. |
| `-SBNoKeelPackKit` | off (on) | Disables Keel Fab-pack cladding grid (keeps hull kit). |
| `-SBKeelPackFlip` | off | Flips Fab-pack wall orientation (yaw `-90`). |
| `-SBKeelPackWalls` | off | Opt-in Fab-pack walls in hull-kit slots. |
| `-SBNoKeelStairs` | off (on) | Disables pack stair mesh (`SM_STAIRS_01`). |
| `-SBKeelPackStairs` | off | Keeps the pack's own stair mesh override. |
| `-SBNoKeelPortals` | off (on) | Keeps pack doorway frames instead of hand-modelled angular portals. |
| `-SBNoKeelWindow` | off (on) | Disables Keel space window panels. |
| `-SBNoKeelWindowFrames` | off (on) | Keeps plain bars instead of modelled window frames/sills. |
| `-SBNoKeelColumns` | off (on) | Keeps panels instead of sculpted columns. |
| `-SBNoKeelPlinths` | off (on) | Keeps panels instead of sculpted alien plinths. |
| `-SBNoKeelLedges` | off (on) | Disables ledge trim on decks, overwatches, and catwalk. |
| `-SBNoKeelVault` | off (on) | Disables vault plates and 01/02 bridge stencils. |
| `-SBNoKeelCeilingRibs` | off (on) | Disables ceiling ribs. |
| `-SBNoKeelCoffers` | off (on) | Disables ceiling coffers. |
| `-SBNoKeelRampEdges` | off (on) | Disables `SM_SB_Kit_AlienRampEdge` ramp edges. |
| `-SBNoKeelFans` | off (on) | Disables rotating Galleries vent fans. |
| `-SBNoKeelDecals` | off (on) | Disables Keel decals (01/02 bridge labels, trench chevrons). |
| `-SBNoKeelZoneLights` | off (on) | Disables zone accent lights (Breach starlight, reactor cyan glow). |
| `-SBNoKeelBrainTank` | off (on) | Keeps teal panels instead of brain tank glass/fluid mesh. |
| `-SBNoKeelCircuits` | off (on) | Turns off circuit panel accents. |
| `-SBNoKeelPulse` | off (on) | Disables animated/accent plate pulse. |

### Legacy look / palette / lighting toggles

| Flag | Default | Meaning |
|---|---|---|
| `-SBNoKeelAlienSlice` | off (on) | Disables the alien-slice look across Keel (reverts lamps, plinths, pod, ramps, coves, decals, shell). |
| `-SBNoKeelAlienPod` | off (on) | Keeps the old Cradle pod instead of the faceted alien pod. |
| `-SBNoKeelAlienPylons` | off (on) | Keeps the old light-column pylons instead of alien obelisks. |
| `-SBKeelAlienKit` | off | Opt-in alien bridge kit overlay. |
| `-SBNoKeelAlien` | off | Comment-only historical name paired with `-SBKeelAlienKit` in `ShieldbreakMapArt.cpp` (code checks `SBKeelAlienKit`). |
| `-SBKeelAlienBridgesOnly` | off | Restricts alien look to the two bridges only. |
| `-SBKeelAlienLook` | off | Opt-in earlier (pre-2026-11-16) teal trim, violet lamps, and haze look. |
| `-SBKeelHumanFittings` | off | Keeps human-style cyan console screens and hull pipework. |
| `-SBKeelWhiteLamps` | off | Keeps white interior lamps instead of alien-slice lavender tint. |
| `-SBKeelLavenderLamps` | off | Sets interior light tint to pale lavender `(0.84, 0.74, 1.0)`. |
| `-SBKeelNeutralHaze` | off | Keeps grey haze instead of violet haze. |
| `-SBKeelVolumetricHaze` | off | Re-enables volumetric haze (replaced by thin height fog for contrast and ~3% frame cost). |
| `-SBKeelBrightGlows` | off | Disables glow dimming override. |
| `-SBKeelHazardPlates` | off | Paints accent plates hazard orange instead of gunmetal. |
| `-SBKeelRoseScan` | off | Uses warmer mauve tint on `M_AlienRose` slots. |
| `-SBKeelGrayWalls` | off | Keeps pack's own grey metals on walls. |
| `-SBKeelPaleFloors` | off | Keeps pale floor tiles instead of dark violet steel tread deck. |
| `-SBKeelMechFloors` | off | Falls back to Mechanic Base floor tiles. |
| `-SBKeelFlatDecks` | off | Keeps flat deck skin instead of sculpted deck tile. |
| `-SBKeelCoves` | off | Opt-in curved wall-to-ceiling coves. |
| `-SBKeelOnePanel` | off | Uses a single panel variant instead of the variant mix. |
| `-SBKeelBusyPanels` | off | Keeps the older busy panel mix. |
| `-SBKeelWallGlyphs` | off | Brings back wall glyphs. |
| `-SBNoKeelLightSeams` | off | Historical opt-out for vertical light seams (superseded by opt-in below). |
| `-SBKeelLightSeams` | off | Brings back vertical light seams. |

### Self-test & profiling flags used with Keel

| Flag | Default | Meaning |
|---|---|---|
| `-SBNoCsvProfile` | off (CSV **on**) | Disables automatic `csvprofile start/stop` during the 20 s Keel fixed-view FPS window. |
| `-SBArmorShots` / `-SBArmourShots` | off | Captures post-benchmark white/black armour visibility views (`37_armor_deck`, `38_armor_trench`, `39_armor_bridge`). |
| `-SBSpaceShots` | off | Captures additional Keel space-window camera views during self-test. |
| `-SBTraversalShots` | off | Captures the 15 Keel door/stair/ramp traversal verification cameras (`t01`–`t15`, saved as `keel_<tag>_t*.png`). |
