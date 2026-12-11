#!/usr/bin/env python3
"""Validate a -SBViewCapture run (self-test report + CSV profile) and compare two of them.

Standard library only, so it runs under WSL python3, Windows python, or Unreal's bundled
Engine/Binaries/ThirdParty/Python3/Win64/python.exe.

  validate_view_capture.py check --report SelfTest-ViewCapture.txt --csv ViewCapture_*.csv
        [--view 11_hero_breach] [--from=X/Y/Z --at=X/Y/Z] [--bots 0] [--frames 9000] [--warmup 30]
        [--map keel] [--product-sha SHA] [--instrumentation-sha SHA] [--json out.json]
  validate_view_capture.py compare base.json candidate.json

`check` exits 1 on any wrong, fallback or unproven camera, bot count, frame count or sampled
interval, and on missing camera metadata. `compare` exits 1 unless both runs used the same
method (instrumentation, view, transform, bots, frames, warmup, settings, machine).
"""

import argparse
import csv
import json
import math
import os
import re
import sys

INSTRUMENTATION = "sb-viewcapture-1"
# Pins as written in ShieldbreakSelfTest.cpp BuildShotSteps (From, LookAt). View 11 is identical in
# c6e00098 (base) and c19d1828 (candidate).
KNOWN_VIEWS = {
    "11_hero_breach": ((-700.0, 2500.0, 820.0), (1200.0, 3600.0, 1050.0)),
}
LOC_TOL_CM = 0.01
ROT_TOL_DEG = 0.001
# Rows at the very start/end of the capture whose custom stats may land outside the CSV frame.
EDGE_ROWS = 1
# Extra game-thread frames tolerated around the capture flag flip (not yet calibrated on the desktop).
FRAME_SLACK = 1
# FrameTime summed over the CSV against the game-thread wall interval in the report.
INTERVAL_TOL = 0.05
# Fields that must agree between base and candidate for a like-for-like comparison.
METHOD_KEYS = [
    "instrumentation", "instrumentation_sha", "map", "view", "loc", "rot", "fov", "bots", "frames", "warmup",
    "maxfps", "vsync", "screenpercentage", "cleanshots", "resx", "resy", "rhiname", "gpu", "gpudriver", "cpu",
    "deviceprofile", "config", "buildversion",
]
REQUIRED_CHECKS = [
    "View capture: named view exists (no fallback)",
    "View capture: pin given (-SBViewFrom/-SBViewAt)",
    "View capture: view table transform equals the pin",
    "View capture: CSV profiler is compiled in",
    "View capture: warmup held the pinned view",
    "View capture: every captured frame held the pinned view",
    "View capture: bot controllers stayed at the requested count",
    "View capture: CSV file written",
    "The camera never sits inside a character or draws the viewer's own body",
]


class Result:
    def __init__(self):
        self.errors = []
        self.notes = []

    def fail(self, msg):
        self.errors.append(msg)

    def note(self, msg):
        self.notes.append(msg)


def triple(text):
    parts = text.split("/")
    if len(parts) != 3:
        raise ValueError("expected X/Y/Z, got %r" % text)
    return tuple(float(p) for p in parts)


def rotation_of(from_, at):
    """FVector::Rotation() of (At - From): pitch, yaw, roll in degrees."""
    dx, dy, dz = (at[i] - from_[i] for i in range(3))
    yaw = math.degrees(math.atan2(dy, dx))
    pitch = math.degrees(math.atan2(dz, math.hypot(dx, dy)))
    return (pitch, yaw, 0.0)


def near_frames(value, frames):
    """Game-thread frame counts may include the frame on which the CSV flag flips; the CSV row count is exact."""
    try:
        return frames <= int(value) <= frames + FRAME_SLACK
    except (TypeError, ValueError):
        return False


def angle_diff(a, b):
    d = (a - b) % 360.0
    return min(d, 360.0 - d)


def close3(a, b, tol, angles=False):
    if angles:
        return all(angle_diff(x, y) <= tol for x, y in zip(a, b))
    return all(abs(x - y) <= tol for x, y in zip(a, b))


def fmt3(v):
    return "/".join("%.4f" % x for x in v)


def percentile(sorted_vals, q):
    """Linear interpolation between closest ranks (numpy's default)."""
    if not sorted_vals:
        return float("nan")
    pos = (len(sorted_vals) - 1) * q
    lo = math.floor(pos)
    hi = math.ceil(pos)
    return sorted_vals[lo] + (sorted_vals[hi] - sorted_vals[lo]) * (pos - lo)


