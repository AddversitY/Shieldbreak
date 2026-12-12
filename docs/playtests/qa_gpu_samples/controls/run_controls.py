"""Discriminating controls: the same cases and expectations, judged by the
legacy typeperf code (--impl legacy) or by an adapter module (--impl adapter,
default the sibling gpu_samples.py; --module PATH judges another revision, e.g.
the previous commit, through a small API-compat shim).

A case passes only if the verdict matches AND, for INVALID/BUSY, the reason is
non-blank. Exit 0 = all pass, 1 = any fail. Offline: synthetic counters only,
fake collector processes, no Windows counters read, nothing outside --out written.

  python3 -I -B controls/run_controls.py --impl legacy
  python3 -I -B controls/run_controls.py --impl adapter --out <new-dir>
  python3 -I -B controls/run_controls.py --impl adapter --module <old>/gpu_samples.py --out <new-dir>
"""
import argparse, datetime as dt, importlib.util, json, os, subprocess, sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path[:0] = [HERE]
from legacy import check_cut, legacy_verdict  # noqa: E402

G = None  # adapter module under test, loaded in main()
T0 = dt.datetime(2026, 12, 12, 12, 17, 22, 573625, tzinfo=dt.timezone.utc)
OWN, BUSY_PID, DWM = 33556, 20740, 2024
TYPES = ("3D", "Copy", "VideoDecode", "VideoEncode", "VideoProcessing", "Compute_0", "Compute_1", "Security",
         "Copy", "Copy", "Copy", "Copy", "Copy", "Copy", "Cuda", "Copy")


def base(npids=59, seed=0, own=True):
    """944 readings (59 PIDs x 16 engines), like the Keel #76 Get-Counter sample.
    Mostly zero, as on the real desktop; external sum about 0.4%."""
    pids = [4, BUSY_PID, 13856, 10000, 12828, 28028, 38092, OWN] + [1000 + 52 * i + seed for i in range(npids - 8)]
    out = []
    for k, pid in enumerate(pids[:npids]):
        if pid == OWN and not own:
            continue
        for eng, typ in enumerate(TYPES):
            inst = f"pid_{pid}_luid_0x00000000_0x0000f0a1_phys_0_eng_{eng}_engtype_{typ}".lower()
            val = f"{((pid * 7 + eng * 13) % 12) / 100:.6f}" if k < 8 and eng < 1 else "0"
            out.append([inst, val, 0])
    return out


def to_json(model, ts, raw=None):
    doc = dict(schema="sb-gpu-sample/1", timestamp_utc=ts.strftime("%Y-%m-%dT%H:%M:%S.%f0Z"),
               collected_utc=(ts + dt.timedelta(seconds=0.05)).strftime("%Y-%m-%dT%H:%M:%S.%f0Z"),
               count=len(model), readings=[dict(path=f"\\gpu engine({i})\\utilization percentage", instance=i,
                                                value=v, status=s) for i, v, s in model])
    return raw(doc) if raw else json.dumps(doc, separators=(",", ":"))


def to_csv(model, ts, short=False, header_only=False):
    """typeperf -sc 1 layout. typeperf has no status column, so status is invisible here."""
    head = ['"(PDH-CSV 4.0) (Eastern Standard Time)(300)"'] + [
        f'"\\\\DESKTOP-888HMR5\\GPU Engine({i.upper().replace("PID_", "pid_")})\\Utilization Percentage"'
        for i, _, _ in model]
    vals = [f'"{ts.strftime("%m/%d/%Y %H:%M:%S.%f")[:-3]}"'] + [f'"{v}"' for _, v, _ in model]
    if short:
        vals = vals[:-1]
    rows = ["", ",".join(head)] + ([] if header_only else [",".join(vals)])
    return "\r\n".join(rows + ["Exiting, please wait...", "The command completed successfully.", ""])


