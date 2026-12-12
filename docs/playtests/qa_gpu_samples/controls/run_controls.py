"""Discriminating controls: the same cases and expectations, judged by either
the legacy typeperf code (--impl legacy) or the adapter (--impl adapter).

A case passes only if the verdict matches AND, for INVALID/BUSY, the reason is
non-blank. Exit 0 = all pass, 1 = any fail. Offline: synthetic counters only,
fake collector processes, no Windows counters read, nothing outside --out written.

  python3 -I controls/run_controls.py --impl legacy
  python3 -I controls/run_controls.py --impl adapter --out <new-empty-dir>
"""
import argparse, datetime as dt, json, os, subprocess, sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path[:0] = [HERE, os.path.dirname(HERE)]
import gpu_samples as G  # noqa: E402
from legacy import check_cut, legacy_verdict  # noqa: E402

T0 = dt.datetime(2026, 12, 12, 12, 17, 22, 573625, tzinfo=dt.timezone.utc)
OWN, BUSY_PID = 33556, 20740
TYPES = ("3D", "Copy", "VideoDecode", "VideoEncode", "VideoProcessing", "Compute_0", "Compute_1", "Security",
         "Copy", "Copy", "Copy", "Copy", "Copy", "Copy", "Cuda", "Copy")


def base(npids=59, seed=0):
    """944 readings (59 PIDs x 16 engines), like the Keel #76 Get-Counter sample."""
    pids = [4, BUSY_PID, 13856, 10000, 12828, 28028, 38092, OWN] + [1000 + 52 * i + seed for i in range(npids - 8)]
    out = []
    for pid in pids[:npids]:
        for eng, typ in enumerate(TYPES):
            inst = f"pid_{pid}_luid_0x00000000_0x0000f0a1_phys_0_eng_{eng}_engtype_{typ}".lower()
            out.append([inst, f"{((pid * 7 + eng * 13) % 12) / 100:.6f}", 0])
    return out


def to_json(model, ts, raw=None):
    doc = dict(schema=G.SCHEMA, timestamp_utc=ts.strftime("%Y-%m-%dT%H:%M:%S.%f0Z"),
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


def setv(model, pid, typ, value=None, inst=None, status=None):
    for r in model:
        if r[0].startswith(f"pid_{pid}_") and r[0].endswith(f"engtype_{typ.lower()}"):
            if value is not None: r[1] = value
            if inst is not None: r[0] = inst
            if status is not None: r[2] = status
            return model
    raise KeyError((pid, typ))


def busy(model=None, v="87.5"):
    return setv(model or base(), BUSY_PID, "3D", v)


def mut_doc(**kw):
    def f(doc):
        for k, v in kw.items():
            if v is DEL: doc.pop(k)
            else: doc[k] = v(doc) if callable(v) else v
        return json.dumps(doc)
    return f


DEL = object()


def bad_key(m):
    i = next(r for r in m if r[0].startswith(f"pid_{BUSY_PID}_") and r[0].endswith("_3d"))
    return setv(m, BUSY_PID, "3D", inst=i[0].replace("pid_", "pid-"))


# (name, model, own_pid, expect, json_raw_mutator, csv_kwargs, received_offset_s)
SNAP = [
    ("normal 944 readings, quiet", base(), OWN, "QUIET", None, {}, 0.4),
    ("boundary external 10.0 (limit is >10)", busy(v="10.000000"), OWN, "QUIET", None, {}, 0.4),
    ("external 10.000001 just above limit", busy(v="10.000001"), OWN, "BUSY", None, {}, 0.4),
    ("busy external 87.5", busy(), OWN, "BUSY", None, {}, 0.4),
    ("owned PID 95% excluded", setv(base(), OWN, "3D", "95.0"), OWN, "QUIET", None, {}, 0.4),
    ("PID prefix: own 3355 vs busy 33556", setv(base(), OWN, "3D", "95.0"), 3355, "BUSY", None, {}, 0.4),
    ("PID prefix: own 335560 vs busy 33556", setv(base(), OWN, "3D", "95.0"), 335560, "BUSY", None, {}, 0.4),
    ("no verified owner -> owned load counts", setv(base(), OWN, "3D", "95.0"), None, "BUSY", None, {}, 0.4),
    ("short row (last value missing)", busy(), OWN, "INVALID",
     mut_doc(readings=lambda d: d["readings"][:-1]), dict(short=True), 0.4),
    ("missing value row / empty readings", base(), OWN, "INVALID",
     mut_doc(readings=[], count=0), dict(header_only=True), 0.4),
    ("NaN hides busy external", busy(v="NaN"), OWN, "INVALID", None, {}, 0.4),
    ("unknown counter key hides busy external", bad_key(busy()), OWN, "INVALID", None, {}, 0.4),
    ("negative value", setv(base(), BUSY_PID, "Copy", "-5.0"), OWN, "INVALID", None, {}, 0.4),
    ("infinite value", setv(base(), BUSY_PID, "Copy", "Infinity"), OWN, "INVALID", None, {}, 0.4),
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
    ("bare JSON NaN token", base(), OWN, "INVALID", lambda d: json.dumps(d).replace('"0.000000"', "NaN", 1), None, 0.4),
    ("wrong counter path for instance", base(), OWN, "INVALID",
     mut_doc(readings=lambda d: [dict(d["readings"][0], path=d["readings"][0]["path"].replace(
         "utilization percentage", "running time"))] + d["readings"][1:]), None, 0.4),
    ("truncated JSON text", base(), OWN, "INVALID", lambda d: json.dumps(d)[:5000], None, 0.4),
    ("non-JSON collector chatter", base(), OWN, "INVALID", lambda d: "Exiting, please wait...", None, 0.4),
    ("leading-zero PID key", setv(base(), BUSY_PID, "Copy", inst="pid_020740_luid_0x00000000_0x0000f0a1"
                                  "_phys_0_eng_1_engtype_copy"), OWN, "INVALID", None, {}, 0.4),
]


def window(snaps, own=OWN, start=-1.0, end=None):
    """snaps: list of (offset_s, model, received_delta_s). Returns journal lines."""
    lines = [json.dumps(dict(kind="start", utc=(T0 + dt.timedelta(seconds=start)).isoformat()))]
    for off, model, rd, *rest in snaps:
        ts = T0 + dt.timedelta(seconds=off)
        lines.append(json.dumps(dict(kind="sample", received_utc=(ts + dt.timedelta(seconds=rd)).isoformat(),
                                     own_pid=own, own_alive=True, collector_error=None,
                                     raw=to_json(model, ts, rest[0] if rest else None))))
    last = snaps[-1][0] if snaps else 0
    lines.append(json.dumps(dict(kind="end", utc=(T0 + dt.timedelta(seconds=end if end is not None else last + 4)).isoformat())))
    return lines


SHORT = mut_doc(readings=lambda d: d["readings"][:-1])  # count stays 944, 943 readings sent
B1, B2, B3 = base(57, 1), base(59, 2), base(59, 3)[:-16] + base(61, 9)[-48:]  # 912, 944, 976 readings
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
]


