# Private Release Checklist

Actionable pre-flight checklist for cutting a **private playable Win64 build** of Shieldbreak (`Saved\Packaged\Windows\Shieldbreak.exe`) for Vincent and invited testers. For public store/legal gates (Steam/itch.io, age rating, trademark, Shipping config), see [RELEASE.md](RELEASE.md).

---

## 1. Pre-Flight & Packaging

- [ ] **Visual Studio 2022 C++ toolchain healthy** on `DESKTOP-888HMR5` (`Tools\BuildEditor.bat` runs without the temporary `UE_SDKS_ROOT` workaround).
- [ ] **Git LFS intact:** run `git lfs pull` and confirm `Content/` contains real binary assets, not LFS pointer stubs.
- [ ] **Editor build clean:** `Tools\BuildEditor.bat` (`-MaxParallelActions=2`) exits 0 with no new errors.
- [ ] **Art imports current:** if `Art\Export` changed, run `Tools\ImportArt.bat` (or narrow importer) before packaging so `Content\` is up to date. Revert unrelated re-saves and `Config\DefaultEngine.ini` Android import noise.
- [ ] **Standalone package built:** run `Tools\Package.bat` (`RunUAT BuildCookRun Win64 Development`).
- [ ] **Cook errors audited:** inspect `Saved\Logs\PackageErrors.txt`. Every `Error:` line must belong strictly to the known unused Lyra GAS/Blueprint set (`Weapons/B_Weapon`, `GA_*`, `ABP_*`, `FootstepEffectTagModifier`, etc.); investigate any Shieldbreak error before sharing the build.
- [ ] **Direct URLs & self-test preserved:** confirm explicit match URLs (`?Map=Keel?Mode=Slayer`, listen-server URLs) and `-SBSelfTest` still bypass the startup menu cleanly.

---

## 2. Cold Launch & Front-End

- [ ] **Cold launch verified:** start `Saved\Packaged\Windows\Shieldbreak.exe` with no Unreal Editor running (and ideally on a clean Windows PC without Unreal installed, or with cleared local saved/shader cache).
- [ ] **Window, icon, splash & shader prep:** verify window title/version (`Config/DefaultGame.ini`), cracked-shield app icon and splash screen, and that first-launch shader compilation does not stall or drop the player into a broken match (Play held or clear shader-prep state until ready).
- [ ] **Main menu layout (Vincent standing rules):**
  - Home shows `Play`, `Join`, `Settings`, `Controls`, `Exit`.
  - `Play` shows only `Multiplayer`, `Host Match`, `Practice`, `Back` (no map/mode pickers on `Play`).
  - Cracked-shield emblem is preserved as is.
  - Unreal Engine & Lyra footer credits (wired in the menu pass) render legibly and without clipping at 1280x720 and 1920x1080.
- [ ] **Full menu click-through:**
  - `Multiplayer` browser lists all 5 maps (Keel, Bastion, Sanctum, Creekbed, Spire) x 4 modes (Slayer, CTF, KOTH, Oddball) and retains selection.
  - `Host Match` starts a listen server (8-slot / 4v4 cap).
  - `Practice` starts a local 4v4 match with 7 bots.
  - `Join` accepts IP/hostname (+ optional port, default `7777`) and recovers cleanly to Join Match with retained address on failed join or lost host.
  - `Settings` (sensitivity, FOV, invert, tips, graphics quality, resolution scale, display mode, VSync, frame limit, master/music volume) and `Controls` (rebind + Escape cancel) save and apply.
  - In-match `Escape` menu (`Resume`, `Leave Match` with confirmation, `Settings`, `Controls`, `Exit`) works via keyboard and controller View/Menu button.

---

## 3. Packaged Keel Visual Parity with Editor

Compare the packaged build on Keel against the editor baseline (`Tools\KeelShellShots.bat` / `-SBHeroShots` and `docs/playtests/2026-12-23_keel_beauty/`):

- [ ] **All Keel assets cooked:** no default checkerboard/grey fallback materials; shell kit (`SM_SB_Kit_KeelShell_*`), depth pieces, beauty-pass pods/columns/plinths/consoles/panels, and `MI_SB_*` materials match the editor.
- [ ] **Lighting & palette match:** graphite + purple accents, warm architectural lamps (lights housed in fixtures, no blown-out canopy or console screens), clear door exits.
- [ ] **Space windows clean:** either approved `M_SB_KeelPhotoSpace` or safe `M_SB_KeelDeepSpace` fallback renders cleanly — no untextured placeholder discs or crescents moving with the camera.
- [ ] **Team & HUD rules intact:** white vs black armour (`SK_SB_Soldier2_Body` + `SK_SB_Soldier2_FPArms`) with amber visor/trim; **no red or blue** on teams or HUD; Shield Crown HUD and scope optics v2 render cleanly; first-person left (support) hand sits on the forend with no gun clipping.

---

## 4. Gameplay Self-Test & FPS Targets

Run on an idle desktop (`DESKTOP-888HMR5`, sequential — never overlap expensive runs):

- [ ] **Full self-test:** `Tools\SelfTest.bat` passes (latest merged baseline on `main`: **229/229**, including `Hands never pass through guns`). If a cold worktree misses reload pose samples on run 1, rerun once before calling it a regression.
- [ ] **Keel first-person fixed-view FPS (1080p): `>= 78.1` FPS.**
  - *Context:* pre-beauty-pass baseline was **78.1 FPS**; the Dec 23 beauty pass dropped it to **69.5–74.1 FPS**. Winning back `>= 78.1 FPS` is required before calling Keel release-ready.
- [ ] **4-bot match FPS (no regression):** measure 4-bot match average FPS on both Crucible (recent baseline ~154–158 FPS) and Keel (recent baseline ~110–127 FPS) under matching idle desktop load. Record before/after numbers in `docs/COORDINATION.md`.
- [ ] **Core feel spot-check:** no recoil ever, Halo-style aim assist, hit markers, shield pop, any-angle sprint/slide (`1020` / `1450`), grenade throw (`2500`) and grenade jumps working (no rocket jumps, no grenade cooking).

---

## 5. Network Scripts (Local vs Untested)

Build the editor target first, then run each script sequentially:

- [ ] `powershell -ExecutionPolicy Bypass -File Tools\TestArenaNetwork.ps1 -Map Keel` (and `-Map Spire`) — local listen-server/client join.
- [ ] `powershell -ExecutionPolicy Bypass -File Tools\Test4v4Network.ps1` — 4v4 / 8-slot roster, session capacity, bot reconciliation, host-only match commands.
- [ ] `powershell -ExecutionPolicy Bypass -File Tools\TestConnectionRecovery.ps1` — host-loss, failed-join, and retry flow.
- [ ] `powershell -ExecutionPolicy Bypass -File Tools\TestShieldFeedbackNetwork.ps1` — replicated shield impact feedback under simulated latency/jitter (default 80 ms / 20 ms).

> **Honesty boundary (do not overclaim):** The scripts above verify **local single-PC** headless server/client joins only. They do **not** verify:
> - Internet reachability, NAT traversal, or relay/join-code connectivity
> - Online matchmaking or dedicated server hosting
> - Two separate PCs on a real LAN (must be tested separately)
> - Full **8-human** matches (human-only load, voice/chat, real-world jitter)
>
> Never claim any of the above in release notes or `docs/COORDINATION.md` until actually executed and logged.

---

## 6. Known-Issues Log (Include with Private Build Notes)

Track and disclose these accurately when handing off a private build:

| Issue | Status / Impact | Notes |
|---|---|---|
| Keel 1080p fixed-view FPS | Open | Dropped from 78.1 to 69.5–74.1 FPS in the Dec 23 beauty pass; FPS trim must restore `>= 78.1`. |
| Desktop VS 2022 toolchain | Open until confirmed | `C:\ProgramData\Microsoft\VisualStudio\Packages` was empty on Dec 23 ("No valid Visual C++ toolchain"); repair required for standard `BuildEditor.bat` / `SelfTest.bat`. |
| Intermittent self-test flakes | Known | `A body killed over another dead body lands on it` (1/3 pass on Dec 23), `The camera never sits inside a character` (bot match), `A hit jolts the first-person gun` (frame-rate dependent). |
| Unused Lyra cook/load errors | Known / benign | Lyra GAS Blueprints and `FootstepEffectTagModifier` log errors (`Package.bat` uses `-IgnoreCookErrors`). |
| Development vs Shipping build | Known | Private builds use `Development` (larger footprint, console available, slower first-launch shader compile). |
| Untested areas | Untested | Real-controller feel check, 2-PC LAN test, internet/NAT/relay play, 8-human match, clean non-UE PC minimum-spec test. |

---

## 7. Pending Vincent Gates

Do **not** ship past or assume sign-off on these items without Vincent's explicit approval:

1. **Keel space windows:** NASA imagery has not been downloaded on the desktop yet (`Tools\DownloadSpacePhotos.ps1`, `Tools\MakeKeelPhotoSpace.bat`). Vincent must approve the photoreal window look (or pick an alternative approach if photoreal falls short).
2. **Reload visuals:** technically complete on `main` history, but **not approved by Vincent**. Do not build on reload animations or split-magazine (`_NoMag`) weapon work until he reviews and approves them.
3. **Tripo Battle Rifle:** Vincent runs Tripo generation and selects the GLB himself (never spend his Tripo/Higgsfield credits). Once delivered, follow [BATTLE_RIFLE_CHECKLIST.md](BATTLE_RIFLE_CHECKLIST.md).
4. **Fab & third-party licences:** confirm every shipped asset is compliant and recorded in [ASSET_CREDITS.md](ASSET_CREDITS.md) — specifically:
   - Epic / Fab Standard Licence content (Lyra, Electric Dreams Megascans): cooked inside Unreal pak only; never distribute raw Epic assets or `Saved/GripData`.
   - Tripo3D assets (`SK_SB_Soldier2` and future Battle Rifle): confirm paid commercial plan coverage and keep raw GLBs out of the repo.
   - Any newly added free assets (Poly Haven, Quaternius, NASA/ESO, CC-BY Sketchfab): licence and attribution logged in `docs/ASSET_CREDITS.md`.
