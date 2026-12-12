#!/usr/bin/env python3
"""Offline generator and verifier for the Keel no-pack ceiling light inset rim.

Prototype-only offline deliverable for task t_7599bd1c (branch visuals/keel-lamp-inset).
Opportunity to frame the existing 160x50x6 cm fallback glow slab when optional Fab pack
SM_LAMP_01 is absent; NOT a proven visibility bug and makes ZERO changes to active Keel.

Coordinate convention (matches Unreal Engine & Art/blender/build_keel_shell_kit.py):
  - Units: centimeters (1 unit = 1 cm)
  - Axes: +X length (160 cm slab axis at Yaw=0), +Y width (50 cm slab axis at Yaw=0), +Z up
  - Pivot: (0, 0, 0) at ceiling underside (At.X, At.Y, CeilingZ), matching BuildKeelDepth pieces
  - Rotation: FRotator(0, (IX + IY) % 2 ? 90 : 0, 0), applied around +Z

Usage:
  python3 docs/playtests/keel_lamp_inset/keel_lamp_inset_gen.py [--repo-root PATH] [--out-dir PATH]
"""

from __future__ import annotations

import argparse
import hashlib
import json
import math
import re
import subprocess
import sys
from pathlib import Path
from typing import Any

# ---------------------------------------------------------------------------
# Provenance & design constants
# ---------------------------------------------------------------------------
BASE_COMMIT = "c91559ef1c7d29367ad0064d3cd1bf9396abd9c8"
ARENA_EXPECTED_BLOB = "b21d999b667a0766ef0f40d6034f7d174055382d"
SMOKE_LOG_PATH = (
    "Saved/QA/c91559ef1c7d29367ad0064d3cd1bf9396abd9c8/"
    "20261212-054414-500827/KeelSmoke.engine.log"
)
SMOKE_LOG_SHA256 = "2d084acfcdc5f6385eca95f783c641659adedb52950b6f8647b05c8504b5802e"
SMOKE_LOG_LINES = "1406,1442-44"

MESH_NAME = "SM_SB_Kit_KeelShell_LampRim"
MATERIAL_SLOT = "M_ShellSteel"
UE_MATERIAL_PATH = "/Game/Shieldbreak/Art/Materials/MI_SB_ShellSteel.MI_SB_ShellSteel"
PALETTE_KEY = "ShellSteel"

MAX_TRIS_PER_RIM = 96
OBSERVED_INTERIOR_SPOTS = 10
SEPARATE_DEPTH_LAMPS = 28

# Existing unchanged fallback glow slab in ceiling-underside local space (cm):
# ShieldbreakArena.cpp:3213-3214:
#   Fixtures->AddInstance(FTransform(FRotator(0, Yaw, 0), FVector(At.X, At.Y, CeilingZ - 6.f),
#                                    FVector(1.6f, 0.5f, 0.06f)));
# /Engine/BasicShapes/Cube.Cube has local bounds [-50, +50]^3 cm.
SLAB_HALF_X = 80.0
SLAB_HALF_Y = 25.0
SLAB_HALF_Z = 3.0
SLAB_CENTER_Z_LOCAL = -6.0
SLAB_Z_MIN_LOCAL = SLAB_CENTER_Z_LOCAL - SLAB_HALF_Z  # -9.0 cm
SLAB_Z_MAX_LOCAL = SLAB_CENTER_Z_LOCAL + SLAB_HALF_Z  # -3.0 cm

# Existing unchanged downward SpotLight in ceiling-underside local space (cm):
# ShieldbreakArena.cpp:3135, 3202-3207:
SPOT_Z_LOCAL = -40.0
SPOT_INNER_CONE_DEG = 28.0
SPOT_OUTER_CONE_DEG = 58.0
SPOT_SOURCE_RADIUS_CM = 60.0
SPOT_CANDELAS = 250.0
SPOT_REACH_CM = 1800.0
SPOT_SPACING_CM = 2400.0

# Original Keel chamfered-octagonal open inset bezel geometry (all exact cm):
# Five concentric 8-gon rings (N=8 corners x M=5 profile rings -> 40 verts, 80 tris).
# Every 8-gon is defined by half-extents (hx, hy) and diagonal bound d = |x| + |y|
# (corner chamfer leg c = hx + hy - d > 0).
RIM_SPEC = {
    "z_top": -0.5,        # +0.5 cm strict clearance below CeilingZ (Z=0.0 local / 1500.0 world)
    "z_shoulder": -7.0,   # 6.5 cm vertical outer armour skirt
    "z_bottom": -11.0,    # 4.0 cm 45-deg lower outer bevel; 2.0 cm below slab bottom (-9.0)
    "in_hx": 83.0,        # +3.0 cm clearance on +/-X beyond 80.0 cm slab half-length
    "in_hy": 28.0,        # +3.0 cm clearance on +/-Y beyond 25.0 cm slab half-width
    "in_d": 109.0,        # chamfer leg 2.0 cm; 45-deg corner clearance = (109-105)/sqrt(2) = 2.8284 cm
    "out_hx": 92.0,       # 184.0 cm outer length (9.0 cm wall thickness)
    "out_hy": 37.0,       # 74.0 cm outer width (9.0 cm wall thickness)
    "out_d": 122.0,       # chamfer leg 7.0 cm (9.19 cm diagonal wall thickness)
    "lip_hx": 88.0,       # 176.0 cm lower lip length (4.0 cm 45-deg bevel, 5.0 cm bottom rim width)
    "lip_hy": 33.0,       # 66.0 cm lower lip width (4.0 cm 45-deg bevel, 5.0 cm bottom rim width)
    "lip_d": 116.0,       # chamfer leg 5.0 cm
    "uv_scale_cm": 400.0, # Keel shell kit convention: 1 UV = 4 m = 400 cm
}

# Deliberately intersecting negative control: identical outer silhouette, ceiling height,
# topology, normals, and budget (80 tris), but inner aperture shrunk into the 160x50 cm slab
# (penetrates 4.0 cm on X and 3.0 cm on Y in both Yaw=0 and Yaw=90).
NEG_INTERSECTING_SPEC = dict(
    RIM_SPEC,
    in_hx=76.0,
    in_hy=22.0,
    in_d=96.0,
)


# ---------------------------------------------------------------------------
# Vector math helpers
# ---------------------------------------------------------------------------
def v_sub(a: tuple[float, float, float], b: tuple[float, float, float]) -> tuple[float, float, float]:
    return (a[0] - b[0], a[1] - b[1], a[2] - b[2])


def v_add(a: tuple[float, float, float], b: tuple[float, float, float]) -> tuple[float, float, float]:
    return (a[0] + b[0], a[1] + b[1], a[2] + b[2])


def v_scale(a: tuple[float, float, float], s: float) -> tuple[float, float, float]:
    return (a[0] * s, a[1] * s, a[2] * s)


def v_dot(a: tuple[float, float, float], b: tuple[float, float, float]) -> float:
    return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]


def v_cross(a: tuple[float, float, float], b: tuple[float, float, float]) -> tuple[float, float, float]:
    return (
        a[1] * b[2] - a[2] * b[1],
        a[2] * b[0] - a[0] * b[2],
        a[0] * b[1] - a[1] * b[0],
    )


def v_len(a: tuple[float, float, float]) -> float:
    return math.sqrt(v_dot(a, a))


def v_norm(a: tuple[float, float, float]) -> tuple[float, float, float]:
    length = v_len(a)
    if length <= 0.0:
        return (0.0, 0.0, 0.0)
    return (a[0] / length, a[1] / length, a[2] / length)


def rotate_z_deg(pt: tuple[float, float, float], yaw_deg: float) -> tuple[float, float, float]:
    """Rotate around +Z by yaw_deg (exact integer trig for 0 and 90 deg)."""
    if yaw_deg == 0.0:
        return pt
    if yaw_deg == 90.0:
        return (-pt[1], pt[0], pt[2])
    rad = math.radians(yaw_deg)
    c, s = math.cos(rad), math.sin(rad)
    return (pt[0] * c - pt[1] * s, pt[0] * s + pt[1] * c, pt[2])


# ---------------------------------------------------------------------------
# Source parsing (reads Keel layout & arena constants directly from repo)
# ---------------------------------------------------------------------------
def git_rev_parse(repo_root: Path, rev: str) -> str:
    try:
        return subprocess.check_output(
            ["git", "-C", str(repo_root), "rev-parse", rev],
            text=True,
            stderr=subprocess.DEVNULL,
        ).strip()
    except Exception:
        return "unknown"


def parse_keel_layout(repo_root: Path) -> dict[str, Any]:
    maps_path = repo_root / "Source/Shieldbreak/Game/ShieldbreakMapsData.cpp"
    text = maps_path.read_text(encoding="utf-8")
    m_sig = re.search(r"void BuildKeel\(FShieldbreakMapLayout& L\)\s*\{", text)
    if not m_sig:
        raise RuntimeError(f"Could not locate BuildKeel() in {maps_path}")
    start = m_sig.end()
    depth = 1
    idx = start
    while idx < len(text) and depth > 0:
        ch = text[idx]
        if ch == "{":
            depth += 1
        elif ch == "}":
            depth -= 1
        idx += 1
    if depth != 0:
        raise RuntimeError(f"Unclosed BuildKeel() body in {maps_path}")
    body = text[start : idx - 1]

    m_he = re.search(r"L\.HalfExtent\s*=\s*FVector2D\(\s*([-\d.]+)f\s*,\s*([-\d.]+)f\s*\)", body)
    m_fl = re.search(r"L\.FloorZ\s*=\s*([-\d.]+)f", body)
    m_in = re.search(r"L\.bIndoor\s*=\s*(true|false)", body)
    if not (m_he and m_fl and m_in):
        raise RuntimeError("Missing HalfExtent/FloorZ/bIndoor in BuildKeel()")

    half_x, half_y = float(m_he.group(1)), float(m_he.group(2))
    floor_z = float(m_fl.group(1))
    b_indoor = m_in.group(1) == "true"

    block_re = re.compile(
        r"L\.Blocks\.Add\(\{\s*FVector\(\s*([-\d.]+)f\s*,\s*([-\d.]+)f\s*,\s*([-\d.]+)f\s*\)\s*,\s*"
        r"FVector\(\s*([-\d.]+)f\s*,\s*([-\d.]+)f\s*,\s*([-\d.]+)f\s*\)\s*,\s*"
        r"FLinearColor\([^)]+\)\s*,\s*FName\(TEXT\(\"([^\"]+)\"\)\)\s*\}\)"
    )
    blocks = []
    for bm in block_re.finditer(body):
        blocks.append(
            {
                "min": [float(bm.group(1)), float(bm.group(2)), float(bm.group(3))],
                "max": [float(bm.group(4)), float(bm.group(5)), float(bm.group(6))],
                "style": bm.group(7),
            }
        )

    ceiling_blocks = [
        b
        for b in blocks
        if b_indoor
        and b["min"][2] > floor_z + 300.0
        and b["min"][0] <= -half_x
        and b["max"][0] >= half_x
        and b["min"][1] <= -half_y
        and b["max"][1] >= half_y
    ]
    if len(ceiling_blocks) != 1:
        raise RuntimeError(f"Expected 1 Keel ceiling block, found {len(ceiling_blocks)}")
    ceiling_z = ceiling_blocks[0]["min"][2]

    return {
        "half_extent_cm": [half_x, half_y],
        "floor_z_cm": floor_z,
        "b_indoor": b_indoor,
        "ceiling_z_cm": ceiling_z,
        "ceiling_block": ceiling_blocks[0],
        "blocks": blocks,
    }


def parse_arena_lamp_constants(repo_root: Path) -> dict[str, Any]:
    arena_path = repo_root / "Source/Shieldbreak/Game/ShieldbreakArena.cpp"
    lines = arena_path.read_text(encoding="utf-8").splitlines()
    snippet = "\n".join(lines[3115:3225])

    checks = {
        "spacing_2400": "bSpots ? 2400.f : 1300.f" in snippet,
        "candelas_250": "bSpots ? 250.f : 90.f" in snippet,
        "reach_1800": "bSpots ? 1800.f" in snippet,
        "lamp_z_offset_40": "CeilingZ - (bSpots ? 40.f : 120.f)" in snippet,
        "pack_lamp_path": "/Game/Modular_Scifi_Mechanic_Base/Mesh/SM/PROP/LAMP/SM_LAMP_01.SM_LAMP_01" in snippet,
        "canopy_exclusion": "FMath::Abs(FMath::Abs(At.X) - 4300.0) < 600.0 && FMath::Abs(At.Y) < 700.0" in snippet,
        "slab_transform": "FVector(At.X, At.Y, CeilingZ - 6.f)" in snippet and "FVector(1.6f, 0.5f, 0.06f)" in snippet,
        "quarter_turn": "(IX + IY) % 2 ? 90.f : 0.f" in snippet,
        "spot_angles": "SetInnerConeAngle(28.f)" in snippet and "SetOuterConeAngle(58.f)" in snippet and "SetSourceRadius(60.f)" in snippet,
    }
    missing = [k for k, ok in checks.items() if not ok]
    if missing:
        raise RuntimeError(f"ShieldbreakArena.cpp lamp snippet mismatch: {missing}")

    return {
        "file": "Source/Shieldbreak/Game/ShieldbreakArena.cpp",
        "blob_sha1": git_rev_parse(repo_root, "HEAD:Source/Shieldbreak/Game/ShieldbreakArena.cpp"),
        "lines": "3134-3220",
        "verified_tokens": checks,
    }


def parse_shell_steel_palette(repo_root: Path) -> dict[str, Any]:
    pal_path = repo_root / "Art/Export/palette.json"
    data = json.loads(pal_path.read_text(encoding="utf-8"))
    if PALETTE_KEY not in data:
        raise RuntimeError(f"{PALETTE_KEY} missing from {pal_path}")
    entry = data[PALETTE_KEY]
    return {
        "palette_file": "Art/Export/palette.json",
        "blob_sha1": git_rev_parse(repo_root, "HEAD:Art/Export/palette.json"),
        "palette_key": PALETTE_KEY,
        "material_slot": MATERIAL_SLOT,
        "ue_material_asset": UE_MATERIAL_PATH,
        "base_color_linear": entry[0],
        "metallic": float(entry[1]),
        "roughness": float(entry[2]),
        "emissive_strength": float(entry[3]),
        "is_nonemissive": float(entry[3]) == 0.0,
    }


