#!/usr/bin/env python3
"""Offline geometric locator for TornRib suspect plates (components 32..43) in Keel hero views 22 and 11.

Map-art inspection aid only — NOT a new visual guide, acceptance test, or runtime UE measurement.
Parses Art/Export/MapKit/SM_SB_Kit_KeelShell_TornRib.fbx (binary FBX 7400), extracts audit v2
components 32..43 and witness face 1703, parses the five TornRib transforms from
Source/Shieldbreak/Game/ShieldbreakArena.cpp and the exact 11_hero_breach / 22_hero_ribs cameras
from Source/Shieldbreak/Test/ShieldbreakSelfTest.cpp, and computes 4D-clipped 1280x720 screen bounds
with explicit FOV sensitivity bounds and negative controls.

Does NOT infer occlusion, shading, MikkTSpace/UE cause, visual quality, or FPS/performance.
"""

from __future__ import annotations

import argparse
import hashlib
import json
import math
import re
import struct
import sys
import zlib
from collections import deque
from pathlib import Path
from typing import Any

# ---- Constants & Expected Provenance -------------------------------------------------------------

EXPECTED_TORNRIB_REL = "Art/Export/MapKit/SM_SB_Kit_KeelShell_TornRib.fbx"
EXPECTED_TORNRIB_SHA256 = "acb33e561c73ec9a609307ece6613b89f0da08cb0f98bce41d31eba98f8615ea"
EXPECTED_ARENA_REL = "Source/Shieldbreak/Game/ShieldbreakArena.cpp"
EXPECTED_MAPSDATA_REL = "Source/Shieldbreak/Game/ShieldbreakMapsData.cpp"
EXPECTED_SELFTEST_REL = "Source/Shieldbreak/Test/ShieldbreakSelfTest.cpp"
EXPECTED_SBKIT_REL = "Art/blender/sb_kit.py"
EXPECTED_IMPORT_REL = "Tools/import_map_art.py"
EXPECTED_BUILD_DEPTH_REL = "Art/blender/build_keel_depth.py"
EXPECTED_SHOTS_BAT_REL = "Tools/KeelShellShots.bat"
EXPECTED_AUDIT_JSON_REL = "docs/playtests/keel_tangent_audit/keel_tangent_audit_report.json"

SUSPECT_COMP_IDS = tuple(range(32, 44))
DORSAL_COMP_IDS = (32, 35, 38, 41)
BELLY_WEST_COMP_IDS = (33, 36, 39, 42)
BELLY_EAST_COMP_IDS = (34, 37, 40, 43)
WITNESS_POLY_INDEX = 1703
WITNESS_CORNER_INDICES = (6572, 6573, 6574, 6575)
WITNESS_VERT_INDICES = (1645, 1643, 1646, 1647)
WITNESS_PINCH_VERTS = (1645, 1647)

FLT_EPSILON = 1.1920928955078125e-07
CUTOFF_1E8 = 1e-8

DEFAULT_WIDTH = 1280
DEFAULT_HEIGHT = 720
NOMINAL_HFOV_DEG = 90.0
NEAR_CLIP_CM = 10.0  # UE stock GNearClippingPlane default (cm)
FAR_CLIP_CM = 1.0e6

# Sensitivity sweep:
# - 78.0 deg: ShieldbreakSettings::DefaultFieldOfView (first-person player FOV, if ever inherited)
# - 85.0 / 95.0 deg: +-5 deg bracket around stock ACameraActor 90 deg HFOV
# - 90.0 deg: nominal stock UE UCameraComponent::FieldOfView (AspectRatio_MaintainXFOV at 16:9)
# - 106.2602 deg: exact HFOV equivalent if AspectRatio_MaintainYFOV at 90 deg on 4:3 -> 16:9 were active
FOV_SENSITIVITY_DEGS = (78.0, 85.0, 90.0, 95.0, 106.26020470831196)
FOV_CORE_BRACKET_DEGS = (78.0, 85.0, 90.0, 95.0)

# Stale 22_hero_ribs cameras preserved from repo comments / COORDINATION.md for negative controls
STALE_CAMERAS_22 = (
    {
        "name": "legacy_c6e0009_column_occluded",
        "source": "Source/Shieldbreak/Test/ShieldbreakSelfTest.cpp:4147 comment",
        "eye": (-2000.0, 2300.0, 250.0),
        "look_at": (0.0, 2700.0, 1250.0),
    },
    {
        "name": "legacy_81f21a2_older_ribs",
        "source": "docs/COORDINATION.md line 4 (81f21a2 older 22_hero_ribs)",
        "eye": (-550.0, 2200.0, 170.0),
        "look_at": (0.0, 2600.0, 1150.0),
    },
)

BAY_LABELS = ("Bay0_W28", "Bay1_W13", "Bay2_C00", "Bay3_E13", "Bay4_E28")


# ---- Small Vector / Float Helpers ----------------------------------------------------------------

def f32(x: float) -> float:
    return struct.unpack("<f", struct.pack("<f", x))[0]


def v_sub(a: tuple[float, float, float], b: tuple[float, float, float]) -> tuple[float, float, float]:
    return (a[0] - b[0], a[1] - b[1], a[2] - b[2])


def v_dot(a: tuple[float, float, float], b: tuple[float, float, float]) -> float:
    return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]


def v_cross(a: tuple[float, float, float], b: tuple[float, float, float]) -> tuple[float, float, float]:
    return (
        a[1] * b[2] - a[2] * b[1],
        a[2] * b[0] - a[0] * b[2],
        a[0] * b[1] - a[1] * b[0],
    )


def v_norm(a: tuple[float, float, float]) -> float:
    return math.sqrt(v_dot(a, a))


def uv_det_2d(u0: tuple[float, float], u1: tuple[float, float], u2: tuple[float, float]) -> float:
    return (u1[0] - u0[0]) * (u2[1] - u0[1]) - (u1[1] - u0[1]) * (u2[0] - u0[0])


def sha256_file(path: Path) -> tuple[int, str]:
    data = path.read_bytes()
    return len(data), hashlib.sha256(data).hexdigest()


def round_f(x: float, ndigits: int = 3) -> float:
    val = round(float(x), ndigits)
    return 0.0 if val == 0.0 else val


# ---- Minimal Binary FBX 7400 Parser (Zero External Deps) -----------------------------------------

def parse_fbx_bytes(data: bytes) -> tuple[int, list[tuple[str, list[Any], list[Any]]]]:
    if not data.startswith(b"Kaydara FBX Binary  \x00"):
        raise ValueError("Not a binary FBX file")
    version = struct.unpack_from("<I", data, 23)[0]
    is_64 = version >= 7500
    hdr_fmt = "<QQQB" if is_64 else "<IIIB"
    hdr_sz = struct.calcsize(hdr_fmt)
    null_sz = 25 if is_64 else 13

    def read_prop(pos: int) -> tuple[Any, int]:
        code = chr(data[pos])
        pos += 1
        if code == "Y":
            return struct.unpack_from("<h", data, pos)[0], pos + 2
        if code == "C":
            return bool(data[pos]), pos + 1
        if code == "I":
            return struct.unpack_from("<i", data, pos)[0], pos + 4
        if code == "F":
            return struct.unpack_from("<f", data, pos)[0], pos + 4
        if code == "D":
            return struct.unpack_from("<d", data, pos)[0], pos + 8
        if code == "L":
            return struct.unpack_from("<q", data, pos)[0], pos + 8
        if code in ("S", "R"):
            n = struct.unpack_from("<I", data, pos)[0]
            pos += 4
            raw = data[pos : pos + n]
            val = raw.decode("utf-8", errors="replace") if code == "S" else raw
            return val, pos + n
        if code in ("f", "d", "l", "i", "b"):
            arr_len, enc, comp_len = struct.unpack_from("<III", data, pos)
            pos += 12
            raw = data[pos : pos + comp_len]
            pos += comp_len
            if enc == 1:
                raw = zlib.decompress(raw)
            elem_map = {"f": ("f", 4), "d": ("d", 8), "l": ("q", 8), "i": ("i", 4), "b": ("?", 1)}
            ec, esz = elem_map[code]
            if len(raw) != arr_len * esz:
                raise ValueError(f"FBX array size mismatch for {code}")
            return list(struct.unpack(f"<{arr_len}{ec}", raw)), pos
        raise ValueError(f"Unsupported FBX property type {code!r} at {pos - 1}")

    def read_node(pos: int) -> tuple[tuple[str, list[Any], list[Any]] | None, int]:
        end_off, num_props, prop_len, name_len = struct.unpack_from(hdr_fmt, data, pos)
        pos += hdr_sz
        if end_off == 0 and num_props == 0 and prop_len == 0 and name_len == 0:
            return None, pos
        name = data[pos : pos + name_len].decode("utf-8", errors="replace")
        pos += name_len
        props: list[Any] = []
        for _ in range(num_props):
            val, pos = read_prop(pos)
            props.append(val)
        children: list[Any] = []
        if pos < end_off:
            while pos < end_off - null_sz:
                child, pos = read_node(pos)
                if child is None:
                    break
                children.append(child)
            pos = end_off
        return (name, props, children), pos

    pos = 27
    nodes: list[tuple[str, list[Any], list[Any]]] = []
    while pos < len(data) - null_sz:
        node, pos = read_node(pos)
        if node is None:
            break
        nodes.append(node)
    return version, nodes


def find_child(nodes: list[Any], name: str) -> tuple[str, list[Any], list[Any]] | None:
    for n in nodes:
        if n[0] == name:
            return n
    return None


def find_children(nodes: list[Any], name: str) -> list[tuple[str, list[Any], list[Any]]]:
    return [n for n in nodes if n[0] == name]


