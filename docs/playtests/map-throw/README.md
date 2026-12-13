# ImportKeelShell: thrown saves must not leave an old success report (t_b70fc69c)

Offline model only. No Unreal, Windows, Blender or GPU was run. Branch `engine/map-throw` (local only, not pushed),
base `9dfd945` (t_6216d6fa, QA'd in t_8dce38b3 #49), fix commit `880eea3`.

## Defect (reproduced first)

QA #49 `independent/i-head-throws-MI_SB_ShellScreen`, `n-head-throws-0` and `n-head-throws-24`: the child exits 1
on an injected save exception, but `Saved/Logs/MapArtImport.txt` / `KeelShellNanite.txt` stay byte-identical to the
previous successful run (`RESULT OK, 25 meshes` / 25 `nanite on`, `RESULT 25 meshes`) while only 0 or 24 of the 25
meshes have Nanite on when reopened. Cause: the save call is evaluated before `saved(...)` / `fail(...)`, so a raise
skips the report. The 26 `RED base` rows of `run.py` reproduce this at `9dfd945` from the real prior reports in
`fixtures/` (the #49 `before-report` bytes, SHA-256 pinned).

## Fix (`880eea3`, the two scripts only, +46/-15)

- Both stages first overwrite their report with `RESULT FAILED: import started but did not finish` /
  `RESULT FAILED: Nanite pass started but did not finish`. If that write fails, the script raises there, before any
  console command, import, edit or save.
- A raising save appends `RESULT FAILED: saving <path> raised <Type>: <msg>` (Nanite: `RESULT FAILED: <mesh> saving
  <path> raised ...`) after the lines so far, writes the report, then re-raises the same exception object with its
  traceback (bare `raise`). If that write also fails, the error is dropped, the start marker stays and the original
  exception still propagates (no chaining).
- Unchanged: success report bytes, False-return refusals, forced save, palette cache, early stop, prefix, slot,
  size and pivot checks. Earlier successful saves are not rolled back (not transactional).

## Controls (`run.py`, 216 individual checks, exit 0)

| Section | Checks |
|---|---|
| Stage 1 thrown saves (loaded masters `M_SB_Surface`/`M_SB_World`, refreshed and created `MI_SB_ShellScreen`, first and last mesh; seeded and absent report), failure report also refused, I/O refusal (simulated and real `chmod 444`) | 98 |
| Stage 1 controls unchanged from base (success seeded/absent, created palette, 6 False refusals, size, slot; bad prefix and no match differ only in the report) | 19 |
| Stage 2 thrown saves (alias/detached/clean x first/last, absent report), failure report also refused, I/O refusal | 62 |
| Stage 2 controls unchanged from base (3 modes, repeat no-write, absent report, 4 False refusals, ignored setter, already on, mixed) | 26 |
| Guard reversals (no invalidation, no named write, swallowed exception, secondary error escaping, False unchecked, dirty-only save): each turns RED | 11 |

The old suite `docs/playtests/map-save/run.py` is left unmodified. It gives 82 PASS on `9dfd945` (not 83 as
previously written) and 79 PASS / 3 FAIL on `880eea3`; the 3 are the rows that pinned the old stale report on an
exception, bad prefix or no match. Commands, exits and timings: `evidence/commands.log`.

## Limits

A model of the `unreal` boundary, not a native commandlet. Whether UE's Python bridge raises (rather than returning
False) on a real save failure, and the commandlet's exception-to-exit mapping, are unverified. Native acceptance
still needs an authorized fresh-process reload of all 25 packages after `ImportKeelShell.bat`.
