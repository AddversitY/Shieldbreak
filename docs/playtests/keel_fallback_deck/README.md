# Keel `-SBKeelFallbackDeck`: shell deck on the two approach slabs without local Fab packs

Task `t_e11f2551` (shieldbreak-engine), 2026-12-12. Branch `engine/keel-fallback-deck`, start `c91559ef1c7d29367ad0064d3cd1bf9396abd9c8`.
Code commit `6bdde40fb1de2a5169ff15e78c7f64429590f52c`. Offline only: this was **not compiled in Unreal and not run, rendered or
captured**. There is no runtime, visual or FPS claim here, and nothing touches the active QA candidate (c91559e) or its slot.

## Premise (traced in source, then made a red test)

- QA repro `t_97bce31f` #73 (`20261212-065545-420284/qa20261212065545420284defaultA/engine.log:1598-1629`; the archive is on
  the Windows QA checkout and was not read here) reports zero Fab pieces, no wall or floor pack, "13 kinds / 5686" regular
  cladding, and plain panels in the partial view 6.
- At c91559e, `BuildKeelPackKit()` (ShieldbreakArena.cpp:1446) returns false when neither the Mechanic Base walls nor any
  floors load. That happens before the authored shell `FloorPlate` path (`MakeShellSet("FloorPlate")` :1662, tile loop :2077).
  `BuildCladding` (:2866) then falls back to the hull kit.
- `ShieldbreakMapArt::Cladding` uses the default ("stone") recipe for the two `metal` approach slabs (ShieldbreakMapsData.cpp:46-47,
  X ±[1300, 3900], Y [-2000, 2000], Z 0-350). Its `CladTop` lays `SM_H_FloorMetal` there: the long side is Y, so 10 x 7 tiles,
  yaw 90, 371.4 x 400 cm, 1 cm lift.
