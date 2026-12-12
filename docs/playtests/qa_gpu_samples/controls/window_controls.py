"""Lead/QA #84 controls (t_a46042a5): scored-window coverage, external continuity,
owner binding, strict JSON/journals and limits. Offline only: synthetic snapshots,
the fake collector process and the adapter CLI on temporary journals in --out.

  python3 -I -B controls/window_controls.py --out <new-dir> [--module <adapter.py>]

A case passes only if the observed result equals the expectation and, for a
non-QUIET result, the adapter gave a non-blank reason. Exit 0 = all pass.

sb-gpu-sample/2 documents here model a HYPOTHETICAL interval-proving provider:
each sample names the provider timestamp its reading interval started at
(interval_start_utc), its query (query_id, seq) and an independent live process
list (live_pids). They exist so the positive controls stay demonstrable; no real
Windows collector produces them yet.
"""
import argparse, datetime as dt, importlib.util, json, os, subprocess, sys

HERE = os.path.dirname(os.path.abspath(__file__))
T0 = dt.datetime(2026, 12, 12, 12, 30, 0, tzinfo=dt.timezone.utc)
OWN, DWM, EXT, EXT2 = 33556, 2024, 20740, 13856
G = None
OUT = None
ROWS = []


def at(s):
    return T0 + dt.timedelta(seconds=s)


def iso(t):
    return t.strftime("%Y-%m-%dT%H:%M:%S.%f0Z")


def inst(pid, eng=0, typ="3D"):
    return f"pid_{pid}_luid_0x00000000_0x0000f0a1_phys_0_eng_{eng}_engtype_{typ}".lower()


def model(extra=None, own=True, drop=(), pids=(4, DWM, EXT, EXT2)):
    """instance -> value string. 4 external PIDs x 2 engines at 0.05 (+ owner)."""
    m = {}
    for pid in tuple(pids) + ((OWN,) if own else ()):
        for eng, typ in ((0, "3D"), (1, "Copy")):
            m[inst(pid, eng, typ)] = "0.05"
    for k in drop:
        m.pop(k)
    m.update(extra or {})
    return m


def doc(m, t, schema=2, istart=None, qid="q-84-chain-a", seq=1, live=None, text=None):
    rd = [dict(path=f"\\gpu engine({i})\\utilization percentage", instance=i, value=v, status=0) for i, v in m.items()]
    d = dict(schema=f"sb-gpu-sample/{schema}", timestamp_utc=iso(t),
             collected_utc=iso(t + dt.timedelta(seconds=0.05)), count=len(rd), readings=rd)
    if schema == 2:
        d.update(interval_start_utc=iso(istart if istart is not None else t - dt.timedelta(seconds=1)), query_id=qid,
                 seq=seq, live_pids=sorted({int(i.split("_")[1]) for i in m}) if live is None else live)
    s = json.dumps(d)
    return text(s) if text else s


def chain(steps, start=0.0, step=1.0, qid="q-84-chain-a", seq0=1):
    """steps: models or (model, doc-overrides). Sample k at start+k*step; its interval
    starts at the previous sample's timestamp (first: one step earlier, unobserved)."""
    out, prev = [], None
    for k, s in enumerate(steps):
        m, kw = s if isinstance(s, tuple) else (s, {})
        t = at(start + k * step)
        a = dict(istart=prev if prev is not None else t - dt.timedelta(seconds=step), qid=qid, seq=seq0 + k)
        recv = kw.pop("recv", 0.3) if kw else 0.3
        a.update(kw)
        out.append((t, doc(m, t, **a), recv))
        prev = t
    return out


def points(steps, start=0.0, step=1.0):
    """sb-gpu-sample/1 point snapshots (what the real single-shot collector emits)."""
    return [(at(start + k * step), doc(m, at(start + k * step), schema=1), 0.3) for k, m in enumerate(steps)]


def record(name, expect, got, why):
    ok = got == expect and (got == "QUIET" or got.startswith("QUIET/") or bool(str(why).strip()))
    ROWS.append((name, expect, got, str(why), ok))


def default_view(r):
    return r["verdict"]


def scored_view(r):
    return f"{r['verdict']}/{r.get('scoring')}/passive={(r.get('passive') or {}).get('verdict')}/busy={r.get('busy_count')}"


