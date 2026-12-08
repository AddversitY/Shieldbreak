# Feel pass 5: desktop test (2026-12-08)

Claude ran this on DESKTOP-888HMR5 (UE 5.8), 2026-12-08 07:46 to about 08:25 UTC. It tests branch
`claude/project-thread-lhufb5` (PR #33) at `6449346` (main `f232bd8` plus the slide, jump and casing sound banks)
against main `f232bd8`. The results are on branch `claude/project-thread-lhufb5-desktop`.

The runs reused the feel pass 4 worktree `.claude/worktrees/hungry-ritchie-d938b5` (clean, with the local-only
content folders junctioned in from the main checkout as in passes 3 and 4). The build used `-MaxParallelActions=2`.
Nothing else used Unreal during the run.

## Sound banks

`Tools\ImportSFX.bat`: **imported 186/186 waves, 49 banks, missing: none** (`RESULT PASS`). The 13 new assets
(`SFX_Slide_01-03`, `SFX_Jump_01-04`, `SFX_Casing_01-06`) are committed (LFS). The import also re-saved the 173
existing sound assets and added an Android File Server block to `DefaultEngine.ini`; those were editor noise and
were reverted, not committed.

## Numbers

| | Baseline (main `f232bd8`) | Branch (`6449346`) |
|---|---|---|
| Build | succeeded (up to date) | succeeded as authored, no fixes |
| Self-test | 211 / 212 | **213 / 214** |
| Self-test, 4-bot FPS | 157.4 | 153.3 |
| Sound variations loaded | 173 | 186 |

- **Only failure, in both:** the known `Hands never pass through guns`. Baseline: Sniper 1 (`index_03_l`), Sidearm 3,
  third-person BR 1. Branch: Sidearm 3, third-person BR 1.
- **New checks:** `A slide starts its scrape sound` **pass** (1 slide heard), `...and the jump makes its push-off
  sound` **pass** (1 jump heard).
- **FPS:** 157.4 vs 153.3 is within this desktop's run-to-run noise (feel pass 4 saw 110 to 160 FPS on the same
  build). The new sounds are a few short one-shots; there is no sign of a cost.

No failures needed fixing, so there were no fix rounds.

## Sound sanity check (desktop step)

I couldn't listen, so I added a desktop-only step (`-SBFeel5Watch -SBTestFilter=Feel5`). It counts the audio components
actually playing in the world whose wave is `SFX_Slide_*`, `SFX_Jump_*` or `SFX_Casing_*`. That shows the imported
waves are playing, which the self-test's counters can't show: they count attempts, and these three sounds have no
synth fallback, so a missing bank would be silent and still pass. `Feel5Watch.txt`, **6/6 pass**:

- Banks: 186 variants loaded, missing none.
- **Slide, local player (2D):** a scrape is playing 0.5 s into the slide. The player stands up at 0.5 s, and
  **0.35 s later nothing is playing** (the wave is 1.5 s, so the fade-out on slide end works).
- **Slide, another soldier (attached to the body):** a scrape plays. Its slide ran out on its own after 1.27 s, the
  scrape was still playing at that moment, and **0.35 s later nothing is playing**.
- **Jump:** both soldiers' jumps played the push-off wave (2 at once at peak).
- **Casings:** a Battle Rifle burst threw 3 cases, and 3 `SFX_Casing` rings were playing at once as they landed.
  That is one per case, since the 40 ms limit only stops rings that land together.

## Casings: Sniper, Sidearm, and a soldier firing the Battle Rifle

The same desktop step fires each gun once and takes shots from the first casing on (0, 0.1, 0.2, 0.35, 0.6 s). The
third-person shots come from a fixed camera 2.1 m off a soldier's right (ejection) side. It logs the port in the gun's
own space (Y is along the barrel, X across, Z up):

| Gun | Port (gun space) | Gun bounds across / up | Camera space (first person) |
|---|---|---|---|
| Sniper | X -3.2, Y 25.0, Z 3.0 | X -2.8..6.5, Z -16.2..15.8 | 52.2 forward, 16.1 right, 8.5 down |
| Sidearm | X -2.9, Y 7.0, Z 3.1 | X -1.9..1.8, Z -11.9..6.5 | 52.6 forward, 22.5 right, 5.1 down |
| Battle Rifle (3rd person) | X -3.4, Y 15.7, Z 1.8 | X -3.6..3.4, Z -17.5..16.9 | — |

In every gun the port sits just outside the right face (0.4-1 cm out), at bore height, a little ahead of the grip.
**What the shots show:**

- **Sniper** (`fp5_sniper_200.png`): one large brass case above the scope's rear, rising up and to the right. It reads
  clearly. At 1.5x size it is big, which suits a sniper round.
- **Sidearm** (`fp5_sidearm_0.png`, `_100`, `_200`): at the shot, the flash hides the port. By 0.1 s the case is well
  up and right of the slide, and by 0.2 s it's near the top right of the screen. It leaves the slide in the right
  place, and the arc is fast and high for a pistol but reads well.
- **Battle Rifle, third person** (`tp5_br_0.png` / `_zoom`, `tp5_br_200.png` / `_zoom`): at the first casing, a brass
  case sits on the receiver's right face, mid-receiver, under the scope. At 0.2 s two cases are climbing above the
  scope. From 2 m away they are only a few pixels wide (a 2.4 cm case), so in a match they will mostly read as a
  glint.

**The port estimate isn't clearly wrong for any of these guns, so I left `AShieldbreakWeapon::PlayShotEffects`
unchanged.** Possible later tweaks, by eye only: on the Battle Rifle the case leaves from mid-receiver, a little
ahead of where a real ejection port would be. On the Sidearm the case is thrown as high as the rifles' (a pistol case
usually flips up less).

## Changed on the desktop branch

- `Content/Shieldbreak/Audio/SFX/SFX_Slide_*`, `SFX_Jump_*`, `SFX_Casing_*` (13 new imported assets, LFS).
- `ShieldbreakSelfTest.cpp`: the two desktop-only steps above, behind `-SBFeel5Watch`. They don't change the normal
  self-test.

## Files

- Reports: `SelfTest-baseline.txt`, `SelfTest-branch.txt`, `Feel5Watch.txt`.
- Shots (Crucible): `fp5_sniper_0/200.png`, `fp5_sidearm_0/100/200.png`, `tp5_br_0/200.png` (plus 3x crops
  `tp5_br_*_zoom.png`).
- Build log and the game-run log are in the worktree's `Saved/Logs/fp5/` on the desktop (not committed).
