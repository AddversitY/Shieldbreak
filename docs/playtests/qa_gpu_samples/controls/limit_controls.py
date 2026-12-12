"""QA #112 controls (t_52ef5972): inclusive decimal duration limits, exact to the 100 ns tick.

  python3 -I -B controls/limit_controls.py --out <new-dir> [--module <adapter.py>]

Durations are exact (integer 100 ns ticks). A limit written as 0.3 means exactly 3/10 s, so a
duration of exactly 0.3 s is within it (inclusive), 0.2999999 s is within it and 0.3000001 s
(one tick more) is over it. That must hold for --max-interval, --max-gap and --max-age, on
the CLI and through the replay()/Monitor/evaluate_snapshot API. No tolerance may admit the
extra tick, and a decimal limit must never be rounded UP into eligibility: CLI text such as
0.29999999999999999999 is below 0.3 and must refuse an exact 0.3 s duration, even though
float() of that text is the same double as float("0.3"). Unsupported spellings (nan, inf,
zero, negative, hex, underscores, whitespace, '.3', a sign, non-ASCII digits, huge exponents,
overlong text) must give a structured INVALID with exit 2, strict JSON and no traceback; the
API must raise ValueError for invalid types and values (never TypeError/OverflowError).

A case passes only if the observed result equals the expectation and, for a non-QUIET result,
the stated reason keyword appears. Exit 0 = all pass. Offline only: synthetic
sb-gpu-sample/2 documents model a HYPOTHETICAL interval-proving provider.
"""
import argparse, datetime as dt, importlib.util, json, math, os, subprocess, sys, time

HERE = os.path.dirname(os.path.abspath(__file__))
DAY = "2026-12-12T16:00:"
G = OUT = None
ROWS = []


def ts(sec, tick=0):
    """Seconds 0..59 past 16:00 with an explicit seventh fractional digit (100 ns ticks)."""
    whole, us = divmod(round(sec * 1_000_000), 1_000_000)
    return f"{DAY}{whole:02d}.{us:06d}{tick}Z"


def row(pid, value="0.05", eng=0):
    name = f"pid_{pid}_luid_0x00000000_0x0000f0a1_phys_0_eng_{eng}_engtype_3d"
    return dict(path=f"\\gpu engine({name})\\utilization percentage", instance=name, value=value, status=0)


def doc(t, istart, seq, qid="q-112-limits-a"):
    rd = [row(4), row(91), row(91, eng=1)]
    return json.dumps(dict(schema="sb-gpu-sample/2", timestamp_utc=t, collected_utc=t, query_id=qid, seq=seq,
                           interval_start_utc=istart, live_pids=[4, 91], count=len(rd), readings=rd))


def journal(points, start, end, recvs=None):
    """Sample k's interval starts at points[k-1]; the first interval start is one second earlier."""
    lines = [dict(kind="start", utc=start, gate="keel", require_owner=False)]
    for k, t in enumerate(points):
        ist = points[k - 1] if k else "2026-12-12T15:59:59.0000000Z"
        lines.append(dict(kind="sample", received_utc=(recvs or {}).get(k, t), own_pid=None, own_alive=False,
                          collector_error=None, raw=doc(t, ist, k + 1)))
    lines.append(dict(kind="end", utc=end))
    return "".join(json.dumps(r) + "\n" for r in lines)


# Durations a hair below, exactly at, and one tick above 0.3 s (the second sample is at ts(1)).
D = {"0.2999999": (0.299999, 9), "0.3": (0.3, 0), "0.3000001": (0.3, 1)}


def span_journal(d):
    """Two samples D[d] apart: provider interval and inter-sample gap both equal d; window = the interval."""
    t1 = ts(*D[d])
    return journal([ts(0), t1], ts(0), t1)


def age_journal(d):
    """Sample 2 (timestamp 1 s) received d after its timestamp; interval and gap are 1 s."""
    sec, tick = D[d]
    return journal([ts(0), ts(1)], ts(0), ts(1), recvs={1: ts(1 + sec, tick)})


KIND = {"interval": ("max_interval", "max_interval_s", span_journal),
        "gap": ("coverage gap", "max_gap_s", span_journal),
        "age": ("stale", "max_age_s", age_journal)}


