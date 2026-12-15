# PASS-offline — exact GPU duration display

Detached candidate `f18e06f26b06c450ca0b27f75b72269d7f734bbd` (includes coordination note), adapter blob `03281d1fa9067f85852f9c4f409d4447cc30aea4`, SHA256 `76108e4884c8a1aed346d48c0151d2f4fb25edf2516716b5f6fe701c3e9afe82`. Exact untouched RED base `6c138e53ab8fae8bbed78cc60e80242277a1caac`, adapter blob `d0d53adb4cf114b4126a49fe7d7fae651429ee61`, SHA256 `cff26b9db4408eaef758fb5d53de0c057f276542097a4e4354a12560216588a4`.

RED ran before the candidate checkout and reproduced the Python 4300-digit exception. The #135 untouched extended script returned 90/91 (exit 1) on RED, with only the valid `1+10^-4300` case failing as configuration INVALID/refused, rather than accepting the covered 1 s event. The diagnostic returns 0 by design; it prints the exception on RED and exact acceptance on the final candidate.

On candidate, the #135 extended script returned 91/91, the #120 exact decimal oracle 303/303, and the independent new matrix 286/286, all exit 0 with empty stderr. The matrix exercises interval/gap/age via construction, assignment and scoring assigned windows, plus replay, for `(d-1)/d`, `1`, `(d+1)/d` with `d=10**4299`, `10**4300`, `10**4301`. Below 1 s the synthetic 1 s target refuses for timing, not configuration. Equality and above admit with exact 1 s demonstrated coverage and zero uncovered time. Stale, invalid and unsupported inputs refuse; failed assignment leaves the prior value untouched. Misleading caller text is ignored. The independent decimal expansion oracle verified exact leading digits, exponent and count, plus unchanged ordinary values, defaults 2.0/15.0/5.0 s, and unchanged interpreter guard (4300).

Archived suite and parity checker both exit 0. #112 59/59 (historical RED 56/59), #104 22/22, tick 39/39, run 80/80, window 97/97, decimal 234/234. All #84 `(case, expect, actual, match)` tuples are identical (33 total; legacy script 32/33 exit 1 because the legacy caller-asserted owner/unproven external churn case is intentionally refused). #104 minimum exits 2/0/2; passive examples exit 2/2/2 with passive diagnostics QUIET/BUSY/INVALID and no eligible score.

The adapter-only diff adds digit counting and a truncated, marked display past 640 significant digits. It does not use a rounded float to derive the abbreviated preview, consume caller display, change any interpreter setting, widen CLI syntax, or change validated exact values, comparisons, defaults or guard policy. Existing small-value shortest-float-repr rendering only returns a string when it round-trips exactly. The diff also includes only test/docs/evidence under the adapter directory and the coordination note. Diff check and tracked status clean; no tracked edits by QA.

## Replay from checkout root

`p=.qa-t_0e2f1cff` in the original private tree, or point `p` at the extracted evidence directory. `a=docs/playtests/qa_gpu_samples/gpu_samples.py`. Run baseline #135 on the exact unmodified base (or against the archive's exact adapter copy), then candidate on the exact final revision. Use fresh output paths for the oracle and archived suite.

```sh
timeout 15s nice -n 19 python3 -I -B "$p/independent.py" "$a" "$p/original/minimum-fixture.jsonl" extended
timeout 5s nice -n 19 python3 -I -B "$p/return_minimum.py" "$p/parent_adapter.py" "$a"
timeout 12s nice -n 19 python3 -I -B "$p/matrix.py" "$a" "$p/parent_adapter.py" "$p/original/minimum-fixture.jsonl"
timeout 60s nice -n 19 python3 -I -B "$p/original/decimal_oracle.py" "$a" "$p/oracle-fresh"
timeout 300s nice -n 19 bash "$p/original/suites.sh" "$p/original/input" "$p/suites-fresh"
# The archived checker expects those fresh outputs to be named suites/ and the archived parity references input/ under its argument.
timeout 5s nice -n 19 python3 -I -B "$p/original/check_suites.py" "$p"
```

Full suite subcommands, timeouts and expected/observed exits: `suites.stdout`; raw inner logs, fixture inputs and oracle command lines remain in the original private evidence tree. SHA256 manifest covers the focused replay artifacts and logs. This is offline synthetic validation only. The matrix ran at 12:12:12–12:12:14 EST in a private WSL tree, one idle-priority process with a 12-second timeout, after read-only board/lease/WSL compiler checks. No Windows child, live GPU provider, supervisor, deployment, scoring, push or merge. No authority or gate changed; #105 (`t_a61b2f02`) remains capability blocked. Handoff is to existing Lead `t_287c3478` only.
