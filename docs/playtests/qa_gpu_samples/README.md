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

**A window `finish(start, end)` is INVALID** in any of these cases:

- **Bad bounds:** `end <= start` (reversed or empty).
- **No coverage:** no sample timestamp inside `[start, end]`. Samples outside the window never count as
  coverage.
- **Gaps:** the first or last in-window sample is more than `--max-gap` (15 s) from the window edge; a gap
  over `--max-gap` between samples; a duplicate or out-of-order timestamp.
- **Owner:** with `require_owner=True`, any in-window sample without the attributed owner. Late appearance
  and absence throughout both fail.
- **Faulty samples:** any invalid sample, whether inside or outside the window.

Engine or process churn between valid snapshots is normal and is tested. Only the exact integer PID of
`OwnedChild(popen)` is excluded, and only while `popen.poll() is None` both before and after collection. Once
the child exits, its PID counts as external. PID prefixes are never matched. The CLI owns no child, so
`watch` runs with `require_owner=False`.

Window output records `peak_external`, `peak_external_sum` and `coverage` (`in_window`, `outside_window`,
`valid_in_window`, `owner_attributed`, `window_s`, `in_window_span_s`, `measured_s` at 1 s per sample,
`measured_fraction`, `max_gap_s`). With `--raw-dir`, every BUSY or INVALID sample keeps one file
`gpu-<verdict>-<utc>-<n>-<sha12>.json`. The file holds the reasons and the redacted raw text (max 4 MiB) with
its sha256, is opened with `x` and is never overwritten. Redaction removes UNC hosts, `C:\Users\<name>` and the
values of `COMPUTERNAME`/`USERNAME`/`USER`/`USERDOMAIN`. A valid snapshot passes through redaction
byte-identical (tested).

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
| `controls/run_controls.py --impl legacy` | exit 1 (discriminating control) |
| `controls/run_controls.py --impl adapter --module <0f19d68 copy>/gpu_samples.py --out <new-dir>` | exit 1 (red: before the lead #80 fixes) |
| `controls/run_controls.py --impl adapter --out <new-dir>` | exit 0 (green) |
| `controls/replay_run80.py <run80 archive dir>` | exit 0 (real rows; read-only) |
| `gpu_samples.py replay examples/watch-ok.jsonl` | exit 0 |
| `gpu_samples.py replay examples/watch-busy.jsonl` | exit 3 |
| `gpu_samples.py replay examples/watch-nan.jsonl --raw-dir <new-dir>` | exit 2 |

Live, counter-only check for independent QA on Windows (bounded to at most 30 samples; not run by the author):

```
python3 -I -B gpu_samples.py watch --gate keel --samples 5 --interval 4 --timeout 8 --journal <new>.jsonl --raw-dir <new-dir>
python3 -I -B gpu_samples.py replay <new>.jsonl     # must reproduce the watch exit code
```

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
- **Not a capture gate.** The adapter judges GPU telemetry only. It does not replace or weaken the desktop,
  input, foreground, lease or runtime gates, and it makes no causal claim about run 80's outcome.
