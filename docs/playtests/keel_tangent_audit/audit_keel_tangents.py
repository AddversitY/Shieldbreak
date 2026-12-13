#!/usr/bin/env python3
"""Offline FBX tangent/UV0 source audit and heuristic cutoff flagger for Keel shell meshes.

Zero third-party dependencies (Python 3 stdlib only), single-CPU, deterministic.
Inspects binary FBX 7400/7500 meshes directly without launching Unreal Engine or
Blender:
  - Parses an optionally supplied import-warnings.txt and deduplicates
    FBXImport primary lines vs LogInit summary echoes, keeping preset target
    expectations strictly separate from observations in the supplied log.
  - Verifies FBX channels (vertices, PolygonVertexIndex, UV0, normals, smoothing,
    materials, and absence/presence of tangent/binormal layers).
  - Measures geometry vs UV0 degeneracy, folded/bowtie quads, collinear n-gons,
    exact-zero vs nonzero UV determinants, and pre-cutoff solved surface
    derivatives (dP/du, dP/dv in cm/UV).
  - Applies explicit offline heuristic determinant cutoffs (|uv_det| <= 1e-8 and
    |f32(uv_det)| <= FLT_EPSILON) that force simulated zero tangents/bi-normals
    when triggered. These heuristic cutoff flags are NOT proof of MikkTSpace or
    Unreal Engine 5.8 C++ runtime behavior or visible shading damage.
  - Runs 4 end-to-end synthetic binary FBX 7400 controls plus a TornRib face
    1703 (corners 6572..6575, split (0,2,3)) regression witness across both quad
    diagonals.
"""

from __future__ import annotations

import argparse
import hashlib
import json
import math
import os
import re
import struct
import subprocess
import sys
import zlib
from collections import Counter, defaultdict
from pathlib import Path
from typing import Any

SCHEMA_VERSION = 2
UE_SMALL_NUMBER = 1e-8
FLT_EPSILON = 1.1920929e-7
UE_TANGENT_TOL = 1e-4

# Preset target manifest from Keel c91559e QA run #63 (20261212-054414-500827).
# Fields: (short_label, ue_asset_name, repo_relative_fbx_path, preset_expected_warned_in_ue_log)
# Note: preset_expected_warned_in_ue_log is a static preset label ONLY; live log
# observations are recorded separately when --warnings-log is supplied.
DEFAULT_TARGETS = [
    ("TornRib", "SM_SB_Kit_KeelShell_TornRib", "Art/Export/MapKit/SM_SB_Kit_KeelShell_TornRib.fbx", True),
    ("WallBayVent", "SM_SB_Kit_KeelShell_WallBayVent", "Art/Export/MapKit/SM_SB_Kit_KeelShell_WallBayVent.fbx", True),
    ("WallBayWindow", "SM_SB_Kit_KeelShell_WallBayWindow", "Art/Export/MapKit/SM_SB_Kit_KeelShell_WallBayWindow.fbx", True),
    ("CatwalkTruss", "SM_SB_Kit_KeelShell_CatwalkTruss", "Art/Export/MapKit/SM_SB_Kit_KeelShell_CatwalkTruss.fbx", False),
]

SCHEMA_V2_CHANGES = [
    "Bumped schema_version 1 -> 2 for t_38c9af52 erratum.",
    "Replaced audit_status 'direct_offline_repro' with 'offline_cutoff_risk' (nonzero UV determinants flagged only by imposed 1e-8/FLT_EPSILON cutoffs) and 'offline_exact_zero_uv_det' (exact zero UV determinant or exact zero raw derivative).",
    "Renamed 'no_offline_1e4_repro_structural_uv_risk' -> 'no_offline_cutoff_repro_structural_uv_risk' and traceable_face classification accordingly.",
    "Split per-asset 'warned_in_ue_import_log' into 'preset_expected_warned_in_ue_import_log' (static DEFAULT_TARGETS preset) vs 'observed_in_supplied_warnings_log', 'observed_warning_kinds_in_supplied_log', and 'preset_matches_supplied_warnings_log' (derived strictly from --warnings-log, or null when omitted).",
    "Renamed tangent_evaluation cutoff counters from 'ue_formula_*'/'mikkt_cut_*' to explicit heuristic labels ('heuristic_1e8_cutoff_forced_zero_*' and 'heuristic_flt_eps_cutoff_forced_zero_*') and added exact-zero vs nonzero determinant counts plus pre-cutoff solved derivative lengths (cm/UV).",
    "Added per-triangle pre-cutoff derivative measurements on traceable_face.quad_splits (both diagonals) and added TornRib face 1703 (corners 6572..6575) regression witness in both --self-test-only and full audit reports.",
]


# ---------------------------------------------------------------------------
# Vector & float32 helpers
# ---------------------------------------------------------------------------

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


def v_unit(a: tuple[float, float, float]) -> tuple[float, float, float]:
    l = v_norm(a)
    if l <= 1e-20:
        return (0.0, 0.0, 0.0)
    return (a[0] / l, a[1] / l, a[2] / l)


def cross2(a: tuple[float, float], b: tuple[float, float], c: tuple[float, float]) -> float:
    return (b[0] - a[0]) * (c[1] - a[1]) - (b[1] - a[1]) * (c[0] - a[0])


def uv_det_2d(u0: tuple[float, float], u1: tuple[float, float], u2: tuple[float, float]) -> float:
    return (u1[0] - u0[0]) * (u2[1] - u0[1]) - (u2[0] - u0[0]) * (u1[1] - u0[1])


def uv_det_f32(u0: tuple[float, float], u1: tuple[float, float], u2: tuple[float, float]) -> float:
    du1 = f32(f32(u1[0]) - f32(u0[0]))
    dv1 = f32(f32(u1[1]) - f32(u0[1]))
    du2 = f32(f32(u2[0]) - f32(u0[0]))
    dv2 = f32(f32(u2[1]) - f32(u0[1]))
    return f32(f32(du1 * dv2) - f32(du2 * dv1))


def quad_2d_class(pts: list[tuple[float, float]]) -> str:
    signs = [cross2(pts[(i - 1) % 4], pts[i], pts[(i + 1) % 4]) for i in range(4)]
    pos = sum(1 for s in signs if s > 1e-12)
    neg = sum(1 for s in signs if s < -1e-12)
    if pos == 4 or neg == 4:
        return "convex"
    if (pos == 3 and neg == 1) or (neg == 3 and pos == 1):
        return "concave"
    if pos == 2 and neg == 2:
        return "bowtie"
    return "degenerate"


# ---------------------------------------------------------------------------
# Binary FBX 7400/7500 reader (and minimal 7400 writer for synthetic controls)
# ---------------------------------------------------------------------------

def parse_fbx_bytes(data: bytes) -> tuple[int, list[tuple[str, list[Any], list[Any]]]]:
    if data[:20] != b"Kaydara FBX Binary  ":
        raise ValueError("Not a binary FBX file (missing Kaydara magic header)")
    version = struct.unpack_from("<I", data, 23)[0]
    is_64 = version >= 7500
    sentinel_len = 25 if is_64 else 13
    pos = 27

    def read_prop() -> Any:
        nonlocal pos
        t = chr(data[pos])
        pos += 1
        if t == "Y":
            v = struct.unpack_from("<h", data, pos)[0]; pos += 2; return v
        if t == "C":
            v = bool(data[pos]); pos += 1; return v
        if t == "I":
            v = struct.unpack_from("<i", data, pos)[0]; pos += 4; return v
        if t == "F":
            v = struct.unpack_from("<f", data, pos)[0]; pos += 4; return v
        if t == "D":
            v = struct.unpack_from("<d", data, pos)[0]; pos += 8; return v
        if t == "L":
            v = struct.unpack_from("<q", data, pos)[0]; pos += 8; return v
        if t in ("f", "d", "l", "i", "b"):
            arr_len, enc, comp_len = struct.unpack_from("<III", data, pos)
            pos += 12
            raw = data[pos : pos + comp_len]
            pos += comp_len
            if enc == 1:
                raw = zlib.decompress(raw)
            fmt_map = {"f": "f", "d": "d", "l": "q", "i": "i", "b": "B"}
            return list(struct.unpack(f"<{arr_len}{fmt_map[t]}", raw))
        if t in ("S", "R"):
            slen = struct.unpack_from("<I", data, pos)[0]
            pos += 4
            raw = data[pos : pos + slen]
            pos += slen
            return raw.decode("utf-8", errors="replace") if t == "S" else raw
        raise ValueError(f"Unsupported FBX property type: {t!r}")

    def read_node() -> tuple[str, list[Any], list[Any]] | None:
        nonlocal pos
        if pos + sentinel_len > len(data):
            return None
        if is_64:
            end_off, num_props, prop_len = struct.unpack_from("<QQQ", data, pos)
            pos += 24
        else:
            end_off, num_props, prop_len = struct.unpack_from("<III", data, pos)
            pos += 12
        name_len = data[pos]
        pos += 1
        name = data[pos : pos + name_len].decode("utf-8", errors="replace")
        pos += name_len
        if end_off == 0 and num_props == 0 and prop_len == 0 and name_len == 0:
            return None
        props = [read_prop() for _ in range(num_props)]
        children: list[Any] = []
        while pos < end_off:
            if end_off - pos == sentinel_len and data[pos:end_off] == b"\x00" * sentinel_len:
                pos = end_off
                break
            ch = read_node()
            if ch is None:
                break
            children.append(ch)
        pos = end_off
        return (name, props, children)

    nodes: list[tuple[str, list[Any], list[Any]]] = []
    while pos < len(data):
        node = read_node()
        if node is None:
            break
        nodes.append(node)
    return version, nodes


def _pack_fbx_prop(ptype: str, value: Any) -> bytes:
    if ptype == "S":
        raw = value.encode("utf-8")
        return b"S" + struct.pack("<I", len(raw)) + raw
    if ptype == "I":
        return b"I" + struct.pack("<i", int(value))
    if ptype == "L":
        return b"L" + struct.pack("<q", int(value))
    if ptype == "D":
        return b"D" + struct.pack("<d", float(value))
    if ptype in ("d", "i"):
        raw = struct.pack(f"<{len(value)}{ptype}", *value)
        return ptype.encode("ascii") + struct.pack("<III", len(value), 0, len(raw)) + raw
    raise ValueError(f"Unsupported pack type {ptype}")


def _pack_fbx_node(name: str, props: list[tuple[str, Any]], children: list[Any], start_offset: int) -> bytes:
    name_b = name.encode("utf-8")
    prop_bytes = b"".join(_pack_fbx_prop(t, v) for t, v in props)
    header_len = 13 + len(name_b)
    cur = start_offset + header_len + len(prop_bytes)
    child_chunks = []
    for ch_name, ch_props, ch_children in children:
        cb = _pack_fbx_node(ch_name, ch_props, ch_children, cur)
        child_chunks.append(cb)
        cur += len(cb)
    if children:
        child_chunks.append(b"\x00" * 13)
        cur += 13
    header = struct.pack("<IIIB", cur, len(props), len(prop_bytes), len(name_b)) + name_b
    return header + prop_bytes + b"".join(child_chunks)