def setv(model, pid, typ, value=None, inst=None, status=None, eng=None):
    for r in model:
        if r[0].startswith(f"pid_{pid}_") and r[0].endswith(f"engtype_{typ.lower()}") and (
                eng is None or f"_eng_{eng}_" in r[0]):
            if value is not None: r[1] = value
            if inst is not None: r[0] = inst
            if status is not None: r[2] = status
            return model
    raise KeyError((pid, typ))


def busy(model=None, v="87.5"):
    return setv(model or base(), BUSY_PID, "3D", v)


def spread(model=None, v="3.0", n=4):
    """n external engines at v each: under the per-engine limit, over it in sum."""
    m = model or base()
    for eng in range(8, 8 + n):
        setv(m, BUSY_PID, "Copy", v, eng=eng)
    return m


DEL = object()


def mut_doc(**kw):
    def f(doc):
        for k, v in kw.items():
            if v is DEL: doc.pop(k)
            else: doc[k] = v(doc) if callable(v) else v
        return json.dumps(doc)
    return f


def bad_key(m):
    i = next(r for r in m if r[0].startswith(f"pid_{BUSY_PID}_") and r[0].endswith("_3d"))
    return setv(m, BUSY_PID, "3D", inst=i[0].replace("pid_", "pid-"))


def owner_only():
    return [r for r in base() if r[0].startswith(f"pid_{OWN}_")]


SHORT = mut_doc(readings=lambda d: d["readings"][:-1])  # count stays 944, 943 readings sent
NOREQ, GRIP = dict(req=False), dict(gate="grip")