# ---------------------------------------------------------------- report

INFO_RE = re.compile(r"^INFO\s+viewcapture\s+(.*)$")
CHECK_RE = re.compile(r"^(PASS|FAIL)\s+(.*?)(?:\s+--\s+(.*))?$")


def kv(text):
    out = {}
    for m in re.finditer(r"(\w+)=(\S+)", text):
        out[m.group(1)] = m.group(2)
    return out


def parse_report(path):
    info = {}
    checks = []
    with open(path, encoding="utf-8-sig", errors="replace") as f:
        for raw in f:
            line = raw.rstrip("\r\n")
            m = INFO_RE.match(line)
            if m:
                body = m.group(1)
                key = body.split(" ", 1)[0].split("=", 1)[0]
                if body.startswith("bots at capture start"):
                    key = "bots_start"
                elif body.startswith("bots during capture"):
                    key = "bots_during"
                # A trailing free-text field (a path or a reason) runs to the end of the line.
                tail = re.search(r"\s(file|first)=(.*)$", body)
                fields = kv(body[:tail.start()] if tail else body)
                if tail:
                    fields[tail.group(1)] = tail.group(2).strip()
                info.setdefault(key, {}).update(fields)
                continue
            m = CHECK_RE.match(line)
            if m:
                checks.append((m.group(1), m.group(2).strip(), (m.group(3) or "").strip()))
    return info, checks


# ---------------------------------------------------------------- csv

def parse_csv(path):
    with open(path, newline="", encoding="utf-8-sig", errors="replace") as f:
        rows = list(csv.reader(f))
    if not rows:
        raise ValueError("empty CSV")
    meta = {}
    if rows[-1] and rows[-1][0].startswith("["):
        cells = rows.pop()
        for i in range(0, len(cells) - 1, 2):
            if cells[i].startswith("[") and cells[i].endswith("]"):
                meta[cells[i][1:-1].lower()] = cells[i + 1]
    header = rows[0]
    data = rows[1:]
    if meta.get("hasheaderrowatend") == "1" and data:
        header = data.pop()
    return header, data, meta


def column(header, data, name):
    if name not in header:
        return None
    i = header.index(name)
    out = []
    for row in data:
        cell = row[i].strip() if i < len(row) else ""
        out.append(float(cell) if cell else None)
    return out


# ---------------------------------------------------------------- check