def record(name, expect, got, why, must=None):
    if must and got == expect and expect != "QUIET" and must.lower() not in why.lower():
        got += f"/no-reason:{must}"
    ok = got == expect and (got == "QUIET" or bool(why.strip()))
    ROWS.append((name, expect, got, why, ok))


def strict_loads(text):
    return json.loads(text, parse_constant=lambda c: (_ for _ in ()).throw(ValueError(f"constant {c}")))


def cli(name, expect, content, extra=(), must=None, max_s=None):
    """QUIET/BUSY/INVALID only if exit code, strict-JSON stdout verdict and no traceback/stderr agree."""
    jp = os.path.join(OUT, f"journal-{len(ROWS):03d}.jsonl")
    with open(jp, "x", encoding="utf-8", newline="\n") as f:
        f.write(content)
    t0 = time.monotonic()
    p = subprocess.run([sys.executable, "-I", "-B", G.__file__, "replay", jp, *extra],
                       capture_output=True, text=True, timeout=30)
    took = time.monotonic() - t0
    try:
        out = strict_loads(p.stdout)
        verdict = out.get("verdict") if isinstance(out, dict) else None
    except ValueError as e:
        out, verdict = None, f"non-JSON stdout ({e})"
    want = {0: "QUIET", 2: "INVALID", 3: "BUSY"}.get(p.returncode)
    tb = "Traceback" in p.stderr
    got = want if want and verdict == want and not tb and not p.stderr.strip() else \
        f"exit{p.returncode}:{verdict}" + (":traceback" if tb else ":stderr" if p.stderr.strip() else "")
    if max_s is not None and took > max_s:
        got += f":slow{took:.1f}s"
    reasons = out.get("reasons", []) if isinstance(out, dict) else []
    why = "; ".join(reasons) or (json.dumps((out or {}).get("coverage")) if not tb else p.stderr.strip()[-200:])
    record(name, expect, got, why, must)
    return out


def api(name, expect, fn, must=None):
    try:
        got, why = fn()
    except ValueError as e:
        got, why = "REJECTED", str(e)
    except Exception as e:  # a TypeError/OverflowError here is the defect, not a pass
        got, why = f"ERROR:{type(e).__name__}", str(e)
    record(name, expect, got, why or "-", must)


def api_replay(content, **lim):
    def fn():
        r = G.replay(content.splitlines(), **lim)
        json.dumps(r, allow_nan=False)  # the API result must stay standard-JSON representable
        return r["verdict"], "; ".join(r.get("reasons", []))
    return fn


