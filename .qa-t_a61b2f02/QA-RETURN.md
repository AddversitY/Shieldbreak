# QA RETURN — GPU sample adapter (offline verdict, Windows check pending)

- Exact private detached HEAD `faede4a806c243a239103d73021afc3ef90f42a1` matched local `engine/qa-gpu-samples`. Adapter SHA-256 `939e1569eb7278676ecd36cc3960c40740d09a27ffe8a8ac0abd5c07755c00ad`; base `c91559ef1c7d29367ad0064d3cd1bf9396abd9c8`. `git diff --check BASE HEAD` exited 0. The diff is only the QA folder and a 23-line addition to `docs/COORDINATION.md`; `git diff --exit-code BASE HEAD -- . ':(exclude)docs/COORDINATION.md' ':(exclude)docs/playtests/qa_gpu_samples/**'` exited 0. No product/desktop/lease/supervisor edits or gate relaxation.
- `commands.log` records the exact bundled commands, exits and source hashes. Expected: legacy 14/46 (exit 1), previous adapter 61/80 (exit 1), exact HEAD 80/80 (exit 0), run80 archive replay exit 0, committed examples exits 0/3/2. Run80: both archived frozen counter sets omitted owned PIDs; both in-launch windows INVALID for both gates, while PID 2024 busy evidence remains visible (external sums ~30.165% / ~13.569%). This is an offline replay of an older provider's rows, not the live collector.
- Keel #76 B: `events.txt` and `aborted-render-summary.json` hashes in `commands.log`. Supervisor 26816 launched PID 33556 at 07:17:18.593152 EST, four logged child samples, stable input tick, then invalid/partial on the fifth read; child exited 124 and lease release was logged. Summary: no report, no PNG, no score. The committed legacy cut was checked against archived `supervisor.py` and replays missing/short rows as `StopIteration`. The fifth raw row was not archived; replay uses the failure shape, not reconstructed live telemetry. No causal load/gameplay claim.

## Independent replay

From the detached checkout root:

```sh
python3 -I -B /path/to/extracted/independent.py docs/playtests/qa_gpu_samples/gpu_samples.py
```

The actual replay exited 1: 26/33 controls matched. `independent.log` contains complete output including the real CLI exit/trace. Minimum scored-window red control: `Monitor(gate='keel', require_owner=True)` with one otherwise valid sample at `start+10s`, exact owned PID 42 and one zero external reading, then `finish(start,start+20s)`. Expected INVALID (not enough evidence); actual QUIET, one attributed point, zero observed span, `measured_fraction=0.05`. An endpoint maximum gap is not proof of coverage; bind measured provider intervals to requested scored bounds, reject uncovered segments, and do not claim 1s per row without evidence from the provider. This is independent of Windows availability.

Other controls to resolve before use:

- Duplicate external JSON keys (`"value":"99","value":"0"`) silently use last value and yield QUIET. Reject duplicate keys before evaluation.
- Replay `--max-gap nan` disables the gap comparisons; a 16s gap becomes QUIET and produces nonstandard JSON NaN. Validate finite positive age/gap configuration at both CLI and API boundaries.
- The ownerless watch journal accepts `own_alive=true, own_pid=420` on replay, wrongly excluding a 99% external reading and returning exit 0. Ownerless replay should not trust arbitrary ownership fields. `OwnedChild` also accepts an arbitrary object with `pid` and `poll`, which the mocked collector demonstrates can exempt a non-child. This is an API-contract/misconfiguration risk, not proof of a live exploit. Bind attribution to a trusted supervisor-owned child handle; distinguish trusted-call APIs from journal inputs.
- Non-object journal record (`null`) exits 1 with AttributeError rather than structured INVALID/exit 2. It does not score quiet, but it loses the promised diagnostic.
- Counter count is self-reported from the same listing: removing an external instance and adjusting count yields QUIET. The payload cannot distinguish that missing-row model from legitimate churn; no claim that the real provider did this. Supply independent continuity/completeness evidence for scored intervals rather than reject genuine proven churn or trust the count alone.

Positive/negative checks that matched include empty and missing rows/fields, bad instance and schema, duplicate instances, NaN with independently valid busy evidence, PID-prefix mixups, absent/late owner, owner-only, stale/duplicate times, no coverage/outside/reversed windows, oversized gap, separate Keel and Grip boundary semantics, valid churn, and retained/redacted raw evidence with verified hashes. Quiet/BUSY/INVALID fixtures are synthetic except the explicitly labeled archival replay.

## Windows

No Windows process started by this task. At 07:48 EST, lease read-back said released but explicitly handed the next turn to Grip (`task=t_812d5d25`) following Keel #82. Do not preempt that reservation. Only the bounded passive Windows counter check remains after the protected slots: re-read lease/claims and original card scheduling, rule out live capture, then run the candidate's bounded watch/replay from WSL without Windows writes, GPU load, policy/approval changes or UE. Verify timestamps, status codes, count vs total/distinct names, collection latency and replay exit against retained journal. If gate or command approval refuses, record it; do not route around it. Live availability cannot reverse the offline RETURN and is not capture acceptance.
