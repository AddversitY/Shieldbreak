#!/usr/bin/env -S python3 -I
"""Stand-in for powershell.exe in offline controls. Ignores PowerShell arguments.

Mode comes from FAKE_PS_MODE: ok, busy, sleep, exit1, garbage, nan, stale, ownbusy
(ownbusy: the PID in FAKE_PS_OWN runs a 3D engine at 95 percent).
Writes nothing; prints one snapshot shaped exactly like the real collector.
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
        if pid == 33556 and typ == "3D" and mode == "ownbusy":
            inst = inst.replace("pid_33556_", f"pid_{os.environ['FAKE_PS_OWN']}_")
            val = "95.0"
        if pid == 20740 and typ == "3D":
            val = {"busy": "57.25", "nan": "NaN"}.get(mode, "0.08")
        read.append(dict(path=f"\\gpu engine({inst})\\utilization percentage", instance=inst, value=val, status=0))
print(json.dumps(dict(schema="sb-gpu-sample/1", timestamp_utc=ts.strftime("%Y-%m-%dT%H:%M:%S.%f0Z"),
                      collected_utc=now.strftime("%Y-%m-%dT%H:%M:%S.%f0Z"), count=len(read), readings=read),
                 separators=(",", ":")))
