# 40 cm curb self-test: require proof the curb top was traversed (t_3f5978c8)

Base `b951fbe32615f186dabb29a1b6701e8e0a8d2c37` (night/keel-engine), `ShieldbreakSelfTest.cpp` blob
`45e1c30929b469ec12e189876de179a356f92512`. Branch `engine/curb-height-witness` (local, offline). Test code only.

## Defect (confirmed on the real fixture code, not only on the Lead's report model)

In "One crouch is one slide over a 40 cm curb", Begin ignored the result of `SpawnTestBlock` (it can return
nullptr), and nothing checked that the pawn ever stood on a 40 cm top. The only height test is
`Gap <= 3.f` after clearing. Feed the step a flat runway (gap 0.14 cm throughout), a null curb, or a 20/30/36.5/43.6/60 cm
top, and it still records 4 PASS. The six real b951fbe reports do show a ~40 cm top (gap 40.09) and the expected
off-arm failures. Nobody claims geometry is missing in UE. The defect is that the fixture could not tell.

- Lead report model (`lead_curb_gap_1000.py`, attachment t_28c78605 #31) at the base: exit 1, as expected
  (`evidence/lead_report_model_base.*`).
- Our harness at the base, on the real Begin/Update/checks and runner cut verbatim from b951fbe: exit 1, RED reproduced.
  30 of 60 must-fail scenarios pass (flat, null spawn on the recorded path and on a flat path, five wrong heights,
  NaN top samples and elevated-only-after-clearing, at 30/60/120). All six replays reproduce the recorded reports
  (`evidence/harness_red_base_only.*`).

## Fix (Source/Shieldbreak/Test/ShieldbreakSelfTest.cpp, BuildFeelSteps 40 cm block only, +16/-1)

- `S->bCurb = SpawnTestBlock(...) != nullptr;` A null curb records FAIL "Curb slide test spawned its 40 cm curb"
  and ends the step. MinChecks then adds "ran all its checks -- 1 of 4".
- Traversal witness `S->TopFrames` counts frames after the press and before clearing (`ClearAt < 0`) where the
  whole capsule is past the curb's front (`X > RunwayStart.X + 300 + Radius`), the centre is short of the edge, the
  gap is 40 ± 3 cm and the pawn is not falling. Any one frame on the 7 m top counts. No sample is needed in the
  few cm by the edge, which 30 FPS steps over (~33 cm per frame).
- At the end, `TopFrames == 0` records an extra FAIL "Curb slide test crossed the 40 cm curb top before clearing its
  edge". It is emitted only on failure, so a valid run still records exactly the four unchanged checks.
- Unchanged: the four check names, predicates and thresholds, MinChecks 4, timeout 8 s, press and Phase gates,
  camera/filter guards, cvars, the shared runner, the 20 cm case and all production movement.

## Harness (`harness/`): offline MODEL around real fixture code, NOT Unreal, NOT gameplay

`verify.py` cuts the step runner from `AShieldbreakSelfTest::Tick` and the whole 40 cm block from each source
by text anchors. It pastes them into `harness_main.inc` (UE stubs) and compiles each variant serially with nice 19.
The pawn's per-frame state is replayed from the six recorded b951fbe reports in `inputs/`. Frames before the first
logged INFO row are synthesised on the 40 cm top at the recorded edge speed. Faults are modified copies. Every
scenario runs at 6 world-clock origins, because `Now() - ClearAt >= 0.1f` is a float-rounding toss over 3 frames at
30 FPS and 12 at 120. Replays must give the recorded PASS/FAIL set at every origin and reproduce the report byte for
byte at at least one origin.

Result (`evidence/harness_full.*`, exit 0, 60 scenarios × 6 origins per variant):

| variant | result |
|---|---|
| base b951fbe | RED: 30 must-fail scenarios pass; replays match |
| candidate | GREEN: 0 wrong |
| m1 witness FAIL removed | CAUGHT (24) |
| m2 null-spawn guard removed | CAUGHT (null spawn on the recorded path passes) |
| m3 40 ± 3 cm band removed | CAUGHT (24) |
| m4 `!IsFalling()` removed | EQUIVALENT: falling top samples still FAIL the unchanged "never airborne" check in all 18 runs |
| m5 before-clearing / front / edge window removed | CAUGHT (elevated only after clearing, and others) |

Candidate scenarios (each at 30/60/120 FPS, 6 origins):
- Replays, sb.SlideKeepsStepDown on: 4 PASS, no extra line. Off: the same two expected FAILs
  ("one start, one scrape, never airborne" and "...down on the lower floor within a frame..."), byte-identical to the
  recorded reports.
- Valid: no sample in the 20 cm before the edge; tops of 37.5 and 42.5 cm. All pass with exactly 4 PASS.
- Must fail, and do: flat (0.14 cm), null spawn (recorded or flat path), wrong height 20.09/30.09/36.5/43.6/60.09 cm,
  NaN top samples, falling top samples, elevated only after clearing, early end on the top (2.5 s fallback), slide
  never started, null pawn, and timeout via a hitch in phase 0 ("finished in time" plus "ran all its checks -- 0 of 4").

Limits: this models the world around the real fixture code. The stub world has no collision, so null spawn
"replays" a 40 cm path that UE could not produce. It shows the code cannot pass on it, not what UE would log.
"Slide never started" is modelled by sliding/entry/scrape staying 0 after the press. A missing press is covered by
the phase-0 timeout. Nothing here was built with UBT or run in Unreal. QA must rerun the curb step on the desktop
(t.MaxFPS 30/60/120, sb.SlideKeepsStepDown 1 and 0) before this counts as verified.

Exact commands, limits, hashes and exits: `evidence/commands.txt`.