def evaluate_keel_interior_grid(layout: dict[str, Any]) -> dict[str, Any]:
    """Replicate ShieldbreakArena.cpp:3134-3220 grid placement & exclusions exactly."""
    half_x, half_y = layout["half_extent_cm"]
    ceiling_z = layout["ceiling_z_cm"]
    lamp_z = ceiling_z - 40.0
    blocks = layout["blocks"]

    # FMath::RoundToInt in UE uses floor(x + 0.5) for positive x
    count_x = max(1, int(math.floor(2.0 * half_x / SPOT_SPACING_CM + 0.5)))
    count_y = max(1, int(math.floor(2.0 * half_y / SPOT_SPACING_CM + 0.5)))
    pitch_x = 2.0 * half_x / count_x
    pitch_y = 2.0 * half_y / count_y

    placed = []
    excluded = []
    for ix in range(count_x):
        for iy in range(count_y):
            ax = -half_x + (ix + 0.5) * pitch_x
            ay = -half_y + (iy + 0.5) * pitch_y
            az = lamp_z
            yaw_deg = 90.0 if ((ix + iy) % 2) else 0.0

            blocking = []
            for idx, blk in enumerate(blocks):
                if (
                    ax > blk["min"][0] - 50.0
                    and ax < blk["max"][0] + 50.0
                    and ay > blk["min"][1] - 50.0
                    and ay < blk["max"][1] + 50.0
                    and az > blk["min"][2]
                    and az < blk["max"][2]
                ):
                    blocking.append({"block_index": idx, "min": blk["min"], "max": blk["max"], "style": blk["style"]})
            b_inside = len(blocking) > 0
            b_under_canopy = abs(abs(ax) - 4300.0) < 600.0 and abs(ay) < 700.0

            rec: dict[str, Any] = {
                "ix": ix,
                "iy": iy,
                "spot_location_cm": [ax, ay, az],
                "ceiling_mount_cm": [ax, ay, ceiling_z],
                "slab_center_cm": [ax, ay, ceiling_z - 6.0],
                "yaw_deg": yaw_deg,
                "b_inside_block": b_inside,
                "b_under_canopy": b_under_canopy,
            }
            if b_inside or b_under_canopy:
                rec["blocking_blocks"] = blocking
                excluded.append(rec)
            else:
                rx_half = RIM_SPEC["out_hx"] if yaw_deg == 0.0 else RIM_SPEC["out_hy"]
                ry_half = RIM_SPEC["out_hy"] if yaw_deg == 0.0 else RIM_SPEC["out_hx"]
                rim_x0, rim_x1 = ax - rx_half, ax + rx_half
                rim_y0, rim_y1 = ay - ry_half, ay + ry_half
                min_horiz_clear = float("inf")
                nearest_block = None
                for idx, blk in enumerate(blocks):
                    if blk["min"][2] >= ceiling_z or blk["max"][2] <= ceiling_z + RIM_SPEC["z_bottom"]:
                        continue
                    dx = max(0.0, blk["min"][0] - rim_x1, rim_x0 - blk["max"][0])
                    dy = max(0.0, blk["min"][1] - rim_y1, rim_y0 - blk["max"][1])
                    dist = math.hypot(dx, dy)
                    if dist < min_horiz_clear:
                        min_horiz_clear = dist
                        nearest_block = {"block_index": idx, "style": blk["style"], "dist_cm": round(dist, 3)}
                rec["rim_world_aabb_cm"] = {
                    "min": [rim_x0, rim_y0, ceiling_z + RIM_SPEC["z_bottom"]],
                    "max": [rim_x1, rim_y1, ceiling_z + RIM_SPEC["z_top"]],
                }
                rec["slab_world_aabb_cm"] = {
                    "min": [
                        ax - (SLAB_HALF_X if yaw_deg == 0.0 else SLAB_HALF_Y),
                        ay - (SLAB_HALF_Y if yaw_deg == 0.0 else SLAB_HALF_X),
                        ceiling_z + SLAB_Z_MIN_LOCAL,
                    ],
                    "max": [
                        ax + (SLAB_HALF_X if yaw_deg == 0.0 else SLAB_HALF_Y),
                        ay + (SLAB_HALF_Y if yaw_deg == 0.0 else SLAB_HALF_X),
                        ceiling_z + SLAB_Z_MAX_LOCAL,
                    ],
                }
                rec["min_horizontal_wall_column_clearance_cm"] = round(min_horiz_clear, 3)
                rec["nearest_high_block"] = nearest_block
                placed.append(rec)

    yaw0_count = sum(1 for p in placed if p["yaw_deg"] == 0.0)
    yaw90_count = sum(1 for p in placed if p["yaw_deg"] == 90.0)
    return {
        "count_x": count_x,
        "count_y": count_y,
        "total_grid_candidates": count_x * count_y,
        "pitch_cm": [pitch_x, pitch_y],
        "placed_count": len(placed),
        "excluded_count": len(excluded),
        "yaw_0_count": yaw0_count,
        "yaw_90_count": yaw90_count,
        "min_horizontal_wall_column_clearance_cm": min(
            p["min_horizontal_wall_column_clearance_cm"] for p in placed
        ),
        "placed_spots": placed,
        "excluded_spots": excluded,
    }


# ---------------------------------------------------------------------------
# Geometry construction (chamfered octagonal open inset bezel)
# ---------------------------------------------------------------------------
def octagon_ring_xy(hx: float, hy: float, d: float) -> list[tuple[float, float]]:
    """Return 8 CCW vertices (looking from +Z) of symmetric 45-deg clipped rectangle."""
    if not (d < hx + hy and d > hx and d > hy):
        raise ValueError(f"Invalid chamfered octagon parameters: hx={hx}, hy={hy}, d={d}")
    return [
        (hx, d - hx),
        (d - hy, hy),
        (-(d - hy), hy),
        (-hx, d - hx),
        (-hx, -(d - hx)),
        (-(d - hy), -hy),
        (d - hy, -hy),
        (hx, -(d - hx)),
    ]


def build_rim_mesh(spec: dict[str, float]) -> dict[str, Any]:
    """Build exact closed watertight 80-triangle chamfered inset rim."""
    ring_defs = [
        ("inner_top", spec["in_hx"], spec["in_hy"], spec["in_d"], spec["z_top"]),
        ("outer_top", spec["out_hx"], spec["out_hy"], spec["out_d"], spec["z_top"]),
        ("outer_shoulder", spec["out_hx"], spec["out_hy"], spec["out_d"], spec["z_shoulder"]),
        ("outer_lip", spec["lip_hx"], spec["lip_hy"], spec["lip_d"], spec["z_bottom"]),
        ("inner_bottom", spec["in_hx"], spec["in_hy"], spec["in_d"], spec["z_bottom"]),
    ]
    n_rings = len(ring_defs)
    n_seg = 8

    verts: list[tuple[float, float, float]] = []
    for _, hx, hy, d, z in ring_defs:
        for x, y in octagon_ring_xy(hx, hy, d):
            verts.append((float(x), float(y), float(z)))

    def vid(r: int, i: int) -> int:
        return r * n_seg + (i % n_seg)

    tris: list[tuple[int, int, int]] = []
    for r in range(n_rings):
        r_next = (r + 1) % n_rings
        for i in range(n_seg):
            i_next = (i + 1) % n_seg
            a = vid(r, i)
            b = vid(r_next, i)
            c = vid(r_next, i_next)
            d_idx = vid(r, i_next)
            tris.append((a, b, c))
            tris.append((a, c, d_idx))

    return {
        "verts": verts,
        "tris": tris,
        "material": MATERIAL_SLOT,
        "uv_scale_cm": spec["uv_scale_cm"],
        "ring_defs": ring_defs,
    }


def build_degenerate_control_mesh(spec: dict[str, float]) -> dict[str, Any]:
    """Build a deliberately defective control with degenerate, duplicate, and inverted faces."""
    base = build_rim_mesh(spec)
    verts = list(base["verts"])
    tris = list(base["tris"])
    # 1) Invert triangle 0 (wrong-way normal + orientation-mismatch non-manifold edges)
    a, b, c = tris[0]
    tris[0] = (a, c, b)
    # 2) Duplicate triangle 2 verbatim
    tris.append(tris[2])
    # 3) Add a zero-area degenerate triangle (collinear midpoint on outer_top edge)
    v0 = verts[8]
    v1 = verts[9]
    vmid = ((v0[0] + v1[0]) * 0.5, (v0[1] + v1[1]) * 0.5, (v0[2] + v1[2]) * 0.5)
    mid_idx = len(verts)
    verts.append(vmid)
    tris.append((8, mid_idx, 9))
    return {
        "verts": verts,
        "tris": tris,
        "material": MATERIAL_SLOT,
        "uv_scale_cm": spec["uv_scale_cm"],
        "injected_defects": [
            "inverted_winding_triangle_0",
            "duplicate_triangle_matching_tri_2",
            "zero_area_collinear_triangle_at_end",
        ],
    }


def box_project_uv(pt: tuple[float, float, float], normal: tuple[float, float, float], scale_cm: float) -> tuple[float, float]:
    ax, ay, az = abs(normal[0]), abs(normal[1]), abs(normal[2])
    if az >= ax and az >= ay:
        return (pt[0] / scale_cm, pt[1] / scale_cm)
    if ax >= ay:
        return (pt[1] / scale_cm, pt[2] / scale_cm)
    return (pt[0] / scale_cm, pt[2] / scale_cm)


def write_mtl(path: Path, palette: dict[str, Any]) -> None:
    r, g, b = palette["base_color_linear"]
    lines = [
        f"# {MESH_NAME} material library — single shared nonemissive finish",
        f"# Maps to existing Keel material {UE_MATERIAL_PATH} (palette key: {PALETTE_KEY})",
        f"# BaseColor linear=({r:.3f}, {g:.3f}, {b:.3f}), Metallic={palette['metallic']:.2f}, "
        f"Roughness={palette['roughness']:.2f}, EmissiveStrength={palette['emissive_strength']:.2f}",
        f"newmtl {MATERIAL_SLOT}",
        f"Ka {r * 0.25:.6f} {g * 0.25:.6f} {b * 0.25:.6f}",
        f"Kd {r:.6f} {g:.6f} {b:.6f}",
        "Ks 0.350000 0.350000 0.350000",
        "Ns 96.000000",
        "Ke 0.000000 0.000000 0.000000",
        "d 1.000000",
        "illum 2",
        "",
    ]
    path.write_text("\n".join(lines), encoding="utf-8", newline="\n")


def write_obj(path: Path, mtl_filename: str, obj_name: str, mesh: dict[str, Any], header_note: str) -> None:
    verts = mesh["verts"]
    tris = mesh["tris"]
    scale_cm = mesh["uv_scale_cm"]

    out_lines = [
        f"# {header_note}",
        "# Units: centimeters (1 unit = 1 cm), Unreal Z-up (+X length, +Y width, +Z up)",
        "# Pivot: (0, 0, 0) at ceiling underside (At.X, At.Y, CeilingZ)",
        f"mtllib {mtl_filename}",
        f"o {obj_name}",
    ]
    for x, y, z in verts:
        out_lines.append(f"v {x:.6f} {y:.6f} {z:.6f}")

    vn_map: dict[tuple[float, float, float], int] = {}
    vn_list: list[tuple[float, float, float]] = []
    vt_map: dict[tuple[float, float], int] = {}
    vt_list: list[tuple[float, float]] = []
    face_records: list[tuple[tuple[int, int, int], tuple[int, int, int], int]] = []

    for a, b, c in tris:
        pa, pb, pc = verts[a], verts[b], verts[c]
        raw_n = v_cross(v_sub(pb, pa), v_sub(pc, pa))
        n = v_norm(raw_n)
        if v_len(raw_n) == 0.0:
            n = (0.0, 0.0, 1.0)
        n_key = (round(n[0], 6), round(n[1], 6), round(n[2], 6))
        if n_key not in vn_map:
            vn_list.append(n_key)
            vn_map[n_key] = len(vn_list)
        vn_idx = vn_map[n_key]

        vt_indices = []
        for idx in (a, b, c):
            u, v = box_project_uv(verts[idx], n, scale_cm)
            uv_key = (round(u, 6), round(v, 6))
            if uv_key not in vt_map:
                vt_list.append(uv_key)
                vt_map[uv_key] = len(vt_list)
            vt_indices.append(vt_map[uv_key])
        face_records.append(((a + 1, b + 1, c + 1), (vt_indices[0], vt_indices[1], vt_indices[2]), vn_idx))

    for u, v in vt_list:
        out_lines.append(f"vt {u:.6f} {v:.6f}")
    for nx, ny, nz in vn_list:
        out_lines.append(f"vn {nx:.6f} {ny:.6f} {nz:.6f}")

    out_lines.append(f"usemtl {mesh['material']}")
    out_lines.append("s off")
    for (v1, v2, v3), (t1, t2, t3), ni in face_records:
        out_lines.append(f"f {v1}/{t1}/{ni} {v2}/{t2}/{ni} {v3}/{t3}/{ni}")
    out_lines.append("")

    path.write_text("\n".join(out_lines), encoding="utf-8", newline="\n")


