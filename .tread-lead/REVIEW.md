# t_4073c5bc — retain as an offline art option only

No asset substitution, implementation, integration, runtime QA promotion, deployment, performance finding or visual approval. The placement experiment 3c51b0282ceb31834b244f7a70f3ef4cc72683d9 stays RETURNED under t_efe580e2. Live reference c91559ef1c7d29367ad0064d3cd1bf9396abd9c8 is not the candidate. These are separate histories after that common ancestor. No change to any gate.

## Evidence and decision

* Compared detached 1aff5ebd379106ea9bdd4e18138569f7343efc5d (Visuals t_d2b1ab7b, local refs/heads/visuals/keel-tread-lite) to direct parent 460010034bbdc48e8674a901eb8844e14804bcb0, the fit oracle on c91559e. Eight additions confined to docs/playtests/keel_tread_lite/. All eight files, the plan and manifest, authoring reference, palette and both FBXs match the corresponding Git blobs. Tracked tree clean; evidence only in the two private dot directories. The committed README and its hash were verified, independently of the upstream scratch-file warning.
* Inspected keel_tread_lite_comparison.png (full, top views, isometrics and profiles) against keel_deck_fit_plan.png, the manifest, Art/blender/build_keel_shell_kit.py:457–470 and actual FBX/OBJ sections. Top-down and 3/4 comparisons use matched geometric projections, not matched lighting: wire opacity differs and isometric Z is exaggerated 3.5×. Both tiles retain the square outline, four chamfered quadrants, cross seams and four parallel bars per quadrant. Outer and upper strip bounds match all 16 original strips to 0.0001 cm. Nominal local seam is 8 cm (about 7.43 cm after X scaling); the original subdivision pulls the rim inward slightly. The upper 0.2 × 0.2 cm strip bevel survives at midspan, not the lower bevel or tiny corner miters. The flatter cap and single 0.8 × 0.6 cm planar rim replace a softly rounded profile. Sharper seam highlights on glossy Hull are a risk, not an observation in game.
* Panel 4 is qualitative only. keel_tread_lite_gen.py:1664–1676 clamps X rather than intersecting the line with the graph edge. At X=11, Y≈100 cm the pink upper profile plots the X=29.3926 sample's Z=−0.0479, while the corresponding original FBX edge interpolates to Z≈−0.1222 cm (difference ≈0.0743 cm; see comparison.svg:69, sections.json and final.log). The lower trace is also compressed at that edge. Rely on the measured sections, not that endpoint. The issue is in the graphic, not the mesh or the height test, and does not change the qualitative decision. The Lite profile plot uses design constants; the Lead probe checked the actual OBJ sections.
* FBX 7400 polygon end offsets: original 2,022 quads + 128 triangles; fallback 78 quads + 32 triangles. Per tile / for the 140 plan positions: FloorPlate 4,172 / 584,080; Lite 508 / 71,120; FloorMetal 188 / 26,320. These exact source counts supersede the fit plan's rounded estimate. Lite removes 512,960 vs original (87.82%; 459,200 from plates and 53,760 from strips), but is still 44,800 above fallback. The retained tread detail accounts for that entire numeric difference. This is not an optimization over the fallback by source count. No claim about rendered triangles, draw cost, Nanite, Lumen, GPU or FPS.
* Independent QA code was read and replayed, not treated as another generator test. It checks face references, finite normals/UV0, area, projection, oriented edge incidence, connected components, Euler characteristic, volume and convex support, palette, bevel rings, positions, both transform families and portal clearances. 296 positions, 762 paired edges, 21 outward closed touching parts (not a Boolean union), three separate slots (12 Grate, 176 Hull, 320 Steel); 508 ≤ 800. No lightmap UV or importer validation. All 11 QA mutations failed for the expected reasons (see independent.json); the 21 Visuals tests include 14 negative tests. Seeds 1 and 77 matched all five outputs to the commit. Independent JSON matched the archived result byte-for-byte. Lead challenge: the clean baseline passed, while symmetric loss of four strips, full inward base with reversed normals, noncollapsed wrong UV scale and a bad scale on the last yaw-90 tile all failed the intended checks.
* Fit is the oracle's hypothetical one-for-one arrangement only, not a placement test. Blocks 26/27, 7×10 each, no omissions. Both yaw choices fit, but change tread direction. Exact pitch 2600/7 cm closes; the six-decimal transform records leave a maximum ~0.000172 cm X gap with no overlap or overhang. Z=350.6 + 0.8 = 351.4 cm, exactly +1.40 above collision, zero height reserve. Eight sill/glow top differences +1.6/+2.1 cm. No inference about seams at grazing angles, trench-ramp intersections or Z-fighting. No old-deck overlay or change to placement behavior is approved.
* Future product work requires a separate authorized exact-head candidate, independent UE build, import and material/normal/scale checks, smoke, matched visuals including seams, ramp junctions and portals, and controlled matched performance evidence. Preserve all existing signoffs including Vincent's; no lease, Windows, UE, Blender, GPU, network, install, spend, push, merge or publication in this review.