# (name, model, own_pid, expect, json_raw_mutator, csv_kwargs or None, received_offset_s[, opts])
# opts: gate (default keel), req (default: own is not None)
SNAP = [
    ("normal 944 readings, quiet", base(), OWN, "QUIET", None, {}, 0.4),
    ("boundary external 10.0 (limit is >10)", busy(v="10.000000"), OWN, "QUIET", None, {}, 0.4),
    ("external 10.000001 just above limit", busy(v="10.000001"), OWN, "BUSY", None, {}, 0.4),
    ("busy external 87.5", busy(), OWN, "BUSY", None, {}, 0.4),
    ("owned PID 95% excluded", setv(base(), OWN, "3D", "95.0"), OWN, "QUIET", None, {}, 0.4),
    ("PID prefix: own 3355 vs busy 33556", setv(base(), OWN, "3D", "95.0"), 3355, "BUSY", None, {}, 0.4, NOREQ),
    ("PID prefix: own 335560 vs busy 33556", setv(base(), OWN, "3D", "95.0"), 335560, "BUSY", None, {}, 0.4, NOREQ),
    ("no verified owner -> owned load counts", setv(base(), OWN, "3D", "95.0"), None, "BUSY", None, {}, 0.4),
    ("short row (last value missing)", busy(), OWN, "INVALID", SHORT, dict(short=True), 0.4),
    ("missing value row / empty readings", base(), OWN, "INVALID",
     mut_doc(readings=[], count=0), dict(header_only=True), 0.4),
    ("NaN hides busy external", busy(v="NaN"), OWN, "INVALID", None, {}, 0.4),
    ("unknown counter key hides busy external", bad_key(busy()), OWN, "INVALID", None, {}, 0.4),
    ("negative value", setv(base(), BUSY_PID, "Copy", "-5.0"), OWN, "INVALID", None, {}, 0.4),
    ("infinite value", setv(base(), BUSY_PID, "Copy", "Infinity"), OWN, "INVALID", None, {}, 0.4),
    ("external value 150 (outside 0..100)", setv(base(), BUSY_PID, "Copy", "150.0"), OWN, "INVALID", None, {}, 0.4),
    ("blank value", setv(base(), BUSY_PID, "Copy", ""), OWN, "INVALID", None, {}, 0.4),
    ("failed counter status reads 0", setv(busy(v="0"), BUSY_PID, "3D", status=3221228480), OWN, "INVALID",
     None, {}, 0.4),
    ("duplicate instance", base() + [base()[20]], OWN, "INVALID", None, {}, 0.4),
    ("stale sample (40 s old)", busy(v="0.1"), OWN, "INVALID", None, {}, 40.0),
    ("future timestamp", base(), OWN, "INVALID", None, {}, -5.0),
    ("count says 945, 944 sent (truncated)", base(), OWN, "INVALID", mut_doc(count=945), None, 0.4),
    ("missing timestamp", base(), OWN, "INVALID", mut_doc(timestamp_utc=DEL), None, 0.4),
    ("reading lacks status field", base(), OWN, "INVALID",
     mut_doc(readings=lambda d: [{k: v for k, v in r.items() if k != "status"} for r in d["readings"]]), None, 0.4),
    ("value sent as JSON number", base(), OWN, "INVALID",
     mut_doc(readings=lambda d: [dict(r, value=float(r["value"])) for r in d["readings"]]), None, 0.4),
    ("bare JSON NaN token", base(), OWN, "INVALID", lambda d: json.dumps(d).replace('"0"', "NaN", 1), None, 0.4),
    ("wrong counter path for instance", base(), OWN, "INVALID",
     mut_doc(readings=lambda d: [dict(d["readings"][0], path=d["readings"][0]["path"].replace(
         "utilization percentage", "running time"))] + d["readings"][1:]), None, 0.4),
    ("truncated JSON text", base(), OWN, "INVALID", lambda d: json.dumps(d)[:5000], None, 0.4),
    ("non-JSON collector chatter", base(), OWN, "INVALID", lambda d: "Exiting, please wait...", None, 0.4),
    ("leading-zero PID key", setv(base(), BUSY_PID, "Copy", inst="pid_020740_luid_0x00000000_0x0000f0a1"
                                  "_phys_0_eng_1_engtype_copy"), OWN, "INVALID", None, {}, 0.4),
    # Lead #80 additions: attribution, owner-only, separate keel/grip gates, real-shaped dwm load.
    ("owner required, owned PID absent (startup)", base(own=False), OWN, "INVALID", None, {}, 0.4),
    ("owner required, PID absent, dwm 28% also busy", setv(base(own=False), 13856, "3D", "28.24"), OWN, "INVALID",
     None, {}, 0.4),
    ("owner required but no verified owner", base(), None, "INVALID", None, {}, 0.4, dict(req=True)),
    ("owner-only sample (no external readings)", owner_only(), OWN, "INVALID", None, {}, 0.4),
    ("keel gate: 4 x 3% external (sum 12) stays per-engine quiet", spread(), OWN, "QUIET", None, {}, 0.4),
    ("grip gate: 4 x 3% external (sum 12) is BUSY", spread(), OWN, "BUSY", None, {}, 0.4, GRIP),
    ("grip gate: external sum exactly 10.0 is quiet", spread([[i, "0", s] for i, _, s in base()], "2.5", 4), OWN,
     "QUIET", None, {}, 0.4, GRIP),
    ("grip gate: external sum 10.000001 is BUSY", setv(spread([[i, "0", s] for i, _, s in base()], "2.5", 4), 4, "3D",
                                                        "0.000001"), OWN, "BUSY", None, {}, 0.4, GRIP),
    ("grip gate: single dwm-like engine 28.24", setv(base(), 13856, "3D", "28.24"), OWN, "BUSY", None, {}, 0.4, GRIP),
]


def journal(snaps, own=OWN, start=-1.0, end=None, gate="keel", req=True):
    """snaps: list of (offset_s, model, received_delta_s[, raw_mutator, csv_kwargs, own_override])."""
    lines = [json.dumps(dict(kind="start", utc=(T0 + dt.timedelta(seconds=start)).isoformat(), gate=gate,
                             require_owner=req))]
    for off, model, rd, *rest in snaps:
        ts = T0 + dt.timedelta(seconds=off)
        o = rest[2] if len(rest) > 2 else own
        lines.append(json.dumps(dict(kind="sample", received_utc=(ts + dt.timedelta(seconds=rd)).isoformat(),
                                     own_pid=o, own_alive=o is not None, collector_error=None,
                                     raw=to_json(model, ts, rest[0] if rest else None))))
    last = snaps[-1][0] if snaps else 0
    lines.append(json.dumps(dict(kind="end", utc=(T0 + dt.timedelta(seconds=end if end is not None else last + 4)).isoformat())))
    return lines


