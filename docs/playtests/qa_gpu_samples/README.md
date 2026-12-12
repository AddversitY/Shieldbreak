# QA GPU sample adapter (QA tooling only, removable)

Task `t_540d469e`. It follows Keel `t_97bce31f` run 76 B, where the typeperf CSV parse threw a blank
`StopIteration` on child sample 5 (owned child 33556 exit 124; the raw row was not saved, so the cause is
unknown). It also covers lead note #80 on Grip run 80. There, one `Get-Counter -MaxSamples 205` stream opened
before launch kept a single 926-name set, so owned PIDs 34048/7376 never appeared, and dwm.exe (PID 2024)
peaked at an external sum of 30.165/13.569 %.

The adapter makes one bounded Get-Counter call per sample, so the wildcard is re-enumerated every time, and it
fails closed. It is not a launcher and runs no service. Nothing outside this folder uses it. To remove it,
delete the folder.

| File | Purpose |
|---|---|
| `gpu_samples.py` | Adapter + CLI (stdlib, Python ≥3.8): collector, snapshot judge, window monitor, replay |
| `controls/legacy_cut.txt`, `controls/legacy.py` | Verbatim Keel #76 `supervisor.py` lines 28–35 and 55, checked against the pinned hash and the read-only source |
| `controls/run_controls.py` | The same cases run against `--impl legacy`, or `--impl adapter [--module <revision>]` |
| `controls/replay_run80.py` | Read-only parser replay of the real run-80 `*.gpu.jsonl` rows |
| `controls/fake_powershell.py` | Stand-in collector process for offline controls |
| `examples/watch-*.jsonl` | Journals written by `watch` through the fake collector |
| `evidence/` | Logs from the commands below |

## Verdicts and gates

| Verdict | Exit | Meaning | What to do |
|---|---|---|---|
| `QUIET` | 0 | Every reading is valid, the owner is attributed when required, the window is covered and the gate is not exceeded | Proceed |
| `INVALID` | 2 | The telemetry cannot be trusted. This makes no claim about load | Read `reasons` and the kept raw file; fix the counters, collector, owner or window, then re-sample. Never score the run |
| `BUSY` | 3 | Valid telemetry exceeds the gate | Find the PID/engine or sum in `busy_evidence` (dwm counts too), then wait for a quiet desktop |

There are two gates. Both are fixed in code, and the caller has to choose one; there is no default threshold:

- `keel`: any single external engine instance above 10 %. This is the Keel supervisor's `quiet_validate`.
- `grip`: `math.fsum` of all external engine instances above 10 %. This is Grip `run80.py`'s `gpu_row`.

Exactly 10.0 is QUIET under both. `Monitor(gate=..., require_owner=...)` has no defaults: `Monitor()` raises.

INVALID takes precedence over BUSY. Busy readings inside invalid samples are still listed in `busy_evidence`.

**A sample is INVALID** in any of these cases:

- **Output:** not one JSON document; wrong schema; missing or non-UTC timestamps.
- **Time:** stale by more than `--max-age` (5 s); a timestamp in the future.
- **Readings:** `count` ≠ readings received; an empty sample; a malformed reading; an unknown or leading-zero
  PID instance; a mismatched counter path; a duplicate instance; a status other than PDH 0/1.
- **Values:** a value that is not a plain decimal string within 0..100 (NaN, Infinity, blank, negative, >100,
  JSON number).
- **Owner:** no external readings (an owner-only or filtered sample). With `require_owner=True`, no verified
  running owner, or the verified owned PID absent from the counters (startup, a frozen instance set, or the
  wrong PID).
- **Collector:** a timeout, a non-zero exit, or a start failure.

### Scored windows versus passive diagnostics (lead/QA #84, task `t_a46042a5`)

A window `finish(start, end)` is **scored** (QUIET or BUSY, `scoring: "eligible"`) only when demonstrable
provider intervals cover every instant of `[start, end]`. Every other window is INVALID with
`scoring: "refused"`. Its per-sample results are still summarised under `passive` (`verdict`,
`quiet`/`busy`/`invalid` counts), and `busy_evidence` is still reported. `passive` is a diagnostic only and is
never a scored result.

