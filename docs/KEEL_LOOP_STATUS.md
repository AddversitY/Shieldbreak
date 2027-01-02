# Keel Finish Loop — Status & Desktop Test Plan

**Loop base:** `mm/keel-loop/base` at `02382331` (`#44` `26df4868` merged with `#41` desktop fixes `36a480d8`; upstream `main` at `43ea610b`).
**Prepared:** 2027-01-01 (cloud, docs only — **uncompiled and untested in Unreal**).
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

### From draft PR #44 (`26df4868`, `cursor/roadmap-batch-b-e7ba`) — **UNCOMPILED / UNTESTED**

- **Keel visual pass 2** (on by default; `-SBNoKeelPass2` restores `#41`):
  - Lighter, rougher shared graphite wall plates (tint `0.082/0.085/0.099` → `0.104/0.108/0.122`; roughness `0.41–0.52` → `0.46–0.56`).
  - Calmer brushed steel on canopy (`0.20 → 0.41`, contrast `1.15 → 0.55`), torn ribs and catwalk trusses (`0.21 → 0.41`, contrast `1.18 → 0.55`).
  - Neutral silver bridge trim (`0.44, 0.44, 0.44`, roughness `0.45`) replacing legacy team colours (`-SBKeelTeamTrim` + `-SBNoKeelPass2` restores old colours).
  - Pearl wall/column seam lines (`0.125, 0.115, 0.145`, roughness `0.45`, `-SBKeelPurpleLines` restores old purple lines).
  - Details: [KEEL_VISUAL_PASS2.md](KEEL_VISUAL_PASS2.md).
- **FPS diagnostics & shot tooling:**
  - Automatic UE `CsvProfile` around the 20 s Keel fixed-view window (`-SBNoCsvProfile` disables).
  - Optional post-benchmark white/black armour visibility views (`-SBArmorShots` / `-SBArmourShots`: `37_armor_deck`, `38_armor_trench`, `39_armor_bridge`).
  - Fixed FPS timer clock precision in self-test, trench pair placement, capture checks, and CSV/noise statistics.
  - Updated `Tools/MeasureKeelWindows.ps1` (`-Mode Windows|Bisect|Pass2|Bots`), `Tools/CompareShots.ps1`, and `Tools/contact_sheet.ps1`.
  - Details: [KEEL_MEASURING.md](KEEL_MEASURING.md).
- **Status:** Never compiled, built, measured, or visually reviewed in Unreal.

---

## 2. Recorded desktop numbers (exact, from `COORDINATION.md` and CSV)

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

> **Note:** `#44` (Pass 2 and diagnostics) has **zero** recorded desktop numbers yet.

---

## 3. Keel Definition of Done (`docs/KEEL_FINISH_PLAN.md` §2.4)

| # | Criterion | Status | Evidence / Gap |
|---|---|---|---|
| 1 | **Performance:** 1080p fixed view 3-run median ≥ `78.1 FPS` with shipping windows; 4-bot Keel ≥ `124.0–127.6 FPS` (1280×720); ProfileGPU shows no new regression vs `12.93–13.05 ms` | **OPEN (below target)** | `#41` default: **`74.5` reported / `73.1` log-timed FPS** (3–5 FPS short of `78.1`); GPU median `13.04 ms`. `#41` 4-bot Keel: `127.9 FPS` (single run). `#44` Pass 2 unmeasured. |
| 2 | **Tests:** Editor build PASS via `Tools\BuildEditor.bat` on repaired VS 2022; full self-test ≥ `229/229` (or only documented §2.1-A9 flakes); no relaxed thresholds | **PARTIAL** | `#41` built with AutoSDK workaround (VS 2022 repair not confirmed). `#41` full self-test `228/229` (only known ragdoll pile-up flake); Keel `51/51`. `#44` uncompiled and untested. |
| 3 | **Visual sign-off:** Rough spots (views 23, 13, 18, 7 + under-bridge walls) approved by Vincent from matched engine stills (plus Pass 2 + door/stair fixes in this loop) | **OPEN** | `#41` rough-spot fixes and `#44` Pass 2 have no recorded Vincent sign-off. Door/stair fixes are in progress in this loop. |
| 4 | **Windows sign-off:** One space approach chosen from engine stills + parallax walk as default with no flag; D1 (empty sky/nebula), D2 (Jupiter/Moon vs art-directed), D3 (planet size) recorded in `COORDINATION.md` | **OPEN** | Photo assets imported and fallback verified `3/3` on Dec 30; painted remains default. Vincent's D1/D2/D3 decisions are not yet recorded. |
| 5 | **Toolchain & repo state:** VS 2022 repaired; desktop checkout on `main`; desktop claimed/released in `COORDINATION.md`; all Keel work merged to `main` via PRs; real final numbers logged | **OPEN** | `#41` and `#44` are still draft PRs (not merged to `main`). Loop base `02382331` is local. VS 2022 repair not confirmed. |
| 6 | **Credits & docs:** `docs/ASSET_CREDITS.md` lists every external Keel asset (incl. NASA sources if photo ships); `docs/HANDOFF.md` top section updated to final state | **PARTIAL** | NASA photo credits are in [ASSET_CREDITS.md](ASSET_CREDITS.md). [HANDOFF.md](HANDOFF.md) top section is still dated 2026-12-09. |
| 7 | **Explicit exceptions written down:** Any deferred items (e.g., Tripo Battle Rifle A6, reload visuals A7) recorded in `HANDOFF.md` in Vincent's words | **OPEN** | Tripo BR and reload visuals remain deferred/unapproved; final sign-off exception note not yet written. |