B1, B2, B3 = base(57, 1), base(59, 2), base(59, 3)[:-16] + base(61, 9)[-48:]  # 912, 944, 976 readings
NO = base(own=False)
WIN = [
    ("churn 912->944->976 instances, all quiet", [(0, B1, .4), (8, B2, .4), (16, B3, .4), (24, base(), .4)], {}, "QUIET"),
    ("churn with busy external in sample 3", [(0, B1, .4), (8, B2, .4), (16, busy(base(59, 3)), .4), (24, B1, .4)], {}, "BUSY"),
    ("Keel #76 shape: 4 good then short sample 5", [(0, base(), .4), (8, base(), .4), (16, base(), .4), (24, base(), .4),
                                                   (32, base(), .4, SHORT, dict(short=True))], {}, "INVALID"),
    ("short sample 5 also carries busy evidence", [(0, base(), .4), (8, base(), .4), (16, base(), .4), (24, base(), .4),
                                                  (32, busy(), .4, SHORT, dict(short=True))], {}, "INVALID"),
    ("duplicate timestamp across snapshots", [(0, base(), .4), (8, base(), .4), (8, base(), .5)], {}, "INVALID"),
    ("out-of-order timestamp", [(0, base(), .4), (8, base(), .4), (6, base(), 2.4)], {}, "INVALID"),
    ("30 s gap between valid snapshots", [(0, base(), .4), (30, base(), .4)], {}, "INVALID"),
    ("window tail uncovered (end 40 s after last)", [(0, base(), .4), (8, base(), .4)], dict(end=48), "INVALID"),
    ("window head uncovered (first 30 s after start)", [(0, base(), .4), (8, base(), .4)], dict(start=-30), "INVALID"),
    ("no samples at all", [], dict(end=10), "INVALID"),
    ("valid quiet then stale replayed snapshot", [(0, base(), .4), (8, base(), .4), (16, base(), 30)], {}, "INVALID"),
    # Lead #80 additions.
    ("lead #80: one sample at t, window [t+1, t+11]", [(0, base(), .4)], dict(start=1, end=11), "INVALID"),
    ("all samples before the window", [(0, base(), .4), (8, base(), .4)], dict(start=20, end=30), "INVALID"),
    ("reversed window (end before start)", [(0, base(), .4), (8, base(), .4)], dict(start=10, end=5), "INVALID"),
    ("zero-length window", [(0, base(), .4)], dict(start=0, end=0), "INVALID"),
    ("late PID appearance (2 absent, 2 present)", [(0, NO, .4), (8, NO, .4), (16, base(), .4), (24, base(), .4)], {}, "INVALID"),
    ("owned PID absent throughout (frozen set)", [(0, NO, .4), (8, NO, .4), (16, NO, .4), (24, NO, .4)], {}, "INVALID"),
    ("owned PID present throughout, churn", [(0, base(57, 1), .4), (8, base(59, 2), .4), (16, base(), .4)], {}, "QUIET"),
    ("owner required, owner unverified in sample 2", [(0, base(), .4), (8, base(), .4, None, {}, None), (16, base(), .4)],
     {}, "INVALID"),
    ("grip window: sum 12 in sample 2", [(0, base(), .4), (8, spread(), .4), (16, base(), .4)], dict(gate="grip"), "BUSY"),
    ("keel window: same sum 12 is per-engine quiet", [(0, base(), .4), (8, spread(), .4), (16, base(), .4)], {}, "QUIET"),
]


