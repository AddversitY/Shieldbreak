# Keel depth batch 2: desktop run (2026-12-06 local / 2026-12-07 UTC)

Claude on DESKTOP-888HMR5, 22:35-23:00 local. Branch `claude/project-thread-p53z0r`, merging
`claude/project-thread-8ayry5` (main with PR #22, plus `2c4ad82`: machine-alcove wall bays, louvre panels, 30 structure
lamps). UE 5.8, 1280x720 windowed. The Claude desktop app was running. No other game or editor was open.

## Build and import

- Blender authored the shell kit, including the new `SM_SB_Kit_KeelShell_LouvrePanel` (620 tris) and
  `SM_SB_Kit_KeelShell_WallBayMachine` (37,584 tris). Import: 0 errors. Nanite is on for both.
- The build passed and the batch 2 code needed no fixes.
- Test-only change: two new Keel hero views under `-SBHeroShots`. `19_hero_louvres` looks up at the louvre layer over
  red's approach deck. `20_hero_alcove` faces a machine-alcove bay, picked at run time because the bays are chosen
  procedurally; the view is absent with `-SBNoKeelDepth`. Both come before the spawn view, so the FPS camera is unchanged.
- The game places 10 machine bays (26 plain and 12 vent bays remain), 118 overhead depth pieces and 30 lamps.

## Tests

- Self-test: **180/181**. The one failure is the known hands-through-guns check. This ran on the build before the
  two shot views were added.
- Keel CTF with 4 bots: **59/60** (known hands check). 0 stuck bots, 16 kills+deaths, red 1-0. **107.4 FPS**.

## Keel fixed-view FPS (spawn camera, 20 s, one build, back to back)

| Run | Flag | FPS |
| --- | --- | --- |
| Default | none | **110.6** |
| Without the depth lamps | `-SBNoKeelDepthLights` | **108.3** |
| Without any depth pieces | `-SBNoKeelDepth` | **109.4** |
| Without the shell kit | `-SBNoKeelShell` | **126.8** |

Batch 2 costs nothing measurable: all three shell runs fall within about 2 FPS. The whole desktop ran slower than on
2026-12-05; the no-shell run, for example, dropped from 145.1 to 126.8. So compare only within this table.

## Shots

In this folder: `keel_after_*` (default) and `keel_before_*` (`-SBNoKeelDepth`), plus
`contact_sheet_before_after.jpg`. `keel_after_19_hero_louvres` and `keel_after_20_hero_alcove` are the new views.

What I saw in the shots:

- **Alcove bay (20):** reads well. A recessed machine niche with an amber top strip, a blue tube, pipes and a panel.
  Nothing cuts into the neighbouring bays or the door arch on the right.
- **Louvres (19):** they read as a layer of slats under the coffered ceiling. A pillar blocks the middle of this view.
  On the left, the older ceiling's diagonal braces seem to run through the slat layer. This is a possible
  intersection to check in free roam.
- **Lamps (deck view 6, against the lamps-off run):** the trusses, corbels and louvres are now lit from below instead of
  reading only as glow lines. The cool lamp by each corbel leaves a bright spot on the band wall, top left in view 6.
  It could come down a little. The pink blotches on the bay panels are there with the lamps off too, so they belong to
  the existing look.
- No truss, cable or louvre crosses a door, the pod or a window in the fixed views.
