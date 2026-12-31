# Battle Rifle Conversion & Grip Checklist (Tripo Pilot)

End-to-end checklist for converting Vincent's Tripo3D Battle Rifle GLB into Shieldbreak's game-ready Battle Rifle (`SM_SB_BattleRifle`), solving first- and third-person hand grips, importing, testing, and capturing review shots.

> **Standing gates:**
> - **Vincent generates and selects the GLB.** Never spend Vincent's Tripo or Higgsfield credits without his explicit OK.
> - **Reload-dependent `_NoMag` work waits on Vincent's reload approval.** Reload visuals are not yet approved by Vincent; do **not** split or author `SM_SB_BattleRifle_NoMag.fbx` / `SM_SB_BattleRifle_Mag.fbx` (or modify reload animations) until he reviews and approves reload visuals.

---

## 1. Intake & Licence Gate

- [ ] **Receive GLB from Vincent** (kept locally on the desktop, e.g. under `Documents\`; **do not commit the raw GLB** to Git).
- [ ] **Confirm Tripo licence:** verify the GLB was generated on a paid Tripo plan with commercial use (same as `SK_SB_Soldier2`) and plan the attribution entry for [ASSET_CREDITS.md](ASSET_CREDITS.md).
- [ ] **Silhouette & IP check:** original sci-fi design only — never copy or trace Halo weapon silhouettes, and avoid red/blue accent paint (match white/graphite ceramic + amber trim).
- [ ] **Record baseline FPS** on `main` (idle desktop): 4-bot match (Crucible + Keel) and Keel 1080p first-person fixed view.

---

## 2. Blender Conversion (`GLB -> FBX + PBR Textures`)

Follow the same Blender 5.3 conversion pattern established by `Art/blender/import_tripo_soldier.py` (using a dedicated Battle Rifle conversion script or Blender pass):

- [ ] **Import GLB in Blender 5.3** (`--factory-startup`).
- [ ] **Orient & scale to Unreal weapon space (cm):**
  - Barrel pointing **`+Y`**, up **`+Z`**, shooter's right **`-X`** (matching `Art/blender/pose_grips.py` and `SM_SB_BattleRifle`).
  - Scale and position the receiver/grip/muzzle to match existing Battle Rifle bounds (`Art/Export/Weapons/weapons_report.txt`: `X -3.5..3.5`, `Y -39.1..58.7`, `Z -17.5..17.1`) so muzzle, shell-eject port, scope alignment, and third-person attachment stay consistent.
- [ ] **Decimate & bake:**
  - Reduce LOD0 to game budget (~12k–15k tris; current `SM_SB_BattleRifle` is 14,896 tris) while preserving Tripo's UV atlas.
  - Bake DirectX tangent-space normal map from the high-poly source if needed.
  - Ensure clean outward winding (`Tools\CheckWinding.bat`).
- [ ] **Material slot & textures (for `M_SB_WeaponPBR`):**
  - Assign a single material slot named **`M_SBW_BattleRifle`** (auto-bound to `MI_SBW_BattleRifle` by `Tools/import_art.py`).
  - Export 2K PBR maps to `Art/Export/Textures/Weapons/`:
    - `T_SB_BattleRifle_BC.png` (base colour; check light ceramic albedo works with `M_SB_WeaponPBR` `WhiteLift`)
    - `T_SB_BattleRifle_ORM.png` (R = AO, G = Roughness, B = Metallic)
    - `T_SB_BattleRifle_N.png` (DirectX tangent normal)
  - Retint/desaturate any red or blue emissive/paint accents to amber/neutral.
- [ ] **Export full mesh:** write `Art/Export/Weapons/SM_SB_BattleRifle.fbx`.
- [ ] **Defer reload-dependent `_NoMag` split (blocked on Vincent reload approval):**
  - `AShieldbreakWeapon` (`Source/Shieldbreak/Weapons/ShieldbreakWeapon.cpp`) swaps to `SM_SB_BattleRifle_NoMag` + `SM_SB_BattleRifle_Mag` (requiring a `Magazine` socket on `NoMag`) only for first-person split-magazine reloads.
  - **Do not author or replace `_NoMag` / `_Mag` for the Tripo BR until Vincent approves reload visuals.** For the pilot review, evaluate the full `SM_SB_BattleRifle` mesh (and note in review notes if existing `_NoMag` is temporarily bypassed/unmatched during reload).

---

## 3. Import into Unreal

- [ ] Run the narrow weapons importer:
  ```powershell
  powershell -ExecutionPolicy Bypass -File Tools\ImportArt.ps1 -Folders Weapons
  ```
  *(Note: `ImportArt.ps1` validates LOD count across both `Armor` and `Weapons`, so exit code 1 on a narrow `-Folders Weapons` run is the known Armor count check — inspect `Saved\Logs\ImportArt.txt` directly.)*
- [ ] Check `Saved\Logs\ImportArt.txt`:
  - `SM_SB_BattleRifle` imported with **3 LODs** and matched slot `M_SBW_BattleRifle` -> `MI_SBW_BattleRifle` on `M_SB_WeaponPBR`.
  - Zero `"could not connect"`, `"FAILED"`, or `"unmatched slots"` lines.
- [ ] **Revert import noise:** discard unrelated re-saves and the Android block `ImportArt` adds to `Config/DefaultEngine.ini`.

---

## 4. Dump Grip Data (`Tools/DumpGripData.bat`)

Once the new `SM_SB_BattleRifle` asset is imported into `Content/`, dump the updated gun triangles alongside the skinned hand, arm, and idle-pose data:

- [ ] Run:
  ```bat
  Tools\DumpGripData.bat
  ```
- [ ] Check `Saved\GripData\log.txt` (and `Saved\Logs\DumpGripData.log`) for clean export of `BattleRifle` geometry.
- [ ] **Never commit `Saved\GripData`** — it contains extracted Epic mannequin geometry and is strictly local-only.

---

## 5. Solve Hand Grips (`Art/blender/pose_grips.py`)

Run the offline grip solver against the dumped geometry to re-seat both hands (palm, fingers, and trigger finger pad) on the new Battle Rifle mesh:

- [ ] Run Blender headless for `BattleRifle`:
  ```bat
  "C:/Program Files/Blender Foundation/Blender 5.3/blender.exe" -b -P Art/blender/pose_grips.py -- Saved/GripData BattleRifle
  ```
- [ ] Verify updated outputs:
  - `Art/blender/grip_poses.json`
  - `Source/Shieldbreak/Visuals/ShieldbreakGripPoses.inl`
- [ ] Inspect solver renders in `Saved\GripData\renders\` to confirm:
  - Left (support) hand rests cleanly on the forend without sinking into the handguard.
  - Right (trigger) hand wraps the pistol grip with trigger finger on the trigger.
  - No finger-through-gun crossings in first or third person.

---

## 6. Build, Self-Test, Capture & FPS Check

- [ ] **Build editor:** `Tools\BuildEditor.bat` (`-MaxParallelActions=2`) compiles cleanly with the updated `ShieldbreakGripPoses.inl`.
- [ ] **Hands & grip verification:**
  - Quick check: `Tools\SelfTest.bat -SBTestFilter=Hands`
  - Full check: `Tools\SelfTest.bat` (must pass `Hands never pass through guns` with 0 crossings; use `sb.GripPoses 0` vs `1` only for A/B debugging).
- [ ] **Capture review shots:**
  - Offline 3/4 close-up:
    ```bat
    python -I Tools\render_weapon_closeup.py Art\Export Saved\Screenshots\br_closeup.png BattleRifle
    ```
  - In-game first-person & scope shots (keep F1 overlay off with `-SBNoHelp`):
    ```bat
    Tools\SelfTest.bat -SBFPShots -SBNoHelp -SBShotTag=tripo_br
    ```
    plus `-SBGunLookShots` on Keel to check `M_SB_WeaponPBR` sheen (`sb.FPSheen 0.75`), amber pulse, and Marksman scope alignment.
  - Third-person shots of both white and black teams holding the Battle Rifle.
- [ ] **First-person framing check (Vincent standing rules):**
  - Left (support) hand clearly visible on the rifle front.
  - Trigger hand mostly off-screen.
  - Gun sits level and lower right; no blocking of the centre reticle; no blown-out top faces.
- [ ] **FPS before vs after (idle desktop):**
  - 4-bot match (Crucible + Keel) and Keel 1080p fixed view — **zero FPS regression**.
- [ ] **Handoff & PR:**
  - Save contact sheet / before-after shots under `docs/playtests/<date>_tripo_battle_rifle/`.
  - Update `docs/ASSET_CREDITS.md` (Tripo commercial licence) and `docs/COORDINATION.md` (actual test results + FPS).
  - Commit only the intended assets and code (Git LFS for `.uasset` binaries; never `Saved/GripData` or the raw GLB) on a new branch from `main` for Vincent's visual sign-off.