# Lead/QA #84 (t_a46042a5): these earlier expectations certified windows that the evidence
# cannot support. Each journal window replays sb-gpu-sample/1 point snapshots 8 s apart
# (what each reading measured is unknown, so most of the window is unproven) and the
# journal itself claims own_pid/own_alive, which an untrusted replay must never honour.
# The expectation change is applied here, printed beside the result with the old value,
# and never hides a failure. Covered sb-gpu-sample/2 equivalents (QUIET, BUSY, churn,
# keel vs grip) are in controls/window_controls.py.
SUPERSEDED = {
    "churn 912->944->976 instances, all quiet": ("INVALID", "QUIET"),
    "churn with busy external in sample 3": ("INVALID", "BUSY"),
    "owned PID present throughout, churn": ("INVALID", "QUIET"),
    "grip window: sum 12 in sample 2": ("INVALID", "BUSY"),
    "keel window: same sum 12 is per-engine quiet": ("INVALID", "QUIET"),
    # The CLI watch owns no query interval proof (single-shot sb/1) and its wall-clock window
    # starts before the first sample, so its window can never be scored.
    "CLI watch x3 + replay: ok": ("INVALID", "QUIET"),
    "CLI watch x3 + replay: busy": ("INVALID", "BUSY"),
}


def legacy_window(snaps):
    vs = [legacy_verdict(to_csv(s[1], T0, **(s[4] if len(s) > 4 and s[4] else {})), OWN) for s in snaps]
    for want in ("BLANK", "INVALID", "BUSY"):
        hit = [v for v in vs if v[0] == want]
        if hit:
            return hit[0]
    return ("QUIET", "") if vs else ("BLANK", "no samples, no check")


# --- API-compat shim so a previous adapter revision can be judged on the same cases ---
def mk_monitor(gate, req, **kw):
    try:
        return G.Monitor(gate=gate, require_owner=req, **kw)
    except TypeError:
        return G.Monitor(**kw)


def eval_snap(raw, recv, own, gate, req):
    try:
        return G.evaluate_snapshot(raw, recv, own, gate=gate, require_owner=req)
    except TypeError:
        return G.evaluate_snapshot(raw, recv, own)