def check_run(args):
    r = Result()
    view = args.view
    if args.from_ and args.at:
        from_, at = triple(args.from_), triple(args.at)
    elif view in KNOWN_VIEWS:
        from_, at = KNOWN_VIEWS[view]
    else:
        r.fail("no pin for view %s: pass --from and --at" % view)
        return r, {}
    rot = rotation_of(from_, at)
    summary = {"view": view, "loc": fmt3(from_), "rot": fmt3(rot), "bots": args.bots, "frames": args.frames,
               "warmup": args.warmup, "map": args.map, "product_sha": args.product_sha,
               "instrumentation_sha": args.instrumentation_sha}

    # --- report
    if not os.path.isfile(args.report):
        r.fail("report missing: %s" % args.report)
        info, checks = {}, []
    else:
        info, checks = parse_report(args.report)
    head = info.get("instrumentation", {})
    if head.get("instrumentation") != INSTRUMENTATION:
        r.fail("report instrumentation %r, expected %r" % (head.get("instrumentation"), INSTRUMENTATION))
    summary["instrumentation"] = head.get("instrumentation")
    tag = info.get("tag", {})
    summary["tag"] = tag.get("tag")
    if tag.get("view") != view:
        r.fail("report view %r, expected %r (wrong camera)" % (tag.get("view"), view))
    if tag.get("map") != args.map:
        r.fail("report map %r, expected %r" % (tag.get("map"), args.map))
    pin = info.get("pin", {})
    try:
        if not (close3(triple(pin["from"]), from_, 1e-3) and close3(triple(pin["at"]), at, 1e-3)):
            r.fail("report pin from=%s at=%s, expected %s / %s (wrong camera)" % (pin.get("from"), pin.get("at"), fmt3(from_), fmt3(at)))
    except (KeyError, ValueError):
        r.fail("report has no camera pin line (missing camera metadata)")
    xf = info.get("transform", {})
    try:
        loc_seen, rot_seen = triple(xf["loc"]), triple(xf["rot"])
        if not close3(loc_seen, from_, LOC_TOL_CM):
            r.fail("camera location %s, expected %s (wrong camera)" % (fmt3(loc_seen), fmt3(from_)))
        if not close3(rot_seen, rot, ROT_TOL_DEG, angles=True):
            r.fail("camera rotation %s, expected %s (wrong camera)" % (fmt3(rot_seen), fmt3(rot)))
        summary["fov"] = xf.get("fov")
    except (KeyError, ValueError):
        r.fail("report has no camera transform line (missing camera metadata)")
    settings = info.get("settings", {})
    for k in ("maxfps", "vsync", "screenpercentage", "cleanshots"):
        summary[k] = settings.get(k)
    if not settings:
        r.fail("report has no settings line")
    plan = info.get("plan", {})
    if plan.get("bots") != str(args.bots):
        r.fail("planned bots %r, expected %d" % (plan.get("bots"), args.bots))
    if plan.get("frames") != str(args.frames):
        r.fail("planned frames %r, expected %d" % (plan.get("frames"), args.frames))
    try:
        if abs(float(plan.get("warmup")) - args.warmup) > 0.05:
            r.fail("planned warmup %s s, expected %.1f" % (plan.get("warmup"), args.warmup))
    except (TypeError, ValueError):
        r.fail("report has no warmup plan")
    warm = info.get("warmup", {})
    if warm.get("bad") != "0":
        r.fail("warmup frames off the pin: %r" % warm.get("bad"))
    bs = info.get("bots_start", {})
    if bs.get("controllers") != str(args.bots):
        r.fail("bot controllers at capture start %r, expected %d" % (bs.get("controllers"), args.bots))
    bd = info.get("bots_during", {})
    if bd.get("controllers") != "%d..%d" % (args.bots, args.bots):
        r.fail("bot controllers during capture %r, expected %d..%d" % (bd.get("controllers"), args.bots, args.bots))
    summary["bots_alive"] = bd.get("alive")
    cap = info.get("csv", {})
    if cap.get("requested") != str(args.frames) or not near_frames(cap.get("frames"), args.frames):
        r.fail("report CSV frames %r of requested %r, expected %d" % (cap.get("frames"), cap.get("requested"), args.frames))
    hold = info.get("hold", {})
    if hold.get("bad") != "0" or not near_frames(hold.get("frames"), args.frames):
        r.fail("hold: %r of %r captured frames off the pin; first %s (wrong/fallback camera)" % (hold.get("bad"), hold.get("frames"), hold.get("first")))
    report_seconds = None
    try:
        report_seconds = float(cap["seconds"])
        start, end = int(cap["startframe"]), int(cap["endframe"])
        summary["interval"] = {"startframe": start, "endframe": end, "seconds": report_seconds,
                               "gt_frames": int(cap["frames"])}
        if not near_frames(end - start, args.frames):
            r.fail("engine frame counter advanced %d during capture, expected %d" % (end - start, args.frames))
    except (KeyError, ValueError, TypeError):
        r.fail("report has no sampled interval (startframe/endframe/seconds)")
    if cap.get("file") and os.path.basename(cap["file"].replace("\\", "/")) != os.path.basename(args.csv):
        r.fail("report names CSV %s, given %s" % (cap["file"], args.csv))

    names = {name: (status, detail) for status, name, detail in checks}
    for req in REQUIRED_CHECKS:
        if req not in names:
            r.fail("report lacks check: %s" % req)
    for status, name, detail in checks:
        if status != "FAIL":
            continue
        if name.startswith("View capture") or name.startswith("The camera never"):
            r.fail("report FAIL: %s -- %s" % (name, detail))
        else:
            r.note("unrelated self-test FAIL (not the capture): %s -- %s" % (name, detail))

    # --- csv
    if not os.path.isfile(args.csv):
        r.fail("CSV missing: %s" % args.csv)
        return r, summary
    try:
        header, data, meta = parse_csv(args.csv)
    except (ValueError, csv.Error) as e:
        r.fail("CSV unreadable: %s" % e)
        return r, summary
    need = {"sbinstrumentation": INSTRUMENTATION, "sbview": view, "sbviewloc": None, "sbviewrot": None,
            "sbbots": str(args.bots), "sbframes": str(args.frames), "sbwarmupseconds": None}
    for key, want in need.items():
        if key not in meta:
            r.fail("CSV metadata lacks [%s] (missing camera metadata)" % key)
        elif want is not None and meta[key] != want:
            r.fail("CSV metadata [%s]=%r, expected %r" % (key, meta[key], want))
    try:
        if not close3(triple(meta["sbviewloc"]), from_, LOC_TOL_CM):
            r.fail("CSV camera location %s, expected %s (wrong camera)" % (meta["sbviewloc"], fmt3(from_)))
        if not close3(triple(meta["sbviewrot"]), rot, ROT_TOL_DEG, angles=True):
            r.fail("CSV camera rotation %s, expected %s (wrong camera)" % (meta["sbviewrot"], fmt3(rot)))
    except (KeyError, ValueError):
        pass  # already reported above
    cmd = meta.get("commandline", "")
    for flag in ("-SBViewCapture=%s" % view, "-SBCaptureBots=%d" % args.bots, "-SBCaptureFrames=%d" % args.frames):
        if flag not in cmd:
            r.fail("CSV command line lacks %s" % flag)
    for k in ("resx", "resy"):
        summary[k] = meta.get("systemresolution." + k)
    for k in ("rhiname", "gpu", "gpudriver", "cpu", "deviceprofile", "config", "buildversion", "targetframerate", "csvid"):
        summary[k] = meta.get(k)

    if len(data) != args.frames:
        r.fail("CSV has %d frames, expected %d" % (len(data), args.frames))
    n = len(data)

    def edge_ok(i):
        return i < EDGE_ROWS or i >= n - EDGE_ROWS

    hold_col = column(header, data, "SBViewHold")
    if hold_col is None:
        r.fail("CSV has no SBViewHold column (camera hold not proven)")
    else:
        zero = [i for i, v in enumerate(hold_col) if v is not None and v != 1]
        gaps = [i for i, v in enumerate(hold_col) if v is None]
        if zero:
            r.fail("CSV rows with the camera off the pin: %d (first row %d) (wrong/fallback camera)" % (len(zero), zero[0] + 1))
        inner = [i for i in gaps if not edge_ok(i)]
        if inner:
            r.fail("CSV rows without a hold sample: %d (first row %d)" % (len(inner), inner[0] + 1))
        summary["hold_rows"] = sum(1 for v in hold_col if v == 1)
        summary["hold_edge_gaps"] = len(gaps) - len(inner)
    err_col = column(header, data, "SBViewErrMm")
    if err_col is not None:
        vals = [v for v in err_col if v is not None]
        summary["max_view_err_mm"] = max(vals) if vals else None
    bots_col = column(header, data, "SBBotControllers")
    if bots_col is None:
        r.fail("CSV has no SBBotControllers column (bot count not proven)")
    else:
        wrong = [i for i, v in enumerate(bots_col) if v is not None and int(v) != args.bots]
        inner = [i for i, v in enumerate(bots_col) if v is None and not edge_ok(i)]
        if wrong:
            r.fail("CSV rows with %s bot controllers, expected %d" % (sorted({int(bots_col[i]) for i in wrong}), args.bots))
        if inner:
            r.fail("CSV rows without a bot sample: %d" % len(inner))
    alive_col = column(header, data, "SBBotsAlive")
    if alive_col is not None:
        vals = [int(v) for v in alive_col if v is not None]
        summary["bots_alive_csv"] = "%d..%d" % (min(vals), max(vals)) if vals else None

    events = column_raw(header, data, "EVENTS")
    if any("SBViewHoldBroken" in e for e in events):
        r.fail("CSV event SBViewHoldBroken present (wrong/fallback camera)")
    starts = [i for i, e in enumerate(events) if "SBViewHoldStart" in e]
    if not starts:
        r.fail("CSV lacks the SBViewHoldStart event")
    elif starts[0] > 2:
        r.fail("SBViewHoldStart event at row %d, expected in the first rows" % (starts[0] + 1))

    ft = column(header, data, "FrameTime")
    if ft is None or any(v is None for v in ft):
        r.fail("CSV FrameTime column missing or incomplete")
        return r, summary
    total_s = sum(ft) / 1000.0
    summary["csv_seconds"] = round(total_s, 3)
    if report_seconds:
        if abs(total_s - report_seconds) > INTERVAL_TOL * report_seconds:
            r.fail("CSV FrameTime sums to %.3f s, report interval %.3f s (sampled interval mismatch)" % (total_s, report_seconds))
    s = sorted(ft)
    stats = {"median_ms": percentile(s, 0.5), "p95_ms": percentile(s, 0.95), "p99_ms": percentile(s, 0.99),
             "mean_ms": sum(s) / len(s), "max_ms": s[-1]}
    stats["median_fps"] = 1000.0 / stats["median_ms"] if stats["median_ms"] > 0 else None
    for name in ("GameThreadTime", "RenderThreadTime", "GPUTime"):
        col = column(header, data, name)
        vals = sorted(v for v in (col or []) if v is not None)
        if vals:
            stats[name + "_median_ms"] = percentile(vals, 0.5)
    summary["stats"] = {k: (round(v, 4) if isinstance(v, float) else v) for k, v in stats.items()}
    return r, summary