def must_view(view, must, reasons):
    """Append a marker unless the expected reason keyword appears: a guard case must fail
    for the stated cause, not for an unrelated one (e.g. an unknown schema)."""
    return view if not must or must.lower() in "; ".join(reasons).lower() else f"{view}/no-reason:{must}"


def window(name, expect, samples, a, b, gate="keel", req=False, own=None, view=default_view, must=None, **mon_kw):
    try:
        mon = G.Monitor(gate=gate, require_owner=req, **mon_kw)
        for t, raw, recv in samples:
            mon.add(raw, t + dt.timedelta(seconds=recv), own)
        r = mon.finish(at(a), at(b))
        why = "; ".join(r["reasons"]) or json.dumps(dict(busy=r["busy_evidence"][:1], cov=r.get("coverage")))
        record(name, expect, must_view(view(r), must, r["reasons"]), why)
    except Exception as e:  # an API error is a result, not a crash of the control run
        record(name, expect, f"ERROR:{type(e).__name__}", str(e))


def snapshot(name, expect, raw, own=None, gate="keel", req=False, must=None):
    try:
        r = G.evaluate_snapshot(raw, at(0.3), own, gate=gate, require_owner=req)
        record(name, expect, must_view(r["verdict"], must, r["reasons"]), "; ".join(r["reasons"]) or json.dumps(r["busy_evidence"][:1]))
    except Exception as e:
        record(name, expect, f"ERROR:{type(e).__name__}", str(e))


def rejected(name, fn):
    """Expect a ValueError (TypeError for an unknown keyword means the API lacks the check)."""
    try:
        fn()
        record(name, "REJECTED", "ACCEPTED", "no error raised")
    except ValueError as e:
        record(name, "REJECTED", "REJECTED", str(e))
    except Exception as e:
        record(name, "REJECTED", f"ERROR:{type(e).__name__}", str(e))


def strict_json(text):
    def bad(c):
        raise ValueError(f"nonstandard JSON constant {c}")
    return json.loads(text, parse_constant=bad)


def journal_lines(samples, a, b, gate="keel", req=False, own_pid=None, own_alive=False):
    lines = [json.dumps(dict(kind="start", utc=at(a).isoformat(), gate=gate, require_owner=req))]
    for t, raw, recv in samples:
        lines.append(json.dumps(dict(kind="sample", received_utc=(t + dt.timedelta(seconds=recv)).isoformat(),
                                     own_pid=own_pid, own_alive=own_alive, collector_error=None, raw=raw)))
    lines.append(json.dumps(dict(kind="end", utc=at(b).isoformat())))
    return "\n".join(lines) + "\n"


def cli(name, expect, content, extra=(), path=None, must=None):
    """Replay a journal through the CLI. Result is QUIET/BUSY/INVALID only if the exit code,
    the strict-JSON stdout verdict and the absence of a traceback all agree."""
    n = len(ROWS)
    jp = path or os.path.join(OUT, f"journal-{n:03d}.jsonl")
    if path is None:
        with open(jp, "wb") as f:
            f.write(content if isinstance(content, bytes) else content.encode("utf-8"))
    p = subprocess.run([sys.executable, "-I", "-B", G.__file__, "replay", jp, *extra],
                       capture_output=True, text=True, timeout=60)
    try:
        out = strict_json(p.stdout)
        verdict = out.get("verdict") if isinstance(out, dict) else None
    except ValueError as e:
        out, verdict = None, f"non-JSON stdout ({e})"
    want = {0: "QUIET", 2: "INVALID", 3: "BUSY"}.get(p.returncode)
    if want and verdict == want and "Traceback" not in p.stderr:
        got = want
    else:
        got = f"exit{p.returncode}:{verdict}" + (":traceback" if "Traceback" in p.stderr else "")
    reasons = (out or {}).get("reasons", []) if isinstance(out, dict) else []
    why = "; ".join(reasons) or p.stderr.strip()[-200:]
    record(name, expect, must_view(got, must, reasons), why or (p.stdout[:120]))


Q = model()


