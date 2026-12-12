#!/usr/bin/env python3
"""Executable verification and negative-mutation test suite for keel_deck_fit_oracle.py."""

from __future__ import annotations

import copy
import json
import math
import struct
import tempfile
import unittest
import xml.etree.ElementTree as ET
from pathlib import Path

import keel_deck_fit_oracle as oracle

HERE = Path(__file__).resolve().parent
REPO_ROOT = oracle.find_repo_root(HERE)
MANIFEST_PATH = HERE / "keel_deck_fit_manifest.json"
SVG_PATH = HERE / "keel_deck_fit_plan.svg"
PNG_PATH = HERE / "keel_deck_fit_plan.png"


class KeelDeckFitPositiveTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls) -> None:
        cls.manifest = json.loads(MANIFEST_PATH.read_text(encoding="utf-8"))

    def test_01_generated_manifest_passes_validator(self) -> None:
        ok, errs, warns = oracle.validate_manifest(self.manifest)
        self.assertTrue(ok, f"Unexpected validation errors: {errs}")
        self.assertEqual(errs, [])
        self.assertEqual(warns, [])

    def test_02_cladtop_yaw90_variant_also_passes_validator(self) -> None:
        m = copy.deepcopy(self.manifest)
        for t in m["tiles"]:
            t["transform"] = copy.deepcopy(t["transform_cladtop_yaw90"])
        ok, errs, warns = oracle.validate_manifest(m)
        self.assertTrue(ok, f"CladTop Yaw=90 variant should pass: {errs}")
        self.assertEqual(errs, [])
        self.assertEqual(warns, [])

    def test_03_repro_fallback_parity_exact_13_kinds_5686_instances(self) -> None:
        repro = self.manifest["provenance"]["repro_reference"]
        self.assertEqual(repro["fallback_kinds"], 13)
        self.assertEqual(repro["fallback_total_instances"], 5686)
        self.assertTrue(repro["repro_parity_verified"])
        self.assertEqual(repro["fallback_counts_by_piece"]["FloorMetal"], 225)
        self.assertEqual(
            self.manifest["budget_comparison"]["target_no_fab_replacement"]["remaining_floormetal_instances_map"],
            85,
        )

    def test_04_tread_height_and_portal_clearance_exact(self) -> None:
        zb = self.manifest["z_and_tread_budget"]
        self.assertAlmostEqual(zb["required_lift_cm"], 0.6, places=6)
        self.assertAlmostEqual(zb["resulting_world_z_cm"]["hull_plate_top"], 350.6, places=6)
        self.assertAlmostEqual(zb["resulting_world_z_cm"]["tread_strip_top"], 351.4, places=6)
        self.assertLessEqual(zb["max_tread_height_above_collision_cm"], 1.4 + 1e-9)
        self.assertTrue(zb["within_budget"])
        self.assertEqual(len(self.manifest["portal_interfaces"]), 8)
        for p in self.manifest["portal_interfaces"]:
            self.assertAlmostEqual(p["vertical_clearance_above_max_tread_cm"], 1.6, places=4)
            self.assertAlmostEqual(p["vertical_clearance_sillglow_above_max_tread_cm"], 2.1, places=4)

    def test_05_ramp_interfaces_and_upper_block_overlaps(self) -> None:
        self.assertEqual(len(self.manifest["ramp_interfaces"]), 10)
        ov = self.manifest["grid_fit"]["upper_block_overlaps"]
        self.assertEqual(ov["overlapped_tiles_per_slab"], 34)
        self.assertEqual(ov["center_inside_upper_block_z380_per_slab"], 4)
        self.assertEqual(ov["wholly_covered_tiles"], 0)
        self.assertFalse(ov["skip_tiles_allowed"])
        self.assertLess(ov["max_single_tile_covered_fraction"], 0.65)

    def test_06_svg_well_formed_and_contains_dimensions(self) -> None:
        svg_text = SVG_PATH.read_text(encoding="utf-8")
        root = ET.fromstring(svg_text)
        self.assertTrue(root.tag.endswith("svg"))
        self.assertEqual(root.attrib.get("width"), "1600")
        self.assertEqual(root.attrib.get("height"), "1050")
        for token in (
            "2600 cm (7 x 371.43 cm",
            "4000 cm (10 x 400.0 cm",
            "351.4 PASS",
            "351.8 FAIL",
            "6_hero_deck",
            "ShellHull",
            "ShellSteel",
        ):
            self.assertIn(token, svg_text, f"Missing expected SVG callout: {token}")
        self.assertLess(SVG_PATH.stat().st_size, 150_000, "SVG should stay lightweight (<150 KB)")

    def test_07_png_valid_and_lightweight(self) -> None:
        raw = PNG_PATH.read_bytes()
        self.assertTrue(raw.startswith(b"\x89PNG\r\n\x1a\n"))
        self.assertEqual(raw[12:16], b"IHDR")
        w, h, bit_depth, color_type = struct.unpack(">IIBB", raw[16:26])
        self.assertEqual((w, h, bit_depth, color_type), (1600, 1050, 8, 2))
        self.assertLess(len(raw), 250_000, "PNG should stay lightweight (<250 KB)")

    def test_08_replay_determinism_byte_identical(self) -> None:
        with tempfile.TemporaryDirectory() as tmp:
            tmp_dir = Path(tmp)
            rc = oracle.main(["--repo-root", str(REPO_ROOT), "--out-dir", str(tmp_dir), "--generate", "--verify"])
            self.assertEqual(rc, 0)
            for fname in ("keel_deck_fit_manifest.json", "keel_deck_fit_plan.svg", "keel_deck_fit_plan.png"):
                self.assertEqual(
                    oracle.sha256_file(HERE / fname),
                    oracle.sha256_file(tmp_dir / fname),
                    f"Non-deterministic output detected in {fname}",
                )


