# QA GPU sample adapter (QA tooling only, removable)

Task `t_540d469e`, after Keel `t_97bce31f` run 76 B. During that run the supervisor's typeperf CSV parse threw a
blank `StopIteration` on child sample 5 (owned child 33556 exit 124). The raw row was not saved, so the exact
bad row is unknown. This folder replaces that parse with structured `Get-Counter` samples that fail closed.
It is not a launcher and does not run as a service. Nothing outside this folder uses it. To remove it, delete
the folder.

| File | Purpose |
|---|---|
| `gpu_samples.py` | Adapter + CLI (stdlib only, Python ≥3.8): collector, snapshot judge, window monitor, replay |
| `controls/legacy_cut.txt` | Verbatim cut of the Keel #76 `supervisor.py` lines 28–35 and 55 (CR stripped) |
| `controls/legacy.py` | Wraps that cut; checks it against the pinned hash and the read-only source |
| `controls/run_controls.py` | The same cases and expectations run against `--impl legacy` or `--impl adapter` |
| `controls/fake_powershell.py` | Stand-in collector process for offline controls (ok/busy/nan/stale/garbage/exit1/sleep/ownbusy) |
| `examples/watch-*.jsonl` | Journals written by `watch` through the fake collector, used by the replay example |

## Verdicts

| Verdict | Exit | Meaning | What to do |
|---|---|---|---|
| `QUIET` | 0 | Every reading is valid, no external engine is above 10 %, and the window is covered | Proceed |
| `INVALID` | 2 | The telemetry cannot be trusted. This makes no claim about load | Read `reasons` and the kept raw file; fix the counters or collector, then re-sample. Never score the run |
| `BUSY` | 3 | Valid telemetry shows an external engine above 10 % | Find the PID/engine in `busy_evidence`, then wait for a quiet desktop |

INVALID takes precedence over BUSY. Busy readings found inside an invalid sample are still listed. A sample is
INVALID in any of these cases:

- **Output:** not one JSON document; wrong schema; missing or non-ISO-UTC `timestamp_utc`/`collected_utc`.
- **Time:** a sample older than `--max-age` (5 s) at receipt; a timestamp in the future.
- **Readings:** `count` ≠ readings received (short or truncated); zero readings; a reading without exactly
  `path/instance/value/status`; an instance outside `pid_<n>_luid_0x…_0x…_phys_<n>_eng_<n>_engtype_<t>`
  (unknown key, leading-zero PID); a path not equal to `\gpu engine(<instance>)\utilization percentage`; a
  duplicate instance; a status other than PDH `0`/`1`.
- **Values:** a value that is not a plain non-negative decimal string (NaN, Infinity, blank, negative, JSON
  number).
- **Window:** a duplicate or out-of-order timestamp; a gap over `--max-gap` (15 s); window start or end not
  covered within `--max-gap`; no samples at all.
- **Collector:** a timeout, a non-zero exit (first and last redacted stderr lines), or a start failure.

Engine or process churn between valid snapshots is normal and is not a failure: instance sets may differ
from one sample to the next.

The threshold is the existing supervisor rule, external engine `v > 10`, and it is not configurable.
Exactly 10.0 is QUIET. The only exclusion is the exact integer PID from `OwnedChild(popen)`. That PID is
excluded only while `popen.poll() is None` both before and after the collection. If the child has exited, or
the PID changed, its readings count as external. A PID prefix such as `3355` vs `33556` is never matched. The
CLI owns no child, so it excludes nothing.

Each window reports `peak_external` (value, pid, engtype, timestamp) and `coverage` (`samples`,
`valid_samples`, `window_s`, `sampled_span_s`, `measured_s` at 1 s per Get-Counter sample, `measured_fraction`,
`max_gap_s`, `gap_limit_s`). With `--raw-dir`, every BUSY or INVALID sample keeps one file
`gpu-<verdict>-<utc>-<n>-<sha12>.json`. Each file holds the reasons and the redacted raw collector text (max
4 MiB) with its sha256, is opened with `x` and is never overwritten. Redaction removes UNC host names,
`C:\Users\<name>` and the values of `COMPUTERNAME`/`USERNAME`/`USER`/`USERDOMAIN`. The collector already
strips the host from counter paths, and a valid snapshot passes through redaction byte-identical (tested).