def collector_cases(out):
    fake = os.path.join(HERE, "fake_powershell.py")
    res = []
    for mode, expect in (("ok", "QUIET"), ("busy", "BUSY"), ("nan", "INVALID"), ("stale", "INVALID"),
                         ("garbage", "INVALID"), ("exit1", "INVALID"), ("sleep", "INVALID")):
        os.environ["FAKE_PS_MODE"] = mode
        mon = mk_monitor("keel", False, raw_dir=os.path.join(out, "raw"))
        r = mon.sample(argv=[sys.executable, "-I", "-B", fake], timeout_s=3.0)
        why = "; ".join(r["reasons"]) or json.dumps(r["busy_evidence"][:1])
        res.append((f"collector process: {mode}", expect, r["verdict"], why[:150], r.get("raw_kept")))
    # Owned-PID exclusion needs a live Popen: excluded while running, counted once it exits.
    child = subprocess.Popen([sys.executable, "-I", "-c", "import time; time.sleep(30)"])
    try:
        owned = G.OwnedChild(child)
        os.environ.update(FAKE_PS_MODE="ownbusy", FAKE_PS_OWN=str(child.pid))
        r = mk_monitor("keel", True).sample(owned, argv=[sys.executable, "-I", "-B", fake], timeout_s=3.0)
        res.append(("owned Popen running: its 95% excluded", "QUIET", r["verdict"],
                    f"own_pid={r['own_pid']} own_max={r['own_gpu_max']}", None))
        os.environ["FAKE_PS_MODE"] = "ok"
        r = mk_monitor("keel", True).sample(owned, argv=[sys.executable, "-I", "-B", fake], timeout_s=3.0)
        res.append(("owned Popen running but absent from counters", "INVALID", r["verdict"],
                    "; ".join(r["reasons"])[:150], None))
        os.environ["FAKE_PS_MODE"] = "ownbusy"
        child.kill(); child.wait(10)
        r = mk_monitor("keel", False).sample(owned, argv=[sys.executable, "-I", "-B", fake], timeout_s=3.0)
        res.append(("owned Popen exited: same PID now external", "BUSY", r["verdict"],
                    f"own_pid={r['own_pid']} {json.dumps(r['busy_evidence'][:1])}", None))
    finally:
        child.kill(); child.wait(10)
    for bad in (None, "33556", True):
        try:
            G.OwnedChild(type("P", (), dict(pid=bad, poll=lambda s: None))())
            res.append((f"OwnedChild rejects pid={bad!r}", "INVALID", "QUIET", "accepted", None))
        except ValueError as e:
            res.append((f"OwnedChild rejects pid={bad!r}", "INVALID", "INVALID", str(e), None))
    try:
        G.Monitor()
        res.append(("Monitor() without gate/require_owner is refused", "INVALID", "QUIET", "accepted defaults", None))
    except (TypeError, ValueError) as e:
        res.append(("Monitor() without gate/require_owner is refused", "INVALID", "INVALID", str(e)[:120], None))
    # CLI end to end: bounded watch through the fake collector, journal, then offline replay.
    cli = G.__file__
    for mode, expect in (("ok", "QUIET"), ("busy", "BUSY"), ("nan", "INVALID")):
        os.environ["FAKE_PS_MODE"] = mode
        jr = os.path.join(out, f"watch-{mode}.jsonl")
        w = subprocess.run([sys.executable, "-I", "-B", cli, "watch", "--gate", "keel", "--samples", "3", "--interval",
                            "0.2", "--timeout", "3", "--powershell", fake, "--journal", jr],
                           capture_output=True, text=True, timeout=60)
        r = subprocess.run([sys.executable, "-I", "-B", cli, "replay", jr, "--raw-dir", os.path.join(out, "replay-raw")],
                           capture_output=True, text=True, timeout=60) if os.path.exists(jr) else None
        code = {0: "QUIET", 2: "INVALID", 3: "BUSY"}
        got = code.get(w.returncode, f"exit{w.returncode}") if r and w.returncode == r.returncode else "MISMATCH"
        cov = json.loads(r.stdout).get("coverage") if r and r.stdout.startswith("{") else None
        res.append((f"CLI watch x3 + replay: {mode}", expect, got,
                    f"watch exit={w.returncode} replay exit={r and r.returncode} cov={json.dumps(cov)[:110]}", None))
    import base64, hashlib
    argv = G.powershell_argv("powershell.exe")
    dec = base64.b64decode(argv[-1]).decode("utf-16-le")
    res.append(("collector argv: -EncodedCommand round-trips script", "QUIET",
                "QUIET" if argv[-2] == "-EncodedCommand" and dec == G.PS_SCRIPT and "-MaxSamples 1" in dec else "INVALID",
                f"argv={argv[:-1]} script_sha256={hashlib.sha256(dec.encode()).hexdigest()[:16]}", None))
    good = to_json(base(), T0)
    res.append(("redact() leaves a valid 944-reading snapshot byte-identical", "QUIET",
                "QUIET" if G.redact(good) == good else "INVALID", "changed" if G.redact(good) != good else "", None))
    leaky = json.dumps(dict(path="\\\\DESKTOP-888HMR5\\gpu engine(x)", err="C:\\Users\\addve\\a.ps1"))
    red = G.redact(leaky)
    res.append(("redact() strips escaped host and user path", "QUIET",
                "BUSY" if "DESKTOP-888HMR5" in red or "addve" in red else "QUIET", "", None))
    leaks = []
    for root, _, files in os.walk(out):
        for f in files:
            if f.startswith("gpu-"):
                body = open(os.path.join(root, f), encoding="utf-8").read()
                leaks += [f"{f}:{s}" for s in ("DESKTOP-888HMR5", "addve\\") if s in body]
    res.append(("raw retention is redacted", "QUIET", "BUSY" if leaks else "QUIET", "; ".join(leaks), None))
    return res


