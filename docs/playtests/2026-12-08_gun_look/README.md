# Gun look pass: desktop test (2026-12-08)

Claude ran this on DESKTOP-888HMR5 (UE 5.8), 2026-12-08 13:06 to about 13:50 UTC. It tests branch
`claude/project-thread-t65yu2` (PR #35) at `0dba3ff` (main `db7a07e` plus the scope optics v2, lens grade,
`sb.FPSheen` light and the `M_SB_WeaponPBR` changes) against main `db7a07e`. Both ran in the worktree
`.claude/worktrees/happy-sutherland-f37a0f`, with the local-only content folders (Custom, Megascans, Meshes,
Modular_Scifi_Mechanic_Base, MSPresets, PhysicalMaterials, StarterBundle) junctioned in from the main checkout. Builds
used `-MaxParallelActions=2`. One Unreal process ran at a time and nothing else used Unreal.

## Build and material

- **Build:** the branch compiled as authored, no fixes. `ShieldbreakHUDScopes.cpp` is in the unity build
  (`Module.Shieldbreak.3.cpp`). The only warning is the existing C4996 (`RemoteViewPitch`) in the self-test.
- **Material:** `Tools\ImportArt.ps1 -Folders Weapons` built `M_SB_WeaponPBR` (63 expressions) and its three
  `MI_SBW_*` instances. `Saved\Logs\ImportArt.txt` has **no "could not connect" lines**, so `Tools/import_art.py`
  needed no fix. The script's own check reports "12 of 28 meshes" because it counts the Armor folder too; with
  `-Folders Weapons` that's expected (all 12 weapon meshes have three LODs and matched slots).
- **Committed:** `M_SB_WeaponPBR` and `MI_SBW_BattleRifle/Sidearm/Sniper` (LFS). The import also re-saved the other
  palette and character materials, the weapon meshes and textures, edited `DefaultEngine.ini`, and created 19 new
  `MI_SBC_*` instances that are not in Git (map palettes); none of that was committed.

## Self-test

`Tools\SelfTest.bat` on the branch: **216 / 217**. The only failure is the known `Hands never pass through guns`
(Sidearm 3, third-person BR 1). The scope checks pass (`Zooming the Battle Rifle brings up its Marksman scope and hides
the gun`, `The Sniper's LongRange scope has a second, closer zoom`, `A shield hit while zoomed descopes`). Its
`scope_marksman`, `scope_sniper_1` and `scope_sniper_2` shots are here as `selftest_scope_*.jpg`. I didn't run the
full self-test on main this time; feel pass 6 had main `3f7c94c` at 213/214, and `db7a07e` adds the three near-miss
checks.

The self-test ran before the sheen tuning below; that change is one light's default intensity and doesn't affect any
check.

## FPS

| | Main `db7a07e` | Branch `0dba3ff` |
|---|---|---|
| Keel Team Slayer, 4 bots, 75 s (`-SBTestFilter="Bot match"`) | 77.0 (first run, cold) / 116.5 | 112.7 / 114.4 |
| Keel first-person fixed view, 1280x720 (`-SBFPShots`) | 120.5 | 117.5 |
| Self-test 4-bot match (Crucible) | (213/214 run in pass 6: 154.4) | 154.1 |

No measurable cost at the hip: the differences are inside this desktop's run-to-run noise (feel pass 4 saw 110 to
160 FPS on one build).

**Scoped A/B** (Keel, 1920x1080, a desktop step described below; 10 s each, zoomed on an enemy 23 m away, in the order
optic, classic, optic, classic):

| Run | BR zoomed: optic | BR zoomed: classic | Sniper zoom 2: optic | Sniper zoom 2: classic |
|---|---|---|---|---|
| `sb.FPSheen 1.5` | 81.4, 75.5 | 77.8, 73.3 | 84.4, 79.4 | 81.5, 95.0 |
| `sb.FPSheen 0` | 85.8, 80.3 | 82.4, 77.6 | 89.2, 83.9 | 86.7, 81.5 |
| `sb.FPSheen 0.75` (final) | 81.8, 76.6 | 78.5, 74.3 | 85.4, 80.5 | 82.7, 94.9 |

Every run drifts down about 2 FPS per 10 s step, and the optic always ran first in a pair, so the steady "optic a few
FPS higher" is mostly that drift. The one high classic sniper figure (95) is always the last step of the run. The new
optics (about 1.5k Canvas triangles plus the lens-grade post-process) **cost nothing measurable** against the flat
overlays. These are 1080p figures, so they're lower than the 720p fixed view above.

## Desktop shot step (`-SBGunLookShots`)

New in `ShieldbreakSelfTest.cpp`, inside the shot steps (so it runs on any map, with no bots), launched as
`"/Engine/Maps/Entry?Map=Keel?Mode=Slayer" -game -windowed -ResX=1920 -ResY=1080 -ForceRes -SBSelfTest -SBGunLookShots -SBShotTag=<tag>`.
From Keel's first spawn it shoots the Battle Rifle, Sniper and Sidearm at the hip, places an uncontrolled enemy soldier
2 m short of whatever the view hits (23.1 m here) and aims at its chest, then for `sb.ScopeClassic` 0 and 1 zooms the
BR (shots at 0.15 s for the boot-up and at 1.2 s), and the Sniper at zoom 1 and zoom 2 (0.08 s for the iris, then 1.2 s),
with a 10 s FPS figure after each. Rounds 3 and 4 repeat the FPS A/B without shots. It doesn't change the normal
self-test. `sb.FPSheen 0` was set with `-ExecCmds="sb.FPSheen 0"` (the step logs the value it saw).

