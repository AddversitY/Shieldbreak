"""QA #135 controls (t_267611b6): a valid long-decimal limit is displayed, never refused for its length.

  python3 -I -B controls/display_controls.py --out <new-dir> [--module <adapter.py>] [--baseline <old adapter.py>]

A limit's display text (Limit.shown, used only in reason strings) is derived from its exact value.
On 6c138e5 that derivation converted the scaled numerator with str(): for a valid exact decimal
with more digits than Python's int-to-str limit (4300 by default), e.g. Limit(Fraction(d+1, d)) at
d = 10**4300, str() raised ValueError, so Monitor refused the limit and replay() returned
"configuration invalid" for a valid 1 s journal.

These controls require, for max_interval_s, max_gap_s and max_age_s, on both sides of 1 s
((d+1)/d and (d-1)/d) at d = 10**4299, 10**4300 and 10**4301:
  * Monitor(...) and attribute assignment accept the value and store it EXACTLY (fresh Limit);
  * its display is bounded (<= 64 chars), ignores the caller's display text and is truthful: the
    shown leading digits are a truncation of the exact value and the digit count is exact;
  * replay() of a valid 1 s journal is QUIET/eligible above 1 s and a TIMING refusal (interval /
    coverage gap / stale, never "configuration invalid") below 1 s;
  * a stale sample still refuses; non-decimal, zero, negative and out-of-range long values still
    refuse as configuration.
Normal formatting is unchanged: with --baseline, _shown() of the old adapter and of the module
under test must agree on every value the old one could format with at most 640 digits.
The interpreter's int-to-str limit is read before and after and must be unchanged; run this file
under -X int_max_str_digits=640 and =0 too, to show display does not depend on that setting.
Offline only; synthetic sb-gpu-sample/2 documents model a HYPOTHETICAL interval-proving provider.
"""
import argparse, importlib.util, json, os, re, sys
from fractions import Fraction

HERE = os.path.dirname(os.path.abspath(__file__))
DAY = "2026-12-12T16:00:"
G = B = OUT = None
ROWS = []
KEYS = ("max_interval_s", "max_gap_s", "max_age_s")
WORD = {"max_interval_s": "max_interval", "max_gap_s": "coverage gap", "max_age_s": "stale"}
EXPS = (4299, 4300, 4301)


def ts(sec, tick=0):
    return f"{DAY}{sec:02d}.000000{tick}Z"


def row(pid, value="0.05", eng=0):
    name = f"pid_{pid}_luid_0x00000000_0x0000f0a1_phys_0_eng_{eng}_engtype_3d"
    return dict(path=f"\\gpu engine({name})\\utilization percentage", instance=name, value=value, status=0)


def doc(t, istart, seq):
    rd = [row(4), row(91), row(91, eng=1)]
    return json.dumps(dict(schema="sb-gpu-sample/2", timestamp_utc=t, collected_utc=t, query_id="q-135-display", seq=seq,
                           interval_start_utc=istart, live_pids=[4, 91], count=len(rd), readings=rd))


def journal(points, start, end, recvs=None):
    lines = [dict(kind="start", utc=start, gate="keel", require_owner=False)]
    for k, t in enumerate(points):
        ist = points[k - 1] if k else "2026-12-12T15:59:59.0000000Z"
        lines.append(dict(kind="sample", received_utc=(recvs or {}).get(k, t), own_pid=None, own_alive=False,
                          collector_error=None, raw=doc(t, ist, k + 1)))
    lines.append(dict(kind="end", utc=end))
    return "".join(json.dumps(r) + "\n" for r in lines)


# Valid linked chain: every provider interval and the gap are exactly 1 s; sample 2 of AGED arrives
# exactly 1 s after its timestamp, sample 2 of STALE 5.0000001 s after it (stale under the 5 s default).
ONE = journal([ts(0), ts(1)], ts(0), ts(1))
AGED = journal([ts(0), ts(1)], ts(0), ts(1), recvs={1: ts(2)})
STALE = journal([ts(0), ts(1)], ts(0), ts(1), recvs={1: ts(6, 1)})


def record(name, expect, got, why, must=None):
    if must and got == expect and expect not in ("QUIET", "ACCEPTED") and must.lower() not in why.lower():
        got += f"/no-reason:{must}"
    ok = got == expect and (got in ("QUIET", "ACCEPTED") or bool(why.strip()))
    ROWS.append((name, expect, got, why, ok))


def api(name, expect, fn, must=None):
    try:
        got, why = fn()
    except ValueError as e:
        got, why = "REJECTED", str(e)
    except Exception as e:  # anything else is a defect, not a pass
        got, why = f"ERROR:{type(e).__name__}", str(e)
    record(name, expect, got, why or "-", must)


def api_replay(content, config=False, **lim):
    def fn():
        r = G.replay(content.splitlines(), **lim)
        json.dumps(r, allow_nan=False)
        v = r["verdict"]
        if r.get("scoring") != ("eligible" if v == "QUIET" else "refused"):
            v += ":scoring-mismatch"
        conf = v.startswith("INVALID") and r["reasons"][0].startswith("configuration invalid:")
        if v.startswith("INVALID") and conf != config:
            v += ":config" if conf else ":not-config"
        return v, "; ".join(r.get("reasons", []))
    return fn


