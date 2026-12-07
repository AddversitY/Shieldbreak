# HUD Shield Crown: desktop run (2026-12-07)

Claude ran this on DESKTOP-888HMR5 (UE 5.8.4, i9-9900K), 08:25 to about 09:55 local. It tests PR #27's branch
`claude/project-thread-qit2hp` (`1c8c99a`). The fix and these results are on `claude/project-thread-qit2hp-desktop`.
The build and runs used the worktree `.claude/worktrees/agitated-sammet-af4d32`. The main checkout, with its uncommitted
changes, was not touched.

## Build

The branch compiled but failed to link: `AShieldbreakHUD::AddTri` used `GWhiteTexture`, which lives in RenderCore,
and the Shieldbreak module doesn't link RenderCore (LNK2019).
**Fix (HUD file only):** solid triangles now use the canvas's own default texture (`Canvas->DefaultTexture`, the
engine's white square) instead. Nothing else changed, and the build then passed with no new warnings in the HUD
files. The other suspected spots (`FCanvasTriangleItem` / `FCanvasUVTri` / `ESimpleElementBlendMode` and the
`BatchedElements.h` / `Engine/Canvas.h` includes) compiled as written.

## Self-test (`-SBSelfTest`)

| Run | Result | Failures | 4-bot FPS |
|---|---|---|---|
| 1 | 194 / 198 | known hands check, plus 3 first-person reload checks reporting "release / fresh grasp / carry pose not sampled" | 68.7 |
| 2 | **198 / 200** | known `Hands never pass through guns` (sidearm 3, third-person BR 1), known flaky `The eye trails the step` | 101.6 |

Run 1 ran slowly, and its three reload failures say a pose was "not sampled", not that it was wrong. The HUD doesn't
touch reloads, and the checks passed in run 2. It is most likely frame timing, but that is not proven.
An earlier attempt never started the game: it stalled at engine start waiting for ZenServer (see below).

## FPS

**Keel first-person fixed view** (`-SBFPShots`, 20 s, no bots, 1280x720). The crown is the default; classic is
`-ExecCmds="sb.HUDClassic 1"` (the log confirms `sb.HUDClassic = "1"`).

| | Run 1 | Run 2 | Back-to-back pair 1 | Back-to-back pair 2 |
|---|---|---|---|---|
| Crown | 125.1 | 144.6 | 113.4 | 108.5 |
| Classic | (86.7, see below) | (146.8, see below) | 111.2 | 115.1 |

- The two back-to-back pairs are the fair comparison: crown mean **111.0**, classic **113.2**. A 2% gap is well
  inside this desktop's run-to-run noise (the crown alone ranged 108.5 to 144.6 today). The crown has no measurable
  cost.
- The first classic run wrote its report but no screenshots, and the second spawned at a different view (the
  other runs all look down the same arch), so neither is a like-for-like sample. A third classic run in the same
  view gave 107.9.
- The crown-preview runs (same view, crown HUD) gave 111.8 / 97.8 / 110.4 / 118.8.

**Keel, 4-bot Slayer with the crown** (`?Bots=4`, player standing at spawn, `CsvProfile Frames=9000`): 9000
frames over 82 s. After the first 30 s: **111.5 FPS** average, p99 frame 11.7 ms. The bots fought throughout
(kills in the log; score 2-2 at the capture).

## Shots

All shots are first person on Keel with the HUD on and `-SBNoHelp`.

- `fp_crown_idle_br.jpg` / `fp_classic_idle_br.jpg`: the new and old HUD from the same spot.
- `crown_preview_100 / 060 / 015 / 000.jpg`: `sb.HUDCrownPreview` at 1, 0.6, 0.15 and 0.
- `zoom_crown_full.jpg`, `zoom_crown_060_015_000.jpg`, `zoom_crown_empty_health.jpg`: 2x crops of the crown.
- `fp_crown_reload.jpg`, `fp_crown_sidearm.jpg`, `zoom_weapon_panel_br.jpg`, `zoom_weapon_panels.jpg` (BR
  mid-reload, sidearm, sniper): the weapon panel.
- `bot_match_mid.jpg`: the 4-bot match at 75 s (window capture).

### What they show

- **The crown renders.** The filled shapes are all there, not black or missing: 12 slanted ivory cells per wing, the
  faceted keystone core with the chevron crest, amber-capped tips, quarter ticks, brow lines and the fill rail.
- **The states read correctly.** At 0.6 the cells drain from the tips toward the core. At 0.15 only the two inner
  cells per side are lit, in amber, and the frame goes amber. At 0 every cell is dark, the frame is hot-orange-tinged,
  and the health V shows as a row of pips under the core.
- **The glow isn't blown out.** The lit cells have a soft halo, and the low-shield amber cells glow but stay
  readable. The one bright blob in these frames is Keel's own overhead lamp behind the core, which shows through the
  translucent plate. It isn't part of the HUD, but over bright scenery the plate behind the core could be more
  opaque.
- **The weapon panel's ammo number doesn't overlap the round ticks** with the BR (36, in two rows of ticks), the BR
  mid-reload (30, spent ticks dimmed, amber reload bar), the sidearm (12) or the sniper (04). Nits: the long label
  "[Q] BATTLE RIFLE" runs into the lower end of the diagonal slash, and the plate is translucent, so the number
  loses some contrast over the light-grey gun body.
- **The tracker disc renders:** a dark filled disc, a bezel with ticks, the amber forward notch, the player arrow and
  "25M". There were no contacts in any shot (the FP fixture has no moving enemies, and the bots were elsewhere at the
  capture).
- **Score plates** (WHITE / BLACK, yours outlined amber) **and the kill-feed plates** (top left in the bot shot)
  render.
- **Not covered by the shots:** a recharge sweep, the shield pop, overshield and the vent rail are motion states;
  the stills don't show them.

## Desktop note: intermittent ZenServer stall

3 of 19 launches hung at engine start ("Waiting for ZenServer to be ready", or right after loading EOSShared) and
were killed at the 12-minute cap. These were the first self-test attempt and the first two `sb.HUDCrownPreview 1`
attempts. The third attempt ran normally. Each stall happens before any game code runs, so it isn't the HUD.
Zenserver itself started and listened on port 8558 each time (its log is in
`%LOCALAPPDATA%\UnrealEngine\Common\Zen\Data\logs`).

## Not committed

The self-test and shot reports (`SelfTest-run1/2.txt`, `SelfTest-Shots-*.txt`), run logs and the bot-match CSV are
in the worktree's `Saved/` on the desktop.
