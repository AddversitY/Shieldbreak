#!/usr/bin/env -S python3 -I
"""Stand-in for powershell.exe in offline controls. Ignores PowerShell arguments.

Mode comes from FAKE_PS_MODE: ok, busy, sleep, exit1, garbage, nan, stale, ownbusy
(ownbusy: the PID in FAKE_PS_OWN runs a 3D engine at 95 percent).
Writes nothing; prints one snapshot shaped exactly like the real collector.

Chain modes (t_a46042a5) stand in for a HYPOTHETICAL interval-proving provider
(sb-gpu-sample/2) that keeps one counter query open: chain, chainbusy, chainown.
Each call reads and rewrites only the JSON state file named by FAKE_PS_STATE
(query id, seq, previous timestamp), so consecutive calls form one linked chain;
chainown puts FAKE_PS_OWN on a 3D engine at 95 percent. chainownexit/chainowndrop are
chainown where external PID 10000 leaves the counters from seq 4, with or without leaving
live_pids. No real collector in this
folder produces sb-gpu-sample/2 today.
"""
import datetime as dt, json, os, sys, time

mode = os.environ.get("FAKE_PS_MODE", "ok")
now = dt.datetime.now(dt.timezone.utc)
if mode == "sleep":
    time.sleep(30)
if mode == "exit1":
    sys.stderr.write("Get-Counter : The data in one of the performance counter samples is not valid.\n"
                     "At C:\\Users\\addve\\x.ps1:1 char:1 on \\\\DESKTOP-888HMR5\n")
    sys.exit(1)
if mode == "garbage":
    print("Exiting, please wait...")
    sys.exit(0)
ts = now - dt.timedelta(seconds=40 if mode == "stale" else 0)  # Get-Counter stamps the interval end
now += dt.timedelta(milliseconds=1)
read = []
for pid in (4, 20740, 33556, 10000):
    for eng, typ in enumerate(("3D", "Copy", "VideoDecode")):
        inst = f"pid_{pid}_luid_0x00000000_0x0000f0a1_phys_0_eng_{eng}_engtype_{typ}".lower()
        val = "0.05"
        if pid == 33556 and typ == "3D" and (mode == "ownbusy" or mode.startswith("chainown")):
            inst = inst.replace("pid_33556_", f"pid_{os.environ['FAKE_PS_OWN']}_")
            val = "95.0"
        if pid == 20740 and typ == "3D":
            val = {"busy": "57.25", "nan": "NaN", "chainbusy": "57.25"}.get(mode, "0.08")
        read.append(dict(path=f"\\gpu engine({inst})\\utilization percentage", instance=inst, value=val, status=0))
iso = lambda t: t.strftime("%Y-%m-%dT%H:%M:%S.%f0Z")
doc = dict(schema="sb-gpu-sample/1", timestamp_utc=iso(ts), collected_utc=iso(now), count=len(read), readings=read)
if mode.startswith("chain"):
    path = os.environ["FAKE_PS_STATE"]
    st = json.load(open(path)) if os.path.exists(path) else dict(query_id="fake-chain-0001", seq=0,
                                                                  prev=iso(ts - dt.timedelta(seconds=1)))
    live = {int(r["instance"].split("_")[1]) for r in read}
    if mode in ("chainownexit", "chainowndrop") and st["seq"] + 1 >= 4:
        # From seq 4 external PID 10000 leaves the counters. chainownexit: it also leaves live_pids
        # (proven exit). chainowndrop: it stays in live_pids (unknown churn).
        read = [r for r in read if not r["instance"].startswith("pid_10000_")]
        doc.update(count=len(read), readings=read)
        if mode == "chainownexit":
            live.discard(10000)
    doc.update(schema="sb-gpu-sample/2", interval_start_utc=st["prev"], query_id=st["query_id"], seq=st["seq"] + 1,
               live_pids=sorted(live))
    with open(path, "w") as f:
        json.dump(dict(query_id=st["query_id"], seq=st["seq"] + 1, prev=iso(ts)), f)
print(json.dumps(doc, separators=(",", ":")))
