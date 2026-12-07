# Keel depth batch 3 (bridges and Breach): desktop run (2026-12-06/07 local)

Claude on DESKTOP-888HMR5, 23:45-00:25 local. Branch `claude/project-thread-p53z0r` at 8ayry5 `a65a64a` (PR #23, based on
main `43c00bf`). UE 5.8, 1280x720 windowed. Other apps were open on the desktop (Chrome, Cursor, several agent apps,
Task Manager), so the FPS figures carry more noise than usual.

## Build and import

- Blender authored the kit, including the new `BridgeConsole` (6,396 tris), `CommandCanopy` (3,800) and `TornRib`
  (1,956). Import: 0 errors, Nanite on.
- The build passed and the batch 3 code needed no fixes.
- Test-only change: two more Keel hero views, `21_hero_canopy` and `22_hero_ribs`. View 21 missed: it shows the bridge's
  back wall, not the console. Views 13 and 18 show the consoles and canopies instead.
- The game places 125 overhead depth pieces and 39 lamps.

## Tests

- Self-test, three runs on the same build:
  - Run 1: **179/181**. The known hands check failed, plus `The eye trails the step` (6.42 cm), which is known to be flaky.
  - Run 2: **177/181**. The hands check failed, plus the third-person BR grip (99 cm), `Firing never moves the aim` and
    `...without pulling a mouse player's view`. These look like timing or desktop-input flakes, since other apps were
    open and in use.
  - Run 3: **180/181**. Only the known hands check failed.
  - Reports: `Saved/Logs/SelfTest-batch3-run1.txt`, `-run2.txt`, and `SelfTest.txt` for run 3.
- Keel CTF with 4 bots: **59/60** (known hands check). 0 stuck bots, 14 kills+deaths. **122.3 FPS**.

## Keel fixed-view FPS (spawn camera, 20 s, one build, back to back)

| Run | Flag | FPS |
| --- | --- | --- |
| Default | none | **116.3** |
| Without the depth lamps | `-SBNoKeelDepthLights` | **119.1** |
| Without any depth pieces | `-SBNoKeelDepth` | **117.1** |
| Without the shell kit | `-SBNoKeelShell` | **147.7** |

The depth passes, lamps included, cost nothing measurable (within about 3 FPS). The shell kit costs about 30 FPS here.

## Shots

In this folder: `keel_after_*` (default) and `keel_before_*` (`-SBNoKeelDepth`), plus `contact_sheet_before_after.jpg`.

What I saw in the shots:

- **Bridges (13 and 18):** the helm consoles replace the cast blocks. Each has a lit screen and amber pips, and they sit
  cleanly against the window wall. The canopy reads as a framed overhead panel and doesn't touch the overwatch or the
  ramps. Its pink lens is close to blown out, and so is each console's white screen; both could be dimmer. The flag
  stand isn't in either view, so I couldn't check the console against it.
- **Breach (11 and 22):** the torn ribs are present but small and dark from the floor. In view 22 one hangs at the
  centre with its amber core, and they don't touch the catwalk. **The large floor-to-ceiling blocks** (the tall columns in
  views 11 and 22) **still read as plain boxes with a scan texture.**
- **Corbel lamps (6):** the bright spot on the band wall is softer than in batch 2, but it isn't gone (top left of view 6).