def extract_fbx_data(data: bytes) -> dict[str, Any]:
    version, nodes = parse_fbx_bytes(data)

    # GlobalSettings
    gs_props: dict[str, Any] = {}
    gs = find_child(nodes, "GlobalSettings")
    if gs:
        p70 = find_child(gs[2], "Properties70")
        if p70:
            for p in find_children(p70[2], "P"):
                if p[1]:
                    gs_props[p[1][0]] = p[1][4] if len(p[1]) == 5 else p[1][4:]

    objects = find_child(nodes, "Objects")
    if not objects:
        raise ValueError("FBX missing Objects node")

    # Model transforms
    models: list[dict[str, Any]] = []
    for m in find_children(objects[2], "Model"):
        mname = str(m[1][1]).split("\x00")[0] if len(m[1]) > 1 else ""
        rec: dict[str, Any] = {"name": mname}
        p70 = find_child(m[2], "Properties70")
        if p70:
            for p in find_children(p70[2], "P"):
                if p[1] and p[1][0] in ("Lcl Translation", "Lcl Rotation", "Lcl Scaling"):
                    rec[p[1][0]] = [float(x) for x in p[1][4:7]]
        models.append(rec)

    # Materials
    mat_names: list[str] = []
    for mat in find_children(objects[2], "Material"):
        mat_names.append(str(mat[1][1]).split("\x00")[0] if len(mat[1]) > 1 else "")

    # Geometry (single static mesh)
    geos = find_children(objects[2], "Geometry")
    if len(geos) != 1:
        raise ValueError(f"Expected 1 Geometry node, found {len(geos)}")
    geo = geos[0]
    v_node = find_child(geo[2], "Vertices")
    pvi_node = find_child(geo[2], "PolygonVertexIndex")
    if not v_node or not pvi_node:
        raise ValueError("Geometry missing Vertices or PolygonVertexIndex")
    v_raw = v_node[1][0]
    verts = [(float(v_raw[i]), float(v_raw[i + 1]), float(v_raw[i + 2])) for i in range(0, len(v_raw), 3)]

    polys: list[list[int]] = []
    cur: list[int] = []
    for idx in pvi_node[1][0]:
        if idx < 0:
            cur.append(~idx)
            polys.append(cur)
            cur = []
        else:
            cur.append(int(idx))
    if cur:
        raise ValueError("Unterminated polygon in PolygonVertexIndex")

    # UV0
    uv_node = find_child(geo[2], "LayerElementUV")
    if not uv_node:
        raise ValueError("Geometry missing LayerElementUV")
    uv_raw = find_child(uv_node[2], "UV")[1][0]
    uvs = [(float(uv_raw[i]), float(uv_raw[i + 1])) for i in range(0, len(uv_raw), 2)]
    uvi_node = find_child(uv_node[2], "UVIndex")
    uv_indices = [int(x) for x in uvi_node[1][0]] if uvi_node else list(range(sum(len(p) for p in polys)))

    # Material per polygon
    mat_el = find_child(geo[2], "LayerElementMaterial")
    poly_mats = [0] * len(polys)
    if mat_el:
        mi = find_child(mat_el[2], "Materials")
        if mi:
            raw_m = [int(x) for x in mi[1][0]]
            if len(raw_m) == len(polys):
                poly_mats = raw_m
            elif len(raw_m) == 1:
                poly_mats = [raw_m[0]] * len(polys)

    return {
        "fbx_version": version,
        "global_settings": gs_props,
        "models": models,
        "material_names": mat_names,
        "verts": verts,
        "polys": polys,
        "uvs": uvs,
        "uv_indices": uv_indices,
        "poly_materials": poly_mats,
    }


def compute_components(polys: list[list[int]]) -> tuple[list[int], dict[int, int]]:
    """Exact edge-adjacency BFS component numbering matching docs/playtests/keel_tangent_audit/audit_keel_tangents.py."""
    edge_to_polys: dict[tuple[int, int], list[int]] = {}
    for pi, poly in enumerate(polys):
        n = len(poly)
        for k in range(n):
            a, b = poly[k], poly[(k + 1) % n]
            e = (a, b) if a < b else (b, a)
            edge_to_polys.setdefault(e, []).append(pi)
    adj: list[list[int]] = [[] for _ in range(len(polys))]
    for ps in edge_to_polys.values():
        if len(ps) > 1:
            for i in range(len(ps)):
                for j in range(i + 1, len(ps)):
                    adj[ps[i]].append(ps[j])
                    adj[ps[j]].append(ps[i])
    comp_id = [-1] * len(polys)
    comp_sizes: dict[int, int] = {}
    cid = 0
    for start in range(len(polys)):
        if comp_id[start] != -1:
            continue
        q = deque([start])
        comp_id[start] = cid
        cnt = 0
        while q:
            u = q.popleft()
            cnt += 1
            for w in adj[u]:
                if comp_id[w] == -1:
                    comp_id[w] = cid
                    q.append(w)
        comp_sizes[cid] = cnt
        cid += 1
    return comp_id, comp_sizes


# ---- FBX -> UE Axis / Unit / Chirality Conversion ------------------------------------------------

def mat3_mul(a: list[list[float]], b: list[list[float]]) -> list[list[float]]:
    return [[sum(a[i][k] * b[k][j] for k in range(3)) for j in range(3)] for i in range(3)]


def mat3_det(m: list[list[float]]) -> float:
    return (
        m[0][0] * (m[1][1] * m[2][2] - m[1][2] * m[2][1])
        - m[0][1] * (m[1][0] * m[2][2] - m[1][2] * m[2][0])
        + m[0][2] * (m[1][0] * m[2][1] - m[1][1] * m[2][0])
    )


def mat3_apply(m: list[list[float]], v: tuple[float, float, float]) -> tuple[float, float, float]:
    return (
        m[0][0] * v[0] + m[0][1] * v[1] + m[0][2] * v[2],
        m[1][0] * v[0] + m[1][1] * v[1] + m[1][2] * v[2],
        m[2][0] * v[0] + m[2][1] * v[1] + m[2][2] * v[2],
    )


def euler_xyz_deg_to_mat3(rx_deg: float, ry_deg: float, rz_deg: float) -> list[list[float]]:
    cx, sx = math.cos(math.radians(rx_deg)), math.sin(math.radians(rx_deg))
    cy, sy = math.cos(math.radians(ry_deg)), math.sin(math.radians(ry_deg))
    cz, sz = math.cos(math.radians(rz_deg)), math.sin(math.radians(rz_deg))
    rx = [[1.0, 0.0, 0.0], [0.0, cx, -sx], [0.0, sx, cx]]
    ry = [[cy, 0.0, sy], [0.0, 1.0, 0.0], [-sy, 0.0, cy]]
    rz = [[cz, -sz, 0.0], [sz, cz, 0.0], [0.0, 0.0, 1.0]]
    return mat3_mul(rz, mat3_mul(ry, rx))


def derive_fbx_to_ue_conversion(fbx: dict[str, Any]) -> dict[str, Any]:
    gs = fbx["global_settings"]
    up_axis = int(gs.get("UpAxis", -1))
    up_sign = int(gs.get("UpAxisSign", 0))
    front_axis = int(gs.get("FrontAxis", -1))
    front_sign = int(gs.get("FrontAxisSign", 0))
    coord_axis = int(gs.get("CoordAxis", -1))
    coord_sign = int(gs.get("CoordAxisSign", 0))
    unit_scale = float(gs.get("UnitScaleFactor", 0.0))

    if (up_axis, up_sign, front_axis, front_sign, coord_axis, coord_sign) != (2, 1, 1, 1, 0, -1):
        raise ValueError(
            f"Unexpected FBX GlobalSettings axis system: up=({up_axis},{up_sign}) "
            f"front=({front_axis},{front_sign}) coord=({coord_axis},{coord_sign})"
        )
    if abs(unit_scale - 1.0) > 1e-6:
        raise ValueError(f"Unexpected FBX UnitScaleFactor: {unit_scale}")

    if len(fbx["models"]) != 1:
        raise ValueError(f"Expected 1 Model node, found {len(fbx['models'])}")
    model = fbx["models"][0]
    lcl_rot = model.get("Lcl Rotation", [0.0, 0.0, 0.0])
    lcl_scl = model.get("Lcl Scaling", [1.0, 1.0, 1.0])
    lcl_trn = model.get("Lcl Translation", [0.0, 0.0, 0.0])

    r_mat = euler_xyz_deg_to_mat3(lcl_rot[0], lcl_rot[1], lcl_rot[2])
    s_mat = [[lcl_scl[0], 0.0, 0.0], [0.0, lcl_scl[1], 0.0], [0.0, 0.0, lcl_scl[2]]]
    m_model = mat3_mul(r_mat, s_mat)

    # FBX GlobalSettings RH (-X, +Y, +Z) -> UE legacy FBX SDK intermediate RH (+X, -Y, +Z): Rz(180)
    m_axis_convert = [[-1.0, 0.0, 0.0], [0.0, -1.0, 0.0], [0.0, 0.0, 1.0]]
    # UE FFbxDataConverter::ConvertPos RH -> LH Z-up: negate Y
    m_rh_to_lh = [[1.0, 0.0, 0.0], [0.0, -1.0, 0.0], [0.0, 0.0, 1.0]]

    m_ue_rh = mat3_mul(m_axis_convert, m_model)
    m_net = mat3_mul(m_rh_to_lh, m_ue_rh)
    # Snap tiny float32 rotation noise (180.000005 deg -> sin ~ 8.7e-8) only after checking exactness
    max_err_identity = max(
        abs(m_net[i][j] - (1.0 if i == j else 0.0)) for i in range(3) for j in range(3)
    )
    if max_err_identity > 1e-5:
        raise ValueError(f"Net FBX->UE matrix deviated from identity by {max_err_identity}")

    return {
        "global_settings": {
            "UpAxis": up_axis,
            "UpAxisSign": up_sign,
            "FrontAxis": front_axis,
            "FrontAxisSign": front_sign,
            "CoordAxis": coord_axis,
            "CoordAxisSign": coord_sign,
            "UnitScaleFactor": unit_scale,
        },
        "model_name": model["name"],
        "lcl_translation": lcl_trn,
        "lcl_rotation_deg": lcl_rot,
        "lcl_scaling": lcl_scl,
        "m_model": [[round_f(x, 6) for x in row] for row in m_model],
        "m_model_det": round_f(mat3_det(m_model), 6),
        "m_axis_convert": m_axis_convert,
        "m_axis_convert_det": round_f(mat3_det(m_axis_convert), 6),
        "m_ue_rh": [[round_f(x, 6) for x in row] for row in m_ue_rh],
        "m_rh_to_lh": m_rh_to_lh,
        "m_rh_to_lh_det": round_f(mat3_det(m_rh_to_lh), 6),
        "m_fbx_to_ue_raw": [[round_f(x, 8) for x in row] for row in m_net],
        "m_fbx_to_ue_max_err_vs_identity": max_err_identity,
        "m_fbx_to_ue_det": round_f(mat3_det(m_net), 6),
        "unit_scale_cm_per_fbx_unit": round_f(unit_scale * 1.0, 6),
        "assumptions": [
            "UE 5.8 legacy FBX importer (Interchange.FeatureFlags.Import.FBX 0 per Tools/import_map_art.py:145) uses stock bConvertScene=true, bForceFrontXAxis=false, import_uniform_scale=1.0, and FFbxDataConverter::ConvertPos Y-negation.",
            "Raw Geometry.Vertices match Art/blender/build_keel_depth.py authored cm coordinates directly (cross-checked via asymmetric tear shards comp 55/56/57 and dorsal/belly plates comp 32..43).",
        ],
    }


def mesh_signed_volume_cm3(verts: list[tuple[float, float, float]], polys: list[list[int]]) -> float:
    total = 0.0
    for poly in polys:
        p0 = verts[poly[0]]
        for k in range(1, len(poly) - 1):
            p1 = verts[poly[k]]
            p2 = verts[poly[k + 1]]
            total += v_dot(p0, v_cross(p1, p2)) / 6.0
    return total


# ---- Repo Source Parsing (Transforms & Exact Cameras) --------------------------------------------