def build_synthetic_fbx7400(
    name: str,
    verts: list[tuple[float, float, float]],
    polys: list[list[int]],
    uvs: list[tuple[float, float]],
    uv_indices: list[int],
    normals: list[tuple[float, float, float]],
    normal_indices: list[int],
    smoothing: list[int] | None = None,
) -> bytes:
    """Build a valid binary FBX 7400 buffer for end-to-end synthetic control tests."""
    pvi: list[int] = []
    for p in polys:
        for vi in p[:-1]:
            pvi.append(vi)
        pvi.append(~p[-1])
    flat_v = [c for v in verts for c in v]
    flat_uv = [c for u in uvs for c in u]
    flat_n = [c for n in normals for c in n]
    sm = smoothing if smoothing is not None else [0] * len(polys)

    geom_children = [
        ("Vertices", [("d", flat_v)], []),
        ("PolygonVertexIndex", [("i", pvi)], []),
        ("LayerElementNormal", [("I", 0)], [
            ("MappingInformationType", [("S", "ByPolygonVertex")], []),
            ("ReferenceInformationType", [("S", "IndexToDirect")], []),
            ("Normals", [("d", flat_n)], []),
            ("NormalsIndex", [("i", normal_indices)], []),
        ]),
        ("LayerElementUV", [("I", 0)], [
            ("Name", [("S", "UVMap")], []),
            ("MappingInformationType", [("S", "ByPolygonVertex")], []),
            ("ReferenceInformationType", [("S", "IndexToDirect")], []),
            ("UV", [("d", flat_uv)], []),
            ("UVIndex", [("i", uv_indices)], []),
        ]),
        ("LayerElementSmoothing", [("I", 0)], [
            ("MappingInformationType", [("S", "ByPolygon")], []),
            ("ReferenceInformationType", [("S", "Direct")], []),
            ("Smoothing", [("i", sm)], []),
        ]),
    ]
    top_nodes = [
        ("FBXHeaderExtension", [], [
            ("Creator", [("S", "Synthetic FBX 7400 Control Generator")], []),
        ]),
        ("Objects", [], [
            ("Geometry", [("L", 1001), ("S", f"{name}\x00\x01Geometry"), ("S", "Mesh")], geom_children),
            ("Model", [("L", 1002), ("S", f"{name}\x00\x01Model"), ("S", "Mesh")], []),
        ]),
    ]
    header = b"Kaydara FBX Binary  \x00\x1a\x00" + struct.pack("<I", 7400)
    chunks = [header]
    cur = len(header)
    for n_name, n_props, n_children in top_nodes:
        nb = _pack_fbx_node(n_name, n_props, n_children, cur)
        chunks.append(nb)
        cur += len(nb)
    chunks.append(b"\x00" * 13)
    return b"".join(chunks)


def find_child(nodes: list[Any], name: str) -> tuple[str, list[Any], list[Any]] | None:
    for n in nodes:
        if n[0] == name:
            return n
    return None


def find_children(nodes: list[Any], name: str) -> list[tuple[str, list[Any], list[Any]]]:
    return [n for n in nodes if n[0] == name]


# ---------------------------------------------------------------------------
# Mesh extraction & triangulation
# ---------------------------------------------------------------------------

def extract_fbx_mesh(data: bytes) -> dict[str, Any]:
    version, nodes = parse_fbx_bytes(data)
    creator = ""
    hdr = find_child(nodes, "FBXHeaderExtension")
    if hdr:
        cn = find_child(hdr[2], "Creator")
        if cn and cn[1]:
            creator = str(cn[1][0])

    objs = find_child(nodes, "Objects")
    if objs is None:
        raise ValueError("FBX missing Objects node")
    geoms = find_children(objs[2], "Geometry")
    if not geoms:
        raise ValueError("FBX missing Geometry node")
    geom = geoms[0]
    gchildren = geom[2]

    verts_raw = find_child(gchildren, "Vertices")[1][0]
    verts = [(verts_raw[i], verts_raw[i + 1], verts_raw[i + 2]) for i in range(0, len(verts_raw), 3)]

    pvi = find_child(gchildren, "PolygonVertexIndex")[1][0]
    polys: list[list[int]] = []
    cur: list[int] = []
    for idx in pvi:
        if idx < 0:
            cur.append(~idx)
            polys.append(cur)
            cur = []
        else:
            cur.append(idx)

    # Model transforms
    model_transforms: list[dict[str, Any]] = []
    for m in find_children(objs[2], "Model"):
        p70 = find_child(m[2], "Properties70")
        tinfo: dict[str, Any] = {"name": str(m[1][1]).split("\x00")[0] if len(m[1]) > 1 else ""}
        if p70:
            for p in find_children(p70[2], "P"):
                if p[1] and p[1][0] in ("Lcl Translation", "Lcl Rotation", "Lcl Scaling"):
                    tinfo[str(p[1][0])] = [round(float(x), 6) for x in p[1][4:7]]
        model_transforms.append(tinfo)

    # Layer elements
    uv_nodes = find_children(gchildren, "LayerElementUV")
    n_nodes = find_children(gchildren, "LayerElementNormal")
    tan_nodes = find_children(gchildren, "LayerElementTangent")
    bin_nodes = find_children(gchildren, "LayerElementBinormal")
    sm_nodes = find_children(gchildren, "LayerElementSmoothing")
    mat_nodes = find_children(gchildren, "LayerElementMaterial")

    if not uv_nodes:
        raise ValueError("FBX missing LayerElementUV")
    uv_node = uv_nodes[0]
    uv_name_n = find_child(uv_node[2], "Name")
    uv_name = str(uv_name_n[1][0]) if (uv_name_n and uv_name_n[1]) else ""
    uv_map_type = str(find_child(uv_node[2], "MappingInformationType")[1][0])
    uv_ref_type = str(find_child(uv_node[2], "ReferenceInformationType")[1][0])
    uvs_raw = find_child(uv_node[2], "UV")[1][0]
    uvs = [(uvs_raw[i], uvs_raw[i + 1]) for i in range(0, len(uvs_raw), 2)]
    uv_idx_node = find_child(uv_node[2], "UVIndex")
    uv_indices = uv_idx_node[1][0] if uv_idx_node else list(range(len(uvs)))

    n_map_type = ""
    n_ref_type = ""
    normals: list[tuple[float, float, float]] = []
    normal_indices: list[int] = []
    if n_nodes:
        n_node = n_nodes[0]
        n_map_type = str(find_child(n_node[2], "MappingInformationType")[1][0])
        n_ref_type = str(find_child(n_node[2], "ReferenceInformationType")[1][0])
        ns_raw = find_child(n_node[2], "Normals")[1][0]
        normals = [(ns_raw[i], ns_raw[i + 1], ns_raw[i + 2]) for i in range(0, len(ns_raw), 3)]
        n_idx_node = find_child(n_node[2], "NormalsIndex")
        normal_indices = n_idx_node[1][0] if n_idx_node else list(range(len(normals)))

    smoothing = [0] * len(polys)
    if sm_nodes:
        sm_arr = find_child(sm_nodes[0][2], "Smoothing")
        if sm_arr:
            smoothing = list(sm_arr[1][0])

    materials = [0] * len(polys)
    if mat_nodes:
        m_arr = find_child(mat_nodes[0][2], "Materials")
        if m_arr:
            materials = list(m_arr[1][0])

    mat_names = [
        str(m[1][1]).split("\x00")[0]
        for m in find_children(objs[2], "Material")
        if len(m[1]) > 1
    ]

    return {
        "fbx_version": version,
        "creator": creator,
        "model_transforms": model_transforms,
        "verts": verts,
        "polys": polys,
        "uv_channel_count": len(uv_nodes),
        "uv0_name": uv_name,
        "uv0_mapping": uv_map_type,
        "uv0_reference": uv_ref_type,
        "uvs": uvs,
        "uv_indices": uv_indices,
        "normal_channel_count": len(n_nodes),
        "normal_mapping": n_map_type,
        "normal_reference": n_ref_type,
        "normals": normals,
        "normal_indices": normal_indices,
        "tangent_channel_count": len(tan_nodes),
        "binormal_channel_count": len(bin_nodes),
        "smoothing": smoothing,
        "materials": materials,
        "material_names": mat_names,
    }


def ear_clip_ngon(
    corners: list[tuple[int, int, int, int]],
    verts: list[tuple[float, float, float]],
) -> list[tuple[tuple[int, int, int, int], tuple[int, int, int, int], tuple[int, int, int, int]]]:
    """Collinear-safe planar ear-clipping for n-gons (len >= 5)."""
    n = len(corners)
    nx = ny = nz = 0.0
    for i in range(n):
        p0 = verts[corners[i][0]]
        p1 = verts[corners[(i + 1) % n][0]]
        nx += (p0[1] - p1[1]) * (p0[2] + p1[2])
        ny += (p0[2] - p1[2]) * (p0[0] + p1[0])
        nz += (p0[0] - p1[0]) * (p0[1] + p1[1])
    an = (abs(nx), abs(ny), abs(nz))
    drop = an.index(max(an))
    sign = 1.0 if [nx, ny, nz][drop] >= 0.0 else -1.0

    def proj(v: tuple[float, float, float]) -> tuple[float, float]:
        if drop == 0:
            return (v[1], v[2])
        if drop == 1:
            return (v[2], v[0])
        return (v[0], v[1])

    def c2(a: tuple[float, float], b: tuple[float, float], c: tuple[float, float]) -> float:
        return cross2(a, b, c) * sign

    def poly_signed_area2(idxs: list[int]) -> float:
        m = len(idxs)
        s = 0.0
        for ii in range(m):
            pa = pts[idxs[ii]]
            pb = pts[idxs[(ii + 1) % m]]
            s += pa[0] * pb[1] - pb[0] * pa[1]
        return s * sign

    pts = [proj(verts[c[0]]) for c in corners]
    rem = list(range(n))
    tris = []
    guard = 0
    while len(rem) > 3 and guard < n * n:
        guard += 1
        best_choice: tuple[float, int, int, int, int] | None = None
        for i in range(len(rem)):
            im = rem[(i - 1) % len(rem)]
            ic = rem[i]
            ip = rem[(i + 1) % len(rem)]
            area2 = c2(pts[im], pts[ic], pts[ip])
            if area2 <= 1e-8:
                continue
            rem_next = rem[:i] + rem[i + 1 :]
            if poly_signed_area2(rem_next) <= 1e-4:
                continue
            inside = False
            for j in rem:
                if j in (im, ic, ip):
                    continue
                if (
                    c2(pts[im], pts[ic], pts[j]) >= -1e-9
                    and c2(pts[ic], pts[ip], pts[j]) >= -1e-9
                    and c2(pts[ip], pts[im], pts[j]) >= -1e-9
                ):
                    inside = True
                    break
            if not inside:
                # Shape quality: 2*area / sum_of_squared_edges (strongly avoids collinear slivers)
                pa, pb, pc = pts[im], pts[ic], pts[ip]
                perim2 = (
                    (pb[0] - pa[0]) ** 2 + (pb[1] - pa[1]) ** 2
                    + (pc[0] - pb[0]) ** 2 + (pc[1] - pb[1]) ** 2
                    + (pa[0] - pc[0]) ** 2 + (pa[1] - pc[1]) ** 2
                )
                quality = area2 / max(perim2, 1e-20)
                if best_choice is None or quality > best_choice[0]:
                    best_choice = (quality, i, im, ic, ip)
        if best_choice is not None:
            _, i, im, ic, ip = best_choice
            tris.append((corners[im], corners[ic], corners[ip]))
            rem.pop(i)
        else:
            for i in range(1, len(rem) - 1):
                tris.append((corners[rem[0]], corners[rem[i]], corners[rem[i + 1]]))
            rem = []
            break
    if len(rem) == 3:
        tris.append((corners[rem[0]], corners[rem[1]], corners[rem[2]]))
    return tris