- **Demonstrable interval.** An `sb-gpu-sample/2` sample proves the interval `(previous, this]` only if the
  sample received immediately before it is from the same `query_id`, has `seq` one lower, and has a
  `timestamp_utc` that exactly equals this sample's `interval_start_utc`. Both samples must be valid. The
  first sample of a query (priming) proves nothing, because its start was never observed. Intervals longer
  than `max_interval_s` (2 s) are INVALID, because averaging dilutes a short burst. Nothing is inferred:
  there is no "1 s per row", and a point reading proves no span of time.
- **sb-gpu-sample/1 point readings are never scored.** This is what the current single-shot Get-Counter
  collector emits. Its output does not show which interval each value measured, so a window made of them is
  refused with `scoring refused: no demonstrable provider interval`. This applies to `watch` and to every
  existing journal, including `examples/`. `watch` also has a wall-clock window that starts before its first
  sample, so it can never be scored. It is a passive check.
- **External continuity.** Every external instance in the previous sample must still be present in the
  next one. The only exception is a process proven to have exited: its PID is absent from the next sample's
  independent `live_pids` list. Any other disappearance is `unknown churn` and makes the window INVALID,
  whatever the self-reported `count` says. New instances and owner-engine churn are allowed.
- **Owner exclusion needs a genuine live child.** `OwnedChild` accepts only a `subprocess.Popen` started
  here that is still running. Exclusion is honoured in a scored window only for samples taken through
  `Monitor.sample(owned)` while `poll() is None` before and after collection. A PID passed to `Monitor.add` is
  caller-asserted: it still excludes for that sample's diagnostic verdict, but the window is refused.
  `evaluate_snapshot(own_pid=...)` stays a trusted-call snapshot judge.
- **Journals are untrusted.** `replay` never honours `own_pid`/`own_alive`. It refuses a journal that claims
  them, and it refuses any `require_owner: true` journal. Every journal line must be a JSON object with
  exactly the keys `watch` writes. Anything else gives a structured INVALID and exit 2: duplicate keys,
  NaN/Infinity tokens, `null`/list/number/string records, unknown kinds or keys, non-UTF-8 bytes, or a
  missing/empty file.
- **Strict JSON.** Duplicate keys in collector output or journals are INVALID, so the last value cannot
  silently win.
- **Limits.** `max_gap_s`, `max_age_s` and `max_interval_s` must be finite numbers > 0 (not bool or string).
  `Monitor`/`evaluate_snapshot` raise `ValueError` otherwise. `replay()` and the CLI (`--max-gap`,
  `--max-age`, `--max-interval`) return a structured INVALID with exit 2. CLI output is standard JSON
  (`allow_nan=False`). Limits are exact and inclusive (see "Exact decimal limits" below).

`sb-gpu-sample/2` is the contract for an interval-proving provider. It adds `interval_start_utc`, `query_id`
(8–64 chars of `[A-Za-z0-9_.-]`), `seq` (integer ≥ 1) and `live_pids` (unique PIDs; every reading's PID must
be listed). **No real collector produces it yet.** Only the offline fake (`controls/fake_powershell.py`
`chain*` modes) and synthetic fixtures do. So, today, no Windows collector in this folder can yield a scored
QUIET window. Keel/Grip captures must not treat this adapter as a quiet-desktop pass until such a provider
exists and is verified on Windows.

**A window is also INVALID** in any of these cases:

- **Bad bounds:** `end <= start` (reversed or empty).
- **Gaps:** an uncovered segment anywhere, including before the first demonstrable interval or after the
  last provider timestamp (stale endpoint); a gap over `--max-gap` between samples; a duplicate or
  out-of-order timestamp; a `seq` skip or an `interval_start_utc` that does not match.
- **Owner:** with `require_owner=True`, any window sample (a linked interval overlapping the window, or a
  timestamp inside it) without the attributed owner. Late appearance and absence throughout both fail.
- **Faulty samples:** any invalid sample, whether inside or outside the window.

PID prefixes are never matched. Once the child exits, its PID counts as external.

Window output records `peak_external`, `peak_external_sum` and `coverage` (`in_window`, `outside_window`,
`valid_in_window`, `owner_attributed`, `window_s`, `in_window_span_s`, `provider_intervals`,
`demonstrated_s`, `uncovered_s`, `measured_fraction` = demonstrated/window, `max_interval_s`, `max_gap_s`,
`proven_exits`, `unknown_churn`). The old `measured_s` (1 s per sample) is gone. With `--raw-dir`, every BUSY
or INVALID sample keeps one file
`gpu-<verdict>-<utc>-<n>-<sha12>.json`. The file holds the reasons and the redacted raw text (max 4 MiB) with
its sha256, is opened with `x` and is never overwritten. Redaction removes UNC hosts, `C:\Users\<name>` and the
values of `COMPUTERNAME`/`USERNAME`/`USER`/`USERDOMAIN`. A valid snapshot passes through redaction
byte-identical (tested).

