# RETURN — fractional limit equality regressed (offline QA t_c798436b)

Candidate: detached `9e3952a2fc61721d6e827abd95fada43ba72d296`, adapter SHA-256 `8d00577b0f2105d132b2574f6f461faac583996e5bad87a1a79952589eace915`. Base: `643e6756d5c29276a4968befa6bad5dc045cdac0`, adapter SHA-256 `3524097ce9878db4ad1bc7efcd1b987ed21b6db10c6a05f7063f2d8b658df3d4`. Exact local branch tip and ancestor confirmed; `git diff --check` and allowlist check passed. Scope was QA adapter, README/controls/evidence and a coordination note; source audit found no change to collection, threshold constants or GPU gate logic, owner proof, exit continuity, or journal trust policy. No tracked edits by QA.

## Minimum repro

From the repository root at the candidate, with `$qa` the extracted evidence directory:

```sh
a=docs/playtests/qa_gpu_samples/gpu_samples.py
j="$qa/ticks-output/decimal-interval-equality.jsonl"
timeout 5s nice -n 15 python3 -I -B "$qa/base.py" replay "$j" --max-interval 0.3  # 0, QUIET/eligible
timeout 5s nice -n 15 python3 -I -B "$a" replay "$j" --max-interval 0.3           # 2, INVALID/refused
```

The four-line journal provides a valid 300 ms window with two strictly ordered observations and one exact linked interval covering it. The candidate reports `provider interval 0.300s > max_interval 0.3s` even though the two values represent the same configured decimal duration. In `gpu_samples.py`, `_span` yields rational seconds (line ~156), but `_limit` stores float and CLI first converts decimal text with `float` (~701). Boundary comparisons now compare exact elapsed duration with the binary approximation, which is slightly below 0.3. The former elapsed float compared equal to the float limit; the difference is not a lost provider tick. Same regression in `--max-gap` (same journal is sufficient) and `--max-age` (separate `decimal-age-equality.jsonl`); reproduced with CLI and direct replay API. Across all three limits, 0.2999999 passes and 0.3000001 refuses on final; only exact equality regressed. This is false refusal, not evidence of a new false QUIET. Preserve exact ticks and explicit inclusive bound semantics: test exact equality, minus one tick, and plus one tick for a non-binary-exact decimal. Do not add a tolerance that can admit an extra tick. Document float API interpretation and keep diagnostic numbers consistent with the actual comparison.

## Verified on exact final head

- Verified original #104 bundle SHA-256 `5747679ac3ef0cef4a3a6ddc6981d22cce8acb819cbfc7efb97786072ccb94a3`, internal manifest and report equality; original evidence untouched. Replayed `100ns-gap`, `adjacent`, `array-gate`: base exits **0/0/1**, final **2/0/2**, final stderr empty.
- New independent integer-tick fixtures and gate/API tests **56/59**; only the three decimal equality regressions fail. True adjacent windows (including +05:30 timestamp normalization and a one-tick window) pass; leading, interior and trailing 100 ns coverage holes refuse and report 0.0000001 s uncovered. Same-query one-tick break and overlap, backwards timestamps, empty/reversed/unsupported precision and integer timing boundaries are refused as appropriate. Malformed gate arrays and objects, including values containing valid gate names, plus number, bool, null, missing/unknown/spaced/case-variant gates fail structured on CLI and replay API, with no CLI traceback. Direct Monitor rejects invalid types with `ValueError`; both real gate names pass.
- Unmodified #104 22/22 (only the two original defects changed); exact controls include 20 s with a live local child, proven external exit, unproven and forged owner negatives, 10% boundaries for both rules, and raw invalid/BUSY diagnostics. Unmodified #84 oracle stayed 32/33 (exit 1), with all 33 outcome tuples unchanged versus original final log. Its single mismatch is the old v1 caller-asserted churn expected QUIET but rightly refused (no owner proof or interval). No oracle rewritten.
- Committed adapter suite 80/80, window suite 97/97 and Engine tick suite 39/39 (each exit 0). Passive sb/1 examples exits 2/2/2, passive QUIET/BUSY/INVALID and busy evidence counts 0/3/0. The 80-control suite is synthetic, not a replay of the historical run-80 capture.
- `commands-exits.log`, `scope.log`, `archive-check.log`, `verified-summary.log`, original input+oracles (`original/`), generated journals/raw stdout/stderr/API results and full suite outputs retained. `independent_ticks.py` uses integer tick fixtures without relying on candidate timestamp arithmetic; exit 1 is the asserted new regression. Use a fresh output directory for every runner.
- WSL-only. No real provider, Windows, Unreal, game changes, deployment, approvals, network, or publication. No basis to score live captures, change either supervisor, or lift Grip/Keel holds.