# ---------------------------------------------------------------------------
# Independent OBJ/MTL parser & mathematical verifier
# ---------------------------------------------------------------------------
def parse_obj_file(obj_path: Path) -> dict[str, Any]:
    verts: list[tuple[float, float, float]] = []
    uvs: list[tuple[float, float]] = []
    normals: list[tuple[float, float, float]] = []
    faces: list[dict[str, Any]] = []
    mtllibs: list[str] = []
    used_materials: list[str] = []
    current_mtl = None

    for raw_line in obj_path.read_text(encoding="utf-8").splitlines():
        line = raw_line.strip()
        if not line or line.startswith("#"):
            continue
        parts = line.split()
        tag = parts[0]
        if tag == "v":
            verts.append((float(parts[1]), float(parts[2]), float(parts[3])))
        elif tag == "vt":
            uvs.append((float(parts[1]), float(parts[2])))
        elif tag == "vn":
            normals.append((float(parts[1]), float(parts[2]), float(parts[3])))
        elif tag == "mtllib":
            mtllibs.append(" ".join(parts[1:]))
        elif tag == "usemtl":
            current_mtl = parts[1]
            if current_mtl not in used_materials:
                used_materials.append(current_mtl)
        elif tag == "f":
            tokens = parts[1:]
            parsed_corners = []
            for tok in tokens:
                segs = tok.split("/")
                vi = int(segs[0]) - 1
                ti = (int(segs[1]) - 1) if len(segs) > 1 and segs[1] else None
                ni = (int(segs[2]) - 1) if len(segs) > 2 and segs[2] else None
                parsed_corners.append((vi, ti, ni))
            for k in range(1, len(parsed_corners) - 1):
                c0, c1, c2 = parsed_corners[0], parsed_corners[k], parsed_corners[k + 1]
                faces.append(
                    {
                        "v": (c0[0], c1[0], c2[0]),
                        "vt": (c0[1], c1[1], c2[1]),
                        "vn": (c0[2], c1[2], c2[2]),
                        "mtl": current_mtl,
                    }
                )

    return {
        "verts": verts,
        "uvs": uvs,
        "normals": normals,
        "faces": faces,
        "mtllibs": mtllibs,
        "used_materials": used_materials,
    }


def parse_mtl_file(mtl_path: Path) -> dict[str, dict[str, Any]]:
    materials: dict[str, dict[str, Any]] = {}
    cur = None
    for raw_line in mtl_path.read_text(encoding="utf-8").splitlines():
        line = raw_line.strip()
        if not line or line.startswith("#"):
            continue
        parts = line.split()
        tag = parts[0]
        if tag == "newmtl":
            cur = parts[1]
            materials[cur] = {}
        elif cur is not None and tag in ("Ka", "Kd", "Ks", "Ke"):
            materials[cur][tag] = [float(x) for x in parts[1:4]]
        elif cur is not None and tag in ("Ns", "d", "illum"):
            materials[cur][tag] = float(parts[1])
    return materials


def tri_aabb_intersect_sat(
    p0: tuple[float, float, float],
    p1: tuple[float, float, float],
    p2: tuple[float, float, float],
    box_min: tuple[float, float, float],
    box_max: tuple[float, float, float],
    eps: float = 1e-9,
) -> bool:
    """Exact 13-axis Separating Axis Theorem test (Akenine-Moller 2001) for triangle vs AABB."""
    c = (
        0.5 * (box_min[0] + box_max[0]),
        0.5 * (box_min[1] + box_max[1]),
        0.5 * (box_min[2] + box_max[2]),
    )
    h = (
        0.5 * (box_max[0] - box_min[0]),
        0.5 * (box_max[1] - box_min[1]),
        0.5 * (box_max[2] - box_min[2]),
    )
    v0 = v_sub(p0, c)
    v1 = v_sub(p1, c)
    v2 = v_sub(p2, c)
    edges = (v_sub(v1, v0), v_sub(v2, v1), v_sub(v0, v2))
    unit_axes = ((1.0, 0.0, 0.0), (0.0, 1.0, 0.0), (0.0, 0.0, 1.0))

    for e in edges:
        for u in unit_axes:
            axis = v_cross(u, e)
            if v_dot(axis, axis) <= 1e-18:
                continue
            d0 = v_dot(v0, axis)
            d1 = v_dot(v1, axis)
            d2 = v_dot(v2, axis)
            r = h[0] * abs(axis[0]) + h[1] * abs(axis[1]) + h[2] * abs(axis[2])
            if max(d0, d1, d2) < -r - eps or min(d0, d1, d2) > r + eps:
                return False

    for k in range(3):
        if max(v0[k], v1[k], v2[k]) < -h[k] - eps or min(v0[k], v1[k], v2[k]) > h[k] + eps:
            return False

    n = v_cross(edges[0], edges[1])
    if v_dot(n, n) > 1e-18:
        d = v_dot(n, v0)
        r = h[0] * abs(n[0]) + h[1] * abs(n[1]) + h[2] * abs(n[2])
        if d < -r - eps or d > r + eps:
            return False

    return True


def point_to_rect_2d_dist(x: float, y: float, hx: float, hy: float) -> float:
    dx = max(0.0, abs(x) - hx)
    dy = max(0.0, abs(y) - hy)
    return math.hypot(dx, dy)


def segment_to_rect_2d_dist(
    a: tuple[float, float], b: tuple[float, float], hx: float, hy: float
) -> float:
    """Exact minimum 2D Euclidean distance from segment AB to centered rectangle [-hx,hx]x[-hy,hy]."""
    dx = b[0] - a[0]
    dy = b[1] - a[1]
    t0, t1 = 0.0, 1.0
    for p, q in (
        (-dx, a[0] + hx),
        (dx, hx - a[0]),
        (-dy, a[1] + hy),
        (dy, hy - a[1]),
    ):
        if abs(p) <= 1e-15:
            if q < 0.0:
                t0, t1 = 1.0, 0.0
                break
        else:
            r = q / p
            if p < 0.0:
                t0 = max(t0, r)
            else:
                t1 = min(t1, r)
    if t0 <= t1:
        return 0.0

    best = min(point_to_rect_2d_dist(a[0], a[1], hx, hy), point_to_rect_2d_dist(b[0], b[1], hx, hy))
    seg_len2 = dx * dx + dy * dy
    if seg_len2 > 1e-15:
        for cx in (-hx, hx):
            for cy in (-hy, hy):
                t = max(0.0, min(1.0, ((cx - a[0]) * dx + (cy - a[1]) * dy) / seg_len2))
                px = a[0] + t * dx
                py = a[1] + t * dy
                best = min(best, math.hypot(px - cx, py - cy))
    return best


def point_in_rim_analytic(pt: tuple[float, float, float], spec: dict[str, float]) -> bool:
    """Exact analytical solid-membership test for the chamfered bezel rim."""
    x, y, z = abs(pt[0]), abs(pt[1]), pt[2]
    if z < spec["z_bottom"] or z > spec["z_top"]:
        return False
    if x < spec["in_hx"] and y < spec["in_hy"] and (x + y) < spec["in_d"]:
        return False
    if z >= spec["z_shoulder"]:
        ox, oy, od = spec["out_hx"], spec["out_hy"], spec["out_d"]
    else:
        t = (spec["z_shoulder"] - z) / (spec["z_shoulder"] - spec["z_bottom"])
        ox = spec["out_hx"] + t * (spec["lip_hx"] - spec["out_hx"])
        oy = spec["out_hy"] + t * (spec["lip_hy"] - spec["out_hy"])
        od = spec["out_d"] + t * (spec["lip_d"] - spec["out_d"])
    return x <= ox and y <= oy and (x + y) <= od


def analytical_rim_volume_cm3(spec: dict[str, float]) -> float:
    def oct_area(hx: float, hy: float, d: float) -> float:
        c = hx + hy - d
        return 4.0 * hx * hy - 2.0 * c * c

    a_in = oct_area(spec["in_hx"], spec["in_hy"], spec["in_d"])
    a_out = oct_area(spec["out_hx"], spec["out_hy"], spec["out_d"])
    h_upper = spec["z_top"] - spec["z_shoulder"]
    v_upper = (a_out - a_in) * h_upper

    def a_outer_at(t: float) -> float:
        hx = spec["out_hx"] + t * (spec["lip_hx"] - spec["out_hx"])
        hy = spec["out_hy"] + t * (spec["lip_hy"] - spec["out_hy"])
        d = spec["out_d"] + t * (spec["lip_d"] - spec["out_d"])
        return oct_area(hx, hy, d)

    avg_a_outer = (a_outer_at(0.0) + 4.0 * a_outer_at(0.5) + a_outer_at(1.0)) / 6.0
    h_lower = spec["z_shoulder"] - spec["z_bottom"]
    v_lower = (avg_a_outer - a_in) * h_lower
    return v_upper + v_lower


def verify_rim_obj(
    obj_path: Path,
    mtl_path: Path,
    spec_for_analytic: dict[str, float] | None = None,
) -> dict[str, Any]:
    """Independently parse OBJ/MTL and evaluate all geometry, fit, rotation, normal, and budget assertions."""
    parsed = parse_obj_file(obj_path)
    materials = parse_mtl_file(mtl_path)
    verts = parsed["verts"]
    uvs = parsed["uvs"]
    normals = parsed["normals"]
    faces = parsed["faces"]

    non_finite = sum(1 for v in verts for c in v if not math.isfinite(c))
    xs = [v[0] for v in verts]
    ys = [v[1] for v in verts]
    zs = [v[2] for v in verts]
    aabb_min = [min(xs), min(ys), min(zs)]
    aabb_max = [max(xs), max(ys), max(zs)]

    deg_faces = 0
    dup_faces = 0
    zero_uv_faces = 0
    vn_mismatch_faces = 0
    min_tri_area = float("inf")
    max_tri_area = 0.0
    min_edge_len = float("inf")
    signed_vol = 0.0
    seen_undirected_tris: set[tuple[int, int, int]] = set()
    directed_edges: dict[tuple[int, int], int] = {}
    undirected_edges: set[tuple[int, int]] = set()
    outward_sample_ok = 0
    outward_sample_fail = 0

    for f in faces:
        i0, i1, i2 = f["v"]
        tri_key = tuple(sorted((i0, i1, i2)))
        if tri_key in seen_undirected_tris:
            dup_faces += 1
        seen_undirected_tris.add(tri_key)

        p0, p1, p2 = verts[i0], verts[i1], verts[i2]
        e01 = v_sub(p1, p0)
        e12 = v_sub(p2, p1)
        e20 = v_sub(p0, p2)
        min_edge_len = min(min_edge_len, v_len(e01), v_len(e12), v_len(e20))

        cross = v_cross(e01, v_sub(p2, p0))
        area = 0.5 * v_len(cross)
        min_tri_area = min(min_tri_area, area)
        max_tri_area = max(max_tri_area, area)
        if area <= 1e-6 or len({i0, i1, i2}) < 3:
            deg_faces += 1
        else:
            ng = v_norm(cross)
            if all(ni is not None for ni in f["vn"]):
                if any(v_dot(ng, normals[ni]) < 0.999 for ni in f["vn"]):
                    vn_mismatch_faces += 1
            if spec_for_analytic is not None:
                cent = ((p0[0] + p1[0] + p2[0]) / 3.0, (p0[1] + p1[1] + p2[1]) / 3.0, (p0[2] + p1[2] + p2[2]) / 3.0)
                eps_step = 1e-2
                p_out = v_add(cent, v_scale(ng, eps_step))
                p_in = v_add(cent, v_scale(ng, -eps_step))
                if (not point_in_rim_analytic(p_out, spec_for_analytic)) and point_in_rim_analytic(p_in, spec_for_analytic):
                    outward_sample_ok += 1
                else:
                    outward_sample_fail += 1

        signed_vol += v_dot(p0, v_cross(p1, p2)) / 6.0

        if all(ti is not None for ti in f["vt"]):
            u0, u1, u2 = uvs[f["vt"][0]], uvs[f["vt"][1]], uvs[f["vt"][2]]
            uv_area = 0.5 * abs((u1[0] - u0[0]) * (u2[1] - u0[1]) - (u2[0] - u0[0]) * (u1[1] - u0[1]))
            if uv_area <= 1e-10:
                zero_uv_faces += 1

        for u, v in ((i0, i1), (i1, i2), (i2, i0)):
            directed_edges[(u, v)] = directed_edges.get((u, v), 0) + 1
            undirected_edges.add((min(u, v), max(u, v)))

    duplicate_directed_edges = sum(1 for cnt in directed_edges.values() if cnt != 1)
    unmatched_boundary_edges = sum(1 for (u, v) in directed_edges if (v, u) not in directed_edges)
    euler_chi = len(verts) - len(undirected_edges) + len(faces)

    rotation_results: dict[str, Any] = {}
    for yaw_deg in (0.0, 90.0):
        rot_verts = [rotate_z_deg(v, yaw_deg) for v in verts]
        sx = SLAB_HALF_X if yaw_deg == 0.0 else SLAB_HALF_Y
        sy = SLAB_HALF_Y if yaw_deg == 0.0 else SLAB_HALF_X
        slab_min = (-sx, -sy, SLAB_Z_MIN_LOCAL)
        slab_max = (sx, sy, SLAB_Z_MAX_LOCAL)

        sat_hits = 0
        min_xy_clear = float("inf")
        for f in faces:
            p0, p1, p2 = rot_verts[f["v"][0]], rot_verts[f["v"][1]], rot_verts[f["v"][2]]
            if tri_aabb_intersect_sat(p0, p1, p2, slab_min, slab_max):
                sat_hits += 1
            for a_pt, b_pt in ((p0, p1), (p1, p2), (p2, p0)):
                d_xy = segment_to_rect_2d_dist((a_pt[0], a_pt[1]), (b_pt[0], b_pt[1]), sx, sy)
                min_xy_clear = min(min_xy_clear, d_xy)

        rxs = [v[0] for v in rot_verts]
        rys = [v[1] for v in rot_verts]
        rzs = [v[2] for v in rot_verts]
        inside_verts = [v for v in rot_verts if abs(v[0]) < sx and abs(v[1]) < sy]
        max_pen_x = max((sx - abs(v[0]) for v in inside_verts), default=0.0)
        max_pen_y = max((sy - abs(v[1]) for v in inside_verts), default=0.0)

        rotation_results[f"yaw_{int(yaw_deg)}"] = {
            "yaw_deg": yaw_deg,
            "slab_local_aabb_cm": {"min": list(slab_min), "max": list(slab_max)},
            "rim_local_aabb_cm": {
                "min": [min(rxs), min(rys), min(rzs)],
                "max": [max(rxs), max(rys), max(rzs)],
            },
            "sat_intersecting_triangles": sat_hits,
            "min_xy_clearance_to_slab_cm": round(min_xy_clear, 6),
            "max_xy_penetration_into_slab_cm": [round(max_pen_x, 6), round(max_pen_y, 6)],
            "clears_slab": sat_hits == 0 and min_xy_clear > 0.0,
            "clears_ceiling": max(rzs) < 0.0,
            "ceiling_clearance_cm": round(0.0 - max(rzs), 6),
            "clears_spotlight_origin": min(rzs) > SPOT_Z_LOCAL,
            "spotlight_vertical_clearance_cm": round(min(rzs) - SPOT_Z_LOCAL, 6),
        }

    used_mtls = parsed["used_materials"]
    single_shared_finish = len(used_mtls) == 1 and used_mtls[0] == MATERIAL_SLOT
    mtl_def = materials.get(used_mtls[0], {}) if used_mtls else {}
    ke = mtl_def.get("Ke", [1.0, 1.0, 1.0])
    nonemissive_mtl = all(abs(c) <= 1e-9 for c in ke)

    tri_count = len(faces)
    assertions = {
        "finite_vertices": non_finite == 0,
        "within_tri_budget_le_96": tri_count <= MAX_TRIS_PER_RIM,
        "no_degenerate_faces": deg_faces == 0,
        "no_duplicate_faces": dup_faces == 0,
        "no_degenerate_uv_faces": zero_uv_faces == 0,
        "watertight_closed_manifold": duplicate_directed_edges == 0 and unmatched_boundary_edges == 0 and euler_chi == 0,
        "positive_signed_volume_outward": signed_vol > 0.0,
        "stored_normals_match_geometry": vn_mismatch_faces == 0,
        "analytic_outward_normals_all_faces": (outward_sample_fail == 0 and outward_sample_ok == tri_count)
        if spec_for_analytic is not None
        else True,
        "single_shared_finish": single_shared_finish,
        "nonemissive_finish": nonemissive_mtl,
        "opening_clears_slab_yaw_0": rotation_results["yaw_0"]["clears_slab"],
        "opening_clears_slab_yaw_90": rotation_results["yaw_90"]["clears_slab"],
        "ceiling_clearance_yaw_0": rotation_results["yaw_0"]["clears_ceiling"],
        "ceiling_clearance_yaw_90": rotation_results["yaw_90"]["clears_ceiling"],
        "spotlight_clearance_both_rotations": rotation_results["yaw_0"]["clears_spotlight_origin"]
        and rotation_results["yaw_90"]["clears_spotlight_origin"],
    }
    failed_assertions = [k for k, ok in assertions.items() if not ok]

    result: dict[str, Any] = {
        "obj_file": obj_path.name,
        "verdict": "PASS" if not failed_assertions else "REJECT",
        "failed_assertions": failed_assertions,
        "assertions": assertions,
        "metrics": {
            "vertex_count": len(verts),
            "triangle_count": tri_count,
            "total_triangles_at_10_spots": tri_count * OBSERVED_INTERIOR_SPOTS,
            "undirected_edge_count": len(undirected_edges),
            "euler_characteristic": euler_chi,
            "duplicate_directed_edges": duplicate_directed_edges,
            "unmatched_boundary_edges": unmatched_boundary_edges,
            "degenerate_faces": deg_faces,
            "duplicate_faces": dup_faces,
            "zero_uv_faces": zero_uv_faces,
            "vn_mismatch_faces": vn_mismatch_faces,
            "outward_sample_ok": outward_sample_ok,
            "outward_sample_fail": outward_sample_fail,
            "min_triangle_area_cm2": round(min_tri_area, 6),
            "max_triangle_area_cm2": round(max_tri_area, 6),
            "min_edge_length_cm": round(min_edge_len, 6),
            "signed_volume_cm3": round(signed_vol, 6),
            "local_aabb_min_cm": aabb_min,
            "local_aabb_max_cm": aabb_max,
            "local_extents_cm": [aabb_max[k] - aabb_min[k] for k in range(3)],
            "used_materials": used_mtls,
            "mtl_ke": ke,
        },
        "rotations": rotation_results,
    }
    if spec_for_analytic is not None:
        v_ana = analytical_rim_volume_cm3(spec_for_analytic)
        result["metrics"]["analytical_volume_cm3"] = round(v_ana, 6)
        result["metrics"]["volume_error_cm3"] = round(abs(signed_vol - v_ana), 9)
    return result


