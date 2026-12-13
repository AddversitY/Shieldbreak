#!/usr/bin/env python3
"""Offline FBX triangle/slot section check for Keel's four mirrored window-wall doors.

Scope: docs-only offline geometry verification on visuals/keel-jamb (task t_0bb1c247).
Parses the actual binary FBX triangles and material slots of SM_SB_Kit_KeelShell_Portal.fbx,
applies the exact both-faces instance transforms from AShieldbreakArena::BuildMapArt
(Source/Shieldbreak/Game/ShieldbreakArena.cpp:1175-1203), slices the straight jamb at
standing torso (Z_local=100 cm) and eye height (Z_local=156 cm), and evaluates a
40 cm radius / 92 cm half-height standing capsule at center, just-clear edge, outside-opening,
missed-cowl, and no-cowl controls.

Offline modeled geometry check only; does NOT launch Unreal/Blender or substitute for live
walkthrough or runtime captures (views 26/27).
"""
from __future__ import annotations

import argparse
import hashlib
import json
import math
import pathlib
import struct
import sys
import zlib
from collections import Counter, defaultdict

EXPECTED_FBX_SHA256 = "b87d619aa6686230184578d6c3440252fa658483e0755875da4769fb7a29dd38"
EXPECTED_TRIS = 22460
HISTORICAL_MAPART_BOUNDS = ((-339.8, -40.0, 0.0), (339.8, 75.5, 469.9))

# Keel window-wall solid door specs (Design/maps/shieldbreak_maps.py:262-274, ShieldbreakMapsData.cpp:30-45)
DOOR_FLOOR_Z = 350.0          # Layout.FloorZ (0) + D (350)
DOOR_LINTEL_Z = 700.0         # O = 700 (opening height = 350 cm)
DOOR_HALF_WIDTH = 250.0       # 500 cm solid opening (y = +-1400..+-1900, center +-1650)
WALL_THICKNESS = 60.0         # wall_y default t = 60.0 cm (x = +-3870..+-3930)
WALL_HALF_T = WALL_THICKNESS * 0.5

# Standing player capsule & eye (Source/Shieldbreak/Player/ShieldbreakCharacter.cpp:98,104,109)
CAPSULE_RADIUS = 40.0
CAPSULE_HALF_HEIGHT = 92.0
CAPSULE_HEIGHT = 2.0 * CAPSULE_HALF_HEIGHT  # 184.0 cm
BASE_EYE_HEIGHT = 64.0                      # relative to capsule center (+92 cm)
EYE_Z_LOCAL = CAPSULE_HALF_HEIGHT + BASE_EYE_HEIGHT  # 156.0 cm above floor (world Z=506)
TORSO_Z_LOCAL = 100.0                       # standing torso cut (world Z=450, mid-chest above 92 cm center)

# Four mirrored window-wall doors (ShieldbreakArena.cpp:1175-1178)
WINDOW_WALL_DOORS = (
    ("Red_South", -3900.0, -1650.0, 350.0),
    ("Red_North", -3900.0, +1650.0, 350.0),
    ("Blue_South", +3900.0, -1650.0, 350.0),
    ("Blue_North", +3900.0, +1650.0, 350.0),
)


