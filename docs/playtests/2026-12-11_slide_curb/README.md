# Slide over a curb: one crouch, one slide (2026-12-11, kanban t_2338656b)

Branch `night/keel-engine`, worktree `C:\Users\addve\Documents\ChatGPT\Shieldbreak-night-engine`. It is built on
`58f93eb` (`engine/slide-step-down`: the step-down snap that QA already verified). **No Unreal build or run was done
for this change.** QA owns the desktop, so the desktop self-test below is still waiting for QA.

## Baseline, by source

| Source | What | Result |
|---|---|---|
| QA desktop run, 2026-12-10 (historical, `58f93eb` binary) | `-SBTestFilter="drops off a curb"`, 20 cm curb, `sb.SlideStepDown 0` / `1`, ~130 FPS uncapped | off: landed **90.82 cm** past clearing the edge, gap 2.29 cm at 0.1 s, 3/4 pass. on: **5.13 cm**, gap 0.08 cm, 4/4 pass. Logs: `Shieldbreak\.claude\worktrees\engine-slide-step-down\Saved\Logs\SelfTest-Filtered-58f93eb-{off,on}.txt`, `Shieldbreak-58f93eb-{off,on}.log` |
| Portable model, this run (`model/`) | 2D re-implementation of the slide/walk/fall logic, 30/60/120 Hz, drops of 20-60 cm | `model/model_output.txt` (below) |

The model is calibrated against the QA run. At 120 Hz with a 20 cm drop it gives 107.6 cm (main) and 1.9 cm (snap), against QA's
90.8 cm and 5.1 cm. It is a model, not the engine.

## Defect found

`FindSlideSurface` traces only 30 cm below the capsule, from its centre. A walk steps down anything up to
`MaxStepHeight` (45 cm; FindFloor sweeps 45 + 2.4). On a **30-45 cm curb**, the slide loses its floor as soon as the
capsule centre passes the edge, so it switches to falling. When it lands with crouch and sprint still held, the next
tick's `UpdateCharacterStateBeforeMovement` starts a **second slide**. That second slide adds another +450 boost and
another scrape sound, and the HUD shows CARRY for a moment. All of this comes from one crouch press. At 30 Hz the
landing tick's walking brake can also drop the speed below the 650 entry speed, and then the slide is simply lost
(a crouch-walk at 260). The `58f93eb` snap doesn't help here because it shares the same 30 cm reach.

Model, per crouch press (press 5 m before the edge; `entries`/`scrapes` = slides started / scrape sounds;
`fall` = falling ticks; `pen` = ticks more than 0.5 cm inside geometry):

| drop | Hz | main 73a39b0 entries/scrapes/fall | snap30 58f93eb | fix |
|---|---|---|---|---|
| 20 | 30/60/120 | 1/1/0 (but hovers 108-124 cm) | 1/1/0, lands 30/17/2 cm past clear | 1/1/0, same as snap30 |
| 30 | 30/60/120 | **2/2/6, 2/2/12, 2/2/24** | same as main | **1/1/0** at all three |
| 35 | 30/60/120 | **1/1/7 (slide lost)**, 2/2/13, 2/2/26 | same | **1/1/0** |
| 40 | 30/60/120 | **2/2/7, 2/2/14, 2/2/28** | same | **1/1/0** |
| 45 | 30/60/120 | **1/1/8 (lost)**, 2/2/15, 2/2/29 | same | **1/1/0** |
| 60 (a real ledge) | 30/60/120 | 1/1/9, 2/2/17, 2/2/34 | same | same (unchanged on purpose) |

- Input to slide: **0 ticks** in every variant, rate and press position, including presses at or just past the edge.
  Crouch is held (level-triggered), so nothing needs buffering. A press in the air takes effect on the landing tick's
  next update.
- Penetration: minimum clearance +0.01 cm and 0 penetrating ticks in every case.
- With the fix, on drops up to 45 cm the top speed after the edge stays below the speed at the edge (about 1061 vs 1100-1122).
  On main/snap30 the second boost pushes it above (40 cm, 120 Hz: 1352 vs 1100).

## Fix

`sb.SlideKeepsStepDown` (default 1): the slide's floor trace and the `58f93eb` snap both reach
`MaxStepHeight + MAX_FLOOR_DIST`, which is the walk's step-down reach. Ledges higher than that still leave the ground as
before, so Momentum Carry and slide-jump chaining are untouched. No tuning values changed: sprint 1020, slide boost 450, top
1450, braking, glue, step-up and coyote time are all as they were. `0` restores the old 30 cm reach. Instrumentation:
`UShieldbreakMovementComponent::SlideEntryCount` and `GetSlideFloorReach()`.

## Regression (awaiting QA)

New self-test step **"One crouch is one slide over a 40 cm curb"** in `BuildFeelSteps`. It presses crouch once at
sprint speed on a 40 cm platform and slides off its far edge. It has four checks:
1. The slide starts within 1 frame of the press.
2. 1 slide start, 1 scrape and 0 falling frames.
3. Down on the lower floor within 1 frame of clearing the edge, still sliding, keeping more than 80% of its speed.
4. 0 frames where a capsule shrunk 1 cm all round overlaps anything.