---

## 4. Desktop test plan (checklist for this loop's changes)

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
- [ ] **New door/stair checks (if added by this loop):** Run with `-SBTestFilter=` matching the new check name(s) and confirm every doorway/staircase check passes.
- [ ] **Verify UE 5.8.4 CSV profiler output:** Confirm `Saved\Profiling\CSV\` contains one flushed `.csv` with `FrameTime`, `GameThreadTime`, `RenderThreadTime`, and `GPUTime` columns.

### 1080p fixed-view FPS (3 runs per variant, alternating)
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
- [ ] If any new loop toggle flag(s) are added for door/stair, FPS, or visual fixes, run 3 alternating pairs comparing default vs that flag off at 1920×1080.
- [ ] Check `medians.csv` and `runs.csv` for `NoisyRuns` (`high-pre-cpu`, `bg-cpu-load`, `shader-compile`, `frame-hitch`, `high-spread`, `csv-window-mismatch`); repeat noisy runs.
- [ ] Compare `CleanMedian`, `Low1PctMed`, `GpuMs`, and `ProfileGPU` against **78.1 FPS** target and `#41` baseline (`73.1` log-timed FPS / `13.04 ms`). Keep Pass 2 only if neither fixed-view nor 4-bot median regresses.

### 4-bot Keel FPS (1280×720, alternating 3 runs per variant)
- [ ] Alternate `default` and `-SBNoKeelPass2` (3 runs each):
  ```text
  "/Engine/Maps/Entry?Map=Keel?Mode=Slayer" -game -log -SBSelfTest -windowed -ResX=1280 -ResY=720 -ForceRes -SBTestFilter="Bot match sanity"
  ```
  Record the 4-bot average FPS from `Saved\Logs\SelfTest-Filtered.txt` after each launch (compare against `#41` `127.9` and Dec 23 `124.0–127.6`).

### Screenshots & visual review
- [ ] **Pass 2 / rough spots / visual result:** Build paired sheet with:
  ```powershell
  powershell -ExecutionPolicy Bypass -File Tools\CompareShots.ps1 -Src Saved\Screenshots\Shots -BeforeTag <nopass2_tag> -AfterTag <pass2_tag> -Out docs\playtests\keel_pass2_ab
  ```
- [ ] Inspect **armour readability** (`37_armor_deck`, `38_armor_trench`, `39_armor_bridge`) — white vs black suits, shoulder separation, clipped white plates, amber visor visibility.
- [ ] Inspect **rough-spot views**: `7` (ramp sides/wall), `13` & `18` (canopy/overwatch wall), `22` (Breach ribs), `23` (Breach column lamp hotspot).
- [ ] Inspect **doors & stairs**: `16_hero_door`, `26_hero_door_in`, `27_hero_door_out`, plus any new door/stair camera views added in this loop. Check clearances, sightlines on exit/entry, and stair placement/alignment.
- [ ] Inspect **space windows** (if changed or for Vincent's D1/D2/D3 call): hero planet/moon, planet-free view (`-SBSpaceNebula=0.0` vs `0.2`), seam view, parallax walk.
- [ ] Record all actual numbers and any remaining defects in `docs/COORDINATION.md`, then release the desktop.

---

## 5. Keel toggle flag reference (from `Source/`)

Gathered directly from `Source/Shieldbreak/Game/ShieldbreakArena.cpp`, `Source/Shieldbreak/Game/ShieldbreakMapArt.cpp`, and `Source/Shieldbreak/Test/ShieldbreakSelfTest.cpp` (plus related Keel benchmark/capture flags).

### Current loop / recent pass toggles (`#41` & `#44`)

| Flag | Default | Meaning |
|---|---|---|
| `-SBNoKeelTraversalFix` | off (fix **on**) | Restores Keel's old doors and stairs: raised ramp tops, dressing in doorways, 170 cm overwatch stair foot, and no door landings. Changes collision: same setting on server and clients. |
| `-SBNoKeelDoorLandings` | off (landings **on**) | Removes only the 270 cm landings outside the four flank doors. Changes collision: same setting on server and clients. |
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
| `-SBKeelTeamTrim` | off | Keeps legacy team-coloured bridge trim (requires `-SBNoKeelPass2` for full legacy colours). |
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
