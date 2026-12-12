"""QA #104 controls (t_cd5581bb): 100 ns timestamp precision and malformed gate types.

  python3 -I -B controls/tick_controls.py --out <new-dir> [--module <adapter.py>]

.NET 'o' timestamps carry seven fractional digits (100 ns ticks). A comparison that
drops the seventh digit can turn a 100 ns hole, overlap, overrun or limit excess into
an eligible window. Every case below differs from a passing neighbour only in that
seventh digit, and the neighbour is checked too, so a fix cannot pass by refusing
everything. Gate cases: a start record whose gate is not a string (array, object,
number, boolean, null) or a wrong-case string must give a structured INVALID with
exit 2 and no traceback; the API must raise ValueError (not TypeError).

A case passes only if the observed result equals the expectation and, for a non-QUIET
result, the stated reason keyword appears. Exit 0 = all pass. Offline only:
synthetic sb-gpu-sample/2 documents model a HYPOTHETICAL interval-proving provider.
"""
import argparse, datetime as dt, importlib.util, json, os, subprocess, sys

HERE = os.path.dirname(os.path.abspath(__file__))
DAY = "2026-12-12T16:00:"
G = OUT = None
ROWS = []


def ts(sec, tick=0, tz="Z"):
    """Seconds 0..59 past 16:00 with an explicit seventh fractional digit (100 ns ticks)."""
    whole, us = divmod(round(sec * 1_000_000), 1_000_000)
    return f"{DAY}{whole:02d}.{us:06d}{tick}{tz}"


def row(pid, value="0.05", eng=0):
    name = f"pid_{pid}_luid_0x00000000_0x0000f0a1_phys_0_eng_{eng}_engtype_3d"
    return dict(path=f"\\gpu engine({name})\\utilization percentage", instance=name, value=value, status=0)


def doc(t, istart, seq, qid="q-104-ticks-a", recv=None, coll=None):
    rd = [row(4), row(91), row(91, eng=1)]
    return json.dumps(dict(schema="sb-gpu-sample/2", timestamp_utc=t, collected_utc=coll or t, query_id=qid, seq=seq,
                           interval_start_utc=istart, live_pids=[4, 91], count=len(rd), readings=rd))


def journal(points, start, end, gate="keel", istarts=None, recvs=None):
    """points: provider timestamps (strings). Sample k's interval starts at points[k-1]
    unless istarts overrides it; the first interval start is one second earlier."""
    lines = [dict(kind="start", utc=start, gate=gate, require_owner=False)]
    for k, t in enumerate(points):
        ist = (istarts or {}).get(k, points[k - 1] if k else "2026-12-12T15:59:59.0000000Z")
        lines.append(dict(kind="sample", received_utc=(recvs or {}).get(k, t), own_pid=None, own_alive=False,
                          collector_error=None, raw=doc(t, ist, k + 1)))
    lines.append(dict(kind="end", utc=end))
    return "".join(json.dumps(r) + "\n" for r in lines)


def record(name, expect, got, why, must=None):
    if must and got == expect and expect != "QUIET" and must.lower() not in why.lower():
        got += f"/no-reason:{must}"
    ok = got == expect and (got == "QUIET" or bool(why.strip()))
    ROWS.append((name, expect, got, why, ok))


def cli(name, expect, content, extra=(), must=None):
    """QUIET/BUSY/INVALID only if exit code, strict-JSON stdout verdict and no traceback agree."""
    jp = os.path.join(OUT, f"journal-{len(ROWS):03d}.jsonl")
    with open(jp, "x", encoding="utf-8", newline="\n") as f:
        f.write(content)
    p = subprocess.run([sys.executable, "-I", "-B", G.__file__, "replay", jp, *extra],
                       capture_output=True, text=True, timeout=30)
    try:
        out = json.loads(p.stdout, parse_constant=lambda c: (_ for _ in ()).throw(ValueError(c)))
        verdict = out.get("verdict") if isinstance(out, dict) else None
    except ValueError as e:
        out, verdict = None, f"non-JSON stdout ({e})"
    want = {0: "QUIET", 2: "INVALID", 3: "BUSY"}.get(p.returncode)
    tb = "Traceback" in p.stderr
    got = want if want and verdict == want and not tb else f"exit{p.returncode}:{verdict}" + (":traceback" if tb else "")
    reasons = out.get("reasons", []) if isinstance(out, dict) else []
    why = "; ".join(reasons) or (json.dumps((out or {}).get("coverage")) if not tb else p.stderr.strip()[-200:])
    record(name, expect, got, why, must)


