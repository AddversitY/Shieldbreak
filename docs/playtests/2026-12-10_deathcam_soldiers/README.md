# Death camera inside a living soldier (sb.DeathCamClearSoldiers)

Shieldbreak Engine, 2026-12-10. Branch `engine/deathcam-clear-soldiers` from main `73a39b0`. Authored offline. **No Unreal build or run yet.** QA is the only Windows Unreal operator.

## Why this one

`The camera never sits inside a character or draws the viewer's own body` is the most frequent unresolved self-test failure. HANDOFF.md lists it as intermittent. The committed reports show at least 6 distinct bot-match failures, all with this form:

- `Bot match sanity (75 s): camera inside ShieldbreakCharacter_NN`
- 6, 13, 18, 19 and 20 frames

The check stops recording at 20 reports, so "20 frames" means 20 or more.

The chase camera is excluded from that check, so these frames come from the **dead player's death camera**. Any player killed near an enemy sees this.

## Cause (`AShieldbreakCharacter::UpdateDeathCamera`, main 73a39b0)

1. **Walk-through.** Each side's sweep (ECC_Camera, sphere 20) does stop in front of a living soldier: the Pawn capsule blocks Camera. But the camera then eases to that spot with `VInterpTo` at rate 5, a 0.2 s time constant. A soldier walking or sprinting past reaches the camera before the camera has moved out of the way.
2. **Standing over the body** (a killer walking onto it). Every sweep starts inside that soldier's capsule. A start-penetrating hit returns the start point, the pivot, and `Clearance` writes it into `Desired`. The camera snaps there because it is within 90 cm of the pivot. It then stays inside the soldier for as long as they stand there.

## Change

The fix is one function plus one CVar.

`sb.DeathCamClearSoldiers` defaults to 1. Setting it to 0 restores the old code path exactly.

- A camera spot within 25 cm of a living soldier's capsule is rejected by the side search. It is tested at the soldier's position now and 0.03 s and 0.06 s along their velocity, since they may move after this tick.
- If the eased position would be inside a soldier, the camera cuts to the clear spot instead.
- If even that spot is inside, the camera lifts just above the soldier's head.
- Soldiers the pivot is inside are ignored by the sweeps, so someone standing on the body no longer collapses every side to the pivot. The camera keeps its normal side view with them in frame.

**Not changed:** the death camera's framing, distances and easing when nobody is near, gameplay, networking, the respawn timer, and the existing checks.

**Cost:** one capsule loop over the living soldiers per candidate spot, run only while the local player is dead.

## Offline evidence (models, not the engine)

`model/deathcam_model.py` is a Python reimplementation of the old and new logic: open floor, a sphere-vs-capsule sweep, both tick orders.

`harness/` compiles the edited `UpdateDeathCamera` **verbatim**:

- `solve.inc` is lines 1603-1762 of the edited `ShieldbreakCharacter.cpp`.
- `decl.inc` is lines 58-64 of the same file.
- They are built with g++ 15 `-std=c++20 -Wall -Wextra -Wshadow` against `stubs.h`, with 0 warnings.

Both give the same counts: frames with the eye inside the soldier's capsule + 10 cm (the self-test rule).

| Case | 30 fps old / new | 60 fps old / new | 130 fps old / new |
| --- | --- | --- | --- |
| Soldier walks across the settled camera spot (660) | 4 / 0 | 7 / 0 | 15 / 0 |
| Soldier runs at the body along the camera line (1020), model | 2-3 / 0 | 4-5 / 0 | 10 / 0 |
| Soldier sprints across diagonally (1020), model | 4 / 0 | 9 / 0 | 19-20 / 0 |
| Soldier stands over the body (camera ends 0 cm from the pivot old, 297 cm new) | 38 / 0 | 76-79 / 0 | 164-171 / 0 |

At bot-match frame rates of about 130-150 FPS, the old pass-through counts land in the observed 6-20 frame range.

Model limits: no walls, rigid upright capsules, ragdoll pelvis fixed on the floor. **The desktop run is the acceptance test.**

Rerun the evidence (WSL):

```
python3 -I model/deathcam_model.py
cd harness && g++ -std=c++20 -Wall -Wextra -Wshadow -O1 -o harness harness.cpp && ./harness
```

## New self-test steps (right after `Death camera`)

1. `The death camera stays out of a soldier who walks into it`
   - The local soldier is killed, and the camera settles (1.2 s).
   - A walker (plain AIController, `AddMovementInput`) crosses the settled camera spot at walk speed until 2.7 s after the kill. The respawn is at 3 s.
   - Pass: 0 inside frames, and the walker's axis passed within 30 cm of the spot (proves it really went through).
2. `The death camera stays out of a soldier standing over the body`
   - From 1.2 s, the killer is kept straight over the pelvis.
   - Pass: 0 inside frames, and the camera is more than 150 cm from the pelvis.

The self-test code was **not compiled offline**; only `UpdateDeathCamera` was.

## QA steps (desktop, QA only)

1. Create the worktree with Windows Git so LFS smudges the content. Don't touch the original checkout or editor.
   ```
   git -C C:\Users\addve\Documents\ChatGPT\Shieldbreak worktree add C:\Users\addve\Documents\ChatGPT\Shieldbreak-deathcam engine/deathcam-clear-soldiers
   ```
2. `Tools\BuildEditor.bat`. Record any compile fix.
3. Focused run with defaults: `-SBSelfTest -SBTestFilter="death camera"`. Expect PASS on:
   - `The death camera watches the body from outside it`
   - both new steps
   - `The camera never sits inside a character or draws the viewer's own body`
4. Control run, same command plus `-ExecCmds="sb.DeathCamClearSoldiers 0"`. Use no doubled quotes, or the setting silently doesn't apply.
   - Expect the two new steps to FAIL. Predicted: walk-through 5-15 frames; stand-over camera under 150 cm.
   - Expect `The camera never sits inside a character` to FAIL too.
   - If the control passes, the steps don't exercise the bug. Report that rather than calling the fix verified.
5. One full self-test. The baseline is main 217/218 with the known hands check. Expect 219/220.
6. The bot match is the original symptom and it was intermittent. Run `-SBSelfTest -SBTestFilter="Bot match"` 3 times with defaults and note the camera-inside line each time. Three passes are evidence, not proof.
7. FPS (standing rule): the 4-bot Keel match and the Keel first-person fixed view, branch vs a main build, same session. The change only runs while the local player is dead, so no cost is expected.