### 100 ns timestamps and gate types (QA #104, task `t_cd5581bb`)

.NET `o` timestamps have seven fractional digits (100 ns ticks); `datetime` keeps six. Before this fix
`parse_utc` dropped the seventh digit, so an `interval_start_utc` 100 ns after the previous provider
timestamp compared equal and a 100 ns hole was scored QUIET. Now:

- `parse_utc` returns `UtcTicks`, a `datetime` subclass that keeps the seventh digit. Its `==`, ordering,
  hash, `isoformat()` (prints all seven digits when the tick is non-zero) and `± timedelta` are exact.
- Every decision is made on exact integer ticks or `Fraction` seconds (`_ticks`, `_span`): interval
  adjacency, `interval_start_utc` before `timestamp_utc`, sample ordering and `max_gap`, `max_age` and the
  1 s future tolerance, `max_interval`, window bounds, uncovered segments and demonstrated time. Float limits
  compare exactly, so 1.0000001 s is over a 1 s limit and exactly 1 s is not.
- Reported seconds keep 7 decimals (a one-tick hole is not shown as 0). Reason texts keep the old 3-decimal
  form unless that would hide a tick. Plain `datetime` bounds passed to `finish` work as before (tick 0).
- The gate is type-checked before the membership test. A start record whose gate is `[]`, `{}` or any
  non-string gives a structured INVALID with exit 2 and no traceback; `Monitor`/`evaluate_snapshot` raise
  `ValueError` (it was `TypeError`).

Nothing is rounded into eligibility, and no scoring rule, gate or limit was relaxed. A one-tick overlap is
also INVALID, as before only exact adjacency links.

### Exact decimal limits (QA #112, task `t_52ef5972`)

After #104, durations were exact (`Fraction` of 100 ns ticks) but limits were still `float`. `float("0.3")` is
slightly below 3/10, so an interval, gap or age of exactly 0.3 s was refused with `0.300s > 0.3s`. Now every
limit is a `Limit`, an exact `Fraction`, and every check is `duration > limit` on exact values: the limit is
inclusive, one tick more is over it, and there is no tolerance.

- **CLI text** (`--max-interval`, `--max-gap`, `--max-age`) is parsed as an exact decimal, never through
  `float()`. Accepted: ASCII digits, an optional `.digits` fraction and an optional exponent of at most three
  digits (`0.3`, `0.30`, `15`, `3e-1`, `300e-3`), at most 64 characters, value > 0 and no larger than the
  largest double. Extra digits are kept: `0.300000000000000000001` is just above 0.3, and
  `0.29999999999999999999` or `2.9999999999999999e-1` is below 0.3, so they refuse an exact 0.3 s duration
  (`float()` rounds both up to the 0.3 double). Everything else is a structured INVALID, exit 2:
  `nan`/`inf`, zero, a sign, spaces, `.3`, `3.`, `_`, hex, non-ASCII digits, units, exponents of four or
  more digits (refused before any big-number work), values that overflow a double, and overlong text.
- **API floats** (`Monitor`, `replay`, `evaluate_snapshot`) mean the decimal of their shortest `repr`, which
  is what the literal says: `0.3` is exactly 0.3 s, `0.1 + 0.2` is 0.30000000000000004 s and
  `math.nextafter(0.3, 0)` is 0.29999999999999993 s (refuses 0.3 s). `int` is exact. bool, str, None,
  `Fraction`/`Decimal` and other types, nonfinite, zero, negative and out-of-range values (for example
  `10**400`, which raised `OverflowError` before) raise `ValueError` or give a structured INVALID.
- **Diagnostics** show the limit as configured: `0.3s`, `15.0s` and `5.0s` (as before), or the exact text
  when the double would misstate it (`max_interval 0.29999999999999999999s`). Coverage keeps
  `interval_limit_s`/`gap_limit_s` as JSON numbers (`float` of the limit); decisions never use that float.
- Defaults (15 s gap, 5 s age, 2 s interval), gates, owner rules, sampling and the collector are unchanged.

### Limit input boundary (QA #120, task `t_0a8b5e02`)

