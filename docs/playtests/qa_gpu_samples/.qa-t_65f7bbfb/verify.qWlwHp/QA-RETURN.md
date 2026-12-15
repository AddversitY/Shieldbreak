# QA RETURN — t_65f7bbfb, exact 643e6756d5c29276a4968befa6bad5dc045cdac0

**Do not deploy or score captures with this adapter.** All seven #84 cases now reject as expected, and a meaningful synthetic 20-second case admits correctly. Two independent counterexamples remain, including a false QUIET that violates the exact interval contract.

## Minimal counterexamples

From the exact detached worktree root, after extracting the bundle to a private directory `$qa`:

```sh
a=docs/playtests/qa_gpu_samples/gpu_samples.py
python3 -I -B "$a" replay "$qa/minimum/100ns-gap.jsonl"    # actual 0; expected 2
python3 -I -B "$a" replay "$qa/minimum/adjacent.jsonl"    # actual and expected 0
python3 -I -B "$a" replay "$qa/minimum/array-gate.jsonl"  # actual 1; expected 2
```

1. The two-sample gap journal requests `[16:00:00Z, 16:00:01Z]`. The first provider timestamp is `16:00:00Z`; the second interval starts at `16:00:00.0000001Z`, with the same query and next sequence. Expected structured INVALID/refused. Actual QUIET/eligible with one interval, demonstrated_s=1, uncovered_s=0, measured_fraction=1. The adjacent control changes only the second interval start to exact equality and is correctly eligible. `parse_utc` accepts seven fractional digits but drops the seventh (lines 96–105), so `_links` (line 414) never sees the mismatch. The same false QUIET reproduces in the 20-second direct API probe with a genuine live `Popen` owner. Preserve timestamp precision at comparison or reject unsupported sub-microsecond precision; do not silently round away a gap. Windows PDH timing and the prevalence of such inputs are not asserted.
2. Exact-shaped start/end journal with `gate: []` raises TypeError at `replay` line 560 (`head['gate'] not in GATES`), exits 1 and emits no stdout. Expected structured INVALID/refused, stderr without traceback, exit 2. Validate the type before the membership check.

## Verified evidence and scope

- Detached `643e6756d5c29276a4968befa6bad5dc045cdac0` matches local `engine/qa-gpu-window`; exact ancestor `faede4a806c243a239103d73021afc3ef90f42a1`. Adapter SHA-256 final `3524097ce9878db4ad1bc7efcd1b987ed21b6db10c6a05f7063f2d8b658df3d4`, base `939e1569eb7278676ecd36cc3960c40740d09a27ffe8a8ac0abd5c07755c00ad`. `git diff --check BASE HEAD` exit 0. Scope allowlist diff outside `docs/playtests/qa_gpu_samples/**` and `docs/COORDINATION.md` exit 0; coordination is +5/-0. Source audit covered the PowerShell schema, strict parser, Popen attribution, external continuity, linking, bounds, raw retention and replay.
- Verified original evidence archive SHA-256 `f01328456462aa9d8cdd3155464fbba6ca85b820dbcc541ecc6d88957f0740aa`; unmodified private `independent.py` SHA-256 `6c55adae64172e51a3d695704fbcd7c5aabda0e5e45060ba25e5215a0329eb2b`. Base 26/33 exit 1 reproduces all 33 archived outcomes. Final 32/33 exit 1 fixes all seven original reds. Only original mismatch is preserved: old v1 caller-asserted churn expected QUIET, but loses PID 421 without exit proof and has no measurable interval or verified owner, so INVALID is correct for the new boundary. No old expectation was rewritten.
- Fresh controls 20/22 exit 1, exactly the two counterexamples above. Covered positive uses 21 observations and 20 chained one-second synthetic provider intervals, real idle local child sampled as owner (99% on alternating engines), separately reported external PID disappearance at second 5, and persistent external readings. Externally reported exit makes it QUIET/eligible with 20s demonstrated, zero uncovered, one proven departure; keeping the vanished PID in live_pids yields INVALID/refused, passive QUIET. A gapped midpoint query gives 19s + 1s uncovered; one v2 point and 21 v1 points both give zero demonstrated. Same exact PID asserted via add() is diagnostics only. Strict-shape forged journal claims leave 99% external evidence intact and refuse scoring. Both gates match exact 10% vs 10.000001%, with Keel per-engine and Grip summed. Malformed snapshot raw evidence was kept (redacted SHA verified; invalid with good 17% row retains one BUSY evidence item). API NaN limits, malformed UTF-8 and null journals reject.
- Engine run_controls base 73/80 exit 1, final 80/80 exit 0 (seven superseded expectations printed by Engine, not changed by QA). Engine window_controls base 4/97 exit 1, final 97/97 exit 0. Committed examples ok/busy/nan exit 0/3/2 on base, 2/2/2 on final with passive QUIET/BUSY/INVALID; BUSY example keeps three evidence entries.
- No live Windows/provider test, supervisor change, asset or game change, deployment, network, push, or runtime gate change. Scope was WSL only; `sb-gpu-sample/2` is synthetic, live PID lists are claimed by the provider, and exit-at-endpoint does not by itself prove capture of the departed process's final-interval GPU work. Timing, completeness and actual collection validity need independent provider verification. `t_a61b2f02` remains a separate passive check of the old provider; Grip and Keel holds remain unchanged.

## Commands behind the bundle

```sh
base=faede4a806c243a239103d73021afc3ef90f42a1
final=643e6756d5c29276a4968befa6bad5dc045cdac0
root=docs/playtests/qa_gpu_samples
qa="$root/.qa-t_65f7bbfb"
a="$root/gpu_samples.py"
git merge-base --is-ancestor "$base" "$final"
git log --format='%H %s' "$base..$final"
git diff --check "$base" "$final"
git diff --exit-code "$base" "$final" -- . ':(exclude)docs/COORDINATION.md' ':(exclude)docs/playtests/qa_gpu_samples/**'
git -c core.hooksPath=/dev/null switch --detach "$final"
git show "$base:$a" > "$qa/base.py"
timeout 20s nice -n 15 python3 -I -B "$qa/independent.py" "$qa/base.py"
timeout 20s nice -n 15 python3 -I -B "$qa/independent.py" "$a"
timeout 20s nice -n 15 python3 -I -B "$qa/exact_controls.py" "$a" "$qa/exact-output" # fresh output
python3 -I -B "$qa/minimum.py" "$qa/minimum" # fresh output; replay commands above
python3 -I -B "$qa/compare.py" "$qa"
```

Engine suites ran from `docs/playtests/qa_gpu_samples`, via `timeout 35s nice -n 15 python3 -I -B controls/run_controls.py --impl adapter --out <fresh-dir>` and `timeout 35s nice -n 15 python3 -I -B controls/window_controls.py --out <fresh-dir>`. Base added `--module <absolute qa/base.py>`. Examples used `timeout 5s python3 -I -B "$a" replay "$root/examples/watch-$n.jsonl"` (on base, `"$qa/base.py"` replaced `"$a"`). See compare.log and SHA256SUMS.
