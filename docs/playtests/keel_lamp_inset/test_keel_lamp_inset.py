#!/usr/bin/env python3
"""Independent verification test suite for the Keel no-pack ceiling light inset rim.

Run from repo root:
    python3 -B -m unittest discover -s docs/playtests/keel_lamp_inset -v
"""

from __future__ import annotations

import hashlib
import json
import math
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

SUITE_DIR = Path(__file__).resolve().parent
REPO_ROOT = SUITE_DIR.parents[2]
if str(SUITE_DIR) not in sys.path:
    sys.path.insert(0, str(SUITE_DIR))

import keel_lamp_inset_gen as gen  # noqa: E402


def sha256_file(path: Path) -> str:
    return hashlib.sha256(path.read_bytes()).hexdigest()


class TestSourceParity(unittest.TestCase):
    """Verify source grounding matches ShieldbreakArena.cpp and ShieldbreakMapsData.cpp."""

    def test_arena_blob_and_tokens(self) -> None:
        meta = gen.parse_arena_lamp_constants(REPO_ROOT)
        self.assertEqual(meta["blob_sha1"], gen.ARENA_EXPECTED_BLOB)
        self.assertTrue(all(meta["verified_tokens"].values()))

    def test_keel_layout_and_10_interior_spots(self) -> None:
        layout = gen.parse_keel_layout(REPO_ROOT)
        self.assertEqual(layout["half_extent_cm"], [5200.0, 3600.0])
        self.assertEqual(layout["floor_z_cm"], 0.0)
        self.assertTrue(layout["b_indoor"])
        self.assertEqual(layout["ceiling_z_cm"], 1500.0)

        grid = gen.evaluate_keel_interior_grid(layout)
        self.assertEqual([grid["count_x"], grid["count_y"]], [4, 3])
        self.assertEqual(grid["total_grid_candidates"], 12)
        self.assertEqual(grid["placed_count"], 10)
        self.assertEqual(grid["excluded_count"], 2)
        self.assertEqual(grid["yaw_0_count"], 5)
        self.assertEqual(grid["yaw_90_count"], 5)
        self.assertEqual(gen.SEPARATE_DEPTH_LAMPS, 28)

        excluded_xy = sorted(
            (int(s["ceiling_mount_cm"][0]), int(s["ceiling_mount_cm"][1]))
            for s in grid["excluded_spots"]
        )
        self.assertEqual(excluded_xy, [(-3900, 0), (3900, 0)])
        for ex in grid["excluded_spots"]:
            self.assertTrue(ex["b_inside_block"])
            self.assertTrue(ex["b_under_canopy"])

        # All 10 placed spots have generous horizontal clearance from ceiling-reaching walls/columns
        self.assertGreaterEqual(grid["min_horizontal_wall_column_clearance_cm"], 200.0)

    def test_shell_steel_palette_nonemissive(self) -> None:
        pal = gen.parse_shell_steel_palette(REPO_ROOT)
        self.assertEqual(pal["palette_key"], "ShellSteel")
        self.assertEqual(pal["emissive_strength"], 0.0)
        self.assertTrue(pal["is_nonemissive"])


