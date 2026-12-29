# Creekbed Step 0 · pending baseline

Paperwork for the [slice plan](CREEKBED_SLICE_PLAN.md). Creekbed stays paused until
[Keel closes](KEEL_FINISH_PLAN.md#24-definition-of-done--keel-is-done-and-creekbed-unlocks-when-all-of-these-hold).
Keep this run separate from Keel verification.

## Desktop order after Keel sign-off

1. With Vincent’s approval, claim the desktop in COORDINATION, sync main and record the commit,
   GPU, driver and load. Confirm the local scan assets and record whether the outpost meshes resolve.
   Use the existing checkout before any new imports.
2. Build with `-MaxParallelActions=2`. Use Creekbed Slayer at 1280×720 for both fixtures.
   Keep exposure and quality settings identical. Run each measurement sequentially three times.
3. Capture the fixed view without bots and its ProfileGPU tree, then measure the four-bot match.
   Record raw FPS and medians. The fixed-view median sets the target for later steps.
   Four-bot FPS must stay at or above 120.
4. Capture the engine views below. Keep camera positions, rotations and FOV for matched after shots.
   If the new outposts are present, label the default and repeat with `-SBNoCreekbedOutpost`
   for the old look. If meshes are missing, record the fallback and defer that comparison.
5. Archive the reports, profiles and shots with the commit. Record the run and release the desktop
   in COORDINATION. Leave imports, art changes, tours and final acceptance for their planned steps.

| 1280×720 | Outpost selection | FPS 1 | FPS 2 | FPS 3 | Median | Log / profile |
|---|---|---|---|---|---|---|
| Fixed view | Default | | | | | |
| Four bots | Default | | | | | |
| Fixed view | Old, if applicable | | | | | |
| Four bots | Old, if applicable | | | | | |

| Engine views | Camera references | Files |
|---|---|---|
| Every spawn on both sides, facing the first route | | |
| Creek along the waterline and both banks | | |
| Arch route and waterfall from below | | |
| Cave mouth and interior looking out | | |
| Both outposts from outside and inside the pavilion | | |