QA #120 found two public paths that skipped validation. An API caller could pass a pre-built `Limit`,
which was trusted as-is: `Limit(10**400, '1e400')` scored a sample 5.0000001 s stale as QUIET/eligible
for `max_age_s` and raised `OverflowError` for interval/gap. And split CLI `--max-interval -inf` was taken
by argparse as an option, so it exited 2 with usage text and no JSON. The fix keeps untrusted input apart
from normalized configuration and validates at exactly two boundaries:

- **API: `_limit` is the only way in.** `Monitor(...)`, assigning `Monitor.max_gap_s`/`max_age_s`/
  `max_interval_s` after construction, `replay()` and `evaluate_snapshot()` all go through it. It accepts
  `int`, `float` (the decimal of its shortest repr) or an exact-type `Limit`. A `Limit` gets the same
  checks as any other value, using its exact numerator and denominator, and its display text is ignored.
  The value must be finite, > 0, no larger than the largest double, and an exact decimal. The result is
  always a new normalized `Limit`, so a caller's object is never kept or trusted. Zero, negative, out-of-
  range, non-decimal (`1/3`), malformed or empty `Limit`s and `Limit` subclasses raise `ValueError`
  (`Monitor`, `evaluate_snapshot`) or return a configuration INVALID (`replay`). They never produce QUIET or
  another exception type. Error text never calls `str()` on a huge int.
- **CLI: limits are taken out before argparse.** `take_limit_args` removes every `--max-gap`/`--max-age`/
  `--max-interval` occurrence and checks it with `limit_from_text`. That covers split, joined and
  unambiguous abbreviations (`--max-a`, as argparse allows). A split value is always the next token, even
  `-inf` or `--`. A missing value or an ambiguous prefix (`--max`) is also a configuration INVALID. Every
  occurrence must be valid, and the last one is used. Scanning stops at `--`. Failures give strict JSON
  INVALID, `scoring: "refused"` and exit 2, for both `replay` and `watch`, before any sampling. Other
  arguments still go to argparse unchanged.
- Valid values are unchanged: exact decimal text, float semantics, inclusive comparisons with no tolerance,
  and the same defaults and diagnostics.

QA #135 (extended, 90/91) found that #120 made a valid limit's *display* able to refuse it. `_limit`
recomputes the display text with `_shown`, which wrote the scaled numerator with `str()`. A valid exact
decimal with more digits than Python's int-to-str limit (4300), such as `Limit(Fraction(d+1, d))` at
`d = 10**4300`, made `str()` raise `ValueError`. `Monitor` then refused the limit, and `replay()` returned
configuration INVALID for a valid 1 s journal. The fix changes display only. `_shown` counts digits
without text (`_digits`). A decimal over 640 significant digits (Python's smallest allowed
int-to-str limit, so the setting never matters) shows its first 17 digits, truncated rather than rounded,
as `1.0000000000000000...(4301 digits)e0`. Shorter values show exactly as before. The stored value,
every comparison, defaults, validation and the CLI are unchanged, and nothing global is set.
`controls/display_controls.py` covers all three limits on both sides of 1 s at `d = 10**4299`, `10**4300`
and `10**4301`, using `Monitor`, assignment and `replay()`. Above 1 s is QUIET. Below 1 s is a timing
refusal, never configuration. Stale samples and invalid values still refuse. A misleading display text
is ignored. Formatting matches the base on normal values, and it passes under `-X int_max_str_digits=640`
and `=0`.

## Collector

The collector makes one bounded call per sample: `powershell.exe -NoLogo -NoProfile -NonInteractive
-ExecutionPolicy Bypass -EncodedCommand <PS_SCRIPT>`. That runs
`Get-Counter '\GPU Engine(*)\Utilization Percentage' -SampleInterval 1 -MaxSamples 1` with
`$ErrorActionPreference='Stop'`. It opens no stream before launch, so the instance list is re-enumerated on
every call. Values are invariant `R` strings, the host is stripped from paths, and the subprocess timeout
defaults to 8 s (2–20 s in the CLI). The collector reads counters only and writes nothing on Windows.

## Commands

Run these from this folder with `python3 -I -B`.