class TestCandidateRimGeometry(unittest.TestCase):
    """Independent geometry, fit, topology, normal, finish, and budget checks."""

    @classmethod
    def setUpClass(cls) -> None:
        cls.obj_path = SUITE_DIR / f"{gen.MESH_NAME}.obj"
        cls.mtl_path = SUITE_DIR / f"{gen.MESH_NAME}.mtl"
        cls.parsed = gen.parse_obj_file(cls.obj_path)
        cls.report = gen.verify_rim_obj(cls.obj_path, cls.mtl_path, spec_for_analytic=gen.RIM_SPEC)

    def test_all_16_assertions_pass(self) -> None:
        self.assertEqual(self.report["verdict"], "PASS", msg=str(self.report["failed_assertions"]))
        self.assertEqual(len(self.report["assertions"]), 16)
        self.assertEqual(self.report["failed_assertions"], [])

    def test_budget_and_counts(self) -> None:
        m = self.report["metrics"]
        self.assertEqual(m["vertex_count"], 40)
        self.assertEqual(m["triangle_count"], 80)
        self.assertLessEqual(m["triangle_count"], 96)
        self.assertEqual(m["total_triangles_at_10_spots"], 800)
        self.assertLessEqual(m["total_triangles_at_10_spots"], 960)

    def test_opening_clears_slab_both_rotations(self) -> None:
        for yaw_key in ("yaw_0", "yaw_90"):
            rot = self.report["rotations"][yaw_key]
            self.assertEqual(rot["sat_intersecting_triangles"], 0)
            self.assertGreaterEqual(rot["min_xy_clearance_to_slab_cm"], 2.828)

        # Independent check: every rim vertex is strictly outside the 160x50 cm slab XY footprint
        # by at least 2.828 cm (Euclidean distance to slab rectangle) in both Yaw=0 and Yaw=90.
        for yaw_deg, hx, hy in ((0.0, 80.0, 25.0), (90.0, 25.0, 80.0)):
            for v in self.parsed["verts"]:
                rx, ry, _ = gen.rotate_z_deg(v, yaw_deg)
                dx = max(0.0, abs(rx) - hx)
                dy = max(0.0, abs(ry) - hy)
                dist = math.hypot(dx, dy)
                self.assertGreaterEqual(dist, 2.828, msg=f"Yaw={yaw_deg} vertex {v} too close to slab")

    def test_ceiling_and_spotlight_clearance(self) -> None:
        m = self.report["metrics"]
        self.assertEqual(m["local_aabb_min_cm"], [-92.0, -37.0, -11.0])
        self.assertEqual(m["local_aabb_max_cm"], [92.0, 37.0, -0.5])
        self.assertLess(m["local_aabb_max_cm"][2], 0.0)
        for yaw_key in ("yaw_0", "yaw_90"):
            rot = self.report["rotations"][yaw_key]
            self.assertAlmostEqual(rot["ceiling_clearance_cm"], 0.5, places=6)
            self.assertAlmostEqual(rot["spotlight_vertical_clearance_cm"], 29.0, places=6)

    def test_closed_manifold_outward_normals_and_exact_volume(self) -> None:
        m = self.report["metrics"]
        self.assertEqual(m["euler_characteristic"], 0)
        self.assertEqual(m["unmatched_boundary_edges"], 0)
        self.assertEqual(m["duplicate_directed_edges"], 0)
        self.assertEqual(m["degenerate_faces"], 0)
        self.assertEqual(m["duplicate_faces"], 0)
        self.assertEqual(m["zero_uv_faces"], 0)
        self.assertEqual(m["vn_mismatch_faces"], 0)
        self.assertEqual(m["outward_sample_ok"], 80)
        self.assertEqual(m["outward_sample_fail"], 0)
        self.assertGreater(m["signed_volume_cm3"], 40000.0)
        self.assertLess(m["volume_error_cm3"], 1e-5)

        # Independent outward-plane orientation check: every triangle lying on each
        # outer extreme plane (+X, -X, +Y, -Y, +Z, -Z) must have dot(normal, outward_axis) > 0.9999.
        verts = self.parsed["verts"]
        faces = self.parsed["faces"]
        extreme_checks = [
            ("max_x", (1.0, 0.0, 0.0), max(v[0] for v in verts), 0),
            ("min_x", (-1.0, 0.0, 0.0), min(v[0] for v in verts), 0),
            ("max_y", (0.0, 1.0, 0.0), max(v[1] for v in verts), 1),
            ("min_y", (0.0, -1.0, 0.0), min(v[1] for v in verts), 1),
            ("max_z", (0.0, 0.0, 1.0), max(v[2] for v in verts), 2),
            ("min_z", (0.0, 0.0, -1.0), min(v[2] for v in verts), 2),
        ]
        for label, expected_dir, extreme_val, axis in extreme_checks:
            on_plane = 0
            for f in faces:
                tri = [verts[i] for i in f["v"]]
                if all(abs(p[axis] - extreme_val) < 1e-6 for p in tri):
                    on_plane += 1
                    n = gen.v_norm(gen.v_cross(gen.v_sub(tri[1], tri[0]), gen.v_sub(tri[2], tri[0])))
                    self.assertGreater(
                        gen.v_dot(n, expected_dir),
                        0.9999,
                        msg=f"Extreme plane {label} normal {n} is not outward",
                    )
            self.assertGreater(on_plane, 0, msg=f"No faces found on extreme plane {label}")

    def test_single_shared_nonemissive_finish(self) -> None:
        m = self.report["metrics"]
        self.assertEqual(m["used_materials"], [gen.MATERIAL_SLOT])
        self.assertEqual(m["mtl_ke"], [0.0, 0.0, 0.0])