def compute_components(polys: list[list[int]]) -> tuple[list[int], dict[int, int], int, int]:
    """Return (poly_comp_id, comp_sizes, boundary_edges, nonmanifold_edges)."""
    edge_polys: dict[tuple[int, int], list[int]] = defaultdict(list)
    for pi, p in enumerate(polys):
        k = len(p)
        for i in range(k):
            a, b = p[i], p[(i + 1) % k]
            edge_polys[(a, b) if a < b else (b, a)].append(pi)

    boundary = sum(1 for ps in edge_polys.values() if len(ps) == 1)
    nonmanifold = sum(1 for ps in edge_polys.values() if len(ps) > 2)

    adj: list[list[int]] = [[] for _ in range(len(polys))]
    for ps in edge_polys.values():
        if len(ps) >= 2:
            for i in range(len(ps)):
                for j in range(i + 1, len(ps)):
                    adj[ps[i]].append(ps[j])
                    adj[ps[j]].append(ps[i])

    poly_comp = [-1] * len(polys)
    comp_sizes: dict[int, int] = {}
    cid = 0
    for pi in range(len(polys)):
        if poly_comp[pi] != -1:
            continue
        stack = [pi]
        poly_comp[pi] = cid
        cnt = 0
        while stack:
            cur = stack.pop()
            cnt += 1
            for nb in adj[cur]:
                if poly_comp[nb] == -1:
                    poly_comp[nb] = cid
                    stack.append(nb)
        comp_sizes[cid] = cnt
        cid += 1
    return poly_comp, comp_sizes, boundary, nonmanifold


# ---------------------------------------------------------------------------
# Core mesh auditor
# ---------------------------------------------------------------------------

def eval_triangle_derivatives(
    p0: tuple[float, float, float],
    p1: tuple[float, float, float],
    p2: tuple[float, float, float],
    u0: tuple[float, float],
    u1: tuple[float, float],
    u2: tuple[float, float],
) -> dict[str, Any]:
    """Measure pre-cutoff triangle area, UV0 determinant (f64/f32), and solved derivatives dP/du, dP/dv."""
    e1, e2 = v_sub(p1, p0), v_sub(p2, p0)
    n = v_cross(e1, e2)
    area = 0.5 * v_norm(n)
    det64 = uv_det_2d(u0, u1, u2)
    det32 = uv_det_f32(u0, u1, u2)
    du1, dv1 = u1[0] - u0[0], u1[1] - u0[1]
    du2, dv2 = u2[0] - u0[0], u2[1] - u0[1]
    raw_tx = (
        e1[0] * dv2 - e2[0] * dv1,
        e1[1] * dv2 - e2[1] * dv1,
        e1[2] * dv2 - e2[2] * dv1,
    )
    raw_ty = (
        e2[0] * du1 - e1[0] * du2,
        e2[1] * du1 - e1[1] * du2,
        e2[2] * du1 - e1[2] * du2,
    )
    raw_tx_norm = v_norm(raw_tx)
    raw_ty_norm = v_norm(raw_ty)
    exact_zero_f64 = det64 == 0.0
    exact_zero_f32 = det32 == 0.0
    if not exact_zero_f64:
        inv_det = 1.0 / det64
        solved_du_len: float | None = raw_tx_norm * abs(inv_det)
        solved_dv_len: float | None = raw_ty_norm * abs(inv_det)
    else:
        solved_du_len = None
        solved_dv_len = None
    return {
        "area_cm2": area,
        "det64": det64,
        "det32": det32,
        "abs_det64": abs(det64),
        "abs_det32": abs(det32),
        "exact_zero_det_f64": exact_zero_f64,
        "exact_zero_det_f32": exact_zero_f32,
        "raw_tx": raw_tx,
        "raw_ty": raw_ty,
        "raw_tx_norm": raw_tx_norm,
        "raw_ty_norm": raw_ty_norm,
        "solved_dP_du_len_cm_per_uv": solved_du_len,
        "solved_dP_dv_len_cm_per_uv": solved_dv_len,
        "solved_derivatives_nonzero_before_cutoff": (
            (not exact_zero_f64)
            and (solved_du_len is not None and solved_du_len > 0.0)
            and (solved_dv_len is not None and solved_dv_len > 0.0)
        ),
        "flagged_by_1e8_cutoff": abs(det64) <= UE_SMALL_NUMBER,
        "flagged_by_flt_eps_cutoff": abs(det32) <= FLT_EPSILON,
    }


