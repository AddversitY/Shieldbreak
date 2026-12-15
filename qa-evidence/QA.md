# t_b9885d08 — Keel fallback deck, independent offline QA

**PASS for the exact authored Keel layout, offline only.** No Windows slot, engine build, smoke, shipped asset load, visual acceptance, matched FPS or hold change. No claim is made about active c91559e runtime QA. The experiment stays opt-in; omit `-SBKeelFallbackDeck` to recover the original placement.

## Provenance and commands

Only the clean detached private WSL `deck-qa` sparse worktree was used. Local refs matched both handoffs. `git merge-base --is-ancestor <base> <sha>` exited 0 for both parents and the Engine code commit; `git merge-base <Engine final> <Visuals final>` returned the base below. `git log -1 --format='%H %P %s' <sha>` verified the exact chain. No fetch, merge or worktree switch to Visuals; fit data read with `git show`.

- Base `c91559ef1c7d29367ad0064d3cd1bf9396abd9c8`.
- Engine final detached `3c51b0282ceb31834b244f7a70f3ef4cc72683d9` → `6bdde40fb1de2a5169ff15e78c7f64429590f52c` → base. `git diff --quiet 6bdde40fb1de2a5169ff15e78c7f64429590f52c HEAD -- Source` exited 0. Runtime source delta: only `ShieldbreakArena.cpp` (+100/−4); candidate blob `a07fb8f68dce4db9e831d1d6d63c0e3a9bc7b2ea`, SHA-256 `f162d0193913d7e6adf8288fc700fa8c163b320014c933480867fb597c2e0b6d`.
- Visuals `460010034bbdc48e8674a901eb8844e14804bcb0` → base. Raw fit manifest SHA-256 `644a867ceb7c6b0e34089492eed9e3ca57665368143befc688886c65375555e1`; all eight manifest input Git blobs matched their base hashes. These are byte-identical at Engine final except the intentionally changed Arena TU.
- `git diff --check <base> HEAD` exited 0 after detaching at Engine final (the candidate's own `.gitattributes` unsets whitespace on the raw evidence; the pre-detach check reported a trailing space at baseline log line 14 without that attribute). Visuals diff check exited 0. `git diff --quiet <base> HEAD -- Source/Shieldbreak/Test Design Art Content Config` exited 0. No tracked file edited by QA.

From the detached repo root with Bash (use a fresh `OUTROOT` for each Engine replay):

```sh
export GIT_NO_LAZY_FETCH=1
base=c91559ef1c7d29367ad0064d3cd1bf9396abd9c8
eng=3c51b0282ceb31834b244f7a70f3ef4cc72683d9
vis=460010034bbdc48e8674a901eb8844e14804bcb0
git show "$vis:docs/playtests/keel_deck_fit/keel_deck_fit_manifest.json" > qa-evidence/manifest.json
OUTROOT="$PWD/qa-evidence/replay" nice -n 19 bash docs/playtests/keel_fallback_deck/harness/verify_all.sh . "$base" rev "$eng" | tee qa-evidence/replay.log
# Verify ${PIPESTATUS[0]} == 0 immediately after the pipeline.
nice -n 19 python3 -I qa-evidence/independent.py > qa-evidence/independent.log 2>&1
python3 -I qa-evidence/fbx_budget.py > qa-evidence/fbx.log 2>&1
```

Engine wrapper exited **0**: GCC 15.2 compiled both; base **32/44**, exit **1**; exact final **44/44**, exit **0**; **29** control dumps byte-identical and **8/8** mutations exited **1**. Flagged `S1_flag_missing_packs.dump` SHA-256: base `92389e3451f52902e373e493d3cfa90454e8a8736d2ccbb24561f3bdf798d632`, candidate `5af0b5d5077b0bba64ad64cd0522aaf55575622ac39ea7c229cceac2411d57f9`.

The independent runner exited **0** after **78** scenario runs per revision (39 flag pairs; **63** zero-deck runs matched the base, with 17-digit transform capture), plus checkerboard and six separate mutations. Independent C++ compile/capture subprocesses exited 0; the Python verifier explicitly observed and classified the expected baseline/mutation assertion failures (logical RED, not process exit 1). The separate FBX validator exited **0**. Commands, slice and capture hashes, pack loads and per-case outcomes are in the logs. Dependency: Python 3, g++, exact local Git objects, and only the Engine pack's existing `ue_stub.h` for UE API shims, not any Engine test/cutter assertions.

## Results on the checked-in geometry

- The actual production `BuildCladding`, `GetLook`, `Cladding`/`CladTop`, slab selection and pack load/check prefix were independently extracted from the exact SHAs and executed against captured source blocks/ramps. Manifest slabs 26–27 match the actual source bounds exactly. The 140 world transforms and rectangles match **all** manifest targets with mirrored X and Y counterpart mapping. **70 + 70** tiles; exact stable removal of 140 `SM_H_FloorMetal` tops and retention of the other 5,546 transforms (including the other 85 `FloorMetal`, walls, bands, ramps and undersides). No omission even where an upper obstacle contains a tile center. No old top layer remains in the captured cladding output.
- Tile-grid edge residual ≤ **4.55e−13 cm** (double arithmetic); no nominal inter-tile gap, overlap or overhang. This covers continuous nominal tile footprints, not opaque fill of authored chamfers and recessed seams. Authored subplates leave 4 cm edge margins and 8 cm internal seam (about 7.43 cm in scaled X). The floor block remains below and fills the recessed seams. Nominal max tread is **1.4 cm** (350.6 + 0.8 − 350); raw export stores the 0.8 cm vertex as `0.800000011920929`, a float-representation residual, not an authored excess. Every captured deck transform is finite, positive scale and unrotated. Portal/ramp visual quality and the fit manifest's nominal +1.6 cm portal allowance are not runtime measurements.
- Exported `M_ShellGrate`, `M_ShellHull`, `M_ShellSteel` retained by stock mesh without component material or MID writes; no shadow / distance-field lighting on the new ISM. Engine candidate path `/Game/Shieldbreak/Art/MapKit/SM_SB_Kit_KeelShell_FloorPlate` matches the tracked asset; the Visuals manifest's descriptive `/Art/KeelShell/` asset path is stale, not the load path. `AddDecoration` unchanged: NoCollision profile and no overlaps/nav; solid block/ramp building and SelfTest/camera source untouched. Registration/collision/material-call observations are stub-side as well as supported by source inspection; package availability/actual material bindings still need Unreal.
- No deck when both a usable pack wall and floor load (even one of each, including Season floor); one-sided wall/floor installs go down existing fallback and deck only if flagged. `SBKeelMechFloors` can change pack feasibility as before. No deck on missing project FloorPlate, WallBay, required Hull FloorMetal; `SBNoKeelPacks`, `SBNoKeelPackKit`, `SBNoKeelShell`, `SBNoKeelAlienSlice`, `SBQuaterniusClad`, `SBNoCladding`, dedicated server, other authored maps. Listen server/client follow visual opt-in. Legacy wall/flip flags tested with a partial wall-only install lacking the three legacy refit wall assets; this does not exercise that refit's matrix operations. Legacy window/depth/bridge and tint controls tested **at cladding scope**, not their out-of-scope visuals. For successful pack loads the independent harness records the real load decision and intercepts **before any pack decorations**, so its `0` components in pack-success cases are not game counts. `BuildKeelPackKit` downstream placement is unchanged in the diff.
- Separate mutants rejected: unflagged activation, missing one tile (139), extra underside (653), extra ramp floor (180), retained hull layer, excessive tread (1.8 cm). This exercises the actual selection/placement path with altered code rather than validating a hand-filled dump.
- **Instance cost:** 5,686 → 5,686 with one additional ISM (13 → 14). **Exact source FBX triangle count** via validated polygon/vertex arrays: 188 → 4,172 triangles per replaced mesh; **26,320 → 584,080 (+557,760)** across 140 instances. Both source FBXs are unchanged between the base and candidate. This supersedes the rounded triangle estimate printed by the fit oracle, but says nothing about Nanite cluster/visibility/LOD, draw calls, Lumen glossy-reflection cost or FPS.

## Future-layout guard findings (not failures on this HEAD)

One slab, asymmetry beyond tolerance, a nonqualifying small pair and a third qualifying slab all disabled the deck. The current predicate is *not* a binding to the authored fit: both slabs shifted +100 cm in Y still produced **140**; expanding each by 400 cm at both Y ends still produced **168**. A future checkerboard recipe using both `FloorMetal` and `FloorMetal2` with the latter missing yielded **70** deck plates because groups are resolved independently. The actual checked-in recipe uses one top mesh for both slabs; losing it yielded **0** with flag/plain parity (already missing 225 hull tiles in either run). Do not generalize as fail-closed on any map revision. For broader scope, bind the two authored slabs and validate the whole planned coverage/source asset set before replacing, or rerun the geometry gate on any changed layout/recipe.

## Remaining gates

Lead review only. If separately authorized later: isolate exact-head Windows build and startup/game smoke; matched same-assets flag-off/on View 6 and mirrored approach, walk ramp/portal junctions and look for z-fighting or visible interruptions; controlled repeated fixed-view and four-bot timing with Nanite/Lumen stats and repository gates. No Windows, Blender, UE, network or publication used in this card.