| Command | Expected |
|---|---|
| `controls/run_controls.py --impl legacy` | exit 1 (discriminating control; 10/46) |
| `controls/run_controls.py --impl adapter --module <0f19d68 copy>/gpu_samples.py --out <new-dir>` | exit 1 (red: before the lead #80 fixes) |
| `controls/run_controls.py --impl adapter --module <faede4a copy>/gpu_samples.py --out <new-dir>` | exit 1 (red: before #84; 73/80) |
| `controls/run_controls.py --impl adapter --out <new-dir>` | exit 0 (green; 7 expectations superseded by #84, printed with old values) |
| `controls/window_controls.py --out <new-dir>` | exit 0 (green, 97/97) |
| `controls/window_controls.py --module <faede4a copy>/gpu_samples.py --out <new-dir>` | exit 1 (red, 4/97) |
| `controls/tick_controls.py --out <new-dir>` | exit 0 (green, 39/39; QA #104) |
| `controls/tick_controls.py --module <643e675 copy>/gpu_samples.py --out <new-dir>` | exit 1 (red, 18/39) |
| `controls/limit_controls.py --out <new-dir>` | exit 0 (green, 234/234; QA #112) |
| `controls/limit_controls.py --module <9e3952a copy>/gpu_samples.py --out <new-dir>` | exit 1 (red, 190/234) |
| `controls/input_controls.py --out <new-dir>` | exit 0 (green, 231/231; QA #120) |
| `controls/input_controls.py --module <ce4cac5 copy>/gpu_samples.py --out <new-dir>` | exit 1 (red, 96/231) |
| `controls/display_controls.py --baseline <6c138e5 copy>/gpu_samples.py --out <new-dir>` | exit 0 (green, 124/124; QA #135; also with `-X int_max_str_digits=640` and `=0`) |
| `controls/display_controls.py --module <6c138e5 copy>/gpu_samples.py --baseline <same> --out <new-dir>` | exit 1 (red, 74/124) |
| `controls/replay_run80.py <run80 archive dir>` | exit 0 (real rows; read-only) |
| `gpu_samples.py replay examples/watch-ok.jsonl` | exit 2 since #84 (was 0): sb/1 points, scoring refused, `passive` QUIET |
| `gpu_samples.py replay examples/watch-busy.jsonl` | exit 2 since #84 (was 3): refused, busy evidence kept, `passive` BUSY |
| `gpu_samples.py replay examples/watch-nan.jsonl --raw-dir <new-dir>` | exit 2 |

The QA-owned `independent.py` from `t_a61b2f02` (sha256 `6c55adae…2eb2b`) gives 32/33 against this
adapter (exit 1). All seven #84 reds now match. The one remaining mismatch is a known incompatibility:
`valid owner-engine and external-PID churn` expects QUIET from three sb/1 points with a caller-asserted
owner (`Monitor.add`). In that data PID 421 vanishes with no exit proof, and the points prove no interval.
Under #84 all three facts must refuse scoring. The covered, proven equivalents are in `window_controls.py`.
`live child + external PID exit proven by live_pids` is one bracketed sb/2 window with a live `OwnedChild` sampled
through `Monitor.sample` and a proven external exit: QUIET, with `proven_exits` 3 (PID 10000's three engines).
Its negative twin, where the PID stays in `live_pids`, is INVALID with `unknown_churn` 3.

The #84 runs of every command above are in `evidence/w84_*.log`, with scratch paths replaced by `<scratch>`.
`w84_indep_faede4a.log` is the same `independent.py` against `faede4a` (26/33, exit 1).
The QA #104 runs are in `evidence/w104_*.log` (same `<scratch>` replacement); `w104_exact.log` is the
unmodified QA `exact_controls.py` (sha256 `3badefc4…c17a`), 22/22.

The QA #112 runs are in `evidence/w112_*.log`: the red `limit_controls` run on `9e3952a` (190/234), the
green suites, the QA minimum repro for all three limits (exits 0/0/0 at 0.3 s, 0/0/0 at 0.2999999 s,
2/2/2 at 0.3000001 s), the unmodified QA `independent_ticks.py` (sha256 `9f2a0ab7…1833`) 59/59, unmodified
`exact_controls.py` 22/22 and `independent.py` (sha256 `6c55adae…2eb2`) 32/33 with all 33 outcome tuples
identical to QA's #112 run.

The QA #120 runs are in `evidence/w120_*.log`. `input_controls` is red on `ce4cac5` (96/231) and green
(231/231). QA's unmodified `minimum.sh` shows the stale `Limit` age QUIET and the interval
`OverflowError` turning into configuration INVALID, and split `-inf` now returns JSON. QA's unmodified
`decimal_oracle.py` goes from 291/303 (red, the same 12 failures QA reported) to 303/303. QA's unmodified
`suites.sh` and `check_suites.py` pass: #112 59/59 (red 56/59), exact 22/22, tick 39/39, run 80/80, window
97/97, decimal 234/234, #84 33-tuple parity with the known v1 mismatch, passive 2/2/2 and minimum 2/0/2.

Live, counter-only check for independent QA on Windows (bounded to at most 30 samples; not run by the author):

```
python3 -I -B gpu_samples.py watch --gate keel --samples 5 --interval 4 --timeout 8 --journal <new>.jsonl --raw-dir <new-dir>
python3 -I -B gpu_samples.py replay <new>.jsonl     # must reproduce the watch exit code
```

Since #84 both commands exit 2 (`scoring: "refused"`), because the real collector emits sb/1 points. That is
expected, not a fault. The passive check reads the per-sample lines and the `passive` block: timestamps,
status codes, count against distinct names, and latency. Live availability does not make a window scored.

From WSL, add `--powershell /mnt/c/Windows/System32/WindowsPowerShell/v1.0/powershell.exe`.

Supervisor call pattern (example only; no supervisor was changed). Use one Monitor per scored window.

```python
import gpu_samples as G
owned = G.OwnedChild(p)                                  # p = the job-assigned subprocess.Popen
mon = G.Monitor(gate='keel', require_owner=True, raw_dir=str(OUT / 'gpu-raw'))   # 'grip' for Grip
start = G.utc_now()                                      # scored rendering begins (not process start)
while p.poll() is None and not scored_done():
    r = mon.sample(owned, timeout_s=8.0)
    if r['verdict'] != G.QUIET:
        raise RuntimeError(f"GPU {r['verdict']}: {r['reasons'][:3] or r['busy_evidence'][:3]}")
summary = mon.finish(start, G.utc_now())                 # must be QUIET; archive peak + coverage
```

Since #84, `summary` is always INVALID (`scoring: "refused"`) with the current sb/1 collector. That is the
intended result: no supervisor can get a scored QUIET from this adapter until an interval-proving
(sb-gpu-sample/2) provider exists and is verified.

The scored window starts when rendering is scored. If the owned PID has not yet appeared in the counters by
then, that is INVALID, never a pass.

## Limitations

- **Windows path not exercised.** Headless kanban runs block `powershell.exe`, so no real `Get-Counter` call
  was made. Every collector control used `controls/fake_powershell.py`. The real-data evidence is the
  read-only replay of the run-80 rows, which were captured by a different collector (a stream with
  `-SampleInterval 2`). The PS 5.1 JSON shape, path case, Status values and the per-call latency all need
  the independent Windows check (`t_a61b2f02`).
- **Re-enumeration not shown live.** Per-call re-enumeration follows from the design (a new process for each
  sample), but it has not been observed on Windows. Whether a freshly launched UnrealEditor PID shows up within
  the first scored sample is unmeasured.
- **INVALID rate unmeasured.** With `ErrorActionPreference=Stop`, any Get-Counter sample error (for example an
  instance exiting mid-interval) makes the snapshot INVALID. The rate on the QA desktop is unmeasured.
- **Localized counters.** On a non-English Windows install, counter names would not match, so every sample is
  INVALID.
- **Synthetic fixtures.** The 944-reading fixtures are synthetic. The exact Keel #76 bad row was never saved,
  so the "Keel #76 shape" case reproduces the failure class only.
- **sb-gpu-sample/2 is a contract, not a collector.** Its interval chain and `live_pids` semantics are
  tested only with synthetic data and the fake chain provider. A Windows provider would have to keep one PDH
  query open across samples to make `interval_start_utc` equal the previous timestamp. That reintroduces the
  frozen-instance-set risk from run 80, which the owner and continuity checks would then report as INVALID.
  Not designed or verified here.
- **Proven exits are partly unmeasured.** When `live_pids` proves an external exit, that process's load
  between its last reading and its exit is never measured. No counter can measure it. It is accepted as
  genuine churn.
- **New instances.** The first cooked value of an instance that appears mid-chain is accepted as measured.
  How PDH cooks a rate counter on its first raw sample for a new instance was not verified.
- **`live_pids` is provider-reported.** It comes from the same document as the counters (meant to be a
  separate process enumeration), so it is independent of the counter listing but not of the provider.
- **Not a capture gate.** The adapter judges GPU telemetry only. It does not replace or weaken the desktop,
  input, foreground, lease or runtime gates, and it makes no causal claim about run 80's outcome.