# ---------------------------------------------------------------------------
# Dimensioned CPU Diagrams (SVG + Pillow PNG)
# ---------------------------------------------------------------------------
def build_svg_diagram(
    grid: dict[str, Any],
    cand_report: dict[str, Any],
    neg_int_report: dict[str, Any],
    neg_deg_report: dict[str, Any],
    layout: dict[str, Any],
) -> str:
    W, H = 1800, 1180

    def poly_str(pts: list[tuple[float, float]]) -> str:
        return " ".join(f"{x:.2f},{y:.2f}" for x, y in pts)

    def map_plan0(x: float, y: float) -> tuple[float, float]:
        return (360.0 + x * 2.5, 345.0 - y * 2.5)

    def map_plan90(x: float, y: float) -> tuple[float, float]:
        rx, ry, _ = rotate_z_deg((x, y, 0.0), 90.0)
        return (845.0 + rx * 1.45, 340.0 - ry * 1.45)

    out_xy = octagon_ring_xy(RIM_SPEC["out_hx"], RIM_SPEC["out_hy"], RIM_SPEC["out_d"])
    lip_xy = octagon_ring_xy(RIM_SPEC["lip_hx"], RIM_SPEC["lip_hy"], RIM_SPEC["lip_d"])
    in_xy = octagon_ring_xy(RIM_SPEC["in_hx"], RIM_SPEC["in_hy"], RIM_SPEC["in_d"])
    slab_xy = [
        (SLAB_HALF_X, -SLAB_HALF_Y),
        (SLAB_HALF_X, SLAB_HALF_Y),
        (-SLAB_HALF_X, SLAB_HALF_Y),
        (-SLAB_HALF_X, -SLAB_HALF_Y),
    ]

    def map_sec(u: float, z: float) -> tuple[float, float]:
        return (1440.0 + u * 5.4, 185.0 - z * 5.4)

    sec_right = [
        map_sec(RIM_SPEC["in_hy"], RIM_SPEC["z_top"]),
        map_sec(RIM_SPEC["out_hy"], RIM_SPEC["z_top"]),
        map_sec(RIM_SPEC["out_hy"], RIM_SPEC["z_shoulder"]),
        map_sec(RIM_SPEC["lip_hy"], RIM_SPEC["z_bottom"]),
        map_sec(RIM_SPEC["in_hy"], RIM_SPEC["z_bottom"]),
    ]
    sec_left = [
        map_sec(-RIM_SPEC["in_hy"], RIM_SPEC["z_top"]),
        map_sec(-RIM_SPEC["out_hy"], RIM_SPEC["z_top"]),
        map_sec(-RIM_SPEC["out_hy"], RIM_SPEC["z_shoulder"]),
        map_sec(-RIM_SPEC["lip_hy"], RIM_SPEC["z_bottom"]),
        map_sec(-RIM_SPEC["in_hy"], RIM_SPEC["z_bottom"]),
    ]

    def map_keel(x: float, y: float) -> tuple[float, float]:
        return (555.0 + x * 0.082, 895.0 - y * 0.056)

    def map_neg(x: float, y: float) -> tuple[float, float]:
        return (1440.0 + x * 2.2, 785.0 - y * 2.2)

    neg_out_xy = octagon_ring_xy(NEG_INTERSECTING_SPEC["out_hx"], NEG_INTERSECTING_SPEC["out_hy"], NEG_INTERSECTING_SPEC["out_d"])
    neg_in_xy = octagon_ring_xy(NEG_INTERSECTING_SPEC["in_hx"], NEG_INTERSECTING_SPEC["in_hy"], NEG_INTERSECTING_SPEC["in_d"])

    svg = [
        f'<svg xmlns="http://www.w3.org/2000/svg" width="{W}" height="{H}" viewBox="0 0 {W} {H}">',
        "<style>",
        "  text { font-family: 'DejaVu Sans', Arial, sans-serif; fill: #e6e9f2; }",
        "  .mono { font-family: 'DejaVu Sans Mono', monospace; }",
        "  .title { font-size: 22px; font-weight: bold; fill: #f5f7fc; }",
        "  .sub { font-size: 13px; fill: #aab4cc; }",
        "  .hdr { font-size: 15px; font-weight: bold; fill: #cfe2ff; }",
        "  .dim { font-size: 12px; fill: #9ad8ff; }",
        "  .warn { font-size: 12px; fill: #ff9c9c; font-weight: bold; }",
        "  .ok { font-size: 12px; fill: #8ef2b2; font-weight: bold; }",
        "  .small { font-size: 11px; fill: #c6cfe0; }",
        "</style>",
        f'<rect width="{W}" height="{H}" fill="#0f121a"/>',
        '<rect x="30" y="18" width="1740" height="62" rx="8" fill="#171c29" stroke="#313d59" stroke-width="1.5"/>',
        '<text x="50" y="45" class="title">Keel No-Pack Ceiling Light Inset Rim — Dimensioned CPU Engineering Diagram (Offline Prototype)</text>',
        f'<text x="50" y="67" class="sub mono">Mesh: {MESH_NAME} | 80 tris/rim (&lt;=96) | 10 interior spots = 800 tris total | Finish: {MATERIAL_SLOT} (nonemissive) | Base: {BASE_COMMIT[:12]} | Active Keel UNCHANGED</text>',
        '<rect x="30" y="95" width="1050" height="500" rx="8" fill="#141925" stroke="#2a344c" stroke-width="1.5"/>',
        '<rect x="1110" y="95" width="660" height="500" rx="8" fill="#141925" stroke="#2a344c" stroke-width="1.5"/>',
        '<rect x="30" y="620" width="1050" height="535" rx="8" fill="#141925" stroke="#2a344c" stroke-width="1.5"/>',
        '<rect x="1110" y="620" width="660" height="535" rx="8" fill="#141925" stroke="#2a344c" stroke-width="1.5"/>',
        '<text x="48" y="122" class="hdr">A. Plan Views (XY, cm) — Opening Clears 160x50 cm Glow Slab in Both Source Rotations</text>',
        '<text x="48" y="142" class="small">Pivot (0,0,0) = ceiling underside (At.X, At.Y, CeilingZ=1500 cm). Units: 1 unit = 1 cm. +X length, +Y width, +Z up.</text>',
        '<text x="275" y="175" class="hdr">Yaw = 0 deg (5 spots)</text>',
        f'<polygon points="{poly_str([map_plan0(x, y) for x, y in out_xy])}" fill="#352a45" stroke="#b99ae8" stroke-width="2"/>',
        f'<polygon points="{poly_str([map_plan0(x, y) for x, y in lip_xy])}" fill="none" stroke="#856ea8" stroke-width="1.2" stroke-dasharray="5,4"/>',
        f'<polygon points="{poly_str([map_plan0(x, y) for x, y in in_xy])}" fill="#101521" stroke="#66e0a3" stroke-width="2"/>',
        f'<polygon points="{poly_str([map_plan0(x, y) for x, y in slab_xy])}" fill="#ffe299" fill-opacity="0.32" stroke="#ffd166" stroke-width="2"/>',
        '<line x1="348" y1="345" x2="372" y2="345" stroke="#ff6b6b" stroke-width="1.5"/>',
        '<line x1="360" y1="333" x2="360" y2="357" stroke="#ff6b6b" stroke-width="1.5"/>',
        '<text x="368" y="339" class="small" fill="#ff9e9e">(0,0)</text>',
        '<line x1="70" y1="540" x2="132" y2="540" stroke="#ff6b6b" stroke-width="2"/>',
        '<text x="137" y="544" class="small" fill="#ff9e9e">+X</text>',
        '<line x1="70" y1="540" x2="70" y2="485" stroke="#66e0a3" stroke-width="2"/>',
        '<text x="62" y="477" class="small" fill="#8ef2b2">+Y</text>',
        '<line x1="130" y1="210" x2="590" y2="210" stroke="#9ad8ff" stroke-width="1.2"/>',
        '<line x1="130" y1="204" x2="130" y2="252" stroke="#9ad8ff" stroke-width="1" stroke-dasharray="3,3"/>',
        '<line x1="590" y1="204" x2="590" y2="252" stroke="#9ad8ff" stroke-width="1" stroke-dasharray="3,3"/>',
        '<text x="292" y="203" class="dim mono">Outer X = 184.0 cm</text>',
        '<line x1="152.5" y1="476" x2="567.5" y2="476" stroke="#66e0a3" stroke-width="1.2"/>',
        '<line x1="152.5" y1="415" x2="152.5" y2="482" stroke="#66e0a3" stroke-width="1" stroke-dasharray="3,3"/>',
        '<line x1="567.5" y1="415" x2="567.5" y2="482" stroke="#66e0a3" stroke-width="1" stroke-dasharray="3,3"/>',
        '<text x="220" y="495" class="ok mono">Inner Opening X = 166.0 cm (Slab 160.0)</text>',
        '<line x1="618" y1="252.5" x2="618" y2="437.5" stroke="#9ad8ff" stroke-width="1.2"/>',
        '<line x1="590" y1="252.5" x2="624" y2="252.5" stroke="#9ad8ff" stroke-width="1" stroke-dasharray="3,3"/>',
        '<line x1="590" y1="437.5" x2="624" y2="437.5" stroke="#9ad8ff" stroke-width="1" stroke-dasharray="3,3"/>',
        '<text x="626" y="340" class="dim mono">74.0</text>',
        '<text x="626" y="356" class="dim mono">cm Y</text>',
        '<text x="168" y="526" class="ok mono">Clearance: +3.0 cm X, +3.0 cm Y, +2.83 cm 45-deg corner | Wall = 9.0 cm | Bevel = 4.0 cm</text>',
        '<text x="168" y="546" class="small mono">Existing Glow Slab (yellow): 160.0 x 50.0 x 6.0 cm ([-80,+80] x [-25,+25] x [-9,-3])</text>',
        '<text x="168" y="566" class="small mono">Rim Outer: 184x74 cm (chamfer 7 cm) | Inner Hole: 166x56 cm (chamfer 2 cm) | SAT hits: 0/80</text>',
        '<text x="765" y="175" class="hdr">Yaw = 90 deg (5 spots)</text>',
        f'<polygon points="{poly_str([map_plan90(x, y) for x, y in out_xy])}" fill="#352a45" stroke="#b99ae8" stroke-width="2"/>',
        f'<polygon points="{poly_str([map_plan90(x, y) for x, y in lip_xy])}" fill="none" stroke="#856ea8" stroke-width="1.2" stroke-dasharray="5,4"/>',
        f'<polygon points="{poly_str([map_plan90(x, y) for x, y in in_xy])}" fill="#101521" stroke="#66e0a3" stroke-width="2"/>',
        f'<polygon points="{poly_str([map_plan90(x, y) for x, y in slab_xy])}" fill="#ffe299" fill-opacity="0.32" stroke="#ffd166" stroke-width="2"/>',
        '<line x1="835" y1="340" x2="855" y2="340" stroke="#ff6b6b" stroke-width="1.5"/>',
        '<line x1="845" y1="330" x2="845" y2="350" stroke="#ff6b6b" stroke-width="1.5"/>',
        '<text x="845" y="324" text-anchor="middle" class="small" fill="#ff9e9e">(0,0)</text>',
        '<line x1="774" y1="206.6" x2="774" y2="473.4" stroke="#9ad8ff" stroke-width="1.2"/>',
        '<line x1="768" y1="206.6" x2="796" y2="206.6" stroke="#9ad8ff" stroke-width="1" stroke-dasharray="3,3"/>',
        '<line x1="768" y1="473.4" x2="796" y2="473.4" stroke="#9ad8ff" stroke-width="1" stroke-dasharray="3,3"/>',
        '<text x="724" y="336" class="dim mono">184.0</text>',
        '<text x="724" y="352" class="dim mono">cm Y</text>',
        '<text x="920" y="255" class="dim mono">Outer Y = 184 cm</text>',
        '<text x="920" y="275" class="ok mono">Inner Y = 166 cm</text>',
        '<text x="920" y="295" class="small mono">Slab Y  = 160 cm</text>',
        '<text x="920" y="335" class="dim mono">Outer X = 74 cm</text>',
        '<text x="920" y="355" class="ok mono">Inner X = 56 cm</text>',
        '<text x="920" y="375" class="small mono">Slab X  = 50 cm</text>',
        '<text x="920" y="415" class="ok mono">SAT hits: 0/80</text>',
        '<text x="920" y="435" class="ok mono">Min XY: 2.83 cm</text>',
        '<text x="1128" y="122" class="hdr">B. Cross-Section Elevation (YZ at X=0, cm) — Ceiling &amp; Spot Clearance</text>',
        '<text x="1128" y="142" class="small">1:1 scale (5.4 px/cm). Ceiling Z=0 (1500 world), 0.5 cm gap, slab [-9,-3], rim [-11,-0.5], spot Z=-40.</text>',
        '<rect x="1150" y="155" width="580" height="30" fill="#232b3e" stroke="#6d7c9e" stroke-width="1.5"/>',
        '<text x="1295" y="175" class="small mono">CEILING BLOCK (Z = 1500..1600 cm world)</text>',
        '<line x1="1145" y1="185" x2="1735" y2="185" stroke="#9ad8ff" stroke-width="1.4" stroke-dasharray="6,4"/>',
        '<text x="1116" y="182" class="dim mono">Z=0</text>',
        f'<polygon points="{poly_str(sec_left)}" fill="#3e3152" stroke="#c8abff" stroke-width="2"/>',
        f'<polygon points="{poly_str(sec_right)}" fill="#3e3152" stroke="#c8abff" stroke-width="2"/>',
        f'<rect x="{map_sec(-SLAB_HALF_Y, SLAB_Z_MAX_LOCAL)[0]:.2f}" y="{map_sec(-SLAB_HALF_Y, SLAB_Z_MAX_LOCAL)[1]:.2f}" '
        f'width="{(2 * SLAB_HALF_Y) * 5.4:.2f}" height="{(SLAB_Z_MAX_LOCAL - SLAB_Z_MIN_LOCAL) * 5.4:.2f}" '
        'fill="#ffd166" fill-opacity="0.45" stroke="#ffd166" stroke-width="2"/>',
        '<text x="1372" y="222" class="small mono" fill="#fff2cc">GLOW SLAB 50x6 cm</text>',
        '<line x1="1615" y1="198" x2="1615" y2="188" stroke="#66e0a3" stroke-width="1.8"/>',
        '<line x1="1640" y1="205" x2="1660" y2="205" stroke="#66e0a3" stroke-width="1.8"/>',
        '<line x1="1630" y1="234" x2="1644" y2="248" stroke="#66e0a3" stroke-width="1.8"/>',
        '<line x1="1605" y1="245" x2="1605" y2="264" stroke="#66e0a3" stroke-width="1.8"/>',
        '<line x1="1591" y1="215" x2="1578" y2="215" stroke="#66e0a3" stroke-width="1.8"/>',
        '<circle cx="1440" cy="401" r="8" fill="#ffd166" stroke="#ffffff" stroke-width="1.5"/>',
        '<line x1="1440" y1="409" x2="1280" y2="545" stroke="#ffd166" stroke-width="1.2" stroke-dasharray="5,4"/>',
        '<line x1="1440" y1="409" x2="1600" y2="545" stroke="#ffd166" stroke-width="1.2" stroke-dasharray="5,4"/>',
        '<line x1="1440" y1="409" x2="1365" y2="545" stroke="#ff9f43" stroke-width="1" stroke-dasharray="3,3"/>',
        '<line x1="1440" y1="409" x2="1515" y2="545" stroke="#ff9f43" stroke-width="1" stroke-dasharray="3,3"/>',
        '<text x="1456" y="405" class="dim mono">SpotLight (0, 0, -40 cm = 1460 world)</text>',
        '<text x="1456" y="423" class="small mono">250 cd | 28/58 deg | R=1800 | NoShadow</text>',
        '<text x="1128" y="275" class="ok mono">Ceiling gap: +0.5 cm (Z_max = -0.5)</text>',
        '<text x="1128" y="295" class="ok mono">Rim Z: [-11.0, -0.5] cm (H = 10.5)</text>',
        '<text x="1128" y="315" class="dim mono">Slab Z: [-9.0, -3.0] cm (H = 6.0)</text>',
        '<text x="1128" y="335" class="ok mono">Side gap: +3.0 cm | Lip below: 2.0 cm</text>',
        '<text x="1128" y="355" class="ok mono">Spot clearance below rim: +29.0 cm</text>',
        '<text x="1128" y="375" class="small mono">Green ticks: 80/80 outward normals</text>',
        '<text x="1128" y="568" class="small mono">Lowest rim Z = 1489.0 cm (14.89 m above floor, 7.89 m above highest deck; NoCollision)</text>',
        '<text x="48" y="647" class="hdr">C. Keel Interior Light Grid (104 m x 72 m) — Observed 10 Interior Spots vs 2 Excluded Canopy/Wall Cells</text>',
        '<text x="48" y="667" class="small">4x3 grid (2600x2400 cm pitch). 10 placed spots (5 Yaw=0, 5 Yaw=90) != separate 28 BuildKeelDepth lamps.</text>',
    ]

    ax0, ay0 = map_keel(-5200.0, 3600.0)
    ax1, ay1 = map_keel(5200.0, -3600.0)
    svg.append(f'<rect x="{ax0:.1f}" y="{ay0:.1f}" width="{ax1 - ax0:.1f}" height="{ay1 - ay0:.1f}" fill="#101521" stroke="#5c6c91" stroke-width="1.8"/>')

    for blk in layout["blocks"]:
        if blk["min"][2] >= 1500.0 or blk["max"][2] < 1490.0:
            continue
        if blk["min"][0] <= -5200.0 and blk["max"][0] >= 5200.0 and (blk["min"][1] >= 3600.0 or blk["max"][1] <= -3600.0):
            continue
        if blk["min"][1] <= -3600.0 and blk["max"][1] >= 3600.0 and (blk["min"][0] >= 5200.0 or blk["max"][0] <= -5200.0):
            continue
        bx0, by0 = map_keel(blk["min"][0], blk["max"][1])
        bx1, by1 = map_keel(blk["max"][0], blk["min"][1])
        svg.append(
            f'<rect x="{bx0:.1f}" y="{by0:.1f}" width="{max(2.0, bx1 - bx0):.1f}" height="{max(2.0, by1 - by0):.1f}" '
            'fill="#2a354d" stroke="#47597d" stroke-width="0.8"/>'
        )

    for side in (-1.0, 1.0):
        cx0, cy0 = map_keel(side * 4300.0 - 600.0, 700.0)
        cx1, cy1 = map_keel(side * 4300.0 + 600.0, -700.0)
        cx_lbl = 0.5 * (cx0 + cx1) + side * 24.0
        svg.append(
            f'<rect x="{cx0:.1f}" y="{cy0:.1f}" width="{cx1 - cx0:.1f}" height="{cy1 - cy0:.1f}" '
            'fill="#ff6b6b" fill-opacity="0.14" stroke="#ff6b6b" stroke-width="1.3" stroke-dasharray="4,3"/>'
        )
        svg.append(f'<rect x="{cx_lbl - 44:.1f}" y="{cy1 + 3:.1f}" width="88" height="17" rx="3" fill="#101521" fill-opacity="0.95"/>')
        svg.append(f'<text x="{cx_lbl:.1f}" y="{cy1 + 15:.1f}" text-anchor="middle" class="warn">Canopy Excl.</text>')

    for sp in grid["placed_spots"]:
        wx, wy = sp["ceiling_mount_cm"][0], sp["ceiling_mount_cm"][1]
        px, py = map_keel(wx, wy)
        is90 = sp["yaw_deg"] == 90.0
        rw, rh = (10.0, 22.0) if is90 else (22.0, 10.0)
        fill_c = "#f5a623" if is90 else "#4da6ff"
        stroke_c = "#ffe0a3" if is90 else "#bfe0ff"
        svg.append(
            f'<rect x="{px - rw/2:.1f}" y="{py - rh/2:.1f}" width="{rw:.1f}" height="{rh:.1f}" rx="2" '
            f'fill="{fill_c}" fill-opacity="0.88" stroke="{stroke_c}" stroke-width="1.5"/>'
        )
        lbl = f"({int(wx)},{int(wy)}) {int(sp['yaw_deg'])}d"
        ly = 716.0 if wy > 0 else (py + 25.0)
        pw = max(112.0, len(lbl) * 6.8 + 10.0)
        svg.append(f'<rect x="{px - pw/2:.1f}" y="{ly - 12.0:.1f}" width="{pw:.1f}" height="16" rx="3" fill="#101521" fill-opacity="0.92"/>')
        svg.append(f'<text x="{px:.1f}" y="{ly:.1f}" text-anchor="middle" class="small mono">{lbl}</text>')

    for ex in grid["excluded_spots"]:
        wx = ex["ceiling_mount_cm"][0]
        px, py = map_keel(wx, ex["ceiling_mount_cm"][1])
        side = -1.0 if wx < 0 else 1.0
        cx0, cy0 = map_keel(side * 4300.0 - 600.0, 700.0)
        cx1, _ = map_keel(side * 4300.0 + 600.0, -700.0)
        cx_lbl = 0.5 * (cx0 + cx1) + side * 24.0
        svg.append(f'<line x1="{px - 8:.1f}" y1="{py - 8:.1f}" x2="{px + 8:.1f}" y2="{py + 8:.1f}" stroke="#ff5c5c" stroke-width="2.5"/>')
        svg.append(f'<line x1="{px + 8:.1f}" y1="{py - 8:.1f}" x2="{px - 8:.1f}" y2="{py + 8:.1f}" stroke="#ff5c5c" stroke-width="2.5"/>')
        svg.append(f'<rect x="{cx_lbl - 46:.1f}" y="{cy0 - 20:.1f}" width="92" height="17" rx="3" fill="#101521" fill-opacity="0.95"/>')
        svg.append(f'<text x="{cx_lbl:.1f}" y="{cy0 - 7:.1f}" text-anchor="middle" class="warn mono">EXCL {int(wx)},0</text>')

    svg.extend([
        '<text x="52" y="1135" class="small mono">Blue=Yaw0(5) | Amber=Yaw90(5) | Red X=Excl(2) | Gray=Ceiling walls/cols | Icons enlarged | Min clear: '
        f'{grid["min_horizontal_wall_column_clearance_cm"]:.0f} cm</text>',
        '<text x="1128" y="647" class="hdr">D. Deliberately Intersecting Negative Control &amp; Verification Summary</text>',
        '<text x="1128" y="667" class="small">neg_ctrl_intersecting_rim.obj: 152x44 cm hole clips slab (-4 cm X, -3 cm Y).</text>',
        f'<polygon points="{poly_str([map_neg(x, y) for x, y in neg_out_xy])}" fill="#45242a" stroke="#ff7a7a" stroke-width="1.8"/>',
        f'<polygon points="{poly_str([map_neg(x, y) for x, y in neg_in_xy])}" fill="#101521" stroke="#ff5252" stroke-width="2"/>',
        f'<polygon points="{poly_str([map_neg(x, y) for x, y in slab_xy])}" fill="#ffd166" fill-opacity="0.28" stroke="#ffd166" stroke-width="2" stroke-dasharray="5,3"/>',
        '<text x="1295" y="790" class="warn mono">SLAB CLIPPED BY RIM (-4 cm X, -3 cm Y)</text>',
        f'<text x="1128" y="895" class="warn mono">NEG_CTRL_INTERSECTING: {neg_int_report["verdict"]} '
        f'(SAT hits: Yaw0={neg_int_report["rotations"]["yaw_0"]["sat_intersecting_triangles"]}/80, '
        f'Yaw90={neg_int_report["rotations"]["yaw_90"]["sat_intersecting_triangles"]}/80)</text>',
        f'<text x="1128" y="917" class="warn mono">NEG_CTRL_DEGENERATE: {neg_deg_report["verdict"]} '
        f'(deg={neg_deg_report["metrics"]["degenerate_faces"]}, dup={neg_deg_report["metrics"]["duplicate_faces"]}, '
        f'bad_edges={neg_deg_report["metrics"]["duplicate_directed_edges"]})</text>',
        '<rect x="1128" y="936" width="624" height="202" rx="6" fill="#101521" stroke="#2d3b58" stroke-width="1.2"/>',
        f'<text x="1144" y="960" class="ok mono">CANDIDATE VERDICT: {cand_report["verdict"]} (all 16/16 offline assertions passed)</text>',
        f'<text x="1144" y="982" class="small mono">Tris/rim: {cand_report["metrics"]["triangle_count"]} (&lt;= 96) | Total @ 10 spots: {cand_report["metrics"]["total_triangles_at_10_spots"]} (&lt;= 960) | Verts: {cand_report["metrics"]["vertex_count"]}</text>',
        f'<text x="1144" y="1002" class="small mono">Topology: Euler V-E+F={cand_report["metrics"]["euler_characteristic"]} (closed genus-1) | 0 deg | 0 dup | 0 open edges</text>',
        f'<text x="1144" y="1022" class="small mono">Volume: +{cand_report["metrics"]["signed_volume_cm3"]:.2f} cm3 (analytic err {cand_report["metrics"]["volume_error_cm3"]:.2e}) | Outward: 80/80</text>',
        f'<text x="1144" y="1042" class="small mono">Finish: 1 slot ({MATERIAL_SLOT} -> MI_SB_ShellSteel), Ke=0 (nonemissive), 0 MIDs</text>',
        '<text x="1144" y="1062" class="small mono">Unchanged: 10 spots, 160x50x6 slabs, 28 depth lamps, SM_LAMP_01 path, canopies</text>',
        '<text x="1144" y="1082" class="small mono">Non-cloning: original Keel chamfered collar (no Fab pack or Spire mesh cloned)</text>',
        '<text x="1144" y="1102" class="small mono">Rollback: 0 active Keel edits today; future hook gated behind -SBNoKeelLampRim</text>',
        '<text x="1144" y="1122" class="small mono">Limit: offline geometry/math only; no aesthetic claim until in-engine QA captures</text>',
        "</svg>",
    ])
    return "\n".join(svg) + "\n"


