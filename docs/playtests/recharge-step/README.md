# Recharge step: restore the skipped pre-delay shield check (t_b9b6de5d)

Offline only. No Unreal, no desktop run, no Windows or cmd.exe. Everything here is a model of the
self-test step and its report gate, and none of it is a game result.

## The defect (#56, Lead, from t_14cfab7b comment 464)

`Recharge delay and refill` (Source/Shieldbreak/Test/ShieldbreakSelfTest.cpp) had `Begin = nullptr` and
wrote its first check, `No recharge before the delay`, only `if (Phase == 0 && ...)`. On the default
route the last feel step, `Being shot jolts the first-person gun, never the aim`, ends at `Phase = 1`.
`Main menu launch rules` and `Shield absorbs damage` never reset Phase; the second one only spawns A and
sets `Mark = Now()`. So the recharge step started at Phase 1 and silently skipped the first check. Both
real full reports (#48: 218/0 fed2dad, 208/1 333f058) lack it and still pass the other two checks. This
is a fixture defect, not evidence about the shield timing in play.

## The change

- **Fixture only.** The step's Begin is now `[this]() { Phase = 0; }`. It does not touch A, B, Mark or
  the spawned actors, and the other steps are unchanged; the harness checks that the source is identical
  to a078c44 outside this one statement and its comment. The first check also needs its sample inside the
  existing window `[delay - 0.4 s, delay)`. A first sample at or past the delay (a hitch beyond UE's
  0.4 s frame clamp, or a stale Mark) now FAILS, with the detail
  `shield X at Ys, first sample after the delay`, instead of passing on a late zero. The threshold
  (`== 0`), window start, refill and health checks are unchanged. There is no production shield change.
- **Report gate (the approved t_14cfab7b helper, t_76cdeb11 PASS-offline).** `Tools/SelfTestReport.py`
  REQUIRED gains `No recharge before the delay`, first in `Recharge delay and refill` (218 section-check
  pairs, was 217). `derive.py` gets one `RESTORED` entry. It is used only when the restoring fix is in
  SOURCE, the identity is a literal Check inside that statement, and the derivation report lacks it. It
  is placed in source order. A real all-pass report of the fixed source should replace this entry.
- **Historical vs future.** The real 218/0 (blob b7dbcdb) is now refused by the current helper:
  `mandatory check missing from section 'Recharge delay and refill': No recharge before the delay`. The
  a078c44 helper still accepts it (pinned). No real report contains the restored check, so the full-report
  positive is **modeled**: real 218/0 plus one made-up row (`shield 0.00 at 4.13s`, the harness's 30 Hz
  value), 219/0. Removing that row and re-totalling gives the historical 218/0 byte for byte. That is
  refused, as are kept totals, a FAIL row, a duplicate, a row moved to `Shield absorbs damage`, and an
  empty row. The real reports are not edited on disk.

## Files

- `harness.cpp`: stubs plus a scripted previous step. It `#include`s slices that `run.py` cuts fresh from
  each revision: the real `Tick` body, the whole recharge `Steps.Add` statement (Begin and Update),
  `ShieldOf`/`HealthOf`, `Num`, and the default tuning values.
- `run.py OUTDIR [--base REV] [--candidate REV]`: case matrix at 30/60/120 Hz, with entry Phase 0 and the
  inherited 1. Cases: valid, premature gain, missing setup (undamaged dummy, no dummy, Mark never set),
  late refill, failed health, and hitches (a missed window beyond the clamp with a zero shield, one
  landing just after the delay, and clamped 0.4 s hitches into the window). It also runs a clamped-hitch
  family (800 pre-window sample times per rate) and the mutants.
- `run_evidence.py`: runs everything above, plus derive, the scope and result controls, and pinned
  comparisons. It writes `evidence/` (see `evidence/inputs.txt`, `SHA256SUMS`).
- `evidence/red56/`: the original #56 RED replay before any edit (driver exit 0 = RED reproduced).

## Requirement per case (run.py)

Exactly the three named checks, once each and in order. No timeout row. PASS/FAIL flags as expected:
premature, missed window and missing setup fail the first check, late refill fails the second, failed
health fails the third. The first check logs the original time since the hit, and the missed-window
wording appears exactly when that time is >= delay. The next step starts at Phase 2, and the step kept A
and Mark and cleared no dummies.

## Limits

- Model only. The shield and health values are deterministic stimuli, not the shield component.
  `Shield absorbs damage` is scripted. Only Tick, the recharge statement, the getters, Num and the tuning
  values are real code.
- The first check still takes one sample in `[delay - 0.4, delay)`. A gain that starts after that
  sample and before the delay is not observed (unchanged design, no new threshold).
- The `begin_also_resets_mark` mutant is caught only by the `Mark never set` case. In the real route,
  Begin runs on the same frame as `Shield absorbs damage` sets Mark, so the two values are equal there.
- `docs/playtests/selftest_scope/run_evidence.py` and its evidence are pinned to a078c44. Its expected
  failure list for the earlier controls predates this requirement; use this folder's `run_evidence.py`
  at this revision.
- Still needed: a native build, and a desktop full self-test of this revision that writes the check
  (`-SBTestFilter=Recharge` alone runs without the setup step and fails by design). After that, a real
  all-pass report should replace the RESTORED entry (rerun derive.py). Copied-report authorship and the
  post-editor replacement window are unchanged residuals (t_7b4f2909).