def parse_repo_transforms_and_cameras(repo_root: Path) -> dict[str, Any]:
    arena_path = repo_root / EXPECTED_ARENA_REL
    maps_path = repo_root / EXPECTED_MAPSDATA_REL
    st_path = repo_root / EXPECTED_SELFTEST_REL

    arena_txt = arena_path.read_text(encoding="utf-8")
    maps_txt = maps_path.read_text(encoding="utf-8")
    st_txt = st_path.read_text(encoding="utf-8")

    # FloorZ in BuildKeel
    m_keel = re.search(r"void\s+BuildKeel\b.*?L\.FloorZ\s*=\s*([+-]?\d+(?:\.\d+)?)f;", maps_txt, re.S)
    if not m_keel:
        raise ValueError("Could not parse BuildKeel FloorZ from ShieldbreakMapsData.cpp")
    floor_z = float(m_keel.group(1))

    # CeilingZ in BuildKeelDepth
    m_ceil = re.search(r"const\s+double\s+CeilingZ\s*=\s*Layout\.FloorZ\s*\+\s*([+-]?\d+(?:\.\d+)?);", arena_txt)
    if not m_ceil:
        raise ValueError("Could not parse CeilingZ from ShieldbreakArena.cpp")
    ceiling_z = floor_z + float(m_ceil.group(1))

    # TornRib transforms (ShieldbreakArena.cpp:2583-2591)
    m_rx = re.search(r"const\s+double\s+RibX\[\]\s*=\s*\{([^}]+)\};", arena_txt)
    m_ry = re.search(r"const\s+float\s+RibYaw\[\]\s*=\s*\{([^}]+)\};", arena_txt)
    m_add = re.search(
        r"Ribs\.Add\(FTransform\(FRotator\(0\.f,\s*RibYaw\[Index\],\s*0\.f\),\s*"
        r"FVector\(RibX\[Index\],\s*([+-]?\d+(?:\.\d+)?),\s*CeilingZ\),\s*FVector\(([+-]?\d+(?:\.\d+)?)f\)\)\);",
        arena_txt,
    )
    if not (m_rx and m_ry and m_add):
        raise ValueError("Could not parse TornRib transforms from ShieldbreakArena.cpp")
    rib_xs = [float(s.strip().rstrip("f")) for s in m_rx.group(1).split(",")]
    rib_yaws = [float(s.strip().rstrip("f")) for s in m_ry.group(1).split(",")]
    rib_y = float(m_add.group(1))
    rib_scale = float(m_add.group(2))
    if len(rib_xs) != 5 or len(rib_yaws) != 5:
        raise ValueError(f"Expected 5 TornRib transforms, got {len(rib_xs)} / {len(rib_yaws)}")

    bays = []
    for i in range(5):
        bays.append(
            {
                "bay_index": i,
                "name": BAY_LABELS[i],
                "location_cm": [rib_xs[i], rib_y, ceiling_z],
                "rotation_deg": [0.0, rib_yaws[i], 0.0],  # UE FRotator(Pitch, Yaw, Roll)
                "scale": [rib_scale, rib_scale, rib_scale],
            }
        )

    # Exact cameras in ShieldbreakSelfTest.cpp
    def parse_addview(view_name: str) -> dict[str, Any]:
        pat = (
            r'AddView\(TEXT\("'
            + re.escape(view_name)
            + r'"\),\s*FVector\(([^)]+)\),\s*FVector\(([^)]+)\)\);'
        )
        m = re.search(pat, st_txt)
        if not m:
            raise ValueError(f"Could not parse AddView({view_name}) from ShieldbreakSelfTest.cpp")
        line_no = st_txt[: m.start()].count("\n") + 1
        eye = [float(s.strip().rstrip("f")) for s in m.group(1).split(",")]
        look = [float(s.strip().rstrip("f")) for s in m.group(2).split(",")]
        return {
            "name": view_name,
            "source_line": f"{EXPECTED_SELFTEST_REL}:{line_no}",
            "eye_cm": eye,
            "look_at_cm": look,
        }

    cameras = {
        "22_hero_ribs": parse_addview("22_hero_ribs"),
        "11_hero_breach": parse_addview("11_hero_breach"),
        "28_hero_parallax_a": parse_addview("28_hero_parallax_a"),
    }

    # Verify KeelShellShots.bat resolution
    shots_bat = (repo_root / EXPECTED_SHOTS_BAT_REL).read_text(encoding="utf-8")
    m_res = re.search(r"-ResX=(\d+)\s+-ResY=(\d+)", shots_bat)
    if not m_res:
        raise ValueError("Could not parse -ResX/-ResY from Tools/KeelShellShots.bat")
    res_x, res_y = int(m_res.group(1)), int(m_res.group(2))
    if (res_x, res_y) != (DEFAULT_WIDTH, DEFAULT_HEIGHT):
        raise ValueError(f"Expected 1280x720 in KeelShellShots.bat, got {res_x}x{res_y}")

    return {
        "floor_z_cm": floor_z,
        "ceiling_z_cm": ceiling_z,
        "bays": bays,
        "cameras": cameras,
        "resolution": {"width": res_x, "height": res_y, "source": EXPECTED_SHOTS_BAT_REL},
    }


# ---- UE LH Camera Basis, 4D Homogeneous Clipping & Screen Projection -----------------------------

def build_ue_camera(
    eye: tuple[float, float, float],
    look_at: tuple[float, float, float],
    hfov_deg: float = NOMINAL_HFOV_DEG,
    width: int = DEFAULT_WIDTH,
    height: int = DEFAULT_HEIGHT,
    near_cm: float = NEAR_CLIP_CM,
    far_cm: float = FAR_CLIP_CM,
    handedness: str = "ue_lh",
) -> dict[str, Any]:
    """Build UE left-handed Z-up camera basis matching FTransform((LookAt - From).Rotation(), From).

    UE FRotationMatrix (Roll=0):
      Forward (+X_cam) = (cos(P)*cos(Y), cos(P)*sin(Y), sin(P))
      Right   (+Y_cam) = (-sin(Y),       cos(Y),        0     )  = WorldUp x_alg Forward (LH)
      Up      (+Z_cam) = (-sin(P)*cos(Y), -sin(P)*sin(Y), cos(P)) = Forward x_alg Right
    """
    dx = look_at[0] - eye[0]
    dy = look_at[1] - eye[1]
    dz = look_at[2] - eye[2]
    horiz = math.hypot(dx, dy)
    if horiz == 0.0 and dz == 0.0:
        raise ValueError("Degenerate camera: eye == look_at")
    yaw = math.atan2(dy, dx)
    pitch = math.atan2(dz, horiz)
    cp, sp = math.cos(pitch), math.sin(pitch)
    cy, sy = math.cos(yaw), math.sin(yaw)

    fwd = (cp * cy, cp * sy, sp)
    right_lh = (-sy, cy, 0.0)
    if handedness == "ue_lh":
        right = right_lh
    elif handedness == "wrong_rh":
        right = (sy, -cy, 0.0)
    else:
        raise ValueError(f"Unknown handedness: {handedness}")
    up = (-sp * cy, -sp * sy, cp)

    aspect = width / float(height)
    tan_half_x = math.tan(math.radians(hfov_deg * 0.5))
    tan_half_y = tan_half_x / aspect
    vfov_deg = math.degrees(2.0 * math.atan(tan_half_y))

    return {
        "eye": tuple(float(c) for c in eye),
        "look_at": tuple(float(c) for c in look_at),
        "yaw_deg": math.degrees(yaw),
        "pitch_deg": math.degrees(pitch),
        "roll_deg": 0.0,
        "forward": fwd,
        "right": right,
        "up": up,
        "hfov_deg": hfov_deg,
        "vfov_deg": vfov_deg,
        "tan_half_x": tan_half_x,
        "tan_half_y": tan_half_y,
        "width": width,
        "height": height,
        "near_cm": near_cm,
        "far_cm": far_cm,
        "handedness": handedness,
    }


def world_to_cam(pt_w: tuple[float, float, float], cam: dict[str, Any]) -> tuple[float, float, float]:
    """Return (x_right_cm, y_up_cm, z_forward_cm)."""
    ex, ey, ez = cam["eye"]
    dx, dy, dz = pt_w[0] - ex, pt_w[1] - ey, pt_w[2] - ez
    r, u, f = cam["right"], cam["up"], cam["forward"]
    return (
        dx * r[0] + dy * r[1] + dz * r[2],
        dx * u[0] + dy * u[1] + dz * u[2],
        dx * f[0] + dy * f[1] + dz * f[2],
    )


def project_point(pt_w: tuple[float, float, float], cam: dict[str, Any]) -> dict[str, Any]:
    xr, yu, zf = world_to_cam(pt_w, cam)
    if zf <= cam["near_cm"]:
        return {"in_front": False, "in_frame": False, "z_cm": zf, "px_x": None, "px_y": None}
    ndc_x = xr / (zf * cam["tan_half_x"])
    ndc_y = yu / (zf * cam["tan_half_y"])
    px_x = (ndc_x + 1.0) * 0.5 * cam["width"]
    px_y = (1.0 - ndc_y) * 0.5 * cam["height"]
    in_frame = (-1.0 <= ndc_x <= 1.0) and (-1.0 <= ndc_y <= 1.0) and (zf <= cam["far_cm"])
    return {
        "in_front": True,
        "in_frame": in_frame,
        "z_cm": zf,
        "ndc_x": ndc_x,
        "ndc_y": ndc_y,
        "px_x": px_x,
        "px_y": px_y,
    }


def clip_polygon_4d(
    pts_cam: list[tuple[float, float, float]], cam: dict[str, Any]
) -> list[tuple[float, float, float]]:
    """Sutherland-Hodgman clip in homogeneous clip space (xc, yc, wc) against all 6 frustum planes."""
    tx = cam["tan_half_x"]
    ty = cam["tan_half_y"]
    near_cm = cam["near_cm"]
    far_cm = cam["far_cm"]

    poly = [(p[0] / tx, p[1] / ty, p[2]) for p in pts_cam]
    planes = (
        lambda q: q[2] - near_cm,  # z >= near
        lambda q: far_cm - q[2],   # z <= far
        lambda q: q[0] + q[2],     # xc >= -wc (left)
        lambda q: q[2] - q[0],     # xc <= +wc (right)
        lambda q: q[1] + q[2],     # yc >= -wc (bottom)
        lambda q: q[2] - q[1],     # yc <= +wc (top)
    )
    for plane in planes:
        if not poly:
            return []
        out: list[tuple[float, float, float]] = []
        n = len(poly)
        for i in range(n):
            a = poly[i]
            b = poly[(i + 1) % n]
            da = plane(a)
            db = plane(b)
            if da >= 0.0:
                if db >= 0.0:
                    out.append(b)
                else:
                    t = da / (da - db)
                    out.append((a[0] + t * (b[0] - a[0]), a[1] + t * (b[1] - a[1]), a[2] + t * (b[2] - a[2])))
            else:
                if db >= 0.0:
                    t = da / (da - db)
                    out.append((a[0] + t * (b[0] - a[0]), a[1] + t * (b[1] - a[1]), a[2] + t * (b[2] - a[2])))
                    out.append(b)
        poly = out
    return poly


def poly_2d_area_and_max_edge(pts_2d: list[tuple[float, float]]) -> tuple[float, float]:
    n = len(pts_2d)
    if n < 2:
        return 0.0, 0.0
    max_edge = 0.0
    area2 = 0.0
    for i in range(n):
        x0, y0 = pts_2d[i]
        x1, y1 = pts_2d[(i + 1) % n]
        d = math.hypot(x1 - x0, y1 - y0)
        if d > max_edge:
            max_edge = d
        area2 += x0 * y1 - x1 * y0
    return abs(area2) * 0.5, max_edge


