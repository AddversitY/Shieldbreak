# Keel Loop 2 — Desktop Verification Checklist & Deferred Roadmap

Keel loop 2 merged in PR #50 and is included in `main` at `6ae68555`. All six imported meshes are committed through Git LFS.
The historical desktop results below come from the January 2 loop 2 runs on `d86aec8b` and `ade54176`.
See [COORDINATION.md](COORDINATION.md) for the run log.

| Desktop check | Recorded loop 2 result |
|---|---|
| UE 5.8.4 import and build | Six meshes imported. Editor build passed with the VS 2022 AutoSDK workaround. |
| Full self-test (Crucible) | 229/229 on `ade54176`, 135.3 FPS with four bots |
| Keel tour | 77/77 on `ade54176`, 163.5 FPS with four bots |
| Default traversal | 24/24 on `ade54176`, nearest stairs 280 cm across 14 openings |
| Artifacts | 4/4 with artifacts on `ade54176`, 3/3 with artifacts off on the earlier `d86aec8b` build |
| 1080p fixed view | 98.3 FPS median with artifacts and 98.1 FPS without on `ade54176` |
| Keel local network | Default listen/client join passed on `d86aec8b`. Flag mismatch passed on both builds. |
| Screenshots | Final game captures are under `/workspace/shieldbreak-tests/keel-loop2/final/`. The controls panel obscured parts of `a01` and `a03`. |

The checklist below is for reruns. Desktop verification of the stricter artifact checks and clean artifact captures is pending.
Run desktop builds and checks sequentially on DESKTOP-888HMR5 (`C:\Users\addve\Documents\ChatGPT\Shieldbreak`,
UE 5.8.4 at `C:\Users\addve\Epic Games\UE_5.8`, Blender 5.3).

---

## Part 1 — Desktop Verification Steps

### 0. Pre-flight

- [ ] Close heavy background apps (browsers, capture tools, updaters, games).
- [ ] Claim the desktop in `docs/COORDINATION.md` and push before launching Unreal or building.
- [ ] Confirm the checkout is at the revision being verified and record its SHA. Preserve the known local `Config/DefaultEngine.ini` edit and untracked `fx1run/`.
- [ ] Run `git lfs pull` and confirm the six artifact `.uasset` files are hydrated.
- [ ] Confirm Visual Studio 2022 C++ toolchain is available (or apply the `UE_SDKS_ROOT` AutoSDK workaround if the instance list is still empty).

### 1. Blender 5.3 Artifact Build (optional if FBXs are already committed)

The six FBX files are already built and committed in `Art/Export/MapKit/SM_SB_Kit_KeelArtifact_*.fbx`. Re-run only if `Art/blender/build_keel_artifacts.py` changed:

```powershell
powershell -ExecutionPolicy Bypass -File Tools\BuildKeelArtifacts.ps1
# Optional: add -Render to regenerate the Blender preview JPGs
python Tools\check_keel_artifacts.py
```

- [ ] Verify all six meshes pass outward faces, triangle budget (600–2,200 tris; 17,124 tris total across 11 placed pieces), and declared bounding boxes in `Art/Export/MapKit/keel_artifacts_report.txt`.
- [ ] Run `Tools\check_keel_artifacts.py` against the current layout.
  - Expected Power Jump headroom with B1–B5 on is 34 cm for Keelstone (over the lift rider), 463 cm for Tourniquet, 129 cm for Choir, 92 cm for Astrolabe, 75 cm for Semaphore, and 53 cm for Mooring Winch.

### 2. UE 5.8 Import (optional)

Use the committed Git LFS imports for ordinary verification. Reimport after changing the FBXs.

```bat
Tools\ImportKeelArtifacts.bat
```

- [ ] Check `Saved\Logs\MapArtImport.txt` for `RESULT OK, 6 meshes` and these assets:
  - `SM_SB_Kit_KeelArtifact_Keelstone`
  - `SM_SB_Kit_KeelArtifact_Tourniquet`
  - `SM_SB_Kit_KeelArtifact_Choir`
  - `SM_SB_Kit_KeelArtifact_Astrolabe`
  - `SM_SB_Kit_KeelArtifact_Semaphore`
  - `SM_SB_Kit_KeelArtifact_MooringWinch`
- [ ] Check `Saved\Logs\KeelShellNanite.txt` lists all six with Nanite enabled.
- [ ] Verify the imported assets are under `Content/Shieldbreak/Art/MapKit/` (`/Game/Shieldbreak/Art/MapKit` in Unreal).
- [ ] Include intentional `.uasset` updates through Git LFS. Exclude unrelated changes to `Config/DefaultEngine.ini` and unchanged material instances re-saved by the importer.