class TestNegativeControlsAndMutations(unittest.TestCase):
    """Prove the verifier rejects both on-disk negative controls and synthetic mutations."""

    def test_on_disk_intersecting_negative_control_rejected(self) -> None:
        neg_obj = SUITE_DIR / "negative_controls" / "neg_ctrl_intersecting_rim.obj"
        mtl = SUITE_DIR / f"{gen.MESH_NAME}.mtl"
        rep = gen.verify_rim_obj(neg_obj, mtl, spec_for_analytic=gen.NEG_INTERSECTING_SPEC)
        self.assertEqual(rep["verdict"], "REJECT")
        self.assertEqual(
            set(rep["failed_assertions"]),
            {"opening_clears_slab_yaw_0", "opening_clears_slab_yaw_90"},
        )
        self.assertGreater(rep["rotations"]["yaw_0"]["sat_intersecting_triangles"], 0)
        self.assertGreater(rep["rotations"]["yaw_90"]["sat_intersecting_triangles"], 0)

    def test_on_disk_degenerate_negative_control_rejected(self) -> None:
        neg_obj = SUITE_DIR / "negative_controls" / "neg_ctrl_degenerate_rim.obj"
        mtl = SUITE_DIR / f"{gen.MESH_NAME}.mtl"
        rep = gen.verify_rim_obj(neg_obj, mtl, spec_for_analytic=None)
        self.assertEqual(rep["verdict"], "REJECT")
        failed = set(rep["failed_assertions"])
        self.assertTrue(
            {"no_degenerate_faces", "no_duplicate_faces", "watertight_closed_manifold"}.issubset(failed),
            msg=f"Unexpected failed assertions: {failed}",
        )
        self.assertGreaterEqual(rep["metrics"]["degenerate_faces"], 1)
        self.assertGreaterEqual(rep["metrics"]["duplicate_faces"], 1)
        self.assertGreaterEqual(rep["metrics"]["duplicate_directed_edges"], 1)

    def test_synthetic_mutations_rejected(self) -> None:
        mtl = SUITE_DIR / f"{gen.MESH_NAME}.mtl"
        with tempfile.TemporaryDirectory() as tmp_str:
            tmp = Path(tmp_str)

            # 1. Ceiling-penetrating rim (z_top = +0.5 cm > 0.0)
            ceil_spec = dict(gen.RIM_SPEC, z_top=0.5)
            ceil_obj = tmp / "bad_ceiling.obj"
            gen.write_obj(ceil_obj, str(mtl), "BadCeiling", gen.build_rim_mesh(ceil_spec), "bad ceiling")
            rep_ceil = gen.verify_rim_obj(ceil_obj, mtl)
            self.assertEqual(rep_ceil["verdict"], "REJECT")
            self.assertIn("ceiling_clearance_yaw_0", rep_ceil["failed_assertions"])
            self.assertIn("ceiling_clearance_yaw_90", rep_ceil["failed_assertions"])

            # 2. Inverted whole mesh (every triangle winding reversed -> negative signed volume)
            inv_mesh = gen.build_rim_mesh(gen.RIM_SPEC)
            inv_mesh["tris"] = [(a, c, b) for (a, b, c) in inv_mesh["tris"]]
            inv_obj = tmp / "bad_inverted.obj"
            gen.write_obj(inv_obj, str(mtl), "BadInverted", inv_mesh, "inverted")
            rep_inv = gen.verify_rim_obj(inv_obj, mtl, spec_for_analytic=gen.RIM_SPEC)
            self.assertEqual(rep_inv["verdict"], "REJECT")
            self.assertIn("positive_signed_volume_outward", rep_inv["failed_assertions"])
            self.assertIn("analytic_outward_normals_all_faces", rep_inv["failed_assertions"])
            self.assertLess(rep_inv["metrics"]["signed_volume_cm3"], 0.0)

            # 3. Emissive material (Ke > 0)
            bad_mtl = tmp / "bad_emissive.mtl"
            bad_mtl.write_text(
                mtl.read_text(encoding="utf-8").replace("Ke 0.000000 0.000000 0.000000", "Ke 1.000000 0.500000 0.000000"),
                encoding="utf-8",
            )
            rep_emissive = gen.verify_rim_obj(SUITE_DIR / f"{gen.MESH_NAME}.obj", bad_mtl)
            self.assertEqual(rep_emissive["verdict"], "REJECT")
            self.assertIn("nonemissive_finish", rep_emissive["failed_assertions"])

            # 4. Over-budget mesh (> 96 triangles)
            over_obj = tmp / "bad_overbudget.obj"
            base_lines = (SUITE_DIR / f"{gen.MESH_NAME}.obj").read_text(encoding="utf-8").splitlines()
            face_lines = [ln for ln in base_lines if ln.startswith("f ")]
            over_obj.write_text("\n".join(base_lines + face_lines[:20]) + "\n", encoding="utf-8")
            rep_over = gen.verify_rim_obj(over_obj, mtl)
            self.assertEqual(rep_over["verdict"], "REJECT")
            self.assertIn("within_tri_budget_le_96", rep_over["failed_assertions"])

            # 5. Multi-material mesh (2 usemtl slots)
            multi_obj = tmp / "bad_multimat.obj"
            multi_text = (SUITE_DIR / f"{gen.MESH_NAME}.obj").read_text(encoding="utf-8").replace(
                "f ", "usemtl M_Extra\nf ", 1
            )
            multi_obj.write_text(multi_text, encoding="utf-8")
            rep_multi = gen.verify_rim_obj(multi_obj, mtl)
            self.assertEqual(rep_multi["verdict"], "REJECT")
            self.assertIn("single_shared_finish", rep_multi["failed_assertions"])


