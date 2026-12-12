#!/usr/bin/env python3
"""Automated red/green verification & negative-mutation test suite for
SM_SB_Kit_KeelShell_FloorPlate_Lite (docs/playtests/keel_tread_lite/).

Pure Python stdlib. Independently parses exported OBJ/MTL/SVG/PNG/JSON from disk.
"""
from __future__ import annotations

import json
import struct
import subprocess
import sys
import tempfile
import unittest
import xml.etree.ElementTree as ET
from pathlib import Path

SUITE_DIR = Path(__file__).resolve().parent
sys.path.insert(0, str(SUITE_DIR))

import keel_tread_lite_gen as gen  # noqa: E402


class TestKeelTreadLite(unittest.TestCase):
    @classmethod
    def setUpClass(cls) -> None:
        cls.repo_root = gen.find_repo_root(SUITE_DIR)
        cls.obj_path = SUITE_DIR / gen.OBJ_FILENAME
        cls.mtl_path = SUITE_DIR / gen.MTL_FILENAME
        cls.report_path = SUITE_DIR / gen.REPORT_FILENAME
        cls.svg_path = SUITE_DIR / gen.SVG_FILENAME
        cls.png_path = SUITE_DIR / gen.PNG_FILENAME
        cls.palette = json.loads((cls.repo_root / "Art/Export/palette.json").read_text(encoding="utf-8"))
        cls.fit_manifest = json.loads(
            (cls.repo_root / "docs/playtests/keel_deck_fit/keel_deck_fit_manifest.json").read_text(encoding="utf-8")
        )
        cls.obj_text = cls.obj_path.read_text(encoding="utf-8")
        cls.mtl_text = cls.mtl_path.read_text(encoding="utf-8")

    def _validate_mutated_obj(self, mutated_text: str, *, budget: int = gen.DEFAULT_TRI_BUDGET) -> tuple[bool, set[str], list[dict[str, str]]]:
        with tempfile.TemporaryDirectory() as td:
            td_p = Path(td)
            o = td_p / gen.OBJ_FILENAME
            m = td_p / gen.MTL_FILENAME
            o.write_text(mutated_text, encoding="utf-8", newline="\n")
            m.write_text(self.mtl_text, encoding="utf-8", newline="\n")
            ok, errs, _ = gen.validate_obj_mesh(
                o,
                mtl_path=m,
                palette=self.palette,
                fit_manifest=self.fit_manifest,
                tri_budget=budget,
            )
            return ok, {e["code"] for e in errs}, errs

    # -----------------------------------------------------------------------
    # GREEN CONTROLS (positive verification, determinism, FBX ground truth)
    # -----------------------------------------------------------------------
    def test_01_exported_obj_passes_all_invariants(self) -> None:
        ok, errs, metrics = gen.validate_obj_mesh(
            self.obj_path,
            mtl_path=self.mtl_path,
            palette=self.palette,
            fit_manifest=self.fit_manifest,
        )
        self.assertTrue(ok, f"Committed OBJ failed validation: {errs}")
        self.assertEqual(metrics["triangle_count"], 508)
        self.assertLessEqual(metrics["triangle_count"], 800)
        self.assertEqual(metrics["component_count"], 21)
        self.assertTrue(metrics["watertight_all_pieces"])
        self.assertTrue(metrics["outward_winding_all_pieces"])
        self.assertTrue(metrics["d2_symmetry_verified"])

    def test_02_exact_bounds_materials_normals_uvs(self) -> None:
        _, _, metrics = gen.validate_obj_mesh(
            self.obj_path,
            mtl_path=self.mtl_path,
            palette=self.palette,
            fit_manifest=self.fit_manifest,
        )
        self.assertEqual(metrics["bounds"]["x"], [-200.0, 200.0])
        self.assertEqual(metrics["bounds"]["y"], [-200.0, 200.0])
        self.assertEqual(metrics["bounds"]["z"], [-16.0, 0.8])
        self.assertEqual(
            metrics["tris_by_material"],
            {"M_ShellGrate": 12, "M_ShellHull": 176, "M_ShellSteel": 320},
        )
        self.assertGreater(metrics["min_triangle_area_cm2"], 0.01)
        self.assertGreater(metrics["min_uv_triangle_area"], 0.0)
        self.assertGreaterEqual(metrics["min_normal_alignment_dot"], 0.9999)

    def test_03_7x10_mirrored_fit_and_lift_clearance(self) -> None:
        _, _, metrics = gen.validate_obj_mesh(
            self.obj_path,
            mtl_path=self.mtl_path,
            palette=self.palette,
            fit_manifest=self.fit_manifest,
        )
        fit = metrics["fit_7x10"]
        self.assertEqual(fit["grid_per_slab"], [7, 10])
        self.assertEqual(fit["total_tiles"], 140)
        self.assertAlmostEqual(fit["scaled_slab_xy_cm"][0], 2600.0, places=2)
        self.assertAlmostEqual(fit["scaled_slab_xy_cm"][1], 4000.0, places=2)
        self.assertAlmostEqual(fit["world_base_top_z_cm"], 348.6, places=4)
        self.assertAlmostEqual(fit["world_plate_top_z_cm"], 350.6, places=4)
        self.assertAlmostEqual(fit["world_tread_top_z_cm"], 351.4, places=4)
        self.assertLessEqual(fit["height_above_collision_cm"], 1.4 + 1e-6)
        self.assertAlmostEqual(fit["portal_sill_clearance_cm"], 1.6, places=4)
        self.assertAlmostEqual(fit["portal_sillglow_clearance_cm"], 2.1, places=4)

    def test_04_fbx_7400_ground_truth_cost_comparison(self) -> None:
        fb_fbx = gen.parse_fbx_binary_mesh(self.repo_root / "Art/Export/MapKit/SM_H_FloorMetal.fbx")
        orig_fbx = gen.parse_fbx_binary_mesh(self.repo_root / "Art/Export/MapKit/SM_SB_Kit_KeelShell_FloorPlate.fbx")
        self.assertEqual(fb_fbx["triangle_count"], 188)
        self.assertEqual(orig_fbx["triangle_count"], 4172)
        self.assertEqual((orig_fbx["triangle_count"] - fb_fbx["triangle_count"]) * 140, 557760)
        report = json.loads(self.report_path.read_text(encoding="utf-8"))
        self.assertEqual(report["prototype"]["triangle_count"], 508)
        self.assertEqual(report["prototype"]["source_tris_140_tiles"], 71120)
        self.assertEqual(report["prototype"]["saved_vs_original_140_tiles"], 512960)
        self.assertEqual(report["prototype"]["delta_vs_fallback_140_tiles"], 44800)

    def test_05_deterministic_byte_identical_replay(self) -> None:
        with tempfile.TemporaryDirectory() as td1, tempfile.TemporaryDirectory() as td2:
            d1, d2 = Path(td1), Path(td2)
            gen.generate_all(self.repo_root, d1, verify=True)
            gen.generate_all(self.repo_root, d2, verify=True)
            for fname in (
                gen.OBJ_FILENAME,
                gen.MTL_FILENAME,
                gen.REPORT_FILENAME,
                gen.SVG_FILENAME,
                gen.PNG_FILENAME,
            ):
                h_committed = gen.sha256_file(SUITE_DIR / fname)
                h_r1 = gen.sha256_file(d1 / fname)
                h_r2 = gen.sha256_file(d2 / fname)
                self.assertEqual(h_r1, h_r2, f"Non-deterministic replay on {fname}")
                self.assertEqual(h_committed, h_r1, f"Committed {fname} differs from fresh generation")

    def test_06_svg_xml_well_formed_and_png_valid(self) -> None:
        root = ET.fromstring(self.svg_path.read_text(encoding="utf-8"))
        self.assertTrue(root.tag.endswith("svg"))
        raw = self.png_path.read_bytes()
        self.assertTrue(raw.startswith(b"\x89PNG\r\n\x1a\n"))
        w, h = struct.unpack(">II", raw[16:24])
        self.assertEqual((w, h), (1600, 1120))
        self.assertIn(b"IEND", raw[-16:])

    def test_07_cli_green_exit_zero(self) -> None:
        proc = subprocess.run(
            [sys.executable, str(SUITE_DIR / "keel_tread_lite_gen.py"), "--check-obj", str(self.obj_path)],
            capture_output=True,
            text=True,
            check=False,
        )
        self.assertEqual(proc.returncode, 0, proc.stdout + proc.stderr)
        self.assertIn("PASS SM_SB_Kit_KeelShell_FloorPlate_Lite.obj", proc.stdout)

    # -----------------------------------------------------------------------
    # RED CONTROLS (negative mutations MUST fail with specific error codes)
    # -----------------------------------------------------------------------
    def test_08_red_missing_tread_strip(self) -> None:
        lines = self.obj_text.splitlines()
        out = []
        skip = False
        for line in lines:
            if line.startswith("g "):
                skip = line.strip() == f"g {gen.MESH_NAME}_tread2_1"
            if not skip:
                out.append(line)
        ok, codes, _ = self._validate_mutated_obj("\n".join(out) + "\n")
        self.assertFalse(ok)
        self.assertIn("TREAD_COUNT", codes)
        self.assertIn("MISSING_TREAD", codes)
        self.assertIn("SYMMETRY", codes)

    def test_09_red_wrong_tread_height_exceeds_lift_budget(self) -> None:
        # Raise every Z=0.800000 vertex to Z=1.000000 (+1.6 cm above collision after +0.6 cm lift)
        mut = self.obj_text.replace(" 0.800000\n", " 1.000000\n")
        self.assertNotEqual(mut, self.obj_text)
        ok, codes, _ = self._validate_mutated_obj(mut)
        self.assertFalse(ok)
        self.assertIn("Z_BOUNDS", codes)
        self.assertIn("TREAD_HEIGHT_BUDGET", codes)

    def test_10_red_wrong_base_depth(self) -> None:
        mut = self.obj_text.replace(" -16.000000\n", " -14.000000\n")
        self.assertNotEqual(mut, self.obj_text)
        ok, codes, _ = self._validate_mutated_obj(mut)
        self.assertFalse(ok)
        self.assertIn("Z_BOUNDS", codes)
        self.assertIn("BASE_GEOMETRY", codes)

    def test_11_red_exceeds_triangle_budget(self) -> None:
        # Test both strict budget threshold (500 < 508) and an 808-tri mutated OBJ (> 800)
        ok_cap, codes_cap, _ = self._validate_mutated_obj(self.obj_text, budget=500)
        self.assertFalse(ok_cap)
        self.assertIn("TRI_BUDGET", codes_cap)

        face_lines = [l for l in self.obj_text.splitlines() if l.startswith("f ")]
        extra_300 = "\n".join(face_lines[:300])
        mut = self.obj_text + "\n" + extra_300 + "\n"
        ok_big, codes_big, _ = self._validate_mutated_obj(mut, budget=800)
        self.assertFalse(ok_big)
        self.assertIn("TRI_BUDGET", codes_big)

    def test_12_red_wrong_xy_footprint(self) -> None:
        mut = self.obj_text.replace("v 200.000000 ", "v 202.000000 ")
        self.assertNotEqual(mut, self.obj_text)
        ok, codes, _ = self._validate_mutated_obj(mut)
        self.assertFalse(ok)
        self.assertIn("XY_FOOTPRINT", codes)

    def test_13_red_inverted_winding_on_piece(self) -> None:
        lines = self.obj_text.splitlines()
        out = []
        in_p0 = False
        for line in lines:
            if line.startswith("g "):
                in_p0 = line.strip() == f"g {gen.MESH_NAME}_p0"
            if in_p0 and line.startswith("f "):
                parts = line.split()
                line = f"f {parts[1]} {parts[3]} {parts[2]}"
            out.append(line)
        ok, codes, _ = self._validate_mutated_obj("\n".join(out) + "\n")
        self.assertFalse(ok)
        self.assertIn("WINDING", codes)
        self.assertIn("INVALID_NORMAL", codes)

    def test_14_red_open_non_watertight_piece(self) -> None:
        lines = self.obj_text.splitlines()
        removed = False
        out = []
        for line in lines:
            if not removed and line.startswith("f "):
                removed = True
                continue
            out.append(line)
        ok, codes, _ = self._validate_mutated_obj("\n".join(out) + "\n")
        self.assertFalse(ok)
        self.assertIn("NOT_CLOSED", codes)

    def test_15_red_zero_area_degenerate_face(self) -> None:
        lines = self.obj_text.splitlines()
        done = False
        out = []
        for line in lines:
            if not done and line.startswith("f "):
                parts = line.split()
                line = f"f {parts[1]} {parts[1]} {parts[3]}"
                done = True
            out.append(line)
        ok, codes, _ = self._validate_mutated_obj("\n".join(out) + "\n")
        self.assertFalse(ok)
        self.assertIn("ZERO_AREA_FACE", codes)

    def test_16_red_non_finite_coordinate(self) -> None:
        mut = self.obj_text.replace("v -200.000000 -200.000000 -16.000000", "v nan -200.000000 -16.000000", 1)
        self.assertNotEqual(mut, self.obj_text)
        ok, codes, _ = self._validate_mutated_obj(mut)
        self.assertFalse(ok)
        self.assertIn("NON_FINITE", codes)

    def test_17_red_degenerate_uv(self) -> None:
        lines = self.obj_text.splitlines()
        done = False
        out = []
        for line in lines:
            if not done and line.startswith("f "):
                parts = line.split()
                fixed = []
                for tok in parts[1:]:
                    vi, _, ni = tok.split("/")
                    fixed.append(f"{vi}/1/{ni}")
                line = "f " + " ".join(fixed)
                done = True
            out.append(line)
        ok, codes, _ = self._validate_mutated_obj("\n".join(out) + "\n")
        self.assertFalse(ok)
        self.assertIn("INVALID_UV", codes)

    def test_18_red_collapsed_material_separation(self) -> None:
        mut = self.obj_text.replace("usemtl M_ShellSteel", "usemtl M_ShellHull")
        self.assertNotEqual(mut, self.obj_text)
        ok, codes, _ = self._validate_mutated_obj(mut)
        self.assertFalse(ok)
        self.assertIn("MATERIAL_SEPARATION", codes)

    def test_19_red_broken_d2_symmetry(self) -> None:
        # Shift one tread vertex block (+X, +Y, first tread at X in [25,175], Y in [33,39]) by +5 cm in X
        lines = self.obj_text.splitlines()
        out = []
        shifted = 0
        for line in lines:
            if line.startswith("v "):
                parts = line.split()
                x, y, z = float(parts[1]), float(parts[2]), float(parts[3])
                if 24.5 <= x <= 175.5 and 32.5 <= y <= 39.5 and z >= -1e-4:
                    line = f"v {x + 5.0:.6f} {y:.6f} {z:.6f}"
                    shifted += 1
            out.append(line)
        self.assertEqual(shifted, 12)
        ok, codes, _ = self._validate_mutated_obj("\n".join(out) + "\n")
        self.assertFalse(ok)
        self.assertIn("SYMMETRY", codes)
        self.assertIn("TREAD_GEOMETRY", codes)

    def test_20_red_missing_corner_chamfer(self) -> None:
        # Pull corner chamfer vertex (4, 26, -2) on (+1,+1) plate to unchamfered (4, 4, -2)
        mut = self.obj_text.replace("v 4.000000 26.000000 -2.000000", "v 4.000000 4.000000 -2.000000", 1)
        self.assertNotEqual(mut, self.obj_text)
        ok, codes, _ = self._validate_mutated_obj(mut)
        self.assertFalse(ok)
        self.assertIn("CHAMFER_GEOMETRY", codes)

    def test_21_red_cli_exits_nonzero_for_missing_strip_wrong_height_and_budget(self) -> None:
        with tempfile.TemporaryDirectory() as td:
            td_p = Path(td)
            (td_p / gen.MTL_FILENAME).write_text(self.mtl_text, encoding="utf-8", newline="\n")

            # (a) Missing strip
            lines = self.obj_text.splitlines()
            out, skip = [], False
            for line in lines:
                if line.startswith("g "):
                    skip = line.strip() == f"g {gen.MESH_NAME}_tread0_0"
                if not skip:
                    out.append(line)
            f_strip = td_p / "missing_strip.obj"
            f_strip.write_text("\n".join(out) + "\n", encoding="utf-8", newline="\n")
            p1 = subprocess.run(
                [sys.executable, str(SUITE_DIR / "keel_tread_lite_gen.py"), "--check-obj", str(f_strip)],
                capture_output=True, text=True, check=False,
            )
            self.assertEqual(p1.returncode, 1)
            self.assertIn("MISSING_TREAD", p1.stdout)

            # (b) Wrong height (+1.0 local -> +1.6 cm after lift)
            f_height = td_p / "wrong_height.obj"
            f_height.write_text(self.obj_text.replace(" 0.800000\n", " 1.000000\n"), encoding="utf-8", newline="\n")
            p2 = subprocess.run(
                [sys.executable, str(SUITE_DIR / "keel_tread_lite_gen.py"), "--check-obj", str(f_height)],
                capture_output=True, text=True, check=False,
            )
            self.assertEqual(p2.returncode, 1)
            self.assertIn("TREAD_HEIGHT_BUDGET", p2.stdout)

            # (c) Budget exceeded via --budget 500
            p3 = subprocess.run(
                [sys.executable, str(SUITE_DIR / "keel_tread_lite_gen.py"), "--check-obj", str(self.obj_path), "--budget", "500"],
                capture_output=True, text=True, check=False,
            )
            self.assertEqual(p3.returncode, 1)
            self.assertIn("TRI_BUDGET", p3.stdout)


if __name__ == "__main__":
    unittest.main(verbosity=2)
