"""QA #120 controls (t_0a8b5e02): duration limits are untrusted public input at the CLI and API boundary.

  python3 -I -B controls/input_controls.py --out <new-dir> [--module <adapter.py>]

max_interval_s, max_gap_s and max_age_s enter the adapter at two public boundaries:
CLI option text (--max-interval/--max-gap/--max-age, split "--opt v" or joined "--opt=v", or an
unambiguous abbreviation) and the API (replay(), Monitor(...) and its limit attributes,
evaluate_snapshot()). Everything reaching either boundary is untrusted, including an
already-built Limit: it must be revalidated (finite, > 0, <= largest double, exact decimal) and
copied into a fresh normalized Limit, or refused. Invalid input is a configuration refusal:
structured INVALID / "configuration invalid:" (replay, CLI exit 2, strict JSON, empty stderr,
no argparse usage) or ValueError (Monitor/evaluate_snapshot). Never QUIET/eligible, never an
uncaught TypeError/OverflowError/AttributeError.

Paired positives keep valid limits exact and inclusive (0.3 s within 0.3, one tick more over it)
on the split CLI form, abbreviations and pre-built valid Limits. No tolerance anywhere.

The watch subcommand is only exercised in-process with collect() replaced by a tripwire, so no
collector or Windows process can start. Offline only; synthetic sb-gpu-sample/2 documents model a
HYPOTHETICAL interval-proving provider.
"""
import argparse, contextlib, importlib.util, io, json, os, subprocess, sys
from fractions import Fraction

HERE = os.path.dirname(os.path.abspath(__file__))
DAY = "2026-12-12T16:00:"
G = OUT = None
ROWS = []
KEYS = ("max_interval_s", "max_gap_s", "max_age_s")
OPT = {"max_interval_s": "--max-interval", "max_gap_s": "--max-gap", "max_age_s": "--max-age"}
WORD = {"max_interval_s": "max_interval", "max_gap_s": "coverage gap", "max_age_s": "stale"}


def ts(sec, tick=0):
    whole, us = divmod(round(sec * 1_000_000), 1_000_000)
    return f"{DAY}{whole:02d}.{us:06d}{tick}Z"


def row(pid, value="0.05", eng=0):
    name = f"pid_{pid}_luid_0x00000000_0x0000f0a1_phys_0_eng_{eng}_engtype_3d"
    return dict(path=f"\\gpu engine({name})\\utilization percentage", instance=name, value=value, status=0)


def doc(t, istart, seq, qid="q-120-inputs-a"):
    rd = [row(4), row(91), row(91, eng=1)]
    return json.dumps(dict(schema="sb-gpu-sample/2", timestamp_utc=t, collected_utc=t, query_id=qid, seq=seq,
                           interval_start_utc=istart, live_pids=[4, 91], count=len(rd), readings=rd))


def journal(points, start, end, recvs=None):
    lines = [dict(kind="start", utc=start, gate="keel", require_owner=False)]
    for k, t in enumerate(points):
        ist = points[k - 1] if k else "2026-12-12T15:59:59.0000000Z"
        lines.append(dict(kind="sample", received_utc=(recvs or {}).get(k, t), own_pid=None, own_alive=False,
                          collector_error=None, raw=doc(t, ist, k + 1)))
    lines.append(dict(kind="end", utc=end))
    return "".join(json.dumps(r) + "\n" for r in lines)


D = {"0.3": (0.3, 0), "0.3000001": (0.3, 1)}


def make(key, d):
    """A journal whose interval/gap (or the age of sample 2) is exactly d."""
    sec, tick = D[d]
    if key == "max_age_s":
        return journal([ts(0), ts(1)], ts(0), ts(1), recvs={1: ts(1 + sec, tick)})
    t1 = ts(sec, tick)
    return journal([ts(0), t1], ts(0), t1)


# QA #120 minimum: valid linked 1 s interval whose second sample arrives 5.0000001 s late.
STALE = journal([ts(0), ts(1)], ts(0), ts(1), recvs={1: ts(6, 1)})
GOOD = journal([ts(k) for k in range(3)], ts(0), ts(2))