def project_poly_list(
    poly_indices: list[int],
    polys: list[list[int]],
    world_verts: list[tuple[float, float, float]],
    cam: dict[str, Any],
) -> dict[str, Any]:
    min_x, min_y = float("inf"), float("inf")
    max_x, max_y = float("-inf"), float("-inf")
    min_z, max_z = float("inf"), float("-inf")
    vis_polys = 0
    clipped_polys = 0
    behind_polys = 0
    offscreen_front_polys = 0
    total_screen_area = 0.0
    per_poly_metrics: list[dict[str, float]] = []

    w = float(cam["width"])
    h = float(cam["height"])
    tx = cam["tan_half_x"]
    ty = cam["tan_half_y"]
    near_cm = cam["near_cm"]
    far_cm = cam["far_cm"]

    for pi in poly_indices:
        pts_cam = [world_to_cam(world_verts[vi], cam) for vi in polys[pi]]
        zs = [p[2] for p in pts_cam]
        if max(zs) <= near_cm:
            behind_polys += 1
            continue
        clipped = clip_polygon_4d(pts_cam, cam)
        if len(clipped) < 3:
            offscreen_front_polys += 1
            continue
        vis_polys += 1
        orig_all_in = all(
            (near_cm <= p[2] <= far_cm)
            and (abs(p[0]) <= p[2] * tx)
            and (abs(p[1]) <= p[2] * ty)
            for p in pts_cam
        )
        if not orig_all_in:
            clipped_polys += 1

        pts_px: list[tuple[float, float]] = []
        p_min_x, p_min_y = float("inf"), float("inf")
        p_max_x, p_max_y = float("-inf"), float("-inf")
        for xc, yc, wc in clipped:
            px = max(0.0, min(w, (xc / wc + 1.0) * 0.5 * w))
            py = max(0.0, min(h, (1.0 - yc / wc) * 0.5 * h))
            pts_px.append((px, py))
            if px < p_min_x:
                p_min_x = px
            if px > p_max_x:
                p_max_x = px
            if py < p_min_y:
                p_min_y = py
            if py > p_max_y:
                p_max_y = py
            if wc < min_z:
                min_z = wc
            if wc > max_z:
                max_z = wc
        if p_min_x < min_x:
            min_x = p_min_x
        if p_max_x > max_x:
            max_x = p_max_x
        if p_min_y < min_y:
            min_y = p_min_y
        if p_max_y > max_y:
            max_y = p_max_y

        area_px2, max_edge_px = poly_2d_area_and_max_edge(pts_px)
        eff_thick_px = (area_px2 / max_edge_px) if max_edge_px > 0.0 else 0.0
        total_screen_area += area_px2
        per_poly_metrics.append(
            {
                "poly_index": float(pi),
                "w_px": p_max_x - p_min_x,
                "h_px": p_max_y - p_min_y,
                "max_dim_px": max(p_max_x - p_min_x, p_max_y - p_min_y),
                "min_dim_px": min(p_max_x - p_min_x, p_max_y - p_min_y),
                "area_px2": area_px2,
                "max_edge_px": max_edge_px,
                "eff_thickness_px": eff_thick_px,
                "x0": p_min_x,
                "y0": p_min_y,
                "x1": p_max_x,
                "y1": p_max_y,
            }
        )

    total_n = len(poly_indices)
    if vis_polys == 0:
        status = "behind_camera" if behind_polys == total_n else "offscreen"
        return {
            "visible_in_frustum": False,
            "status": status,
            "total_polys": total_n,
            "visible_polys": 0,
            "clipped_polys": 0,
            "behind_polys": behind_polys,
            "offscreen_front_polys": offscreen_front_polys,
            "bbox_px": None,
            "width_px": 0.0,
            "height_px": 0.0,
            "z_min_m": None,
            "z_max_m": None,
            "per_poly": [],
        }

    status = "in_frame_full" if (vis_polys == total_n and clipped_polys == 0) else "in_frame_clipped"
    return {
        "visible_in_frustum": True,
        "status": status,
        "total_polys": total_n,
        "visible_polys": vis_polys,
        "clipped_polys": clipped_polys,
        "behind_polys": behind_polys,
        "offscreen_front_polys": offscreen_front_polys,
        "bbox_px": [round_f(min_x, 2), round_f(min_y, 2), round_f(max_x, 2), round_f(max_y, 2)],
        "width_px": round_f(max_x - min_x, 2),
        "height_px": round_f(max_y - min_y, 2),
        "sum_poly_area_px2": round_f(total_screen_area, 3),
        "z_min_m": round_f(min_z / 100.0, 3),
        "z_max_m": round_f(max_z / 100.0, 3),
        "per_poly": per_poly_metrics,
    }


def transform_rib_vertices(
    verts: list[tuple[float, float, float]],
    location_cm: list[float],
    yaw_deg: float,
    scale: float,
    mirror: tuple[float, float, float] = (1.0, 1.0, 1.0),
) -> list[tuple[float, float, float]]:
    """Apply UE local-to-world transform FTransform(FRotator(0, Yaw, 0), Loc, FVector(scale))."""
    cy = math.cos(math.radians(yaw_deg))
    sy = math.sin(math.radians(yaw_deg))
    tx, ty, tz = location_cm
    mx, my, mz = mirror
    out: list[tuple[float, float, float]] = []
    for vx, vy, vz in verts:
        lx = vx * mx * scale
        ly = vy * my * scale
        lz = vz * mz * scale
        wx = lx * cy - ly * sy + tx
        wy = lx * sy + ly * cy + ty
        wz = lz + tz
        out.append((wx, wy, wz))
    return out


# ---- Suspect Face Classification (Matching Audit v2) ---------------------------------------------

def classify_suspect_plates(fbx: dict[str, Any]) -> dict[str, Any]:
    verts = fbx["verts"]
    polys = fbx["polys"]
    uvs = fbx["uvs"]
    uv_indices = fbx["uv_indices"]
    poly_mats = fbx["poly_materials"]
    mat_names = fbx["material_names"]
    poly_comp, comp_sizes = compute_components(polys)

    corner_off: list[int] = []
    c = 0
    for poly in polys:
        corner_off.append(c)
        c += len(poly)

    # Verify witness 1703 exact match
    w_poly = polys[WITNESS_POLY_INDEX]
    w_corners = tuple(range(corner_off[WITNESS_POLY_INDEX], corner_off[WITNESS_POLY_INDEX] + len(w_poly)))
    if tuple(w_poly) != WITNESS_VERT_INDICES or w_corners != WITNESS_CORNER_INDICES:
        raise ValueError(f"Witness 1703 mismatch: verts={w_poly}, corners={w_corners}")
    if poly_comp[WITNESS_POLY_INDEX] != 32:
        raise ValueError(f"Witness 1703 expected in comp 32, got {poly_comp[WITNESS_POLY_INDEX]}")
    pinch_len_local_cm = v_norm(v_sub(verts[WITNESS_PINCH_VERTS[1]], verts[WITNESS_PINCH_VERTS[0]]))

    # Classify every polygon in the mesh to confirm suspect polygons are exclusively on components 32..43
    all_flt_polys: list[int] = []
    all_1e8_splitA_polys: list[int] = []
    all_bowtie_polys: list[int] = []
    all_fold_polys: list[int] = []
    suspect_outside_32_43: list[int] = []

    comp_data: dict[int, dict[str, Any]] = {}
    for cid in SUSPECT_COMP_IDS:
        kind = "dorsal" if cid in DORSAL_COMP_IDS else ("belly_west" if cid in BELLY_WEST_COMP_IDS else "belly_east")
        band = (cid - 32) // 3
        comp_data[cid] = {
            "component_id": cid,
            "plate_kind": kind,
            "band_index": band,
            "polys": [],
            "affected_flt_polys": [],
            "affected_1e8_splitA_polys": [],
            "corner_quad_polys": [],
            "bevel_ribbon_polys": [],
            "bowtie_polys": [],
            "fold_both_polys": [],
        }

    for pi, poly in enumerate(polys):
        cid = poly_comp[pi]
        if cid in comp_data:
            comp_data[cid]["polys"].append(pi)
        off = corner_off[pi]
        p_pts = [verts[vi] for vi in poly]
        p_uvs = [uvs[uv_indices[off + k]] for k in range(len(poly))]
        f_flt = False
        f_1e8_a = False
        f_bow = False
        f_fold = False
        if len(poly) == 4:
            dA1 = uv_det_2d(p_uvs[0], p_uvs[1], p_uvs[2])
            dA2 = uv_det_2d(p_uvs[0], p_uvs[2], p_uvs[3])
            dB1 = uv_det_2d(p_uvs[1], p_uvs[2], p_uvs[3])
            dB2 = uv_det_2d(p_uvs[1], p_uvs[3], p_uvs[0])
            if (dA1 * dA2 <= 0.0) and (dB1 * dB2 <= 0.0):
                f_bow = True
            nA1 = v_cross(v_sub(p_pts[1], p_pts[0]), v_sub(p_pts[2], p_pts[0]))
            nA2 = v_cross(v_sub(p_pts[2], p_pts[0]), v_sub(p_pts[3], p_pts[0]))
            nB1 = v_cross(v_sub(p_pts[2], p_pts[1]), v_sub(p_pts[3], p_pts[1]))
            nB2 = v_cross(v_sub(p_pts[3], p_pts[1]), v_sub(p_pts[0], p_pts[1]))
            if v_dot(nA1, nA2) < 0.0 and v_dot(nB1, nB2) < 0.0:
                f_fold = True
            if abs(dA1) <= CUTOFF_1E8 or abs(dA2) <= CUTOFF_1E8:
                f_1e8_a = True
            if any(abs(f32(d)) <= FLT_EPSILON for d in (dA1, dA2, dB1, dB2)):
                f_flt = True
        else:
            for k in range(1, len(poly) - 1):
                d = uv_det_2d(p_uvs[0], p_uvs[k], p_uvs[k + 1])
                if abs(d) <= CUTOFF_1E8:
                    f_1e8_a = True
                if abs(f32(d)) <= FLT_EPSILON:
                    f_flt = True

        if f_flt:
            all_flt_polys.append(pi)
        if f_1e8_a:
            all_1e8_splitA_polys.append(pi)
        if f_bow:
            all_bowtie_polys.append(pi)
        if f_fold:
            all_fold_polys.append(pi)

        if f_flt or f_1e8_a or f_bow or f_fold:
            if cid not in comp_data:
                suspect_outside_32_43.append(pi)
            else:
                cd = comp_data[cid]
                if f_flt:
                    cd["affected_flt_polys"].append(pi)
                    edges = [v_norm(v_sub(p_pts[(i + 1) % len(p_pts)], p_pts[i])) for i in range(len(p_pts))]
                    if max(edges) > 10.0:
                        cd["bevel_ribbon_polys"].append(pi)
                    else:
                        cd["corner_quad_polys"].append(pi)
                if f_1e8_a:
                    cd["affected_1e8_splitA_polys"].append(pi)
                if f_bow:
                    cd["bowtie_polys"].append(pi)
                if f_fold:
                    cd["fold_both_polys"].append(pi)

    if suspect_outside_32_43:
        raise ValueError(f"Unexpected suspect polygons outside components 32..43: {suspect_outside_32_43}")
    if len(all_flt_polys) != 144 or len(all_1e8_splitA_polys) != 63 or len(all_bowtie_polys) != 32 or len(all_fold_polys) != 32:
        raise ValueError(
            f"Audit v2 count mismatch: flt={len(all_flt_polys)} 1e8={len(all_1e8_splitA_polys)} "
            f"bow={len(all_bowtie_polys)} fold={len(all_fold_polys)}"
        )

    for cid in SUSPECT_COMP_IDS:
        cd = comp_data[cid]
        mats = sorted(set(mat_names[poly_mats[pi]] for pi in cd["polys"]))
        if mats != ["M_ShellPlate"] or len(cd["polys"]) != 66:
            raise ValueError(f"Comp {cid} unexpected material/polys: {mats} / {len(cd['polys'])}")
        cd["material"] = "M_ShellPlate"

    return {
        "component_count_total": len(comp_sizes),
        "suspect_component_ids": list(SUSPECT_COMP_IDS),
        "suspect_plates_poly_count": sum(len(comp_data[c]["polys"]) for c in SUSPECT_COMP_IDS),
        "affected_flt_poly_count": len(all_flt_polys),
        "affected_1e8_splitA_poly_count": len(all_1e8_splitA_polys),
        "uv_bowtie_poly_count": len(all_bowtie_polys),
        "fold_both_poly_count": len(all_fold_polys),
        "corner_quad_poly_count": sum(len(comp_data[c]["corner_quad_polys"]) for c in SUSPECT_COMP_IDS),
        "bevel_ribbon_poly_count": sum(len(comp_data[c]["bevel_ribbon_polys"]) for c in SUSPECT_COMP_IDS),
        "witness_1703": {
            "poly_index": WITNESS_POLY_INDEX,
            "component_id": 32,
            "mesh_corner_indices": list(WITNESS_CORNER_INDICES),
            "vertex_indices": list(WITNESS_VERT_INDICES),
            "pinched_edge_verts": list(WITNESS_PINCH_VERTS),
            "pinched_edge_local_cm": pinch_len_local_cm,
            "pinched_edge_world_cm_1p6x": pinch_len_local_cm * 1.6,
        },
        "components": comp_data,
    }


