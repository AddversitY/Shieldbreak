# Guided drills vs. Keel loop 2: compatibility check

2027-01-02. Static review only: nothing was compiled or run in Unreal, and nothing was merged.

- Drills: `mm/shieldbreak-drills` at `5a993a0b` (draft PRs #45/#46; the PRs themselves were not opened for this review).
- Keel: `ade54176`, all layout options on (the default).
- Merge base: `43ea610b`.
- Method: rebuilt the old and new block/ramp lists from `ShieldbreakMapsData.cpp` plus `BuildKeelLayout`, then checked the
  drill anchors with a 40 x 184 capsule, both orientations, and straight sight lines for the main anchor pairs. This is a
  point-sampled model. It does not cover meshes added by art passes, movement, bot pathing or the grenade arcs.

## Verdict

**The drills branch cannot be merged as it is.** D01, D05 and D11 are broken by the new layout. All 20 drills are
marked live, so `Drills.Anchors.Floors` / `.Clear` should fail on those anchors. Git also reports merge conflicts.

## Real breaks

Coordinates are the -X half, feet height, in cm. The mirrored side fails the same way.

### D01 First Steps: Gate3 is inside the B4 baffle
- `D01.Gate3` (-3250, 1450, 480) stood on the 130 cm crate. B4 replaced that crate with a baffle:
  x -3390..-3190, y 1150..1970, top 560. The anchor is now inside it.
- The prompt "jump up onto the block" no longer has its block.
- **Fix:** move Gate3 to the center crate, `(-2900, 0, 480)` (unchanged, clear in the model). Then walk Gate2 → Gate3 →
  Gate4 in game. The prompt says "out the side door", and that door moved too (see below).

### D05 High Ledges: both ledges are gone (B1)
- `D05.LedgeA` (-4660, 1310, 630) was the side of the old overwatch ramp. The ramp now runs along the rear wall, so
  the floor there is 350, 280 below the anchor.
- `D05.StartB` (-4650, 0, 350) is inside the new B1 top landing (x -4900..-4600, |y| ≤ 450, z 350..700).
- `D05.LedgeB` (-4930, 0, 700) still has a floor, but its jump face moved from x -4800 to -4600.
- **Fix for B:** `StartB (-4350, 0, 350)`, `LedgeB (-4730, 0, 700)`, 130 behind the new edge. Both are clear in the
  model. Check the run-up and Power Jump against the B4 command table at x -4130..-3930.
- **Fix for A:** I found no existing surface about 280 above a floor to replace it (the drill needs a height that a
  plain jump misses and a crouch-jump reaches). The baffle (210) is too low and the hub top (300 above the deck) is
  above the estimated 292 tuck apex. That search was by eye, not exhaustive. A prop spawned only by the drill would
  avoid any layout edit.
- Tests affected: `Drills.Anchors.LedgeHeights` (A and B tries) and `Drills.Flow.D05`.

### D11 Zoom & Precision: the whole lane is blocked (B1 footprint, B3 doors, B4)
- `D11.Start` (-5050, 1800) and `D11.Pickup` (-4920, 1800) are inside the rear deck block, which now reaches |y| 2000
  and starts at |x| 4900. The mirrored pair and `D11.Far` are inside it too.
- `D11.Near` (-3300, 1740) is inside the B4 baffle.
- Lines from Start to Near, Mid and Far are blocked by the deck, the moved side-door wall and the baffles.
- **Fix:** move the lane outside the band wall:

  | Anchor | New position | Distance from Start (old) |
  |---|---|---|
  | Start | (-5050, 2200, 350) | |
  | Pickup | (-4920, 2200, 350) | |
  | Near | (-3950, 2200, 350) | 1100 (1750) |
  | Mid | (-2400, 2180, 350), on the B2 balcony | 2650 (3550) |
  | Far | (5050, 2200, 350) | 10100 (10100) |

  All are clear, with clear sight lines in the model. Near and Mid are much closer than before, so check the scoring
  and dummy silhouettes in game. Bot standing room on the balcony also needs a real check.

## Smaller real issues (playable, but fix or verify)

| Drill | What changed | Effect and suggestion |
|---|---|---|
| D01 Gate1 → Gate2 | The overwatch stairs moved to x -4900..-4600, y 1150 → 450 (B1). The rear deck is 300 wide, was 400 | Gate2 (-4930, 1250, 700) is still valid, but you now climb at the rear wall and walk back to it. Check the 15 s par, the look direction and the marker |
| D03 Finish | B5 block x -1200..-1000, y 3100..3250, z 650..760 sits just behind the finish plane | The finish gate spans y 3140..3540, so its inner 110 cm runs into the block. Move `D03.Finish` to (-1200, 3400, 650) (clear in the model), or narrow the gate |
| D14.Far, D15.First | Same B5 block (and its mirror) | Standing at y 3300, 10 cm clear of it with a 40 capsule. The old position should work. Moving to y 3350 adds margin |
| D19 flag (A1/A2) | B4 command table at x -4130..-3930, \|y\| ≤ 200, with a screen up to 580 | `D19.Start` (-4250, 0) now faces it from 120 cm away and cannot see over it. The flag run must go around it or jump it. Start at y 300, or accept it and change the prompt |
| D01, D19 routes through the side doors | B3 moved the door centers from \|y\| 1650 to 1500 | No anchor is in a doorway. Walk these routes once |

## Visual or no change

- **Artifacts:** `ShieldbreakKeelArtifacts` has collision and navigation off. No drill effect. They may appear in drill
  screenshots. Loop 1/2 lighting and window changes are visual only.
- **Door landings / B2 balconies:** no drill anchor is on or in them. Only the proposed D11 Mid would use one.
- **Ramps used by drills:** the trench ramps for D04 (`RampTop`, `RampFoot`, rings, landing zone) are unchanged.
  The hub ramps are unchanged. D04 still needs its usual in-game check.
- **D13 grenade-jump ledge:** its anchors are clear and on the same floors.
- **D02, D06-D10, D12, D16-D18, D20:** anchors are clear and the checked sight lines are the same as before. D17 and
  D20 depend on bot pathing across the new geometry, so play them.
- **Drill shot cameras:** `-SBDrillShots` picks each camera by line trace at run time, with no fixed coordinates. Views
  near new blocks may frame differently. Anchor shots will show the D01/D05/D11 breaks. They cover only the
  unmirrored side.

## Git conflicts (`git merge-tree ade54176 mm/shieldbreak-drills`)

| File | Conflict | Resolution |
|---|---|---|
| `Game/ShieldbreakGameMode.cpp` | Constants block and InitGame area: Keel layout flags vs. drill constants and `SetDrillId` | Keep both sides |
| `Game/ShieldbreakGameState.cpp` / `.h` | `KeelLayoutFlags` vs. `DrillId`: replication, setters, getters | Keep both. Git's hunks split function bodies, so join them by hand |
| `docs/COORDINATION.md` | Both added entries | Keep both (coordinator) |

`GameMode.h` and `SelfTest.cpp/.h` auto-merge. That does not show they compile; the drills branch is itself marked
uncompiled.

## Suggested order for the drills branch

1. Merge the current Keel branch into it and resolve the conflicts above.
2. Apply the D01, D03 and D11 anchor moves in `KeelDrillAnchors` (`Practice/ShieldbreakDrillCatalog.cpp`).
3. Apply D05 B, then decide how to rebuild ledge A. Update the D05 pad sizes and `TryRadius` in
   `ShieldbreakDrillLogicMovement.cpp` and the `LedgeTries` values in `ShieldbreakDrillMovementTests.cpp`.
4. Build, run `-SBSelfTest -SBDrills`, then `-SBDrillShots`, then play D01, D05, D11 and D19 in both orientations.

No fix was applied here. All of them are code changes that belong on the drills branch.