def render_png_diagram(
    png_path: Path,
    grid: dict[str, Any],
    cand_report: dict[str, Any],
    neg_int_report: dict[str, Any],
    neg_deg_report: dict[str, Any],
    layout: dict[str, Any],
) -> bool:
    """Render a crisp CPU Pillow PNG matching the SVG dimensioned engineering diagram."""
    try:
        from PIL import Image, ImageDraw, ImageFont
    except ImportError:
        return False

    W, H = 1800, 1180
    img = Image.new("RGB", (W, H), (15, 18, 26))
    draw = ImageDraw.Draw(img, "RGBA")

    def load_font(name: str, size: int) -> ImageFont.FreeTypeFont | ImageFont.ImageFont:
        candidates = [
            f"/usr/share/fonts/truetype/dejavu/{name}",
            f"/usr/share/fonts/TTF/{name}",
        ]
        for path in candidates:
            if Path(path).exists():
                return ImageFont.truetype(path, size)
        return ImageFont.load_default()

    f_title = load_font("DejaVuSans-Bold.ttf", 22)
    f_hdr = load_font("DejaVuSans-Bold.ttf", 15)
    f_sub = load_font("DejaVuSansMono.ttf", 12)
    f_small = load_font("DejaVuSans.ttf", 12)
    f_mono = load_font("DejaVuSansMono.ttf", 12)
    f_mono_b = load_font("DejaVuSansMono-Bold.ttf", 12)

    def rrect(box: tuple[int, int, int, int], fill: tuple[int, ...], outline: tuple[int, ...], width: int = 2) -> None:
        draw.rounded_rectangle(box, radius=8, fill=fill, outline=outline, width=width)

    def draw_dashed_line(p0: tuple[float, float], p1: tuple[float, float], fill: tuple[int, ...], dash: float = 6.0, width: int = 1) -> None:
        dx, dy = p1[0] - p0[0], p1[1] - p0[1]
        dist = math.hypot(dx, dy)
        if dist <= 1e-6:
            return
        steps = int(dist / (2.0 * dash)) + 1
        for k in range(steps):
            t0 = (2.0 * k * dash) / dist
            t1 = min(1.0, ((2.0 * k + 1.0) * dash) / dist)
            if t0 >= 1.0:
                break
            draw.line(
                [(p0[0] + dx * t0, p0[1] + dy * t0), (p0[0] + dx * t1, p0[1] + dy * t1)],
                fill=fill,
                width=width,
            )

    def draw_dashed_poly(pts: list[tuple[float, float]], fill: tuple[int, ...], dash: float = 5.0, width: int = 2) -> None:
        for i in range(len(pts)):
            draw_dashed_line(pts[i], pts[(i + 1) % len(pts)], fill=fill, dash=dash, width=width)

    rrect((30, 18, 1770, 80), (23, 28, 41), (49, 61, 89), 2)
    draw.text((50, 26), "Keel No-Pack Ceiling Light Inset Rim — Dimensioned CPU Engineering Diagram (Offline Prototype)", font=f_title, fill=(245, 247, 252))
    draw.text(
        (50, 56),
        f"Mesh: {MESH_NAME} | 80 tris/rim (<=96) | 10 interior spots = 800 tris total | Finish: {MATERIAL_SLOT} (nonemissive) | Base: {BASE_COMMIT[:12]} | Active Keel UNCHANGED",
        font=f_sub,
        fill=(170, 180, 204),
    )

    rrect((30, 95, 1080, 595), (20, 25, 37), (42, 52, 76), 2)
    rrect((1110, 95, 1770, 595), (20, 25, 37), (42, 52, 76), 2)
    rrect((30, 620, 1080, 1155), (20, 25, 37), (42, 52, 76), 2)
    rrect((1110, 620, 1770, 1155), (20, 25, 37), (42, 52, 76), 2)

    out_xy = octagon_ring_xy(RIM_SPEC["out_hx"], RIM_SPEC["out_hy"], RIM_SPEC["out_d"])
    lip_xy = octagon_ring_xy(RIM_SPEC["lip_hx"], RIM_SPEC["lip_hy"], RIM_SPEC["lip_d"])
    in_xy = octagon_ring_xy(RIM_SPEC["in_hx"], RIM_SPEC["in_hy"], RIM_SPEC["in_d"])
    slab_xy = [
        (SLAB_HALF_X, -SLAB_HALF_Y),
        (SLAB_HALF_X, SLAB_HALF_Y),
        (-SLAB_HALF_X, SLAB_HALF_Y),
        (-SLAB_HALF_X, -SLAB_HALF_Y),
    ]

    draw.text((48, 108), "A. Plan Views (XY, cm) — Opening Clears 160x50 cm Glow Slab in Both Source Rotations", font=f_hdr, fill=(207, 226, 255))
    draw.text((48, 130), "Pivot (0,0,0) = ceiling underside (At.X, At.Y, CeilingZ=1500 cm). Units: 1 unit = 1 cm. +X length, +Y width, +Z up.", font=f_small, fill=(198, 207, 224))

    def map_plan0(x: float, y: float) -> tuple[float, float]:
        return (360.0 + x * 2.5, 345.0 - y * 2.5)

    def map_plan90(x: float, y: float) -> tuple[float, float]:
        rx, ry, _ = rotate_z_deg((x, y, 0.0), 90.0)
        return (845.0 + rx * 1.45, 340.0 - ry * 1.45)

    draw.text((280, 162), "Yaw = 0 deg (5 spots)", font=f_hdr, fill=(207, 226, 255))
    draw.polygon([map_plan0(x, y) for x, y in out_xy], fill=(53, 42, 69), outline=(185, 154, 232))
    draw_dashed_poly([map_plan0(x, y) for x, y in lip_xy], fill=(133, 110, 168), dash=5.0, width=1)
    draw.polygon([map_plan0(x, y) for x, y in in_xy], fill=(16, 21, 33), outline=(102, 224, 163))
    draw.polygon([map_plan0(x, y) for x, y in slab_xy], fill=(255, 226, 153, 85), outline=(255, 209, 102))
    draw.line([(348, 345), (372, 345)], fill=(255, 107, 107), width=2)
    draw.line([(360, 333), (360, 357)], fill=(255, 107, 107), width=2)
    draw.text((368, 331), "(0,0)", font=f_mono, fill=(255, 158, 158))

    draw.line([(70, 540), (132, 540)], fill=(255, 107, 107), width=2)
    draw.text((137, 533), "+X", font=f_mono_b, fill=(255, 158, 158))
    draw.line([(70, 540), (70, 485)], fill=(102, 224, 163), width=2)
    draw.text((62, 468), "+Y", font=f_mono_b, fill=(142, 242, 178))

    draw.line([(130, 210), (590, 210)], fill=(154, 216, 255), width=2)
    draw_dashed_line((130, 210), (130, 252), (154, 216, 255), 4.0, 1)
    draw_dashed_line((590, 210), (590, 252), (154, 216, 255), 4.0, 1)
    draw.text((285, 192), "Outer X = 184.0 cm", font=f_mono, fill=(154, 216, 255))

    draw.line([(152.5, 476), (567.5, 476)], fill=(102, 224, 163), width=2)
    draw_dashed_line((152.5, 415), (152.5, 480), (102, 224, 163), 4.0, 1)
    draw_dashed_line((567.5, 415), (567.5, 480), (102, 224, 163), 4.0, 1)
    draw.text((220, 482), "Inner Opening X = 166.0 cm (Slab 160.0)", font=f_mono_b, fill=(142, 242, 178))

    draw.line([(618, 252.5), (618, 437.5)], fill=(154, 216, 255), width=2)
    draw_dashed_line((590, 252.5), (622, 252.5), (154, 216, 255), 4.0, 1)
    draw_dashed_line((590, 437.5), (622, 437.5), (154, 216, 255), 4.0, 1)
    draw.text((626, 330), "74.0", font=f_mono, fill=(154, 216, 255))
    draw.text((626, 346), "cm Y", font=f_mono, fill=(154, 216, 255))

    draw.text((168, 514), "Clearance: +3.0 cm X, +3.0 cm Y, +2.83 cm 45-deg corner | Wall = 9.0 cm | Bevel = 4.0 cm", font=f_mono_b, fill=(142, 242, 178))
    draw.text((168, 536), "Existing Glow Slab (yellow): 160.0 x 50.0 x 6.0 cm ([-80,+80] x [-25,+25] x [-9,-3])", font=f_mono, fill=(198, 207, 224))
    draw.text((168, 558), "Rim Outer: 184x74 cm (chamfer 7 cm) | Inner Hole: 166x56 cm (chamfer 2 cm) | SAT hits: 0/80", font=f_mono, fill=(198, 207, 224))

    draw.text((765, 162), "Yaw = 90 deg (5 spots)", font=f_hdr, fill=(207, 226, 255))
    draw.polygon([map_plan90(x, y) for x, y in out_xy], fill=(53, 42, 69), outline=(185, 154, 232))
    draw_dashed_poly([map_plan90(x, y) for x, y in lip_xy], fill=(133, 110, 168), dash=5.0, width=1)
    draw.polygon([map_plan90(x, y) for x, y in in_xy], fill=(16, 21, 33), outline=(102, 224, 163))
    draw.polygon([map_plan90(x, y) for x, y in slab_xy], fill=(255, 226, 153, 85), outline=(255, 209, 102))
    draw.line([(835, 340), (855, 340)], fill=(255, 107, 107), width=2)
    draw.line([(845, 330), (845, 350)], fill=(255, 107, 107), width=2)
    draw.text((827, 313), "(0,0)", font=f_mono, fill=(255, 158, 158))

    draw.line([(774, 206.6), (774, 473.4)], fill=(154, 216, 255), width=2)
    draw_dashed_line((768, 206.6), (796, 206.6), (154, 216, 255), 4.0, 1)
    draw_dashed_line((768, 473.4), (796, 473.4), (154, 216, 255), 4.0, 1)
    draw.text((720, 324), "184.0", font=f_mono, fill=(154, 216, 255))
    draw.text((720, 340), "cm Y", font=f_mono, fill=(154, 216, 255))

    draw.text((920, 248), "Outer Y = 184 cm", font=f_mono, fill=(154, 216, 255))
    draw.text((920, 268), "Inner Y = 166 cm", font=f_mono_b, fill=(142, 242, 178))
    draw.text((920, 288), "Slab Y  = 160 cm", font=f_mono, fill=(198, 207, 224))
    draw.text((920, 326), "Outer X = 74 cm", font=f_mono, fill=(154, 216, 255))
    draw.text((920, 346), "Inner X = 56 cm", font=f_mono_b, fill=(142, 242, 178))
    draw.text((920, 366), "Slab X  = 50 cm", font=f_mono, fill=(198, 207, 224))
    draw.text((920, 404), "SAT hits: 0/80", font=f_mono_b, fill=(142, 242, 178))
    draw.text((920, 424), "Min XY: 2.83 cm", font=f_mono_b, fill=(142, 242, 178))

    # Panel B
    draw.text((1128, 108), "B. Cross-Section Elevation (YZ at X=0, cm) — Ceiling & Spot Clearance", font=f_hdr, fill=(207, 226, 255))
    draw.text((1128, 130), "1:1 scale (5.4 px/cm). Ceiling Z=0 (1500 world), 0.5 cm gap, slab [-9,-3], rim [-11,-0.5], spot Z=-40.", font=f_small, fill=(198, 207, 224))

    def map_sec(u: float, z: float) -> tuple[float, float]:
        return (1440.0 + u * 5.4, 185.0 - z * 5.4)

    draw.rectangle([1150, 155, 1730, 185], fill=(35, 43, 62), outline=(109, 124, 158), width=2)
    draw.text((1295, 163), "CEILING BLOCK (Z = 1500..1600 cm world)", font=f_mono, fill=(198, 207, 224))
    draw_dashed_line((1145, 185), (1735, 185), (154, 216, 255), 6.0, 2)
    draw.text((1116, 178), "Z=0", font=f_mono, fill=(154, 216, 255))

    sec_right = [
        map_sec(RIM_SPEC["in_hy"], RIM_SPEC["z_top"]),
        map_sec(RIM_SPEC["out_hy"], RIM_SPEC["z_top"]),
        map_sec(RIM_SPEC["out_hy"], RIM_SPEC["z_shoulder"]),
        map_sec(RIM_SPEC["lip_hy"], RIM_SPEC["z_bottom"]),
        map_sec(RIM_SPEC["in_hy"], RIM_SPEC["z_bottom"]),
    ]
    sec_left = [
        map_sec(-RIM_SPEC["in_hy"], RIM_SPEC["z_top"]),
        map_sec(-RIM_SPEC["out_hy"], RIM_SPEC["z_top"]),
        map_sec(-RIM_SPEC["out_hy"], RIM_SPEC["z_shoulder"]),
        map_sec(-RIM_SPEC["lip_hy"], RIM_SPEC["z_bottom"]),
        map_sec(-RIM_SPEC["in_hy"], RIM_SPEC["z_bottom"]),
    ]
    draw.polygon(sec_left, fill=(62, 49, 82), outline=(200, 171, 255))
    draw.polygon(sec_right, fill=(62, 49, 82), outline=(200, 171, 255))

    s0 = map_sec(-SLAB_HALF_Y, SLAB_Z_MAX_LOCAL)
    s1 = map_sec(SLAB_HALF_Y, SLAB_Z_MIN_LOCAL)
    draw.rectangle([s0[0], s0[1], s1[0], s1[1]], fill=(255, 209, 102, 115), outline=(255, 209, 102), width=2)
    draw.text((1372, 210), "GLOW SLAB 50x6 cm", font=f_mono_b, fill=(255, 242, 204))

    for p0, p1 in [
        ((1615, 198), (1615, 188)),
        ((1640, 205), (1660, 205)),
        ((1630, 234), (1644, 248)),
        ((1605, 245), (1605, 264)),
        ((1591, 215), (1578, 215)),
    ]:
        draw.line([p0, p1], fill=(102, 224, 163), width=2)

    draw.ellipse([1432, 393, 1448, 409], fill=(255, 209, 102), outline=(255, 255, 255), width=2)
    draw_dashed_line((1440, 409), (1280, 545), (255, 209, 102), 6.0, 2)
    draw_dashed_line((1440, 409), (1600, 545), (255, 209, 102), 6.0, 2)
    draw_dashed_line((1440, 409), (1365, 545), (255, 159, 67), 4.0, 1)
    draw_dashed_line((1440, 409), (1515, 545), (255, 159, 67), 4.0, 1)
    draw.text((1458, 393), "SpotLight (0, 0, -40 cm = 1460 world)", font=f_mono, fill=(154, 216, 255))
    draw.text((1458, 412), "250 cd | 28/58 deg | R=1800 | NoShadow", font=f_mono, fill=(198, 207, 224))

    draw.text((1128, 270), "Ceiling gap: +0.5 cm (Z_max = -0.5)", font=f_mono_b, fill=(142, 242, 178))
    draw.text((1128, 290), "Rim Z: [-11.0, -0.5] cm (H = 10.5)", font=f_mono_b, fill=(142, 242, 178))
    draw.text((1128, 310), "Slab Z: [-9.0, -3.0] cm (H = 6.0)", font=f_mono, fill=(154, 216, 255))
    draw.text((1128, 330), "Side gap: +3.0 cm | Lip below: 2.0 cm", font=f_mono_b, fill=(142, 242, 178))
    draw.text((1128, 350), "Spot clearance below rim: +29.0 cm", font=f_mono_b, fill=(142, 242, 178))
    draw.text((1128, 370), "Green ticks: 80/80 outward normals", font=f_mono, fill=(198, 207, 224))
    draw.text((1128, 560), "Lowest rim Z = 1489.0 cm (14.89 m above floor, 7.89 m above highest deck; NoCollision)", font=f_mono, fill=(198, 207, 224))

    # Panel C
    draw.text((48, 634), "C. Keel Interior Light Grid (104 m x 72 m) — Observed 10 Interior Spots vs 2 Excluded Canopy/Wall Cells", font=f_hdr, fill=(207, 226, 255))
    draw.text((48, 656), "4x3 grid (2600x2400 cm pitch). 10 placed spots (5 Yaw=0, 5 Yaw=90) != separate 28 BuildKeelDepth lamps.", font=f_small, fill=(198, 207, 224))

    def map_keel(x: float, y: float) -> tuple[float, float]:
        return (555.0 + x * 0.082, 895.0 - y * 0.056)

    ax0, ay0 = map_keel(-5200.0, 3600.0)
    ax1, ay1 = map_keel(5200.0, -3600.0)
    draw.rectangle([ax0, ay0, ax1, ay1], fill=(16, 21, 33), outline=(92, 108, 145), width=2)

    for blk in layout["blocks"]:
        if blk["min"][2] >= 1500.0 or blk["max"][2] < 1490.0:
            continue
        if blk["min"][0] <= -5200.0 and blk["max"][0] >= 5200.0 and (blk["min"][1] >= 3600.0 or blk["max"][1] <= -3600.0):
            continue
        if blk["min"][1] <= -3600.0 and blk["max"][1] >= 3600.0 and (blk["min"][0] >= 5200.0 or blk["max"][0] <= -5200.0):
            continue
        bx0, by0 = map_keel(blk["min"][0], blk["max"][1])
        bx1, by1 = map_keel(blk["max"][0], blk["min"][1])
        draw.rectangle([bx0, by0, max(bx0 + 2.0, bx1), max(by0 + 2.0, by1)], fill=(42, 53, 77), outline=(71, 89, 125), width=1)

    def draw_pill_text(cx: float, cy: float, text: str, font: Any, fill: tuple[int, ...]) -> None:
        bbox = draw.textbbox((0, 0), text, font=font)
        tw = bbox[2] - bbox[0]
        th = bbox[3] - bbox[1]
        pad_x, pad_y = 5, 2
        x0 = cx - tw / 2.0 - pad_x
        y0 = cy - th / 2.0 - pad_y
        x1 = cx + tw / 2.0 + pad_x
        y1 = cy + th / 2.0 + pad_y
        draw.rounded_rectangle((x0, y0, x1, y1), radius=3, fill=(16, 21, 33, 235))
        draw.text((cx - tw / 2.0 - bbox[0], cy - th / 2.0 - bbox[1]), text, font=font, fill=fill)

    for side in (-1.0, 1.0):
        cx0, cy0 = map_keel(side * 4300.0 - 600.0, 700.0)
        cx1, cy1 = map_keel(side * 4300.0 + 600.0, -700.0)
        cx_lbl = 0.5 * (cx0 + cx1) + side * 24.0
        draw.rectangle([cx0, cy0, cx1, cy1], fill=(255, 107, 107, 36), outline=(255, 107, 107), width=1)
        draw_pill_text(cx_lbl, cy1 + 12.0, "Canopy Excl.", f_mono_b, (255, 156, 156))

    for sp in grid["placed_spots"]:
        wx, wy = sp["ceiling_mount_cm"][0], sp["ceiling_mount_cm"][1]
        px, py = map_keel(wx, wy)
        is90 = sp["yaw_deg"] == 90.0
        rw, rh = (10.0, 22.0) if is90 else (22.0, 10.0)
        fill_c = (245, 166, 35, 225) if is90 else (77, 166, 255, 225)
        out_c = (255, 224, 163) if is90 else (191, 224, 255)
        draw.rectangle([px - rw / 2, py - rh / 2, px + rw / 2, py + rh / 2], fill=fill_c, outline=out_c, width=2)
        lbl = f"({int(wx)},{int(wy)}) {int(sp['yaw_deg'])}d"
        ly = 714.0 if wy > 0 else (py + 25.0)
        draw_pill_text(px, ly, lbl, f_mono, (198, 207, 224))

    for ex in grid["excluded_spots"]:
        wx = ex["ceiling_mount_cm"][0]
        px, py = map_keel(wx, ex["ceiling_mount_cm"][1])
        side = -1.0 if wx < 0 else 1.0
        cx0, cy0 = map_keel(side * 4300.0 - 600.0, 700.0)
        cx1, _ = map_keel(side * 4300.0 + 600.0, -700.0)
        cx_lbl = 0.5 * (cx0 + cx1) + side * 24.0
        draw.line([(px - 8, py - 8), (px + 8, py + 8)], fill=(255, 92, 92), width=3)
        draw.line([(px + 8, py - 8), (px - 8, py + 8)], fill=(255, 92, 92), width=3)
        draw_pill_text(cx_lbl, cy0 - 12.0, f"EXCL {int(wx)},0", f_mono_b, (255, 156, 156))

    draw.text(
        (52, 1126),
        f"Blue=Yaw0(5) | Amber=Yaw90(5) | Red X=Excl(2) | Gray=Ceiling walls/cols | Icons enlarged | Min clear: {grid['min_horizontal_wall_column_clearance_cm']:.0f} cm",
        font=f_mono,
        fill=(198, 207, 224),
    )

    # Panel D
    draw.text((1128, 634), "D. Deliberately Intersecting Negative Control & Verification Summary", font=f_hdr, fill=(207, 226, 255))
    draw.text((1128, 656), "neg_ctrl_intersecting_rim.obj: 152x44 cm hole clips slab (-4 cm X, -3 cm Y).", font=f_small, fill=(198, 207, 224))

    def map_neg(x: float, y: float) -> tuple[float, float]:
        return (1440.0 + x * 2.2, 785.0 - y * 2.2)

    neg_out_xy = octagon_ring_xy(NEG_INTERSECTING_SPEC["out_hx"], NEG_INTERSECTING_SPEC["out_hy"], NEG_INTERSECTING_SPEC["out_d"])
    neg_in_xy = octagon_ring_xy(NEG_INTERSECTING_SPEC["in_hx"], NEG_INTERSECTING_SPEC["in_hy"], NEG_INTERSECTING_SPEC["in_d"])
    draw.polygon([map_neg(x, y) for x, y in neg_out_xy], fill=(69, 36, 42), outline=(255, 122, 122))
    draw.polygon([map_neg(x, y) for x, y in neg_in_xy], fill=(16, 21, 33), outline=(255, 82, 82))
    draw.polygon([map_neg(x, y) for x, y in slab_xy], fill=(255, 209, 102, 75), outline=(255, 209, 102))
    draw.text((1295, 777), "SLAB CLIPPED BY RIM (-4 cm X, -3 cm Y)", font=f_mono_b, fill=(255, 156, 156))

    draw.text(
        (1128, 882),
        f"NEG_CTRL_INTERSECTING: {neg_int_report['verdict']} (SAT hits: Yaw0={neg_int_report['rotations']['yaw_0']['sat_intersecting_triangles']}/80, Yaw90={neg_int_report['rotations']['yaw_90']['sat_intersecting_triangles']}/80)",
        font=f_mono_b,
        fill=(255, 156, 156),
    )
    draw.text(
        (1128, 904),
        f"NEG_CTRL_DEGENERATE: {neg_deg_report['verdict']} (deg={neg_deg_report['metrics']['degenerate_faces']}, dup={neg_deg_report['metrics']['duplicate_faces']}, bad_edges={neg_deg_report['metrics']['duplicate_directed_edges']})",
        font=f_mono_b,
        fill=(255, 156, 156),
    )

    rrect((1128, 932, 1752, 1140), (16, 21, 33), (45, 59, 88), 2)
    summary_lines = [
        (f"CANDIDATE VERDICT: {cand_report['verdict']} (all 16/16 offline assertions passed)", f_mono_b, (142, 242, 178)),
        (f"Tris/rim: {cand_report['metrics']['triangle_count']} (<= 96) | Total @ 10 spots: {cand_report['metrics']['total_triangles_at_10_spots']} (<= 960) | Verts: {cand_report['metrics']['vertex_count']}", f_mono, (198, 207, 224)),
        (f"Topology: Euler V-E+F={cand_report['metrics']['euler_characteristic']} (closed genus-1) | 0 deg | 0 dup | 0 open edges", f_mono, (198, 207, 224)),
        (f"Volume: +{cand_report['metrics']['signed_volume_cm3']:.2f} cm3 (analytic err {cand_report['metrics']['volume_error_cm3']:.2e}) | Outward: 80/80", f_mono, (198, 207, 224)),
        (f"Finish: 1 slot ({MATERIAL_SLOT} -> MI_SB_ShellSteel), Ke=0 (nonemissive), 0 MIDs", f_mono, (198, 207, 224)),
        ("Unchanged: 10 spots, 160x50x6 slabs, 28 depth lamps, SM_LAMP_01 path, canopies", f_mono, (198, 207, 224)),
        ("Non-cloning: original Keel chamfered collar (no Fab pack or Spire mesh cloned)", f_mono, (198, 207, 224)),
        ("Rollback: 0 active Keel edits today; future hook gated behind -SBNoKeelLampRim", f_mono, (198, 207, 224)),
        ("Limit: offline geometry/math only; no aesthetic claim until in-engine QA captures", f_mono, (198, 207, 224)),
    ]
    for idx, (text, font, color) in enumerate(summary_lines):
        draw.text((1144, 944 + idx * 21), text, font=font, fill=color)

    img.save(png_path, format="PNG", optimize=True)
    return True