def column_raw(header, data, name):
    if name not in header:
        return [""] * len(data)
    i = header.index(name)
    return [row[i] if i < len(row) else "" for row in data]


def compare(base_path, cand_path):
    with open(base_path) as f:
        base = json.load(f)
    with open(cand_path) as f:
        cand = json.load(f)
    errors = []
    for run, label in ((base, "base"), (cand, "candidate")):
        if not run.get("ok"):
            errors.append("%s run did not validate" % label)
    for k in METHOD_KEYS:
        if base.get(k) != cand.get(k):
            errors.append("method differs on %s: base %r, candidate %r" % (k, base.get(k), cand.get(k)))
    if base.get("product_sha") and base.get("product_sha") == cand.get("product_sha"):
        errors.append("base and candidate name the same product SHA")
    bs, cs = base.get("stats", {}), cand.get("stats", {})
    print("view %s  bots %s  frames %s  warmup %s" % (base.get("view"), base.get("bots"), base.get("frames"), base.get("warmup")))
    print("%-24s %12s %12s %10s" % ("", "base", "candidate", "delta"))
    for k in ("median_ms", "p95_ms", "p99_ms", "mean_ms", "max_ms", "median_fps",
              "GameThreadTime_median_ms", "RenderThreadTime_median_ms", "GPUTime_median_ms"):
        if k in bs and k in cs and bs[k] is not None and cs[k] is not None:
            print("%-24s %12.4f %12.4f %+10.4f" % (k, bs[k], cs[k], cs[k] - bs[k]))
    print("product base %s  candidate %s  instrumentation %s" % (base.get("product_sha"), cand.get("product_sha"), base.get("instrumentation_sha")))
    for e in errors:
        print("ERROR " + e)
    print("COMPARE " + ("OK" if not errors else "FAILED"))
    return 0 if not errors else 1