# ---- Synthetic Verification Suite & Negative Controls --------------------------------------------

def run_synthetic_and_known_point_tests(
    fbx: dict[str, Any] | None = None,
    repo_scene: dict[str, Any] | None = None,
    fbx_conv: dict[str, Any] | None = None,
) -> dict[str, Any]:
    checks: dict[str, Any] = {}

    # 1. Synthetic camera along +X from origin, HFOV=90 deg, 1280x720
    cam = build_ue_camera((0.0, 0.0, 0.0), (1000.0, 0.0, 0.0), hfov_deg=90.0, width=1280, height=720, near_cm=10.0)
    # 1a. Known point at LookAt -> exact center (640, 360)
    p_ctr = project_point((1000.0, 0.0, 0.0), cam)
    ctr_err = math.hypot(p_ctr["px_x"] - 640.0, p_ctr["px_y"] - 360.0)
    checks["known_point_center"] = {
        "passed": ctr_err < 1e-9,
        "px": [round_f(p_ctr["px_x"], 6), round_f(p_ctr["px_y"], 6)],
        "error_px": ctr_err,
    }
    # 1b. Known point chirality: +Right (+Y in UE LH when looking +X) -> right of center (px_x > 640);
    # +Up (+Z) -> above center (px_y < 360). At x=1000, y=+500 -> ndc_x = 0.5 -> px_x = 960.0;
    # z=+281.25 (= 0.5 * 1000 * 9/16) -> ndc_y = +0.5 -> px_y = 180.0
    p_chir = project_point((1000.0, 500.0, 281.25), cam)
    chir_err = math.hypot(p_chir["px_x"] - 960.0, p_chir["px_y"] - 180.0)
    # Wrong-RH camera puts y=+500 at px_x = 320.0 (left of center!)
    cam_rh = build_ue_camera((0.0, 0.0, 0.0), (1000.0, 0.0, 0.0), hfov_deg=90.0, width=1280, height=720, handedness="wrong_rh")
    p_chir_rh = project_point((1000.0, 500.0, 281.25), cam_rh)
    checks["chirality_known_offset"] = {
        "passed": (chir_err < 1e-9) and (p_chir["px_x"] > 640.0) and (p_chir["px_y"] < 360.0) and (abs(p_chir_rh["px_x"] - 320.0) < 1e-9),
        "ue_lh_px": [round_f(p_chir["px_x"], 4), round_f(p_chir["px_y"], 4)],
        "wrong_rh_px": [round_f(p_chir_rh["px_x"], 4), round_f(p_chir_rh["px_y"], 4)],
        "error_px": chir_err,
    }

    # 2. Behind-camera polygon (all z < 0)
    behind_verts = [(-200.0, -50.0, -50.0), (-200.0, 50.0, -50.0), (-200.0, 0.0, 50.0)]
    res_behind = project_poly_list([0], [[0, 1, 2]], behind_verts, cam)
    checks["synthetic_behind_camera"] = {
        "passed": (not res_behind["visible_in_frustum"]) and (res_behind["status"] == "behind_camera"),
        "status": res_behind["status"],
    }

    # 3. Offscreen-in-front polygon (z = 1000, y = 2000..2500 > 1000 * tan(45))
    off_verts = [(1000.0, 2000.0, -50.0), (1000.0, 2500.0, -50.0), (1000.0, 2200.0, 50.0)]
    res_off = project_poly_list([0], [[0, 1, 2]], off_verts, cam)
    checks["synthetic_offscreen_front"] = {
        "passed": (not res_off["visible_in_frustum"]) and (res_off["status"] == "offscreen"),
        "status": res_off["status"],
    }

    # 4. Near-plane-straddling quad (x from -100 behind camera to +100 in front, y=-50..+50, z=-50..+50)
    # At x=+10 (near plane), y=-50..+50 exceeds +-10 -> fills full screen width 0..1280 and height 0..720!
    straddle_verts = [(-100.0, -50.0, 0.0), (100.0, -50.0, 0.0), (100.0, 50.0, 0.0), (-100.0, 50.0, 0.0)]
    # Make a vertical quad straddling near plane: y in [-5, +5] (inside at z=10 -> ndc_x in [-0.5, +0.5] -> px_x in [320, 960])
    near_verts = [(-100.0, -5.0, -2.0), (100.0, -5.0, -2.0), (100.0, 5.0, 2.0), (-100.0, 5.0, 2.0)]
    res_near = project_poly_list([0], [[0, 1, 2, 3]], near_verts, cam)
    # At near clip x=10: y in [-5,5] -> ndc_x in [-0.5, 0.5] -> px_x in [320, 960]
    near_ok = (
        res_near["visible_in_frustum"]
        and res_near["status"] == "in_frame_clipped"
        and abs(res_near["bbox_px"][0] - 320.0) < 1e-6
        and abs(res_near["bbox_px"][2] - 960.0) < 1e-6
    )
    checks["synthetic_near_plane_straddle_clip"] = {
        "passed": near_ok,
        "bbox_px": res_near["bbox_px"],
        "status": res_near["status"],
    }

    # 5. Right-edge viewport clipping: quad at x=1000, y in [500, 1500], z in [0, 562.5]
    # Clipped to y in [500, 1000] -> px_x in [960, 1280] (width 320 px), z in [0, 562.5] -> px_y in [0, 360] (height 360 px)
    edge_verts = [(1000.0, 500.0, 0.0), (1000.0, 1500.0, 0.0), (1000.0, 1500.0, 562.5), (1000.0, 500.0, 562.5)]
    res_edge = project_poly_list([0], [[0, 1, 2, 3]], edge_verts, cam)
    edge_ok = (
        res_edge["visible_in_frustum"]
        and res_edge["status"] == "in_frame_clipped"
        and res_edge["bbox_px"] == [960.0, 0.0, 1280.0, 360.0]
        and abs(res_edge["sum_poly_area_px2"] - (320.0 * 360.0)) < 1e-3
    )
    checks["synthetic_viewport_edge_clip"] = {
        "passed": edge_ok,
        "bbox_px": res_edge["bbox_px"],
        "area_px2": res_edge.get("sum_poly_area_px2"),
    }

    # 6. Live-data controls when FBX + repo scene are provided
    if fbx is not None and repo_scene is not None and fbx_conv is not None:
        # 6a. View 28 known-point check from docs/COORDINATION.md (Breach Starlight mirror at Y_glass=3567)
        c28_spec = repo_scene["cameras"]["28_hero_parallax_a"]
        c28_lh = build_ue_camera(tuple(c28_spec["eye_cm"]), tuple(c28_spec["look_at_cm"]), hfov_deg=90.0)
        c28_rh = build_ue_camera(tuple(c28_spec["eye_cm"]), tuple(c28_spec["look_at_cm"]), hfov_deg=90.0, handedness="wrong_rh")
        # Light at (0, 3300, 1050), glass at Y=3567 (267 cm behind glass per COORDINATION.md) -> mirror (0, 3834, 1050)
        mir_pt = (0.0, 3834.0, 1050.0)
        p28_lh = project_point(mir_pt, c28_lh)
        p28_rh = project_point(mir_pt, c28_rh)
        x_pct_lh = (p28_lh["px_x"] / 1280.0) * 100.0
        y_pct_lh = (p28_lh["px_y"] / 720.0) * 100.0
        x_pct_rh = (p28_rh["px_x"] / 1280.0) * 100.0
        checks["repo_known_point_view28_starlight_mirror"] = {
            "passed": (abs(x_pct_lh - 37.2) < 1.0) and (abs(y_pct_lh - 50.0) < 1.0) and (abs(x_pct_rh - 37.2) > 20.0),
            "source": "docs/COORDINATION.md line 3 (3D mirror projection View 28 X=37.2%, Y=50.0%) & ShieldbreakSelfTest.cpp:4161",
            "ue_lh_pct": [round_f(x_pct_lh, 2), round_f(y_pct_lh, 2)],
            "wrong_rh_x_pct": round_f(x_pct_rh, 2),
        }

        # 6b. Exact LookAt center check on 22_hero_ribs and 11_hero_breach
        for vkey in ("22_hero_ribs", "11_hero_breach"):
            cs = repo_scene["cameras"][vkey]
            c_obj = build_ue_camera(tuple(cs["eye_cm"]), tuple(cs["look_at_cm"]), hfov_deg=90.0)
            p_la = project_point(tuple(cs["look_at_cm"]), c_obj)
            err = math.hypot(p_la["px_x"] - 640.0, p_la["px_y"] - 360.0)
            checks[f"known_point_lookat_{vkey}"] = {
                "passed": err < 1e-9,
                "px": [round_f(p_la["px_x"], 6), round_f(p_la["px_y"], 6)],
                "error_px": err,
            }

        # 6c. FBX chirality & winding check (raw signed volume < 0 -> UE outward > 0; net det == +1)
        raw_vol = mesh_signed_volume_cm3(fbx["verts"], fbx["polys"])
        checks["fbx_chirality_and_winding"] = {
            "passed": (raw_vol < -2.9e6) and (abs(fbx_conv["m_fbx_to_ue_det"] - 1.0) < 1e-6),
            "raw_fbx_signed_volume_m3": round_f(raw_vol / 1e6, 4),
            "ue_outward_signed_volume_m3": round_f(-raw_vol / 1e6, 4),
            "net_matrix_det": fbx_conv["m_fbx_to_ue_det"],
            "note": "sb_kit.export_fbx flips normals before export (negative raw volume); UE RH->LH winding reversal restores outward +2.9471 m^3.",
        }

        # 6d. Wrong-mirror negative controls (wrong Y-mirror & wrong X-mirror) on Bay3_E13 witness 1703 and Bay2_C00 comp 38 in 11_hero_breach
        c11 = build_ue_camera(
            tuple(repo_scene["cameras"]["11_hero_breach"]["eye_cm"]),
            tuple(repo_scene["cameras"]["11_hero_breach"]["look_at_cm"]),
            hfov_deg=90.0,
        )
        c22 = build_ue_camera(
            tuple(repo_scene["cameras"]["22_hero_ribs"]["eye_cm"]),
            tuple(repo_scene["cameras"]["22_hero_ribs"]["look_at_cm"]),
            hfov_deg=90.0,
        )
        bay2 = repo_scene["bays"][2]
        bay3 = repo_scene["bays"][3]

        def witness_centroid_px(bay: dict[str, Any], cam_obj: dict[str, Any], mirror: tuple[float, float, float]) -> tuple[float, float]:
            wv = transform_rib_vertices(fbx["verts"], bay["location_cm"], bay["rotation_deg"][1], bay["scale"][0], mirror=mirror)
            pts = [wv[vi] for vi in WITNESS_VERT_INDICES]
            cen = (sum(p[0] for p in pts) / 4.0, sum(p[1] for p in pts) / 4.0, sum(p[2] for p in pts) / 4.0)
            pr = project_point(cen, cam_obj)
            return (pr["px_x"], pr["px_y"])

        w_nom_22 = witness_centroid_px(bay3, c22, (1.0, 1.0, 1.0))
        w_my_22 = witness_centroid_px(bay3, c22, (1.0, -1.0, 1.0))
        w_mx_22 = witness_centroid_px(bay3, c22, (-1.0, 1.0, 1.0))
        shift_my_22 = math.hypot(w_my_22[0] - w_nom_22[0], w_my_22[1] - w_nom_22[1])
        shift_mx_22 = math.hypot(w_mx_22[0] - w_nom_22[0], w_mx_22[1] - w_nom_22[1])

        # Also check Bay2_C00 dorsal vs belly Y-centroid in 11_hero_breach under wrong-Y-mirror
        wv_b2_nom = transform_rib_vertices(fbx["verts"], bay2["location_cm"], bay2["rotation_deg"][1], bay2["scale"][0], (1.0, 1.0, 1.0))
        wv_b2_my = transform_rib_vertices(fbx["verts"], bay2["location_cm"], bay2["rotation_deg"][1], bay2["scale"][0], (1.0, -1.0, 1.0))
        # Use a vertex on comp 38 (dorsal, Y~+70 local -> Bay2_C00 mid)
        poly_comp, _ = compute_components(fbx["polys"])
        c38_polys = [pi for pi, c in enumerate(poly_comp) if c == 38]
        p38_nom = project_poly_list(c38_polys, fbx["polys"], wv_b2_nom, c11)
        p38_my = project_poly_list(c38_polys, fbx["polys"], wv_b2_my, c11)
        c38_cx_nom = 0.5 * (p38_nom["bbox_px"][0] + p38_nom["bbox_px"][2])
        c38_cx_my = 0.5 * (p38_my["bbox_px"][0] + p38_my["bbox_px"][2])
        c38_shift_x = abs(c38_cx_my - c38_cx_nom)

        checks["control_wrong_mirror_y_and_x"] = {
            "passed": (shift_my_22 > 35.0) and (shift_mx_22 > 3.0) and (c38_shift_x > 150.0),
            "bay3_w1703_view22_nominal_px": [round_f(w_nom_22[0], 2), round_f(w_nom_22[1], 2)],
            "bay3_w1703_view22_wrong_Y_mirror_px": [round_f(w_my_22[0], 2), round_f(w_my_22[1], 2)],
            "bay3_w1703_view22_wrong_Y_shift_px": round_f(shift_my_22, 2),
            "bay3_w1703_view22_wrong_X_mirror_px": [round_f(w_mx_22[0], 2), round_f(w_mx_22[1], 2)],
            "bay3_w1703_view22_wrong_X_shift_px": round_f(shift_mx_22, 2),
            "bay2_comp38_view11_nominal_bbox_px": p38_nom["bbox_px"],
            "bay2_comp38_view11_wrong_Y_mirror_bbox_px": p38_my["bbox_px"],
            "bay2_comp38_view11_wrong_Y_center_x_shift_px": round_f(c38_shift_x, 2),
            "interpretation": "Wrong-Y-mirror flips dorsal/belly across Y=2600 (~225 px shift on Bay2 comp 38 in View 11, ~39 px on Bay3 w1703 in View 22); wrong-X-mirror swaps west/east cheek plates and shifts witness 1703 by ~12 px.",
        }

        # 6e. Stale-camera negative controls (legacy 22_hero_ribs cameras vs current ShieldbreakSelfTest.cpp:4148)
        cur22 = repo_scene["cameras"]["22_hero_ribs"]
        plate_polys_all = [pi for pi, c in enumerate(poly_comp) if c in SUSPECT_COMP_IDS]
        wv_b2 = transform_rib_vertices(fbx["verts"], bay2["location_cm"], bay2["rotation_deg"][1], bay2["scale"][0])
        wv_b3 = transform_rib_vertices(fbx["verts"], bay3["location_cm"], bay3["rotation_deg"][1], bay3["scale"][0])
        nom_b2_vis = project_poly_list(plate_polys_all, fbx["polys"], wv_b2, c22)["visible_in_frustum"]
        nom_b3_bbox = project_poly_list(plate_polys_all, fbx["polys"], wv_b3, c22)["bbox_px"]

        stale_results = []
        stale_all_detected = True
        for sc in STALE_CAMERAS_22:
            eye_diff = v_norm(v_sub(sc["eye"], tuple(cur22["eye_cm"])))
            look_diff = v_norm(v_sub(sc["look_at"], tuple(cur22["look_at_cm"])))
            c_stale = build_ue_camera(sc["eye"], sc["look_at"], hfov_deg=90.0)
            st_b2 = project_poly_list(plate_polys_all, fbx["polys"], wv_b2, c_stale)
            st_b3 = project_poly_list(plate_polys_all, fbx["polys"], wv_b3, c_stale)
            detected = (eye_diff > 50.0) and (st_b2["visible_in_frustum"] != nom_b2_vis or st_b3["bbox_px"] != nom_b3_bbox)
            if not detected:
                stale_all_detected = False
            stale_results.append(
                {
                    "name": sc["name"],
                    "source": sc["source"],
                    "eye_cm": list(sc["eye"]),
                    "look_at_cm": list(sc["look_at"]),
                    "eye_delta_cm_vs_current": round_f(eye_diff, 1),
                    "look_at_delta_cm_vs_current": round_f(look_diff, 1),
                    "bay2_plates_visible_in_stale": st_b2["visible_in_frustum"],
                    "bay2_plates_bbox_px_in_stale": st_b2["bbox_px"],
                    "bay3_plates_visible_in_stale": st_b3["visible_in_frustum"],
                    "bay3_plates_bbox_px_in_stale": st_b3["bbox_px"],
                    "rejected_as_stale": detected,
                }
            )
        checks["control_stale_cameras_22"] = {
            "passed": stale_all_detected,
            "current_22_source": cur22["source_line"],
            "current_22_bay2_plates_visible": nom_b2_vis,
            "current_22_bay3_plates_bbox_px": nom_b3_bbox,
            "stale_controls": stale_results,
        }

    all_passed = all(v["passed"] for v in checks.values())
    return {"all_passed": all_passed, "checks": checks}