def cases():
    # ---- #84 red 1: coverage must be fully bracketed by demonstrable provider intervals ----
    window("#84 red: one valid sb/1 point at +10s, owner asserted, window [0,20]", "INVALID",
           points([Q], start=10), 0, 20, req=True, own=OWN)
    window("one valid sb/1 point at +10s, ownerless, window [0,20]", "INVALID", points([model(own=False)], start=10), 0, 20)
    window("sb/1 points every 1 s over [0,20] (point values, interval unknown)", "INVALID",
           points([Q] * 21), 0, 20)
    window("sb/2 single priming sample (its interval start was never observed)", "INVALID",
           chain([Q], start=10), 9.5, 10, must="uncovered")
    window("sb/2 linked pair covers only [9,10] of [0,20]", "INVALID", chain([Q, Q], start=9), 0, 20, must="uncovered")
    window("sb/2 chain 0..20 s, window [0,20] (positive)", "QUIET", chain([Q] * 21), 0, 20)
    window("sb/2 chain 0..20 s, window [0.5,19.5] (positive)", "QUIET", chain([Q] * 21), 0.5, 19.5)
    window("sb/2 query restarted at 11 s: (10,12] undemonstrated", "INVALID",
           chain([Q] * 11) + chain([Q] * 10, start=11, qid="q-84-chain-b"), 0, 20, must="uncovered")
    window("interval_start 1 ms before previous timestamp", "INVALID",
           chain([Q] * 5 + [(Q, dict(istart=at(4) - dt.timedelta(milliseconds=1)))] + [Q] * 15), 0, 20,
           must="previous provider timestamp")
    window("seq skips 6 -> 8", "INVALID", chain([Q] * 6 + [(Q, dict(seq=8))] + [Q] * 14), 0, 20, must="seq")
    window("stale endpoint: window end 0.5 s past last provider timestamp", "INVALID", chain([Q] * 21), 0, 20.5, must="uncovered")
    window("window start 0.5 s before the first observed timestamp", "INVALID", chain([Q] * 21), -0.5, 20, must="uncovered")
    window("endpoint sample received 8 s after its timestamp", "INVALID",
           chain([Q] * 20 + [(Q, dict(recv=8.0))]), 0, 20, must="stale")
    window("3 s provider intervals exceed max_interval (dilution)", "INVALID", chain([Q] * 8, step=3.0), 0, 21, must="max_interval")
    window("gap and busy: busy evidence kept, window refused", "INVALID/refused/passive=BUSY/busy=1",
           chain([Q] * 5) + chain([model({inst(EXT): "57.25"})] + [Q] * 5, start=9, qid="q-84-chain-b"), 0, 14,
           view=scored_view)
    snapshot("sb/2 interval_start after timestamp", "INVALID",
             doc(Q, at(0), istart=at(0.5)), must="interval_start")
    snapshot("sb/2 missing live_pids", "INVALID", doc(Q, at(0), text=lambda s: s.replace(', "live_pids"', ', "x_pids"')), must="live_pids")
    snapshot("sb/2 seq is boolean", "INVALID", doc(Q, at(0), seq=True), must="seq")
    snapshot("sb/2 reading PID absent from live_pids", "INVALID", doc(Q, at(0), live=[4, DWM, EXT, OWN]), must="live_pids")

    # ---- #84 red 6: externals must stay continuous or be proven gone ----
    hot = inst(EXT2, 1, "copy")
    window("#84 red: sb/1 external drops, self-count adjusted", "INVALID",
           points([Q, model(drop=[hot]), Q]), 0, 2)
    window("sb/2 external instance vanishes while its PID is live", "INVALID",
           chain([Q] * 5 + [model(drop=[hot])] + [Q] * 15), 0, 20, must="unknown churn")
    window("sb/2 whole external PID vanishes but stays in live_pids", "INVALID",
           chain([Q] * 5 + [(model(pids=(4, DWM, EXT)), dict(live=[4, DWM, EXT, EXT2, OWN]))] + [model(pids=(4, DWM, EXT))] * 15),
           0, 20, must="unknown churn")
    window("sb/2 proven exit: PID gone from counters and live_pids (positive churn)", "QUIET",
           chain([Q] * 5 + [model(pids=(4, DWM, EXT))] * 16), 0, 20)
    window("sb/2 new external PID and owner engine appear (positive churn)", "QUIET",
           chain([Q] * 5 + [model({inst(4242): "0.1", inst(OWN, 2, "copy"): "3"})] * 16), 0, 20)

    # ---- #84 red 3: duplicate JSON keys ----
    dup = lambda s: s.replace('"value": "0.05", "status": 0}', '"value": "99", "value": "0.05", "status": 0}', 1)
    snapshot("#84 red: duplicate external value key (99 then 0.05)", "INVALID", doc(Q, at(0), schema=1, text=dup), OWN, req=True)
    snapshot("duplicate top-level count key", "INVALID",
             doc(Q, at(0), schema=1, text=lambda s: s.replace('"count": ', '"count": 1, "count": ', 1)), OWN, req=True)
    snapshot("duplicate interval_start_utc key", "INVALID",
             doc(Q, at(1), text=lambda s: s.replace('"interval_start_utc": ', f'"interval_start_utc": "{iso(at(-9))}", '
                                                                             '"interval_start_utc": ', 1)), must="duplicate JSON key")
    ok_chain = chain([model(own=False)] * 21)
    good_journal = journal_lines(ok_chain, 0, 20)
    cli("CLI replay: ownerless sb/2 chain, default limits (positive)", "QUIET", good_journal)
    cli("CLI replay: duplicate own_pid key in a journal record", "INVALID",
        good_journal.replace('"own_pid": null', '"own_pid": 420, "own_pid": null', 1), must="duplicate JSON key")

    # ---- #84 red 4: limits at API and CLI ----
    for key in ("max_gap_s", "max_age_s", "max_interval_s"):
        for bad in (float("nan"), float("inf"), 0.0, -1.0, True, "15", None):
            rejected(f"API Monitor({key}={bad!r})",
                     lambda k=key, b=bad: G.Monitor(gate="keel", require_owner=False, **{k: b}))
    rejected("API evaluate_snapshot(max_age_s=nan)",
             lambda: G.evaluate_snapshot(doc(Q, at(0)), at(0.3), None, gate="keel", require_owner=False,
                                         max_age_s=float("nan")))
    try:
        r = G.replay(good_journal.splitlines(), max_gap_s=float("nan"))
        record("API replay(max_gap_s=nan)", "INVALID", must_view(r["verdict"], "finite", r.get("reasons", [])),
               "; ".join(r.get("reasons", [])))
    except Exception as e:
        record("API replay(max_gap_s=nan)", "INVALID", f"ERROR:{type(e).__name__}", str(e))
    gap = journal_lines(points([model(own=False)]) + points([model(own=False)], start=16), 0, 16)
    cli("#84 red: CLI --max-gap nan on a 16 s gap", "INVALID", gap, ("--max-gap", "nan"), must="finite")
    for opt, val in (("--max-gap", "inf"), ("--max-gap", "0"), ("--max-gap", "-1"), ("--max-gap", "abc"),
                     ("--max-age", "nan"), ("--max-age", "0"), ("--max-interval", "nan"), ("--max-interval", "-2")):
        cli(f"CLI {opt}={val} on a valid journal", "INVALID", good_journal, (f"{opt}={val}",), must="finite")

    # ---- #84 red 4/5: exclusion needs a genuine live child; replay never grants ownership ----
    class Lookalike:
        pid = 420

        def poll(self):
            return None
    rejected("#84 red: OwnedChild(lookalike object with pid/poll)", lambda: G.OwnedChild(Lookalike()))
    done = subprocess.Popen([sys.executable, "-I", "-c", "pass"])
    done.wait(10)
    rejected("OwnedChild(exited Popen)", lambda: G.OwnedChild(done))
    window("caller-asserted own PID via add(), full sb/2 coverage, owner required", "INVALID",
           chain([Q] * 21), 0, 20, req=True, own=OWN, must="asserted")
    window("caller-asserted own PID via add(), ownerless window", "INVALID", chain([Q] * 21), 0, 20, own=OWN, must="asserted")
    window("no exclusion: owner PID counted as external, ownerless (positive)", "QUIET", chain([Q] * 21), 0, 20)
    live_child_cases()
    cli("#84 red: CLI ownerless sb/1 journal claims own_pid=420 alive", "INVALID",
        journal_lines(points([model({inst(420): "99"}, own=False)]), 0, 0.5, own_pid=420, own_alive=True), must="ownership")
    owned_journal = journal_lines(chain([model({inst(420): "99"})] * 3), 0, 2, own_pid=420, own_alive=True)
    cli("CLI ownerless sb/2 journal claims own_pid=420 alive", "INVALID", owned_journal, must="ownership")
    cli("CLI journal claims own_pid=420 not alive", "INVALID",
        journal_lines(ok_chain, 0, 20, own_pid=420, own_alive=False), must="ownership")
    cli("CLI owner-required journal, otherwise fully covered", "INVALID", journal_lines(ok_chain, 0, 20, req=True), must="live OwnedChild")

    # ---- #84 red 5: malformed journals give structured INVALID, exit 2 ----
    body = good_journal.splitlines()
    cli("#84 red: non-object record null", "INVALID", "null\n" + good_journal, must="journal")
    for label, rec in (("list", "[]"), ("number", "5"), ("string", '"x"')):
        cli(f"non-object record {label} mid-journal", "INVALID", "\n".join(body[:3] + [rec] + body[3:]) + "\n", must="journal")
    cli("unreadable JSON line", "INVALID", "\n".join(body[:3] + ["{oops"] + body[3:]) + "\n", must="journal")
    cli("NaN token in a record", "INVALID", good_journal.replace('"collector_error": null', '"collector_error": NaN', 1), must="journal")
    cli("start record lacks gate", "INVALID", good_journal.replace('"gate": "keel", ', "", 1), must="journal")
    cli("unknown record kind", "INVALID", "\n".join(body[:3] + ['{"kind": "note"}'] + body[3:]) + "\n", must="journal")
    cli("unexpected key in a sample record", "INVALID",
        good_journal.replace('"collector_error": null', '"collector_error": null, "trusted": true', 1), must="journal")
    cli("non-UTF-8 bytes", "INVALID", good_journal.encode() + b"\xff\xfe\n", must="journal")
    cli("empty journal", "INVALID", "", must="journal")
    cli("missing journal file", "INVALID", None, path=os.path.join(OUT, "does-not-exist.jsonl"), must="journal")

    # ---- positive controls and gates under full coverage (Grip SUM vs Keel per-engine, dwm) ----
    # The spread engines exist in every sample (otherwise their vanishing is unknown churn).
    QS = model({inst(EXT, e, "copy"): "0.05" for e in (8, 9, 10)})
    spread = model({inst(EXT, e, "copy"): "3.0" for e in (1, 8, 9, 10)})
    sc = chain([QS] * 8 + [spread] + [QS] * 12)
    window("keel: 4 x 3% external (sum 12) stays per-engine QUIET", "QUIET", sc, 0, 20)
    window("grip: 4 x 3% external (sum 12) is BUSY", "BUSY", sc, 0, 20, gate="grip")
    dwm = chain([Q] * 8 + [model({inst(DWM): "28.24"})] + [Q] * 12)
    window("keel: dwm-like 28.24 on one engine is BUSY", "BUSY", dwm, 0, 20)
    window("grip: dwm-like 28.24 is BUSY", "BUSY", dwm, 0, 20, gate="grip")
    window("keel: boundary 10.0 is QUIET", "QUIET", chain([Q] * 8 + [model({inst(EXT): "10.0"})] + [Q] * 12), 0, 20)
    flat = {k: "0" for k in QS}
    ten = dict(flat, **{inst(EXT, e, "copy"): "2.5" for e in (1, 8, 9, 10)})
    window("grip: external sum exactly 10.0 is QUIET", "QUIET", chain([model(flat)] * 8 + [model(ten)] + [model(flat)] * 12),
           0, 20, gate="grip")
    window("grip: external sum 10.000001 is BUSY", "BUSY",
           chain([model(flat)] * 8 + [model(dict(ten, **{inst(4): "0.000001"}))] + [model(flat)] * 12), 0, 20, gate="grip")
    cli("CLI replay: ownerless sb/2 chain with busy external", "BUSY",
        journal_lines(chain([model(own=False)] * 5 + [model({inst(EXT): "57.25"}, own=False)] + [model(own=False)] * 15),
                      0, 20))

    # ---- passive diagnostics vs scored eligibility ----
    window("sb/1 quiet stream: scoring refused, passive QUIET", "INVALID/refused/passive=QUIET/busy=0",
           points([model(own=False)] * 21), 0, 20, view=scored_view)
    window("sb/1 stream with a busy sample: refused, busy kept", "INVALID/refused/passive=BUSY/busy=1",
           points([model(own=False)] * 5 + [model({inst(EXT): "57.25"}, own=False)] + [model(own=False)] * 15), 0, 20,
           view=scored_view)
    window("sb/2 full coverage: scoring eligible, passive QUIET", "QUIET/eligible/passive=QUIET/busy=0",
           chain([Q] * 21), 0, 20, view=scored_view)