def cases():
    exp = {"0.2999999": "QUIET", "0.3": "QUIET", "0.3000001": "INVALID"}

    # ---- QA #112 minimum: inclusive 0.3 s for all three limits, CLI and API ----
    for kind, (word, key, make) in KIND.items():
        for d, want in exp.items():
            cli(f"#112 CLI --max-{kind} 0.3, {kind} {d} s", want, make(d), (f"--max-{kind}", "0.3"), must=word)
            api(f"#112 API replay({key}=0.3), {kind} {d} s", want, api_replay(make(d), **{key: 0.3}), must=word)
    # exact diagnostics: the reason shows the measured excess and the configured limit as given
    cli("reason names 0.3000001s > max_interval 0.3s", "INVALID", span_journal("0.3000001"), ("--max-interval=0.3",),
        must="0.3000001s > max_interval 0.3s")
    cli("reason names 0.3000001s > 0.3s gap", "INVALID", span_journal("0.3000001"), ("--max-gap=0.3",),
        must="0.3000001s > 0.3s")
    cli("reason names stale 0.3000001s (limit 0.3s)", "INVALID", age_journal("0.3000001"), ("--max-age=0.3",),
        must="0.3000001s before receipt (limit 0.3s)")
    out = cli("coverage reports limits as plain JSON numbers (positive)", "QUIET", span_journal("0.3"),
              ("--max-interval=0.3", "--max-gap=0.3"))
    cov = (out or {}).get("coverage") or {}
    record("coverage interval_limit_s/gap_limit_s == 0.3 (JSON numbers)", "OK",
           "OK" if cov.get("interval_limit_s") == 0.3 and cov.get("gap_limit_s") == 0.3 else "BAD", json.dumps(cov)[:170])

    # ---- Monitor / evaluate_snapshot API with float 0.3 ----
    def snap(d):
        def fn():
            sec, tick = D[d]
            got = G.parse_utc(ts(1 + sec, tick), "received")
            r = G.evaluate_snapshot(doc(ts(1), ts(0), 2), got, None, gate="keel", require_owner=False, max_age_s=0.3)
            return r["verdict"], "; ".join(r["reasons"])
        return fn
    for d, want in exp.items():
        api(f"API evaluate_snapshot(max_age_s=0.3), age {d} s", want, snap(d), must="stale")

    def mon(d, key):
        def fn():
            m = G.Monitor(gate="keel", require_owner=False, **{key: 0.3})
            t1 = ts(*D[d])
            for k, t in enumerate([ts(0), t1]):
                m._add(doc(t, ts(0) if k else "2026-12-12T15:59:59.0000000Z", k + 1), G.parse_utc(t, "r"), None, None, None)
            r = m.finish(G.parse_utc(ts(0), "s"), G.parse_utc(t1, "e"))
            json.dumps(r, allow_nan=False)
            return r["verdict"], "; ".join(r["reasons"])
        return fn
    for key, word in (("max_interval_s", "max_interval"), ("max_gap_s", "coverage gap")):
        for d, want in exp.items():
            api(f"API Monitor({key}=0.3).finish, span {d} s", want, mon(d, key), must=word)

    # ---- CLI decimal spellings: exact value, never rounded up into eligibility ----
    j3 = span_journal("0.3")
    for text, want, why in (
            ("3e-1", "QUIET", "scientific exactly 0.3"), ("0.30", "QUIET", "trailing zero"),
            ("0.3000000", "QUIET", "seven decimals"), ("300e-3", "QUIET", "scientific 0.3"),
            ("0.300000000000000000001", "QUIET", "exactly above 0.3 (positive)"),
            ("0.29999999999999999999", "INVALID", "below 0.3; float() rounds it UP to 0.3"),
            ("2.9999999999999999e-1", "INVALID", "below 0.3 in scientific; float() rounds UP"),
            ("0.2999999", "INVALID", "one tick below 0.3")):
        cli(f"CLI --max-interval={text} on exact 0.3 s ({why})", want, j3, (f"--max-interval={text}",),
            must="max_interval")
    cli("CLI --max-age=0.29999999999999999999 on age exactly 0.3 s (float rounds UP)", "INVALID", age_journal("0.3"),
        ("--max-age=0.29999999999999999999",), must="stale")
    cli("CLI --max-gap=0.29999999999999999999 on gap exactly 0.3 s (float rounds UP)", "INVALID", span_journal("0.3"),
        ("--max-gap=0.29999999999999999999",), must="coverage gap")
    cli("reason shows the exact limit text, not the rounded double", "INVALID", j3,
        ("--max-interval=0.29999999999999999999",), must="max_interval 0.29999999999999999999s")

    # ---- CLI unsupported / invalid limit text: structured INVALID, exit 2, strict JSON, fast ----
    good = journal([ts(k) for k in range(3)], ts(0), ts(2))
    cli("CLI default limits on a valid 1 s chain (positive)", "QUIET", good)
    bad = ("nan", "NaN", "inf", "-inf", "Infinity", "0", "0.0", "0e5", "-0.3", "-1", "+0.3", " 0.3", "0.3 ", ".3", "3.",
           "0x1p-2", "1_0", "0.3s", "abc", "", "\u0660.\u0663", "\uff10.\uff13", "1e99999", "1e999999999",
           "1e400", "9" * 400, "0." + "0" * 80 + "3")
    for opt in ("--max-interval", "--max-gap", "--max-age"):
        for text in bad:
            cli(f"CLI {opt}={text[:24]!r}", "INVALID", good, (f"{opt}={text}",), must=opt[2:].replace("-", "_"),
                max_s=5.0)
    cli("CLI --max-gap=1e-999 (exact positive, tiny): 1 s gap over it", "INVALID", good, ("--max-gap=1e-999",),
        must="coverage gap", max_s=5.0)
    cli("CLI --max-gap=1e300 (exact, large; positive)", "QUIET", good, ("--max-gap=1e300",), max_s=5.0)

    # ---- API float semantics and invalid inputs ----
    below = math.nextafter(0.3, 0.0)  # 0.29999999999999993: the next double below 0.3 is genuinely below 0.3 s
    for kind, (word, key, make) in KIND.items():
        api(f"API replay({key}=0.1+0.2) on exact 0.3 s (positive)", "QUIET", api_replay(make("0.3"), **{key: 0.1 + 0.2}))
        api(f"API replay({key}=nextafter(0.3,0)) on exact 0.3 s", "INVALID", api_replay(make("0.3"), **{key: below}),
            must=word)
        api(f"API replay({key}=1) int on 0.3000001 s (positive)", "QUIET", api_replay(make("0.3000001"), **{key: 1}))
        for v in (float("nan"), float("inf"), -float("inf"), 0, 0.0, -0.0, -0.3, True, False, None, "0.3", [], {},
                  10 ** 400, 1e308 * 10):
            api(f"API Monitor({key}={str(v)[:20]})", "REJECTED",
                lambda k=key, b=v: (G.Monitor(gate="keel", require_owner=False, **{k: b}), ("ACCEPTED", "no error"))[1])
            api(f"API replay({key}={str(v)[:20]})", "INVALID", api_replay(good, **{key: v}), must=key)
    api("API evaluate_snapshot(max_age_s=10**400)", "REJECTED",
        lambda: (G.evaluate_snapshot(doc(ts(1), ts(0), 2), G.parse_utc(ts(1), "r"), None, gate="keel",
                                     require_owner=False, max_age_s=10 ** 400), ("ACCEPTED", "no error"))[1])
    api("API Monitor(max_gap_s=1e308) huge finite float (positive)", "ACCEPTED",
        lambda: (G.Monitor(gate="keel", require_owner=False, max_gap_s=1e308), ("ACCEPTED", "-"))[1])

    # ---- defaults unchanged: 15 s gap, 5 s age, 2 s interval, inclusive ----
    cli("default --max-interval 2: interval exactly 2 s (positive)", "QUIET", journal([ts(0), ts(2)], ts(0), ts(2)))
    cli("default --max-interval 2: interval 2.0000001 s", "INVALID", journal([ts(0), ts(2, 1)], ts(0), ts(2, 1)),
        must="max_interval 2.0s")
    cli("default --max-age 5: received exactly 5 s late (positive)", "QUIET",
        journal([ts(0), ts(1)], ts(0), ts(1), recvs={1: ts(6)}))
    cli("default --max-age 5: received 5.0000001 s late", "INVALID",
        journal([ts(0), ts(1)], ts(0), ts(1), recvs={1: ts(6, 1)}), must="(limit 5.0s)")
    cli("--max-interval=20: gap exactly 15 s (positive)", "QUIET", journal([ts(0), ts(15)], ts(0), ts(15)),
        ("--max-interval=20",))
    cli("--max-interval=20: gap 15.0000001 s > default 15", "INVALID", journal([ts(0), ts(15, 1)], ts(0), ts(15, 1)),
        ("--max-interval=20",), must="> 15.0s between samples")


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
    print(f"# limit_controls module={os.path.basename(os.path.dirname(os.path.abspath(a.module)))}/"
          f"{os.path.basename(a.module)}")
    cases()
    fails = 0
    for name, expect, got, why, ok in ROWS:
        fails += not ok
        print(f"{'PASS' if ok else 'FAIL'}  {name:<74} expect={expect:<9} got={got:<9} {why[:170]}".rstrip())
    print(f"RESULT limit_controls {len(ROWS) - fails}/{len(ROWS)} passed, {fails} failed")
    with open(os.path.join(OUT, "results.json"), "w", encoding="utf-8") as f:
        json.dump([dict(case=r[0], expect=r[1], got=r[2], reason=r[3], ok=r[4]) for r in ROWS], f, indent=1)
    return 1 if fails else 0


if __name__ == "__main__":
    sys.exit(main())
