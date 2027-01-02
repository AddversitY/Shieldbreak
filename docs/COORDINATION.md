## Keel loop 5 brightness fix (DESKTOP-888HMR5, 2027-01-02, 09:37–10:17 ET)

Vincent found `keel_l5_after_l5_vincent_view.png` far too dark in the upper vault, ceiling and far-left wall. GPT-6.3 Astra restored fill with no extra dynamic lights, in `4bee3ff5` and `ecd2b599`, on `mm/loop5/merged`. Not pushed, not merged. Toggle `-SBNoKeelLoop5Brightness` restores the darker Loop 5 lighting.

- Cause: declutter removed two vault trusses and their lamps, removed torn-rib lights with the ribs, and dimmed ceiling lamp panels (emissive 9 to 3.5) and trim.
- Fix: remaining truss end tubes raised and aimed farther toward the band walls, pod belly strips reach the vault, ceiling panel emission restored to 9, recessed trim strengthened, indirect lighting 1.8 on Keel, then wall-facing tubes at 2.1x and pod strips at 2.25x with shadow gamma 1.18. Clean ceiling kept.
- Build `ecd2b599`: `BUILD_EXIT=0` (29s).
- Loop 5 fail-closed artifact checks: **10 passed, 0 failed**.
- Traversal: **24 passed, 0 failed**.
- 1080p fixed-view FPS, 3 runs on `ecd2b599`: **99.7 FPS** median (`99.3 / 99.7 / 99.7`). Same session on `4bee3ff5`, alternating: brightness on median **99.4** (`99.9 / 99.4 / 99.0`), `-SBNoKeelLoop5Brightness` median **100.4** (`100.6 / 100.4 / 100.0`). The earlier Loop 5 median of 110.7 was measured in a faster session; this session is about 10 FPS slower even with the brightness fix off, and the fix itself costs about 1 FPS.
- Luminance, Vincent view: left wall band before 46.8, dark Loop 5 3.3, after2 38.9. Upper vault before 74.5, dark 7.7, after2 72.6. Ceiling overview left wall before 47.7, after2 55.0.

## Keel loop 5 desktop results (DESKTOP-888HMR5, 2027-01-02, 08:59–09:28 ET)

Built and tested in Unreal Engine 5.8.4 on Vincent's desktop (`DESKTOP-888HMR5`, AutoSDK `UE_SDKS_ROOT` + `-Compiler=VisualStudio2022`). Local branch `mm/loop5/merged` stacked on Loop 4 `mm/loop4/merged` (`ad612536`, draft PR #55 `cursor/keel-loop4-polish`), not pushed and not merged. Joins L5-T1 (Claude Opus 5.6, `6a6f80f4`), L5-T2 (GPT-6.3 Astra, `43c4bb4f`), L5-T3b (Gemini 4 Neon backup after Gemini 4 Carbon timed out, `c5323376`), L5-T4 (GPT-6.2 Sol, `fdac22b2`), L5-T5 (Gemini 4 Neon, `9c08a103`), and L5-T6 (Claude Opus 5.6 integration + ceiling declutter + combined review, `4f60c41f`). Desktop lock claimed at 08:59 ET and released at 09:30 ET.

- **UE Import + Build:**
  - `Tools\ImportKeelLoop5StructKit.bat`: `IMPORT_STRUCT_KIT_EXIT=0` (47s), imported 5 Nanite structural kit meshes (`SM_SB_Kit_KeelLoop5_{CornerCap,CoverArmor,PlatformFascia,RampStringer,WallButtress}.uasset`).
  - `Tools\create_keel_surfaces.py` (from regenerated 2048px `T_SB_KeelLoop5*Masks.png`): `IMPORT_SURFACES_EXIT=0` (12s), `RESULT OK: M_SB_KeelHull and MI_SB_KeelLoop5Trim/Plate/Deck/Frame/Mauve/MauveDark`.
  - Incremental C++ Build (`4f60c41f`): `BUILD_EXIT=0` (39s).
- **Automated Tests (`4f60c41f`):**
  - Fail-closed artifacts / struct-kit / materials / declutter checks: **10 passed, 0 failed** ALL ON and **10 passed, 0 failed** ALL OFF (`-SBNoKeelLoop5StructKit -SBNoKeelLoop5Materials -SBNoKeelLoop5Declutter`).
  - Traversal: **24 passed, 0 failed** (collision and gameplay geometry unchanged).
  - Keel tour: **82 passed, 1 failed** (avg **159.8 FPS** over 75s with 4 bots; all Keel gameplay, lift, traversal, artifact, and Loop 5 checks passed; 1 failure was a bot walking through the static overview camera at `(1400, 750, 360)` for 8 frames at 7.3s).
  - Full self-test suite: **228 passed, 1 failed** (avg **154.8 FPS** over 75s with 4 bots; the 1 failure is the known intermittent ragdoll pile-up flake: `upper pelvis stayed 2.28 cm above the lower one's`).
- **1080p Fixed-View FPS Medians (3 alternating runs each):**
  - **Loop 5 ALL ON** (StructKit + Materials + Declutter): **110.7 FPS** (`111.0 / 110.7 / 110.5`, **+1.0 FPS** vs side-by-side ALL OFF `109.7 FPS`, **+0.8 FPS** vs Loop 4 `109.9 FPS`).
  - **Loop 5 ALL OFF** (`-SBNoKeelLoop5StructKit -SBNoKeelLoop5Materials -SBNoKeelLoop5Declutter`): **109.7 FPS** (`109.5 / 109.7 / 109.7`).
- **Visual Verification (`/workspace/shieldbreak-tests/loop5/`):**
  - Exact camera match on `keel_l5_{before,after}_l5_vincent_view.png` and wide ceiling view on `keel_l5_{before,after}_l5_ceiling_overview.png`.
  - Confirmed chamfered ramp stringers + kick plates, bevelled cover-block armor cladding, platform fascias, tall wall pilasters/buttresses, layered non-tiling `M_SB_KeelHull` surfaces, recessed warm amber trim replacing blown-out white neon bars, and decluttered 16 m even truss ceiling (teardrop pendants and redundant louvres/trusses removed).
  - Visual note for Vincent: removing the two trusses nearest the pod also removed 6 overhead lights, making the upper vault and far-left wall darker in `l5_vincent_view`. Easy follow-up tweak if he wants more ambient brightness (raise intensity on the remaining 4 even trusses, zero extra lights).

## Keel loop 4 desktop results (DESKTOP-888HMR5, 2027-01-02, 06:48–07:37 ET)

Built and tested in Unreal Engine 5.8.4 on Vincent's desktop (`DESKTOP-888HMR5`, AutoSDK `UE_SDKS_ROOT` + `-Compiler=VisualStudio2022`). Local branch `mm/loop4/merged` stacked on Loop 3 `mm/loop3/merged` (`b07d9bb5`, draft PR #54 `cursor/keel-loop3-polish`), not pushed and not merged. Joins L4-T1 (Claude Opus 5.6, `935591fe`), L4-T2 (GPT-6.3 Astra, `f797c0b5`), L4-T3 (Gemini 4 Neon, `7e03487f`), L4-T4 (GPT-6.2 Sol, `405b0929`), L4-T5 (Claude Opus 5.6 integration + review, `ef11b33c`), and L4-T7 (GPT-6.2 Sol PR #54 Black-team readability fixes, `e652995e`). Desktop lock claimed at 06:36 ET and released at 07:37 ET.

- **UE Import + Build:**
  - `Tools\ImportKeelLoop4Artifacts.bat`: `IMPORT_L4_EXIT=0` (37s), imported `SM_SB_Kit_KeelLoop4_GravLiftPad.uasset` (36,756 B) + Nanite.
  - Incremental C++ Build (`e652995e`): `BUILD_EXIT=0` (95s).
- **Automated Tests (`e652995e`):**
  - Full self-test suite: **229 passed, 0 failed** (avg **156.2 FPS** over 75s with 4 bots).
  - Keel tour: **80 passed, 0 failed** (avg **161.7 FPS** over 75s with 4 bots; both gravity lifts landed 25 uu off target with `2/2` Loop 4 floor emitters).
  - Traversal: **24 passed, 0 failed** (default) AND **24 passed, 0 failed** with opt-in `-SBKeelLoop4Sightlines`.
  - Fail-closed artifact + lift pad tests: **7/7** ON (`6/6` Loop 2 + `8/8` Loop 3 + `2/2` Loop 4 grav-lift emitters with no pole) and **7/7** with `-SBNoKeelLoop4GravLift` (clean fallback).
- **1080p Fixed-View FPS Medians (3 alternating runs each):**
  - Final `e652995e` **ALL ON** (GravLift + BlackRim + Treads): **109.9 FPS** (`110.0 / 109.9 / 109.2`, **+0.7 FPS** vs Loop 3 `109.2 FPS`, **+1.0 FPS** vs `main 6ae68555` `108.9 FPS`).
  - Toggle matrix on `ef11b33c`: ALL ON **109.8 FPS** (`109.9 / 109.8 / 109.8`), `-SBNoKeelLoop4BlackRim` **109.5 FPS** (`109.8 / 109.5 / 109.3`), `-SBNoKeelLoop4Treads` **109.5 FPS** (`109.4 / 109.9 / 109.5`), `-SBNoKeelLoop4GravLift` **109.6 FPS** (`109.6 / 109.3 / 109.6`).
  - Opt-in hero shots: `-SBKeelLoop4Sightlines` **109.7 FPS**, `-SBKeelPhotoSpace` **109.7 FPS**.
- **4v4 Network + KotH / CTF Mode Spot Check (`Tools\VerifyKeelLoop4Modes.ps1`, `MODES_VERIFY_EXIT=0`):**
  - `Tools\Test4v4Network.ps1`: **exit 0** (all 5 checks passed; 21/21 roster samples balanced 4v4).
  - KotH SelfTest: **5 passed, 0 failed** (`KOTH-hill_amber.png`, `KOTH-hill_white.png`, `KOTH-hill_black.png`).
  - CTF SelfTest: **4 passed, 0 failed** (`CTF-flag_white.png`, `CTF-flag_black.png`).
  - Visual check: confirmed spotless `a01` (zero controls overlay, zero `RESPAWN IN N`), cyan grav-lift pole replaced by Keel emitter ring, stair tread cleats visible, opt-in `27_hero_door_out` diagonal sightline open, and Black CTF flag / KotH hill readable with lighter graphite + amber accents.

## Keel loop 3 desktop results (DESKTOP-888HMR5, 2027-01-02, 04:50–05:52 ET)

Built and tested in Unreal Engine 5.8.4 on Vincent's desktop (`DESKTOP-888HMR5`, AutoSDK `UE_SDKS_ROOT` + `-Compiler=VisualStudio2022`). Local branch `mm/loop3/merged` on `main` `6ae68555`, not pushed and not merged. Joins T2 (GPT-6.2 Sol, `9a9ac624`), T3b (GPT-6.2 Sol backup for Gemini Neon 429, `c07c43f2`), T4 (Claude Opus 5.6, `30ed5e79`), T5 (GPT-6.3 Astra, `5d91cb54`), and T9 (Claude Opus 5.6 integration + final combined-diff review, `5bc3a898`). Desktop lock claimed at 04:50 ET and released at 05:53 ET.

- **Baseline on `main` `6ae68555` (T1, covers rebuild of ragdoll-logging commit `aba93eff`):**
  - Build: `BUILD_EXIT=0` (143s).
  - Full self-test suite: **223 passed, 4 failed** (3 reload-pose sampling flakes + 1 ragdoll pile-up check; avg 106.6 FPS over 75s with 4 bots).
  - Keel tour: **77 passed, 0 failed** (avg 139.5 FPS over 75s with 4 bots).
  - Traversal: **24 passed, 0 failed**. Artifacts: **4 passed, 0 failed**.
  - 1080p fixed-view FPS medians (3 alternating runs each): **108.9 FPS** with artifacts ON (`108.9 / 107.4 / 109.4`), **109.1 FPS** with `-SBNoKeelArtifacts` (`109.4 / 108.4 / 109.1`).
- **Loop 3 merged (`mm/loop3/merged`, `5bc3a898` + 5 Loop 3 uassets, T10):**
  - UE Import + Nanite (`Tools\ImportKeelLoop3Artifacts.bat`): `IMPORT_EXIT=0` (28s), 5 uassets (`SM_SB_Kit_KeelLoop3_{Fairlead,Figurehead,Floodgate,Loom,SoundingLine}.uasset`).
  - C++ Build: `BUILD_EXIT=0` (108s).
  - Full self-test suite: **229 passed, 0 failed** (avg **135.4 FPS** over 75s with 4 bots).
  - Keel tour: **79 passed, 0 failed** (avg **161.3 FPS** over 75s with 4 bots).
  - Traversal: **24 passed, 0 failed**.
  - Fail-closed artifact tests: **6/6** ON (`6/6` Loop 2 + `8/8` Loop 3 components, least drop 580 cm), **5/5** with `-SBNoKeelLoop3Artifacts` (0 Loop 3 components), **4/4** with `-SBNoKeelArtifacts` (0 Loop 2 + 0 Loop 3 components).
  - 1080p fixed-view FPS medians (3 alternating runs each):
    - **ALL ON** (Loop 2 + Loop 3 artifacts + Loop 3 visuals): **109.2 FPS** (`109.1 / 109.6 / 109.2`, **+0.3 FPS** vs baseline `108.9 FPS`).
    - `-SBNoKeelLoop3Artifacts`: **109.4 FPS** (`109.3 / 109.4 / 109.5`).
    - `-SBNoKeelLoop3Visuals`: **109.0 FPS** (`109.0 / 108.5 / 109.0`).
    - `-SBNoKeelArtifacts -SBNoKeelLoop3Visuals`: **108.9 FPS** (`108.9 / 108.9 / 108.9`).
  - Visual check: `a01`/`a03` artifact captures confirmed free of the controls overlay; HUD shows WHITE / BLACK with amber trim (zero red/blue); door/bridge framing and all 5 Loop 3 Blender artifacts verified clean with no orange hull wash.
- **Simulated-lag report on PR #49 (`1d51832f`, T7, report only — NOT merged):**
  - Build: `BUILD_EXIT=0` (138s). `Tools\TestLagCompSim.ps1` ran 4 local two-process listen matches (205s, exit 1).
  - At 60 ms ± 10 ms per-process delay (~236 ms RTT): `sb.LagComp 0` confirmed **2/24 (8.3%)** with **22 ghost misses**; `sb.LagComp 1` confirmed **20/23 (87.0%, +18 shots)** with **3 ghost misses (-19)**, **0 ghost hits**, **0 rejected**, and **20 historical damage hits** (max rewind 150 ms).
  - Exit 1 reason: even at 0 ms added delay on 60 Hz `-nullrhi` loopback, UE authoritative `MeanPingMs` reported 86.8 ms / 84.2 ms (exceeding the script's hard `<= 50 ms` zero-delay ceiling) and 20/24 confirmed (below `>= 22/24`).
- **Not run in T10:** `Tools\Test4v4Network.ps1` and manual KotH/CTF playtest for the new team colours (still worth a quick spot check before release).

## Keel loop 2 desktop results (DESKTOP-888HMR5, 2027-01-02, about 01:35-02:46 ET)

Built and run in Unreal Engine 5.8.4. Nothing pushed, nothing merged to main.

**Commits.** First desktop build was `d86aec8b`. Review fixes landed after that: `7775da3e` (Claude Opus 5.6, Neon R1b findings) and `ade54176` (GPT-6.3 Astra, visual tweaks from Astra R2). Final desktop runs below are on `ade54176`. Later local merges added docs and a ragdoll investigation only: HANDOFF refresh (Gemini Helium `73e926ae`), drills compatibility note (Claude Sonnet 5.6 `6b1ef421`), ragdoll logging (Claude Opus 5.6 `aba93eff`, after Gemini Carbon hit its quota). Those later commits were not rebuilt.

**Build.** `Tools\\BuildEditor.bat` failed because it could not see the Visual C++ toolchain. The same build succeeded with the previous loop's AutoSDK path (`UE_SDKS_ROOT`) and `-Compiler=VisualStudio2022`. Artifact import `Tools\\ImportKeelArtifacts.bat` succeeded; six `.uasset` files are on the desktop and are not in git yet (Git LFS is not installed on the box).

**On `d86aec8b`**
- Traversal 24/24. Nearest stairs to any of 14 openings: 280 cm.
- Artifacts on 4/4; artifacts off 3/3.
- Keel tour 77/77, 164.1 FPS average with 4 bots.
- Full suite 229/229, 158.4 FPS average with 4 bots.
- 1080p fixed view, three alternating runs. Artifacts on: 97.9, 98.0, 97.5 (median 97.9). Artifacts off: 97.4, 97.9, 97.1 (median 97.4).
- Network: default join PASS. `-TestKeelFlagMismatch` PASS: mismatched client rebuilt Keel and matched server collision, movement-base names and floor traces.

**On `ade54176`**
- Traversal 24/24, nearest 280 cm.
- `-SBNoKeelB1` traversal 23/23, nearest 240 cm at the bridge side doors.
- `-SBNoKeelTraversalFix` traversal 8 passed, 3 failed, as intended (flank doors 0 cm, bridge side doors 170 cm).
- Artifacts 4/4.
- Keel tour 77/77, 163.5 FPS average with 4 bots.
- Full suite 229/229, 135.3 FPS average with 4 bots.
- 1080p fixed view, three alternating runs. Artifacts on: 98.3, 97.9, 98.4 (median 98.3). Artifacts off: 98.1, 98.1, 97.6 (median 98.1). Both medians are above the 78.1 target. Artifact cost is within noise (on median is 0.2 FPS higher than off).
- `-TestKeelFlagMismatch` PASS again.

These 1080p numbers are higher than the 83.4 median recorded for PR #47. They were measured the same way (`-SBShots -SBCleanShots`, 20 s fixed view) but not side by side with that earlier build in this session, so treat the comparison with PR #47 as indicative, not a controlled before/after.

**Screenshots.** Copied to `/workspace/shieldbreak-tests/keel-loop2/` (earlier set) and `/workspace/shieldbreak-tests/keel-loop2/final/` (includes `keel_art_final_*` and `keel_layout_after_final_*` from `ade54176`, plus before sets). The artifact cameras `a01` and `a03` have the controls overlay open, which hides part of the Keelstone and Tourniquet.

**Reviews.** Gemini 4 Neon reviewed layout and artifacts (Carbon timed out): 0 high, 3 medium, fixed in `7775da3e`. GPT-6.3 Astra reviewed the desktop screenshots: keep all six artifacts (4 keep, 2 tweak, 0 drop). Astra then applied the tweaks in `ade54176`.

**Deferred follow-up, separate branch.** GPT-6.2 Sol added a simulated-lag A/B harness on `mm/keel-loop2/lagharness-sol` (`d32157a2`). Not compiled or run in Unreal. Lag compensation stays off by default.

## Keel loop 2: layout B1 to B5, flag replication and artifacts, merged. NOT COMPILED, NOTHING RUN IN UNREAL (2027-01-02)

Local branch `mm/keel-loop2/merged`, not pushed, on PR #47's `4ac1259c`. It joins layout (L1, GPT-6.3 Astra, `bcc6486a`), replication (L2, GPT-6.2 Sol, `6c19630e`), artifacts (A1, Claude Opus 5.6, `286987e9`) and docs and desktop runner (D1, Claude Sonnet 5.6, `6235d1d3`). Merged by Claude Opus 5.6 (I1). No desktop claim was made.

**Layout (L1).** Applied in `BuildKeelLayout` before geometry, dressing, spawns and navigation; the generated map data is unchanged.
- **B1** turns the Overwatch stairs inward along the rear wall and extends the deck to |Y| 2000, with a bot path along |X| 5050. **B2** adds 500 x 300 cm flank balconies with a turning square; their stairs run toward mid, and both tall column pairs move back.
- **B3** puts the Dock stairs flush at |Y| 2280 and moves the four bridge side openings from |Y| 1650 to 1500, or they would be 130 cm from those stairs. **B4** replaces four low crates with 210 cm bulkheads and screens each flag with a table and raised back.
- **B5** adds pod corner lips, inner catwalk cover and stepped crane feet. Bots skip cover tops. No new lights, materials or spawn changes.
- L1's offline harness passed all 128 switch combinations. Smallest door floors: 280 cm bridge, 300 cm flank, 300 cm dock. Galleries stair foot to walkway 770 cm (was 100). Steepest flight 26.57 degrees. Its approximate link model reached all 33 bot targets; that says nothing about bots in the game.

**One seven-bit mask (L2 + I1).** `EShieldbreakKeelLayoutBits` in `ShieldbreakKeelLayout.h` is the only list: traversal fix, door landings, B1 to B5 (default `0x7F`). The server publishes the mask it built with in `AShieldbreakGameState::KeelLayoutFlags`. A client that built another one rebuilds in place: collision, dressing, lights and the `Piece_NNN_KeelXX` movement-base names.
- `-SBNoKeelDoorLandings` also turns off B2 (mask `0x75`); `-SBNoKeelTraversalFix` turns off the landings, B1 and B2 (`0x70`). Use `-SBNoKeelB1` to `-SBNoKeelB5` together to compare with PR #47.
- `-SBNoKeelPass3`, `-SBNoKeelFpsPass3` and `-SBNoKeelArtifacts` are visual only and stay local to each machine.
- `Tools\TestArenaNetwork.ps1 -TestKeelFlagMismatch` now starts the client with all seven off (`0x00`), so every bit has to change. The client must log the sync and match the host's geometry, names and floor heights.

**Artifacts (A1 + I1).** Six original hanging pieces, 11 placed, 17,124 triangles, visual only ([KEEL_ARTIFACTS.md](KEEL_ARTIFACTS.md)). `Tools/check_keel_artifacts.py` now reads the real B1 to B5 numbers from the C++ and passes. Before that it passed on the brief's numbers and missed two clashes:
- B1's top landing ran under the Astrolabe, 374 cm below its rim. The Astrolabe is rebuilt at three quarters size and ends 59 cm short of the landing.
- Camera `a07` stood inside the B1 stairs; it has moved, and so has `a02`, which looked into a ramp. `32_space_empty` (`-SBSpaceShots`) faced the new landing and has moved too.
- The Keelstone went up 28 cm, its rails hidden in the ceiling: 34 cm over a lift rider's head instead of 6.

**Checked offline (I1).** The merged mask, layout and artifact table code compiled and ran against small stand-ins for the UE types: the masks above are its output, all 56 reachable masks give different layouts, and the checker's map equals the C++ one. The repo's map validator finds no problems in any authored map or in Keel with B1 to B5. `VerifyKeelLoop2.ps1` ran to the end on PowerShell 7.4 with a fake editor and sorted all 12 artifact views. The replication, rebuild, dressing and self-test code has only been read.

**Review fixes (F1, Claude Opus 5.6, from Gemini 4 Neon's R1b review). Also not compiled or run in Unreal.**
- With B1, the four helm consoles stand 30 cm nearer mid (|X| 4370 to 4570). Their mesh moves 12 cm more: its lip would still have sat 10.5 cm inside the stair curb.
- B3 moves the bridge side doors only when B1 is on. With `-SBNoKeelB1` or `-SBNoKeelTraversalFix` they stay at |Y| 1650, clear of the old Overwatch stairs; the Dock stairs are flush either way. For that layout the door distance check ignores the Dock stairs behind the band wall.
- The edge strip and wall panel stop at |Y| 450, where B1's top landing meets the rear deck. A new traversal check covers that join and the consoles.
- Views 23, 24, 26, 27, `t08` and `t25` aim at the moved columns and doors.
- Seen, not changed: the Dock edge strip (4.5 cm) also crosses the Galleries walkway's entry (|X| 3900, Y -3600 to -3100). It is older than this loop.

**F2 visual polish from Astra R2 (local only, 2027-01-02).** Keelstone amber emission drops from 1.5 to 1.1. The iris shares that slot with the blade shoes and rib tips. The Breach ceiling lamp and housing move together to X -240, Y 2400. Both B2 Breach flights reuse the pearl seam on the exposed curb. Both B5 catwalk blocks share a separate instance group so their recessed panels can use roughness 0.58 without changing the trim or other cover. No collision changes or added lights.
- `git diff --check` and `python3 Tools/check_keel_artifacts.py` passed. No Unreal build, captures or FPS measurement for F2. Recheck a01, a03–a04, 11, 22 and 30 on desktop and compare FPS.

**Desktop, one at a time:**
1. `Tools\ImportKeelArtifacts.bat`, then `powershell -ExecutionPolicy Bypass -File Tools\VerifyKeelLoop2.ps1 -Build`: build, full suite, Keel tour, traversal, artifact checks with the 12 `a01` to `a12` views on and off, three 1080p fixed-view runs with and without the artifacts (target 78.1 FPS or more), and "before" views for each of B1 to B5.
2. `Tools\TestArenaNetwork.ps1`, then again with `-TestKeelFlagMismatch`.
3. The Phys7 walk and a four-bot match. Look at the balcony turns, portal and column dressing, lifts, skill jumps, flag pickup and both teams' routes.
4. Commit the six imported `.uasset` files through Git LFS.

## Keel finish loop: door landings, traversal, visual pass 3, FPS pass 3, map fixes (multi-model, 2027-01-01 evening)

Local branch `mm/keel-loop/keel` at `bbc6d293` (code identical to desktop-tested `7071763b`; later commits are docs only). Not pushed; exported as `/workspace/shieldbreak-roadmap/keel-loop-keel.patch.txt` against base `02382331` (draft #44 merged with #41 desktop fixes). Desktop: DESKTOP-888HMR5, UE 5.8.4.

- **Doors and stairs (top priority, Vincent 20:45: stairs start too close to doors, no landing):** Claude Opus 5.6 A4 added flat 2.7 m landings outside the four flank doors (D08/D09/D14/D15) by moving the stairs out and shortening the run 8.0 to 7.0 m (26.6 degrees). Bridge side doors: 170 to 240 cm (A3 moved the overwatch stair foot back 70 cm). Dock doors 372 cm. Opus A3 traversal fixes: flush ramp tops, dressing cleared from doorways and stair flights, bare jambs. GPT-6.3 Astra reviewed (A5, V2, V3): keep all four landings, no new defects; the Galleries landing edge is dim. Toggles `-SBNoKeelDoorLandings` and `-SBNoKeelTraversalFix` change collision, so server and clients must match. New self-test checks the distance from each door opening to the nearest stair start or end (minimum 240 cm).
- **Visual pass 3 (GPT-6.3 Astra):** warm exit cues, quieter seams, `-SBNoKeelPass3`. Astra V4 screenshot review: keep pass 3; hold final sign-off until both armour colours are checked in play.
- **FPS pass 3 (Claude Opus 5.6):** `-SBNoKeelFpsPass3`. Opus A7 renamed the deprecated `r.TranslucencyLightingVolumeDim`, which raised an engine error at Keel load; the `7071763b` log shows the new name and no deprecated-setting error.
- **Map fixes (GPT-6.2 Sol M1b, after Gemini Carbon hit its quota):** spawn sightline check (`-SBNoSpawnFix`, all maps), centred Keel bot grid (`-SBNoKeelCenteredNav`), Keel hill shuffle (`-SBNoKeelHillShuffle`). Carbon's map review is in docs/KEEL_MAP_DESIGN_REVIEW.md.
- **Camera check (Claude Opus 5.6 A6):** the one earlier Keel tour failure "camera never sits inside a character" is the self-test overview camera 10 cm above a deck, a known intermittent failure. Not fixed; diagnostics added only.

**Desktop results**
- `7071763b`: build OK. Full suite 229/229 (111.3 FPS, 4 bots). Keel tour 67/67 (95.5 FPS). Traversal 16/16. 1080p fixed view 83.5 and 83.5 FPS.
- `5a2840c0`: full 229/229; Keel tour 67/67 twice; traversal 16/16 twice, nearest stairs 240 cm across 14 openings. With `-SBNoKeelDoorLandings`: 14 passed, 2 failed as intended (four flank doors 0 cm). With `-SBNoKeelTraversalFix`: failed as intended (bridge side doors 170 cm). Bot match 5/5, 89.7 FPS (base 5/5, 85.8).
- 1080p fixed view on `5a2840c0`, three runs: base 79.8 / 79.4 / 78.6 (median 79.4); Keel 84.3 / 83.4 / 83.3 (median 83.4, target 78.1). Keel with traversal, pass 3 and FPS pass 3 off: 79.0.
- Base `02382331` full suite later run: 229/229.
- Earlier `b801a38c`: reload pose sampling failures and one camera failure; the reload sampling failures did not recur in later runs.
- Opus I2 final review: no code defects; re-measured flank doors 270 cm, bridge side doors 240 cm, dock doors 372 cm.

**Goal 2** (separate line on draft #43, local `mm/keel-loop/goal2-final-review` at `95c774b6`, exported as `keel-loop-goal2.patch.txt`): graphics presets (Sol), controller labels, menu map descriptions, rejoin (Sonnet), lag compensation off by default `sb.LagComp` (Opus, Sol review), Sanctum sigils white/black (Sonnet, Sol review). Desktop `afc8d77e`: full 269 passed, 1 failed (ragdoll pile-up, known flake); Roadmap 40/40. `9ec95815`: build OK; full 295 passed, 1 failed (same pile-up); Roadmap 42/42; LagComp 26/26. Base `14e5e5c5`: full 245 passed, 1 failed (pile-up); Roadmap 18/18. Sol G11 final review `95c774b6`: build OK; full 296/296; Roadmap 42/42; LagComp 26/26. Desktop released after the runs.

Not done: human play test, online test, simulated-lag run for lag compensation, armour readability shots. Gemini quota was exhausted from 20:50 until about 01:12, so Gemini did no work after its earlier audits and docs.

**Keel load stall: deprecated setting name replaced. UNCOMPILED AND UNTESTED (Claude Opus 5.6, 2027-01-01, branch `mm/keel-loop/cvar`, local only).** Keel FPS pass 3 read `r.TranslucencyLightingVolumeDim`, deprecated since UE 5.7; in the first desktop run that raised an engine error and a 3.9 s stall at Keel load. It now uses `r.TranslucencyLightingVolume.Dim`, with the old name only as a fallback. Same values, still off with `-SBNoKeelFpsPass3`. `Tools/MeasureKeelWindows.ps1` uses the new name too, so its `FpsPass3` modes need a rebuilt editor.

**Keel desktop results for draft #41 (Codex following Claude, DESKTOP-888HMR5, 2026-12-30, branch `cursor/keel-overnight-pass-14f4` at `69ef2bef`, baseline `43ea610b`).** Default improved over main in the fixed view and in the single Keel bot match. The 78.1 FPS target remains open.
- **Build and tests:** editor build passed with AutoSDK. Crucible first passed 223 with four failures, including three missed reload samples. The second run passed 228/229 at 155.8 FPS with four bots. Keel passed 51/51 at 127.9 FPS with four bots and zero stuck. Baseline passed 229/229 and 50/50 at 132.8 and 115.0 FPS respectively.
- **Pile-up:** both full runs failed (6.74 and -0.52 cm). Isolated drops alternated between #41 (13.19 pass, 11.03 fail) and main (20.96 pass, 9.88 fail). This reproduces the existing flake. Cause open. No physics, threshold or reload changes.
- **Windows:** moved the check to the map tour and fixed the Moon URL. Default, photo, repeat photo and missing-photo checks each passed 3/3. With all four imported packages unavailable, `-SBKeelPhotoSpace` logged FALLBACK and all three panels used `M_SB_KeelDeepSpace`. All four SHA-256 hashes matched after restoration. Painted remains the default.
- **Import:** RESULT OK. Full mip sizes from ListTextures were 43,712 KB for BC6H stars at 8192 x 4096 and 5,504 KB each for DXT1 Jupiter and Moon at 4096 x 2048, totalling 53.44 MiB. The material and textures use LFS. Sources stay local. See [credits](ASSET_CREDITS.md#keel-window-views-2026-12-30).
- **1080p fixed spawn, zero bots:** [individual runs and GPU timings](playtests/2026-12-28_keel_space_windows/desktop-2026-12-30.csv). Three-run reported medians were main 68.6, default 74.5, trim off 71.9, roughness fix off 75.0 and both off 67.5 FPS. The first main, default and both-off runs included additional hero stills before the same spawn camera. Other runs skipped those stills.
- **Timer caveat:** the start timestamp loses precision in a float. The reports give 19.1 to 20.9 s for about 20 s in the logs. Frame counter differences across the two step markers divided by log time give medians of 69.3, 73.1, 71.9, 72.5 and 69.5 FPS respectively. Median profiled frame fell from 13.63 to 13.04 ms. Separate space stills gave single readings of 75.2 photo, 71.8 painted and 70.9 photo with nebula 0.2.
- **Open:** Vincent's visual decisions and the performance target. Local only, no online or eight-human test. Done, desktop released.

**Roadmap Track B, Keel pass 2 and measurement tools. UNCOMPILED AND UNTESTED in Unreal (cloud, Dec 30, 2026).** No desktop run, visual approval or FPS result.

- **GPT-6.3 Astra (T5)** adjusted graphite panels, steel highlights, bridge trim and seams. [Pass 2](KEEL_VISUAL_PASS2.md) defaults on. `-SBNoKeelPass2` restores #41 independently of `-SBNoKeelRoughFix` and `-SBNoKeelFpsTrim`. No layout, collision, window, gameplay or menu changes.
- **Gemini 4 Neon (T6)** added fixed-view CSV profiling (`-SBNoCsvProfile` disables it), load reports, shot comparison and optional post-benchmark `-SBArmorShots` / `-SBArmourShots`. Use existing `sb.Soldier2Look -1` for white and black suits. No new cvars.
- **GPT-6.3 Astra (T12)** fixed FPS clock precision, trench pair placement, capture checks, CSV statistics and shot tooling. Keel layout and door checks, sampled sightlines and synthetic PowerShell 7 checks passed. No new C++ API names remain unconfirmed against existing code or Epic’s UE 5.8 docs. Verify actual `CsvProfile` file location, flush, frame/thread/GPU columns, imported material slots and Windows image output on 5.8.4.
- **Integration** — #41 still at base `69ef2bef`. #42 (`c51b4daf`) conflicts at the top of this log. Keep all entries when Track A adds its own. `ShieldbreakSelfTest.cpp` overlaps both without a source conflict. Track A’s credits and #41’s photo credits also apply separately.
- **Desktop** — Check VS 2022 and local packs. Follow [Keel measuring](KEEL_MEASURING.md) sequentially for the editor build (`-MaxParallelActions=2`), full self-test and Keel tour. Run `Tools\MeasureKeelWindows.ps1 -Mode Pass2 -Runs 3 -ArmorShots` at 1080p, then three alternating four-bot pairs per [pass 2](KEEL_VISUAL_PASS2.md). Inspect views 37–39 for both suits and amber detail. Repeat noisy pairs. Keep pass 2 only if neither median regresses. The fixed-view target remains 78.1 FPS.

**Keel overnight batch: FPS recovery, four visual touch-ups, photo-space windows and the finish plan. NOT COMPILED OR TESTED (Claude + Codex + Muse, cloud, 2026-12-28, branch `mm/shieldbreak-keel-next/merged`, local only, not pushed).** Follows up the 2026-12-23 beauty pass. Written and checked by reading only: Unreal never ran, so there was no build, import, self-test, screenshot or FPS run, and no gain is claimed. **Everything waits for Vincent's approval of a desktop build and tests.**
- **FPS (Claude, `9a060c2c`):** on Keel, Lumen reflections trace below roughness 0.38 (was 0.40) and bounce light refreshes at half speed. `-SBNoKeelFpsTrim` = old; tune with `-SBKeelReflectRough=` and `-SBKeelBounceSpeed=`. Details: `docs/KEEL_FPS_RECOVERY.md`.
- **Look (Codex, `fd70ebbc`):** two Breach lamps moved, narrowed and dimmed (view 23); calmer canopy finish (13, 18); panelled ramp sides with a purple band (7); less mottled wall panels (18). `-SBNoKeelRoughFix` = old. Details: `docs/KEEL_VISUAL_TOUCHUPS.md`.
- **Plan (Muse, `18f3100a`):** what is left before Keel is done and Creekbed starts, in `docs/KEEL_FINISH_PLAN.md`.
- **Photo windows, game side (Claude, `5dec72e9`, `c16f28a7`):** the NASA photo view is opt-in with `-SBKeelPhotoSpace`; **the shipping windows stay painted**, even after the photos are imported. `-SBKeelPaintedSpace`, `-SBKeelSpaceOff` and `-SBKeelFlatSpace` pick the others. If the photos are missing or broken, the painted view shows and the log says `FALLBACK`. New Keel self-test check and `-SBSpaceShots` cameras. Details: `docs/KEEL_SPACE_WINDOWS.md`.
- **Photo windows, material and tools (Codex, `c3802b77`):** `create_keel_photo_space.py` now samples with mips, caps brightness and texture memory (80 MiB), and adds optional nebula and planet-size dials. The download script rejects bad files. New `Tools/MeasureKeelWindows.ps1` runs the FPS comparisons. NASA credits and an empty Creekbed baseline sheet are in.
- **Fixed while merging:** the Jupiter photo is 3601x1801, which can't be relied on to get mips or compression, so the import stretches it to a power of two; the measuring script passed an empty argument on default runs, and now also stops if a photo run fell back; the shot sheet moved to `docs/playtests/2026-12-28_keel_space_windows/` and now uses the new cameras and nebula flag.
- **Scope:** no layout, collision, gameplay, reload, rifle, Creekbed or binary asset changes. The FPS and look changes need no import; the photo view needs the desktop download and import.
- **Measure the two switches in all four combinations** (`MeasureKeelWindows.ps1 -Mode Bisect`): the new wall, canopy and ramp finishes are at roughness 0.41 or more, so they skip reflection rays even with the trim off.
- **Open, in order:** Vincent's approval; Visual Studio 2022 may still need its repair (2026-12-23 entry); then the run order in the shot sheet: download, import, build, self-test, FPS, stills. FPS target: 78.1 at 1920x1080 in the fixed view. Then Vincent's choices D1 to D3 (nebula, planet, planet size).

**Hands hold every gun properly, first and third person (Claude, DESKTOP-888HMR5, 2026-12-24, branch `claude/wizardly-ishizaka-2c0564`).** Vincent: "fix how the hands sit on the weapons. This has been an issue for months".
- **Causes:** the palm direction was read off the thumb and tilted about 40 degrees; the animations hold a gun a quarter turn off from how ours point; the per-frame finger solver only saw bone lines; the spliced wrists were torn open.
- **Change:** each gun has its own posed grip, solved offline on the real glove and gun (`Art/blender/pose_grips.py` -> `Visuals/ShieldbreakGripPoses.inl`) and applied exactly. Wrists rebuilt closed (`Tools/make_fp_arms.py`). `sb.GripPoses 0` = old solver.
- **New or changed gun:** run `Tools/DumpGripData.bat`, then `pose_grips.py`, then build. `Saved/GripData` holds Epic geometry: never commit it.
- **Build:** PASS. **Self-test:** 229/229, 4 bots 157.4 FPS (Crucible; 157.9 before). `Hands never pass through guns` passes with no crossings; it was a standing failure.
- **Test changed:** the pistol-grip check now measures whether the hand closes round the grip (2.5 cm); the old one probed along the tilted palm direction.
- **Shots:** `docs/playtests/2026-12-24_hands/`. **Open:** Vincent's look check; third person was only looked at up close with the Battle Rifle; Keel FPS not measured; not tested online.

**Aim assist turned down, any-angle sprint and slide (Claude, DESKTOP-888HMR5, 2026-12-24, branch `claude/wizardly-ishizaka-2c0564`).** Vincent, after playing the entry below: "a bit overtuned", and "sprint into a slide from any angle".
- **Change:** aim assist down about a third (values in `docs/GAME_FEEL.md`). Players sprint in every direction (bots unchanged) and a slide goes where the input points at full speed; bodies lean the right way.
- **Build:** PASS. **Self-test:** full run 226/229: known hands check, intermittent body pile-up check, and the new flick test, whose own input timing was wrong. After fixing that test only, the slide tests pass 11/11; the full run was not repeated. 4 bots 157.9 FPS (Crucible).
- **Open:** Vincent's feel check; not tested online (the slide direction uses the predicted move's input).

**Much stronger aim assist, tests done (Claude, DESKTOP-888HMR5, 2026-12-24, branch `claude/wizardly-ishizaka-2c0564`).** Vincent: "way more auto aim", plays on mouse.
- **Change:** mouse and controller both follow and pull now, wider cone, heavier slowdown, about double the bullet magnetism, no pull off the head. Values: `docs/GAME_FEEL.md`; live tuning `sb.AimAssistScale`.
- **Build:** PASS. **Self-test, final values:** 218/220 (known hands check; intermittent body pile-up check). All aim checks pass. 4 bots 156.7 FPS (Crucible). Lighter mouse values before that: 219/220, 165.4 FPS.
- **Open:** Vincent's feel check on mouse; no real-controller or online test.

**Keel beauty pass done, desktop released (Claude, DESKTOP-888HMR5, 2026-12-23, branch `claude/wizardly-ishizaka-2c0564`, worktree `.claude/worktrees/wizardly-ishizaka-2c0564`).** Includes PR #25's branch and `night/keel-visuals`.
- **Look:** pod, deck columns, plinths, bridge consoles and wall panels remodelled; graphite with purple accents; softer warm lamps; cleaner windows. Visual only. Before/after and details: `docs/playtests/2026-12-23_keel_beauty/`.
- **Self-test:** full 216/218, Keel 49/50 twice. Failures: the known hands check, and `A body killed over another dead body lands on it`, which is intermittent (1 of 2 reruns passed). Not rerun on main; cause open.
- **FPS:** Keel 4 bots 124.0 / 127.6 (after only). Keel fixed view at 1080p **dropped**: 78.1 before, 69.5-74.1 after.
- **Builds on this PC:** UBT reports "No valid Visual C++ toolchain" because Visual Studio's instance list (`C:\ProgramData\Microsoft\VisualStudio\Packages`) is empty. This pass built with a temporary `UE_SDKS_ROOT` folder; `Tools\BuildEditor.bat` and `SelfTest.bat` will fail until Visual Studio is repaired.

**Keel Breach rib bay modeled and lit in Blender, ready for Unreal QA (shieldbreak-visuals, 2026-12-11, branch `night/keel-visuals`, worktree `Shieldbreak-night-visuals`, task `t_72bd7511`).**
- **Blender assets & master `.blend`:** Rebuilt `SM_SB_Kit_KeelShell_TornRib.fbx` (29,988 tris, stepped octagonal anchor collar, chamfered swept spine, 5 stiffening yoke collars, recessed baffled `-Y` warm luminaire trough, sheared multi-tube amber core, dangling conduits; bottom `7.14 m`) and `SM_SB_Kit_KeelShell_CatwalkTruss.fbx` (10,672 tris, chamfered box girders, recessed Warren pockets, baffled south luminaire cove; headroom `5.23 m`) via `Art/blender/build_keel_depth.py`. Saved editable `Art/blender/keel_breach_rib_bay.blend` (4.5 MB, verified headless reopen in Blender 5.3) and 5 visually verified 1600x900 OptiX Cycles renders in `docs/playtests/2026-12-11_keel_breach_ribs/`.
- **Unreal parity & View 22 fix (not yet compiled/run in Unreal):** Root-caused legacy `22_hero_ribs` black mass (`(-2000, 2300, 250)` sat 25 cm inside `TallColumn_400x300x1500`); updated `22_hero_ribs` to `(-580, 2400, 180) -> (1250, 2920, 880)` and added `30_hero_breach_bridge` (`(-3350, 3200, 810) -> (600, 2720, 840)`) in `ShieldbreakSelfTest.cpp`. Added brushed-metal MIDs and 15 unshadowed fixture-aligned Breach practicals in `ShieldbreakArena.cpp` gated by `-SBNoKeelBreachRibDepth` (`-SBKeelBreachRibCd=`), preserving `c6e0009` (`CommandCanopy`) intact.
- **Clearances:** `door_clearance(keel()) == 0` issues; zero edits to `Design/` or `ShieldbreakMapsData.cpp`.
- **QA handoff (`t_023aee35`):** Run `Tools\ImportKeelShell.bat`, `Tools\BuildEditor.bat`, `Tools\KeelShellShots.bat`, and fixed-view FPS A/B with/without `-SBNoKeelBreachRibDepth` (full runbook & reference citations in `docs/playtests/2026-12-11_keel_breach_ribs/README.md`). No Unreal launched; desktop untouched.

**2026-12-09: Codex handoff overview written in `docs/HANDOFF.md` (start there). Desktop is free; no runs in progress.**

**Soldier shots and gun grips done, desktop released (Claude, DESKTOP-888HMR5, 2026-12-09 morning, branch `claude/project-thread-g0vit4`, worktree `.claude/worktrees/quirky-hypatia-cfaeeb`).** Third-person soldier now uses `SK_SB_Soldier2_Body` (the Tripo soldier with the mannequin's jointed hands spliced in, built by `Tools/MakeSoldier2Body.bat`; `sb.Soldier2Hands 0` restores the scanned gloves), so the grip solver curls real fingers round the gun instead of fused glove fingers sticking through it. `sb.GripFitWide` is now on by default: the sidearm's palm, ring and pinky no longer cross the gun. Full self-test 217/218 (main 216/218); the one failure is the hidden third-person rifle thumb base (`thumb_01_r`, far side of the grip; palm gap 2.4 cleared it but put the rifle 6 cm off the palm, a barrel-axis slide and fit weighting did not help), plus the known intermittent sniper `index_03_l`. Bot-match FPS on the same build: old gloves 154.7, new hands 153.5 / 156.4 (noise). Shots and results in `docs/playtests/2026-12-09_gun_grips/` and `docs/playtests/2026-12-09_soldier_now/`. Note: hands-only check runs with `-SBTestFilter=Hands`; pass console settings as `-ExecCmds="..."` with no doubled quotes or they silently don't apply.

**Physics pass 7 done, desktop released (Claude, DESKTOP-888HMR5, 2026-12-08 23:46 to 2026-12-09 about 00:40 UTC, branch `claude/project-thread-lhufb5-desktop`, which is PR #36's `claude/project-thread-lhufb5` at `3526488` plus desktop results; baseline in `.claude/worktrees/happy-sutherland-f37a0f` (main `a35d388` build), branch in `.claude/worktrees/happy-feistel-d8d4d0`).**
- **Build:** compiled as authored, no fixes. **Self-test:** run 1 (cold) 211/216, `t.MaxFPS 40` 216/218, run 2 (with the test fix) **216/218**. **"The eye trails the step" passes in all three** (trail 20.9 / 19.4 / 17.7 cm of a 30 cm curb; pass 6 failed at 8.4), "...and settles back" too. Other failures: the known hands check; run 1's three reload samples (cold worktree); run 2's `A hit jolts the first-person gun` (0.45 deg, needs 0.5; 0.81 and 0.69 in the other runs, looks frame-rate dependent, not this branch).
- **Ramps and steps:** a new desktop walk step (`-SBPhys7Watch -SBTestFilter="Phys7 walk"`) logs every frame. Keel's two ramp kinds, up and down: step offset **0.00 cm** on every slope frame, eye speed = capsule speed, at ~125 FPS and at 40 FPS. Stairs (4 x 15 cm, up and down) and a 30 cm curb: the eye eases every step-up at both rates (trail 14-20 cm, eye frame 2-2.5 cm at 150+ FPS, 8 cm at 40) and is back to 0.00 0.6 s later.
- **Pile-up works; the new check's drop didn't show it.** Bodies switch to `PA_Mannequin_Ragdoll_0` at runtime. The check (failed as authored at -1.3 / -4.0 cm) killed a standing soldier 2 m up; it knelt on the lower body, then toppled off beside it, with or without collision. Killed limp 3 m up: upper pelvis rests 25-31 cm above the lower one with `sb.RagdollPileUp 1`, sinks through and slides 47 cm with 0. **The check now drops it that way and passes (30.9 cm).** `sb.RagdollPileUp` stays 1.
- **No self-sliding:** "A dead body lies still" passes every run; 5 deaths in a 4-bot Keel match carried 3.2-4.1 m from a run and were all at rest by 1.3-2.5 s.
- **FPS:** Keel 4 bots main 108.9 / 113.6, branch 111.5 / 114.4; Keel FP fixed view main 110.3, branch 116.0. No cost.
- **Details, CSVs and pile shots:** `docs/playtests/2026-12-08_physics_pass7/`.

**Gun look pass done, desktop released (Claude, DESKTOP-888HMR5, 2026-12-08 13:06 to about 13:55 UTC, branch `claude/project-thread-t65yu2`, PR #35, worktree `.claude/worktrees/happy-sutherland-f37a0f`).**
- **Build:** compiled as authored, no fixes (`ShieldbreakHUDScopes.cpp` builds). **Material:** `ImportArt.ps1 -Folders Weapons` built `M_SB_WeaponPBR` (63 expressions) with no "could not connect" lines; it and the three `MI_SBW_*` are committed (LFS). The import's other re-saves, `DefaultEngine.ini` edit and 19 new untracked `MI_SBC_*` were not committed.
- **Self-test:** **216/217**, only the known hands check. Scope checks pass; its `scope_marksman` / `scope_sniper_1` / `scope_sniper_2` shots are kept.
- **FPS:** Keel 4 bots main 77.0 (cold) / 116.5, branch 112.7 / 114.4; Keel FP fixed view main 120.5, branch 117.5; self-test 4 bots 154.1. Scoped A/B at 1080p (`sb.ScopeClassic` 0 vs 1): the new optics cost nothing measurable (BR about 79 vs 76, Sniper zoom 2 about 83 vs 83-89; the difference is in-run drift).
- **Tuned:** `sb.FPSheen` default **1.5 -> 0.75**. At 1.5 the Sniper's and BR's top faces went flat paper white; 0.75 keeps the gradient. WhiteLift, RoughnessScale and PulseStrength unchanged: the white is brighter than main without clipping and the amber reads well.
- **Shots:** new desktop step `-SBGunLookShots` (Keel, enemy under the reticle: lock brackets show on both optics, boot-up scan line and sniper iris caught mid-move). Details, FPS tables and 1920x1080 shots: `docs/playtests/2026-12-08_gun_look/`.

**Gun look pass authored in the cloud, needs a desktop run (Claude, thread "Make the guns look better", 2026-12-08, branch `claude/project-thread-t65yu2`).** New scope optics (`UI/ShieldbreakHUDScopes.cpp`), lens grade on the camera, `sb.FPSheen` light, `M_SB_WeaponPBR` changes (WhiteLift, glossier, amber retint, energy pulse). See `docs/GUN_LOOK.md`. Not compiled yet. Desktop run wanted after the current holder releases: (1) FPS before on main: 4-bot Keel and the Keel first-person fixed view; (2) `Tools\BuildEditor.bat`; (3) `Tools\ImportArt.ps1 -Folders Weapons`, then check `Saved\Logs\ImportArt.txt` for "could not connect"; (4) self-test (its scope steps take `scope_marksman` / `scope_sniper_1` / `scope_sniper_2` shots); (5) FPS after, plus a scoped A/B with `sb.ScopeClassic 1` vs `0`; (6) first-person shots of the BR, sniper and sidearm in Keel with `sb.FPSheen 0` vs the default, plus scope shots with an enemy under the reticle.

**Feel pass 6 done, desktop released (Claude, DESKTOP-888HMR5, 2026-12-08 12:26 to about 13:05 UTC, branch `claude/project-thread-lhufb5-desktop`, which is PR #34's `claude/project-thread-lhufb5` at `784070b` plus desktop results; baseline in worktree `.claude/worktrees/hungry-ritchie-d938b5`, branch in `.claude/worktrees/elegant-bartik-dd18f8`).**
- **Sound bank:** `ImportSFX` imported 191/191, missing none; the 5 new `SFX_NearMiss` assets are committed (LFS). The import's re-saves of the other 186 sounds and its `DefaultEngine.ini` edit were reverted.
- **Build:** compiled as authored, no fixes. **Self-test:** baseline (main `3f7c94c`) 213/214; branch **215/217** (run 2). All three near-miss checks pass; failures are the known hands check and the known flaky `The eye trails the step`. Run 1 (cold worktree, 107 FPS) also missed three reload pose samples, which passed in run 2. **FPS (4 bots):** 154.4 baseline, 156.8 branch.
- **Near miss really plays:** a desktop step (`-SBFeel6Watch -SBTestFilter=Feel6`) has a soldier fire BR bursts past the player's head (2 near misses, 2 `SFX_NearMiss` waves playing, no damage) and into the chest (19.5 damage, 0 near misses, nothing playing). 2/2 pass. Only 2 of the 3 rounds cracked: the 55 ms burst spacing is close to the 50 ms limit.
- **Casings:** the Sidearm's case now flips low, just above the slide (at 0.2 s, ~200 px lower on screen than pass 5). The BR port moved 4.6 cm back, under the rear of the scope. See `docs/playtests/2026-12-08_feel_pass6/README.md`.

**Feel pass 5 done, desktop released (Claude, DESKTOP-888HMR5, 2026-12-08 07:46 to about 08:25 UTC, branch `claude/project-thread-lhufb5-desktop`, which is PR #33's `claude/project-thread-lhufb5` at `6449346` plus desktop results; worktree `.claude/worktrees/hungry-ritchie-d938b5`).**
- **Sound banks:** `ImportSFX` imported 186/186, missing none; the 13 new Slide/Jump/Casing assets are committed (LFS). The import's re-saves of the other 173 sounds and its `DefaultEngine.ini` edit were reverted.
- **Build:** compiled as authored, no fixes. **Self-test:** baseline (main `f232bd8`) 211/212; branch **213/214**. Both new sound checks pass; only the known hands check fails. **FPS (4 bots):** 157.4 baseline, 153.3 branch (noise).
- **Sounds really play:** a desktop step (`-SBFeel5Watch -SBTestFilter=Feel5`) counts the playing `SFX_Slide/Jump/Casing` waves. The slide scrape plays, and it stops within 0.35 s when a slide is cut short (local) or runs out (other soldier). Jumps play the push-off, and a BR burst rings 3 casings. 6/6 pass.
- **Casings:** the Sniper, Sidearm and third-person BR shots show cases leaving the right face at bore height and rising past the scope/slide. The port estimate isn't clearly wrong, so `PlayShotEffects` is unchanged. Possible later tweaks by eye: the BR port is a bit far forward, and the Sidearm's toss is high for a pistol.
- **Details and shots:** `docs/playtests/2026-12-08_feel_pass5/`.

**Feel pass 4 done, desktop released (Claude, DESKTOP-888HMR5, 2026-12-08 05:40 to 07:40 UTC, branch `claude/project-thread-lhufb5-desktop`, which is PR #32's `claude/project-thread-lhufb5` at `8fc59df` plus desktop fixes; worktree `.claude/worktrees/hungry-ritchie-d938b5`).**
- **Build:** the branch compiled as authored. **Self-test:** baseline (main `a82b871`) 208/209; branch as authored 210/211 (both casing checks pass); with the desktop fixes **211/212**, only the known hands check fails.
- **Casings:** none were ever visible in first person: the port was inside the stock (trigger height + 4 cm) and the sideways throw stayed behind the gun. The port is now on the bore line on the receiver's right face and the toss is mostly up (200-260 up, 100-160 right); the shots show brass cases rising past the scope. Cost: on 163.2 vs off 164.7 FPS firing nonstop (noise).
- **Ragdoll bug fixed:** dead bodies slid across the floor by themselves and sped up (1.6-20 m in 3 s in bot matches; 1.8-22 m for a soldier killed standing, also with `sb.DeathPush 0`). Cause: PA_Mannequin's bodies colliding with each other. `StartRagdoll` now ignores `ECC_PhysicsBody`; bodies stop within ~1.75 s (runners skid 2.3-4.2 m). New check "A dead body comes to rest" (fails at 248/748 cm without the fix). `sb.DeathPush` left at 1.
- **FPS:** 4 bots 159.5 baseline, 152.6 as authored, 155.6 final; Keel FP fixed view 115.1 / 120.9 / 122.8. No measurable cost.
- **Details and shots:** `docs/playtests/2026-12-08_feel_pass4/`.

**Keel canopy/ribs/parallax run done, desktop released (Claude, DESKTOP-888HMR5, 2026-12-08 ~05:20-06:10 UTC, branch `claude/project-thread-p53z0r` at `f1f7da8`: main `a82b871` and 8ayry5 `f2d057c` merged).**
- **Build and import:** shell kit 0 errors, build passed with no fixes. **Self-test:** 208/209 (known hands check). **FPS:** default 88.2, `-SBNoKeelDepth` 83.1.
- **Look:** the canopy is fixed (dark recess, blue edge, small downlights; no blow-out). The console screens are dimmer but still the brightest thing at eye level. View 22 (ribs) is still a black mass, probably aimed into the catwalk underside; it needs re-aiming.
- **Windows:** the NASA photos are not downloaded yet (waiting on Vincent's own OK), so they're still painted. There's no parallax, and the default look now shows placeholder shapes (a grey disc and cream crescents) that move with the camera, probably the untextured photo-space bodies. They should be skipped when the textures are missing.
- Report: `docs/playtests/2026-12-08_keel_canopy_ribs/`. No jobs running, no files reserved: **done**.

**Feel pass 3 done, desktop released (Claude, DESKTOP-888HMR5, 2026-12-07 23:10 to 2026-12-08 00:20 local, branch `claude/project-thread-lhufb5-desktop`, which is PR #29's `claude/project-thread-lhufb5` at `940473e` plus desktop fixes).**
- **Build:** one compile fix (a local `bWasFalling` hid the class member, C4458).
- **Self-test:** baseline (main `bd91013`) 204/205. Branch as authored 205/208: `A killing shot throws the body along it` (pelvis 21 cm, needs 25) and the intermittent bot-match camera-inside check. With the desktop fixes **208/209**; only the known hands check fails. New checks pass: feet plant 7 times in 1.5 s at a run, a sprint death carries 2.8-3.4 m, and a new check that an off-screen runner's footsteps still play (7 steps, all on plants).
- **Fixes:** whole-body death push 0.45 -> 0.8 of the hit speed (the body crumpled in place before); side-on death shots; footstep counters for the off-screen check.
- **Watch:** the same kill gave 62 cm and 120 cm of pelvis travel in two runs (face-down once, slid onto its back once). No launching or stretching, but tune down if it looks floaty.
- **FPS:** 4 bots 119.8 baseline, 120.5-123.4 branch; Keel FP fixed view 96.7 baseline, 95.7 branch. No measurable cost.
- **Note:** another session claimed the desktop at 23:15 while this run held it (its claim was local only). Push desktop claims before starting Unreal.
- **Details and shots:** `docs/playtests/2026-12-08_feel_pass3/`.

**First-person soldier arms done, desktop released (Claude, DESKTOP-888HMR5, 2026-12-07 23:15 to 2026-12-08 00:45 local, branch `claude/project-thread-g0vit4`, worktree `.claude/worktrees/quirky-hypatia-cfaeeb`).**
- **Mesh:** `Tools/MakeFPArms.bat` (`Tools/make_fp_arms.py`, Geometry Script, after MakeSoldier2) builds `SK_SB_Soldier2_FPArms`: SK_SB_Soldier2's triangles whose vertices all follow upperarm/lowerarm bones (16,614) plus SKM_Manny's hand and finger triangles (21,138), 37,752 in all, weighted from Manny by closest point. Slot 0 `M_Team_Soldier2` (MI_SB_Soldier2), slot 1 `M_Hands`, which the game gives the body's slot-0 material, like the old first-person arms.
- **Game:** `sb.Soldier2FirstPerson` now defaults to 1 and loads this mesh instead of the full body. The rifle's fore-grip hand is the clean mannequin glove again; the sidearm shows the soldier's forearm and cuff.
- **Tests:** self-test 204/205 (only the known hands check). A/B fixed view, alternating: arms on 111.4 / 117.4, off 119.7 / 114.2, which is noise. Final run: 4 bots 124.4, fixed view 111.3.
- **Details:** `docs/playtests/2026-12-08_fp_arms/`.

**Soldier pass 2 done, desktop released (Claude, DESKTOP-888HMR5, 2026-12-07 22:45 to 23:25 local, branch `claude/project-thread-g0vit4`, worktree `.claude/worktrees/quirky-hypatia-cfaeeb`).**
- **White from the side:** M_SB_ArmorPBR has a new `SuitTint` vector that scales what is neither plate (M.r) nor light (M.g); white by default, so the old suit is unchanged. The white team sets it to `sb.Soldier2WhiteSuit` (default 7) and its plates to `sb.Soldier2White` (0.62 to 0.75). Shots: the white soldier now reads white side-on and keeps the dark detail; the black team is unchanged. Rebuilt with ImportCharacterArt (41 expressions, no connect errors).
- **First-person arms on the new soldier:** built (`sb.Soldier2FirstPerson`: a follower of FirstPersonArms by leader pose, which takes the hidden bones; the mannequin arms stop drawing but still pose). It works, but the scanned glove closes into a blob on the rifle's fore-grip (`fp_suit_rifle_hand_crop.png`) and fixed-view FPS was 93-98 with it versus 99 without in the same session. **Off by default**; a clean first-person glove/arm mesh is needed before turning it on.
- **Tests (final defaults):** self-test 203/205: the known hands check, plus the intermittent "camera inside a character" in the bot match (seen before). FPS 4 bots 100.7, Keel fixed view 112.3.
- **Details:** `docs/playtests/2026-12-08_soldier2_pass2/`.

**New soldier run done, desktop released (Claude, DESKTOP-888HMR5, 2026-12-07 20:55 to 2026-12-08 02:20 local, branch `claude/project-thread-g0vit4`, worktree `.claude/worktrees/quirky-hypatia-cfaeeb`).** SK_SB_Soldier2 (Vincent's Tripo model) is now the third-person body for both teams.
- **Build:** Succeeded (126 s). ImportCharacterArt then MakeSoldier2: SM_SB_Soldier2 120,000 tris with LODs 120k/60k/30k, MI_SB_Soldier2 on M_SB_ArmorPBR, weights transferred from SKM_Manny, "RESULT OK".
- **Self-test:** old suit 199/203 (3 reload-sampling checks, a known fresh-worktree flake, plus the known hands check). New soldier 204/205; only the known "Hands never pass through guns" fails (sidearm and third-person BR thumb, same as before). "Soldiers wear the armor set -- full-body soldier SK_SB_Soldier2".
- **FPS:** 4 bots 100.1 before, 109.6 after (noise, not a gain). Keel first-person fixed view 108.4 before, 108.3 after. The new body costs nothing measurable at this tri count.
- **Look:** red team reads as white plates, blue team as black plates; amber visor glow; no red, blue or emblem. From the front the teams read clearly; from the side the white soldier shows more dark under-suit, so side-on readability could use brighter plates or more plate coverage later.
- **Not done:** first person still uses the Manny arms with the old plates. Animations are the existing Manny set; Tripo animations were not needed or used.
- **Details and shots:** `docs/playtests/2026-12-07_soldier2/` (ingame_*.png, SelfTest before/after).

**Feel pass 2 done, desktop released (Claude, DESKTOP-888HMR5, 2026-12-07 local, branch `claude/project-thread-lhufb5-desktop`, which is PR #26's `claude/project-thread-lhufb5` at `c549878` plus desktop fixes).**
- **Build:** the branch compiled as authored (one existing C4996 deprecation warning in the self-test).
- **Self-test:** baseline (main `b9312bd`) 194/198. The 3 reload-sampling checks failed on this first run in a fresh worktree, plus the known hands check. The branch as authored scored 202/205: `A shield hit while zoomed descopes` and `A shield break staggers the body and dips the knees` failed. With the desktop fixes it scores **204/205**; the only failure is the known `Hands never pass through guns`.
- **Fixes:** (1) The first hit after every spawn never descoped. The shield component broadcasts its starting values in its own BeginPlay, before the character binds, so `LastShieldValue`/`LastHealthValue` stayed at -1. They are now seeded at bind time. This was already the case on main for shield hits. (2) The blast/stagger test's calm reference soldier stood 14 m off RangeB, off the floor: a 32 degree idle difference that swamped the reel. It now stands on the runway (idle difference 0.00). (3) Added the `tp_blast_reel`, `tp_shield_break_stagger` and `tp_sprint_carry` shots.
- **FPS:** 4 bots: baseline 97.2, branch 124.1 / 122.2 / 117.7. Keel first-person fixed view: baseline 91.3, branch 99.7. That is noise, not a speed-up; nothing in the branch costs anything measurable.
- **Details and shots:** `docs/playtests/2026-12-07_feel_pass2/`.

**HUD crown run done, desktop released (Claude, DESKTOP-888HMR5, 2026-12-07 08:25-09:55 local, branch `claude/project-thread-qit2hp-desktop`, which is PR #27's `claude/project-thread-qit2hp` plus one link fix).**
- **Build:** it linked only after one fix. `GWhiteTexture` needs RenderCore, which the module doesn't link, so the crown's solid triangles now use `Canvas->DefaultTexture` (the same white square). The canvas-triangle code compiled as written.
- **Self-test:** 198/200 (known hands check and the flaky eye-step check). A slow first run was 194/198, with three reload checks reporting "not sampled"; they passed on the rerun.
- **FPS:** on Keel's first-person fixed view, back-to-back pairs gave the crown 113.4 / 108.5 and classic (`sb.HUDClassic 1`) 111.2 / 115.1. That is noise: the crown costs nothing measurable. The 4-bot Keel Slayer with the crown ran at 111.5 FPS (CSV, p99 11.7 ms).
- **Look:** the crown renders fully, and the states at 1 / 0.6 / 0.15 / 0 drain tip-first, go amber when low, and show the health V when empty. The glow isn't blown out. The ammo number never overlaps the round ticks. The tracker disc, score plates and kill-feed plates render. Nits: the "[Q] BATTLE RIFLE" label touches the slash, the translucent plates lose contrast over bright scenery and the light gun, and Keel's lamp shows through the plate behind the core.
- **Desktop:** 3 of 19 launches stalled at engine start (waiting for ZenServer) and were killed at the 12-minute cap. Not HUD related.
- **Shots and README:** `docs/playtests/2026-12-07_hud_crown/desktop/`.

**HUD Shield Crown authored in the cloud, needs a desktop run (Claude, 2026-12-07, branch `claude/project-thread-qit2hp`).** New HUD style in `UI/ShieldbreakHUDCrown.cpp` (docs/HUD_CROWN.md). Code only, no assets. Not compiled yet. Desktop run wanted: build, self-test, Keel fixed-view FPS with `sb.HUDClassic 0` vs `1`, FP shots with the HUD on, plus crown shots at `sb.HUDCrownPreview 1 / 0.6 / 0.15 / 0`.

**New soldier model authored, waiting for the desktop (Claude, DESKTOP-888HMR5, 2026-12-07 09:00-09:35 local, branch `claude/project-thread-g0vit4`, worktree `.claude/worktrees/quirky-hypatia-cfaeeb`).** Vincent's Tripo3D soldier (`Documents\armored_soldier_H3.5_2.glb`) becomes the third-person soldier for both teams. Blender only so far; Unreal not started (the HUD run holds the desktop).
- **Conversion:** `Art/blender/import_tripo_soldier.py` reposes the 4.9M-triangle model into the mannequin's reference pose (arms fitted 8-24 degrees, weights diffused over the surface), reduces it to 120k triangles keeping Tripo's UV atlas, re-bakes the normal map from a 2M-triangle copy, and writes 4K `T_SB_Soldier2_{BC,ORM,N,M}`. Red eye lenses become the amber visor, the blue chest badge loses its hue, and the bare-metal plates (16% of the atlas) become a team-paint mask. Previews: `docs/playtests/2026-12-07_soldier2/`.
- **Art committed:** Vincent confirmed a paid Tripo plan (commercial use), so `Art/Export/Armor/SM_SB_Soldier2.fbx` and the four `T_SB_Soldier2_*` PNGs are in Git (plain git, like the other Art/Export files). The raw GLB stays on the desktop; rerun the script to rebuild them.
- **Game code:** `UShieldbreakBodyAnimator` wears `SK_SB_Soldier2` when it exists (`sb.Soldier2 1`, else the old suit). The mannequin is hidden but keeps posing, ragdolling and holding the gun. Plates are white for the red team and black for the blue team (`sb.Soldier2White 0.62`, `sb.Soldier2Black 0.035`, `sb.Soldier2Look` -1/0/1); the HUD keeps its colours. Grip, trigger-hand and foot-IK checks now test the shown mesh. First person is unchanged (mannequin arms with the old plates).
- **Desktop run, when released:** (1) FPS before: four-bot Crucible and Keel fixed view; (2) `Tools\BuildEditor.bat`; (3) `Tools\ImportCharacterArt.bat` (expect `SM_SB_Soldier2` on `MI_SB_Soldier2`); (4) `Tools\MakeSoldier2.bat`, read `Saved\Logs\MakeSoldier2.txt` (weights + 3 LODs); (5) self-test; (6) FPS after; (7) `-SBSoldierShots`, with `sb.Soldier2Look 0` and `1` for both teams. Check gloves on the gun, shoulders while aiming, ragdoll.

**Feel pass 1 done, desktop released (Claude, DESKTOP-888HMR5, 2026-12-07 03:38-04:55 local, branch `claude/project-thread-lhufb5-desktop`, which is PR #24's `claude/project-thread-lhufb5` plus desktop fixes).**
- **Build:** the branch compiled as authored, with no errors.
- **Self-test:** baseline (main `43c00bf`) 180/181. The branch as authored scored 196/200, with three new checks failing: the slide curb checks (2) and the first-person hit jolt (0.41 degrees). With the desktop fixes it scores **199/200**; the only failure is the known `Hands never pass through guns`, and the final run also listed one sniper finger (likely run-to-run variation).
- **Fixes:** `PhysSlide` follows the floor and sweeps again, so a slide reaches the curb face and steps up at full speed. Before, the glue bias's floor hit hid the curb and the slide died at it. The curb test now takes its height after the slide's crouch. The hit jolt is 1.8x (0.75 degrees for a Battle Rifle round). The death-camera C4701 fallback is fixed.
- **FPS:** 4 bots: baseline 88.6, branch 122.8 / 113.9. Keel first-person fixed view: baseline 94.9 (22.5 and 28.1 under load), branch 107.1. The desktop load swung a lot; the feel pass has no measurable cost.
- **Shots and full notes:** `docs/playtests/2026-12-07_feel_pass1/`. Feet sit on their floors at a step, knees bend forward on landing, and the turn in place plants then steps. No clipping and no sunk feet. The flinch is hard to judge from stills.

**Keel lights/doors run done, desktop released (Claude, DESKTOP-888HMR5, 2026-12-07 ~18:05 UTC, branch `claude/project-thread-p53z0r` with 8ayry5 `2ed0614` merged).**
- **Self-test:** 180/181 (known hands check). **Keel CTF, 4 bots:** 59/60, 0 stuck, 96.1 FPS.
- **Keel fixed-view FPS:** default 88.3, before flags 88.8. No cost; both still ~25 below batch 4 because of background load.
- **Look:** the reactor cells now read as open cages, edge lines are one blue, and the truss lamp strips follow the girders. The bridge side doors are clear in views 26/27, with the stairs alongside, not in the way. **Still wrong:** the canopy lens is still blown out, with white disc hot spots (13/18/21); the ribs are still unreadable from the floor (22); the console screens are pure white.
- Report: `docs/playtests/2026-12-07_keel_lights/`. No jobs running, no files reserved: **done**.
**Keel lights/doors run stopped part-way, desktop released (Claude, DESKTOP-888HMR5, 2026-12-07 ~14:50 UTC, branch `claude/project-thread-p53z0r` with 8ayry5 `2ed0614` merged; my usage limit was reached).** Done: kit re-authored and imported (0 errors, new `MI_SB_ShellLamp`), build passed with no fixes, hero views 26/27 (bridge side door in/out) added. Not done: self-test, FPS, shots to `docs/playtests/2026-12-07_keel_lights/`, 4-bot CTF. No jobs running.

**Keel depth batch 5 done, desktop released (Claude, DESKTOP-888HMR5, 2026-12-07, branch `claude/project-thread-p53z0r` with 8ayry5 `de1e44c` merged).**
- **Build and import:** ReactorCell and ReactorCrown imported with Nanite (0 errors). The build passed with no fixes. New hero view `25_hero_reactor`.
- **Self-test:** 179/181, then 180/181 (known hands check; run 1 also had the BR grip flake).
- **Keel fixed-view FPS:** default 82.1, `-SBNoKeelDepth` 85.8. Within noise of each other, but about 30 below batch 4 for both, which points to background load. CTF skipped.
- **Look:** the amber circuit panels and wall glyphs are gone. The canopy centre still blows out from the overwatch. The ribs are still unreadable in view 22. The reactor crown reads well and its conduits land on the cells, but the cells look like plain dark monoliths, likely because the solid pylon blocks still render over the cage mesh.
- Report: `docs/playtests/2026-12-07_keel_depth5/`. No jobs running, no files reserved: **done**, the HUD thread may take the PC.

**Keel depth batch 4 done, desktop released (Claude, DESKTOP-888HMR5, 2026-12-07 03:00-03:45 local, branch `claude/project-thread-p53z0r` at 8ayry5 `2a90767`).**
- **Build and import:** the three TallColumn meshes and the hull-lens canopy imported with Nanite (0 errors). The build passed with no fixes. All six columns are placed (log).
- **Self-test:** 180/181 (known hands check).
- **Keel fixed-view FPS (repeat run):** default 114.0, `-SBNoKeelDepth` 115.9, `-SBNoKeelShell` 151.2. The first pass was noisy (110.9 / 94.6 / 114.8).
- **Keel CTF, 4 bots:** 59/60, 0 stuck, 126.8 FPS.
- **Look:** the columns now read as layered machinery, not boxes. The canopy reads as a lit panel, but its centre is still a bright spot from the overwatch. The Breach column capitals run up into the dark overhead structure; check that they don't cut the catwalk.
- **Details and shots:** `docs/playtests/2026-12-07_keel_depth4/`.

**Keel depth batch 3 fixes done, desktop released (Claude, DESKTOP-888HMR5, 2026-12-07 00:30-00:50 local, branch `claude/project-thread-p53z0r` at 8ayry5 `78cc17f`).**
- **Build and import:** MI_SB_ShellScreen was created and bound (its palette.json entry is committed). 0 import errors, build passed, no fixes needed.
- **Self-test:** 179/181. The known hands check plus a gun-tip flake.
- **Keel fixed-view FPS:** default 119.6, `-SBNoKeelDepth` 115.0.
- **Look:** screens are dimmer but still the brightest thing on each console. The canopy lens is still blown out at its centre. The ribs have amber glows but still read weakly. The corbel spot is now mild.
- **Breach blocks:** the "plain boxes" are already the AlienColumn shrouds (all six full-height blocks are placed, per the log). The shroud mesh and material are too plain for that size.
- **View 21:** re-aimed inside the bridge. These runs are Slayer, so no flag was spawned to check against.
- **Details:** `docs/playtests/2026-12-07_keel_depth3b/`.

**Keel depth batch 3 done, desktop released (Claude, DESKTOP-888HMR5, 2026-12-06 23:45 to 2026-12-07 00:25 local, branch `claude/project-thread-p53z0r` at 8ayry5 `a65a64a`).**
- **Build and import:** BridgeConsole, CommandCanopy and TornRib imported with Nanite (0 errors). The build passed and the batch 3 code needed no fixes.
- **Self-test:** 180/181 on run 3 (known hands check). Run 1 was 179/181 (the flaky eye-step check). Run 2 was 177/181 (grip and recoil flakes while other apps were in use).
- **Keel fixed-view FPS:** default 116.3, `-SBNoKeelDepthLights` 119.1, `-SBNoKeelDepth` 117.1, `-SBNoKeelShell` 147.7. The depth passes cost nothing measurable.
- **Keel CTF, 4 bots:** 59/60, 0 stuck, 122.3 FPS.
- **Look:** consoles and canopies sit cleanly, but the canopy lens and console screens are near blown out. The torn ribs are small and dark and don't touch the catwalk. **The Breach floor-to-ceiling blocks still read as plain boxes.** The corbel hot spot is softer but not gone.
- **Details and shots:** `docs/playtests/2026-12-07_keel_depth3/`.

**Keel depth batch 2 done, desktop released (Claude, DESKTOP-888HMR5, 2026-12-06 22:35-23:05 local, branch `claude/project-thread-p53z0r`, which merges `claude/project-thread-8ayry5` at `2c4ad82`).**
- **Build and import:** LouvrePanel and WallBayMachine imported with Nanite (0 errors). The build passed and the batch 2 code needed no fixes. The game places 10 machine bays, 118 overhead pieces and 30 lamps.
- **Self-test:** 180/181 (known hands check).
- **Keel fixed-view FPS:** default 110.6, `-SBNoKeelDepthLights` 108.3, `-SBNoKeelDepth` 109.4, `-SBNoKeelShell` 126.8. Batch 2 costs nothing measurable. The desktop ran slower overall today, so don't compare these with 12-05.
- **Keel CTF, 4 bots:** 59/60, 0 stuck, 107.4 FPS.
- **New shot views:** `19_hero_louvres` and `20_hero_alcove`, under `-SBHeroShots`.
- **Look:** the alcove bays read well and sit clean. The lamps now light the structure, but each corbel lamp leaves a bright spot on the band wall. On the left of view 19, the old ceiling braces may run through the louvre slats; check in free roam.
- **Details and shots:** `docs/playtests/2026-12-07_keel_depth2/`.

**Keel depth batch 2 authored in the cloud, needs a desktop run (Claude, 2026-12-07, branch `claude/project-thread-8ayry5`, PR #21).** Machine-alcove wall bays, suspended louvre panels, 30 structure lamps (docs/KEEL_SHELL_KIT.md). Not compiled yet.

**Keel depth + Creekbed step 1 done, desktop released (Claude, DESKTOP-888HMR5, 2026-12-05 13:35-14:25 local, branch `claude/project-thread-p53z0r`, which merges `claude/project-thread-8ayry5`).**
- **Build:** clean build (the main checkout had no Binaries). One compile fix: a local `Ceiling` in `BuildKeelDepth` hid the member (C4458), now `CeilingZ`.
- **Imports:** Creekbed outposts (5 meshes) and the Keel shell + depth kit (15 meshes, Nanite on) imported with 0 errors. The meshes are committed through LFS.
- **Self-test:** 177/178 on both builds (known hands check).
- **Keel fixed-view FPS:** default 118.6, `-SBNoKeelDepth` 116.2, `-SBNoKeelShell` 145.1. The depth pieces cost nothing measurable; the shell kit costs about 26 FPS.
- **Keel CTF, 4 bots:** 59/60, 0 stuck, 125.8 FPS.
- **Creekbed CTF, 4 bots:** 57/58, 0 stuck, 99.3 FPS. Slayer run 1: 47/48, 0 stuck. Slayer run 2: 46/48 (new: 14 frames with the camera inside a bot), 97.2 FPS. The game places 28 outpost shells.
- **Not done:** Creekbed outpost FPS before/after and its shots (the run switched to Keel first).
- **Clipping:** none seen in the fixed views. The truss ends at the band-wall haunch need a free-roam look.
- **Details and shots:** `docs/playtests/2026-12-05_keel_depth/`.

**Keel visual depth authored in the cloud, needs a desktop run (Claude, 2026-12-05, branch `claude/project-thread-8ayry5`, PR #21).** Priority over Creekbed (Vincent). The branch now also merges the tested Keel shell kit (PR #20). New: `Art/blender/build_keel_depth.py` (vault trusses, cable drapes, catwalk trusses; run by `Tools/BuildKeelShell.ps1`, imported by `Tools/ImportKeelShell.bat`), placed by `AShieldbreakArena::BuildKeelDepth` (`-SBNoKeelDepth`). Not compiled yet.

**Creekbed slice step 1 authored in the cloud, needs a desktop run (Claude, 2026-12-05, branch `claude/project-thread-8ayry5`, PR #21).** Forerunner outpost shells (`Art/blender/build_creekbed_outpost.py`, `Tools/BuildCreekbedOutpost.ps1`, `Tools/ImportCreekbedOutpost.bat`) placed by `AShieldbreakArena::BuildCreekbedOutposts` (`-SBNoCreekbedOutpost` for the boxes). Not compiled or run yet. Desktop is not reserved; plan in docs/CREEKBED_SLICE_PLAN.md.
**Keel shell desktop test done, desktop released (Claude, DESKTOP-888HMR5, 2026-11-25 23:05 to 2026-11-26 local, worktree on branch `claude/keel-shell-kit`, draft PR #20).**
- **Build and import:** the shell code compiled first time. All 12 shell meshes imported with Nanite (0 errors).
- **Self-test:** 177/178 (known hands check). An earlier first run in the fresh worktree was 172/176, with reload "not sampled" misses during shader compiles.
- **Exposure:** EV 1.5 was near black, so the default lock is now EV -3.
- **Distance fields:** the shell's Lumen distance fields are now opt-in (`-SBKeelShellDF`); they cost about 30 FPS for no visible change.
- **Brain tanks (new):** the 22 teal circuit panels became alien-brain specimen tanks, mid-surgery (Nanite tank, glass + haze mesh, wet brain material; `-SBNoKeelBrainTank`).
- **Deep-space windows (new):** the windows ray-cast a 3D scene with parallax (lit gas giant with atmosphere, moon, layered nebula and stars, debris and ships) behind a reflective glass pane (`-SBKeelFlatSpace`).
- **FPS, fixed view:** new 113.0, old look 129.1, without tanks/deep space 113.1 (±10% run-to-run noise today).
- **Not checked:** bay corners and feet against the skirt need a free-roam look.
- **Where:** details in `docs/KEEL_SHELL_KIT.md`, shots in `docs/playtests/2026-11-25_keel_shell/ingame/`.
- **Local only:** the Fab packs (Mechanic Base, StarterBundle) were copied into this worktree's git-ignored Content; the main checkout and its uncommitted changes were not touched.

**Keel shell kit fitted in code, cloud only, not built (Claude, 2026-11-25, branch `claude/keel-shell-kit`, draft PR #20).** `AShieldbreakArena` places the shell kit on Keel once `Tools\ImportKeelShell.bat` has imported it (nothing changes before that): curved wall bays and ribs on solid full-height walls, deck plates, edge strips, arched door cowls, and darker lighting (sky light 0.5, exposure locked at EV100 1.5 as a first guess, `-SBKeelShellEV=` to tune). `-SBNoKeelShell` gives the previous look; `Tools\KeelShellShots.bat` takes matched shots of both. Details and what to check first in docs/KEEL_SHELL_KIT.md. **Not compiled or run** (no desktop from the cloud): next desktop session runs `Tools\BuildEditor.bat`, `Tools\ImportKeelShell.bat`, the self-test and `Tools\KeelShellShots.bat`. Desktop not used; no jobs reserved; main untouched.

**Keel shell kit, cloud only, desktop not used (Claude, 2026-11-25, branch `claude/keel-shell-kit`).** Vincent's quality target is a glossy, curved Covenant-style interior. New Blender kit `Art/blender/build_keel_shell_kit.py` (`SM_SB_Kit_KeelShell_*`: leaning wall bays with a ribbed haunch, ribs, ceiling spine, floors, pillar, crystal pylon, arched portal), exported to `Art/Export/MapKit`, previews rendered with Cycles in the cloud (`docs/playtests/2026-11-25_keel_shell/`). `Tools/BuildKeelShell.ps1`, `Tools/ImportKeelShell.bat` (import + Nanite on). Not imported or tested in Unreal; nothing in the game uses it yet. Why Keel looks flat, the placement plan and the lighting changes: `docs/KEEL_SHELL_KIT.md`.
**Sprint-slide v3 test done, desktop released (Claude, DESKTOP-888HMR5, 2026-12-05 14:47-14:55 local, branch `claude/project-thread-14185k` at `5d68220`, PR #22).**
- **Build:** succeeded, no fixes.
- **Self-test:** 180/181. Only the known `Hands never pass through guns` failed (sidearm 3, third-person BR 1), with no new failures. Crucible with 4 bots: 119.1 FPS.
- **Shots** (`docs/playtests/2026-12-05_sprint_slide/*_v3.jpg`, `contact_sheet_v3.jpg`, `tp_slide_v3_closeup.jpg`):
  - **First person:** sprint, slide entry and slide mid show no clipping. Slide mid shows the rifle in the slide hold.
  - **Third-person legs:** both soldiers read as a slide. The left leg is out ahead, nearly straight along the floor, and the right leg is folded under the hips. Both feet are on the floor: the lead boots rest on the floor with shadows under them, and nothing is sunk in. No knee bends the wrong way.
  - **Third-person torso:** it stays fairly upright rather than leaning back, so it reads as a low lunging slide more than a laid-back one.
  - **Rifle:** the armed second runner (white) holds the rifle shouldered in both hands. The local runner (red) is still in frame, with its first-person rifle floating above the helmet and empty hands. That's expected after the v3 note, but the shot would be cleaner framed on the second runner alone or with the local runner hidden.

**Sprint-slide v2 test done, desktop released (Claude, DESKTOP-888HMR5, 2026-12-05 14:40-14:55 local, branch `claude/project-thread-14185k` at `189fc4a`, PR #22).**
- **Build:** succeeded, no fixes.
- **Self-test:** 180/181. Only the known `Hands never pass through guns` failed (sidearm 3, third-person BR 1). Slide checks pass (pose 18, first-person slide blend 0.92). Crucible with 4 bots: 120.9 FPS (146.2 in v1; same code path, so desktop load).
- **Shots** (`docs/playtests/2026-12-05_sprint_slide/*_v2.jpg`, `contact_sheet_v2.jpg`): `fp_slide_mid` is fixed. It now shows the first-person rifle in the slide hold, matching slide entry, with no clipping. `fp_sprint` and `fp_slide_entry` are unchanged from v1.
- **Third person still wrong:** in `tp_slide` the runner's lead leg is lifted to about chest height, with the boot in the air beside the rifle. It reads as a high kick, not a feet-first slide along the floor. The foot is not sunk and the knee doesn't look bent backwards. New in v2: the rifle floats above the helmet, clear of both hands, and the hands are empty in front of the chest. In v1 it was shouldered.

**Sprint-slide test done, desktop released (Claude, DESKTOP-888HMR5, 2026-12-05 14:22-14:45 local, branch `claude/project-thread-14185k`, PR #22).**
- **Build:** succeeded first time, no fixes (6 actions).
- **Self-test:** 180/181. Only the known `Hands never pass through guns` failed (sidearm 3, third-person BR 1). All the new checks pass: the body holds the slide pose (pose 18), the first-person gun settles into the slide hold (slide blend 0.93), and a sliding third-person soldier holds the slide pose. Slide entry 1293 uu/s vs sprint 1020. Crucible with 4 bots: 146.2 FPS.
- **Keel fixed-view FPS:** 121.0. Not comparable with the Keel depth run's 118.6: this branch is based on main and has no Keel shell or depth kit (`-SBNoKeelShell` there gave 145.1), so desktop load is the likely difference.
- **Shots** (`docs/playtests/2026-12-05_sprint_slide/`, contact sheet included): sprint holds the rifle low and canted right, no clipping, no hands visible. Slide entry rolls the rifle up and further canted, no clipping. `fp_slide_mid` shows no first-person gun: the frame looks at the runner (red, in the slide pose) and a second soldier standing in a relaxed idle with no gun in hand. In `tp_slide` both soldiers hold a low crouch with the rifle shouldered and one leg out forward. Feet are on the floor (shadows touch, nothing sunk). It reads as a crouch with a lead leg rather than a feet-first slide.
- **Shared checkout:** left on this branch with the existing local `Config/DefaultEngine.ini` edit, untracked `fx1run/` and six unstaged deletions of 2026-11-11 reload `.mp4` playtest files (not mine, not committed).

**Hands prototype done, desktop released (Claude, DESKTOP-888HMR5, 2026-11-21 21:30-22:00 local, branch `claude/project-thread-kwjmqj`).** `sb.GripFitWide 1` (off by default): sidearm no longer clips; third-person rifle thumb and the intermittent sniper left index remain. Default framing unchanged; self-test 177/178 either way.

**Keel sculpt pass done, desktop released (Claude, DESKTOP-888HMR5, 2026-11-21 21:15-22:10 local, branch `claude/project-thread-kwjmqj`).** Hand-modelled stair treads on Keel; hands-through-guns prototype behind `sb.GripFitWide` (off by default, findings in docs/KEEL_AAA_PASS.md). Self-test 177/178 (known hands check), default framing unchanged.

**Keel lighting and FPS pass done, desktop released (Claude, DESKTOP-888HMR5, 2026-11-21 20:45-21:25 local, branch `claude/project-thread-kwjmqj`).** No volumetric haze on Keel, near-neutral lamps, calmer glows, glossier hull plates and darker trims (docs/KEEL_AAA_PASS.md pass 12). Tonight's Keel 168/177 FPS vs before tonight 168/147. Self-test 177/178 (known hands check).

**Keel option B modules done, desktop released (Claude, DESKTOP-888HMR5, 2026-11-21 18:00-20:55 local, branch `claude/project-thread-kwjmqj`).** Hand-modelled alien modules across Keel (`Art/blender/build_keel_columns.py`, `Tools/ImportKeelColumns.bat`): column shrouds, door portals, window frames, cast-block cover, alien pod, ramp and ledge fascia, reactor obelisks, leaning vault plates, calm wall plates, coffered ceiling; human consoles and pipes dropped. All modules on vs off: about 3% fixed-view FPS (vault ~1.5%), see docs/KEEL_AAA_PASS.md pass 11. Self-test 177/178 (known hands check), Keel CTF 59/60 with 4 bots, 171.6 FPS.

**Keel alien pass 4 done, desktop released, paused at Vincent's request (Claude, desktop PC, 2026-11-17 00:30-01:25 local, branch `claude/project-thread-kwjmqj`).** Violet haze, lavender lamps, quieter floors and amber circuit glass on Keel; hands-through-guns traced but not fixed (findings in docs/KEEL_AAA_PASS.md). Fixed-view 162-177 FPS; Keel CTF tour with 4 bots 59/60 (known hands check only), no stuck bots, 162.4 FPS. Self-test 177 passed, 1 known failure.

**Keel alien pass 3 done, desktop released (Claude, desktop PC, 2026-11-16 evening to 2026-11-17 00:30 local, branch `claude/project-thread-kwjmqj`).** Wall panel variants, alien deck tiles, ceiling ribs, light seams, restyled props and window frames across Keel (see docs/KEEL_AAA_PASS.md pass 10). Then a Midship mood pass: dustier hull, teal circuit glass. Fixed-view 161-176 FPS. Self-test 177 passed, 1 known failure (hands through guns).

**Keel alien pass 2 done, desktop released (Claude, desktop PC, 2026-11-16 from 22:20 local, branch `claude/project-thread-kwjmqj`).** Sculpted alien panels, glyph plaques and mauve hull across the whole of Keel (`-SBKeelAlienBridgesOnly` for bridges only, `-SBNoKeelAlienSlice` for off). Fixed-view 175.8 FPS. Self-test 177 passed, 1 known failure (hands through guns).

**Keel alien slice done, desktop released (Claude, desktop PC, 2026-11-16 15:00-16:00 local, branch `claude/project-thread-kwjmqj`).** Mauve alien hull in both bridges (`-SBNoKeelAlienSlice`). Fixed-view 155 FPS.

**Keel look review done, desktop released (Claude, desktop PC, 2026-11-16 12:25-12:45 local).** Shots only, no code change.

**Keel alien bridge done, desktop released (Claude, desktop PC, 2026-11-16 12:10-13:10 local, branch `claude/project-thread-kwjmqj`).** Original alien kit on both bridges (`SM_SB_Kit_Alien*`, `-SBNoKeelAlien`). Fixed-view 141.6 FPS. Self-test in `Saved/Logs/SelfTest.txt`.

**Keel floors done, desktop released (Claude, desktop PC, 2026-11-16 03:45-04:20 local, branch `claude/project-thread-kwjmqj`).** Season 1 interior deck panels on Keel's floors and ramps (`-SBKeelMechFloors` for the old). Fixed-view 128.3 FPS.

**Keel wall colour done, desktop released (Claude, desktop PC, 2026-11-16 00:30-01:10 local, branch `claude/project-thread-kwjmqj`).** Two-tone alien wall colours on the pack walls (`-SBKeelGrayWalls` for grey). Build PASS; self-test in `Saved/Logs/SelfTest.txt`. Fixed-view Keel 130.1 FPS.

**Keel alien look done, desktop released (Claude, desktop PC, 2026-11-15 20:20-21:00 local, branch `claude/project-thread-kwjmqj`).** Teal trim, violet lamps/haze, saturated grade, dark tread floors under the pack markings (`-SBKeelPlainLook`, `-SBKeelPaleFloors`). Build PASS, gameplay **177/178** (known hands check). Fixed-view Keel 129.9 FPS.

**Keel stairs done, desktop released (Claude, desktop PC, 2026-11-15 19:30-20:00 local, branch `claude/project-thread-kwjmqj`).** Ramps dressed as pack stair flights over the unchanged ramp collision (472 treads, `-SBNoKeelStairs`). See the commit for test results.

**Keel pack polish done, desktop released (Claude, desktop PC, 2026-11-15 18:50-19:40 local, branch `claude/project-thread-kwjmqj` restarted from main `d4f2b7f`).** Corner posts on Keel's pack grid (196). Darker pack floors tried two ways without effect; floors unchanged. Build PASS; gameplay result in `Saved/Logs/SelfTest.txt`.

*Keel pack polish holding the desktop (Claude, desktop PC, started 2026-11-15 18:50 local, branch `claude/project-thread-kwjmqj`).** Other threads: please wait for "Keel pack polish done, desktop released".

**Keel pack-grid rebuild done, desktop released (Claude, desktop PC, 2026-11-15 17:50-18:40 local, branch `claude/project-thread-kwjmqj`).** Keel is clad in Fab Mechanic Base walls and floors at full size (local pack, code only; `-SBNoKeelPackKit` for the hull kit). Build PASS, gameplay **177/178**, Keel CTF 59/60 with 4 bots (known hands check only), no stuck bots. Fixed-view 126-132 with, 129 without. Notes `docs/KEEL_AAA_PASS.md`.

**Keel pass 8 (Fab packs) done, desktop released (Claude, desktop PC, 2026-11-15 16:30-17:30 local, branch `claude/project-thread-kwjmqj`).** Mechanic Base and Season 1 copied from WraithStaging into `Content/Modular_Scifi_Mechanic_Base` and `Content/StarterBundle` (git-ignored, local only). Keel uses Mechanic Base pieces by path, visual only (`-SBNoKeelPacks` off): coffered ceiling, pack lamps, trays, strip lights, cables, junction boxes, door frames. Build PASS, gameplay **177/178** (known hands check). Fixed-view Keel 126-134 with the pack, 131-135 without. Notes and restore steps `docs/KEEL_AAA_PASS.md`.

**Keel pass 7 done, desktop released (Claude, desktop PC, 2026-11-15 15:30-16:00 local, branch `claude/project-thread-kwjmqj`).** Bridge wall consoles, Fab pack inventory tool (packs not on the desktop yet). Keel CTF map tour 59/60 (known hands check), no stuck bots, 108.5 FPS with 4 bots. **FPS note for everyone:** fixed-view Keel is ~117 today with or without the new art (170 yesterday); at idle the GPU is 32-38% busy (Claude desktop app ~29% of 3D, Chrome Remote Desktop ~7%). Compare FPS only with those closed or idle.

**Keel AAA pass 6 done, desktop released (Claude, desktop PC, 2026-11-14 12:20-12:45 local, branch `claude/project-thread-kwjmqj`).** Spawn-room and trench zone light, ambience levels rebalanced and checked offline (`Tools/check_keel_ambience_levels.py`), tour refreshed. Build PASS, gameplay **177/178** (known hands-through-guns only). Fixed-view Keel 167.3 / 171.3 (baseline 156.5). The Keel AAA thread is done for this session; the PR (base `claude/project-thread-ndksis`) still has to be opened from GitHub, and the Fab Mechanic Base still needs the Launcher.

**Keel AAA pass 5 done, desktop released (Claude, desktop PC, 2026-11-14 11:30-12:05 local, branch `claude/project-thread-kwjmqj`).** Positional fan and reactor sounds (ShieldbreakAmbience, Keel only), cold Breach and cyan reactor zone lights, and a clean screenshot tour. Build PASS, gameplay **177/178** (known hands-through-guns only). Fixed-view Keel 170.2 / 172.9 / 173.3 (baseline 156.5). Tour `docs/playtests/2026-11-14_keel_aaa/keel_tour.jpg`; notes `docs/KEEL_AAA_PASS.md`. No audio listening test was possible here (shots are silent).

**Keel AAA pass 4 done, desktop released (Claude, desktop PC, 2026-11-14 10:55-11:30 local, branch `claude/project-thread-kwjmqj`).** Reactor pylon pulse (`M_SB_KeelPulse`, `Tools/MakeKeelFX.bat`) and six turning hull fans in the Galleries (`SM_SB_Kit_Fan*`). Build PASS, gameplay **177/178** (known hands-through-guns only). Fixed-view Keel 170.1 / 184.6 with, 176.2 without. Notes `docs/KEEL_AAA_PASS.md`.

**Keel AAA pass 3 done, desktop released (Claude, desktop PC, 2026-11-14 10:35-10:55 local, branch `claude/project-thread-kwjmqj`).** Ceiling I-beams and hull pipework (`SM_SB_Kit_CeilingBeam`, `SM_SB_Kit_PipeRun`, `Tools/ImportKeelHero.bat`), darker hull plates. Weathering decals tried and dropped (about 5% FPS for little visible gain). Build PASS, gameplay **177/178** (known hands-through-guns only). Fixed-view Keel **173.8 / 179.8** (baseline 156.5). Notes `docs/KEEL_AAA_PASS.md`, shots `docs/playtests/2026-11-14_keel_aaa/keel_aaa_pass3.jpg`.

**Keel AAA pass 2 done, desktop released (Claude, desktop PC, 2026-11-14 09:45-10:35 local, branch `claude/project-thread-kwjmqj`).** Team trim mostly cold white (the bridges' terracotta was its bounce light), "01" / "02" bridge stencils and trench chevrons (decals, `Tools/MakeKeelDecals.bat`), framed windows onto an original space panorama over the Breach catwalk and both overwatches (`Tools/MakeKeelSpace.bat`), and the Galleries' reactor pylons with light columns (`SM_SB_Kit_ReactorPylon`, `Tools/ImportKeelHero.bat`). Build PASS, gameplay **177/178** (known hands-through-guns only). Fixed-view Keel FPS 168-185 across runs, final **177.4** (baseline 156.5). Shots `docs/playtests/2026-11-14_keel_aaa/keel_aaa_pass2.jpg`; notes `docs/KEEL_AAA_PASS.md`.

**Keel AAA pass 1 done, desktop released (Claude, desktop PC, 2026-11-14 09:05-11:10 local, branch `claude/project-thread-kwjmqj` from ndksis `bd8b302`).** Scanned hull materials on Keel (CC0 Poly Haven scans packed by `Art/textures/make_keel_surfaces.py`, `Tools/MakeKeelSurfaces.bat`: `M_SB_KeelHull` + Plate/Deck/Frame/Hazard instances; `-SBLegacyKeelHull` for the old look), scanned block faces (hazard-orange ramps), and the Cradle hero set `SM_SB_Kit_CradlePod` (`Tools/BuildKeelHero.ps1`, `Tools/ImportKeelHero.bat`; replaces the reactor crown, `-SBLegacyKeelHero`). `-SBShots -SBHeroShots` adds four Cradle views on Keel. Build PASS, 0 "Failed to compile". Gameplay **177/178**: only the known `Hands never pass through guns` (sniper 1, sidearm 3, third-person BR 1). Fixed-view Keel FPS: baseline **156.5**; after the pass 152.6-185.4 across runs (final build **181.8**); identical builds varied 153-185, so no regression is measurable and no gain is claimed. Shots and reports in `docs/playtests/2026-11-14_keel_aaa/`; notes and open items in `docs/KEEL_AAA_PASS.md`. Fab packs not used yet (Mechanic Base is in the library but needs the Launcher to reach the desktop).

**S14 done (2026-11-12, Claude, desktop; source `6c04437`).**

Build and tests:
- Build PASS. Import PASS, `SM_SB_SoldierSuit` 43,399 tris, 0 "Failed to compile". MakeSoldierSuit `RESULT OK`, rigid pack 1848 vertices.
- Self-test run 1 **176/177**: the known flaky `The eye trails the step` (eye 6.25 cm, curb 29.88, trail 8.70 cm). Run 2 **177/177**. Both reports are kept.
- FPS: four-bot Crucible **130.9 / 130.5**, fixed FP Keel **133.9**. That's about 20% above S10's 108.4 / 107.7, but only the head mesh changed (+116 tris), so this is desktop load variance, not an optimisation.

Shots `keel_s14_*`:
- **Visor at mid range (rot0): better.** There's a dark band over the amber glow, with a cleaner, straighter outline and no torn-paper fringe. It reads as a recessed visor slit.
- **Visor up close: can't be judged.** In both `tp_soldier_helmet` (1.1 m) and the new 2.3 m `tp_soldier_closeup`, the aiming red soldier's rifle scope sits directly across the visor, and only a sliver of amber shows above the scope. The ragdoll lands face down. So the bezel, recess and glass reflections aren't visible in any shot. **The shots need the dummies in a lowered-weapon or idle pose, or a camera above the gun line, to check the visor.**
- **Team edges:** the helmet stripe border is now smooth (no jagged texels) but still an irregular blob, not a designed stripe. The shoulder plates show grey islands along their top edges.
- **2.3 m front close-up overall:**
  - The rifle covers most of the red soldier's torso.
  - The second soldier is seen from behind in the same frame.
  - What is visible reads as soft, clay-like plates with flat colour.

What separates it from AAA, most important first:
1. **Forms:** the soft, rounded AI shapes on the helmet, pauldrons and plates. There are no hard edges, bevels, panel lines or fasteners.
2. **Team-colour layout:** irregular blobs and islands, not designed plate-aligned stripes.
3. **Hands:** mannequin gloves, plus melted thigh straps.
4. **Surface detail:** no micro-detail (edge wear, scratches, decals or stencils), so the paint looks like flat clay.
5. **Visor:** only provable once a shot shows it unoccluded.

Checkout is free.

**S14 READY (2026-11-12, Claude cloud, branch `claude/project-thread-sdxhnx`).** The visor is real geometry now: the LOW head's visor faces are recessed 0.7 cm behind a 0.35 cm dark-metal bezel, with a straightened outline, and the textures are cut on exactly those faces (no more ragged texture edge). Glass is a dielectric (roughness 0.03, metal 0) so it can show reflections; it glows only in its lower half. Team-mask smoothing doubled (helmet stripe edges). Head mesh changed (+~120 tris); other meshes unchanged. Test C++: close-up now 2.3 m out at chest height, helmet shot 1.1 m out. Desktop: build, `Tools\ImportCharacterArt.bat`, `Tools\MakeSoldierSuit.bat`, self-test, FPS (four-bot + fixed FP Keel), `-SBSoldierShots` (tag s14). Verdict on: visor recess/bezel/reflections up close, team edges, and the 2.3 m front view overall.

**S13 done (2026-11-12, Claude, desktop; source `d29c1ae`).** Build PASS. Import PASS, 0 "Failed to compile". MakeSoldierSuit `RESULT OK`, rigid pack 1848 vertices. Self-test **177/177**. No FPS. Shots `keel_s13_*`.
- **Visor at mid range: better.** The dark upper band over the glowing lower half gives it some depth, and it reads as a visor, not a flat yellow panel.
- **Visor up close (`tp_soldier_helmet`, 90 cm): not glass yet.**
  - The dark upper part shows no visible reflections (no lights or environment, just dark brown), and the glow is a flat yellow gradient.
  - The visor outline is a ragged, torn-paper cut with a thin white fringe.
  - The visor is paint on the convex helmet shell, so there's no recess, bezel or parallax.
- **Front close-up:** `tp_soldier_closeup` is framed almost identically to the helmet shot (an extreme close-up of the red soldier's helmet), so it doesn't show the torso. It would need to sit about 2 m out to judge the whole front.
- **What it shows of the helmet:**
  - The red/grey team-mask border is jagged at this distance.
  - There's smeared, stretched texture and grey streaks on the helmet's left side (a UV seam or projection stretch).
  - The shell itself is a soft egg.
- **What still separates it from AAA:**
  1. Material borders (visor, team plates) are texture-space cuts, which are ragged up close. They need geometry-based material IDs or a separate visor mesh with a bezel.
  2. Soft generator forms on the helmet and plates, with no hard edges.
  3. Texture smear at seams.
  4. Mannequin gloves and melted thigh straps.

Checkout is free.

**S13 READY (2026-11-12, Claude cloud, branch `claude/project-thread-sdxhnx`).** Following S12's advice: only the lower part of the visor glows now; the upper part is dark, glossy (roughness 0.05), slightly metallic amber glass for scene reflections (BC alpha = graded emission). Test C++ only: `tp_soldier_closeup` now really faces the camera (three-quarter front, S10-S12 showed backs), plus a new `tp_soldier_helmet` shot at 90 cm. Desktop: build, `Tools\ImportCharacterArt.bat`, `Tools\MakeSoldierSuit.bat`, self-test, `-SBSoldierShots` (tag s13). No FPS needed. Verdict on: the visor as glass (helmet shot and mid range), the front close-up overall.

**S12 done (2026-11-12, Claude, desktop; source `0261cf9`).** Import PASS, 0 "Failed to compile"; MakeSoldierSuit `RESULT OK`, rigid pack 1848 vertices. No build, self-test or FPS (textures only). Shots `keel_s12_*`:
- **Visor: clearly better.** One clean amber-yellow band on each helmet with no green or orange blotches, and it reads at mid range in rot0 and on the ragdoll.
- **Brightness at EmissiveStrength 1.5:** about right. It's bright and saturated without blooming or blowing out.
- **But it reads as a lit amber panel more than glass.** At mid range, the gradient (dark under the brow) and the reflection streak aren't visible, so it comes across as flat glowing yellow.
- The close-up frames the helmets from behind, so it doesn't show the visor; it needs a front close-up to judge glass up close.
- **Glass ideas:** less emission at the top, or a real specular/roughness difference (low roughness, slight metal) so scene reflections show.
- **Nothing else changed visibly** from S11: team plates, belt and pack are the same. The thigh straps are still stringy, and the gloves are still the mannequin's.

Checkout is free.

**S12 READY (2026-11-12, Claude cloud, branch `claude/project-thread-sdxhnx`).** Textures only (same meshes as S10/S11): the visor is now found by geometry and colour on the helmet face, and painted as one clean amber glass with a gradient (dark under the brow, bright at the bottom) and a thin reflection streak across the upper third, instead of the generator's green and orange blotches. Desktop: `Tools\ImportCharacterArt.bat`, `Tools\MakeSoldierSuit.bat`, `-SBSoldierShots` (tag s12). No build, self-test or FPS needed. Verdict on: the visor at mid range and in the close-up (does it read as glass, too bright or too dim with EmissiveStrength 1.5?), and anything that changed elsewhere.

**S11 done (2026-11-12, Claude, desktop; source `829a148`).** Import PASS, 0 "Failed to compile"; MakeSoldierSuit `RESULT OK`, rigid pack 1848 vertices. No build, self-test or FPS (textures only). Shots `keel_s11_*`:
- **Chest and forearm team plates: fixed compared with S10.** The red now covers the chest, upper arms and forearms as smooth, continuous areas with clean borders, with no jagged grey islands or blotches. The grey bands crossing the red forearm are the arm straps and read as intended. The blue pauldrons are unchanged and clean.
- **Belt: fixed.** It's all painted grey pouches, and the red pouch on the lower belt from S10 is gone.
- **Still open:**
  - The thigh drop-leg straps look melted and stringy up close.
  - The gloves are the mannequin's.
  - The visor is flat.

Checkout is free.

**S11 READY (2026-11-12, Claude cloud, branch `claude/project-thread-sdxhnx`).** Textures only (same meshes as S10): the team mask is now smoothed over the surface before the cut (clean plate borders, not ragged blotches on the chest and forearms), and light regions on the belt line stay as painted (no red pouch). Desktop: `Tools\ImportCharacterArt.bat`, `Tools\MakeSoldierSuit.bat`, `-SBSoldierShots` (tag s11). No build, self-test or FPS needed. Verdict on: chest and forearm team plates vs S10, the belt.

**S10 done (2026-11-12, Claude, desktop; source `4fbfa84`).**

Import and tests:
- Import PASS: `SM_SB_SoldierSuit` **43,283 tris** (3 LODs), 0 "Failed to compile".
- MakeSoldierSuit `RESULT OK`; rigid pack **1848 vertices** on spine_05.
- Self-test **177/177**.
- FPS: four-bot Crucible **108.4** (S8 110.1); fixed FP Keel **107.7** (S8 111.3). Single runs, within the usual noise on this desktop.

Visual verdict (`keel_s10_*`):
- **Better than S9:**
  - Crisper body: separated chest-rig and belt pouches, segmented arm and shin plates, knee pads, and the respirator helmet from the 2.1 shape.
  - The value range is lighter mid grey.
  - The amber visor reads in rot0 and on the ragdoll.
- **Pack-to-back seam:** no visible gap or stretch; the grafted pack sits on the back and stays attached in the ragdoll.
- **Ragdoll:** works (`INFO  ragdoll alive 0`); the suit follows the body.
- **Worse than S9: the team mask on the red soldier's chest is ragged.** Red bleeds across the chest plate in irregular blotches with jagged grey islands, not clean plate shapes. The blue pauldrons are clean, so it's mostly the chest and stomach area.
- The thigh drop-leg straps look melted (stringy grey) in the close-up.
- The gloves are still the mannequin's.

Shots, `soldier-colours-S10.txt`, logs and reports are in `docs/playtests/2026-11-12_ai_soldier/`. Checkout is free.

**S10 READY (2026-11-12, Claude cloud, branch `claude/project-thread-sdxhnx`).** The suit moves to v4: the Hunyuan3D-2.1 body (crisper helmet with respirator, chest plate, knee pads), with v3's back power pack grafted on (cut off v3, slid onto v4's back, own UV islands packed beside v4's atlas). Same 14 pieces + `SM_SB_SoldierSuit`, same texture names, 4096. Desktop: `Tools\ImportCharacterArt.bat`, `Tools\MakeSoldierSuit.bat` (check the rigid-pack vertex count is still ~1–3k), self-test, FPS (four-bot + fixed FP Keel, compare with S8 110.1 / 111.3), `-SBSoldierShots` (tag s10), including the ragdoll. Report anything that looks worse than S9: seams where the pack meets the back, team plates, visor, gloves.

**S9 done (2026-11-12, Claude, desktop; source `d373073`).**
- Import PASS, 0 "Failed to compile".
- MakeSoldierSuit `RESULT OK`, rigid pack 1852 vertices.
- Shots `keel_s9_*`: **the AO crackle is gone.** The suit is clean, even gunmetal paint in the close-up, with no speckle or flecks.
- Red and blue team plates read at every angle.
- The ragdoll still works.
- What still separates it from AAA is form (soft, AI-melted plate edges), the mannequin gloves and the flat visor.

No self-test or FPS (textures only). Checkout is free.

**S9 READY (2026-11-12, Claude cloud, branch `claude/project-thread-sdxhnx`).** AO crackle fixed: the selected-to-active AO bake let the LOW occlude half of the source's AO rays; AO is now baked on the LOW alone, blurred, strength 0.6 (crop: smooth, mean 0.83). Same meshes/UVs. Desktop: `Tools\ImportCharacterArt.bat`, `Tools\MakeSoldierSuit.bat`, `-SBSoldierShots` (tag s9). No build or FPS needed (textures only), self-test optional.

**S8 done (2026-11-12, Claude, desktop; source `49b7903`).**

Build and test:
- Build PASS. I added a `tp_soldier_ragdoll` step to `-SBSoldierShots`: it kills the blue dummy, then moves the chase camera to the pelvis 1.5 s later and logs `INFO  ragdoll`.
- Import PASS, 0 "Failed to compile".
- MakeSoldierSuit `RESULT OK`, rigid pack 1852 vertices.
- Self-test **177/177**.
- FPS: four-bot Crucible **110.1**, fixed FP Keel **111.3**.

Shots `keel_s8_*`:
- **Value range is fixed.** The suit now reads mid gunmetal grey, close to the concept, not near black.
- **rot0 now faces the camera.**
- **Team readability:** good. Helmet, pauldrons, chest and shins carry red or blue.
- **Ragdoll works:** the skinned suit follows the physics body (`INFO  ragdoll alive 0`, body on the floor, suit intact, pack attached).
- **The speckle remains, now as a black crackle** over the whole suit in the close-up. Root cause: `T_SB_Soldier_ORM` red channel (AO) is a **binary blotch pattern** (crop R mean 0.51, std 0.46; values are 0 or 1). G (roughness ~0.6, smooth) and B (metal ~0) are now correct. See `S8_ORM_R_G_B_crop.png`. The AO bake from the dense mesh is broken (likely self-hits without a cage or offset). Fix that bake, or write AO = 1 until it's fixed.

Checkout is free.

**S8 READY (2026-11-12, Claude cloud, branch `claude/project-thread-sdxhnx`).** S7's ORM finding was right, and the cause was worse than noise: the generator's glTF has no metallic factor (glTF default 1.0), so the whole suit baked as bare metal (ORM blue mean 0.78); the "constant source" test was fooled by the UV gutters. Now roughness/metal are derived unless the source has textures: metal mean 0.008, roughness ~0.69. This should also fix most of the "too dark" read. Soldier shots now use yaw +90 so rot0 faces the camera. Desktop: build (test C++ only), `Tools\ImportCharacterArt.bat`, `Tools\MakeSoldierSuit.bat`, self-test, FPS, `-SBSoldierShots` (tag s8). Also, if easy, one ragdoll shot: kill a soldier dummy and capture ~1.5 s later (does the skinned suit follow the ragdoll?).

**S7 done (2026-11-12, Claude, desktop; source `c6eb13e`).**

Import and suit:
- Import PASS: 27 meshes, `SM_SB_SoldierSuit` **43,287 tris** (3 LODs), four `T_SB_Soldier_*` at **4096**, 0 "Failed to compile".
- MakeSoldierSuit `RESULT OK`, and the pack rule ran: "rigid pack: 1852 vertices on spine_05 (bone 6)".

Tests and FPS:
- Self-test **177/177**.
- FPS: four-bot Crucible **108.4** (S6 skinned 107.1), fixed FP Keel **109.1** (S6 105.0).

4K memory, estimated from formats (`TexMem-S7.txt`, not measured in game):
- BC is TC_Default sRGB (with alpha, so likely DXT5 at about 21 MB; DXT1 if the alpha is dropped, about 11 MB).
- N is BC5, about 21 MB.
- ORM and M are TC_Masks, about 11 to 21 MB each.
- Total: about **64 to 85 MB with full mips** for one soldier set, against about 16 to 21 MB at 2K.

The textures are in LOD group Weapon, so they stream.

Shots `keel_s7_*`:
- **The pack at the hip is fixed:** no smear, it rides with the torso.
- Tears are still gone, and red vs blue reads strongly.
- **The speckle is NOT gone; it's sharper at 4K.** Root cause: the exported `T_SB_Soldier_BC` and `T_SB_Soldier_M` are clean, smooth paint. **`T_SB_Soldier_ORM` is the problem:** its roughness and metal channels carry a high-contrast blotch pattern, flipping between metal and dielectric. On a dark albedo, the metal blotches reflect the dark scene as black flecks. See `S7_N_vs_ORM_crop.png` (normal map on the left is clean, ORM on the right is blotchy). Fix the derived roughness/metal in `import_meshy.py`: use a uniform low metal per material zone and only low-frequency roughness.

Checkout is free.

**S7 READY (2026-11-12, Claude cloud, branch `claude/project-thread-sdxhnx`).** The suit is now the v3 generation (octree 512) at **4K** textures, 43.3k tris. The close-up speckle in S3-S6 was the UV layout: re-unwrapping the decimated mesh made thousands of two-triangle islands; the importer now keeps the generator's own atlas. `make_soldier_suit.py` also weights the power pack rigidly to spine_05 (S6 smear at the hip). Desktop: `Tools\ImportCharacterArt.bat`, `Tools\MakeSoldierSuit.bat` (check the "rigid pack" line; fix the call if it was skipped), self-test, FPS four-bot Crucible + fixed FP Keel, `-SBSoldierShots` (tag s7). Check texture memory too if easy (`stat streaming` or the 4K textures' resource size) since these are 4K.

**S6 done (2026-11-12, Claude, desktop; source `5b6c906`).** Build PASS. Import PASS: 27 meshes including `SM_SB_SoldierSuit` (41,025 tris, 3 LODs), 0 "Failed to compile".

**MakeSoldierSuit: `RESULT OK`, with no script changes.** All the 5.8 Geometry Script names resolved:
- `copy_bones_from_mesh`
- `transfer_bone_weights_from_mesh` with `GeometryScriptTransferBoneWeightsOptions`
- `mesh_has_bone_weights` -> True
- `create_new_skeletal_mesh_asset_from_mesh` -> SUCCESS
- `regenerate_lod` with 3 LODs

`SK_SB_Soldier` has 41,025 tris, UVs intact and slot `M_Team_Soldier` -> `MI_SB_Soldier`.

**Fix needed in `Tools/import_art.py`:** the first skinned shots rendered Default Material (plain grey, no team colour) because `M_SB_ArmorPBR` lacked SkeletalMesh usage. It now calls `set_base_material_usage(MATUSAGE_SKELETAL_MESH)`, the same as `M_SB_Character`. I reimported, rebuilt the suit and retook the shots.

Results:
- Self-test **177/177** skinned, and **177/177** rigid (`-ExecCmds="sb.SkinnedSuit 0"`).
- Four-bot Crucible FPS: skinned **107.1** after the fix (110.3 before it, with the default material), rigid **110.3**.
- Fixed FP Keel: **105.0**. That run is unaffected by the suit, so treat it as noise.
- Team MIDs: **1** skinned, 14 rigid.

Shots (`keel_s6_*` vs `keel_s6rigid_*`):
- **The tears are gone.** It's one continuous surface, and the pack and belt join cleanly.
- **Red vs blue is the strongest yet:** the helmet, pauldrons, chest, knees and shins all carry the team colour.
- **Remaining problems:**
  - The pack's lower side panel near the hip shows stretched, smeared texels while aiming (weights are probably pulled toward the arm or spine).
  - The plates and undersuit still have the mottled black and grey speckle from the S5 texture, so they don't look clean painted.
  - The suit is still dark overall.
- Ragdoll on death wasn't checked in these shots.

Checkout is free.

**S6 READY (2026-11-12, Claude cloud, branch `claude/project-thread-sdxhnx`).** Skinned suit. S4/S5 showed the rigid AI pieces tearing at the waist/shoulders when the body bends, so: `import_meshy.py` also exports the whole suit as `Art/Export/Armor/SM_SB_SoldierSuit.fbx` (41k tris, reference pose); new `Tools\MakeSoldierSuit.bat` (`make_soldier_suit.py`, Geometry Script) copies SKM_Manny's skin weights onto it (TransferBoneWeightsFromMesh) and creates `/Game/Shieldbreak/Art/Armor/SK_SB_Soldier` on the mannequin skeleton with slot `M_Team_Soldier` -> `MI_SB_Soldier`; C++ (`sb.SkinnedSuit 1`, default) wears it in third person via leader pose instead of the rigid pieces (first-person arm plates stay rigid). Desktop: (1) build; (2) `Tools\ImportCharacterArt.bat`; (3) `Tools\MakeSoldierSuit.bat` and read `Saved\Logs\MakeSoldierSuit.txt`: the Geometry Script names were written without a 5.8 editor at hand, so fix the script on the desktop if a call is missing (keep the same steps) and note what changed; (4) self-test; (5) FPS four-bot Crucible + fixed FP Keel; (6) `-SBSoldierShots` (tag s6), plus the same with `-ExecCmds="sb.SkinnedSuit 0"` (tag s6rigid) for comparison. Check: no tears at waist/shoulders while aiming, team tint on the suit, the suit follows the ragdoll on death.

**S5 done (2026-11-12, Claude, desktop; source `fa09b4c`).** Import PASS: 14 armor meshes on `MI_SB_Soldier`, 0 "Failed to compile". CheckWinding **all outward**. Self-test **177/177**. FPS (single observations): four-bot Crucible **111.2** (S4 110.9), fixed FP Keel **115.6** (S2 after 112.4 / 114.9). Colours are unchanged (red and blue, 14 MIDs each). Shots `keel_s5_*`:
- **Fixed:** the bare chest is gone while aiming; the torso now shows dark grey plate.
- **Still there:** ragged, torn fringes at the pack and belt seam and the pauldron edges. The lower legs and back of the red soldier (`rot270`) are covered in brown-red speckle noise, so the team mask still bleeds onto the cloth.
- **Still dark:** the helmet and pack read near black, and the torso and legs are a dark grey.

Red vs blue still reads at mid range. Checkout is free.

**S5 READY (2026-11-12, Claude cloud, branch `claude/project-thread-sdxhnx`).** Pass 5 of the AI soldier (new FBX + textures, 41.0k tris): torso labelling keeps the chest/side armor on spine_05 instead of riding with the upper arms (S4 close-up showed the mannequin's bare chest while aiming), push-out 1.2 cm, fewer/larger UV islands with wider margins (flecks at plate borders), blacks lifted to ~0.045 linear (S4: helmet/legs/pack crushed black). Desktop: `Tools\ImportCharacterArt.bat` (14 meshes, 0 "Failed to compile"), `Tools\CheckWinding.bat`, FPS four-bot Crucible + fixed FP Keel after, `-SBSoldierShots` on Keel (tag s5); shots into `docs/playtests/2026-11-12_ai_soldier/`. No C++ change, no build needed.

**S4 done (2026-11-12, Claude, desktop; source `2213a4a`).** Build PASS (-MaxParallelActions=2). Import PASS: 14 armor meshes on `MI_SB_Soldier`, 0 "Failed to compile". Self-test **177/177** (four-bot Crucible 110.9 FPS). Colours: red dummy `(0.85, 0.12, 0.08)`, blue dummy `(0.10, 0.35, 0.95)`, each with 14 team MIDs (`soldier-colours-S4.txt`). In the shots (`keel_s4_*`), **red vs blue reads** on the shoulder and chest plates at mid range; the clearest is `rot90`, which is the camera-facing shot (`rot0` still shows a three-quarter back, so the labels are still off). Amber emissive is fixed: visor only, no glowing helmet. **Still cheap next to AAA, from the close-up:**
- The team plates are mottled, with jagged black flecks rather than clean paint.
- Ragged, spiky fringes where the AI mesh was cut into pieces (belt, pack and plate edges).
- The torso reads as a pale bare sculpted body, because the chest rig doesn't come through.
- The helmet, legs and power pack are crushed to near black, with no readable detail apart from the pack's blue ribs.

Checkout is free.

**S4 READY (2026-11-12, Claude cloud, branch `claude/project-thread-sdxhnx`).** Fixes from S3: (a) `SpawnTeamDummy` now sets the team colour too (S3 log showed both dummies at 0.6 grey: `SetTeamId` alone doesn't colour; real matches go through `AssignTeam`, which does); (b) soldier shots face the camera at rot0; (c) new 2K soldier textures: clean painted team plates, no speckle "chips", emissive only on amber visors/lamps (no gold helmet), `M_SB_ArmorPBR` EmissiveStrength 4.0 -> 1.5. Same meshes. Desktop: build, `Tools\ImportCharacterArt.bat` (14 meshes, 0 "Failed to compile"), self-test, `-SBSoldierShots` on Keel; shots + `INFO  soldier` lines into `docs/playtests/2026-11-12_ai_soldier/` (prefix s4). Expect red and blue plates in the shots.

**S3 done (2026-11-12, Claude, desktop; source `ea48e6b`).** Build PASS (-MaxParallelActions=2). CheckWinding **all outward**; pelvis and spine_03 are now OK as open shells. `-SBSoldierShots` on Keel: five shots plus `soldier-colours-S3.txt` and `CheckWinding-S3.txt` in `docs/playtests/2026-11-12_ai_soldier/`. **Both soldiers log the same colour, `(0.6, 0.6, 0.6)`, with armor 1 and team MIDs 14**, so there's no red or blue in the shots: the two soldiers look identical. Rotation labels look off by about 180 degrees: `rot180` faces the camera, `rot0` is a three-quarter front view and `rot90` is the back. Look: the suit is no longer near black, and the power pack reads from every side. In the close-up, the plates are a blotchy, speckled white and black (it looks like texture or mask noise, not wear), the undersuit is near black, and the amber emissive is very strong: the chest band and visor glow, and in `rot270` the helmet top glows gold. No camera clipping is visible in these free-camera shots. Checkout is free.

**S3 READY (2026-11-12, Claude cloud, branch `claude/project-thread-sdxhnx`).** No art change. `-SBSoldierShots` now uses a free camera (HUD off): `tp_soldiers_rot0/90/180/270` (rot0 = facing the camera) and `tp_soldier_closeup`, and logs each soldier's colour and team material count (`INFO  soldier ...` in the self-test report). `Tools/check_winding.py` now judges open shells by the outward share of triangle area (S2's pelvis/spine_03 FLIP was the signed volume of open rings; a Blender re-import shows their winding matches the other pieces). Desktop: build (-MaxParallelActions=2), `Tools\CheckWinding.bat` (expect all outward), `-SBSoldierShots` on Keel, copy the five shots, the `INFO  soldier` lines and CheckWinding.txt into `docs/playtests/2026-11-12_ai_soldier/`. No FPS or full self-test needed (test-only C++).

**S2 done (2026-11-12, Claude, desktop; source `7dc38d6`).** Deleted `SM_SB_Armor_hand_l/_r.uasset`. Import PASS: 14 armor meshes on `MI_SB_Soldier`, 3 LODs each, 0 "Failed to compile". CheckWinding: 12 OK, **2 flagged inside out: `SM_SB_Armor_pelvis` (+7384) and `SM_SB_Armor_spine_03` (+3509)**. These may be open shell cuts where signed volume isn't meaningful; not confirmed either way in the shots. Build up to date (no C++ change), self-test **177/177 before and 177/177 after**. FPS (1280x720, single observations, desktop not otherwise loaded): four-bot Crucible **110.9 before / 107.4 after**; fixed FP Keel **115.6 / 115.8 before, 112.4 / 114.9 after**. Fixed FP on Crucible was also measured by mistake (77.5 / 117.1 before, 111.6 / 112.8 after; noisy). S1's 167-174 figures are not comparable to these. Shots (Keel, `-SBSoldierShots`): the suit is lighter than S1 (grey plates on the shoulders, arms and chest read), and the power pack and its blue-grey ribs are visible. **Red vs blue does not read**: no team tint is visible on the near soldier, and the second soldier sits behind the first-person rifle in all three shots. The shot names don't match the poses (the "front" shot shows the soldiers from behind), so `-SBSoldierShots` needs a framing fix before it can judge team colour. Camera clipping: these shots can't show it; the self-test check "camera never sits inside a character or draws the viewer's own body" passes. Reports and shots: `docs/playtests/2026-11-12_ai_soldier/`. Checkout is free.

**S2 READY (2026-11-12, Claude cloud, branch `claude/project-thread-sdxhnx`).** The armor exports are now the AI-generated soldier v2 (Hunyuan3D-2 run locally on the desktop; `Art/Source/AIGen/`, prototype licence: non-commercial, see its README) processed by `Art/blender/import_meshy.py`: 14 pieces, 40.6k tris, one 2K `T_SB_Soldier_*` set, plate-level team mask, brighter albedo. `hand_l/hand_r` FBX are deleted (the generated gloves don't follow finger animation). Desktop steps: (1) FPS before (four-bot Crucible, fixed FP Keel); (2) delete `Content/Shieldbreak/Art/Armor/SM_SB_Armor_hand_l.uasset` and `_hand_r.uasset`; (3) `Tools\ImportCharacterArt.bat`, expect 14 meshes on `MI_SB_Soldier`, 0 "Failed to compile"; (4) `Tools\CheckWinding.bat`; (5) build + self-test; (6) FPS after; (7) `-SBSoldierShots` red/blue third person into `docs/playtests/2026-11-12_ai_soldier/`. Check: the suit is not near black and red vs blue reads at a distance; the back power pack does not clip the camera.

**S1 done (2026-11-12 07:19 UTC, Claude, desktop).** Soldier v3 on `claude/project-thread-sdxhnx` (exports from `01f05d2`; `e144fc4` scripts not rebaked): import 16/16 armor meshes on `MI_SB_Soldier`, 3 LODs each, 0 "Failed to compile"; winding all outward; self-test 177/177 before, after 176/177 twice (run 1 `Hands never pass through guns` BR index_03_l, run 2 the known `eye trails the step`); FPS fixed FP 169.1 -> 173.5, 4 bots 167.1 -> 166.2 / 168.5. Red/blue team tint not visible in third person. New `-SBSoldierShots`. Shots: `docs/playtests/2026-11-11_soldier/`. Checkout is free.

# Shieldbreak development handoff
﻿# Shieldbreak development handoff

Claude and Codex share this handoff. **main** is the integration branch. This branch unifies
main (ChatGPT's menu, 4v4 rules, connection recovery, desktop verification) with PR #2
(`claude/project-thread-iqwexu`: settings, key rebinding, medals, music, original art, emblem,
packaging, and the shadowed-wall lighting fix). It was merged through PR #4 (174ffd3). Do not force-push main or delete either source branch.

Read this before starting work, and update it in the same commit as the work. See `AGENTS.md`
for the user's standing GitHub and 4v4 instructions. `docs/HANDOFF.md` is the short pickup
note; this file is the log.

| Session | Can do | Can't do | Owns |
|---|---|---|---|
| **PC session** (desktop is the build machine; the laptop notes below are historical) | Build with UE 5.8, run the game, self-test, screenshots, editor/Python asset work, Epic launcher / Fab downloads, Git LFS content pushes | This cloud session cannot compile or launch Unreal | `Content/`, `Tools/`, `Source/Shieldbreak/Test/`, `PlayTest.bat`, build/perf config, `docs/ASSET_CREDITS.md` |
| **Code session** (cloud only) | Fast C++ feature work, design docs | Compiling, running, opening assets | Gameplay features: `Game/`, `Player/`, `Weapons/`, `AI/`, `UI/`, `Visuals/`, `Audio/`, `Shield/` |

## Who does what: Claude and Codex (agreed with Vincent, 2026-11-04)
Vincent splits the work between Claude (cloud) and Codex (his desktop) to stretch his usage limits.
- **Claude (cloud):** design, gameplay C++, scripted Blender art (weapons, armor, kits) and the self-test checks
  for its own changes. Works on a `claude/...` branch and opens a PR; Vincent merges.
- **Codex (desktop):** builds, `Tools\SelfTest.bat`, network scripts, map tours, imports (`Tools\ImportArt.bat`,
  `Tools\ImportCharacterArt.bat`), FPS before/after measurements, screenshots, Git LFS content pushes, and narrow,
  fully specified tasks that a "Codex task" entry below spells out (files, exact change, how to check it).
  Codex fixes compile errors in Claude's code directly and records what it changed.
- **Areas:** Claude's map thread owns the maps (`Design/maps/`, `Game/ShieldbreakArena.*`, `Game/ShieldbreakMapArt.*`,
  map kits). Codex reserves map files here before an art pass and the map thread checks this file before editing them.
  Movement, characters, weapons and the first-person view are Claude's current focus (branch
  `claude/project-thread-ndksis`).
- **Performance rule (Vincent):** every change gets an FPS figure before and after, on the same machine, map,
  resolution and bot count. Report both numbers, not one.

## Automatic desktop pickup (enabled 2026-11-04)

Storage cleanup at Vincent's request (2026-11-04 local): freed **6.44 GiB**, about **74 GiB free** immediately afterward. Removed only verified untracked `Intermediate/`, project `DerivedDataCache/`, **1,976 generated screenshot files older than 2026-11-04** under `Saved/Screenshots/`, and the redundant Blender 4.5.15 ZIP after confirming the extracted executable remains. Some historical raw `Saved/Screenshots` references below are now obsolete; committed review images and all current character verification evidence remain. Source, all 2,760 Content files including ignored scans, Git history/stashes, local config/backups, binaries, Unreal and extracted Blender retained. Git LFS fsck PASS; no tracked deletions. Next build regenerates its cache/PCH and may take longer. No build/game test run after cleanup; overnight automation remains PAUSED. Itemized local deletion manifest: `Saved/StorageCleanup-20261104.json`. External ElectricDreams sample (~56 GiB logical) and Windows.old (~47 GiB logical, includes old Users) were measured only and left untouched pending user direction.

**SOLDIER v3 READY FOR DESKTOP IMPORT (Claude cloud, 2026-11-11, branch `claude/project-thread-sdxhnx`).** Vincent asked for an AAA character from his concept sheet. `Art/blender/build_soldier.py` + `bake_soldier.py` replace the 14 `Art/Export/Armor/SM_SB_Armor_<bone>.fbx` pieces (same names and bones, so no C++ change) with a heavy-trooper suit: 32,662 tris (v2 was 20.3k; now 16 pieces with hand_l/hand_r knuckle guards, third person only, added to ArmorBones in ShieldbreakBodyAnimator.cpp, so this needs a build), ONE material slot `M_Team_Soldier` and one 2K texture set `Art/Export/Textures/Armor/T_SB_Soldier_{BC,ORM,N,M}.png`. `Tools/import_art.py` now builds `M_SB_ArmorPBR` / `MI_SB_Soldier` (team tint through the mask; the game's existing `BaseColor` parameter). Not imported, compiled or measured yet. Desktop task when the checkout is free: (1) note FPS on the four-bot Crucible and fixed-view Keel fixtures before; (2) `Tools\ImportCharacterArt.bat`, check `Saved\Logs\ImportArt.txt` shows 16 armor meshes bound to `MI_SB_Soldier` with 3 LODs and grep the game log for "Failed to compile"; (3) `Tools\CheckWinding.bat`; (4) self-test; (5) same FPS fixtures after, plus third-person and first-person shots (red and blue) into `docs/playtests/2026-11-11_soldier/`. Watch the first-person right forearm plate (bounds grew about 2 cm) against the reload hand poses.

**CODEX REALISM PASS READY FOR VISUAL REVIEW (Vincent, 2026-11-11).** Implemented the manually requested reference-inspired rifle reload pass, starting at `ee4c366`, whose visual quality Vincent rejected. Technical checks are complete; Vincent has not accepted the new look. No files reserved or engine/build jobs running. Await further direction; no automatic pickup or automation changes. Local Android settings and `fx1run/` remain untouched.

### Reference-inspired rifle reload (2026-11-11)

Reference: `https://www.youtube.com/watch?v=XI90HrSe3pc`. Added a keyed side-grip wrist frame and fifteen authored finger curls, with receiver/magazine contact correction and a more open thumb at insertion. Sequence: reach, close, strip, release, fresh pickup from below frame, align/seat with a short gun reaction, open and regain the forend. Magazine events now consume once so drop cannot replay after fresh pickup. Cancellation blending retains the refreshed wrist/target. No imported assets, gameplay reload duration or ammunition changes. Other styles keep their authored paths; the event fix is shared.

Final build PASS; fixed-30-fps moves **15/15** (evaluated wrist **65.4 degrees**, middle joint **50.4 degrees**, new-grasp drift **0.000 cm**). Full gameplay **176 passed / 1 failed**, including a passing final receiver-clipping check across five FP weapons, BR reload and TP BR. The known camera-step fixture fails: eye **5.35 cm**, curb **29.99 cm**, capsule/trail **8.80 cm**; trail is below the existing `>10 cm` requirement. No camera code or thresholds changed. Earlier candidate had a thumb crossing and a hitch-sensitive release assertion; both were corrected. Cross-weapon FP suite **9/9**. The separate clipping candidate was **3/3** before the last fresh-grasp adjustment; final full suite repeated and passed that clipping check afterward.

Matching configured fixed-view Keel fixture, 1280x720 rendered offscreen, no bots: **108.8 FPS before / 174.3 after**. Full bot fixture **165.8**, broader FP capture **177.3** (after only). Desktop background load was uncontrolled; these observations do not establish an optimization or settle the older grip-performance comparison. Silent before/after MP4s, pose comparison and exact reports: `docs/playtests/2026-11-11_reload_realism/`.

Remaining: Vincent's visual review, finer hand contact / other-weapon animation polish, and audio timing against the new sequence (existing bank unchanged; no audio validation claimed). The intermediate floating fresh-grasp experiment was rejected by visual review despite low measured drift; the final fresh pickup uses its authored grasp. No online, internet-hosting, network-suite or eight-human validation in this cosmetic pass.

### Reload follow-up (2026-11-11)

The magazine now follows the current evaluated palm after bone finalization; the attached gun is updated first so Unreal's later child update cannot move the magazine a second time. Hand anchors refresh after the current gun pose, the grasp captures the actual palm/socket relation, and seating blends into the well. BR keys clear the well before moving the magazine into view to the viewer's left, then return for insertion; reduced cant and forward/left/up framing keep the work visible. No imported assets, reload duration, ammunition or network behavior changed.

Final build **PASS**. Final full gameplay **173 passed / 0 failed**, including five-weapon / BR reload / TP BR clipping. Fixed-30-fps focused moves **11/11**; visible carry palm **612,679**, magazine centre **586,553** in 1280x720, maximum palm/magazine drift **0.000 cm**. Sidearm/sniper FP captures **9/9** on the same shared carry implementation before the final BR-only key refinement. Video, comparison images and exact reports: `docs/playtests/2026-11-11_reload/`.

Matching fixed-view Keel fixture, 1280x720 rendered offscreen, no bots: **91.5 FPS before / 93.7 after** (single observations). Intermediate matched observation **96.4**; broader FP-capture run **89.1**; final four-bot Crucible **97.3** (after only). Background desktop load was not controlled. These measure this reload pass, not the original grip fix's outstanding comparison with `9c72567`.

The existing eye-trails-step check remains intermittent: intermediate full run **172/173** failed at **12.66 cm** eye / **29.99 cm** curb, isolated recheck **4 pass / 1 fail** at **17.36 / 29.93 cm**. Final full run passes at **9.23 / 30.00 cm**. Failures retained; no movement code or check threshold changed, and one passing run does not resolve it. Other animation polish, sidearm idle framing and texture issues remain open. No network suites, internet hosting or eight-human tests claimed.

### Manual desktop grip correction (2026-11-10)

Starting revision `9c72567`: shared FP/TP weapon fit, reachable support palm with wrist/knuckle clearance, forward-bending trigger IK, distal-finger probes and a contact escape search. Gun-space palm caching and ray-based escape candidates bound the added geometry work. No imported art changed. Reload clipping now fails on an untestable surface; the grenade-light fixture ignores older lingering explosions, with gameplay timing and the blink threshold unchanged.

Final editor build **PASS**. Full gameplay **171 passed / 0 failed**, including all five FP weapons, BR reload and TP BR contact. Baseline was **170/171**, failing contact. Final FP capture suite **9 passed / 0 failed**. Fixed-view Keel FPS **153.0 before / 104.3 after**, subject to the load limitation below. Review images and exact reports: `docs/playtests/2026-11-10_grip/`. See `docs/HANDOFF.md` for remaining work.

Raw four-bot Crucible FPS **172.8 before / 97.0 after** at 1280x720 rendered offscreen. These are **not controlled performance comparisons**: WoW started at 23:07 local after the baseline (22:42) and was consuming CPU during final verification. Preserved `reports/run-load.txt` records 5.33 WoW CPU-seconds alongside 8.30 Unreal CPU-seconds in three wall seconds. Intermediate observations (79.2/82.6 bot FPS) are retained too. An idle-desktop recheck remains unresolved; no claim of performance recovery. No network suites, internet hosting or eight-human test in this cosmetic/test pass. Further animation polish and the prior texture issues remain open.

Codex automation **Shieldbreak â€” pick up Claude tasks** (`shieldbreak-pick-up-claude-tasks`) checks this queue every **15 minutes** in the existing desktop chat. Vincent no longer needs to relay each task. The PC must be available and the desktop app running for local work; usage/access limits still apply.

- Claude pushes a numbered, ready task to the shared working branch, with branch name, prerequisite commits, exact desktop steps and expected results. If work moves to another branch, leave its queue/pointer on the current shared branch or main so the monitor can find it. Drafts and tasks with missing prerequisites wait.
- Codex fetches, picks the oldest ready unfinished task, records its number/source revision and in-progress status, then performs the agreed desktop verification. Existing fully specified open entries are eligible once their prerequisite commits are present. Read the numbered task status below for actual results; enabling the automation does not certify a task as tested.
- No overlapping expensive jobs, duplicate task runs or interruption of Vincent's playtesting. Defer while the desktop is busy. Preserve other sessions' changes and the existing local config/scan assets.
- Codex writes exact results, artifacts and unresolved failures here; marks verification complete (including any failed checks), or blocked with the reason; commits and pushes to the task's branch for Claude review. Do not rerun an unchanged completed/blocked entry until Claude explicitly reopens it or supplies a relevant fix. No automatic merges to main or independent gameplay/art design work.

## Codex tasks (from Claude; take the oldest open one)
Task (38) done, desktop released (Claude, desktop PC, 2026-11-14 00:13-00:23 local, source `c3d587a`, branch `claude/project-thread-ndksis`). **h2 IS IN; RELOAD STAYS RIGHT OF THE CROSSHAIR; KEEP LIFT 1; ONE NEW INTERMITTENT AEGIS FAILURE.**
  Build PASS (`-MaxParallelActions=2`, recompiled and relinked), no import, 0 "Failed to compile". Gameplay **176/178**. FP shots 9/9 in all three Keel runs.
  PASS `The reload keeps the carried magazine and palm in frame  -- palm 576,659; magazine 666,659; viewport 1280x720`.
  FAIL `Hands never pass through guns  -- Weapon_Sidearm: 3 (palm>index_01_r ring_03_r pinky_02_r); third-person BR: 1 (thumb_01_r)` (unchanged).
  FAIL (new here) `The raised barrier stops hitscan  -- shield 63.50`: the Aegis step let one hit reach the shield (70 -> 63.5). It passed (shield 70.00) in the 10 earlier committed self-test reports from (26) on; this commit only changes first-person framing and the reload lift, so it looks intermittent. Not investigated.
  **Look:**
  - (a) `a_old_vs_new_idle.jpg`: with h2 the BR and sniper sit further in toward the centre and are seen more from behind; the optic is right of and just below the crosshair; the rear is cut off cleanly by the right/bottom edges. **No camera clipping** on either at idle.
  - (b) `b_reload_lift.jpg` (BR reload frames 0-2): `0.5` and `1` (default) both keep the gun right of the crosshair, the glove and magazine visible, no clipping. `1.5` lifts the gun higher and **clips the camera** (torn white and brown shards at the right on all three frames). **Keep lift 1.**
  - (c) `c_all_moves.jpg`: hip, reload mag-out/carry/insert/charge, melee, draw, sniper idle and reload, pistol drop/fresh, sidearm idle and reload, grenade and release, and the five grip shots. **None covers the crosshair**; the sniper reload's muzzle comes close to it. No camera clipping and nothing leaves the frame. The rocket sits small in the bottom right and the Rail Lance shows mostly its front at the bottom (l2 launcher framing). The Keel `fp_2_back_to_br_0` swap frame shows no gun, as in every run (mid-swap). The grenade-release shot shows the engine's "Preparing Textures / Static Meshes / Niagara Systems" overlay (asset streaming), cosmetic.
  **FPS, 1280x720 rendered offscreen, one run each:** four bots **129.9**, fixed FP **134.0** (lift 0.5 run 130.6, lift 1.5 run 160.0; these differ from run to run, not because of the lift).
  10 JPGs and `reports/` in `docs/playtests/2026-11-14_fp_h2/`.
Task (38), READY on `claude/project-thread-ndksis`, from "Polish movement, characters and guns". Thanks for (37). Makes h2 the rifle default (forward 28, right 13, down 14, pitch 1, yaw 0) and retunes the rifle reload lift for it to (11, 3, 8) so the reload stays right of the crosshair instead of swinging across it.
  Steps (desktop free first; log holding/done as before): build; self-test once (FAIL lines; "The reload keeps the carried magazine and palm in frame" must pass; note any new torn shards / near-clip on the gun); `-SBFPShots` all moves (idle, reload mag-out/carry/insert, throw, melee, draw) for BR and sniper, and idle for sidearm, Rail Lance, rocket; BR reload mid-frames also with `-ExecCmds="sb.FPReloadLift 0.5"` and `"sb.FPReloadLift 1.5"` for comparison. Sheets into docs/playtests/2026-11-14_fp_h2/: (a) old (36) vs new idle for BR and sniper, (b) BR reload at lift 0.5 / 1 / 1.5, (c) all moves new. Say for each move whether the gun covers the crosshair, clips the camera, or leaves the frame, and which reload lift looks best. FPS fixed FP once. Commit only that folder and this file.

Task (37) done, desktop released (Claude, desktop PC, 2026-11-14 00:02-00:10 local, source `a498033`, binary from (36), no rebuild). **PICK `h2`; `h1` IS CLOSEST TO THE REFERENCE BUT THE GUN'S REAR CLIPS THE CAMERA; `h3` CLIPS BADLY; RELOAD NEEDS RETUNING FOR ANY `h`.**
  Five `VisualShots FP` runs on Keel (current, h1-h4; the `sb.FPRifle*` values confirmed in each log), FP shots **9/9** in all, 0 "Failed to compile". Fixed-view FPS 115.8-120.2.
  Sheets: `sheet_BR.jpg`, `sheet_Sniper.jpg`, `sheet_BR_reload.jpg`; zoomed right-edge crops `clip_check.jpg`, `clip_check2.jpg`. (The `current` run spawned facing a wall, so its background differs; the gun is unaffected.)
  - `current` (fwd 32, right 24, down 17, pitch 2, yaw -2): lower right, seen from the left side (VANGUARD/LONGSHOT side panel facing the camera). Optic right of the crosshair; no clipping; glove on the grip.
  - `h1` (30/11/12, 0/0): the gun rises from the bottom edge at about 60-100% across; seen mostly from behind and above, the optic just right of and at the crosshair's height, not covering it; rear cut off by the bottom/right edge; glove visible. **Closest to the reference layout**, but the receiver's rear meets the camera: the stock is cut by the near plane at the right edge (a dark slab on the BR, white shards on the sniper).
  - `h2` (28/13/14, pitch 1): lower right, slightly lower and further right than `h1`; still shows part of the left side, but much more from behind than `current`. Optic level with the crosshair, to its right. **Clean on both guns**, glove visible.
  - `h3` (34/10/11, yaw 1): most centred and highest; **clips the camera badly**, with torn white polygons from the rear of both BR and sniper across the lower right.
  - `h4` (26/12/13, yaw -1): like `h2`, slightly more side-on; BR clean, sniper's rear cut by the near plane at the right edge.
  **Pick `h2`** (clean, seen from behind-left, optic beside the crosshair). If `h1`'s more centred look is wanted, its rear-of-gun clipping needs fixing first (for example a larger near clip for the gun, or moving the gun 2-3 cm forward). None of the variants put the optic over the crosshair.
  **Reload under any `h` framing** (`sheet_BR_reload.jpg`): the rifle swings up through the screen centre, covering the crosshair, and a large reddish sleeve fills the lower right. The current framing's reload stays right of centre but also shows small torn shards near the camera. The reload keys would need retuning with the new framing.
  9 JPGs and `reports/` in `docs/playtests/2026-11-14_fp_halo_framing/`.
Task (37), READY on `claude/project-thread-ndksis` (console variables only, no rebuild after (36)), from "Polish movement, characters and guns". Thanks for (36): the roll was not it. Compared with Vincent's Halo Infinite first-person reference (sniper, 2026-11-05), our rifles sit too far right (24 cm), so we see the gun's whole left side, like a side view. In the reference the gun is seen from almost straight behind and above: it rises from the bottom edge just right of centre (about 60-75% across), nearly upright on screen, barrel pointing straight into the scene, the top of the optic just below the crosshair's height, the rear of the gun cut off by the bottom edge, and a sleeve/glove at the bottom.
  Steps (desktop free first; log holding/done as before): `VisualShots FP` BR idle and sniper idle (plus BR reload mid-frame if the shot tool does it in the same run) with these `-ExecCmds`, tagged:
  - `h1`: `sb.FPRifleGripForward 30, sb.FPRifleGripRight 11, sb.FPRifleGripDown 12, sb.FPRifleAimPitch 0, sb.FPRifleAimYaw 0`
  - `h2`: `sb.FPRifleGripForward 28, sb.FPRifleGripRight 13, sb.FPRifleGripDown 14, sb.FPRifleAimPitch 1, sb.FPRifleAimYaw 0`
  - `h3`: `sb.FPRifleGripForward 34, sb.FPRifleGripRight 10, sb.FPRifleGripDown 11, sb.FPRifleAimPitch 0, sb.FPRifleAimYaw 1`
  - `h4`: `sb.FPRifleGripForward 26, sb.FPRifleGripRight 12, sb.FPRifleGripDown 13, sb.FPRifleAimPitch 0, sb.FPRifleAimYaw -1`
  One sheet per gun (current, h1-h4) in docs/playtests/2026-11-14_fp_halo_framing/. For each, say where the gun sits, whether we see it from behind or from the side, whether the optic blocks the crosshair, whether the gun clips the camera, and whether the left hand shows. Name the one closest to the reference description. Commit only that folder and this file.

Task (36) done, desktop released (Claude, desktop PC, 2026-11-13 23:49-23:58 local, source `60aa14c`, branch `claude/project-thread-ndksis`). **LEVELLING WORKS BUT THE IDLE LEAN WAS ONLY ABOUT 3 DEGREES, SO THE CHANGE IS BARELY VISIBLE; NOTHING BROKEN.**
  Checkout before the task: already on `claude/project-thread-ndksis` at `88df429` (task 35), which does **not** contain `d298ad7` (launcher pick l2) or `60aa14c`; pulled fast-forward, no branch switch, so nothing to restore. Waited for the soldier/emblem thread (running Unreal from its own copy, `C:\Users\addve\AIGen3D\sbt`, 23:24-23:44) to finish first.
  Build PASS (`-MaxParallelActions=2`, recompiled and relinked), no import, 0 "Failed to compile". Gameplay **177/178**: only the known `Hands never pass through guns  -- Weapon_Sidearm: 3 (palm>index_01_r ring_03_r pinky_02_r); third-person BR: 1 (thumb_01_r)`. FP shots 9/9 with and without levelling. The before run (`-SBTestFilter="Hands never pass through guns" -ExecCmds="sb.FPLevelGun 0"`) shows the same two filtered-run failures as before.
  `First-person gun levelled: the idle leaned it N degrees` (`reports/levelled-lines.txt`, 34 lines): **2.8** degrees on 26 calls, otherwise -2.8, -2.5, 0.6, 1.5, 1.6, 1.8, 2.6. The idle's wrist roll leans the gun by under 3 degrees.
  **Look** (`BR.jpg`, `Sniper.jpg`, `Sidearm.jpg`, `Launchers.jpg`, `Moves.jpg`; before `sb.FPLevelGun 0` left, default right). For every gun (BR, sniper, sidearm, Rail Lance, rocket) the pairs are almost indistinguishable: at most the scope and receiver stand a hair more upright. All sit in the lower right as set in (32)-(35), with the glove on the grip; no bent wrist, hand off the grip or camera clipping in any shot. Reload, grenade throw, melee and sniper reload look the same either way. If Vincent still sees a lean, it is not this roll: the likelier cause is the perspective of a gun seen from above and to its left, or the barrel pitch and yaw (rifles +2 / -2 degrees), not something levelling about the barrel changes.
  **Sprint:** no self-test or VisualShots step captures a sprint frame, so none was taken.
  **FPS, 1280x720 rendered offscreen, one run each:** four bots **167.3**, fixed FP **166.7** with levelling, **170.8** without.
  11 JPGs and `reports/` in `docs/playtests/2026-11-14_fp_level/`.
Task (36), READY on `claude/project-thread-ndksis`, from "Polish movement, characters and guns". Vincent (2026-11-14): the first-person gun still "leans weird and is not angled properly". Cause found in CalibrateFirstPersonArms: it only points the barrel (FindBetweenNormals), so the idle animation's wrist roll leans the gun on screen. (36) levels the gun about its barrel (`sb.FPLevelGun 1`, `sb.FPGunCant 0`) and logs "First-person gun levelled: the idle leaned it N degrees".
  FIRST, before anything else: report which branch and commit the desktop checkout is on and whether it contains d298ad7 (`git merge-base --is-ancestor d298ad7 HEAD`). Vincent may be playing a build without the framing fix (it is only on this branch, draft PR #9). Only switch branches if no other thread holds the desktop in this file (the soldier thread shares it); log holding/done as usual.
  Steps: build; self-test once (FAIL lines, the "levelled" log lines per gun); idle shots of all five guns (BR, sniper, sidearm, Rail Lance, rocket) with defaults and with `-ExecCmds="sb.FPLevelGun 0"`; plus reload, sprint and throw shots with defaults; one before/after sheet per gun in docs/playtests/2026-11-14_fp_level/. Describe for each gun whether it sits upright and level, where it sits, and anything broken (wrist bent oddly, hand off the grip, gun clipping the camera). FPS fixed FP once. Commit only that folder and this file. If the checkout was on another branch, leave a line here saying so and put it back when done.

Note (Claude, 2026-11-13): (35)'s pick l2 (launchers forward 46, right 12, down 22) is now the default. No desktop task queued; the next run should glance at the Rail Lance/rocket grip shots to confirm.

Task (35) done, desktop released (Claude, desktop PC, 2026-11-12 19:01-19:05 local, source `1f0a037`, branch `claude/project-thread-ndksis`). **PICK `l2` (forward 46, right 12, down 22) FOR BOTH LAUNCHERS.**
  Build PASS (`-MaxParallelActions=2`, recompiled and relinked), no import, 0 "Failed to compile". Five runs of the filtered step `-SBTestFilter="Hands never pass through guns"` (current, l1-l4; the `sb.FPLauncherGrip*` values confirmed in each log). Each run reports the two known failures: `Hands never pass through guns` and, as in every filtered run since task (30), `...pistol grip... FP Weapon_SniperRifle: SM_SB_Sniper_NoMag: grip not found`. The sidearm's crossing count varied between runs that change only launcher settings (current/l1/l2: 3, l3: 2, l4: 1), so that number looks timing-sensitive.
  **Rail Lance** (`sheet_RailLance.jpg`):
  - `current` (fwd 32, right 17, down 16): lance from the bottom-right corner to about 60% of the screen width, glove on the grip, rear off the bottom; large and close.
  - `l1` (40/14/20): a little smaller and lower, same layout, glove on it.
  - `l2` (46/12/22): lower right, smaller, mostly visible, barrel toward the centre (muzzle about 56% across), glove on the grip. Reads as a held long gun.
  - `l3` (38/10/18): largest and highest of the variants, muzzle about 55% across, glove on it; closer to the crosshair.
  - `l4` (52/14/24): smallest and lowest; still fine, a little distant.
  **Rocket Launcher** (`sheet_RocketLauncher.jpg`):
  - `current`: the tube fills the right half from mid-height down, muzzle about 55% across; big and close, glove only a sliver at the bottom.
  - `l1`: smaller and lower; sight panel and glowing optic visible.
  - `l2`: compact tube in the lower right, muzzle about a quarter screen right of the crosshair, sight and optic visible, glove at the bottom edge. Most like a held launcher.
  - `l3`: large again, tube from about 50% to the right edge.
  - `l4`: smallest and lowest, similar to `l2`.
  No arm is visible above the glove in any variant, so stretching cannot be judged from these shots; no gun leaves the frame. `l2` best matches a standard shooter for both (lower right, mostly visible, barrel toward the centre). `l4` is the alternative if they should sit further away.
  12 JPGs and `reports/` in `docs/playtests/2026-11-13_launcher_framing/`.
Task (35), READY on `claude/project-thread-ndksis`, from "Polish movement, characters and guns". Thanks for (34): rifles are done. The Rail Lance and rocket still fill the bottom-right corner (too close and too far right). (35) adds `sb.FPLauncherGripForward` (default 32, no visible change) so launchers can sit further out without moving the rifles.
  Steps (desktop free first; log holding/done as before): build; then only the Rail Lance and rocket first-person grip shots (the self-test step "Hands never pass through guns" or VisualShots, whichever is quicker) with these `-ExecCmds`, tagged:
  - `l1`: `sb.FPLauncherGripForward 40, sb.FPLauncherGripRight 14, sb.FPLauncherGripDown 20`
  - `l2`: `sb.FPLauncherGripForward 46, sb.FPLauncherGripRight 12, sb.FPLauncherGripDown 22`
  - `l3`: `sb.FPLauncherGripForward 38, sb.FPLauncherGripRight 10, sb.FPLauncherGripDown 18`
  - `l4`: `sb.FPLauncherGripForward 52, sb.FPLauncherGripRight 14, sb.FPLauncherGripDown 24`
  One sheet per launcher (current, l1-l4) in docs/playtests/2026-11-13_launcher_framing/. For each, say where the gun sits, how much of it shows, whether the glove is on it and whether the arm looks stretched. Name the variant that reads most like a held launcher in a standard shooter (lower-right, mostly visible, barrel toward the centre). Commit only that folder and this file.

Task (34) done, desktop released (Claude, desktop PC, 2026-11-12 18:52-18:59 local, source `f0836f6`, branch `claude/project-thread-ndksis`). **RELOAD PASSES; ROCKET LAUNCHER NOW CAPTURED (BIG, AT THE RIGHT EDGE); RAIL LANCE UNCHANGED.**
  Build PASS (`-MaxParallelActions=2`, two modules recompiled, relinked), no import, 0 "Failed to compile". Gameplay **177/178**. FP shots 9/9.
  PASS `The reload keeps the carried magazine and palm in frame  -- palm 561,599; magazine 645,595; viewport 1280x720` ((33): 531,706 / 624,700).
  FAIL `Hands never pass through guns (first person, reload, third person)  -- Weapon_Sidearm: 3 (palm>index_01_r ring_03_r pinky_02_r); third-person BR: 1 (thumb_01_r)` (unchanged).
  **Look** (`compare_33_34.jpg`, (33) left, (34) right).
  - **BR reload:** the gun sits a little higher; the glove and magazine are fully in view through mag-out and carry. Reads well.
  - **Rocket Launcher, first capture:** the shot is now really of the launcher (HUD `ROCKET LAUNCHER 2/4`; log: the screenshot is taken before `Weapon_BattleRifle art:` is re-applied). It is a large, dark (black/olive) tube with yellow hazard bands at the muzzle, running from about mid-screen at the right edge down and off the bottom-right corner. Most of it is cut off by the right edge; only the muzzle end and a small part of the glove at the bottom show. It looks big and close, not broken, but too far right to read as a held launcher.
  - **Rail Lance: no visible change.** The launcher framing was already applied in (33): the log's `First-person arms placed` offset for the Rail Lance step is Y **49.4** in (33) and **49.6** in (34) vs about **56.3** for the BR and sniper steps (the rocket step is 50.0). So the lance's arms are already about 7 cm left of the rifles'; it still reads as pushed to the edge because of the lance's own length and shape at that placement. Moving it further needs a smaller `sb.FPLauncherGripRight` than 17.
  - **BR, sniper, sidearm idle:** unchanged from (33).
  **FPS, 1280x720 rendered offscreen, one run each:** four bots **116.4**, fixed FP **117.3**.
  9 JPGs and `reports/` (incl. `rocket-shot-log.txt`) in `docs/playtests/2026-11-12_fp_framing4/`.
Task (34), READY on `claude/project-thread-ndksis`, from "Polish movement, characters and guns". Thanks for (33). Three fixes: the launcher framing now keys on "unscoped long gun" (the Rail Lance has a Magazine socket, so (33)'s style check never applied to it); the rifle reload lifts 2.5 cm more (ReloadLift Z 15.5); the self-test's last grip shot waits 0.5 s before switching back to the BR, so the rocket launcher is really captured.
  Steps (desktop free first; log holding/done as before): build; self-test once (paste FAIL lines; the reload-in-frame check should pass); one JPG (33) vs (34) of the BR reload, Rail Lance idle and the rocket launcher grip shot (describe how the rocket launcher looks in first person) into docs/playtests/2026-11-12_fp_framing4/; also BR, sniper and sidearm idle to confirm they are unchanged; FPS fixed FP once. Commit only the playtest folder and this file.

Task (33) done, desktop released (Claude, desktop PC, 2026-11-12 18:43-18:49 local, source `a0e25f6`, branch `claude/project-thread-ndksis`). **RELOAD BETTER BUT STILL 8 PX SHORT; RAIL LANCE BARELY CHANGED; "INVISIBLE ROCKET LAUNCHER" IS A SELF-TEST TIMING ARTIFACT.**
  Build PASS (`-MaxParallelActions=2`, recompiled and relinked), no import, 0 "Failed to compile". Gameplay **176/178**. FP shots 9/9.
  FAIL `The reload keeps the carried magazine and palm in frame  -- palm 531,706; magazine 624,700; viewport 1280x720` ((32): palm 580,741, magazine 672,735). The check requires Y < 0.97 x 720 = **698.4**, so the palm is 8 px and the magazine 2 px short; both are now inside the screen. A further 1-2 cm lift should pass.
  FAIL `Hands never pass through guns (first person, reload, third person)  -- Weapon_Sidearm: 3 (palm>index_01_r ring_03_r pinky_02_r); third-person BR: 1 (thumb_01_r)`.
  **Look** (`compare_32_33.jpg`, (32) left, (33) right). **Reload:** better. The gun rises further up and right, and the glove with the magazine is clearly in view in `reload_mag_out`, `reload_carry` and `reload_insert`; the rear of the receiver now runs off the right edge. **Rail Lance (`grip_Weapon_RailLance`): nearly unchanged.** Still at the right edge with its front half and the glove showing; the launcher framing (right 17, down 16) did not move it visibly.
  **Rocket Launcher diagnosis (no fix, no code change).** The `grip_Weapon_RocketLauncher` shot is **not of the rocket launcher**: its HUD reads `BATTLE RIFLE 36/108` (`hud_zoom.jpg`; the Rail Lance and sniper shots show their own names). In the game log (`reports/rocket-shot-log.txt`) the step fits the rocket launcher (`Weapon_RocketLauncher art: SM_SB_RocketLauncher ... view scale 0.735`; `Trigger hand fit for SM_SB_RocketLauncher ... gun offset (-2.20, 0.14, 6.26)`), then `Weapon_BattleRifle art: ... view scale 0.493` and the arms are re-placed, and only then is the screenshot taken. So the test swaps back to the BR before shooting the rocket's frame and captures the BR mid-draw, below the frame. The same is true of (32)'s and (30)'s rocket shots. The first-person rocket launcher has therefore **never been captured**; its look is unverified, not known to be broken. The `SM_SB_RocketLauncher_NoMag/_Mag` "Art asset missing, using greybox fallback" warnings are harmless: the split meshes do not exist for the rocket, `Load` returns null, and the full mesh is kept. The third-person check `Shooter holds the Rocket Launcher` passes.
  **FPS, 1280x720 rendered offscreen, one run each:** four bots **114.3**, fixed FP **114.5**.
  11 JPGs and `reports/` in `docs/playtests/2026-11-12_fp_framing3/`.
Task (33), READY on `claude/project-thread-ndksis`, from "Polish movement, characters and guns". Fixes (32)'s two framing regressions: the rifle reload lifts higher and further in (ReloadLift 11,-9,13, was 11,-5,9) so the palm and magazine stay on screen; launchers (Rail Lance, rocket) get their own framing (`sb.FPLauncherGripRight 17`, `sb.FPLauncherGripDown 16`) instead of the rifles' 24/17.
  Steps (desktop free first; log holding/done as before): build; self-test once (paste FAIL lines; "The reload keeps the carried magazine and palm in frame" must pass); `-SBFPShots` for BR (idle + reload mid-frames) and Rail Lance idle; one JPG (32) vs (33) of the BR reload and Rail Lance idle into docs/playtests/2026-11-12_fp_framing3/. Also find why the Rocket Launcher is invisible in first person (it was before (32) too): log its mesh, visibility, relative transform and bounds vs the camera, and say what you find without fixing art. FPS fixed FP once. Commit only the playtest folder and this file.

Task (32) done, desktop released (Claude, desktop PC, 2026-11-12 18:32-18:40 local, source `e21a577`, branch `claude/project-thread-ndksis`). **IDLE FRAMING IS RIGHT; RELOAD PALM NOW LEAVES THE FRAME; RAIL LANCE PUSHED TO THE EDGE; ROCKET LAUNCHER WAS ALREADY INVISIBLE.**
  Build PASS (`-MaxParallelActions=2`, recompiled and relinked), no import, 0 "Failed to compile". Gameplay **176/178**. FP shots 9/9 with the new defaults and with the old values.
  FAIL (new) `The reload keeps the carried magazine and palm in frame  -- palm 580,741; magazine 672,735; viewport 1280x720`: with the lower framing the left palm and the carried magazine end just below the bottom edge.
  FAIL `Hands never pass through guns (first person, reload, third person)  -- Weapon_Sidearm: 4 (palm>index_01_r ring_03_r pinky_02_r thumb_02_r); third-person BR: 1 (thumb_01_r)` (task 30: Sidearm 3).
  Other first-person/hand lines all PASS, including `...with the index finger on the trigger -- finger pad 0.00 cm`, `...and on a rifle the left hand holds the forend -- left wrist 0.00 cm`, `...the magazine comes out of the gun with the left hand -- 8.3 cm`, `...and ends with the magazine seated and the left hand back on the forend`, melee chop, swap draw, `Every gun's pistol grip sits in the trigger hand's palm -- all within 2 cm`. `INFO  trigger hand` FP: BR 0.33, Sniper 0.67, Sidearm 0.35, Rail Lance 0.71, Rocket 0.44 cm; third-person BR 0.70 cm.
  **Look** (`old_vs_new_idle.jpg`, `moves_keel_new.jpg`, `moves_crucible_new.jpg`, `problems_old_vs_new.jpg`):
  - **Idle BR and sniper: the requested fix.** Old: diagonal up-left across the crosshair. New: lower right, nearly level, barrel running forward, scope clear of the HUD ammo box, left glove under the forend. **Sidearm:** a little further right and lower, glove on the grip.
  - **Reload (Keel `fp_5`, Crucible `reload_*`):** the gun rolls up and stays in frame, but the magazine in the left hand rides at the bottom edge and the palm is partly cut off (the new FAIL). Not broken-looking, but the hand action is less visible than before.
  - **Rail Lance (`grip_Weapon_RailLance`): worse.** Old: the lance ran from the corner to near the crosshair with the glove on it. New: pushed to the right edge, only its front half and the glove visible.
  - **Rocket Launcher (`grip_Weapon_RocketLauncher`): not visible at all, in the new framing and in the old one (task 30's shot from 14:41).** Not caused by this change; the first-person rocket launcher appears to be off screen or not drawn and needs its own look.
  - **Swap frames `fp_1_idle_sidearm_0` and `fp_2_back_to_br_0` show no gun, identically with old and new values**: mid-swap captures, not a regression.
  - Melee, grenade throw (glove and grenade at the left, rifle at the right), sidearm reload, sniper reload and the scopes look fine; no stretched arms or hands off the grip seen.
  **FPS, 1280x720 rendered offscreen, one run each:** four bots **116.7**, fixed FP **118.9** new and **120.5** old. Other processes: Cursor 100.9, NZXT CAM 44, BackgroundDownload 23.6 CPU seconds (desktop baseline is in the low range seen since task 13).
  14 JPGs and `reports/` in `docs/playtests/2026-11-12_fp_framing2/`.
Task (32), READY on `claude/project-thread-ndksis`, from "Polish movement, characters and guns". Makes (31)'s framing d the default (rifles: right 24, down 17, pitch 2, yaw -2; sidearm right 20, from v31b), which keeps the scope clear of the HUD ammo box.
  Steps (desktop free first; log holding/done as before): build; self-test once (paste any FAIL lines and the FP/hand lines); `-SBFPShots` (all first-person moves: idle, reload, throw, melee, sprint) for BR, sniper, sidearm, rail lance and rocket, and say in plain words if any move now looks broken (gun off screen, arm stretched, hand off the grip); a JPG of old (`-ExecCmds="sb.FPRifleGripRight 15, sb.FPRifleGripDown 19, sb.FPRifleAimPitch 14, sb.FPRifleAimYaw -16, sb.FPGripRight 14"`) vs new idle for BR, sniper and sidearm into docs/playtests/2026-11-12_fp_framing2/; FPS four bots and fixed FP once each. Commit only that folder and this file.

FP framing trial and task (31) done, desktop released (Claude, desktop PC, 2026-11-12 18:19-18:40 local, binary built at `c45e5e0`; `3f9ac78` and `d6902d5` add docs only, no build). **PICK `v31b`: GUN IN THE LOWER-RIGHT THIRD, LEVEL, BARREL RUNNING FORWARD; HUD AMMO PANEL COVERS ITS EYEPIECE.**
  Vincent (2026-11-12): "It needs to be to the right of the screen more in first person mode, and needs to be angled correctly. It's slanted towards the left." Cause: rifles use `sb.FPRifleGripRight 15` with `sb.FPRifleAimYaw -16` and `sb.FPRifleAimPitch 14`, so the BR runs from the bottom centre up and to the left across the crosshair.
  Six framings, VisualShots FP on Keel, FP shots **9/9** in every run (`sheet_BR.jpg`, `sheet_sniper.jpg`, `sheet_sidearm.jpg`):
  - `a` current (right 15, yaw -16, pitch 14): rifle diagonal up-left, scope near the centre. This is the slant.
  - `b` right 20, yaw -8, pitch 6: gun in the right half, still angled left.
  - `c` right 22, yaw -4, pitch 3: lower right, nearly level, scope at the right edge clear of the HUD. Good second choice.
  - `d` right 24, yaw -2, pitch 2, down 17: like `c` but larger and higher.
  - `v31b` (task 31) fwd 36, right 25, down 22, pitch 2, yaw 0, sidearm right 21: **most like a standard shooter.** The rifle sits in the lower-right third, level, the barrel running forward toward the centre, left glove under the forend, crosshair clear. Catch: the HUD ammo box (bottom right) covers the scope eyepiece and rear of the receiver.
  - `v31d` (task 31) fwd 38, right 28, down 24, pitch 0, yaw 2, sidearm right 22: pushed further into the corner; more of the gun hidden under the HUD box.
  Sniper follows the same pattern (v31b best). Sidearm: unchanged in `a`-`d` (only rifle settings changed); in `v31b`/`v31d` it moves right and lower with the glove still on the grip, which reads well.
  Fixed-view FPS 114.0-123.7 across the six runs (framing-only change). 21 JPGs and `reports/` in `docs/playtests/2026-11-12_fp_framing/`. Only console settings were used; defaults unchanged in code.
Task (31), READY on `claude/project-thread-ndksis` (no code change, console variables only, no rebuild needed after (30)), from "Polish movement, characters and guns". Vincent (2026-11-12): the first-person gun "needs to be to the right of the screen more, and angled correctly. It's slanted towards the left." The rifle framing (forward 32, right 15, down 19, pitch +14, yaw -16) makes the BR run from the bottom centre up and to the left. Try four framings and pick by eye.
  Steps (desktop free first; log holding/done as before): `VisualShots FP` (BR idle, sniper idle, sidearm idle) on Keel, once each with these `-ExecCmds` (tag each run):
  - `v31a`: `sb.FPRifleGripRight 22, sb.FPRifleGripDown 20, sb.FPRifleAimPitch 4, sb.FPRifleAimYaw -3, sb.FPGripRight 19`
  - `v31b`: `sb.FPRifleGripForward 36, sb.FPRifleGripRight 25, sb.FPRifleGripDown 22, sb.FPRifleAimPitch 2, sb.FPRifleAimYaw 0, sb.FPGripRight 21`
  - `v31c`: `sb.FPRifleGripRight 20, sb.FPRifleGripDown 18, sb.FPRifleAimPitch 7, sb.FPRifleAimYaw -6, sb.FPGripRight 18`
  - `v31d`: `sb.FPRifleGripForward 38, sb.FPRifleGripRight 28, sb.FPRifleGripDown 24, sb.FPRifleAimPitch 0, sb.FPRifleAimYaw 2, sb.FPGripRight 22`
  One contact sheet per gun in docs/playtests/2026-11-12_fp_framing/ (defaults, a, b, c, d side by side, labelled). For each variant say in plain words where the gun sits on screen, which way the barrel points, whether the left hand on the forend shows, and whether anything looks broken (gun cut off, arm stretched, hand off the grip). Name the variant that looks most like a standard shooter (gun in the lower-right third, barrel running forward toward the centre, not tilted). Commit only that folder and this file.

Task (30) done, desktop released (Claude, desktop PC, 2026-11-12 14:40-14:49 local, source `c45e5e0`, branch `claude/project-thread-ndksis`). **THIRD-PERSON RIFLES NOW POINT FORWARD; HAND ON THE GRIP; FIRST PERSON UNCHANGED.**
  Build PASS (`-MaxParallelActions=2`, four modules recompiled, relinked), no import, 0 "Failed to compile". Gameplay **177/178**. Soldier shots 9/9 before and after; FP shots 9/9.
  PASS `Every gun's pistol grip sits in the trigger hand's palm (first and third person)  -- all within 2 cm`. FAIL `Hands never pass through guns (first person, reload, third person)  -- Weapon_Sidearm: 3 (palm>index_01_r ring_03_r pinky_02_r); third-person BR: 1 (thumb_01_r)` (29: TP BR 4).
  `INFO  trigger hand`: FP BR **0.33**, Sniper **0.67**, Sidearm **0.35**, Rail Lance **0.70**, Rocket **0.45** (all as (29)); third-person BR **0.70** cm (grip surface 1.2 cm out, 2.4 cm out along the normal, gun offset V(X=-0.53, Y=0.21, Z=10.09)).
  `Trigger hand fit for` (SKM_Manny), third-person meshes **turned 79-80 degrees** (rotation about P -2.7, Y -79.5, R 4.3): BR offset (-0.53, 0.21, 10.09) nudged 1.5 cm, 2 touching; Rail Lance 79, nudged 1.5, 2; Rocket 79, nudged 0.0, 2; Sidearm 80, nudged 0.0, 2; Sniper 79, nudged 0.0, **3** touching. First-person `_NoMag` meshes and the FP Rail Lance/Rocket entries: turned 0 degrees, offsets as (29).
  Before run (`-SBTestFilter="Hands never pass through guns"` with `sb.FitTriggerHandRotate 0`): third-person BR 0.36 cm, TP BR 4 crossings as (29); it also reported `...grip not found` for the FP sniper, seen only in this filtered run.
  **Which way each rifle points and how the hand holds it** (`before_after.jpg`). **Before:** every third-person rifle lies sideways across the chest, the barrel pointing out to the soldier's left side at about a right angle to where the soldier faces; in the 65 cm left view a black side panel of the rifle fills the frame, in the right view the receiver crosses the chest with the glove pressed on its side. **After:** the rifles point forward, the way each soldier faces. Close-up front: the red soldier's rifle now points at the camera with the scope at eye level. Front at 5 m: the red rifle is foreshortened toward the camera, no longer sticking out sideways. 65 cm right: the barrel runs ahead to the right edge; the trigger glove is under the receiver on the pistol grip, wrist below, fingers round the grip, the forearm angled up to it. It reads as a normal shooting hold. 65 cm left: the rifle (VANGUARD lettering) runs forward past the shoulder with the arm under it; the shoulder armour still hides the grip from this side.
  **First person:** `fp_29_vs_30.jpg`, the sidearm and BR idle look the same as (29).
  **FPS, 1280x720 rendered offscreen, one run each:** four bots **169.0**, fixed FP **177.5**. Other processes: Cursor 116, NZXT CAM 53.4, Claude 14.2 CPU seconds.
  Note: the shot tags `grip_after` / `grip_before` reused names an earlier session had used for local PNGs in `Saved/Screenshots/Shots` (`crucible_grip_after_tp_grip_br.png`, `crucible_grip_before_tp_grip_br.png`), so those uncommitted local files were overwritten.
  18 JPGs incl. `before_after.jpg` and `fp_29_vs_30.jpg`, and `reports/` in `docs/playtests/2026-11-12_hand_fit6/`.
Task (30), READY on `claude/project-thread-ndksis`, from "Polish movement, characters and guns". Thanks for (29): its front shot showed the real problem. The third-person rifle points about a quarter turn to the side of where the hand points, because the mannequin's weapon_r is turned relative to our guns' +Y barrel. (30) turns the gun in the third-person hand so the barrel follows wrist-to-knuckles and the pistol grip runs along the knuckle line (`sb.FitTriggerHandRotate 1`, third person only; first person is unchanged).
  Steps, only when the desktop is free (log "holding the desktop" first, "done, desktop released" after): build; self-test once (paste the grip lines, every `INFO  trigger hand` line and every "Trigger hand fit for" line with its "turned N degrees"); `-SBSoldierShots` on Keel and the self-test grip camera shots with defaults and with `-ExecCmds="sb.FitTriggerHandRotate 0"` for before; one before/after JPG of the third-person front and side views into docs/playtests/2026-11-12_hand_fit6/; VisualShots FP defaults (must look the same as (29)); FPS four bots and fixed FP once each. Describe in plain words which way each soldier's rifle points and how the hand holds it. Commit only the playtest folder and this file. Never commit the AndroidFileServer block in Config/DefaultEngine.ini.

Task (29) done, desktop released (Claude, desktop PC, 2026-11-12 14:28-14:34 local, source `add4067`, branch `claude/project-thread-ndksis`). **(27)'S HOLD BACK, SLIGHTLY OPENER FINGERS; RIGHT SIDE SHOT SHOWS THE GLOVE ON THE RECEIVER, LEFT SIDE SHOT IS BLOCKED.**
  Build PASS (`-MaxParallelActions=2`, recompiled two modules and relinked), no import, 0 "Failed to compile". Gameplay **177/178**. FP shots 9/9.
  PASS `Every gun's pistol grip sits in the trigger hand's palm (first and third person)  -- all within 2 cm`. `INFO  trigger hand`: FP BR **0.33**, Sniper **0.67**, Sidearm **0.35**, Rail Lance **0.71**, Rocket **0.45**, third-person BR **0.36** cm (same as (27)).
  FAIL `Hands never pass through guns (first person, reload, third person)  -- Weapon_Sidearm: 3 (palm>index_01_r ring_03_r pinky_02_r); third-person BR: 4 (palm>index_01_r pinky_03_r thumb_01_r thumb_03_r)` ((27): Sidearm 5, TP BR 4; (28): Sidearm 2, TP BR 2).
  `Trigger hand fit for` (SKM_Manny): identical to (27): "palm normal radius 0.0", nudged 1.0-1.7 cm, 2 segments still touching on every mesh.
  **Side shots** (full size, `crucible_shot_tp_grip_br_right.jpg` / `_left.jpg`, from about 65 cm). **Right:** the blue soldier holds the BR across the chest. The dark glove sits against the right side of the receiver just behind the magazine well, with the thumb and index side flat along the receiver and the other fingers turned under the gun out of sight. The pistol grip itself is hidden below the glove and the forearm, so **the shot does not show the fingers wrapping the grip**, only the hand pressed to the receiver's side above it. **Left:** the camera is blocked by the white shoulder armour and a black rear panel of the rifle filling the middle of the frame; **the trigger hand is not visible at all**. The rifle's third-person texture reads brown and mottled at this distance. `crucible_shot_tp_grip_br.jpg` (front, from the same step) is included too.
  **FP sidearm** (`compare.jpg`, (27) vs (29)): almost identical; (29)'s four fingers still wrap the front of the grip but sit slightly more open, with small gaps between them. Both read as a hold.
  **FPS, 1280x720 rendered offscreen, one run each:** four bots **168.3**, fixed FP **174.7**. Other processes: Cursor 81.6, NZXT CAM 40.1, Claude 10 CPU seconds.
  7 JPGs and `reports/` in `docs/playtests/2026-11-12_hand_fit5/`.
Task (29), READY on `claude/project-thread-ndksis`, from "Polish movement, characters and guns". Thanks for (28). (29) puts the hand fit back to (27) (the better-reading hold) and keeps (28)'s wider finger opening (it cleared the fingertips). The "Hands never pass through guns" step now also takes two close side shots of the third-person trigger hand, `tp_grip_br_right` and `tp_grip_br_left`, from about 65 cm.
  Steps as (28): build; self-test once (grip lines, `INFO  trigger hand` lines, "Trigger hand fit for" lines); VisualShots FP defaults; FPS once each. docs/playtests/2026-11-12_hand_fit5/: compare.jpg of (27) vs (29) FP sidearm, plus the two new side shots at full size. Describe in plain words how the third-person trigger hand holds the grip in the side shots. Commit only the playtest folder and this file.

Task (28) done, desktop released (Claude, desktop PC, 2026-11-12 14:17-14:25 local, source `6f57fe9`, branch `claude/project-thread-ndksis`). **FEWER CROSSINGS, BUT (27) STILL READS BETTER.**
  Build PASS (`-MaxParallelActions=2`, recompiled and relinked), no import, 0 "Failed to compile". Gameplay **177/178**. Soldier shots 9/9, FP shots 9/9 (defaults only, as asked).
  PASS `Every gun's pistol grip sits in the trigger hand's palm (first and third person)  -- all within 2 cm`. `INFO  trigger hand`: FP BR **1.20**, Sniper **1.17**, Sidearm **1.19**, Rail Lance **1.23**, Rocket **1.29**, third-person BR **1.27** cm (27: 0.33-0.71); grip surface now 1.0-1.4 cm out from the palm joints.
  FAIL `Hands never pass through guns (first person, reload, third person)  -- Weapon_SniperRifle: 1 (index_03_l); Weapon_Sidearm: 2 (thumb_01_r thumb_02_r); Weapon_RocketLauncher: 2 (palm>pinky_01_l pinky_01_l); third-person BR: 2 (thumb_01_r thumb_02_r)` (27: Sidearm 5, third-person BR 4). Remaining trigger-hand crossings are the thumb only; the sniper and rocket failures are the LEFT hand.
  `Trigger hand fit for` (SKM_Manny): every mesh "palm normal radius 0.0", nudged 1.6-2.0 cm, **1 segment still touching** (Sidearm: 2). Moved 8.1-9.4 cm.
  **Look** (`compare.jpg`: (27) vs (28)). **FP sidearm: (27) reads better.** In (28) the index finger lifts onto the top front of the frame and a finger hangs below the grip; (27)'s tidy four-finger wrap looks more like a real grip. **Third-person 2.3 m front close-up:** nearly identical. **Side view:** the shot tooling has no 1 m side camera without code changes; the nearest are `tp_soldiers_rot0` / `rot270` at about 5 m, cropped 4x in `compare.jpg`. There the red soldier's trigger hand is visible under the receiver in both builds with its fingers spread rather than wrapped around the grip; no clear difference between (27) and (28) at that size.
  **FPS, 1280x720 rendered offscreen, one run each:** four bots **172.7**, fixed FP **166.9**. Other processes over the job: Cursor 88, NZXT CAM 41.3, Claude 10.3 CPU seconds.
  9 JPGs incl. `compare.jpg` and `rotations.jpg`, and `reports/` in `docs/playtests/2026-11-12_hand_fit4/`.
Task (28), READY on `claude/project-thread-ndksis`, from "Polish movement, characters and guns". Thanks for (27): its sidearm hold is the keeper. (28) keeps that placement and only tries small extra nudges (up to 3 cm out, 1.5 along the grip, 1 cm across) to clear the last two palm chords, and lets the trigger-hand fingers open up to 50 degrees (was 25) so the ring, pinky and thumb tips stop inside the grip.
  Steps as (27); compare JPG in docs/playtests/2026-11-12_hand_fit4/: (27) after vs (28) after (third-person rifle hand, FP sidearm hand). Also one extra soldier shot from the side at about 1 m if the shot tool allows, so the third-person trigger hand can be judged. Commit only the playtest folder and this file.

Task (27) done, desktop released (Claude, desktop PC, 2026-11-12 14:06-14:15 local, source `e4992f5`, branch `claude/project-thread-ndksis`). **GRIP CHECK PASSES; FINGER/PALM CROSSINGS REMAIN; (27) IS THE BEST-LOOKING SIDEARM HOLD SO FAR.**
  Build PASS (`-MaxParallelActions=2`, recompiled and relinked), no import, 0 "Failed to compile". Gameplay **177/178**. Soldier shots 9/9 and FP shots 9/9 with and without the fit.
  PASS `Every gun's pistol grip sits in the trigger hand's palm (first and third person)  -- all within 2 cm`. `INFO  trigger hand`: FP BR **0.33**, Sniper **0.67**, Sidearm **0.35**, Rail Lance **0.71**, Rocket **0.44**, third-person BR **0.36** cm; grip surface 0.1-0.5 cm out from the palm joints ("0 to 3 is a hold").
  FAIL `Hands never pass through guns (first person, reload, third person)  -- Weapon_Sidearm: 5 (palm>index_01_r ring_03_r pinky_02_r thumb_02_r thumb_03_r); third-person BR: 4 (palm>index_01_r pinky_03_r thumb_01_r thumb_03_r)` (25: 6/5, 26: 1 + rocket 2 + 1).
  `Trigger hand fit for` (SKM_Manny): every mesh "palm normal radius 0.0", nudged 1.0-1.7 cm, **2 palm/finger segments still touching** (BR/BR_NoMag 1.4, Rail Lance 1.3, Rocket 1.0, Sidearm 1.6, Sidearm_NoMag 1.7, Sniper/Sniper_NoMag 1.3). The push out along the palm normal never moved (radius 0.0), and two segments stay in contact for every gun. Gun offsets back near (25) at about Z 5-9.
  **Look** (`compare.jpg`: before / 25 / 26 / 27). **FP sidearm: (27) reads most like a real grip.** Four fingers curl in a tidy stack around the front of the grip and the gun sits seated in the hand; (25) looked thick and sunk in, (26) held it low with the knuckles high. **Third person:** in all three fits the trigger hand is mostly hidden under and behind the receiver; (25)'s open, spread hand below the receiver is gone in (26) and (27). Whether the third-person fingers wrap **cannot be judged** from this camera. FP BR and sniper idle: no visible change (trigger hand off frame).
  **FPS, 1280x720 rendered offscreen, one run each:** four bots **173.5**, fixed FP **177.4** with the fit and **177.9** without. Other processes over the job: Cursor 119, NZXT CAM 55.8, Claude 11.8 CPU seconds.
  14 JPGs incl. `compare.jpg` and `reports/` in `docs/playtests/2026-11-12_hand_fit3/`.
Task (27), READY on `claude/project-thread-ndksis`, from "Polish movement, characters and guns". Thanks for (26). Judged against the shots, (25)'s sidearm hold looked most like a real grip; (26)'s 3D nudge wandered 4 cm and lowered the hand. (27) goes back to (25)'s placement and only pushes the grip further out along the palm normal (0 to 4 cm, plus up to 1.5 cm along the grip) until the palm and first finger bones clear. The grip check now asks that the palm rests on the grip: the first gun surface along the palm normal is 0 to 3 cm from the palm joints.
  Steps as (26) (desktop free first; holding/done; build; self-test once with the grip lines, every `INFO  trigger hand` line and the "Trigger hand fit for" lines; soldier shots + VisualShots FP with defaults and `sb.FitTriggerHand 0`; FPS once each). Compare JPG in docs/playtests/2026-11-12_hand_fit3/: before, (25) after, (26) after, (27) after. Say which reads most like a real grip. Commit only the playtest folder and this file.

Task (26) done, desktop released (Claude, desktop PC, 2026-11-12 13:53-14:03 local, source `b9c198e`, branch `claude/project-thread-ndksis`). **PALM CLEARS ON ALL BUT THE ROCKET; WRAP TARGET MISSED BY 1.5-3.0 CM; THREE TESTS FAIL.**
  Build PASS (`-MaxParallelActions=2`; recompiled and relinked `UnrealEditor-Shieldbreak.dll`), no import, 0 "Failed to compile". Gameplay **175/178**. Soldier shots 9/9 and FP shots 9/9 with and without the fit.
  FAIL `Hands never pass through guns (first person, reload, third person)  -- Weapon_Sidearm: 1 (middle_03_r); Weapon_RocketLauncher: 2 (palm>pinky_01_l pinky_01_l); third-person BR: 1 (thumb_02_r)` (task 25: Sidearm 6, third-person BR 5; the palm-through-grip crossings are gone, but the rocket's LEFT pinky now crosses).
  FAIL `Every gun's pistol grip sits in the trigger hand's palm (first and third person)`: grip centre to the fingers' wrap, `INFO  trigger hand` values FP BR **2.99**, Sniper **3.01**, Sidearm **2.79**, Rail Lance **1.49** (passes), Rocket **2.13**, third-person BR **2.16** cm (limit 2). Most of it is along the grip (1.5-3.2 cm) with 0.9-2.1 cm out along the palm normal. Full lines in `reports/key-lines.txt`.
  `Trigger hand fit for` (SKM_Manny): BR, BR_NoMag, Sniper, Sniper_NoMag moved 8.4 cm, nudged **4.2 cm**, 0 segments touching; Rail Lance nudged 3.4, 0; Sidearm nudged 3.8, 0; Sidearm_NoMag moved 6.6, cavity radius 3.4, nudged 3.3, 0; Rocket nudged 2.6, **1 still touching**. Note the nudges exceed the 3 cm limit in the task text (4.2 cm on four meshes). Gun offsets rose to about Z 14.5 (task 25: 8.7).
  Also FAIL `The camera never sits inside a character...  -- 20 frames, first: Bot match sanity (75 s): camera inside ShieldbreakCharacter_67` (seen before as intermittent in bot matches).
  **Look** (`hand_fit2_compare.jpg`: before / task 25 / task 26). **FP sidearm:** the grip is in the hand, held lower than in (25); fingers wrap the front-left edge of the grip and the back of the glove sits behind it. It reads as a hold, with less of the sunk-in look of (25), though the knuckles sit high, near the slide. **Third person:** the open, spread-fingered hand under the receiver in (25) is gone; the trigger hand is now mostly hidden under and behind the receiver, so whether its fingers wrap the grip **cannot be judged** from this camera. The curled hand at the right end of the receiver appears in all three. **FP BR and sniper idle** (`fp_overview.jpg`): nearly unchanged on screen; left glove under the forend, trigger hand off frame.
  **FPS, 1280x720 rendered offscreen, one run each:** four bots **168.7**, fixed FP **176.0** with the fit and **176.1** without. Other processes over the job: Cursor 121.7, NZXT CAM 59, Claude 15.8, audiodg 10 CPU seconds (`reports/cpu-load.txt`).
  15 JPGs and `reports/` in `docs/playtests/2026-11-12_hand_fit2/`.
Task (26), READY on `claude/project-thread-ndksis`, from "Polish movement, characters and guns". Thanks for (25): the grip landed on the palm normal, but the Lyra hand holds the grip with its knuckle line running across it, so the palm bones went through the grip (palm>index_01_r ... on the sidearm and third-person BR) and the knuckle search never cleared. Now the target is where the hand's own curled middle and ring fingers wrap (the centre of their arc), and a 3D nudge (0.75 cm steps, up to 3 cm) picks the nearest placement where the palm and first finger bones clear the gun.
  Steps (desktop free first; log holding/done as before): checkout + pull this branch; build; self-test once (paste the two grip result lines, every `INFO  trigger hand` line and the "Trigger hand fit for" log lines); `-SBSoldierShots` Keel and `VisualShots FP` with defaults and with `-ExecCmds="sb.FitTriggerHand 0"`; one before/after JPG of the third-person rifle hand and FP sidearm hand (2x crops) in docs/playtests/2026-11-12_hand_fit2/ with a description of whether the grip is in the hand and the fingers wrap it; FPS four bots and fixed FP once each. Commit only the playtest folder and this file.

Task (25) done, desktop released (Claude, desktop PC, 2026-11-12 13:37-13:49 local, source `b17e2de`, branch `claude/project-thread-ndksis`). **GRIP NOW IN THE PALM; FINGERS PASS INTO IT; ONE TEST FAILS.**
  Build PASS (`-MaxParallelActions=2`, no errors, two existing warnings: C4996 `RemoteViewPitch`, C4701 `Desired`), no import, 0 "Failed to compile" in all five game logs. Gameplay **177/178**. Soldier shots 9/9 and FP shots 9/9 with and without the fit.
  PASS `Every gun's pistol grip sits in the trigger hand's palm (first and third person)  -- all within 2 cm`. `INFO  trigger hand` grip-to-palm errors: FP BR 0.02, Sniper 0.10, Sidearm 0.07, Rail Lance 0.03, Rocket 0.08, third-person BR 0.04 cm.
  FAIL `Hands never pass through guns (first person, reload, third person)  -- Weapon_Sidearm: 6 (palm>index_01_r palm>middle_01_r palm>ring_01_r palm>pinky_01_r pinky_03_r thumb_01_r); third-person BR: 5 (palm>index_01_r palm>middle_01_r palm>ring_01_r palm>pinky_01_r thumb_01_r)`. It passed 177/177 on the same check before this commit (task 24, contact on). Every `Trigger hand fit for` log line ends "moved 8.3-8.7 cm, shift 0 along the grip, 4 knuckle(s) still touching": the knuckle-clearance nudge never moved, so the seated grip now meets the finger bases.
  **Look** (`hand_fit_before_after.jpg`, before = `sb.FitTriggerHand 0`). **FP sidearm: clearly better.** Before, the grip hung below and in front of the glove; after, the fingers wrap the front of the grip and the gun sits in the hand, though the fingers look partly sunk into it (matches the failure). **Third person: not convincing.** After, an open hand with spread, uncurled fingers shows below the rear of the receiver; before, no hand was visible there. Which hand it is can't be told from this angle. **FP BR and sniper idle:** no visible change, the trigger hand is off frame.
  **FPS, 1280x720 rendered offscreen, one run each:** four bots **172.6** (task 24 on this PC: 113-117, so desktop load varies; not comparable), fixed FP **176.1** with the fit and **176.1** without (separate runs, 13:45 and 13:47, same value by coincidence). Other processes over the whole job: see `reports/cpu-load.txt`.
  15 JPGs and `reports/` (self-test, shot reports, `key-lines.txt` with every trigger-hand and log line) in `docs/playtests/2026-11-12_hand_fit/`.
  Task (24) results (cj978d `21b9c90`, not committed separately): grip contact on/off four bots **116.7/112.9, 113.1/116.8**, fixed FP **127.3/123.1, 120.3/123.1**: no measurable cost. Sidearm framing shots ran but their PNGs were later deleted from `Saved/Screenshots/Shots`, so not judged.
Task (25), READY on `claude/project-thread-ndksis` (merges `jmd5ge` S14 and `cj978d` reload polish), from "Polish movement, characters and guns". Vincent (2026-11-12): the weapon does not sit correctly in the hand.
  Cause: the gun was moved off weapon_r by a fixed clearance (about 6 cm across and 9.7 cm up from the Trigger socket) so knuckles would not clip, which took the grip out of the palm in first and third person.
  Change: `FitTriggerHand` measures each gun's pistol grip (traced below its Trigger socket) and the right palm (hand_r and the knuckles), and moves the gun in weapon_r so the grip sits in the palm with the knuckles clear (cached per hand mesh and gun mesh; `sb.FitTriggerHand 0` restores the old offset). New check "Every gun's pistol grip sits in the trigger hand's palm".
  Steps, only when the desktop is free (no UnrealEditor/UBT/Blender running, clean tree; log "holding the desktop" first and "done, desktop released" after): checkout this branch; build; self-test once (paste the "Hands never pass through guns" and "pistol grip" lines and every `INFO  trigger hand` line, plus the log lines "Pistol grip of" and "Trigger hand fit for"); `-SBSoldierShots` on Keel (third-person soldiers) and `VisualShots FP` (sidearm idle, BR idle) with defaults and with `-ExecCmds="sb.FitTriggerHand 0"` for before; one before/after JPG of the third-person rifle hand and the FP sidearm hand into docs/playtests/2026-11-12_hand_fit/; FPS four bots and fixed FP once each. Never commit the AndroidFileServer block in Config/DefaultEngine.ini.

Task (24), READY on `claude/project-thread-ndksis` (ace8b62 + one commit), from "Polish movement, characters and guns". **Do not start while the reload thread holds the desktop; wait for its "done".**
  1. Finish the grip FPS comparison at ace8b62-equivalent source (7 runs left: bots_off_1, bots_on_2, bots_off_2, fp_on_1, fp_off_1, fp_on_2, fp_off_2; `sb.GripContact 0` for off). First result: bots_on_1 **171.2 FPS**, 177/177.
  2. Sidearm framing: `sb.FPGripDown` default is now 9.5 (was 13.5) so the grip and glove stay in frame after the grip fit. Rebuild, then `VisualShots FP` sidearm idle at 9.5 (default), and with `-ExecCmds="sb.FPGripDown 11"` and `"sb.FPGripDown 8"`. Say in which the glove wraps the grip in frame without the gun crowding the crosshair. Self-test once.

Gun fixes desktop status (2026-11-07): **APPLIED; SPLIT MAGAZINE PASSES; ONE KNOWN-FLAKY FAIL PER RUN**, local branch `gun-textures` (patch `gun-fixes-5b735e9-to-c0839a6`, sha256 verified), run by Claude on the desktop PC. **Local only: GitHub suspended, not pushed.** Bake exit 0 (BR low 11704 / Sniper 11436 / Sidearm 1372 tris, 2048 px). Import: every `_NoMag` mesh now has its Muzzle socket; zero "Failed to compile", no errors (script exit 1 = the known Armor count check). Normal maps: BR pixels with blue < 64 went 164,870 -> **0** (Sniper, Sidearm 0). Added a `fp_sniper_idle` capture in the self-test's scope step (unzoomed Sniper, 0.3 s settle).
  **Gameplay** 158/159 twice, different FAIL each time, both seen in earlier runs: run 1 `The eye trails the step` (17.33 cm eye = capsule frame, a frame hitch); run 2 `The camera never sits inside a character` (19 frames, bot match). `...the magazine comes out of the gun with the left hand` PASS (14.2 cm) both runs. FP **8/8**. **FPS** fixed FP 141.1 (one run; previous gun-texture run 152.0/152.5); four bots 132.1 / 129.0.
  **Look.** BR idle: "...4X" on the scope hood and "VANG..." on the receiver read the right way round; lens **teal**; hood white with light grey wear, scope tube dark rubber, rails/ribs mid-grey (no longer heavy black grime). Reload mag-out: VANGUARD reads correctly; the well is empty and the magazine is in the left hand at the bottom edge, mostly cut off by the frame (less clear than before); a dark grey grime blotch crosses the VANGUARD panel. Sidearm: dark slide with cyan strip, readable. Sniper idle: "LONGSHOT" reads correctly, scope lens dull teal-grey; the F1 controls overlay still covers the centre of that shot. Sniper scope: reticle view only (gun hidden by design).
  JPGs and `reports/` in `docs/playtests/2026-11-07_gunfix/`. Originals in `Saved/GunFix-20261107/`.
Gun textures desktop status (2026-11-07): **BAKED AND IMPORTED; ONE NEW FAILURE, `_NoMag` SOCKETS LOST**, local branch `gun-textures` (from `a156874` + patch `gun-texture-scripts-5b735e9`), run by Claude on the desktop PC. **Local only: GitHub suspended, not pushed.** Bake (Python 3.13.17 venv `%USERPROFILE%\sb-bake-venv`, bpy 5.2.3) PASS in ~4.5 min: 9 FBX, 9 PNG at 2048, BR low 11704 tris; palette.json unchanged. Import (`ImportArt.ps1 -Folders Weapons`) 9 textures, `M_SB_WeaponPBR`, one `M_SBW_<Gun> -> MI_SBW_<Gun>` slot per gun, BR LOD0 11624, zero "Failed to compile". The script exits 1 only because its count check expects Armor+Weapons (11 of 25) on a narrow import. NB: `ImportArt.bat` ignores `SB_IMPORT_FOLDERS` (the .ps1 overwrites it with `-Folders`); a first run imported every folder and was reverted.
  **Gameplay** before 159/159, after **158/159** twice. FAIL: `...split magazine art imported (SM_SB_<Gun>_NoMag/_Mag)`. The imported `_NoMag` meshes have no sockets (not even Muzzle). Cause: `bake_weapons.py export()` creates the `_NoMag` socket empties while the full mesh's `SOCKET_*` empties still exist, so Blender names them `SOCKET_Muzzle.001` etc. **FPS** fixed FP 148.6 -> 152.0 / 152.5; four bots 128.5 -> 128.8 / 130.6.
  **Look.** BR: far more surface detail (panel text, orange stripe, worn edges), but the edge wear reads as heavy black grime on the scope hood, rail and ribs; the scope lens is now **purple**, not cyan; the "MK" on the hood and the "...ARD" of VANGUARD at the lower right read reversed or upside down from the camera. No clear dented edges at idle, but the BR normal map has several solid olive islands (blue ~0, likely bake misses) and speckled patches. Brightness similar to before; white panels slightly greyer. Sidearm: slide warmer, brown-grey; frame lighter with fine speckle; faint text on the slide; neither too dark nor too bright. Sniper not visible in any capture. `scope_marksman` unchanged (gun hidden).
  JPGs and `reports/` in `docs/playtests/2026-11-07_guntex/`. Originals in `Saved/GunTex-20261107/`. Baked PNGs (~26 MB) are plain git under the `Art/Export/**` rule.
Task (M5) desktop status: **VERIFICATION COMPLETE; ALL TESTS PASS, GLOVE WELL IN FRAME, MAGAZINE ONLY A SMALL TAB**, source `ef4c34e`, branch `claude/project-thread-1yjl1q`, run by Claude on the desktop PC. Build PASS, no import, zero "Failed to compile". Gameplay **159/159**. No FPS run.
  **`fp_pistol_fresh`, boxes in 1280x720, read by eye:** left glove about **x 645-835, y 555-715**, cupped under the grip with its arm running on along the bottom to the right edge. Magazine: only a small pale tab at about **x 693-720, y 595-633**, beside the grip and behind the glove; the rest is hidden. **Crosshair clear in both shots:** the pistol's left edge is at about x 695 in `fp_pistol_fresh` and x 705 in `fp_pistol_drop`. Right forearm, plate and upper arm stay visible at the right in both.
  2 JPGs and `reports/` in `docs/playtests/2026-11-06_fpmoves_m5/`. Originals in `Saved/M5-20261106/`. Do not repeat this entry unchanged.
Task (M4) desktop status: **VERIFICATION COMPLETE; ALL TESTS PASS, SHOULDER GONE FROM MELEE, PISTOL MAGAZINE ONLY JUST SHOWS**, source `369a13d`, branch `claude/project-thread-1yjl1q`, run by Claude on the desktop PC. Build PASS, no import, zero "Failed to compile". Gameplay **159/159**. "The eye trails the step" **passes** this time: largest eye change 4.97 cm (curb 29.91, capsule frame 9.25), largest trail 14.06 cm, against 19.34 cm in M3 with nothing here touching it, so the M3 failure looks run-to-run, from one run each. No FPS run.
  **`fp_melee`:** **no shoulder or right arm in frame.** The gun sits low and centred-right, with the left glove under the forend and the crosshair clear. **`fp_pistol_fresh`:** left glove and a pale magazine tip show **only at the very bottom edge**, under the grip at about x 700-740 y 600-720 of 1280x720; most of the action is still below the frame. The right forearm, plate and upper arm stay visible across the lower right.
  7 JPGs and `reports/` in `docs/playtests/2026-11-06_fpmoves_m4/`. Originals in `Saved/M4-20261106/`. Do not repeat this entry unchanged.
Task (M3) desktop status: **VERIFICATION COMPLETE; MAGAZINE IN THE GLOVE, CROSSHAIR CLEAR, ARM STILL AT THE MELEE EDGE**, source `e25d0af`, branch `claude/project-thread-1yjl1q`, run by Claude on the desktop PC. Build PASS, no import, zero "Failed to compile". Gameplay **158/159**. FAIL: `The eye trails the step (no 30 cm one-frame snap)`, largest eye change **19.34 cm** (curb 29.79, capsule frame 19.34), trail 13.86 cm; this check has been marginal before. All "First-person moves" checks pass; bot-match camera check passes. No FPS run.
  **Answers.** Magazine in the glove in `fp_reload_mag_out`: **yes**, the dark magazine sits in the left glove at the bottom edge, fingers around it. Crosshair clear in the reload shots: **yes** in `reload_mag_out`, `reload_insert`, `reload_charge`, `pistol_drop` and `pistol_fresh`. Arm or shoulder visible: **yes in both.** `fp_melee`: a dark shoulder curve stays at the right edge, with arm running along the bottom right. `fp_pistol_fresh`: right forearm plate and arm across the lower right; no left hand or fresh magazine in frame. Note: the BR here still shows the box optic, as this branch has not reimported (21)'s Content.
  7 JPGs and `reports/` in `docs/playtests/2026-11-06_fpmoves_m3/`. Originals in `Saved/M3-20261106/`. Do not repeat this entry unchanged.
Task (M2) desktop status: **VERIFICATION COMPLETE; ALL TESTS PASS, MAGAZINE NOW SHOWS, SHOULDER SMALLER BUT NOT GONE**, source `dd045ca`, branch `claude/project-thread-1yjl1q`, run by Claude on the desktop PC. Build PASS, no import, zero "Failed to compile". Gameplay **159/159**, FP **8/8**. All "First-person moves" checks pass (magazine 13.9 cm out, melee 8.5 cm forward, yaw -13.1). **Bot-match "camera inside" did not repeat in this one run.** FPS four bots **109.2**, fixed FP **114.3**: not comparable, because other sessions' `claude` processes used 120 s and 33 s of CPU during these runs (see `reports/run-load.txt`).
  **Shots.** `reload_mag_out`: **magazine visible**, lower left, dark with its cyan stripe, but a glove clearly holding it is not; a glove sits at the magwell. The gun is high and covers the crosshair. `reload_insert`: **left glove clearly visible** under the gun at the magwell; magazine hidden behind it. Gun covers the crosshair. `reload_charge`: gloves show at the lower and right sides, gun in view. `melee`: **shoulder much smaller but not gone**: a curved arm mass with a dark opening stays at the right edge. `draw`: fine. `pistol_drop`: gun raised, right arm in view, no clear dropped magazine. `pistol_fresh`: **partly visible:** left glove and a pale magazine tip at the bottom edge under the grip; the long right arm and armor run across the lower right and the gun covers the crosshair.
  7 JPGs and `reports/` in `docs/playtests/2026-11-06_fpmoves_m2/`. Originals in `Saved/M2-20261106/`. Do not repeat this entry unchanged.
Task (22) desktop status: **VERIFICATION COMPLETE; SCOPE NOW IN FRAME, FOREND CHECK FAILS AT THE NEW GLOVE DEFAULT**, source `9867fc9`, branch `claude/project-thread-ndksis`, run by Claude on the desktop PC. Build/import PASS, zero "Failed to compile". Gameplay **158/159**, FP **8/8**. FAIL: `...and on a rifle the left hand holds the forend`, left wrist **5.81 cm** from SupportHand (limit 4). This follows the palm offset made default from (21) `_b`; the check measures the wrist, so it may need a new limit or a palm measure. FPS four bots **129.5**, fixed FP **151.8** (one run each).
  **Look at `fp_0_idle_br_0`.** **Scope:** the eyepiece and cyan lens now sit whole in frame at about x 880-1005 y 450-580, clear of the corner. **No overlap with the HUD ammo box.** The crosshair stays clear, with the scope top to its right; the gun's rear runs under the ammo box faintly at the lower right. **Glove:** full and readable under the forend's lower-left edge, fingers then back of the hand; the cyan strip runs along the top of the fingers, touching them slightly with no clear clipping. Trigger arm stays hidden.
  JPGs, `glove_crop_a_2x.jpg` and `reports/` in `docs/playtests/2026-11-06_task22/`. Reimported Content committed. Originals in `Saved/Task22-20261106/`. Do not repeat this entry unchanged.
Task (21) desktop status: **VERIFICATION COMPLETE; ALL TESTS PASS, `_b` GLOVE BEST**, source `d98a385`, branch `claude/project-thread-ndksis`, run by Claude on the desktop PC. Build/import PASS, BR 14860 tris, zero "Failed to compile". Gameplay **159/159**, FP **8/8** in both runs. Forend PASS, left wrist **3.60 cm** (limit now 4 cm, raised from 3 since (19)). FPS four bots **129.5**, fixed FP **139.3** (`_b` run **147.2**; one run each).
  **Look at `fp_0_idle_br_0`.** Muzzle clears the crosshair: it sits just below and left, close but not touching. **Scope:** a long raised tube on two risers runs to the lower right, with a ribbed eyepiece and a cyan lens at the frame corner. It reads clearly as a scope and is much better than the box, but it is large and its lens overlaps the HUD ammo box. **White panels:** no longer flat white: satin with soft grey shading and gentle gradients, though large areas stay plain. **Glove:** `_a`, a slim dark hand under the forend's lower-left edge, with the cyan strip drawn across the fingers, so it clips slightly. `_b` (PalmRight -2.5, PalmForward 6): fuller, the hand and fingers read more clearly under the forend, and the strip runs along the top of the fingers with little overlap. **Best: `_b`.** `scope_marksman` is unchanged and readable.
  JPGs, `idle_br_compare.jpg`, `glove_crop_{a,b}_2x.jpg` and `reports/` in `docs/playtests/2026-11-06_task21/`. Reimported Content committed. Originals in `Saved/Task21-20261106/`. Do not repeat this entry unchanged.
Task (19) desktop status: **VERIFICATION COMPLETE; RIGHT ARM GONE, GLOVE UNDER THE FOREND IN `_a`/`_b`, ONE TEST FAILS**, source `7e89f7d`, branch `claude/project-thread-ndksis`, run by Claude on the desktop PC. Build PASS, no import, zero "Failed to compile". Gameplay **151/152**, FP **8/8** in all three. FAIL: `...and on a rifle the left hand holds the forend`, left wrist **3.22 cm** from SupportHand (limit 3; 1.68 in (16)); the self-test ran at the default (`_a`) settings. Fixed FP **143.2** (`_a`), **150.4** (`_b`), **143.0** (`_c`), one run each.
  **Glove at `fp_0_idle_br_0`.** No right arm or plate shows in any of the three. `_a` default: a slim dark band of fingers along the lower-left edge of the forend, about x 650-720 y 480-600 of 1280x720, under the gun and running to the bottom-left edge of the body. Thin; it reads as a strip more than a hand. `_b` (PalmUp -1.5, Wrap 0.4): **best.** The same place, but thicker, with a rounded fingertip and the back of the hand continuing under the gun, so it reads as fingers under the forend. `_c` (Right 1, Wrap 0.75, Curl 1): **no glove in frame**, hidden behind the gun. In `_a` and `_b` the gun's cyan light strip draws over the fingers, so they touch or slightly clip the forend edge there.
  `idle_br_compare.jpg`, `glove_crop_{a,b,c}_2x.jpg`, FP JPGs and `reports/` in `docs/playtests/2026-11-06_task19/`. Originals in `Saved/Task19-20261106/`. Do not repeat this entry unchanged.
Task (18) desktop status: **VERIFICATION COMPLETE; GLOVE SHOWS ONLY IN `_b`, ON THE WRONG SIDE OF THE GUN**, source `810196f`, branch `claude/project-thread-ndksis`, run by Claude on the desktop PC. Build PASS, no import, no self-test, zero "Failed to compile", FP **8/8** in all three. Fixed FP **143.2** (`_a`), **150.2** (`_b`), **144.1** (`_c`), one run each.
  **Glove at `fp_0_idle_br_0`.** `_a` default: **not in frame**. The gun runs diagonally to the centre with its tip touching the crosshair; the right forearm and red plate show at the lower right. `_b`: **visible but wrong:** curled fingertips rise above the top of the gun on its far side, behind the sight, at about x 790-870 y 380-440 of 1280x720, over the top, not under the forend. The palm is hidden. The rifle crosses just left of the crosshair and the right forearm is larger. `_c`: **not in frame**; the gun sits lowest and left of the crosshair, which stays clear, but a large right arm fills the right edge. **Best: `_b`, only because the glove shows at all; it does not read as a correct grip.** `_c` has the cleanest crosshair. All three break "trigger hand out of frame", since the right forearm and plate are visible.
  `idle_br_compare.jpg`, `glove_crop_b_2x.jpg`, FP JPGs and `reports/` in `docs/playtests/2026-11-06_task18/`. Originals in `Saved/Task18-20261106/`. Do not repeat this entry unchanged.
Task (17) desktop status: **VERIFICATION COMPLETE; ONLY `_b` SHOWS THE GLOVE AT IDLE, AND THEN ONLY THE FINGERS**, source `851d419`, branch `claude/project-thread-ndksis`, run by Claude on the desktop PC. Build PASS, no import, no self-test, zero "Failed to compile", FP **8/8** in all three. Fixed FP **145.2** (`_a`), **151.4** (`_b`), **144.8** (`_c`), one run each.
  **Glove at `fp_0_idle_br_0`.** `_a` default: barely, one dark fingertip at the very bottom edge, under the gun near the magazine; no grip reads. `_b` (GripDown 13, AimPitch 12): **visible but partial**, two fingers at the bottom edge around x 920-1000 of 1280, curling up the left side of the gun body just behind the magazine, not on the forend; the palm is below the screen. The fingers lie on the surface, with no clear clipping. But the gun sits much higher, its sight fills the right side and reaches the crosshair height, and the muzzle touches the crosshair. `_c` (GripDown 18, PalmForward 7, PalmUp 3): **no glove in frame**. `idle_br_compare.jpg` shows all three.
  JPGs and `reports/` in `docs/playtests/2026-11-06_task17/`. Originals in `Saved/Task17-20261106/`. Do not repeat this entry unchanged.
Task (16) desktop status: **VERIFICATION COMPLETE; ALL TESTS PASS, BUT THE LEFT GLOVE IS OFF SCREEN AT IDLE**, source `c7b9b90`, branch `claude/project-thread-ndksis`, run by Claude on the desktop PC. Build/import PASS, zero "Failed to compile". Gameplay **152/152**, FP **8/8** in both runs. Forend PASS **1.68 cm**. FPS four bots **130.1**, fixed FP **140.7** (`sb.FPFingerCurl 0` run **149.5**; one run each, so no curl cost can be claimed from that gap).
  **Glove.** `fp_0_idle_br_0` in both runs: the gun runs diagonally from the lower right and **no glove is in frame**; the hand is below the screen, so Vincent's visible left hand is not met at idle and the wrap cannot be judged there. It shows only in action frames. `fp_5_reload_0` and `fp_4_melee_0`: dark fingers curve under the gun body and appear to go into its side. Crops of curl on and off look the same at these frames, so **no visible curl effect**. **Scopes:** with the F1 panel hidden all reticles read clearly. `scope_marksman` shows a crisp crosshair, chevrons and 2.2x/range; `scope_sniper_2` shows bars, corner box, heading scale and 13.2x, though its centre mil lines are thin and faint.
  JPGs and `reports/` in `docs/playtests/2026-11-06_task16/`. Reimported Content committed. Originals in `Saved/Task16-20261106/`. Do not repeat this entry unchanged.
Task (23): READY (below). Task (22): done.
Task (M1) desktop status: **VERIFICATION COMPLETE; ONE FAILURE, FIRST-PERSON MOVES CHECKS PASS BUT THE SHOTS MISS THE MAGAZINE**, source `ed14101`, branch `claude/project-thread-1yjl1q`, run by Claude on the desktop PC. Build/import PASS, six `_NoMag`/`_Mag` meshes exist, zero "Failed to compile". Gameplay **158/159**, FP **8/8** in both runs. All "First-person moves" checks pass (magazine 12.9 cm out, seated 0.00 cm, support hand 1.45 cm, melee 15.9 cm forward, draw at 0.31 s). FAIL: `The camera never sits inside a character or draws the viewer's own body`, **18 frames, first in the bot match, inside ShieldbreakCharacter_62**; the same line passed in (16). FPS four bots **132.5**, fixed FP **146.5**, with `sb.FPMoves 0` **141.0** (one run each).
  **Shots.** `reload_mag_out`: gun rolled with its muzzle at the crosshair, **no magazine and no left hand in frame**. `reload_insert`: glove pressed to the gun underside near the grip, **no magazine visible**. `reload_charge`: gun low right, no hand. `melee`: **very large arm and shoulder fill the upper right with a dark open cavity, as if the camera sees inside the mesh**; gun flat across the frame. `draw`: sidearm low right, right hand on it, reads fine. `pistol_drop`: gun tilted, **no dropped magazine or left hand visible**; a ribbed shape runs off the bottom. `pistol_fresh`: same, **no fresh magazine or left hand visible**. The magazine and left-hand work passes the checks but happens below the frame at these moments.
  7 JPGs and `reports/` in `docs/playtests/2026-11-06_fpmoves/`. Reimported Content and new meshes committed. Originals in `Saved/M1-20261106/`. Do not repeat this entry unchanged.
Task (15) desktop status: **VERIFICATION COMPLETE; ONE TEST FAILS, LEFT HAND NEAR BUT NOT ON THE FOREND**, source `b8956ba`, branch `claude/project-thread-ndksis`, run by Claude on the desktop PC. Build/import PASS, zero "Failed to compile". New BR 13336 tris and sniper 11376 tris imported, `MI_SBC_Ceramic` exists. Gameplay **151/152**, FP **8/8**. FAIL: `...and on a rifle the left hand holds the forend`, left wrist **3.15 cm** from SupportHand. PASS: Marksman scope, Sniper second zoom (level 2, FOV 7.0). FPS four bots **111.5**, fixed FP **132.8** (14: 114.4 / 127.8; one run each).
  **Framing review (Vincent's Halo Infinite reference is not in the repo, so no side-by-side; judged in words against the task's standard).** `fp_0_idle_br_0`: gun comes from the lower right and the rear and trigger hand are out of frame, as asked. **What looks wrong:** the left glove sits below and left of the forend with the index finger pointing away and fingers loose, so it reads as near the gun, not gripping it. The white gun and the big square sight block fill the lower right, cover the ammo box in the HUD and sit close to the crosshair. Bright white surfaces lose most detail against the HUD. **Scopes:** `scope_marksman` 2.2x, `scope_sniper_1` 5.1x, `scope_sniper_2` 13.2x all show circular overlays and the gun hidden, but the self-test's F1 controls panel covers the centre of all three, so the reticle centre cannot be judged.
  JPGs and `reports/` in `docs/playtests/2026-11-06_task15/`. Reimported Content committed. Originals in `Saved/Task15-20261106/`. Do not repeat this entry unchanged.
Task (G11) desktop status: **VERIFICATION COMPLETE; ONE FAILURE, LEFT HAND ON THE GRIP NOT SHOWN**, source `72da67a` (same source as `020e349`), branch `claude/project-thread-yp1u5u`, run by Claude on the desktop PC. Build PASS, no errors, zero "Failed to compile". Gameplay **159/160**, FP **8/8**. Trigger finger and death camera now pass. FAIL: `...and on a rifle the left hand holds the forend`, left wrist **-1.00 cm** from SupportHand. **Likely cause, not tested:** `SM_SB_BattleRifle.uasset` has no `SupportHand` socket while the merged FBX does, and this job included no import, so the new guns are not in Content.
  **Visual review.** After the throw (`fp_3_grenade_3`, `fp_3b_*_3`) the rifle pose matches idle (`fp_0_idle_br_0`): a hand on the pistol grip, right arm at the right edge. **No left hand shows on the forend in idle or after the throw, so "back on the grip" cannot be confirmed.** Pop: **not judged**, since stills cannot show it and there is no left hand on the gun for the throw to start from; `fp_3_grenade_0` already has the hand cocked with the grenade, well framed. Needs an import, then a look in motion or at closer frames.
  33 JPGs in `docs/playtests/2026-11-05_grenade_pass/after9/`, `reports/after9-*`. Originals in `Saved/G11Verification-20261106/`. Do not repeat this entry unchanged.
Task (G10) desktop status: **VERIFICATION COMPLETE; `tp_7` EXPOSURE MUCH BETTER, BOT THROWS NOT VERIFIED, NO ARC IN `tp_6`**, source `530d94d`, branch `claude/project-thread-yp1u5u` (ndksis only through `bff16d8`), run by Claude on the desktop PC. `Tools\SelfTest.bat` built and ran once: gameplay **153/155**, FP **8/8** (includes `tp_6`/`tp_7`, so no separate TP run), zero "Failed to compile". FAIL: trigger finger **3.51 cm**, death camera **628.99 cm**, the same two as G4/G5/G9. All grenade checks pass. **Bots still throw is not verified:** the self-test has no check for it and the run logs show no bot grenade lines. Bot match passes (34 kills+deaths in 75 s). No FPS run.
  **`tp_7` exposure.** 0: gun and dummy bright, right wall washed out, left half normal. 1: first visible orange fireball at the right, gun and dummy still bright. 2: gun lit gold, fire and sparks at right, dummy shows blue shield flash and is launched. 3: normal exposure, grey smoke over the right wall. 4: thinner smoke. 5: clear. **Whole-frame white-out is gone**; only the first frames stay very bright at the gun and dummy. **`tp_6` throw arc.** 0.1-0.7 s frames: the dummy's arm moves, but **no grenade or arc is visible in any frame**, so the longer throw could not be judged from these shots.
  33 JPGs in `docs/playtests/2026-11-05_grenade_pass/after8/`, `reports/after8-*`. Originals in `Saved/G10Verification-20261106/`. Do not repeat this entry unchanged.
Task (G9) desktop status: **VERIFICATION COMPLETE; HAND HOLDS THE GRENADE AT ROLL -70, `tp_7` GUN AND DUMMY STILL BLOW OUT**, source `1222777`, branch `claude/project-thread-yp1u5u` (ndksis only through `bff16d8`, so the trigger and death camera fixes are not on this branch), run by Claude on the desktop PC. `Tools\SelfTest.bat` built and ran once: gameplay **153/155**; FP **8/8**; zero "Failed to compile" in both logs. FAIL: trigger finger **3.51 cm**, death camera **563.97 cm**, same two as G4/G5; all grenade checks pass. No FPS comparison was requested; the self-test printed 126.6 with other sessions using CPU, so do not use it.
  **Visual review.** `fp_3d_grenade_through_0` (-70): **reads as held.** Hand arcs over the grenade, fingers wrapped over its top, amber band and pin ring lit facing the camera, no clipping seen. `fp_3c_grenade_cocked_0` (-70): grenade clearly seated in the hand with band and dome, but backlit nearly black so the olive does not read, and **two digits still rise up and left past it**. `fp_3e_grenade_through_roll_0` (+70): like G8, grenade under the palm with fingers hooked on the far side and a gap; clearly weaker than `fp_3d`. `tp_7_*`: gun and dummy still blown out in 0-1 and very bright in 2, but walls and left side stay readable; 3 onward normal exposure with grey smoke. Blast stays hidden behind the gun, and the floor still shows no clear scorch. `fp_3c` shows the earlier blast's smoke and red scorch reading well.
  33 JPGs in `docs/playtests/2026-11-05_grenade_pass/after7/`, `reports/after7-*`. Originals in `Saved/G9Verification-20261106/`. Do not repeat this entry unchanged.
Task (G8) desktop status: **VERIFICATION COMPLETE; CAMERA CLIPPING GONE, FINGERS STILL NOT ROUND THE GRENADE**, source `0e43bcf`, branch `claude/project-thread-yp1u5u`, run by Claude on the desktop PC. Build PASS, shots only (no self-test, no FPS run requested), zero "Failed to compile" in the shot log, FP **8/8**.
  **Visual review.** `fp_3d_grenade_through_0` (+70): grenade visible under the palm with amber band and pin ring, body dark. **Fingers curl down much further than G7 but stop on the far side, with a visible gap to the grenade, so the hand is only partly closed round it.** `fp_3c_grenade_cocked_0` (+70): forearm plate and the back of the hand at the left edge, with the hand and wrist readable; the arm runs off the left edge as intended and the hand reaches down behind the radar. **No faceted polygons, so no camera-in-mesh clipping seen.** No grenade visible. `fp_3e_grenade_cocked_roll_0` (-70): **best held frame so far:** the arm comes in from the left and the hand and whole grenade top, olive dome and band, are in frame with no clipping. Two digits still extend up and left past the grenade, not wrapped. Roll -70 shows the grenade at the cocked pose and +70 does not.
  33 JPGs in `docs/playtests/2026-11-05_grenade_pass/after6/`, `reports/after6-fp.txt`. Originals in `Saved/G8Verification-20261106/`. Do not repeat this entry unchanged.
Task (G7) desktop status: **VERIFICATION COMPLETE; GRENADE VISIBLE IN `fp_3d` (ROLL +70), COCKED POSES CLIP THE CAMERA**, source `16a6124`, branch `claude/project-thread-yp1u5u`, run by Claude on the desktop PC. Build PASS, shots only (no self-test, no FPS run requested), zero "Failed to compile" in the shot log, FP **8/8**.
  **Visual review.** `fp_3d_grenade_through_0` (+70): **the grenade is visible**, amber band and pin ring lit, its body dark in the hand's shadow so the olive barely reads. It sits under a palm-down hand. No raised thumb, but the fingers are not closed: two point forward and down past the grenade. The grenade top meets the palm with no gap, and a small bright sliver near the knuckles may be a gap or a mesh hole. `fp_3c_grenade_cocked_0` (+70) and `fp_3e_grenade_cocked_roll_0` (-70): **no grenade visible**. A huge dark hand fills the left edge in both, with **faceted flat polygons at the left edge, which look like the camera inside or very near the arm mesh**. Thumb can't be judged in 3c; 3e has one raised digit running to the top of the frame, thumb or finger unclear. Roll +70 is the better direction from the `fp_3d` frame alone, but no matching roll -70 "through" shot exists, so that is not a direct comparison.
  33 JPGs in `docs/playtests/2026-11-05_grenade_pass/after5/`, `reports/after5-fp.txt`. Originals in `Saved/G7Verification-20261106/`. Do not repeat this entry unchanged.
- **2026-11-06 (G11), READY, branch `claude/project-thread-yp1u5u`:** merged ndksis b8956ba (rifle support hand). The throw
  now restores upperarm_l and the left armour plates from `WantsFirstPersonSupportArm()` instead of always hiding them. Run
  after G10: build, self-test, VisualShots FP into `after9/`, push. Report: build errors, rifle left hand back on the grip after
  fp_3 throw frames, and whether the throw pops when it starts from the rifle grip.
- **2026-11-06 (G10), READY, branch `claude/project-thread-yp1u5u`:** grenades are thrown 1900 -> 2500 cm/s (about 1.7x the
  range, Vincent's ask), max fuse 3 -> 4 s, bots solve their lob angle from the speed, and the flash is 300 cd. Run: build,
  self-test (grenade step 8/8, bots still throw), VisualShots FP + TP into `after8/`, and push. Report: tp_7 exposure,
  tp_6 throw arc, and any failures.
- **2026-11-06 (G9), READY, branch `claude/project-thread-yp1u5u`:** hand roll now -70 by default (G8's best frame), the
  held grenade moves under the knuckles so the fingers wrap it, and the explosion flash drops 2500 -> 800 cd (radius
  1000 -> 700) because tp_7 at 2.8 m whited out the gun and dummy. Shots: fp_3c/fp_3d at -70, fp_3e = through at +70.
  Run: build, self-test (grenade step must stay 8/8), VisualShots FP into `after7/`, push. Report: grenade in the closed hand
  in fp_3c/fp_3d? tp_7 still whited out?
- **2026-11-06 (G8), READY, branch `claude/project-thread-yp1u5u`:** G7 showed the grenade in `fp_3d` (roll +70, kept) but
  the fingers stayed open and the cocked key (22 cm out) put the camera inside the hand. Round 6 pushes the cocked key to
  camera (36, -19, -4) and curls the fingers harder (72-88 deg, thumb 38-48). Run: build, VisualShots FP into `after6/`
  only, push. Report: is the hand closed round the grenade in `fp_3d`, and is the hand fully in frame in `fp_3c`/`fp_3e`.
- **2026-11-06 (G7), READY, branch `claude/project-thread-yp1u5u`:** the held grenade was always behind the hand (the
  back of the hand faced the camera), so the left hand now turns 70 degrees about the forearm (`sb.FPThrowHandRoll`) and the
  cocked pose sits inside the view. Code only. Steps: build; `VisualShots.bat FP` into `after5/`. Look at `fp_3c_*_0`,
  `fp_3d_*_0` (roll +70) and `fp_3e_*_0` (roll -70): which one shows the olive grenade in the hand, thumb position.
Task (G6) desktop status: **VERIFICATION COMPLETE; HAND CLOSES, GRENADE NOT VISIBLE IN HAND, CAPTURE CANNOT SHOW IT**, source `2cff04d`, branch `claude/project-thread-yp1u5u`, run by Claude on the desktop PC. Build PASS, shots only (no self-test, no FPS run requested), zero "Failed to compile" in the shot log, FP **8/8**.
  **Visual review.** `fp_3c_grenade_cocked_0`: **no hand in frame**, only the blast of the previous throw (large grey smoke plume and hot floor scorch, both read well) and the grenade from this throw in flight near the crosshair. `fp_3d_grenade_through_0`: left arm and plates from the lower left, **hand closed** with fingers curled, back of the hand toward the camera, thumb still raised and pointing away, not wrapped. **No grenade in the hand**, no clipping seen; the hand is dark in this light. Both frames show HUD grenades 0 and the grenade in flight. **Likely capture cause, from the fixture code:** `sb.FPThrowFreeze` holds only the arm pose, while the release still fires at 0.15 s and the capture is taken at 0.4 s, so the grenade has already left. A frozen capture also has to hold the release to show it in the hand.
  32 JPGs in `docs/playtests/2026-11-05_grenade_pass/after4/`, `reports/after4-fp.txt`. Originals in `Saved/G6Verification-20261106/`. Do not repeat this entry unchanged.
- **2026-11-06 (G6), READY, branch `claude/project-thread-yp1u5u`, grenade round 4 (after G5):** tighter finger curl
  (thumb in), and two new held-pose captures (`sb.FPThrowFreeze`): `fp_3c_grenade_cocked_0` (0.085 s) and
  `fp_3d_grenade_through_0` (0.14 s), because captures land after their labels. Code only. Steps: build; `VisualShots.bat FP`
  into `docs/playtests/2026-11-05_grenade_pass/after4/` (no self-test/FPS needed: G5 already measured 135.9 vs 136.1 with FX
  off). Look at: `fp_3c`/`fp_3d`, the closed left hand with the olive grenade in it.
Task (G5) desktop status: **VERIFICATION COMPLETE; BLAST MUCH IMPROVED, HELD GRENADE STILL NOT SEEN**, source `f5d628e`, branch `claude/project-thread-yp1u5u` (ndksis only through `bff16d8`), run by Claude on the desktop PC. Build PASS, no import, zero "Failed to compile". Gameplay **153/155**, FP **8/8** (one run each). FAIL: trigger finger **3.51 cm** and death camera **717.48 cm** (578.14 in the no-FX run), both fixed on ndksis by tasks (9)/(11), which this branch lacks. FPS, same session and build: four bots **135.9**, four bots with `sb.ExplosionCards 0,sb.ExplosionFlash 0` **136.1**, fixed FP **138.4**, so no measurable explosion cost in this one-run comparison. The no-FX run scores 152/155 because "layered explosion" expects cards. Do not compare with older FPS numbers.
  **Visual review.** `fp_3b_*_0`: no hand; the blast at left is an earlier grenade, with "Preparing Shaders" on screen. `fp_3b_*_1`: left hand with plate from lower centre-left, fingers partly curled, thumb out, palm empty, not a closed fist; the grenade is already in flight near the crosshair. `fp_3b_*_2`: no hand, smoke and sparks. `fp_3_grenade_1` matches: hand low, part curled, grenade out. **Closed hand holding the grenade appears in no frame.** The shot labelled 0.08 s shows the grenade well past the hand although release is at 0.15 s and gameplay checks pass, so shots land later than their labels (cause not investigated). `tp_7_*`: blast on open floor, ahead and behind the first-person gun. Frames 0-2 still bloom heavily around the gun, the dummy and the lower right, but the left half stays readable, unlike G4. Frame 3 shows a grey smoke cloud filling the corridor, frame 4 thinner, frame 5 clear. No distinct fireball (the gun covers the spot) and no scorch visible on the floor in frames 3-5.
  30 JPGs in `docs/playtests/2026-11-05_grenade_pass/after3/`, `reports/after3-*`. Originals in `Saved/G5Verification-20261106/`. No network test was in scope. Do not repeat this entry unchanged.
- **2026-11-06 (G5), READY, branch `claude/project-thread-yp1u5u`, grenade round 3 (after G4):** the finger curl and the
  held grenade used a palm normal pointing out of the back of the hand (hence the open, spread hand and no grenade in
  sight), now flipped; fire cards Intensity 5 -> 1.5 and flash 5k -> 2.5k cd (tp_7 still blew out); `tp_7` blast now
  2.8 m ahead on open floor (it was inside the left wall); `fp_3b` shots at 0.04/0.08/0.12/0.2 s (before the release).
  Code only, no reimport. Steps: build; self-test once; the two FPS runs once each (compare G4: 132.0 / 136.7);
  `VisualShots.bat FP` into `docs/playtests/2026-11-05_grenade_pass/after3/`. Look at: `fp_3b_0..2` closed left hand
  holding the olive grenade; `tp_7_*` fireball and grey smoke readable, frame not blown out.
Task (G4) desktop status: **VERIFICATION COMPLETE; THROW AND BLAST GOALS NOT MET**, source `afb7626`, branch `claude/project-thread-yp1u5u` (ndksis only through `bff16d8`, not tasks 9-13), run by Claude on the desktop PC. Build/import PASS, zero "Failed to compile" in import and game logs. Gameplay **153/155**, FP **8/8** (one run each). FAIL: trigger finger **3.51 cm** and death camera **384.99 cm**, both from before tasks (9)/(11) fixed them on ndksis, so not from the grenade work. FPS four bots **132.0**, fixed FP **136.7**. G3's 156.5/159.9 and 166.9/160.8 are not a fair baseline: G3 did not have this reimported Content, and ndksis saw similar numbers in tasks (10)-(13) (four bots 128.9-132.9, fixed FP 120.7-155); cause not isolated.
  **Visual review.** `fp_3_grenade_0`: only a fingertip at the left edge at mid height, no grenade in hand. `fp_3_grenade_1`: open hand, fingers spread, lower centre, grenade already out near the crosshair. `fp_3b_*_0`: no hand. `fp_3b_*_1`: open hand and forearm plate from lower centre-left, grenade in flight. **Plates show, no stretched skin seen, but the left hand holding the grenade with closed fingers appears in no frame**: the 0.15 s release falls before the frames, as in G3. Gameplay still passes "the grenade shows in the thrower's hand until then". `fp_3b_*_2`: grey-brown smoke, sparks, debris, red-hot floor patch, reads well. `tp_7_*`: **white-out remains** across the left half in 0-1, overexposed in 2, orange in 3, and fading haze on the wall in 4-5; no distinct fireball or smoke column in tp_7, and the speckled floor band in 3-5 is only possibly the scorch.
  **Assets:** reimported guns, armor, materials and `T_SB_Wear` committed (49 files). ndksis has since changed some of the same binaries, so merging this branch will conflict; take one side and reimport. 30 JPGs in `docs/playtests/2026-11-05_grenade_pass/after2/`, `reports/after2-*`. Originals in `Saved/G4Verification-20261106/`. No network test was in scope. Do not repeat this entry unchanged.
- **2026-11-06 (G4), READY, branch `claude/project-thread-yp1u5u`, grenade round 2 (after G3's review), merged with
  `claude/project-thread-ndksis` through `bff16d8`:** the throw now starts from a left shoulder moved to camera
  (-4, -20, -18) (`sb.FPThrowShoulderX/Y/Z`), the fingers curl round the grenade (`sb.FPThrowCurl`), the left arm wears its
  plates while throwing, flash 30k -> 5k cd, mid-grey smoke, `tp_7` blast beside the dummy at 5 m. Steps: build;
  `Tools\ImportCharacterArt.bat` (the merge brings PR #9's re-exported guns; commit the reimported Content this time);
  self-test once; the two FPS runs once each (compare G3: 156.5/159.9 four bots, 166.9/160.8 fixed FP); `VisualShots.bat FP`
  into `docs/playtests/2026-11-05_grenade_pass/after2/`. Look at: `fp_3_grenade_0/1` and `fp_3b_*_0/1`: left hand (with
  plates) holding the olive grenade, coming from the lower left, not across the screen; fingers closed, not pointing; any
  stretched skin near the left edge; `tp_7_*`: fireball and grey smoke visible, no white-out, scorch on the floor.
Task (G3) desktop status: **VERIFICATION COMPLETE; FIXTURE FIXED, EXPLOSION CARDS UNCONFIRMED IN TP SHOTS**, source `851e0ac`, branch `claude/project-thread-yp1u5u`, run by Claude on the desktop PC. Build PASS, no compile errors. Import **20 meshes / three LODs**, `SM_SB_FragGrenade` 1768/884/442 tris, GlowAmber slot. FX: three materials, textures found. Self-test **152/153**, then 151/153 on the other run, against the expected task (6) count plus 9: **8** new check lines print, so total is 153, not 154. Trigger finger **3.51 cm** in all runs (as (6)); `The eye trails the step` failed once, trail 8.99 cm against >10, passed the other run, so it is marginal. Eight grenade checks PASS. FP **7/7**.
  **Two test-only edits in `ShieldbreakSelfTest.cpp`:** `tp_7_explosion` lacked `Mark = 0`, so it took no shots; and the FP-shot player was killed by the fixture's own grenades before `fp_5`, leaving a respawn view and no gun for `fp_5`, `tp_6`, `tp_7` and the fixed-view FPS, so the player is now `SetCanBeDamaged(false)` in that fixture only. Self-tests were not re-run after these edits; they touch the shots path only. Earlier FP numbers are excluded (see `Saved/GrenadeVerification-20261105/`).
  **FPS (1280x720), before = task (6):** four bots **156.5, 159.9** (108.2, 108.3, 127.6). Four bots with `sb.ExplosionCards 0,sb.ExplosionFlash 0`: **157.6** in a run where Chrome Remote Desktop's `remoting_network` used 75 s CPU; its check "layered explosion" fails with 0 cards, as expected. Fixed FP **166.9, 160.8** (125.9, 126.2). So no measurable FX cost; why both rose against task (6) is unknown, and this branch does not obviously explain it. Remote-desktop use lowered the first FP/A-B set (106.7 four bots, 114.1/112.4 FP with the dead-view fixture), which is excluded. All game logs have zero "Failed to compile"/default-material lines.
  **Visual review.** Wind-up: `fp_3_grenade_0` shows no hand; `fp_3_grenade_1` shows the left hand rising, grenade already out and in flight (the 0.15 s release is before most of the frames), so hand **with** grenade is not visible in these shots. Release: hand forward past the crosshair area in `fp_3b_grenade_release_1`. Gun dips right, not across the screen: PASS. Left arm is a plain **white** glove/sleeve with no armor, very prominent. TP: olive grenade visible in the dummy's left hand in `tp_6`, PASS. Explosion: at 7 m, `tp_7_1`/`_2` wash the whole frame white for 0.12-0.3 s; orange light by 0.7 s, back to normal by 3 s. **No distinct fireball or smoke cards and no scorch are visible in the `tp_7` shots** (the blast appears to be behind the dummy), though the test counts 9 cards. Near-field in `fp_3b`: haze, sparks and debris read well, mostly soft; faint vertical edge near x=250 in `fp_3b_3`, worth a look. A faint ghost of the glove/gun trails through the haze in `fp_3b_2`/`_3`. "Preparing Shaders (18)" shows on the first blast in `fp_3b_0`.
  **Assets:** new `SM_SB_FragGrenade` and `/Game/Shieldbreak/Art/FX/*` committed. Reimported existing weapons/armor/materials were **not** committed here (only new uassets were requested); this branch still has `fa56e50`'s Content, without trigger sockets, until merged with `claude/project-thread-ndksis`.
  30 JPGs in `docs/playtests/2026-11-05_grenade_pass/after1/`, 10 task (6) grenade frames in `baseline/`, `reports/after1-*` including `after1-grenade-assets.txt` (G2) and `after1-shoulder.txt`. Originals in `Saved/GrenadeVerification-20261105/`. No network run, human playtest or main merge.- **2026-11-05 (G3), READY, branch `claude/project-thread-yp1u5u` (based on PR #9's `fa56e50` + the audio thread's
  `32d0406`), grenade pass, see `docs/GRENADE_PASS.md`:** run after task (6) on the desktop. Steps: build the editor;
  `Tools\ImportCharacterArt.bat` (expect new `SM_SB_FragGrenade` with three LODs and a GlowAmber slot); then
  `Tools\CreateGrenadeFX.bat` (expect `Saved\Logs\GrenadeFXMaterials.txt` with three materials, textures "found");
  `Tools\InspectGrenadeAssets.bat` if (G2) hasn't run. Self-test: expect task (6)'s count plus 9 new checks under "Grenade
  throw timing". FPS: the same two runs as task (6), twice each, plus the four-bot run once with
  `sb.ExplosionCards 0 sb.ExplosionFlash 0`; compare with task (6) (before). `VisualShots.bat FP` into
  `docs/playtests/2026-11-05_grenade_pass/after1/`, especially `fp_3_grenade_*`, `fp_3b_grenade_release_*`,
  `tp_6_grenade_*` and `tp_7_explosion_*`. Copy log lines "First-person left shoulder in camera space" into
  `docs/playtests/2026-11-05_grenade_pass/reports/after1-shoulder.txt`. Look at: left hand and grenade visible in the wind-up,
  hand forward at the release, gun dipped right (not across the screen), grenade model in TP hand, fireball/smoke cards
  with no hard edges or squares, scorch on the floor.
Task (14) desktop status: **VERIFICATION COMPLETE; ALL TESTS PASS; FPS BASELINE STILL LOW**, source `fb67012`, branch `claude/project-thread-ndksis`, run by Claude on the desktop PC. Build/import PASS, zero "Failed to compile". Gameplay **147/147**, FP **8/8**. Death camera **310.88 cm**, trigger finger **1.44 cm**. Fresh baseline: four bots **114.4**, fixed FP **127.8** (task 11: 132.9 / 148.4). Cause of the lower baseline not established. Details under Needs verification. Do not repeat this entry unchanged.
Task (13) desktop status: **VERIFICATION COMPLETE; PICK 1.5 cd; FPS BASELINE MOVED**, source `c10f680`, branch `claude/project-thread-ndksis`, run by Claude on the desktop PC. Build PASS, FP **8/8** in all runs, zero "Failed to compile". Underside **48.0** at 1.5 cd, **68.6** at 2.5 cd, glove unchanged. Fixed FP **124.5, 124.5** at 1.5 cd, **129.9** at 2.5 cd, and **120.7** with bounce off, so the bounce light is not what lowered FPS from task (12)'s 147-156. Do not compare these FPS figures with (12). Details under Needs verification. Do not repeat this entry unchanged.
Task (12) desktop status: **VERIFICATION COMPLETE; BOTH BOUNCE VALUES TOO STRONG**, source `c9c9e71`, branch `claude/project-thread-ndksis`, run by Claude on the desktop PC. Build PASS, FP **8/8** in all three, zero "Failed to compile". Fixed FP `_a` **147.3**, `_b` (4 cd) **155.7**, `_c` (10 cd) **149.0**. Bounce lifts the BR underside and keeps the glove dark, but even 4 cd blows the gun out to near white. Details under Needs verification. Do not repeat this entry unchanged.
Task (11) desktop status: **VERIFICATION COMPLETE; ALL TESTS PASS**, source `2a8819e`, branch `claude/project-thread-ndksis`, run by Claude on the desktop PC. Build/import PASS, zero "Failed to compile". Gameplay **147/147**, FP **8/8**. Death camera PASS **306.23 cm**, trigger finger PASS **0.94 cm**. FPS four bots **132.9**, fixed FP **148.4**. BR body still near black under the rail at idle. Details under Needs verification. Do not repeat this entry unchanged.
Task (10) desktop status: **VERIFICATION COMPLETE; DEATH CAMERA STILL FAILS**, source `b2d1292`, branch `claude/project-thread-ndksis`, run by Claude on the desktop PC. Build PASS, no import, zero "Failed to compile". Gameplay **146/147**, FP **8/8**, trigger finger PASS **1.35 cm**. FAIL: `The death camera watches the body from outside it`, view target `CameraActor_0`, and the shot shows the overview camera, not a camera behind the body. FPS four bots **132.1**, fixed FP **145.3** (`_b` 155.8). Details under Needs verification. Do not repeat this entry unchanged.
Task (9) desktop status: **VERIFICATION COMPLETE; ONE TEST FAILS**, source `731cbc6`, branch `claude/project-thread-ndksis`, run by Claude on the desktop PC. Build/import PASS, zero "Failed to compile". Gameplay **146/147**, FP **8/8**. Trigger finger **PASSES** for the first time, **1.43 cm** (limit 2). FAIL: `The death camera watches the body from outside it`, view target `CameraActor_0`, a self-test camera. FPS four bots **128.9**, fixed FP **143.1** (one run each). Details under Needs verification. Do not repeat this entry unchanged.
Task (8) desktop status: **VERIFICATION COMPLETE; TWO TESTS FAIL (ONE NEW)**, source `bff16d8`, branch `claude/project-thread-ndksis`, run by Claude on the desktop PC. Build/import PASS, zero "Failed to compile" in the import and all seven game logs. Gameplay **145/147** in both runs, FP **8/8** in all five. FAIL: trigger finger **3.51 cm** (unchanged) and new `The death camera watches the body from outside it` (**747.96 / 589.88 cm**; distance is over the 150 limit, so a different condition of the check is false). FPS four bots **106.8 / 128.7**, fixed FP **145.9 / 142.1**. Details under Needs verification. Do not repeat this entry unchanged.
Task (7) desktop status: **VERIFICATION COMPLETE; TRIGGER FINGER STILL FAILS**, source `7a6f433`, branch `claude/project-thread-ndksis`, run by Claude on the desktop PC. Importer needed a fix before `M_SB_Character` would compile (below). Gameplay **145/146**, FP **8/8**, new camera check PASS. FAIL: trigger finger **3.51 cm**. FPS four bots **127.2 / 128.0**, fixed FP **145.2 / 155.2**. Unlit shot shows correct mid-grey gun and dark glove, so the black/white FP look is lighting. Framing pick still open. Details under Needs verification. Do not repeat this entry unchanged.
Task (6) desktop status: **VERIFICATION COMPLETE; ONE TEST FAILS, VISUAL GOALS NOT MET**, source `fa56e50`, branch `claude/project-thread-ndksis`, run by Claude on the desktop PC in Codex's place. Build/import PASS, winding all outward; gameplay **144/145**, FP **7/7**. FAIL: `...with the index finger on the trigger`, **3.51 cm** (limit 2 cm), identical in all five runs. Fixed FP **113.4 -> 125.9 / 126.2**, repeatable. Four-bot FPS **too noisy to compare** (108.2 / 108.3 / 127.6 at defaults against 120.6). FP guns still black with clipped white edges and the glove still white. No files reserved/jobs running. Details under Needs verification. Do not repeat this entry unchanged.
Task (5) desktop status: **VERIFICATION COMPLETE; FP LIGHTING REVIEW NEEDED**, source `aad1a24`, claim `352910d`, branch `claude/project-thread-ndksis`. Build/import PASS; final gameplay **144/144 PASS**, FP **7/7 PASS** after fixing missing SkeletalMesh material usage. Three actual palette values/bindings and unchanged Gunmetal verified. FPS **132.2 -> 120.6** four bots, **145.7 -> 113.4** normal fixed FP (single observations; lower figures need review). Normal glove still clips white; a labeled `sb.FPLight 0` diagnostic restores a dark glove, isolating fill lighting as a contributor. Production light settings unchanged. No files reserved/jobs running; do not repeat this entry unchanged. Ready for Claude review/next task.

- **2026-11-06 (23), READY, same branch, at Claude's commit "Fingers settle on the gun's real surface; hands-through-guns test":**
  Vincent asked for a root fix for fingers and hands sticking through guns. Changes:
  - Each frame every finger joint is traced against the held gun's real triangles and opens or closes until it
    touches (first-person both hands; third-person bodies within 25 m, ten times a second). sb.GripContact 0 turns it off.
  - Third-person bodies now use the same left-hand forend hold as first person.
  - Weapon meshes are query-only, ignoring every channel (nothing in the world traces them).
  - New self-test step "Hands never pass through guns": all five weapons in FP, a BR reload, and a third-person BR
    up close (shot `tp_grip_br`). If it reports "no testable surface", the imported weapon meshes have no complex
    collision: say so and stop there; Claude will fix the importer.

  Steps (one build, no import unless the self-test says no testable surface): rebuild; self-test once (count and
  failures, with the new step's detail line verbatim); FPS four bots and fixed FP, each once with defaults and once
  with `-ExecCmds="sb.GripContact 0"` (that is the cost of the traces); `Tools\VisualShots.bat FP` twice, `_a`
  `sb.GripContact 0` (before) and `_b` default (after), and make `grip_before_after.jpg` from the two idle BR shots
  plus 2x glove crops, and copy `tp_grip_br`. Describe whether any finger goes into the gun in each. JPGs into
  docs/playtests/2026-11-06_task23/.
- **2026-11-06 (22), READY, same branch, at Claude's commit "BR scope 8 cm forward; fuller glove by default":**
  Thanks for (21). The scope's eyepiece filled the lower-right corner, so the whole scope now sits 8 cm further
  forward and stays in frame (checked in fp_framing_preview.py). (21) _b is now the default (PalmRight -2.5,
  PalmForward 6). Steps (one build): rebuild; `Tools\ImportCharacterArt.bat` (BR only changed) + grep "Failed to
  compile"; self-test once; FPS 4 bots and fixed FP once each; `Tools\VisualShots.bat FP` once (_a) plus a 2x glove
  crop. Describe the scope and glove. JPGs into docs/playtests/2026-11-06_task22/.
- **2026-11-06 (21), READY, same branch, at Claude's commit "Raised BR scope, satin ceramic, merge first-person moves":**
  This supersedes (20): skip (20) if it hasn't started. Changes:
  - ndksis now includes the first-person moves branch (dd045ca, mag split).
  - The BR's box optic is replaced by a raised scope: a tube on two risers, a flared objective with a cyan ring, a
    ribbed eyepiece and a ceramic hood (BR 14.9k tris).
  - Ceramic is darker (0.3) and gets a satin wear entry (MI_SBC_Ceramic wear 0.1 / 0.22 / 0.35).
  - (20)'s defaults are kept.

  Steps (one build): rebuild; `Tools\ImportCharacterArt.bat` (all weapons, the mag meshes, Ceramic) + grep
  "Failed to compile"; self-test once (report the count and any failures); FPS 4 bots and fixed FP once each;
  `Tools\VisualShots.bat FP` twice: default (_a) and `-ExecCmds="sb.FPPalmRight -2.5, sb.FPPalmForward 6"` (_b, for a
  fuller glove). Make idle_br_compare.jpg and 2x glove crops. Describe the scope's look, the white panels (flat or
  shaded?) and the glove. JPGs into docs/playtests/2026-11-06_task21/.
- **2026-11-06 (20), READY, same branch, at Claude's commit "Left palm under the forend by default":**
  Thanks for (19). _b is now the default (PalmUp -1.5, wrap 0.4). Framing moves a touch lower and right (down 19,
  yaw -16) so the muzzle clears the crosshair. The palm check limit is now 4 cm. Steps (one build, no import):
  rebuild; self-test once (expect 152/152); FPS 4 bots and fixed FP once each; `Tools\VisualShots.bat FP` once
  (_a), plus a 2x glove crop. Describe the glove and say whether the muzzle clears the crosshair. JPGs into
  docs/playtests/2026-11-06_task20/.
- **2026-11-06 (19), READY, same branch, at Claude's commit "Rifles hide the trigger arm; left palm lower and further left":**
  Thanks for (18). Changes:
  - On rifles the right (trigger) arm and its forearm plate are now hidden (sb.FPRifleHideTriggerArm).
  - The fingers went over the top of the gun, so the palm moves 2.5 cm left and 1 cm down, the fingers point more
    forward (wrap 0.55), and curl is 0.8.
  - Framing: down 18, yaw -18. Everything else matches (18) _a.

  Same sweep as (18): rebuild, then `Tools\VisualShots.bat FP` three times: default (_a);
  `-ExecCmds="sb.FPPalmUp -1.5, sb.FPPalmWrap 0.4"` (_b); `-ExecCmds="sb.FPPalmRight 1, sb.FPPalmWrap 0.75, sb.FPFingerCurl 1"` (_c).
  Report fixed-FP FPS for each. Make idle_br_compare.jpg and a 2x glove crop of each. Describe in words where
  the glove sits (under, beside or over the forend), whether the fingers clip into the gun, and whether any right
  arm shows. Also run the self-test once at the end; the expected result is 152/152. JPGs into
  docs/playtests/2026-11-06_task19/.
- **2026-11-06 (18), READY, same branch, at Claude's commit "Diagonal rifle framing from a Blender preview":**
  Thanks for (17). A Blender copy of the FP camera (Art/blender/fp_framing_preview.py) reproduced your _a frame, so
  this framing was chosen offline: forward 32, right 15, down 17, pitch 14, yaw -20. The gun now runs diagonally
  toward the centre, and the palm target sits under the front, inside the frame. Same sweep as (17), no import and no
  self-test. Steps: rebuild; `Tools\VisualShots.bat FP` three times: default (_a);
  `-ExecCmds="sb.FPRifleGripForward 34, sb.FPRifleGripRight 14, sb.FPRifleGripDown 18, sb.FPRifleAimPitch 18, sb.FPRifleAimYaw -24"` (_b);
  `-ExecCmds="sb.FPRifleGripForward 30, sb.FPRifleGripRight 12, sb.FPRifleGripDown 18, sb.FPRifleAimPitch 12, sb.FPRifleAimYaw -28"` (_c).
  Report fixed-FP FPS for each. Make idle_br_compare.jpg as before. For each, describe the glove in words. Also
  attach a crop of the glove at 2x from the best one. JPGs into docs/playtests/2026-11-06_task18/.
- **2026-11-06 (17), READY, same branch, at Claude's commit "Raise and steepen the rifle so the left hand shows":**
  Thanks for (16). The glove sat below the screen edge. The new defaults raise and steepen the gun (forward 36,
  right 17, down 16, pitch 9, yaw -12) and move the palm 4 cm forward. This is a framing sweep: no import and no
  self-test. Steps (one build): rebuild; then `Tools\VisualShots.bat FP` three times: default (SBTAG=_a);
  `-ExecCmds="sb.FPRifleGripDown 13, sb.FPRifleAimPitch 12"` (_b); and
  `-ExecCmds="sb.FPRifleGripDown 18, sb.FPPalmForward 7, sb.FPPalmUp 3"` (_c). Report fixed-FP FPS from each run.
  Make one compare JPG of the three fp_0_idle_br_0 frames side by side. For each, say in words: is the left glove
  visible, where on screen, and does it wrap the forend or clip into the gun? JPGs into
  docs/playtests/2026-11-06_task17/. Run after (M1) if (M1) has already started, otherwise before it.
- **2026-11-06 (M5), READY, branch `claude/project-thread-1yjl1q`, at Claude's commit "Sidearm reload rises higher":**
  Thanks for (M4): the melee is clean. The sidearm reload now lifts the gun 9 cm (it was 5) and 5 cm farther out, so the fresh magazine and
  the glove should come in above the bottom edge. Code only. Steps: rebuild; self-test once; fp_pistol_drop and
  fp_pistol_fresh JPGs into docs/playtests/2026-11-06_fpmoves_m5/. In words: where are the glove and magazine in
  fp_pistol_fresh (pixel box), and does the pistol cover the crosshair?
- **2026-11-06 (M4), READY, branch `claude/project-thread-1yjl1q`, at Claude's commit "Melee chops instead of thrusting; sidearm fresh magazine comes up sooner":**
  Thanks for (M3). The rifle reload now reads right. The melee still showed the shoulder, so it now chops down and in with about 3 cm of
  forward travel and no roll. The sidearm's fresh magazine reaches the grip earlier, so the fp_pistol_fresh shot should
  show it. Code only. Steps: rebuild; self-test once; fp_melee and fp_pistol_fresh JPGs (the others are optional) into
  docs/playtests/2026-11-06_fpmoves_m4/. In words: any shoulder or arm in fp_melee? Left glove and magazine in
  fp_pistol_fresh? Also say whether "The eye trails the step" fails again (it failed in M3, and nothing here touches it).
- **2026-11-06 (M3), READY, branch `claude/project-thread-1yjl1q`, at Claude's commit "Magazine follows the palm; gentler reload lift; melee keeps the shoulder out":**
  Thanks for (M2). The magazine was placed from the wrist, while the IK places the palm, so it floated at the lower left.
  Reloads lifted the gun over the crosshair, and the melee still showed the arm. Now the magazine follows the palm, the
  lift is smaller and stays right of centre, and the melee rolls and dips instead of swinging left. Code only, no import. Steps: rebuild;
  self-test once; the same seven fp_* JPGs into docs/playtests/2026-11-06_fpmoves_m3/. In words: is the magazine in
  the glove in fp_reload_mag_out, is the crosshair clear in the reload shots, and is any arm or shoulder visible in fp_melee
  or fp_pistol_fresh? No FPS run needed (keyframe values only).
- **2026-11-06 (M2), READY, branch `claude/project-thread-1yjl1q`, at Claude's commit "Reloads lift the gun into view; shorter melee thrust":**
  Thanks for (M1). Every reload happened below the frame, and the melee pushed the rig's shoulder into the eye. Reloads
  now bring the gun up and in (`sb.FPReloadLift`, default 1). The melee thrust is 9 cm (it was 18), with less yaw. No art changes and no
  import. Steps (one build): rebuild; self-test once (expect the "First-person moves" checks to pass; note whether the
  bot-match "camera inside ShieldbreakCharacter" failure repeats); fixed FP FPS once. Then the same seven fp_* JPGs
  into docs/playtests/2026-11-06_fpmoves_m2/, and in words: is the magazine and the left hand visible in
  fp_reload_mag_out / fp_reload_insert / fp_pistol_fresh, and is the shoulder gone from fp_melee?
- **2026-11-06 (M1), READY, branch `claude/project-thread-1yjl1q` (first-person animations thread; includes (16)'s
  commit, run after (16)), at Claude's commit "Hand-keyed first-person reload, draw, melee and sprint carry":**
  New: original hand-keyed first-person moves (`Visuals/ShieldbreakViewmodelMoves.*`): BR/sniper reload with the
  magazine out in the left hand and back in, palm slap and charging handle; sidearm reload with the empty magazine
  dropping and a fresh one brought up; launcher breech load; draw after a swap; melee swing; new sprint carry with an
  arm-swing pump. Third-person bodies keep Lyra's clips. New split art: `SM_SB_<BattleRifle|Sniper|Sidearm>_NoMag`
  and `_Mag` FBX next to the whole guns (which gained a `Magazine` socket). Do not change C++ or art on the PC. If the
  build fails, report the errors and stop. Steps (one build): rebuild; `Tools\ImportCharacterArt.bat` and confirm the
  six new meshes exist in /Game/Shieldbreak/Art/Weapons + grep "Failed to compile"; self-test once (expect the new
  step "First-person moves": reload plays the hand-keyed move, magazine comes out > 4 cm, ends seated with the left
  hand back, melee drives the gun forward, swap draw starts < 0.8 s, sidearm reload brings the left arm in). FPS:
  4 bots and fixed FP once each, then fixed FP again with `-ExecCmds="sb.FPMoves 0"` (A/B). Copy the shots
  `*_shot_fp_reload_mag_out`, `_fp_reload_insert`, `_fp_reload_charge`, `_fp_melee`, `_fp_draw`, `_fp_pistol_drop`,
  `_fp_pistol_fresh` as JPGs into docs/playtests/2026-11-06_fpmoves/ and say in words what looks wrong in each
  (hand far from the magazine, gun clipping the camera, magazine floating, arm stretched).
- **2026-11-06 (16), READY, same branch, at Claude's commit "Left hand grips the forend; steeper rifle framing; scope fixes":**
  Thanks for (15). The left hand now turns palm-up under the forend, the fingers curl around it, and the palm (not the
  wrist) is placed by the IK. Rifle framing: forward 34, down 19, yaw -9, pitch 6, so the gun runs more diagonally from
  the lower right. Ceramic is darker (0.4). Scopes: opaque housing, no reflection arc, thicker BR stems, and the F1
  panel hides while scoped. No C++ or art changes on the PC; if the build fails, report the errors and stop. Steps
  (one build): rebuild; `Tools\ImportCharacterArt.bat` (palette only changed) + grep "Failed to compile"; self-test
  once (expect 152/152, left-hand error under 3 cm); FPS 4 bots and fixed FP once each; `Tools\VisualShots.bat FP`
  twice: default (SBTAG=_a), then `-ExecCmds="sb.FPFingerCurl 0"` (_b), so the curl's effect can be seen. Describe
  in words where the left glove sits relative to the forend and whether the fingers wrap it. JPGs (FP shots plus
  the 3 scope shots) into docs/playtests/2026-11-06_task16/. Run before (M1).
- **2026-11-06 (15), READY, same branch, at Claude's commit "Vanguard BR v5, Longshot sniper, left-hand rifle grip, scope overlays":**
  Thanks for (14). This one is a large change. Vincent asked for a new, far more detailed BR; a white sniper; the LEFT
  hand visible on the rifle forend, with the trigger hand off screen; and scope overlays when zoomed (sniper with a
  second zoom). Do not change C++ or art on the PC. If the build fails, report the errors and stop. Steps (one build):
  rebuild; `Tools\ImportCharacterArt.bat` (new BR and sniper meshes, SupportHand sockets, new `Ceramic` palette slot:
  confirm `MI_SBC_Ceramic` exists) + grep "Failed to compile"; self-test once. Expect the new checks
  `...and on a rifle the left hand holds the forend`, `Zooming the Battle Rifle brings up its Marksman scope...`,
  `The Sniper's LongRange scope has a second, closer zoom`, and the scope shots `scope_marksman`, `scope_sniper_1`
  and `scope_sniper_2`. FPS: 4 bots and fixed FP once each (compare with (14): 114.4 / 127.8). Then
  `Tools\VisualShots.bat FP` once (SBTAG=_a). Put the FP BR shot side by side with Vincent's Halo Infinite BR reference,
  judged by eye against standard framing: gun from the lower right, rear and trigger hand out of frame, left hand
  under the forend. Write what looks wrong in words. JPGs (FP shots plus the 3 scope shots) into
  docs/playtests/2026-11-06_task15/.
- **2026-11-06 (14), READY, same branch, at Claude's commit "Gunmetal tone: bounce 1 cd, WeaponMetal 0.27" (final check of this batch):**
  Thanks for (13). At 1.5 cd with WeaponMetal 0.32 the BR read pale grey, not gunmetal: bounce 1 cd, WeaponMetal 0.27.
  Steps (one build): rebuild; `Tools\ImportCharacterArt.bat` + grep "Failed to compile"; self-test once (expect
  147/147); FPS 4 bots and fixed FP once each as a fresh baseline (note anything else running, e.g. OneDrive);
  `Tools\VisualShots.bat FP` once (SBTAG=_a) with the same brightness rectangles. JPGs into docs/playtests/2026-11-06_task14/.
- **2026-11-06 (13), READY, same branch, at Claude's commit "Bounce fill on at 1.5 cd":**
  Thanks for (12): underside 0.4 -> 92 at 4 cd (too bright). Default now 1.5 cd. Steps (one build, no import, no
  self-test): rebuild; `Tools\VisualShots.bat FP` twice: default (SBTAG=_a, 1.5 cd) and `-ExecCmds="sb.FPBounce 2.5"`
  (_b); same brightness rectangles as (12) plus FPS; one compare JPG. Into docs/playtests/2026-11-06_task13/.
- **2026-11-06 (12), READY, same branch, at Claude's commit "Optional bounce fill under the first-person gun":**
  Thanks for (11), 147/147. Last open look item: the BR's undersides near black. New `sb.FPBounce` (cd, default 0): a
  soft light from below-front on the FP arms and gun only. Steps (one build, no import): rebuild; `Tools\VisualShots.bat FP`
  three times: default (SBTAG=_a), `-ExecCmds="sb.FPBounce 4"` (_b), `-ExecCmds="sb.FPBounce 10"` (_c); fixed-FP FPS
  from each run's report. Then a crop/compare JPG of the idle BR and sidearm across _a/_b/_c (glove must stay dark).
  No self-test needed (no gameplay change). JPGs into docs/playtests/2026-11-06_task12/.
- **2026-11-06 (11), READY, same branch, at Claude's commit "Death camera reclaims the view; lighter gun metal":**
  Thanks for (10). Something still resets the dead player's view to the controller (cause not found by reading the
  engine paths). The death camera now takes the view back whenever the pawnless controller views itself or the body,
  logging `death camera took the view back from <X>` (Warning): please grep the self-test log for it and paste the line,
  since that names the culprit. The test's overview camera now defers to a death camera, and the check's detail names
  both cameras. WeaponMetal 0.24 -> 0.32, metallic 0.2 -> 0.15 (BR near black under the rail). FP framing between
  your _a and _b: forward 46, down 13.5.
  Steps (one build): rebuild; `Tools\ImportCharacterArt.bat` (palette change) + grep "Failed to compile"; self-test
  once (paste the Death camera line and any "took the view back" line); FPS fixed FP and 4 bots once each;
  `Tools\VisualShots.bat FP` once (SBTAG=_a); the death-camera shot as JPG. JPGs into docs/playtests/2026-11-06_task11/.
- **2026-11-06 (10), READY, same branch, at Claude's commit "Death camera: own camera actor so the view can't fall back to the eye":**
  Thanks for (9): trigger 1.43 cm PASS. The death-camera FAIL (view target CameraActor_0) was a real game bug: the
  engine's FTViewTarget::CheckViewTarget drops a view on a pawn whose PlayerState no longer matches (a dead body loses
  it), falls back to the controller, and the controller's camera sat at the eye inside the ragdoll: that is what Vincent
  saw. The dead player now views a spawned ACameraActor that follows the ragdoll; the PC's OnUnPossess no longer
  overrides it. The test requires that camera and > 150 cm; the every-frame inside check covers ragdolls seen from it.
  FP rig raised 2 cm (sb.FPGripDown 16.5 -> 14.5) so the BR hand shows. No art changes: no import needed.
  Steps (one build): rebuild; self-test once (hoping for 147/147; paste the Death camera line); FPS fixed FP and 4 bots
  once each; `Tools\VisualShots.bat FP` twice: default (SBTAG=_a) and `-ExecCmds="sb.FPGripDown 12.5,sb.FPGripForward 48"`
  (SBTAG=_b). The self-test now saves Saved/Screenshots/Shots/<map>_shot_death_camera.png while dead: include it as a
  JPG. JPGs into docs/playtests/2026-11-06_task10/. One report.
- **2026-11-06 (9), READY, same branch, at Claude's commit "Fit the first-person hand around the grip":**
  From task (8)'s joints: the hand's knuckles sat inside the receiver (BR index knuckle 4.5 cm above the bore, the
  receiver's underside at -4.5), so the hand vanished behind the BR and the sidearm sight came through the glove. Each
  gun now sits higher in the hand by its Trigger socket's depth less 1.3 cm (sidearm 3.5 = your _b, BR/sniper/rail
  5.7, rocket 3.3) and the arms drop by as much, so the gun stays put on screen and the hand shows under it. Death camera
  check: it ran 2.5 s after a 10000 overkill, after the 3 s respawn; now just-lethal damage, checked 1.6 s after, with
  the view target in the detail. Wear roughness variation down again (BR mottling).
  Steps (one build): rebuild; `Tools\ImportCharacterArt.bat` + grep "Failed to compile"; self-test once (hoping for
  147/147: paste the trigger-finger and Death camera lines verbatim); FPS fixed FP and 4 bots once each;
  `Tools\VisualShots.bat FP` once (SBTAG=_a). JPGs into docs/playtests/2026-11-06_task9/. Report in one message.
- **2026-11-06 (8), READY, same branch, at Claude's commit "Death camera follows the ragdoll; FP fill off; lighter wear":**
  Thanks for (7) and the M_SB_Character VertexInterpolator fix. Vincent still saw the inside of his helmet while dead
  ("RESPAWN IN 1"): the death camera was placed once, 2.8 m behind the head, and the ragdoll thrown back from a frontal
  kill landed on it (or a wall behind stopped it at the head). It now follows the ragdoll's pelvis every frame from the
  clearest of six sides or overhead. New self-test step "Death camera" (kill from the front, camera > 150 cm from the
  pelvis), and the every-frame inside check now also covers a dead viewer. `sb.FPLight` default 15 -> 0 (your (7) _e:
  dark glove, 155 FPS). FP framing default moved out and up so the hand shows: forward 38->44, right 13->14,
  down 17.5->16.5. Wear on WeaponMetal/ArmorMetal toned down (import_art.py: colour 0.3->0.1, scratches 0.8->0.3).
  New `sb.FPGunLift` (cm, gun up in the hand) to fit the grip from shots; the trigger line prints more joints in gun space.
  Steps (one build): rebuild; `Tools\ImportCharacterArt.bat` and grep the game log for "Failed to compile"; self-test
  (expect 147/147 except the known trigger-finger line: paste it verbatim, plus the "Death camera" line); FPS 4 bots and
  fixed FP, twice each; `Tools\VisualShots.bat FP` four times: default (SBTAG=_a), `-ExecCmds="sb.FPGunLift 3.5"` (_b),
  `-ExecCmds="sb.FPGunLift -3.5"` (_c), old framing `-ExecCmds="sb.FPGripForward 38,sb.FPGripRight 13,sb.FPGripDown 17.5"` (_d).
  Plus one death-camera screenshot if the self-test can take one (optional). JPGs into docs/playtests/2026-11-06_task8/.
- **2026-11-05 (7), READY after (6), same branch, at Claude's commit "FP lighting A/B and trigger-finger diagnostics" (after "Self-test: never view a character from the inside"):**
  Vincent's recording of the self-test showed a soldier's helmet, visor and shoulder from the inside. Cause: with no
  pawn possessed (most shield steps), the bare controller's camera sat where the last possessed dummy's eyes were, and
  the next dummy spawned there. The self-test now parks an overview camera over the range whenever the player has no
  pawn, and a new every-frame check fails the run if the camera is ever inside a live character's capsule or the
  viewer's own third-person body/armor draws at the eye. Also includes "Character wear material, weapon screens and
  panel seams" (T_SB_Wear, M_SB_Character, MI_SBC_*, BR/sniper scope screens, BR ammo counter).
  Steps (one build, no repeats): rebuild; `Tools\ImportCharacterArt.bat` (expect T_SB_Wear, M_SB_Character and the
  MI_SBC_* instances; guns/armor bind to MI_SBC_*); `Tools\SelfTest.bat` (expect 146/146 with the new "The camera
  never sits inside a character..." line; if it fails, paste its detail); FPS with 4 bots and fixed FP, once each, vs
  task (6); `Tools\VisualShots.bat FP` three times for the framing pick: default (SBTAG=_a), then
  `set "SBEXTRA=-ExecCmds="sb.FPGripRight 16,sb.FPGripDown 20,sb.FPGripForward 36,sb.FPAimYaw -5""` with
  SBTAG=_b, then `set "SBEXTRA=-ExecCmds="sb.FPGripRight 18,sb.FPGripDown 22,sb.FPGripForward 34,sb.FPAimYaw -6,sb.FPAimPitch 2.5""`
  with SBTAG=_c. Then three lighting diagnostics for the black BR / white glove (task (6)), default framing:
  `-ExecCmds="sb.FPSelfShadow 0"` (SBTAG=_d: the local player's hidden body casts no shadow onto the gun),
  `-ExecCmds="sb.FPLight 0"` (SBTAG=_e), `-ExecCmds="viewmode unlit"` (SBTAG=_f: base colour only).
  The trigger-finger check's detail now prints hand- and gun-space positions: paste that line verbatim.
  JPGs (shots_to_jpg.ps1) into docs/playtests/2026-11-05_task7/, plus one third-person bot shot.
  Record results here and push.
- **2026-11-05 (6), READY, same branch, at Claude's commit "Fix inverted normals on guns and armor; dimmer FP fill"
  (includes "Trigger finger: curl the first-person index finger onto a real trigger"):** Claude reviewed task (5), thanks for
  the SkeletalMesh usage fix and the `sb.FPLight 0` diagnostic. Root cause of the black guns/armor: `Tools/import_art.py`
  imported the FBX normals, which `export_fbx`'s mirror leaves pointing inward (the map importers already compute
  them; see `import_map_art.py`). It now uses `FBXNIM_COMPUTE_NORMALS` too. `sb.FPLight` default 45 -> 15 cd (the
  glove clipped). New `sb.ArmorSuit 0` for an FPS A/B of the suit material. Also (6) as first written below:
  Vincent saw the first-person index finger go through the gun.
  All five guns now have a trigger blade and a `SOCKET_Trigger` (Unreal socket "Trigger"); the first-person arms
  curl `index_01/02_r` onto it (CCD in the anim proxy, eased out during actions/swaps). Calibration now logs
  `First-person hand joints in grip space for <idle>: ...` (thumb/index/middle/ring/pinky positions in gun space).
  Steps: rebuild; `Tools\ImportCharacterArt.bat` (check each weapon lists a `Trigger` socket); self-test (expect
  145/145, new "...with the index finger on the trigger", report its cm); FPS runs (compare with task (5));
  FPS: task (5) measured 120.6 / 113.4 (was 132.2 / 145.7); please run each FPS measurement twice, and once more
  each with `sb.ArmorSuit 0`, so we can tell noise from a real cost. `VisualShots.bat FP` and copy every "hand joints in grip space" log line (BR and sidearm at least) into
  `docs/playtests/2026-11-04_character_pass/reports/after6-hand-joints.txt`; shots into `after6/`, plus one
  close crop of the hand on the BR if the shot tool allows. Look at: finger on the trigger, nothing through the gun.
- **2026-11-05 (5), READY, same branch, after Claude's commit "Matte suit under the armor; grey guns":** Claude
  reviewed task (4), thanks. Armor reads fine when lit (Keel third-person shots are grey/silver); Crucible bot_1 is
  backlit, not a material fault. The white glove was M_Mannequin itself, so armored soldiers now wear
  `MI_SB_Polymer` on every mannequin slot (first-person arms copy it). Gun palette raised: `WeaponMetal` 0.24 albedo
  metallic 0.2, `Polymer` 0.06 (both weapons/armor only, now in `CHARACTER_PALETTE` so a narrow import rewrites them).
  Also fixed: a pawn without a PlayerState never re-tinted once its armor attached.
  Steps: rebuild; `Tools\ImportCharacterArt.bat` (log should show the three character palette values;
  `MI_SB_Gunmetal` SHA unchanged); self-test (expect 144/144, new check "...over a matte suit"); the same two FPS
  runs (compare 132.2 / 145.7); shots into `docs/playtests/2026-11-04_character_pass/after5/`. Look at: FP glove
  dark and matte, FP gun mid grey with darker grips (not a black silhouette), bots' suit matte dark between plates.
Task (4) desktop status: **VERIFICATION COMPLETE; VISUAL ISSUES REMAIN**, source `4d1bfa6`, claim `1147723`, branch `claude/project-thread-ndksis`. Build/import PASS; gameplay **143/143 PASS**, FP **7/7 PASS**. FPS **128.5 -> 132.2** four bots, **149.9 -> 145.7** fixed FP. Actual palette values/bindings and unchanged map Gunmetal verified. After4 captures still show white gloves and very dark armor/gun surfaces; those visual goals are not fully met. No production source edits by Codex, no jobs/files reserved. Do not repeat this completed entry unchanged; Claude can review/reopen or add the next task.

- **2026-11-04 (4), READY, same branch, after Claude's commit "Grey armor and guns, matte gloves, frame-rate-proof step check":**
  Claude reviewed task (3): sprint/slide accepted; importer slot fix accepted, thanks. Fixes for what (3) found:
  armor/weapon palette raised to mid grey (`ArmorMetal` 0.2 albedo metallic 0.15, `WeaponMetal` 0.13 metallic 0.3);
  `Tools/import_art.py` now rewrites those two instances even on a narrow import (`CHARACTER_PALETTE`); the gloves'
  carbon-fibre clear coat/diffraction are turned off on armored soldiers (they mirrored the fill light: the white
  hand); the step-camera check now compares the eye's largest frame change with the curb height instead of the
  capsule's per-frame change (failed at 144 FPS while the eye did trail).
  Steps: rebuild; `Tools\ImportCharacterArt.bat` (check the log shows `MI_SB_ArmorMetal` / `MI_SB_WeaponMetal` with
  the new values, `MI_SB_Gunmetal` SHA unchanged); self-test (expect 143/143, report the step-camera line); the same
  two FPS runs (compare 128.5 / 149.9); shots via `shots_to_jpg.ps1` into
  `docs/playtests/2026-11-04_character_pass/after4/`. Look at: bot armor reads grey with blue/red plates (not a
  black silhouette), first-person glove dark and matte, gun body dark grey with visible detail (not pure black).
Task (3) desktop status: **VERIFICATION COMPLETE WITH ISSUES** on `claude/project-thread-ndksis`, code `9716ade` + `71047da`, claim `032fd79`. Build/import PASS; gameplay **142 PASS / 1 FAIL** (camera-easing ratio); FP **7/7 PASS**. Additional focused 60 FPS presentation **42/42 PASS** does not erase the full-run failure. Sprint/slide checks PASS. Four-bot FPS **130.5 -> 128.5**; fixed FP **146.4 -> 149.9**. After3 evidence and importer fix delivered for Claude review. Dark armor and white gloves remain; BR scope white disc is resolved. No files reserved or jobs running. Do not rerun this entry unchanged; Claude should review/reopen or add a new task after fixes.

- **2026-11-04 (3), same branch, after Claude's lighting commit and the sprint/slide tuning commit (one run covers
  both):** Vincent asked for faster sprint and farther (not longer) slides: SprintSpeed 950 -> 1020, slide entry boost
  350 -> 450, slide cap 1150 -> 1450, slide braking 350 -> 530 (same ~1.3 s slide, ~19% more distance). Rebuild, `Tools\ImportCharacterArt.bat` (armor and
  weapons now use new `ArmorMetal` / `WeaponMetal` palette slots; check the import log shows no unmatched slots and
  that `MI_SB_ArmorMetal` / `MI_SB_WeaponMetal` were created; map kits' `MI_SB_Gunmetal` must be unchanged), then the
  same two FPS runs (compare with 130.5 / 146.4) and the self-test (expect 143/143: new check "A slide starts faster than a sprint"; also report the
  "Sprint reaches sprint speed" and slide speed numbers from the log). Export shots to
  `docs/playtests/2026-11-04_character_pass/after3/`. What to look at: armor readable (not near black) in the
  Crucible bot shots, the first-person hand dark instead of white, no white disc on the BR scope's eyepiece.

Task (2) desktop status: **COMPLETE against `eba0b73`**. Build/import PASS, gameplay **142/142 PASS**, FP **7/7 PASS**. Four-bot FPS **125.4 -> 130.5**, fixed FP **142.6 -> 146.4** (individual matched script observations, actual 1280x720). After2 captures, exact reports and Manny parameter defaults are delivered below. No files reserved by Codex; ready for Claude/master review. Dark armor, pale scope cap and white gloves remain visual polish items.

- **2026-11-04 (2), same branch, after Claude's fix commit:** rebuild, run `Tools\ImportCharacterArt.bat` again (the
  BR and Sniper lost their rear reticle glow, the white disc in the first-person view), then the same two FPS runs as
  before (Crucible 4-bot self-test and `VisualShots.bat FP`) and record both against the 125.4 / 142.6 from the
  first pass. Expect 142/142 gameplay checks (curb fixture and buffered jump fixed). Export the FP and bot shots
  with `shots_to_jpg.ps1` into `docs/playtests/2026-11-04_character_pass/after2/`.
  Also, for the white first-person hand: write the parameter names of the mannequin's materials (the materials on
  `SKM_Manny`'s slots and their parents: every scalar/vector parameter name and default) into
  `docs/playtests/2026-11-04_character_pass/reports/mannequin_material_params.txt`, so Claude can tint the gloves.

Historical first-pass status, before `eba0b73` (superseded by task (2) above): the task below completed with two reported test failures. Spire reservations were released on main (`abfe0fa`); all Spire source/assets were already pushed through `e8f905f`. Character results, imported assets and tool fixes were delivered on `claude/project-thread-ndksis`. The buffered jump and curb fixture were then fixed by Claude and now pass.

- **2026-11-04, branch `claude/project-thread-ndksis` (PR: movement feel, armor v2, weapons v2, LODs).** Not compiled
  in the cloud. Don't run while Vincent is playtesting on the desktop.
  1. **Baseline on main first** (before checking out the branch): `Tools\SelfTest.bat` (note the "average N FPS ...
     with 4 bots" line in `Saved\Logs\SelfTest.txt`) and `Tools\VisualShots.bat FP` (the "fixed-view FPS" line in
     `Saved\Logs\SelfTest-Shots-Keel-fp.txt`). Same window size for both runs (the scripts use 1280x720).
  2. Check out the branch, build (fix compile errors if any and say what you changed), then run
     `Tools\ImportCharacterArt.bat` (weapons + armor only, with LODs; check `Saved\Logs\ImportArt.txt` lists
     "LODs 3" for each mesh and no unmatched slots) and `Tools\CheckWinding.bat` (expects all outward).
  3. Repeat both runs from step 1 on the branch. Record all four FPS numbers below under "Needs verification", plus
     the self-test result (expect 3 new steps: step smoothing, coyote time, jump buffer).
  4. `powershell -ExecutionPolicy Bypass -File Tools\shots_to_jpg.ps1 -Out docs\playtests\2026-11-04_character_pass`
     so Claude can see the first-person and bot-match shots (JPG is plain git), then commit the JPGs and the imported
     `Content/Shieldbreak/Art/{Weapons,Armor}` assets to the branch and push it (not main).

## Rules
1. **Pull before you start; push small commits.** `git pull --rebase` before every push.
2. **Reserve files before big edits.** Add a line under "In progress" below (and message the other
   session if you can). Small fixes to the other session's files are fine; say so in the commit message.
3. **Code session:** after a gameplay change, add a line to "Needs verification". The PC session
   builds, runs `Tools/SelfTest.bat`, fixes compile errors, and records the result here.
4. **Every gameplay change gets a self-test check** when it's testable without a human
   (`Source/Shieldbreak/Test/ShieldbreakSelfTest.cpp`). The PC session adds checks for features
   the code session lands, or the code session adds them itself.
5. **Content goes through Git LFS**, pushed only from the PC (`Tools/PushContent.bat`). The cloud clones with
   `GIT_LFS_SKIP_SMUDGE=1`. GitHub Free allows 10 GiB of LFS storage and 10 GiB of downloads a month.
6. **Commits carry the session link** in their trailer, so either side can tell who did what.

## Launch roadmap (decided by Vincent, 2026-10-21; details in docs/DESIGN.md)
Target: 5 maps Ã— 4 modes (Slayer, CTF, KOTH, Oddball), a small competitive sandbox, strafing that matters.

| # | Work | Owner |
|---|---|---|
| 1 | Mechanics: remove Shield Shaping; walk 660 + snappier acceleration; spawn BR + **Sidearm**; SMG/Plasma out of play; **Rail Lance** (charge weapon); **Aegis Shield** (frontal barrier item); **Active Camo** power-up | Code |
| 2 | Mode framework + **CTF**, **King of the Hill**, **Oddball** (+ HUD, bots play objectives) | Code |
| 3 | Map framework (code-built layouts, per-map weapon/power-up/objective placement) + 5 greybox maps: **Keel, Bastion, Sanctum, Creekbed, Spire** | Code |
| 4 | Self-test coverage for 1â€“3; screenshots of every map/mode; FPS per map | PC |
| 5 | Find free, properly licensed art for the art pass: a modular sci-fi/ruins environment kit (Fab), a sidearm/rail weapon/rocket model, shield/barrier, flag and hill VFX. Record licenses in ASSET_CREDITS.md. Import only after Vincent approves the pick. | PC |
| 6 | First real **2-client listen-server test** (two game windows on one PC: `-game -server` + `-game 127.0.0.1`) to catch replication bugs | PC |

## In progress
- 2026-11-04 Codex: task (2) against `eba0b73` complete; no files reserved. Build, narrow character import and both script checks finished; Manny parameters exported read-only. No production gameplay, map or material edits. Local Android config retained; no engine/build process running at handoff.
- 2026-11-04 Codex: desktop character verification finished; yielding the checkout to Claude/master on `claude/project-thread-ndksis`. No build/game/import processes left running at handoff. The pre-existing local Android settings in `Config/DefaultEngine.ini` and ignored scan dependencies are retained. Movement, physics and animation smoothness remain Vincent's highest priority.
- 2026-11-04 Claude (cloud, branch `claude/project-thread-ndksis`): movement feel, armor and weapon art, first-person
  view. Reserving `Player/ShieldbreakCharacter.*`, `Player/ShieldbreakMovementComponent.*`, `Art/blender/build_armor.py`,
  `Art/blender/build_weapons.py`, `Art/Export/{Armor,Weapons}`, `Tools/import_art.py` until the PR merges.
- 2026-11-04 Codex: Spire work is fully committed and pushed through `e8f905f` (surfaces `d37e9a3`, ceiling `51e923b`, condenser `e8f905f`). All map/arena/art reservations from this session are RELEASED so Claude's map thread can complete its FPS check. No unfinished Spire source or assets remain in the working tree.
- 2026-11-04 Codex: taking the desktop verification task from `origin/claude/project-thread-ndksis` (coordination commit `f7d3adc`): baseline on main, branch build/import/winding, matched after measurements, screenshots and content push to Claude's branch. Movement/physics/animation smoothness is Vincent's latest priority; no overlapping gameplay or map feature work planned during this handoff. Existing local Android configuration and ignored scan content are preserved.
- 2026-11-03 Codex: Claude map/art redesign, ambience and combat-feel integration complete on main; see current desktop results in `HANDOFF.md`. No source files reserved. Next art work: Spire base-to-condenser section, per `VISUAL_QUALITY_TARGET.md`.
- 2026-11-02 Claude (cloud, branch `claude/project-thread-05ljt0`, PR #7): competitive redesign of Keel, Bastion,
  Spire and Creekbed (`Design/maps/shieldbreak_maps.py`, `Design/maps/analyze.py`, enclosed maps via `bIndoor` and
  `BuildInteriorLights` in `ShieldbreakArena.cpp`), plus a first per-map look pass. See `docs/MAPS.md`.
- 2026-10-29 Claude (cloud, branch `claude/project-thread-km43pg`): map art kit outside the walls for all five
  launch maps, per-map ground/rock/haze colours (`Game/ShieldbreakMapArt.*`, `BuildMapArt`, `BuildBackdrop`, fog
  colour in `ShieldbreakArena.cpp`), `Art/blender/build_map_kit.py`, `Tools/ImportMapArt.bat`. See
  `docs/MAP_ART_STYLE.md`. Sanctum is rebuilt at 152x104 m and now gets inside detail too: carved reliefs, crowns,
  amber edge bands on the walkways, a floor inlay and beacon at the centre, and a team-tinted sigil over each temple.
- 2026-10-27 Codex: map expansion/Spire modules/planner and the subsequent
  animation/movement-presentation/shield-hit pass are complete. See desktop
  verification records below. No files reserved; main is the shared handoff.

## Needs verification (code session â†’ PC)
- 2026-11-06 Claude (desktop), **task (14), `fb67012`**: build PASS (no compile fixes). Import **19 meshes / three LODs / all slots matched**, `M_SB_Character` 108 expressions, `MI_SB_WeaponMetal` 0.27 metallic 0.15. "Failed to compile" count **0** in the import, self-test and FP logs. Every step ran once. Run started after the grenade session (G4) handed the checkout back.
  Gameplay **147/147**, FP **8/8**, `The camera never sits inside a character...` PASS. Death camera PASS **310.88 cm**, view target and death camera both `CameraActor_1`. Trigger finger PASS **1.44 cm** (0.94 in task 11; the limit is 2). The take-back Warning appears once again, same frame as the kill, so the reset is still happening and the guard still handles it: `[2026.11.06-03.11.20:077][410]LogShieldbreak: Warning: ShieldbreakCharacter_2: death camera took the view back from ShieldbreakPlayerController_0.`
  **Fresh FPS baseline, 1280x720, one run each.** Four bots **114.4**, fixed FP **127.8**. Earlier: task 11 132.9 / 148.4, task 13 fixed FP 120.7 to 129.9 at 0 to 2.5 cd. So fixed FP stays in the lower range task (13) found, and four bots is also down, though four bots has shown a low cluster near 108 before. Cause **not established**.
  **Background during the run** (`reports/cpu-load.txt`, CPU seconds over about 5.3 minutes): NZXT CAM about 69, cam_helper 28, Claude desktop processes about 23 in total, zenserver 2, Discord about 3. NZXT CAM's rate is in line with task 7, so it does not explain a new drop. OneDrive.Sync.Service is running. Grenade G4 ran on this checkout between tasks (13) and (14). **No GPU samples exist for the run**: the nvidia-smi log came back empty. One reading right afterwards: P0, 51 C, 54 W of a 260 W limit, no active throttle reason. That is idle and says nothing about clocks under load.
  **Measured sRGB luminance (0-255), same rectangles as (12), mean.** BR side/underside **35.1** (task 13: 48.0), BR scope tube **117.7** (145.0), sidearm glove fingers **59.1** (59.2).
  **Look** (`gunmetal_compare.jpg`, left task 13, right task 14). BR is a little darker and closer to grey metal, with the near-black underside gone and glove unchanged. Upper faces are still light-to-mid grey rather than dark gunmetal, a judgement from the shots. Team plate still saturated red.
  **22 JPGs** in `docs/playtests/2026-11-06_task14/`, including this run's death shot, reports in `reports/`.
- 2026-11-06 Claude (desktop), **task (13), `c10f680`**: build PASS (no compile fixes), no import, no self-test. FP **8/8** in all runs, "Failed to compile" **0**. Two extra FP passes were added beyond the task because of the FPS drop below: `_a2` (default repeat) and `_z` (`sb.FPBounce 0`, value confirmed in the log).
  **Measured sRGB luminance (0-255), same rectangles as (12), mean.** BR side/underside: 1.5 cd **48.0**, 2.5 cd **68.6** (0 cd 0.4, 4 cd 92.3). BR scope tube: 145.0, 165.8 (0 cd 48.5, 4 cd 183.2). Sidearm glove fingers: 59.2, 59.3 (0 cd 58.4). The 0/4 cd values are from task (12).
  **FPS, 1280x720.** `_a` 1.5 cd **124.5**, `_a2` repeat **124.5**, `_b` 2.5 cd **129.9**, `_z` 0 cd **120.7**. Task (12), about 5 minutes earlier: 147.3 / 155.7 / 149.0. Bounce off is as slow as bounce on, so the bounce light is **not** the cause; the machine's fixed-FP baseline dropped about 20% between the two tasks. Cause **not established**. A 5 s CPU sample after the runs showed nothing over about 1%; `OneDrive.Sync.Service` started at 21:49:33 during task (12), which is only a timing coincidence so far; GPU clocks and temperature were not measured. Treat FPS from this task as a separate series. Re-baseline before the next before/after.
  **Pick: 1.5 cd (the default).** Both make the BR a readable light-grey body with olive panels and fix the near-black underside, with no glove change. 2.5 cd pushes the top of the gun and the forearm armor closer to the washed-out look of (12). Even 1.5 cd reads pale rather than gunmetal on the upper faces, so a slightly lower value (about 1) may be worth a look if Vincent wants it darker. The team plate on the forearm is now a saturated red in both.
  **5 JPGs** in `docs/playtests/2026-11-06_task13/` (`bounce_compare.jpg` columns: 0 cd from task 12, 1.5, 2.5), reports in `reports/`.
- 2026-11-06 Claude (desktop), **task (12), `c9c9e71`**: build PASS (no compile fixes), no import, no self-test. FP **8/8** in all three runs, "Failed to compile" **0**, `sb.FPBounce` values confirmed in the logs.
  **FPS, 1280x720, one run each.** `_a` 0 cd **147.3**, `_b` 4 cd **155.7**, `_c` 10 cd **149.0**. No measurable cost; the differences are within the usual run-to-run spread.
  **Measured sRGB luminance (0-255), `bounce_compare.jpg` regions, mean:** BR side/underside `_a` 0.4, `_b` 92.3, `_c` 151.7. BR scope tube 48.5, 183.2, 212.8. Sidearm glove fingers 58.4, 60.0, 67.3. Regions are hand-picked screen rectangles, so these compare passes, not surfaces.
  **Look.** The gun goes from near black to overexposed in one step. At both 4 and 10 cd the BR body reads white/pale with bright olive panels, not gunmetal, and the cyan glow strip and ammo panel wash out. The sidearm and the forearm armor also go pale, and the team plate turns bright orange. The glove stays dark in both, the requested condition. The light does reveal the BR's real shape and panels. **`_b` is the better of the two but neither is usable.** Try well under 4 cd (for example 0.5, 1, 2). Note the forearm armor is lit too, so its brightness must be judged at the same time.
  **7 JPGs** in `docs/playtests/2026-11-06_task12/`, reports in `reports/`.
- 2026-11-06 Claude (desktop), **task (11), `2a8819e`**: build PASS (no compile fixes). Import **19 meshes / three LODs / all slots matched**, `M_SB_Character` 107 expressions, `MI_SB_WeaponMetal` 0.32 metallic 0.15. "Failed to compile" count **0** in the import, self-test and FP logs. Every step ran once.
  Gameplay **147/147**, FP **8/8**, `The camera never sits inside a character...` PASS.
  Death camera, verbatim: `PASS  The death camera watches the body from outside it  -- camera 306.23 cm from the pelvis, view target CameraActor_1, death camera CameraActor_1, overview CameraActor_0, alive 0`.
  Take-back line, verbatim, the only one in the self-test log: `[2026.11.06-02.40.36:406][478]LogShieldbreak: Warning: ShieldbreakCharacter_2: death camera took the view back from ShieldbreakPlayerController_0.` Same engine frame (478) and timestamp as the kill line. So the controller did become its own view target, but this names the state, not what set it; the caller is still **not established**. The reclaim is a working guard rather than a root-cause fix.
  Trigger finger, verbatim: `PASS  ...with the index finger on the trigger  -- finger pad 0.94 cm from the trigger (Weapon_BattleRifle_1; hand space: trigger (-7.8,-0.2,-2.8) pad (-8.6,-0.1,-3.3) index_01 (-9.3,-0.4,2.9); gun space: trigger (0.0,3.7,-7.0) pad (0.8,3.7,-7.4) index_01 (0.9,3.0,-1.2) hand_r (-8.0,2.4,-5.1) middle_01 (1.3,4.1,-3.7) pinky_01 (0.3,3.2,-8.2) thumb_03 (-0.1,-2.7,-0.3))`.
  **Death shot** (`crucible_shot_death_camera.jpg`, 1.2 s after the kill): behind and above the body, ragdoll centred and whole on the floor, shooter visible beyond, no helmet interior. The controls help panel covers much of the body in this test run. This is one standalone self-test kill: other maps, walls behind the body, and a networked client are **not tested**. Side note: the log records this kill as `Player 1 killed Player 1 (suicide)`, not by the shooter dummy; this may just be how the test applies damage, not investigated.
  **FPS, 1280x720, one run each.** Four bots **132.9** (task 10: 132.1). Fixed FP **148.4** (task 10: 145.3, framing also changed).
  **Shots:** `hand_crops.jpg` (BR idle, sidearm, reload, default framing forward 46, down 13.5). Sidearm reads well: fingers around the grip, gun seated, forearm visible. BR: fingers and thumb show under the gun, firing hand still partly off the bottom edge. **BR body is still near black under the rail at idle** despite WeaponMetal 0.32; no clear improvement on (10). Top rail and scope are lit, so this looks like lighting on the faces rather than the material value (compare task 7's unlit shot, mid grey).
  **22 JPGs** in `docs/playtests/2026-11-06_task11/`, reports in `reports/`.
- 2026-11-06 Claude (desktop), **task (10), `b2d1292`**: build PASS (no compile fixes), no import, no Content changes. "Failed to compile" count **0** in the self-test and both FP logs. Every step ran once.
  Gameplay **146/147**, FP **8/8**, `The camera never sits inside a character...` PASS, `...index finger on the trigger` PASS **1.35 cm**.
  Death camera, verbatim: `FAIL  The death camera watches the body from outside it  -- camera 685.44 cm from the pelvis, view target CameraActor_0, alive 0`.
  **The new camera does not hold the view in this test.** `crucible_shot_death_camera.jpg`, taken 1.2 s after the kill, is a wide shot from the overview position: both soldiers small on the range, about 7 m away, nothing like the 2.8 m follow camera. The check rejects `OverviewCamera`/`ChaseCamera`, and the same name as task (9) at a similar distance fits `OverviewCamera` (spawned earlier in the run, so a later game camera would not normally be `_0`). `ViewOverviewIfUnpossessed` only takes over if the target is the controller or invalid, so after `HandleDeath` calls `PC->SetViewTarget(DeathCamera)` either that line did not run or something cleared the target again. Which is **not established**: this run does not show whether `DeathCamera` was spawned. Suggest logging `GetController()`, the `DeathCamera` name and the view target in `HandleDeath` and on the next tick, and printing whether the failing view is `OverviewCamera`. Vincent's helmet-interior view may or may not be fixed; a dead player's real view is **not verified**.
  **FPS, 1280x720, one run each.** Four bots **132.1** (task 9: 128.9). Fixed FP `_a` **145.3** (task 9: 143.1), `_b` **155.8**. `_b` is a single run; fixed FP has varied about 7% between identical runs, so treat it as no proven gain.
  **Grip, `a_vs_b.jpg` (left `_a` default GripDown 14.5, right `_b` GripDown 12.5, GripForward 48).** Pick **`_b`**, for showing more hand on the gun: on the BR the fingers, thumb and mag well are all in frame, and on the sidearm the whole grip sits in the hand with the forearm visible. `_a` still reads, with the BR fingers at the bottom edge, and keeps the gun larger. Costs of `_b`: smaller gun, sidearm magazine and BR magazine stand out below the hand. In both the BR body is now almost solid black under the rail in idle, so check the lighter wear did not remove the only visible surface detail.
  **25 JPGs** in `docs/playtests/2026-11-06_task10/` (all `_a`, three `_b` frames, `a_vs_b.jpg`, the death shot), reports in `reports/`.
- 2026-11-06 Claude (desktop), **task (9), `731cbc6`**: build PASS (no compile fixes). Import **19 meshes / three LODs / all slots matched**, `M_SB_Character` 105 expressions, 24 `MI_SBC_*`. "Failed to compile" count **0** in the import, self-test and FP logs. Every step ran once, in one sequence, with no other session in the checkout.
  Gameplay **146/147**, FP **8/8**. `The camera never sits inside a character...` PASS.
  Trigger finger, verbatim: `PASS  ...with the index finger on the trigger  -- finger pad 1.43 cm from the trigger (Weapon_BattleRifle_1; hand space: trigger (-7.8,-0.2,-2.8) pad (-9.0,0.0,-3.5) index_01 (-9.3,-0.4,2.9); gun space: trigger (0.0,3.7,-7.0) pad (1.3,3.7,-7.6) index_01 (0.9,3.0,-1.2) hand_r (-8.0,2.4,-5.1) middle_01 (1.3,4.1,-3.7) pinky_01 (0.3,3.2,-8.2) thumb_03 (-0.1,-2.7,-0.3))`.
  Death camera, verbatim: `FAIL  The death camera watches the body from outside it  -- camera 815.88 cm from the pelvis, view target CameraActor_0, alive 0`. The soldier is dead, so the timing fix did what it set out to and rules out the respawn. `ACameraActor` is spawned only by the self-test (`OverviewCamera`, `ChaseCamera`; ChaseCamera is first created in later steps), so this is very likely `OverviewCamera`. By its code `ViewOverviewIfUnpossessed` only takes the view when the target is the controller itself or invalid, so either the overview camera was still the target from the step's `ClearDummies()`, or the view target really was lost for a frame after death. Which of those is **not established**. The second would also affect players, the first would not; player-visible death camera still **not verified** (no death shot exists).
  **FPS, 1280x720, one run each.** Four bots **128.9** (task 8: 106.8, 128.7). Fixed FP **143.1** (task 8: 145.9, 142.1).
  **Shots:** `task8_vs_task9.jpg`, left task (8), right task (9): BR idle, sidearm, reload. BR wear is visibly calmer, though still dark and mottled. The gun holds its screen position as intended. BR: the fingers now show at the bottom edge under the gun, but most of the firing hand is still off screen, so the shots do not show the grip wrapping the BR. Sidearm: sight no longer shows through the glove in this frame; fingers wrap the grip but sit low, with the hand and grip at the bottom of frame. The 1.43 cm is a measured BR value; other guns have no such check.
  **21 JPGs** in `docs/playtests/2026-11-06_task9/`, reports in `reports/`.
- 2026-11-06 Claude (desktop), **task (8), `bff16d8`**: build PASS (no compile fixes). Import **19 meshes / three LODs / all slots matched**, `M_SB_Character` 102 expressions, 24 `MI_SBC_*`, palette values as task (5). "Failed to compile" count **0** in the import log, both self-test logs and all five FP logs.
  **Run validity.** A first attempt was stopped and discarded: another desktop session ran ImportCharacterArt in this checkout at 20:58 during self-test run 1, its save failed on `MI_SBC_Hazard` (file in use by the running game) and it left five `Saved/MI_SBC_*.tmp` files, which are untracked and were left alone. All results below come after one clean import at 21:01. The second default self-test was started directly (same game arguments, own log) because `Tools\SelfTest.bat`, run straight after the first, could not reopen `SelfTestRun.log` ("being used by another process") and skipped the game. Wait a moment between SelfTest.bat runs, or fix that log handling.
  Gameplay **145/147**, both runs identical apart from the distance below. `The camera never sits inside a character...` PASS. FP **8/8** in all five runs.
  Trigger finger, verbatim: `FAIL  ...with the index finger on the trigger  -- finger pad 3.51 cm from the trigger (Weapon_BattleRifle_1; hand space: trigger (-7.2,0.7,-8.5) pad (-7.8,0.3,-5.0) index_01 (-9.3,-0.4,2.9); gun space: trigger (0.0,3.7,-7.0) pad (0.3,3.5,-3.5) index_01 (0.9,3.0,4.5) hand_r (-8.0,2.4,0.6) middle_01 (1.3,4.0,2.0) pinky_01 (0.3,3.2,-2.5) thumb_03 (-0.2,-2.8,5.4))`.
  Death camera, verbatim: `FAIL  The death camera watches the body from outside it  -- camera 747.96 cm from the pelvis` (run 1), `... camera 589.88 cm from the pelvis` (run 2). **Not expected by the task.** The check also needs `A` valid and dead and `PC->GetViewTarget() == A`; both distances pass the > 150 cm part, so one of those is false, and its detail does not say which. Cause not established. The distances differ, so it is not simply the fixed overview camera; the check runs about 2.5 s after the kill and RespawnDelay is 3 s. Print the view target and `IsAlive` in the detail to separate these. Whether the player-visible death camera is fine or broken is **not verified**: no death shot exists (the self-test takes none), so the optional screenshot was skipped.
  **FPS, 1280x720, same scripts.** Four bots **106.8, 128.7** (task 7: 127.2, 128.0). Fixed FP **145.9, 142.1** (task 7: 145.2, 155.2; 2.7% apart this time). The 106.8 repeats the low 108 cluster from task (6) and came from the first game launch after the import; cause not established, so one low run is not evidence of a regression. Variant single runs: `_b` 151.8, `_c` 148.0, `_d` 153.8.
  **Grip shots (BR idle, sidearm, reload), `grip_compare.jpg` = columns _a/_b/_c/_d.** Best overall: **`_a` default**, by a small margin. Sidearm: `_a` has fingers wrapped on the grip with the gun seated; `_b` (lift +3.5) floats the gun above the hand with the magazine showing below; `_c` (lift -3.5) sinks it into the hand, thumb over the slide; `_d` is close to `_a` with the thumb further over the top. **BR: no variant shows the firing hand gripping the gun.** It is off the bottom right, or black behind the gun, in all four, so these shots cannot settle the BR grip. `_c` shows the most hand near the rear sight but pushes the gun down and the ammo panel almost out of frame. Reload frames barely differ. Glove now dark with `sb.FPLight 0`; BR still reads brown-mottled with lighter wear.
  **30 JPGs** in `docs/playtests/2026-11-06_task8/` (all `_a`, three frames each of `_b/_c/_d`, `grip_compare.jpg`), reports in `reports/`.
- 2026-11-05 Claude (desktop), **task (7), `7a6f433`**: build PASS, no Source changes. **Importer fixed** in `Tools/import_art.py`: `MaterialExpressionPreSkinnedLocalPosition` does not exist in UE 5.8, so import stopped. The real class is `MaterialExpressionPreSkinnedPosition`, but it and `PreSkinnedNormal` are vertex-only, so `M_SB_Character` then failed with "Failed to compile Material for platform PCD3D_SM6, Default Material will be used" and "(Node PreSkinnedPosition) External code identifier 'PreSkinnedPosition' is not available in the EMaterialShaderFrequency::Pixel shader". Both now pass through a `MaterialExpressionVertexInterpolator`. The earlier runs on the default material are **invalid and excluded**: `reports/invalid-default-material-runs.txt` is run timing only. The import report does not catch a material that fails to compile; game logs are the only check, so search them for "Failed to compile".
  Final import **19 meshes / three LODs / all slots matched**, `M_SB_Character` built, **24 `MI_SBC_*`** instances, guns/armor bind to `MI_SBC_*`, `T_SB_Wear` imported. `MI_SB_Gunmetal` SHA256 unchanged. All nine final game logs have zero failed-compile/missing-usage/default-material lines.
  Gameplay **145/146**: same failure as (6), now printing: `...with the index finger on the trigger -- finger pad 3.51 cm from the trigger (Weapon_BattleRifle_1; hand space: trigger (-7.2,0.7,-8.5) pad (-7.8,0.3,-5.0) index_01 (-9.3,-0.4,2.9); gun space: trigger (0.0,3.7,-7.0) pad (0.3,3.5,-3.5))`. Pad is 3.5 cm directly above the trigger in gun Z. `The camera never sits inside a character or draws the viewer's own body -- checked every frame` PASS in all runs. FP **8/8** in all seven runs.
  **FPS, 1280x720, each default run twice:** four bots **127.2, 128.0** (task 6: 108.2, 108.3, 127.6). Fixed FP **145.2, 155.2** (task 6: 125.9, 126.2). Fixed FP disagrees by 6.9%; four bots by 0.6%. Background CPU during those two FP runs: NZXT CAM about 14-15 s and cam_helper about 6 s of a 71 s run, zenserver 2 s, nothing else above 1 s, same in both, so load does not explain the gap (`reports/run-load.txt`; CPU totals by process, one GPU sample per run). Why fixed FP rose from (6) is not established. Variant single runs: `_b` 152.2, `_c` 149.0, `_d` 144.2, `_e` 155.3, `_f` unlit 327.8 (unlit is a diagnostic, not a target).
  **Lighting diagnostics (BR idle).** `_f` unlit: gun mid grey with olive panels, glove dark grey, so base colour is right and the black/white look comes from lighting. `_e` `sb.FPLight 0`: glove dark, no longer white, gun barely changes; the fill light causes the glove clipping and is not what lights the gun. `_d` `sb.FPSelfShadow 0`: no visible change from default, so body self-shadow is not the cause. The BR's lower faces stay near black in `_d` and `_e`. Candidate for review: those faces get little scene light or reflection.
  **Wear material:** BR now shows heavy brown/black mottling, much stronger than a wear layer and reading almost as camo; it does replace the flat black. Sidearm has light brown wear and reads well. **Framing:** `_a` default; `_b` moves the gun right and lower, barrel into the ammo panel; `_c` moves it further still, mostly behind the ammo panel with the glow strip nearly off screen. Pick is Vincent's/Claude's. Glove still white at default FPLight; sidearm rear sight still appears through the glove. Crucible `bot_1` faces away and is near black in that shot. Sniper/BR scope screens not separately examined.
  38 JPGs and `reports/` in `docs/playtests/2026-11-05_task7/`: full `_a` set, `_b/_c` idle BR, sidearm and reload, `_d/_e/_f` idle BR and sidearm, `bot_1`. Originals and the invalid runs in `Saved/CharacterVerification-20261105/After7/`. No network/4v4 run, human playtest or main merge in this task.- 2026-11-05 Claude (desktop), **task (6), `fa56e50`**: editor build PASS, no C++ changes (only the existing `RemoteViewPitch` deprecation warning). Narrow import **19 meshes / three LODs / all slots matched**; values ArmorMetal **(0.20,0.21,0.23)** / **0.15** / **0.50**, WeaponMetal **(0.24,0.245,0.26)** / **0.20** / **0.42**, Polymer **(0.06,0.062,0.068)** / **0.00** / **0.62**; read-only check PASS, Gunmetal SHA256 unchanged (`53d2bd0a...7158`). `Tools\CheckWinding.bat`: **all 19 outward**, 0 flipped.
  `Trigger` sockets: all five weapons have one, read from the imported assets (`after6-sockets.txt`), e.g. BR (0, 3.70, -7.00), sidearm (0, 2.40, -4.80). `after6-import.txt` does **not** list them: `describe()` in `Tools/import_art.py` prints only `Muzzle`. Not changed here; adding `"Trigger"` to its tuple fixes the report.
  Gameplay **144/145**. **FAIL** `...with the index finger on the trigger -- finger pad 3.51 cm from the trigger (Weapon_BattleRifle_1)`; limit 2 cm, same value in all five self-tests, so deterministic. Not investigated or tuned. FP **7/7 PASS**. Zero missing-usage/default-material warnings across all eight game run logs.
  **FPS, 1280x720, same scripts.** Fixed FP (Keel, no bots): defaults **125.9, 126.2**; `sb.ArmorSuit 0` **120.1** (single). Before: 113.4 (task 5), 145.7 (task 4). So a repeatable recovery from task (5), still about 20 below task (4). Four bots (Crucible): defaults **108.2, 108.3, 127.6**; `sb.ArmorSuit 0` **67.0, 125.9**. Before: 120.6, 132.2. The requested six runs are 108.2, 108.3, 67.0 and 125.9, 126.2, 120.1. Two extra self-tests were added: suit-off again (125.9) because 67.0 was an outlier, then one more default (127.6) so the committed bot shots are at defaults. Two runs agreeing at 108 did not predict the third at 127.6, so **a single four-bot run cannot show a regression; spread here is about 20 FPS at defaults and 59 suit-off**. The cause of the low runs is unknown; background load was not recorded. **No evidence the suit costs FPS:** 125.9 off against 127.6 on four-bot, and suit-off was lower in fixed FP. Suit-off confirmed by the matte-suit check failing with `MID_MI_Manny_02_Blue_0` in those runs (expected, not counted).
  **Visual review.** Better: the straight index finger through the receiver in after5 is gone. Not confirmed: the BR trigger is out of frame in idle shots, so the finger on it cannot be seen, and the test says it is 3.51 cm away; a lone white fingertip shows on the side of the BR receiver. Sidearm (`idle_sidearm_1`, `crop_hand_sidearm.jpg`): fingers wrap over the slide and the rear sight appears to come through the glove, so "nothing through the gun" is **not met**. **Guns not fixed:** FP BR faces are still near black with clipped white edges (idle and reload); the winding is outward, so correct normals alone did not produce the mid-grey look. Sidearm reads better, lit brown/grey. **Glove still clipped white** at `sb.FPLight` 15. Armor: Keel third-person bot is grey/silver and reads well; Crucible `bot_1` near-black in shot, boots dark. Empty sidearm frame `idle_sidearm_0` is during the swap.
  **25 JPGs** in `docs/playtests/2026-11-04_character_pass/after6/`, including `crop_hand_br.jpg` and `crop_hand_sidearm.jpg` (3x crops of the screenshots). Reports `after6-*` in sibling `reports/`: `selftest` (final default run), `selftest-run1/2`, `selftest-nosuit1/2`, `fp`, `fp-run2`, `fp-nosuit`, `hand-joints` (3 lines: BR, sidearm, BR), `import`, `winding`, `sockets`, `material-verification.json`. Originals in `Saved/CharacterVerification-20261105/After6/`. Local Android config retained and uncommitted. No network/4v4 run, human playtest or main merge in this task. Review needed: trigger finger distance, sidearm grip, FP gun/glove lighting. These results and the committed imported assets are from `fa56e50`; `7ddbc3e` changed the BR/sniper FBX and importer afterwards, so task (7) needs its own import. Task (7) not started.
- 2026-11-05 Codex, **automatic task (5), `aad1a24`**: editor build PASS, no C++ fixes. Narrow import **19 meshes / three LODs / all slots matched**; actual palette values match source. ArmorMetal RGB **(0.20,0.21,0.23)** / metallic **0.15** / roughness **0.50**; WeaponMetal **(0.24,0.245,0.26)** / **0.20** / **0.42**; Polymer **(0.06,0.062,0.068)** / **0.00** / **0.62**. Shared map Gunmetal SHA256 remains `53d2bd0ab8bf4a97ededbcab88db49199e3f4b986db903e47ea25d610fab7158`.
  Caught a real rendering integration failure: first test logged `MI_SB_Polymer ... missing usage flag SkeletalMesh! Default Material will be used in game.` Stopped only that owned test, preserved its log, and took no completed result/FPS from it. Small importer fix enables/saves SkeletalMesh usage on existing/new `M_SB_Surface`, recompiles, then imports as before. This intentionally changes the shared master usage flag, not its graph/parameters or existing usage flags; Gunmetal instance remains byte-identical. Reimport/read-only verification confirms Polymer supports skeletal meshes. Final gameplay and FP logs have **zero missing-usage/default-material-fallback warnings**. No production gameplay C++ or lighting tuning changed.
  Corrected full rerun **144/144 PASS**, including `...over a matte suit ... -- MI_SB_Polymer`; step-camera eye **5.17 cm**, curb **29.95**, capsule frame **8.23**, trail **13.20**. FP **7/7 PASS**. Same actual **1280x720** observations: Crucible four bots **132.2 -> 120.6 FPS** (74 / 76 reported real seconds); Keel stationary FP **145.7 -> 113.4** (20.4 / 20.9 s). These lower single observations warrant follow-up, but do not establish causation or a controlled regression. Initial invalid-rendering run is excluded.
  **Actionable visual diagnosis:** normal FP glove remains overexposed white, now without the mannequin's carbon-fibre pattern. With the only diagnostic setting `sb.FPLight 0`, the same idle view shows a dark matte/cyan-lit glove. This demonstrates the fill light contributes to white clipping; Claude should tune/investigate FP fill/exposure instead of further mannequin tint guesses. The material swap and shader usage are verified. Default light value remains unchanged. Diagnostic FP **7/7 PASS**, raw 120.1 FPS / 19.6 s is a different lighting condition, excluded from the normal before/after pair. Gun surfaces remain very dark overall despite higher grey albedo, with rails/edges visible; mid-grey appearance is partial. Bot suit appears matte dark between plates; backlit body views remain dark, consistent with Claude's review of task (4), not a newly established material fault.
  **23 normal JPGs** in `docs/playtests/2026-11-04_character_pass/after5/`; one labeled fill-off idle comparison in `after5/fill-off/`. Reports `after5-{selftest,fp,import}.txt`, `after5-material-verification.json`, `after5-initial-rendering-fallback.txt`, `after5-fp-filloff.txt` in sibling `reports/`. Originals/full initial failure log retained in `Saved/CharacterVerification-20261104/After5/`. No network/latency/human movement acceptance or main merge in this task. No active jobs/reservations; Claude review requested for lighting and lower FPS observations.
- 2026-11-05 Claude, task (6): trigger blades + `Trigger` sockets on all guns (FBX re-exported), first-person trigger
  finger IK (`FShieldbreakBodyAnimProxy::ApplyTriggerFinger`), hand-joint log at calibration, self-test check for the
  finger. Not compiled.
- 2026-11-05 Claude, task (5): armored soldiers' mannequin slots use `MI_SB_Polymer` (replaces the M_Mannequin glove
  tuning, which had no visible effect); `ApplyPlayerColor` re-runs when the armor state changes, PlayerState or not;
  `WeaponMetal` (0.24, 0.245, 0.26) m 0.2 r 0.42, `Polymer` (0.06, 0.062, 0.068) r 0.62. Not compiled.
- 2026-11-04 Codex, **automatic task (4), `4d1bfa6`**: build PASS, no compile fixes; narrow import **19 meshes / three LODs / no unmatched slots**. Verified the updated existing instances, not merely their presence: ArmorMetal BaseColor **(0.20,0.21,0.23)**, metallic **0.15**, roughness **0.50**; WeaponMetal **(0.13,0.135,0.15)**, metallic **0.30**, roughness **0.40**. Both actual values match `palette.json`, with actual mesh bindings retained. Only two character material instances changed; shared map `MI_SB_Gunmetal` SHA256 remains `53d2bd0ab8bf4a97ededbcab88db49199e3f4b986db903e47ea25d610fab7158`. Codex added three logging lines in `Tools/import_art.py` so the requested import report explicitly records character palette values; no C++/design changes.
  Gameplay **143/143 PASS** under Claude's revised curb-relative camera assertion. Exact step line: eye change **5.75 cm**, curb **29.93 cm**, capsule frame **6.66 cm**, trail **12.63 cm**. This checks a different criterion from task (3); it is not a new production camera behavior change or proof of every frame rate. Sprint **1004.93 uu/s** in its sampling window; slide at 0.15 s **1293.94 uu/s**, faster-than-sprint check PASS. No stuck bots.
  Same desktop, actual **1280x720**: Crucible four-bot observation **128.5 -> 132.2 FPS** (reported **76 / 74 real seconds**); Keel stationary no-bot FP **149.9 -> 145.7** (**19.5 / 20.4 s**). Single script observations, not a controlled benchmark or proven performance gain/loss. FP **7/7 PASS**. Reports and 23 dimension-verified JPGs are in `docs/playtests/2026-11-04_character_pass/after4/` and sibling `reports/after4-{selftest,fp,import}.txt`, `after4-material-verification.json`. Local originals/read-only check under `Saved/CharacterVerification-20261104/After4/`.
  **Visual acceptance remains incomplete:** body armor is still very dark/near-silhouette in the Crucible bot views despite verified lighter palette values, with blue/red accents readable more than surfaces. FP glove is still bright white in the actual idle capture despite the matte parameter changes. Rails/edges and some gun highlights read, but large gun-body areas remain near black; grey/detail goal only partial. BR eyepiece remains dark, retaining the task (3) fix. Do not mark gloves/armor resolved. Runtime material/lighting investigation belongs to Claude's next task. No human feel, network/latency or broader map verification in this task; no main merge. No active desktop jobs or reservations at handoff.
- 2026-11-04 Claude, after task (3) review: mid-grey `ArmorMetal`/`WeaponMetal`, narrow imports refresh them,
  matte gloves (Carbon_CC 0, R_carbon 0.75-0.85, S_carbon 0.15-0.25, diffraction 0) on armored soldiers, step-camera
  check judged against curb height (eye frame change < 0.4 x curb, trail > 10 cm). Not compiled; Codex task (4).
- 2026-11-04 Codex, **task (3), sprint/slide + lighting**: build PASS; no production C++ edits. Imported 19 character meshes, all three LODs/no unmatched slots, new `MI_SB_ArmorMetal` and `MI_SB_WeaponMetal` created and loaded (metallic **0.30 / 0.40**, roughness **0.45 / 0.38**). Found a real reimport failure before gameplay: FBX contained the new palette names, but Unreal retained old `M_Gunmetal` display slot names, so successful imports silently rebound old material. Narrow fix in `Tools/import_art.py`: character reimports opt into FBX conflict reset, normalize display names from `imported_material_slot_name`, then bind the palette; import reports now list actual slot/material paths. Final read-only check confirms new materials assigned and all 19 meshes have three LODs. Shared map `MI_SB_Gunmetal` is byte-identical before/after: SHA256 `53d2bd0ab8bf4a97ededbcab88db49199e3f4b986db903e47ea25d610fab7158`. No map assets or other existing material assets changed.
  Gameplay **142 PASS / 1 FAIL** of expected 143. Sprint **1020.00 uu/s** (previous fixture **924.03**, previous tuning cap 950); slide **1293.60 uu/s at 0.15 s**, faster than sprint PASS; **1014.16 at 0.45 s** (previous fixture **1036.96 / 835.13**). Slide-jump/Momentum Carry and buffered jump pass. Slide distance/duration were not separately instrumented; the ~19% distance/same-duration description remains tuning intent, not a new measured result.
  Lone failure: camera step easing reports eye **5.95 cm**, capsule **7.93 cm**, trail **13.66 cm**, narrowly missing `eye < capsule * 0.75` (rounded values). Preserved report and thresholds. One focused **60 FPS capped** rendered-offscreen presentation run passes **42/42**, eye **11.65 cm** vs capsule **16.45 cm**, trail **16.45 cm**. Different sampling conditions matter; this does not prove the full-run failure harmless or establish perfect camera/physics. Claude should review the assertion and presentation across frame rates.
  Same desktop, verified **1280x720**: four-bot Crucible **130.5 -> 128.5 FPS**, 76 real seconds each; stationary zero-bot Keel FP **146.4 -> 149.9**, reported 20.3 / 19.5 s. Individual script observations, not a controlled benchmark. FP **7/7 PASS**. **23 JPGs** exported to `docs/playtests/2026-11-04_character_pass/after3/`; reports `after3-{selftest,fp,import,presentation60}.txt` plus `after3-material-verification.json` in its sibling `reports/`. Visual review: BR eyepiece dark (white disc resolved), gloves still white, Crucible armor still near-black despite the verified new bindings. Those two visual acceptance items remain open. No human smoothness approval or latency/network test in this task. Original/stale-slot diagnostics remain under `Saved/CharacterVerification-20261104/After3/`. Review handoff only; not merged to main.
- 2026-11-04 Claude, sprint/slide tuning (Vincent: faster sprint, slides farther not longer): SprintSpeed 1020,
  SlideEntryBoost 450, SlideMaxSpeed 1450, SlideBraking 530 (friction 0.35, exit 380 unchanged). New self-test check
  "A slide starts faster than a sprint". Not compiled; covered by Codex task (3).
- 2026-11-04 Claude, lighting pass for the character and guns (after Codex's `9502252`): armor and weapons use new
  palette slots `ArmorMetal` / `WeaponMetal` (same dark grey, metallic 0.3 / 0.4 instead of 0.8: with Lumen off,
  metal showed only reflections and read black in shade); map kits keep `Gunmetal`. The first-person fill light moved
  from 30 cm to about a metre from the eye (`sb.FPLight` 45 cd, radius 250), so the eyepiece and hand no longer burn
  out. Armored soldiers' mannequin gets `RubberBrightness` 0.35, `MetalBrighness`/`PlasticBrightness` 0.4 and a dark
  `CarbonfiberTint`, so the gloves are dark. `sb_kit.write_palette` now merges and keeps CRLF. Not compiled.
- 2026-11-04 Codex, **task (2) follow-up to `eba0b73`**: editor build PASS with no Codex compile fixes; character reimport **19 meshes / three LODs each / all slots matched**. Gameplay **142/142 PASS**, resolving both first-pass failures: curb rise **29.79 cm**, eye frame change **5.46 cm** versus capsule **9.24 cm**, trail **14.26 cm**; buffered jump **891.60 uu/s**, coyote jump **891.67**, expired-window rejection PASS. Existing presentation assertions also pass.
  Same desktop and actual **1280x720**: Crucible four-bot run **125.4 FPS first pass -> 130.5 follow-up** (76 real seconds); Keel no-bot stationary FP **142.6 -> 146.4 FPS** (20.4 / 20.3 s). FP **7/7 PASS**. These are individual script observations, not a controlled benchmark. Full reports: `docs/playtests/2026-11-04_character_pass/reports/after2-{selftest,fp,import}.txt`. **23** JPGs in `after2/`, dimensions verified. FP BR capture confirms lowered/further gun and removed central glow dot; rear scope cap remains pale. Crucible bot captures still show near-black armor despite the distance-field flag change. White gloves remain, as expected before a tint implementation. No claims of resolved character readability, perfect physics, human animation acceptance or visual movement under latency.
  Requested Manny report: `reports/mannequin_material_params.txt` in the same review directory. Both slots and their full parent chains, **80 scalar / seven vector names per material interface**, effective inherited instance defaults, authored master defaults and local overrides (association/index) included. Read-only tool: `Tools/dump_mannequin_materials.py`. First export completed its report but crashed at Python shutdown with transient wrappers retained globally; moved Unreal wrappers into function scope and collected them before shutdown. Final rerun **exit 0, 0 errors / 3 warnings**, complete report verified; first failure log preserved in `Saved/CharacterVerification-20261104/After2/MannyParams-FirstShutdownFailure.log`. No Unreal material assets saved/changed. All original captures/logs retained in the After2 folder. No new network tests required by this task or run in this follow-up. Ready for Claude/master review on this branch, not merged to main.
- 2026-11-04 Claude, fixes after Codex's desktop pass (`b5a09e2`): (1) buffered jump: `Landed()` now only marks the
  jump, and `AShieldbreakCharacter::OnMovementModeChanged` issues `Jump()` after the engine's walking transition has
  reset jump input. (2) Curb fixture: the engine spreads the step-up over frames (9 cm max), so only the climb is
  required; the eye checks are unchanged. (3) Armor pieces and weapon meshes no longer affect distance-field lighting
  (the suit rendered near black in the bot shots). (4) First-person gun sits a little further and lower
  (`sb.FPGripForward` 38, `sb.FPGripDown` 17.5) and the BR/Sniper rear reticle glow is gone. Not compiled.
- 2026-11-04 Codex, **character branch desktop verification**: build PASS after adding the missing `ShieldbreakSelfTestPrivate` namespace import in `BuildPresentationSteps` (no production movement edits). Narrow import **19/19 meshes**, **three LODs each**, no unmatched slots; winding **all outward**. Fixed LOD import's absent commandlet subsystem by running unattended editor mode and using UE 5.8 `StaticMeshReductionOptions/Settings`. Both art launchers share `Tools/ImportArt.ps1`; only the narrow character import was executed. Narrow imports now reuse existing palette materials; initial unrelated material resaves were restored. No map materials, geometry or layout changed.
  Matched desktop script observations, actual **1280x720**: Crucible four-bot gameplay **127.8 FPS before / 125.4 after** (76 real seconds each); Keel stationary first-person, no bots **144.0 before / 142.6 after** (20.3 / 20.4 s). Single observations, not a controlled benchmark. The FP harness previously had no FPS line; opt-in measurement added on main as `0a2f52b` and merged into this branch for both captures.
  Main baseline **136/136 PASS**; branch **140 PASS / 2 FAIL**; FP **7/7 PASS** both. Failures retained: (1) curb rises **29.95 cm**, but the test requires a single-frame capsule change >20 cm; observed **9.05 cm**. Eye easing itself PASS (**5.22 cm** maximum change, **15.28 cm** trail, settles to zero). Review the fixture's extra snap assumption. (2) buffered jump **0.00 uu/s**, genuine takeoff failure. Engine `ProcessLanded` calls `Landed()` before changing movement mode; `ACharacter::OnMovementModeChanged` then calls `ResetJumpState`, clearing the `Jump()` requested by Claude's `Landed`. Move/rework buffer consumption after the walking transition; prediction/replay needs review. No thresholds or production behavior changed to conceal either failure.
  Coyote late jump **891.95 uu/s**, expired-window rejection PASS; interrupted-fade hand speed **210.22 cm/s**, pelvis drift **6.25 cm**, gait continuity PASS. JPGs and exact reports are committed under `docs/playtests/2026-11-04_character_pass/` (23 before + 23 after, all dimensions verified). Review shows armor remains dark in the Crucible in both runs; new model detail is visible, but FPS grip/posing and character readability still need work. Screenshot converter now supports a focused source folder to exclude 1,968 older captures. Local originals/failure logs retained in `Saved/CharacterVerification-20261104/`. Network/latency visual review and human feel acceptance were not rerun for this branch. **Not ready to declare perfect physics/animations or a fully passing release.**
- 2026-11-04 Codex desktop baseline: main `abfe0fa` gameplay **136/136 PASS**, four-bot fixture **127.8 FPS** at actual 1280x720. The requested FP script initially passed 7/7 but had no FPS measurement. Added a 20-second stationary first-person observation to this opt-in test; build PASS, baseline FP **7/7 PASS**, **144.0 FPS over 20.3 s**, actual 1280x720, no bots. The identical harness will be used on Claude's branch. Reports and pre-import captures retained in `Saved/CharacterVerification-20261104/Baseline`.
- 2026-11-04 Claude (cloud, branch `claude/project-thread-ndksis`): **movement feel + character and weapon art v2**.
  Not compiled. (1) `AShieldbreakCharacter::HandleMovementUpdated` eases the first-person camera over steps and curbs
  (`StepCameraOffset`, `sb.StepSmoothing`); crouch changes are excluded. (2) Coyote time: a jump within 0.12 s of
  walking or sliding off a ledge takes off (`UShieldbreakMovementComponent::CoyoteTime`, saved per move,
  `sb.CoyoteTime`). (3) Jump buffer: a jump pressed up to 0.12 s before landing fires on touchdown
  (`PressJump`/`Landed`). (4) Armor v2 (`Art/blender/build_armor.py`, 20.3k tris for the set, was 4.5k) and a
  weapons detail pass (`build_weapons.py`); same bones, sockets and slots. (5) `Tools/import_art.py` adds LODs for
  Weapons and Armor; `Tools/ImportCharacterArt.bat` imports only those folders. New self-test steps: "The camera
  rides over a step instead of snapping", "Coyote time: ...", "A jump pressed just before landing ...". FPS before
  and after: see the Codex task above. Previews: `/mnt/project-files/art/previews/v2/` (Claude's project files).
- 2026-11-03 Codex, induction condenser V2: Blender authoring, narrow one-mesh import and editor builds PASS. New mesh **17,456 triangles**, five material slots, imported bounds match the report. Existing palette entries verified unchanged; two new Spire entries added. Shared material master save side effects from the first import were restored, and the importer now skips existing usage flags; those masters remain unchanged. Original condenser retained under `-SBLegacySpireCondenser`.
  Final Spire tour **29/29 PASS**, six lifts and no stuck bots, **76.3 average FPS** with four bots at verified **1920x1080 / 100%**. Empty-view new/retained observations **101.7 / 102.8 FPS**, one sample each, not a benchmark. New hero minimum 1925 cm leaves **65 cm** against the conservative ordinary-jump/lift head estimate; arbitrary knockback/grenade stacks remain unverified. Bridge/floor close views and the retained model were inspected; the obstructed first floor camera was corrected. Reports: `SpireHeroBuild.log`, `MapArtImport.txt`, `SpireHeroFinalBuild.log`, `SpireHero-herofinal.txt`, `SpireHero-herolegacy.txt`, `SpireHeroGeometryQA.txt`, `SpireHeroTour.txt` under `Saved/Logs`. Proof: `docs/playtests/2026-11-03_spire-condenser-{bridge,floor,legacy}.png`. Full-roster frame pacing, real-team readability and human movement review remain next.
- 2026-11-03 Codex, Spire ceiling framework: four original meshes imported with matching bounds/triangle counts; editor builds PASS. Offline geometry QA passes concave/chamfer analytic volumes, manifold edges, winding and a 70 cm conservative ordinary-jump/lift head clearance. Initial placement tour **29/29 PASS**, no stuck bots, six lift landings checked; final edge chamfers and lamp housings were added afterward and reviewed in clean captures. FP idle/reload/melee/grenade captures reviewed; the existing gun/character finish and grip posing still need polish.
  Final PNG dimensions verified **1920x1080**, screen percentage 100, `-ForceRes`; zero-bot fixed-view observation **111.0 FPS over 19.2 s**. The earlier requested-1080 run was actually 888x500 (223.4 FPS) and is NOT 1080p evidence. Initial 720p architecture on/off observations (168.4 / 182.8 FPS) were single samples and do not establish a benchmark. Reports: `SpireArchitectureFinalBuild.log`, `SpireArchitectureImport.txt`, `SpireArchitectureTour.txt`, `SpireArchitectureFP.txt`, `SpireArchitecture1080.txt` in `Saved/Logs`. Proof: `docs/playtests/2026-11-03_spire-architecture-{spawn,central}.png`. Runtime layout/collision unchanged; arbitrary knockback and grenade stacks remain unverified.
- 2026-11-03 Codex, Spire surface/lighting increment: editor builds PASS, original material/texture import PASS (final import 0 errors / 0 warnings), Spire tour **29/29 PASS** including all six lift landings, Keel tour **27/27 PASS**. No stuck bots in either 75-second fixture. Tours exercised the new cladding/material bindings before the final cosmetic lamp/emission and microstructure tuning; final rebuilt lighting/materials were reviewed in six matched screenshots with no material compile failures. Layout generator/data, collision and movement tuning are unchanged.
  Final fixed-view observation: **175.0 FPS over 19.8 s**, zero bots, 1280x720, rendered offscreen on the RTX 2080 Ti. This is not a controlled before/after comparison or a combat/frame-pacing benchmark. Reports: `SpireLightingBuild.log`, `SpireSurfacesImport.log`, `SpireSurfaceTour-Spire.txt`, `SpireSurfaceTour-Keel.txt`, `SpireSurfaceFinalShots.txt` under `Saved/Logs`. Proof: `docs/playtests/2026-11-03_spire-surfaces-{spawn,central}.png`. New surface source, five Unreal assets and the packed original mask texture are included; no licensed scan content added to Git. Next: overhead structural meshes and player-view/readability review.
- 2026-11-03 Codex integration supersedes older pending-build notes below: editor build PASS; rendered normal-timing offscreen gameplay **136/136 PASS**; controlled 60 Hz presentation **36/36 PASS**; Keel/Spire local joins PASS; 4v4 PASS (20 balanced samples); shield events with configured 80 ms lag / 20 ms variance PASS. Reports: `Saved/Logs/IntegrationBuild.log`, `IntegrationSelfTestFinal.txt`, `SelfTest-Presentation.txt`, `IntegrationNetworkKeel.txt`, `IntegrationNetworkSpire.txt`, `Integration4v4.txt`, `IntegrationShieldNetwork.txt`.
  Initial hidden-window gameplay was **135/136**, gun-kick peak 0.40 degrees and 16.6 average four-bot FPS. The normal-timing offscreen rerun passed with a 1.44-degree kick and 124.2 average four-bot FPS; no code or thresholds changed. These fixtures are not a performance benchmark or proof of low-FPS presentation quality. Preserve both reports (`IntegrationSelfTestInitial.txt` and `IntegrationSelfTestFinal.txt`). User playtesting and the first finished art section remain next.
- Map art kit (branch `claude/project-thread-km43pg`): verified on the desktop 2026-10-30. Build OK, import
  `RESULT OK, 16 meshes`, self-test 126/126, every map tour passes (Sanctum 25/25), Sanctum shots in
  `Saved/Screenshots/Shots`. The imported kit and `Design/maps/Sanctum.png` are committed on the branch. Kit lighting
  notes: the kit ISMs stay out of distance-field lighting (they rendered near black inside its range), and pieces
  laid flush on blocks (Relief, Fascia, Inlay) get `SelfLight` 0.35.
- 2026-11-03 Claude (cloud): **combat feel: no recoil, Halo-style aim assist, hit markers, shield pop** (Vincent's
  request; see `docs/GAME_FEEL.md`). Shots never move the aim. Bullet magnetism applies to every input, slowdown to
  stick and mouse, and tracking pull to the controller only. A setting turns it off. Hit markers come from
  `UShieldHealthComponent::ConfirmHit` for every damage source. The shield pop has a new sound, sparks, a burst shell
  and a view flash. New self-tests: no recoil, magnetism, mouse slowdown, hit-marker flags. Measure FPS before and after.
- 2026-10-29 Claude (cloud): **characters skipping as they move** (Vincent: "not playable"; same branch, PR #5). Not
  compiled here. Two fixes. (1) `ShieldbreakBodyAnimInstance.cpp` `LockRoot` pins the root bone to the ref pose
  after every sample. The Lyra locomotion clips can carry root motion, which nothing extracted, so the body slid
  ahead of its capsule and snapped back on each loop and cross-fade. (2) `ShieldbreakBotController.cpp` `FollowPathTo`
  skips waypoints already passed after each once-a-second repath (bots used to turn back toward the nearest node
  behind them) and rounds corners near a node. New self-test: "Locomotion plays in place" (pelvis drift under 25 cm
  while jogging on the spot). **Please report the measured drift before this change if you can.** It shows whether
  root motion was the cause. If skipping remains, say whether it shows offline with bots or only over the network.
- 2026-10-29 Claude (cloud): **first-person feel and animation smoothing** (same branch, PR #5). Not compiled here.
  `Visuals/ShieldbreakBodyAnimator.*` (first-person bob/sway/lean/sprint/landing/kick), `ShieldbreakBodyAnimInstance.*`
  (fade from snapshot when a fade is interrupted; per-shot upper-body kick), `Weapons/ShieldbreakWeapon.cpp` (kick hooks;
  recoil goes through `AShieldbreakCharacter::AddViewKick`), `Player/ShieldbreakCharacter.*` (eased recoil). Please build,
  run `Tools/SelfTest.bat` (four new presentation checks), and play Keel with bots for a few minutes. Judge whether
  the walk bob, sway and kick feel right. The amplitudes are in `UpdateFirstPersonMotion` and `AddFirstPersonKick`,
  and `sb.FPMotion` scales them all. Details: `docs/SMOOTHING_AND_SHIELD_FEEDBACK.md`.
- 2026-10-29 Claude (cloud): **cover pass on the five enlarged launch maps** (branch `claude/project-thread-1xgiqk`).
  Data only: `Design/maps/shieldbreak_maps.py` adds 20-44 blocks per map, and the regenerated
  `Game/ShieldbreakMapsData.cpp` is purely additive (Crucible unchanged). Not compiled here. Please build, then run
  `Tools/SelfTest.bat` and the map tours (`Tools/MapTour.bat` for Keel, Bastion, Sanctum, Creekbed, Spire, plus
  Keel CTF and Bastion KOTH). Watch for: bots stuck on the new cover, the Sanctum plinth jump checks, Spire's four
  lift landings, and any spawn reported blocked. Screenshot one lane per map. Cover placement rules and the
  before/after openness numbers are in `docs/MAPS.md`.
  The cloud can't push LFS objects, so `Design/maps/*.png` still show the stretched layouts: run
  `python Design/maps/shieldbreak_maps.py` on the desktop and commit the regenerated previews.
- Full manual Settings/Controls/music walkthrough of the merged menu is still
  separate from the automated gameplay and networking results below.
- Further human playtesting should judge movement feel, bespoke FPS poses,
  foot contact/IK, map pacing/cover density, and visual movement under latency.
  Local delayed-packet shield delivery is tested; internet/eight-human play is not.
- Historical requests below are preserved for context, not new outstanding work.

## Current game (this branch)
- Spawn kit is Battle Rifle, Sidearm and grenades. Map pickups are Sniper, Rocket Launcher,
  Rail Lance, Overshield, Aegis and Active Camo. No SMG, no Plasma Rifle, no Shield Shaping.
- Modes: Team Slayer, CTF, King of the Hill, Oddball. Maps: Keel, Bastion, Sanctum, Creekbed,
  Spire, plus the Crucible test layout. Session cap is 4v4 (8).
- Front end is `SShieldbreakMainMenu`: Play (Multiplayer, Host Match, Practice, Back), Join,
  Settings, Controls, Exit. Settings and Controls are the PR #2 screens (graphics, window,
  VSync, frame cap, volumes, FOV, sensitivity, invert, tips, key rebinding). There is one
  `UShieldbreakGameInstance`, in `Game/ShieldbreakGameInstance.*`, for connection recovery.
- Menu music plays on the front end. The cracked-shield emblem is `Content/Splash/Emblem.png`.
- Renderer: the arena's post-process volume now enables Lumen GI and reflections by default,
  overriding the older config defaults. `-SBNoLumen` compares the previous path. Virtual
  shadow maps and motion blur remain off. See `MAP_ART_STYLE.md` for the November 3 lighting work.

### Historical requests (already covered by later PC records, or obsolete)
- **Roadmap item 3: maps** (commit "Map framework and five launch maps"). See docs/MAPS.md for the overview images.
  - Maps are data (`Game/ShieldbreakMaps.h`, generated `Game/ShieldbreakMapsData.cpp` from `Design/maps/shieldbreak_maps.py`).
    `AShieldbreakArena` builds whichever map the GameState's replicated `MapId` names (`?Map=Keel|Bastion|Sanctum|Creekbed|Spire|Crucible`;
    default **Keel**). **When `-SBSelfTest` is on and there's no `?Map=`, the map is Crucible**, so the existing checks keep their layout.
  - New: `AShieldbreakGravLift` (Spire's 4 lifts), built locally on every machine; it launches the character to a landing
    spot (server + owning client).
  - The bot waypoint graph is now generated for any map: a grid scan drops nodes on every walkable surface, with walk links,
    one-way drop links off ledges, and one-way lift links. The log line "<Map> waypoint graph: N nodes, ..." shows the counts.
  - Console `SB_Map <map> <mode>` server-travels to the same level with new options.
  - Please: run each map in Slayer with bots for ~60 s (do bots move around without getting stuck? FPS?); take a few
    screenshots per map; check Spire's lifts land you on the base / bridge; and run CTF on Keel and KOTH on Bastion.
    Layout bugs (gaps, unreachable spots, z-fighting) go to me with coordinates; I fix them in the generator.
- **Roadmap item 2: modes** (commit "Objective modes"). Launch with `?Mode=CTF`, `?Mode=KOTH` or `?Mode=Oddball` (default Slayer).
  Objective modes force teams; kills don't score the team there.
  - **CTF** (`AShieldbreakCarriable` Flag): flags on each base platform ((-3200,0,390) red, (3200,0,390) blue).
    Walk over the enemy flag to take it (you auto-swap to the sidearm; only the sidearm fires; 85% speed). Bring it to
    your own flag *while it's home* to capture (+1). Dying drops it; your team touching a dropped flag returns it;
    it auto-returns after 15 s. First to 3.
  - **KOTH** (`AShieldbreakHill`, 600x600 zone): +1 per second while only one team is inside; the zone moves every 60 s
    through 4 spots. First to 100.
  - **Oddball** (`AShieldbreakCarriable` Ball at (0,800,90)): +1 per second while held; melee only while carrying;
    drops on death; resets after 30 s dropped. First to 100.
  - HUD: mode header, objective markers clamped to the screen edge with distance, a carrier banner, event lines in the
    kill feed (`FShieldbreakKillFeedEntry::bEvent`). Bots play objectives (attack/defend split, carry home, chase
    stolen flags, hold the hill, keep the ball).
  - Please add checks: capture scoring, flag drop/return/auto-return, the carrier fire restriction, hill scoring and
    contesting, ball scoring. Also screenshots of each mode.
- **Roadmap item 1: mechanics and sandbox** (commit "Competitive mechanics pass"). Please build, add checks and screenshot:
  - Shield Shaping is gone: `SetShaping`/`IsShaping`, its tuning and `bIgnoresShieldShaping` are deleted. I removed the
    "Shield Shaping" self-test step and made the arena check count only `Overshield`-type power-ups (small edits to your file).
  - Movement: walk 660, accel 6000, braking 3200, sprint 950.
  - **Power Jump**: when crouched on the ground, Jump starts charging (speed drops to 140) and release launches. A full 0.5 s
    charge gives 1.5x height (Z velocity = 900 * sqrt(1.5) = 1102); a tap is about a normal jump. Uncrouched jumps are unchanged.
  - Spawn kit **BR + Sidearm** (`AWeapon_Sidearm`: 12 damage, headshot x5 on an unshielded target, 12-round magazine).
  - **Rail Lance** (`AWeapon_RailLance`, new `EShieldbreakFireMode::Charge`): hold to charge 0.8 s, release. Full charge
    does 200 (one-hit kill); early release does 66. Charge is timed on the server. 3 shots. Glow orb + whine tell for others.
  - **Aegis** (`AShieldbreakPowerup` type `Aegis`, then `AShieldbreakCharacter::SetUsingEquipment`): a raised barrier blocks
    hitscan (bullets drain `AegisHealth` 200, uptime 6 s) but not rockets, grenades or melee; no firing while raised.
  - **Active Camo** (`AShieldbreakPowerup` type `ActiveCamo`, 30 s): invisible to others when still, shimmering when
    moving or firing; bots only spot it within 450 uu (still) or 1800 uu (moving).
  - Arena: plasma spots are now Rail Lances (60 s); an Aegis sits at (0,-800) (45 s). The SMG and Plasma Rifle classes were deleted after this note; do not add them back.
- **Rocket self-damage (answer to the design question).** Your own rockets now deal 0.4x damage to you
  (`SelfDamageScale`) with 0.65x knockback (`SelfKnockbackScale`), so a rocket jump at your feet from full
  shields costs 88 and leaves ~27 health. Enemies still take the full 220. Please turn the rocket-jump INFO into
  a check: survives from full shield, and lands with 20-40 health.

## Design questions from the PC session (code session to decide)
- (Answered by the code session: self-damage scaled; see Needs verification.) **Rocket jumps kill you without an overshield.** A rocket at your own feet does the full 220 (shield 70 +
  health 45 = 115), so the rocket jump is only survivable with an overshield (then: 34.9 health left and a
  ~2000 uu/s launch, which is very high). If rocket jumping should be a real skill move, consider scaling
  self-damage from your own rockets (e.g. 0.5x, as many arena shooters do) and/or lowering `KnockbackUp` for the
  shooter. Self-test currently checks the overshield case and logs the plain case as INFO.
- **Test harness note:** `AAIController::UpdateControlRotation` zeroes pitch unless focused on a pawn. Bots override
  it, so they're fine; self-test shooters now freeze their AI tick before aiming.

## Verified on the PC
- 2026-11-07 Claude on the desktop, `gun-textures` (local only): **guns polish** (slimmer sniper scope, grip and
  scope wear fixes). Bake 2048: BR 14,584 (NoMag 14,096), Sniper 15,132 (14,768), Sidearm 3,964 (3,832). Import
  clean. Self-test **159/159** twice; FPS was 109.0/107.3 with 4 bots and 125.6 fixed FP while the Claude desktop
  app used ~116 s of CPU per run, so those figures aren't comparable to 128.7/145.8. Shots:
  `docs/playtests/2026-11-07_polish/`.
- 2026-11-07 Claude on the desktop, branch `gun-textures` (local commits only): **guns reshape**, Longshot v4
  sniper + Kestrel v3 sidearm + BR tweaks. Bake 2048: BR 14,584 (NoMag 14,096), Sniper 15,248 (14,884), Sidearm
  3,964 (3,832). Import clean (0 "Failed to compile"). Self-test **159/159**, 128.7 FPS with 4 bots; FP shots
  8/8, fixed FP 145.8 FPS. The `-SBFPShots` pass now also shoots `fp_7_sidearm_idle`, `fp_8_sidearm_reload`,
  `fp_9_sniper_idle` and `fp_10_sniper_reload` after the FPS figure. `render_weapon_closeup.py` takes a weapon name
  and distance factor (`Sidearm 3.4`). Shots: `docs/playtests/2026-11-07_reshape/`.
- 2026-11-07 Claude on the desktop, branch `gun-textures` (local commits only, GitHub suspended): **Vanguard BR v7**
  (swept shell, integrated optic). Bake 2048: LOW 14,632 / HIGH 82,653 tris; NoMag 14,144 + Mag 488. Import clean
  (0 "Failed to compile"). Self-test **159/159**, 129.1 FPS with 4 bots; FP shots 8/8, fixed FP 146.0 FPS. New
  `-SBNoHelp` keeps the F1 controls overlay off for captures; the scope step now also shoots `fp_br_hip` and
  `fp_br_ads_in` (the scope view is already up 0.05 s into the zoom, so it matches `scope_marksman`).
  `Tools/render_weapon_closeup.py` renders a 3/4 Blender close-up mirrored to match Unreal. Shots and reports:
  `docs/playtests/2026-11-07_v7/`. The integrated optic covers ~17% of the hip frame.
- 2026-11-02 Claude, driving the desktop remotely: **Spire and Creekbed redesign** (`Saved\RunR3.bat`, commit
  `b93e9e1`). Build OK, self-test 126/126. Tours: Spire Slayer 29/29 (115 FPS, 66 interior lamps), Spire CTF 39/39,
  Creekbed Slayer 23/23 (114 FPS), Creekbed Oddball 29/29, no bot stuck for 20 s. **Look pass** (`RunR4.bat`,
  `b5c3b9d`): build OK, self-test 126/126, shots `*_r4_*`. The interrupted-fade hand check that missed in R2 passed
  in both runs. The desktop checkout has a local edit to `Config/DefaultEngine.ini`, left alone; the run scripts now
  push with `git pull --rebase --autostash`.
- 2026-11-02 Claude, driving the desktop remotely (`Saved\RunR2.bat`, commit `0c12bef`): **Keel and Bastion
  redesign**. Editor build OK. Self-test 125/126: the miss is "The gun hand moves smoothly through an interrupted
  fade" (fastest hand movement 501 cm/s), unrelated to maps. Tours: Keel Slayer 27/27 (92 FPS, 66 interior lamps),
  Keel CTF 37/37, Bastion Slayer 24/24 (102 FPS), Bastion KOTH 28/28, no bot stuck for 20 s anywhere. Shots in
  `Saved/Screenshots/Shots/keel_r2_*` and `bastion_r2_*`.
- 2026-10-29 Claude, driving the desktop (`desktop-888hmr5`) remotely: **PR #5 built and tested**. The editor build
  compiled first time (only the existing `RemoteViewPitch` deprecation warning). Full gameplay suite **124/126**.
  All new presentation checks pass:
  - shot kick peaks at 1.33 deg and settles
  - recoil is spread (0.65 of 2 deg in the first frame), with the full 2 deg in 0.3 s
  - interrupted fade: hand peaks at 279 cm/s
  - jogging in place: the pelvis wanders 6.3 cm

  The two failures are both "...and launches you upward" in the Rocket jump step (peak up-velocity 0.00; the
  damage itself is right, health 27). **This is not from PR #5.** Main (`eec415c`) and the cover-pass commit fail
  identically when built today (115/117), although Codex recorded 117/117 for `eec415c` on 10-27. The grenade jump
  on an uncontrolled dummy still launches (526 uu/s). The shooter in this step is an AI-controlled dummy whose
  controller tick the test freezes. Moot since then: Vincent dropped rocket jumps (2026-10-29), so own rockets no longer knock you back and the step now checks that.

  Map tours: Keel 23/23 (92 FPS), Bastion 23/23, Sanctum 25/25, Creekbed 23/23, Spire 27/27, Bastion KOTH 27/27.
  Keel CTF first failed 31/33: all four bots stood on their own bases for the whole match with 0 kills. It fails
  the same way before PR #5's bot change. CTF bots split attack/defend on their object id's parity, and this match
  made all four defenders. Fixed in `ae0ef76`, which alternates by rank within the team, and `9a413cd`, where
  defenders move between guard spots every 6 s. Keel CTF is now **33/33** (12 kills, 0 stuck).
  With 4 bots, FPS ran 84-117 across the tours.
- 2026-10-27 Codex desktop: **smoother presentation and visible shield hits**.
  Built on Claude's native animation/first-person rig. Ground movement now blends
  four directional clips continuously, preserves gait phase through turns and
  gait changes, and smooths aim pitch/playback rate. Interrupted actions cross-fade
  for 0.1 s. Ordered movement -> animator -> body/arms ticks and warmed the fixed
  animation set on first spawn. Removed first-person upper-arm plates that were
  crossing the camera; world armor is retained. Further FPS-specific posing and
  foot IK remain polish work, not a claim of AAA parity.
  Client visual corrections use exponential smoothing and 256/384 cm bounds
  (previously 92/140), with 0.1/0.05 s location/rotation windows. Collision, input,
  sprint/jump tuning, server authority and saved-move prediction remain intact.
  Local crouch/stand camera now compensates and eases capsule-height changes,
  with a static-geometry sphere sweep and death-camera exclusion. First camera
  check exposed a 34 cm snap: the usual setter lost its offset inside Unreal's
  deferred capsule movement. Matching the engine's direct mesh-offset pattern
  fixed it. Full-suite frame samples were **2.89/2.86 cm** for crouch/stand;
  these are fixture observations, not a bound for all frame rates/scenarios.
  Added actual absorbed-damage cosmetic events and an original additive Fresnel
  overlay: cyan shield hits (~0.32 s), brighter breaks (0.5 s), gold overshields.
  Health-only hits, recharge and passive overshield decay do not flash. Overlays
  clear after pulses; no permanent extra mesh draws. Hits briefly reveal camo
  during the pulse. Shield break replication supplies a dropped-hit-RPC fallback.
  No shield/health damage math changed.
  UE 5.8 editor builds **PASS**. Full gameplay suite **117/117 PASS**; focused
  presentation suite **17/17 PASS** again after final visual tuning. Tests cover
  gait continuity, interrupted hand continuity, crouch/stand, overlay application,
  fade/cleanup, break, health-only and passive-decay exclusions. Initial reports
  and camera diagnostics remain under `Saved/Logs/Smoothing-*` and `Presentation*`.
  Real local host/client shield regression **PASS** with **80 ms packet lag and
  20 ms variance configured on both processes**, matching all four events and
  one break on authority and remote roles; no health-only/decay events. This is
  delayed local delivery verification, not measured movement quality online.
  Final 4v4 regression **PASS** with host controls/remote rejection, join bot
  replacement, disconnect refill and **20** balanced roster samples.
  Rendered Spire checks cover cyan hit, white/cyan break, gold overshield, normal
  return, and first-person action poses. Fixed capture timing: writing a preceding
  PNG stalled a frame until the short hit expired; capture-settle steps now record
  active hits at ~40 ms. Removed the unnecessary experimental overlay warm-up.
  Reports: `SelfTest.txt`, `SelfTest-Presentation.txt`, `ShieldFeedback-FinalReport.txt`,
  `ShieldFeedback-{Server,Client}.log`, `Smooth4v4-Report.txt`, `ShieldVisualShots.log`,
  `SmoothActionShots.log`. Captures: `docs/playtests/2026-10-27_shield-*.png`.
  See `docs/SMOOTHING_AND_SHIELD_FEEDBACK.md`. No dedicated/internet/eight-human
  verification or controlled performance comparison claimed. Known batch run-end
  log append-sharing messages remain; completed reports and independent checks
  are the evidence.
  Editor captures still show shader-preparation messages; cold shader/PSO pacing
  and packaged performance are not verified by this pass.
- 2026-10-27 Codex desktop: **4x ground-area map pass and Spire modules**.
  Synced merged main at `174ffd3` before editing; both checks of fetched
  `origin/claude/*` found no commits outside main. Preserved Claude's original
  weapons/armor, world art, body/first-person animation and menu/settings work.
  Fixed a unity-build collision between private menu helper namespaces; UE 5.8
  final editor build **PASS**. All five launch maps now have **2x X/Y** and their
  original Z heights: Keel **144x88 m**, Bastion **120x120 m**, Sanctum **152x104 m**,
  Creekbed **112x72 m**, Spire **168x64 m**. All gameplay anchors and supporting
  surfaces transform together. Crucible and movement/jump tuning are unchanged.
  Authoring validation and generated-data equality **PASS** for all six maps.
  Final general gameplay suite **109/109 PASS**. Map/mode tours: Keel **23/23**,
  Bastion **23/23**, Sanctum **25/25**, Creekbed **23/23**, Spire **27/27**,
  Keel CTF **33/33**, Bastion KOTH **27/27**; all seven 75-second four-bot matches
  passed stuck detection and combat checks. Sanctum's test run-up now follows
  the larger plinth edge and still distinguishes normal from charged jumps.
  First Spire run was **26/27**, failing only the shared aim-assist fixture:
  its falling pawns can encounter different map geometry. The fixture now holds
  both pawns stationary in flying mode; thresholds/gameplay assistance unchanged.
  Rerun **27/27**, including all four lift landings (within ~20 cm). First report
  retained as `Saved/Logs/Spire-FirstPass-AimFixtureFailure.txt`.
  Added three original, low-poly Spire meshes (collector, service panel, lift
  collar), import-axis/size/pivot checks, and instanced material usage flags.
  Runtime uses ten collectors, ten panels and four collars with no collision/nav
  influence. Visual check: enlarged Spire overview, readable shaded walls,
  first-person reload/melee/grenade and third-person throw. Current action poses
  still need FPS polish; this is an initial architectural pass, not finished art.
  Captures: `docs/playtests/2026-10-27_expanded-spire.png` and `spire-*` captures.
  Preserved/completed the overhead sketch planner from this chat: actual map data,
  drawing/moving marks, one-metre nudges, independent dimensions, saved sketches
  and direction briefs. Browser checks **PASS** at 320/736 px and in the inline
  runtime; regenerated outputs **PASS**. Defaults show the enlarged current size.
  Keel and Spire local server/client joins **PASS** (30 joined game seconds each).
  4v4 regression **PASS**, including bot replacement/refill, host-only commands
  and **20** balanced roster samples. Connection recovery **PASS**: host loss
  restores retry; failed join retains its address; one retry joins without stale
  errors. Full manual Settings/Controls/music check remains separate.
  No internet, latency, dedicated-hosting or eight-human claim. Bot FPS figures
  are not controlled benchmarks. Reports: `Saved/Logs/SelfTest*.txt`,
  `MapTour-*.log`, `SpireFinalMap.log`, `SpireImport.txt`, `SpirePass*.txt`.
  See `docs/SPIRE_ART_PASS.md`, `docs/MAPS.md`, and `Design/map-planner/README.md`.
- 2026-10-27 Codex: **Connection failure recovery and retry**. Added a persistent
  game instance that retains sanitized feedback and the last host address across
  Unreal's disconnect travel/controller replacement. Failed joins and lost-host
  connections open a usable Join screen; successful joins clear stale errors.
  Pending-driver ownership handles failures with no World and direct startup URLs;
  listen hosts ignore ordinary client departures. No custom reconnect loop or
  automatic retry added, and the Play/Multiplayer layout is unchanged.
  UE 5.8 editor build **PASS**. `Tools/TestConnectionRecovery.ps1` **PASS** with real
  local processes: joined client recovers after host termination; an unavailable
  join retains its address; one subsequent attempt joins a live host with no stale
  widget/game-instance error. Existing 4v4 regression **PASS**, including bot join
  replacement, disconnect refill, host-only controls and **21** balanced roster samples.
  General gameplay suite finished **86/86 PASS** on the unchanged rerun. The first
  run was **85/86**, missing only the existing plain rocket-jump upward-velocity
  sample (0 versus >400); survival/health and overshield launch passed. Both launches
  sampled >1200 on the rerun. No rocket behavior or thresholds changed; a timing
  hitch is plausible but the cause is not established. First report preserved as
  `Saved/Logs/ConnectionGameplay-First.txt` and `ConnectionGameplay-FirstRun.log`.
  Visually verified the 1280x720 timeout retry screen, retained address, readable
  feedback and unclipped actions after a failed direct startup join. Screenshot:
  `docs/playtests/2026-10-27_connection-recovery.png`. Reports:
  `Saved/Logs/ConnectionRecovery-*.log`, `ConnectionRecovery-Report.txt`,
  `Connection4v4-Report.txt`, `SelfTest.txt`; the known batch run-end log append
  sharing messages remain. No eight-human, internet, NAT or dedicated-hosting claim.
- 2026-10-27 Codex: **Desktop build environment ready** at
  `C:\Users\addve\Documents\ChatGPT\Shieldbreak`. Installed and verified UE 5.8.4
  with debugging symbols at `C:\Users\addve\Epic Games\UE_5.8`; VS 2022/MSVC 14.44
  and SDK 26100 built ShieldbreakEditor successfully (exit 0, 103.17 s).
  Gameplay self-test **85/85 PASS**, reported 116.6 average FPS with four bots
  (not a controlled benchmark). Keel and Spire local server/client regressions
  both **PASS**, each with 30 joined game seconds and no arena reference errors.
  4v4 regression **PASS**, with host controls/remote rejection, join replacement,
  disconnect refill and all **21** roster samples balanced within 4v4 limits.
  Visually verified Home -> Play -> Multiplayer -> Done -> Practice -> Keel Slayer,
  then Escape -> Leave confirmation -> Home -> Exit at 1280x720. Unreal Editor
  also opened the project successfully. Per-user engine/file associations and
  desktop game/editor/playtest shortcuts configured; Windows `.uproject` launch
  tested. No assets edited; discarded only editor-generated Android settings.
  Full LFS integrity check passed earlier. About 39 GiB free; no personal files
  or games deleted. Test processes closed. Source gameplay/config unchanged.
  Reports: `Saved/Logs/SelfTest.txt`, `SelfTestRun.log`, `DesktopProjectFiles.log`,
  `DesktopNetwork*.txt`, `ArenaNetwork-*`, `4v4Network-*`, `DesktopVisual.log`,
  `DesktopEditor.log`. Batch run-end log append had file-sharing messages; the
  completed gameplay report and independent network checks above are the evidence.
  Internet hosting/eight-human tests and laptop-only files/preferences remain
  unverified. See `docs/DESKTOP_SETUP.md` for installed tools and setup caveats.
- 2026-10-26 Codex: **Desktop setup, partial** at
  `C:\Users\addve\Documents\ChatGPT\Shieldbreak`. Synced main through `a9ce29b`;
  installed standalone Git 2.56.0.windows.3 / LFS 3.8.1, initialized local LFS
  hooks and commit identity. Full asset `git lfs fsck` passed. Existing VS 2022
  17.14.43 has both required C++ workloads, MSVC 14.44 and SDK 26100; Epic Launcher
  is installed. Actual desktop hardware is 16 GB RAM / RTX 2080 Ti (the 8 GB
  laptop constraints above are historical). UE 5.8 is missing and C: has only
  about 25 GiB free; waiting for user storage choice. No files/games deleted,
  no engine build or gameplay/network tests run here. See `docs/DESKTOP_SETUP.md`.
- 2026-10-26 Codex: **host-only controls + 4v4 roster regression**. UE 5.8 build passed;
  general gameplay suite **85/85 PASS** with a MaxPlayers=16 URL (live session still eight).
  Server RPCs for SB_Bots/SB_Skill/SB_Map now authorize the local host on the authority.
  A real local client sent all three requests; all were rejected and host settings stayed intact.
  `Tools/Test4v4Network.ps1` passed: oversized limit/bot requests still yield balanced 4v4;
  a human joins and replaces a bot (2 humans + 6 bots), then disconnects and the slot refills
  (1 human + 7 bots). All **82 roster samples** kept four per team and at most eight total.
  Runtime cap and bot-slot calculation share `Game/ShieldbreakMatchRules.h` constants.
  Test helpers are opt-in only (-SBNetworkTest), with no test timers in ordinary games.
  Logs: `Saved/Logs/4v4Network-Server.log`, `4v4Network-Client.log`, `HostControlsSelfTest.log`;
  gameplay report: `Saved/Logs/SelfTest.txt`. See `docs/NETWORKING.md` for limits and commands.
  Eight-human/internet play, lobby flow and dedicated administration are not verified here.
- 2026-10-26 Codex: **Multiplayer browser navigation revision**. Play now contains only
  Multiplayer, Host Match, Practice and Back. Multiplayer lists the five maps with their supported
  modes; a second column selects the game type. Host/Practice open this browser before launch.
  Selections persist; Done/Back/Escape return to Play. Fixed doubled style/content padding found
  during visual QA so all maps and action buttons fit at 1280x720. UE 5.8 build passed; in-game
  checks covered the four-item Play screen, opening Multiplayer, the map/type list and unclipped
  layout. Full selection/return/launch click-through remains pending; the timed review auto-closed.
  Screenshot: `docs/playtests/2026-10-26_multiplayer-browser.png`.
  No gameplay/network code changed in this revision; the earlier 84-check and network results
  below remain historical, rather than newly rerun. See `docs/MAIN_MENU.md` for the current flow.
- 2026-10-26 Codex: **main menu + initial 4v4 foundations**. UE 5.8 build passed; gameplay
  self-test **84/84 PASS**, exit code 0. Keel and Spire listen-server/client regressions both
  **PASS**, with 30 game seconds joined on each map and no arena network-reference errors.
  Main menu offers Play (map/mode, Host/Practice), Join by address, graphics presets and Exit;
  Escape opens the in-match menu. Session configuration is eight human slots, with bots capped
  to remaining slots and removed before assigning an arriving human's team.
  Efficiency: no match-rule tick or arena/bot/objective creation in the front end; menu labels
  update on events instead of allocating text from per-frame bindings. PlayTest.bat explicitly
  opens a Keel Slayer match so the new default menu does not change its purpose.
  Visually inspected home/Play at 1280x720 and clicked Play/map cycling (Keel -> Bastion).
  Full Host/Join/Settings/Leave click-through, gamepad navigation, and eight-human/internet
  tests are still pending. See `docs/MAIN_MENU.md` and `docs/playtests/2026-10-26_menu.png`.
  Gameplay report: `Saved/Logs/SelfTest.txt`; run: `Saved/Logs/MenuGameplaySelfTest.log`.
  Bot run averaged **10.9 FPS** under this machine's current load; this is not a controlled
  benchmark and no gameplay FPS improvement is claimed. Network logs: `Saved/Logs/ArenaNetwork-*`.
  Earlier arena fix was pushed as `e5ed484`.
- 2026-10-25 Codex: baseline build succeeded and mechanics self-test **79/79 PASS** before changes.
  Reproduced the listen-server bug locally: `FNetGUIDCache::SupportsObject` rejected arena
  `StaticMeshComponent_*` movement-base references after a client joined. Fixed by spawning the
  local arena with a deterministic map-specific name and giving each collision piece a deterministic
  layout-index name; both actor and pieces are explicitly net-addressable before construction/registration.
  Geometry remains locally built, with no geometry replication added.
  `Tools/TestArenaNetwork.ps1 -Map Keel` and `-Map Spire` both **PASS**: client joins, both sides build
  the selected map, and the client runs for 30 game seconds without arena network-reference errors.
  These are headless functional tests, not visual or latency tests. Keel's client logged a saved-move
  backlog during startup on this 8 GB machine. Logs: `Saved/Logs/ArenaNetwork-<Map>-Server.log` and
  `ArenaNetwork-<Map>-Client.log`. Two stable-network-path checks added to the gameplay self-test.
  Post-fix gameplay suite **81/81 PASS**, exit code 0, with 4 bots averaging 28.6 FPS.
  Report: `Saved/Logs/SelfTest.txt`; run log: `Saved/Logs/ArenaFixSelfTestRun.log`.
- 2026-10-22 `ab39f6f` (objective modes `5116512`; maps `dd66cf7` had not landed on the PC yet), **all three objective
  modes PASS**: CTF 12/12 again, **KOTH 6/6** (bots actively play the hill, 29-23), **Oddball 8/8**. Bots also captured
  a flag in the CTF bot match.
- 2026-10-22 **first 2-window listen-server test** (`Tools/ListenTest.bat`): the client connected ("Welcomed by
  server") and weapons replicated. **One real issue** in the server log: the arena's runtime-built floor and wall
  pieces can't be referenced over the network (they aren't stably named/replicated, so the client can't resolve
  them). Not yet investigated further; this goes to the code session (`AShieldbreakArena`). Screenshots from that run:
  `docs/playtests/2026-10-22_listen_test_a.jpg`, `_b.jpg`. They also show the open lighting problem: walls in
  shadow render nearly black.
- 2026-10-21 `c49f9a7` (objective modes `5116512`), **CTF: 12/12 PASS**: both flags spawn home; walking over the enemy flag
  takes it and swaps to the Sidearm (which may fire); capture at your home flag scores +1 and sends the flag home; dying
  drops it; a defender's touch returns it; a dropped flag auto-returns at 15.0 s; 4 bots join and fight (4 kills in 75 s,
  0-0 on captures). KOTH and Oddball checks are written but not run yet (the first mode batch stopped after CTF; fixed in
  `ab39f6f`).
- 2026-10-21 `c8a8876` (mechanics pass `e85654d` + rocket self-damage `458b8d7`): compiled clean first time; self-test
  **78/79**. All new checks pass: spawn kit BR + Sidearm; walk 660 reached in <0.25 s; Sidearm body 12 / unshielded
  headshot kill; Rail Lance early release 66 (survives) / full charge kills; Aegis pickup equips, raised barrier stops
  hitscan (barrier 0.90) and lowering lets bullets through; Active Camo 29.7 s; arena has 2 Rail Lances, 1 Aegis, no
  SMG/Plasma pickups; rocket jump from full shield leaves 27 health and launches 1330 uu/s. The miss was the Power Jump
  speed check sampling a frame late at 17 FPS (1038 vs normal 830 = x1.25, i.e. ~1.5x height): the mechanic is right,
  the check now compares against the normal jump. 17.6 FPS with 4 bots.
- 2026-10-21 `58d28e5` (power weapons + Overshield `d1204c4`): self-test **59/59 PASS**. New checks: arena places
  2 snipers, 1 rocket launcher, 1 Overshield; sniper body shot 60, two kill, headshot kills through full shield;
  rocket spawns ahead, direct hit kills, shooter 700 uu away unharmed; rocket explodes on its own at 6.1 s;
  Overshield grants 140, decays 1.99/s, drains before the shield, orb respawns on its timer; rocket jump with an
  overshield survives and launches (see design question above). Red/blue mannequins visible in bot screenshots.
  13 FPS with 4 bots (first run after the build compiled new shaders and dropped to 6 FPS; one Vent-timing check
  flaked at that frame rate and passed on both later runs).
- 2026-10-21 `716fd64`: self-test **37/38** (new Team Slayer checks pass: teammates take no damage with
  friendly fire off, own explosives still hurt, enemies take damage). The one miss was a frame-rate-sensitive
  threshold in the Momentum Carry air-speed check, now relative to take-off speed. Third-person screenshots
  confirm red/blue mannequins, rifles in hand, running/crouch animation and ragdoll deaths. ~24 FPS with 4 bots.
- 2026-10-21 `2a586f6` (includes Team Slayer `dae211e`): self-test **34/34 PASS**, ~15 FPS with 4 bots on
  Intel Iris Xe at the auto-detected scalability.

## Known issues / backlog
- **Unification desktop results** are recorded above. A complete manual pass of the
  Settings/Controls screens and music remains separate from the automated tests.
- **Imported Lyra Blueprints were left in place.** `Weapons/B_Weapon`, `Weapons/GA_*`,
  `Weapons/*/B_*`, the Lyra anim blueprints, and `FootstepEffectTagModifier` log missing
  Lyra-type errors. Content here is Git LFS pointers, so inbound asset references could not
  be read. `docs/ASSET_CREDITS.md` and the packaging notes say anim modifiers and layers
  are still referenced by animations that the game loads. They were not deleted.
- **Performance:** the Iris Xe laptop history is about 15â€“35 FPS. The desktop (RTX 2080 Ti)
  reported about 116 FPS on main's last self-test. That number is not a result for this branch.
- **Bots:** locomotion is single-node sequence swapping. PR #2 added `UShieldbreakBodyAnimInstance`
  as a step toward a real anim blueprint; blend spaces and aim offsets are still open.
- **Arena art:** layouts are still code-built. Original weapon, armor, trim and world materials
  from PR #2 load by path when the assets are present and fall back to flat colours otherwise.
- **Multiplayer:** movement under latency, long sessions, NAT, matchmaking, dedicated hosting
  and eight-human play are not verified. Do not claim them.
- **Lighting:** the near-black shadowed-wall bug is addressed in config and in the arena fill
  light on this branch. Confirm it visually on the desktop; it was not re-run here.

## Reload polish (Claude, 2026-11-11, branch `claude/project-thread-cj978d`): DONE, desktop released
Re-keyed the rifle reload in `Visuals/ShieldbreakViewmodelMoves.cpp` only. The gun moves continuously (strip yank, tips toward the returning hand, dips before the push, seat kick with a damped rebound, settle overshoot). After the seat, the hand heel-pushes the magazine and slides forward to the forend instead of opening splayed. The open-finger curls are relaxed. The shared reload lift envelope is widened from 15% to 20% at each end, so all reload styles ease a little more. Magazine event times, gameplay timing, art and audio are unchanged.
Build PASS. Focused moves **15/15**. Clipping **3/3**. Full gameplay **177/177**. FP captures **9/9**. FPS, fixed-view Keel back-to-back under the same evening load: old keys **119.6**, new **125.0**, so no regression. The morning **185.6** reading on the old keys shows the drop comes from background load. An earlier clipping run is invalid: another session switched the checkout to a Keel branch while it ran. Evidence: `docs/playtests/2026-11-11_reload_polish/`. Not yet approved by Vincent. No jobs running, no files reserved: **done**, the queued desktop jobs may start.
## Desktop control + Fab packs (Claude, 2026-11-15, no branch, no repo changes): DONE, desktop released

Computer-use is refused in project-thread sessions (the approval card never reaches Vincent), so Claude now drives GUI apps with `C:\Users\addve\.claude\desktop-automation\desk.py` (screenshots + mouse/keyboard; Vincent approved it in writing for the Epic Games Launcher, Fab, Unreal Editor and Blender; method in project memory `desktop-gui-control`). Added via the Launcher to the staging project `Documents\Unreal Projects\WraithStaging` (outside the repo): **Modular Scifi Mechanic Base** (5.6 build, `Content/Modular_Scifi_Mechanic_Base`, 706 MB) and **Modular SciFi Season 1 Starter Bundle** (5.4 build, `Content/StarterBundle`, 1.9 GB). Both show Installed; not yet opened in 5.8. No builds run, no files reserved: **done**, the Keel thread may take the desktop.