class TestPlanAndReproducibility(unittest.TestCase):
    """Verify machine-readable plan completeness, SHA-256 digests, and byte determinism."""

    def test_plan_json_and_artifact_digests(self) -> None:
        plan_path = SUITE_DIR / "keel_lamp_inset_plan.json"
        plan = json.loads(plan_path.read_text(encoding="utf-8"))

        self.assertEqual(plan["task_id"], "t_7599bd1c")
        self.assertTrue(plan["scope"]["opportunity_not_proven_visibility_bug"])
        self.assertFalse(plan["scope"]["active_keel_changed"])
        self.assertFalse(plan["scope"]["runtime_acceptance_claimed"])
        self.assertFalse(plan["scope"]["aesthetic_improvement_claimed"])
        self.assertEqual(plan["grounding"]["base_commit_sha"], gen.BASE_COMMIT)
        self.assertEqual(plan["grounding"]["qa_smoke_log"]["sha256"], gen.SMOKE_LOG_SHA256)
        self.assertEqual(plan["prototype_rim"]["budget"]["triangles_per_rim"], 80)
        self.assertEqual(plan["prototype_rim"]["budget"]["total_triangles_at_observed_count"], 800)
        self.assertEqual(plan["negative_controls"]["intersecting_rim"]["verification"]["verdict"], "REJECT")
        self.assertEqual(plan["negative_controls"]["degenerate_rim"]["verification"]["verdict"], "REJECT")
        self.assertGreaterEqual(len(plan["future_in_engine_verification"]["required_views"]), 4)
        self.assertGreaterEqual(len(plan["future_in_engine_verification"]["required_perf_and_log_checks"]), 4)

        for rel_path, expected_sha in plan["artifacts_sha256"].items():
            target = SUITE_DIR / rel_path
            self.assertTrue(target.exists(), msg=f"Missing artifact {rel_path}")
            self.assertEqual(sha256_file(target), expected_sha, msg=f"SHA mismatch on {rel_path}")

    def test_byte_for_byte_reproducibility(self) -> None:
        with tempfile.TemporaryDirectory() as tmp_str:
            out_dir = Path(tmp_str)
            proc = subprocess.run(
                [
                    sys.executable,
                    "-B",
                    str(SUITE_DIR / "keel_lamp_inset_gen.py"),
                    "--repo-root",
                    str(REPO_ROOT),
                    "--out-dir",
                    str(out_dir),
                ],
                capture_output=True,
                text=True,
                check=False,
            )
            self.assertEqual(proc.returncode, 0, msg=proc.stderr + proc.stdout)

            expected_files = [
                f"{gen.MESH_NAME}.obj",
                f"{gen.MESH_NAME}.mtl",
                "negative_controls/neg_ctrl_intersecting_rim.obj",
                "negative_controls/neg_ctrl_degenerate_rim.obj",
                "keel_lamp_inset_diagram.svg",
                "keel_lamp_inset_diagram.png",
                "keel_lamp_inset_plan.json",
            ]
            for rel in expected_files:
                self.assertEqual(
                    sha256_file(SUITE_DIR / rel),
                    sha256_file(out_dir / rel),
                    msg=f"Non-deterministic output for {rel}",
                )


if __name__ == "__main__":
    unittest.main()
