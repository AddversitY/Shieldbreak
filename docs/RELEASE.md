# Release checklist

What stands between Shieldbreak and a public release, in rough order. Status as of 2026-12-30.
Legend: **done**, **in progress**, **todo**, **decide** (Vincent's call).

For the immediate **private playable build** gate (cold launch, packaged Keel parity, FPS targets, local network scripts, and pending Vincent gates), see [PRIVATE_RELEASE_CHECKLIST.md](PRIVATE_RELEASE_CHECKLIST.md).

## 1. A build people can run
| Item | Status | Notes |
|---|---|---|
| Standalone Windows build (no editor) | done (needs re-pack) | `Tools/Package.bat` (RunUAT BuildCookRun Win64 Development): packaged exe worked on 2026-10-25 (1.2 GB). Re-package and verify Keel visual parity after recent art/menu passes (see `docs/PRIVATE_RELEASE_CHECKLIST.md`). |
| Shipping configuration | todo | Package Development first; switch to Shipping (no console, smaller, faster) once the Development build is clean. |
| Window title, version, company, copyright | done | `GeneralProjectSettings` in Config/DefaultGame.ini (v0.2.0). |
| Game icon and splash screen | done (first pass) | Original cracked-shield emblem and wordmark from `Art/branding/make_branding.py`: `Build/Windows/Application.ico`, `Content/Splash/Splash.bmp`, store banners in `Art/Export/Branding/`. Leave the main-menu cracked-shield emblem as is (Vincent, 2026-12-30). |
| First-launch shader compile | in progress | Development builds compile shaders on first run. Holding Play until shaders are ready is approved (2026-12-30); ship a PSO cache or shader-prep gate and verify on a cold launch. |
| Minimum spec | todo | Measured earlier: Iris Xe laptop 20-30 FPS at 720p with 4 bots. Pick a target (e.g. GTX 1060 or better at 60 FPS) and test on it. |

## 2. Legal
| Item | Status | Notes |
|---|---|---|
| Unreal Engine EULA notice in the credits | in progress | Wired in the main menu footer in the menu pass; verify visibly in the packaged build once merged. |
| Unreal royalty | note | 5% of gross revenue above the first US$1 million per product, reported quarterly. Free games owe nothing. |
| Lyra content (mannequin, animations, effects, sounds) | in progress | Fab Standard License, UE-only: fine to ship inside an Unreal game, never as raw files. Documented in `docs/ASSET_CREDITS.md`; main menu footer credit is wired in the menu pass (pending packaged verification). |
| Other third-party & generated assets (Fab Megascans, Tripo3D, Poly Haven, Quaternius) | in progress | Tracked in `docs/ASSET_CREDITS.md`. Audit Fab Standard License compliance (cooked inside pak only, no raw Epic assets or `Saved/GripData`) and Tripo paid-plan commercial coverage (`SK_SB_Soldier2`, future Battle Rifle) before external distribution. |
| No Halo or Microsoft IP | ongoing | Our maps, guns and armor are original. Store text and trailers must not use "Halo", "Spartan", "Master Chief", Halo map names or Halo art. The design docs mention Halo as inspiration only. |
| Name check | decide | Search for "Shieldbreak" on Steam, itch.io and the trademark registries before buying a store page. |
| Privacy policy | todo | Needed only if the game collects data (accounts, analytics, online services). LAN-only has nothing to collect; review again if Epic Online Services / internet relay is enabled. |

## 3. Store and distribution
| Item | Status | Notes |
|---|---|---|
| Where to release | decide | **itch.io**: free to list, good for a first public test. **Steam**: US$100 per game, Steamworks review takes a few days, store page needs to be up 2+ weeks before launch. |
| Store page assets | in progress | Text draft, tags and requirements in `docs/STORE_PAGE.md`; capsule/header banners made. Screenshots and a trailer once the art pass lands. |
| Age rating | todo | Steam uses the IARC questionnaire (free). Expect a teen-type rating for sci-fi shooting without gore. |

## 4. The game itself
| Item | Status | Notes |
|---|---|---|
| Core loop: 5 maps x 4 modes, bots, shields, weapons | in progress | Last desktop self-test on `main` (PR #40): **229/229**, including `Hands never pass through guns`. Still open: win back Keel 1080p fixed-view FPS (78.1 -> 69.5–74.1 after beauty pass) and confirm VS 2022 toolchain repair on the desktop. |
| First-person arms, throw, melee, reload, swap animations | in progress | Per-gun hand grips merged (PR #40, awaiting Vincent's look check). Reload visuals are technically done but **not approved by Vincent**; do not build on them until reviewed. |
| Art pass: characters, weapons, maps | in progress | Soldier2 (`SK_SB_Soldier2_Body` / `FPArms`) and Keel beauty pass merged; Keel photoreal space windows (`DownloadSpacePhotos.ps1` / `MakeKeelPhotoSpace.bat`) not yet run on desktop; Tripo Battle Rifle pilot awaiting Vincent's GLB (`docs/BATTLE_RIFLE_CHECKLIST.md`); Creekbed paused until Keel is finished. |
| Online play over the internet | in progress / untested | Today: local listen-server/client and join-by-IP only. Internet join codes via Epic free relay approved (2026-12-30) but **not yet implemented or verified**; no online matchmaking, NAT traversal, dedicated hosting, or 8-human internet test has been run. |
| Audio: music and more sound variety | in progress | Original synthesized menu theme (48 s loop, `Art/audio/make_music.py`) in the menu and on the results screen, music volume setting, menu click sounds, plus layered weapon/footstep/slide/jump/casing/near-miss SFX. In-match music is deliberately absent for now. |
| Controller support | in progress | Full controller bindings plus aim assist (updated in PR #40); feel check on a real gamepad is still pending. |
| Settings | done (needs full click-through) | Settings screen: sensitivity, FOV, invert, tips, graphics quality, resolution scale, display mode, VSync, frame limit, master and music volume. Controls screen: keyboard/mouse rebinding. Full packaged click-through still pending. |
| Tutorial or how-to-play | in progress | Six new-player tips in the first match of each launch (can be turned off); F1 shows every control. Guided practice drills approved (2026-12-30, spec in progress). |
| Crash reporting | todo | Turn on the crash reporter in packaged builds and collect logs from testers. |

## 5. Testing before launch
- **Not yet verified (do not claim until run):**
  - Two real PCs on a LAN (only single-PC local server/client scripts have been run so far).
  - Internet reachability / NAT traversal / relay play, online matchmaking, dedicated hosting, and **8-human** matches.
  - A clean Windows machine with no Unreal installed: install the packaged build and play a full match.
  - Real-gamepad feel check and full menu/settings click-through in a packaged build.
  - Outside testers on a private/itch.io build, collecting feedback on movement, weapons and maps.