def legacy_window(snaps):
    vs = [legacy_verdict(to_csv(s[1], T0, **(s[4] if len(s) > 4 else {})), OWN) for s in snaps]
    for want in ("BLANK", "INVALID", "BUSY"):
        hit = [v for v in vs if v[0] == want]
        if hit:
            return hit[0]
    return ("QUIET", "") if vs else ("BLANK", "no samples, no check")


def collector_cases(out):
    fake = os.path.join(HERE, "fake_powershell.py")
    res = []
    for mode, expect in (("ok", "QUIET"), ("busy", "BUSY"), ("nan", "INVALID"), ("stale", "INVALID"),
                         ("garbage", "INVALID"), ("exit1", "INVALID"), ("sleep", "INVALID")):
        os.environ["FAKE_PS_MODE"] = mode
        mon = G.Monitor(raw_dir=os.path.join(out, "raw"))
        r = mon.sample(argv=[sys.executable, "-I", fake], timeout_s=3.0)
        why = "; ".join(r["reasons"]) or json.dumps(r["busy_evidence"][:1])
        res.append((f"collector process: {mode}", expect, r["verdict"], why[:150], r.get("raw_kept")))
    # Owned-PID exclusion needs a live Popen: excluded while running, counted once it exits.
    child = subprocess.Popen([sys.executable, "-I", "-c", "import time; time.sleep(30)"])
    try:
        owned = G.OwnedChild(child)
        os.environ.update(FAKE_PS_MODE="ownbusy", FAKE_PS_OWN=str(child.pid))
        r = G.Monitor().sample(owned, argv=[sys.executable, "-I", fake], timeout_s=3.0)
        res.append(("owned Popen running: its 95% excluded", "QUIET", r["verdict"],
                    f"own_pid={r['own_pid']} own_max={r['own_gpu_max']}", None))
        child.kill(); child.wait(10)
        r = G.Monitor().sample(owned, argv=[sys.executable, "-I", fake], timeout_s=3.0)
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
    # CLI end to end: bounded watch through the fake collector, journal, then offline replay.
    cli = os.path.join(os.path.dirname(HERE), "gpu_samples.py")
    for mode, expect in (("ok", "QUIET"), ("busy", "BUSY"), ("nan", "INVALID")):
        os.environ["FAKE_PS_MODE"] = mode
        jr = os.path.join(out, f"watch-{mode}.jsonl")
        w = subprocess.run([sys.executable, "-I", cli, "watch", "--samples", "3", "--interval", "0.2", "--timeout", "3",
                            "--powershell", fake, "--journal", jr], capture_output=True, text=True, timeout=60)
        r = subprocess.run([sys.executable, "-I", cli, "replay", jr, "--raw-dir", os.path.join(out, "replay-raw")],
                           capture_output=True, text=True, timeout=60)
        code = {0: "QUIET", 2: "INVALID", 3: "BUSY"}
        got = code.get(w.returncode, f"exit{w.returncode}") if w.returncode == r.returncode else "MISMATCH"
        res.append((f"CLI watch x3 + replay: {mode}", expect, got,
                    f"watch exit={w.returncode} replay exit={r.returncode} "
                    f"cov={json.dumps(json.loads(r.stdout).get('coverage'))[:110]}", None))
    import base64
    argv = G.powershell_argv("powershell.exe")
    dec = base64.b64decode(argv[-1]).decode("utf-16-le")
    res.append(("collector argv: -EncodedCommand round-trips script", "QUIET",
                "QUIET" if argv[-2] == "-EncodedCommand" and dec == G.PS_SCRIPT and "Get-Counter" in dec else "INVALID",
                f"argv={argv[:-1]} script_sha256={__import__('hashlib').sha256(dec.encode()).hexdigest()[:16]}", None))
    good = to_json(base(), T0)
    res.append(("redact() leaves a valid 944-reading snapshot byte-identical", "QUIET",
                "QUIET" if G.redact(good) == good else "INVALID", "changed" if G.redact(good) != good else "", None))
    leaky = json.dumps(dict(path="\\\\DESKTOP-888HMR5\\gpu engine(x)", err="C:\\Users\\addve\\a.ps1"))
    red = G.redact(leaky)
    res.append(("redact() strips escaped host and user path", "QUIET",
                "BUSY" if "DESKTOP-888HMR5" in red or "addve" in red else "QUIET", red if "<host>" not in red else "", None))
    # Retained raw files must exist for every non-quiet sample and carry no host/user names.
    leaks = []
    for root, _, files in os.walk(out):
        for f in files:
            if f.startswith("gpu-"):
                body = open(os.path.join(root, f), encoding="utf-8").read()
                leaks += [f"{f}:{s}" for s in ("DESKTOP-888HMR5", "addve\\") if s in body]
    res.append(("raw retention is redacted", "QUIET", "BUSY" if leaks else "QUIET", "; ".join(leaks), None))
    return res


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--impl", choices=("legacy", "adapter"), required=True)
    ap.add_argument("--out", help="new directory for adapter artifacts (raw retention, journals)")
    a = ap.parse_args()
    print(f"# {check_cut()}; impl={a.impl}")
    rows = []
    for name, model, own, expect, rawmut, csvkw, rd in SNAP:
        if a.impl == "legacy":
            if csvkw is None:
                got, why = "N/A", "not expressible in typeperf CSV"
            else:
                got, why = legacy_verdict(to_csv(model, T0, **csvkw), own)
        else:
            r = G.evaluate_snapshot(to_json(model, T0, rawmut), T0 + dt.timedelta(seconds=rd), own)
            got = r["verdict"]
            why = ("; ".join(r["reasons"]) if r["reasons"] else json.dumps(r["busy_evidence"][:2]) if r["busy_evidence"]
                   else f"engines={r['engines']} peak={json.dumps(r['peak_external'])} own_max={r['own_gpu_max']}")
        rows.append(("snapshot: " + name, expect, got, why))
    for name, snaps, kw, expect in WIN:
        if a.impl == "legacy":
            got, why = legacy_window(snaps)
        else:
            r = G.replay(window(snaps, **kw))
            got, why = r["verdict"], ("; ".join(r["reasons"]) or json.dumps(dict(peak=r.get("peak_external"),
                                                                                coverage=r.get("coverage"))))
        rows.append(("window: " + name, expect, got, why))
    if a.impl == "adapter":
        if not a.out or os.path.exists(a.out):
            ap.error("--out must name a new directory")
        os.makedirs(a.out)
        rows += [(n, e, g, w + (f" [raw kept: {os.path.basename(k)}]" if k else "")) for n, e, g, w, k in collector_cases(a.out)]
    fails = 0
    for name, expect, got, why in rows:
        if got == "N/A":
            status = "SKIP"
        else:
            ok = got == expect and (got == "QUIET" or why.strip())
            status = "PASS" if ok else "FAIL"
            fails += not ok
        print(f"{status}  {name:<52} expect={expect:<7} got={got:<7} {why[:160]}")
    n = sum(1 for r in rows if r[2] != "N/A")
    print(f"RESULT impl={a.impl} {n - fails}/{n} passed, {fails} failed, {len(rows) - n} not applicable")
    if a.impl == "adapter":
        with open(os.path.join(a.out, "results.json"), "w", encoding="utf-8") as f:
            json.dump([dict(case=r[0], expect=r[1], got=r[2], reason=r[3]) for r in rows], f, indent=1)
    return 1 if fails else 0


if __name__ == "__main__":
    sys.exit(main())
