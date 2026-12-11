#!/usr/bin/env python3
"""Offline tests for Tools/validate_view_capture.py (no Unreal). Synthetic report/CSV pairs in the formats the
-SBViewCapture instrumentation writes, plus the wrong/missing/fallback camera cases it must reject.

Run: python3 -I Tools/tests/test_validate_view_capture.py   (also works with Unreal's bundled python.exe)
"""

import contextlib
import io
import json
import os
import sys
import tempfile
import unittest

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.dirname(HERE))
import validate_view_capture as v  # noqa: E402

FRAMES = 200
FROM = (-700.0, 2500.0, 820.0)
AT = (1200.0, 3600.0, 1050.0)


def rot():
    return v.rotation_of(FROM, AT)


def make_report(path, csv_name, **over):
    o = dict(view="11_hero_breach", map="keel", loc="%.3f/%.3f/%.3f" % FROM,
             rot="%.4f/%.4f/%.4f" % rot(), bots=0, frames=FRAMES, warmup="30.0", seconds=FRAMES * 0.0068,
             gtframes=FRAMES, start=10000, hold_bad=0, controllers="0..0", warm_bad=0, start_ctrl=0,
             instrumentation=v.INSTRUMENTATION, extra_checks=[], drop=[])
    o.update(over)
    lines = [
        "Shieldbreak self-test, 2026.12.11-04.00.00",
        "-- View capture %s" % o["view"],
        "INFO  viewcapture instrumentation=%s" % o["instrumentation"],
        "INFO  viewcapture tag=c6e0009-base map=%s view=%s" % (o["map"], o["view"]),
        "PASS  View capture: named view exists (no fallback)  -- %s" % o["view"],
        "PASS  View capture: pin given (-SBViewFrom/-SBViewAt)  -- from x at y",
        "INFO  viewcapture pin from=%.3f/%.3f/%.3f at=%.3f/%.3f/%.3f loc=%s rot=%s" % (FROM + AT + (o["loc"], o["rot"])),
        "PASS  View capture: view table transform equals the pin  -- table",
        "PASS  View capture: CSV profiler is compiled in",
        "INFO  viewcapture transform loc=%s rot=%s fov=90.00" % (o["loc"], o["rot"]),
        "INFO  viewcapture settings maxfps=0 vsync=0 screenpercentage=100 cleanshots=1",
        "INFO  viewcapture plan bots=%d warmup=%s frames=%d" % (o["bots"], o["warmup"], o["frames"]),
        "INFO  screenshot keel_c6e0009-base_capture_11_hero_breach",
        "PASS  View capture: warmup held the pinned view  -- 4400 frames over 30.0 s",
        "INFO  viewcapture warmup seconds=30.00 frames=4400 bad=%d" % o["warm_bad"],
        "INFO  viewcapture bots at capture start requested=%d gamemode=%d controllers=%d alive=%d" % (o["bots"], o["bots"], o["start_ctrl"], o["start_ctrl"]),
        "INFO  viewcapture csv requested=%d frames=%d startframe=%d endframe=%d seconds=%.3f file=C:/Users/addve/Documents/ChatGPT/Shieldbreak-qa/Saved/Profiling/CSV/%s"
        % (o["frames"], o["gtframes"], o["start"], o["start"] + o["gtframes"], o["seconds"], csv_name),
        "INFO  viewcapture hold frames=%d bad=%d maxlocerrcm=0.0000 maxroterrdeg=0.00000 first=%s" % (o["gtframes"], o["hold_bad"], "none" if not o["hold_bad"] else "view target is ShieldbreakCharacter_3 (fallback camera) at 40.00 s, phase 2"),
        "INFO  viewcapture bots during capture controllers=%s alive=0..0" % o["controllers"],
        "%s  View capture: every captured frame held the pinned view  -- %d of %d frames off the pin" % ("PASS" if not o["hold_bad"] else "FAIL", o["hold_bad"], o["gtframes"]),
        "PASS  View capture: bot controllers stayed at the requested count  -- requested 0, saw 0..0",
        "PASS  View capture: CSV file written  -- %s" % csv_name,
        "PASS  The camera never sits inside a character or draws the viewer's own body  -- checked every frame",
    ] + o["extra_checks"] + ["RESULT 9 passed, 0 failed"]
    lines = [l for l in lines if not any(d in l for d in o["drop"])]
    with open(path, "w", newline="\r\n") as f:
        f.write("\n".join(lines) + "\n")