## What the shots show

**Weapons at the hip** (`before_idle_*` is main, `sheen0_*`, `sheen150_*` and `sheen075_*` are the branch):

- **The material works.** Against main, the ceramic is clearly whiter (the baked paint read as light grey before),
  the cyan strips, lens and panels are now amber, and nothing clips: pixels at full white in the gun area are the same
  0.3-0.5% as on main (those are the arch lights behind). With the sheen off, the guns are brighter than main (gun-area
  mean luminance BR 61 to 69, Sniper 72 to 84) and keep their shading.
- **The amber isn't garish.** Strips and lenses read as warm amber, matching the HUD. The BR's big top panel reads
  more pale butter than amber (it's large and bright, so it desaturates), which looks fine. The energy pulse is subtle
  and doesn't show in still frames; I couldn't judge its motion from shots.
- **`sb.FPSheen 1.5` was too strong.** It turned the Sniper's long top face and the BR's barrel top into flat paper
  white with the panel shading gone (gun-area pixels at luminance 235+: BR 0.9% with no sheen, 6.7% at 1.5; Sniper
  1.0% to 2.9%). Not clipped, but the forms flattened. See `crop_sniper_before_150_075.jpg` and
  `crop_br_before_150_075.jpg` (main, 1.5, 0.75 left to right).
- **Tuned: `sb.FPSheen` default 1.5 -> 0.75** (`ShieldbreakBodyAnimator.cpp`). At 0.75 the top faces still catch a
  soft sheen but keep their gradient (235+: BR 1.8%, Sniper 1.5%, Sidearm 0.8%). Reshot once (`sheen075_*`, and all the
  `scope_*` shots come from that run). `WhiteLift`, `RoughnessScale` and `PulseStrength` are unchanged.
- **Sidearm:** reads well; the amber sight dots and the slide strip are crisp, and the sheen picks out the slide top.

**Scopes** (`scope_*`, enemy at 23 m, all from the final run):

- `scope_br_optic_lock`: the Marksman optic. Ivory and graphite housing, amber shoulder strips and corner lights, the
  ring of arcs, chevron brackets and readouts (MKS-4 VANGUARD 2.2x, RNG 023 with the range bar). With the enemy under
  the reticle the whole reticle turns red-orange and the **lock brackets** sit around the target. The lens grade adds a
  soft vignette and a slight colour fringe near the rim; the scene stays readable.
- `scope_br_optic_boot`: 0.15 s into the scope-in: the amber scan line crossing the lower glass, the reticle and stems
  drawing in, readouts not lit yet.
- `scope_sniper1_optic_lock` / `scope_sniper2_optic_lock`: the LongRange optic with the heading tape, mil ladder,
  amber side-shroud strips, RANGE 23 M and ZOOM readouts (5.1x with one chevron lit, 13.2x with two), and the tighter lock brackets on the
  enemy's chest. At zoom 2 the soldier fills the glass and the etched black cross stays clear over the white armour.
- `scope_sniper2_optic_iris`: 0.08 s after the second press: the iris blades half closed over the view, the target
  still visible through the opening.
- `scope_*_classic`: the same views with `sb.ScopeClassic 1` (the flat 2026-11 overlays: cyan ring, red cross, small
  range text). Next to them the new optics read as real instruments and are much more distinctive.

Nothing in the scope shots needed tuning. Two things to watch in play: the Keel arch's cyan light shows as a strong blue band along the left inside of the BR
glass in this view (the scene, not the optic); and through the scope the enemy's own Battle Rifle reads as a bright
gold shape (its glow panels retinted to amber on a dark gun). It doesn't hide the soldier, but it's the brightest
thing in the glass at zoom 2.

## Changed on the branch

- `Content/Shieldbreak/Art/Materials/M_SB_WeaponPBR.uasset`, `MI_SBW_BattleRifle/Sidearm/Sniper.uasset` (rebuilt,
  LFS).
- `Source/Shieldbreak/Visuals/ShieldbreakBodyAnimator.cpp`: `sb.FPSheen` default 0.75 (was 1.5).
- `Source/Shieldbreak/Test/ShieldbreakSelfTest.cpp`: the desktop-only `-SBGunLookShots` step.
- `docs/GUN_LOOK.md`: the sheen default.

## Files

- Reports: `SelfTest-branch.txt`; FPS runs `base_keel_bots*.txt`, `base_fp_fixed.txt`, `branch_keel_bots*.txt`,
  `branch_fp_fixed.txt`; shot runs `gl_default.txt` (sheen 1.5), `gl_nosheen.txt`, `gl_tuned.txt` (0.75).
- Shots (1920x1080, Keel): `before_idle_{br,sniper,sidearm}.jpg`, `sheen{0,150,075}_idle_{br,sniper,sidearm}.jpg`,
  `scope_br_optic_{boot,lock}.jpg`, `scope_br_classic.jpg`, `scope_sniper1_{optic_lock,classic}.jpg`,
  `scope_sniper2_{optic_iris,optic_lock,classic}.jpg`, crops `crop_{br,sniper}_before_150_075.jpg`. Self-test
  (1280x720, Crucible): `selftest_scope_{marksman,sniper_1,sniper_2}.jpg`.
- Build and game logs are in the worktree's `Saved/Logs/gl/` on the desktop (not committed).
