#!/usr/bin/env python3
"""Offline Keel ReactorCell plinth bevel proposal & rounded-capsule clearance runner.

Base revision: c91559ef1c7d29367ad0064d3cd1bf9396abd9c8
Scope: Offline geometry verification only (in-memory copy of exported FBX).
Does NOT modify any production mesh, Blender file, uasset, or C++ code.
Not a live defect report or runtime/visual/performance acceptance.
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
import zipfile
import zlib
from collections import Counter, defaultdict
from pathlib import Path

BASE_COMMIT = "c91559ef1c7d29367ad0064d3cd1bf9396abd9c8"
FBX_REL = "Art/Export/MapKit/SM_SB_Kit_KeelShell_ReactorCell.fbx"
EXPECTED_FBX_SHA256 = "7ffa382b2ddafb352a7199e43e469290d645f8939ecca4db34cf6410f5079ff3"
EXPECTED_LEAD61_ZIP_SHA256 = "fb3a3c65156a68abe241f7bbaddb8e11cedde4008654971633e199729d2bea52"
DEFAULT_LEAD61_ZIP = "/home/addversity/.hermes/kanban/boards/shieldbreak/attachments/t_d414fbe4/keel-reactor-point-c91559e.zip"

# Modeled upright rounded capsule (ShieldbreakCharacter.cpp:98 InitCapsuleSize(40.f, 92.f))
CAPSULE_R = 40.0
CAPSULE_HH = 92.0  # Spine segment Z in [R + lift, 2*HH - R + lift] = [40 + lift, 144 + lift]
BLOCK_HALF = 100.0  # 200 x 200 x 600 hidden solid blocks (ShieldbreakMapsData.cpp:115-120)

# Proposed symmetric, C1-smooth, plinth-only radial bevel profile:
#   For plinth (comp 0) vertices ONLY:
#     z <= Z_LO (8.5 cm)  -> scale = 1.0  (preserves full +-111.8875 cm flared stepped base)
#     z >= Z_HI (54.5 cm) -> scale = 1.0  (preserves upper collar & Z>=60.01 strut/core joins)
#     z in (Z_LO, Z_HI)   -> piecewise cubic smoothstep peaked at Z_PK (22.0 cm), max drop 4.5%
PROPOSED_PARAMS = {"z_lo": 8.5, "z_pk": 22.0, "z_hi": 54.5, "max_drop": 0.045}

# Offset/missed control: identical 4.5% smoothstep shifted +18.0 cm upward (misses the z=13..26 shoulder)
CONTROL_OFFSET_PARAMS = {"z_lo": 26.5, "z_pk": 40.0, "z_hi": 72.5, "max_drop": 0.045}

GAPS_CM = (0.0, 0.5, 1.0, 13.0)
LIFTS_CM = (0.0, 1.9, 2.4)  # 0.0=contact idealization; 1.9/2.4=UE5.8 CMC MIN/MAX_FLOOR_DIST inputs
SIDES = (
    ("+X", 0, +1.0),
    ("-X", 0, -1.0),
    ("+Y", 1, +1.0),
    ("-Y", 1, -1.0),
)


def sha256_bytes(data: bytes) -> str:
    return hashlib.sha256(data).hexdigest()


def parse_fbx_nodes(data: bytes, start: int, end: int):
    pos = start
    nodes = []
    while pos < end:
        end_offset, num_props, prop_list_len, name_len = struct.unpack_from("<IIIB", data, pos)
        if end_offset == 0 and num_props == 0 and prop_list_len == 0 and name_len == 0:
            break
        pos += 13
        name = data[pos:pos + name_len].decode("ascii", "replace")
        pos += name_len
        props = []
        p_end = pos + prop_list_len
        for _ in range(num_props):
            t = chr(data[pos])
            pos += 1
            if t == "Y":
                val, = struct.unpack_from("<h", data, pos)
                pos += 2
            elif t == "C":
                val = bool(data[pos])
                pos += 1
            elif t == "I":
                val, = struct.unpack_from("<i", data, pos)
                pos += 4
            elif t == "F":
                val, = struct.unpack_from("<f", data, pos)
                pos += 4
            elif t == "D":
                val, = struct.unpack_from("<d", data, pos)
                pos += 8
            elif t == "L":
                val, = struct.unpack_from("<q", data, pos)
                pos += 8
            elif t in ("S", "R"):
                slen, = struct.unpack_from("<I", data, pos)
                pos += 4
                val = data[pos:pos + slen]
                if t == "S":
                    val = val.decode("utf-8", "replace")
                pos += slen
            elif t in ("f", "d", "l", "i", "b"):
                arr_len, enc, comp_len = struct.unpack_from("<III", data, pos)
                pos += 12
                buf = data[pos:pos + comp_len]
                pos += comp_len
                if enc == 1:
                    buf = zlib.decompress(buf)
                fmt_map = {"f": "f", "d": "d", "l": "q", "i": "i", "b": "B"}
                val = struct.unpack("<" + str(arr_len) + fmt_map[t], buf)
            else:
                raise ValueError(f"Unsupported FBX property type {t!r}")
            props.append(val)
        if pos != p_end:
            raise ValueError(f"FBX property boundary mismatch at {pos} != {p_end}")
        children = parse_fbx_nodes(data, pos, end_offset) if pos < end_offset else []
        pos = end_offset
        nodes.append((name, props, children))
    return nodes


def find_all_nodes(nodes, target: str):
    out = []
    for n, p, c in nodes:
        if n == target:
            out.append((n, p, c))
        out.extend(find_all_nodes(c, target))
    return out


def child_map(children):
    d = defaultdict(list)
    for n, p, c in children:
        d[n].append((p, c))
    return d


def load_reactor_fbx(raw: bytes):
    assert raw.startswith(b"Kaydara FBX Binary  \x00"), "Not a binary FBX file"
    version = struct.unpack_from("<I", raw, 23)[0]
    assert version == 7400, f"Unexpected FBX version {version}"
    root = parse_fbx_nodes(raw, 27, len(raw))

    gs_props = {}
    for _, _, c in find_all_nodes(root, "GlobalSettings"):
        for pn, pp, pc in child_map(c)["Properties70"][0][1]:
            if pp:
                gs_props[pp[0]] = pp[4:] if len(pp) > 4 else pp[1:]

    objs = find_all_nodes(root, "Objects")[0][2]
    conns = find_all_nodes(root, "Connections")[0][2]

    models = []
    geoms = []
    mats = {}
    for n, p, c in objs:
        if n == "Geometry":
            geoms.append((p, c))
        elif n == "Material":
            mats[p[0]] = p[1].split("\x00")[0]
        elif n == "Model":
            cm = child_map(c)
            mprops = {}
            if "Properties70" in cm:
                for _, pp, _ in cm["Properties70"][0][1]:
                    if pp and pp[0] in ("Lcl Translation", "Lcl Rotation", "Lcl Scaling"):
                        mprops[pp[0]] = list(pp[4:])
            models.append({"id": p[0], "name": p[1].split("\x00")[0], "kind": p[2], "props": mprops})

    slot_names = []
    for _, p, _ in conns:
        if p[0] == "OO" and p[1] in mats:
            slot_names.append(mats[p[1]])

    assert len(geoms) == 1
    gcm = child_map(geoms[0][1])
    xyz = gcm["Vertices"][0][0][0]
    pvi = gcm["PolygonVertexIndex"][0][0][0]
    verts = [(xyz[i], xyz[i + 1], xyz[i + 2]) for i in range(0, len(xyz), 3)]

    polys = []
    cur = []
    for idx in pvi:
        if idx < 0:
            cur.append(~idx)
            polys.append(tuple(cur))
            cur = []
        else:
            cur.append(idx)

    lem_cm = child_map(gcm["LayerElementMaterial"][0][1])
    poly_mats = list(lem_cm["Materials"][0][0][0])
    assert len(poly_mats) == len(polys)

    # Connected components
    adj = defaultdict(set)
    for poly in polys:
        for a in poly:
            for b in poly:
                if a != b:
                    adj[a].add(b)
    vis = set()
    comps = []
    for vi in range(len(verts)):
        if vi not in vis:
            comp = []
            st = [vi]
            vis.add(vi)
            while st:
                u = st.pop()
                comp.append(u)
                for w in adj[u]:
                    if w not in vis:
                        vis.add(w)
                        st.append(w)
            comps.append(sorted(comp))

    v_to_comp = {}
    for ci, comp in enumerate(comps):
        for vi in comp:
            v_to_comp[vi] = ci

    tris = []
    tri_slot = []
    tri_comp = []
    for pi, poly in enumerate(polys):
        s = poly_mats[pi]
        ci = v_to_comp[poly[0]]
        for k in range(1, len(poly) - 1):
            tris.append((poly[0], poly[k], poly[k + 1]))
            tri_slot.append(s)
            tri_comp.append(ci)

    plinth_ci = [ci for ci, comp in enumerate(comps) if min(verts[i][2] for i in comp) < 5.0]
    assert plinth_ci == [0], f"Unexpected plinth component index: {plinth_ci}"

    return {
        "fbx_version": version,
        "global_settings": gs_props,
        "models": models,
        "slot_names": slot_names,
        "verts": verts,
        "polys": polys,
        "poly_mats": poly_mats,
        "tris": tris,
        "tri_slot": tri_slot,
        "tri_comp": tri_comp,
        "comps": comps,
        "plinth_ci": 0,
        "plinth_verts": set(comps[0]),
    }


def smoothstep(t: float) -> float:
    t = max(0.0, min(1.0, t))
    return t * t * (3.0 - 2.0 * t)


def make_scale_fn(z_lo: float, z_pk: float, z_hi: float, max_drop: float):
    def scale_fn(z: float) -> float:
        if z <= z_lo or z >= z_hi:
            return 1.0
        if z <= z_pk:
            w = smoothstep((z - z_lo) / (z_pk - z_lo))
        else:
            w = smoothstep((z_hi - z) / (z_hi - z_pk))
        return 1.0 - max_drop * w
    return scale_fn


def apply_plinth_profile(verts, plinth_verts: set[int], params: dict | None):
    if params is None:
        return list(verts)
    sfn = make_scale_fn(params["z_lo"], params["z_pk"], params["z_hi"], params["max_drop"])
    out = list(verts)
    for i in plinth_verts:
        x, y, z = verts[i]
        s = sfn(z)
        if s != 1.0:
            out[i] = (x * s, y * s, z)
    return out


# ---- Vector & exact geometry helpers ----

def vsub(a, b): return (a[0] - b[0], a[1] - b[1], a[2] - b[2])
def vadd(a, b): return (a[0] + b[0], a[1] + b[1], a[2] + b[2])
def vmul(a, s): return (a[0] * s, a[1] * s, a[2] * s)
def vdot(a, b): return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]
def vcross(a, b): return (a[1]*b[2] - a[2]*b[1], a[2]*b[0] - a[0]*b[2], a[0]*b[1] - a[1]*b[0])
def vnorm(a): return math.sqrt(vdot(a, a))


def closest_pt_tri_3d(p, a, b, c):
    ab = vsub(b, a)
    ac = vsub(c, a)
    ap = vsub(p, a)
    d1 = vdot(ab, ap)
    d2 = vdot(ac, ap)
    if d1 <= 0.0 and d2 <= 0.0:
        return a, "vert"
    bp = vsub(p, b)
    d3 = vdot(ab, bp)
    d4 = vdot(ac, bp)
    if d3 >= 0.0 and d4 <= d3:
        return b, "vert"
    vc = d1 * d4 - d3 * d2
    if vc <= 0.0 and d1 >= 0.0 and d3 <= 0.0:
        v = d1 / (d1 - d3)
        return vadd(a, vmul(ab, v)), "edge"
    cp = vsub(p, c)
    d5 = vdot(ab, cp)
    d6 = vdot(ac, cp)
    if d6 >= 0.0 and d5 <= d6:
        return c, "vert"
    vb = d5 * d2 - d1 * d6
    if vb <= 0.0 and d2 >= 0.0 and d6 <= 0.0:
        w = d2 / (d2 - d6)
        return vadd(a, vmul(ac, w)), "edge"
    va = d3 * d6 - d5 * d4
    if va <= 0.0 and (d4 - d3) >= 0.0 and (d5 - d6) >= 0.0:
        w = (d4 - d3) / ((d4 - d3) + (d5 - d6))
        return vadd(b, vmul(vsub(c, b), w)), "edge"
    denom = 1.0 / (va + vb + vc)
    v = vb * denom
    w = vc * denom
    return vadd(a, vadd(vmul(ab, v), vmul(ac, w))), "face"


def dist_pt_vseg_2d(px, pz, sx, za, zb):
    cz = min(max(pz, za), zb)
    return math.hypot(px - sx, pz - cz), (px, pz), cz


def dist_seg_vseg_2d(ax, az, bx, bz, sx, za, zb):
    dx, dz = bx - ax, bz - az
    if abs(dx) > 1e-12:
        t = (sx - ax) / dx
        if 0.0 <= t <= 1.0:
            iz = az + t * dz
            if za <= iz <= zb:
                return 0.0, (sx, iz), iz
    best = (1e18, None, None)
    for px, pz in ((ax, az), (bx, bz)):
        d, pt, cz = dist_pt_vseg_2d(px, pz, sx, za, zb)
        if d < best[0]:
            best = (d, pt, cz)
    denom = dx * dx + dz * dz
    for sz in (za, zb):
        t = max(0.0, min(1.0, ((sx - ax) * dx + (sz - az) * dz) / denom)) if denom > 1e-18 else 0.0
        qx, qz = ax + t * dx, az + t * dz
        d = math.hypot(qx - sx, qz - sz)
        if d < best[0]:
            best = (d, (qx, qz), sz)
    return best


def pt_in_tri_2d(px, pz, a, b, c):
    def sgn(p1, p2, p3):
        return (p1[0] - p3[0]) * (p2[1] - p3[1]) - (p2[0] - p3[0]) * (p1[1] - p3[1])
    d1 = sgn((px, pz), a, b)
    d2 = sgn((px, pz), b, c)
    d3 = sgn((px, pz), c, a)
    has_neg = (d1 < -1e-12) or (d2 < -1e-12) or (d3 < -1e-12)
    has_pos = (d1 > 1e-12) or (d2 > 1e-12) or (d3 > 1e-12)
    return not (has_neg and has_pos)


def clip_poly_halfspace(poly, fn):
    if not poly:
        return []
    out = []
    n = len(poly)
    for i in range(n):
        p1, p2 = poly[i], poly[(i + 1) % n]
        f1, f2 = fn(p1), fn(p2)
        if f1 >= -1e-12:
            out.append(p1)
        if (f1 > 1e-12 and f2 < -1e-12) or (f1 < -1e-12 and f2 > 1e-12):
            t = f1 / (f1 - f2)
            out.append((p1[0] + t * (p2[0] - p1[0]), p1[1] + t * (p2[1] - p1[1]), p1[2] + t * (p2[2] - p1[2])))
    return out


def dist_tri_swept_face(va, vb, vc, axis: int, sign: float, sx_abs: float, za: float, zb: float, t_lim: float = BLOCK_HALF):
    """Exact minimum 3D distance from triangle (va,vb,vc) to the swept capsule spine rectangle:
    {(n, t, z) : n = sx_abs, t in [-t_lim, t_lim], z in [za, zb]} in local (n, t, z) coords.
    Checks face interior, edges, and vertices. Returns (dist, (n, t, z), spine_z, feature_kind)."""
    def to_ntz(v):
        return (sign * v[axis], v[1 - axis], v[2])
    a, b, c = to_ntz(va), to_ntz(vb), to_ntz(vc)
    poly = clip_poly_halfspace([a, b, c], lambda p: p[1] + t_lim)
    poly = clip_poly_halfspace(poly, lambda p: t_lim - p[1])
    best = (1e18, None, None, None)
    if len(poly) >= 3:
        p0 = (poly[0][0], poly[0][2])
        for k in range(1, len(poly) - 1):
            p1 = (poly[k][0], poly[k][2])
            p2 = (poly[k + 1][0], poly[k + 1][2])
            for sz in (za, zb):
                if pt_in_tri_2d(sx_abs, sz, p0, p1, p2):
                    return 0.0, (sx_abs, poly[0][1], sz), sz, "face"
        for k in range(len(poly)):
            p, q = poly[k], poly[(k + 1) % len(poly)]
            d, pt_nz, cz = dist_seg_vseg_2d(p[0], p[2], q[0], q[2], sx_abs, za, zb)
            if d < best[0]:
                # Recover parameter u along segment p->q to get exact t coordinate
                dn, dz = q[0] - p[0], q[2] - p[2]
                denom = dn * dn + dz * dz
                u = ((pt_nz[0] - p[0]) * dn + (pt_nz[1] - p[2]) * dz) / denom if denom > 1e-18 else 0.0
                u = max(0.0, min(1.0, u))
                pt_t = p[1] + u * (q[1] - p[1])
                is_v = any(math.hypot(pt_nz[0] - o[0], pt_nz[1] - o[2]) < 1e-7 and abs(pt_t - o[1]) < 1e-6 for o in (a, b, c))
                best = (d, (pt_nz[0], pt_t, pt_nz[1]), cz, "vert" if is_v else "edge")
    if max(abs(a[1]), abs(b[1]), abs(c[1])) > t_lim:
        for tc in (-t_lim, t_lim):
            for sz in (za, zb):
                cp, kind = closest_pt_tri_3d((sx_abs, tc, sz), a, b, c)
                d = vnorm(vsub(cp, (sx_abs, tc, sz)))
                if d < best[0]:
                    best = (d, (cp[0], cp[1], cp[2]), sz, kind)
    return best


def dist_tri_to_fixed_vseg_3d(va, vb, vc, axis: int, sign: float, sx_abs: float, tc: float, za: float, zb: float):
    """Independent Method 2: Exact 3D triangle-to-vertical-segment distance at fixed tangent coord tc
    (using Ericson closest_pt_tri_3d + golden-section refinement along the vertical spine segment)."""
    def to_ntz(v):
        return (sign * v[axis], v[1 - axis], v[2])
    a, b, c = to_ntz(va), to_ntz(vb), to_ntz(vc)

    def eval_z(sz):
        cp, kind = closest_pt_tri_3d((sx_abs, tc, sz), a, b, c)
        return vnorm(vsub(cp, (sx_abs, tc, sz))), cp, kind

    # Convex function of sz on [za, zb]: golden-section search + endpoints
    gr = (math.sqrt(5.0) - 1.0) / 2.0
    lo, hi = za, zb
    c1 = hi - gr * (hi - lo)
    c2 = lo + gr * (hi - lo)
    f1 = eval_z(c1)[0]
    f2 = eval_z(c2)[0]
    for _ in range(42):
        if f1 < f2:
            hi, c2, f2 = c2, c1, f1
            c1 = hi - gr * (hi - lo)
            f1 = eval_z(c1)[0]
        else:
            lo, c1, f1 = c1, c2, f2
            c2 = lo + gr * (hi - lo)
            f2 = eval_z(c2)[0]
    best = (1e18, None, None, None)
    for sz in (za, zb, 0.5 * (lo + hi)):
        d, cp, kind = eval_z(sz)
        if d < best[0]:
            best = (d, (cp[0], cp[2]), sz, kind)
    return best


def eval_variant(mesh, verts_in, gap: float, lift: float, axis: int, sign: float, plinth_only: bool = False):
    sx = BLOCK_HALF + CAPSULE_R + gap
    za = CAPSULE_R + lift
    zb = 2.0 * CAPSULE_HH - CAPSULE_R + lift
    best_pen = -1e9
    best_rec = None
    tris = mesh["tris"]
    tri_comp = mesh["tri_comp"]
    for ti, (i0, i1, i2) in enumerate(tris):
        if plinth_only and tri_comp[ti] != 0:
            continue
        v0, v1, v2 = verts_in[i0], verts_in[i1], verts_in[i2]
        if max(sign * v0[axis], sign * v1[axis], sign * v2[axis]) < sx - CAPSULE_R - 20.0:
            continue
        d, pt, cz, kind = dist_tri_swept_face(v0, v1, v2, axis, sign, sx, za, zb)
        pen = CAPSULE_R - d
        if pen > best_pen:
            best_pen = pen
            best_rec = {
                "pen_cm": round(pen, 6),
                "clearance_cm": round(-pen, 6),
                "dist_to_spine_cm": round(d, 6),
                "feature": kind,
                "tri_index": ti,
                "comp_index": tri_comp[ti],
                "is_plinth": tri_comp[ti] == 0,
                "slot": mesh["slot_names"][mesh["tri_slot"][ti]],
                "point_nz": [round(pt[0], 6), round(pt[2], 6)],
                "point_ntz": [round(pt[0], 6), round(pt[1], 6), round(pt[2], 6)],
                "spine_z": round(cz, 6),
            }
    return best_rec


def eval_wrong_flat_cylinder(mesh, verts_in, gap: float, lift: float, axis: int, sign: float):
    """Deliberately wrong control: full-radius R40 flat-bottom cylinder Z in [lift, 2*HH + lift],
    swept along the block face t in [-100, 100]. Exact on clipped triangle faces, edges, and vertices."""
    sx = BLOCK_HALF + CAPSULE_R + gap
    z_min_cyl = lift
    z_max_cyl = 2.0 * CAPSULE_HH + lift
    best_pen = -1e9
    best_rec = None
    def to_ntz(v):
        return (sign * v[axis], v[1 - axis], v[2])
    for ti, (i0, i1, i2) in enumerate(mesh["tris"]):
        a, b, c = to_ntz(verts_in[i0]), to_ntz(verts_in[i1]), to_ntz(verts_in[i2])
        if max(a[0], b[0], c[0]) < sx - CAPSULE_R - 20.0:
            continue
        poly = clip_poly_halfspace([a, b, c], lambda p: p[1] + BLOCK_HALF)
        poly = clip_poly_halfspace(poly, lambda p: BLOCK_HALF - p[1])
        poly = clip_poly_halfspace(poly, lambda p: p[2] - z_min_cyl)
        poly = clip_poly_halfspace(poly, lambda p: z_max_cyl - p[2])
        if not poly:
            continue
        # Within t in [-100, 100] and z in [z_min_cyl, z_max_cyl], cylinder horizontal distance is |sx - n|
        for p in poly:
            pen = CAPSULE_R - abs(sx - p[0])
            if pen > best_pen:
                best_pen = pen
                best_rec = {
                    "pen_cm": round(pen, 6),
                    "clearance_cm": round(-pen, 6),
                    "tri_index": ti,
                    "is_plinth": mesh["tri_comp"][ti] == 0,
                    "point_nz": [round(p[0], 6), round(p[2], 6)],
                }
    return best_rec


def eval_45deg_corner(mesh, verts_in, gap: float, lift: float, sx_sign: float = 1.0, sy_sign: float = 1.0):
    """Exact rounded-capsule clearance hugging a block corner (+-100, +-100) at 45 deg."""
    off = (CAPSULE_R + gap) / math.sqrt(2.0)
    cx, cy = sx_sign * (BLOCK_HALF + off), sy_sign * (BLOCK_HALF + off)
    za, zb = CAPSULE_R + lift, 2.0 * CAPSULE_HH - CAPSULE_R + lift
    gr = (math.sqrt(5.0) - 1.0) / 2.0
    best_pen = -1e9
    best_pt = None
    for ti, (i0, i1, i2) in enumerate(mesh["tris"]):
        v0, v1, v2 = verts_in[i0], verts_in[i1], verts_in[i2]
        if max(sx_sign * v0[0], sx_sign * v1[0], sx_sign * v2[0]) < 50.0 or max(sy_sign * v0[1], sy_sign * v1[1], sy_sign * v2[1]) < 50.0:
            continue
        def eval_z(sz):
            cp, kind = closest_pt_tri_3d((cx, cy, sz), v0, v1, v2)
            return vnorm(vsub(cp, (cx, cy, sz))), cp, kind
        lo, hi = za, zb
        c1 = hi - gr * (hi - lo)
        c2 = lo + gr * (hi - lo)
        f1 = eval_z(c1)[0]
        f2 = eval_z(c2)[0]
        for _ in range(36):
            if f1 < f2:
                hi, c2, f2 = c2, c1, f1
                c1 = hi - gr * (hi - lo)
                f1 = eval_z(c1)[0]
            else:
                lo, c1, f1 = c1, c2, f2
                c2 = lo + gr * (hi - lo)
                f2 = eval_z(c2)[0]
        for sz in (za, zb, 0.5 * (lo + hi)):
            d, cp, kind = eval_z(sz)
            pen = CAPSULE_R - d
            if pen > best_pen:
                best_pen = pen
                best_pt = {
                    "pen_cm": round(pen, 6),
                    "clearance_cm": round(-pen, 6),
                    "feature": kind,
                    "tri_index": ti,
                    "is_plinth": mesh["tri_comp"][ti] == 0,
                    "point_xyz": [round(c, 4) for c in cp],
                }
    return best_pt


def verify_mesh_invariants(mesh, stock_verts, prop_verts):
    polys = mesh["polys"]
    tris = mesh["tris"]
    plinth_v = mesh["plinth_verts"]
    non_plinth_v = [i for i in range(len(stock_verts)) if i not in plinth_v]

    # Non-plinth bitwise invariance
    max_non_plinth_delta = 0.0
    changed_non_plinth = 0
    for i in non_plinth_v:
        if stock_verts[i] != prop_verts[i]:
            changed_non_plinth += 1
            d = vnorm(vsub(stock_verts[i], prop_verts[i]))
            if d > max_non_plinth_delta:
                max_non_plinth_delta = d

    # Plinth displacement stats
    plinth_changed = 0
    max_xy_delta = 0.0
    max_z_delta = 0.0
    changed_z_min = 1e9
    changed_z_max = -1e9
    for i in plinth_v:
        sx, sy, sz = stock_verts[i]
        px, py, pz = prop_verts[i]
        dz = abs(pz - sz)
        dxy = math.hypot(px - sx, py - sy)
        if dz > max_z_delta:
            max_z_delta = dz
        if dxy > 0.0 or dz > 0.0:
            plinth_changed += 1
            if dxy > max_xy_delta:
                max_xy_delta = dxy
            if sz < changed_z_min:
                changed_z_min = sz
            if sz > changed_z_max:
                changed_z_max = sz

    # Plinth topology & Euler characteristic
    plinth_polys = [p for p in polys if p[0] in plinth_v]
    dir_edges = Counter()
    undir_edges = Counter()
    for poly in plinth_polys:
        m = len(poly)
        for k in range(m):
            u, w = poly[k], poly[(k + 1) % m]
            dir_edges[(u, w)] += 1
            undir_edges[(min(u, w), max(u, w))] += 1
    non_manifold = sum(1 for c in undir_edges.values() if c != 2)
    orient_bad = sum(1 for (u, w), c in dir_edges.items() if c != 1 or dir_edges.get((w, u), 0) != 1)
    euler = len(plinth_v) - len(undir_edges) + len(plinth_polys)

    # Winding, signed volume, and face normal consistency on plinth
    def signed_vol(vlist, comp_idx):
        vol = 0.0
        for ti, (i0, i1, i2) in enumerate(tris):
            if mesh["tri_comp"][ti] != comp_idx:
                continue
            p0, p1, p2 = vlist[i0], vlist[i1], vlist[i2]
            vol += vdot(p0, vcross(p1, p2)) / 6.0
        return vol

    vol_stock = signed_vol(stock_verts, 0)
    vol_prop = signed_vol(prop_verts, 0)

    min_area_prop = 1e18
    min_normal_dot = 1.0
    flipped_tris = 0
    for ti, (i0, i1, i2) in enumerate(tris):
        if mesh["tri_comp"][ti] != 0:
            continue
        ns = vcross(vsub(stock_verts[i1], stock_verts[i0]), vsub(stock_verts[i2], stock_verts[i0]))
        np = vcross(vsub(prop_verts[i1], prop_verts[i0]), vsub(prop_verts[i2], prop_verts[i0]))
        as_ = 0.5 * vnorm(ns)
        ap_ = 0.5 * vnorm(np)
        if ap_ < min_area_prop:
            min_area_prop = ap_
        if as_ > 1e-12 and ap_ > 1e-12:
            ndot = vdot(ns, np) / (2.0 * as_ * 2.0 * ap_)
            if ndot < min_normal_dot:
                min_normal_dot = ndot
            if ndot <= 0.0:
                flipped_tris += 1

    # 8-fold symmetry check on proposed plinth
    sym_err = 0.0
    p_coords = [prop_verts[i] for i in plinth_v]
    for x, y, z in p_coords:
        for tx, ty in ((-x, y), (x, -y), (-x, -y), (y, x), (-y, x), (y, -x), (-y, -x)):
            best = min(math.sqrt((qx - tx) ** 2 + (qy - ty) ** 2 + (qz - z) ** 2) for qx, qy, qz in p_coords)
            if best > sym_err:
                sym_err = best

    # Bounds (full mesh and plinth)
    def bounds_of(vlist, idxs):
        xs = [vlist[i][0] for i in idxs]
        ys = [vlist[i][1] for i in idxs]
        zs = [vlist[i][2] for i in idxs]
        return {"x": [round(min(xs), 6), round(max(xs), 6)], "y": [round(min(ys), 6), round(max(ys), 6)], "z": [round(min(zs), 6), round(max(zs), 6)]}

    # Join zone check: plinth vertices with z >= 54.5 cm and non-plinth components touching z < 65 cm
    join_plinth_changed = sum(1 for i in plinth_v if stock_verts[i][2] >= 54.5 and stock_verts[i] != prop_verts[i])
    base_plinth_changed = sum(1 for i in plinth_v if stock_verts[i][2] <= 8.5 and stock_verts[i] != prop_verts[i])
    joining_comps = []
    for ci, comp in enumerate(mesh["comps"]):
        if ci == 0:
            continue
        low = [i for i in comp if stock_verts[i][2] < 65.0]
        if low:
            b = bounds_of(prop_verts, low)
            joining_comps.append({"comp": ci, "verts_below_65": len(low), "bounds": b})

    # Slot counts
    slot_poly = Counter()
    slot_tri = Counter()
    for poly, sm in zip(polys, mesh["poly_mats"]):
        sname = mesh["slot_names"][sm]
        slot_poly[sname] += 1
        slot_tri[sname] += len(poly) - 2

    return {
        "total_verts": len(prop_verts),
        "total_polys": len(polys),
        "total_tris": len(tris),
        "plinth_verts": len(plinth_v),
        "plinth_polys": len(plinth_polys),
        "plinth_tris": sum(len(p) - 2 for p in plinth_polys),
        "plinth_slot_only": sorted(set(mesh["slot_names"][mesh["tri_slot"][ti]] for ti in range(len(tris)) if mesh["tri_comp"][ti] == 0)),
        "slot_counts": {s: {"polys": slot_poly[s], "tris": slot_tri[s]} for s in mesh["slot_names"]},
        "non_plinth_changed_verts": changed_non_plinth,
        "non_plinth_max_delta_cm": max_non_plinth_delta,
        "plinth_changed_verts": plinth_changed,
        "plinth_base_changed_verts_z_le_8_5": base_plinth_changed,
        "plinth_top_join_changed_verts_z_ge_54_5": join_plinth_changed,
        "plinth_changed_z_band": [round(changed_z_min, 6), round(changed_z_max, 6)],
        "plinth_max_xy_delta_cm": round(max_xy_delta, 6),
        "plinth_max_z_delta_cm": round(max_z_delta, 6),
        "plinth_euler": euler,
        "plinth_non_manifold_edges": non_manifold,
        "plinth_orientation_mismatches": orient_bad,
        "plinth_signed_vol_stock_cm3": round(vol_stock, 3),
        "plinth_signed_vol_proposed_cm3": round(vol_prop, 3),
        "plinth_vol_delta_pct": round(100.0 * (vol_prop - vol_stock) / vol_stock, 4),
        "plinth_winding_sign_preserved": (vol_stock < 0) == (vol_prop < 0),
        "plinth_min_tri_area_cm2": round(min_area_prop, 6),
        "plinth_min_normal_dot_vs_stock": round(min_normal_dot, 6),
        "plinth_flipped_tris": flipped_tris,
        "plinth_8fold_sym_max_err_cm": round(sym_err, 9),
        "stock_full_bounds": bounds_of(stock_verts, range(len(stock_verts))),
        "proposed_full_bounds": bounds_of(prop_verts, range(len(prop_verts))),
        "stock_plinth_bounds": bounds_of(stock_verts, plinth_v),
        "proposed_plinth_bounds": bounds_of(prop_verts, plinth_v),
        "joining_non_plinth_comps": joining_comps,
    }


def extract_seam_profile(verts_in, plinth_v):
    pts = [verts_in[i] for i in plinth_v if verts_in[i][0] > 0.0 and abs(verts_in[i][1]) < 1.0]
    pts.sort(key=lambda p: p[2])
    return [(round(p[0], 6), round(p[2], 6)) for p in pts]


def write_section_svg(svg_path: Path, stock_seam, prop_seam, ctrl_seam, matrix):
    """Write a crisp, dimensioned before/after +X cross-section SVG (Z in [-4, 70], X in [82, 148])."""
    W, H = 980, 700
    pad_l, pad_r, pad_t, pad_b = 85, 290, 58, 65
    x_min, x_max = 82.0, 148.0
    z_min, z_max = -4.0, 70.0

    def sx(x): return pad_l + (x - x_min) / (x_max - x_min) * (W - pad_l - pad_r)
    def sz(z): return H - pad_b - (z - z_min) / (z_max - z_min) * (H - pad_t - pad_b)

    def polyline_pts(seam):
        # Anchor floor center edge at x=82, z=0.033 and top edge at x=82, z=61.968
        pts = [(82.0, seam[0][1])] + [(x, z) for x, z in seam if x >= 82.0] + [(82.0, seam[-1][1])]
        return " ".join(f"{sx(x):.2f},{sz(z):.2f}" for x, z in pts)

    def capsule_arc_path(gap, lift):
        xc = 140.0 + gap
        zc = 40.0 + lift
        pts = []
        # Bottom hemisphere from bottom (xc, lift) up left side to (100+gap, 40+lift) then up to z=70
        for deg in range(90, 181, 3):
            rad = math.radians(deg)
            px = xc + 40.0 * math.cos(rad)
            pz = zc - 40.0 * math.sin(rad)
            if x_min <= px <= x_max and z_min <= pz <= z_max:
                pts.append((px, pz))
        pts.append((100.0 + gap, min(z_max, 70.0)))
        return "M " + " L ".join(f"{sx(x):.2f},{sz(pz):.2f}" for x, pz in pts)

    lines = [
        f'<svg xmlns="http://www.w3.org/2000/svg" width="{W}" height="{H}" viewBox="0 0 {W} {H}" font-family="DejaVu Sans, Arial, sans-serif">',
        f'  <rect x="0" y="0" width="{W}" height="{H}" fill="#0f1318"/>',
        '  <text x="20" y="26" fill="#f1f5f9" font-size="16" font-weight="bold">Keel ReactorCell Plinth: Before vs Proposed vs Offset Control (+X Mid-Face Section, Y = 0 cm)</text>',
        '  <text x="20" y="44" fill="#94a3b8" font-size="11.5">Base c91559ef | Raw FBX 7ffa382b (14,752 tris, plinth comp 0: 1,504 tris M_ShellSteel) | Modeled R40 HH92 Rounded Capsule vs 200x200x600 Hidden Solid Block</text>',
    ]

    # Grid lines
    for gx in range(85, 146, 5):
        px = sx(gx)
        lines.append(f'  <line x1="{px:.1f}" y1="{sz(z_max):.1f}" x2="{px:.1f}" y2="{sz(z_min):.1f}" stroke="#1e293b" stroke-width="1"/>')
        if gx % 10 == 0 or gx in (95, 105, 115):
            lines.append(f'  <text x="{px:.1f}" y="{H - pad_b + 18}" fill="#94a3b8" font-size="10.5" text-anchor="middle">{gx}</text>')
    for gz in range(0, 71, 10):
        py = sz(gz)
        lines.append(f'  <line x1="{sx(x_min):.1f}" y1="{py:.1f}" x2="{sx(x_max):.1f}" y2="{py:.1f}" stroke="#1e293b" stroke-width="1"/>')
        lines.append(f'  <text x="{pad_l - 8}" y="{py + 4:.1f}" fill="#94a3b8" font-size="10.5" text-anchor="end">{gz}</text>')

    # Floor Z=0
    lines.append(f'  <rect x="{sx(x_min):.1f}" y="{sz(0):.1f}" width="{sx(x_max)-sx(x_min):.1f}" height="{sz(z_min)-sz(0):.1f}" fill="#1a222c"/>')
    lines.append(f'  <line x1="{sx(x_min):.1f}" y1="{sz(0):.1f}" x2="{sx(x_max):.1f}" y2="{sz(0):.1f}" stroke="#64748b" stroke-width="2"/>')
    lines.append(f'  <text x="{sx(146):.1f}" y="{sz(0)+14:.1f}" fill="#cbd5e1" font-size="10" text-anchor="end">Floor Z = 0.0 cm</text>')

    # Hidden solid block face X = 100
    lines.append(f'  <rect x="{sx(x_min):.1f}" y="{sz(z_max):.1f}" width="{sx(100)-sx(x_min):.1f}" height="{sz(0)-sz(z_max):.1f}" fill="#334155" fill-opacity="0.22"/>')
    lines.append(f'  <line x1="{sx(100):.1f}" y1="{sz(0):.1f}" x2="{sx(100):.1f}" y2="{sz(z_max):.1f}" stroke="#94a3b8" stroke-width="1.5" stroke-dasharray="6,4"/>')
    lines.append(f'  <text x="{sx(100)-4:.1f}" y="{sz(67):.1f}" fill="#cbd5e1" font-size="10" text-anchor="end">Hidden Solid X = 100 cm</text>')

    # Corner strut join zone (X <= 95.84, Z >= 60.03)
    lines.append(f'  <rect x="{sx(x_min):.1f}" y="{sz(z_max):.1f}" width="{sx(95.84)-sx(x_min):.1f}" height="{sz(60.03)-sz(z_max):.1f}" fill="#38bdf8" fill-opacity="0.18" stroke="#38bdf8" stroke-width="1" stroke-dasharray="3,2"/>')
    lines.append(f'  <text x="{sx(83):.1f}" y="{sz(64.5):.1f}" fill="#7dd3fc" font-size="9.5">Corner Strut Join (Z &gt;= 60.03, X &lt;= 95.84, UNCHANGED)</text>')

    # Unchanged lower/upper bands shading
    lines.append(f'  <line x1="{sx(x_min):.1f}" y1="{sz(8.5):.1f}" x2="{sx(120):.1f}" y2="{sz(8.5):.1f}" stroke="#475569" stroke-width="1" stroke-dasharray="2,3"/>')
    lines.append(f'  <line x1="{sx(x_min):.1f}" y1="{sz(54.5):.1f}" x2="{sx(120):.1f}" y2="{sz(54.5):.1f}" stroke="#475569" stroke-width="1" stroke-dasharray="2,3"/>')
    lines.append(f'  <text x="{sx(83):.1f}" y="{sz(4.2):.1f}" fill="#94a3b8" font-size="9.5">Unchanged base foot Z &lt;= 8.5 (X_max = 111.89 cm)</text>')
    lines.append(f'  <text x="{sx(83):.1f}" y="{sz(56.6):.1f}" fill="#94a3b8" font-size="9.5">Unchanged collar Z &gt;= 54.5</text>')

    # Wrong flat-bottom cylinder control line at gap=0
    lines.append(f'  <line x1="{sx(100):.1f}" y1="{sz(0):.1f}" x2="{sx(100):.1f}" y2="{sz(12):.1f}" stroke="#f43f5e" stroke-width="2" stroke-opacity="0.55"/>')

    # Capsule arcs
    lines.append(f'  <path d="{capsule_arc_path(0.0, 0.0)}" fill="none" stroke="#f59e0b" stroke-width="2.2"/>')
    lines.append(f'  <path d="{capsule_arc_path(0.5, 2.4)}" fill="none" stroke="#fbbf24" stroke-width="1.6" stroke-dasharray="5,3"/>')
    lines.append(f'  <path d="{capsule_arc_path(13.0, 0.0)}" fill="none" stroke="#64748b" stroke-width="1.4" stroke-dasharray="3,3"/>')

    # Profiles: Stock, Offset Control, Proposed
    lines.append(f'  <polyline points="{polyline_pts(stock_seam)}" fill="#ef4444" fill-opacity="0.12" stroke="#ef4444" stroke-width="2.4"/>')
    lines.append(f'  <polyline points="{polyline_pts(ctrl_seam)}" fill="none" stroke="#a855f7" stroke-width="1.9" stroke-dasharray="7,3"/>')
    lines.append(f'  <polyline points="{polyline_pts(prop_seam)}" fill="#22c55e" fill-opacity="0.14" stroke="#22c55e" stroke-width="2.6"/>')

    # Mark vertex 561 (104.0503, 29.6820) and proposed counterpart (100.0299, 29.6820)
    v561_x, v561_z = 104.0503, 29.6820
    p561_x = [x for x, z in prop_seam if abs(z - v561_z) < 0.01][0]
    lines.append(f'  <circle cx="{sx(v561_x):.2f}" cy="{sz(v561_z):.2f}" r="4.5" fill="#ef4444" stroke="#ffffff" stroke-width="1.2"/>')
    lines.append(f'  <circle cx="{sx(p561_x):.2f}" cy="{sz(v561_z):.2f}" r="4.5" fill="#22c55e" stroke="#ffffff" stroke-width="1.2"/>')
    lines.append(f'  <line x1="{sx(v561_x):.2f}" y1="{sz(v561_z):.2f}" x2="{sx(p561_x):.2f}" y2="{sz(v561_z):.2f}" stroke="#ffffff" stroke-width="1.2"/>')
    lines.append(f'  <text x="{sx(v561_x)+8:.1f}" y="{sz(v561_z)-6:.1f}" fill="#fca5a5" font-size="10">v561 stock (104.05, 29.68)</text>')
    lines.append(f'  <text x="{sx(p561_x)-8:.1f}" y="{sz(v561_z)+13:.1f}" fill="#86efac" font-size="10" text-anchor="end">v561 prop ({p561_x:.2f}, 29.68)</text>')

    # Mark max tuck at z=20.474
    s20 = [x for x, z in stock_seam if abs(z - 20.4735) < 0.05][0]
    p20 = [x for x, z in prop_seam if abs(z - 20.4735) < 0.05][0]
    lines.append(f'  <line x1="{sx(s20):.2f}" y1="{sz(20.4735):.2f}" x2="{sx(p20):.2f}" y2="{sz(20.4735):.2f}" stroke="#38bdf8" stroke-width="2"/>')
    lines.append(f'  <text x="{sx(s20)+8:.1f}" y="{sz(20.4735)+4:.1f}" fill="#7dd3fc" font-size="10">Max tuck: {s20:.2f} -&gt; {p20:.2f} ({p20-s20:+.2f} cm)</text>')

    # Axis labels
    lines.append(f'  <text x="{(sx(x_min)+sx(x_max))/2:.1f}" y="{H - 18}" fill="#e2e8f0" font-size="12" text-anchor="middle">Local +X coordinate from cell center (cm)</text>')
    lines.append(f'  <text x="24" y="{(sz(z_min)+sz(z_max))/2:.1f}" fill="#e2e8f0" font-size="12" text-anchor="middle" transform="rotate(-90 24 {(sz(z_min)+sz(z_max))/2:.1f})">Height Z above floor (cm)</text>')

    # Legend & dimension table on right panel
    lx = W - pad_r + 16
    lines.extend([
        f'  <rect x="{lx - 8}" y="58" width="270" height="577" rx="6" fill="#141b24" stroke="#334155" stroke-width="1"/>',
        f'  <text x="{lx}" y="80" fill="#f8fafc" font-size="12.5" font-weight="bold">Legend &amp; Key Dimensions (cm)</text>',
        f'  <line x1="{lx}" y1="98" x2="{lx+26}" y2="98" stroke="#ef4444" stroke-width="2.6"/><text x="{lx+34}" y="102" fill="#fca5a5" font-size="11">Stock plinth (c91559ef)</text>',
        f'  <line x1="{lx}" y1="118" x2="{lx+26}" y2="118" stroke="#22c55e" stroke-width="2.6"/><text x="{lx+34}" y="122" fill="#86efac" font-size="11">Proposed tight bevel (-4.5% peak)</text>',
        f'  <line x1="{lx}" y1="138" x2="{lx+26}" y2="138" stroke="#a855f7" stroke-width="2.0" stroke-dasharray="7,3"/><text x="{lx+34}" y="142" fill="#d8b4fe" font-size="11">Offset/missed control (+18 cm Z)</text>',
        f'  <line x1="{lx}" y1="158" x2="{lx+26}" y2="158" stroke="#f59e0b" stroke-width="2.2"/><text x="{lx+34}" y="162" fill="#fcd34d" font-size="11">R40 capsule: gap=0, lift=0 (worst)</text>',
        f'  <line x1="{lx}" y1="178" x2="{lx+26}" y2="178" stroke="#fbbf24" stroke-width="1.6" stroke-dasharray="5,3"/><text x="{lx+34}" y="182" fill="#fde68a" font-size="11">R40 capsule: gap=0.5, lift=2.4 (#61)</text>',
        f'  <line x1="{lx}" y1="198" x2="{lx+26}" y2="198" stroke="#64748b" stroke-width="1.4" stroke-dasharray="3,3"/><text x="{lx+34}" y="202" fill="#94a3b8" font-size="11">R40 capsule: gap=13, lift=0 (far)</text>',
        f'  <text x="{lx}" y="232" fill="#f8fafc" font-size="11.5" font-weight="bold">Profile Formula (Plinth Comp 0 Only)</text>',
        f'  <text x="{lx}" y="250" fill="#cbd5e1" font-size="10">s(z) = 1 - 0.045 * w(z)  on X &amp; Y</text>',
        f'  <text x="{lx}" y="266" fill="#cbd5e1" font-size="10">z &lt;= 8.5 cm:   s = 1.000 (unchanged)</text>',
        f'  <text x="{lx}" y="282" fill="#cbd5e1" font-size="10">z = 22.0 cm:   s = 0.955 (peak tuck)</text>',
        f'  <text x="{lx}" y="298" fill="#cbd5e1" font-size="10">z &gt;= 54.5 cm:  s = 1.000 (unchanged)</text>',
        f'  <text x="{lx}" y="314" fill="#cbd5e1" font-size="10">C1 cubic smoothstep; Z unchanged</text>',
        f'  <text x="{lx}" y="344" fill="#f8fafc" font-size="11.5" font-weight="bold">Seam Table (Z, Stock -&gt; Proposed)</text>',
        f'  <text x="{lx}" y="362" fill="#94a3b8" font-size="10" font-family="DejaVu Sans Mono, monospace">  Z(cm)  Stock    Prop    Delta</text>',
    ])
    key_zs = [3.759, 8.206, 13.999, 20.474, 29.682, 42.805, 54.604, 60.037]
    yy = 378
    for kz in key_zs:
        sx_v = min(stock_seam, key=lambda p: abs(p[1] - kz))[0]
        px_v = min(prop_seam, key=lambda p: abs(p[1] - kz))[0]
        lines.append(f'  <text x="{lx}" y="{yy}" fill="#e2e8f0" font-size="10" font-family="DejaVu Sans Mono, monospace">{kz:6.2f} {sx_v:7.2f} {px_v:7.2f} {px_v - sx_v:+7.2f}</text>')
        yy += 16
    st_00 = matrix["stock"]["+X"]["gap=0_lift=0"]["plinth"]
    st_61 = matrix["stock"]["+X"]["gap=0.5_lift=2.4"]["plinth"]
    ct_00 = matrix["control_offset_high"]["+X"]["gap=0_lift=0"]["plinth"]
    pr_00 = matrix["proposed"]["+X"]["gap=0_lift=0"]["plinth"]
    pr_61 = matrix["proposed"]["+X"]["gap=0.5_lift=2.4"]["plinth"]
    pf_00 = matrix["proposed"]["+X"]["gap=0_lift=0"]["full_mesh"]
    lines.extend([
        f'  <text x="{lx}" y="{yy+14}" fill="#f8fafc" font-size="11.5" font-weight="bold">Swept Face/Edge Penetration (+ = in)</text>',
        f'  <text x="{lx}" y="{yy+32}" fill="#fca5a5" font-size="10">Stock (0, 0):       {st_00["pen_cm"]:+.4f} cm ({st_00["feature"]})</text>',
        f'  <text x="{lx}" y="{yy+48}" fill="#fca5a5" font-size="10">Stock (0.5, 2.4):   {st_61["pen_cm"]:+.4f} cm ({st_61["feature"]})</text>',
        f'  <text x="{lx}" y="{yy+64}" fill="#d8b4fe" font-size="10">Offset ctrl (0, 0): {ct_00["pen_cm"]:+.4f} cm (miss)</text>',
        f'  <text x="{lx}" y="{yy+80}" fill="#86efac" font-size="10">Proposed (0, 0):    {pr_00["pen_cm"]:+.4f} cm (plinth)</text>',
        f'  <text x="{lx}" y="{yy+96}" fill="#86efac" font-size="10">Proposed (0.5,2.4): {pr_61["pen_cm"]:+.4f} cm (plinth)</text>',
        f'  <text x="{lx}" y="{yy+112}" fill="#94a3b8" font-size="9.5">All 4 sides (+/-X, +/-Y) identical.</text>',
        f'  <text x="{lx}" y="{yy+126}" fill="#94a3b8" font-size="9.5">Full mesh hoop Z=100: {pf_00["pen_cm"]:+.4f} cm (0,0).</text>',
        '</svg>',
    ])
    svg_path.write_text("\n".join(lines) + "\n", encoding="utf-8")


def reproduce_lead61(repo: Path, zip_path: Path, scratch_dir: Path):
    if not zip_path.exists():
        return {"present": False, "error": f"Zip not found at {zip_path}"}
    zbytes = zip_path.read_bytes()
    zsha = sha256_bytes(zbytes)
    assert zsha == EXPECTED_LEAD61_ZIP_SHA256, f"Lead #61 zip SHA mismatch: {zsha}"
    scratch_dir.mkdir(parents=True, exist_ok=True)
    with zipfile.ZipFile(zip_path, "r") as zf:
        zf.extractall(scratch_dir)
        members = zf.namelist()

    # Verify SHA256SUMS
    sums = {}
    for line in (scratch_dir / "SHA256SUMS").read_text(encoding="utf-8").splitlines():
        if line.strip():
            h, fname = line.split()
            sums[fname] = h
    member_checks = {}
    for fname, exp_h in sums.items():
        actual_h = sha256_bytes((scratch_dir / fname).read_bytes())
        assert actual_h == exp_h, f"Member {fname} SHA mismatch"
        member_checks[fname] = {"sha256": actual_h, "ok": True}

    script_path = scratch_dir / "reactor-point0445.py"
    cmd = ["timeout", "-k", "1s", "10s", "nice", "-n", "19", sys.executable, "-I", "-B", str(script_path)]
    proc = subprocess.run(cmd, cwd=str(repo), capture_output=True)
    assert proc.returncode == 0, f"Lead #61 replay failed: {proc.stderr.decode()}"

    archived_bytes = (scratch_dir / "reactor-point0445.log").read_bytes()
    replayed_bytes = proc.stdout
    exact_except_lf = (replayed_bytes == archived_bytes + b"\n")
    assert exact_except_lf, "Lead #61 replay differed beyond final LF"

    # Extract point 561 at gap=0.5, lift=2.4
    p561_row = None
    for line in replayed_bytes.decode("utf-8").splitlines()[1:]:
        row = json.loads(line)
        if row["gap"] == 0.5 and row["lift"] == 2.4:
            p561_row = row
    assert p561_row and p561_row["index"] == 561 and p561_row["point_inside_by_cm"] == 1.395201

    return {
        "present": True,
        "zip_path": str(zip_path),
        "zip_sha256": zsha,
        "zip_bytes": len(zbytes),
        "members": members,
        "member_checks": member_checks,
        "replay_cmd": " ".join(cmd),
        "replay_exit_code": proc.returncode,
        "archived_log_bytes": len(archived_bytes),
        "replayed_log_bytes": len(replayed_bytes),
        "exact_except_final_lf": exact_except_lf,
        "point_561_gap0_5_lift2_4": p561_row,
    }


def verify_layout_and_solids(repo: Path):
    maps_cpp = (repo / "Source/Shieldbreak/Game/ShieldbreakMapsData.cpp").read_text(encoding="utf-8")
    keel_sec = maps_cpp.split("void BuildKeel")[1].split("void Build")[0]
    blocks = []
    for m in re.finditer(
        r'L\.Blocks\.Add\(\{\s*FVector\(([^,]+),\s*([^,]+),\s*([^)]+)\),\s*FVector\(([^,]+),\s*([^,]+),\s*([^)]+)\).*?TEXT\("([^"]+)"\)',
        keel_sec,
    ):
        vals = [float(x.replace("f", "")) for x in m.groups()[:6]]
        blocks.append({"min": vals[:3], "max": vals[3:6], "style": m.group(7)})

    arena_cpp = (repo / "Source/Shieldbreak/Game/ShieldbreakArena.cpp").read_text(encoding="utf-8")
    cell_centers = [(500.0, -2800.0), (250.0, -2367.0), (-250.0, -2367.0), (-500.0, -2800.0), (-250.0, -3233.0), (250.0, -3233.0)]
    matched_blocks = []
    for bi, b in enumerate(blocks):
        sz = [b["max"][k] - b["min"][k] for k in range(3)]
        mid = [(b["min"][k] + b["max"][k]) * 0.5 for k in range(3)]
        for ci, (cx, cy) in enumerate(cell_centers):
            if math.hypot(mid[0] - cx, mid[1] - cy) < 50.0 and abs(sz[0] - 200.0) < 5.0 and abs(sz[1] - 200.0) < 5.0 and abs(sz[2] - 600.0) < 5.0:
                matched_blocks.append({"cell_index": ci, "block_index": bi, "center": [cx, cy], "min": b["min"], "max": b["max"], "size": sz, "style": b["style"]})
    assert len(matched_blocks) == 6

    # Minimum clear gap between adjacent reactor blocks & nearby non-reactor blocks
    adj_gaps = []
    for i in range(6):
        b1 = matched_blocks[i]
        for j in range(i + 1, 6):
            b2 = matched_blocks[j]
            dx = max(b1["min"][0] - b2["max"][0], b2["min"][0] - b1["max"][0], 0.0)
            dy = max(b1["min"][1] - b2["max"][1], b2["min"][1] - b1["max"][1], 0.0)
            adj_gaps.append(math.hypot(dx, dy))

    nearby = []
    cell_bis = {m["block_index"] for m in matched_blocks}
    for bi, b in enumerate(blocks):
        if bi in cell_bis or (b["style"] in ("floor", "dark") and (b["max"][0] - b["min"][0]) > 5000):
            continue
        dmin = 1e9
        for m in matched_blocks:
            dx = max(b["min"][0] - m["max"][0], m["min"][0] - b["max"][0], 0.0)
            dy = max(b["min"][1] - m["max"][1], m["min"][1] - b["max"][1], 0.0)
            d = math.hypot(dx, dy)
            if d < dmin:
                dmin = d
        if dmin < 400.0:
            nearby.append({"block_index": bi, "style": b["style"], "min": b["min"], "max": b["max"], "min_xy_gap_cm": round(dmin, 2)})

    # Run Design/maps/shieldbreak_maps.py --check
    chk = subprocess.run([sys.executable, "Design/maps/shieldbreak_maps.py", "--check"], cwd=str(repo), capture_output=True, text=True)
    assert chk.returncode == 0, f"shieldbreak_maps.py --check failed: {chk.stderr}"

    mapart_cpp = (repo / "Source/Shieldbreak/Game/ShieldbreakMapArt.cpp").read_text(encoding="utf-8")
    char_cpp = (repo / "Source/Shieldbreak/Player/ShieldbreakCharacter.cpp").read_text(encoding="utf-8")
    depth_py = (repo / "Art/blender/build_keel_depth.py").read_text(encoding="utf-8")

    gates = {
        "arena_keel_shell_gate": '!FParse::Param(FCommandLine::Get(), TEXT("SBNoKeelShell"))' in arena_cpp
            and '!FParse::Param(FCommandLine::Get(), TEXT("SBNoKeelAlienSlice"))' in arena_cpp
            and 'LoadKeelShell(TEXT("WallBay")) != nullptr' in arena_cpp,
        "arena_depth_gate": 'FParse::Param(FCommandLine::Get(), TEXT("SBNoKeelDepth"))' in arena_cpp
            and 'GetNetMode() == NM_DedicatedServer' in arena_cpp,
        "arena_reactor_cell_no_collision_and_no_shadow": 'Set->SetCollisionEnabled(ECollisionEnabled::NoCollision);' in arena_cpp
            and 'Set->SetCastShadow(false);' in arena_cpp
            and 'Set->bAffectDistanceFieldLighting = false;' in arena_cpp,
        "arena_hides_pylon_blocks_when_reactorcell_loads": 'LoadKeelShell(TEXT("ReactorCell"))' in arena_cpp
            and 'Pieces[Index]->bAffectIndirectLightingWhileHidden = true;' in arena_cpp
            and 'Pieces[Index]->SetVisibility(false);' in arena_cpp,
        "arena_dressed_skips_pylon_cladding": 'const bool bPylon = FMath::IsNearlyEqual(Size.X, 200.f, 5.f)' in arena_cpp,
        "mapart_depth_cells_fallback_gate": 'DoesPackageExist(TEXT("/Game/Shieldbreak/Art/MapKit/SM_SB_Kit_KeelShell_ReactorCell"))' in mapart_cpp
            and 'bAlienPylons ? TEXT("AlienPylon") : TEXT("ReactorPylon")' in mapart_cpp,
        "character_capsule_r40_hh92": 'GetCapsuleComponent()->InitCapsuleSize(40.f, 92.f);' in char_cpp,
        "blender_stock_plinth_loft_present": '[_ring(112, 112, 34, 0), _ring(112, 112, 34, 14), _ring(104, 104, 30, 26),' in depth_py,
    }
    assert all(gates.values()), f"Route/mesh gate check failed: {gates}"

    return {
        "keel_total_blocks": len(blocks),
        "floor_block_top_z": blocks[0]["max"][2],
        "matched_reactor_blocks": matched_blocks,
        "min_inter_cell_block_gap_cm": round(min(adj_gaps), 2),
        "nearby_solids_within_400cm": nearby,
        "maps_check_exit_code": chk.returncode,
        "maps_check_stdout": chk.stdout.strip(),
        "route_and_mesh_gates": gates,
    }


def main():
    ap = argparse.ArgumentParser(description="Verify Keel ReactorCell plinth bevel proposal offline.")
    ap.add_argument("--repo", default=".", help="Repository root containing base commit c91559ef")
    ap.add_argument("--lead61-zip", default=DEFAULT_LEAD61_ZIP, help="Path to Lead #61 attachment zip")
    ap.add_argument("--out-dir", default="docs/playtests/keel-reactor-lip", help="Output directory for JSON/SVG evidence")
    ap.add_argument("--scratch-dir", default=os.environ.get("TMPDIR", "/tmp") + "/keel_reactor_lip_replay", help="Scratch dir for zip unpack")
    ap.add_argument("--skip-lead61", action="store_true", help="Skip Lead #61 zip replay (when zip unavailable)")
    args = ap.parse_args()

    repo = Path(args.repo).resolve()
    out_dir = (repo / args.out_dir).resolve()
    out_dir.mkdir(parents=True, exist_ok=True)

    # Verify raw FBX from working tree AND git base commit match exact SHA256
    fbx_file = repo / FBX_REL
    raw_disk = fbx_file.read_bytes()
    sha_disk = sha256_bytes(raw_disk)
    assert sha_disk == EXPECTED_FBX_SHA256, f"Disk FBX SHA mismatch: {sha_disk}"
    raw_git = subprocess.check_output(["git", "show", f"{BASE_COMMIT}:{FBX_REL}"], cwd=str(repo), timeout=10)
    assert sha256_bytes(raw_git) == EXPECTED_FBX_SHA256, "Git base commit FBX SHA mismatch"

    mesh = load_reactor_fbx(raw_disk)
    stock_verts = mesh["verts"]
    prop_verts = apply_plinth_profile(stock_verts, mesh["plinth_verts"], PROPOSED_PARAMS)
    ctrl_verts = apply_plinth_profile(stock_verts, mesh["plinth_verts"], CONTROL_OFFSET_PARAMS)

    variants = {
        "stock": stock_verts,
        "proposed": prop_verts,
        "control_offset_high": ctrl_verts,
    }

    # Evaluate full matrix: 3 variants x 4 sides x 4 gaps x 3 lifts (plinth-only + full mesh)
    matrix = {}
    for vname, vlist in variants.items():
        matrix[vname] = {}
        for sname, axis, sign in SIDES:
            matrix[vname][sname] = {}
            for gap in GAPS_CM:
                for lift in LIFTS_CM:
                    key = f"gap={gap:g}_lift={lift:g}"
                    pl = eval_variant(mesh, vlist, gap, lift, axis, sign, plinth_only=True)
                    full = eval_variant(mesh, vlist, gap, lift, axis, sign, plinth_only=False)
                    matrix[vname][sname][key] = {"plinth": pl, "full_mesh": full}

    # Independent Method 2 cross-check on BOTH the exact Method-1 witness tangent t AND fixed Y=0 section
    method2_crosscheck = {}
    method2_max_abs_diff = 0.0
    for vname, vlist in variants.items():
        method2_crosscheck[vname] = {}
        for sname, axis, sign in SIDES:
            for gap, lift in ((0.0, 0.0), (0.5, 2.4), (1.0, 2.4), (13.0, 0.0)):
                k_m1 = f"gap={gap:g}_lift={lift:g}"
                m1_rec = matrix[vname][sname][k_m1]["plinth"]
                t_wit = m1_rec["point_ntz"][1]
                sx = BLOCK_HALF + CAPSULE_R + gap
                za = CAPSULE_R + lift
                zb = 2.0 * CAPSULE_HH - CAPSULE_R + lift

                def run_m2_at(tc_val):
                    best_pen = -1e9
                    best_kind = None
                    for ti, (i0, i1, i2) in enumerate(mesh["tris"]):
                        if mesh["tri_comp"][ti] != 0:
                            continue
                        v0, v1, v2 = vlist[i0], vlist[i1], vlist[i2]
                        if max(sign * v0[axis], sign * v1[axis], sign * v2[axis]) < sx - CAPSULE_R - 20.0:
                            continue
                        d, pt, cz, kind = dist_tri_to_fixed_vseg_3d(v0, v1, v2, axis, sign, sx, tc_val, za, zb)
                        pen = CAPSULE_R - d
                        if pen > best_pen:
                            best_pen = pen
                            best_kind = kind
                    return round(best_pen, 6), best_kind

                m2_wit_pen, m2_wit_kind = run_m2_at(t_wit)
                m2_y0_pen, m2_y0_kind = (m2_wit_pen, m2_wit_kind) if abs(t_wit) < 1e-6 else run_m2_at(0.0)
                diff = abs(m1_rec["pen_cm"] - m2_wit_pen)
                if diff > method2_max_abs_diff:
                    method2_max_abs_diff = diff
                assert m2_y0_pen <= m1_rec["pen_cm"] + 1e-5, f"Y=0 exceeded swept M1 on {vname} {sname} {k_m1}"
                method2_crosscheck[vname][f"{sname}_{k_m1}"] = {
                    "witness_t_cm": round(t_wit, 6),
                    "m1_swept_pen_cm": m1_rec["pen_cm"],
                    "m2_at_witness_t_pen_cm": m2_wit_pen,
                    "m2_at_witness_t_feature": m2_wit_kind,
                    "abs_diff_cm": round(diff, 9),
                    "m2_fixed_y0_pen_cm": m2_y0_pen,
                    "m2_fixed_y0_feature": m2_y0_kind,
                }
    assert method2_max_abs_diff < 1e-5, f"Method 1 vs Method 2 mismatch: {method2_max_abs_diff}"

    # Deliberately wrong flat-bottom cylinder control (gap=0, lift=0 and gap=0.5, lift=2.4 on +X)
    wrong_cylinder = {}
    for vname, vlist in variants.items():
        wrong_cylinder[vname] = {
            "gap=0_lift=0": eval_wrong_flat_cylinder(mesh, vlist, 0.0, 0.0, 0, +1.0),
            "gap=0.5_lift=2.4": eval_wrong_flat_cylinder(mesh, vlist, 0.5, 2.4, 0, +1.0),
        }
    # Deliberately wrong flat-bottom cylinder must report severe false penetration (~11.89 cm at gap=0)
    # on BOTH stock and proposed because the base foot Z<=8.5 is intentionally preserved at X=111.89 cm.
    assert wrong_cylinder["stock"]["gap=0_lift=0"]["pen_cm"] > 11.0
    assert wrong_cylinder["proposed"]["gap=0_lift=0"]["pen_cm"] > 11.0

    # 45-degree corner clearance check (all 4 corners at gap=0, lift=0 and gap=0.5, lift=2.4)
    corner_check = {}
    for vname, vlist in variants.items():
        corner_check[vname] = {
            "gap=0_lift=0": {
                f"({sx:+d},{sy:+d})": eval_45deg_corner(mesh, vlist, 0.0, 0.0, float(sx), float(sy))
                for sx, sy in ((1, 1), (-1, 1), (1, -1), (-1, -1))
            },
            "gap=0.5_lift=2.4": {
                f"({sx:+d},{sy:+d})": eval_45deg_corner(mesh, vlist, 0.5, 2.4, float(sx), float(sy))
                for sx, sy in ((1, 1), (-1, 1), (1, -1), (-1, -1))
            },
        }

    invariants = verify_mesh_invariants(mesh, stock_verts, prop_verts)
    layout_info = verify_layout_and_solids(repo)
    lead61_info = {"skipped": True} if args.skip_lead61 else reproduce_lead61(repo, Path(args.lead61_zip), Path(args.scratch_dir))

    # Symmetry check across all 4 sides for every (variant, gap, lift)
    four_side_spread = {}
    for vname in variants:
        max_spread = 0.0
        for gap in GAPS_CM:
            for lift in LIFTS_CM:
                key = f"gap={gap:g}_lift={lift:g}"
                vals = [matrix[vname][s][key]["plinth"]["pen_cm"] for s, _, _ in SIDES]
                spread = max(vals) - min(vals)
                if spread > max_spread:
                    max_spread = spread
        four_side_spread[vname] = round(max_spread, 6)

    # Assert key acceptance invariants for the offline proposal
    assert invariants["non_plinth_changed_verts"] == 0
    assert invariants["plinth_base_changed_verts_z_le_8_5"] == 0
    assert invariants["plinth_top_join_changed_verts_z_ge_54_5"] == 0
    assert invariants["plinth_euler"] == 2
    assert invariants["plinth_non_manifold_edges"] == 0
    assert invariants["plinth_orientation_mismatches"] == 0
    assert invariants["plinth_flipped_tris"] == 0
    assert invariants["plinth_winding_sign_preserved"] is True
    # Proposed clears on all 4 sides for every tested (gap, lift), while stock & offset control fail at gap=0/0.5/1
    for sname, _, _ in SIDES:
        for gap in GAPS_CM:
            for lift in LIFTS_CM:
                key = f"gap={gap:g}_lift={lift:g}"
                prop_pen = matrix["proposed"][sname][key]["plinth"]["pen_cm"]
                stock_pen = matrix["stock"][sname][key]["plinth"]["pen_cm"]
                assert prop_pen < 0.0, f"Proposed penetrated on {sname} {key}: {prop_pen}"
                assert prop_pen <= stock_pen + 1e-6, f"Proposed worse than stock on {sname} {key}"
                if gap <= 1.0:
                    assert matrix["stock"][sname][key]["plinth"]["pen_cm"] > 0.0
                    assert matrix["control_offset_high"][sname][key]["plinth"]["pen_cm"] > 0.0
                else:
                    assert matrix["stock"][sname][key]["plinth"]["pen_cm"] < 0.0

    # Write dimensioned before/after SVG
    stock_seam = extract_seam_profile(stock_verts, mesh["plinth_verts"])
    prop_seam = extract_seam_profile(prop_verts, mesh["plinth_verts"])
    ctrl_seam = extract_seam_profile(ctrl_verts, mesh["plinth_verts"])
    svg_path = out_dir / "plinth_section_before_after.svg"
    write_section_svg(svg_path, stock_seam, prop_seam, ctrl_seam, matrix)

    report = {
        "base_commit": BASE_COMMIT,
        "fbx_rel": FBX_REL,
        "fbx_sha256": sha_disk,
        "fbx_bytes": len(raw_disk),
        "fbx_version": mesh["fbx_version"],
        "fbx_global_settings": mesh["global_settings"],
        "fbx_models": mesh["models"],
        "capsule_model": {
            "radius_cm": CAPSULE_R,
            "half_height_cm": CAPSULE_HH,
            "source": "Source/Shieldbreak/Player/ShieldbreakCharacter.cpp:98",
            "floor_lifts_cm": list(LIFTS_CM),
            "floor_lift_note": "0.0=contact idealization; 1.9/2.4=UE5.8 CharacterMovementComponent.cpp:98-99 MIN/MAX_FLOOR_DIST modeling inputs, not observed play",
        },
        "profile_params": {
            "proposed": PROPOSED_PARAMS,
            "control_offset_high": CONTROL_OFFSET_PARAMS,
        },
        "lead61_reproduction": lead61_info,
        "layout_and_solids": layout_info,
        "invariants": invariants,
        "four_side_max_spread_cm": four_side_spread,
        "seam_profiles_plus_x": {
            "stock": stock_seam,
            "proposed": prop_seam,
            "control_offset_high": ctrl_seam,
        },
        "matrix_swept": matrix,
        "method2_fixed_y0_crosscheck": method2_crosscheck,
        "method2_max_abs_diff_cm": round(method2_max_abs_diff, 9),
        "wrong_flat_cylinder_control": wrong_cylinder,
        "corner_45deg_check": corner_check,
        "artifacts": {
            "svg": str(svg_path.relative_to(repo)),
            "svg_sha256": sha256_bytes(svg_path.read_bytes()),
        },
    }

    json_path = out_dir / "reactor_plinth_study.json"
    json_path.write_text(json.dumps(report, indent=2, sort_keys=False) + "\n", encoding="utf-8")

    # Concise stdout summary
    print(f"FBX SHA256: {sha_disk} ({len(raw_disk)} bytes, FBX {mesh['fbx_version']})")
    print(f"Mesh: {invariants['total_verts']}v / {invariants['total_polys']}p / {invariants['total_tris']}t, 7 slots; plinth comp 0: {invariants['plinth_verts']}v / {invariants['plinth_polys']}p / {invariants['plinth_tris']}t ({invariants['plinth_slot_only']})")
    print(f"Invariants: non_plinth_changed={invariants['non_plinth_changed_verts']}, base_z<=8.5_changed={invariants['plinth_base_changed_verts_z_le_8_5']}, top_z>=54.5_changed={invariants['plinth_top_join_changed_verts_z_ge_54_5']}, euler={invariants['plinth_euler']}, non_manifold={invariants['plinth_non_manifold_edges']}, orient_bad={invariants['plinth_orientation_mismatches']}, flipped={invariants['plinth_flipped_tris']}, max_xy_delta={invariants['plinth_max_xy_delta_cm']} cm")
    print(f"4-side max spread (cm): {four_side_spread}")
    print("\n+X Swept Penetration (+ = inside R40 HH92 capsule, - = clear outside):")
    print(f"{'gap':>5} {'lift':>5} | {'stock_plinth':>13} {'prop_plinth':>13} {'prop_full':>13} {'ctrl_offset':>13}")
    for gap in GAPS_CM:
        for lift in LIFTS_CM:
            k = f"gap={gap:g}_lift={lift:g}"
            sp = matrix["stock"]["+X"][k]["plinth"]["pen_cm"]
            pp = matrix["proposed"]["+X"][k]["plinth"]["pen_cm"]
            pf = matrix["proposed"]["+X"][k]["full_mesh"]["pen_cm"]
            cp = matrix["control_offset_high"]["+X"][k]["plinth"]["pen_cm"]
            print(f"{gap:5.1f} {lift:5.1f} | {sp:+13.6f} {pp:+13.6f} {pf:+13.6f} {cp:+13.6f}")
    print(f"\nMethod 1 vs Method 2 max abs diff: {method2_max_abs_diff:.9f} cm")
    print(f"Wrong flat-cylinder control (+X gap=0 lift=0): stock={wrong_cylinder['stock']['gap=0_lift=0']['pen_cm']:+.6f} cm, proposed={wrong_cylinder['proposed']['gap=0_lift=0']['pen_cm']:+.6f} cm")
    print(f"45-deg corner (+1,+1 gap=0 lift=0): stock={corner_check['stock']['gap=0_lift=0']['(+1,+1)']['pen_cm']:+.6f} cm, proposed={corner_check['proposed']['gap=0_lift=0']['(+1,+1)']['pen_cm']:+.6f} cm")
    if not args.skip_lead61:
        print(f"Lead #61 replay: exit={lead61_info['replay_exit_code']}, exact_except_final_lf={lead61_info['exact_except_final_lf']}, p561(0.5,2.4)={lead61_info['point_561_gap0_5_lift2_4']['point_inside_by_cm']:+.6f} cm")
    print(f"Wrote: {json_path.relative_to(repo)} & {svg_path.relative_to(repo)}")


if __name__ == "__main__":
    main()