INFO lines log the frame rate, each frame's dt and every frame past the edge.

Commands for QA, from an isolated worktree build at this branch's candidate SHA (serial, desktop reserved):
```
UnrealEditor.exe <wt>\Shieldbreak.uproject -game -windowed -ResX=1280 -ResY=720 -RenderOffscreen -unattended -nosplash -SBSelfTest -SBNoHelp -SBTestFilter="over a 40 cm curb" -ExecCmds="t.MaxFPS 120" -abslog=<wt>\Saved\Logs\Shieldbreak-curbslide-120.log
... -ExecCmds="t.MaxFPS 60"   (and 30)
... -ExecCmds="t.MaxFPS 120,sb.SlideKeepsStepDown 0"   (control: must FAIL check 2, and check 3)
... -SBTestFilter="drops off a curb" -ExecCmds="t.MaxFPS 30"   (see the risk below)
```
Expected: all four checks pass at 30/60/120. The control fails "one start, one scrape, never airborne". Then run a full
`Tools\SelfTest.bat` for side effects (slide-on-ramp and Momentum Carry steps).

**Risk to check:** the model says the existing `58f93eb` check "lands within 20 cm of clearing the edge" lands at
**~30 cm at 30 Hz**, because a slide covers about 33 cm per frame. That check may fail at `t.MaxFPS 30` from fixture
granularity, with no defect behind it. QA only ran it uncapped (~130 FPS). The new step judges this in frames for that reason.

## Fixture repair: the 40 cm step could end before its checks (t_43e0283f)

QA built `f48c304` and ran the step. With `sb.SlideKeepsStepDown 1` (default, and explicit 1) at 30/60/120, the step
ended on the next frame. Result: `RESULT 2 passed, 0 failed`, with no press, no summary and none of the four checks.
That was a false green, not a pass. The `0` control did run, and it failed checks 2 and 3 (1 start, not 2).

Cause: Begin loads assets (SKM_Manny, FootstepEffectTagModifier), a 1.6-2.8 s hitch in QA's logs. The world clamps
that frame to `MaxUndilatedFrameTime` 0.4 (Engine `BaseGame.ini`), so the first update sees `Elapsed` of about 0.4.
`Elapsed > 0.4f` then depends on float rounding of the world clock, which varies with when the step starts. On the
false side, the gate fell through to `if (S->Phase != 2) return true;`. The cvar only changes movement, so it cannot
change Phase 0. Its match with the outcome in QA's six runs is, as far as this shows, a coincidence of start times;
the harness shows that both roundings happen.

Fix (test code only, no gameplay change):
- Phase 0 now always returns false while waiting. An unexpected phase records a FAIL instead of ending green.
- The runner fails closed. `FStep::MinChecks` (4 for this step) adds `FAIL <step> ran all its checks -- N of 4`
  when a step ends having recorded fewer checks, including after a timeout. That is in addition to the existing
  `finished in time` FAIL. Steps without MinChecks are unchanged.
- The four checks and their thresholds are unchanged. So the `sb.SlideKeepsStepDown 0` control still fails
  "one start, one scrape, never airborne" and "down within a frame".

Portable regression: `harness/`. `gen_harness.py` cuts the runner block and this step's phase gate verbatim from
`f48c304` and from the patch. They are compiled against stubs; the part after the gate (measuring and the four
checks) is a stub, i.e. a model. Build:
`python3 -I harness/gen_harness.py <f48c304 ShieldbreakSelfTest.cpp> Source/Shieldbreak/Test/ShieldbreakSelfTest.cpp h.cpp && g++ -std=c++17 -Wall -Wextra -Wshadow h.cpp -o h && ./h`
(get the old file with `git show f48c304:Source/Shieldbreak/Test/ShieldbreakSelfTest.cpp`). Output: `harness/harness_output.txt`, `HARNESS OK (0 bad)`:
- The f48c304 runner and gate with Elapsed <= 0.4 reproduce QA: 0 passed, 0 failed, 0 presses.
- The patched runner on the old gate gives FAIL "0 of 4".
- The patched gate on either rounding gives 1 press and 4 checks.
- A timeout gives FAIL "finished in time" plus FAIL "0 of 4".
- An unexpected phase gives FAIL.
- A 3-of-4 step gives FAIL.
- A MinChecks-0 step is unchanged.

Not built, not run in Unreal. QA must rerun the six commands. Each `-SBTestFilter="over a 40 cm curb"` report must
contain the curb-slide summary line and all four named checks, and no `ran all its checks` or `finished in time` line.

## Model files

- `model/slide_curb_model.cpp`: build with `g++ -O2 -std=c++17 -Wall -Wextra -Wshadow slide_curb_model.cpp -o m`, then `./m` (add `-v` for per-tick traces).
- `model/model_output.txt`: the output quoted above.