def audit_mesh(
    mesh: dict[str, Any],
    label: str,
    preset_expected_warned: bool | None = None,
    observed_warned_in_log: bool | None = None,
    observed_warning_kinds: list[str] | None = None,
) -> dict[str, Any]:
    verts = mesh["verts"]
    polys = mesh["polys"]
    uvs = mesh["uvs"]
    uv_indices = mesh["uv_indices"]
    normals = mesh["normals"]
    normal_indices = mesh["normal_indices"]
    smoothing = mesh["smoothing"]
    materials = mesh["materials"]
    mat_names = mesh["material_names"]

    n_corners = sum(len(p) for p in polys)
    val_hist = Counter(len(p) for p in polys)
    n_tris = sum(len(p) - 2 for p in polys)

    # 1. Finiteness & index bounds
    non_finite_verts = sum(1 for v in verts if not all(math.isfinite(c) for c in v))
    non_finite_uvs = sum(1 for u in uvs if not all(math.isfinite(c) for c in u))
    non_finite_normals = sum(1 for n in normals if not all(math.isfinite(c) for c in n))

    bad_vert_indices = sum(1 for p in polys for vi in p if vi < 0 or vi >= len(verts))
    bad_uv_indices = (
        0
        if len(uv_indices) == n_corners and all(0 <= i < len(uvs) for i in uv_indices)
        else sum(1 for i in uv_indices if i < 0 or i >= len(uvs)) + abs(len(uv_indices) - n_corners)
    )
    bad_normal_indices = (
        0
        if (not normals or (len(normal_indices) == n_corners and all(0 <= i < len(normals) for i in normal_indices)))
        else sum(1 for i in normal_indices if i < 0 or i >= len(normals)) + abs(len(normal_indices) - n_corners)
    )

    normal_lengths = [v_norm(n) for n in normals if all(math.isfinite(c) for c in n)]
    near_zero_stored_normals = sum(1 for l in normal_lengths if l < UE_TANGENT_TOL)
    min_stored_normal_len = min(normal_lengths) if normal_lengths else 0.0
    max_stored_normal_len = max(normal_lengths) if normal_lengths else 0.0

    poly_comp, comp_sizes, boundary_edges, nonmanifold_edges = compute_components(polys)

    # Build per-polygon corner tuples: (vert_idx, uv_idx, norm_idx, corner_idx)
    poly_corners: list[list[tuple[int, int, int, int]]] = []
    off = 0
    for p in polys:
        cs = []
        for k, vi in enumerate(p):
            cidx = off + k
            uvi = uv_indices[cidx] if cidx < len(uv_indices) else -1
            ni = normal_indices[cidx] if cidx < len(normal_indices) else -1
            cs.append((vi, uvi, ni, cidx))
        poly_corners.append(cs)
        off += len(p)

    # 2. Edge & quad/ngon structural diagnostics
    min_edge_cm = float("inf")
    min_uv_edge = float("inf")
    edges_lt_1e3 = 0
    uv_edges_lt_1e6 = 0
    dup_vert_polys = 0

    quad_uv_classes: Counter[str] = Counter()
    quad_p3_classes: Counter[str] = Counter()
    folded_quads_splitA: list[tuple[int, float, float]] = []
    folded_quads_both: list[tuple[int, float, float]] = []
    uv_bowtie_quads: list[dict[str, Any]] = []
    min_quad_normal_cos = 1.0

    collinear_ngons: list[dict[str, Any]] = []
    naive_fan_zero_area_tris = 0
    naive_fan_zero_det_tris = 0

    for pi, cs in enumerate(poly_corners):
        k = len(cs)
        p_verts = [c[0] for c in cs]
        if len(set(p_verts)) < k:
            dup_vert_polys += 1
        for i in range(k):
            v0, v1 = verts[cs[i][0]], verts[cs[(i + 1) % k][0]]
            if all(math.isfinite(x) for x in (*v0, *v1)):
                d = v_norm(v_sub(v1, v0))
                if d < min_edge_cm:
                    min_edge_cm = d
                if d < 1e-3:
                    edges_lt_1e3 += 1
            if 0 <= cs[i][1] < len(uvs) and 0 <= cs[(i + 1) % k][1] < len(uvs):
                u0, u1 = uvs[cs[i][1]], uvs[cs[(i + 1) % k][1]]
                if all(math.isfinite(x) for x in (*u0, *u1)):
                    ud = math.hypot(u1[0] - u0[0], u1[1] - u0[1])
                    if ud < min_uv_edge:
                        min_uv_edge = ud
                    if ud < 1e-6:
                        uv_edges_lt_1e6 += 1

        if k == 4 and all(0 <= c[1] < len(uvs) for c in cs):
            p0, p1, p2, p3 = (verts[c[0]] for c in cs)
            u0, u1, u2, u3 = (uvs[c[1]] for c in cs)
            if all(math.isfinite(x) for pt in (p0, p1, p2, p3) for x in pt) and all(
                math.isfinite(x) for u in (u0, u1, u2, u3) for x in u
            ):
                uc = quad_2d_class([u0, u1, u2, u3])
                quad_uv_classes[uc] += 1

                # Newell plane 2D classification
                pts4 = (p0, p1, p2, p3)
                nx = sum((pts4[i][1] - pts4[(i + 1) % 4][1]) * (pts4[i][2] + pts4[(i + 1) % 4][2]) for i in range(4))
                ny = sum((pts4[i][2] - pts4[(i + 1) % 4][2]) * (pts4[i][0] + pts4[(i + 1) % 4][0]) for i in range(4))
                nz = sum((pts4[i][0] - pts4[(i + 1) % 4][0]) * (pts4[i][1] + pts4[(i + 1) % 4][1]) for i in range(4))
                nl = math.sqrt(nx * nx + ny * ny + nz * nz)
                if nl < 1e-12:
                    quad_p3_classes["degenerate"] += 1
                else:
                    nn = (nx / nl, ny / nl, nz / nl)
                    up = (1.0, 0.0, 0.0) if abs(nn[0]) < 0.9 else (0.0, 1.0, 0.0)
                    ax = v_unit(v_cross(up, nn))
                    ay = v_cross(nn, ax)
                    p2d = [(v_dot(pt, ax), v_dot(pt, ay)) for pt in pts4]
                    quad_p3_classes[quad_2d_class(p2d)] += 1

                # Diagonals A (0-2) and B (1-3)
                n1A, n2A = v_cross(v_sub(p1, p0), v_sub(p2, p0)), v_cross(v_sub(p2, p0), v_sub(p3, p0))
                n1B, n2B = v_cross(v_sub(p2, p1), v_sub(p3, p1)), v_cross(v_sub(p3, p1), v_sub(p0, p1))
                l1A, l2A = v_norm(n1A), v_norm(n2A)
                l1B, l2B = v_norm(n1B), v_norm(n2B)
                cosA = v_dot(n1A, n2A) / (l1A * l2A) if (l1A > 1e-20 and l2A > 1e-20) else 0.0
                cosB = v_dot(n1B, n2B) / (l1B * l2B) if (l1B > 1e-20 and l2B > 1e-20) else 0.0
                min_quad_normal_cos = min(min_quad_normal_cos, cosA, cosB)
                if cosA < 0.0:
                    folded_quads_splitA.append((pi, cosA, cosB))
                if cosA < 0.0 and cosB < 0.0:
                    folded_quads_both.append((pi, cosA, cosB))

                d1A, d2A = uv_det_2d(u0, u1, u2), uv_det_2d(u0, u2, u3)
                d1B, d2B = uv_det_2d(u1, u2, u3), uv_det_2d(u1, u3, u0)
                if d1A * d2A <= 0.0 and d1B * d2B <= 0.0:
                    uv_bowtie_quads.append({
                        "poly_index": pi,
                        "comp_id": poly_comp[pi],
                        "cos_splitA": cosA,
                        "cos_splitB": cosB,
                        "det_splitA": [d1A, d2A],
                        "det_splitB": [d1B, d2B],
                        "min_abs_det_best_split": max(min(abs(d1A), abs(d2A)), min(abs(d1B), abs(d2B))),
                    })
        elif k > 4:
            col_idxs = []
            for i in range(k):
                pa, pb, pc = verts[cs[(i - 1) % k][0]], verts[cs[i][0]], verts[cs[(i + 1) % k][0]]
                v1, v2 = v_unit(v_sub(pb, pa)), v_unit(v_sub(pc, pb))
                if v_norm(v_cross(v1, v2)) < 1e-4:
                    col_idxs.append(i)
            if col_idxs:
                collinear_ngons.append({
                    "poly_index": pi,
                    "valence": k,
                    "comp_id": poly_comp[pi],
                    "collinear_corner_positions": col_idxs,
                })
            # Measure naive fan sensitivity separately from clean ear-clipping
            for i in range(1, k - 1):
                c0, c1, c2 = cs[0], cs[i], cs[i + 1]
                a = 0.5 * v_norm(v_cross(v_sub(verts[c1[0]], verts[c0[0]]), v_sub(verts[c2[0]], verts[c0[0]])))
                d = uv_det_2d(uvs[c0[1]], uvs[c1[1]], uvs[c2[1]])
                if a < 1e-6:
                    naive_fan_zero_area_tris += 1
                if abs(d) < UE_SMALL_NUMBER:
                    naive_fan_zero_det_tris += 1

    # 3. Triangulate & separate measured pre-cutoff derivatives from heuristic determinant cutoffs
    split_reports: dict[str, dict[str, Any]] = {}
    worst_cutoff_flag: dict[str, Any] | None = None
    worst_exact_zero: dict[str, Any] | None = None
    worst_tb_grazing: dict[str, Any] | None = None

    for mode in ("splitA", "splitB", "shortest_diag"):
        tris: list[tuple[int, tuple[int, int, int, int], tuple[int, int, int, int], tuple[int, int, int, int]]] = []
        for pi, cs in enumerate(poly_corners):
            k = len(cs)
            if k == 3:
                tris.append((pi, cs[0], cs[1], cs[2]))
            elif k == 4:
                if mode == "splitA":
                    use_a = True
                elif mode == "splitB":
                    use_a = False
                else:
                    d02 = v_norm(v_sub(verts[cs[2][0]], verts[cs[0][0]]))
                    d13 = v_norm(v_sub(verts[cs[3][0]], verts[cs[1][0]]))
                    use_a = d02 <= d13
                if use_a:
                    tris.append((pi, cs[0], cs[1], cs[2]))
                    tris.append((pi, cs[0], cs[2], cs[3]))
                else:
                    tris.append((pi, cs[1], cs[2], cs[3]))
                    tris.append((pi, cs[1], cs[3], cs[0]))
            else:
                for t0, t1, t2 in ear_clip_ngon(cs, verts):
                    tris.append((pi, t0, t1, t2))

        min_area = float("inf")
        min_abs_det = float("inf")
        min_sin_tb = float("inf")
        area_lt_1e4 = 0
        exact_zero_det_f64 = 0
        exact_zero_det_f32 = 0
        exact_zero_raw_t = 0
        exact_zero_raw_b = 0
        nonzero_det_le_1e8 = 0
        nonzero_det_f32_le_flteps = 0
        det_lt_1e8 = 0
        det_le_flteps = 0
        det_lt_1e6 = 0
        solved_deriv_t_lt_1e4 = 0
        solved_deriv_b_lt_1e4 = 0
        min_solved_du = float("inf")
        min_solved_dv = float("inf")
        min_solved_among_1e8 = float("inf")
        min_solved_among_flteps = float("inf")
        h1e8_zero_t_corners = 0
        h1e8_zero_b_corners = 0
        hflteps_zero_t_corners = 0
        hflteps_zero_b_corners = 0
        h1e8_polys: set[int] = set()
        hflteps_polys: set[int] = set()

        for pi, c0, c1, c2 in tris:
            if not (0 <= c0[1] < len(uvs) and 0 <= c1[1] < len(uvs) and 0 <= c2[1] < len(uvs)):
                continue
            p0, p1, p2 = verts[c0[0]], verts[c1[0]], verts[c2[0]]
            u0, u1, u2 = uvs[c0[1]], uvs[c1[1]], uvs[c2[1]]
            if not all(math.isfinite(x) for pt in (p0, p1, p2) for x in pt):
                continue
            if not all(math.isfinite(x) for u in (u0, u1, u2) for x in u):
                h1e8_zero_t_corners += 3
                h1e8_zero_b_corners += 3
                hflteps_zero_t_corners += 3
                hflteps_zero_b_corners += 3
                h1e8_polys.add(pi)
                hflteps_polys.add(pi)
                continue

            ev = eval_triangle_derivatives(p0, p1, p2, u0, u1, u2)
            area = ev["area_cm2"]
            det64 = ev["det64"]
            det32 = ev["det32"]
            ad64 = ev["abs_det64"]
            ad32 = ev["abs_det32"]
            raw_tx = ev["raw_tx"]
            raw_ty = ev["raw_ty"]
            raw_tx_norm = ev["raw_tx_norm"]
            raw_ty_norm = ev["raw_ty_norm"]

            if area < min_area:
                min_area = area
            if ad64 < min_abs_det:
                min_abs_det = ad64
            if area < 1e-4:
                area_lt_1e4 += 1

            # Measured pre-cutoff exact-zero vs nonzero determinant & derivative checks
            if ev["exact_zero_det_f64"]:
                exact_zero_det_f64 += 1
            if ev["exact_zero_det_f32"]:
                exact_zero_det_f32 += 1
            if raw_tx_norm == 0.0:
                exact_zero_raw_t += 1
            if raw_ty_norm == 0.0:
                exact_zero_raw_b += 1

            if ad64 <= UE_SMALL_NUMBER:
                det_lt_1e8 += 1
                if not ev["exact_zero_det_f64"]:
                    nonzero_det_le_1e8 += 1
            if ad32 <= FLT_EPSILON:
                det_le_flteps += 1
                if not ev["exact_zero_det_f32"]:
                    nonzero_det_f32_le_flteps += 1
            if ad64 < 1e-6:
                det_lt_1e6 += 1

            sdu = ev["solved_dP_du_len_cm_per_uv"]
            sdv = ev["solved_dP_dv_len_cm_per_uv"]
            if sdu is not None and sdv is not None:
                if sdu < min_solved_du:
                    min_solved_du = sdu
                if sdv < min_solved_dv:
                    min_solved_dv = sdv
                if sdu < UE_TANGENT_TOL:
                    solved_deriv_t_lt_1e4 += 1
                if sdv < UE_TANGENT_TOL:
                    solved_deriv_b_lt_1e4 += 1
                if ad64 <= UE_SMALL_NUMBER:
                    min_solved_among_1e8 = min(min_solved_among_1e8, sdu, sdv)
                if ad32 <= FLT_EPSILON:
                    min_solved_among_flteps = min(min_solved_among_flteps, sdu, sdv)

            # OFFLINE HEURISTIC DETERMINANT CUTOFFS (formerly lines 808-833):
            # Explicitly force simulated zero vectors when |det64| <= 1e-8 or |det32| <= FLT_EPSILON.
            # Note: When det != 0 and raw_tx/raw_ty != 0, solved derivatives dP/du and dP/dv are
            # finite and nonzero before these cutoffs; these simulated zeros are offline heuristic
            # flags only, NOT proof of MikkTSpace or UE 5.8 C++ behavior or visible shading damage.
            if ad64 <= UE_SMALL_NUMBER or raw_tx_norm <= 1e-20:
                utx = (0.0, 0.0, 0.0)
            else:
                s = 1.0 if det64 > 0.0 else -1.0
                utx = v_unit((raw_tx[0] * s, raw_tx[1] * s, raw_tx[2] * s))

            if ad64 <= UE_SMALL_NUMBER or raw_ty_norm <= 1e-20:
                uty = (0.0, 0.0, 0.0)
            else:
                s = 1.0 if det64 > 0.0 else -1.0
                uty = v_unit((raw_ty[0] * s, raw_ty[1] * s, raw_ty[2] * s))

            if v_norm(utx) < UE_TANGENT_TOL:
                h1e8_zero_t_corners += 3
                h1e8_polys.add(pi)
            if v_norm(uty) < UE_TANGENT_TOL:
                h1e8_zero_b_corners += 3
                h1e8_polys.add(pi)

            if ad32 <= FLT_EPSILON or raw_tx_norm <= 1e-20:
                hflteps_zero_t_corners += 3
                hflteps_polys.add(pi)
            if ad32 <= FLT_EPSILON or raw_ty_norm <= 1e-20:
                hflteps_zero_b_corners += 3
                hflteps_polys.add(pi)

            if v_norm(utx) > 0.5 and v_norm(uty) > 0.5:
                stb = v_norm(v_cross(utx, uty))
                if stb < min_sin_tb:
                    min_sin_tb = stb
                    if mode == "splitA":
                        worst_tb_grazing = {
                            "poly_index": pi,
                            "sin_angle_T_B": stb,
                            "area_cm2": area,
                            "uv_det": det64,
                            "T": [round(x, 6) for x in utx],
                            "B": [round(x, 6) for x in uty],
                        }

            if mode == "splitA" and (ev["exact_zero_det_f64"] or raw_tx_norm == 0.0 or raw_ty_norm == 0.0):
                if worst_exact_zero is None or pi < worst_exact_zero["poly_index"]:
                    worst_exact_zero = {
                        "poly_index": pi,
                        "uv_det": det64,
                        "uv_det_abs": ad64,
                        "uv_det_f32": det32,
                        "area_cm2": area,
                    }

            if mode == "splitA" and (ad64 <= UE_SMALL_NUMBER or ad32 <= FLT_EPSILON):
                if worst_cutoff_flag is None or ad64 < worst_cutoff_flag["uv_det_abs"]:
                    worst_cutoff_flag = {
                        "poly_index": pi,
                        "uv_det": det64,
                        "uv_det_abs": ad64,
                        "uv_det_f32": det32,
                        "area_cm2": area,
                    }

        split_reports[mode] = {
            "tri_count": len(tris),
            "min_area_cm2": None if min_area == float("inf") else min_area,
            "min_abs_uv_det": None if min_abs_det == float("inf") else min_abs_det,
            "min_sin_angle_T_B": None if min_sin_tb == float("inf") else min_sin_tb,
            "tris_area_lt_1e4": area_lt_1e4,
            "tris_exact_zero_uv_det_f64": exact_zero_det_f64,
            "tris_exact_zero_uv_det_f32": exact_zero_det_f32,
            "tris_exact_zero_raw_tangent": exact_zero_raw_t,
            "tris_exact_zero_raw_binormal": exact_zero_raw_b,
            "tris_nonzero_uv_det_le_1e8": nonzero_det_le_1e8,
            "tris_nonzero_uv_det_f32_le_flt_eps": nonzero_det_f32_le_flteps,
            "tris_uv_det_le_1e8": det_lt_1e8,
            "tris_uv_det_f32_le_flt_eps": det_le_flteps,
            "tris_uv_det_lt_1e6": det_lt_1e6,
            "tris_solved_deriv_t_lt_1e4": solved_deriv_t_lt_1e4,
            "tris_solved_deriv_b_lt_1e4": solved_deriv_b_lt_1e4,
            "min_solved_deriv_t_len_cm_per_uv": None if min_solved_du == float("inf") else min_solved_du,
            "min_solved_deriv_b_len_cm_per_uv": None if min_solved_dv == float("inf") else min_solved_dv,
            "min_solved_deriv_len_among_1e8_flagged_cm_per_uv": (
                None if min_solved_among_1e8 == float("inf") else min_solved_among_1e8
            ),
            "min_solved_deriv_len_among_flt_eps_flagged_cm_per_uv": (
                None if min_solved_among_flteps == float("inf") else min_solved_among_flteps
            ),
            "heuristic_1e8_cutoff_forced_zero_tangent_corners": h1e8_zero_t_corners,
            "heuristic_1e8_cutoff_forced_zero_binormal_corners": h1e8_zero_b_corners,
            "heuristic_1e8_cutoff_affected_polys": len(h1e8_polys),
            "heuristic_flt_eps_cutoff_forced_zero_tangent_corners": hflteps_zero_t_corners,
            "heuristic_flt_eps_cutoff_forced_zero_binormal_corners": hflteps_zero_b_corners,
            "heuristic_flt_eps_cutoff_affected_polys": len(hflteps_polys),
        }

    # 4. Build one exact traceable face (if any exact-zero, cutoff risk, or structural risk exists)
    def describe_poly(pi: int, classification: str, note: str) -> dict[str, Any]:
        cs = poly_corners[pi]
        mat_idx = materials[pi] if pi < len(materials) else 0
        mat_name = mat_names[mat_idx] if 0 <= mat_idx < len(mat_names) else f"slot_{mat_idx}"
        corners_detail = []
        for k, (vi, uvi, ni, cidx) in enumerate(cs):
            corners_detail.append({
                "local_corner": k,
                "mesh_corner_index": cidx,
                "vertex_index": vi,
                "uv_index": uvi,
                "normal_index": ni,
                "pos_cm": [round(x, 6) for x in verts[vi]],
                "uv0": [round(x, 8) for x in uvs[uvi]] if 0 <= uvi < len(uvs) else None,
                "stored_normal": [round(x, 6) for x in normals[ni]] if 0 <= ni < len(normals) else None,
            })
        edge_lens = [
            v_norm(v_sub(verts[cs[(i + 1) % len(cs)][0]], verts[cs[i][0]]))
            for i in range(len(cs))
        ]
        splits: dict[str, Any] = {}
        if len(cs) == 4:
            for sname, pairs in (("splitA", ((0, 1, 2), (0, 2, 3))), ("splitB", ((1, 2, 3), (1, 3, 0)))):
                st = []
                ns_t = []
                for a, b, c in pairs:
                    pa, pb, pc = verts[cs[a][0]], verts[cs[b][0]], verts[cs[c][0]]
                    ua, ub, uc = uvs[cs[a][1]], uvs[cs[b][1]], uvs[cs[c][1]]
                    n_vec = v_cross(v_sub(pb, pa), v_sub(pc, pa))
                    ns_t.append(n_vec)
                    ev = eval_triangle_derivatives(pa, pb, pc, ua, ub, uc)
                    st.append({
                        "corners": [a, b, c],
                        "mesh_corner_indices": [cs[a][3], cs[b][3], cs[c][3]],
                        "area_cm2": ev["area_cm2"],
                        "uv_det_f64": ev["det64"],
                        "uv_det_f32": ev["det32"],
                        "uv_det_exact_zero_f64": ev["exact_zero_det_f64"],
                        "uv_det_exact_zero_f32": ev["exact_zero_det_f32"],
                        "raw_dP_du_numerator_norm": ev["raw_tx_norm"],
                        "raw_dP_dv_numerator_norm": ev["raw_ty_norm"],
                        "solved_dP_du_len_cm_per_uv": ev["solved_dP_du_len_cm_per_uv"],
                        "solved_dP_dv_len_cm_per_uv": ev["solved_dP_dv_len_cm_per_uv"],
                        "solved_derivatives_nonzero_before_cutoff": ev["solved_derivatives_nonzero_before_cutoff"],
                        "flagged_by_1e8_cutoff": ev["flagged_by_1e8_cutoff"],
                        "flagged_by_flt_eps_cutoff": ev["flagged_by_flt_eps_cutoff"],
                    })
                l0, l1 = v_norm(ns_t[0]), v_norm(ns_t[1])
                cos_n = v_dot(ns_t[0], ns_t[1]) / (l0 * l1) if (l0 > 1e-20 and l1 > 1e-20) else 0.0
                splits[sname] = {"triangles": st, "normal_cos": cos_n}
        return {
            "classification": classification,
            "note": note,
            "poly_index": pi,
            "valence": len(cs),
            "smoothing": smoothing[pi] if pi < len(smoothing) else 0,
            "material_index": mat_idx,
            "material_name": mat_name,
            "component_id": poly_comp[pi],
            "component_poly_count": comp_sizes[poly_comp[pi]],
            "min_edge_cm": min(edge_lens),
            "max_edge_cm": max(edge_lens),
            "corners": corners_detail,
            "quad_splits": splits,
        }

    traceable_face: dict[str, Any] | None = None
    audit_status = "clean_control"
    sA = split_reports["splitA"]
    if non_finite_verts or non_finite_uvs or non_finite_normals or bad_uv_indices or bad_vert_indices:
        audit_status = "corrupt_input_rejected"
    elif (
        sA["tris_exact_zero_uv_det_f64"] > 0
        or sA["tris_exact_zero_raw_tangent"] > 0
        or sA["tris_exact_zero_raw_binormal"] > 0
    ):
        audit_status = "offline_exact_zero_uv_det"
        chosen_pi = worst_exact_zero["poly_index"] if worst_exact_zero is not None else 0
        traceable_face = describe_poly(
            chosen_pi,
            "offline_exact_zero_uv_det",
            "Exact zero UV0 determinant (det == 0.0) or exact zero raw derivative numerator offline; pre-cutoff solved derivatives are undefined/zero.",
        )
    elif (
        sA["heuristic_1e8_cutoff_forced_zero_tangent_corners"] > 0
        or sA["heuristic_flt_eps_cutoff_forced_zero_tangent_corners"] > 0
    ):
        audit_status = "offline_cutoff_risk"
        chosen_pi = worst_cutoff_flag["poly_index"] if worst_cutoff_flag is not None else 0
        traceable_face = describe_poly(
            chosen_pi,
            "offline_cutoff_risk",
            "Nonzero UV0 determinant flagged only by this script's imposed 1e-8 / FLT_EPSILON heuristic cutoffs (forced simulated zeros); pre-cutoff solved derivatives dP/du and dP/dv remain finite and nonzero. Offline risk flag only, not proof of MikkTSpace/UE 5.8 behavior or visible shading damage.",
        )
    elif uv_bowtie_quads:
        audit_status = "no_offline_cutoff_repro_structural_uv_risk"
        # Pick the UV-bowtie quad with smallest best-split |uv_det| (deterministic tie-break on poly_index)
        uv_bowtie_quads.sort(key=lambda x: (x["min_abs_det_best_split"], x["poly_index"]))
        chosen = uv_bowtie_quads[0]
        traceable_face = describe_poly(
            chosen["poly_index"],
            "structural_uv_risk_no_offline_cutoff_repro",
            "No triangle has exact zero UV determinant or hits the <= 1e-8 / <= FLT_EPSILON offline cutoffs; localized self-intersecting UV0 bowtie quad (det1*det2 <= 0 in BOTH diagonal splits) on soft-subdivided _frame.",
        )

    preset_matches_log: bool | None = None
    if preset_expected_warned is not None and observed_warned_in_log is not None:
        preset_matches_log = preset_expected_warned == observed_warned_in_log

    return {
        "label": label,
        "preset_expected_warned_in_ue_import_log": preset_expected_warned,
        "observed_in_supplied_warnings_log": observed_warned_in_log,
        "observed_warning_kinds_in_supplied_log": observed_warning_kinds,
        "preset_matches_supplied_warnings_log": preset_matches_log,
        "audit_status": audit_status,
        "fbx_metadata": {
            "fbx_version": mesh["fbx_version"],
            "creator": mesh["creator"],
            "model_transforms": mesh["model_transforms"],
            "uv_channel_count": mesh["uv_channel_count"],
            "uv0_name": mesh["uv0_name"],
            "uv0_mapping": mesh["uv0_mapping"],
            "uv0_reference": mesh["uv0_reference"],
            "normal_channel_count": mesh["normal_channel_count"],
            "normal_mapping": mesh["normal_mapping"],
            "normal_reference": mesh["normal_reference"],
            "tangent_channel_count": mesh["tangent_channel_count"],
            "binormal_channel_count": mesh["binormal_channel_count"],
            "material_names": mat_names,
        },
        "topology": {
            "vertices": len(verts),
            "polygons": len(polys),
            "corners": n_corners,
            "triangles": n_tris,
            "valence_histogram": {str(k): v for k, v in sorted(val_hist.items())},
            "connected_components": len(comp_sizes),
            "boundary_edges": boundary_edges,
            "nonmanifold_edges": nonmanifold_edges,
            "duplicate_vertex_polygons": dup_vert_polys,
            "smoothing_histogram": {str(k): v for k, v in sorted(Counter(smoothing).items())},
        },
        "integrity": {
            "non_finite_verts": non_finite_verts,
            "non_finite_uvs": non_finite_uvs,
            "non_finite_normals": non_finite_normals,
            "bad_vert_indices": bad_vert_indices,
            "bad_uv_indices": bad_uv_indices,
            "bad_normal_indices": bad_normal_indices,
            "near_zero_stored_normals": near_zero_stored_normals,
            "min_stored_normal_len": min_stored_normal_len,
            "max_stored_normal_len": max_stored_normal_len,
        },
        "geometry_vs_uv": {
            "min_edge_cm": None if min_edge_cm == float("inf") else min_edge_cm,
            "edges_lt_1e3_cm": edges_lt_1e3,
            "min_uv_edge": None if min_uv_edge == float("inf") else min_uv_edge,
            "uv_edges_lt_1e6": uv_edges_lt_1e6,
            "quad_uv_classes": dict(sorted(quad_uv_classes.items())),
            "quad_newell_2d_classes": dict(sorted(quad_p3_classes.items())),
            "folded_quads_splitA": len(folded_quads_splitA),
            "folded_quads_both_splits": len(folded_quads_both),
            "min_quad_normal_cos": min_quad_normal_cos,
            "uv_bowtie_quads_both_splits": len(uv_bowtie_quads),
            "collinear_ngon_count": len(collinear_ngons),
            "collinear_ngons": collinear_ngons,
            "naive_fan_zero_area_tris": naive_fan_zero_area_tris,
            "naive_fan_zero_det_tris": naive_fan_zero_det_tris,
            "worst_grazing_T_B_splitA": worst_tb_grazing,
        },
        "tangent_evaluation": split_reports,
        "traceable_face": traceable_face,
    }