class KeelDeckFitNegativeMutationTests(unittest.TestCase):
    """Every negative mutation MUST be rejected by validate_manifest with an explicit diagnostic code."""

    @classmethod
    def setUpClass(cls) -> None:
        cls.base = json.loads(MANIFEST_PATH.read_text(encoding="utf-8"))

    def assert_rejected(self, mutated: dict, expected_codes: tuple[str, ...]) -> None:
        ok, errs, _ = oracle.validate_manifest(mutated)
        self.assertFalse(ok, f"Mutation was wrongly accepted; expected one of {expected_codes}")
        joined = "\n".join(errs)
        for code in expected_codes:
            self.assertIn(f"[{code}]", joined, f"Expected [{code}] in errors, got:\n{joined}")

    def test_neg_01_missing_tile(self) -> None:
        m = copy.deepcopy(self.base)
        m["tiles"].pop(10)
        self.assert_rejected(m, ("TILE_COUNT", "SLAB_TILE_COUNT", "COVERAGE_GAP"))

    def test_neg_02_duplicate_tile_extra(self) -> None:
        m = copy.deepcopy(self.base)
        m["tiles"].append(copy.deepcopy(m["tiles"][0]))
        self.assert_rejected(m, ("TILE_COUNT", "DUPLICATE_CELL", "TILE_OVERLAP"))

    def test_neg_03_duplicate_tile_swapped_same_count(self) -> None:
        m = copy.deepcopy(self.base)
        m["tiles"][1] = copy.deepcopy(m["tiles"][0])
        self.assert_rejected(m, ("DUPLICATE_CELL", "TILE_OVERLAP", "COVERAGE_GAP", "SYMMETRY_X"))

    def test_neg_04_shifted_tile_creates_overlap_and_gap(self) -> None:
        m = copy.deepcopy(self.base)
        m["tiles"][15]["transform"]["location_cm"][0] += 10.0
        self.assert_rejected(m, ("TILE_OVERLAP", "SYMMETRY_X"))

    def test_neg_05_overscaled_tile_overlap(self) -> None:
        m = copy.deepcopy(self.base)
        m["tiles"][22]["transform"]["scale"][0] *= 1.05
        self.assert_rejected(m, ("TILE_OVERLAP", "COVERAGE_AREA_MISMATCH"))

    def test_neg_06_slab_overhang_past_trench_edge(self) -> None:
        m = copy.deepcopy(self.base)
        # ix=6 on red_neg_x sits flush with X=-1300; shifting +25 cm overhangs into Cradle trench
        edge_tile = next(t for t in m["tiles"] if t["slab_id"] == "red_neg_x" and t["ix"] == 6 and t["iy"] == 5)
        edge_tile["transform"]["location_cm"][0] += 25.0
        self.assert_rejected(m, ("SLAB_OVERHANG", "SYMMETRY_X"))

    def test_neg_07_broken_x_mirror_symmetry(self) -> None:
        m = copy.deepcopy(self.base)
        # Shift a red tile slightly without mirroring on blue
        t_red = next(t for t in m["tiles"] if t["slab_id"] == "red_neg_x" and t["ix"] == 3 and t["iy"] == 4)
        t_red["transform"]["location_cm"][1] += 2.5
        self.assert_rejected(m, ("SYMMETRY_X", "SYMMETRY_Y"))

    def test_neg_08_excess_tread_height_cladtop_lift_1p0(self) -> None:
        m = copy.deepcopy(self.base)
        for t in m["tiles"]:
            t["transform"]["location_cm"][2] = 351.0  # tread top = 351.8 -> +1.8 cm > 1.4 cm
        self.assert_rejected(m, ("TREAD_HEIGHT_EXCEEDED",))

    def test_neg_09_z_fighting_zero_lift(self) -> None:
        m = copy.deepcopy(self.base)
        for t in m["tiles"]:
            t["transform"]["location_cm"][2] = 350.0  # hull top flush with collision slab Z=350.0
        self.assert_rejected(m, ("Z_FIGHTING_PLATE_TOP",))

    def test_neg_10_double_layer_retained_floormetal(self) -> None:
        m = copy.deepcopy(self.base)
        m["budget_comparison"]["target_no_fab_replacement"]["remaining_floormetal_instances_map"] = 225
        m["budget_comparison"]["target_no_fab_replacement"]["double_layer_allowed"] = True
        self.assert_rejected(m, ("DOUBLE_LAYER_DETECTED",))

    def test_neg_11_non_finite_transform_nan_and_inf(self) -> None:
        m = copy.deepcopy(self.base)
        m["tiles"][0]["transform"]["location_cm"][0] = float("nan")
        m["tiles"][1]["transform"]["scale"][1] = float("inf")
        self.assert_rejected(m, ("NON_FINITE_TRANSFORM",))

    def test_neg_12_out_of_scope_bridge_placement(self) -> None:
        m = copy.deepcopy(self.base)
        bad = copy.deepcopy(m["tiles"][0])
        bad["tile_id"] = "red_bridge_out_of_scope"
        bad["transform"]["location_cm"][0] = -4500.0
        m["tiles"][0] = bad
        self.assert_rejected(m, ("OUT_OF_SCOPE_PLACEMENT",))

    def test_neg_13_collapsed_materials_mauvedark(self) -> None:
        m = copy.deepcopy(self.base)
        m["palette_and_materials"]["required_material_slots"]["ShellHull"] = "MI_SB_KeelMauveDark"
        m["palette_and_materials"]["forbidden_material_override"]["apply_kit_surfaces_allowed"] = True
        self.assert_rejected(m, ("COLLAPSED_MATERIALS",))

    def test_neg_14_center_skipped_cutout_tiles(self) -> None:
        m = copy.deepcopy(self.base)
        m["tiles"] = [t for t in m["tiles"] if not t["center_inside_upper_block_z380"]]
        self.assertEqual(len(m["tiles"]), 132)
        self.assert_rejected(m, ("TILE_COUNT", "SLAB_TILE_COUNT", "COVERAGE_GAP"))


if __name__ == "__main__":
    unittest.main(verbosity=2)