def api(name, expect, fn):
    try:
        got, why = fn()
    except ValueError as e:
        got, why = "REJECTED", str(e)
    except Exception as e:  # a TypeError here is the defect, not a pass
        got, why = f"ERROR:{type(e).__name__}", str(e)
    record(name, expect, got, why or "-")


def chain_points(n, tick=0, step=1.0):
    return [ts(k * step, tick) for k in range(n)]


def cases():
    # ---- QA #104 minimum journals (verbatim shapes) ----
    p2 = [ts(0), ts(1)]
    cli("#104 red: 100ns-gap: interval starts 100 ns after previous timestamp", "INVALID",
        journal(p2, ts(0), ts(1), istarts={1: ts(0, 1)}), must="previous provider timestamp")
    cli("#104 adjacent: interval starts exactly at previous timestamp (positive)", "QUIET", journal(p2, ts(0), ts(1)))
    cli("100 ns overlap: interval starts 100 ns before previous timestamp", "INVALID",
        journal([ts(0, 1), ts(1)], ts(0, 1), ts(1), istarts={1: ts(0)}), must="previous provider timestamp")
    cli("100 ns gap is named in the reason with all seven digits", "INVALID",
        journal(p2, ts(0), ts(1), istarts={1: ts(0, 1)}), must="16:00:00.0000001")

    # ---- precision preserved: tick-carrying chains still link exactly ----
    tk = chain_points(21, tick=3)
    cli("21-sample chain, every timestamp ends in tick 3, exact window (positive)", "QUIET", journal(tk, tk[0], tk[-1]))
    cli("same chain, +01:00 offset form of the same instants (positive)", "QUIET",
        journal([t.replace("16:00:", "17:00:").replace("Z", "+01:00") for t in tk], tk[0], tk[-1]))
    cli("ordering: timestamps 100 ns apart are distinct, not duplicates (positive)", "QUIET",
        journal([ts(0), ts(0, 1)], ts(0), ts(0, 1)))
    cli("ordering: second timestamp 100 ns before the first", "INVALID",
        journal([ts(0, 1), ts(0)], ts(0), ts(0, 1), istarts={1: ts(0, 1)}), must="out-of-order")

    # ---- window bounds at 100 ns ----
    cli("window end 100 ns past the last provider timestamp", "INVALID", journal(tk, tk[0], ts(20, 4)), must="uncovered")
    cli("window start 100 ns before the first linked interval start", "INVALID", journal(tk, ts(0, 2), tk[-1]),
        must="uncovered")
    cli("window [first+100ns, last-100ns] inside the chain (positive)", "QUIET", journal(tk, ts(0, 4), ts(20, 2)))

    # ---- limits at 100 ns: interval, gap, staleness, future ----
    cli("interval exactly --max-interval=1 (positive)", "QUIET", journal(p2, ts(0), ts(1)), ("--max-interval=1",))
    cli("interval 1.0000001 s > --max-interval=1", "INVALID", journal([ts(0), ts(1, 1)], ts(0), ts(1, 1)),
        ("--max-interval=1",), must="max_interval")
    cli("gap exactly --max-gap=1 (positive)", "QUIET", journal(p2, ts(0), ts(1)), ("--max-gap=1",))
    cli("gap 1.0000001 s > --max-gap=1", "INVALID", journal([ts(0), ts(1, 1)], ts(0), ts(1, 1)),
        ("--max-gap=1",), must="coverage gap")
    cli("received exactly --max-age=5 after timestamp (positive)", "QUIET",
        journal(p2, ts(0), ts(1), recvs={1: ts(6)}))
    cli("received 5.0000001 s after timestamp > --max-age=5", "INVALID",
        journal(p2, ts(0), ts(1), recvs={1: ts(6, 1)}), must="stale")
    cli("received exactly 1 s before timestamp (positive, clock tolerance)", "QUIET",
        journal(p2, ts(0), ts(1), recvs={1: ts(0)}))
    cli("received 1.0000001 s before timestamp", "INVALID",
        journal([ts(0), ts(1, 1)], ts(0), ts(1, 1), recvs={1: ts(0)}), must="future")

    # ---- API: parsed instants compare exactly ----
    def parsed():
        a, b, z = (G.parse_utc(x, "t") for x in (ts(0, 1), ts(0), ts(0, 0)))
        plain = dt.datetime(2026, 12, 12, 16, tzinfo=dt.timezone.utc)
        checks = dict(gap_ne=a != b, gap_gt=a > b and b < a and plain < a and a > plain, zero_eq=z == plain == b,
                      hash_eq=hash(z) == hash(plain), iso=a.isoformat() == "2026-12-12T16:00:00.000000100+00:00"
                      or a.isoformat() == "2026-12-12T16:00:00.0000001+00:00",
                      shifted=(a + dt.timedelta(seconds=1)) > G.parse_utc(ts(1), "t"))
        bad = [k for k, v in checks.items() if not v]
        return ("EXACT" if not bad else "ROUNDED"), f"failed: {bad}" if bad else "all exact"
    api("parse_utc keeps the seventh digit in ==, <, hash, isoformat and + timedelta", "EXACT", parsed)

    # ---- malformed gate shapes: structured INVALID, exit 2, no traceback ----
    good = journal(p2, ts(0), ts(1))
    for label, gate in (("array []", []), ("object {}", {}), ('array ["keel"]', ["keel"]), ('object {"keel": 1}', {"keel": 1}),
                        ("number 1", 1), ("boolean true", True), ("null", None), ('wrong case "KEEL"', "KEEL"),
                        ('padded "keel "', "keel ")):
        cli(f"#104 red: start record gate {label}", "INVALID", good.replace('"gate": "keel"', '"gate": ' + json.dumps(gate), 1),
            must="gate")
    cli("start gate grip, otherwise identical (positive)", "QUIET", good.replace('"gate": "keel"', '"gate": "grip"', 1))
    for label, gate in (("[]", []), ("{}", {}), ("1", 1)):
        def mon(g=gate):
            G.Monitor(gate=g, require_owner=False)
            return "ACCEPTED", "no error raised"

        def snap(g=gate):
            G.evaluate_snapshot(doc(ts(1), ts(0), 2), dt.datetime(2026, 12, 12, 16, 0, 1, tzinfo=dt.timezone.utc),
                                None, gate=g, require_owner=False)
            return "ACCEPTED", "no error raised"
        api(f"API Monitor(gate={label})", "REJECTED", mon)
        api(f"API evaluate_snapshot(gate={label})", "REJECTED", snap)
        try:
            r = G.replay(good.replace('"gate": "keel"', '"gate": ' + json.dumps(gate), 1).splitlines())
            record(f"API replay(start gate {label})", "INVALID", r["verdict"], "; ".join(r.get("reasons", [])), must="gate")
        except Exception as e:
            record(f"API replay(start gate {label})", "INVALID", f"ERROR:{type(e).__name__}", str(e))