# ---------------------------------------------------------------------------
# Synthetic control suite (reject broken UV controls, allow sound control)
# ---------------------------------------------------------------------------

def _unit_cube_geometry() -> tuple[list[tuple[float, float, float]], list[list[int]], list[tuple[float, float, float]]]:
    s = 100.0
    verts = [
        (0.0, 0.0, 0.0), (s, 0.0, 0.0), (s, s, 0.0), (0.0, s, 0.0),
        (0.0, 0.0, s), (s, 0.0, s), (s, s, s), (0.0, s, s),
    ]
    polys = [
        [0, 3, 2, 1],  # -Z
        [4, 5, 6, 7],  # +Z
        [0, 1, 5, 4],  # -Y
        [2, 3, 7, 6],  # +Y
        [0, 4, 7, 3],  # -X
        [1, 2, 6, 5],  # +X
    ]
    face_normals = [
        (0.0, 0.0, -1.0), (0.0, 0.0, 1.0),
        (0.0, -1.0, 0.0), (0.0, 1.0, 0.0),
        (-1.0, 0.0, 0.0), (1.0, 0.0, 0.0),
    ]
    return verts, polys, face_normals


def run_synthetic_controls() -> dict[str, Any]:
    verts, polys, fnorms = _unit_cube_geometry()
    # Build box-projected UVs (1 UV = 400 cm, same scale as Keel box_uvs)
    scale = 1.0 / 400.0
    uvs_sound: list[tuple[float, float]] = []
    uv_idx_sound: list[int] = []
    normals_list: list[tuple[float, float, float]] = []
    norm_idx: list[int] = []
    for fi, p in enumerate(polys):
        n = fnorms[fi]
        ax, ay, az = abs(n[0]), abs(n[1]), abs(n[2])
        normals_list.append(n)
        for vi in p:
            co = verts[vi]
            if az >= ax and az >= ay:
                uv = (co[0] * scale, co[1] * scale)
            elif ax >= ay:
                uv = (co[1] * scale, co[2] * scale)
            else:
                uv = (co[0] * scale, co[2] * scale)
            uv_idx_sound.append(len(uvs_sound))
            uvs_sound.append(uv)
            norm_idx.append(fi)

    # 1. Sound control (must be ALLOWED)
    fbx_sound = build_synthetic_fbx7400(
        "SYNTH_SoundCube", verts, polys, uvs_sound, uv_idx_sound, normals_list, norm_idx
    )
    res_sound = audit_mesh(extract_fbx_mesh(fbx_sound), "synthetic_sound_cube")
    ok_sound = (
        res_sound["audit_status"] == "clean_control"
        and res_sound["tangent_evaluation"]["splitA"]["tris_exact_zero_uv_det_f64"] == 0
        and res_sound["tangent_evaluation"]["splitA"]["heuristic_1e8_cutoff_forced_zero_tangent_corners"] == 0
        and res_sound["tangent_evaluation"]["splitA"]["heuristic_1e8_cutoff_forced_zero_binormal_corners"] == 0
        and res_sound["geometry_vs_uv"]["uv_bowtie_quads_both_splits"] == 0
        and res_sound["integrity"]["non_finite_uvs"] == 0
    )

    # 2. Broken UV control: collapsed line UV on face 1 (+Z), exact zero UV determinant (det == 0.0),
    #    valid 3D geometry & unit normals (must be REJECTED as offline_exact_zero_uv_det)
    uvs_collapsed = list(uvs_sound)
    for c in range(4, 8):
        uvs_collapsed[c] = (uvs_collapsed[c][0], 0.0)
    fbx_collapsed = build_synthetic_fbx7400(
        "SYNTH_BrokenCollapsedUV", verts, polys, uvs_collapsed, uv_idx_sound, normals_list, norm_idx
    )
    res_collapsed = audit_mesh(extract_fbx_mesh(fbx_collapsed), "synthetic_broken_collapsed_uv")
    ok_collapsed = (
        res_collapsed["audit_status"] == "offline_exact_zero_uv_det"
        and res_collapsed["tangent_evaluation"]["splitA"]["tris_exact_zero_uv_det_f64"] == 2
        and res_collapsed["tangent_evaluation"]["splitA"]["tris_nonzero_uv_det_le_1e8"] == 0
        and res_collapsed["tangent_evaluation"]["splitA"]["heuristic_1e8_cutoff_forced_zero_tangent_corners"] == 6
        and res_collapsed["tangent_evaluation"]["splitA"]["heuristic_1e8_cutoff_forced_zero_binormal_corners"] == 6
        and res_collapsed["integrity"]["near_zero_stored_normals"] == 0
        and res_collapsed["traceable_face"] is not None
        and res_collapsed["traceable_face"]["poly_index"] == 1
    )

    # 3. Broken UV control: self-intersecting UV bowtie on face 1 (+Z) (must be FLAGGED/REJECTED)
    uvs_bowtie = list(uvs_sound)
    uvs_bowtie[6], uvs_bowtie[7] = uvs_bowtie[7], uvs_bowtie[6]  # swap two corners -> bowtie in UV0
    fbx_bowtie = build_synthetic_fbx7400(
        "SYNTH_BrokenBowtieUV", verts, polys, uvs_bowtie, uv_idx_sound, normals_list, norm_idx
    )
    res_bowtie = audit_mesh(extract_fbx_mesh(fbx_bowtie), "synthetic_broken_uv_bowtie")
    ok_bowtie = (
        res_bowtie["audit_status"] == "no_offline_cutoff_repro_structural_uv_risk"
        and res_bowtie["tangent_evaluation"]["splitA"]["tris_uv_det_le_1e8"] == 0
        and res_bowtie["geometry_vs_uv"]["uv_bowtie_quads_both_splits"] == 1
        and res_bowtie["traceable_face"] is not None
        and res_bowtie["traceable_face"]["poly_index"] == 1
    )

    # 4. Broken UV control: NaN coordinate in UV0 (must be REJECTED)
    uvs_nan = list(uvs_sound)
    uvs_nan[4] = (float("nan"), 0.0)
    fbx_nan = build_synthetic_fbx7400(
        "SYNTH_BrokenNaNUV", verts, polys, uvs_nan, uv_idx_sound, normals_list, norm_idx
    )
    res_nan = audit_mesh(extract_fbx_mesh(fbx_nan), "synthetic_broken_nonfinite_uv")
    ok_nan = (
        res_nan["audit_status"] == "corrupt_input_rejected"
        and res_nan["integrity"]["non_finite_uvs"] == 1
    )

    checks = [
        {
            "name": "synthetic_sound_cube",
            "expected": "ALLOW (clean_control, 0 exact-zero dets, 0 heuristic cutoff flags, 0 bowties)",
            "actual_status": res_sound["audit_status"],
            "exact_zero_uv_det_tris_splitA": res_sound["tangent_evaluation"]["splitA"]["tris_exact_zero_uv_det_f64"],
            "heuristic_1e8_forced_zero_t_corners_splitA": res_sound["tangent_evaluation"]["splitA"]["heuristic_1e8_cutoff_forced_zero_tangent_corners"],
            "uv_bowtie_quads": res_sound["geometry_vs_uv"]["uv_bowtie_quads_both_splits"],
            "passed": ok_sound,
        },
        {
            "name": "synthetic_broken_collapsed_uv",
            "expected": "REJECT (offline_exact_zero_uv_det on poly 1, 2 exact-zero det tris, 0 nonzero cutoff tris, 6 heuristic forced-zero T/B corners, 0 zero normals)",
            "actual_status": res_collapsed["audit_status"],
            "exact_zero_uv_det_tris_splitA": res_collapsed["tangent_evaluation"]["splitA"]["tris_exact_zero_uv_det_f64"],
            "nonzero_cutoff_tris_splitA": res_collapsed["tangent_evaluation"]["splitA"]["tris_nonzero_uv_det_le_1e8"],
            "heuristic_1e8_forced_zero_t_corners_splitA": res_collapsed["tangent_evaluation"]["splitA"]["heuristic_1e8_cutoff_forced_zero_tangent_corners"],
            "heuristic_1e8_forced_zero_b_corners_splitA": res_collapsed["tangent_evaluation"]["splitA"]["heuristic_1e8_cutoff_forced_zero_binormal_corners"],
            "traceable_poly": res_collapsed["traceable_face"]["poly_index"] if res_collapsed["traceable_face"] else None,
            "passed": ok_collapsed,
        },
        {
            "name": "synthetic_broken_uv_bowtie",
            "expected": "FLAG/REJECT (no_offline_cutoff_repro_structural_uv_risk, uv_bowtie_quads_both_splits == 1 on poly 1)",
            "actual_status": res_bowtie["audit_status"],
            "uv_bowtie_quads": res_bowtie["geometry_vs_uv"]["uv_bowtie_quads_both_splits"],
            "traceable_poly": res_bowtie["traceable_face"]["poly_index"] if res_bowtie["traceable_face"] else None,
            "passed": ok_bowtie,
        },
        {
            "name": "synthetic_broken_nonfinite_uv",
            "expected": "REJECT (corrupt_input_rejected, non_finite_uvs == 1)",
            "actual_status": res_nan["audit_status"],
            "non_finite_uvs": res_nan["integrity"]["non_finite_uvs"],
            "passed": ok_nan,
        },
    ]
    return {
        "all_passed": all(c["passed"] for c in checks),
        "checks": checks,
    }