def main(argv=None):
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    sub = p.add_subparsers(dest="cmd", required=True)
    c = sub.add_parser("check")
    c.add_argument("--report", required=True)
    c.add_argument("--csv", required=True)
    c.add_argument("--view", default="11_hero_breach")
    # Pass as --from=X/Y/Z: Python <= 3.13 argparse reads "--from -700/..." as a missing value.
    c.add_argument("--from", dest="from_")
    c.add_argument("--at")
    c.add_argument("--bots", type=int, default=0)
    c.add_argument("--frames", type=int, default=9000)
    c.add_argument("--warmup", type=float, default=30.0)
    c.add_argument("--map", default="keel")
    c.add_argument("--product-sha", default=None)
    c.add_argument("--instrumentation-sha", default=None)
    c.add_argument("--json")
    k = sub.add_parser("compare")
    k.add_argument("base")
    k.add_argument("candidate")
    a = p.parse_args(argv)
    if a.cmd == "compare":
        return compare(a.base, a.candidate)
    r, summary = check_run(a)
    summary["ok"] = not r.errors
    summary["errors"] = r.errors
    for n in r.notes:
        print("NOTE  " + n)
    for e in r.errors:
        print("ERROR " + e)
    if "stats" in summary:
        st = summary["stats"]
        print("frames %s  median %.4f ms (%.2f FPS)  p99 %.4f ms  max %.4f ms  csv %.3f s" % (
            a.frames, st["median_ms"], st["median_fps"] or 0, st["p99_ms"], st["max_ms"], summary.get("csv_seconds", 0)))
    print("VIEW CAPTURE " + ("OK" if not r.errors else "FAILED"))
    if a.json:
        with open(a.json, "w") as f:
            json.dump(summary, f, indent=2, sort_keys=True)
    return 0 if not r.errors else 1


if __name__ == "__main__":
    sys.exit(main())
