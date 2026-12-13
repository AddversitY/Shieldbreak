# Death camera checks: reject substitute views

Shieldbreak Engine, 2026-12-12, card t_750ea0ec. Branch `engine/death-view-identity` from `ed49c33`
(`engine/deathcam-clear-soldiers`, offline proposal on main `73a39b0`). **Test code only. Not built in Unreal and not
run in the engine.** Everything below comes from an offline g++ model.

## Defect (base ed49c33, `Test/ShieldbreakSelfTest.cpp`)

- `The death camera watches the body from outside it` (1143-1144) accepted any `ACameraActor` view that was neither
  the overview camera nor the chase camera. Another soldier's death camera or any spawned camera passed.
- `The death camera stays out of a soldier who walks into it` (1184, 1204, 1217-1218) and
  `...standing over the body` (1245, 1265-1281) never checked which view they measured.
  - Overview, chase, a foreign camera or the bare controller all passed when they sat in a clear spot.
  - A missing camera manager measured from a zero-vector eye. In the stand-over step that passed, because the origin
    is far from the pelvis.
- `AShieldbreakCharacter::UpdateDeathCamera` (Character.cpp 1614-1624) only reclaims the view from the controller
  or the body. Any other view target that took over stays in place, so this case can really occur.

## Change

`ShieldbreakSelfTestPrivate::IsOwnDeathView(Subject, PC)` returns true only when all of these hold:

- the subject is valid and dead;
- its `GetDeathCamera()` is non-null and valid;
- the controller and its camera manager exist;
- the manager's view target is exactly that camera.

`PC->GetViewTarget()` is the same target, or the controller when the manager has none (UE 5.8
`PlayerController.cpp` 587-592), so it is not compared a second time.

How each check uses it:

- **Outside check:** the identity test replaces the old `IsA<ACameraActor>` / not-overview / not-chase test at the
  moment of the check.
- **Walker step:**
  - The settled-spot reference (Phase 1) now requires the identity too. Without it the step fails with the existing
    `no death view to test`.
  - Every Phase 2 frame through the verdict counts `ViewMisses` when the view is not the body's own camera.
  - Inside frames are measured only on own-view frames. There is no zero-eye stand-in.
  - The verdict adds `*ViewMisses == 0`.
- **Stand-over step:** same as the walker step. Every Phase 2 frame through the verdict is counted, and the verdict
  adds `*ViewMisses == 0`. The zero eye can no longer be scored: any frame that would use it is already a miss.

**Unchanged:**

- check names and counts per step;
- step timeouts (8 s), phase times (1.0 / 1.2 / 1.6 / 2.7 s), distances (> 150, < 30) and capsule tests;
- the `sb.DeathCamClearSoldiers 0` control;
- the global `The camera never sits inside a character` guard (`CheckViewNotInsideCharacter`);
- all gameplay and camera code.

The detail strings gain `N frames not on the body's own death camera`.

## Offline evidence (model, not the engine)

`harness/` works like this:

1. `cut.py` cuts the three steps (from the `Death camera` banner to the `Controller aim assist` banner) and
   `IsOwnDeathView` verbatim out of an exact `ShieldbreakSelfTest.cpp`.
2. `harness.cpp` compiles them inside a stand-in `AShieldbreakSelfTest` against `stubs.h` (g++
   `-std=c++20 -Wall -Wextra -Wshadow`, 0 warnings for base and candidate).
3. It drives them with the runner's Tick logic (Update, timeout check, next Begin) at 30, 60 and 144 fps.

Every substitute view sits **exactly** where the body's own camera is, so only identity can tell them apart.

`run_controls.py` checks:

- **RED:** base ed49c33 shows the expected false greens. The following pass all three checks:
  - a foreign same-class camera;
  - another dead soldier's death camera;
  - a one-frame substitution at the outside-check, walker-reference, mid-walk, walker-verdict, stand-first,
    mid-stand or stand-verdict frame.

  Overview, chase, controller-with-null-death-camera and adversarial null/null pass walker and stand-over. No manager
  and no controller pass stand-over (zero eye).
- **GREEN:** the candidate fails each of those and passes the valid case. Real-negative scenarios fail exactly as on
  base: alive subject, `sb.DeathCamClearSoldiers 0` behaviour (inside frames), camera 100 cm away, walker missing
  the spot, stander not over the body.
- **Timing:** base and candidate match on names, timeouts, end times and one check per step in every non-identity
  scenario at all three rates.
- **Mutants:** 10 guard removals are killed. These are removing:
  - the null-death-camera guard;
  - exact identity (falling back to "any camera");
  - the outside identity;
  - the walker reference identity;
  - either miss counter;
  - either verdict term;
  - either Begin reset (caught by two-pass scenarios).

  3 mutants are equivalent and declared with reasons:
  - the helper's own alive test (every caller also requires `A && !A->IsAlive()`);
  - both `&& bOwnView` sample guards (a non-own frame already fails through the miss).

Rerun (WSL; fresh output dir):

```
git show ed49c336c13e656e455da2d28411ee3733a7b1f7:Source/Shieldbreak/Test/ShieldbreakSelfTest.cpp > /tmp/x/base.cpp
python3 -I -B docs/playtests/death-view-identity/harness/run_controls.py --base /tmp/x/base.cpp \
  --cand Source/Shieldbreak/Test/ShieldbreakSelfTest.cpp --out /tmp/x/run
```

Exit 0 means RED, GREEN, timing and mutants all hold. Raw output is in `evidence/`:

- `controls_report.txt`
- `controls_{base,cand}_run.log`
- `controls_{base,cand}_cut.txt` (line ranges and sha256 of the evaluated code)
- `lead_red_rerun.log`: the lead's predicate repro, unmodified, still 9 mismatches and exit 1 on base expressions.

## Limits

- This is a model. Stubs stand in for the world, the death camera's motion and movement: a walker at 600 cm/s, a
  camera that lifts 250 cm when a soldier nears the settled spot, and the pivot on the old path. They decide nothing
  about identity.
- The edited self-test C++ was not compiled with UBT or MSVC.
- No desktop, Unreal or bot-match run. No live or FPS claim.
- A camera-manager blend is not modelled. During a blend `GetViewTarget()` returns the pending target, so a blend
  into the death camera would count as own view.

**QA (desktop, QA only):** after the parent's steps in `../2026-12-10_deathcam_soldiers/README.md`, run
`-SBSelfTest -SBTestFilter="death camera"`. Expect the 3 death-camera checks to PASS, with `0 frames not on the
body's own death camera`. The `sb.DeathCamClearSoldiers 0` control must still fail the two soldier steps on inside
frames.