SHOWN_RE = re.compile(r"([1-9])\.([0-9]{16})\.\.\.\(([0-9]+) digits\)e(-?[0-9]+)")


def truthful(text, q):
    """'' if text is a bounded, truthful display of the exact decimal q (its leading 17 digits
    truncated, the exact count of significant digits, the right exponent), else the defect."""
    if len(text) > 64:
        return f"display {len(text)} chars"
    m = SHOWN_RE.fullmatch(text)
    if not m:
        return f"display {text!r} not in the truncated form"
    lead, count, exp = int(m[1] + m[2]), int(m[3]), int(m[4])
    k = 0
    den = q.denominator
    while den % 10 == 0:
        den, k = den // 10, k + 1
    if den != 1:
        return "control expects a power-of-ten denominator"
    n = q.numerator  # q = n / 10**k, n not a multiple of 10 by construction
    digits = G._digits(n)
    if digits != count or count - 1 - k != exp:
        return f"count/exponent {count}/{exp} != {digits}/{digits - 1 - k}"
    lo = Fraction(lead * 10 ** (count - 17), 10 ** k)
    if not lo <= q < lo + Fraction(10 ** (count - 17), 10 ** k):
        return "leading digits are not a truncation of the exact value"
    return ""


def stored(name, monitor, key, q, given):
    def fn():
        v = getattr(monitor, key)
        bad = []
        if type(v) is not G.Limit or v is given:
            bad.append("not a fresh Limit")
        if Fraction(v.numerator, v.denominator) != q or not (v == q):
            bad.append("value not exact")
        for shown in (str(v), format(v, ""), f"{v}", repr(v)[6:-1]):
            if "MISLEADING" in shown:
                bad.append("caller display text trusted")
            why = truthful(shown, q)
            if why:
                bad.append(why)
        if f"{v:.3f}" != "1.000":
            bad.append(f"format spec {v:.3f}")
        # the exact comparisons the adapter makes: one second against the stored limit
        one = Fraction(1)
        if (one > v) != (q < 1) or (one <= v) != (q > 1):
            bad.append("1 s comparison not exact")
        return ("ACCEPTED", "") if not bad else ("WRONG", "; ".join(sorted(set(bad))))
    return fn