def main():
    global G, OUT
    ap = argparse.ArgumentParser()
    ap.add_argument("--module", default=os.path.join(os.path.dirname(HERE), "gpu_samples.py"))
    ap.add_argument("--out", required=True, help="new directory for journals")
    a = ap.parse_args()
    if os.path.exists(a.out):
        ap.error("--out must name a new directory")
    os.makedirs(a.out)
    OUT = a.out
    spec = importlib.util.spec_from_file_location("gpu_samples_under_test", a.module)
    G = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(G)
    print(f"# tick_controls module={os.path.basename(os.path.dirname(os.path.abspath(a.module)))}/"
          f"{os.path.basename(a.module)}")
    cases()
    fails = 0
    for name, expect, got, why, ok in ROWS:
        fails += not ok
        print(f"{'PASS' if ok else 'FAIL'}  {name:<74} expect={expect:<9} got={got:<9} {why[:170]}".rstrip())
    print(f"RESULT tick_controls {len(ROWS) - fails}/{len(ROWS)} passed, {fails} failed")
    with open(os.path.join(OUT, "results.json"), "w", encoding="utf-8") as f:
        json.dump([dict(case=r[0], expect=r[1], got=r[2], reason=r[3], ok=r[4]) for r in ROWS], f, indent=1)
    return 1 if fails else 0


if __name__ == "__main__":
    sys.exit(main())
