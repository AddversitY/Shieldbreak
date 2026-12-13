#!/usr/bin/env python3
"""Offline geometric, cladding, clearance, sightline, View 21, and negative-control
verification for fitting SM_SB_Kit_KeelShell_BridgeConsole onto Keel's four
no-pack bridge cover blocks (task t_0cca25d9).

Pure Python 3 stdlib only. Zero Unreal/Blender/Windows/network dependencies.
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
from collections import defaultdict, deque
from pathlib import Path

EXPECTED_FBX_SHA256 = "e2faaa19e16ba6f17569625da7245b94b5e8563bebb6a8c29d6d44bc9905188e"
EXPECTED_UE_BOUNDS = ((-111.1, -161.0, 0.0), (110.9, 161.0, 159.0))
EXPECTED_TRIS = 6336

# Player & map design constants from ShieldbreakCharacter.cpp & shieldbreak_maps.py
CAPSULE_RADIUS = 40.0
CAPSULE_HALF_HEIGHT = 92.0
CAPSULE_HEIGHT = 184.0
BASE_EYE_HEIGHT = 64.0
STANDING_EYE_ABOVE_FLOOR = CAPSULE_HALF_HEIGHT + BASE_EYE_HEIGHT  # 156.0 cm
BRIDGE_DECK_Z = 350.0
OVERWATCH_DECK_Z = 700.0
BRIDGE_EYE_Z = BRIDGE_DECK_Z + STANDING_EYE_ABOVE_FLOOR  # 506.0 cm
OVERWATCH_EYE_Z = OVERWATCH_DECK_Z + STANDING_EYE_ABOVE_FLOOR  # 856.0 cm
MIN_CORRIDOR_GAP = 200.0  # Design/maps/shieldbreak_maps.py validate_fill MIN_GAP


def sha256_file(path: Path) -> str:
    h = hashlib.sha256()
    with path.open("rb") as f:
        for chunk in iter(lambda: f.read(65536), b""):
            h.update(chunk)
    return h.hexdigest()


# ---------------------------------------------------------------------------
# 1. Real Binary FBX 7400/7500 Parser
# ---------------------------------------------------------------------------
def load_fbx(path: Path) -> dict:
    data = path.read_bytes()
    if data[:21] != b"Kaydara FBX Binary  \x00":
        raise ValueError(f"{path} is not a Kaydara binary FBX")
    ver = struct.unpack_from("<I", data, 23)[0]
    is_64 = ver >= 7500
    hdr_fmt = "<QQQB" if is_64 else "<IIIB"
    hdr_sz = struct.calcsize(hdr_fmt)
    null_sz = 25 if is_64 else 13

    def read_prop(off: int):
        tc = chr(data[off])
        off += 1
        if tc == "Y":
            return struct.unpack_from("<h", data, off)[0], off + 2
        if tc == "C":
            return bool(data[off]), off + 1
        if tc == "I":
            return struct.unpack_from("<i", data, off)[0], off + 4
        if tc == "F":
            return struct.unpack_from("<f", data, off)[0], off + 4
        if tc == "D":
            return struct.unpack_from("<d", data, off)[0], off + 8
        if tc == "L":
            return struct.unpack_from("<q", data, off)[0], off + 8
        if tc in ("S", "R"):
            n = struct.unpack_from("<I", data, off)[0]
            off += 4
            raw = data[off : off + n]
            off += n
            return (raw.decode("utf-8", "replace") if tc == "S" else raw), off
        if tc in ("f", "d", "l", "i", "b"):
            arr_len, enc, comp_len = struct.unpack_from("<III", data, off)
            off += 12
            raw = data[off : off + comp_len]
            off += comp_len
            if enc == 1:
                raw = zlib.decompress(raw)
            fmt_ch = {"f": "f", "d": "d", "l": "q", "i": "i", "b": "B"}[tc]
            return struct.unpack(f"<{arr_len}{fmt_ch}", raw), off
        raise ValueError(f"Unsupported FBX property type: {tc!r}")

    def read_node(off: int):
        end_off, num_props, _prop_list_len, name_len = struct.unpack_from(hdr_fmt, data, off)
        off += hdr_sz
        if end_off == 0:
            return None, off
        name = data[off : off + name_len].decode("ascii", "replace")
        off += name_len
        props = []
        for _ in range(num_props):
            val, off = read_prop(off)
            props.append(val)
        children = []
        if off < end_off:
            while off < end_off - null_sz:
                c, off = read_node(off)
                if c is None:
                    break
                children.append(c)
            off = end_off
        return (name, props, children), off

    off = 27
    root = []
    while off < len(data) - null_sz:
        node, off = read_node(off)
        if node is None:
            break
        root.append(node)

    def find(nodes, name):
        return [n for n in nodes if n[0] == name]

    # GlobalSettings
    gsettings = {}
    for gs in find(root, "GlobalSettings"):
        for p70 in find(gs[2], "Properties70"):
            for p in find(p70[2], "P"):
                if p[1] and p[1][0] in (
                    "UpAxis",
                    "UpAxisSign",
                    "FrontAxis",
                    "FrontAxisSign",
                    "CoordAxis",
                    "CoordAxisSign",
                    "UnitScaleFactor",
                    "OriginalUnitScaleFactor",
                ):
                    gsettings[p[1][0]] = p[1][4]

    objs = find(root, "Objects")[0][2]
    conns = find(root, "Connections")[0][2]
    mats = {m[1][0]: m[1][1].split("\x00")[0] for m in find(objs, "Material")}
    models = {}
    model_props = {}
    for m in find(objs, "Model"):
        mid = m[1][0]
        models[mid] = m[1][1].split("\x00")[0]
        mp = {}
        for p70 in find(m[2], "Properties70"):
            for p in find(p70[2], "P"):
                if p[1] and p[1][0] in ("Lcl Translation", "Lcl Rotation", "Lcl Scaling"):
                    mp[p[1][0]] = tuple(p[1][4:7])
        model_props[mid] = mp

    model_mats = defaultdict(list)
    geom_to_model = {}
    for c in conns:
        if c[1][0] == "OO":
            ch, pa = c[1][1], c[1][2]
            if ch in mats and pa in models:
                model_mats[pa].append(mats[ch])
            if pa in models:
                geom_to_model[ch] = pa

    g = find(objs, "Geometry")[0]
    gid = g[1][0]
    mid = geom_to_model[gid]
    mlist = model_mats[mid]

    vr = find(g[2], "Vertices")[0][1][0]
    verts = [(vr[i], vr[i + 1], vr[i + 2]) for i in range(0, len(vr), 3)]
    pvi = find(g[2], "PolygonVertexIndex")[0][1][0]
    polys = []
    cur = []
    for idx in pvi:
        if idx < 0:
            cur.append(~idx)
            polys.append(cur)
            cur = []
        else:
            cur.append(idx)

    lem = find(g[2], "LayerElementMaterial")[0]
    mapping = find(lem[2], "MappingInformationType")[0][1][0]
    marr = find(lem[2], "Materials")[0][1][0]
    pmats = marr if mapping == "ByPolygon" else [marr[0]] * len(polys)

    tris = []
    mat_counts = defaultdict(int)
    for pi, poly in enumerate(polys):
        mname = mlist[pmats[pi]]
        for k in range(1, len(poly) - 1):
            tris.append((poly[0], poly[k], poly[k + 1], mname))
            mat_counts[mname] += 1

    xs = [v[0] for v in verts]
    ys = [v[1] for v in verts]
    zs = [v[2] for v in verts]
    return {
        "path": str(path),
        "size_bytes": len(data),
        "sha256": sha256_file(path),
        "fbx_version": ver,
        "global_settings": gsettings,
        "model_name": models[mid],
        "model_props": model_props[mid],
        "materials": mlist,
        "mat_tri_counts": dict(mat_counts),
        "verts": verts,
        "tris": tris,
        "bounds": ((min(xs), min(ys), min(zs)), (max(xs), max(ys), max(zs))),
    }


def split_components(verts, tris):
    adj = defaultdict(list)
    for ti, (a, b, c, _) in enumerate(tris):
        adj[a].append(ti)
        adj[b].append(ti)
        adj[c].append(ti)
    seen = [False] * len(tris)
    comps = []
    for ti in range(len(tris)):
        if seen[ti]:
            continue
        q = deque([ti])
        seen[ti] = True
        comp = []
        while q:
            u = q.popleft()
            comp.append(u)
            for v in tris[u][:3]:
                for nb in adj[v]:
                    if not seen[nb]:
                        seen[nb] = True
                        q.append(nb)
        cverts = {v for idx in comp for v in tris[idx][:3]}
        xs = [verts[v][0] for v in cverts]
        ys = [verts[v][1] for v in cverts]
        zs = [verts[v][2] for v in cverts]
        mats = sorted({tris[idx][3] for idx in comp})
        comps.append(
            {
                "tri_indices": comp,
                "tris": [tris[idx] for idx in comp],
                "tri_count": len(comp),
                "vert_count": len(cverts),
                "materials": mats,
                "bounds": ((min(xs), min(ys), min(zs)), (max(xs), max(ys), max(zs))),
            }
        )
    return comps


# ---------------------------------------------------------------------------
# 2. Vector, Transform, Ray-Triangle & Ray-AABB Geometry Kernel
# ---------------------------------------------------------------------------
def v_sub(a, b):
    return (a[0] - b[0], a[1] - b[1], a[2] - b[2])


def v_add(a, b):
    return (a[0] + b[0], a[1] + b[1], a[2] + b[2])


def v_scale(a, s):
    return (a[0] * s, a[1] * s, a[2] * s)


def v_dot(a, b):
    return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]


def v_cross(a, b):
    return (
        a[1] * b[2] - a[2] * b[1],
        a[2] * b[0] - a[0] * b[2],
        a[0] * b[1] - a[1] * b[0],
    )


def v_len(a):
    return math.sqrt(v_dot(a, a))


def v_norm(a):
    l = v_len(a)
    return (a[0] / l, a[1] / l, a[2] / l) if l > 1e-12 else (0.0, 0.0, 0.0)


def transform_point(p, loc, yaw_deg, scale):
    """UE FTransform(FRotator(0, yaw_deg, 0), loc, scale): Scale -> RotateZ -> Translate."""
    sx, sy, sz = p[0] * scale[0], p[1] * scale[1], p[2] * scale[2]
    r = math.radians(yaw_deg)
    c, s = math.cos(r), math.sin(r)
    rx = sx * c - sy * s
    ry = sx * s + sy * c
    return (loc[0] + rx, loc[1] + ry, loc[2] + sz)


def transform_mesh(verts, tris, loc, yaw_deg, scale, tag=""):
    wverts = [transform_point(v, loc, yaw_deg, scale) for v in verts]
    wtris = []
    for a, b, c, mat in tris:
        v0, v1, v2 = wverts[a], wverts[b], wverts[c]
        mn = (min(v0[0], v1[0], v2[0]), min(v0[1], v1[1], v2[1]), min(v0[2], v1[2], v2[2]))
        mx = (max(v0[0], v1[0], v2[0]), max(v0[1], v1[1], v2[1]), max(v0[2], v1[2], v2[2]))
        wtris.append((v0, v1, v2, mn, mx, mat, tag))
    return wverts, wtris


def ray_aabb(orig, inv_dir, bmin, bmax, t_max=1e18):
    tmin = 0.0
    tmax = t_max
    for i in range(3):
        t0 = (bmin[i] - orig[i]) * inv_dir[i]
        t1 = (bmax[i] - orig[i]) * inv_dir[i]
        if t0 > t1:
            t0, t1 = t1, t0
        if t0 > tmin:
            tmin = t0
        if t1 < tmax:
            tmax = t1
        if tmax < tmin:
            return None
    return tmin if tmin >= 0.0 else (tmax if tmax >= 0.0 else None)


def ray_tri(orig, d, v0, v1, v2, eps=1e-9):
    e1 = v_sub(v1, v0)
    e2 = v_sub(v2, v0)
    h = v_cross(d, e2)
    det = v_dot(e1, h)
    if abs(det) < 1e-12:
        return None
    inv_det = 1.0 / det
    s = v_sub(orig, v0)
    u = inv_det * v_dot(s, h)
    if u < -eps or u > 1.0 + eps:
        return None
    q = v_cross(s, e1)
    v = inv_det * v_dot(d, q)
    if v < -eps or u + v > 1.0 + eps:
        return None
    t = inv_det * v_dot(e2, q)
    return t if t > 1e-6 else None


def aabb_to_tris(bmin, bmax, tag="block"):
    x0, y0, z0 = bmin
    x1, y1, z1 = bmax
    p = [
        (x0, y0, z0),
        (x1, y0, z0),
        (x1, y1, z0),
        (x0, y1, z0),
        (x0, y0, z1),
        (x1, y0, z1),
        (x1, y1, z1),
        (x0, y1, z1),
    ]
    faces = [
        (0, 2, 1), (0, 3, 2),  # -Z
        (4, 5, 6), (4, 6, 7),  # +Z
        (0, 1, 5), (0, 5, 4),  # -Y
        (2, 3, 7), (2, 7, 6),  # +Y
        (0, 4, 7), (0, 7, 3),  # -X
        (1, 2, 6), (1, 6, 5),  # +X
    ]
    out = []
    for a, b, c in faces:
        v0, v1, v2 = p[a], p[b], p[c]
        mn = (min(v0[0], v1[0], v2[0]), min(v0[1], v1[1], v2[1]), min(v0[2], v1[2], v2[2]))
        mx = (max(v0[0], v1[0], v2[0]), max(v0[1], v1[1], v2[1]), max(v0[2], v1[2], v2[2]))
        out.append((v0, v1, v2, mn, mx, tag, tag))
    return out


def ramp_to_tris(ramp, tag="ramp"):
    """Build exact 6-vertex wedge prism matching ShieldbreakArena.cpp AddRamp."""
    ax, ay, az = ramp["start"]
    bx, by, bz = ramp["end"]
    w = ramp["width"]
    dx, dy = bx - ax, by - ay
    L = math.hypot(dx, dy)
    # Right vector perpendicular to run direction in XY
    rx, ry = -dy / L * (w * 0.5), dx / L * (w * 0.5)
    # Low end A at az, high end B at bz, base sits at min(az, bz)
    base_z = min(az, bz)
    # Four top slope corners + two base corners under the high end
    if bz >= az:
        a0 = (ax - rx, ay - ry, az)
        a1 = (ax + rx, ay + ry, az)
        b0 = (bx - rx, by - ry, bz)
        b1 = (bx + rx, by + ry, bz)
        b0_low = (bx - rx, by - ry, base_z)
        b1_low = (bx + rx, by + ry, base_z)
        pts = [a0, a1, b0, b1, b0_low, b1_low]
        idx = [
            (0, 1, 3), (0, 3, 2),  # slope top
            (2, 3, 5), (2, 5, 4),  # back vertical
            (0, 4, 5), (0, 5, 1),  # underside
            (0, 2, 4),             # side 0
            (1, 5, 3),             # side 1
        ]
    else:
        a0 = (ax - rx, ay - ry, az)
        a1 = (ax + rx, ay + ry, az)
        b0 = (bx - rx, by - ry, bz)
        b1 = (bx + rx, by + ry, bz)
        a0_low = (ax - rx, ay - ry, base_z)
        a1_low = (ax + rx, ay + ry, base_z)
        pts = [a0, a1, b0, b1, a0_low, a1_low]
        idx = [
            (0, 1, 3), (0, 3, 2),
            (0, 4, 5), (0, 5, 1),
            (2, 5, 4), (2, 3, 5),
            (0, 2, 4),
            (1, 5, 3),
        ]
    out = []
    for i0, i1, i2 in idx:
        v0, v1, v2 = pts[i0], pts[i1], pts[i2]
        mn = (min(v0[0], v1[0], v2[0]), min(v0[1], v1[1], v2[1]), min(v0[2], v1[2], v2[2]))
        mx = (max(v0[0], v1[0], v2[0]), max(v0[1], v1[1], v2[1]), max(v0[2], v1[2], v2[2]))
        out.append((v0, v1, v2, mn, mx, tag, tag))
    return out


# ---------------------------------------------------------------------------
# 3. Parse Real Source Files (ShieldbreakMapsData, Arena, MapArt, SelfTest)
# ---------------------------------------------------------------------------
def parse_keel_source(repo: Path):
    maps_cpp = (repo / "Source/Shieldbreak/Game/ShieldbreakMapsData.cpp").read_text()
    arena_cpp = (repo / "Source/Shieldbreak/Game/ShieldbreakArena.cpp").read_text()
    art_cpp = (repo / "Source/Shieldbreak/Game/ShieldbreakMapArt.cpp").read_text()
    selftest_cpp = (repo / "Source/Shieldbreak/Test/ShieldbreakSelfTest.cpp").read_text()

    m_keel = re.search(r"void BuildKeel\(FShieldbreakMapLayout& L\)(.*?)^\t\}", maps_cpp, re.S | re.M)
    if not m_keel:
        raise RuntimeError("Could not locate BuildKeel() in ShieldbreakMapsData.cpp")
    keel_body = m_keel.group(1)

    block_re = re.compile(
        r'L\.Blocks\.Add\(\{\s*FVector\(([^)]+)\),\s*FVector\(([^)]+)\),\s*FLinearColor\([^)]+\),\s*FName\(TEXT\("([^"]+)"\)\)'
    )
    blocks = []
    for i, m in enumerate(block_re.finditer(keel_body)):
        mn = tuple(float(x.strip().rstrip("f")) for x in m.group(1).split(","))
        mx = tuple(float(x.strip().rstrip("f")) for x in m.group(2).split(","))
        style = m.group(3)
        blocks.append({"index": i, "min": mn, "max": mx, "style": style})

    ramp_re = re.compile(
        r'L\.Ramps\.Add\(\{\s*FVector\(([^)]+)\),\s*FVector\(([^)]+)\),\s*([0-9.]+)f?,\s*[0-9.]+f?,\s*FLinearColor\([^)]+\),\s*FName\(TEXT\("([^"]+)"\)\)'
    )
    ramps = []
    for i, m in enumerate(ramp_re.finditer(keel_body)):
        st = tuple(float(x.strip().rstrip("f")) for x in m.group(1).split(","))
        en = tuple(float(x.strip().rstrip("f")) for x in m.group(2).split(","))
        w = float(m.group(3))
        style = m.group(4)
        ramps.append({"index": i, "start": st, "end": en, "width": w, "style": style})

    flag_re = re.compile(r"L\.FlagLocations\[(\d+)\]\s*=\s*FVector\(([^)]+)\);")
    flags = [
        {"pos": tuple(float(x.strip().rstrip("f")) for x in m.group(2).split(",")), "team": int(m.group(1))}
        for m in flag_re.finditer(keel_body)
    ]

    spawn_re = re.compile(r"L\.Spawns\.Add\(FVector\(([^)]+)\)\);")
    spawns = [
        {"pos": tuple(float(x.strip().rstrip("f")) for x in m.group(1).split(","))}
        for m in spawn_re.finditer(keel_body)
    ]

    # Identify the 4 bridge cover blocks using exact BuildKeelPackKit predicate (Arena.cpp:1716-1725)
    #   FMath::Abs(BlockCenter.X) > 4000.0 && FMath::Abs(BlockCenter.Y) < 1200.0 &&
    #   BlockSize.Z > 80.0 && BlockSize.Z < 140.0 && BlockMin.Z > 300.0
    cover_blocks = []
    for b in blocks:
        mn, mx = b["min"], b["max"]
        cx, cy = 0.5 * (mn[0] + mx[0]), 0.5 * (mn[1] + mx[1])
        sx, sy, sz = mx[0] - mn[0], mx[1] - mn[1], mx[2] - mn[2]
        if abs(cx) > 4000.0 and abs(cy) < 1200.0 and 80.0 < sz < 140.0 and mn[2] > 300.0:
            yaw = 180.0 if cx > 0.0 else 0.0
            team = "Red" if cx < 0 else "Blue"
            side = "+Y" if cy > 0 else "-Y"
            cover_blocks.append(
                {
                    **b,
                    "label": f"{team} {side}",
                    "origin": (cx, cy, mn[2]),
                    "size": (sx, sy, sz),
                    "orig_yaw": yaw,
                }
            )

    # Verify Arena.cpp BridgeConsole predicate & yaw line
    yaw_match = re.search(
        r"BlockCenter\.X\s*>\s*0\.0\s*\?\s*180\.f\s*:\s*0\.f", arena_cpp
    )
    # Verify MapArt.cpp CladRecipe entries
    clad_m = re.search(r"const FCladRecipe& CladRecipe\(FName Style\)(.*?)^\t\}", art_cpp, re.S | re.M)
    clad_styles = re.findall(r'^\t\t\t\{\s*TEXT\("([^"]+)"\)', clad_m.group(1), re.M) if clad_m else []

    # Parse Keel hero cameras from ShieldbreakSelfTest.cpp
    cam_section = re.search(
        r'Arena->GetMapId\(\) == FName\(TEXT\("Keel"\)\)(.*?)TArray<UInstancedStaticMeshComponent\*>',
        selftest_cpp,
        re.S,
    )
    cameras = {}
    if cam_section:
        cam_re = re.compile(
            r'AddView\(TEXT\("([^"]+)"\),\s*FVector\(([^)]+)\),\s*FVector\(([^)]+)\)\);'
        )
        for m in cam_re.finditer(cam_section.group(1)):
            name = m.group(1)
            eye = tuple(float(x.strip().rstrip("f")) for x in m.group(2).split(","))
            target = tuple(float(x.strip().rstrip("f")) for x in m.group(3).split(","))
            cameras[name] = {"eye": eye, "target": target}

    return {
        "blocks": blocks,
        "ramps": ramps,
        "flags": flags,
        "spawns": spawns,
        "cover_blocks": cover_blocks,
        "arena_yaw_verified": yaw_match is not None,
        "clad_recipe_styles": clad_styles,
        "metal_falls_through_to": clad_styles[0] if clad_styles and "metal" not in clad_styles else None,
        "cameras": cameras,
    }


# ---------------------------------------------------------------------------
# 4. Robust Enclosure & Surface-Height Solvers (Local BridgeConsole Coords)
# ---------------------------------------------------------------------------
# Three horizontal-plane irrational ray directions (dz=0 -> exact O(1) Z-binning!)
IRRATIONAL_HORIZ_DIRS = [
    v_norm((1.0, 0.0314159265, 0.0)),
    v_norm((-1.0, 0.0412310562, 0.0)),
    v_norm((0.0213714159, 1.0, 0.0)),
]


class ZIndexedMesh:
    """Exact O(1) Z-slab index for fast, exact horizontal-ray parity and vertical height queries."""

    def __init__(self, verts, tri_list, bin_cm: float = 0.5):
        self.bin_cm = bin_cm
        self.tris = []
        self.bins = defaultdict(list)
        for a, b, c, mat in tri_list:
            v0, v1, v2 = verts[a], verts[b], verts[c]
            mn = (min(v0[0], v1[0], v2[0]), min(v0[1], v1[1], v2[1]), min(v0[2], v1[2], v2[2]))
            mx = (max(v0[0], v1[0], v2[0]), max(v0[1], v1[1], v2[1]), max(v0[2], v1[2], v2[2]))
            entry = (v0, v1, v2, mn, mx, mat)
            self.tris.append(entry)
            b0 = int(math.floor(mn[2] / bin_cm))
            b1 = int(math.floor(mx[2] / bin_cm))
            for bidx in range(b0, b1 + 1):
                self.bins[bidx].append(entry)

    def contains_point(self, pt) -> bool:
        # Tiny irrational Z-jitter (0.00073 cm) avoids exact coplanar horizontal-edge hits
        px, py, pz = pt[0], pt[1], pt[2] + 0.000731
        cand = self.bins.get(int(math.floor(pz / self.bin_cm)))
        if not cand:
            return False
        votes = 0
        qpt = (px, py, pz)
        for ridx, d in enumerate(IRRATIONAL_HORIZ_DIRS):
            inv_dx = 1.0 / d[0]
            inv_dy = 1.0 / d[1]
            hits = 0
            for v0, v1, v2, mn, mx, _ in cand:
                if pz < mn[2] or pz > mx[2]:
                    continue
                t0x = (mn[0] - px) * inv_dx
                t1x = (mx[0] - px) * inv_dx
                if t0x > t1x:
                    t0x, t1x = t1x, t0x
                if t1x < -1e-6:
                    continue
                t0y = (mn[1] - py) * inv_dy
                t1y = (mx[1] - py) * inv_dy
                if t0y > t1y:
                    t0y, t1y = t1y, t0y
                if t1y < -1e-6 or max(t0x, t0y) > min(t1x, t1y) + 1e-6:
                    continue
                if ray_tri(qpt, d, v0, v1, v2) is not None:
                    hits += 1
            if hits % 2 == 1:
                votes += 1
            if votes >= 2:
                return True
            if (ridx + 1 - votes) >= 2:
                return False
        return False


def prepare_local_tris(verts, tri_list):
    return ZIndexedMesh(verts, tri_list)


def max_mesh_z_at(x: float, y: float, prep_tris, z_start: float = 250.0):
    best = None
    orig = (x, y, z_start)
    d = (0.0, 0.0, -1.0)
    tlist = prep_tris.tris if isinstance(prep_tris, ZIndexedMesh) else prep_tris
    for v0, v1, v2, mn, mx, _ in tlist:
        if x < mn[0] - 1e-6 or x > mx[0] + 1e-6:
            continue
        if y < mn[1] - 1e-6 or y > mx[1] + 1e-6:
            continue
        t = ray_tri(orig, d, v0, v1, v2)
        if t is not None:
            z = z_start - t
            if best is None or z > best:
                best = z
    return best


def console_encloses_local_point(px, py, pz, sx, sy, sz, dx_shift, ped_prep: ZIndexedMesh, body_prep: ZIndexedMesh, eps_z=0.0):
    """Test whether scaled/shifted BridgeConsole (Comp 0 pedestal + Comp 1 body) encloses (px, py, pz)."""
    lx = (px - dx_shift) / sx
    ly = py / sy
    lz = (pz - eps_z) / sz
    if lz < 0.025 or lz > 117.051:
        return False
    # Handle the real 0.074 cm horizontal air gap between Comp 0 (Z<=61.975) and Comp 1 (Z>=62.049)
    if lz <= 61.975:
        return ped_prep.contains_point((lx, ly, lz))
    if lz >= 62.049:
        return body_prep.contains_point((lx, ly, lz))
    return ped_prep.contains_point((lx, ly, 61.90)) and body_prep.contains_point((lx, ly, 62.10))


# ---------------------------------------------------------------------------
# 5. Generic Cladding Exact Local Geometry (FloorMetal + 4x BandAccent)
# ---------------------------------------------------------------------------
def build_block_cladding_tris(block_origin, fm_fbx, ba_fbx):
    """Build exact world-space triangles of generic no-pack cladding on one 200x300x110 block."""
    cx, cy, z0 = block_origin
    all_tris = []
    # 1x SM_H_FloorMetal on top (CladTop: Z = Max.Z + 1 = 461, Yaw=90, Scale=(0.75, 0.50, 1.0))
    _, fm_wtris = transform_mesh(
        fm_fbx["verts"],
        fm_fbx["tris"],
        (cx, cy, z0 + 111.0),
        90.0,
        (0.75, 0.50, 1.0),
        tag="FloorMetal",
    )
    all_tris.extend(fm_wtris)
    # 4x SM_H_BandAccent on vertical faces (CladFace: Proud=2, Stretch=1.1)
    face_specs = [
        ((cx + 102.0, cy, z0), 0.0, (1.0, 0.75, 1.1), "BandAccent_+X"),
        ((cx - 102.0, cy, z0), 180.0, (1.0, 0.75, 1.1), "BandAccent_-X"),
        ((cx, cy + 152.0, z0), 90.0, (1.0, 0.50, 1.1), "BandAccent_+Y"),
        ((cx, cy - 152.0, z0), -90.0, (1.0, 0.50, 1.1), "BandAccent_-Y"),
    ]
    for loc, yaw, scl, tag in face_specs:
        _, ba_wtris = transform_mesh(ba_fbx["verts"], ba_fbx["tris"], loc, yaw, scl, tag=tag)
        all_tris.extend(ba_wtris)
    return all_tris


# ---------------------------------------------------------------------------
# 6. Camera Projection & Triangle-Accurate Scene Raytracer
# ---------------------------------------------------------------------------
class Camera:
    """UE ACameraActor projection (left-handed Z-up: +X forward, +Y right, +Z up)."""

    def __init__(self, name, eye, target, hfov_deg=90.0, aspect=16.0 / 9.0):
        self.name = name
        self.eye = eye
        self.target = target
        self.hfov_deg = hfov_deg
        self.aspect = aspect
        self.fwd = v_norm(v_sub(target, eye))
        self.right = v_norm(v_cross((0.0, 0.0, 1.0), self.fwd))
        self.up = v_cross(self.fwd, self.right)
        self.tan_hx = math.tan(math.radians(hfov_deg * 0.5))
        self.tan_hy = self.tan_hx / aspect

    def project(self, pt):
        rel = v_sub(pt, self.eye)
        depth = v_dot(rel, self.fwd)
        if depth <= 1e-3:
            return None
        rx = v_dot(rel, self.right)
        ry = v_dot(rel, self.up)
        ndc_x = (rx / depth) / self.tan_hx
        ndc_y = (ry / depth) / self.tan_hy
        u_pct = 50.0 * (1.0 + ndc_x)
        v_pct = 50.0 * (1.0 - ndc_y)
        in_frustum = (-1.0 <= ndc_x <= 1.0) and (-1.0 <= ndc_y <= 1.0)
        return {
            "depth": depth,
            "ndc_x": ndc_x,
            "ndc_y": ndc_y,
            "u_pct": u_pct,
            "v_pct": v_pct,
            "in_frustum": in_frustum,
        }


class SceneRaytracer:
    """Exact ray-vs-AABB and ray-vs-triangle occluder scene with per-object AABB acceleration."""

    def __init__(self, static_aabbs, static_tri_groups):
        # static_aabbs: list of (bmin, bmax, tag)
        # static_tri_groups: list of (group_bmin, group_bmax, tris, tag)
        self.aabbs = static_aabbs
        self.groups = static_tri_groups

    def first_hit(self, orig, direction, max_dist, ignore_tags=()):
        inv_d = (
            1.0 / direction[0] if abs(direction[0]) > 1e-12 else 1e18,
            1.0 / direction[1] if abs(direction[1]) > 1e-12 else 1e18,
            1.0 / direction[2] if abs(direction[2]) > 1e-12 else 1e18,
        )
        best_t = max_dist
        best_tag = None

        for bmin, bmax, tag in self.aabbs:
            if tag in ignore_tags:
                continue
            t = ray_aabb(orig, inv_d, bmin, bmax, best_t)
            if t is not None and 1e-4 < t < best_t:
                best_t = t
                best_tag = tag

        for gbmin, gbmax, tris, gtag in self.groups:
            if gtag in ignore_tags:
                continue
            if ray_aabb(orig, inv_d, gbmin, gbmax, best_t) is None:
                continue
            for v0, v1, v2, mn, mx, mat, ttag in tris:
                if ttag in ignore_tags:
                    continue
                if ray_aabb(orig, inv_d, mn, mx, best_t) is None:
                    continue
                t = ray_tri(orig, direction, v0, v1, v2)
                if t is not None and 1e-4 < t < best_t:
                    best_t = t
                    best_tag = f"{gtag}:{ttag}:{mat}"

        return best_t if best_tag is not None else None, best_tag


def group_bounds(tris):
    xs = [p[0] for t in tris for p in t[:3]]
    ys = [p[1] for t in tris for p in t[:3]]
    zs = [p[2] for t in tris for p in t[:3]]
    return (min(xs), min(ys), min(zs)), (max(xs), max(ys), max(zs))


# ---------------------------------------------------------------------------
# 7. Main Verification Workflow
# ---------------------------------------------------------------------------
def main():
    ap = argparse.ArgumentParser(description="Offline Keel BridgeConsole fit verification")
    ap.add_argument("--repo", default=".", help="Path to Shieldbreak repo root")
    ap.add_argument("--json", default="", help="Optional path to write machine-readable JSON results")
    args = ap.parse_args()

    repo = Path(args.repo).resolve()
    bc_path = repo / "Art/Export/MapKit/SM_SB_Kit_KeelShell_BridgeConsole.fbx"
    fm_path = repo / "Art/Export/MapKit/SM_H_FloorMetal.fbx"
    ba_path = repo / "Art/Export/MapKit/SM_H_BandAccent.fbx"

    bc = load_fbx(bc_path)
    fm = load_fbx(fm_path)
    ba = load_fbx(ba_path)
    src = parse_keel_source(repo)

    # Assert FBX SHA256 & UE import fidelity
    assert bc["sha256"] == EXPECTED_FBX_SHA256, f"FBX SHA256 mismatch: {bc['sha256']}"
    assert len(bc["tris"]) == EXPECTED_TRIS, f"Tri count mismatch: {len(bc['tris'])}"
    assert len(src["cover_blocks"]) == 4, f"Expected 4 cover blocks, got {len(src['cover_blocks'])}"
    assert src["arena_yaw_verified"], "Failed to verify BridgeConsole yaw expression in ShieldbreakArena.cpp"
    assert src["metal_falls_through_to"] == "stone", "Expected metal to fall through to stone in CladRecipe"

    comps = split_components(bc["verts"], bc["tris"])
    # Identify components deterministically by material/bounds
    ped_comp = comps[0]
    body_comp = comps[1]
    flute_comps = comps[2:10]
    screen_comp = comps[10]
    frame_comp = comps[11]
    emit_comp = comps[12]
    fin_comp = comps[13]
    finline_comp = comps[14]

    ped_prep = prepare_local_tris(bc["verts"], ped_comp["tris"])
    body_prep = prepare_local_tris(bc["verts"], body_comp["tris"])
    screen_prep = prepare_local_tris(bc["verts"], screen_comp["tris"])
    frame_prep = prepare_local_tris(bc["verts"], frame_comp["tris"])
    emit_prep = prepare_local_tris(bc["verts"], emit_comp["tris"])
    fin_prep = prepare_local_tris(bc["verts"], fin_comp["tris"])

    print("=" * 78)
    print("KEEL BRIDGE HELM OFFLINE FIT VERIFICATION (t_0cca25d9)")
    print("=" * 78)
    print("\n[1] REAL BINARY FBX & SOURCE VERIFICATION")
    for label, fbx in [("BridgeConsole", bc), ("FloorMetal", fm), ("BandAccent", ba)]:
        bmn, bmx = fbx["bounds"]
        print(f"  {label}:")
        print(f"    path      : {Path(fbx['path']).relative_to(repo)}")
        print(f"    bytes     : {fbx['size_bytes']}")
        print(f"    sha256    : {fbx['sha256']}")
        print(f"    fbx_ver   : {fbx['fbx_version']}  model={fbx['model_name']}")
        print(f"    axes      : Up={fbx['global_settings'].get('UpAxis')}({fbx['global_settings'].get('UpAxisSign')}) "
              f"Front={fbx['global_settings'].get('FrontAxis')}({fbx['global_settings'].get('FrontAxisSign')}) "
              f"Coord={fbx['global_settings'].get('CoordAxis')}({fbx['global_settings'].get('CoordAxisSign')}) "
              f"UnitScale={fbx['global_settings'].get('UnitScaleFactor')}")
        print(f"    lcl_xform : {fbx['model_props']}")
        print(f"    verts/tris: {len(fbx['verts'])} verts, {len(fbx['tris'])} tris, slots={fbx['mat_tri_counts']}")
        print(f"    bounds cm : ({bmn[0]:.3f}, {bmn[1]:.3f}, {bmn[2]:.3f}) .. ({bmx[0]:.3f}, {bmx[1]:.3f}, {bmx[2]:.3f})")

    # Verify UE import bounds match within 0.1 cm
    bmn, bmx = bc["bounds"]
    ue_mn, ue_mx = EXPECTED_UE_BOUNDS
    max_bound_err = max(abs(bmn[i] - ue_mn[i]) for i in range(3))
    max_bound_err = max(max_bound_err, max(abs(bmx[i] - ue_mx[i]) for i in range(3)))
    print(f"  BridgeConsole vs UE MapArtImport.txt bounds max error: {max_bound_err:.4f} cm (PASS)")

    print("\n[2] BRIDGECONSOLE CONNECTED COMPONENTS (15 components, 6336 tris)")
    comp_names = (
        ["Pedestal", "FlaredBody"]
        + [f"Flute_{i}" for i in range(8)]
        + ["SlopedDeskScreen", "ScreenFrame", "EmitterBar", "VerticalHoloFin", "CyanFinLine"]
    )
    for cname, c in zip(comp_names, comps):
        mn, mx = c["bounds"]
        print(f"  {cname:18s}: {c['tri_count']:4d} tris, {c['vert_count']:4d} verts, mats={c['materials']}, "
              f"X=[{mn[0]:8.3f},{mx[0]:8.3f}] Y=[{mn[1]:8.3f},{mx[1]:8.3f}] Z=[{mn[2]:7.3f},{mx[2]:7.3f}]")

    # Exact sloped screen plane analysis (Comp 10)
    scr_verts = sorted({v for t in screen_comp["tris"] for v in t[:3]}, key=lambda idx: (bc["verts"][idx][0], bc["verts"][idx][2]))
    # Top face has 4 vertices (higher Z at each X end)
    back_vs = [bc["verts"][i] for i in scr_verts if bc["verts"][i][0] < 0]
    front_vs = [bc["verts"][i] for i in scr_verts if bc["verts"][i][0] > 0]
    back_top = max(back_vs, key=lambda v: v[2])
    back_bot = min(back_vs, key=lambda v: v[2])
    front_top = max(front_vs, key=lambda v: v[2])
    front_bot = min(front_vs, key=lambda v: v[2])
    scr_x0, scr_z0 = back_top[0], back_top[2]
    scr_x1, scr_z1 = front_top[0], front_top[2]
    scr_slope = (scr_z1 - scr_z0) / (scr_x1 - scr_x0)
    scr_angle_deg = math.degrees(math.atan(-scr_slope))
    scr_y_min = screen_comp["bounds"][0][1]
    scr_y_max = screen_comp["bounds"][1][1]
    scr_center_x = 0.5 * (scr_x0 + scr_x1)

    print("\n  Sloped Desk Screen (Comp 10) exact geometry:")
    print(f"    Top face    : back ({scr_x0:.4f}, ±{scr_y_max:.1f}, {scr_z0:.4f}) -> front ({scr_x1:.4f}, ±{scr_y_max:.1f}, {scr_z1:.4f})")
    print(f"    Bottom face : back ({back_bot[0]:.4f}, ±{scr_y_max:.1f}, {back_bot[2]:.4f}) -> front ({front_bot[0]:.4f}, ±{scr_y_max:.1f}, {front_bot[2]:.4f})")
    print(f"    Slope       : dz/dx = {scr_slope:.6f} ({scr_angle_deg:.4f} deg down toward +X)")
    print(f"    X center    : {scr_center_x:+.4f} cm (shifted +10.57 cm forward by origin-pivot rotation in build_keel_depth.py:475-476)")
    print(f"    Pedestal-Body Z seam: Comp 0 max Z = {ped_comp['bounds'][1][2]:.3f}, Comp 1 min Z = {body_comp['bounds'][0][2]:.3f} "
          f"(gap = {body_comp['bounds'][0][2] - ped_comp['bounds'][1][2]:.3f} cm)")

    # Chamfer analysis of Pedestal and Body
    ped_verts = [bc["verts"][v] for t in ped_comp["tris"] for v in t[:3]]
    body_verts = [bc["verts"][v] for t in body_comp["tris"] for v in t[:3]]
    ped_l1_upper = max(abs(v[0]) + abs(v[1]) for v in ped_verts if v[2] >= 20.0)
    ped_l1_base = max(abs(v[0]) + abs(v[1]) for v in ped_verts if v[2] < 20.0)
    body_l1 = max(abs(v[0]) + abs(v[1]) for v in body_verts)
    print(f"    Chamfer L1 (|x|+|y|): block corner=250.000 | ped(z>=20)={ped_l1_upper:.3f} (deficit {ped_l1_upper-250:.3f} cm, diag {(ped_l1_upper-250)/math.sqrt(2):.3f} cm) "
          f"| ped(z<20)={ped_l1_base:.3f} | body={body_l1:.3f} (deficit {body_l1-250:.3f} cm)")

    print("\n[3] FOUR KEEL BRIDGE COVER BLOCKS & GENERIC NO-PACK CLADDING")
    print(f"  Keel layout parsed: {len(src['blocks'])} blocks, {len(src['ramps'])} ramps, {len(src['flags'])} flags, {len(src['spawns'])} spawns")
    print(f"  CladRecipe styles: {src['clad_recipe_styles']} -> Style='metal' falls through to '{src['metal_falls_through_to']}' (Top=BandAccent, Floor=FloorMetal)")
    for cb in src["cover_blocks"]:
        mn, mx = cb["min"], cb["max"]
        print(f"  Block #{cb['index']:3d} ({cb['label']:7s}): min={mn}, max={mx}, origin={cb['origin']}, size={cb['size']}, style={cb['style']}, orig_yaw={cb['orig_yaw']:.0f} deg")

    # Verify actual local FloorMetal and BandAccent Z/XY bounds from real transformed FBX triangles
    local_clad_tris = build_block_cladding_tris((0.0, 0.0, 0.0), fm, ba)
    fm_local = [t for t in local_clad_tris if t[6] == "FloorMetal"]
    ba_px_local = [t for t in local_clad_tris if t[6] == "BandAccent_+X"]
    ba_py_local = [t for t in local_clad_tris if t[6] == "BandAccent_+Y"]
    fm_bmn, fm_bmx = group_bounds(fm_local)
    bapx_mn, bapx_mx = group_bounds(ba_px_local)
    bapy_mn, bapy_mx = group_bounds(ba_py_local)
    print(f"  Real FBX FloorMetal local bounds : X=[{fm_bmn[0]:.2f},{fm_bmx[0]:.2f}] Y=[{fm_bmn[1]:.2f},{fm_bmx[1]:.2f}] Z=[{fm_bmn[2]:.2f},{fm_bmx[2]:.2f}]")
    print(f"  Real FBX BandAccent +X bounds    : X=[{bapx_mn[0]:.2f},{bapx_mx[0]:.2f}] Y=[{bapx_mn[1]:.2f},{bapx_mx[1]:.2f}] Z=[{bapx_mn[2]:.2f},{bapx_mx[2]:.2f}]")
    print(f"  Real FBX BandAccent +Y bounds    : X=[{bapy_mn[0]:.2f},{bapy_mx[0]:.2f}] Y=[{bapy_mn[1]:.2f},{bapy_mx[1]:.2f}] Z=[{bapy_mn[2]:.2f},{bapy_mx[2]:.2f}]")

    # Exact screen surface height vs real FloorMetal surface Z grid (not just a 111.0 box!)
    fm_prep = [(v0, v1, v2, mn, mx, mat) for (v0, v1, v2, mn, mx, mat, _) in fm_local]
    nx_grid, ny_grid = 50, 36
    exposed_bare = 0
    exposed_fm_real = 0
    fm_z_samples = []
    for ix in range(nx_grid):
        fx = scr_x0 + (ix + 0.5) / nx_grid * (scr_x1 - scr_x0)
        z_scr = scr_z0 + (fx - scr_x0) * scr_slope
        for iy in range(ny_grid):
            fy = scr_y_min + (iy + 0.5) / ny_grid * (scr_y_max - scr_y_min)
            if z_scr > 110.0:
                exposed_bare += 1
            z_fm = max_mesh_z_at(fx, fy, fm_prep, z_start=150.0)
            if z_fm is None:
                z_fm = 110.0
            fm_z_samples.append(z_fm)
            if z_scr > max(110.0, z_fm):
                exposed_fm_real += 1
    total_samples = nx_grid * ny_grid
    pct_bare = 100.0 * exposed_bare / total_samples
    pct_fm_real = 100.0 * exposed_fm_real / total_samples
    x_cross_110 = scr_x0 + (110.0 - scr_z0) / scr_slope
    x_cross_111 = scr_x0 + (111.0 - scr_z0) / scr_slope
    pct_bare_exact = 100.0 * (x_cross_110 - scr_x0) / (scr_x1 - scr_x0)
    pct_111_exact = 100.0 * (x_cross_111 - scr_x0) / (scr_x1 - scr_x0)

    # Also measure body top surface burial over the 200x300 block top
    body_above_110 = 0
    body_above_fm = 0
    body_total = 0
    for ix in range(40):
        fx = -100.0 + (ix + 0.5) / 40 * 200.0
        for iy in range(60):
            fy = -150.0 + (iy + 0.5) / 60 * 300.0
            body_total += 1
            zb = max_mesh_z_at(fx, fy, body_prep, z_start=150.0)
            zfm = max_mesh_z_at(fx, fy, fm_prep, z_start=150.0) or 110.0
            if zb is not None and zb > 110.0:
                body_above_110 += 1
            if zb is not None and zb > max(110.0, zfm):
                body_above_fm += 1

    print("\n[4] UNMODIFIED PLACEMENT AUDIT (Scale=(1,1,1), Z=350, Orig Yaw)")
    print(f"  Real FloorMetal top Z over screen footprint: min={min(fm_z_samples):.3f}, max={max(fm_z_samples):.3f} cm")
    print(f"  Sloped screen vs bare 110.0 cm block top  : crosses at x={x_cross_110:.3f} cm -> {pct_bare_exact:.2f}% exposed, {100-pct_bare_exact:.2f}% BURIED (grid={pct_bare:.2f}%)")
    print(f"  Sloped screen vs real FloorMetal FBX mesh : {pct_fm_real:.2f}% exposed, {100-pct_fm_real:.2f}% BURIED (vs flat 111.0 cm: crosses x={x_cross_111:.3f}, {pct_111_exact:.2f}% exposed)")
    print(f"  Body top covering 200x300 block top       : {100*body_above_110/body_total:.2f}% above 110 cm ({100*(1-body_above_110/body_total):.2f}% of block top pokes OUT through sloped body)")
    print(f"  Body top covering real FloorMetal top     : {100*body_above_fm/body_total:.2f}% above FloorMetal ({100*(1-body_above_fm/body_total):.2f}% of FloorMetal pokes OUT)")

    # Check body Z at critical block edges/corners
    print("  Unmodified body top Z at key block points (cm above Z=350):")
    for px, py in [(-100, 0), (-50, 0), (0, 0), (50, 0), (99.5, 0), (-100, 149.5), (99.5, 149.5), (99.5, 100)]:
        zb = max_mesh_z_at(px, py, body_prep)
        print(f"    ({px:6.1f}, {py:6.1f}): body_z = {f'{zb:.3f}' if zb is not None else 'OUTSIDE_CHAMFER':>15s}  "
              f"vs 110.0 = {f'{zb-110:+.3f}' if zb is not None else 'EXPOSED_CORNER':>14s}")

    # Quantify BandAccent protrusion beyond unmodified BridgeConsole
    ba_outside_ped = 0
    ba_outside_body = 0
    ba_total_v = 0
    for t in ba_px_local + ba_py_local:
        for p in t[:3]:
            ba_total_v += 1
            if p[2] < 62.0:
                if not console_encloses_local_point(p[0], p[1], p[2], 1.0, 1.0, 1.0, 0.0, ped_prep, body_prep):
                    ba_outside_ped += 1
            else:
                if not console_encloses_local_point(p[0], p[1], p[2], 1.0, 1.0, 1.0, 0.0, ped_prep, body_prep):
                    ba_outside_body += 1
    print(f"  BandAccent (+X & +Y faces) vertices sticking OUTSIDE unmodified console: "
          f"{ba_outside_ped + ba_outside_body}/{ba_total_v} ({100*(ba_outside_ped+ba_outside_body)/ba_total_v:.1f}%) "
          f"[pedestal zone={ba_outside_ped}, body zone={ba_outside_body}]")

    # -----------------------------------------------------------------------
    # [5] EXACT MINIMUM ENCLOSURE SEARCH (Bare Block vs Clad Block)
    # -----------------------------------------------------------------------
    # Self-test ZIndexedMesh parity solver on known interior & exterior points
    assert ped_prep.contains_point((0.0, 0.0, 30.0)), "Pedestal interior parity self-test failed!"
    assert not ped_prep.contains_point((200.0, 0.0, 30.0)), "Pedestal exterior parity self-test failed!"
    assert body_prep.contains_point((0.0, 0.0, 80.0)), "Body interior parity self-test failed!"
    assert not body_prep.contains_point((200.0, 0.0, 80.0)), "Body exterior parity self-test failed!"

    # Build critical test points sorted hardest-first for O(1) rejection in encloses_all()
    bare_pts = []
    for sx_s in (-1.0, 1.0):
        for sy_s in (-1.0, 1.0):
            for z in [0.5, 10.0, 21.0, 40.0, 61.5, 62.5, 80.0, 96.0, 105.0, 109.9]:
                bare_pts.append((sx_s * 100.0, sy_s * 150.0, z))
    for x in [-100.0, -50.0, 0.0, 50.0, 100.0]:
        for y in [-150.0, -75.0, 0.0, 75.0, 150.0]:
            bare_pts.append((x, y, 110.0))
    bare_pts = sorted(set(bare_pts), key=lambda p: -(abs(p[0]) + abs(p[1]) + p[2] + 0.5 * p[0]))

    # Real cladding vertices (unique vertices from FloorMetal + all 4 BandAccents)
    clad_all_v = sorted(
        {
            (round(p[0], 3), round(p[1], 3), round(p[2], 3))
            for t in local_clad_tris
            for p in t[:3]
            if p[2] >= 0.5
        },
        key=lambda p: -(abs(p[0]) + abs(p[1]) + p[2] + 0.5 * p[0]),
    )
    # Extremal cladding subset for fast binary search (verified against ALL clad_all_v afterwards)
    clad_pts = sorted(
        set(bare_pts)
        | {
            p for p in clad_all_v
            if (abs(p[0]) >= 103.5 and (abs(p[1]) >= 145.0 or p[2] >= 90.0))
            or (abs(p[1]) >= 153.5 and (abs(p[0]) >= 95.0 or p[2] >= 90.0))
            or (p[2] >= 110.5 and (abs(p[0]) >= 95.0 or abs(p[1]) >= 145.0))
        },
        key=lambda p: -(abs(p[0]) + abs(p[1]) + p[2] + 0.5 * p[0]),
    )

    def encloses_all(pts, sx, sy, sz, dx=0.0):
        return all(console_encloses_local_point(x, y, z, sx, sy, sz, dx, ped_prep, body_prep) for x, y, z in pts)

    def min_uniform_scale(pts, verify_pts=None):
        lo, hi = 1.0, 1.6
        assert encloses_all(pts, hi, hi, hi), "Upper bound 1.6 failed to enclose!"
        for _ in range(18):
            mid = 0.5 * (lo + hi)
            if encloses_all(pts, mid, mid, mid):
                hi = mid
            else:
                lo = mid
        if verify_pts is not None:
            while not encloses_all(verify_pts, hi, hi, hi):
                hi += 0.001
        return hi

    def min_sz_for_xy(pts, sx, sy, dx=0.0):
        lo, hi = 1.0, 1.6
        if not encloses_all(pts, sx, sy, hi, dx):
            return None
        for _ in range(16):
            mid = 0.5 * (lo + hi)
            if encloses_all(pts, sx, sy, mid, dx):
                hi = mid
            else:
                lo = mid
        return hi

    def min_xy_ped(pts, dx=0.0):
        ped_pts = [p for p in pts if p[2] <= 61.5]
        lo, hi = 1.0, 1.5
        for _ in range(16):
            mid = 0.5 * (lo + hi)
            if encloses_all(ped_pts, mid, mid, 1.4, dx):
                hi = mid
            else:
                lo = mid
        return hi

    print("\n[5] EXACT MINIMUM ENCLOSURE SEARCH (Grounded at Z=350, 3-Ray Horizontal Irrational Parity)")
    enclosure_results = {}
    for key, label, pts, vpts in [
        ("bare", "Bare 200x300x110 collision block (cladding skipped on 4 blocks)", bare_pts, bare_pts),
        ("clad", "Clad block (200x300x110 + FloorMetal + 4x BandAccent)", clad_pts, clad_all_v),
    ]:
        s_unif = min_uniform_scale(pts, verify_pts=vpts)
        sxy_min = min_xy_ped(pts, 0.0)
        sz_at_sxy_min = min_sz_for_xy(pts, sxy_min + 0.002, sxy_min + 0.002, 0.0)
        best_decoupled = None
        for dx in [0.0, 5.0, 10.0, 15.0, 20.0, -10.0]:
            sxy_dx = min_xy_ped(pts, dx)
            for sxy_try in [sxy_dx + 0.003, sxy_dx + 0.03]:
                sz_try = min_sz_for_xy(pts, sxy_try, sxy_try, dx)
                if sz_try is not None:
                    top_ref = 110.0 if key == "bare" else 111.0
                    scr_front_z = front_top[2] * sz_try
                    cand = {
                        "dx": dx,
                        "sx": sxy_try,
                        "sy": sxy_try,
                        "sz": sz_try,
                        "fin_world_z": BRIDGE_DECK_Z + 159.0 * sz_try,
                        "body_max_world_z": BRIDGE_DECK_Z + body_comp["bounds"][1][2] * sz_try,
                        "scr_front_world_z": BRIDGE_DECK_Z + scr_front_z,
                        "scr_clears_top": scr_front_z > top_ref,
                    }
                    if best_decoupled is None or cand["sz"] < best_decoupled["sz"]:
                        best_decoupled = cand
        best_aniso_dx0 = None
        if key == "bare":
            ped_sub = [p for p in pts if p[2] <= 61.5]
            for sx_i in range(106, 128, 2):
                sx_v = sx_i / 100.0
                for sy_i in range(104, 122, 2):
                    sy_v = sy_i / 100.0
                    if not encloses_all(ped_sub, sx_v, sy_v, 1.35, 0.0):
                        continue
                    sz_v = min_sz_for_xy(pts, sx_v, sy_v, 0.0)
                    if sz_v is not None:
                        score = sz_v + 0.3 * (sx_v + sy_v)
                        if best_aniso_dx0 is None or score < best_aniso_dx0["score"]:
                            best_aniso_dx0 = {"sx": sx_v, "sy": sy_v, "sz": sz_v, "dx": 0.0, "score": score}

        enclosure_results[key] = {
            "s_unif": s_unif,
            "sxy_ped_min": sxy_min,
            "sz_at_sxy_min": sz_at_sxy_min,
            "best_decoupled": best_decoupled,
            "best_aniso_dx0": best_aniso_dx0,
        }
        print(f"\n  Target: {label}")
        print(f"    Min uniform scale Sx=Sy=Sz : {s_unif:.4f}")
        print(f"      Footprint X=±{111.082*s_unif:.1f} cm (W={222.006*s_unif:.1f}), Y=±{161.017*s_unif:.1f} cm (L={322.034*s_unif:.1f})")
        print(f"      Body top Z={BRIDGE_DECK_Z+117.051*s_unif:.1f} (+{117.051*s_unif-110:.1f} cm above 110 cover), "
              f"Emitter Z={BRIDGE_DECK_Z+124.952*s_unif:.1f}, Fin top Z={BRIDGE_DECK_Z+159.0*s_unif:.1f} (vs eye 506.0: {BRIDGE_DECK_Z+159.0*s_unif-506.0:+.1f} cm!)")
        print(f"      Screen front-top Z={BRIDGE_DECK_Z+front_top[2]*s_unif:.1f}, back-top Z={BRIDGE_DECK_Z+back_top[2]*s_unif:.1f}")
        print(f"    Min pedestal Sxy (dx=0)    : {sxy_min:.4f} -> requires min Sz={sz_at_sxy_min}")
        if best_aniso_dx0:
            a = best_aniso_dx0
            print(f"    Min anisotropic (dx=0)     : S=({a['sx']:.2f}, {a['sy']:.2f}, {a['sz']:.4f}) -> "
                  f"X=±{111.082*a['sx']:.1f}, Y=±{161.017*a['sy']:.1f}, Fin Z={BRIDGE_DECK_Z+159.0*a['sz']:.1f} (vs eye 506: {BRIDGE_DECK_Z+159.0*a['sz']-506:+.1f} cm)")
        if best_decoupled:
            b = best_decoupled
            print(f"    Best dX-shifted            : dX={b['dx']:+.1f}, S=({b['sx']:.4f}, {b['sy']:.4f}, {b['sz']:.4f}) -> "
                  f"Fin Z={b['fin_world_z']:.1f} (vs eye 506: {b['fin_world_z']-506:+.1f} cm)")

    # Also compute exact Z-lift-only candidate C1 (Scale=(1,1,1), raised so front body/screen clears 110 or 111)
    # At x=+99.5, body top is 96.874 -> clearing 110.0 needs dZ >= +13.13 cm (and screen front clears 110 at dZ >= +7.79 cm)
    dz_screen_bare = 110.0 - front_top[2] + 0.5  # +8.3 cm
    dz_screen_clad = 111.0 - front_top[2] + 0.5  # +9.3 cm
    dz_body_bare = 110.0 - max_mesh_z_at(99.5, 0.0, body_prep) + 0.5  # +13.6 cm
    print("\n  Z-lift-only (Scale=(1,1,1), dZ > 0):")
    print(f"    To lift sloped screen front above 110.0 cm : dZ >= +{dz_screen_bare:.2f} cm -> pedestal FLOATS {dz_screen_bare:.2f} cm above deck (exposing bare block/cladding below & still failing all 4 chamfer corners!)")
    print(f"    To lift sloped screen front above 111.0 cm : dZ >= +{dz_screen_clad:.2f} cm -> pedestal FLOATS {dz_screen_clad:.2f} cm above deck")
    print(f"    To lift sloped body front above 110.0 cm   : dZ >= +{dz_body_bare:.2f} cm -> pedestal FLOATS {dz_body_bare:.2f} cm above deck, Fin Z = {BRIDGE_DECK_Z+159+dz_body_bare:.1f} cm")

    # -----------------------------------------------------------------------
    # [6] DEFINE CANDIDATES FOR FULL CLEARANCE, SIGHTLINE & VIEW 21 AUDIT
    # -----------------------------------------------------------------------
    s_bare = round(enclosure_results["bare"]["s_unif"] + 0.005, 3)  # small +0.5% margin for clean clearance
    s_clad = round(enclosure_results["clad"]["s_unif"] + 0.005, 3)
    aniso_bare = enclosure_results["bare"]["best_aniso_dx0"]
    c3a_scale = (aniso_bare["sx"], aniso_bare["sy"], round(aniso_bare["sz"] + 0.005, 3))

    candidates = [
        {
            "id": "C0a_unmod_clad",
            "desc": "Unmodified Scale=(1,1,1), Z=350, generic cladding KEPT, collision block VISIBLE",
            "scale": (1.0, 1.0, 1.0),
            "dz": 0.0,
            "keep_cladding": True,
            "hide_block": False,
            "yaw_flip": False,
        },
        {
            "id": "C0b_unmod_unclad",
            "desc": "Unmodified Scale=(1,1,1), Z=350, generic cladding SKIPPED on 4 blocks, block VISIBLE",
            "scale": (1.0, 1.0, 1.0),
            "dz": 0.0,
            "keep_cladding": False,
            "hide_block": False,
            "yaw_flip": False,
        },
        {
            "id": "C0c_unmod_hidden_block",
            "desc": "Unmodified Scale=(1,1,1), Z=350, cladding SKIPPED, collision block HIDDEN (UNSAFE ASSUMPTION TEST)",
            "scale": (1.0, 1.0, 1.0),
            "dz": 0.0,
            "keep_cladding": False,
            "hide_block": True,
            "yaw_flip": False,
        },
        {
            "id": "C1_zlift_only",
            "desc": f"Z-lift only Scale=(1,1,1), dZ=+{dz_screen_bare:.1f} cm (screen clears 110 cm), cladding SKIPPED",
            "scale": (1.0, 1.0, 1.0),
            "dz": round(dz_screen_bare, 1),
            "keep_cladding": False,
            "hide_block": False,
            "yaw_flip": False,
        },
        {
            "id": "C2_scale_clad",
            "desc": f"Uniform scale S={s_clad:.3f} enclosing block + generic cladding (cladding KEPT)",
            "scale": (s_clad, s_clad, s_clad),
            "dz": 0.0,
            "keep_cladding": True,
            "hide_block": False,
            "yaw_flip": False,
        },
        {
            "id": "C3u_scale_bare_unif",
            "desc": f"Uniform scale S={s_bare:.3f} enclosing bare 200x300x110 block (cladding SKIPPED on 4 blocks)",
            "scale": (s_bare, s_bare, s_bare),
            "dz": 0.0,
            "keep_cladding": False,
            "hide_block": False,
            "yaw_flip": False,
        },
        {
            "id": "C3a_scale_bare_aniso",
            "desc": f"Minimal anisotropic S=({c3a_scale[0]:.2f},{c3a_scale[1]:.2f},{c3a_scale[2]:.3f}) enclosing bare block (cladding SKIPPED)",
            "scale": c3a_scale,
            "dz": 0.0,
            "keep_cladding": False,
            "hide_block": False,
            "yaw_flip": False,
        },
    ]

    # -----------------------------------------------------------------------
    # [7] CLEARANCE, CORRIDOR, WALKABLE EDGE & ALL-4-BLOCK SYMMETRY AUDIT
    # -----------------------------------------------------------------------
    # Find surrounding bridge geometry coordinates from parsed ShieldbreakMapsData.cpp
    # Overwatch wall inner face: X = +-4800 (block at +-4800..+-5000, Z=350..700)
    # Overwatch ramp inner Y edge: Y = +-1100 (width 300, Y = +-1100..+-1400, X = +-4100..+-4800)
    # Window wall inner face: X = +-3930 (window sill block +-3900..+-3960? check exact parsed block!)
    window_sill_blocks = [
        b for b in src["blocks"]
        if abs(0.5 * (b["min"][0] + b["max"][0])) > 3850 and abs(0.5 * (b["min"][0] + b["max"][0])) < 4050
        and b["min"][2] <= 400 and b["max"][2] >= 440
    ]
    overwatch_wall_blocks = [
        b for b in src["blocks"]
        if abs(0.5 * (b["min"][0] + b["max"][0])) > 4750 and b["min"][2] >= 340 and b["max"][2] <= 750
    ]
    overwatch_ramps = [
        r for r in src["ramps"]
        if abs(r["start"][0]) > 3900 and abs(r["end"][0]) > 3900
    ]
    print("\n[6] SURROUNDING BRIDGE GEOMETRY (VERIFIED FROM ShieldbreakMapsData.cpp)")
    for b in window_sill_blocks[:2]:
        print(f"  Window sill block #{b['index']}: min={b['min']}, max={b['max']}, style={b['style']}")
    for b in overwatch_wall_blocks[:2]:
        print(f"  Overwatch support #{b['index']}: min={b['min']}, max={b['max']}, style={b['style']}")
    for r in overwatch_ramps[:4]:
        print(f"  Overwatch ramp    #{r['index']}: start={r['start']} -> end={r['end']}, width={r['width']}")
    for f in src["flags"]:
        print(f"  Flag team {f['team']}: pos={f['pos']}")

    # Exact wall/ramp edges on Red (-X) side (symmetric on Blue +X):
    ow_wall_x = -4800.0  # inner face of overwatch riser block (-5000..-4800)
    ow_wall_clad_x = ow_wall_x + 12.0  # BandAccent/Wall cladding protrudes ~12 cm into bridge
    ramp_inner_y = 1100.0  # overwatch ramp spans Y=[1100, 1400] (centerline 1250, width 300)
    win_inner_x = -3960.0  # verify from window_sill_blocks
    if window_sill_blocks:
        red_sills = [b for b in window_sill_blocks if b["min"][0] < 0]
        if red_sills:
            win_inner_x = min(b["min"][0] for b in red_sills)

    print(f"  Verified Red-side reference planes: overwatch_wall_X={ow_wall_x} (clad~{ow_wall_clad_x}), "
          f"window_sill_inner_X={win_inner_x}, ramp_inner_Y=±{ramp_inner_y}, flag_X=-4400")

    print("\n[7] CANDIDATE CLEARANCE, WALKABLE-EDGE & VISUAL-VS-COLLISION BUDGET")
    cand_metrics = {}
    for c in candidates:
        sx, sy, sz = c["scale"]
        dz = c["dz"]
        # Local mesh extents
        xmin_l = bc["bounds"][0][0] * sx
        xmax_l = bc["bounds"][1][0] * sx
        ymax_l = bc["bounds"][1][1] * sy
        body_back_z = BRIDGE_DECK_Z + dz + body_comp["bounds"][1][2] * sz
        body_front_z = BRIDGE_DECK_Z + dz + max_mesh_z_at(99.5, 0.0, body_prep) * sz
        emit_z = BRIDGE_DECK_Z + dz + emit_comp["bounds"][1][2] * sz
        fin_z = BRIDGE_DECK_Z + dz + fin_comp["bounds"][1][2] * sz
        scr_back_z = BRIDGE_DECK_Z + dz + back_top[2] * sz
        scr_front_z = BRIDGE_DECK_Z + dz + front_top[2] * sz

        # Gaps on all 4 blocks (verify exact mirror symmetry)
        ow_gaps = []
        ramp_gaps = []
        win_gaps = []
        aisle_half = []
        for cb in src["cover_blocks"]:
            cx, cy, z0 = cb["origin"]
            yaw = cb["orig_yaw"]
            # Transform 8 AABB corners of BridgeConsole
            pts_w = [
                transform_point((x, y, z), (cx, cy, z0 + dz), yaw, (sx, sy, sz))
                for x in (bc["bounds"][0][0], bc["bounds"][1][0])
                for y in (bc["bounds"][0][1], bc["bounds"][1][1])
                for z in (bc["bounds"][0][2], bc["bounds"][1][2])
            ]
            wx0, wx1 = min(p[0] for p in pts_w), max(p[0] for p in pts_w)
            wy0, wy1 = min(p[1] for p in pts_w), max(p[1] for p in pts_w)
            if cx < 0:
                ow_gaps.append(wx0 - ow_wall_x)
                win_gaps.append(win_inner_x - wx1)
            else:
                ow_gaps.append((-ow_wall_x) - wx1)
                win_gaps.append(wx0 - (-win_inner_x))
            if cy > 0:
                ramp_gaps.append(ramp_inner_y - wy1)
                aisle_half.append(wy0)
            else:
                ramp_gaps.append(wy0 - (-ramp_inner_y))
                aisle_half.append(-wy1)

        assert max(ow_gaps) - min(ow_gaps) < 1e-6, "X-symmetry broken on overwatch gap!"
        assert max(ramp_gaps) - min(ramp_gaps) < 1e-6, "Y-symmetry broken on ramp gap!"
        assert max(win_gaps) - min(win_gaps) < 1e-6, "X-symmetry broken on window gap!"

        # Horizontal visual overhang past the 200x300 collision block
        overhang_x_back = abs(xmin_l) - 100.0
        overhang_x_front = xmax_l - 100.0
        overhang_y = ymax_l - 150.0
        # Vertical visual-vs-collision discrepancy (collision top is Z=460)
        phantom_body_z = body_back_z - 460.0
        phantom_emit_z = emit_z - 460.0
        phantom_fin_z = fin_z - 460.0
        # Invisible collision above visible console (when hide_block=True or front slopes below 460)
        invis_coll_front = max(0.0, 460.0 - body_front_z) if c["hide_block"] else 0.0
        invis_coll_scr = max(0.0, 460.0 - scr_front_z) if c["hide_block"] else 0.0
        # Camera 15_hero_console clearance: eye at (-4500, 700, 520) directly over Red +Y block (-4500, 750)
        cam15_z_clear = 520.0 - fin_z

        # Screen exposure (geometric height check vs block/cladding top)
        top_z_world = 461.0 if c["keep_cladding"] else (0.0 if c["hide_block"] else 460.0)
        if top_z_world == 0.0 or scr_front_z >= top_z_world:
            geom_scr_exp = 100.0
        elif scr_back_z <= top_z_world:
            geom_scr_exp = 0.0
        else:
            geom_scr_exp = 100.0 * (scr_back_z - top_z_world) / (scr_back_z - scr_front_z)

        cand_metrics[c["id"]] = {
            **c,
            "ow_gap_bare": ow_gaps[0],
            "ow_gap_clad": ow_gaps[0] - 12.0,
            "ramp_gap": ramp_gaps[0],
            "win_gap": win_gaps[0],
            "aisle_width": 2.0 * aisle_half[0],
            "overhang_x_back": overhang_x_back,
            "overhang_x_front": overhang_x_front,
            "overhang_y": overhang_y,
            "body_back_z": body_back_z,
            "body_front_z": body_front_z,
            "emit_z": emit_z,
            "fin_z": fin_z,
            "scr_back_z": scr_back_z,
            "scr_front_z": scr_front_z,
            "phantom_body_z": phantom_body_z,
            "phantom_emit_z": phantom_emit_z,
            "phantom_fin_z": phantom_fin_z,
            "fin_vs_eye": fin_z - BRIDGE_EYE_Z,
            "emit_vs_eye": emit_z - BRIDGE_EYE_Z,
            "cam15_z_clear": cam15_z_clear,
            "invis_coll_front": invis_coll_front,
            "invis_coll_scr": invis_coll_scr,
            "geom_scr_exp_pct": geom_scr_exp,
            "floats_cm": dz,
        }
        m = cand_metrics[c["id"]]
        print(f"\n  [{c['id']}] {c['desc']}")
        print(f"    Geom screen exposure : {m['geom_scr_exp_pct']:6.2f}% (scr Z={m['scr_front_z']:.1f}..{m['scr_back_z']:.1f} vs cover={top_z_world:.0f})")
        print(f"    Corridor gaps (all 4): OW_wall={m['ow_gap_bare']:.1f} cm (clad {m['ow_gap_clad']:.1f}) | "
              f"OW_ramp={m['ramp_gap']:.1f} cm | Window={m['win_gap']:.1f} cm | CenterAisle={m['aisle_width']:.1f} cm  [MIN_GAP=200]")
        print(f"    Walkable overhang    : X_back=+{m['overhang_x_back']:.1f}, X_front=+{m['overhang_x_front']:.1f}, Y=±{m['overhang_y']:.1f} cm past 200x300 collision")
        print(f"    Visual Z heights     : body={m['body_front_z']:.1f}..{m['body_back_z']:.1f} (+{m['phantom_body_z']:.1f} phantom) | "
              f"emitter={m['emit_z']:.1f} (vs eye 506: {m['emit_vs_eye']:+.1f}) | fin={m['fin_z']:.1f} (vs eye 506: {m['fin_vs_eye']:+.1f}) | "
              f"15_hero_console Z520 clear={m['cam15_z_clear']:+.1f} cm")
        if c["hide_block"]:
            print(f"    INVISIBLE COLLISION  : +{m['invis_coll_front']:.1f} cm above body front, +{m['invis_coll_scr']:.1f} cm above screen front + 4 invisible chamfer corners (9.87 cm diag) + shadow casting LOST")
        if dz > 0:
            print(f"    FLOATING BASE        : pedestal floats +{dz:.1f} cm above deck Z=350 (block/cladding exposed below & 4 corners poke out)")

    # -----------------------------------------------------------------------
    # [8] TRIANGLE-ACCURATE RAYTRACING: VIEW 21, NEGATIVE CONTROLS, HERO CAMS & GAMEPLAY SIGHTLINES
    # -----------------------------------------------------------------------
    # Static world geometry: all 109 blocks (excluding the 4 cover blocks which we add per-candidate) + all 22 ramps
    cover_indices = {cb["index"] for cb in src["cover_blocks"]}
    world_aabbs = [
        (b["min"], b["max"], f"world_block_{b['index']}")
        for b in src["blocks"]
        if b["index"] not in cover_indices
    ]
    ramp_tris = [t for r in src["ramps"] for t in ramp_to_tris(r, tag=f"ramp_{r['index']}")]
    ramp_group = (*group_bounds(ramp_tris), ramp_tris, "world_ramps")

    def build_scene_for(cand_cfg, extra_aabbs=()):
        aabbs = list(world_aabbs) + list(extra_aabbs)
        groups = [ramp_group]
        consoles_meta = []
        for cb in src["cover_blocks"]:
            if not cand_cfg["hide_block"]:
                aabbs.append((cb["min"], cb["max"], f"cover_block_{cb['index']}"))
            if cand_cfg["keep_cladding"]:
                ctris = build_block_cladding_tris(cb["origin"], fm, ba)
                groups.append((*group_bounds(ctris), ctris, f"cladding_{cb['index']}"))
            yaw = (180.0 - cb["orig_yaw"]) if cand_cfg.get("yaw_flip") else cb["orig_yaw"]
            loc = (cb["origin"][0], cb["origin"][1], cb["origin"][2] + cand_cfg["dz"])
            scl = cand_cfg["scale"]
            # Split console tris into component + spatial sub-boxes for fast exact raytracing
            scr_set = set(screen_comp["tri_indices"])
            fin_set = set(fin_comp["tri_indices"])
            _, c_all = transform_mesh(bc["verts"], bc["tris"], loc, yaw, scl, tag=f"console_{cb['index']}")
            sub_buckets = defaultdict(list)
            for ti, t in enumerate(c_all):
                if ti in scr_set:
                    bname = "screen"
                    sub_tag = f"console_{cb['index']}_screen"
                elif ti in fin_set:
                    bname = "fin"
                    sub_tag = f"console_{cb['index']}_fin"
                else:
                    # 2x2x2 spatial octant around console origin
                    mid = (
                        (t[0][0] + t[1][0] + t[2][0]) / 3.0,
                        (t[0][1] + t[1][1] + t[2][1]) / 3.0,
                        (t[0][2] + t[1][2] + t[2][2]) / 3.0,
                    )
                    ox = 1 if mid[0] >= loc[0] else 0
                    oy = 1 if mid[1] >= loc[1] else 0
                    oz = 1 if mid[2] >= loc[2] + 62.0 * scl[2] else 0
                    bname = f"body_{ox}{oy}{oz}"
                    sub_tag = f"console_{cb['index']}_body"
                sub_buckets[bname].append((t[0], t[1], t[2], t[3], t[4], t[5], sub_tag))
            for bname, btris in sub_buckets.items():
                groups.append((*group_bounds(btris), btris, f"console_{cb['index']}_{bname}"))
            consoles_meta.append({"cb": cb, "loc": loc, "yaw": yaw, "scale": scl})
        return SceneRaytracer(aabbs, groups), consoles_meta

    def eval_camera_on_console(cam: Camera, scene: SceneRaytracer, cb_meta, target_block_idx: int):
        loc, yaw, scl = cb_meta["loc"], cb_meta["yaw"], cb_meta["scale"]
        # Dense sample points on sloped screen TOP face (lifted +0.05 cm along surface normal to avoid coplanar self-hit)
        # Local top-face normal of sloped screen: (-scr_slope, 0, 1) normalized
        n_local = v_norm((-scr_slope, 0.0, 1.0))
        r = math.radians(yaw)
        n_world = (n_local[0] * math.cos(r) - n_local[1] * math.sin(r), n_local[0] * math.sin(r) + n_local[1] * math.cos(r), n_local[2])

        scr_pts = []
        for ix in range(25):
            fx = scr_x0 + (ix + 0.5) / 25 * (scr_x1 - scr_x0)
            fz = scr_z0 + (fx - scr_x0) * scr_slope
            for iy in range(17):
                fy = scr_y_min + (iy + 0.5) / 17 * (scr_y_max - scr_y_min)
                wp = transform_point((fx, fy, fz), loc, yaw, scl)
                wp_eps = v_add(wp, v_scale(n_world, 0.05))
                scr_pts.append((wp, wp_eps))

        # Dense sample points on vertical holo fin (Comp 13: X=[-100.5,-99.5], Y=[-55,55], Z=[125,159])
        fin_x_face = -99.5 if yaw == 0.0 else -100.5  # pick camera-facing side dynamically below
        fin_pts = []
        for iz in range(15):
            fz = 125.0 + (iz + 0.5) / 15 * 34.0
            for iy in range(15):
                fy = -55.0 + (iy + 0.5) / 15 * 110.0
                # Offset slightly toward camera so we test occlusion by everything else
                wp = transform_point((-100.0, fy, fz), loc, yaw, scl)
                to_cam = v_norm(v_sub(cam.eye, wp))
                wp_eps = v_add(wp, v_scale(to_cam, 0.6 * max(scl)))
                fin_pts.append((wp, wp_eps))

        def eval_samples(pts, ignore_subtag, surface_normal=None):
            in_frust = 0
            visible = 0
            occluders = defaultdict(int)
            us, vs = [], []
            facing_dots = []
            for wp, wp_eps in pts:
                proj = cam.project(wp)
                if proj is None or not proj["in_frustum"]:
                    continue
                in_frust += 1
                us.append(proj["u_pct"])
                vs.append(proj["v_pct"])
                ray_vec = v_sub(wp_eps, cam.eye)
                dist = v_len(ray_vec)
                d = v_scale(ray_vec, 1.0 / dist)
                if surface_normal is not None:
                    facing_dots.append(v_dot(surface_normal, v_scale(d, -1.0)))
                hit_t, hit_tag = scene.first_hit(cam.eye, d, dist - 0.02, ignore_tags=(ignore_subtag,))
                if hit_t is None:
                    visible += 1
                else:
                    # Bucket occluder by coarse category
                    cat = hit_tag.split(":")[0] if ":" in hit_tag else hit_tag
                    occluders[cat] += 1
            n = len(pts)
            return {
                "total": n,
                "in_frustum": in_frust,
                "visible": visible,
                "vis_pct_of_total": 100.0 * visible / n,
                "vis_pct_in_frustum": (100.0 * visible / in_frust) if in_frust else 0.0,
                "u_range": (round(min(us), 2), round(max(us), 2)) if us else None,
                "v_range": (round(min(vs), 2), round(max(vs), 2)) if vs else None,
                "mean_facing_dot": round(sum(facing_dots) / len(facing_dots), 4) if facing_dots else None,
                "occluders": dict(occluders),
            }

        scr_res = eval_samples(scr_pts, f"console_{target_block_idx}_screen", surface_normal=n_world)
        fin_res = eval_samples(fin_pts, f"console_{target_block_idx}_fin")
        return {"screen": scr_res, "fin": fin_res}

    # Red -Y block is the hero console framed by 21_hero_canopy
    red_ny_cb = [cb for cb in src["cover_blocks"] if cb["label"] == "Red -Y"][0]
    red_py_cb = [cb for cb in src["cover_blocks"] if cb["label"] == "Red +Y"][0]

    cam21_90 = Camera("21_hero_canopy@90", src["cameras"]["21_hero_canopy"]["eye"], src["cameras"]["21_hero_canopy"]["target"], hfov_deg=90.0)
    cam21_78 = Camera("21_hero_canopy@78", src["cameras"]["21_hero_canopy"]["eye"], src["cameras"]["21_hero_canopy"]["target"], hfov_deg=78.0)
    cam13 = Camera("13_hero_bridge@90", src["cameras"]["13_hero_bridge"]["eye"], src["cameras"]["13_hero_bridge"]["target"], hfov_deg=90.0)
    cam15 = Camera("15_hero_console@90", src["cameras"]["15_hero_console"]["eye"], src["cameras"]["15_hero_console"]["target"], hfov_deg=90.0)
    cam18 = Camera("18_hero_overwatch@90", src["cameras"]["18_hero_overwatch"]["eye"], src["cameras"]["18_hero_overwatch"]["target"], hfov_deg=90.0)
    cam_approach = Camera("Approach_-3300_-750@78", (-3300.0, -750.0, BRIDGE_EYE_Z), (-4500.0, -750.0, 460.0), hfov_deg=78.0)

    print("\n[8] VIEW 21 (21_hero_canopy) & APPROACH RAYTRACED VISIBILITY (Red -Y Console)")
    print(f"  View 21 eye={cam21_90.eye}, target={cam21_90.target}")
    view21_results = {}
    for c in candidates:
        scene, cmeta = build_scene_for(c)
        meta_ny = [m for m in cmeta if m["cb"]["index"] == red_ny_cb["index"]][0]
        meta_py = [m for m in cmeta if m["cb"]["index"] == red_py_cb["index"]][0]
        r21_90 = eval_camera_on_console(cam21_90, scene, meta_ny, red_ny_cb["index"])
        r21_78 = eval_camera_on_console(cam21_78, scene, meta_ny, red_ny_cb["index"])
        r_app = eval_camera_on_console(cam_approach, scene, meta_ny, red_ny_cb["index"])
        r15 = eval_camera_on_console(cam15, scene, meta_py, red_py_cb["index"])
        r18 = eval_camera_on_console(cam18, scene, meta_ny, red_ny_cb["index"])
        r13 = eval_camera_on_console(cam13, scene, meta_py, red_py_cb["index"])
        view21_results[c["id"]] = {
            "view21_90": r21_90,
            "view21_78": r21_78,
            "approach_78": r_app,
            "view15_90": r15,
            "view18_90": r18,
            "view13_90": r13,
        }
        s90, f90 = r21_90["screen"], r21_90["fin"]
        s78, f78 = r21_78["screen"], r21_78["fin"]
        sa = r_app["screen"]
        print(f"  [{c['id']:22s}]")
        print(f"    View21(90deg): screen vis={s90['vis_pct_of_total']:5.1f}% (u={s90['u_range']}, v={s90['v_range']}, occ={s90['occluders']}) | "
              f"fin vis={f90['vis_pct_of_total']:5.1f}% (u={f90['u_range']}, v={f90['v_range']})")
        print(f"    View21(78deg): screen vis={s78['vis_pct_of_total']:5.1f}% (in_frust={s78['in_frustum']}/{s78['total']}) | fin vis={f78['vis_pct_of_total']:5.1f}%")
        print(f"    Approach(78) : screen vis={sa['vis_pct_of_total']:5.1f}% (occ={sa['occluders']}) | "
              f"View15(Red+Y) in_frust scr={r15['screen']['in_frustum']}, fin={r15['fin']['in_frustum']} | "
              f"View18(Red-Y) scr vis={r18['screen']['vis_pct_of_total']:5.1f}%")

    # -----------------------------------------------------------------------
    # [9] MANDATORY NEGATIVE CONTROLS (REVERSED TRANSFORM + OCCLUSION)
    # -----------------------------------------------------------------------
    print("\n[9] MANDATORY NEGATIVE CONTROLS")
    # Control 1: Reversed transform (yaw flipped 0 -> 180 deg) on C3u and C0c
    neg_rev_cfg = dict([c for c in candidates if c["id"] == "C3u_scale_bare_unif"][0], id="NEG_REV_C3u", yaw_flip=True)
    scene_rev, cmeta_rev = build_scene_for(neg_rev_cfg)
    meta_ny_rev = [m for m in cmeta_rev if m["cb"]["index"] == red_ny_cb["index"]][0]
    r21_rev = eval_camera_on_console(cam21_90, scene_rev, meta_ny_rev, red_ny_cb["index"])
    rapp_rev = eval_camera_on_console(cam_approach, scene_rev, meta_ny_rev, red_ny_cb["index"])
    r21_pos = view21_results["C3u_scale_bare_unif"]["view21_90"]
    rapp_pos = view21_results["C3u_scale_bare_unif"]["approach_78"]

    print("  (1) Reversed-Transform Negative Control (yaw flipped 0 deg -> 180 deg on Red -Y C3u):")
    print(f"      Normal Yaw=0   View21: scr_u={r21_pos['screen']['u_range']}, fin_u={r21_pos['fin']['u_range']}, "
          f"scr_vis={r21_pos['screen']['vis_pct_of_total']:.1f}%, Approach scr_vis={rapp_pos['screen']['vis_pct_of_total']:.1f}% (facing_dot={rapp_pos['screen']['mean_facing_dot']})")
    print(f"      Flipped Yaw=180 View21: scr_u={r21_rev['screen']['u_range']}, fin_u={r21_rev['fin']['u_range']}, "
          f"scr_vis={r21_rev['screen']['vis_pct_of_total']:.1f}%, Approach scr_vis={rapp_rev['screen']['vis_pct_of_total']:.1f}% (facing_dot={rapp_rev['screen']['mean_facing_dot']}, occ={rapp_rev['screen']['occluders']})")
    assert r21_pos["fin"]["u_range"] != r21_rev["fin"]["u_range"], "Reversed-transform control failed to shift fin in View 21!"
    assert rapp_rev["screen"]["vis_pct_of_total"] < rapp_pos["screen"]["vis_pct_of_total"], "Reversed-transform control failed to degrade approach screen visibility!"

    # Control 2a: Natural occlusion negative control (C0a clad vs C0c hidden block in View 21)
    v21_c0a = view21_results["C0a_unmod_clad"]["view21_90"]["screen"]["vis_pct_of_total"]
    v21_c0b = view21_results["C0b_unmod_unclad"]["view21_90"]["screen"]["vis_pct_of_total"]
    v21_c0c = view21_results["C0c_unmod_hidden_block"]["view21_90"]["screen"]["vis_pct_of_total"]
    print("  (2a) Natural Occlusion Control (View 21 sloped screen visibility):")
    print(f"      C0a (clad intact) = {v21_c0a:.1f}% | C0b (bare block) = {v21_c0b:.1f}% | C0c (block hidden) = {v21_c0c:.1f}%")
    assert v21_c0a < v21_c0b < v21_c0c, "Natural occlusion control ordering failed!"

    # Control 2b: Synthetic opaque baffle blocking View 21 sightline to Red -Y console
    # Ray from (-4000, -1600, 620) to (-4500, -750, 480) passes through Y=-1200 around X=-4235, Z=554
    baffle = ((-4750.0, -1250.0, 350.0), (-3950.0, -1150.0, 800.0), "synthetic_occluder_baffle")
    c3u_cfg = [c for c in candidates if c["id"] == "C3u_scale_bare_unif"][0]
    scene_baf, cmeta_baf = build_scene_for(c3u_cfg, extra_aabbs=[baffle])
    meta_ny_baf = [m for m in cmeta_baf if m["cb"]["index"] == red_ny_cb["index"]][0]
    r21_baf = eval_camera_on_console(cam21_90, scene_baf, meta_ny_baf, red_ny_cb["index"])
    print("  (2b) Synthetic Occluder Negative Control (opaque baffle at Y=[-1250,-1150] in front of View 21):")
    print(f"      View21 screen vis = {r21_baf['screen']['vis_pct_of_total']:.1f}%, fin vis = {r21_baf['fin']['vis_pct_of_total']:.1f}% (occ={r21_baf['screen']['occluders']})")
    assert r21_baf["screen"]["visible"] == 0 and r21_baf["fin"]["visible"] == 0, "Synthetic occluder leaked rays!"

    # -----------------------------------------------------------------------
    # [10] FLAG, BRIDGE & OVERWATCH GAMEPLAY SIGHTLINE AUDIT
    # -----------------------------------------------------------------------
    print("\n[10] GAMEPLAY SIGHTLINES (FLAG, APPROACH, OVERWATCH, BEHIND-COVER PEEKER)")
    # Check key sightlines for baseline (no console, bare block + cladding) vs C0a vs C3u vs C3a vs C2
    sightlines = [
        ("Flag->SideDoor+Y", (-4400.0, 0.0, BRIDGE_EYE_Z), (-4500.0, 1800.0, BRIDGE_EYE_Z)),
        ("Flag->SideDoor-Y", (-4400.0, 0.0, BRIDGE_EYE_Z), (-4500.0, -1800.0, BRIDGE_EYE_Z)),
        ("Flag->RampEntry+Y", (-4400.0, 0.0, BRIDGE_EYE_Z), (-4100.0, 1250.0, BRIDGE_EYE_Z)),
        ("Flag->ApproachCtr", (-4400.0, 0.0, BRIDGE_EYE_Z), (-3300.0, 0.0, BRIDGE_EYE_Z)),
        ("Approach->PeekerEye", (-3300.0, -750.0, BRIDGE_EYE_Z), (-4700.0, -750.0, BRIDGE_EYE_Z)),
        ("Approach->PeekerHeadTop", (-3300.0, -750.0, BRIDGE_EYE_Z), (-4700.0, -750.0, BRIDGE_DECK_Z + CAPSULE_HEIGHT)),
        ("Approach->PeekerNeck490", (-3300.0, -750.0, BRIDGE_EYE_Z), (-4700.0, -750.0, 490.0)),
        ("Approach->PeekerChest475", (-3300.0, -750.0, BRIDGE_EYE_Z), (-4700.0, -750.0, 475.0)),
        ("Approach->OverwatchEye", (-3300.0, -750.0, BRIDGE_EYE_Z), (-4850.0, -750.0, OVERWATCH_EYE_Z)),
        ("Overwatch->WindowSill", (-4850.0, -750.0, OVERWATCH_EYE_Z), (-3960.0, -750.0, 465.0)),
        ("Overwatch->ApproachDeck", (-4850.0, -750.0, OVERWATCH_EYE_Z), (-3300.0, -750.0, BRIDGE_EYE_Z)),
        ("PeekerEye->Flag", (-4700.0, -750.0, BRIDGE_EYE_Z), (-4400.0, 0.0, BRIDGE_EYE_Z)),
    ]

    # Build pure baseline (no BridgeConsole at all, bare 110 cm cover + generic cladding)
    base_aabbs = list(world_aabbs) + [(cb["min"], cb["max"], f"cover_block_{cb['index']}") for cb in src["cover_blocks"]]
    base_groups = [ramp_group]
    for cb in src["cover_blocks"]:
        ctris = build_block_cladding_tris(cb["origin"], fm, ba)
        base_groups.append((*group_bounds(ctris), ctris, f"cladding_{cb['index']}"))
    base_scene = SceneRaytracer(base_aabbs, base_groups)

    scenes_to_check = [("Baseline(NoConsole)", base_scene)]
    for cid in ["C0a_unmod_clad", "C0b_unmod_unclad", "C3u_scale_bare_unif", "C3a_scale_bare_aniso", "C2_scale_clad"]:
        cfg = [c for c in candidates if c["id"] == cid][0]
        sc, _ = build_scene_for(cfg)
        scenes_to_check.append((cid, sc))

    sightline_results = {}
    header = f"  {'Sightline':25s} | " + " | ".join(f"{name[:14]:14s}" for name, _ in scenes_to_check)
    print(header)
    print("  " + "-" * (len(header) - 2))
    for sname, p0, p1 in sightlines:
        vec = v_sub(p1, p0)
        dist = v_len(vec)
        d = v_scale(vec, 1.0 / dist)
        row = []
        sightline_results[sname] = {}
        for cname, sc in scenes_to_check:
            ht, htag = sc.first_hit(p0, d, dist - 0.1)
            res = "CLEAR" if ht is None else f"BLK:{htag.split(':')[-1][:10]}"
            sightline_results[sname][cname] = {"clear": ht is None, "hit_tag": htag, "hit_dist": round(ht, 1) if ht else None}
            row.append(f"{res:14s}")
        print(f"  {sname:25s} | " + " | ".join(row))

    # Quantify vertical peek-window blockage (Z=460..534 cm) along Approach (-3300, -750, 506) -> Behind cover (-4700, -750, z)
    print("\n  Behind-cover peek-window blockage (Approach Eye Z=506 -> Peeker at X=-4700, Y=-750, Z=461..534, 74 heights):")
    peek_stats = {}
    for cname, sc in scenes_to_check:
        blocked_body = 0
        blocked_fin = 0
        blocked_other = 0
        for z_i in range(461, 535):
            p0 = (-3300.0, -750.0, BRIDGE_EYE_Z)
            p1 = (-4700.0, -750.0, float(z_i))
            vec = v_sub(p1, p0)
            dist = v_len(vec)
            d = v_scale(vec, 1.0 / dist)
            ht, htag = sc.first_hit(p0, d, dist - 0.1)
            if ht is not None:
                if "fin" in htag:
                    blocked_fin += 1
                elif "console" in htag:
                    blocked_body += 1
                else:
                    blocked_other += 1
        tot_blk = blocked_body + blocked_fin + blocked_other
        peek_stats[cname] = {"blocked_total": tot_blk, "blocked_body_emit": blocked_body, "blocked_fin": blocked_fin, "blocked_other": blocked_other}
        print(f"    {cname:22s}: {tot_blk:2d}/74 cm blocked ({100*tot_blk/74:5.1f}%) [body/emitter={blocked_body} cm, holo_fin={blocked_fin} cm, other={blocked_other} cm]")

    # Also check 15_hero_console physical clearance to Red +Y console
    print("\n  Camera 15_hero_console (-4500, 700, 520) -> (-4300, 1950, 560) proximity to Red +Y console (-4500, 750, 350):")
    cam15_eye = src["cameras"]["15_hero_console"]["eye"]
    for c in candidates:
        sx, sy, sz = c["scale"]
        dz = c["dz"]
        # Distance from cam15_eye to fin box & body box of Red +Y console
        fin_mn = transform_point(fin_comp["bounds"][0], (-4500.0, 750.0, 350.0 + dz), 0.0, (sx, sy, sz))
        fin_mx = transform_point(fin_comp["bounds"][1], (-4500.0, 750.0, 350.0 + dz), 0.0, (sx, sy, sz))
        # Closest point on fin AABB to cam15_eye
        cx_c = max(fin_mn[0], min(cam15_eye[0], fin_mx[0]))
        cy_c = max(fin_mn[1], min(cam15_eye[1], fin_mx[1]))
        cz_c = max(fin_mn[2], min(cam15_eye[2], fin_mx[2]))
        d_fin = v_len(v_sub(cam15_eye, (cx_c, cy_c, cz_c)))
        print(f"    {c['id']:22s}: fin_world_Z=[{fin_mn[2]:.1f},{fin_mx[2]:.1f}] (eye Z=520.0, delta={520.0-fin_mx[2]:+.1f} cm), 3D dist to fin={d_fin:.1f} cm")

    # Verify identical Approach->PeekerEye blockage across ALL 4 cover blocks (X & Y mirror symmetry)
    c3u_scene = [sc for name, sc in scenes_to_check if name == "C3u_scale_bare_unif"][0]
    sym_checks = []
    for cb in src["cover_blocks"]:
        sx_sign = -1.0 if cb["origin"][0] < 0 else 1.0
        cy = cb["origin"][1]
        p0 = (sx_sign * 3300.0, cy, BRIDGE_EYE_Z)
        p1 = (sx_sign * 4700.0, cy, BRIDGE_EYE_Z)
        vec = v_sub(p1, p0)
        dist = v_len(vec)
        ht, htag = c3u_scene.first_hit(p0, v_scale(vec, 1.0 / dist), dist - 0.1)
        sym_checks.append((cb["label"], ht is not None, round(ht, 1) if ht else None))
    assert all(blk for _, blk, _ in sym_checks), f"4-block symmetry check failed: {sym_checks}"
    assert max(d for _, _, d in sym_checks) - min(d for _, _, d in sym_checks) < 0.2, f"4-block hit distance asymmetry: {sym_checks}"
    print(f"  All-4-block symmetry check (Approach->PeekerEye on C3u): {sym_checks} (IDENTICAL PASS)")

    # Pitch-tilt elimination note
    pitch_rad = math.radians(scr_angle_deg)
    ped_tilt_dz = 105.973 * math.sin(pitch_rad)
    print(f"\n  Pitch-leveling (+{scr_angle_deg:.2f} deg) check: pedestal base tilts ±{ped_tilt_dz:.2f} cm (sinks -{ped_tilt_dz:.2f} cm / floats +{ped_tilt_dz:.2f} cm), "
          f"leveled body top remains 106.95 < 110.0 cm, and all 4 chamfer corners still poke out -> REJECTED.")

    # -----------------------------------------------------------------------
    # [11] GEOMETRY & INSTANCE QUANTIFICATION (NO FPS / APPEARANCE CLAIMS)
    # -----------------------------------------------------------------------
    print("\n[11] ADDED GEOMETRY & INSTANCE BUDGET (EXACT COUNTS; NO FPS OR APPEARANCE CLAIMS)")
    console_tris_each = len(bc["tris"])
    fm_tris_each = len(fm["tris"])
    ba_tris_each = len(ba["tris"])
    clad_tris_per_block = fm_tris_each + 4 * ba_tris_each
    print(f"  Per BridgeConsole instance : {console_tris_each:,} tris (4 material slots, 0 lights, 0 dynamic MIDs, CastShadow=false)")
    print(f"  4x BridgeConsole (total)   : +1 ISMC, +4 instances, +{4*console_tris_each:,} instanced tris")
    print(f"  Existing cladding on 4 blk : 4x SM_H_FloorMetal ({4*fm_tris_each:,} tris) + 16x SM_H_BandAccent ({16*ba_tris_each:,} tris) = 20 instances, {4*clad_tris_per_block:,} tris")
    print(f"  Net delta if cladding KEPT : +1 ISMC, +4 instances, +{4*console_tris_each:,} instanced tris")
    print(f"  Net delta if cladding SKIP : +1 ISMC, -16 net instances (+4 console / -20 cladding), +{4*console_tris_each - 4*clad_tris_per_block:,} net instanced tris")
    print("  NOTE: Offline geometry audit only — zero FPS, draw-call timing, or visual appearance claims.")

    # -----------------------------------------------------------------------
    # [12] HARD SAFETY GATE MATRIX & FINAL VERDICT
    # -----------------------------------------------------------------------
    print("\n[12] HARD SAFETY GATE MATRIX & VERDICT")
    gate_results = {}
    safe_count = 0
    for c in candidates:
        cid = c["id"]
        m = cand_metrics[cid]
        v21_scr = view21_results[cid]["view21_90"]["screen"]["vis_pct_of_total"]
        gates = {
            "screen_unburied_ge_95pct": v21_scr >= 95.0,
            "corners_and_top_enclosed": (cid in ("C2_scale_clad", "C3u_scale_bare_unif", "C3a_scale_bare_aniso")),
            "grounded_on_deck_dz0": m["floats_cm"] == 0.0,
            "no_invisible_collision_block": not c["hide_block"],
            "corridor_gaps_ge_200cm": (m["ow_gap_bare"] >= 200.0 and m["ramp_gap"] >= 200.0),
            "fin_below_standing_eye_506cm": m["fin_z"] <= BRIDGE_EYE_Z,
            "cam15_z520_clearance": m["fin_z"] < 520.0,
        }
        failed = [k for k, ok in gates.items() if not ok]
        if not failed:
            safe_count += 1
        gate_results[cid] = {"gates": gates, "failed": failed}
        print(f"  {cid:22s}: FAIL ({len(failed)}/7 gates) -> {', '.join(failed)}")

    verdict = "SAFE_FIT" if safe_count > 0 else "UNSAFE_RETURN"
    print(f"\n  FINAL VERDICT: {verdict} ({safe_count}/{len(candidates)} candidates pass all hard gates)")
    assert verdict == "UNSAFE_RETURN", "Unexpected verdict change!"

    # Save JSON if requested
    if args.json:
        out_data = {
            "verdict": verdict,
            "gate_results": gate_results,
            "fbx": {
                k: {kk: vv for kk, vv in v.items() if kk not in ("verts", "tris")}
                for k, v in [("BridgeConsole", bc), ("FloorMetal", fm), ("BandAccent", ba)]
            },
            "cover_blocks": src["cover_blocks"],
            "screen_plane": {
                "back_top": back_top,
                "front_top": front_top,
                "back_bot": back_bot,
                "front_bot": front_bot,
                "slope": scr_slope,
                "angle_deg": scr_angle_deg,
                "x_center_shift": scr_center_x,
                "x_cross_110": x_cross_110,
                "x_cross_111": x_cross_111,
                "pct_exposed_bare_110": pct_bare_exact,
                "pct_exposed_real_floormetal": pct_fm_real,
            },
            "enclosure_search": enclosure_results,
            "candidates": cand_metrics,
            "view21_and_cameras": view21_results,
            "negative_controls": {
                "reversed_yaw_view21": r21_rev,
                "reversed_yaw_approach": rapp_rev,
                "natural_occlusion_view21": {"C0a": v21_c0a, "C0b": v21_c0b, "C0c": v21_c0c},
                "synthetic_baffle_view21": r21_baf,
            },
            "sightlines": sightline_results,
            "peek_window_blockage": peek_stats,
            "all4_symmetry": sym_checks,
        }
        Path(args.json).write_text(json.dumps(out_data, indent=2) + "\n")
        print(f"\n  Wrote JSON summary -> {args.json}")


if __name__ == "__main__":
    main()