def main():
    global G
    ap = argparse.ArgumentParser()
    ap.add_argument("--impl", choices=("legacy", "adapter"), required=True)
    ap.add_argument("--module", default=os.path.join(os.path.dirname(HERE), "gpu_samples.py"))
    ap.add_argument("--out", help="new directory for adapter artifacts (raw retention, journals)")
    a = ap.parse_args()
    spec = importlib.util.spec_from_file_location("gpu_samples_under_test", a.module)
    G = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(G)
    print(f"# {check_cut()}; impl={a.impl}" + (f" module={os.path.basename(os.path.dirname(a.module))}/"
                                                f"{os.path.basename(a.module)}" if a.impl == "adapter" else ""))
    rows = []
    for name, model, own, expect, rawmut, csvkw, rd, *opt in SNAP:
        o = opt[0] if opt else {}
        gate, req = o.get("gate", "keel"), o.get("req", own is not None)
        if a.impl == "legacy":
            if csvkw is None or gate != "keel":
                got, why = "N/A", "not expressible in typeperf CSV / legacy has no such gate"
            else:
                got, why = legacy_verdict(to_csv(model, T0, **csvkw), own)
        else:
            r = eval_snap(to_json(model, T0, rawmut), T0 + dt.timedelta(seconds=rd), own, gate, req)
            got = r["verdict"]
            why = ("; ".join(r["reasons"]) if r["reasons"] else json.dumps(r["busy_evidence"][:2]) if r["busy_evidence"]
                   else f"engines={r.get('engines')} sum={r.get('external_sum')} peak={json.dumps(r.get('peak_external'))}"
                        f" own_present={r.get('own_present')} own_max={r.get('own_gpu_max')}")
        rows.append((f"snapshot[{gate}]: " + name, expect, got, why))
    for name, snaps, kw, expect in WIN:
        gate = kw.get("gate", "keel")
        if a.impl == "legacy":
            got, why = ("N/A", "legacy has no such gate") if gate != "keel" else legacy_window(snaps)
        else:
            r = G.replay(journal(snaps, **kw))
            got, why = r["verdict"], ("; ".join(r["reasons"]) or json.dumps(dict(
                peak=r.get("peak_external"), peak_sum=r.get("peak_external_sum"), coverage=r.get("coverage"))))
        rows.append((f"window[{gate}]: " + name, expect, got, why))
    if a.impl == "adapter":
        if not a.out or os.path.exists(a.out):
            ap.error("--out must name a new directory")
        os.makedirs(a.out)
        rows += [(n, e, g, w + (f" [raw kept: {os.path.basename(k)}]" if k else "")) for n, e, g, w, k in collector_cases(a.out)]
    fails, changed = 0, 0
    for i, (name, expect, got, why) in enumerate(rows):
        key = name.split(": ", 1)[1] if name.startswith(("window[", "snapshot[")) else name
        note = ""
        if key in SUPERSEDED:
            new, old = SUPERSEDED[key]
            assert old == expect, f"superseded table out of date for {name!r}: {old} != {expect}"
            expect, note, changed = new, f" [#84: expectation was {old}]", changed + 1
            rows[i] = (name, expect, got, why)
        if got == "N/A":
            status = "SKIP"
        else:
            ok = got == expect and (got == "QUIET" or why.strip())
            status = "PASS" if ok else "FAIL"
            fails += not ok
        print(f"{status}  {name:<58} expect={expect:<7} got={got:<7}{note} {why[:170]}".rstrip())
    print(f"# {changed} expectations superseded by lead/QA #84 (old values printed beside each)")
    n = sum(1 for r in rows if r[2] != "N/A")
    print(f"RESULT impl={a.impl} {n - fails}/{n} passed, {fails} failed, {len(rows) - n} not applicable")
    if a.impl == "adapter":
        with open(os.path.join(a.out, "results.json"), "w", encoding="utf-8") as f:
            json.dump([dict(case=r[0], expect=r[1], got=r[2], reason=r[3]) for r in rows], f, indent=1)
    return 1 if fails else 0


if __name__ == "__main__":
    sys.exit(main())
