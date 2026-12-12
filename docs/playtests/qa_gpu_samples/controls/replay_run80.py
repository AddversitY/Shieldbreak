"""Read-only parser replay of real Grip run80 Get-Counter rows (lead #80 repro).

  python3 -I -B controls/replay_run80.py <run80-archive-dir>

Reads <dir>/events.txt and <dir>/*.gpu.jsonl only, and writes nothing. Each stream
row {epoch, samples:[{name,status,value}]} becomes one adapter snapshot. The
instance is the name, the path is the matching counter path, the value is
repr(value), and the timestamp, collection and receipt times are all the epoch.
This is a parser test only: it does not check the collector or Windows.
For each arm it checks three things:
  * the first post-launch row with the verified owned PID is not QUIET
  * a fresh Monitor holding only that row, finished over [t+1 s, t+11 s], is INVALID
  * the full window [launch, exit] is not QUIET under either gate with require_owner=True
Exit 0 if all expectations hold, 1 otherwise.
"""
import datetime as dt, glob, hashlib, json, os, re, sys

sys.path.insert(0, os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
import gpu_samples as G  # noqa: E402


def snap(row):
    t = dt.datetime.fromtimestamp(row["epoch"], dt.timezone.utc)
    iso = t.strftime("%Y-%m-%dT%H:%M:%S.%f0Z")
    rd = [dict(path=f"\\gpu engine({s['name']})\\utilization percentage", instance=s["name"], value=repr(s["value"]),
               status=s["status"]) for s in row["samples"]]
    return t, json.dumps(dict(schema=G.SCHEMA, timestamp_utc=iso, collected_utc=iso, count=len(rd), readings=rd))


def main(d):
    events = open(os.path.join(d, "events.txt"), encoding="utf-8", errors="replace").read()
    fails = 0
    for path in sorted(glob.glob(os.path.join(d, "*.gpu.jsonl"))):
        tag = os.path.basename(path)[:-len(".gpu.jsonl")]
        data = open(path, "rb").read()
        m = re.search(r"^(\S+) " + re.escape(tag) + r" Unreal child PID=(\d+)", events, re.M)
        x = re.search(r"^(\S+) " + re.escape(tag) + r" exit=", events, re.M)
        launch, pid = dt.datetime.fromisoformat(m[1]).astimezone(dt.timezone.utc), int(m[2])
        end = dt.datetime.fromisoformat(x[1]).astimezone(dt.timezone.utc)
        rows = [json.loads(l) for l in data.decode("utf-8").splitlines() if l.endswith("}")]
        snaps = [snap(r) for r in rows]
        names = {frozenset(s["name"] for s in r["samples"]) for r in rows}
        post = [(t, raw) for t, raw in snaps if launch <= t <= end]
        print(f"{tag}: sha256 {hashlib.sha256(data).hexdigest()[:16]} rows={len(rows)} distinct_name_sets={len(names)} "
              f"owned_pid={pid} rows_with_pid={sum(any(s['name'].startswith(f'pid_{pid}_') for s in r['samples']) for r in rows)} "
              f"launch={launch.isoformat()} exit={end.isoformat()} rows_in_window={len(post)}")
        checks = []
        if post:
            t, raw = post[0]
            r = G.Monitor(gate="grip", require_owner=True).add(raw, t, pid)
            checks.append(("first post-launch row, owner verified", r["verdict"] != G.QUIET, r["verdict"], r["reasons"][:1]))
            mon = G.Monitor(gate="grip", require_owner=True)
            mon.add(raw, t, pid)
            w = mon.finish(t + dt.timedelta(seconds=1), t + dt.timedelta(seconds=11))
            checks.append(("that row alone, finish(t+1, t+11)", w["verdict"] == G.INVALID, w["verdict"], w["reasons"][-1:]))
        else:
            checks.append(("rows inside [launch, exit]", False, "none", []))
        for gate in ("grip", "keel"):
            mon = G.Monitor(gate=gate, require_owner=True)
            for t, raw in snaps:
                if launch <= t <= end:
                    mon.add(raw, t, pid)
            w = mon.finish(launch, end)
            checks.append((f"full window [launch, exit] gate={gate}", w["verdict"] != G.QUIET, w["verdict"],
                           [w["reasons"][-1] if w["reasons"] else "", f"busy_count={w['busy_count']}",
                            f"peak={w['peak_external']}", f"peak_sum={w['peak_external_sum']}",
                            f"coverage={w['coverage']}"]))
        for name, ok, got, detail in checks:
            fails += not ok
            print(f"  {'PASS' if ok else 'FAIL'}  {name}: {got} {json.dumps(detail)[:600]}")
    print(f"RESULT {'PASS' if not fails else 'FAIL'} ({fails} failed)")
    return 1 if fails else 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1]))
