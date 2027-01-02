# Ragdoll pile-up self-test flake

Check: `A body killed over another dead body lands on it (no sinking through)`, in
`Source/Shieldbreak/Test/ShieldbreakSelfTest.cpp`. Investigated 2027-01-02 from the code, the saved reports and a stand-in
physics model. **Nothing here was compiled or run in Unreal.**

## Conclusion

The most likely cause is the check's measurement, not bodies sinking through each other. An upper body that lands
correctly and then rolls off is scored the same as one that fell through.

- The check records the lowest the upper pelvis gets while it is within 45 cm (sideways) of where the lower pelvis was.
  It needs that to stay above 12 cm.
- 45 cm is wider than the lower body's torso. A pelvis that lands on the body, rolls off and rests on the floor 30-45 cm
  away is still counted, and its height there is about the same as the lower pelvis: a gap near 0.
- Whether the body stays on or rolls off varies from run to run (next section).

**How sure this is.** Unreal has shown this false failure with the earlier standing drop. For the current 3 m drop it is
inferred: those reports saved only the lowest gap, not how far to the side it was. The new INFO line will settle it.

## Why it varies

- `AShieldbreakCharacter::HandleDeath` gives each dead body a random shove (`FMath::FRandRange`, up to 150 cm/s on X and Y),
  and `StartRagdoll` applies 40% of it to the root body. Both soldiers get one.
- No fixed time step was found in the self-test code, `SelfTest.bat` or `Config`, so physics steps vary with frame time.
- A limp 3 m fall onto an uneven body magnifies small differences.
- The lower pelvis position is saved before the landing, and the landing moves that body (14.2 cm in one recorded run).

## Evidence from Unreal

From `docs/playtests/2026-12-08_physics_pass7/`. "Parts" is how many upper-body parts rest on lower ones.

| Run | Collision | Trace | Lowest gap | Reading |
|---|---|---|---:|---|
| `Pile-standing-on` | on | 32 cm across: gap 30, 19 parts. 43 cm across: gap -2, 5 parts | -2.63 | Held up, then rolled off. Scored as sinking |
| `Pile-limp-on` | on | Stays 5-20 cm across, 16-18 parts | 25.52 | Landed and stayed |
| `Pile-limp-off` | off | 13 cm across: gap 39. 29 cm: gap 9. 43 cm: gap 1 | -2.60 | Sank through |

Recorded gaps for the 3 m drop run from -0.52 to 30.86 cm with values in between (6.07, 6.74, 9.88, 11.03, 13.19, 16.27,
18.73, 20.96, 26.07). That spread fits a body coming to rest at different distances from the middle.

## Stand-in model

Two 15-part capsule soldiers in MuJoCo, same drop, random shove on the pelvis only. Part sizes, masses and joint limits
are guesses (`PA_Mannequin` is a Git LFS pointer here) and it is not Unreal's solver. It shows what the measurement can
do; its rates are not predictions.

| Setup | Drops | Gap over 12 cm | Lowest gap, 5th to 95th percentile |
|---|---:|---:|---|
| Collision on, random shove | 160 | 45% | -3.3 to 24.0 cm |
| Collision on, no shove | 160 | 36% | -4.0 to 23.7 cm |
| Collision on, no shove, exact aim | 160 | 34% | -4.8 to 23.2 cm |
| Collision off, random shove | 160 | 0% | -6.3 to 0.6 cm |

The failures with collision on sat about 40 cm to the side (median), with no sinking through.

Scripts: `sim.py` and `sim2.py` in the job folder's `notes/D_RAG2-standin/` (not in the repo).

## Fixes considered and not made

- **Remove the random shove, or aim the drop better:** did not help in the stand-in.
- **Shrink the 45 cm limit:** could hide real sinking. In `Pile-limp-off` the gap is 39 cm at 13 cm across and already 9 cm
  at 29 cm across, so a smaller limit might have accepted that gap. In the stand-in, a 25 cm limit accepted 7% of the
  collision-off drops (random shove).
- **Lower the 12 cm threshold, or retry until it passes:** ruled out; either would hide a real fault.
- **Change gameplay physics:** nothing found points to a fault there.

## What changed

Only the self-test. The drop, the 45 cm limit, the 12 cm threshold and the pass rule are the same, **so the check can still
fail intermittently**. Each run now also writes an INFO line with:

- how far across, and when, the lowest gap happened;
- the closest the two torsos came (pelvis, `spine_03` and `spine_05` bones, in 3D);
- how far the lower pelvis moved, and where the upper one ended relative to it.

A failure with the lowest gap far to the side and torsos well apart is a roll-off. Torsos nearly coinciding means real
sinking.

## Next step on the desktop

1. Build, then run `-SBSelfTest "-SBTestFilter=another dead body"` at least 10 times each with `sb.RagdollPileUp` 1 and 0.
   With 0 the check always fails, because it also requires the setting to be on. Compare the numbers, not PASS/FAIL.
   Run `-SBTestFilter=Phys7 -SBPhys7Watch -SBPileDrop=300 -SBPileDelay=0.02` too if a trace is needed.
2. If every failure with 1 is a roll-off, judge sinking by how close the torsos get, and set the limit from those runs. Also
   require that the upper body came down on the lower one, so a clean miss can't pass.
3. Keep that change only if the new measure passes every run with 1 and rejects the runs with 0 that land on the body.

In the stand-in (240 drops each way) torsos overlapped by at most 1.6 cm with collision on. With it off, the median was
23.5 cm and 95% overlapped by more than 11 cm; the few that didn't are why step 2 needs the landing condition.