- The harness reproduces the repro's numbers exactly from the verbatim c91559e code: **`Keel cladding: 13 kit pieces, 5686
  instances`**, and the CladTop trace below.

```
CladTop trace:  70 x SM_H_FloorMetal yaw=90.000 371.429x400.000 z=351.000 blue(+X)
CladTop trace:  70 x SM_H_FloorMetal yaw=90.000 371.429x400.000 z=351.000 red(-X)
```

## Change (one opt-in, `Source/Shieldbreak/Game/ShieldbreakArena.cpp`, +100/-4)

- With `-SBKeelFallbackDeck`, and only when the pack kit was tried and is missing, the hull top plates whose centres lie on one
  of the two slab tops are **replaced** by the project-owned `SM_SB_Kit_KeelShell_FloorPlate`:
  - The hull plate goes from its group and one FloorPlate takes its place, with the same centre and world footprint. It is
    unrotated and its scale is swapped for the yaw-90 tiles.
  - The pivot is at Z 350.6. The FloorPlate's tread top is 0.8 cm over its pivot (`build_keel_shell_kit.py` `build_floor_plate`),
    so the top sits **1.4 cm** over the collision, the same as the pack grid's `+0.6`. The hull plate's top was 1.0 cm.
  - One new `KeelFallbackDeck` ISM. No material writes (the kit keeps its glossy palette slots), NoCollision (`AddDecoration`),
    `SetCastShadow(false)`, `bAffectDistanceFieldLighting = false`. Block collision and footprints are unchanged.
- Slab selection (`ShieldbreakArenaPrivate::KeelFallbackDeckSlabs`): `metal` blocks from the floor to floor+350 that are at least
  20 m on both sides. The result must be **exactly one mirrored pair**; otherwise it is empty and nothing changes.
- The deck stays off (nothing changes) with:
  - no flag;
  - the full pack grid (returns before cladding);
  - `-SBNoKeelPacks` or `-SBNoKeelPackKit`;
  - `-SBNoKeelShell`, `-SBNoKeelAlienSlice`, or a missing shell kit or `FloorPlate`;
  - a missing hull `FloorMetal` tile;
  - `-SBQuaterniusClad`, `-SBNoCladding`, a dedicated server, or any other map.
- Ramp tiles, `FloorDark` undersides, walls, bands and every other block keep their exact hull placement.
- Diagnostic: one line, printed only when the flag is given:
  - `Keel fallback deck: 140 approach-slab top plates replaced by shell FloorPlate on 2 slabs (visual only).`
  - When it is off, the line gives the reason, e.g. `(off: not Keel, or packs explicitly off)`,
    `(off: shell kit or FloorPlate missing)`, `(off: approach slabs not found)` or `(off: no hull top plates there)`.
- Bounded count and cost: exactly 140 instances (2 x 10 x 7) move from `SM_H_FloorMetal` to `FloorPlate`.
  - The hull log drops to 5546 instances and the total stays 5686. Kinds stay 13, plus one deck ISM.
  - `FloorPlate` is listed at about 4.2k tris (`docs/KEEL_SHELL_KIT.md`); the full pack-grid look already lays 913 of them.
  - GPU and frame cost are **not measured**.

## Harness (`harness/`), executable, verbatim

`cut.py` cuts the code under test out of a revision (or tree) by text anchors, and fails if any anchor is ambiguous:
`AShieldbreakArena::BuildCladding`, `ShieldbreakArenaPrivate` (UsesLumen, LoadKeelShell, KeelShellOn, the new helper),
`ShieldbreakMapArt::GetLook`/`Cladding`, `Group`/`FCladRecipe`..`CladTop`, the `FShieldbreakMapLook` and `FShieldbreakArtGroup`
types, and the Keel and Spire block/ramp lines. `test_fallback_deck.cpp` compiles those cuts with g++ (`-Wall -Wextra -Wshadow`,
0 warnings) against `ue_stub.h`, using UE 5 rotation conventions. It runs scenarios with stubbed command lines and asset
availability; Fab/StarterBundle are always absent and the pack kit is a switch. The slab oracle is hard-coded from
ShieldbreakMapsData.cpp:46-47, not taken from the code under test.

Commands (WSL, no Unreal):

```
OUTROOT=<fresh dir> bash docs/playtests/keel_fallback_deck/harness/verify_all.sh . c91559ef1c7d29367ad0064d3cd1bf9396abd9c8 rev 6bdde40fb1de2a5169ff15e78c7f64429590f52c
bash docs/playtests/keel_fallback_deck/harness/run.sh <label> rev <sha> .     # one revision
git diff --check c91559e 6bdde40                                               # clean
```

## Results (`evidence/`)

| | c91559e (baseline) | 6bdde40 (candidate) |
|---|---|---|
| checks | 44, **12 failed (RED)** | 44, **0 failed (GREEN)** |
| S0 unflagged, packs missing | 5686 hull, 140 on slab tops, 0 deck | identical dump |
| S1 `-SBKeelFallbackDeck`, packs missing | 5686 hull, 140 on slab tops, **0 deck** | 5546 hull, **0** on slab tops, **140 deck**, log count 140 |

- Discriminating checks, all in S1:
  - no hull plate left on the slab tops (replaced, not overlaid);
  - hull count minus exactly 140;
  - the 5546 other instances (walls, bands, undersides, ramps, other blocks) identical;
  - mesh is the KeelShell FloorPlate;
  - no shadow, DF or collision, no material writes;
  - plates unrotated, pivot Z 350.6, Z scale 1;
  - the plates tile each 2600 x 4000 slab top exactly, with no overlap;
  - one deck plate per replaced plate, same centre and footprint.
- Negative controls N01-N14: each is run flagged and unflagged in the same situation, and each flagged run has **0 deck** and a
  dump byte-identical to its unflagged twin:
  - N01 full pack grid
  - N02 `-SBNoKeelPacks`, N03 `-SBNoKeelPackKit`
  - N04 missing FloorPlate, N05 missing shell kit
  - N06 `-SBNoKeelShell`, N07 `-SBNoKeelAlienSlice`
  - N08 missing hull FloorMetal, N09 dedicated server, N10 Spire
  - N11 `-SBQuaterniusClad`, N12 `-SBNoCladding`
  - N13 one slab only, N14 slabs not mirrored
- P15: `-SBKeelPackWalls` with the flag still decks 140, because it only refits walls and has no pack meshes.
- Cross-revision: **29 of 29** dumps (the unflagged run and every control, flagged and unflagged) are byte-identical between c91559e
  and 6bdde40. Only the flagged S1 dump differs. Hashes are in `evidence/dump_sha256.txt`.
- Mutations of 6bdde40: **8 of 8 RED**:
  - overlay instead of replace
  - default-on
  - ignoring the pack opt-outs
  - all tops
  - deck too high (1.8 cm)
  - shadow on
  - no mirrored-pair requirement
  - ignoring shell off
- Each cut's file, line range and sha256 are in `evidence/*_cut_SOURCE.txt`.

## Bridges-only fix (`t_d1502112`, code commit `aa7f83728748ef344a316e375e7406e6dd7eb4d1`)

Lead `t_efe580e2` #85 RETURN on `3c51b02`: Keel without a usable Fab grid, `-SBKeelAlienBridgesOnly` alone lays 5686 hull
instances; adding `-SBKeelFallbackDeck` replaced all 140 approach-slab top plates, although none of their centres pass the
bridges-only `InSlice` that gates the existing FloorPlate path (`|X| > 3860` and `|Y| < 2000`; max `|X|` is 3714.285714).

- **Fix (ShieldbreakArena.cpp, +7/-1):** one more branch in the opt-in's eligibility chain, before the FloorPlate lookup:
  `-SBKeelAlienBridgesOnly` sets `DeckOff` = `off: -SBKeelAlienBridgesOnly keeps the shell deck to the bridges`. No deck
  component is created. Pack, shell, `InSlice`, unflagged and other control behaviour is unchanged. The veto is a plain
  flag check, not a per-tile spatial test, so it does not speculate about future layouts.
- **Red first:** Lead probe `lead.cpp.gz` (attachment 27, SHA-256 `6ce5c7d4…8638`, verified) on `3c51b02` exit 1
  (`FAIL SBKeelAlienBridgesOnly … deck=140 outside=140 maxAbsX=3714.285714`); on `aa7f837` exit 0, all 4 lines PASS.
- **New checks (44 → 54; the original 44 are unchanged):**
  - S1: 70 deck plates on each approach.
  - B16: the bridges-only premise (5686 / 140 / no deck) and an independent `InSlice` oracle (0 of 140 centres inside).
  - B16: bridges-only → both → bridges-only, plus the reversed flag order. Each has 0 deck plates and no (empty)
    component, its dump is byte-identical to bridges-only, and it logs the exact off-reason line.
  - The stub's command line is a set and UE's `FParse::Param` scans the whole line, so flag order cannot matter by
    construction. Both orders are still run.
- **Regression controls:**
  - New mutation `ignore_bridges_only` (veto removed) is RED with 6 failures.
  - The new harness on the unfixed `3c51b02` is RED with exactly the same 6 B16 failures.
- **`verify_all.sh . c91559e rev aa7f837`: ALL EXPECTATIONS MET.**
  - Baseline RED (54 checks, 15 failed).
  - Candidate GREEN (54/54).
  - 33/33 non-S1 dumps byte-identical to c91559e (was 29; the threshold was raised to 33).
  - 9/9 mutations RED.
- **Hashes:** every B16 dump hashes `92389e3451f5…`, the same as unflagged S0 and the Lead's `S1_base`. The ordinary S1
  dump is `5af0b5d5077b…`, unchanged from `3c51b02`.
- **4600100 fit oracle** (files unchanged, run from a private archive over `aa7f837`): `--check-manifest` OK, and
  regeneration verifies 140 tiles (70/slab) with an identical plan PNG (`325b3cd7…`). The only manifest differences are
  provenance: the input hash of `ShieldbreakArena.cpp`, plus the git field, which is empty in a non-git archive copy.
  Its `test_08` byte-identical replay fails on c91559e too in that copy, for the same provenance reason.
- **Evidence:** `evidence/bridges_only_*`.
- **Not changed:** the QA expectation in `t_b9885d08` `independent.py:211`, which treats this case as positive. That is
  QA's file; child `t_a5ce746b` corrects it in a private copy.

## Limits

- The harness is a model built on stubs. It does not exercise UE `FTransform` or quaternion maths, ISM rendering, Nanite or
  material slots, and it does not compile the real translation unit. The MSVC build and every runtime and visual check are for QA.
- Not checked: view 6 appearance, glossy reflections and Lumen on the new deck, z-fighting at slab edges (the FloorPlate base
  box is a full 400 cm, sunk 16 cm into the block, as on the pack grid), the lit look against #25, and FPS.
- The repro log archive was not opened here. Only its quoted line numbers and counts were used, and the harness matches the counts.

## QA (later, separate task and slot; not done here)

1. Build `6bdde40` (or the docs head). Run Keel without the local packs, unflagged, and confirm `13 kit pieces, 5686 instances`
   and no `Keel fallback deck` line.
2. Run with `-SBKeelFallbackDeck` and expect `13 kit pieces, 5546 instances` and `Keel fallback deck: 140 ... (visual only)`.
3. Compare matched view 6 (`docs/playtests/keel_deck_fit/` oracle work is separate) and a walk over both slabs.
   Check for z-fighting at slab edges and the pickup at (±3300, 0, 420).
4. Run fixed-view FPS with and without the flag.

## Rollback

- Drop the flag; unflagged behaviour is byte-identical to c91559e in the harness.
- Or revert the code commit: `git revert 6bdde40` (only ShieldbreakArena.cpp plus this folder).