# ---------------------------------------------------------------------------
# Regression witness: TornRib poly 1703 (corners 6572..6575), both diagonals
# ---------------------------------------------------------------------------

TORNRIB_1703_EXACT_VERTS = [
    (-23.32362174987793, 40.4466438293457, -58.72185516357422),
    (-23.003084182739258, 41.51500701904297, -57.255496978759766),
    (-22.014142990112305, 40.55075454711914, -57.47509765625),
    (-23.323694229125977, 40.446720123291016, -58.72183609008789),
]
TORNRIB_1703_EXACT_UVS = [
    (-0.058309055864810944, -0.14680463075637817),
    (-0.0575077086687088, -0.14313873648643494),
    (-0.05503535643219948, -0.14368773996829987),
    (-0.05830923467874527, -0.1468045860528946),
]
TORNRIB_1703_EXACT_NORMALS = [
    (0.6602888107299805, 0.7483776807785034, 0.06284564733505249),
    (0.9199323058128357, 0.39199507236480713, -0.008024513721466064),
    (0.3804548680782318, 0.9206469058990479, 0.08754116296768188),
    (0.759533166885376, 0.6425215005874634, -0.1013675332069397),
]


def _check_tornrib_1703_quad_splits(quad_splits: dict[str, Any]) -> dict[str, Any]:
    sA_tris = quad_splits["splitA"]["triangles"]
    sB_tris = quad_splits["splitB"]["triangles"]
    t_012 = sA_tris[0]
    t_023 = sA_tris[1]
    t_123 = sB_tris[0]
    t_130 = sB_tris[1]

    checks = {
        "splitA_023_det_matches_expected_nonzero": (
            not t_023["uv_det_exact_zero_f64"]
            and abs(t_023["uv_det_f64"] - 7.036892735179379e-10) <= 1e-18
        ),
        "splitA_023_solved_derivs_nonzero_before_cutoff": (
            t_023["solved_derivatives_nonzero_before_cutoff"]
            and t_023["solved_dP_du_len_cm_per_uv"] is not None
            and t_023["solved_dP_dv_len_cm_per_uv"] is not None
            and abs(t_023["solved_dP_du_len_cm_per_uv"] - 522.682915) <= 0.01
            and abs(t_023["solved_dP_dv_len_cm_per_uv"] - 556.727515) <= 0.01
        ),
        "splitA_023_flagged_by_both_heuristic_cutoffs": (
            t_023["flagged_by_1e8_cutoff"] and t_023["flagged_by_flt_eps_cutoff"]
        ),
        "splitB_130_det_matches_expected_nonzero": (
            not t_130["uv_det_exact_zero_f64"]
            and abs(t_130["uv_det_f64"] - 6.913359884563874e-10) <= 1e-18
        ),
        "splitB_130_solved_derivs_nonzero_before_cutoff": (
            t_130["solved_derivatives_nonzero_before_cutoff"]
            and t_130["solved_dP_du_len_cm_per_uv"] is not None
            and t_130["solved_dP_dv_len_cm_per_uv"] is not None
            and abs(t_130["solved_dP_du_len_cm_per_uv"] - 525.979616) <= 0.01
            and abs(t_130["solved_dP_dv_len_cm_per_uv"] - 542.368154) <= 0.01
        ),
        "splitB_130_flagged_by_both_heuristic_cutoffs": (
            t_130["flagged_by_1e8_cutoff"] and t_130["flagged_by_flt_eps_cutoff"]
        ),
        "both_diagonals_opposite_uv_sign_crossing": (
            (t_012["uv_det_f64"] * t_023["uv_det_f64"] < 0.0)
            and (t_123["uv_det_f64"] * t_130["uv_det_f64"] < 0.0)
        ),
        "all_four_diagonal_triangles_nonzero_before_cutoff": all(
            t["solved_derivatives_nonzero_before_cutoff"] for t in (t_012, t_023, t_123, t_130)
        ),
    }
    return {
        "passed": all(checks.values()),
        "assertions": checks,
        "splitA_0_2_3": {
            "corners": t_023["corners"],
            "uv_det_f64": t_023["uv_det_f64"],
            "uv_det_f32": t_023["uv_det_f32"],
            "solved_dP_du_len_cm_per_uv": t_023["solved_dP_du_len_cm_per_uv"],
            "solved_dP_dv_len_cm_per_uv": t_023["solved_dP_dv_len_cm_per_uv"],
            "solved_derivatives_nonzero_before_cutoff": t_023["solved_derivatives_nonzero_before_cutoff"],
            "flagged_by_1e8_cutoff": t_023["flagged_by_1e8_cutoff"],
            "flagged_by_flt_eps_cutoff": t_023["flagged_by_flt_eps_cutoff"],
        },
        "splitB_1_3_0": {
            "corners": t_130["corners"],
            "uv_det_f64": t_130["uv_det_f64"],
            "uv_det_f32": t_130["uv_det_f32"],
            "solved_dP_du_len_cm_per_uv": t_130["solved_dP_du_len_cm_per_uv"],
            "solved_dP_dv_len_cm_per_uv": t_130["solved_dP_dv_len_cm_per_uv"],
            "solved_derivatives_nonzero_before_cutoff": t_130["solved_derivatives_nonzero_before_cutoff"],
            "flagged_by_1e8_cutoff": t_130["flagged_by_1e8_cutoff"],
            "flagged_by_flt_eps_cutoff": t_130["flagged_by_flt_eps_cutoff"],
        },
    }