def make_csv(path, **over):
    o = dict(rows=FRAMES, frame_ms=6.8, hold=lambda i: 1, ctrl=lambda i: 0, events={0: "SBViewHoldStart 11_hero_breach##0.001"},
             meta_drop=[], meta_over={}, hold_col=True,
             cmd='"C:/x/Shieldbreak.uproject /Engine/Maps/Entry?Map=Keel?Mode=Slayer -game -SBSelfTest -SBShots -SBHeroShots '
                 '-SBViewCapture=11_hero_breach -SBViewFrom=-700/2500/820 -SBViewAt=1200/3600/1050 -SBCaptureBots=0 '
                 '-SBCaptureWarmup=30 -SBCaptureFrames=%d"' % FRAMES)
    o.update(over)
    cols = ["EVENTS", "FrameTime", "GameThreadTime", "RenderThreadTime", "GPUTime"]
    if o["hold_col"]:
        cols += ["SBViewHold", "SBViewErrMm"]
    cols += ["SBBotControllers", "SBBotsAlive"]
    out = [",".join(cols[:3])]  # the profiler's first header row is partial; the full one is at the end
    for i in range(o["rows"]):
        ft = o["frame_ms"] + (0.2 if i % 2 else -0.2)
        row = [o["events"].get(i, ""), "%.4f" % ft, "%.4f" % (ft * 0.5), "%.4f" % (ft * 0.6), "%.4f" % (ft * 0.9)]
        if o["hold_col"]:
            h = o["hold"](i)
            row += ["" if h is None else str(h), "0.000000"]
        c = o["ctrl"](i)
        row += ["" if c is None else str(c), "0"]
        out.append(",".join(row))
    out.append(",".join(cols))
    meta = {"HasHeaderRowAtEnd": "1", "platform": "Windows", "config": "Development",
            "buildversion": "++UE5+Release-5.8-CL-58902052", "cpu": "GenuineIntel|i9-9900K", "gpu": "NVIDIA GeForce RTX 2080 Ti",
            "gpudriver": "621.01", "rhiname": "D3D12", "deviceprofile": "WindowsEditor",
            "systemresolution.resx": "1280", "systemresolution.resy": "720",
            "sbinstrumentation": v.INSTRUMENTATION, "sbview": "11_hero_breach",
            "sbviewloc": "%.3f/%.3f/%.3f" % FROM, "sbviewrot": "%.4f/%.4f/%.4f" % rot(),
            "sbbots": "0", "sbwarmupseconds": "30.0", "sbframes": str(FRAMES), "commandline": o["cmd"]}
    meta.update(o["meta_over"])
    for k in o["meta_drop"]:
        meta.pop(k, None)
    out.append(",".join("[%s],%s" % kv for kv in meta.items()))
    with open(path, "w", newline="") as f:
        f.write("\n".join(out) + "\n")


