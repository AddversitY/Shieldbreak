#!/usr/bin/env python3
"""Offline prototype generator, OBJ+MTL exporter, FBX 7400 comparator, and validator
for ONE alternate low-triangle Keel approach floor tile:
  SM_SB_Kit_KeelShell_FloorPlate_Lite

Scope: offline geometry prototype under docs/playtests/keel_tread_lite/ only.
No Blender, Unreal, GPU, network, or live product asset edits. Pure Python stdlib.
"""
from __future__ import annotations

import argparse
import hashlib
import json
import math
import struct
import sys
import zlib
from collections import Counter
from pathlib import Path
from typing import Any


# ---------------------------------------------------------------------------
# Authoring constants (matching Art/blender/build_keel_shell_kit.py:72,457-470)
# ---------------------------------------------------------------------------
MESH_NAME = "SM_SB_Kit_KeelShell_FloorPlate_Lite"
MTL_FILENAME = f"{MESH_NAME}.mtl"
OBJ_FILENAME = f"{MESH_NAME}.obj"
REPORT_FILENAME = "keel_tread_lite_report.json"
SVG_FILENAME = "keel_tread_lite_comparison.svg"
PNG_FILENAME = "keel_tread_lite_comparison.png"

BAY_CM = 400.0
HALF_CM = BAY_CM * 0.5  # 200.0
BASE_Z_MIN = -16.0
BASE_Z_MAX = -2.0

PLATE_Z_MIN = -2.0
PLATE_Z_SHOULDER = -0.6   # Exact collision plane Z=350.0 under +0.6 cm lift
PLATE_Z_MAX = 0.0
PLATE_BEVEL_XY = 0.8      # Matches build_keel_shell_kit.py:464 bevel=0.8
PLATE_S0 = 4.0
PLATE_S1 = 196.0
PLATE_CHAMFER = 22.0      # Matches build_keel_shell_kit.py:463 chamfer_rect(..., 22)

TREAD_LEN_X = 150.0       # X in [25, 175] on +X quadrant
TREAD_WID_Y = 6.0
TREAD_Z_MIN = 0.0
TREAD_Z_SHOULDER = 0.6    # Vertical side 0.0..0.6, 45-deg top bevel 0.6..0.8
TREAD_Z_MAX = 0.8
TREAD_BEVEL_XY = 0.2      # Matches build_keel_shell_kit.py:469 bevel=0.2
TREAD_Y_CENTERS = (36.0, 76.0, 116.0, 156.0)

UV_SCALE = 1.0 / 400.0    # Matches build_keel_shell_kit.py:640 box_uvs(scale=1/400)
QUADRANTS = ((-1, -1), (1, -1), (1, 1), (-1, 1))
REQUIRED_MATERIALS = ("M_ShellGrate", "M_ShellHull", "M_ShellSteel")
PALETTE_KEYS = {
    "M_ShellGrate": "ShellGrate",
    "M_ShellHull": "ShellHull",
    "M_ShellSteel": "ShellSteel",
}

DEFAULT_TRI_BUDGET = 800
REQUIRED_LIFT_CM = 0.6
SLAB_COLLISION_Z_CM = 350.0
MAX_TREAD_ABOVE_COLLISION_CM = 1.4
PORTAL_SILL_Z_CM = 353.0
PORTAL_SILLGLOW_Z_CM = 353.5
TARGET_SLAB_TILES = 140


# ---------------------------------------------------------------------------
# Basic utilities
# ---------------------------------------------------------------------------
def sha256_bytes(data: bytes) -> str:
    return hashlib.sha256(data).hexdigest()


def sha256_file(path: Path) -> str:
    return sha256_bytes(path.read_bytes())


def find_repo_root(start: Path) -> Path:
    cur = start.resolve()
    if cur.is_file():
        cur = cur.parent
    for _ in range(8):
        if (cur / "Art" / "Export" / "palette.json").exists():
            return cur
        if cur.parent == cur:
            break
        cur = cur.parent
    raise FileNotFoundError(f"Could not locate repo root from {start}")


def clean_zero(x: float) -> float:
    return 0.0 if abs(x) < 1e-12 else float(x)


def r6(x: float) -> float:
    return clean_zero(round(float(x), 6))


def linear_to_srgb(c: float) -> float:
    c = max(0.0, min(1.0, float(c)))
    return 12.92 * c if c <= 0.0031308 else 1.055 * (c ** (1.0 / 2.4)) - 0.055


def linear_rgb_to_srgb_u8(rgb: list[float] | tuple[float, float, float]) -> tuple[int, int, int]:
    return tuple(int(round(linear_to_srgb(c) * 255.0)) for c in rgb)  # type: ignore[return-value]


def v_sub(a: tuple[float, float, float], b: tuple[float, float, float]) -> tuple[float, float, float]:
    return (a[0] - b[0], a[1] - b[1], a[2] - b[2])


def v_cross(a: tuple[float, float, float], b: tuple[float, float, float]) -> tuple[float, float, float]:
    return (
        a[1] * b[2] - a[2] * b[1],
        a[2] * b[0] - a[0] * b[2],
        a[0] * b[1] - a[1] * b[0],
    )


def v_dot(a: tuple[float, float, float], b: tuple[float, float, float]) -> float:
    return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]


def v_len(a: tuple[float, float, float]) -> float:
    return math.sqrt(v_dot(a, a))


def v_norm(a: tuple[float, float, float]) -> tuple[float, float, float]:
    l = v_len(a)
    if l <= 1e-15:
        return (0.0, 0.0, 0.0)
    return (clean_zero(a[0] / l), clean_zero(a[1] / l), clean_zero(a[2] / l))


def tri_normal_and_area(
    p0: tuple[float, float, float],
    p1: tuple[float, float, float],
    p2: tuple[float, float, float],
) -> tuple[tuple[float, float, float], float]:
    c = v_cross(v_sub(p1, p0), v_sub(p2, p0))
    l = v_len(c)
    area = 0.5 * l
    if l <= 1e-15:
        return (0.0, 0.0, 0.0), 0.0
    return (clean_zero(c[0] / l), clean_zero(c[1] / l), clean_zero(c[2] / l)), area


def box_uv(pt: tuple[float, float, float], nrm: tuple[float, float, float]) -> tuple[float, float]:
    """Matches Art/blender/build_keel_shell_kit.py:640-654 box_uvs(scale=1/400)."""
    nx, ny, nz = abs(nrm[0]), abs(nrm[1]), abs(nrm[2])
    if nz >= nx and nz >= ny:
        return (clean_zero(pt[0] * UV_SCALE), clean_zero(pt[1] * UV_SCALE))
    if nx >= ny:
        return (clean_zero(pt[1] * UV_SCALE), clean_zero(pt[2] * UV_SCALE))
    return (clean_zero(pt[0] * UV_SCALE), clean_zero(pt[2] * UV_SCALE))


# ---------------------------------------------------------------------------
# Procedural low-triangle prototype geometry (exact D2 symmetry, watertight)
# ---------------------------------------------------------------------------
def chamfer_rect_ccw(s0: float, s1: float, t0: float, t1: float, c: float) -> list[tuple[float, float]]:
    """8-vertex CCW octagon matching build_keel_shell_kit.py:187-204 chamfer_rect."""
    return [
        (s0, t0 + c),
        (s0 + c, t0),
        (s1 - c, t0),
        (s1, t0 + c),
        (s1, t1 - c),
        (s1 - c, t1),
        (s0 + c, t1),
        (s0, t1 - c),
    ]


def _build_closed_box(
    name: str,
    material: str,
    x0: float,
    x1: float,
    y0: float,
    y1: float,
    z0: float,
    z1: float,
) -> dict[str, Any]:
    verts = [
        (x0, y0, z0), (x1, y0, z0), (x1, y1, z0), (x0, y1, z0),
        (x0, y0, z1), (x1, y0, z1), (x1, y1, z1), (x0, y1, z1),
    ]
    # All triangles outward CCW
    tris = [
        (0, 2, 1), (0, 3, 2),  # bottom -Z
        (4, 5, 6), (4, 6, 7),  # top +Z
        (0, 1, 5), (0, 5, 4),  # -Y
        (1, 2, 6), (1, 6, 5),  # +X
        (2, 3, 7), (2, 7, 6),  # +Y
        (3, 0, 4), (3, 4, 7),  # -X
    ]
    return {"name": name, "material": material, "verts": verts, "tris": tris}


def _reflect_piece(piece: dict[str, Any], sx: int, sy: int, new_name: str) -> dict[str, Any]:
    verts = [(clean_zero(sx * x), clean_zero(sy * y), clean_zero(z)) for (x, y, z) in piece["verts"]]
    flip = (sx * sy) < 0
    tris = [(a, c, b) if flip else (a, b, c) for (a, b, c) in piece["tris"]]
    return {"name": new_name, "material": piece["material"], "verts": verts, "tris": tris}


def _build_canonical_subplate() -> dict[str, Any]:
    """Canonical (+1, +1) chamfered octagonal subplate with planar 0.8 x 0.6 cm top bevel.
    3 rings x 8 verts = 24 verts; 6 bottom + 16 vertical + 16 bevel + 6 top = 44 tris.
    """
    outer = chamfer_rect_ccw(PLATE_S0, PLATE_S1, PLATE_S0, PLATE_S1, PLATE_CHAMFER)
    # Exact perpendicular inward offset by d = PLATE_BEVEL_XY on all 8 octagon edges
    # gives strictly planar bevel quads around both axis-aligned and 45-deg edges.
    d = PLATE_BEVEL_XY
    inner_c = PLATE_CHAMFER - d * (2.0 - math.sqrt(2.0))
    inner = chamfer_rect_ccw(PLATE_S0 + d, PLATE_S1 - d, PLATE_S0 + d, PLATE_S1 - d, inner_c)

    verts: list[tuple[float, float, float]] = []
    for x, y in outer:
        verts.append((x, y, PLATE_Z_MIN))       # 0..7   bottom ring
    for x, y in outer:
        verts.append((x, y, PLATE_Z_SHOULDER))  # 8..15  collision-aligned shoulder ring
    for x, y in inner:
        verts.append((x, y, PLATE_Z_MAX))       # 16..23 beveled top cap ring

    tris: list[tuple[int, int, int]] = []
    # Bottom cap (outward -Z, CW viewed from +Z)
    for a, b, c in ((0, 2, 1), (0, 3, 2), (0, 4, 3), (0, 7, 4), (7, 5, 4), (7, 6, 5)):
        tris.append((a, b, c))
    # Vertical skirt: ring 0 -> ring 1 (8 quads = 16 tris)
    for i in range(8):
        j = (i + 1) % 8
        tris.append((i, j, 8 + j))
        tris.append((i, 8 + j, 8 + i))
    # Top planar bevel: ring 1 -> ring 2 (8 quads = 16 tris)
    for i in range(8):
        j = (i + 1) % 8
        tris.append((8 + i, 8 + j, 16 + j))
        tris.append((8 + i, 16 + j, 16 + i))
    # Top cap (outward +Z, CCW viewed from +Z)
    for a, b, c in ((0, 1, 2), (0, 2, 3), (0, 3, 4), (0, 4, 7), (7, 4, 5), (7, 5, 6)):
        tris.append((16 + a, 16 + b, 16 + c))

    return {"name": "canonical_plate", "material": "M_ShellHull", "verts": verts, "tris": tris}


def _build_canonical_tread(y_center: float) -> dict[str, Any]:
    """Canonical (+1, +1) raised tread strip with vertical 0.0..0.6 skirt + 45-deg 0.2 cm top bevel.
    3 rings x 4 verts = 12 verts; 2 bottom + 8 vertical + 8 bevel + 2 top = 20 tris.
    """
    cx = 0.5 * (PLATE_S0 + PLATE_S1)  # 100.0
    x0, x1 = cx - TREAD_LEN_X * 0.5, cx + TREAD_LEN_X * 0.5  # 25.0 .. 175.0
    y0, y1 = y_center - TREAD_WID_Y * 0.5, y_center + TREAD_WID_Y * 0.5
    d = TREAD_BEVEL_XY  # 0.2 cm

    outer_xy = [(x0, y0), (x1, y0), (x1, y1), (x0, y1)]
    inner_xy = [(x0 + d, y0 + d), (x1 - d, y0 + d), (x1 - d, y1 - d), (x0 + d, y1 - d)]

    verts: list[tuple[float, float, float]] = []
    for x, y in outer_xy:
        verts.append((x, y, TREAD_Z_MIN))       # 0..3
    for x, y in outer_xy:
        verts.append((x, y, TREAD_Z_SHOULDER))  # 4..7
    for x, y in inner_xy:
        verts.append((x, y, TREAD_Z_MAX))       # 8..11

    tris: list[tuple[int, int, int]] = [
        (0, 2, 1), (0, 3, 2),   # bottom -Z
        (8, 9, 10), (8, 10, 11),  # top +Z
    ]
    for i in range(4):
        j = (i + 1) % 4
        # Vertical skirt ring 0 -> ring 1
        tris.append((i, j, 4 + j))
        tris.append((i, 4 + j, 4 + i))
        # 45-deg top bevel ring 1 -> ring 2
        tris.append((4 + i, 4 + j, 8 + j))
        tris.append((4 + i, 8 + j, 8 + i))

    return {"name": "canonical_tread", "material": "M_ShellSteel", "verts": verts, "tris": tris}