def run_tornrib_1703_standalone_witness() -> dict[str, Any]:
    """Self-contained FBX 7400 regression witness using exact TornRib poly 1703 coordinates."""
    fbx_quad = build_synthetic_fbx7400(
        "WITNESS_TornRib_Poly1703",
        TORNRIB_1703_EXACT_VERTS,
        [[0, 1, 2, 3]],
        TORNRIB_1703_EXACT_UVS,
        [0, 1, 2, 3],
        TORNRIB_1703_EXACT_NORMALS,
        [0, 1, 2, 3],
        smoothing=[1],
    )
    res = audit_mesh(extract_fbx_mesh(fbx_quad), "witness_tornrib_1703_quad")
    tf = res["traceable_face"]
    qcheck = _check_tornrib_1703_quad_splits(tf["quad_splits"]) if tf is not None else {"passed": False}
    status_ok = (
        res["audit_status"] == "offline_cutoff_risk"
        and res["tangent_evaluation"]["splitA"]["tris_exact_zero_uv_det_f64"] == 0
        and res["tangent_evaluation"]["splitB"]["tris_exact_zero_uv_det_f64"] == 0
        and res["tangent_evaluation"]["splitA"]["tris_nonzero_uv_det_le_1e8"] == 1
        and res["tangent_evaluation"]["splitB"]["tris_nonzero_uv_det_le_1e8"] == 1
    )
    return {
        "name": "tornrib_1703_standalone_fbx_witness",
        "source_face": "SM_SB_Kit_KeelShell_TornRib.fbx poly_index=1703 mesh_corners=6572..6575",
        "audit_status": res["audit_status"],
        "status_and_nonzero_counts_ok": status_ok,
        **qcheck,
        "passed": bool(status_ok and qcheck.get("passed", False)),
    }


# ---------------------------------------------------------------------------
# Warning log parser & deduplicator
# ---------------------------------------------------------------------------

WARN_RE = re.compile(
    r"(?P<prefix>LogInit: Display: )?FBXImport: Warning: (?P<asset>\S+) has some nearly zero (?P<kind>tangents|bi-normals|normals) which can create some issues\. \(Tolerance of (?P<tol>[^)]+)\)"
)


def parse_warnings_log(path: Path) -> dict[str, Any]:
    raw_bytes = path.read_bytes()
    sha256 = hashlib.sha256(raw_bytes).hexdigest()
    lines = [ln.strip() for ln in raw_bytes.decode("utf-8", errors="replace").splitlines() if ln.strip()]
    primary: list[dict[str, Any]] = []
    summary_repeats: list[dict[str, Any]] = []
    unparsed: list[str] = []
    for ln in lines:
        m = WARN_RE.search(ln)
        if not m:
            unparsed.append(ln)
            continue
        rec = {
            "asset": m.group("asset"),
            "kind": m.group("kind"),
            "tolerance": m.group("tol"),
            "is_loginit_summary_repeat": bool(m.group("prefix")),
            "line": ln,
        }
        if rec["is_loginit_summary_repeat"]:
            summary_repeats.append(rec)
        else:
            primary.append(rec)
    unique_keys = sorted({(r["asset"], r["kind"], r["tolerance"]) for r in primary})
    repeat_keys = sorted({(r["asset"], r["kind"], r["tolerance"]) for r in summary_repeats})
    return {
        "path": str(path),
        "size_bytes": len(raw_bytes),
        "sha256": sha256,
        "raw_nonempty_lines": len(lines),
        "primary_warning_count": len(primary),
        "loginit_summary_repeat_count": len(summary_repeats),
        "repeats_match_primary_exactly": unique_keys == repeat_keys,
        "unparsed_lines": unparsed,
        "unique_warnings": [
            {"asset": a, "kind": k, "tolerance": t} for a, k, t in unique_keys
        ],
        "warned_assets": sorted({a for a, _, _ in unique_keys}),
        "normal_warning_count": sum(1 for _, k, _ in unique_keys if k == "normals"),
    }


def sha256_file(path: Path) -> tuple[int, str]:
    b = path.read_bytes()
    return len(b), hashlib.sha256(b).hexdigest()


def git_head_sha(repo_root: Path) -> str | None:
    try:
        res = subprocess.run(
            ["git", "-C", str(repo_root), "rev-parse", "HEAD"],
            capture_output=True,
            text=True,
            check=True,
        )
        return res.stdout.strip()
    except Exception:
        return None


# ---------------------------------------------------------------------------
# CLI entry point
# ---------------------------------------------------------------------------