def live_child_cases():
    """Owner exclusion through Monitor.sample with a genuine live Popen and the fake chain provider."""
    fake = os.path.join(HERE, "fake_powershell.py")
    argv = [sys.executable, "-I", "-B", fake]
    child = subprocess.Popen([sys.executable, "-I", "-c", "import time; time.sleep(60)"])
    try:
        owned = G.OwnedChild(child)
        for label, mode, kill_after, expect in (
                ("live child excluded across a covered chain (positive)", "chainown", None, "QUIET"),
                # Added after e77af24 at the lead's request: live owner AND churn in one bracketed window.
                # Coverage counts instances: PID 10000 has 3 engine instances.
                ("live child + external PID exit proven by live_pids (positive)", "chainownexit", None,
                 "QUIET/exits=3/churn=0"),
                ("live child + external PID drops but stays in live_pids", "chainowndrop", None,
                 "INVALID/exits=0/churn=3"),
                ("live child exits mid-window: its 95% counts", "chainown", 3, "INVALID")):
            os.environ.update(FAKE_PS_MODE=mode, FAKE_PS_OWN=str(child.pid),
                              FAKE_PS_STATE=os.path.join(OUT, f"chain-state-{len(ROWS):03d}.json"))
            mon = G.Monitor(gate="keel", require_owner=True)
            res = []
            for i in range(6):
                if kill_after is not None and i == kill_after:
                    child.kill()
                    child.wait(10)
                res.append(mon.sample(owned, argv=argv, timeout_s=5.0))
            ts = [dt.datetime.fromisoformat(r["timestamp_utc"]) for r in res if r.get("timestamp_utc")]
            if len(ts) < 2:
                record(label, expect, "NO-TIMESTAMPS", "; ".join(res[-1]["reasons"]))
                continue
            r = mon.finish(ts[0], ts[-1])
            why = "; ".join(r["reasons"]) or json.dumps(dict(cov=r.get("coverage")))
            got = r["verdict"]
            if "/" in expect:
                cov = r.get("coverage") or {}
                got += f"/exits={cov.get('proven_exits')}/churn={cov.get('unknown_churn')}"
            record(label + f" [{'own excluded' if res[1].get('own_present') else 'own not excluded'}]",
                   expect, got, why)
    except Exception as e:
        record("live child cases", "QUIET", f"ERROR:{type(e).__name__}", str(e))
    finally:
        child.kill()
        child.wait(10)