def record(name, expect, got, why, must=None):
    if must and got == expect and expect not in ("QUIET", "ACCEPTED") and must.lower() not in why.lower():
        got += f"/no-reason:{must}"
    ok = got == expect and (got in ("QUIET", "ACCEPTED") or bool(why.strip()))
    ROWS.append((name, expect, got, why, ok))


def strict_loads(text):
    return json.loads(text, parse_constant=lambda c: (_ for _ in ()).throw(ValueError(f"constant {c}")))


def judge_cli(code, stdout, stderr, config):
    """QUIET/INVALID only if exit code, one strict-JSON stdout document, verdict, scoring and empty
    stderr agree; a configuration refusal must lead with 'configuration invalid:'."""
    try:
        out = strict_loads(stdout)
        verdict = out.get("verdict") if isinstance(out, dict) else None
    except ValueError as e:
        out, verdict = None, f"non-JSON stdout ({str(e)[:40]})"
    want = {0: "QUIET", 2: "INVALID", 3: "BUSY"}.get(code)
    reasons = out.get("reasons", []) if isinstance(out, dict) else []
    scoring = out.get("scoring") if isinstance(out, dict) else None
    good = want and verdict == want and not stderr.strip() and scoring == ("eligible" if want == "QUIET" else "refused")
    if good and config and not (reasons and reasons[0].startswith("configuration invalid:")):
        good = False
        verdict = f"{verdict}:not-config"
    got = want if good else f"exit{code}:{verdict}" + (":usage" if "usage:" in stderr else "") + \
        (":traceback" if "Traceback" in stderr else ":stderr" if stderr.strip() else "")
    why = "; ".join(reasons) or (stderr.strip()[-160:] if stderr.strip() else json.dumps((out or {}).get("coverage")))
    return got, why


def cli(name, expect, content, extra, must=None, config=False):
    jp = os.path.join(OUT, f"journal-{len(ROWS):03d}.jsonl")
    with open(jp, "x", encoding="utf-8", newline="\n") as f:
        f.write(content)
    p = subprocess.run([sys.executable, "-I", "-B", G.__file__, "replay", jp, *extra],
                       capture_output=True, text=True, timeout=30)
    got, why = judge_cli(p.returncode, p.stdout, p.stderr, config)
    record(name, expect, got, why, must)


def cli_watch(name, extra):
    """watch is judged in-process with the collector replaced by a tripwire: nothing is launched."""
    def tripwire(*a, **k):
        raise AssertionError("collector called: limits were not refused before sampling")
    saved = G.collect
    G.collect = tripwire
    so, se = io.StringIO(), io.StringIO()
    try:
        with contextlib.redirect_stdout(so), contextlib.redirect_stderr(se):
            try:
                code = G._cli(["watch", "--gate", "keel", "--samples", "1", "--interval", "0", *extra])
            except SystemExit as e:
                code = e.code
    except AssertionError as e:
        code, se = None, io.StringIO(str(e))
    finally:
        G.collect = saved
    got, why = judge_cli(code, so.getvalue(), se.getvalue(), True)
    record(name, "INVALID", got, why, None)


def api(name, expect, fn, must=None):
    try:
        got, why = fn()
    except ValueError as e:
        got, why = "REJECTED", str(e)
    except Exception as e:  # TypeError/OverflowError/AttributeError here is the defect, not a pass
        got, why = f"ERROR:{type(e).__name__}", str(e)
    record(name, expect, got, why or "-", must)


def api_replay(content, config=False, **lim):
    def fn():
        r = G.replay(content.splitlines(), **lim)
        json.dumps(r, allow_nan=False)
        v = r["verdict"]
        if r.get("scoring") != ("eligible" if v == "QUIET" else "refused"):
            v += ":scoring-mismatch"
        if config and v == "INVALID" and not r["reasons"][0].startswith("configuration invalid:"):
            v += ":not-config"
        return v, "; ".join(r.get("reasons", []))
    return fn


def accepted(fn):
    def run():
        fn()
        return "ACCEPTED", "no error"
    return run