def main(argv: list[str] | None = None) -> int:
    ap = argparse.ArgumentParser(
        description=(
            "Offline FBX tangent/UV0 source audit and heuristic cutoff flagger for Keel shell meshes. "
            "Determinant cutoffs (1e-8 and FLT_EPSILON) force simulated zeros offline and are NOT "
            "proof of MikkTSpace/UE 5.8 runtime behavior or visible shading damage."
        )
    )
    ap.add_argument(
        "--repo-root",
        type=Path,
        default=Path(__file__).resolve().parents[3],
        help="Path to the Shieldbreak worktree root.",
    )
    ap.add_argument(
        "--warnings-log",
        type=Path,
        default=None,
        help="Optional path to read-only UE import-warnings.txt excerpt.",
    )
    ap.add_argument(
        "--json-out",
        type=Path,
        default=None,
        help="Optional path to write full machine-readable JSON report.",
    )
    ap.add_argument(
        "--self-test-only",
        action="store_true",
        help="Run only the 4 synthetic controls and the standalone TornRib 1703 regression witness.",
    )
    args = ap.parse_args(argv)

    controls = run_synthetic_controls()
    standalone_witness = run_tornrib_1703_standalone_witness()
    if args.self_test_only:
        out = {
            "schema_version": SCHEMA_VERSION,
            "synthetic_controls": controls,
            "tornrib_1703_standalone_witness": standalone_witness,
            "all_passed": bool(controls["all_passed"] and standalone_witness["passed"]),
        }
        print(json.dumps(out, indent=2))
        return 0 if out["all_passed"] else 2

    repo_root = args.repo_root.resolve()
    warnings_log_data = parse_warnings_log(args.warnings_log) if args.warnings_log is not None else None
    observed_kinds_by_asset: dict[str, list[str]] = defaultdict(list)
    if warnings_log_data is not None:
        for w in warnings_log_data["unique_warnings"]:
            observed_kinds_by_asset[w["asset"]].append(w["kind"])
        for k in observed_kinds_by_asset:
            observed_kinds_by_asset[k].sort()

    report: dict[str, Any] = {
        "schema_version": SCHEMA_VERSION,
        "schema_changes_from_v1": SCHEMA_V2_CHANGES,
        "methodology_note": (
            "Offline heuristic determinant cutoffs (|uv_det_f64| <= 1e-8 and |uv_det_f32| <= FLT_EPSILON) "
            "force simulated zero tangent/bi-normal vectors in this script even when uv_det != 0 and "
            "pre-cutoff solved surface derivatives (dP/du, dP/dv) are finite and nonzero. Cutoff counts "
            "and 'offline_cutoff_risk' classifications are offline heuristic risk flags only, NOT proof "
            "of MikkTSpace/Unreal Engine 5.8 C++ behavior or visible shading damage."
        ),
        "repo_root_name": repo_root.name,
        "git_head_sha": git_head_sha(repo_root),
        "thresholds": {
            "ue_warning_tolerance": UE_TANGENT_TOL,
            "heuristic_1e8_det_cutoff": UE_SMALL_NUMBER,
            "heuristic_flt_eps_det_cutoff": FLT_EPSILON,
        },
        "synthetic_controls": controls,
        "warnings_log_supplied": warnings_log_data is not None,
        "warnings_log": warnings_log_data,
        "source_scripts": {},
        "assets": {},
    }

    for rel in (
        "Art/blender/sb_kit.py",
        "Art/blender/build_keel_shell_kit.py",
        "Art/blender/build_keel_depth.py",
        "Tools/import_map_art.py",
    ):
        p = repo_root / rel
        if p.exists():
            sz, h = sha256_file(p)
            report["source_scripts"][rel] = {"size_bytes": sz, "sha256": h}

    for label, ue_asset_name, rel, preset_warned in DEFAULT_TARGETS:
        p = repo_root / rel
        if not p.exists():
            raise FileNotFoundError(f"Missing target FBX: {p}")
        sz, h = sha256_file(p)
        mesh = extract_fbx_mesh(p.read_bytes())
        if warnings_log_data is not None:
            obs_warned: bool | None = ue_asset_name in warnings_log_data["warned_assets"]
            obs_kinds: list[str] | None = list(observed_kinds_by_asset.get(ue_asset_name, []))
        else:
            obs_warned = None
            obs_kinds = None
        res = audit_mesh(
            mesh,
            label,
            preset_expected_warned=preset_warned,
            observed_warned_in_log=obs_warned,
            observed_warning_kinds=obs_kinds,
        )
        res["ue_asset_name"] = ue_asset_name
        res["file"] = {"relative_path": rel, "size_bytes": sz, "sha256": h}
        report["assets"][label] = res

    # Real-mesh controls & TornRib face 1703 (corners 6572..6575) live regression witness
    torn = report["assets"]["TornRib"]
    vent = report["assets"]["WallBayVent"]
    wind = report["assets"]["WallBayWindow"]
    catw = report["assets"]["CatwalkTruss"]

    torn_tf = torn["traceable_face"]
    torn_1703_corners_ok = (
        torn_tf is not None
        and torn_tf["poly_index"] == 1703
        and [c["mesh_corner_index"] for c in torn_tf["corners"]] == [6572, 6573, 6574, 6575]
    )
    live_qcheck = (
        _check_tornrib_1703_quad_splits(torn_tf["quad_splits"])
        if torn_1703_corners_ok
        else {"passed": False}
    )
    torn_counts_ok = (
        torn["audit_status"] == "offline_cutoff_risk"
        and torn["tangent_evaluation"]["splitA"]["tris_exact_zero_uv_det_f64"] == 0
        and torn["tangent_evaluation"]["splitB"]["tris_exact_zero_uv_det_f64"] == 0
        and torn["tangent_evaluation"]["splitA"]["tris_nonzero_uv_det_le_1e8"] == 63
        and torn["tangent_evaluation"]["splitB"]["tris_nonzero_uv_det_le_1e8"] == 62
        and torn["tangent_evaluation"]["shortest_diag"]["tris_nonzero_uv_det_le_1e8"] == 62
        and torn["tangent_evaluation"]["splitA"]["tris_nonzero_uv_det_f32_le_flt_eps"] == 182
        and torn["tangent_evaluation"]["splitB"]["tris_nonzero_uv_det_f32_le_flt_eps"] == 182
        and torn["geometry_vs_uv"]["uv_bowtie_quads_both_splits"] == 32
        and torn["geometry_vs_uv"]["folded_quads_both_splits"] == 32
    )
    catwalk_ok = (
        catw["audit_status"] == "clean_control"
        and catw["tangent_evaluation"]["splitA"]["tris_exact_zero_uv_det_f64"] == 0
        and catw["tangent_evaluation"]["splitB"]["tris_exact_zero_uv_det_f64"] == 0
        and catw["tangent_evaluation"]["splitA"]["heuristic_1e8_cutoff_forced_zero_tangent_corners"] == 0
        and catw["tangent_evaluation"]["splitB"]["heuristic_1e8_cutoff_forced_zero_tangent_corners"] == 0
        and catw["tangent_evaluation"]["splitA"]["heuristic_flt_eps_cutoff_forced_zero_tangent_corners"] == 0
        and catw["tangent_evaluation"]["splitB"]["heuristic_flt_eps_cutoff_forced_zero_tangent_corners"] == 0
        and catw["geometry_vs_uv"]["uv_bowtie_quads_both_splits"] == 0
        and catw["geometry_vs_uv"]["folded_quads_both_splits"] == 0
    )
    vent_window_ok = (
        vent["audit_status"] == "no_offline_cutoff_repro_structural_uv_risk"
        and vent["geometry_vs_uv"]["uv_bowtie_quads_both_splits"] == 10
        and vent["tangent_evaluation"]["splitA"]["tris_uv_det_le_1e8"] == 0
        and vent["tangent_evaluation"]["splitB"]["tris_uv_det_le_1e8"] == 0
        and vent["tangent_evaluation"]["splitA"]["tris_uv_det_f32_le_flt_eps"] == 0
        and vent["tangent_evaluation"]["splitB"]["tris_uv_det_f32_le_flt_eps"] == 0
        and wind["audit_status"] == "no_offline_cutoff_repro_structural_uv_risk"
        and wind["geometry_vs_uv"]["uv_bowtie_quads_both_splits"] == 16
        and wind["tangent_evaluation"]["splitA"]["tris_uv_det_le_1e8"] == 0
        and wind["tangent_evaluation"]["splitB"]["tris_uv_det_le_1e8"] == 0
        and wind["tangent_evaluation"]["splitA"]["tris_uv_det_f32_le_flt_eps"] == 0
        and wind["tangent_evaluation"]["splitB"]["tris_uv_det_f32_le_flt_eps"] == 0
    )

    live_witness: dict[str, Any] = {
        "name": "tornrib_1703_live_fbx_witness",
        "poly_index": torn_tf["poly_index"] if torn_tf else None,
        "mesh_corner_indices": [c["mesh_corner_index"] for c in torn_tf["corners"]] if torn_tf else None,
        "corners_6572_to_6575_ok": torn_1703_corners_ok,
        "tornrib_counts_and_status_ok": torn_counts_ok,
        **live_qcheck,
        "passed": bool(torn_1703_corners_ok and torn_counts_ok and live_qcheck.get("passed", False)),
    }
    report["regression_witnesses"] = {
        "all_passed": bool(
            standalone_witness["passed"]
            and live_witness["passed"]
            and catwalk_ok
            and vent_window_ok
        ),
        "tornrib_1703_standalone_witness": standalone_witness,
        "tornrib_1703_live_witness": live_witness,
        "catwalk_truss_clean_both_diagonals": catwalk_ok,
        "vent_and_window_crossings_and_no_cutoff_repro": vent_window_ok,
    }
    report["real_control_passed"] = catwalk_ok

    if args.json_out is not None:
        args.json_out.parent.mkdir(parents=True, exist_ok=True)
        args.json_out.write_text(json.dumps(report, indent=2, sort_keys=False) + "\n", encoding="utf-8")

    # Concise stdout summary
    print(f"Keel Tangent Offline Audit v{SCHEMA_VERSION} (HEAD={report['git_head_sha']})")
    print("  Note: 1e-8 and FLT_EPSILON cutoffs force simulated zeros offline (heuristic flags, not UE/MikkTSpace proof).")
    print(f"  Synthetic controls: {'PASS' if controls['all_passed'] else 'FAIL'} ({len(controls['checks'])}/{len(controls['checks'])})")
    for c in controls["checks"]:
        print(f"    - {c['name']:30s} -> {'PASS' if c['passed'] else 'FAIL'} ({c['actual_status']})")
    print(
        f"  TornRib 1703 witness (6572..6575, both diagonals): "
        f"{'PASS' if live_witness['passed'] and standalone_witness['passed'] else 'FAIL'} "
        f"(splitA 0,2,3 det={live_witness['splitA_0_2_3']['uv_det_f64']:+.9e}, "
        f"|dP/du|={live_witness['splitA_0_2_3']['solved_dP_du_len_cm_per_uv']:.3f}, "
        f"|dP/dv|={live_witness['splitA_0_2_3']['solved_dP_dv_len_cm_per_uv']:.3f} cm/UV, nonzero before cutoff)"
    )
    print(f"  Real control (CatwalkTruss clean both diagonals): {'PASS' if catwalk_ok else 'FAIL'}")
    print(f"  Vent/Window retained (10/16 UV crossings, 0 cutoff hits): {'PASS' if vent_window_ok else 'FAIL'}")
    if report["warnings_log"]:
        wl = report["warnings_log"]
        print(
            f"  Supplied warnings log: {wl['raw_nonempty_lines']} raw lines = "
            f"{wl['primary_warning_count']} primary FBXImport warnings + "
            f"{wl['loginit_summary_repeat_count']} LogInit summary echoes "
            f"(exact_echo={wl['repeats_match_primary_exactly']}, normal_warnings={wl['normal_warning_count']})"
        )
    else:
        print("  Supplied warnings log: NONE (LogObs=n/a; PresetW reflects static DEFAULT_TARGETS only)")
    print("")
    hdr = (
        f"{'Asset':14s} | {'PresetW':7s} | {'LogObs':6s} | {'Status':42s} | {'Tris':5s} | "
        f"{'Exact0':6s} | {'h1e8(A/B)':9s} | {'hEps(A/B)':9s} | {'uvBow':5s} | {'foldB':5s} | {'TracePoly':9s}"
    )
    print(hdr)
    print("-" * len(hdr))
    for label, _, _, _ in DEFAULT_TARGETS:
        a = report["assets"][label]
        tA = a["tangent_evaluation"]["splitA"]
        tB = a["tangent_evaluation"]["splitB"]
        g = a["geometry_vs_uv"]
        tf = a["traceable_face"]
        tp = str(tf["poly_index"]) if tf else "none"
        obs_str = "n/a" if a["observed_in_supplied_warnings_log"] is None else ("yes" if a["observed_in_supplied_warnings_log"] else "no")
        pre_str = "yes" if a["preset_expected_warned_in_ue_import_log"] else "no"
        print(
            f"{label:14s} | {pre_str:7s} | {obs_str:6s} | {a['audit_status']:42s} | "
            f"{a['topology']['triangles']:5d} | {tA['tris_exact_zero_uv_det_f64']:6d} | "
            f"{tA['heuristic_1e8_cutoff_forced_zero_tangent_corners']:4d}/{tB['heuristic_1e8_cutoff_forced_zero_tangent_corners']:<4d} | "
            f"{tA['heuristic_flt_eps_cutoff_forced_zero_tangent_corners']:4d}/{tB['heuristic_flt_eps_cutoff_forced_zero_tangent_corners']:<4d} | "
            f"{g['uv_bowtie_quads_both_splits']:5d} | {g['folded_quads_both_splits']:5d} | {tp:9s}"
        )

    if not controls["all_passed"] or not report["regression_witnesses"]["all_passed"]:
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main())
