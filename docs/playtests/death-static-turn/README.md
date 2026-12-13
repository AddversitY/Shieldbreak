# Death camera: wall-driven turn past a second pillar (card t_a280b3ae)

Offline model only. Sampled sphere sweeps and an analytic sight line in fixed geometry. No Chaos, camera blending,
Unreal, Windows or footage, and no gameplay or FPS conclusions.

## Case
No living soldier. The body settles for 1 s on side 0 (behind), then the pelvis drifts in Y from 0 to +24 cm at
60 cm/s. The near pillar x[-145,-115] y[34,60] takes side 0 away and the camera turns to side 1. The far pillar
x[-259,-219] y[70,130] sits across the straight ease between the two spots. Both pillars span z[0,400].

Base (bce35f2, runtime same as ab3a0b8): the path sweep added by t_56ed66f8 only ran when a soldier forced the
turn (`bSoldierMovedUs`). Here it never ran. At 30/60/120 Hz the eye sat inside the far pillar for 3/6/12 frames,
and the radius-20 sphere overlapped it for 5/10/21 frames. This matches the Lead RED #38, with the CVar on or off.

## Change (UpdateDeathCamera only)
Any non-snap side change with `sb.DeathCamClearSoldiers` on now sweeps the Current->Desired path once, ignoring live
soldiers, and cuts to Desired on a hit. Before, only a soldier-forced change did. With the CVar off, the code path is
unchanged. The now-unused `bLastInSoldier` / `bSoldierMovedUs` locals are removed. The soldier-driven case keeps
the same single sweep.

## Run
    python3 -I -B docs/playtests/death-static-turn/run.py OUTDIR [BASE_REV]

Run from the repository root. Slices are cut fresh from `git show BASE_REV` and from the working tree. Variants:
- `base`
- `cand`
- `mut_cut`: the cut is removed, and the crossing must return to the base path.
- `mut_gate`: `bClearSoldiers &&` is dropped, and the off path must change.

Each variant is built with `-Wall -Wextra -Wshadow -Werror -fsanitize=undefined`. commands.log is closed before
SHA256SUMS is written. The prior suite `docs/playtests/death-wall-easing/run.py` must still report 260/260.

## Results (evidence/)
- Crossing, CVar on: eye 0 and sphere 0, down from 3/6/12 and 5/10/21. Blocked sight is 0, down from 4/8/17. One
  extra sweep, taken on the turn frame (63/123/243 vs 62/122/242), hits the far pillar, and the camera cuts.
- Near-only, CVar on: the same 0->1 turn, with the path and sight byte-identical to base. The existing near-pillar
  line occlusion of 2/5/9 frames is a baseline finding and stays the same. One extra sweep (clear) per run.
- No pillar and far-only: no side change, so path and sweeps are identical to base.
- Every CVar-off row is identical to base, including the off crossing, which stays 3/6/12 and is not fixed by design.
- Settle sweeps (snap + steady) are identical in every row. At most one extra sweep per frame, only on the turn frame.
- `mut_cut` brings back the base path and eye counts. `mut_gate` changes the off crossing path.
- death-wall-easing: 260/260, including the old walk/stand harness and soldier-driven rows.