class Case(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        self.csv_name = "ViewCapture_keel_c6e0009-base_11_hero_breach_20261211_040000.csv"
        self.csv = os.path.join(self.tmp.name, self.csv_name)
        self.report = os.path.join(self.tmp.name, "SelfTest-ViewCapture.txt")

    def tearDown(self):
        self.tmp.cleanup()

    def run_check(self, report=None, csv=None, extra=()):
        make_report(self.report, self.csv_name, **(report or {}))
        make_csv(self.csv, **(csv or {}))
        out = os.path.join(self.tmp.name, "out.json")
        buf = io.StringIO()
        with contextlib.redirect_stdout(buf):
            code = v.main(["check", "--report", self.report, "--csv", self.csv, "--frames", str(FRAMES), "--json", out] + list(extra))
        with open(out) as f:
            summary = json.load(f)
        return code, buf.getvalue(), summary

    def assertFails(self, needle, **kw):
        code, text, _ = self.run_check(**kw)
        self.assertEqual(code, 1, text)
        self.assertIn(needle, text)
        self.assertIn("VIEW CAPTURE FAILED", text)


class Good(Case):
    def test_good_run(self):
        code, text, s = self.run_check()
        self.assertEqual(code, 0, text)
        self.assertIn("VIEW CAPTURE OK", text)
        self.assertAlmostEqual(s["stats"]["median_ms"], 6.8, places=3)
        self.assertEqual(s["hold_rows"], FRAMES)
        self.assertEqual(s["loc"], "-700.0000/2500.0000/820.0000")
        self.assertAlmostEqual(s["csv_seconds"], FRAMES * 0.0068, places=3)

    def test_view11_rotation_matches_ue_math(self):
        p, y, r = rot()
        self.assertAlmostEqual(y, 30.0686, places=3)   # atan2(1100, 1900)
        self.assertAlmostEqual(p, 5.9806, places=3)    # atan2(230, hypot(1900, 1100))
        self.assertEqual(r, 0.0)

    def test_edge_row_gap_allowed(self):
        code, text, s = self.run_check(csv=dict(hold=lambda i: None if i == 0 else 1, ctrl=lambda i: None if i == FRAMES - 1 else 0))
        self.assertEqual(code, 0, text)
        self.assertEqual(s["hold_edge_gaps"], 1)

    def test_gt_frame_slack_of_one(self):
        code, text, _ = self.run_check(report=dict(gtframes=FRAMES + 1))
        self.assertEqual(code, 0, text)

    def test_unrelated_selftest_fail_is_a_note(self):
        code, text, _ = self.run_check(report=dict(extra_checks=["FAIL  Every combat sound bank is imported  -- missing x"]))
        self.assertEqual(code, 0, text)
        self.assertIn("NOTE  unrelated self-test FAIL", text)


class WrongCamera(Case):
    def test_wrong_transform_in_report(self):
        self.assertFails("camera location", report=dict(loc="-650.000/2500.000/820.000"))

    def test_wrong_rotation_in_report(self):
        self.assertFails("camera rotation", report=dict(rot="5.9733/31.0686/0.0000"))

    def test_fallback_view_name(self):
        self.assertFails("wrong camera", report=dict(view="3_spawn"))

    def test_wrong_csv_view_metadata(self):
        self.assertFails("[sbview]", csv=dict(meta_over={"sbview": "3_spawn"}))

    def test_wrong_csv_rotation_metadata(self):
        self.assertFails("CSV camera rotation", csv=dict(meta_over={"sbviewrot": "-5.0000/90.0000/0.0000"}))

    def test_wrong_pin_from_command_line(self):
        # The '=' form: Python <= 3.13 argparse reads a leading '-' value as an option.
        code, text, _ = self.run_check(extra=["--from=-2000/2300/250", "--at=0/2700/1250"])
        self.assertEqual(code, 1)
        self.assertIn("wrong camera", text)

    def test_fallback_mid_capture(self):
        self.assertFails("off the pin", csv=dict(hold=lambda i: 0 if 50 <= i < 60 else 1,
                                                 events={0: "SBViewHoldStart 11_hero_breach##0.001", 50: "SBViewHoldBroken view target is X##0.3"}))

    def test_fallback_reported_by_game(self):
        self.assertFails("wrong/fallback camera", report=dict(hold_bad=3))

    def test_warmup_break(self):
        self.assertFails("warmup frames off the pin", report=dict(warm_bad=2))

    def test_report_fail_line(self):
        self.assertFails("report FAIL: View capture: named view exists",
                         report=dict(extra_checks=["FAIL  View capture: named view exists (no fallback)  -- 11_hero_breach not among 0_corner"]))


class MissingMetadata(Case):
    def test_csv_without_camera_metadata(self):
        self.assertFails("missing camera metadata", csv=dict(meta_drop=["sbviewloc", "sbviewrot", "sbview"]))

    def test_csv_without_hold_column(self):
        self.assertFails("no SBViewHold column", csv=dict(hold_col=False))

    def test_report_without_transform_line(self):
        self.assertFails("missing camera metadata", report=dict(drop=["viewcapture transform", "viewcapture pin"]))

    def test_report_without_interval(self):
        self.assertFails("no sampled interval", report=dict(drop=["viewcapture csv"]))

    def test_inner_hold_gap(self):
        self.assertFails("without a hold sample", csv=dict(hold=lambda i: None if i == 100 else 1))

    def test_missing_hold_start_event(self):
        self.assertFails("SBViewHoldStart", csv=dict(events={}))

    def test_missing_files(self):
        make_report(self.report, self.csv_name)
        buf = io.StringIO()
        with contextlib.redirect_stdout(buf):
            code = v.main(["check", "--report", self.report, "--csv", self.csv + ".nope", "--frames", str(FRAMES)])
        self.assertEqual(code, 1)
        self.assertIn("CSV missing", buf.getvalue())

    def test_unknown_view_needs_pin(self):
        buf = io.StringIO()
        with contextlib.redirect_stdout(buf):
            code = v.main(["check", "--report", self.report, "--csv", self.csv, "--view", "12_hero_galleries"])
        self.assertEqual(code, 1)
        self.assertIn("no pin for view", buf.getvalue())


class CountsAndInterval(Case):
    def test_wrong_bot_count(self):
        self.assertFails("bot controllers", csv=dict(ctrl=lambda i: 3 if i > 20 else 0))

    def test_wrong_bot_plan(self):
        self.assertFails("planned bots", report=dict(bots=4, controllers="4..4", start_ctrl=4))

    def test_short_csv(self):
        self.assertFails("CSV has 199 frames", csv=dict(rows=FRAMES - 1))

    def test_interval_mismatch(self):
        self.assertFails("sampled interval mismatch", report=dict(seconds=FRAMES * 0.0068 * 2))

    def test_frame_counter_mismatch(self):
        self.assertFails("report CSV frames", report=dict(gtframes=FRAMES + 5))

    def test_command_line_mismatch(self):
        self.assertFails("CSV command line lacks -SBViewCapture=11_hero_breach", csv=dict(cmd='"-game -SBShots"'))

    def test_instrumentation_version(self):
        self.assertFails("instrumentation", report=dict(instrumentation="sb-viewcapture-0"))


class Compare(Case):
    def summary(self, name, sha, **csv):
        self.run_check(csv=csv)
        out = os.path.join(self.tmp.name, name)
        buf = io.StringIO()
        with contextlib.redirect_stdout(buf):
            v.main(["check", "--report", self.report, "--csv", self.csv, "--frames", str(FRAMES), "--json", out,
                    "--product-sha", sha, "--instrumentation-sha", "abc123"])
        return out

    def compare(self, a, b):
        buf = io.StringIO()
        with contextlib.redirect_stdout(buf):
            code = v.main(["compare", a, b])
        return code, buf.getvalue()

    def test_same_method(self):
        a = self.summary("a.json", "c6e0009")
        b = self.summary("b.json", "c19d182", frame_ms=7.0)
        code, text = self.compare(a, b)
        self.assertEqual(code, 0, text)
        self.assertIn("median_ms", text)
        self.assertIn("+0.2000", text)

    def test_method_differs(self):
        a = self.summary("a.json", "c6e0009")
        b = self.summary("b.json", "c19d182", meta_over={"gpudriver": "999.0"})
        code, text = self.compare(a, b)
        self.assertEqual(code, 1)
        self.assertIn("method differs on gpudriver", text)

    def test_same_product_sha(self):
        a = self.summary("a.json", "c6e0009")
        b = self.summary("b.json", "c6e0009")
        code, text = self.compare(a, b)
        self.assertEqual(code, 1)
        self.assertIn("same product SHA", text)

    def test_failed_run_cannot_compare(self):
        a = self.summary("a.json", "c6e0009")
        b = self.summary("b.json", "c19d182", meta_drop=["sbview"])
        code, text = self.compare(a, b)
        self.assertEqual(code, 1)
        self.assertIn("candidate run did not validate", text)


if __name__ == "__main__":
    unittest.main(verbosity=2)