def main():
    global G, OUT
    ap = argparse.ArgumentParser()
    ap.add_argument("--module", default=os.path.join(os.path.dirname(HERE), "gpu_samples.py"))
    ap.add_argument("--out", required=True, help="new directory for journals and fake-provider state")
    a = ap.parse_args()
    if os.path.exists(a.out):
        ap.error("--out must name a new directory")
    os.makedirs(a.out)
    OUT = a.out
    spec = importlib.util.spec_from_file_location("gpu_samples_under_test", a.module)
    G = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(G)
    print(f"# window_controls module={os.path.basename(os.path.dirname(os.path.abspath(a.module)))}/"
          f"{os.path.basename(a.module)}")
    cases()
    fails = 0
    for name, expect, got, why, ok in ROWS:
        fails += not ok
        print(f"{'PASS' if ok else 'FAIL'}  {name:<70} expect={expect:<9} got={got:<9} {why[:170]}".rstrip())
    print(f"RESULT window_controls {len(ROWS) - fails}/{len(ROWS)} passed, {fails} failed")
    with open(os.path.join(OUT, "results.json"), "w", encoding="utf-8") as f:
        json.dump([dict(case=r[0], expect=r[1], got=r[2], reason=r[3], ok=r[4]) for r in ROWS], f, indent=1)
    return 1 if fails else 0


if __name__ == "__main__":
    sys.exit(main())