## Collector

The collector makes one bounded call: `powershell.exe -NoLogo -NoProfile -NonInteractive -ExecutionPolicy
Bypass -EncodedCommand <PS_SCRIPT>`. That runs
`Get-Counter '\GPU Engine(*)\Utilization Percentage' -SampleInterval 1 -MaxSamples 1` with
`$ErrorActionPreference='Stop'`. Values are emitted as invariant `R` strings, so NaN, Infinity and culture
commas reach the judge instead of a serializer. The subprocess timeout defaults to 8 s and the CLI accepts
2–20 s. The collector reads counters only. It writes nothing on Windows and generates no load.

## Commands

Run these from this folder. Offline controls (no Windows access):

```
python3 -I controls/run_controls.py --impl legacy                    # discriminating control: expect exit 1
python3 -I controls/run_controls.py --impl adapter --out <new-dir>   # expect exit 0
python3 -I gpu_samples.py replay examples/watch-ok.jsonl             # exit 0 QUIET
python3 -I gpu_samples.py replay examples/watch-busy.jsonl           # exit 3 BUSY
python3 -I gpu_samples.py replay examples/watch-nan.jsonl --raw-dir <new-dir>   # exit 2 INVALID
```

Live, counter-only check, bounded to at most 30 samples (for independent QA on Windows; not run by the author):

```
python3 -I gpu_samples.py watch --samples 5 --interval 4 --timeout 8 --journal <new>.jsonl --raw-dir <new-dir>
python3 -I gpu_samples.py replay <new>.jsonl     # must reproduce the watch exit code
```

From WSL, add `--powershell /mnt/c/Windows/System32/WindowsPowerShell/v1.0/powershell.exe`. On Windows use any
Python ≥3.8, for example UE's bundled `Engine/Binaries/ThirdParty/Python3/Win64/python.exe`.

Supervisor call pattern (example only; no supervisor was changed):

```python
import gpu_samples as G
mon = G.Monitor(max_gap_s=15.0, max_age_s=5.0, raw_dir=str(OUT / 'gpu-raw'))
start = G.utc_now()
owned = G.OwnedChild(p)                      # p = the job-assigned subprocess.Popen
while p.poll() is None:
    r = mon.sample(owned, timeout_s=8.0)
    if r['verdict'] != G.QUIET:
        raise RuntimeError(f"GPU {r['verdict']}: {r['reasons'][:3] or r['busy_evidence'][:3]}")
    ...
mon.sample(None)                             # post-exit sample: nothing excluded
summary = mon.finish(start, G.utc_now())     # verdict + peak_external + coverage -> archive
```

## Limitations

- **Windows path not exercised.** Headless kanban runs block `powershell.exe`, so no real `Get-Counter` call
  was made. Every collector control used `controls/fake_powershell.py`. The PowerShell script, `-EncodedCommand`
  quoting, PS 5.1 `ConvertTo-Json` shape, Get-Counter path case and Status values all need the independent
  Windows counter-only check (`t_a61b2f02`).
- **INVALID rate unmeasured.** With `ErrorActionPreference=Stop`, any Get-Counter sample error (for example an
  instance that disappeared during the 1 s interval) makes the whole snapshot INVALID. This is fail-closed by
  design, but how often it happens on the QA desktop has not been measured.
- **No upper value bound.** Values above 100 are accepted as numbers. External ones are BUSY; owned ones are
  excluded.
- **Localized counters.** On a non-English Windows install, counter names would not match, so every sample
  would be INVALID (fail closed).
- **Synthetic fixtures.** The 944-reading fixtures are synthetic: 59 PIDs × 16 engines, with instance names
  built in the documented format. The real Keel #76 bad row was never saved, so the "Keel #76 shape" window case
  reproduces the failure class (a short sample 5), not the exact data.
- **Not a capture gate.** This adapter only judges GPU load. It does not replace or weaken the supervisor's
  desktop, input, foreground, lease or runtime gates.