def build_prototype_pieces() -> list[dict[str, Any]]:
    """Build all 21 closed watertight pieces (508 tris total) in deterministic order."""
    pieces: list[dict[str, Any]] = [
        _build_closed_box(
            f"{MESH_NAME}_base",
            "M_ShellGrate",
            -HALF_CM, HALF_CM,
            -HALF_CM, HALF_CM,
            BASE_Z_MIN, BASE_Z_MAX,
        )
    ]
    canon_plate = _build_canonical_subplate()
    canon_treads = [_build_canonical_tread(c) for c in TREAD_Y_CENTERS]

    for k, (sx, sy) in enumerate(QUADRANTS):
        pieces.append(_reflect_piece(canon_plate, sx, sy, f"{MESH_NAME}_p{k}"))
        for j, ct in enumerate(canon_treads):
            pieces.append(_reflect_piece(ct, sx, sy, f"{MESH_NAME}_tread{k}_{j}"))
    return pieces


# ---------------------------------------------------------------------------
# Deterministic OBJ + MTL serialization
# ---------------------------------------------------------------------------
def build_mtl_text(palette: dict[str, Any]) -> str:
    lines = [
        f"# Wavefront MTL for {MESH_NAME}",
        "# Derived strictly from Art/Export/palette.json (offline prototype; no production edit)",
        "# Linear RGB converted to sRGB for Kd; PBR extension keys Pm (metallic), Pr (roughness), Ke (emissive)",
        "",
    ]
    for mat_name in REQUIRED_MATERIALS:
        pkey = PALETTE_KEYS[mat_name]
        rgb_lin, metallic, roughness, emissive = palette[pkey]
        srgb = [linear_to_srgb(c) for c in rgb_lin]
        ns = max(1.0, min(1000.0, (1.0 - float(roughness)) ** 2 * 1000.0))
        spec = 0.04 + 0.96 * float(metallic)
        ks = [spec * (0.5 + 0.5 * s) for s in srgb]
        lines.extend([
            f"newmtl {mat_name}",
            f"# palette_key={pkey} linear_rgb=({rgb_lin[0]:.4f}, {rgb_lin[1]:.4f}, {rgb_lin[2]:.4f}) "
            f"metallic={metallic:.2f} roughness={roughness:.2f} emissive={emissive:.2f}",
            f"Ka {srgb[0]*0.15:.6f} {srgb[1]*0.15:.6f} {srgb[2]*0.15:.6f}",
            f"Kd {srgb[0]:.6f} {srgb[1]:.6f} {srgb[2]:.6f}",
            f"Ks {ks[0]:.6f} {ks[1]:.6f} {ks[2]:.6f}",
            f"Ke {emissive:.6f} {emissive:.6f} {emissive:.6f}",
            f"Ns {ns:.3f}",
            f"Pm {float(metallic):.6f}",
            f"Pr {float(roughness):.6f}",
            "d 1.000000",
            "illum 2",
            "",
        ])
    return "\n".join(lines)


def build_obj_text(pieces: list[dict[str, Any]]) -> str:
    v_list: list[tuple[float, float, float]] = []
    vt_map: dict[tuple[float, float], int] = {}
    vt_list: list[tuple[float, float]] = []
    vn_map: dict[tuple[float, float, float], int] = {}
    vn_list: list[tuple[float, float, float]] = []

    def get_vt(uv: tuple[float, float]) -> int:
        key = (r6(uv[0]), r6(uv[1]))
        idx = vt_map.get(key)
        if idx is None:
            idx = len(vt_list) + 1
            vt_map[key] = idx
            vt_list.append(key)
        return idx

    def get_vn(nrm: tuple[float, float, float]) -> int:
        key = (r6(nrm[0]), r6(nrm[1]), r6(nrm[2]))
        idx = vn_map.get(key)
        if idx is None:
            idx = len(vn_list) + 1
            vn_map[key] = idx
            vn_list.append(key)
        return idx

    group_faces: list[tuple[str, str, list[tuple[tuple[int, int, int], tuple[int, int, int], tuple[int, int, int]]]]] = []
    for piece in pieces:
        base_v = len(v_list) + 1
        for p in piece["verts"]:
            v_list.append((r6(p[0]), r6(p[1]), r6(p[2])))
        faces = []
        for i0, i1, i2 in piece["tris"]:
            p0, p1, p2 = piece["verts"][i0], piece["verts"][i1], piece["verts"][i2]
            nrm, _ = tri_normal_and_area(p0, p1, p2)
            n_idx = get_vn(nrm)
            uv0 = get_vt(box_uv(p0, nrm))
            uv1 = get_vt(box_uv(p1, nrm))
            uv2 = get_vt(box_uv(p2, nrm))
            faces.append((
                (base_v + i0, uv0, n_idx),
                (base_v + i1, uv1, n_idx),
                (base_v + i2, uv2, n_idx),
            ))
        group_faces.append((piece["name"], piece["material"], faces))

    total_tris = sum(len(f) for _, _, f in group_faces)
    lines = [
        f"# Wavefront OBJ: {MESH_NAME}",
        "# Offline low-triangle Keel floor tile prototype (1 unit = 1 cm, X right, Y forward, Z up)",
        f"# Pieces: {len(pieces)} watertight outward shells | Vertices: {len(v_list)} | Triangles: {total_tris}",
        f"# UV0: world-scale box projection (1 UV = 400 cm, matching Art/blender/build_keel_shell_kit.py:640)",
        f"mtllib {MTL_FILENAME}",
        f"o {MESH_NAME}",
        "",
    ]
    for x, y, z in v_list:
        lines.append(f"v {x:.6f} {y:.6f} {z:.6f}")
    lines.append("")
    for u, v in vt_list:
        lines.append(f"vt {u:.6f} {v:.6f}")
    lines.append("")
    for nx, ny, nz in vn_list:
        lines.append(f"vn {nx:.6f} {ny:.6f} {nz:.6f}")
    lines.append("")
    for gname, mat, faces in group_faces:
        lines.append(f"g {gname}")
        lines.append(f"usemtl {mat}")
        for (v0, t0, n0), (v1, t1, n1), (v2, t2, n2) in faces:
            lines.append(f"f {v0}/{t0}/{n0} {v1}/{t1}/{n1} {v2}/{t2}/{n2}")
        lines.append("")
    return "\n".join(lines)


