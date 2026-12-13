# ImportKeelShell reports: keep the start marker when a later report write fails (t_f9a9f4c2)

Offline model only. No Unreal, Windows, Blender or GPU was run. Branch `engine/map-report` (local only, not pushed),
base `fdceca7` (t_b70fc69c; QA #55 `t_1403dcec` RETURN, Lead `t_19856d67` confirmed), fix commit `13afc6e`.

## Defect (reproduced first, at the clean base)

QA #55 `independent.py`, unmodified: matrix **98/100, exit 1**, legacy **35/35, exit 0** (`evidence/red55-*`).
`i-existing-secondary-write-1`, `n-alias-0-secondary-write-1` and `n-clean-24-secondary-write-1` throw a save, then
fail the failure report's `write()` with ENOSPC after `open(report, "w")` has already truncated it. The report is
left at **0 bytes**, not the 49/54-byte start marker that the secondary-open controls keep. This suite's base rows
show the same with a partial write (20 bytes), a failed flush, the real kernel file-size limit (EFBIG) and, for a
success, the report minus its last LF with exit 1. A failed close leaves a complete `RESULT OK` / `RESULT 25 meshes`
in place with exit 1.

## Fix (`13afc6e`, the two scripts only, +60/-4)

- Unchanged: the start marker `RESULT FAILED: ... started but did not finish` is still written in place, first.
  If it can't be written (including a read-only report), the script raises before any work.
- Every later report (the named failure after a thrown save, a False refusal, the final result) goes through
  `publish`:
  1. Create `Saved/Logs/.<pid>-<16 hex>.<report name>` with `open(..., "x")`, an exclusive create, so the run never
     writes into a file it did not create.
  2. Write, `flush`, `close`.
  3. `os.replace` it over the report.

  If any step fails, the report is not touched (it keeps the start marker), only that temporary file is removed,
  and the error propagates. A failed exclusive create removes nothing.
- After a thrown save the publication error is still swallowed, so the save's own exception and traceback end
  the run. A failed final publication exits 1 with the start marker (fail closed). Success bytes, events, saves,
  cache and store are unchanged.

The temporary name ends with the report's name, so the earlier suites' report hooks (`endswith(report name)`)
count and fault it as the report write it replaces.

## Controls (`run.py` + `child.py`, 462 individual checks, exit 0)

`child.py` wraps the pinned `map-throw/{import,nanite}_child.py`, which run each script byte for byte against a
simulated `unreal` module. It adds real-file faults on the Nth write-open of the report family: the report and
same-folder dot files ending in its name. The faults are:

- open refused;
- write of the first K characters to disk, then ENOSPC;
- flush writes K characters, then ENOSPC;
- close error after a full write;
- `os.replace` refused;
- real `RLIMIT_FSIZE` (SIGXFSZ ignored).

Each fault records the file it hit. Every run also has two unrelated files in `Saved/Logs`: `other.log` and an
old-looking temporary name, which is the collision target.

| Section | Checks |
|---|---|
| Per stage, 4 scenarios (thrown save early/late, False refusal, success; Nanite alias and clean modes): no-fault adjacent control, 7 faults at the publication, RLIMIT at exactly the report size (pass) and one byte under it (last LF refused) | 2 x 214 |
| Per stage: start marker refused (simulated open/partial write, absent report, real `chmod 444`): exit 1, zero work, identical to base | 2 x 8 |
| Per stage: temporary name already taken: exit 1 `FileExistsError`, marker kept, the other file untouched | 2 x 1 |
| Guard reversals per stage: direct write, no cleanup, cleanup of an unowned file, non-exclusive create, replace before close, published start marker, secondary error escaping (each RED); no flush (declared equivalent: close flushes) | 2 x 8 |

Each faulted candidate row proves that the fault reached the candidate's own temporary file at write-open #2 (for
RLIMIT, the kernel's EFBIG at exactly the limit). It also checks:

- the report is exactly the start marker;
- events, saves, cache and the reopened store match the no-fault run;
- the original save exception (unchained, frames ending at the injection) or the publication error ends the run;
- only that temporary file was removed, and no other file changed.

The paired base row shows the defect on the same fault (0 or 20 bytes, last LF missing, full report with exit 1).
Open refusal keeps the marker on both. Replace is not reachable on the base, which never renames.

Pre-fix control: the same suite with candidate = base gives 262/462, exit 1. All 64 base-side rows pass
(`evidence/pre-base*`).

## Historical suites, unmodified (`evidence/old-*`, `replay-a4*`)

- `map-throw/run.py`: **216/216, exit 0**, verdict lines identical to its committed `evidence/new.stdout`.
- `map-save/run.py`: **79/82, exit 1**, the same 3 rows as at `fdceca7` (they pinned the old stale report). State and
  report bytes are identical; stderr differs only in traceback line numbers and paths.
- #43/#44 repo-only replays: byte-identical to the #55 archive.
- #55 `independent.py` and #49 `qa.py` are pinned to their own heads, so they serve as the original RED only.

Exact commands, times and exits: `evidence/commands.log`.

## Limits

This models the `unreal` boundary and a Linux filesystem; it is not a native commandlet. Not verified:

- Windows `os.replace` over a report that another process holds open. A refusal there takes the tested
  fail-closed path.
- Native durability. No fsync is done; the rename is not claimed atomic across a crash or power loss.
- A crash between create and rename would leave a `.<pid>-<hex>.<report>` file behind.

The replaced report takes the new file's default permissions. A False refusal whose report can't be published
still exits with the I/O error rather than `Could not save` (unchanged from the base). Earlier saves are not rolled
back. Native acceptance still needs an authorized fresh-process reload of all 25 packages after
`ImportKeelShell.bat`.