# ---- Full Analysis & Ranked QA Crop List ---------------------------------------------------------

def classify_resolution_tier(plate_min_dim: float, plate_max_dim: float, corner_quad_max: float) -> str:
    """Geometric pixel-scale classification (unoccluded; does not infer occlusion or shading)."""
    if plate_max_dim <= 0.0:
        return "absent"
    if plate_max_dim < 5.0 or plate_min_dim < 2.0:
        return "edge_sliver_or_marginal"
    if corner_quad_max >= 1.5 and plate_min_dim >= 15.0:
        return "macro_plate_resolvable_corner_borderline_pinch_subpixel"
    if plate_min_dim >= 5.0 and plate_max_dim >= 20.0:
        return "macro_plate_resolvable_affected_faces_subpixel"
    return "macro_plate_small_affected_faces_subpixel"


def expand_bbox_to_crop(bbox: list[float], pad_px: int = 16, width: int = DEFAULT_WIDTH, height: int = DEFAULT_HEIGHT) -> list[int]:
    x0 = max(0, int(math.floor(bbox[0])) - pad_px)
    y0 = max(0, int(math.floor(bbox[1])) - pad_px)
    x1 = min(width, int(math.ceil(bbox[2])) + pad_px)
    y1 = min(height, int(math.ceil(bbox[3])) + pad_px)
    return [x0, y0, x1, y1]


def union_bboxes(bboxes: list[list[float]]) -> list[float] | None:
    valid = [b for b in bboxes if b is not None]
    if not valid:
        return None
    return [
        round_f(min(b[0] for b in valid), 2),
        round_f(min(b[1] for b in valid), 2),
        round_f(max(b[2] for b in valid), 2),
        round_f(max(b[3] for b in valid), 2),
    ]