## Audit trail

Private WSL tread-review only. The only imported QA input was the declared parent handoff archive, not a sibling checkout or script executed there. Paths below are relative to the review root. input.sha256 records all reviewed input and evidence digests; qa/replay.sh, qa/replay.log, replay.log and final.sh/final.log preserve commands, checks, outcomes and traces. The archive contains evidence, not product assets. Use only the pinned detached checkout with its sparse inputs. Bash, Python 3.14.9 stdlib, no installs. Verification commands (exit 0 unless marked):

```bash
cd "$HERMES_KANBAN_WORKSPACE"
export GIT_NO_LAZY_FETCH=1 GIT_LFS_SKIP_SMUDGE=1 GIT_OPTIONAL_LOCKS=0 GIT_ALLOW_PROTOCOL=none
git status --short --branch
git sparse-checkout list
git log -3 --format='%H %P %s' 1aff5ebd379106ea9bdd4e18138569f7343efc5d
git diff --name-status 460010034bbdc48e8674a901eb8844e14804bcb0 1aff5ebd379106ea9bdd4e18138569f7343efc5d
# Only after clean detached base and matching Visuals ref:
git -c core.hooksPath=/dev/null switch --detach 1aff5ebd379106ea9bdd4e18138569f7343efc5d
umask 077
mkdir .tread-lead
q=/home/addversity/projects/Shieldbreak-fps-precision/tread-qa/.tread-qa-evidence/t_b30268b4-qa.tar.gz
cp -n -- "$q" .tread-lead/
(cd .tread-lead && printf '%s  %s\n' 9e4730fff9e5fc95af7bc250eea9fe69124192871b24e65ca85f3b219ef4cffe t_b30268b4-qa.tar.gz | sha256sum -c - && tar -tzvf t_b30268b4-qa.tar.gz)
mkdir .tread-lead/qa
tar -xzf .tread-lead/t_b30268b4-qa.tar.gz -C .tread-lead/qa --no-same-owner --no-same-permissions --keep-old-files independent.py independent.json replay.sh replay.log
sha256sum .tread-lead/qa/*
mkdir .tread-qa-evidence
cp .tread-lead/qa/independent.py .tread-qa-evidence/
set -o pipefail
nice -n 9 bash .tread-lead/qa/replay.sh 2>&1 | tee .tread-lead/replay.log | python3 -IB -c 'import sys; print("".join(s for s in sys.stdin if not s.startswith(("+", "test_"))))'
cmp .tread-qa-evidence/independent.json .tread-lead/qa/independent.json
nice -n 19 python3 -IB .tread-lead/challenge.py | tee .tread-lead/challenge.json
# Lead harness only: first sections.py invocation (below) exited 1; identical preserved repro also exited 1:
nice -n 19 python3 -IB .tread-lead/sections.initial.py 2>&1 | tee .tread-lead/initial.log
# Line 134 originally subtracted float 350.0 from a Fraction, yielding 1.3999999999999773; converting that input via F(str(...)) gives exactly 7/5. No tolerance, checked value or candidate changes.
nice -n 19 python3 -IB .tread-lead/sections.py | tee .tread-lead/sections.json
nice -n 19 bash .tread-lead/final.sh 2>&1 | tee .tread-lead/final.log | python3 -IB -c 'import sys; print("".join(s for s in sys.stdin if not s.startswith("+")))'
sha256sum -c .tread-lead/input.sha256
```

`final.sh` verifies the corrected result, the QA archive and JSON, control outcomes, preview endpoint, SHA chain and Git scope. Its xtrace is internal evidence; `git symbolic-ref -q HEAD` in the archived replay returns 1 as expected for detached HEAD. The initial Lead probe failure was confined to the untracked harness. Rerun logs include temporary path names and timing, so their hashes are run-specific.