def bad_limits():
    """Pre-built Limit objects a caller can construct; none is a valid configuration."""
    L = G.Limit
    out = [("Limit(10**400,'1e400') out of range", L(10 ** 400, "1e400")),
           ("Limit(0,'0') zero", L(0, "0")),
           ("Limit(-1,'-1') negative", L(-1, "-1")),
           ("Limit(-3/10,'0.3') negative behind valid text", L(Fraction(-3, 10), "0.3")),
           ("Limit(1/3) not an exact decimal", L(Fraction(1, 3), "0.3")),
           ("Limit(10**5000) huge numerator", L(10 ** 5000, "1")),
           ("Limit(-10**5000) huge negative", L(-10 ** 5000, "1"))]

    class Sub(L):
        pass
    out.append(("Limit subclass (valid 0.3 value)", Sub(Fraction(3, 10), "0.3")))
    out.append(("bare Limit with no value (object.__new__)", object.__new__(L)))
    return out


def cases():
    # ---- QA #120 minimum: stale 5.0000001 s sample ----
    api("#120 minimum replay() defaults on 5.0000001 s stale", "INVALID", api_replay(STALE), must="stale")
    api("#120 minimum replay(max_age_s=10**400)", "INVALID", api_replay(STALE, True, max_age_s=10 ** 400),
        must="max_age_s")
    api("#120 minimum replay(max_age_s=Limit(10**400,'1e400'))", "INVALID",
        api_replay(STALE, True, max_age_s=G.Limit(10 ** 400, "1e400")), must="max_age_s")
    for key in KEYS:
        if key != "max_age_s":
            api(f"#120 minimum replay({key}=Limit(10**400,'1e400'))", "INVALID",
                api_replay(STALE, True, **{key: G.Limit(10 ** 400, "1e400")}), must=key)

    # ---- API: every pre-built invalid Limit refused at every public entry point ----
    for key in KEYS:
        for label, v in bad_limits():
            api(f"API replay({key}={label})", "INVALID", api_replay(GOOD, True, **{key: v}), must=key)
            api(f"API Monitor({key}={label})", "REJECTED",
                accepted(lambda k=key, b=v: G.Monitor(gate="keel", require_owner=False, **{k: b})), must=key)

            def assign(k=key, b=v):
                m = G.Monitor(gate="keel", require_owner=False)
                setattr(m, k, b)
            api(f"API Monitor().{key} = {label}", "REJECTED", accepted(assign), must=key)
    for label, v in bad_limits():
        api(f"API evaluate_snapshot(max_age_s={label})", "REJECTED",
            accepted(lambda b=v: G.evaluate_snapshot(doc(ts(1), ts(0), 2), G.parse_utc(ts(1), "r"), None, gate="keel",
                                                     require_owner=False, max_age_s=b)), must="max_age_s")
    for key in KEYS:
        def assign_raw(k=key):
            m = G.Monitor(gate="keel", require_owner=False)
            setattr(m, k, -1)
        api(f"API Monitor().{key} = -1 (raw int after construction)", "REJECTED", accepted(assign_raw), must=key)
        api(f"API replay({key}=10**5000) huge int", "INVALID", api_replay(GOOD, True, **{key: 10 ** 5000}), must=key)

    # ---- API positives: valid pre-built Limits stay exact and inclusive, and are copied ----
    for key in KEYS:
        for d, want in (("0.3", "QUIET"), ("0.3000001", "INVALID")):
            api(f"API replay({key}=limit_from_text('0.3')) on {d} s", want,
                api_replay(make(key, d), **{key: G.limit_from_text(key, "0.3")}), must=WORD[key])
            api(f"API replay({key}=Limit(3/10, shown=None)) on {d} s", want,
                api_replay(make(key, d), **{key: G.Limit(Fraction(3, 10), None)}), must=WORD[key])

        def copied(k=key):
            lim = G.limit_from_text(k, "0.3")
            m = G.Monitor(gate="keel", require_owner=False, **{k: lim})
            lim.shown = "forged"
            got = getattr(m, k)
            ok = got is not lim and type(got) is G.Limit and got == Fraction(3, 10) and str(got) == "0.3"
            return ("ACCEPTED" if ok else "NOT-COPIED"), f"{type(got).__name__} {got!s}"
        api(f"API Monitor({key}=Limit) keeps a normalized copy", "ACCEPTED", copied)

        def assign_ok(k=key):
            m = G.Monitor(gate="keel", require_owner=False)
            setattr(m, k, 0.3)
            got = getattr(m, k)
            return ("ACCEPTED" if type(got) is G.Limit and got == Fraction(3, 10) else "NOT-NORMALIZED"), repr(got)
        api(f"API Monitor().{key} = 0.3 normalized (positive)", "ACCEPTED", assign_ok)

    # ---- CLI: split and joined negative nonfinite / invalid values give strict JSON INVALID ----
    for key in KEYS:
        opt = OPT[key]
        for text in ("-inf", "-nan", "-Infinity", "-NaN", "-1", "-0.3", "-0", "0", "1e400", "-x", "--", "--max-age"):
            cli(f"CLI split {opt} {text}", "INVALID", GOOD, (opt, text), must=key, config=True)
            if text not in ("--",):
                cli(f"CLI joined {opt}={text}", "INVALID", GOOD, (f"{opt}={text}",), must=key, config=True)
        abbrev = opt[:7]  # --max-i / --max-g / --max-a: argparse accepts unambiguous prefixes
        cli(f"CLI abbreviated split {abbrev} -inf", "INVALID", GOOD, (abbrev, "-inf"), must=key, config=True)
        cli(f"CLI abbreviated joined {abbrev}=-inf", "INVALID", GOOD, (f"{abbrev}=-inf",), must=key, config=True)
        cli(f"CLI split {opt} with no value (last token)", "INVALID", GOOD, (opt,), must=key, config=True)
        cli(f"CLI split {opt} -inf then {opt} 0.3: every occurrence is validated", "INVALID", GOOD,
            (opt, "-inf", opt, "0.3"), must=key, config=True)
        cli_watch(f"CLI watch split {opt} -inf (collector tripwire)", (opt, "-inf"))
        cli_watch(f"CLI watch joined {opt}=-inf (collector tripwire)", (f"{opt}=-inf",))
    cli("CLI ambiguous --max -inf", "INVALID", GOOD, ("--max", "-inf"), must="ambiguous", config=True)

    # ---- CLI positives: split, joined and abbreviated valid limits stay exact and inclusive ----
    for key in KEYS:
        opt = OPT[key]
        for d, want in (("0.3", "QUIET"), ("0.3000001", "INVALID")):
            cli(f"CLI split {opt} 0.3 on {d} s", want, make(key, d), (opt, "0.3"), must=WORD[key])
            cli(f"CLI joined {opt}=0.3 on {d} s", want, make(key, d), (f"{opt}=0.3",), must=WORD[key])
            cli(f"CLI abbreviated {opt[:7]} 3e-1 on {d} s", want, make(key, d), (opt[:7], "3e-1"), must=WORD[key])
        cli(f"CLI split {opt} 0.29999999999999999999 on 0.3 s (exact text kept)", "INVALID", make(key, "0.3"),
            (opt, "0.29999999999999999999"), must=WORD[key])
    cli("CLI repeated option: last value wins (0.3000001 then 0.3 on 0.3000001 s)", "INVALID",
        make("max_interval_s", "0.3000001"), ("--max-interval", "1", "--max-interval", "0.3"), must="max_interval")
    cli("CLI defaults unchanged on a valid 1 s chain (positive)", "QUIET", GOOD, ())
    cli("CLI default --max-age 5 on 5.0000001 s stale", "INVALID", STALE, (), must="(limit 5.0s)")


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
    print(f"# input_controls module={os.path.basename(os.path.dirname(os.path.abspath(a.module)))}/"
          f"{os.path.basename(a.module)}")
    cases()
    fails = 0
    for name, expect, got, why, ok in ROWS:
        fails += not ok
        print(f"{'PASS' if ok else 'FAIL'}  {name:<74} expect={expect:<9} got={got:<9} {why[:150]}".rstrip())
    print(f"RESULT input_controls {len(ROWS) - fails}/{len(ROWS)} passed, {fails} failed")
    with open(os.path.join(OUT, "results.json"), "w", encoding="utf-8") as f:
        json.dump([dict(case=r[0], expect=r[1], got=r[2], reason=r[3], ok=r[4]) for r in ROWS], f, indent=1)
    return 1 if fails else 0


if __name__ == "__main__":
    sys.exit(main())