def sha256_file(path: Path) -> str:
    return hashlib.sha256(path.read_bytes()).hexdigest()


def main() -> int:
    parser = argparse.ArgumentParser(description="Generate & verify Keel no-pack lamp inset rim prototype.")
    parser.add_argument(
        "--repo-root",
        type=Path,
        default=Path(__file__).resolve().parents[3],
        help="Path to Shieldbreak repo root (default: 3 levels above this script).",
    )
    parser.add_argument(
        "--out-dir",
        type=Path,
        default=Path(__file__).resolve().parent,
        help="Output directory (default: directory containing this script).",
    )
    args = parser.parse_args()
    repo_root = args.repo_root.resolve()
    out_dir = args.out_dir.resolve()
    neg_dir = out_dir / "negative_controls"
    out_dir.mkdir(parents=True, exist_ok=True)
    neg_dir.mkdir(parents=True, exist_ok=True)

    layout = parse_keel_layout(repo_root)
    arena_meta = parse_arena_lamp_constants(repo_root)
    palette = parse_shell_steel_palette(repo_root)
    grid = evaluate_keel_interior_grid(layout)

    if grid["placed_count"] != OBSERVED_INTERIOR_SPOTS:
        raise RuntimeError(
            f"Expected {OBSERVED_INTERIOR_SPOTS} placed interior spots on Keel, got {grid['placed_count']}"
        )

    mtl_name = f"{MESH_NAME}.mtl"
    mtl_path = out_dir / mtl_name
    cand_obj_path = out_dir / f"{MESH_NAME}.obj"
    write_mtl(mtl_path, palette)

    cand_mesh = build_rim_mesh(RIM_SPEC)
    write_obj(
        cand_obj_path,
        mtl_name,
        MESH_NAME,
        cand_mesh,
        f"{MESH_NAME} — original low-cost nonemissive open inset rim for Keel no-pack 160x50x6 cm ceiling light",
    )

    neg_int_path = neg_dir / "neg_ctrl_intersecting_rim.obj"
    neg_deg_path = neg_dir / "neg_ctrl_degenerate_rim.obj"
    write_obj(
        neg_int_path,
        f"../{mtl_name}",
        "NEG_CTRL_Intersecting_LampRim",
        build_rim_mesh(NEG_INTERSECTING_SPEC),
        "DELIBERATELY INTERSECTING NEGATIVE CONTROL — inner aperture shrunk to 152x44 cm (clips 160x50 cm slab)",
    )
    write_obj(
        neg_deg_path,
        f"../{mtl_name}",
        "NEG_CTRL_Degenerate_LampRim",
        build_degenerate_control_mesh(RIM_SPEC),
        "DELIBERATELY DEGENERATE NEGATIVE CONTROL — contains inverted face, duplicate face, and zero-area triangle",
    )

    cand_report = verify_rim_obj(cand_obj_path, mtl_path, spec_for_analytic=RIM_SPEC)
    neg_int_report = verify_rim_obj(neg_int_path, mtl_path, spec_for_analytic=NEG_INTERSECTING_SPEC)
    neg_deg_report = verify_rim_obj(neg_deg_path, mtl_path, spec_for_analytic=None)

    if cand_report["verdict"] != "PASS":
        raise RuntimeError(f"Candidate rim failed verification: {cand_report['failed_assertions']}")
    if neg_int_report["verdict"] != "REJECT":
        raise RuntimeError("Intersecting negative control was not rejected!")
    if neg_deg_report["verdict"] != "REJECT":
        raise RuntimeError("Degenerate negative control was not rejected!")

    svg_path = out_dir / "keel_lamp_inset_diagram.svg"
    png_path = out_dir / "keel_lamp_inset_diagram.png"
    svg_path.write_text(
        build_svg_diagram(grid, cand_report, neg_int_report, neg_deg_report, layout),
        encoding="utf-8",
        newline="\n",
    )
    png_rendered = render_png_diagram(png_path, grid, cand_report, neg_int_report, neg_deg_report, layout)

    plan_path = out_dir / "keel_lamp_inset_plan.json"
    plan = {
        "schema_version": "1.0.0",
        "task_id": "t_7599bd1c",
        "branch": "visuals/keel-lamp-inset",
        "scope": {
            "status": "offline_prototype_only",
            "opportunity_not_proven_visibility_bug": True,
            "active_keel_changed": False,
            "runtime_acceptance_claimed": False,
            "aesthetic_improvement_claimed": False,
            "non_cloning_statement": (
                "Original Keel chamfered-octagonal open inset collar authored from scratch in pure Python; "
                "does not clone Fab pack SM_LAMP_01 or Spire SM_SB_Spire_LampHousing."
            ),
        },
        "grounding": {
            "base_commit_sha": BASE_COMMIT,
            "qa_smoke_log": {
                "task": "t_97bce31f #63",
                "path": SMOKE_LOG_PATH,
                "sha256": SMOKE_LOG_SHA256,
                "lines": SMOKE_LOG_LINES,
                "observed_missing_optional_pack_mesh": "SM_LAMP_01",
                "observed_interior_spot_count": OBSERVED_INTERIOR_SPOTS,
                "separate_keel_depth_lamp_count": SEPARATE_DEPTH_LAMPS,
            },
            "arena_source": arena_meta,
            "maps_data_source": {
                "file": "Source/Shieldbreak/Game/ShieldbreakMapsData.cpp",
                "blob_sha1": git_rev_parse(repo_root, "HEAD:Source/Shieldbreak/Game/ShieldbreakMapsData.cpp"),
                "keel_half_extent_cm": layout["half_extent_cm"],
                "keel_ceiling_z_cm": layout["ceiling_z_cm"],
                "keel_floor_z_cm": layout["floor_z_cm"],
            },
        },
        "coordinate_system": {
            "units": "cm",
            "unit_scale_to_unreal": 1.0,
            "axes": {
                "+X": "fixture length axis (world +X at Yaw=0 deg, world +Y at Yaw=90 deg)",
                "+Y": "fixture width axis (world +Y at Yaw=0 deg, world -X at Yaw=90 deg)",
                "+Z": "upward toward ceiling underside",
            },
            "pivot": {
                "local_origin_cm": [0.0, 0.0, 0.0],
                "world_mount_formula": "FVector(At.X, At.Y, CeilingZ)",
                "rotation_formula": "FRotator(0.f, (IX + IY) % 2 ? 90.f : 0.f, 0.f)",
                "scale": [1.0, 1.0, 1.0],
                "rationale": "Matches BuildKeelDepth ceiling-mounted meshes (VaultTruss, LouvrePanel, CommandCanopy) at Z=CeilingZ with mesh hanging downward (Z <= -0.5 cm).",
            },
        },
        "unchanged_fallback_fixture": {
            "glow_slab": {
                "mesh": "/Engine/BasicShapes/Cube.Cube",
                "instance_scale": [1.6, 0.5, 0.06],
                "dimensions_cm": [160.0, 50.0, 6.0],
                "local_center_cm": [0.0, 0.0, SLAB_CENTER_Z_LOCAL],
                "local_aabb_yaw_0_cm": {
                    "min": [-SLAB_HALF_X, -SLAB_HALF_Y, SLAB_Z_MIN_LOCAL],
                    "max": [SLAB_HALF_X, SLAB_HALF_Y, SLAB_Z_MAX_LOCAL],
                },
                "local_aabb_yaw_90_cm": {
                    "min": [-SLAB_HALF_Y, -SLAB_HALF_X, SLAB_Z_MIN_LOCAL],
                    "max": [SLAB_HALF_Y, SLAB_HALF_X, SLAB_Z_MAX_LOCAL],
                },
                "world_z_span_cm": [layout["ceiling_z_cm"] + SLAB_Z_MIN_LOCAL, layout["ceiling_z_cm"] + SLAB_Z_MAX_LOCAL],
                "cast_shadow": False,
                "emissive_strength": 9.0,
            },
            "spot_light": {
                "local_origin_cm": [0.0, 0.0, SPOT_Z_LOCAL],
                "world_z_cm": layout["ceiling_z_cm"] + SPOT_Z_LOCAL,
                "rotation_deg": {"pitch": -90.0, "yaw": 0.0, "roll": 0.0},
                "inner_cone_angle_deg": SPOT_INNER_CONE_DEG,
                "outer_cone_angle_deg": SPOT_OUTER_CONE_DEG,
                "source_radius_cm": SPOT_SOURCE_RADIUS_CM,
                "intensity_candelas": SPOT_CANDELAS,
                "attenuation_radius_cm": SPOT_REACH_CM,
                "cast_shadows": False,
            },
            "preserved_invariants": [
                "SpotLight count (10), position (CeilingZ - 40 cm), cone angles (28/58 deg), intensity (250 cd), radius (1800 cm), and volumetric scattering (1.5) unchanged",
                "Existing 160x50x6 cm glowing panel (Fixtures ISM at CeilingZ - 6 cm, EmissiveStrength 9.0) unchanged",
                "Optional Fab pack SM_LAMP_01 path and -SBNoKeelPacks behavior unchanged (rim would only mount when !bPackLampFixtures)",
                "CommandCanopy exclusion (| |At.X| - 4300 | < 600 && |At.Y| < 700) and block exclusion (bInside) unchanged",
                "Separate 28 BuildKeelDepth lamps unchanged",
                "Gameplay collision, sightlines, and movement unchanged (rim uses NoCollision, CastShadow=false, bAffectDistanceFieldLighting=false)",
            ],
        },
        "prototype_rim": {
            "mesh_name": MESH_NAME,
            "design_summary": (
                "Single closed watertight chamfered-octagonal open bezel collar (5 concentric 8-gon profile rings, "
                "80 triangles, 40 vertices) that surrounds the 160x50x6 cm fallback glow slab with +3.0 cm side clearance, "
                "+2.828 cm 45-deg inner corner clearance, +0.5 cm non-coplanar ceiling gap, a 6.5 cm vertical armour skirt, "
                "and a 4.0 cm 45-deg lower outer bevel lip terminating 2.0 cm below the slab bottom (29.0 cm above SpotLight)."
            ),
            "dimensions_cm": RIM_SPEC,
            "single_shared_finish": palette,
            "unreal_component_intent": {
                "component_type": "UInstancedStaticMeshComponent",
                "instance_count_on_keel": OBSERVED_INTERIOR_SPOTS,
                "material_slots": 1,
                "dynamic_mids": 0,
                "added_lights": 0,
                "cast_shadow": False,
                "affect_distance_field_lighting": False,
                "collision": "ECollisionEnabled::NoCollision",
            },
            "budget": {
                "triangles_per_rim": cand_report["metrics"]["triangle_count"],
                "max_triangles_per_rim": MAX_TRIS_PER_RIM,
                "triangle_headroom_per_rim": MAX_TRIS_PER_RIM - cand_report["metrics"]["triangle_count"],
                "observed_instance_count": OBSERVED_INTERIOR_SPOTS,
                "total_triangles_at_observed_count": cand_report["metrics"]["total_triangles_at_10_spots"],
                "max_total_triangles_at_observed_count": MAX_TRIS_PER_RIM * OBSERVED_INTERIOR_SPOTS,
                "vertices_per_rim": cand_report["metrics"]["vertex_count"],
                "instanced_draw_calls": 1,
                "material_slots": 1,
                "added_scene_lights": 0,
            },
            "verification": cand_report,
        },
        "keel_grid_evaluation": grid,
        "negative_controls": {
            "intersecting_rim": {
                "path": "negative_controls/neg_ctrl_intersecting_rim.obj",
                "expected_verdict": "REJECT",
                "intended_defect": "Inner aperture shrunk to 152x44 cm (penetrates 4.0 cm X and 3.0 cm Y into the 160x50x6 cm glow slab in both Yaw=0 and Yaw=90)",
                "verification": neg_int_report,
            },
            "degenerate_rim": {
                "path": "negative_controls/neg_ctrl_degenerate_rim.obj",
                "expected_verdict": "REJECT",
                "intended_defect": "Contains an inverted-winding face, a duplicate face, and a zero-area collinear triangle",
                "verification": neg_deg_report,
            },
        },
        "rollback_plan": {
            "current_state": "Zero active Keel code, content, art, tools, or config files are modified on this branch; rollback of prototype docs is a single revert of this local commit.",
            "future_integration_guard": "If ever promoted into Source/Shieldbreak/Game/ShieldbreakArena.cpp, gate rim ISM attachment behind !bPackLampFixtures && !FParse::Param(FCommandLine::Get(), TEXT(\"SBNoKeelLampRim\")) so toggling one CLI flag or reverting the single ISM block restores the exact c91559e glow-slab fallback with zero asset or lighting side effects.",
        },
        "future_in_engine_verification": {
            "do_not_claim_before_runtime": "Offline geometry verification proves fit, clearance, topology, normals, and triangle budget only; it does NOT prove visual/aesthetic improvement or runtime FPS parity.",
            "required_views": [
                "Matched default no-pack Keel hero views looking up at ceiling fixtures (e.g., 6_hero_deck, 12_hero_galleries, 13_hero_bridge, 18_hero_overwatch, 22_hero_ribs) with and without the rim",
                "Dedicated upward close-up of at least one Yaw=0 spot (e.g., (-1300, 0)) and one Yaw=90 spot (e.g., (+1300, 0)) verifying clean nonemissive ShellSteel framing, no Z-fighting against ceiling Z=1500, no slab clipping, and unobstructed slab glow",
                "Bridge canopy views (13_hero_bridge, 21_hero_canopy) confirming both canopy-excluded cells (-3900, 0) and (+3900, 0) still spawn 0 interior lamps and 0 rims",
                "Pack-present check (when SM_LAMP_01 exists without -SBNoKeelPacks) confirming pack lamps still replace the fallback path and 0 duplicate rims spawn",
            ],
            "required_perf_and_log_checks": [
                "Log parity: exact 'Keel: enclosed, 10 interior spot lamps (2400 cm grid, 250 cd)' and unchanged '28' depth lamps / '47' total scene lights",
                "Zero import warnings (no degenerate tangent/binormal warnings on the 80-tri box-UV mesh)",
                "A/B fixed-view and 4-bot CSV FPS/frame-time parity against c91559e baseline (verify +0 lights, +0 dynamic MIDs, <=1 ISM draw call, no RDG/RenderLighting regression)",
                "Verify CastShadow=false, bAffectDistanceFieldLighting=false, and NoCollision in runtime inspection",
            ],
        },
        "artifacts_sha256": {
            f"{MESH_NAME}.obj": sha256_file(cand_obj_path),
            f"{MESH_NAME}.mtl": sha256_file(mtl_path),
            "negative_controls/neg_ctrl_intersecting_rim.obj": sha256_file(neg_int_path),
            "negative_controls/neg_ctrl_degenerate_rim.obj": sha256_file(neg_deg_path),
            "keel_lamp_inset_diagram.svg": sha256_file(svg_path),
            **(
                {"keel_lamp_inset_diagram.png": sha256_file(png_path)}
                if png_rendered and png_path.exists()
                else {}
            ),
        },
    }
    plan_path.write_text(json.dumps(plan, indent=2) + "\n", encoding="utf-8", newline="\n")

    print(
        f"PASS: generated {MESH_NAME}.obj ({cand_report['metrics']['triangle_count']} tris/rim, "
        f"{cand_report['metrics']['total_triangles_at_10_spots']} tris @ {OBSERVED_INTERIOR_SPOTS} spots), "
        f"verified 2 negative controls REJECTED, wrote diagram SVG"
        + ("+PNG" if png_rendered else "")
        + f" and {plan_path.name}"
    )
    return 0


if __name__ == "__main__":
    sys.exit(main())
