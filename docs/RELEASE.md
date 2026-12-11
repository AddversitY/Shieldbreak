# Release checklist

What stands between Shieldbreak and a public release, in rough order. Status as of 2026-12-10 (base `origin/main`
`73a39b0` plus branch `rc/packaging-compliance`). Shieldbreak is **not a release candidate yet**.
Legend: **done**, **in progress**, **needs QA** (written, not yet built or run), **todo**, **decide** (Vincent's call).

## 1. A build people can run
| Item | Status | Notes |
|---|---|---|
| Standalone Windows build (no editor) | needs QA | Last packaged and played 2026-10-25 (Development, 1.2 GB). No package exists for current code. `Tools\Package.bat Development` now archives to `Saved\Packaged\Development` (emptied first), logs to `Saved\Logs\Package-Development.log` / `PackageErrors-Development.txt`, and compiles with `-MaxParallelActions=2`. |
| Shipping configuration | needs QA | `Tools\Package.bat Shipping` (after a clean Development package): `Saved\Packaged\Shipping`, `Package-Shipping.log`, `PackageErrors-Shipping.txt`. Startup, the menu and a match need no console or `-ExecCmds` (command-line switches are debug opt-outs only). Never built or played yet. Shipping writes no log file (logging is compiled out of Shipping with the launcher engine; turning it on means rebuilding the engine), so use the Development package when a log is needed. |
| Packaged content audit | needs QA | `DirectoriesToAlwaysCook` covers every committed path the code loads by name (`Config/DefaultGame.ini`). Three git-ignored local Fab/Megascans folders the code also loads by name are **not** always-cooked: `Content/Megascans`, `Content/Modular_Scifi_Mechanic_Base`, `Content/StarterBundle`. The game falls back without them, so a package can look different from the editor on this PC. Shipping them is a decision (size, and the packs would need credits in `ASSET_CREDITS.md`). Lyra content ships only inside the pak; `Content/Splash` is the only loose content folder. |
| Window title, version, company, copyright | done | `GeneralProjectSettings` in Config/DefaultGame.ini (v0.2.0). Check the exe's file properties on the next package; bump the version for the real RC. |
| Game icon and splash screen | done (first pass) | Original cracked-shield emblem and wordmark from `Art/branding/make_branding.py`: `Build/Windows/Application.ico`, `Content/Splash/Splash.bmp`, store banners in `Art/Export/Branding/`. Vincent may want a different look. |
| First-launch shader compile | needs QA | Packaged builds ship cooked shaders; the slow first run is the driver compiling pipeline states (PSOs). UE's PSO precaching is pinned on in `Config/DefaultEngine.ini` (meshes wait for their PSOs instead of hitching). The main menu shows `PREPARING SHADERS / N` while work is pending, and `LogShieldbreak: ShaderPrep:` lines log each busy/idle span with timings (Development log). No recorded PSO cache is bundled yet. QA: time a cold first launch (clear the driver shader cache) against a second launch. |
| Minimum spec | todo / decide | Only measurement is the old Iris Xe laptop (20-30 FPS at 720p, 4 bots, October, before the Tripo soldier and the Keel depth pass). Pick a target tier and hardware, then test the Shipping package on it. |

## 2. Legal
| Item | Status | Notes |
|---|---|---|
| Unreal Engine EULA notice in the credits | needs QA | Restored to the main menu footer (it was lost in merge `53abd76`): "Unreal Engine, Copyright 1998-2026, Epic Games, Inc. All rights reserved." Needs a packaged-menu screenshot. |
| Unreal royalty | note | 5% of gross revenue above the first US$1 million per product, reported quarterly. Free games owe nothing. |
| Lyra content (mannequin, animations, effects, sounds) | needs QA | Fab Standard License, UE-only: fine to ship inside an Unreal game, not as raw files. Credited again in the menu footer and in `docs/ASSET_CREDITS.md`. |
| Other third-party content | in progress | Quaternius kit (CC0), Poly Haven scans (CC0) and Epic/Quixel content from Fab are credited in the menu footer and `docs/ASSET_CREDITS.md`. The soldier is Vincent's Tripo3D model (paid plan, commercial use, confirmed 2026-12-08). The store credits line is corrected as a draft. |
| No Halo or Microsoft IP | ongoing | Store text and trailers must not use "Halo", "Spartan", "Master Chief", Halo map names or Halo art. The design docs mention Halo as inspiration only. |
| AI-generated content disclosure | decide | The soldier is Tripo3D-generated. Steam asks about AI-generated content; Vincent decides the wording. |
| Name check | decide | Search for "Shieldbreak" on Steam, itch.io and the trademark registries before buying a store page. |
| Privacy policy | done for LAN-only | No accounts, analytics, online services or HTTP modules. Crash reports stay on the tester's PC (see 4, crash reporting). Revisit if crash upload or online services are ever added. |

## 3. Store and distribution
| Item | Status | Notes |
|---|---|---|
| Where to release | decide | **itch.io**: free to list, good for a first public test. **Steam**: US$100 per game, Steamworks review takes a few days, store page needs to be up 2+ weeks before launch. |
| Store page assets | in progress | Text draft, tags and requirements in `docs/STORE_PAGE.md` (draft; Vincent edits the final copy); capsule/header banners made. Missing: the other Steam sizes, five 1920x1080 screenshots and a trailer, after the map art is accepted. |
| Age rating | todo | Steam uses the IARC questionnaire (free), after the store choice. Expect a teen-type rating for sci-fi shooting without gore. |

## 4. The game itself
| Item | Status | Notes |
|---|---|---|
| Core loop: 5 maps x 4 modes, bots, shields, weapons | done, known failures | Last full desktop self-test on main's code: 217/218 (2026-12-09; the hidden third-person rifle thumb check, plus an intermittent sniper finger check). See `docs/HANDOFF.md`. |
| First-person arms, throw, melee, reload, swap animations | in progress | Merged. Reload visuals wait for Vincent's visual sign-off (`docs/HANDOFF.md`). |
| Art pass: characters, weapons, maps | in progress | Tripo soldier is in. Keel and Creekbed map passes are in progress. A Tripo Battle Rifle is Vincent's call. |
| Movement and combat feel | in progress | Slide step-down fix verified on `engine/slide-step-down` (`58f93eb`), not merged yet. Combat feel pass in progress. |
| Online play over the internet | decide | Today: LAN and join-by-IP. For internet play: Steam networking (Steam only) or Epic Online Services (free, any store) for lobbies and NAT traversal. Listen servers are fine for small matches. |
| Audio: music and more sound variety | in progress | Original synthesized menu theme (48 s loop, `Art/audio/make_music.py`) in the menu and on the results screen, music volume setting, menu click sounds, slide/jump/casing/near-miss sounds. In-match music is deliberately absent. Check it plays in the packaged build. |
| Controller support | in progress | Full controller bindings plus aim assist (friction and gentle tracking); feel check on a real pad still pending. |
| Settings | needs QA | Settings screen: sensitivity, FOV, invert, tips, graphics quality, resolution scale, display mode, VSync, frame limit, master and music volume. Controls screen: keyboard/mouse rebinding. Check in the packaged build that changes survive a restart. |
| Tutorial or how-to-play | in progress / decide | Six new-player tips in the first match of each launch (can be turned off); F1 shows every control. Whether a short training map is needed for v1 is Vincent's call. |
| Crash reporting | needs QA | `Tools/Package.bat` stages the crash reporter (`-crashreporter`; `bIncludeCrashReporter=True`). Reports stay on the PC: `[CrashReportClient]` in `Config/DefaultEngine.ini` sets no upload address and no upload consent, and the engine's own crash-reporter config has none either. Needs a forced-crash check in both packages. Tester steps below. |

## 5. Testing before launch
- Two real PCs on a LAN (the two-window test passes on one PC; last run in November).
- A clean Windows machine with no Unreal installed: install the Shipping build (run `Engine\Extras\Redist\en-us\UEPrereqSetup_x64.exe` from the package if it doesn't start) and play a match.
- A handful of outside testers on the itch.io build, collecting feedback on movement, weapons and maps.

## Tester logs and crash reports
Nothing is sent anywhere: logs and crash reports stay on the tester's PC until they send them to us.
- **Shipping build** (what testers get): settings and crash reports are in `%LOCALAPPDATA%\Shieldbreak\Saved\`
  (paste that into the Explorer address bar). Crash reports are in `Saved\Crashes\` (one folder per crash: a `.dmp`
  minidump, `CrashContext.runtime-xml` and the log when there is one). Shipping keeps no `Saved\Logs`.
- **Development build**: logs are in `<package folder>\Shieldbreak\Saved\Logs\Shieldbreak.log` (older runs are
  `Shieldbreak-backup-*.log`) and crash reports in `<package folder>\Shieldbreak\Saved\Crashes\`. If a Development
  run was started with `-SaveToUserDir`, they are under `%LOCALAPPDATA%\Shieldbreak\Saved\` instead.
- When the game crashes, a crash window opens. Choose **Close Without Sending**; then zip the newest folder in
  `Saved\Crashes\` (and, for Development, `Saved\Logs\Shieldbreak.log`) and send it with a line about what was happening.
- For a problem without a crash, quit the game first, then send the log (Development) or a description and the time
  (Shipping).