def parse_fbx_binary(fbx_path: pathlib.Path) -> dict:
    data = fbx_path.read_bytes()
    sha256 = hashlib.sha256(data).hexdigest()
    if not data.startswith(b"Kaydara FBX Binary  \x00\x1a\x00"):
        raise ValueError(f"Not a binary FBX file: {fbx_path}")
    version = struct.unpack_from("<I", data, 23)[0]
    is64 = version >= 7500

    def read_prop(p: int):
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
        if code in ("S", "R"):
            ln = struct.unpack_from("<I", data, p)[0]
            p += 4
            raw = data[p : p + ln]
            p += ln
            return (raw.decode("utf-8", "replace") if code == "S" else raw), p
        if code in ("f", "d", "l", "i", "b"):
            arr_len, enc, comp_len = struct.unpack_from("<III", data, p)
            p += 12
            raw = data[p : p + comp_len]
            p += comp_len
            if enc == 1:
                raw = zlib.decompress(raw)
            fmt_map = {"f": "f", "d": "d", "l": "q", "i": "i", "b": "B"}
            sz_map = {"f": 4, "d": 8, "l": 8, "i": 4, "b": 1}
            arr = struct.unpack(f"<{arr_len}{fmt_map[code]}", raw[: arr_len * sz_map[code]])
            return arr, p
        raise ValueError(f"Unsupported FBX property code {code!r}")

    def read_node(p: int):
        if is64:
            end_off, n_props, _, name_len = struct.unpack_from("<QQQB", data, p)
            p += 25
        else:
            end_off, n_props, _, name_len = struct.unpack_from("<IIIB", data, p)
            p += 13
        if end_off == 0:
            return None, p
        name = data[p : p + name_len].decode("utf-8", "replace")
        p += name_len
        props = []
        for _ in range(n_props):
            val, p = read_prop(p)
            props.append(val)
        children = []
        while p < end_off:
            child, p = read_node(p)
            if child is None:
                break
            children.append(child)
        return (name, props, children), end_off

    pos = 27
    nodes = []
    while pos < len(data):
        node, pos = read_node(pos)
        if node is None:
            break
        nodes.append(node)

    global_settings = {}
    for n in nodes:
        if n[0] == "GlobalSettings":
            for c in n[2]:
                if c[0] == "Properties70":
                    for p in c[2]:
                        if p[0] == "P" and len(p[1]) >= 5:
                            global_settings[p[1][0]] = p[1][4:] if len(p[1]) > 5 else p[1][4]

    objs = [n for n in nodes if n[0] == "Objects"][0][2]
    conns = [n for n in nodes if n[0] == "Connections"][0][2]

    model = [o for o in objs if o[0] == "Model"][0]
    model_id = model[1][0]
    model_props = {}
    for c in model[2]:
        if c[0] == "Properties70":
            for p in c[2]:
                if p[0] == "P" and len(p[1]) >= 5:
                    model_props[p[1][0]] = p[1][4:]

    mat_by_id = {o[1][0]: o[1][1].split("\x00")[0] for o in objs if o[0] == "Material"}
    slot_names = [
        mat_by_id[c[1][1]]
        for c in conns
        if c[0] == "C" and c[1][0] == "OO" and c[1][2] == model_id and c[1][1] in mat_by_id
    ]

    geom = [o for o in objs if o[0] == "Geometry"][0]
    verts_raw = [c[1][0] for c in geom[2] if c[0] == "Vertices"][0]
    pvi = [c[1][0] for c in geom[2] if c[0] == "PolygonVertexIndex"][0]
    lem = [c for c in geom[2] if c[0] == "LayerElementMaterial"][0]
    mat_idx = [lc[1][0] for lc in lem[2] if lc[0] == "Materials"][0]
    mat_mapping = [lc[1][0] for lc in lem[2] if lc[0] == "MappingInformationType"][0]

    verts = [(verts_raw[3 * i], verts_raw[3 * i + 1], verts_raw[3 * i + 2]) for i in range(len(verts_raw) // 3)]
    polys, cur = [], []
    for idx in pvi:
        if idx < 0:
            cur.append(~idx)
            polys.append(cur)
            cur = []
        else:
            cur.append(idx)

    tris = []
    for pi, poly in enumerate(polys):
        s = mat_idx[pi]
        for k in range(1, len(poly) - 1):
            tris.append((verts[poly[0]], verts[poly[k]], verts[poly[k + 1]], s))

    return {
        "path": str(fbx_path),
        "size_bytes": len(data),
        "sha256": sha256,
        "version": version,
        "global_settings": global_settings,
        "model_props": model_props,
        "slot_names": slot_names,
        "mat_mapping": mat_mapping,
        "verts": verts,
        "polys": polys,
        "mat_idx": mat_idx,
        "tris": tris,
    }


def rot_z_ue(pt: tuple[float, float, float], yaw_deg: float) -> tuple[float, float, float]:
    """Unreal FRotator(0, Yaw, 0).RotateVector: +Yaw rotates +X toward +Y."""
    r = math.radians(yaw_deg)
    c, s = math.cos(r), math.sin(r)
    return (pt[0] * c - pt[1] * s, pt[0] * s + pt[1] * c, pt[2])


def door_face_instances(door_x: float, door_y: float, door_z: float) -> list[dict]:
    """Exact transform math from ShieldbreakArena.cpp:1177, 1196-1202 (FloorZ=0, scale=(1,1,1))."""
    across = rot_z_ue((0.0, 1.0, 0.0), 90.0)  # (-1, 0, 0)
    out = []
    for side in (-1.0, +1.0):
        out_vec = (across[0] * side, across[1] * side, across[2] * side)
        yaw = math.degrees(math.atan2(out_vec[1], out_vec[0])) - 90.0
        origin = (
            door_x + out_vec[0] * WALL_HALF_T,
            door_y + out_vec[1] * WALL_HALF_T,
            door_z,
        )
        face_role = (
            "Approach(+X)" if (door_x < 0 and out_vec[0] > 0)
            else "Bridge(-X)" if (door_x < 0 and out_vec[0] < 0)
            else "Bridge(+X)" if (door_x > 0 and out_vec[0] > 0)
            else "Approach(-X)"
        )
        out.append({
            "side": side,
            "out": out_vec,
            "yaw_deg": yaw,
            "origin": origin,
            "scale": (1.0, 1.0, 1.0),
            "role": face_role,
        })
    return out


def transform_pt(pt: tuple[float, float, float], inst: dict) -> tuple[float, float, float]:
    rx, ry, rz = rot_z_ue(pt, inst["yaw_deg"])
    ox, oy, oz = inst["origin"]
    return (rx + ox, ry + oy, rz + oz)


def slice_triangles_z(tris: list, z_cut: float) -> dict[int, list[tuple[tuple[float, float], tuple[float, float]]]]:
    """Exact intersection segments of mesh triangles with horizontal plane Z = z_cut."""
    segs = defaultdict(list)
    for v0, v1, v2, s in tris:
        zmin = min(v0[2], v1[2], v2[2])
        zmax = max(v0[2], v1[2], v2[2])
        if zmin > z_cut or zmax < z_cut:
            continue
        pts = []
        vs = (v0, v1, v2)
        for i in range(3):
            a, b = vs[i], vs[(i + 1) % 3]
            za, zb = a[2], b[2]
            if (za - z_cut) * (zb - z_cut) < 0.0:
                t = (z_cut - za) / (zb - za)
                pts.append((a[0] + t * (b[0] - a[0]), a[1] + t * (b[1] - a[1])))
            elif za == z_cut:
                pts.append((a[0], a[1]))
        uniq = []
        for p in pts:
            if not any(abs(p[0] - q[0]) < 1e-6 and abs(p[1] - q[1]) < 1e-6 for q in uniq):
                uniq.append(p)
        if len(uniq) == 2:
            segs[s].append((uniq[0], uniq[1]))
    return segs


def seg_intersects_rect(
    p0: tuple[float, float], p1: tuple[float, float],
    xmin: float, xmax: float, ymin: float, ymax: float,
) -> bool:
    """Liang-Barsky 2D segment-AABB test."""
    x0, y0 = p0
    dx, dy = p1[0] - x0, p1[1] - y0
    t0, t1 = 0.0, 1.0
    for p, q in ((-dx, x0 - xmin), (dx, xmax - x0), (-dy, y0 - ymin), (dy, ymax - y0)):
        if abs(p) < 1e-12:
            if q < 0.0:
                return False
        else:
            r = q / p
            if p < 0.0:
                if r > t1:
                    return False
                if r > t0:
                    t0 = r
            else:
                if r < t0:
                    return False
                if r < t1:
                    t1 = r
    return t0 <= t1


def analyze_reflection_and_handedness(fbx: dict) -> dict:
    gs = fbx["global_settings"]
    mp = fbx["model_props"]
    lcl_rot = mp.get("Lcl Rotation", (0.0, 0.0, 0.0))
    lcl_scl = mp.get("Lcl Scaling", (1.0, 1.0, 1.0))

    # Build Model matrix M_fbx = R_x(rx) * diag(sx, sy, sz) (ry=rz=0 verified)
    rx = math.radians(lcl_rot[0])
    cx, sx = round(math.cos(rx), 6), round(math.sin(rx), 6)
    # R_x(180) = diag(1, -1, -1); diag(1,-1,-1) * diag(-1,-1,-1) = diag(-1, +1, +1)
    m_diag = (round(lcl_scl[0], 6), round(cx * lcl_scl[1], 6), round(cx * lcl_scl[2], 6))
    # GlobalSettings (Coord=-X, Front=+Y, Up=+Z) -> eMax (Right=+X, Front=-Y, Up=+Z) = diag(-1, -1, +1)
    emax_diag = (-1.0, -1.0, 1.0)
    # UE ConvertPos (right-handed eMax -> left-handed UE) = diag(+1, -1, +1)
    ue_flip = (1.0, -1.0, 1.0)
    net_diag = (
        round(m_diag[0] * emax_diag[0] * ue_flip[0], 6),
        round(m_diag[1] * emax_diag[1] * ue_flip[1], 6),
        round(m_diag[2] * emax_diag[2] * ue_flip[2], 6),
    )

    # Signed volume per slot in raw FBX space (negative confirms export_fbx flip_normals())
    slot_vol = defaultdict(float)
    for v0, v1, v2, s in fbx["tris"]:
        cxv = v1[1] * v2[2] - v1[2] * v2[1]
        cyv = v1[2] * v2[0] - v1[0] * v2[2]
        czv = v1[0] * v2[1] - v1[1] * v2[0]
        slot_vol[s] += (v0[0] * cxv + v0[1] * cyv + v0[2] * czv) / 6.0

    # Inner +X straight-jamb face normals in raw FBX space
    nx_sum, n_cnt = 0.0, 0
    for pi, poly in enumerate(fbx["polys"]):
        if fbx["mat_idx"][pi] != 2:
            continue
        pts = [fbx["verts"][i] for i in poly]
        xs = [p[0] for p in pts]
        ys = [p[1] for p in pts]
        zs = [p[2] for p in pts]
        if min(xs) > 232.0 and max(xs) < 236.0 and min(zs) > 40.0 and max(zs) < 190.0 and min(ys) > -35.0 and max(ys) < 22.0:
            a, b, c = pts[0], pts[1], pts[2]
            u = (b[0] - a[0], b[1] - a[1], b[2] - a[2])
            v = (c[0] - a[0], c[1] - a[1], c[2] - a[2])
            nx = u[1] * v[2] - u[2] * v[1]
            ny = u[2] * v[0] - u[0] * v[2]
            nz = u[0] * v[1] - u[1] * v[0]
            ln = math.sqrt(nx * nx + ny * ny + nz * nz)
            if ln > 1e-9:
                nx_sum += nx / ln
                n_cnt += 1

    # X-mirror symmetry of FBX vertices
    buckets = defaultdict(list)
    for x, y, z in fbx["verts"]:
        buckets[(round(y, 1), round(z, 1))].append((x, y, z))
    max_asym = 0.0
    for x, y, z in fbx["verts"]:
        best = 1e9
        for dy in (-0.1, 0.0, 0.1):
            for dz in (-0.1, 0.0, 0.1):
                for ox, oy, oz in buckets.get((round(y + dy, 1), round(z + dz, 1)), ()):
                    d = math.sqrt((ox + x) ** 2 + (oy - y) ** 2 + (oz - z) ** 2)
                    if d < best:
                        best = d
        if best > max_asym:
            max_asym = best

    return {
        "fbx_axes": {
            "UpAxis": (gs.get("UpAxis"), gs.get("UpAxisSign")),
            "FrontAxis": (gs.get("FrontAxis"), gs.get("FrontAxisSign")),
            "CoordAxis": (gs.get("CoordAxis"), gs.get("CoordAxisSign")),
            "UnitScaleFactor": gs.get("UnitScaleFactor"),
        },
        "model_lcl_rotation": lcl_rot,
        "model_lcl_scaling": lcl_scl,
        "model_matrix_diag": m_diag,
        "emax_conv_diag": emax_diag,
        "ue_lh_flip_diag": ue_flip,
        "net_mesh_to_ue_diag": net_diag,
        "raw_signed_volumes_cm3": {fbx["slot_names"][s]: round(slot_vol[s], 1) for s in sorted(slot_vol)},
        "inner_pos_x_jamb_raw_normal_x": round(nx_sum / max(1, n_cnt), 5),
        "inner_pos_x_jamb_faces_checked": n_cnt,
        "max_x_mirror_asymmetry_cm": round(max_asym, 6),
    }


def evaluate_world_door(fbx: dict, door_name: str, dx: float, dy: float, dz: float) -> dict:
    """Transform actual FBX triangles on BOTH faces into world space and slice at torso & eye heights."""
    insts = door_face_instances(dx, dy, dz)
    slot_names = fbx["slot_names"]

    # World triangles per face
    face_world_tris = []
    for inst in insts:
        wtris = [
            (transform_pt(v0, inst), transform_pt(v1, inst), transform_pt(v2, inst), s)
            for v0, v1, v2, s in fbx["tris"]
        ]
        face_world_tris.append((inst, wtris))

    cuts = {}
    for cut_label, z_local in (
        ("sill_2cm", 2.0),
        ("capsule_center_92cm", CAPSULE_HALF_HEIGHT),
        ("torso_100cm", TORSO_Z_LOCAL),
        ("eye_156cm", EYE_Z_LOCAL),
        ("capsule_top_184cm", CAPSULE_HEIGHT),
        ("spring_215cm", 215.0),
    ):
        z_world = dz + z_local
        per_slot_world = defaultdict(list)
        per_face_summary = []
        for inst, wtris in face_world_tris:
            segs = slice_triangles_z(wtris, z_world)
            fsum = {}
            for s, slist in segs.items():
                per_slot_world[s].extend(slist)
                # Express relative to door center (x_rel = x - dx, y_rel = y - dy)
                pts_rel = [(p[0] - dx, p[1] - dy) for seg in slist for p in seg]
                pos_y = [p[1] for p in pts_rel if p[1] > 10.0]
                neg_y = [p[1] for p in pts_rel if p[1] < -10.0]
                xs_rel = [p[0] for p in pts_rel]
                fsum[slot_names[s]] = {
                    "seg_count": len(slist),
                    "x_rel_range": [round(min(xs_rel), 3), round(max(xs_rel), 3)],
                    "y_rel_pos_min": round(min(pos_y), 3) if pos_y else None,
                    "y_rel_neg_max": round(max(neg_y), 3) if neg_y else None,
                    "encroachment_pos_cm": round(DOOR_HALF_WIDTH - min(pos_y), 3) if pos_y else None,
                    "encroachment_neg_cm": round(DOOR_HALF_WIDTH + max(neg_y), 3) if neg_y else None,
                }
            per_face_summary.append({
                "role": inst["role"],
                "side": inst["side"],
                "yaw_deg": inst["yaw_deg"],
                "origin": list(inst["origin"]),
                "slots": fsum,
            })

        # Evaluate capsule paths (40 cm radius) in this horizontal plane
        # Swept passage corridor along X: x_rel in [-120, +120] (passes cleanly through wall [-30,+30] and cowls [-105.5,+105.5])
        paths = {}
        test_cases = [
            ("center", 0.0, (-120.0, 120.0)),
            ("just_clear_edge_pos", +(DOOR_HALF_WIDTH - CAPSULE_RADIUS), (-120.0, 120.0)),
            ("just_clear_edge_neg", -(DOOR_HALF_WIDTH - CAPSULE_RADIUS), (-120.0, 120.0)),
            ("outside_solid_control_pos", +295.0, (-120.0, 120.0)),
            ("outside_solid_control_neg", -295.0, (-120.0, 120.0)),
            ("missed_cowl_room_control", 0.0, (120.0, 200.0)),
            ("missed_cowl_lateral_control", +400.0, (-120.0, 120.0)),
        ]
        for pname, y_rel_c, (x_lo, x_hi) in test_cases:
            y_lo, y_hi = y_rel_c - CAPSULE_RADIUS, y_rel_c + CAPSULE_RADIUS
            # Solid wall block test: wall occupies x_rel in [-30, +30], |y_rel| >= 250 (strict overlap > 0)
            x_hits_wall = not (x_hi <= -WALL_HALF_T or x_lo >= WALL_HALF_T)
            solid_pen = max(0.0, max(y_hi - DOOR_HALF_WIDTH, -DOOR_HALF_WIDTH - y_lo)) if x_hits_wall else 0.0
            solid_clear = max(0.0, DOOR_HALF_WIDTH - max(abs(y_lo), abs(y_hi))) if x_hits_wall else None

            slot_hits = {}
            for s, slist in per_slot_world.items():
                hit_segs = []
                for p0, p1 in slist:
                    q0 = (p0[0] - dx, p0[1] - dy)
                    q1 = (p1[0] - dx, p1[1] - dy)
                    if seg_intersects_rect(q0, q1, x_lo, x_hi, y_lo, y_hi):
                        hit_segs.append((q0, q1))
                if hit_segs:
                    # Lateral overlap depth into capsule envelope (cm)
                    pts = [p for seg in hit_segs for p in seg]
                    if y_rel_c >= 0:
                        min_y = min(p[1] for p in pts)
                        lat_overlap = max(0.0, y_hi - min_y)
                    else:
                        max_y = max(p[1] for p in pts)
                        lat_overlap = max(0.0, max_y - y_lo)
                    slot_hits[slot_names[s]] = {
                        "hit_segments": len(hit_segs),
                        "lateral_overlap_cm": round(lat_overlap, 3),
                        "x_rel_span": [round(min(p[0] for p in pts), 3), round(max(p[0] for p in pts), 3)],
                    }
            # Camera eye center clearance (at y_rel_c) to nearest cyan & steel jamb triangle in this slice
            eye_clear_cyan = None
            eye_clear_steel = None
            if abs(y_rel_c) < DOOR_HALF_WIDTH and x_hits_wall:
                c_pts = [abs(p[1] - dy) for seg in per_slot_world.get(3, []) for p in seg if abs(p[1] - dy) > 10.0]
                s_pts = [abs(p[1] - dy) for seg in per_slot_world.get(2, []) for p in seg if abs(p[1] - dy) > 10.0]
                if c_pts:
                    eye_clear_cyan = round(min(c_pts) - abs(y_rel_c), 3)
                if s_pts:
                    eye_clear_steel = round(min(s_pts) - abs(y_rel_c), 3)

            paths[pname] = {
                "y_rel_center": y_rel_c,
                "capsule_y_rel_span": [y_lo, y_hi],
                "sweep_x_rel_span": [x_lo, x_hi],
                "solid_penetration_cm": round(solid_pen, 3),
                "solid_clearance_cm": round(solid_clear, 3) if solid_clear is not None else None,
                "portal_slot_hits": slot_hits,
                "camera_center_clear_to_cyan_cm": eye_clear_cyan,
                "camera_center_clear_to_steel_jamb_cm": eye_clear_steel,
            }

        cuts[cut_label] = {
            "z_local_cm": z_local,
            "z_world_cm": z_world,
            "faces": per_face_summary,
            "capsule_paths": paths,
        }

    # Verify straight-jamb vs sill vs arch vs neighbor separation on just-clear edge path
    # Check both faces' jamb X overlap inside the 60 cm wall
    f0_jamb_x = cuts["eye_156cm"]["faces"][0]["slots"]["M_ShellSteel"]["x_rel_range"]
    f1_jamb_x = cuts["eye_156cm"]["faces"][1]["slots"]["M_ShellSteel"]["x_rel_range"]
    internal_jamb_overlap = [max(f0_jamb_x[0], f1_jamb_x[0]), min(f0_jamb_x[1], f1_jamb_x[1])]

    return {
        "door": door_name,
        "center_world": [dx, dy, dz],
        "solid_opening_world_y": [dy - DOOR_HALF_WIDTH, dy + DOOR_HALF_WIDTH],
        "solid_wall_world_x": [dx - WALL_HALF_T, dx + WALL_HALF_T],
        "internal_jamb_overlap_x_rel": [round(internal_jamb_overlap[0], 3), round(internal_jamb_overlap[1], 3)],
        "cuts": cuts,
    }


def check_source_gates(repo_root: pathlib.Path) -> list[dict]:
    """Verify exact source gate lines in ShieldbreakArena.cpp and return flag/asset matrix."""
    arena_cpp = repo_root / "Source/Shieldbreak/Game/ShieldbreakArena.cpp"
    text = arena_cpp.read_text(encoding="utf-8", errors="replace")
    checks = {
        "KeelShellOn_103": "bool KeelShellOn(FName MapId)" in text,
        "WallBay_gate_106": 'LoadKeelShell(TEXT("WallBay")) != nullptr' in text,
        "SBNoMapArt_879": 'TEXT("SBNoMapArt")' in text,
        "SBNoKeelPacks_1085": 'if (!FParse::Param(FCommandLine::Get(), TEXT("SBNoKeelPacks")))' in text,
        "WindowWallDoors_1177": 'DoorFrames.Add(FTransform(FRotator(0.f, 90.f, 0.f), FVector(X, Side * 1650.0, 350.0), FrameScale));' in text,
        "SBNoKeelPortals_1183": 'TEXT("SBNoKeelPortals")' in text,
        "ShellPortal_NoCollision_1191": 'Arches->SetCollisionEnabled(ECollisionEnabled::NoCollision);' in text,
        "DeckPortal_fallback_1209": 'SM_SB_Kit_AlienPortal_500x350' in text,
        "Pack_fallback_1243": 'SRTUCTURE/DOOR_FRAME/SM_DOOR_FRAME_01_OUTSIDE' in text,
    }
    missing = [k for k, ok in checks.items() if not ok]
    if missing:
        raise RuntimeError(f"Source anchor check failed for: {missing}")

    return [
        {
            "route": "Base no-pack route (default flags, Fab pack absent, KeelShell WallBay+Portal present)",
            "flags": "(none)",
            "assets": "WallBay=present, Portal=present, FabPack=absent",
            "window_wall_mesh": "SM_SB_Kit_KeelShell_Portal (2 faces/door = 8 window-wall instances, 24 total across 12 DoorFrames)",
            "collision": "NoCollision (solid 500x350 opening unchanged)",
            "encroachment_per_side_cm": "16.087 (steel torso) / 16.661 (steel eye) / 19.000 (cyan)",
        },
        {
            "route": "No-cowl control: -SBNoKeelPortals (Fab pack absent)",
            "flags": "-SBNoKeelPortals",
            "assets": "FabPack=absent",
            "window_wall_mesh": "None (Pack SM_DOOR_FRAME_01_OUTSIDE returns null -> bare solid opening)",
            "collision": "Solid 500x350 opening only",
            "encroachment_per_side_cm": "0.000",
        },
        {
            "route": "No-cowl control: -SBNoKeelPacks",
            "flags": "-SBNoKeelPacks",
            "assets": "any",
            "window_wall_mesh": "None (line 1085 skips DoorFrames, KeelShellPortal, AlienPortal, and Fab pack)",
            "collision": "Solid 500x350 opening only",
            "encroachment_per_side_cm": "0.000",
        },
        {
            "route": "No-cowl control: -SBNoKeelAlienSlice (Fab pack absent) or -SBNoMapArt / DedicatedServer",
            "flags": "-SBNoKeelAlienSlice or -SBNoMapArt",
            "assets": "FabPack=absent",
            "window_wall_mesh": "None",
            "collision": "Solid 500x350 opening only",
            "encroachment_per_side_cm": "0.000",
        },
        {
            "route": "Alternate fallback: -SBNoKeelShell OR WallBay missing OR Portal missing (AlienPortal_500x350 present)",
            "flags": "-SBNoKeelShell (or missing WallBay / Portal)",
            "assets": "SM_SB_Kit_AlienPortal_500x350=present",
            "window_wall_mesh": "SM_SB_Kit_AlienPortal_500x350 (158 tris, 1 instance/door at At.Location, Y -91..+91, X -340..+340; NOT KeelShell_Portal)",
            "collision": "NoCollision",
            "encroachment_per_side_cm": "Not measured from FBX here (alternate mesh excluded from sparse checkout)",
        },
        {
            "route": "All portal & Fab pack meshes missing",
            "flags": "(none)",
            "assets": "Portal=absent, AlienPortal_500x350=absent, FabPack=absent",
            "window_wall_mesh": "None (bare solid opening)",
            "collision": "Solid 500x350 opening only",
            "encroachment_per_side_cm": "0.000",
        },
    ]


def write_dimensioned_svg(fbx: dict, door_eval: dict, out_svg: pathlib.Path) -> None:
    """Generate an original dimensioned technical section drawing from actual FBX triangle slices."""
    # Use Red_North (-3900, +1650, 350) as canonical mirrored door; note all 4 are identical in door-local (x_rel, y_rel)
    dx, dy, dz = -3900.0, 1650.0, 350.0
    insts = door_face_instances(dx, dy, dz)

    # Collect exact world-relative segments at eye height (Z_local=156) and torso (Z_local=100)
    eye_segs = defaultdict(list)
    for inst in insts:
        wtris = [
            (transform_pt(v0, inst), transform_pt(v1, inst), transform_pt(v2, inst), s)
            for v0, v1, v2, s in fbx["tris"]
        ]
        segs = slice_triangles_z(wtris, dz + EYE_Z_LOCAL)
        for s, slist in segs.items():
            for p0, p1 in slist:
                eye_segs[s].append(((p0[0] - dx, p0[1] - dy), (p1[0] - dx, p1[1] - dy)))

    # Also build exact vertical elevation profile (|x_local| vs z_local) from actual FBX slices
    z_samples = [0.5, 2.0, 3.5, 5, 10, 30, 60, 92, 100, 120, 140, 156, 170, 184, 200, 215, 220, 235, 250, 270, 290, 310, 325, 330, 333]
    elev_jamb, elev_cyan, elev_hull = [], [], []
    for z in z_samples:
        segs = slice_triangles_z(fbx["tris"], z)
        for slot_id, target in ((2, elev_jamb), (3, elev_cyan), (0, elev_hull)):
            xs = [abs(p[0]) for seg in segs.get(slot_id, []) for p in seg if abs(p[0]) > 10.0]
            if xs:
                target.append((z, min(xs)))

    W, H = 1480, 920
    # Left panel: Horizontal plan section at Eye Height (Z_local=156 cm, world Z=506 cm)
    # Axes: horizontal = y_rel (-370 .. +370 cm), vertical = x_rel (-135 .. +175 cm)
    p_x0, p_y0, p_w, p_h = 60, 120, 790, 620
    y_min, y_max = -375.0, 375.0
    x_min, x_max = -135.0, 185.0  # x_rel: negative = Bridge (-X), positive = Approach (+X)

    def map_plan(x_rel: float, y_rel: float) -> tuple[float, float]:
        sx = p_x0 + (y_rel - y_min) / (y_max - y_min) * p_w
        sy = p_y0 + (x_max - x_rel) / (x_max - x_min) * p_h
        return sx, sy

    # Right panel: Elevation looking along X (y_rel vs z_local)
    e_x0, e_y0, e_w, e_h = 910, 120, 510, 500
    ey_min, ey_max = -360.0, 360.0
    ez_min, ez_max = -20.0, 480.0

    def map_elev(y_rel: float, z_loc: float) -> tuple[float, float]:
        sx = e_x0 + (y_rel - ey_min) / (ey_max - ey_min) * e_w
        sy = e_y0 + (ez_max - z_loc) / (ez_max - ez_min) * e_h
        return sx, sy

    slot_colors = {
        0: ("#7b5ea7", "M_ShellHull (surround)"),
        1: ("#a992d1", "M_ShellPlate (face cowl)"),
        2: ("#9aa4b2", "M_ShellSteel (jamb)"),
        3: ("#18d8f0", "M_ShellGlowCyan (trim strip)"),
    }

    lines = [
        f'<svg xmlns="http://www.w3.org/2000/svg" width="{W}" height="{H}" viewBox="0 0 {W} {H}">',
        '<defs>',
        '  <style>',
        '    .bg { fill: #0f131a; }',
        '    .panel { fill: #151b24; stroke: #2c3748; stroke-width: 1.5; }',
        '    .grid { stroke: #222b38; stroke-width: 1; }',
        '    .title { fill: #f1f5f9; font: 700 20px "DejaVu Sans", Arial, sans-serif; }',
        '    .sub { fill: #94a3b8; font: 400 12.5px "DejaVu Sans", Arial, sans-serif; }',
        '    .h2 { fill: #e2e8f0; font: 700 14.5px "DejaVu Sans", Arial, sans-serif; }',
        '    .lbl { fill: #cbd5e1; font: 400 11.5px "DejaVu Sans", Arial, sans-serif; }',
        '    .dim { fill: #fde047; font: 700 11.5px "DejaVu Sans Mono", monospace; }',
        '    .dim-cyan { fill: #38bdf8; font: 700 11px "DejaVu Sans Mono", monospace; }',
        '    .dim-red { fill: #f87171; font: 700 11px "DejaVu Sans Mono", monospace; }',
        '    .dim-grn { fill: #4ade80; font: 700 11px "DejaVu Sans Mono", monospace; }',
        '    .mono { fill: #cbd5e1; font: 400 11px "DejaVu Sans Mono", monospace; }',
        '  </style>',
        '</defs>',
        f'<rect class="bg" x="0" y="0" width="{W}" height="{H}"/>',
        '<text class="title" x="60" y="42">Keel Window-Wall Doors: Visual Portal Cowl vs Solid Opening (Actual FBX Triangle Section)</text>',
        '<text class="sub" x="60" y="64">Base no-pack route | SM_SB_Kit_KeelShell_Portal.fbx (SHA256 b87d619a...9dd38, 22,460 tris) | Both faces (Side=-1/+1, scale 1,1,1) | 4 mirrored doors (X=+-3900, Y=+-1650, Z=350..700)</text>',
        '<text class="sub" x="60" y="82">Offline modeled FBX geometry only — non-colliding decorative art (NoCollision) vs solid blocks (#59); not player skeletal mesh and not runtime visibility verification.</text>',
    ]

    # Left panel frame & grid
    lines.append(f'<rect class="panel" x="{p_x0}" y="{p_y0}" width="{p_w}" height="{p_h}"/>')
    lines.append(f'<text class="h2" x="{p_x0+12}" y="{p_y0-10}">A. Horizontal Section at Standing Eye Height (Z_local = 156 cm / World Z = 506 cm)</text>')
    for yv in range(-350, 351, 50):
        sx, _ = map_plan(0, yv)
        lines.append(f'<line class="grid" x1="{sx:.1f}" y1="{p_y0}" x2="{sx:.1f}" y2="{p_y0+p_h}"/>')
        if yv % 100 == 0 or abs(yv) == 250:
            lines.append(f'<text class="mono" x="{sx:.1f}" y="{p_y0+p_h+16}" text-anchor="middle">{yv:+d}</text>')
    for xv in range(-100, 151, 50):
        _, sy = map_plan(xv, 0)
        lines.append(f'<line class="grid" x1="{p_x0}" y1="{sy:.1f}" x2="{p_x0+p_w}" y2="{sy:.1f}"/>')
        lines.append(f'<text class="mono" x="{p_x0-8}" y="{sy+4:.1f}" text-anchor="end">{xv:+d}</text>')
    lines.append(f'<text class="lbl" x="{p_x0+p_w/2:.1f}" y="{p_y0+p_h+34}" text-anchor="middle">Door-local Y_rel along window wall (cm) — Solid opening: -250 .. +250 cm (500.0 cm wide)</text>')
    lines.append(f'<text class="lbl" x="{p_x0+10}" y="{p_y0+18}">+X_rel (Approach on Red / Bridge on Blue)</text>')
    lines.append(f'<text class="lbl" x="{p_x0+10}" y="{p_y0+p_h-10}">-X_rel (Bridge on Red / Approach on Blue)</text>')

    # Solid wall piers (x_rel in [-30, +30], |y_rel| >= 250)
    for ya, yb in ((-375, -250), (250, 375)):
        x1, y1 = map_plan(30, ya)
        x2, y2 = map_plan(-30, yb)
        lines.append(f'<rect x="{min(x1,x2):.1f}" y="{min(y1,y2):.1f}" width="{abs(x2-x1):.1f}" height="{abs(y2-y1):.1f}" fill="#334155" fill-opacity="0.78" stroke="#e2e8f0" stroke-width="1.8"/>')
    # Solid wall centerlines & faces
    for xf in (-30, 30):
        _, sy = map_plan(xf, 0)
        lines.append(f'<line x1="{p_x0}" y1="{sy:.1f}" x2="{p_x0+p_w}" y2="{sy:.1f}" stroke="#64748b" stroke-dasharray="4 4" stroke-width="1"/>')
    # Internal 20 cm jamb overlap zone (x_rel in [-10, +10])
    ox1, oy1 = map_plan(10, 233.34)
    ox2, oy2 = map_plan(-10, 249.31)
    lines.append(f'<rect x="{min(ox1,ox2):.1f}" y="{min(oy1,oy2):.1f}" width="{abs(ox2-ox1):.1f}" height="{abs(oy2-oy1):.1f}" fill="#f59e0b" fill-opacity="0.28"/>')
    ox3, oy3 = map_plan(10, -249.31)
    ox4, oy4 = map_plan(-10, -233.34)
    lines.append(f'<rect x="{min(ox3,ox4):.1f}" y="{min(oy3,oy4):.1f}" width="{abs(ox4-ox3):.1f}" height="{abs(oy4-oy3):.1f}" fill="#f59e0b" fill-opacity="0.28"/>')

    # Solid opening boundary guides (y_rel = +-250)
    for yedge in (-250, 250):
        sx, _ = map_plan(0, yedge)
        lines.append(f'<line x1="{sx:.1f}" y1="{p_y0}" x2="{sx:.1f}" y2="{p_y0+p_h}" stroke="#e2e8f0" stroke-dasharray="5 3" stroke-width="1.2" opacity="0.7"/>')

    # Plot ACTUAL FBX slice segments (slot 0, 1, 2, 3)
    for s in (0, 1, 2, 3):
        col = slot_colors[s][0]
        sw = 2.6 if s == 3 else 1.8
        for (ax, ay), (bx, by) in eye_segs[s]:
            sx1, sy1 = map_plan(ax, ay)
            sx2, sy2 = map_plan(bx, by)
            lines.append(f'<line x1="{sx1:.2f}" y1="{sy1:.2f}" x2="{sx2:.2f}" y2="{sy2:.2f}" stroke="{col}" stroke-width="{sw}" stroke-linecap="round"/>')

    # Capsule swept paths & circles (R=40 cm)
    def draw_capsule_path(yc: float, x_lo: float, x_hi: float, color: str, label: str, circle_x: float = 0.0):
        cx1, cy1 = map_plan(x_hi, yc - CAPSULE_RADIUS)
        cx2, cy2 = map_plan(x_lo, yc + CAPSULE_RADIUS)
        lines.append(f'<rect x="{min(cx1,cx2):.1f}" y="{min(cy1,cy2):.1f}" width="{abs(cx2-cx1):.1f}" height="{abs(cy2-cy1):.1f}" fill="{color}" fill-opacity="0.14" stroke="{color}" stroke-width="1.6" stroke-dasharray="6 3"/>')
        ccx, ccy = map_plan(circle_x, yc)
        rx_px = CAPSULE_RADIUS / (y_max - y_min) * p_w
        ry_px = CAPSULE_RADIUS / (x_max - x_min) * p_h
        lines.append(f'<ellipse cx="{ccx:.1f}" cy="{ccy:.1f}" rx="{rx_px:.1f}" ry="{ry_px:.1f}" fill="{color}" fill-opacity="0.22" stroke="{color}" stroke-width="2"/>')
        lines.append(f'<circle cx="{ccx:.1f}" cy="{ccy:.1f}" r="3.2" fill="{color}"/>')
        lines.append(f'<text class="lbl" x="{ccx:.1f}" y="{min(cy1,cy2)-6:.1f}" text-anchor="middle" fill="{color}" font-weight="700">{label}</text>')

    draw_capsule_path(0.0, -120, 120, "#4ade80", "1. Center (y=0, CLEAR)", 0.0)
    draw_capsule_path(+210.0, -120, 120, "#facc15", "2. Just-Clear Edge (y=+210)", 20.0)
    draw_capsule_path(-295.0, -120, 120, "#f87171", "3. Outside Solid (y=-295)", 0.0)
    # Missed-cowl control in room (x_rel in [120, 175], y_rel=0)
    draw_capsule_path(0.0, 120, 175, "#38bdf8", "4. Missed-Cowl Control (x=+120..+175, 0 hits)", 148.0)

    # Highlight decorative overlap zone on edge path (y in [231, 250], x in [-56, +56])
    hx1, hy1 = map_plan(55.97, 231.0)
    hx2, hy2 = map_plan(-55.97, 250.0)
    lines.append(f'<rect x="{min(hx1,hx2):.1f}" y="{min(hy1,hy2):.1f}" width="{abs(hx2-hx1):.1f}" height="{abs(hy2-hy1):.1f}" fill="#facc15" fill-opacity="0.25" stroke="#fde047" stroke-width="1.4"/>')

    # Dimension arrows in Plan view
    # Visible cyan opening 462.0 cm at x_rel = -85
    c_l, c_y = map_plan(-88, -231.0)
    c_r, _ = map_plan(-88, +231.0)
    lines.append(f'<line x1="{c_l:.1f}" y1="{c_y:.1f}" x2="{c_r:.1f}" y2="{c_y:.1f}" stroke="#38bdf8" stroke-width="1.6"/>')
    lines.append(f'<text class="dim-cyan" x="{(c_l+c_r)/2:.1f}" y="{c_y-5:.1f}" text-anchor="middle">Cyan clear width: 462.00 cm (-19.00 cm/side)</text>')

    # Steel jamb opening 466.68 cm (eye) / 467.83 cm (torso) at x_rel = -108
    j_l, j_y = map_plan(-108, -233.34)
    j_r, _ = map_plan(-108, +233.34)
    lines.append(f'<line x1="{j_l:.1f}" y1="{j_y:.1f}" x2="{j_r:.1f}" y2="{j_y:.1f}" stroke="#cbd5e1" stroke-width="1.6"/>')
    lines.append(f'<text class="dim" x="{(j_l+j_r)/2:.1f}" y="{j_y-5:.1f}" text-anchor="middle">Steel jamb clear: 466.68 cm eye (-16.66/side) | 467.83 cm torso (-16.09/side)</text>')

    # Solid opening 500.0 cm at x_rel = -126
    s_l, s_y = map_plan(-126, -250.0)
    s_r, _ = map_plan(-126, +250.0)
    lines.append(f'<line x1="{s_l:.1f}" y1="{s_y:.1f}" x2="{s_r:.1f}" y2="{s_y:.1f}" stroke="#e2e8f0" stroke-width="1.6"/>')
    lines.append(f'<text class="lbl" x="{(s_l+s_r)/2:.1f}" y="{s_y-4:.1f}" text-anchor="middle" font-weight="700">Solid wall opening: 500.00 cm (Y_rel -250..+250)</text>')

    # Callout for eye-point clearance & 20 cm wall overlap
    ex_pt, ey_pt = map_plan(20, 210)
    lines.append(f'<text class="dim" x="{ex_pt-6:.1f}" y="{ey_pt+54:.1f}" text-anchor="end">Eye center @ y=+210:</text>')
    lines.append(f'<text class="dim" x="{ex_pt-6:.1f}" y="{ey_pt+68:.1f}" text-anchor="end">21.0 cm clear of cyan,</text>')
    lines.append(f'<text class="dim" x="{ex_pt-6:.1f}" y="{ey_pt+82:.1f}" text-anchor="end">23.3 cm clear of steel</text>')
    lines.append(f'<text class="lbl" x="{p_x0+p_w-8}" y="{map_plan(0,0)[1]+4:.1f}" text-anchor="end" fill="#fbbf24">20 cm internal jamb overlap (X -10..+10)</text>')

    # Right panel: Vertical Elevation (Y_rel vs Z_local)
    lines.append(f'<rect class="panel" x="{e_x0}" y="{e_y0}" width="{e_w}" height="{e_h}"/>')
    lines.append(f'<text class="h2" x="{e_x0+12}" y="{e_y0-10}">B. Elevation Profile (Door-Local Y_rel vs Z_local above Deck 350)</text>')
    for zv in range(0, 451, 50):
        _, sy = map_elev(0, zv)
        lines.append(f'<line class="grid" x1="{e_x0}" y1="{sy:.1f}" x2="{e_x0+e_w}" y2="{sy:.1f}"/>')
        if zv % 100 == 0 or zv == 350:
            lines.append(f'<text class="mono" x="{e_x0-6}" y="{sy+4:.1f}" text-anchor="end">{zv}</text>')
    for yv in (-300, -250, -150, 0, 150, 250, 300):
        sx, _ = map_elev(yv, 0)
        lines.append(f'<line class="grid" x1="{sx:.1f}" y1="{e_y0}" x2="{sx:.1f}" y2="{e_y0+e_h}"/>')
        lines.append(f'<text class="mono" x="{sx:.1f}" y="{e_y0+e_h+16}" text-anchor="middle">{yv:+d}</text>')

    # Solid 500x350 opening rectangle
    rx1, ry1 = map_elev(-250, 350)
    rx2, ry2 = map_elev(250, 0)
    lines.append(f'<rect x="{rx1:.1f}" y="{ry1:.1f}" width="{rx2-rx1:.1f}" height="{ry2-ry1:.1f}" fill="#0b1018" stroke="#e2e8f0" stroke-width="1.8" stroke-dasharray="6 3"/>')

    # Draw actual FBX elevation curves (left & right symmetric) for Hull, Jamb(Steel), Cyan
    def draw_elev_curve(pts_zx: list[tuple[float, float]], col: str, sw: float):
        if not pts_zx:
            return
        for sign in (-1.0, 1.0):
            poly = " ".join(f"{map_elev(sign * x, z)[0]:.1f},{map_elev(sign * x, z)[1]:.1f}" for z, x in pts_zx)
            lines.append(f'<polyline points="{poly}" fill="none" stroke="{col}" stroke-width="{sw}"/>')

    draw_elev_curve(elev_hull, "#7b5ea7", 2.0)
    draw_elev_curve(elev_jamb, "#9aa4b2", 2.4)
    draw_elev_curve(elev_cyan, "#18d8f0", 2.2)

    # Sill band Z=0..3.5
    sx1, sy1 = map_elev(-250, 3.5)
    sx2, sy2 = map_elev(250, 0)
    lines.append(f'<rect x="{sx1:.1f}" y="{sy1:.1f}" width="{sx2-sx1:.1f}" height="{max(3.0, sy2-sy1):.1f}" fill="#9aa4b2" opacity="0.8"/>')

    # Horizontal cut lines: Torso (100), Eye (156), Capsule Top (184), Spring (215)
    for zc, col, lbl in (
        (100.0, "#a7f3d0", "Torso Z=100 (steel 233.91, cyan 231.00)"),
        (156.0, "#fde047", "Eye Z=156 (steel 233.34, cyan 231.00)"),
        (184.0, "#fb923c", "Cap top Z=184 (steel 232.73)"),
        (215.0, "#c084fc", "Arch spring Z=215 (above straight jamb)"),
    ):
        _, sy = map_elev(0, zc)
        lines.append(f'<line x1="{e_x0}" y1="{sy:.1f}" x2="{e_x0+e_w}" y2="{sy:.1f}" stroke="{col}" stroke-dasharray="4 3" stroke-width="1.2"/>')
        lines.append(f'<text class="mono" x="{e_x0+8}" y="{sy-3:.1f}" fill="{col}">{lbl}</text>')

    # Standing capsule silhouettes at Center (y=0) and Edge (y=+210)
    for yc, col in ((0.0, "#4ade80"), (210.0, "#facc15")):
        cx1, cy1 = map_elev(yc - CAPSULE_RADIUS, CAPSULE_HEIGHT)
        cx2, cy2 = map_elev(yc + CAPSULE_RADIUS, 0)
        lines.append(f'<rect x="{cx1:.1f}" y="{cy1:.1f}" width="{cx2-cx1:.1f}" height="{cy2-cy1:.1f}" rx="14" fill="{col}" fill-opacity="0.20" stroke="{col}" stroke-width="1.8"/>')
        ex, ey = map_elev(yc, EYE_Z_LOCAL)
        lines.append(f'<circle cx="{ex:.1f}" cy="{ey:.1f}" r="3" fill="{col}"/>')

    # Legend & Metrics summary box (bottom-right)
    bx, by, bw, bh = 910, 650, 510, 235
    lines.append(f'<rect class="panel" x="{bx}" y="{by}" width="{bw}" height="{bh}"/>')
    lines.append(f'<text class="h2" x="{bx+14}" y="{by+24}">Key Measurements &amp; Distinctions (All 4 Mirrored Doors Identical)</text>')
    lx, ly = bx + 14, by + 46
    for s in (0, 1, 2, 3):
        col, name = slot_colors[s]
        lines.append(f'<rect x="{lx}" y="{ly-9}" width="14" height="10" fill="{col}"/>')
        lines.append(f'<text class="lbl" x="{lx+20}" y="{ly}">{name}</text>')
        ly += 18
    notes = [
        "• Solid opening (collision): 500.0 cm wide x 350.0 cm tall (wall 60 cm thick).",
        "• Straight jamb encroach (per side): Steel 16.09 cm (Z=100) / 16.66 cm (Z=156);",
        "  Cyan 19.00 cm (both). Catmull-Clark subsurf pulls steel +0.09..+0.66 cm inward.",
        "• Center path (y=0): 191.0 cm clear of cyan, 193.3 cm clear of steel (0 overlap).",
        "• Edge path (y=+-210): 0 cm solid hit; decorative capsule overlap 16.09..19.00 cm.",
        "  Camera eye point stays 21.0 cm clear of cyan / 23.3 cm clear of steel.",
        "• No-cowl control (-SBNoKeelPortals / -SBNoKeelPacks, no Fab pack): 0.00 cm.",
        "• Offline geometry only: not skeletal player mesh, not live visibility proof.",
    ]
    ny = by + 124
    for n in notes:
        lines.append(f'<text class="mono" x="{bx+14}" y="{ny}">{n}</text>')
        ny += 14

    # Footer / provenance box (bottom-left)
    fx, fy, fw, fh = 60, 785, 790, 100
    lines.append(f'<rect class="panel" x="{fx}" y="{fy}" width="{fw}" height="{fh}"/>')
    lines.append(f'<text class="h2" x="{fx+14}" y="{fy+22}">Transform, Reflection &amp; Source Gate Provenance</text>')
    fnotes = [
        "• Source anchors: ShieldbreakArena.cpp:103,1084-1244 | shieldbreak_maps.py:265-277 | build_keel_shell_kit.py:584 | SelfTest:4155-58",
        "• Both-faces placement: DoorFrames Yaw=90 deg -> Across=(-1,0,0) -> Side=-1 Out=+X (Yaw=-90, X+30), Side=+1 Out=-X (Yaw=+90, X-30), scale (1,1,1).",
        "• Handedness: FBX GlobalSettings (Coord=-X,Front=+Y,Up=+Z) + Model LclRot(180,0,0)*LclScale(-1,-1,-1)=diag(-1,+1,+1) -> UE identity (+x,+y,+z).",
        "• Raw FBX bounds (-339.841,-39.976,0.000)..(339.841,75.500,469.929) match historical #63 MapArtImport.txt (-339.8,-40,0)..(339.8,75.5,469.9).",
        "• Missing optional Fab wall/floor packs do NOT suppress KeelShellPortal (only -SBNoKeelPacks, -SBNoKeelPortals, -SBNoKeelAlienSlice, -SBNoMapArt do).",
    ]
    fyy = fy + 40
    for fn in fnotes:
        lines.append(f'<text class="mono" x="{fx+14}" y="{fyy}">{fn}</text>')
        fyy += 13

    lines.append("</svg>")
    out_svg.write_text("\n".join(lines) + "\n", encoding="utf-8")


def main() -> int:
    ap = argparse.ArgumentParser(description="Reproducible offline Keel portal jamb encroachment check.")
    ap.add_argument("--repo-root", type=pathlib.Path, default=pathlib.Path(__file__).resolve().parents[3])
    ap.add_argument("--write-svg", type=pathlib.Path, default=None)
    ap.add_argument("--write-json", type=pathlib.Path, default=None)
    args = ap.parse_args()

    repo_root = args.repo_root.resolve()
    fbx_path = repo_root / "Art/Export/MapKit/SM_SB_Kit_KeelShell_Portal.fbx"
    fbx = parse_fbx_binary(fbx_path)

    assert fbx["sha256"] == EXPECTED_FBX_SHA256, f"FBX SHA256 mismatch: {fbx['sha256']}"
    assert len(fbx["tris"]) == EXPECTED_TRIS, f"Triangle count mismatch: {len(fbx['tris'])}"

    xs = [v[0] for v in fbx["verts"]]
    ys = [v[1] for v in fbx["verts"]]
    zs = [v[2] for v in fbx["verts"]]
    bounds_min = (round(min(xs), 3), round(min(ys), 3), round(min(zs), 3))
    bounds_max = (round(max(xs), 3), round(max(ys), 3), round(max(zs), 3))
    for i in range(3):
        assert abs(bounds_min[i] - HISTORICAL_MAPART_BOUNDS[0][i]) <= 0.1
        assert abs(bounds_max[i] - HISTORICAL_MAPART_BOUNDS[1][i]) <= 0.1

    refl = analyze_reflection_and_handedness(fbx)
    assert refl["net_mesh_to_ue_diag"] == (1.0, 1.0, 1.0), f"Unexpected UE axis mapping: {refl['net_mesh_to_ue_diag']}"
    assert all(v < 0 for v in refl["raw_signed_volumes_cm3"].values()), "Expected negative raw FBX volumes after flip_normals()"

    doors = [evaluate_world_door(fbx, name, dx, dy, dz) for name, dx, dy, dz in WINDOW_WALL_DOORS]
    gates = check_source_gates(repo_root)

    # Verify all 4 mirrored doors agree identically in door-local coordinates
    ref_eye = doors[0]["cuts"]["eye_156cm"]["capsule_paths"]
    for d in doors[1:]:
        assert d["cuts"]["eye_156cm"]["capsule_paths"]["center"] == ref_eye["center"]
        assert d["cuts"]["eye_156cm"]["capsule_paths"]["just_clear_edge_pos"] == ref_eye["just_clear_edge_pos"]
        assert d["cuts"]["eye_156cm"]["capsule_paths"]["outside_solid_control_pos"] == ref_eye["outside_solid_control_pos"]
        assert d["cuts"]["eye_156cm"]["capsule_paths"]["missed_cowl_room_control"] == ref_eye["missed_cowl_room_control"]
        assert d["cuts"]["eye_156cm"]["capsule_paths"]["missed_cowl_lateral_control"] == ref_eye["missed_cowl_lateral_control"]

    # Control discrimination assertions
    p_center = ref_eye["center"]
    p_edge = ref_eye["just_clear_edge_pos"]
    p_out = ref_eye["outside_solid_control_pos"]
    p_miss_r = ref_eye["missed_cowl_room_control"]
    p_miss_l = ref_eye["missed_cowl_lateral_control"]
    assert p_center["solid_penetration_cm"] == 0.0 and not p_center["portal_slot_hits"]
    assert p_edge["solid_penetration_cm"] == 0.0 and "M_ShellSteel" in p_edge["portal_slot_hits"] and "M_ShellGlowCyan" in p_edge["portal_slot_hits"]
    assert p_out["solid_penetration_cm"] > 0.0 and "M_ShellHull" in p_out["portal_slot_hits"] and "M_ShellSteel" not in p_out["portal_slot_hits"]
    assert not p_miss_r["portal_slot_hits"] and not p_miss_l["portal_slot_hits"]

    summary = {
        "fbx": {
            "path": "Art/Export/MapKit/SM_SB_Kit_KeelShell_Portal.fbx",
            "size_bytes": fbx["size_bytes"],
            "sha256": fbx["sha256"],
            "version": fbx["version"],
            "vertices": len(fbx["verts"]),
            "polygons": len(fbx["polys"]),
            "triangles": len(fbx["tris"]),
            "slots": fbx["slot_names"],
            "slot_poly_counts": {fbx["slot_names"][k]: v for k, v in sorted(Counter(fbx["mat_idx"]).items())},
            "bounds_min_cm": list(bounds_min),
            "bounds_max_cm": list(bounds_max),
            "historical_63_mapart_bounds_cm": [list(HISTORICAL_MAPART_BOUNDS[0]), list(HISTORICAL_MAPART_BOUNDS[1])],
        },
        "reflection_and_handedness": refl,
        "doors": doors,
        "source_gate_matrix": gates,
    }

    if args.write_svg:
        write_dimensioned_svg(fbx, doors[1], args.write_svg)
    if args.write_json:
        args.write_json.write_text(json.dumps(summary, indent=2) + "\n", encoding="utf-8")

    # Compact deterministic stdout report
    print(f"FBX OK: {fbx['sha256']} ({fbx['size_bytes']} B, {len(fbx['tris'])} tris, slots={fbx['slot_names']})")
    print(f"Bounds OK: {bounds_min} .. {bounds_max} (matches #63 MapArtImport.txt {HISTORICAL_MAPART_BOUNDS[0]}..{HISTORICAL_MAPART_BOUNDS[1]})")
    print(f"Handedness OK: Model diag={refl['model_matrix_diag']}, net UE={refl['net_mesh_to_ue_diag']}, raw +X jamb normal.x={refl['inner_pos_x_jamb_raw_normal_x']}, max X-mirror asym={refl['max_x_mirror_asymmetry_cm']} cm")
    for cut_key in ("torso_100cm", "eye_156cm", "capsule_top_184cm"):
        c = doors[0]["cuts"][cut_key]
        f0 = c["faces"][0]["slots"]
        ep = c["capsule_paths"]["just_clear_edge_pos"]
        cp = c["capsule_paths"]["center"]
        op = c["capsule_paths"]["outside_solid_control_pos"]
        mr = c["capsule_paths"]["missed_cowl_room_control"]
        ml = c["capsule_paths"]["missed_cowl_lateral_control"]
        print(
            f"[{cut_key} Z_local={c['z_local_cm']:.0f} world={c['z_world_cm']:.0f}] "
            f"steel_encr={f0['M_ShellSteel']['encroachment_pos_cm']:.3f} cm, "
            f"cyan_encr={f0['M_ShellGlowCyan']['encroachment_pos_cm']:.3f} cm, "
            f"hull_encr={f0['M_ShellHull']['encroachment_pos_cm']:.3f} cm | "
            f"center_hits={len(cp['portal_slot_hits'])}, "
            f"edge_overlap(steel={ep['portal_slot_hits']['M_ShellSteel']['lateral_overlap_cm']:.3f}, cyan={ep['portal_slot_hits']['M_ShellGlowCyan']['lateral_overlap_cm']:.3f}), "
            f"eye_clear(cyan={ep['camera_center_clear_to_cyan_cm']:.3f}, steel={ep['camera_center_clear_to_steel_jamb_cm']:.3f}) | "
            f"outside_solid_pen={op['solid_penetration_cm']:.1f} hits={sorted(op['portal_slot_hits'])}, "
            f"missed_cowl_hits=({len(mr['portal_slot_hits'])},{len(ml['portal_slot_hits'])})"
        )
    print(f"All 4 mirrored doors verified identically on BOTH faces (internal jamb overlap X_rel={doors[0]['internal_jamb_overlap_x_rel']}).")
    print("Source gate anchors: PASS (9/9 anchors matched).")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