### 3. C++ Editor Build

```bat
set "UE=%USERPROFILE%\Epic Games\UE_5.8\Engine"
call "%UE%\Build\BatchFiles\Build.bat" ShieldbreakEditor Win64 Development -Project="%CD%\Shieldbreak.uproject" -WaitMutex -NoHotReload -MaxParallelActions=2
```

- [ ] Confirm exit code `0`, including compilation of `ShieldbreakKeelArtifactSteps.cpp` and `ShieldbreakHUD.cpp` for the review fixes.
- [ ] Record any new warnings.

### 4. Automated Runner Option (`Tools\VerifyKeelLoop2.ps1`)

The D1 harness automates steps 5, 6, 8 (3x 1080p FPS median default vs `-SBNoKeelArtifacts`), and before/after B1–B5 / artifact captures in one resumable run (output in `Saved\KeelLoop2\`):

```powershell
powershell -ExecutionPolicy Bypass -File Tools\VerifyKeelLoop2.ps1
# Add -Build to compile first, -Force to ignore cached passed steps, -SkipPerB for all-off layout shots only
```

Use the explicit commands below when running or re-running individual gates.

### 5. Full Self-Test & Map Tour

```bat
:: Full self-test (Crucible, 1280x720)
start "" /wait "%UE%\Binaries\Win64\UnrealEditor.exe" "%CD%\Shieldbreak.uproject" -game -windowed -ResX=1280 -ResY=720 -log -SBSelfTest

:: Keel map tour (1280x720)
start "" /wait "%UE%\Binaries\Win64\UnrealEditor.exe" "%CD%\Shieldbreak.uproject" "/Engine/Maps/Entry?Map=Keel?Mode=Slayer" -game -windowed -ResX=1280 -ResY=720 -log -SBSelfTest

:: Artifact checks only
start "" /wait "%UE%\Binaries\Win64\UnrealEditor.exe" "%CD%\Shieldbreak.uproject" "/Engine/Maps/Entry?Map=Keel?Mode=Slayer" -game -windowed -ResX=1280 -ResY=720 -log -SBSelfTest -SBTestFilter=artifacts
```

- [ ] `Saved\Logs\SelfTest.txt`: compare the result to the 229/229 loop 2 baseline and note any failures, including the intermittent ragdoll pile-up check.
- [ ] `Saved\Logs\SelfTest-Keel.txt`: confirm all checks pass (including zero stuck bots, Keel window material check, and no deprecated `r.TranslucencyLightingVolumeDim` error/stall at Keel load).
- [ ] In `Saved\Logs\SelfTest-Filtered.txt`, confirm the default run passes the mesh and clearance checks, with six components and the expected instance count per kind (eleven instances total). With `-SBNoKeelArtifacts`, confirm zero artifact components.
- [ ] In a disposable desktop checkout, launch the default artifact check with one mesh missing. Confirm `FAIL` names the missing asset and the report records a failure. Restore the mesh before further runs.
- [ ] Record the four-bot average FPS from the full suite and Keel tour alongside the recorded loop 2 runs above.

### 6. Traversal Tests (Default B1–B5 On vs Toggles Off)

```bat
:: Default (B1-B5, landings, traversal fix all ON)
start "" /wait "%UE%\Binaries\Win64\UnrealEditor.exe" "%CD%\Shieldbreak.uproject" "/Engine/Maps/Entry?Map=Keel?Mode=Slayer" -game -log -SBSelfTest -SBTestFilter=traversal -SBTraversalShots -SBCleanShots -windowed -ResX=1920 -ResY=1080 -ForceRes -SBShotTag=travafter

:: All B1-B5 off (compare with PR #47)
start "" /wait "%UE%\Binaries\Win64\UnrealEditor.exe" "%CD%\Shieldbreak.uproject" "/Engine/Maps/Entry?Map=Keel?Mode=Slayer" -game -log -SBSelfTest -SBTestFilter=traversal -SBTraversalShots -SBCleanShots -windowed -ResX=1920 -ResY=1080 -ForceRes -SBNoKeelB1 -SBNoKeelB2 -SBNoKeelB3 -SBNoKeelB4 -SBNoKeelB5 -SBShotTag=travnob

:: Optional: Phys7 walk (verifies Dock centerline after B3)
start "" /wait "%UE%\Binaries\Win64\UnrealEditor.exe" "%CD%\Shieldbreak.uproject" "/Engine/Maps/Entry?Map=Keel?Mode=Slayer" -game -log -SBSelfTest -SBPhys7Watch -SBTestFilter="Phys7 walk"
```

- [ ] Default traversal run passes all checks, including:
  - `Keel traversal: standing clearance on both aprons, 270 cm at B1 bridge and B2 flank doors` (expected minimums: `280 cm` Bridge, `300 cm` Dock, `300 cm` flank, `770 cm` to Galleries walkway).
  - `B1 inward stairs, full rear decks and clear Dock entries`
  - `B2 balcony turns and flights toward mid`
  - `B3 Dock flights flush with the band wall`
  - `B4 long lanes interrupted, flag stands screened from Pod`
  - `B5 crane steps, low rims, catwalk cover and open lift exits`
  - `B1 top landing join is bare and the helm consoles clear the stair curbs` (needs the local art packs)
- [ ] Optional negative checks. `-SBNoKeelDoorLandings` also disables B2. `-SBNoKeelTraversalFix` also disables landings, B1 and B2. On `ade54176` the latter run gave 8 passes and 3 expected failures, including 0 cm at flank doors and 170 cm at bridge side doors.

### 7. Network Parity & Flag Mismatch Test (L2)

```powershell
# Normal Keel local listen/client join
powershell -ExecutionPolicy Bypass -File Tools\TestArenaNetwork.ps1 -Map Keel

# Forced mismatch: host runs default (0x0000007F), client launches with all seven switches off (0x00000000)
powershell -ExecutionPolicy Bypass -File Tools\TestArenaNetwork.ps1 -Map Keel -TestKeelFlagMismatch
```

- [ ] Normal join prints `PASS: Keel client joined, built the same map, and ran for 30 game seconds without arena reference errors.`
- [ ] Mismatch run prints `PASS: the mismatched client rebuilt Keel and matched the server collision, movement-base names and floor traces.`
- [ ] Confirm in the client log:
  - Initial `Keel flag parity: PASS flags=0x00000000`
  - `KeelLayoutFlags synced from server: 0x8000007F (was 0x00000000)`
  - Post-rebuild `Keel flag parity: PASS flags=0x0000007F` with `geometry`, `bases`, and `floor` matching the host build.
  - Zero `SupportsObject`, `GetObjectFromNetGUID`, `Unable to resolve`, or `Stably named sub-object not found` errors.

### 8. 3× 1080p Fixed-View FPS Median (Default vs `-SBNoKeelArtifacts`)

Run 3 alternating pairs at `1920x1080` (zero bots). `Tools\VerifyKeelLoop2.ps1` performs this automatically and computes the medians and delta. Manual equivalent (copy `Saved\Logs\SelfTest-Shots.txt` and `Saved\Profiling\CSV\*.csv` after each launch):

```bat
:: Repeat 3 times alternating (default then -SBNoKeelArtifacts):
start "" /wait "%UE%\Binaries\Win64\UnrealEditor.exe" "%CD%\Shieldbreak.uproject" "/Engine/Maps/Entry?Map=Keel?Mode=Slayer" -game -log -SBSelfTest -SBShots -SBHeroShots -SBCleanShots -windowed -ResX=1920 -ResY=1080 -ForceRes -SBShotTag=def1
start "" /wait "%UE%\Binaries\Win64\UnrealEditor.exe" "%CD%\Shieldbreak.uproject" "/Engine/Maps/Entry?Map=Keel?Mode=Slayer" -game -log -SBSelfTest -SBShots -SBHeroShots -SBCleanShots -windowed -ResX=1920 -ResY=1080 -ForceRes -SBNoKeelArtifacts -SBShotTag=noart1
```

| Recorded on `ade54176` | Run 1 | Run 2 | Run 3 | Median |
|---|---:|---:|---:|---:|
| Default (with artifacts + B1–B5) | 98.3 | 97.9 | 98.4 | **98.3 FPS** |
| `-SBNoKeelArtifacts` | 98.1 | 98.1 | 97.6 | **98.1 FPS** |
| Delta (default minus artifacts off) | | | | **+0.2 FPS** |

- [ ] Both medians are **≥ 78.1 FPS**. Loop 1 recorded 83.4 FPS in a separate session.
- [ ] Artifact cost is within the `1.5 FPS` budget (if over budget, **Mooring Winch** is 4 of 11 pieces / 36% of tris — candidate to cut first).
- [ ] Run-to-run spread is ≤ 5%; if noisy, check background CPU / shader compilation and rerun.
- [ ] Also note the 4-bot average FPS from the Keel tour since the fixed spawn camera may not see every hanging artifact.

### 9. Before / After Screenshot Checklist

#### A. Six Blender Artifacts (`-SBArtifactShots`, default vs `-SBNoKeelArtifacts`)

- [ ] Check all twelve `a01`–`a12` captures for the controls panel, especially `a01` and `a03`. Repeat the after command omitting only `-SBCleanShots` to verify that `-SBArtifactShots` also suppresses the panel on its own.

```bat
:: After (artifacts ON)
start "" /wait "%UE%\Binaries\Win64\UnrealEditor.exe" "%CD%\Shieldbreak.uproject" "/Engine/Maps/Entry?Map=Keel?Mode=Slayer" -game -log -SBSelfTest -SBTestFilter=artifacts -SBArtifactShots -SBCleanShots -windowed -ResX=1920 -ResY=1080 -ForceRes -SBShotTag=artafter

:: Before (artifacts OFF)
start "" /wait "%UE%\Binaries\Win64\UnrealEditor.exe" "%CD%\Shieldbreak.uproject" "/Engine/Maps/Entry?Map=Keel?Mode=Slayer" -game -log -SBSelfTest -SBTestFilter=artifacts -SBArtifactShots -SBCleanShots -windowed -ResX=1920 -ResY=1080 -ForceRes -SBNoKeelArtifacts -SBShotTag=artbefore
```

Build the paired sheet:

```powershell
powershell -ExecutionPolicy Bypass -File Tools\CompareShots.ps1 -Src Saved\Screenshots\Shots -BeforeTag artbefore -AfterTag artafter -Out docs\playtests\2027-01-02_keel_loop2_artifacts
```

| Camera | Artifact | Zone | What to verify | Status |
|---|---|---|---|---|
| `a01_keelstone_deck` | Keelstone | Cradle / deck | Clear mid landmark silhouette; no glare from amber eye | [ ] |
| `a02_keelstone_trench` | Keelstone | Trench | Readable from below; ribs stay outside lift centerline | [ ] |
| `a03_tourniquet_floor` | Tourniquet | North Breach | Clamp jaws seat cleanly on the torn shell rib | [ ] |
| `a04_tourniquet_catwalk` | Tourniquet | Catwalk | Asymmetric clamp reads intentional, not clipped | [ ] |
| `a05_choir_ring` | Choir | South Galleries | 9 pipes mount flush on hull; lit mouths sequence in world X | [ ] |
| `a06_choir_mouth` | Choir | South Galleries | Silhouette reads above reactor ring; no pulse blowout | [ ] |
| `a07_astrolabe_deck` | Astrolabe (×2) | Bridge / deck | Nested rings clear canopy lens; warm lamp face looks seated | [ ] |
| `a08_astrolabe_overwatch` | Astrolabe (×2) | Overwatch | Clear over flag stand; no sightline block | [ ] |
| `a09_semaphore_window` | Semaphore (×2) | Approach / window | Beam sockets cleanly between the two deck pillars | [ ] |
| `a10_semaphore_arm` | Semaphore (×2) | Approach arm | Ring dial and hanging vanes frame the mid route | [ ] |
| `a11_winch_spawn` | Mooring Winch (×4) | Corner Dock spawn | Drum/cable mount to ceiling; lamp spill is balanced | [ ] |
| `a12_winch_south` | Mooring Winch (×4) | South Corner Dock | Grapple hangs on far side of dock; clear of door/route | [ ] |

#### B. Layout Overhaul B1–B5 (paired via `Tools\CompareShots.ps1` from `VerifyKeelLoop2.ps1` output or `-SBNoKeelB1`..`-SBNoKeelB5`)

```powershell
powershell -ExecutionPolicy Bypass -File Tools\CompareShots.ps1 -BeforeDir Saved\KeelLoop2\screenshots\before-nolayout -AfterDir Saved\KeelLoop2\screenshots\after -Out docs\playtests\2027-01-02_keel_loop2_layout
```

| Change | Flag to toggle off | What to verify in before/after shots | Status |
|---|---|---|---|
| **B1** Overwatch stairs inward + full rear decks | `-SBNoKeelB1` | Stairs turn inward cleanly; undersides filled; Overwatch extended to `|Y| 2000`; `≥ 280 cm` Bridge door clearance; clear Dock entries; bot rear-deck path | [ ] |
| **B2** Flank balconies + tall column pullback | `-SBNoKeelB2` | `500 × 300 cm` balconies with `300 cm` turning squares open below; flights descend toward mid; tall column pairs shifted back cleanly; Galleries gap now `770 cm` (was `100 cm`) | [ ] |
| **B3** Dock stairs & Bridge doors moved inward | `-SBNoKeelB3` | `500 cm` Dock flights flush with band wall at `|Y| 2280`; Bridge openings & portal frames cleanly shifted from `|Y| 1650` to `1500` (only with B1 on); `≥ 300 cm` Dock clearance; no leftover frame/decal ghosts | [ ] |
| **B4** Cover & flag-stand screening | `-SBNoKeelB4` | Four `210 cm` bulkheads replace low crates; flag stands screened from Pod by table + raised back; clean team readability against new cover | [ ] |
| **B5** Skill jumps & catwalk cover | `-SBNoKeelB5` | Four Pod corner lips, staggered inner catwalk cover, stepped crane feet; lift exits unobstructed; no collision snags | [ ] |

#### C. Armour Readability & Sign-off Check

- [ ] Re-shoot `-SBArmorShots` (`37_armor_deck`, `38_armor_trench`, `39_armor_bridge`) and confirm white vs black armour and amber visors read clearly against the new B4 cover and hanging artifacts.
- [ ] Record all real numbers, screenshots path, and any issues in `docs/COORDINATION.md`, then release the desktop with `"done, desktop released"`.

---

## Part 2 — Prioritized Deferred Roadmap (Non-Keel, Ready for Parallel Follow-Up)

These remaining open items from `docs/COORDINATION.md` and `docs/HANDOFF.md` do **not** touch Keel layout or Keel artifacts and can run in parallel once capacity allows.

| Priority | Item | Scope & Source | Blockers / Notes |
|---|---|---|---|
| **P1** | **Ragdoll pile-up flake root cause** | Investigate intermittent `A body killed over another dead body lands on it` failure (`COORDINATION.md` Dec 23 / Dec 30 / Goal 2: `6.74` / `-0.52` / `9.88` cm fail vs `13.19`–`30.9` cm pass). | Pure physics/test-harness investigation; no map changes. Do not relax thresholds. |
| **P1** | **Simulated-lag validation for lag compensation (`sb.LagComp`)** | Goal 2 shipped lag compensation **off by default** (`LagComp 26/26` locally, no simulated-lag run yet). Add/run packet-lag validation harness and record accuracy/ghosting results. | Needs desktop UE 5.8 run after Keel Loop 2 releases desktop. |
| **P1** | **Guided practice drills desktop verification** | Uncompiled local branch `mm/shieldbreak-drills` (`5a993a0b`, 20 drills from Muse spec). Build, self-test, and verify drill flow without touching Keel layout. | Independent branch; merge carefully with latest `main` / Goal 2. |
| **P2** | **Body-contact reactions (`sb.BodyContact`) verification** | Uncompiled local branch `mm/shieldbreak-body-collision/merged` (`3b63be94`, 7 self-tests via `-SBTestFilter=BodyContact`). Map-independent cosmetic wall/railing reactions. | Independent of Keel layout/artifacts; needs desktop build & test. |
| **P2** | **Weapon reload audio timing & sidearm polish** | `COORDINATION.md` Nov 11 / Nov 10: align reload audio bank/timing to sequence, sidearm smeared slide edge & cloudy rear sight insert, blurry sniper mag texture, BR idle/reload hand checks. | **Gated:** reload visuals themselves remain frozen pending Vincent's review (do not re-key without his approval). |
| **P2** | **First-person lighting / exposure check for weapons & gloves** | `COORDINATION.md` Nov 4 (Task 7): unlit shot shows correct mid-grey gun and dark glove, so FP contrast is driven by FP fill/exposure. Check `sb.FPSheen` / `sb.FPLight` across weapons on a non-Keel fixture (Crucible). | Small, scoped lighting pass; measure FPS before/after. |
| **P2** | **Update `docs/HANDOFF.md` top section** | The January 2 handoff predates the final loop 2 measurements and the PR #50 merge. Record the desktop results and merged revision. | Docs-only; use the loop 2 entries in `COORDINATION.md`. |
| **P3** | **Online / Epic Relay setup (`docs/EOS_SETUP.md`)** | Internet join codes via Epic's free relay; human playtest, online join, and 8-human 4v4 verification. | Requires Vincent's Epic developer portal setup; do not claim online/8-human results until verified. |
| **P3** | **Tripo Battle Rifle pilot conversion prep** | Write conversion checklist mirroring `Art/blender/import_tripo_soldier.py` + `DumpGripData.bat` → `pose_grips.py` step so conversion is same-day when Vincent drops his GLB. | **Gated:** Vincent runs Tripo generation himself; never spend his credits. |
| **P3** | **Other maps (Creekbed / Spire) deferred passes** | Creekbed outpost FPS before/after & Step 0 baseline (`docs/CREEKBED_SLICE_PLAN.md`); Spire lower silhouette / moving player-view review. | **Gated:** paused until Keel is officially signed off as done. |