def analyze_views(fbx: dict[str, Any], repo_scene: dict[str, Any], suspect: dict[str, Any]) -> dict[str, Any]:
    verts = fbx["verts"]
    polys = fbx["polys"]
    all_poly_ids = list(range(len(polys)))
    all_plate_polys = [pi for cid in SUSPECT_COMP_IDS for pi in suspect["components"][cid]["polys"]]
    all_affected_flt_polys = [pi for cid in SUSPECT_COMP_IDS for pi in suspect["components"][cid]["affected_flt_polys"]]
    all_corner_quads = [pi for cid in SUSPECT_COMP_IDS for pi in suspect["components"][cid]["corner_quad_polys"]]
    all_bevel_ribbons = [pi for cid in SUSPECT_COMP_IDS for pi in suspect["components"][cid]["bevel_ribbon_polys"]]

    # Pre-transform all 5 bays once
    bay_world_verts = {
        b["name"]: transform_rib_vertices(verts, b["location_cm"], b["rotation_deg"][1], b["scale"][0])
        for b in repo_scene["bays"]
    }

    views_out: dict[str, Any] = {}
    crop_candidates: list[dict[str, Any]] = []

    for vname in ("11_hero_breach", "22_hero_ribs"):
        cspec = repo_scene["cameras"][vname]
        cam_nom = build_ue_camera(tuple(cspec["eye_cm"]), tuple(cspec["look_at_cm"]), hfov_deg=NOMINAL_HFOV_DEG)
        fov_cams = {
            fov: build_ue_camera(tuple(cspec["eye_cm"]), tuple(cspec["look_at_cm"]), hfov_deg=fov)
            for fov in FOV_SENSITIVITY_DEGS
        }

        bays_report: list[dict[str, Any]] = []
        for bay in repo_scene["bays"]:
            bname = bay["name"]
            wv = bay_world_verts[bname]

            rib_res = project_poly_list(all_poly_ids, polys, wv, cam_nom)
            plates_res = project_poly_list(all_plate_polys, polys, wv, cam_nom)
            aff_res = project_poly_list(all_affected_flt_polys, polys, wv, cam_nom)
            cq_res = project_poly_list(all_corner_quads, polys, wv, cam_nom)
            br_res = project_poly_list(all_bevel_ribbons, polys, wv, cam_nom)
            w17_res = project_poly_list([WITNESS_POLY_INDEX], polys, wv, cam_nom)

            # Witness 1703 pinched edge projected length (if both endpoints in front)
            w17_pinch_px: float | None = None
            p_a = project_point(wv[WITNESS_PINCH_VERTS[0]], cam_nom)
            p_b = project_point(wv[WITNESS_PINCH_VERTS[1]], cam_nom)
            if p_a["in_front"] and p_b["in_front"] and w17_res["visible_in_frustum"]:
                w17_pinch_px = math.hypot(p_b["px_x"] - p_a["px_x"], p_b["px_y"] - p_a["px_y"])

            # Per-component compact breakdown (only when any plate visible, else empty summary)
            plates_detail: list[dict[str, Any]] = []
            vis_plate_ids: list[int] = []
            clipped_plate_ids: list[int] = []
            for cid in SUSPECT_COMP_IDS:
                cd = suspect["components"][cid]
                pr = project_poly_list(cd["polys"], polys, wv, cam_nom)
                if not pr["visible_in_frustum"]:
                    plates_detail.append(
                        {
                            "component_id": cid,
                            "plate_kind": cd["plate_kind"],
                            "band_index": cd["band_index"],
                            "status": pr["status"],
                            "bbox_px": None,
                        }
                    )
                    continue
                vis_plate_ids.append(cid)
                if pr["status"] == "in_frame_clipped":
                    clipped_plate_ids.append(cid)
                cqr = project_poly_list(cd["corner_quad_polys"], polys, wv, cam_nom)
                brr = project_poly_list(cd["bevel_ribbon_polys"], polys, wv, cam_nom)
                cq_max_dim = max((m["max_dim_px"] for m in cqr["per_poly"]), default=0.0)
                cq_max_area = max((m["area_px2"] for m in cqr["per_poly"]), default=0.0)
                br_max_edge = max((m["max_edge_px"] for m in brr["per_poly"]), default=0.0)
                br_max_thick = max((m["eff_thickness_px"] for m in brr["per_poly"]), default=0.0)
                br_max_area = max((m["area_px2"] for m in brr["per_poly"]), default=0.0)
                plates_detail.append(
                    {
                        "component_id": cid,
                        "plate_kind": cd["plate_kind"],
                        "band_index": cd["band_index"],
                        "status": pr["status"],
                        "bbox_px": pr["bbox_px"],
                        "size_px": [pr["width_px"], pr["height_px"]],
                        "z_min_m": pr["z_min_m"],
                        "corner_quads_vis": cqr["visible_polys"],
                        "corner_quad_max_dim_px": round_f(cq_max_dim, 2),
                        "corner_quad_max_area_px2": round_f(cq_max_area, 3),
                        "bevel_ribbons_vis": brr["visible_polys"],
                        "bevel_ribbon_max_len_px": round_f(br_max_edge, 2),
                        "bevel_ribbon_max_eff_thick_px": float(f"{br_max_thick:.3e}") if br_max_thick > 0 else 0.0,
                        "bevel_ribbon_max_area_px2": float(f"{br_max_area:.3e}") if br_max_area > 0 else 0.0,
                        "resolution_class": classify_resolution_tier(
                            min(pr["width_px"], pr["height_px"]),
                            max(pr["width_px"], pr["height_px"]),
                            cq_max_dim,
                        ),
                    }
                )

            # FOV sensitivity sweep for this bay's suspect plates union
            fov_sweep: list[dict[str, Any]] = []
            core_bboxes: list[list[float]] = []
            all_fov_bboxes: list[list[float]] = []
            for fov in FOV_SENSITIVITY_DEGS:
                pr_f = project_poly_list(all_plate_polys, polys, wv, fov_cams[fov])
                w17_f = project_poly_list([WITNESS_POLY_INDEX], polys, wv, fov_cams[fov])
                if pr_f["bbox_px"] is not None:
                    all_fov_bboxes.append(pr_f["bbox_px"])
                    if fov in FOV_CORE_BRACKET_DEGS:
                        core_bboxes.append(pr_f["bbox_px"])
                fov_sweep.append(
                    {
                        "hfov_deg": round_f(fov, 2),
                        "plates_status": pr_f["status"],
                        "plates_bbox_px": pr_f["bbox_px"],
                        "plates_size_px": [pr_f["width_px"], pr_f["height_px"]],
                        "witness_1703_visible": w17_f["visible_in_frustum"],
                    }
                )

            core_env = union_bboxes(core_bboxes)
            full_env = union_bboxes(all_fov_bboxes)
            vis_plate_widths = [p["size_px"][0] for p in plates_detail if p["bbox_px"] is not None]
            vis_plate_heights = [p["size_px"][1] for p in plates_detail if p["bbox_px"] is not None]
            cq_max_all = max((m["max_dim_px"] for m in cq_res["per_poly"]), default=0.0)
            cq_med_all = (
                sorted(m["max_dim_px"] for m in cq_res["per_poly"])[len(cq_res["per_poly"]) // 2]
                if cq_res["per_poly"]
                else 0.0
            )
            br_max_len_all = max((m["max_edge_px"] for m in br_res["per_poly"]), default=0.0)
            br_max_thick_all = max((m["eff_thickness_px"] for m in br_res["per_poly"]), default=0.0)

            bay_entry = {
                "bay_name": bname,
                "bay_index": bay["bay_index"],
                "location_cm": bay["location_cm"],
                "yaw_deg": bay["rotation_deg"][1],
                "whole_rib_nominal": {
                    "status": rib_res["status"],
                    "bbox_px": rib_res["bbox_px"],
                    "size_px": [rib_res["width_px"], rib_res["height_px"]],
                    "z_range_m": [rib_res["z_min_m"], rib_res["z_max_m"]] if rib_res["visible_in_frustum"] else None,
                },
                "plates_32_43_union_nominal": {
                    "status": plates_res["status"],
                    "visible_plate_count": len(vis_plate_ids),
                    "visible_component_ids": vis_plate_ids,
                    "clipped_component_ids": clipped_plate_ids,
                    "bbox_px": plates_res["bbox_px"],
                    "size_px": [plates_res["width_px"], plates_res["height_px"]],
                    "z_range_m": [plates_res["z_min_m"], plates_res["z_max_m"]] if plates_res["visible_in_frustum"] else None,
                    "individual_plate_width_px_range": (
                        [round_f(min(vis_plate_widths), 2), round_f(max(vis_plate_widths), 2)] if vis_plate_widths else None
                    ),
                    "individual_plate_height_px_range": (
                        [round_f(min(vis_plate_heights), 2), round_f(max(vis_plate_heights), 2)] if vis_plate_heights else None
                    ),
                },
                "affected_faces_nominal": {
                    "union_bbox_px": aff_res["bbox_px"],
                    "visible_affected_polys_of_144": aff_res["visible_polys"],
                    "corner_quads_visible_of_96": cq_res["visible_polys"],
                    "corner_quad_median_max_dim_px": round_f(cq_med_all, 2),
                    "corner_quad_max_dim_px": round_f(cq_max_all, 2),
                    "bevel_ribbons_visible_of_48": br_res["visible_polys"],
                    "bevel_ribbon_max_len_px": round_f(br_max_len_all, 2),
                    "bevel_ribbon_max_eff_thickness_px": float(f"{br_max_thick_all:.3e}") if br_max_thick_all > 0 else 0.0,
                    "witness_1703": {
                        "visible_in_frustum": w17_res["visible_in_frustum"],
                        "status": w17_res["status"],
                        "bbox_px": w17_res["bbox_px"],
                        "size_px": [w17_res["width_px"], w17_res["height_px"]],
                        "pinched_edge_px": float(f"{w17_pinch_px:.3e}") if w17_pinch_px is not None else None,
                    },
                },
                "fov_sensitivity": {
                    "core_78_to_95_plates_union_bbox_px": core_env,
                    "full_78_to_106_plates_union_bbox_px": full_env,
                    "sweep": fov_sweep,
                },
                "plates": plates_detail,
            }
            bays_report.append(bay_entry)

            # Build candidate QA crop if plates are visible at nominal 90 deg
            if plates_res["visible_in_frustum"] and plates_res["bbox_px"] is not None:
                # For Bay2_C00 in 11_hero_breach, separate out dorsal vs belly sub-bands for guidance,
                # and rank by largest individual plate minor-axis pixel size (best resolving power).
                max_plate_min_dim = max(
                    (min(p["size_px"][0], p["size_px"][1]) for p in plates_detail if p["bbox_px"] is not None),
                    default=0.0,
                )
                max_plate_max_dim = max(
                    (max(p["size_px"][0], p["size_px"][1]) for p in plates_detail if p["bbox_px"] is not None),
                    default=0.0,
                )
                dorsal_vis = [p["component_id"] for p in plates_detail if p["bbox_px"] is not None and p["plate_kind"] == "dorsal"]
                belly_vis = [p["component_id"] for p in plates_detail if p["bbox_px"] is not None and p["plate_kind"] != "dorsal"]
                crop_candidates.append(
                    {
                        "view": vname,
                        "bay_name": bname,
                        "z_min_m": plates_res["z_min_m"],
                        "z_max_m": plates_res["z_max_m"],
                        "visible_plate_count": len(vis_plate_ids),
                        "visible_dorsal_components": dorsal_vis,
                        "visible_belly_components": belly_vis,
                        "witness_1703_in_frame_nominal": w17_res["visible_in_frustum"],
                        "nominal_90_tight_bbox_px": plates_res["bbox_px"],
                        "nominal_90_crop_pad16_px": expand_bbox_to_crop(plates_res["bbox_px"], pad_px=16),
                        "fov_78_95_envelope_crop_pad12_px": expand_bbox_to_crop(core_env, pad_px=12) if core_env else None,
                        "plate_size_px_summary": {
                            "max_plate_width_px": round_f(max(vis_plate_widths), 2),
                            "max_plate_height_px": round_f(max(vis_plate_heights), 2),
                            "min_plate_width_px": round_f(min(vis_plate_widths), 2),
                            "min_plate_height_px": round_f(min(vis_plate_heights), 2),
                            "max_plate_minor_axis_px": round_f(max_plate_min_dim, 2),
                        },
                        "affected_face_px_summary": {
                            "corner_quad_max_dim_px": round_f(cq_max_all, 2),
                            "corner_quad_median_max_dim_px": round_f(cq_med_all, 2),
                            "bevel_ribbon_max_len_px": round_f(br_max_len_all, 2),
                            "bevel_ribbon_max_eff_thickness_px": float(f"{br_max_thick_all:.3e}") if br_max_thick_all > 0 else 0.0,
                            "witness_1703_size_px": [w17_res["width_px"], w17_res["height_px"]] if w17_res["visible_in_frustum"] else None,
                            "witness_1703_pinch_px": float(f"{w17_pinch_px:.3e}") if w17_pinch_px is not None else None,
                        },
                        "resolution_verdict": classify_resolution_tier(max_plate_min_dim, max_plate_max_dim, cq_max_all),
                        "occlusion_note": "Unoccluded geometric projection only; inspect actual rendered PNG and mark occluded plates/edges 'not visible / unresolved' (dorsal +Y plates sit on far side of rib spine relative to Y=2400/2500 cameras).",
                    }
                )

        views_out[vname] = {
            "source_line": cspec["source_line"],
            "eye_cm": cspec["eye_cm"],
            "look_at_cm": cspec["look_at_cm"],
            "yaw_deg": round_f(cam_nom["yaw_deg"], 4),
            "pitch_deg": round_f(cam_nom["pitch_deg"], 4),
            "nominal_hfov_deg": NOMINAL_HFOV_DEG,
            "nominal_vfov_deg": round_f(cam_nom["vfov_deg"], 4),
            "basis_ue_lh": {
                "forward": [round_f(x, 6) for x in cam_nom["forward"]],
                "right": [round_f(x, 6) for x in cam_nom["right"]],
                "up": [round_f(x, 6) for x in cam_nom["up"]],
            },
            "bays": bays_report,
        }

    # Rank QA crop candidates by best macro plate resolving power (largest minor axis px, then closest z)
    crop_candidates.sort(
        key=lambda c: (-c["plate_size_px_summary"]["max_plate_minor_axis_px"], c["z_min_m"], c["view"], c["bay_name"])
    )
    ranked_crops = []
    for idx, item in enumerate(crop_candidates, 1):
        entry = {"rank": idx}
        entry.update(item)
        ranked_crops.append(entry)

    return {"views": views_out, "ranked_qa_crops": ranked_crops}


# ---- CLI Output & Entry Point --------------------------------------------------------------------

def print_cli_summary(report: dict[str, Any]) -> None:
    print("Keel TornRib Suspect Plate Locator (Offline Geometric Aid — No Occlusion/Shading/UE Inference)")
    print(f"FBX: {report['inputs']['tornrib_fbx']['relative_path']} sha256={report['inputs']['tornrib_fbx']['sha256']}")
    print(
        f"Suspect scope: components 32..43 ({report['suspect_geometry']['suspect_plates_poly_count']} polys, "
        f"{report['suspect_geometry']['affected_flt_poly_count']} FLT_EPS / "
        f"{report['suspect_geometry']['affected_1e8_splitA_poly_count']} 1e-8 splitA / "
        f"{report['suspect_geometry']['uv_bowtie_poly_count']} bowties / "
        f"{report['suspect_geometry']['fold_both_poly_count']} 3D-folds; witness poly 1703 in comp 32)"
    )
    print(
        f"Nominal projection assumption: 1280x720, UE LH Z-up, HFOV={NOMINAL_HFOV_DEG:.1f} deg "
        f"(MaintainXFOV, VFOV=58.72 deg); sensitivity swept 78..106.26 deg."
    )
    print(f"Verification & controls: all_passed={report['verification']['all_passed']} ({len(report['verification']['checks'])} checks)")

    for vname in ("11_hero_breach", "22_hero_ribs"):
        v = report["analysis"]["views"][vname]
        print(f"\n=== View {vname} ({v['source_line']}) ===")
        for b in v["bays"]:
            u = b["plates_32_43_union_nominal"]
            af = b["affected_faces_nominal"]
            if u["bbox_px"] is None:
                rib_s = b["whole_rib_nominal"]["status"]
                rib_b = b["whole_rib_nominal"]["bbox_px"]
                print(f"  {b['bay_name']:8s}: plates 32-43 ABSENT ({u['status']}) | whole rib={rib_s} {rib_b}")
            else:
                w17 = af["witness_1703"]
                w17_txt = (
                    f"{w17['size_px'][0]:.2f}x{w17['size_px'][1]:.2f}px (pinch {w17['pinched_edge_px']:.2e}px)"
                    if w17["visible_in_frustum"]
                    else "OFFSCREEN"
                )
                print(
                    f"  {b['bay_name']:8s}: plates({u['visible_plate_count']:2d}/12, {u['status']}) "
                    f"bbox={u['bbox_px']} ({u['size_px'][0]:.1f}x{u['size_px'][1]:.1f}px) "
                    f"z={u['z_range_m'][0]:.1f}..{u['z_range_m'][1]:.1f}m | "
                    f"plate_px={u['individual_plate_width_px_range']}x{u['individual_plate_height_px_range']} | "
                    f"corner_quad_max={af['corner_quad_max_dim_px']:.2f}px | "
                    f"ribbon_thick_max={af['bevel_ribbon_max_eff_thickness_px']:.2e}px | w1703={w17_txt}"
                )

    print("\n=== Ranked Short QA Crop List (1280x720, Unoccluded Geometric Projection) ===")
    for c in report["analysis"]["ranked_qa_crops"]:
        print(
            f"  #{c['rank']} {c['view']:14s} {c['bay_name']:8s} z={c['z_min_m']:.1f}m "
            f"plates={c['visible_plate_count']:2d}/12 nom_crop={c['nominal_90_crop_pad16_px']} "
            f"fov78_95_crop={c['fov_78_95_envelope_crop_pad12_px']} "
            f"max_plate={c['plate_size_px_summary']['max_plate_width_px']:.1f}x{c['plate_size_px_summary']['max_plate_height_px']:.1f}px "
            f"corner_max={c['affected_face_px_summary']['corner_quad_max_dim_px']:.2f}px "
            f"[{c['resolution_verdict']}]"
        )


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description="Offline TornRib suspect plate locator for Keel views 22 and 11.")
    parser.add_argument("--repo-root", type=Path, default=Path("."), help="Path to Shieldbreak repo root.")
    parser.add_argument("--json-out", type=Path, default=None, help="Optional path to write deterministic JSON report.")
    parser.add_argument("--self-test-only", action="store_true", help="Run synthetic clipping/chirality/known-point self-tests only.")
    args = parser.parse_args(argv)

    if args.self_test_only:
        res = run_synthetic_and_known_point_tests()
        print(json.dumps(res, indent=2, sort_keys=False))
        return 0 if res["all_passed"] else 1

    repo_root = args.repo_root.resolve()
    fbx_path = repo_root / EXPECTED_TORNRIB_REL
    fbx_size, fbx_sha = sha256_file(fbx_path)
    if fbx_sha != EXPECTED_TORNRIB_SHA256:
        raise ValueError(f"TornRib FBX SHA256 mismatch: expected {EXPECTED_TORNRIB_SHA256}, got {fbx_sha}")

    fbx = extract_fbx_data(fbx_path.read_bytes())
    fbx_conv = derive_fbx_to_ue_conversion(fbx)
    repo_scene = parse_repo_transforms_and_cameras(repo_root)
    suspect = classify_suspect_plates(fbx)
    verification = run_synthetic_and_known_point_tests(fbx=fbx, repo_scene=repo_scene, fbx_conv=fbx_conv)
    if not verification["all_passed"]:
        raise RuntimeError(f"Verification checks failed: {json.dumps(verification, indent=2)}")

    analysis = analyze_views(fbx, repo_scene, suspect)

    source_hashes = {}
    for rel in (
        EXPECTED_ARENA_REL,
        EXPECTED_MAPSDATA_REL,
        EXPECTED_SELFTEST_REL,
        EXPECTED_SBKIT_REL,
        EXPECTED_IMPORT_REL,
        EXPECTED_BUILD_DEPTH_REL,
        EXPECTED_SHOTS_BAT_REL,
        EXPECTED_AUDIT_JSON_REL,
    ):
        p = repo_root / rel
        sz, h = sha256_file(p)
        source_hashes[rel] = {"size_bytes": sz, "sha256": h}

    report = {
        "schema_version": "keel_rib_profile_v1",
        "purpose": "Offline map-art inspection aid locating TornRib suspect plates (audit v2 components 32..43 and witness 1703) in existing 1280x720 Keel hero views 22_hero_ribs and 11_hero_breach.",
        "non_claims": [
            "Does NOT infer occlusion by TornRib spine/collars, TallColumns, CatwalkTruss, ceiling, or walls; QA must verify actual rendered PNG visibility and mark occluded regions 'not visible / unresolved'.",
            "Does NOT infer UE 5.8 MikkTSpace/tangent shading behavior, shading defects, UE root cause, visual quality, or FPS/performance.",
            "Does NOT assert exact live pixels: nominal HFOV=90.0 deg (MaintainXFOV at 1280x720) is derived from stock ACameraActor/UCameraComponent defaults and Art/blender/build_keel_breach_rib_bay.py:764, not runtime-measured; FOV sensitivity bounds (78..106.26 deg) are reported alongside nominal boxes.",
        ],
        "inputs": {
            "tornrib_fbx": {
                "relative_path": EXPECTED_TORNRIB_REL,
                "size_bytes": fbx_size,
                "sha256": fbx_sha,
                "fbx_version": fbx["fbx_version"],
                "vertices": len(fbx["verts"]),
                "polygons": len(fbx["polys"]),
            },
            "source_files": source_hashes,
        },
        "conventions": {
            "fbx_to_ue_conversion": fbx_conv,
            "camera_model": {
                "handedness": "UE left-handed Z-up (+X forward at Yaw=0, +Y right at Yaw=+90, +Z up; Right = WorldUp x_alg Forward)",
                "camera_source": "Source/Shieldbreak/Test/ShieldbreakSelfTest.cpp:4102-4105,4130,4148,4191-4200 (bare ACameraActor::StaticClass(), no SetFieldOfView or bConstrainAspectRatio override)",
                "resolution": repo_scene["resolution"],
                "nominal_hfov_deg": NOMINAL_HFOV_DEG,
                "nominal_vfov_deg": round_f(math.degrees(2.0 * math.atan(math.tan(math.radians(45.0)) * 720.0 / 1280.0)), 4),
                "fov_assumption_status": "assumed_from_stock_ue_and_blender_scene_not_runtime_verified",
                "fov_sensitivity_degs": [round_f(x, 4) for x in FOV_SENSITIVITY_DEGS],
                "near_clip_cm": NEAR_CLIP_CM,
                "far_clip_cm": FAR_CLIP_CM,
            },
        },
        "suspect_geometry": {
            "component_count_total": suspect["component_count_total"],
            "suspect_component_ids": suspect["suspect_component_ids"],
            "dorsal_component_ids": list(DORSAL_COMP_IDS),
            "belly_west_component_ids": list(BELLY_WEST_COMP_IDS),
            "belly_east_component_ids": list(BELLY_EAST_COMP_IDS),
            "suspect_plates_poly_count": suspect["suspect_plates_poly_count"],
            "affected_flt_poly_count": suspect["affected_flt_poly_count"],
            "affected_1e8_splitA_poly_count": suspect["affected_1e8_splitA_poly_count"],
            "uv_bowtie_poly_count": suspect["uv_bowtie_poly_count"],
            "fold_both_poly_count": suspect["fold_both_poly_count"],
            "corner_quad_poly_count": suspect["corner_quad_poly_count"],
            "bevel_ribbon_poly_count": suspect["bevel_ribbon_poly_count"],
            "witness_1703": suspect["witness_1703"],
        },
        "verification": verification,
        "analysis": analysis,
    }

    if args.json_out is not None:
        args.json_out.parent.mkdir(parents=True, exist_ok=True)
        args.json_out.write_text(json.dumps(report, indent=2) + "\n", encoding="utf-8")

    print_cli_summary(report)
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