def cases():
    for e in EXPS:
        d = 10 ** e
        for side, q in (("above", Fraction(d + 1, d)), ("below", Fraction(d - 1, d))):
            tag = f"({side} 1 s, d=10**{e})"
            for key in KEYS:
                given = G.Limit(q, "MISLEADING 9e99")

                mon = None
                try:
                    mon = G.Monitor(gate="keel", require_owner=False, **{key: given})
                except Exception as x:
                    record(f"API Monitor({key}=Limit {tag}) constructs", "ACCEPTED", f"ERROR:{type(x).__name__}", str(x)[:150])
                if mon is not None:
                    api(f"API Monitor({key}=Limit {tag}) stored exact, bounded truthful display", "ACCEPTED",
                        stored(key, mon, key, q, given))

                mon2 = G.Monitor(gate="keel", require_owner=False)
                try:
                    setattr(mon2, key, given)
                except Exception as x:
                    record(f"API Monitor().{key} = Limit {tag} assigns", "ACCEPTED", f"ERROR:{type(x).__name__}", str(x)[:150])
                else:
                    api(f"API Monitor().{key} = Limit {tag} stored exact, bounded truthful display", "ACCEPTED",
                        stored(key, mon2, key, q, given))

                content = AGED if key == "max_age_s" else ONE
                if side == "above":
                    api(f"API replay(1 s journal, {key}=Limit {tag})", "QUIET", api_replay(content, **{key: given}))
                    if key != "max_age_s":
                        api(f"API replay(5.0000001 s stale, {key}=Limit {tag}) still stale", "INVALID",
                            api_replay(STALE, **{key: given}), "stale")
                else:
                    api(f"API replay(1 s journal, {key}=Limit {tag}) timing refusal", "INVALID",
                        api_replay(content, **{key: given}), WORD[key])
        # invalid long values still refuse as configuration, for every limit
        for label, bad in (("non-decimal (d+1)/(3d)", Fraction(d + 1, 3 * d)), ("negative -(d+1)/d", Fraction(-(d + 1), d)),
                           ("out of range (10**400*d+1)/d", Fraction(10 ** 400 * d + 1, d))):
            for key in KEYS:
                api(f"API replay({key}=Limit {label}, d=10**{e})", "INVALID",
                    api_replay(ONE, config=True, **{key: G.Limit(bad, "1")}))
                api(f"API Monitor({key}=Limit {label}, d=10**{e})", "REJECTED",
                    lambda k=key, b=bad: (G.Monitor(gate="keel", require_owner=False, **{k: G.Limit(b, "1")}), ("ACCEPTED", "-"))[1])
    for key in KEYS:
        api(f"API replay({key}=Limit 0) zero still refused", "INVALID", api_replay(ONE, config=True, **{key: G.Limit(0, "1")}))
    # defaults unchanged
    m = G.Monitor(gate="keel", require_owner=False)
    got = tuple(str(getattr(m, k)) for k in KEYS) + tuple(getattr(m, k) for k in KEYS)
    record("defaults unchanged (2.0/15.0/5.0 s, shown as before)", "ACCEPTED",
           "ACCEPTED" if got == ("2.0", "15.0", "5.0", 2, 15, 5) else "WRONG", repr(got))
    api("API replay(1 s journal, defaults)", "QUIET", api_replay(ONE))
    api("API replay(5.0000001 s stale, defaults)", "INVALID", api_replay(STALE), "stale")
    # _digits is exact at every power-of-ten boundary below Python's text limit
    top = min(4000, (sys.get_int_max_str_digits() or 4001) - 1)  # the oracle itself needs str()
    wrong = [n for k in range(1, top) for n in (10 ** k - 1, 10 ** k, 10 ** k + 1, 2 ** k) if G._digits(n) != len(str(n))]
    record(f"_digits == len(str(n)) at 10**k-1, 10**k, 10**k+1, 2**k for k < {top}", "ACCEPTED",
           "ACCEPTED" if not wrong else "WRONG", f"{len(wrong)} wrong")
    # normal formatting unchanged against the baseline adapter
    if B is not None:
        normal = [Fraction(x) for x in ("15", "5", "2", "0.3", "0.30000000000000004", "0.29999999999999999999", "1e-999",
                                        "1.5e-300", "123456789012345678901234567890123", "0.0000001", "2.0000001")]
        normal += [Fraction(10 ** 300 + 1), Fraction(10 ** 308 + 7), Fraction(10 ** 639 + 1, 10 ** 639),
                   Fraction(10 ** 639 - 1, 10 ** 639), Fraction(3 * 10 ** 600 + 1, 10 ** 640)]
        normal += [Fraction(1, 2 ** k) for k in (1, 30, 60, 200, 270)]  # long exact binary fractions, < 640 digits
        diff = [str(x) for x in normal if G._shown(x) != B._shown(x)]
        record(f"_shown identical to baseline on {len(normal)} normal values (<= 640 digits)", "ACCEPTED",
               "ACCEPTED" if not diff else "WRONG", "; ".join(diff)[:150] or "-")
        edge = Fraction(10 ** 640 + 1, 10 ** 640)  # 641 digits: first value shown truncated
        try:
            old = B._shown(edge)  # the full 641-digit text, or ValueError under a 640-digit limit
        except ValueError:
            old = None
        record("641 significant digits: truncated display, value exact", "ACCEPTED",
               "ACCEPTED" if not truthful(G._shown(edge), edge) and old != G._shown(edge) else "WRONG",
               G._shown(edge))


def main():
    global G, B, OUT
    ap = argparse.ArgumentParser()
    ap.add_argument("--module", default=os.path.join(os.path.dirname(HERE), "gpu_samples.py"))
    ap.add_argument("--baseline", help="old adapter whose _shown() defines normal formatting")
    ap.add_argument("--out", required=True, help="new directory for results")
    a = ap.parse_args()
    if os.path.exists(a.out):
        ap.error("--out must name a new directory")
    os.makedirs(a.out)
    OUT = a.out
    limit_before = sys.get_int_max_str_digits()
    spec = importlib.util.spec_from_file_location("gpu_samples_under_test", a.module)
    G = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(G)
    if a.baseline:
        spec = importlib.util.spec_from_file_location("gpu_samples_baseline", a.baseline)
        B = importlib.util.module_from_spec(spec)
        spec.loader.exec_module(B)
    print(f"# display_controls module={os.path.basename(os.path.dirname(os.path.abspath(a.module)))}/"
          f"{os.path.basename(a.module)} baseline={'yes' if a.baseline else 'no'} int_max_str_digits={limit_before}")
    if not hasattr(G, "_digits"):  # an adapter without the fix: judge it with the same digit count
        G._digits = lambda n: next(k for k in range(1, 10 ** 6) if n < 10 ** k)
    cases()
    record("interpreter int_max_str_digits unchanged", "ACCEPTED",
           "ACCEPTED" if sys.get_int_max_str_digits() == limit_before else "WRONG", f"{sys.get_int_max_str_digits()}")
    fails = 0
    for name, expect, got, why, ok in ROWS:
        fails += not ok
        print(f"{'PASS' if ok else 'FAIL'}  {name:<84} expect={expect:<8} got={got:<9} {why[:140]}".rstrip())
    print(f"RESULT display_controls {len(ROWS) - fails}/{len(ROWS)} passed, {fails} failed")
    with open(os.path.join(OUT, "results.json"), "w", encoding="utf-8") as f:
        json.dump([dict(case=r[0], expect=r[1], got=r[2], reason=r[3], ok=r[4]) for r in ROWS], f, indent=1)
    return 1 if fails else 0


if __name__ == "__main__":
    sys.exit(main())
