# Keel visual depth and Creekbed step 1: desktop run (2026-12-05)

Claude on DESKTOP-888HMR5, 13:35-14:20 local. Branch `claude/project-thread-p53z0r`, which merges
`claude/project-thread-8ayry5` at `c12cc8d` (Keel shell kit from PR #20, Keel depth, Creekbed step 1).
UE 5.8, 1280x720 windowed. The Claude desktop app, Discord and NZXT CAM were running. No other game or editor
was open.

## Build and import

- The main checkout had no Binaries or Intermediate folders, so the first build was a clean project build. It passed.
- Creekbed outposts: Blender authored 5 pieces. They imported with 0 errors (degenerate tangent warnings only).
  The game places 28 shells of 5 kinds on Creekbed.
- Keel shell kit and depth pieces: Blender authored 15 pieces (the 12 shell pieces plus VaultTruss, CableDrape and
  CatwalkTruss). They imported with 0 errors and Nanite is on.
- One compile fix: `BuildKeelDepth` declared a local `Ceiling`, which hid the `AShieldbreakArena::Ceiling` member
  (C4458, an error under the project's warning settings). It is renamed to `CeilingZ`.

## Tests

- Self-test after the Creekbed build: **177/178**. The one failure is the known hands-through-guns check.
- Self-test after the Keel depth build: **177/178**. Same known check.
- Keel CTF with 4 bots: **59/60** (known hands check). 0 stuck bots, 16 kills+deaths, red 1-0.
  **125.8 FPS** average over 76 s.
- Creekbed CTF with 4 bots: **57/58** (known hands check). 0 stuck bots. **99.3 FPS** average.
- Creekbed Slayer with 4 bots, run 1 (the first launch after the clean build, with a 515 s asset registry gather):
  47/48 (known hands check). 0 stuck bots, 24 kills+deaths. Its FPS line was lost when run 2 overwrote the report.
- Creekbed Slayer with 4 bots, run 2: 46/48. The known hands check failed, and so did a new
  `The camera never sits inside a character` failure: 14 frames, with the camera inside a bot during the bot match.
  This check passed in run 1. **97.2 FPS** average.

## Keel fixed-view FPS (spawn camera, 20 s, same build, back to back)

| Run | Flag | FPS |
| --- | --- | --- |
| Default (shell + depth) | none | **118.6** |
| Without the depth pieces | `-SBNoKeelDepth` | **116.2** |
| Without the shell kit | `-SBNoKeelShell` | **145.1** |

The depth pieces cost nothing measurable. The ~2 FPS gap between the first two runs is inside run-to-run noise.
The shell kit itself costs about 26 FPS (18%) at this camera. The 2026-11-25 shell test gave 113.0 against 129.1.

## Shots

In this folder: `keel_after_*` (default) and `keel_before_*` (`-SBNoKeelDepth`) for every fixed and hero view, plus
`contact_sheet_before_after.jpg`.

What I saw in the shots:

- The vault trusses read as layered, lit arcs over the halls (deck, landmark and window views). The middle band now
  has visible overhead structure instead of one flat grid.
- None of the fixed views showed a truss going through a door, a lamp or the pod. In the landmark view the truss ends
  meet the band walls at the haunch. Whether they sink into the haunch or stop just short of it needs a free-roam
  look. Cable drapes are hard to make out at these exposures.

## Not done

- Creekbed outpost FPS before/after and its shots. The run switched to Keel at Vincent's request, before this step.
- There is no close-up shot of an outpost. Creekbed has no hero views.
- Creekbed Slayer FPS for run 1.
- The camera-inside-a-character failure in Creekbed Slayer run 2 has not been investigated.
