# RETURN — QA GPU duration boundary (offline only)

Exact detached final including notes: `6c138e53ab8fae8bbed78cc60e80242277a1caac`; adapter SHA-256 `cff26b9db4408eaef758fb5d53de0c057f276542097a4e4354a12560216588a4`. Parent `ce4cac5fb856abc8e871c31c7acd4965a0eccf99`; adapter SHA-256 `f63d16ef269587d18d2d73b9a8894b38f84dd8e0d2d11f5ca6be51ef1c00f16d`.

## Smallest new failing case

```python
from fractions import Fraction
import sys
# m is the adapter imported from the exact checkout.
d = 10**sys.int_info.default_max_str_digits  # 4300 in this WSL default Python
limit = m.Limit(Fraction(d + 1, d), 'valid exact seconds')
m.Monitor(gate='keel', require_owner=False, max_interval_s=limit)
```

Expected: accepted exactly, since this is a finite, positive, terminating decimal slightly greater than 1 and below DBL_MAX, passed as the documented exact type. Parent accepts exactly; final raises `ValueError: Exceeds the limit (4300 digits) for integer string conversion`. Both accept the exact-1 control. On the same archived fresh 1 s replay, parent is `QUIET/eligible` and final `INVALID/refused`, with a configuration reason. This is fail-closed; no new false QUIET observed. No journal, altered display behavior, forged internals, or runtime configuration change is needed to reproduce in `Monitor`.

The wrapper passes numerical validation, but `gpu_samples.py:248` (`_shown`) converts the full scaled numerator to `str` solely for display. On the parent the given wrapper cost no such conversion. Preserve exact comparison while keeping diagnostics bounded; do not change CLI grammar, binary float conventions, or the process-wide integer-digit guard as a workaround. Verify the extended wrapper and a 100 ns over-limit control after the fix.

Minimal reproduction, from exact sparse repo after placing `return_minimum.py` in `$q`:

```sh
base=ce4cac5fb856abc8e871c31c7acd4965a0eccf99
a=docs/playtests/qa_gpu_samples/gpu_samples.py
git show "$base:$a" > "$q/parent_adapter.py"
timeout 5s nice -n 15 taskset -c 0 python3 -I -B "$q/return_minimum.py" "$q/parent_adapter.py" "$a"
```

Diagnostic harness exit 0 (it prints the observed constructor refusal); assertion harness `independent.py ... extended` exit 1 on candidate, 90/91, solely this case (all 90 regular cases pass); parent exit 1, 25/91.

## Original and preservation controls

Copied #120 report and archive privately; verified SHA-256 `7073a7946f69a971f59f0aed79bcffe74fa5a6926cbeb1b7697d47163029e175` and `7de2c800ea984b25238dc64da1fe1c93382c8cf3c12611ff96064e99accacfba`. Minimum journal `6ed450fc55fa7562315372e758d15aea56a4ed7275faa53ff8deec27555ab3c5`. Nested #112 archive `6762b40306584a7487077d6719b127b1d5e5a0dbf44109be3128c066bbc9e98d`; red/base and the three preserved QA programs match #120 scope.log.

Before detaching final, ran `timeout 18s nice -n 15 taskset -c 0 bash "$qa/minimum.sh" "$qa"` on the exact parent; harness exit 0 (diagnostic only), byte-identical stdout to original, split `-inf` usage-only with exit 2, joined JSON with exit 2, wrapped age false QUIET on 5.0000001 s stale, interval OverflowError. Same harness exit 0 on final, empty stderr, both split/joined JSON INVALID/refused exit 2, both invalid wrappers become configuration refusals. Independent controls also checked gap, age and interval for huge/zero/negative wrappers on fresh/stale replay, constructor/assignments, age snapshots, copy/float semantics, ordinary positive and 24 negative nonfinite CLI cases.

Unmodified #120 oracle 303/303 (135 finite), exit 0. Unmodified archived suites and checker both exit 0: #112 59/59 (historical red 56/59), exact #104 22/22 with no changed observations, tick 39/39, run 80/80, window 97/97, decimal 234/234. #84 all 33 tuples unchanged, 32/33/exit 1 as recorded (`valid owner-engine and external-PID churn` v1 expectation mismatch). All age/gap/interval 0.3 ±100 ns controls passed, no tolerance. Minimum 100 ns gap/adjacent/array-gate exits 2/0/2; passive exits 2/2/2, underlying QUIET/BUSY/INVALID with busy counts 0/3/0. Coverage defaults 15.0/2.0; default age still 5.0. Load policy, owner, coverage, timing and malformed gate controls unchanged.

## Scope, bounds, handoff

Reviewed full candidate diff: only adapter validation/CLI handling and private tooling notes/controls/evidence paths (`docs/COORDINATION.md` and `docs/playtests/qa_gpu_samples/`). No scoring math, owner/coverage rules, thresholds, collectors, or product edits. `git diff --check` exit 0; tracked worktree clean. Exact commands/exits in `commands.log` and `suites.stdout`; raw stdout/stderr, suite fixtures and `full.diff` are in private `.qa-t_2357b2e0/`. Sequential one CPU (`taskset -c 0`), nice 15, Python `-I -B`, timeouts 5–130 s. Main suite ran 10:10:56–10:11:43 EST, after Grip #134 released and ahead of Keel's 10:15 slot; independent and minimum reruns finished before 10:14. No live watch, Windows, service, real interval provider or run-80 capture replay, supervisor change or scoring. Capability hold #105 and all gates remain unchanged. Route RETURN to Lead via dependent `t_287c3478`.