# ---------------------------------------------------------------------------
# Independent FBX 7400 binary parser (stdlib struct + zlib)
# ---------------------------------------------------------------------------
def parse_fbx_binary_mesh(path: Path) -> dict[str, Any]:
    data = path.read_bytes()
    if data[:21] != b"Kaydara FBX Binary  \x00":
        raise ValueError(f"{path} is not a binary FBX file")
    version = struct.unpack_from("<I", data, 23)[0]
    pos = 27

    def read_prop(p: int) -> tuple[Any, int]:
        code = chr(data[p])
        p += 1
        if code == "Y":
            return struct.unpack_from("<h", data, p)[0], p + 2
        if code == "C":
            return bool(data[p]), p + 1
        if code == "I":
            return struct.unpack_from("<i", data, p)[0], p + 4
        if code == "F":
            return struct.unpack_from("<f", data, p)[0], p + 4
        if code == "D":
            return struct.unpack_from("<d", data, p)[0], p + 8
        if code == "L":
            return struct.unpack_from("<q", data, p)[0], p + 8
        if code in ("f", "d", "l", "i", "b"):
            arr_len, enc, comp_len = struct.unpack_from("<III", data, p)
            p += 12
            raw = data[p:p + comp_len]
            p += comp_len
            if enc == 1:
                raw = zlib.decompress(raw)
            fmt = {"f": "f", "d": "d", "l": "q", "i": "i", "b": "B"}[code]
            return list(struct.unpack(f"<{arr_len}{fmt}", raw)), p
        if code in ("S", "R"):
            slen = struct.unpack_from("<I", data, p)[0]
            p += 4
            raw = data[p:p + slen]
            p += slen
            return (raw.decode("utf-8", errors="replace") if code == "S" else raw), p
        raise ValueError(f"Unsupported FBX property type {code!r} at byte {p}")

    def read_node(p: int) -> tuple[dict[str, Any] | None, int]:
        if version >= 7500:
            end_offset, num_props, _, name_len = struct.unpack_from("<QQQB", data, p)
            p += 25
            null_size = 25
        else:
            end_offset, num_props, _, name_len = struct.unpack_from("<IIIB", data, p)
            p += 13
            null_size = 13
        if end_offset == 0:
            return None, p
        name = data[p:p + name_len].decode("ascii", errors="replace")
        p += name_len
        props = []
        for _ in range(num_props):
            val, p = read_prop(p)
            props.append(val)
        children = []
        if p < end_offset:
            while p < end_offset - null_size:
                child, p = read_node(p)
                if child is None:
                    break
                children.append(child)
            p = end_offset
        return {"name": name, "props": props, "children": children}, p

    nodes = []
    while pos < len(data):
        node, pos = read_node(pos)
        if node is None:
            break
        nodes.append(node)

    def find_all(ns: list[dict[str, Any]], target: str) -> list[dict[str, Any]]:
        out = []
        for n in ns:
            if n["name"] == target:
                out.append(n)
            out.extend(find_all(n["children"], target))
        return out

    mat_names = [m["props"][1].split("\x00")[0] for m in find_all(nodes, "Material")]
    geom = find_all(nodes, "Geometry")[0]
    verts_flat: list[float] = []
    pvi: list[int] = []
    mat_idx: list[int] = []
    uvs_flat: list[float] = []
    for c in geom["children"]:
        if c["name"] == "Vertices":
            verts_flat = c["props"][0]
        elif c["name"] == "PolygonVertexIndex":
            pvi = c["props"][0]
        elif c["name"] == "LayerElementMaterial":
            for cc in c["children"]:
                if cc["name"] == "Materials":
                    mat_idx = cc["props"][0]
        elif c["name"] == "LayerElementUV":
            for cc in c["children"]:
                if cc["name"] == "UV":
                    uvs_flat = cc["props"][0]

    verts = [(verts_flat[3 * i], verts_flat[3 * i + 1], verts_flat[3 * i + 2]) for i in range(len(verts_flat) // 3)]
    polys: list[list[int]] = []
    cur: list[int] = []
    for idx in pvi:
        if idx < 0:
            cur.append(~idx)
            polys.append(cur)
            cur = []
        else:
            cur.append(idx)

    tris_by_mat: Counter[str] = Counter()
    polys_by_mat: Counter[str] = Counter()
    poly_mats: list[str] = []
    for pi, poly in enumerate(polys):
        mi = mat_idx[pi] if len(mat_idx) == len(polys) else (mat_idx[0] if mat_idx else 0)
        mname = mat_names[mi] if mi < len(mat_names) else f"slot_{mi}"
        poly_mats.append(mname)
        polys_by_mat[mname] += 1
        tris_by_mat[mname] += len(poly) - 2

    # Connected components
    parent = list(range(len(verts)))

    def find(a: int) -> int:
        while parent[a] != a:
            parent[a] = parent[parent[a]]
            a = parent[a]
        return a

    def union(a: int, b: int) -> None:
        ra, rb = find(a), find(b)
        if ra != rb:
            parent[ra] = rb

    for poly in polys:
        for vi in poly[1:]:
            union(poly[0], vi)
    comp_map: dict[int, list[int]] = {}
    for pi, poly in enumerate(polys):
        comp_map.setdefault(find(poly[0]), []).append(pi)

    xs = [v[0] for v in verts]
    ys = [v[1] for v in verts]
    zs = [v[2] for v in verts]
    return {
        "path": str(path),
        "fbx_version": version,
        "bytes": len(data),
        "sha256": sha256_bytes(data),
        "materials": mat_names,
        "vertex_count": len(verts),
        "polygon_count": len(polys),
        "triangle_count": sum(len(p) - 2 for p in polys),
        "component_count": len(comp_map),
        "tris_by_material": dict(tris_by_mat),
        "polys_by_material": dict(polys_by_mat),
        "bounds": {
            "x": [r6(min(xs)), r6(max(xs))],
            "y": [r6(min(ys)), r6(max(ys))],
            "z": [r6(min(zs)), r6(max(zs))],
        },
        "uv_pair_count": len(uvs_flat) // 2,
        "verts": verts,
        "polys": polys,
        "poly_mats": poly_mats,
    }


# ---------------------------------------------------------------------------
# Independent Wavefront OBJ + MTL parser & strict validator
# ---------------------------------------------------------------------------
def parse_obj_file(obj_path: Path) -> dict[str, Any]:
    verts: list[tuple[float, float, float]] = []
    uvs: list[tuple[float, float]] = []
    normals: list[tuple[float, float, float]] = []
    faces: list[dict[str, Any]] = []
    mtllibs: list[str] = []
    parse_errors: list[str] = []

    cur_group = "default"
    cur_mat = ""
    for lineno, raw in enumerate(obj_path.read_text(encoding="utf-8").splitlines(), 1):
        line = raw.strip()
        if not line or line.startswith("#"):
            continue
        parts = line.split()
        cmd = parts[0]
        if cmd == "mtllib" and len(parts) >= 2:
            mtllibs.append(" ".join(parts[1:]))
        elif cmd == "g":
            cur_group = " ".join(parts[1:]) if len(parts) > 1 else "default"
        elif cmd == "usemtl" and len(parts) >= 2:
            cur_mat = parts[1]
        elif cmd == "v":
            if len(parts) < 4:
                parse_errors.append(f"L{lineno}: malformed v")
                continue
            try:
                verts.append((float(parts[1]), float(parts[2]), float(parts[3])))
            except ValueError:
                parse_errors.append(f"L{lineno}: non-numeric v")
        elif cmd == "vt":
            if len(parts) < 3:
                parse_errors.append(f"L{lineno}: malformed vt")
                continue
            try:
                uvs.append((float(parts[1]), float(parts[2])))
            except ValueError:
                parse_errors.append(f"L{lineno}: non-numeric vt")
        elif cmd == "vn":
            if len(parts) < 4:
                parse_errors.append(f"L{lineno}: malformed vn")
                continue
            try:
                normals.append((float(parts[1]), float(parts[2]), float(parts[3])))
            except ValueError:
                parse_errors.append(f"L{lineno}: non-numeric vn")
        elif cmd == "f":
            toks = parts[1:]
            vi_list: list[int] = []
            ti_list: list[int | None] = []
            ni_list: list[int | None] = []
            for tok in toks:
                subs = tok.split("/")
                try:
                    vi = int(subs[0])
                    vi = vi - 1 if vi > 0 else len(verts) + vi
                except (ValueError, IndexError):
                    parse_errors.append(f"L{lineno}: malformed face vertex {tok!r}")
                    vi = -1
                ti = None
                if len(subs) >= 2 and subs[1] != "":
                    try:
                        tval = int(subs[1])
                        ti = tval - 1 if tval > 0 else len(uvs) + tval
                    except ValueError:
                        parse_errors.append(f"L{lineno}: malformed face uv {tok!r}")
                ni = None
                if len(subs) >= 3 and subs[2] != "":
                    try:
                        nval = int(subs[2])
                        ni = nval - 1 if nval > 0 else len(normals) + nval
                    except ValueError:
                        parse_errors.append(f"L{lineno}: malformed face normal {tok!r}")
                vi_list.append(vi)
                ti_list.append(ti)
                ni_list.append(ni)
            faces.append({
                "lineno": lineno,
                "group": cur_group,
                "material": cur_mat,
                "v": vi_list,
                "vt": ti_list,
                "vn": ni_list,
            })

    return {
        "path": str(obj_path),
        "mtllibs": mtllibs,
        "verts": verts,
        "uvs": uvs,
        "normals": normals,
        "faces": faces,
        "parse_errors": parse_errors,
    }


def parse_mtl_file(mtl_path: Path) -> dict[str, dict[str, Any]]:
    mats: dict[str, dict[str, Any]] = {}
    cur: str | None = None
    for raw in mtl_path.read_text(encoding="utf-8").splitlines():
        line = raw.strip()
        if not line or line.startswith("#"):
            continue
        parts = line.split()
        cmd = parts[0]
        if cmd == "newmtl" and len(parts) >= 2:
            cur = parts[1]
            mats[cur] = {}
        elif cur is not None and len(parts) >= 2:
            try:
                vals = [float(x) for x in parts[1:]]
                mats[cur][cmd] = vals[0] if len(vals) == 1 else vals
            except ValueError:
                mats[cur][cmd] = " ".join(parts[1:])
    return mats


def validate_obj_mesh(
    obj_path: Path,
    *,
    mtl_path: Path | None = None,
    palette: dict[str, Any] | None = None,
    fit_manifest: dict[str, Any] | None = None,
    tri_budget: int = DEFAULT_TRI_BUDGET,
) -> tuple[bool, list[dict[str, str]], dict[str, Any]]:
    """Strictly validate an exported OBJ mesh (and optional MTL/fit contract)."""
    errors: list[dict[str, str]] = []

    def fail(code: str, msg: str) -> None:
        errors.append({"code": code, "message": msg})

    parsed = parse_obj_file(obj_path)
    for pe in parsed["parse_errors"]:
        fail("PARSE_ERROR", pe)

    verts = parsed["verts"]
    uvs = parsed["uvs"]
    normals = parsed["normals"]
    faces = parsed["faces"]

    if not verts or not faces:
        fail("EMPTY_MESH", "OBJ has no vertices or faces")
        return False, errors, {}

    # 1. Finiteness checks
    for i, (x, y, z) in enumerate(verts):
        if not (math.isfinite(x) and math.isfinite(y) and math.isfinite(z)):
            fail("NON_FINITE", f"Vertex {i} has non-finite coordinate {(x, y, z)}")
            break
    for i, (u, v) in enumerate(uvs):
        if not (math.isfinite(u) and math.isfinite(v)):
            fail("NON_FINITE", f"UV {i} has non-finite coordinate {(u, v)}")
            break
    for i, (nx, ny, nz) in enumerate(normals):
        if not (math.isfinite(nx) and math.isfinite(ny) and math.isfinite(nz)):
            fail("NON_FINITE", f"Normal {i} has non-finite coordinate {(nx, ny, nz)}")
            break

    # 2. Triangle-only check & budget
    tri_count = 0
    for f in faces:
        n = len(f["v"])
        if n != 3:
            fail("NON_TRIANGLE", f"Line {f['lineno']}: face has {n} vertices (expected strictly triangulated = 3)")
            if n >= 3:
                tri_count += n - 2
        else:
            tri_count += 1

    if tri_count > tri_budget:
        fail("TRI_BUDGET", f"Triangle count {tri_count} exceeds budget <= {tri_budget}")

    if any(e["code"] == "NON_FINITE" for e in errors):
        return False, errors, {"triangle_count": tri_count, "vertex_count": len(verts)}

    # 3. Face validity: indices, non-zero area, normals, UVs
    zero_area_count = 0
    bad_normal_count = 0
    bad_uv_count = 0
    min_tri_area = float("inf")
    min_uv_area = float("inf")
    min_normal_dot = 1.0
    used_verts: set[int] = set()
    used_uvs: list[tuple[float, float]] = []

    for f in faces:
        if len(f["v"]) != 3:
            continue
        i0, i1, i2 = f["v"]
        if not (0 <= i0 < len(verts) and 0 <= i1 < len(verts) and 0 <= i2 < len(verts)):
            fail("INDEX_OUT_OF_RANGE", f"Line {f['lineno']}: vertex index out of range")
            continue
        used_verts.update((i0, i1, i2))
        p0, p1, p2 = verts[i0], verts[i1], verts[i2]
        gn, area = tri_normal_and_area(p0, p1, p2)
        min_tri_area = min(min_tri_area, area)
        if area <= 1e-4:
            zero_area_count += 1

        # Normal check
        for ni in f["vn"]:
            if ni is None or not (0 <= ni < len(normals)):
                bad_normal_count += 1
                continue
            nv = normals[ni]
            nl = v_len(nv)
            dot = v_dot(nv, gn) if area > 1e-12 else 0.0
            min_normal_dot = min(min_normal_dot, dot)
            if abs(nl - 1.0) > 1e-3 or dot < 0.99:
                bad_normal_count += 1

        # UV check
        if any(ti is None or not (0 <= ti < len(uvs)) for ti in f["vt"]):
            bad_uv_count += 1
        else:
            uv0, uv1, uv2 = uvs[f["vt"][0]], uvs[f["vt"][1]], uvs[f["vt"][2]]
            used_uvs.extend((uv0, uv1, uv2))
            uv_area = 0.5 * abs(
                (uv1[0] - uv0[0]) * (uv2[1] - uv0[1]) - (uv2[0] - uv0[0]) * (uv1[1] - uv0[1])
            )
            min_uv_area = min(min_uv_area, uv_area)
            if uv_area <= 1e-10:
                bad_uv_count += 1

    if zero_area_count:
        fail("ZERO_AREA_FACE", f"{zero_area_count} zero-area or degenerate triangle(s) detected")
    if bad_normal_count:
        fail("INVALID_NORMAL", f"{bad_normal_count} missing, non-unit, or misaligned face normal(s)")
    if bad_uv_count:
        fail("INVALID_UV", f"{bad_uv_count} missing or degenerate UV triangle(s)")

    if used_uvs:
        u_vals = [uv[0] for uv in used_uvs]
        v_vals = [uv[1] for uv in used_uvs]
        if min(u_vals) < -0.501 or max(u_vals) > 0.501 or min(v_vals) < -0.501 or max(v_vals) > 0.501:
            fail(
                "INVALID_UV",
                f"UV range U[{min(u_vals):.4f},{max(u_vals):.4f}] V[{min(v_vals):.4f},{max(v_vals):.4f}] "
                f"outside world-scale [-0.5, 0.5] box projection",
            )

    # 4. Overall bounds & height budget
    used_coords = [verts[i] for i in used_verts]
    xs = [p[0] for p in used_coords]
    ys = [p[1] for p in used_coords]
    zs = [p[2] for p in used_coords]
    xmin, xmax = min(xs), max(xs)
    ymin, ymax = min(ys), max(ys)
    zmin, zmax = min(zs), max(zs)

    tol = 1e-3
    if (
        abs(xmin - (-HALF_CM)) > tol
        or abs(xmax - HALF_CM) > tol
        or abs(ymin - (-HALF_CM)) > tol
        or abs(ymax - HALF_CM) > tol
    ):
        fail(
            "XY_FOOTPRINT",
            f"Footprint X[{xmin:.4f},{xmax:.4f}] Y[{ymin:.4f},{ymax:.4f}] != [-200,200]x[-200,200] cm",
        )
    if abs(zmin - BASE_Z_MIN) > tol or abs(zmax - TREAD_Z_MAX) > tol:
        fail("Z_BOUNDS", f"Z bounds [{zmin:.4f}, {zmax:.4f}] != [-16.0, +0.8] cm")

    tread_after_lift = zmax + REQUIRED_LIFT_CM
    if tread_after_lift > MAX_TREAD_ABOVE_COLLISION_CM + 1e-5:
        fail(
            "TREAD_HEIGHT_BUDGET",
            f"Max tread height after +{REQUIRED_LIFT_CM} cm lift is +{tread_after_lift:.4f} cm (> {MAX_TREAD_ABOVE_COLLISION_CM} cm)",
        )

    # 5. Connected components via geometric vertex weld (independent of group tags!)
    weld_map: dict[tuple[int, int, int], int] = {}
    v_to_w: list[int] = []
    w_coords: list[tuple[float, float, float]] = []
    for p in verts:
        key = (round(p[0] * 10000), round(p[1] * 10000), round(p[2] * 10000))
        wid = weld_map.get(key)
        if wid is None:
            wid = len(w_coords)
            weld_map[key] = wid
            w_coords.append(p)
        v_to_w.append(wid)

    parent = list(range(len(w_coords)))

    def find(a: int) -> int:
        while parent[a] != a:
            parent[a] = parent[parent[a]]
            a = parent[a]
        return a

    def union(a: int, b: int) -> None:
        ra, rb = find(a), find(b)
        if ra != rb:
            parent[ra] = rb

    tri_faces = [f for f in faces if len(f["v"]) == 3 and all(0 <= vi < len(verts) for vi in f["v"])]
    for f in tri_faces:
        w0, w1, w2 = v_to_w[f["v"][0]], v_to_w[f["v"][1]], v_to_w[f["v"][2]]
        union(w0, w1)
        union(w0, w2)

    comp_faces: dict[int, list[dict[str, Any]]] = {}
    for f in tri_faces:
        r = find(v_to_w[f["v"][0]])
        comp_faces.setdefault(r, []).append(f)

    # Per-component watertightness, outward signed volume, materials, and geometry classification
    comp_summaries: list[dict[str, Any]] = []
    mats_tri_count: Counter[str] = Counter()
    open_pieces = 0
    nonmanifold_pieces = 0
    inverted_pieces = 0
    mixed_mat_pieces = 0

    base_comps: list[dict[str, Any]] = []
    plate_comps: list[dict[str, Any]] = []
    tread_comps: list[dict[str, Any]] = []

    for r, cfaces in comp_faces.items():
        half_edges: Counter[tuple[int, int]] = Counter()
        undir_edges: Counter[tuple[int, int]] = Counter()
        signed_vol6 = 0.0
        wset: set[int] = set()
        cmats: set[str] = set()
        cgroups: set[str] = set()

        for f in cfaces:
            w0, w1, w2 = v_to_w[f["v"][0]], v_to_w[f["v"][1]], v_to_w[f["v"][2]]
            wset.update((w0, w1, w2))
            cmats.add(f["material"])
            cgroups.add(f["group"])
            mats_tri_count[f["material"]] += 1
            for a, b in ((w0, w1), (w1, w2), (w2, w0)):
                half_edges[(a, b)] += 1
                undir_edges[(a, b) if a < b else (b, a)] += 1
            p0, p1, p2 = w_coords[w0], w_coords[w1], w_coords[w2]
            signed_vol6 += v_dot(p0, v_cross(p1, p2))

        boundary_edges = sum(1 for _, cnt in undir_edges.items() if cnt == 1)
        nonmanifold_edges = sum(1 for _, cnt in undir_edges.items() if cnt > 2)
        bad_orientation_edges = sum(
            1 for (a, b), cnt in half_edges.items() if cnt != 1 or half_edges.get((b, a), 0) != 1
        )
        vol = signed_vol6 / 6.0

        if boundary_edges > 0:
            open_pieces += 1
        if nonmanifold_edges > 0 or bad_orientation_edges > 0:
            nonmanifold_pieces += 1
        if vol <= 0.0:
            inverted_pieces += 1
        if len(cmats) != 1:
            mixed_mat_pieces += 1

        pts = [w_coords[w] for w in wset]
        cxs = [p[0] for p in pts]
        cys = [p[1] for p in pts]
        czs = [p[2] for p in pts]
        mat = next(iter(cmats)) if len(cmats) == 1 else ",".join(sorted(cmats))
        summary = {
            "groups": sorted(cgroups),
            "material": mat,
            "tris": len(cfaces),
            "verts": len(wset),
            "bounds_x": [r6(min(cxs)), r6(max(cxs))],
            "bounds_y": [r6(min(cys)), r6(max(cys))],
            "bounds_z": [r6(min(czs)), r6(max(czs))],
            "signed_volume_cm3": r6(vol),
            "boundary_edges": boundary_edges,
            "nonmanifold_edges": nonmanifold_edges,
            "orientation_mismatches": bad_orientation_edges,
            "pts": pts,
        }
        comp_summaries.append(summary)
        if mat == "M_ShellGrate":
            base_comps.append(summary)
        elif mat == "M_ShellHull":
            plate_comps.append(summary)
        elif mat == "M_ShellSteel":
            tread_comps.append(summary)

    if open_pieces:
        fail("NOT_CLOSED", f"{open_pieces} component(s) have open boundary edges (not closed watertight shells)")
    if nonmanifold_pieces:
        fail("NON_MANIFOLD", f"{nonmanifold_pieces} component(s) have non-manifold or inconsistent edge orientation")
    if inverted_pieces:
        fail("WINDING", f"{inverted_pieces} component(s) have non-positive signed volume (inward/inverted winding)")
    if mixed_mat_pieces:
        fail("MATERIAL_SEPARATION", f"{mixed_mat_pieces} component(s) mix multiple materials")

    # 6. Material separation & exact 21-piece structure
    found_mats = set(mats_tri_count.keys())
    if found_mats != set(REQUIRED_MATERIALS):
        fail("MATERIAL_SEPARATION", f"Materials {sorted(found_mats)} != required {list(REQUIRED_MATERIALS)}")

    if len(base_comps) != 1:
        fail("BASE_COUNT", f"Expected 1 M_ShellGrate base piece, found {len(base_comps)}")
    else:
        b = base_comps[0]
        if (
            abs(b["bounds_x"][0] + 200.0) > tol
            or abs(b["bounds_x"][1] - 200.0) > tol
            or abs(b["bounds_y"][0] + 200.0) > tol
            or abs(b["bounds_y"][1] - 200.0) > tol
            or abs(b["bounds_z"][0] - BASE_Z_MIN) > tol
            or abs(b["bounds_z"][1] - BASE_Z_MAX) > tol
        ):
            fail("BASE_GEOMETRY", f"Base slab bounds mismatch: {b['bounds_x']} {b['bounds_y']} {b['bounds_z']}")

    # 4 chamfered subplates
    if len(plate_comps) != 4:
        fail("SUBPLATE_COUNT", f"Expected 4 M_ShellHull subplates, found {len(plate_comps)}")
    else:
        seen_quads: set[tuple[int, int]] = set()
        for pc in plate_comps:
            bx, by, bz = pc["bounds_x"], pc["bounds_y"], pc["bounds_z"]
            sx = -1 if bx[1] < 0 else 1
            sy = -1 if by[1] < 0 else 1
            seen_quads.add((sx, sy))
            exp_s = (-196.0, -4.0) if sx < 0 else (4.0, 196.0)
            exp_t = (-196.0, -4.0) if sy < 0 else (4.0, 196.0)
            if (
                abs(bx[0] - exp_s[0]) > tol
                or abs(bx[1] - exp_s[1]) > tol
                or abs(by[0] - exp_t[0]) > tol
                or abs(by[1] - exp_t[1]) > tol
                or abs(bz[0] - PLATE_Z_MIN) > tol
                or abs(bz[1] - PLATE_Z_MAX) > tol
            ):
                fail("SUBPLATE_GEOMETRY", f"Subplate {(sx, sy)} bounds mismatch: X{bx} Y{by} Z{bz}")
            # Verify 22 cm 45-deg chamfers at all 4 corners on actual vertices
            corners = [(exp_s[0], exp_t[0]), (exp_s[1], exp_t[0]), (exp_s[1], exp_t[1]), (exp_s[0], exp_t[1])]
            for cx, cy in corners:
                # No vertex may enter the excluded 22 cm corner triangle
                min_manhattan = min(abs(p[0] - cx) + abs(p[1] - cy) for p in pc["pts"])
                if min_manhattan < PLATE_CHAMFER - 0.05:
                    fail(
                        "CHAMFER_GEOMETRY",
                        f"Subplate {(sx, sy)} corner {(cx, cy)} missing 22 cm chamfer (min L1 dist={min_manhattan:.3f} cm)",
                    )
                # At least two bottom-ring vertices must lie right on the 22 cm chamfer cut
                on_chamfer = [
                    p for p in pc["pts"]
                    if abs(p[2] - PLATE_Z_MIN) < 0.05 and abs((abs(p[0] - cx) + abs(p[1] - cy)) - PLATE_CHAMFER) < 0.05
                ]
                if len(on_chamfer) < 2:
                    fail(
                        "CHAMFER_GEOMETRY",
                        f"Subplate {(sx, sy)} corner {(cx, cy)} lacks 22 cm 45-deg chamfer edge vertices",
                    )
        if seen_quads != set(QUADRANTS):
            fail("SUBPLATE_GEOMETRY", f"Subplate quadrants {sorted(seen_quads)} != {list(QUADRANTS)}")

    # 16 tread strips at exact build_keel_shell_kit.py:457-470 coordinates
    if len(tread_comps) != 16:
        fail("TREAD_COUNT", f"Expected 16 M_ShellSteel tread strips, found {len(tread_comps)}")
    expected_treads: set[tuple[float, float]] = set()
    for sx, sy in QUADRANTS:
        xc = -100.0 if sx < 0 else 100.0
        for c in TREAD_Y_CENTERS:
            expected_treads.add((xc, sy * c))
    matched_treads: set[tuple[float, float]] = set()
    for tc in tread_comps:
        bx, by, bz = tc["bounds_x"], tc["bounds_y"], tc["bounds_z"]
        cx = round(0.5 * (bx[0] + bx[1]), 3)
        cy = round(0.5 * (by[0] + by[1]), 3)
        sx_len = bx[1] - bx[0]
        sy_len = by[1] - by[0]
        key = (round(cx), round(cy))
        if (
            key not in expected_treads
            or abs(cx - key[0]) > tol
            or abs(cy - key[1]) > tol
            or abs(sx_len - TREAD_LEN_X) > tol
            or abs(sy_len - TREAD_WID_Y) > tol
            or abs(bz[0] - TREAD_Z_MIN) > tol
            or abs(bz[1] - TREAD_Z_MAX) > tol
        ):
            fail(
                "TREAD_GEOMETRY",
                f"Tread at center ({cx},{cy}) size ({sx_len:.3f},{sy_len:.3f}) Z{bz} mismatches build_keel_shell_kit.py:466-469",
            )
        else:
            matched_treads.add(key)
    missing_treads = expected_treads - matched_treads
    if missing_treads:
        fail("MISSING_TREAD", f"Missing {len(missing_treads)} expected tread strip(s): {sorted(missing_treads)}")

    # 7. Exact D2 mirror symmetry (x -> -x and y -> -y) on vertices, component envelopes,
    # and triangle centroids of all non-axis-straddling pieces (4 subplates + 16 treads).
    v_set_q = {(round(p[0] * 1000), round(p[1] * 1000), round(p[2] * 1000)) for p in w_coords}
    sym_x_miss = sum(1 for (x, y, z) in v_set_q if (-x, y, z) not in v_set_q)
    sym_y_miss = sum(1 for (x, y, z) in v_set_q if (x, -y, z) not in v_set_q)
    comp_box_q = Counter(
        (
            c["material"],
            c["tris"],
            round(c["bounds_x"][0] * 1000),
            round(c["bounds_x"][1] * 1000),
            round(c["bounds_y"][0] * 1000),
            round(c["bounds_y"][1] * 1000),
            round(c["bounds_z"][0] * 1000),
            round(c["bounds_z"][1] * 1000),
        )
        for c in comp_summaries
    )
    comp_sym_x_miss = sum(
        abs(cnt - comp_box_q.get((m, t, -x1, -x0, y0, y1, z0, z1), 0))
        for (m, t, x0, x1, y0, y1, z0, z1), cnt in comp_box_q.items()
    )
    comp_sym_y_miss = sum(
        abs(cnt - comp_box_q.get((m, t, x0, x1, -y1, -y0, z0, z1), 0))
        for (m, t, x0, x1, y0, y1, z0, z1), cnt in comp_box_q.items()
    )
    tri_centroids_q = Counter()
    for f in tri_faces:
        if f["material"] == "M_ShellGrate":
            continue  # Single axis-straddling 12-tri base box is checked via vertex + box D2 above
        p0, p1, p2 = verts[f["v"][0]], verts[f["v"][1]], verts[f["v"][2]]
        tri_centroids_q[(
            round((p0[0] + p1[0] + p2[0]) * 1000 / 3.0),
            round((p0[1] + p1[1] + p2[1]) * 1000 / 3.0),
            round((p0[2] + p1[2] + p2[2]) * 1000 / 3.0),
            f["material"],
        )] += 1
    tri_sym_x_miss = sum(
        abs(cnt - tri_centroids_q.get((-x, y, z, m), 0))
        for (x, y, z, m), cnt in tri_centroids_q.items()
    )
    tri_sym_y_miss = sum(
        abs(cnt - tri_centroids_q.get((x, -y, z, m), 0))
        for (x, y, z, m), cnt in tri_centroids_q.items()
    )
    if sym_x_miss or sym_y_miss or comp_sym_x_miss or comp_sym_y_miss or tri_sym_x_miss or tri_sym_y_miss:
        fail(
            "SYMMETRY",
            f"D2 symmetry broken: vert_miss=({sym_x_miss},{sym_y_miss}), "
            f"comp_miss=({comp_sym_x_miss},{comp_sym_y_miss}), tri_miss=({tri_sym_x_miss},{tri_sym_y_miss})",
        )

    # 8. Optional MTL parity check against Art/Export/palette.json
    if mtl_path is not None:
        if not mtl_path.exists():
            fail("MTL_CONTRACT", f"Companion MTL missing: {mtl_path}")
        else:
            mtl = parse_mtl_file(mtl_path)
            for mname in REQUIRED_MATERIALS:
                if mname not in mtl:
                    fail("MTL_CONTRACT", f"Material {mname} missing in {mtl_path.name}")
                elif palette is not None:
                    _, metallic, roughness, _ = palette[PALETTE_KEYS[mname]]
                    if abs(float(mtl[mname].get("Pm", -1.0)) - float(metallic)) > 1e-4:
                        fail("MTL_CONTRACT", f"{mname} metallic mismatch in MTL")
                    if abs(float(mtl[mname].get("Pr", -1.0)) - float(roughness)) > 1e-4:
                        fail("MTL_CONTRACT", f"{mname} roughness mismatch in MTL")

    # 9. Optional 7x10 mirrored fit contract check against keel_deck_fit_manifest.json
    fit_summary: dict[str, Any] = {}
    if fit_manifest is not None:
        gf = fit_manifest["grid_fit"]
        zb = fit_manifest["z_and_tread_budget"]
        scale_x, scale_y = gf["scale_xy"]
        tile_w = (xmax - xmin) * scale_x
        tile_h = (ymax - ymin) * scale_y
        slab_w = tile_w * gf["tiles_per_slab_xy"][0]
        slab_h = tile_h * gf["tiles_per_slab_xy"][1]
        if abs(slab_w - 2600.0) > 1e-2 or abs(slab_h - 4000.0) > 1e-2:
            fail("FIT_7X10_MIRRORED", f"7x10 scaled slab coverage {slab_w:.3f}x{slab_h:.3f} != 2600x4000 cm")
        pivot_z = float(zb["target_tile_pivot_z_cm"])
        world_tread_top = pivot_z + zmax
        world_plate_top = pivot_z + (plate_comps[0]["bounds_z"][1] if plate_comps else 0.0)
        world_base_top = pivot_z + (base_comps[0]["bounds_z"][1] if base_comps else -2.0)
        if world_plate_top <= SLAB_COLLISION_Z_CM + 1e-4:
            fail("FIT_7X10_MIRRORED", f"Plate top {world_plate_top:.3f} cm does not clear collision {SLAB_COLLISION_Z_CM}")
        if world_tread_top - SLAB_COLLISION_Z_CM > MAX_TREAD_ABOVE_COLLISION_CM + 1e-5:
            fail("TREAD_HEIGHT_BUDGET", f"World tread top {world_tread_top:.3f} cm exceeds +1.4 cm budget")
        fit_summary = {
            "grid_per_slab": gf["tiles_per_slab_xy"],
            "total_tiles": gf["total_tiles"],
            "scaled_tile_xy_cm": [r6(tile_w), r6(tile_h)],
            "scaled_slab_xy_cm": [r6(slab_w), r6(slab_h)],
            "world_base_top_z_cm": r6(world_base_top),
            "world_plate_top_z_cm": r6(world_plate_top),
            "world_tread_top_z_cm": r6(world_tread_top),
            "height_above_collision_cm": r6(world_tread_top - SLAB_COLLISION_Z_CM),
            "portal_sill_clearance_cm": r6(PORTAL_SILL_Z_CM - world_tread_top),
            "portal_sillglow_clearance_cm": r6(PORTAL_SILLGLOW_Z_CM - world_tread_top),
        }

    # Strip raw point arrays from returned summary
    clean_comps = [
        {k: v for k, v in c.items() if k != "pts"}
        for c in sorted(comp_summaries, key=lambda d: (d["material"], d["bounds_x"], d["bounds_y"]))
    ]
    metrics = {
        "vertex_count": len(verts),
        "welded_vertex_count": len(w_coords),
        "uv_count": len(uvs),
        "normal_count": len(normals),
        "triangle_count": tri_count,
        "budget_limit": tri_budget,
        "budget_headroom_tris": tri_budget - tri_count,
        "component_count": len(comp_summaries),
        "tris_by_material": dict(mats_tri_count),
        "bounds": {"x": [r6(xmin), r6(xmax)], "y": [r6(ymin), r6(ymax)], "z": [r6(zmin), r6(zmax)]},
        "min_triangle_area_cm2": r6(min_tri_area) if math.isfinite(min_tri_area) else 0.0,
        "min_uv_triangle_area": float(f"{min_uv_area:.6e}") if math.isfinite(min_uv_area) else 0.0,
        "min_normal_alignment_dot": r6(min_normal_dot),
        "watertight_all_pieces": open_pieces == 0 and nonmanifold_pieces == 0,
        "outward_winding_all_pieces": inverted_pieces == 0,
        "d2_symmetry_verified": (
            sym_x_miss == 0
            and sym_y_miss == 0
            and comp_sym_x_miss == 0
            and comp_sym_y_miss == 0
            and tri_sym_x_miss == 0
            and tri_sym_y_miss == 0
        ),
        "total_volume_cm3": r6(sum(c["signed_volume_cm3"] for c in clean_comps)),
        "fit_7x10": fit_summary,
        "components": clean_comps,
    }
    return len(errors) == 0, errors, metrics


# ---------------------------------------------------------------------------
# Cross-section profile extraction (actual FBX vs actual OBJ)
# ---------------------------------------------------------------------------
def extract_original_profiles(fbx_floorplate: dict[str, Any]) -> dict[str, Any]:
    verts = fbx_floorplate["verts"]
    polys = fbx_floorplate["polys"]
    pmats = fbx_floorplate["poly_mats"]

    # Plate (+X, +Y) XZ profile near Y=100 (X in [4, 20], top/side edge)
    plate_vset: set[int] = set()
    tread_vset: set[int] = set()
    for poly, m in zip(polys, pmats):
        xs = [verts[i][0] for i in poly]
        ys = [verts[i][1] for i in poly]
        if m == "M_ShellHull" and min(xs) > 0 and min(ys) > 0:
            plate_vset.update(poly)
        elif m == "M_ShellSteel" and min(xs) > 0 and 30.0 < min(ys) < 42.0:
            tread_vset.update(poly)

    # Mid-Y plate edge loop points (X <= 32 to show edge bevel & pillow slope clearly)
    mid_pts = sorted({
        (round(verts[i][0], 4), round(verts[i][2], 4))
        for i in plate_vset
        if abs(verts[i][1] - 100.0) < 5.0 and verts[i][0] <= 35.0
    })
    # Order around the cross-section loop: bottom (z < -1) descending X -> mid -> top (z >= -1) ascending X
    bottom_half = sorted([p for p in mid_pts if p[1] < -1.0], key=lambda p: -p[0])
    mid_half = [p for p in mid_pts if abs(p[1] + 1.0) <= 1e-4]
    top_half = sorted([p for p in mid_pts if p[1] > -1.0], key=lambda p: p[0])
    plate_rim_xz = bottom_half + mid_half + top_half

    # Tread YZ cross-section at X=100 cm: filter out X-end bevel vertices (at x=25.0 or x=175.0)
    # so only the true longitudinal prism cross-section octagon (at x=25.2 / 174.8) is plotted.
    tyz = sorted({
        (round(verts[i][1], 4), round(verts[i][2], 4))
        for i in tread_vset
        if 25.1 < verts[i][0] < 174.9
    })
    cy = 36.0
    cz = 0.4
    tread_yz = sorted(tyz, key=lambda p: math.atan2(p[1] - cz, p[0] - cy))

    return {
        "plate_rim_xz": plate_rim_xz,
        "plate_max_z_cm": r6(max(verts[i][2] for i in plate_vset)),
        "plate_min_x_cm": r6(min(verts[i][0] for i in plate_vset)),
        "tread_yz": tread_yz,
    }


def extract_lite_profiles() -> dict[str, Any]:
    plate_rim_xz = [
        (35.0, PLATE_Z_MIN),
        (PLATE_S0, PLATE_Z_MIN),
        (PLATE_S0, PLATE_Z_SHOULDER),
        (PLATE_S0 + PLATE_BEVEL_XY, PLATE_Z_MAX),
        (35.0, PLATE_Z_MAX),
    ]
    y0, y1 = 33.0, 39.0
    d = TREAD_BEVEL_XY
    tread_yz = [
        (y0, TREAD_Z_MIN),
        (y1, TREAD_Z_MIN),
        (y1, TREAD_Z_SHOULDER),
        (y1 - d, TREAD_Z_MAX),
        (y0 + d, TREAD_Z_MAX),
        (y0, TREAD_Z_SHOULDER),
    ]
    return {"plate_rim_xz": plate_rim_xz, "tread_yz": tread_yz}


# ---------------------------------------------------------------------------
# Lightweight pure-stdlib PNG Canvas & matched wire/profile SVG + PNG renderer
# ---------------------------------------------------------------------------
FONT_5X7: dict[str, list[str]] = {
    " ": ["00000", "00000", "00000", "00000", "00000", "00000", "00000"],
    "!": ["00100", "00100", "00100", "00100", "00100", "00000", "00100"],
    "%": ["11001", "11010", "00100", "01000", "10110", "00110", "00000"],
    "&": ["01100", "10010", "10100", "01000", "10101", "10010", "01101"],
    "(": ["00010", "00100", "01000", "01000", "01000", "00100", "00010"],
    ")": ["01000", "00100", "00010", "00010", "00010", "00100", "01000"],
    "*": ["00000", "10101", "01110", "11111", "01110", "10101", "00000"],
    "+": ["00000", "00100", "00100", "11111", "00100", "00100", "00000"],
    ",": ["00000", "00000", "00000", "00000", "00100", "00100", "01000"],
    "-": ["00000", "00000", "00000", "11111", "00000", "00000", "00000"],
    ".": ["00000", "00000", "00000", "00000", "00000", "01100", "01100"],
    "/": ["00001", "00010", "00100", "01000", "10000", "00000", "00000"],
    "0": ["01110", "10001", "10011", "10101", "11001", "10001", "01110"],
    "1": ["00100", "01100", "00100", "00100", "00100", "00100", "01110"],
    "2": ["01110", "10001", "00001", "00110", "01000", "10000", "11111"],
    "3": ["11110", "00001", "00001", "01110", "00001", "00001", "11110"],
    "4": ["00010", "00110", "01010", "10010", "11111", "00010", "00010"],
    "5": ["11111", "10000", "11110", "00001", "00001", "10001", "01110"],
    "6": ["01110", "10000", "11110", "10001", "10001", "10001", "01110"],
    "7": ["11111", "00001", "00010", "00100", "01000", "01000", "01000"],
    "8": ["01110", "10001", "10001", "01110", "10001", "10001", "01110"],
    "9": ["01110", "10001", "10001", "01111", "00001", "00010", "01100"],
    ":": ["00000", "00100", "00100", "00000", "00100", "00100", "00000"],
    ";": ["00000", "00100", "00100", "00000", "00100", "00100", "01000"],
    "<": ["00010", "00100", "01000", "10000", "01000", "00100", "00010"],
    "=": ["00000", "00000", "11111", "00000", "11111", "00000", "00000"],
    ">": ["01000", "00100", "00010", "00001", "00010", "00100", "01000"],
    "[": ["01110", "01000", "01000", "01000", "01000", "01000", "01110"],
    "]": ["01110", "00010", "00010", "00010", "00010", "00010", "01110"],
    "_": ["00000", "00000", "00000", "00000", "00000", "00000", "11111"],
    "|": ["00100", "00100", "00100", "00100", "00100", "00100", "00100"],
    "A": ["01110", "10001", "10001", "11111", "10001", "10001", "10001"],
    "B": ["11110", "10001", "10001", "11110", "10001", "10001", "11110"],
    "C": ["01110", "10001", "10000", "10000", "10000", "10001", "01110"],
    "D": ["11100", "10010", "10001", "10001", "10001", "10010", "11100"],
    "E": ["11111", "10000", "10000", "11110", "10000", "10000", "11111"],
    "F": ["11111", "10000", "10000", "11110", "10000", "10000", "10000"],
    "G": ["01110", "10001", "10000", "10111", "10001", "10001", "01110"],
    "H": ["10001", "10001", "10001", "11111", "10001", "10001", "10001"],
    "I": ["01110", "00100", "00100", "00100", "00100", "00100", "01110"],
    "J": ["00111", "00010", "00010", "00010", "00010", "10010", "01100"],
    "K": ["10001", "10010", "10100", "11000", "10100", "10010", "10001"],
    "L": ["10000", "10000", "10000", "10000", "10000", "10000", "11111"],
    "M": ["10001", "11011", "10101", "10101", "10001", "10001", "10001"],
    "N": ["10001", "11001", "10101", "10011", "10001", "10001", "10001"],
    "O": ["01110", "10001", "10001", "10001", "10001", "10001", "01110"],
    "P": ["11110", "10001", "10001", "11110", "10000", "10000", "10000"],
    "Q": ["01110", "10001", "10001", "10001", "10101", "10010", "01101"],
    "R": ["11110", "10001", "10001", "11110", "10100", "10010", "10001"],
    "S": ["01111", "10000", "10000", "01110", "00001", "00001", "11110"],
    "T": ["11111", "00100", "00100", "00100", "00100", "00100", "00100"],
    "U": ["10001", "10001", "10001", "10001", "10001", "10001", "01110"],
    "V": ["10001", "10001", "10001", "10001", "10001", "01010", "00100"],
    "W": ["10001", "10001", "10001", "10101", "10101", "11011", "10001"],
    "X": ["10001", "10001", "01010", "00100", "01010", "10001", "10001"],
    "Y": ["10001", "10001", "01010", "00100", "00100", "00100", "00100"],
    "Z": ["11111", "00001", "00010", "00100", "01000", "10000", "11111"],
}


class Canvas:
    def __init__(self, width: int, height: int, bg: tuple[int, int, int]) -> None:
        self.w = width
        self.h = height
        self.buf = bytearray([bg[0], bg[1], bg[2]] * (width * height))

    def put(self, x: int, y: int, col: tuple[int, int, int], alpha: float = 1.0) -> None:
        if 0 <= x < self.w and 0 <= y < self.h:
            idx = (y * self.w + x) * 3
            if alpha >= 0.999:
                self.buf[idx] = col[0]
                self.buf[idx + 1] = col[1]
                self.buf[idx + 2] = col[2]
            else:
                inv = 1.0 - alpha
                self.buf[idx] = int(self.buf[idx] * inv + col[0] * alpha)
                self.buf[idx + 1] = int(self.buf[idx + 1] * inv + col[1] * alpha)
                self.buf[idx + 2] = int(self.buf[idx + 2] * inv + col[2] * alpha)

    def fill_rect(self, x0: int, y0: int, x1: int, y1: int, col: tuple[int, int, int], alpha: float = 1.0) -> None:
        xa, xb = max(0, min(x0, x1)), min(self.w - 1, max(x0, x1))
        ya, yb = max(0, min(y0, y1)), min(self.h - 1, max(y0, y1))
        for y in range(ya, yb + 1):
            for x in range(xa, xb + 1):
                self.put(x, y, col, alpha)

    def stroke_rect(self, x0: int, y0: int, x1: int, y1: int, col: tuple[int, int, int]) -> None:
        self.line(x0, y0, x1, y0, col)
        self.line(x1, y0, x1, y1, col)
        self.line(x1, y1, x0, y1, col)
        self.line(x0, y1, x0, y0, col)

    def line(
        self,
        x0: float,
        y0: float,
        x1: float,
        y1: float,
        col: tuple[int, int, int],
        alpha: float = 1.0,
        dashed: bool = False,
        thick: int = 1,
    ) -> None:
        ix0, iy0, ix1, iy1 = int(round(x0)), int(round(y0)), int(round(x1)), int(round(y1))
        dx, dy = abs(ix1 - ix0), abs(iy1 - iy0)
        sx = 1 if ix0 < ix1 else -1
        sy = 1 if iy0 < iy1 else -1
        err = dx - dy
        step = 0
        while True:
            if not dashed or (step % 10) < 5:
                if thick <= 1:
                    self.put(ix0, iy0, col, alpha)
                else:
                    r = thick // 2
                    for oy in range(-r, r + 1):
                        for ox in range(-r, r + 1):
                            self.put(ix0 + ox, iy0 + oy, col, alpha)
            if ix0 == ix1 and iy0 == iy1:
                break
            e2 = 2 * err
            if e2 > -dy:
                err -= dy
                ix0 += sx
            if e2 < dx:
                err += dx
                iy0 += sy
            step += 1

    def circle(self, cx: float, cy: float, r: int, col: tuple[int, int, int]) -> None:
        icx, icy = int(round(cx)), int(round(cy))
        for dy in range(-r, r + 1):
            for dx in range(-r, r + 1):
                if dx * dx + dy * dy <= r * r:
                    self.put(icx + dx, icy + dy, col)

    def text(self, x: int, y: int, s: str, col: tuple[int, int, int], scale: int = 2) -> None:
        cx = x
        for ch in s.upper():
            glyph = FONT_5X7.get(ch, FONT_5X7[" "])
            for ry, row in enumerate(glyph):
                for rx, bit in enumerate(row):
                    if bit == "1":
                        for sy in range(scale):
                            for sx in range(scale):
                                self.put(cx + rx * scale + sx, y + ry * scale + sy, col)
            cx += 6 * scale

    def encode_png(self) -> bytes:
        def chunk(tag: bytes, payload: bytes) -> bytes:
            crc = zlib.crc32(tag + payload) & 0xFFFFFFFF
            return struct.pack(">I", len(payload)) + tag + payload + struct.pack(">I", crc)

        raw = bytearray()
        stride = self.w * 3
        for y in range(self.h):
            raw.append(0)
            start = y * stride
            raw.extend(self.buf[start:start + stride])
        ihdr = struct.pack(">IIBBBBB", self.w, self.h, 8, 2, 0, 0, 0)
        comp = zlib.compress(bytes(raw), level=6)
        return b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", ihdr) + chunk(b"IDAT", comp) + chunk(b"IEND", b"")


def _extract_unique_edges(
    verts: list[tuple[float, float, float]],
    polys: list[list[int]],
    poly_mats: list[str],
    *,
    z_min_filter: float = -100.0,
) -> list[tuple[str, tuple[float, float, float], tuple[float, float, float]]]:
    seen: set[tuple[str, tuple[int, int, int], tuple[int, int, int]]] = set()
    edges: list[tuple[str, tuple[float, float, float], tuple[float, float, float]]] = []
    # Draw order: Grate -> Hull -> Steel so raised treads always draw crisp on top
    order = {"M_ShellGrate": 0, "M_ShellHull": 1, "M_ShellSteel": 2}
    for poly, m in sorted(zip(polys, poly_mats), key=lambda pm: order.get(pm[1], 9)):
        n = len(poly)
        for i in range(n):
            p0 = verts[poly[i]]
            p1 = verts[poly[(i + 1) % n]]
            if p0[2] < z_min_filter and p1[2] < z_min_filter:
                continue
            k0 = (round(p0[0] * 100), round(p0[1] * 100), round(p0[2] * 100))
            k1 = (round(p1[0] * 100), round(p1[1] * 100), round(p1[2] * 100))
            ekey = (m, k0, k1) if k0 <= k1 else (m, k1, k0)
            if ekey not in seen:
                seen.add(ekey)
                edges.append((m, p0, p1))
    return edges


def _iso_project(p: tuple[float, float, float]) -> tuple[float, float]:
    """Fixed 3/4 isometric projection (yaw 35 deg, pitch 30 deg, Z exaggerated 3.5x for relief visibility)."""
    x, y, z = p[0], p[1], p[2] * 3.5
    ang = math.radians(35.0)
    ca, sa = math.cos(ang), math.sin(ang)
    rx = x * ca - y * sa
    ry = x * sa + y * ca
    u = rx
    v = -ry * 0.50 + z * 0.866
    return u, v


def render_comparison_svg_and_png(
    fbx_orig: dict[str, Any],
    fbx_fallback: dict[str, Any],
    obj_parsed: dict[str, Any],
    report: dict[str, Any],
) -> tuple[str, bytes]:
    W, H = 1600, 1120
    BG = (14, 16, 24)
    PANEL = (22, 26, 38)
    BORDER = (58, 68, 92)
    TXT = (232, 238, 248)
    MUTED = (148, 160, 184)
    ACCENT = (104, 212, 255)
    AMBER = (255, 190, 86)
    GREEN = (102, 224, 148)
    ORIG_COL = (242, 112, 198)
    LITE_COL = (98, 226, 168)

    MAT_COL_HEX = {
        "M_ShellGrate": "#5b6478",
        "M_ShellHull": "#9d63d4",
        "M_ShellSteel": "#70d6ff",
    }
    MAT_COL_RGB = {
        "M_ShellGrate": (91, 100, 120),
        "M_ShellHull": (157, 99, 212),
        "M_ShellSteel": (112, 214, 255),
    }

    orig_edges_top = _extract_unique_edges(fbx_orig["verts"], fbx_orig["polys"], fbx_orig["poly_mats"])
    lite_polys = [f["v"] for f in obj_parsed["faces"]]
    lite_pmats = [f["material"] for f in obj_parsed["faces"]]
    lite_edges_top = _extract_unique_edges(obj_parsed["verts"], lite_polys, lite_pmats)

    c = Canvas(W, H, BG)
    svg: list[str] = [
        f'<svg xmlns="http://www.w3.org/2000/svg" width="{W}" height="{H}" viewBox="0 0 {W} {H}">',
        f'<rect width="{W}" height="{H}" fill="#0e1018"/>',
        '<style>'
        'text{font-family:ui-monospace,SFMono-Regular,Menlo,Consolas,monospace;fill:#e8eef8}'
        '.muted{fill:#94a0b8}.accent{fill:#68d4ff}.green{fill:#66e094}.amber{fill:#ffbe56}'
        '</style>',
    ]

    def xesc(s: str) -> str:
        return s.replace("&", "&amp;").replace("<", "&lt;").replace(">", "&gt;")

    def panel(x0: int, y0: int, x1: int, y1: int, title: str, subtitle: str = "") -> None:
        c.fill_rect(x0, y0, x1, y1, PANEL)
        c.stroke_rect(x0, y0, x1, y1, BORDER)
        c.text(x0 + 12, y0 + 10, title, TXT, scale=2)
        if subtitle:
            c.text(x0 + 12, y0 + 29, subtitle, MUTED, scale=1)
        svg.append(f'<rect x="{x0}" y="{y0}" width="{x1-x0}" height="{y1-y0}" fill="#161a26" stroke="#3a445c" stroke-width="1"/>')
        svg.append(f'<text x="{x0+12}" y="{y0+22}" font-size="14" font-weight="bold">{xesc(title)}</text>')
        if subtitle:
            svg.append(f'<text x="{x0+12}" y="{y0+38}" font-size="11" class="muted">{xesc(subtitle)}</text>')

    # Header
    header = "KEEL FLOOR TILE PROTOTYPE: ORIGINAL FBX (4,172 TRIS) VS FLOORPLATE_LITE OBJ (508 TRIS, -87.8%)"
    sub = "OFFLINE GEOMETRY PROTOTYPE ONLY (NO ASSET SWAP, NO UE/BLENDER, NO FPS CLAIM) | 400X400 CM | Z -16..+0.8 CM | 21 WATERTIGHT PIECES"
    c.text(20, 14, header, ACCENT, scale=2)
    c.text(20, 34, sub, MUTED, scale=1)
    svg.append(f'<text x="20" y="26" font-size="16" font-weight="bold" class="accent">{header}</text>')
    svg.append(f'<text x="20" y="44" font-size="11" class="muted">{sub}</text>')

    # Panel 1 (Top-Left): Original FBX Top-Down Wireframe
    p1 = (20, 56, 520, 540)
    panel(*p1, "1. ORIGINAL FBX TOP-DOWN WIREFRAME", f"SM_SB_Kit_KeelShell_FloorPlate.fbx | {fbx_orig['triangle_count']:,} tris | {len(orig_edges_top):,} edges")
    # Panel 2 (Top-Center): Prototype Lite OBJ Top-Down Wireframe
    p2 = (540, 56, 1040, 540)
    panel(*p2, "2. PROTOTYPE LITE TOP-DOWN WIREFRAME", f"{OBJ_FILENAME} | {report['prototype']['triangle_count']:,} tris | {len(lite_edges_top):,} edges")

    def draw_top_wire(box: tuple[int, int, int, int], edges: list[tuple[str, tuple[float, float, float], tuple[float, float, float]]], alpha_hull: float) -> None:
        cx = 0.5 * (box[0] + box[2])
        cy = 0.5 * (box[1] + 44 + box[3])
        sc = 0.96  # 400 cm -> 384 px
        # Axis guide
        c.line(cx - 196, cy, cx + 196, cy, (42, 48, 64))
        c.line(cx, cy - 196, cx, cy + 196, (42, 48, 64))
        svg.append(f'<line x1="{cx-196:.1f}" y1="{cy:.1f}" x2="{cx+196:.1f}" y2="{cy:.1f}" stroke="#2a3040" stroke-width="1"/>')
        svg.append(f'<line x1="{cx:.1f}" y1="{cy-196:.1f}" x2="{cx:.1f}" y2="{cy+196:.1f}" stroke="#2a3040" stroke-width="1"/>')
        path_cmds: dict[str, list[str]] = {"M_ShellGrate": [], "M_ShellHull": [], "M_ShellSteel": []}
        for mat, a, b in edges:
            x0, y0 = cx + a[0] * sc, cy - a[1] * sc
            x1, y1 = cx + b[0] * sc, cy - b[1] * sc
            al = alpha_hull if mat == "M_ShellHull" else 0.95
            c.line(x0, y0, x1, y1, MAT_COL_RGB[mat], alpha=al)
            path_cmds[mat].append(f"M{x0:.1f} {y0:.1f}L{x1:.1f} {y1:.1f}")
        for mat in ("M_ShellGrate", "M_ShellHull", "M_ShellSteel"):
            if path_cmds[mat]:
                al = alpha_hull if mat == "M_ShellHull" else 0.95
                sw = "0.7" if mat == "M_ShellHull" else "1.1"
                svg.append(f'<path d="{"".join(path_cmds[mat])}" fill="none" stroke="{MAT_COL_HEX[mat]}" stroke-opacity="{al:.2f}" stroke-width="{sw}"/>')
        # Dimension label
        c.text(box[0] + 14, box[3] - 18, "400 X 400 CM | 4X 22 CM CHAMFER | 16 TREADS", MUTED, scale=1)
        svg.append(f'<text x="{box[0]+14}" y="{box[3]-10}" font-size="10" class="muted">400 x 400 cm | 4x 22 cm chamfers | 16 tread strips (X-axis)</text>')

    draw_top_wire(p1, orig_edges_top, alpha_hull=0.45)
    draw_top_wire(p2, lite_edges_top, alpha_hull=0.88)

    # Panel 3 (Top-Right): 3/4 Isometric Comparison (Original top half, Lite bottom half)
    p3 = (1060, 56, 1580, 540)
    panel(*p3, "3. 3/4 ISOMETRIC WIRE (Z X3.5 RELIEF)", "TOP: ORIGINAL FBX (4,172 TRIS) | BOTTOM: LITE OBJ (508 TRIS)")

    def draw_iso(cx: float, cy: float, lbl_y: int, sc: float, edges: list[tuple[str, tuple[float, float, float], tuple[float, float, float]]], label: str, lbl_col: tuple[int, int, int], alpha_hull: float) -> None:
        path_cmds: dict[str, list[str]] = {"M_ShellGrate": [], "M_ShellHull": [], "M_ShellSteel": []}
        for mat, a, b in edges:
            u0, v0 = _iso_project(a)
            u1, v1 = _iso_project(b)
            x0, y0 = cx + u0 * sc, cy - v0 * sc
            x1, y1 = cx + u1 * sc, cy - v1 * sc
            al = alpha_hull if mat == "M_ShellHull" else 0.92
            c.line(x0, y0, x1, y1, MAT_COL_RGB[mat], alpha=al)
            path_cmds[mat].append(f"M{x0:.1f} {y0:.1f}L{x1:.1f} {y1:.1f}")
        for mat in ("M_ShellGrate", "M_ShellHull", "M_ShellSteel"):
            if path_cmds[mat]:
                al = alpha_hull if mat == "M_ShellHull" else 0.92
                sw = "0.55" if mat == "M_ShellHull" else "0.95"
                svg.append(f'<path d="{"".join(path_cmds[mat])}" fill="none" stroke="{MAT_COL_HEX[mat]}" stroke-opacity="{al:.2f}" stroke-width="{sw}"/>')
        c.text(1076, lbl_y, label, lbl_col, scale=1)
        hex_c = "#{:02x}{:02x}{:02x}".format(*lbl_col)
        svg.append(f'<text x="1076" y="{lbl_y+10}" font-size="11" fill="{hex_c}" font-weight="bold">{label}</text>')

    draw_iso(1320, 200, 102, 0.56, orig_edges_top, "ORIGINAL FBX: 4,172 TRIS (SUBSURF L1 + 12-EDGE TREADS)", ORIG_COL, 0.35)
    c.line(1076, 316, 1564, 316, BORDER)
    svg.append('<line x1="1076" y1="316" x2="1564" y2="316" stroke="#3a445c" stroke-width="1"/>')
    draw_iso(1320, 424, 326, 0.56, lite_edges_top, "PROTOTYPE LITE OBJ: 508 TRIS (PLANAR TOP BEVELS, 21 PIECES)", LITE_COL, 0.85)

    # Panel 4 (Bottom-Left): Subplate Edge XZ Cross-Section Overlay (Y = 100 cm)
    p4 = (20, 560, 790, 880)
    panel(*p4, "4. PLATE RIM BEVEL PROFILE XZ (Y=100 CM, ZOOMED)", "PINK DASHED: ORIG CATMULL-CLARK L1 | GREEN SOLID: LITE 0.8X0.6 PLANAR BEVEL | STRETCHED Z")
    px0, py0, px1, py1 = 80, 616, 764, 832
    # X range [3.0 .. 11.0 cm], Z range [-2.3 .. +0.25 cm]
    def mx_p(x: float) -> float:
        return px0 + (x - 3.0) / (11.0 - 3.0) * (px1 - px0)

    def mz_p(z: float) -> float:
        return py1 - (z - (-2.3)) / (0.25 - (-2.3)) * (py1 - py0)

    c.text(28, 606, "Z(CM)", MUTED, scale=1)
    svg.append('<text x="28" y="614" font-size="10" class="muted">Z (cm)</text>')
    # Grid lines
    for xv in (3, 4, 5, 6, 7, 8, 9, 10, 11):
        gx = mx_p(xv)
        c.line(gx, py0, gx, py1, (34, 40, 56))
        c.text(int(gx - 6), py1 + 6, f"{xv}", MUTED, scale=1)
        svg.append(f'<line x1="{gx:.1f}" y1="{py0}" x2="{gx:.1f}" y2="{py1}" stroke="#222838" stroke-width="1"/>')
        svg.append(f'<text x="{gx-6:.1f}" y="{py1+16}" font-size="10" class="muted">{xv}</text>')
    for zv in (-2.0, -1.5, -1.0, -0.6, 0.0):
        gz = mz_p(zv)
        col_g = AMBER if abs(zv + 0.6) < 1e-4 else (34, 40, 56)
        c.line(px0, gz, px1, gz, col_g, dashed=(abs(zv + 0.6) < 1e-4))
        c.text(30, int(gz - 4), f"{zv:+.1f}", AMBER if abs(zv + 0.6) < 1e-4 else MUTED, scale=1)
        dash = ' stroke-dasharray="6,4"' if abs(zv + 0.6) < 1e-4 else ""
        scol = "#ffbe56" if abs(zv + 0.6) < 1e-4 else "#222838"
        svg.append(f'<line x1="{px0}" y1="{gz:.1f}" x2="{px1}" y2="{gz:.1f}" stroke="{scol}"{dash} stroke-width="1"/>')
        svg.append(f'<text x="30" y="{gz+4:.1f}" font-size="10" fill="{scol if abs(zv+0.6)<1e-4 else "#94a0b8"}">{zv:+.1f}</text>')

    c.text(px0 + 410, int(mz_p(-0.6) - 12), "COLLISION TOP Z_LOCAL=-0.6 (Z_WORLD=350.0)", AMBER, scale=1)
    svg.append(f'<text x="{px0+395}" y="{mz_p(-0.6)-6:.1f}" font-size="10" class="amber">Collision slab top Z_local=-0.6 (Z_world=350.0)</text>')

    orig_prof = report["profiles"]["original_fbx"]["plate_rim_xz"]
    lite_prof = report["profiles"]["prototype_lite"]["plate_rim_xz"]

    def draw_polyline(pts: list[list[float]], mx_fn, mz_fn, rgb: tuple[int, int, int], hx: str, dashed: bool, x_clip_max: float) -> None:
        clamped = [(min(p[0], x_clip_max), p[1]) for p in pts]
        svg_pts = []
        for a, b in zip(clamped, clamped[1:]):
            c.line(mx_fn(a[0]), mz_fn(a[1]), mx_fn(b[0]), mz_fn(b[1]), rgb, dashed=dashed, thick=2)
        for p in clamped:
            c.circle(mx_fn(p[0]), mz_fn(p[1]), 3, rgb)
            svg_pts.append(f"{mx_fn(p[0]):.1f},{mz_fn(p[1]):.1f}")
        dash_attr = ' stroke-dasharray="7,4"' if dashed else ""
        svg.append(f'<polyline points="{" ".join(svg_pts)}" fill="none" stroke="{hx}" stroke-width="2.5"{dash_attr}/>')

    draw_polyline(orig_prof, mx_p, mz_p, ORIG_COL, "#f270c6", dashed=True, x_clip_max=11.0)
    draw_polyline(lite_prof, mx_p, mz_p, LITE_COL, "#62e2a8", dashed=False, x_clip_max=11.0)
    c.text(px0 + 4, py1 + 24, "X (CM) FROM TILE CENTER | VERTICAL SKIRT BURIED BELOW Z=-0.6; PLANAR 0.8X0.6 BEVEL ABOVE", MUTED, scale=1)
    svg.append(f'<text x="{px0+4}" y="{py1+34}" font-size="10" class="muted">X (cm) from tile center | Vertical skirt buried below Z=-0.6; planar 0.8x0.6 cm bevel above</text>')

    # Panel 5 (Bottom-Right): Tread Strip YZ Cross-Section Overlay (X = 100 cm)
    p5 = (810, 560, 1580, 880)
    panel(*p5, "5. TREAD STRIP PROFILE YZ (X=100 CM, ZOOMED)", "PINK DASHED: ORIG 12-EDGE BEVEL (44 TRIS) | GREEN SOLID: LITE TOP-BEVEL (20 TRIS) | STRETCHED Z")
    tx0, ty0, tx1, ty1 = 870, 616, 1554, 832

    def my_t(y: float) -> float:
        return tx0 + (y - 32.0) / (40.0 - 32.0) * (tx1 - tx0)

    def mz_t(z: float) -> float:
        return ty1 - (z - (-0.15)) / (1.05 - (-0.15)) * (ty1 - ty0)

    c.text(818, 606, "Z(CM)", MUTED, scale=1)
    svg.append('<text x="818" y="614" font-size="10" class="muted">Z (cm)</text>')
    for yv in (32, 33, 34, 35, 36, 37, 38, 39, 40):
        gx = my_t(yv)
        c.line(gx, ty0, gx, ty1, (34, 40, 56))
        c.text(int(gx - 6), ty1 + 6, f"{yv}", MUTED, scale=1)
        svg.append(f'<line x1="{gx:.1f}" y1="{ty0}" x2="{gx:.1f}" y2="{ty1}" stroke="#222838" stroke-width="1"/>')
        svg.append(f'<text x="{gx-6:.1f}" y="{ty1+16}" font-size="10" class="muted">{yv}</text>')
    for zv in (0.0, 0.2, 0.6, 0.8):
        gz = mz_t(zv)
        is_lim = abs(zv - 0.8) < 1e-4
        c.line(tx0, gz, tx1, gz, AMBER if is_lim else (34, 40, 56), dashed=is_lim)
        c.text(820, int(gz - 4), f"{zv:+.1f}", AMBER if is_lim else MUTED, scale=1)
        scol = "#ffbe56" if is_lim else "#222838"
        dash = ' stroke-dasharray="6,4"' if is_lim else ""
        svg.append(f'<line x1="{tx0}" y1="{gz:.1f}" x2="{tx1}" y2="{gz:.1f}" stroke="{scol}"{dash} stroke-width="1"/>')
        svg.append(f'<text x="820" y="{gz+4:.1f}" font-size="10" fill="{scol if is_lim else "#94a0b8"}">{zv:+.1f}</text>')

    c.text(tx0 + 235, int(mz_t(0.8) - 14), "MAX BUDGET Z_LOCAL=+0.8 -> +1.4 CM AFTER +0.6 LIFT", AMBER, scale=1)
    svg.append(f'<text x="{tx0+195}" y="{mz_t(0.8)-8:.1f}" font-size="10" class="amber">Max budget Z_local=+0.8 (+1.4 cm above collision after +0.6 cm lift)</text>')

    orig_t = report["profiles"]["original_fbx"]["tread_yz"]
    lite_t = report["profiles"]["prototype_lite"]["tread_yz"]
    draw_polyline(orig_t + [orig_t[0]], my_t, mz_t, ORIG_COL, "#f270c6", dashed=True, x_clip_max=40.0)
    draw_polyline(lite_t + [lite_t[0]], my_t, mz_t, LITE_COL, "#62e2a8", dashed=False, x_clip_max=40.0)
    c.text(tx0 + 4, ty1 + 24, "Y (CM) | EXACT 45-DEG TOP BEVEL (0.6..0.8) PRESERVED; HIDDEN BOTTOM BEVEL (0.0..0.2) DROPPED", MUTED, scale=1)
    svg.append(f'<text x="{tx0+4}" y="{ty1+34}" font-size="10" class="muted">Y (cm) | Exact 45-deg top bevel (0.6..0.8) preserved; hidden bottom bevel (0.0..0.2) omitted</text>')

    # Panel 6 (Bottom Full-Width Summary Table)
    p6 = (20, 900, 1580, 1100)
    panel(*p6, "6. EXACT SOURCE TRIANGLE COMPARISON, 7X10 MIRRORED DECK FIT & LIMITATIONS", "")
    rows = [
        ("MESH / VARIANT", "GRATE", "HULL", "STEEL", "TRIS/TILE", "140 TILES", "DELTA VS FALLBACK", "STATUS / NOTE"),
        ("SM_H_FloorMetal.fbx (FALLBACK)", "12*", "176*", "0", "188", "26,320", "0 (BASELINE)", "*HULLFRAME / HULLDECK MATTE FALLBACK"),
        ("SM_SB_Kit_KeelShell_FloorPlate.fbx", "12", "3,456", "704", "4,172", "584,080", "+557,760", "ORIGINAL NANITE-TARGET SHELL TILE"),
        ("FloorPlate_Lite.obj (PROTOTYPE)", "12", "176", "320", "508", "71,120", "+44,800 (-92% DELTA)", "OFFLINE ONLY | <=800 PASS | -87.8% VS ORIG"),
    ]
    xs_col = [36, 445, 540, 635, 725, 860, 1005, 1235]
    for ri, row in enumerate(rows):
        ry = 942 + ri * 26
        col_r = ACCENT if ri == 0 else (GREEN if ri == 3 else (ORIG_COL if ri == 2 else TXT))
        hx_r = "#68d4ff" if ri == 0 else ("#66e094" if ri == 3 else ("#f270c6" if ri == 2 else "#e8eef8"))
        for ci, cell in enumerate(row):
            c.text(xs_col[ci], ry, cell, col_r, scale=1)
            svg.append(f'<text x="{xs_col[ci]}" y="{ry+9}" font-size="11" fill="{hx_r}"{" font-weight=\"bold\"" if ri in (0,3) else ""}>{xesc(cell)}</text>')
    note1 = "FIT ORACLE (4600100): 7X10 MIRRORED (140 TILES), 0.0 CM GAP/OVERLAP/SYMMETRY ERR, +0.6 LIFT -> +1.4 CM TREAD, +1.6 CM PORTAL SILL CLEARANCE."
    note2 = "CAVEAT: SOURCE TRIANGLE COUNTS ARE NOT PROOF OF UNREAL/NANITE/LUMEN GPU OR FPS COST. NO LIVE PRODUCT ASSET SWAP; OFFLINE PROTOTYPE ONLY."
    c.text(36, 1054, note1, TXT, scale=1)
    c.text(36, 1074, note2, AMBER, scale=1)
    svg.append(f'<text x="36" y="1064" font-size="11">{xesc(note1)}</text>')
    svg.append(f'<text x="36" y="1084" font-size="11" class="amber">{xesc(note2)}</text>')

    svg.append("</svg>")
    return "\n".join(svg) + "\n", c.encode_png()


# ---------------------------------------------------------------------------
# Report builder & CLI
# ---------------------------------------------------------------------------
def build_report(
    repo_root: Path,
    obj_path: Path,
    mtl_path: Path,
    obj_metrics: dict[str, Any],
    fbx_orig: dict[str, Any],
    fbx_fallback: dict[str, Any],
    fit_manifest: dict[str, Any],
) -> dict[str, Any]:
    orig_tris = fbx_orig["triangle_count"]
    fb_tris = fbx_fallback["triangle_count"]
    lite_tris = obj_metrics["triangle_count"]

    orig_140 = orig_tris * TARGET_SLAB_TILES
    fb_140 = fb_tris * TARGET_SLAB_TILES
    lite_140 = lite_tris * TARGET_SLAB_TILES
    orig_delta_140 = orig_140 - fb_140
    lite_delta_140 = lite_140 - fb_140

    orig_profiles = extract_original_profiles(fbx_orig)
    lite_profiles = extract_lite_profiles()

    return {
        "schema_version": "1.0.0",
        "prototype_id": MESH_NAME,
        "scope": {
            "mode": "offline_geometry_prototype_only",
            "live_product_assets_modified": False,
            "default_changed": False,
            "fps_claim": False,
            "output_dir": "docs/playtests/keel_tread_lite",
        },
        "provenance": {
            "base_commit_expected": "460010034bbdc48e8674a901eb8844e14804bcb0",
            "fit_oracle_base_commit": fit_manifest["provenance"]["git"]["expected_base_commit"],
            "input_files": {
                "Art/blender/build_keel_shell_kit.py": {
                    "sha256": sha256_file(repo_root / "Art/blender/build_keel_shell_kit.py"),
                    "bytes": (repo_root / "Art/blender/build_keel_shell_kit.py").stat().st_size,
                },
                "Art/Export/palette.json": {
                    "sha256": sha256_file(repo_root / "Art/Export/palette.json"),
                    "bytes": (repo_root / "Art/Export/palette.json").stat().st_size,
                },
                "Art/Export/MapKit/SM_H_FloorMetal.fbx": {
                    "sha256": fbx_fallback["sha256"],
                    "bytes": fbx_fallback["bytes"],
                },
                "Art/Export/MapKit/SM_SB_Kit_KeelShell_FloorPlate.fbx": {
                    "sha256": fbx_orig["sha256"],
                    "bytes": fbx_orig["bytes"],
                },
                "docs/playtests/keel_deck_fit/keel_deck_fit_manifest.json": {
                    "sha256": sha256_file(repo_root / "docs/playtests/keel_deck_fit/keel_deck_fit_manifest.json"),
                    "bytes": (repo_root / "docs/playtests/keel_deck_fit/keel_deck_fit_manifest.json").stat().st_size,
                },
            },
        },
        "source_fbx_comparison": {
            "SM_H_FloorMetal": {
                "fbx_version": fbx_fallback["fbx_version"],
                "vertex_count": fbx_fallback["vertex_count"],
                "polygon_count": fbx_fallback["polygon_count"],
                "triangle_count": fb_tris,
                "component_count": fbx_fallback["component_count"],
                "materials": fbx_fallback["materials"],
                "tris_by_material": fbx_fallback["tris_by_material"],
                "bounds": fbx_fallback["bounds"],
                "source_tris_140_tiles": fb_140,
            },
            "SM_SB_Kit_KeelShell_FloorPlate": {
                "fbx_version": fbx_orig["fbx_version"],
                "vertex_count": fbx_orig["vertex_count"],
                "polygon_count": fbx_orig["polygon_count"],
                "triangle_count": orig_tris,
                "component_count": fbx_orig["component_count"],
                "materials": fbx_orig["materials"],
                "tris_by_material": fbx_orig["tris_by_material"],
                "bounds": fbx_orig["bounds"],
                "source_tris_140_tiles": orig_140,
                "delta_vs_fallback_140_tiles": orig_delta_140,
            },
        },
        "prototype": {
            "obj_file": obj_path.name,
            "mtl_file": mtl_path.name,
            "obj_sha256": sha256_file(obj_path),
            "mtl_sha256": sha256_file(mtl_path),
            **obj_metrics,
            "source_tris_140_tiles": lite_140,
            "delta_vs_fallback_140_tiles": lite_delta_140,
            "saved_vs_original_per_tile": orig_tris - lite_tris,
            "saved_vs_original_pct": r6(100.0 * (orig_tris - lite_tris) / orig_tris),
            "saved_vs_original_140_tiles": orig_140 - lite_140,
            "reduction_of_experiment_3c51b02_delta_pct": r6(
                100.0 * (orig_delta_140 - lite_delta_140) / orig_delta_140
            ),
            "reduction_factor_vs_original": r6(orig_tris / lite_tris),
        },
        "profiles": {
            "original_fbx": orig_profiles,
            "prototype_lite": lite_profiles,
        },
        "silhouette_and_bevel_tradeoff": {
            "preserved": [
                "Exact 400 x 400 cm square footprint (X/Y in [-200, +200] cm) and Z envelope [-16.0, +0.8] cm.",
                "Exact 4 chamfered subplates (192 x 192 cm, 22 cm 45-deg corner chamfers, 8 cm nominal seam troughs).",
                "Exact 16 raised tread strips (150 x 6 x 0.8 cm) at build_keel_shell_kit.py:457-470 coordinates.",
                "Exact 3-slot material separation (M_ShellGrate, M_ShellHull, M_ShellSteel) with palette.json PBR values.",
                "Exact world-scale box projection UV0 (1 UV = 400 cm, [-0.5, +0.5]).",
                "Exact D2 mirror symmetry and 7x10 mirrored approach-deck fit (<= 1.4 cm above collision after +0.6 cm lift).",
                "Visible 0.8 x 0.6 cm planar top rim bevel on all 8 edges of each subplate and 45-deg 0.2 x 0.2 cm top bevel on all 16 tread strips.",
            ],
            "traded_off": [
                "Subplates replace 2-segment bevel + Catmull-Clark level-1 subdivision (864 tris/plate) with a 1-segment planar top bevel (44 tris/plate, -94.9%).",
                "Close-up silhouette of subplate edges shifts from softly rounded pillowed armour (slightly domed top Z=-0.013..-0.136 cm) to crisp faceted 36.9-deg planar chamfers with a flat Z=0.0 top cap.",
                "Subplate lower vertical skirt (Z=-2.0..-0.6 cm) omits bottom beveling because it sits buried beneath the Z=350.0 cm collision slab under +0.6 cm lift.",
                "Tread strips omit the 0.0..0.2 cm bottom-edge bevel and 8 tiny corner miter triangles (44 -> 20 tris/strip, -54.5%), preserving the full 45-deg top highlight bevel (Z=0.6..0.8 cm).",
                "Under glossy ShellHull (Roughness=0.22), flat-faceted planar chamfers will produce a sharper, narrower specular highlight band along seams than Catmull-Clark curved bevels; actual visual readability and Lumen reflection cost remain unmeasured until an authorized UE run.",
            ],
        },
        "limitations": [
            "Offline WSL geometry prototype only: no Unreal Engine import, Nanite cluster count, Lumen reflection cost, or FPS measurement.",
            "Source triangle reduction (4,172 -> 508 tris/tile; -512,960 source tris across 140 tiles) is NOT proof of runtime GPU or FPS improvement.",
            "OBJ+MTL is an inspectable offline exchange artifact; production FBX authoring would require a future authorized Blender/UE pass and QA gate.",
            "Original SM_H_FloorMetal.fbx, SM_SB_Kit_KeelShell_FloorPlate.fbx, and all live product files remain completely untouched.",
        ],
    }


def generate_all(repo_root: Path, out_dir: Path, *, verify: bool = True) -> dict[str, Any]:
    out_dir.mkdir(parents=True, exist_ok=True)
    palette = json.loads((repo_root / "Art/Export/palette.json").read_text(encoding="utf-8"))
    fit_manifest = json.loads(
        (repo_root / "docs/playtests/keel_deck_fit/keel_deck_fit_manifest.json").read_text(encoding="utf-8")
    )
    fbx_orig = parse_fbx_binary_mesh(repo_root / "Art/Export/MapKit/SM_SB_Kit_KeelShell_FloorPlate.fbx")
    fbx_fallback = parse_fbx_binary_mesh(repo_root / "Art/Export/MapKit/SM_H_FloorMetal.fbx")

    pieces = build_prototype_pieces()
    mtl_text = build_mtl_text(palette)
    obj_text = build_obj_text(pieces)

    mtl_path = out_dir / MTL_FILENAME
    obj_path = out_dir / OBJ_FILENAME
    mtl_path.write_text(mtl_text, encoding="utf-8", newline="\n")
    obj_path.write_text(obj_text, encoding="utf-8", newline="\n")

    ok, errs, obj_metrics = validate_obj_mesh(
        obj_path,
        mtl_path=mtl_path,
        palette=palette,
        fit_manifest=fit_manifest,
    )
    if verify and not ok:
        raise RuntimeError(f"Generated prototype failed validation: {errs}")

    report = build_report(repo_root, obj_path, mtl_path, obj_metrics, fbx_orig, fbx_fallback, fit_manifest)
    obj_parsed = parse_obj_file(obj_path)
    svg_text, png_bytes = render_comparison_svg_and_png(fbx_orig, fbx_fallback, obj_parsed, report)

    svg_path = out_dir / SVG_FILENAME
    png_path = out_dir / PNG_FILENAME
    svg_path.write_text(svg_text, encoding="utf-8", newline="\n")
    png_path.write_bytes(png_bytes)

    report["artifacts"] = {
        OBJ_FILENAME: {"sha256": sha256_file(obj_path), "bytes": obj_path.stat().st_size},
        MTL_FILENAME: {"sha256": sha256_file(mtl_path), "bytes": mtl_path.stat().st_size},
        SVG_FILENAME: {"sha256": sha256_file(svg_path), "bytes": svg_path.stat().st_size},
        PNG_FILENAME: {"sha256": sha256_file(png_path), "bytes": png_path.stat().st_size},
    }
    report_path = out_dir / REPORT_FILENAME
    report_path.write_text(json.dumps(report, indent=2, sort_keys=False) + "\n", encoding="utf-8", newline="\n")
    return report


def main(argv: list[str] | None = None) -> int:
    ap = argparse.ArgumentParser(description="Offline low-triangle Keel floor tile prototype generator & verifier.")
    ap.add_argument("--generate", action="store_true", help="Generate OBJ, MTL, JSON report, SVG, and PNG.")
    ap.add_argument("--verify", action="store_true", help="Verify the generated or existing OBJ+MTL against all invariants.")
    ap.add_argument("--check-obj", type=Path, default=None, help="Independently validate a candidate OBJ path.")
    ap.add_argument("--out-dir", type=Path, default=None, help="Output directory (defaults to script directory).")
    ap.add_argument("--budget", type=int, default=DEFAULT_TRI_BUDGET, help="Max allowed triangle budget per tile.")
    args = ap.parse_args(argv)

    script_dir = Path(__file__).resolve().parent
    repo_root = find_repo_root(script_dir)
    out_dir = args.out_dir.resolve() if args.out_dir else script_dir

    if args.check_obj is not None:
        palette = json.loads((repo_root / "Art/Export/palette.json").read_text(encoding="utf-8"))
        fit_manifest = json.loads(
            (repo_root / "docs/playtests/keel_deck_fit/keel_deck_fit_manifest.json").read_text(encoding="utf-8")
        )
        candidate = args.check_obj.resolve()
        mtl_candidate = candidate.with_suffix(".mtl")
        ok, errs, metrics = validate_obj_mesh(
            candidate,
            mtl_path=mtl_candidate if mtl_candidate.exists() else None,
            palette=palette,
            fit_manifest=fit_manifest,
            tri_budget=args.budget,
        )
        if ok:
            print(
                f"PASS {candidate.name}: {metrics['triangle_count']} tris (<= {args.budget}), "
                f"{metrics['component_count']} closed outward pieces, D2={metrics['d2_symmetry_verified']}, "
                f"Z={metrics['bounds']['z']}, height_after_lift={metrics['fit_7x10'].get('height_above_collision_cm')} cm"
            )
            return 0
        print(f"FAIL {candidate.name}: {len(errs)} error(s)")
        for e in errs:
            print(f"  [{e['code']}] {e['message']}")
        return 1

    if args.generate:
        report = generate_all(repo_root, out_dir, verify=args.verify)
        p = report["prototype"]
        print(
            f"GENERATED {MESH_NAME} -> {out_dir}\n"
            f"  Prototype: {p['triangle_count']} tris ({p['tris_by_material']}), {p['component_count']} watertight pieces, "
            f"budget <= {p['budget_limit']} (headroom {p['budget_headroom_tris']})\n"
            f"  Original FBX: {report['source_fbx_comparison']['SM_SB_Kit_KeelShell_FloorPlate']['triangle_count']} tris "
            f"| Fallback FBX: {report['source_fbx_comparison']['SM_H_FloorMetal']['triangle_count']} tris\n"
            f"  140 tiles: {p['source_tris_140_tiles']} vs orig {report['source_fbx_comparison']['SM_SB_Kit_KeelShell_FloorPlate']['source_tris_140_tiles']} "
            f"(saved {p['saved_vs_original_140_tiles']} tris, -{p['saved_vs_original_pct']:.2f}%)"
        )
        return 0

    if args.verify:
        return main(["--check-obj", str(out_dir / OBJ_FILENAME), "--budget", str(args.budget)])

    ap.print_help()
    return 2


if __name__ == "__main__":
    raise SystemExit(main())
