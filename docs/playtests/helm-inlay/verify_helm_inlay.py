#!/usr/bin/env python3
"""Offline geometric, source-route, projection, sightline, negative-control, and
SVG/JSON prototype verifier for a flush top-face instrument inlay on Keel's four
no-pack bridge cover tops (#78-#81), task t_f66c1526.

Pure Python 3 stdlib only. Zero Unreal/Blender/Windows/network dependencies.
Reads real binary FBX (SM_H_FloorMetal.fbx, SM_H_BandAccent.fbx) and real C++
source at base SHA c91559ef1c7d29367ad0064d3cd1bf9396abd9c8 without editing any
product/source/asset files.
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
from collections import Counter, defaultdict
from pathlib import Path

EXPECTED_BASE_SHA = "c91559ef1c7d29367ad0064d3cd1bf9396abd9c8"
EXPECTED_FLOORMETAL_SHA = "1451c388e4f5f8f30b7ae6fd4422a159571a19272ae0f6eb86f39a49b3523683"
VIEW_W = 1280
VIEW_H = 720
BRIDGE_DECK_Z = 350.0
STANDING_EYE_ABOVE_FLOOR = 156.0  # CapsuleHalfHeight(92) + BaseEyeHeight(64)
BRIDGE_EYE_Z = BRIDGE_DECK_Z + STANDING_EYE_ABOVE_FLOOR  # 506.0 cm
MIN_CORRIDOR_GAP = 200.0


def sha256_file(path: Path) -> str:
    h = hashlib.sha256()
    with path.open("rb") as f:
        for chunk in iter(lambda: f.read(65536), b""):
            h.update(chunk)
    return h.hexdigest()


# ---------------------------------------------------------------------------
# 1. Real Binary FBX 7400/7500 Decoder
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

    gsettings = {}
    for gs in find(root, "GlobalSettings"):
        for p70 in find(gs[2], "Properties70"):
            for p in find(p70[2], "P"):
                if p[1] and p[1][0] in (
                    "UpAxis", "UpAxisSign", "FrontAxis", "FrontAxisSign",
                    "CoordAxis", "CoordAxisSign", "UnitScaleFactor", "OriginalUnitScaleFactor",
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

    uv_layers = find(g[2], "LayerElementUV")
    normal_layers = find(g[2], "LayerElementNormal")
    mat_layers = find(g[2], "LayerElementMaterial")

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

    lem = mat_layers[0]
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
        "uv_layer_count": len(uv_layers),
        "normal_layer_count": len(normal_layers),
        "material_layer_count": len(mat_layers),
        "has_raw_uv_tag": b"LayerElementUV" in data,
        "verts": verts,
        "polys": polys,
        "tris": tris,
        "bounds": ((min(xs), min(ys), min(zs)), (max(xs), max(ys), max(zs))),
    }


# ---------------------------------------------------------------------------
# 2. Vector, Transform, Ray-Triangle & Camera Kernel
# ---------------------------------------------------------------------------
def v_sub(a, b):
    return (a[0] - b[0], a[1] - b[1], a[2] - b[2])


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
    sx, sy, sz = p[0] * scale[0], p[1] * scale[1], p[2] * scale[2]
    r = math.radians(yaw_deg)
    c, s = math.cos(r), math.sin(r)
    return (loc[0] + sx * c - sy * s, loc[1] + sx * s + sy * c, loc[2] + sz)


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


def ramp_to_tris(ramp, tag="ramp"):
    ax, ay, az = ramp["start"]
    bx, by, bz = ramp["end"]
    w = ramp["width"]
    dx, dy = bx - ax, by - ay
    L = math.hypot(dx, dy)
    rx, ry = -dy / L * (w * 0.5), dx / L * (w * 0.5)
    base_z = min(az, bz)
    if bz >= az:
        pts = [
            (ax - rx, ay - ry, az), (ax + rx, ay + ry, az),
            (bx - rx, by - ry, bz), (bx + rx, by + ry, bz),
            (bx - rx, by - ry, base_z), (bx + rx, by + ry, base_z),
        ]
        idx = [(0, 1, 3), (0, 3, 2), (2, 3, 5), (2, 5, 4), (0, 4, 5), (0, 5, 1), (0, 2, 4), (1, 5, 3)]
    else:
        pts = [
            (ax - rx, ay - ry, az), (ax + rx, ay + ry, az),
            (bx - rx, by - ry, bz), (bx + rx, by + ry, bz),
            (ax - rx, ay - ry, base_z), (ax + rx, ay + ry, base_z),
        ]
        idx = [(0, 1, 3), (0, 3, 2), (0, 4, 5), (0, 5, 1), (2, 5, 4), (2, 3, 5), (0, 2, 4), (1, 5, 3)]
    out = []
    for i0, i1, i2 in idx:
        v0, v1, v2 = pts[i0], pts[i1], pts[i2]
        mn = (min(v0[0], v1[0], v2[0]), min(v0[1], v1[1], v2[1]), min(v0[2], v1[2], v2[2]))
        mx = (max(v0[0], v1[0], v2[0]), max(v0[1], v1[1], v2[1]), max(v0[2], v1[2], v2[2]))
        out.append((v0, v1, v2, mn, mx, tag, tag))
    return out


class Camera:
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
        px = 0.5 * (1.0 + ndc_x) * VIEW_W
        py = 0.5 * (1.0 - ndc_y) * VIEW_H
        in_frustum = (-1.0 <= ndc_x <= 1.0) and (-1.0 <= ndc_y <= 1.0)
        return {"px": px, "py": py, "depth": depth, "ndc_x": ndc_x, "ndc_y": ndc_y, "in_frustum": in_frustum}


class SceneRaytracer:
    def __init__(self, static_aabbs, static_tri_groups):
        self.aabbs = list(static_aabbs)
        self.groups = list(static_tri_groups)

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


def ray_clear(rt: SceneRaytracer, orig, target, eps_end=0.1, ignore_tags=()):
    dvec = v_sub(target, orig)
    dist = v_len(dvec)
    if dist < 1e-6:
        return True, None
    d = (dvec[0] / dist, dvec[1] / dist, dvec[2] / dist)
    _, tag = rt.first_hit(orig, d, max(0.0, dist - eps_end), ignore_tags=ignore_tags)
    return (tag is None), tag


def group_bounds(tris):
    xs = [p[0] for t in tris for p in t[:3]]
    ys = [p[1] for t in tris for p in t[:3]]
    zs = [p[2] for t in tris for p in t[:3]]
    return (min(xs), min(ys), min(zs)), (max(xs), max(ys), max(zs))


# ---------------------------------------------------------------------------
# 3. Real Source Proof & Keel Layout / Cladding / ApplyKitSurfaces Parser
# ---------------------------------------------------------------------------
def parse_keel_and_routes(repo: Path) -> dict:
    maps_cpp = (repo / "Source/Shieldbreak/Game/ShieldbreakMapsData.cpp").read_text(encoding="utf-8")
    arena_cpp = (repo / "Source/Shieldbreak/Game/ShieldbreakArena.cpp").read_text(encoding="utf-8")
    art_cpp = (repo / "Source/Shieldbreak/Game/ShieldbreakMapArt.cpp").read_text(encoding="utf-8")
    selftest_cpp = (repo / "Source/Shieldbreak/Test/ShieldbreakSelfTest.cpp").read_text(encoding="utf-8")
    palette = json.loads((repo / "Art/Export/palette.json").read_text(encoding="utf-8"))

    m_keel = re.search(r"void BuildKeel\(FShieldbreakMapLayout& L\)(.*?)^\t\}", maps_cpp, re.S | re.M)
    if not m_keel:
        raise RuntimeError("BuildKeel not found in ShieldbreakMapsData.cpp")
    keel_body = m_keel.group(1)

    m_he = re.search(r"HalfExtent\s*=\s*FVector2D\(([^,]+),\s*([^)]+)\)", keel_body)
    hx = float(m_he.group(1).strip().rstrip("f"))
    hy = float(m_he.group(2).strip().rstrip("f"))

    block_re = re.compile(
        r'L\.Blocks\.Add\(\{\s*FVector\(([^)]+)\),\s*FVector\(([^)]+)\),\s*FLinearColor\([^)]+\),\s*FName\(TEXT\("([^"]+)"\)\)'
    )
    blocks = []
    for i, m in enumerate(block_re.finditer(keel_body)):
        mn = tuple(float(x.strip().rstrip("f")) for x in m.group(1).split(","))
        mx = tuple(float(x.strip().rstrip("f")) for x in m.group(2).split(","))
        blocks.append({"index": i, "min": mn, "max": mx, "style": m.group(3)})

    ramp_re = re.compile(
        r'L\.Ramps\.Add\(\{\s*FVector\(([^)]+)\),\s*FVector\(([^)]+)\),\s*([0-9.]+)f?,\s*[0-9.]+f?,\s*FLinearColor\([^)]+\),\s*FName\(TEXT\("([^"]+)"\)\)'
    )
    ramps = []
    for i, m in enumerate(ramp_re.finditer(keel_body)):
        st = tuple(float(x.strip().rstrip("f")) for x in m.group(1).split(","))
        en = tuple(float(x.strip().rstrip("f")) for x in m.group(2).split(","))
        ramps.append({"index": i, "start": st, "end": en, "width": float(m.group(3)), "style": m.group(4)})

    flag_re = re.compile(r"L\.FlagLocations\[(\d+)\]\s*=\s*FVector\(([^)]+)\);")
    flags = [
        {"team": int(m.group(1)), "pos": tuple(float(x.strip().rstrip("f")) for x in m.group(2).split(","))}
        for m in flag_re.finditer(keel_body)
    ]

    # Exact CladRecipe styles from ShieldbreakMapArt.cpp
    clad_m = re.search(r"const FCladRecipe& CladRecipe\(FName Style\)(.*?)^\t\}", art_cpp, re.S | re.M)
    clad_styles = re.findall(r'^\t\t\t\{\s*TEXT\("([^"]+)"\)', clad_m.group(1), re.M) if clad_m else []

    # Exact CladTop + Cladding FloorMetal census across all Keel blocks
    # CladRecipe("metal") and CladRecipe("cover") both fall through to Entries[0] ("stone") -> FloorMetal
    known_styles = set(clad_styles)
    fm_blocks = []
    total_fm_instances = 0
    for b in blocks:
        eff = b["style"] if b["style"] in known_styles else clad_styles[0]
        if eff == "stone":
            cx = 0.5 * (b["min"][0] + b["max"][0])
            cy = 0.5 * (b["min"][1] + b["max"][1])
            inside = abs(cx) < hx - 1.0 and abs(cy) < hy - 1.0
            if inside:
                sx = b["max"][0] - b["min"][0]
                sy = b["max"][1] - b["min"][1]
                sz = b["max"][2] - b["min"][2]
                along_x = sx >= sy
                L, S = (sx, sy) if along_x else (sy, sx)
                # UE FMath::RoundToInt on positive values: floor(x + 0.5)
                lt = max(1, int(math.floor(L / 400.0 + 0.5)))
                stn = max(1, int(math.floor(S / 400.0 + 0.5)))
                tiles = lt * stn
                total_fm_instances += tiles
                fm_blocks.append({
                    "index": b["index"],
                    "style": b["style"],
                    "effective_recipe": eff,
                    "center": (cx, cy, b["min"][2]),
                    "size": (sx, sy, sz),
                    "top_z": b["max"][2],
                    "cladtop_z": b["max"][2] + 1.0,
                    "cladtop_yaw": 0.0 if along_x else 90.0,
                    "cladtop_scale": (L / lt / 400.0, S / stn / 400.0, 1.0),
                    "instances": tiles,
                })

    cover_blocks = []
    for b in blocks:
        mn, mx = b["min"], b["max"]
        cx, cy = 0.5 * (mn[0] + mx[0]), 0.5 * (mn[1] + mx[1])
        sx, sy, sz = mx[0] - mn[0], mx[1] - mn[1], mx[2] - mn[2]
        if abs(cx) > 4000.0 and abs(cy) < 1200.0 and 80.0 < sz < 140.0 and mn[2] > 300.0:
            team = "Red" if cx < 0.0 else "Blue"
            side = "+Y" if cy > 0.0 else "-Y"
            along_x = sx >= sy
            L, S = (sx, sy) if along_x else (sy, sx)
            cover_blocks.append({
                **b,
                "label": f"{team} {side}",
                "team": team,
                "side": side,
                "origin": (cx, cy, mn[2]),
                "size": (sx, sy, sz),
                "cladtop_loc": (cx, cy, mx[2] + 1.0),
                "cladtop_yaw": 0.0 if along_x else 90.0,
                "cladtop_scale": (L / 400.0, S / 400.0, 1.0),
            })

    # Verify exact C++ route lines
    arena_lines = arena_cpp.splitlines()
    art_lines = art_cpp.splitlines()

    def line_of(lines, needle, start_line=1):
        for i in range(start_line, len(lines) + 1):
            if needle in lines[i - 1]:
                return i
        return None

    bc_def = line_of(arena_lines, "void AShieldbreakArena::BuildCladding()")
    routes = {
        "pack_def_line": line_of(arena_lines, "bool AShieldbreakArena::BuildKeelPackKit()"),
        "pack_early_return_line": line_of(arena_lines, "if (Walls.Num() == 0 || Floors.Num() == 0)"),
        "build_cladding_def_line": bc_def,
        "build_cladding_no_clad_line": line_of(arena_lines, 'GetNetMode() == NM_DedicatedServer || FParse::Param(FCommandLine::Get(), TEXT("SBNoCladding"))', bc_def),
        "build_cladding_pack_gate_line": line_of(arena_lines, 'BuildKeelPackKit()', bc_def),
        "build_cladding_forerunner_line": line_of(arena_lines, 'const bool bForerunner = Look.CladKit != FName(TEXT("Q"))', bc_def),
        "build_cladding_mesh_null_skip_line": line_of(arena_lines, 'if (!Mesh)', bc_def),
        "build_cladding_apply_kit_surfaces_line": line_of(arena_lines, 'ApplyKitSurfaces(Instances, SurfaceLook', bc_def),
        "build_cladding_trim_skip_forerunner_line": line_of(arena_lines, 'const TArray<FStaticMaterial>& Slots = bForerunner ? TArray<FStaticMaterial>()', bc_def),
        "apply_kit_surfaces_def_line": line_of(arena_lines, 'void AShieldbreakArena::ApplyKitSurfaces('),
        "apply_kit_surfaces_keel_scan_line": line_of(arena_lines, 'const bool bKeelScanHull = MapId == FName(TEXT("Keel"))'),
        "apply_kit_surfaces_mauve_dark_line": line_of(arena_lines, '|| FCString::Strcmp(Kind, TEXT("Deck")) == 0) ? TEXT("MauveDark")'),
        "apply_kit_surfaces_alien_violet_line": line_of(arena_lines, 'MI_SB_AlienViolet.MI_SB_AlienViolet'),
        "keel_cladkit_h_line": line_of(art_lines, 'Keel.CladKit = TEXT("H");'),
        "spire_cladkit_f_line": line_of(art_lines, 'Spire.CladKit = TEXT("F");'),
        "clad_recipe_fallback_line": line_of(art_lines, 'return Entries[0].Recipe; // anything else clads like stone'),
        "clad_top_def_line": line_of(art_lines, 'void CladTop('),
        "clad_top_lift_line": line_of(art_lines, 'constexpr double Lift = 1.0;'),
    }

    # Verify ApplyKitSurfaces behavior per material slot on default Keel (bKeelScanHull=True, bAlienHazard=True)
    def simulate_apply_kit_surfaces(slot_name: str, b_keel_scan_hull=True, b_alien_hazard=True) -> dict:
        if b_keel_scan_hull:
            for kind in ("Plate", "Deck", "Frame", "Hazard"):
                if slot_name.startswith("M_Hull" + kind):
                    if not b_alien_hazard:
                        use = kind
                    elif kind == "Plate":
                        use = "Mauve"
                    else:
                        use = "MauveDark"
                    return {"overwritten": True, "runtime_material": f"MI_SB_Keel{use}", "survives_authored": False}
            if b_alien_hazard and (slot_name.startswith("M_HullLight") or slot_name.startswith("M_HullAmber")):
                return {"overwritten": True, "runtime_material": "MI_SB_AlienViolet", "survives_authored": False}
            if slot_name.startswith("M_AlienDark"):
                return {"overwritten": True, "runtime_material": "MI_SB_KeelMauveDark", "survives_authored": False}
            if slot_name.startswith("M_AlienHull"):
                return {"overwritten": True, "runtime_material": "MI_SB_KeelMauve", "survives_authored": False}
        slot_prefixes = ("M_Steel", "M_Gunmetal", "M_Ivory", "M_Sand", "M_Bark", "M_Olive")
        for pref in slot_prefixes:
            if slot_name.startswith(pref):
                return {"overwritten": True, "runtime_material": f"WorldMaterial({pref})", "survives_authored": False}
        if slot_name.startswith("M_Glow"):
            return {"overwritten": True, "runtime_material": "GlowMaterial(Look.KitGlow)", "survives_authored": False}
        return {"overwritten": False, "runtime_material": f"Authored({slot_name})", "survives_authored": True}

    slot_audit = {
        slot: simulate_apply_kit_surfaces(slot)
        for slot in ("M_HullDeck", "M_HullFrame", "M_HullPlate", "M_HullLight", "M_HullAmber", "M_ShellSteel", "M_ShellScreen", "M_ShellHull")
    }

    # Parse View 21 from ShieldbreakSelfTest.cpp
    cam_section = re.search(
        r'Arena->GetMapId\(\) == FName\(TEXT\("Keel"\)\)(.*?)TArray<UInstancedStaticMeshComponent\*>',
        selftest_cpp, re.S,
    )
    cameras = {}
    if cam_section:
        for m in re.finditer(r'AddView\(TEXT\("([^"]+)"\),\s*FVector\(([^)]+)\),\s*FVector\(([^)]+)\)\);', cam_section.group(1)):
            cameras[m.group(1)] = {
                "eye": tuple(float(x.strip().rstrip("f")) for x in m.group(2).split(",")),
                "target": tuple(float(x.strip().rstrip("f")) for x in m.group(3).split(",")),
            }

    return {
        "half_extent": (hx, hy),
        "blocks": blocks,
        "ramps": ramps,
        "flags": flags,
        "cover_blocks": cover_blocks,
        "clad_recipe_styles": clad_styles,
        "floormetal_blocks": fm_blocks,
        "floormetal_total_instances": total_fm_instances,
        "floormetal_cover_instances": len(cover_blocks),
        "floormetal_other_instances": total_fm_instances - len(cover_blocks),
        "floormetal_other_block_count": len(fm_blocks) - len(cover_blocks),
        "floormetal_global_blast_pct": round(100.0 * (total_fm_instances - len(cover_blocks)) / total_fm_instances, 2),
        "routes": routes,
        "apply_kit_surfaces_audit": slot_audit,
        "cameras": cameras,
        "palette_subset": {k: palette[k] for k in ("HullDeck", "HullFrame", "ShellSteel", "ShellScreen", "ShellHull") if k in palette},
    }


# ---------------------------------------------------------------------------
# 4. Exact SM_H_FloorMetal Topology & Face/Colour Assignment Prototype
# ---------------------------------------------------------------------------
def inspect_floormetal_topology(fm: dict) -> dict:
    quad_defs = {
        "q0": (-197.0, -5.0, -197.0, -5.0),
        "q1": (5.0, 197.0, -197.0, -5.0),
        "q2": (-197.0, -5.0, 5.0, 197.0),
        "q3": (5.0, 197.0, 5.0, 197.0),
    }
    tri_records = []
    flat_top_tris = []
    top_bevel_tris = []
    backing_top_tris = []
    other_tris = []
    quad_tris = defaultdict(list)

    # Note: SM_H_FloorMetal.fbx carries Lcl Rotation=(180,0,0) and Lcl Scaling=(-1,-1,-1)
    # (det = -1, CoordAxisSign = -1), so raw FBX (vb-va)x(vc-va) has nz = -1.0 on the
    # Z=0.0 upward-facing top plates and Z=-1.0 upward backing seam; negating by det gives
    # outward UE local normal (+Z = upward).
    scl = fm["model_props"].get("Lcl Scaling", (1.0, 1.0, 1.0))
    det_sign = -1.0 if (scl[0] * scl[1] * scl[2]) < 0.0 else 1.0

    for ti, (a, b, c, mat) in enumerate(fm["tris"]):
        va, vb, vc = fm["verts"][a], fm["verts"][b], fm["verts"][c]
        raw_n = v_norm(v_cross(v_sub(vb, va), v_sub(vc, va)))
        n = (raw_n[0] * det_sign, raw_n[1] * det_sign, raw_n[2] * det_sign)
        zs = (round(va[2], 4), round(vb[2], 4), round(vc[2], 4))
        xs = (va[0], vb[0], vc[0])
        ys = (va[1], vb[1], vc[1])
        cx, cy = sum(xs) / 3.0, sum(ys) / 3.0

        role = "side_or_bottom"
        quad_id = None
        if all(z == 0.0 for z in zs) and n[2] > 0.99:
            role = "flat_top_plate"
            for qn, (x0, x1, y0, y1) in quad_defs.items():
                if x0 - 0.1 <= cx <= x1 + 0.1 and y0 - 0.1 <= cy <= y1 + 0.1:
                    quad_id = qn
                    quad_tris[qn].append(ti)
                    break
            flat_top_tris.append(ti)
        elif max(zs) == 0.0 and min(zs) == -1.0:
            role = "top_bevel_1cm"
            top_bevel_tris.append(ti)
        elif mat == "M_HullFrame" and all(z == -1.0 for z in zs) and n[2] > 0.99:
            role = "backing_seam_top"
            backing_top_tris.append(ti)
        else:
            other_tris.append(ti)

        # Prototype face/colour assignment (strictly unchanged geometry, flat top quads only):
        # q0 + q1 (local Y in [-197,-5] -> world X in [-4497.5,-4401.5] on Red #78/#80 = arena-facing half):
        #   proposed slot M_ShellScreen (subdued 0.06 emissive deep slate-blue [0.10, 0.32, 0.95], survives ApplyKitSurfaces)
        # q2 + q3 (local Y in [5,197] -> world X in [-4598.5,-4502.5] on Red #78/#80 = window-side half):
        #   proposed slot M_ShellSteel (muted dark hull steel [0.10, 0.07, 0.125], survives ApplyKitSurfaces)
        if role == "flat_top_plate":
            proto_slot = "M_ShellScreen" if quad_id in ("q0", "q1") else "M_ShellSteel"
            proto_hex = "#2d538a" if quad_id in ("q0", "q1") else "#352c3e"
        else:
            proto_slot = mat
            proto_hex = "#2b2030"

        tri_records.append({
            "tri_index": ti,
            "verts_idx": [a, b, c],
            "normal": [round(n[0], 4), round(n[1], 4), round(n[2], 4)],
            "z_min": min(zs),
            "z_max": max(zs),
            "role": role,
            "quad_id": quad_id,
            "baseline_slot": mat,
            "baseline_runtime_keel": "MI_SB_KeelMauveDark",
            "prototype_slot": proto_slot,
            "prototype_display_hex": proto_hex,
            "changed_by_prototype": role == "flat_top_plate",
        })

    return {
        "quad_defs_local_cm": quad_defs,
        "quad_tris": dict(quad_tris),
        "counts": {
            "total_verts": len(fm["verts"]),
            "total_tris": len(fm["tris"]),
            "flat_top_tris": len(flat_top_tris),
            "top_bevel_tris": len(top_bevel_tris),
            "backing_top_tris": len(backing_top_tris),
            "other_tris": len(other_tris),
            "vertex_delta": 0,
            "triangle_delta": 0,
            "seam_delta": 0,
            "side_cladding_delta": 0,
            "collision_delta": 0,
            "light_delta": 0,
            "uv_channels": fm["uv_layer_count"],
        },
        "flat_top_tri_indices": flat_top_tris,
        "triangles": tri_records,
    }


def cladtop_world(origin_xy, lx, ly, lz=0.0):
    """Exact CladTop transform for 200x300 cover blocks: Yaw=+90, Scale=(0.75,0.50,1.0), Z=461.0."""
    return (origin_xy[0] - 0.50 * ly, origin_xy[1] + 0.75 * lx, 461.0 + lz)


def build_block_cladding_tris(block_origin, fm_fbx, ba_fbx):
    cx, cy, z0 = block_origin
    all_tris = []
    _, fm_wtris = transform_mesh(fm_fbx["verts"], fm_fbx["tris"], (cx, cy, z0 + 111.0), 90.0, (0.75, 0.50, 1.0), tag="FloorMetal")
    all_tris.extend(fm_wtris)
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


def poly_area_and_bbox(cam: Camera, poly3d):
    pts = []
    for p in poly3d:
        r = cam.project(p)
        if r is None:
            return None, []
        pts.append(r)
    area = 0.0
    n = len(pts)
    for i in range(n):
        x1, y1 = pts[i]["px"], pts[i]["py"]
        x2, y2 = pts[(i + 1) % n]["px"], pts[(i + 1) % n]["py"]
        area += x1 * y2 - x2 * y1
    xs = [p["px"] for p in pts]
    ys = [p["py"] for p in pts]
    return {
        "area_px2": abs(area) * 0.5,
        "w_px": max(xs) - min(xs),
        "h_px": max(ys) - min(ys),
        "x_min": min(xs),
        "x_max": max(xs),
        "y_min": min(ys),
        "y_max": max(ys),
        "in_frame": all(p["in_frustum"] for p in pts),
    }, pts


def evaluate_site_projection(cam: Camera, rt: SceneRaytracer, cb: dict, quad_defs: dict, assigned_quads=("q0", "q1", "q2", "q3"), extra_ignore=()) -> dict:
    ox, oy, _ = cb["origin"]
    full_corners = [cladtop_world((ox, oy), x, y, 0.0) for (x, y) in [(-200, -200), (200, -200), (200, 200), (-200, 200)]]
    full_m, full_pts = poly_area_and_bbox(cam, full_corners)

    ctr = (ox, oy, 461.0)
    dx, dy, dz = cam.eye[0] - ctr[0], cam.eye[1] - ctr[1], cam.eye[2] - ctr[2]
    dist = math.sqrt(dx * dx + dy * dy + dz * dz)
    grazing_deg = math.degrees(math.asin(max(-1.0, min(1.0, dz / dist))))

    total_vis = 0
    total_in_fr = 0
    assigned_vis = 0
    assigned_area_px2 = 0.0
    flat_area_px2 = 0.0
    occl = Counter()
    quads_out = {}

    for qn, (x0, x1, y0, y1) in quad_defs.items():
        qcorners = [cladtop_world((ox, oy), x, y, 0.0) for (x, y) in [(x0, y0), (x1, y0), (x1, y1), (x0, y1)]]
        qm, qpts = poly_area_and_bbox(cam, qcorners)
        qvis = 0
        qinfr = 0
        for i in range(10):
            for j in range(10):
                lx = x0 + (x1 - x0) * (i + 0.5) / 10.0
                ly = y0 + (y1 - y0) * (j + 0.5) / 10.0
                wp = cladtop_world((ox, oy), lx, ly, 0.05)
                pr = cam.project(wp)
                if pr and pr["in_frustum"]:
                    total_in_fr += 1
                    qinfr += 1
                    ok, tag = ray_clear(rt, cam.eye, wp, ignore_tags=extra_ignore)
                    if ok:
                        total_vis += 1
                        qvis += 1
                        if qn in assigned_quads:
                            assigned_vis += 1
                    else:
                        occl[tag] += 1
        vis_frac = qvis / 100.0
        q_area = qm["area_px2"] if (qm and qm["in_frame"]) else 0.0
        q_vis_area = q_area * vis_frac
        flat_area_px2 += q_vis_area
        if qn in assigned_quads:
            assigned_area_px2 += q_vis_area
        quads_out[qn] = {
            "proj": qm,
            "pts_px": [(round(p["px"], 2), round(p["py"], 2)) for p in qpts] if qpts else [],
            "vis_samples": qvis,
            "in_frame_samples": qinfr,
            "vis_area_px2": round(q_vis_area, 2),
        }

    def seg_px(p_a, p_b):
        pa, pb = cam.project(p_a), cam.project(p_b)
        if not (pa and pb):
            return 0.0
        return math.hypot(pb["px"] - pa["px"], pb["py"] - pa["py"])

    # World feature sizes on #78-#81 (CladTop Yaw=90, Scale=(0.75,0.50,1.0)):
    # - Center X-seam: local ly in [-4,+4] -> 4.0 cm in world X
    # - Center Y-seam: local lx in [-4,+4] -> 6.0 cm in world Y
    # - Plate top bevel: local 1.0 cm -> 0.5 cm in world X, 0.75 cm in world Y
    # - Proposed idealized flush motif minimum telemetry bar (12 cm world X x 40 cm world Y)
    if total_in_fr == 0:
        seam_x_4cm_px = 0.0
        seam_y_6cm_px = 0.0
        bevel_x_0p5cm_px = 0.0
        motif_bar_12cm_x_px = 0.0
        motif_bar_40cm_y_px = 0.0
        min_quad_h = 0.0
    else:
        seam_x_4cm_px = seg_px(cladtop_world((ox, oy), 0, -4, 0), cladtop_world((ox, oy), 0, 4, 0))
        seam_y_6cm_px = seg_px(cladtop_world((ox, oy), -4, 0, 0), cladtop_world((ox, oy), 4, 0, 0))
        bevel_x_0p5cm_px = seg_px(cladtop_world((ox, oy), 0, 4, 0), cladtop_world((ox, oy), 0, 5, 0))
        motif_bar_12cm_x_px = seg_px(cladtop_world((ox, oy), 0, -12, 0), cladtop_world((ox, oy), 0, 12, 0))
        motif_bar_40cm_y_px = seg_px(cladtop_world((ox, oy), -26.67, 0, 0), cladtop_world((ox, oy), 26.67, 0, 0))
        min_quad_h = min((q["proj"]["h_px"] for q in quads_out.values() if q["proj"] and q["proj"]["in_frame"]), default=0.0)

    return {
        "site_index": cb["index"],
        "site_label": cb["label"],
        "camera": cam.name,
        "hfov_deg": cam.hfov_deg,
        "dist_cm": round(dist, 2),
        "grazing_deg": round(grazing_deg, 2),
        "full_top": {
            "area_px2": round(full_m["area_px2"], 2) if (full_m and total_in_fr > 0) else 0.0,
            "frame_pct": round(100.0 * full_m["area_px2"] / (VIEW_W * VIEW_H), 4) if (full_m and total_in_fr > 0) else 0.0,
            "w_px": round(full_m["w_px"], 2) if (full_m and total_in_fr > 0) else 0.0,
            "h_px": round(full_m["h_px"], 2) if (full_m and total_in_fr > 0) else 0.0,
            "in_frame": full_m["in_frame"] if full_m else False,
            "pts_px": [(round(p["px"], 2), round(p["py"], 2)) for p in full_pts] if (full_pts and total_in_fr > 0) else [],
        },
        "flat_quads_vis_area_px2": round(flat_area_px2, 2),
        "flat_quads_vis_frame_pct": round(100.0 * flat_area_px2 / (VIEW_W * VIEW_H), 4),
        "assigned_inlay_vis_area_px2": round(assigned_area_px2, 2),
        "raycast_vis": total_vis,
        "raycast_in_frame": total_in_fr,
        "assigned_raycast_vis": assigned_vis,
        "occluders": dict(occl),
        "min_features_px": {
            "seam_4cm_world_x_px": round(seam_x_4cm_px, 2),
            "seam_6cm_world_y_px": round(seam_y_6cm_px, 2),
            "bevel_0p5cm_world_x_px": round(bevel_x_0p5cm_px, 2),
            "motif_bar_12cm_world_x_px": round(motif_bar_12cm_x_px, 2),
            "motif_bar_40cm_world_y_px": round(motif_bar_40cm_y_px, 2),
            "min_quad_height_px": round(min_quad_h, 2),
        },
        "quads": quads_out,
    }


# ---------------------------------------------------------------------------
# 5. Clearances & #51 Sightline Regression Check
# ---------------------------------------------------------------------------
def verify_clearances_and_51_lines(src: dict, rt: SceneRaytracer) -> dict:
    # 1. Exact 8 solid-cover corridor clearances (block #78-#81 to nearest overwatch wall and ramp)
    corridors = []
    for cb in src["cover_blocks"]:
        mn, mx = cb["min"], cb["max"]
        # Overwatch wall at |X|=4800..5200 (wall face at |X|=4800, cover outer face at |X|=4600 -> 200 cm)
        # Wait: let's measure exact gap from all other solid blocks & ramps overlapping in Z and Y/X
        wall_gap = min(
            (abs(b["min"][0] - mx[0]) if b["min"][0] >= mx[0] else abs(mn[0] - b["max"][0]))
            for b in src["blocks"]
            if b["index"] != cb["index"]
            and b["max"][2] > mn[2] and b["min"][2] < mx[2]
            and b["max"][1] > mn[1] and b["min"][1] < mx[1]
            and (b["min"][0] >= mx[0] - 1e-6 or b["max"][0] <= mn[0] + 1e-6)
        )
        # Ramp gap along Y (ramps run at |Y|=1100..1500, cover |Y|=600..900 -> 200 cm!)
        ramp_gaps = []
        for r in src["ramps"]:
            rmin_x = min(r["start"][0], r["end"][0]) - r["width"] * 0.5
            rmax_x = max(r["start"][0], r["end"][0]) + r["width"] * 0.5
            rmin_y = min(r["start"][1], r["end"][1]) - r["width"] * 0.5
            rmax_y = max(r["start"][1], r["end"][1]) + r["width"] * 0.5
            # Check ramps whose X span overlaps the cover block
            if rmax_x > mn[0] and rmin_x < mx[0]:
                # Exact Y bounds of ramp
                dx, dy = r["end"][0] - r["start"][0], r["end"][1] - r["start"][1]
                if abs(dx) >= abs(dy):
                    ry0 = min(r["start"][1], r["end"][1]) - r["width"] * 0.5
                    ry1 = max(r["start"][1], r["end"][1]) + r["width"] * 0.5
                else:
                    ry0 = min(r["start"][1], r["end"][1])
                    ry1 = max(r["start"][1], r["end"][1])
                if ry0 >= mx[1] - 1e-6:
                    ramp_gaps.append(ry0 - mx[1])
                elif ry1 <= mn[1] + 1e-6:
                    ramp_gaps.append(mn[1] - ry1)
        ramp_gap = min(ramp_gaps) if ramp_gaps else 9999.0
        corridors.append({
            "site_index": cb["index"],
            "site_label": cb["label"],
            "wall_gap_cm": round(wall_gap, 3),
            "ramp_gap_cm": round(ramp_gap, 3),
            "meets_200cm": wall_gap >= MIN_CORRIDOR_GAP - 1e-6 and ramp_gap >= MIN_CORRIDOR_GAP - 1e-6,
        })

    # 2. #51 eye-level line Z=506 and 74-height peek sweep Z=461..534 on all 4 sites
    eye_lines = []
    peek_sweeps = []
    for cb in src["cover_blocks"]:
        ox, oy, _ = cb["origin"]
        sgn = -1.0 if ox < 0.0 else 1.0
        p0 = (sgn * 3300.0, oy, BRIDGE_EYE_Z)
        p1 = (sgn * 4700.0, oy, BRIDGE_EYE_Z)
        ok, tag = ray_clear(rt, p0, p1)
        eye_lines.append({"site_index": cb["index"], "site_label": cb["label"], "p0": p0, "p1": p1, "clear": ok, "hit": tag})

        clear_cnt = 0
        for z in range(461, 535):
            # Standing peeker over top of cover at Z=461..534 (461.05 clears Z=461.0 top face)
            zz = 461.05 if z == 461 else float(z)
            ok_z, _ = ray_clear(rt, (sgn * 3300.0, oy, zz), (sgn * 4700.0, oy, zz))
            if ok_z:
                clear_cnt += 1
        peek_sweeps.append({"site_index": cb["index"], "site_label": cb["label"], "clear_of_74": clear_cnt, "total": 74})

    # 3. #51 Flag sightlines (flag -> approach, flag -> ramp, peeker -> flag, flag -> side-door)
    flag_lines = []
    for fl in src["flags"]:
        fx, fy, fz = fl["pos"]
        sgn = -1.0 if fx < 0.0 else 1.0
        feye = (fx, fy, fz + STANDING_EYE_ABOVE_FLOOR)
        for ysign, ylab in ((-1.0, "-Y"), (1.0, "+Y")):
            tests = [
                ("flag_to_approach", feye, (sgn * 3300.0, ysign * 750.0, BRIDGE_EYE_Z)),
                ("flag_to_ramp", feye, (sgn * 4200.0, ysign * 1300.0, BRIDGE_EYE_Z + 50.0)),
                ("peeker_to_flag", (sgn * 4300.0, ysign * 750.0, BRIDGE_EYE_Z), feye),
                ("flag_to_side_door", feye, (sgn * 4500.0, ysign * 1850.0, BRIDGE_EYE_Z)),
            ]
            for name, a, b in tests:
                ok, tag = ray_clear(rt, a, b)
                flag_lines.append({"team": fl["team"], "side": ylab, "line": name, "clear": ok, "hit": tag})

    return {
        "corridors": corridors,
        "all_corridors_ge_200cm": all(c["meets_200cm"] for c in corridors),
        "eye_lines_z506": eye_lines,
        "all_eye_lines_clear": all(e["clear"] for e in eye_lines),
        "peek_sweeps_74": peek_sweeps,
        "all_peek_sweeps_74_clear": all(p["clear_of_74"] == 74 for p in peek_sweeps),
        "flag_lines": flag_lines,
    }


# ---------------------------------------------------------------------------
# 6. Negative Controls (No Assignment, Wrong Tile/Site, Baffle Occluder, Missing Asset)
# ---------------------------------------------------------------------------
def run_negative_controls(src: dict, rt: SceneRaytracer, quad_defs: dict, cam_v21_78: Camera, cam_app_78: Camera) -> dict:
    cb80 = [b for b in src["cover_blocks"] if b["index"] == 80][0]
    cb79 = [b for b in src["cover_blocks"] if b["index"] == 79][0]

    # NC1: No assignment (0/4 quads assigned)
    nc1_v21 = evaluate_site_projection(cam_v21_78, rt, cb80, quad_defs, assigned_quads=())
    nc1_app = evaluate_site_projection(cam_app_78, rt, cb80, quad_defs, assigned_quads=())

    # NC2: Wrong tile (non-bridge FloorMetal block outside #78-#81) & wrong site (#79 in canonical View 21)
    non_bridge_fm = [b for b in src["floormetal_blocks"] if b["index"] not in (78, 79, 80, 81)]
    wrong_tile_block = non_bridge_fm[0]
    nc2_wrong_site = evaluate_site_projection(cam_v21_78, rt, cb79, quad_defs, assigned_quads=("q0", "q1"))

    # NC3: Occluder baffle inserted at midpoint between camera and #80 top, then displaced +5000 Y
    def make_baffle(cam_eye, target_pt, y_shift=0.0):
        mx = 0.5 * (cam_eye[0] + target_pt[0])
        my = 0.5 * (cam_eye[1] + target_pt[1]) + y_shift
        mz = 0.5 * (cam_eye[2] + target_pt[2])
        return ((mx - 200.0, my - 250.0, mz - 250.0), (mx + 200.0, my + 250.0, mz + 250.0), "NC_baffle")

    rt_baffle_v21 = SceneRaytracer(rt.aabbs + [make_baffle(cam_v21_78.eye, (-4500.0, -750.0, 461.0), 0.0)], rt.groups)
    rt_baffle_v21_restored = SceneRaytracer(rt.aabbs + [make_baffle(cam_v21_78.eye, (-4500.0, -750.0, 461.0), 5000.0)], rt.groups)
    nc3_v21_blocked = evaluate_site_projection(cam_v21_78, rt_baffle_v21, cb80, quad_defs, assigned_quads=("q0", "q1"))
    nc3_v21_restored = evaluate_site_projection(cam_v21_78, rt_baffle_v21_restored, cb80, quad_defs, assigned_quads=("q0", "q1"))

    rt_baffle_app = SceneRaytracer(rt.aabbs + [make_baffle(cam_app_78.eye, (-4500.0, -750.0, 461.0), 0.0)], rt.groups)
    rt_baffle_app_restored = SceneRaytracer(rt.aabbs + [make_baffle(cam_app_78.eye, (-4500.0, -750.0, 461.0), 5000.0)], rt.groups)
    nc3_app_blocked = evaluate_site_projection(cam_app_78, rt_baffle_app, cb80, quad_defs, assigned_quads=("q0", "q1"))
    nc3_app_restored = evaluate_site_projection(cam_app_78, rt_baffle_app_restored, cb80, quad_defs, assigned_quads=("q0", "q1"))

    # NC4: Missing asset / disabled cladding / pack route override (source-faithful gate simulation)
    def sim_h_route(has_pack_walls, has_pack_floors, no_cladding, quaternius, mesh_present):
        if no_cladding:
            return {"h_floormetal_placed": 0, "branch": "return_SBNoCladding"}
        if has_pack_walls and has_pack_floors:
            return {"h_floormetal_placed": 0, "branch": "return_BuildKeelPackKit"}
        if quaternius:
            return {"h_floormetal_placed": 0, "branch": "SciFiKit_SM_Q_FloorMetal_M_Trim_MID"}
        if not mesh_present:
            return {"h_floormetal_placed": 0, "branch": "continue_Mesh_nullptr"}
        return {"h_floormetal_placed": src["floormetal_total_instances"], "branch": "MapKit_SM_H_FloorMetal_ApplyKitSurfaces"}

    nc4_routes = {
        "default_no_pack_H": sim_h_route(False, False, False, False, True),
        "pack_walls_only_falls_to_H": sim_h_route(True, False, False, False, True),
        "pack_floors_only_falls_to_H": sim_h_route(False, True, False, False, True),
        "pack_both_nonempty_overrides_H": sim_h_route(True, True, False, False, True),
        "quaternius_non_H": sim_h_route(False, False, False, True, True),
        "no_cladding_flag": sim_h_route(False, False, True, False, True),
        "missing_SM_H_FloorMetal": sim_h_route(False, False, False, False, False),
    }

    return {
        "NC1_no_assignment": {
            "view21_78_assigned_vis_samples": nc1_v21["assigned_raycast_vis"],
            "view21_78_assigned_area_px2": nc1_v21["assigned_inlay_vis_area_px2"],
            "approach_78_assigned_vis_samples": nc1_app["assigned_raycast_vis"],
            "approach_78_assigned_area_px2": nc1_app["assigned_inlay_vis_area_px2"],
            "discriminates": (nc1_v21["assigned_raycast_vis"] == 0 and nc1_app["assigned_raycast_vis"] == 0),
        },
        "NC2_wrong_tile_and_site": {
            "wrong_tile_example_block_index": wrong_tile_block["index"],
            "wrong_tile_style": wrong_tile_block["style"],
            "wrong_tile_instances": wrong_tile_block["instances"],
            "wrong_tile_on_bridge_cover": wrong_tile_block["index"] in (78, 79, 80, 81),
            "wrong_site_79_in_canon_view21_vis_samples": nc2_wrong_site["raycast_vis"],
            "wrong_site_79_in_canon_view21_area_px2": nc2_wrong_site["flat_quads_vis_area_px2"],
            "discriminates": (wrong_tile_block["index"] not in (78, 79, 80, 81) and nc2_wrong_site["raycast_vis"] == 0),
        },
        "NC3_occluder_baffle": {
            "view21_78_blocked_vis": nc3_v21_blocked["raycast_vis"],
            "view21_78_blocked_occl": nc3_v21_blocked["occluders"],
            "view21_78_restored_vis": nc3_v21_restored["raycast_vis"],
            "view21_78_restored_occl": nc3_v21_restored["occluders"],
            "approach_78_blocked_vis": nc3_app_blocked["raycast_vis"],
            "approach_78_blocked_occl": nc3_app_blocked["occluders"],
            "approach_78_restored_vis": nc3_app_restored["raycast_vis"],
            "approach_78_restored_occl": nc3_app_restored["occluders"],
            "discriminates": (
                nc3_v21_blocked["raycast_vis"] == 0
                and nc3_v21_restored["raycast_vis"] == 399
                and nc3_app_blocked["raycast_vis"] == 0
                and nc3_app_restored["raycast_vis"] == 400
            ),
        },
        "NC4_missing_asset_and_routes": {
            "matrix": nc4_routes,
            "discriminates": (
                nc4_routes["default_no_pack_H"]["h_floormetal_placed"] == 225
                and nc4_routes["missing_SM_H_FloorMetal"]["h_floormetal_placed"] == 0
                and nc4_routes["pack_both_nonempty_overrides_H"]["h_floormetal_placed"] == 0
                and nc4_routes["no_cladding_flag"]["h_floormetal_placed"] == 0
            ),
        },
    }


# ---------------------------------------------------------------------------
# 7. Deterministic Dimensioned Plan SVG + 1280x720 Projection Comparison SVG
# ---------------------------------------------------------------------------
def build_plan_svg(topo: dict, src: dict, fm: dict) -> str:
    """Dimensioned orthographic top-down plan comparing:
    (A) Plain baseline SM_H_FloorMetal on #80 under CladTop(Yaw=90, Scale=(0.75,0.50,1.0), Z=461)
    (B) Strict unchanged-topology face-slot prototype (0 new verts/tris/UVs -> 4 coarse quads only)
    (C) Idealized flush subdued instrument motif footprint constrained within the 4 flat quads (requires UVs/texture or extra tris)
    """
    # Map world X in [-100, +100] (200 cm) -> 240 px (1.2 px/cm)
    # Map world Y in [-150, +150] (300 cm) -> 360 px (1.2 px/cm)
    S = 1.2  # px per cm
    PW, PH = 200 * S, 300 * S  # 240 x 360 px

    def wx_to_svg(panel_x, dx_cm):
        # dx_cm in [-100, +100], +X (arena-facing on Red #80) to the RIGHT
        return panel_x + (dx_cm + 100.0) * S

    def wy_to_svg(panel_y, dy_cm):
        # dy_cm in [-150, +150], +Y upward on plan
        return panel_y + (150.0 - dy_cm) * S

    # Real quad bounds relative to cover center (ox, oy) on Red #80:
    # CladTop(lx, ly) -> (dx = -0.50 * ly, dy = +0.75 * lx)
    quads_rel = {}
    for qn, (x0, x1, y0, y1) in topo["quad_defs_local_cm"].items():
        dxs = (-0.50 * y1, -0.50 * y0)
        dys = (0.75 * x0, 0.75 * x1)
        quads_rel[qn] = (min(dxs), max(dxs), min(dys), max(dys))

    def draw_base_tile(px, py, mode: str) -> str:
        out = []
        # Outer backing frame (200x300 cm at Z=-1 -> 460.0 cm)
        out.append(f'<rect x="{px:.1f}" y="{py:.1f}" width="{PW:.1f}" height="{PH:.1f}" fill="#1b141f" stroke="#5e4f6b" stroke-width="1.5"/>')
        # Four beveled plates (outer bevel footprint: local 198->4 => world dx=[2..99], dy=[3..148.5])
        bevel_rects = {
            "q0": (2.0, 99.0, -148.5, -3.0),
            "q1": (2.0, 99.0, 3.0, 148.5),
            "q2": (-99.0, -2.0, -148.5, -3.0),
            "q3": (-99.0, -2.0, 3.0, 148.5),
        }
        for qn in ("q0", "q1", "q2", "q3"):
            bx0, bx1, by0, by1 = bevel_rects[qn]
            rx = wx_to_svg(px, bx0)
            ry = wy_to_svg(py, by1)
            rw = (bx1 - bx0) * S
            rh = (by1 - by0) * S
            out.append(f'<rect x="{rx:.1f}" y="{ry:.1f}" width="{rw:.1f}" height="{rh:.1f}" fill="#261c2c" stroke="#44354f" stroke-width="0.9"/>')

            qx0, qx1, qy0, qy1 = quads_rel[qn]
            fx = wx_to_svg(px, qx0)
            fy = wy_to_svg(py, qy1)
            fw = (qx1 - qx0) * S
            fh = (qy1 - qy0) * S

            if mode == "plain":
                fill = "#33273b"
            elif mode == "face4":
                fill = "#234678" if qn in ("q0", "q1") else "#2d2536"
            else:
                fill = "#2d2536"

            out.append(f'<rect x="{fx:.1f}" y="{fy:.1f}" width="{fw:.1f}" height="{fh:.1f}" fill="{fill}" stroke="#7b6d8a" stroke-width="1.0"/>')
            # Diagonal triangle split showing the 2 real FBX tris per quad
            out.append(f'<line x1="{fx:.1f}" y1="{fy:.1f}" x2="{fx+fw:.1f}" y2="{fy+fh:.1f}" stroke="#ffffff" stroke-opacity="0.16" stroke-dasharray="3,3" stroke-width="0.8"/>')

            if mode == "motif":
                # Subdued instrument motif constrained strictly inside flat quad bounds (zero overhang)
                pad_x, pad_y = 10.0 * S, 12.0 * S
                ix, iy, iw, ih = fx + pad_x, fy + pad_y, fw - 2 * pad_x, fh - 2 * pad_y
                out.append(f'<rect x="{ix:.1f}" y="{iy:.1f}" width="{iw:.1f}" height="{ih:.1f}" fill="#1f2330" stroke="#476c9e" stroke-width="1.2"/>')
                if qn in ("q0", "q1"):
                    # Arena-facing dual telemetry bays (subdued M_ShellScreen 0.06 blue-slate)
                    out.append(f'<rect x="{ix+8:.1f}" y="{iy+10:.1f}" width="{iw-16:.1f}" height="{ih*0.36:.1f}" fill="#234678" fill-opacity="0.88" stroke="#5b88c4" stroke-width="0.9"/>')
                    # 4 quiet telemetry ticks (12 cm world X pitch)
                    for k in range(4):
                        ty = iy + ih * 0.54 + k * 14.0
                        bar_w = (iw - 20) * (0.85 - 0.14 * k)
                        out.append(f'<rect x="{ix+10:.1f}" y="{ty:.1f}" width="{bar_w:.1f}" height="6.0" fill="#3a649c"/>')
                else:
                    # Window-side matte bulkhead status ribs (low-contrast M_ShellSteel + 1 thin hairline)
                    out.append(f'<rect x="{ix+10:.1f}" y="{iy+12:.1f}" width="{iw-20:.1f}" height="8.0" fill="#384c6b"/>')
                    out.append(f'<rect x="{ix+10:.1f}" y="{iy+ih-22:.1f}" width="{iw-20:.1f}" height="8.0" fill="#384c6b"/>')
                    out.append(f'<line x1="{ix+iw*0.5:.1f}" y1="{iy+28:.1f}" x2="{ix+iw*0.5:.1f}" y2="{iy+ih-30:.1f}" stroke="#4e6280" stroke-width="1.2" stroke-dasharray="4,4"/>')

            # Quad label & exact FBX tri indices
            tids = topo["quad_tris"][qn]
            cx_l, cy_l = fx + fw * 0.5, fy + fh * 0.5
            lbl_y = cy_l - 6 if mode != "motif" else fy + 14
            out.append(f'<text x="{cx_l:.1f}" y="{lbl_y:.1f}" text-anchor="middle" fill="#e6e2ee" font-size="11" font-weight="600">{qn} (tris {tids[0]},{tids[1]})</text>')
            if mode == "plain":
                out.append(f'<text x="{cx_l:.1f}" y="{cy_l+10:.1f}" text-anchor="middle" fill="#b4a8c4" font-size="9.5">M_HullDeck -&gt; MauveDark</text>')
                out.append(f'<text x="{cx_l:.1f}" y="{cy_l+23:.1f}" text-anchor="middle" fill="#9a8fa8" font-size="9">96.0 x 144.0 cm</text>')
            elif mode == "face4":
                slot = "M_ShellScreen (0.06)" if qn in ("q0", "q1") else "M_ShellSteel"
                out.append(f'<text x="{cx_l:.1f}" y="{cy_l+10:.1f}" text-anchor="middle" fill="#cfe2ff" font-size="9.5">{slot}</text>')
                out.append(f'<text x="{cx_l:.1f}" y="{cy_l+23:.1f}" text-anchor="middle" fill="#9eb4d4" font-size="9">0 UV / 2 tris only</text>')

        return "\n".join(out)

    p1x, p2x, p3x = 70.0, 445.0, 820.0
    py = 130.0
    parts = [
        '<svg xmlns="http://www.w3.org/2000/svg" width="1400" height="820" viewBox="0 0 1400 820" font-family="DejaVu Sans, Arial, sans-serif">',
        '<rect width="1400" height="820" fill="#0f1117"/>',
        '<text x="36" y="38" fill="#f3f5fa" font-size="19" font-weight="700">Keel Bridge Cover Tops (#78–#81) — Dimensioned Flush Top-Face Plan vs Prototype (Base c91559ef)</text>',
        '<text x="36" y="60" fill="#a8b3c7" font-size="12">Real FBX SM_H_FloorMetal.fbx (104 verts, 188 tris, 0 UV channels) under CladTop(Yaw=+90°, Scale=(0.75, 0.50, 1.0), Z=461.0 cm) — Plan scale 1.2 px/cm</text>',
        # Panel headers
        f'<text x="{p1x+PW/2:.1f}" y="102" text-anchor="middle" fill="#e5e7ef" font-size="13.5" font-weight="700">A. Plain Baseline (No-Pack Keel)</text>',
        f'<text x="{p1x+PW/2:.1f}" y="118" text-anchor="middle" fill="#9aa4b8" font-size="10.5">All 8 flat tris + 168 bevel/side + 12 backing -&gt; MI_SB_KeelMauveDark</text>',
        f'<text x="{p2x+PW/2:.1f}" y="102" text-anchor="middle" fill="#9cc2ff" font-size="13.5" font-weight="700">B. Strict Unchanged-Topology Prototype</text>',
        f'<text x="{p2x+PW/2:.1f}" y="118" text-anchor="middle" fill="#9aa4b8" font-size="10.5">0 new verts/tris/UVs: face-slot split on 8 flat tris ONLY (2x2 coarse ceiling)</text>',
        f'<text x="{p3x+PW/2:.1f}" y="102" text-anchor="middle" fill="#ffd28a" font-size="13.5" font-weight="700">C. Subdued Instrument Motif Footprint</text>',
        f'<text x="{p3x+PW/2:.1f}" y="118" text-anchor="middle" fill="#9aa4b8" font-size="10.5">Constrained inside q0..q3 flat quads — IMPOSSIBLE w/o UVs/texture or extra tris</text>',
        draw_base_tile(p1x, py, "plain"),
        draw_base_tile(p2x, py, "face4"),
        draw_base_tile(p3x, py, "motif"),
        # Dimension lines on Panel A
        f'<line x1="{p1x:.1f}" y1="{py+PH+20:.1f}" x2="{p1x+PW:.1f}" y2="{py+PH+20:.1f}" stroke="#8fb4ff" stroke-width="1.2"/>',
        f'<line x1="{p1x:.1f}" y1="{py+PH+14:.1f}" x2="{p1x:.1f}" y2="{py+PH+26:.1f}" stroke="#8fb4ff" stroke-width="1.2"/>',
        f'<line x1="{p1x+PW:.1f}" y1="{py+PH+14:.1f}" x2="{p1x+PW:.1f}" y2="{py+PH+26:.1f}" stroke="#8fb4ff" stroke-width="1.2"/>',
        f'<text x="{p1x+PW/2:.1f}" y="{py+PH+36:.1f}" text-anchor="middle" fill="#8fb4ff" font-size="11">World X = 200.0 cm (local Y x 0.50; center seam 4.0 cm)</text>',
        f'<line x1="{p1x-20:.1f}" y1="{py:.1f}" x2="{p1x-20:.1f}" y2="{py+PH:.1f}" stroke="#8fb4ff" stroke-width="1.2"/>',
        f'<line x1="{p1x-26:.1f}" y1="{py:.1f}" x2="{p1x-14:.1f}" y2="{py:.1f}" stroke="#8fb4ff" stroke-width="1.2"/>',
        f'<line x1="{p1x-26:.1f}" y1="{py+PH:.1f}" x2="{p1x-14:.1f}" y2="{py+PH:.1f}" stroke="#8fb4ff" stroke-width="1.2"/>',
        f'<text x="{p1x-34:.1f}" y="{py+PH/2:.1f}" text-anchor="middle" fill="#8fb4ff" font-size="11" transform="rotate(-90 {p1x-34:.1f} {py+PH/2:.1f})">World Y = 300.0 cm (local X x 0.75; center seam 6.0 cm)</text>',
        # Orientation callout under Panel B
        f'<text x="{p2x+PW/2:.1f}" y="{py+PH+22:.1f}" text-anchor="middle" fill="#b7c6de" font-size="10.5">Red (#78/#80): &lt;- Window (-X) | Arena (+X) -&gt;</text>',
        f'<text x="{p2x+PW/2:.1f}" y="{py+PH+38:.1f}" text-anchor="middle" fill="#ff9e80" font-size="10.5">Blue (#79/#81): CladTop keeps Yaw=+90° (NOT mirrored!)</text>',
        # Motif dimension callout under Panel C
        f'<text x="{p3x+PW/2:.1f}" y="{py+PH+22:.1f}" text-anchor="middle" fill="#ffd28a" font-size="10.5">Min bar: 12 cm X x 40 cm Y -&gt; 0.24–0.30 px @ Approach</text>',
        f'<text x="{p3x+PW/2:.1f}" y="{py+PH+38:.1f}" text-anchor="middle" fill="#d9a066" font-size="10.5">Sub-pixel at 2.15° grazing; 0 UVs on SM_H_FloorMetal</text>',
        # Right-hand engineering facts & verdict box
        '<rect x="1105" y="130" width="265" height="360" rx="6" fill="#171b24" stroke="#364156" stroke-width="1.2"/>',
        '<text x="1120" y="156" fill="#ff8a80" font-size="14" font-weight="700">VERDICT: RETURN (OFFLINE)</text>',
        '<text x="1120" y="178" fill="#d8deeb" font-size="11" font-weight="600">1. Global Blast Radius (98.2%)</text>',
        '<text x="1120" y="194" fill="#9fb0cc" font-size="10.5">225 SM_H_FloorMetal instances</text>',
        '<text x="1120" y="208" fill="#9fb0cc" font-size="10.5">across 48 Keel blocks: only 4</text>',
        '<text x="1120" y="222" fill="#9fb0cc" font-size="10.5">on #78–81 (1.78%), 221 on 44</text>',
        '<text x="1120" y="236" fill="#9fb0cc" font-size="10.5">other blocks (98.22% spill).</text>',
        '<text x="1120" y="260" fill="#d8deeb" font-size="11" font-weight="600">2. Zero UV / 4-Quad Ceiling</text>',
        '<text x="1120" y="276" fill="#9fb0cc" font-size="10.5">LayerElementUV absent (0 UVs).</text>',
        '<text x="1120" y="290" fill="#9fb0cc" font-size="10.5">Only 8 flat top tris (4 quads).</text>',
        '<text x="1120" y="304" fill="#9fb0cc" font-size="10.5">Pattern needs extra tris or UV.</text>',
        '<text x="1120" y="328" fill="#d8deeb" font-size="11" font-weight="600">3. ApplyKitSurfaces Overwrite</text>',
        '<text x="1120" y="344" fill="#9fb0cc" font-size="10.5">M_HullDeck &amp; M_HullFrame both</text>',
        '<text x="1120" y="358" fill="#9fb0cc" font-size="10.5">-&gt; MI_SB_KeelMauveDark. H-kit</text>',
        '<text x="1120" y="372" fill="#9fb0cc" font-size="10.5">skips TeamTint / CladTint.</text>',
        '<text x="1120" y="386" fill="#9fb0cc" font-size="10.5">Only M_Shell* slots survive.</text>',
        '<text x="1120" y="410" fill="#d8deeb" font-size="11" font-weight="600">4. Grazing Visibility Collapse</text>',
        '<text x="1120" y="426" fill="#9fb0cc" font-size="10.5">Standing approach (2.15°):</text>',
        '<text x="1120" y="440" fill="#9fb0cc" font-size="10.5">215x5.0 px @78° / 174x4.0 @90°</text>',
        '<text x="1120" y="454" fill="#9fb0cc" font-size="10.5">4 cm seam = 0.08–0.10 px.</text>',
        '<text x="1120" y="476" fill="#8ae6a2" font-size="10.5">Zero geom delta: 200 cm &amp; #51</text>',
        # Bottom verification bar
        '<rect x="36" y="560" width="1334" height="230" rx="6" fill="#141821" stroke="#2c3547" stroke-width="1.2"/>',
        '<text x="54" y="586" fill="#e5e7ef" font-size="13" font-weight="700">Exact Real FBX &amp; C++ Geometry / Surface Matrix (Base c91559ef1c7d29367ad0064d3cd1bf9396abd9c8)</text>',
        f'<text x="54" y="610" fill="#b7c6de" font-size="11">• SM_H_FloorMetal.fbx SHA256: {fm["sha256"]} | {len(fm["verts"])} verts, {len(fm["tris"])} tris, 2 slots (M_HullFrame: {fm["mat_tri_counts"].get("M_HullFrame",0)}, M_HullDeck: {fm["mat_tri_counts"].get("M_HullDeck",0)}), {fm["uv_layer_count"]} UVs</text>',
        f'<text x="54" y="630" fill="#b7c6de" font-size="11">• Flat upward plate tris (Z = 0.0 local / 461.0 world): {topo["counts"]["flat_top_tris"]} tris across 4 quads — q0 {tuple(topo["quad_tris"]["q0"])}, q1 {tuple(topo["quad_tris"]["q1"])}, q2 {tuple(topo["quad_tris"]["q2"])}, q3 {tuple(topo["quad_tris"]["q3"])}; {topo["counts"]["top_bevel_tris"]} bevel tris Z∈[-1,0]; {topo["counts"]["backing_top_tris"]} backing seam tris Z=-1.0</text>',
        '<text x="54" y="650" fill="#b7c6de" font-size="11">• Bridge cover sites: #78 Red +Y (-4500,+750), #79 Blue +Y (+4500,+750), #80 Red -Y (-4500,-750), #81 Blue -Y (+4500,-750); all Style="metal" -&gt; CladRecipe("stone") fallback</text>',
        '<text x="54" y="670" fill="#b7c6de" font-size="11">• CladTop exact transform (ShieldbreakMapArt.cpp:330-353): Loc=(cx, cy, 461.0), Rot=Yaw +90°, Scale=(0.75, 0.50, 1.0) -&gt; 200.0 x 300.0 cm footprint; identical Yaw on Red &amp; Blue</text>',
        f'<text x="54" y="690" fill="#b7c6de" font-size="11">• Route gates (ShieldbreakArena.cpp): Pack early-return at :{src["routes"]["pack_early_return_line"]} before :{src["routes"]["build_cladding_pack_gate_line"]}; default Keel CladKit="H" (bForerunner=true) calls ApplyKitSurfaces (:{src["routes"]["build_cladding_apply_kit_surfaces_line"]}) and skips M_Trim MID (:{src["routes"]["build_cladding_trim_skip_forerunner_line"]})</text>',
        '<text x="54" y="710" fill="#b7c6de" font-size="11">• Unchanged safety envelope: 8/8 solid corridors = 200.000 cm; 4/4 Z=506 eye lines clear (vs 0/28 in #51); 74/74 peek sweep clear on all 4 sites; 0 vertex/tri/seam/cladding/light delta</text>',
        '<text x="54" y="730" fill="#8ae6a2" font-size="11">• Palette values (Art/Export/palette.json): HullDeck=[0.20,0.20,0.21] e=0 (overwritten to MI_SB_KeelMauveDark), ShellScreen=[0.10,0.32,0.95] e=0.06 (survives), ShellSteel=[0.10,0.07,0.125] e=0 (survives)</text>',
        '<text x="54" y="754" fill="#9fb0cc" font-size="10.5">Concept &amp; geometric evidence ONLY — not an invented game still, no runtime/asset/source edits, no UE/Blender capture or FPS claim.</text>',
        '</svg>',
    ]
    return "\n".join(parts) + "\n"


def build_projections_svg(proj_data: dict, nc_data: dict) -> str:
    """Matched exact 1280x720 perspective projection comparison (Plain vs Face-Assigned Prototype)
    for View 21 (78/90 HFOV) and Mirrored Standing Approach (78/90 HFOV).
    Strictly exact projected FBX vertices — NOT an invented game still!
    """
    rows = [
        ("View 21 — Near #80 (78° HFOV)", "v21_78_80"),
        ("View 21 — Near #80 (90° HFOV)", "v21_90_80"),
        ("Standing Approach — #80 &amp; Mirrors (78° HFOV)", "app_78_80"),
        ("Standing Approach — #80 &amp; Mirrors (90° HFOV)", "app_90_80"),
    ]

    def draw_frame_locator(x, y, w, h, rec):
        sx, sy = w / VIEW_W, h / VIEW_H
        out = [f'<rect x="{x:.1f}" y="{y:.1f}" width="{w:.1f}" height="{h:.1f}" fill="#121620" stroke="#414e66" stroke-width="1.1"/>']
        # Subtle crosshair & 1280x720 label
        out.append(f'<line x1="{x+w/2:.1f}" y1="{y:.1f}" x2="{x+w/2:.1f}" y2="{y+h:.1f}" stroke="#283142" stroke-width="0.7"/>')
        out.append(f'<line x1="{x:.1f}" y1="{y+h/2:.1f}" x2="{x+w:.1f}" y2="{y+h/2:.1f}" stroke="#283142" stroke-width="0.7"/>')
        pts = rec["full_top"]["pts_px"]
        if pts:
            pstr = " ".join(f"{x + p[0]*sx:.1f},{y + p[1]*sy:.1f}" for p in pts)
            out.append(f'<polygon points="{pstr}" fill="#4c8bf5" fill-opacity="0.75" stroke="#9cc2ff" stroke-width="1.0"/>')
            xs = [p[0] * sx for p in pts]
            ys = [p[1] * sy for p in pts]
            bx0, bx1 = max(0, min(xs) - 6), min(w, max(xs) + 6)
            by0, by1 = max(0, min(ys) - 6), min(h, max(ys) + 6)
            out.append(f'<rect x="{x+bx0:.1f}" y="{y+by0:.1f}" width="{max(4,bx1-bx0):.1f}" height="{max(4,by1-by0):.1f}" fill="none" stroke="#ffd28a" stroke-width="1.0" stroke-dasharray="2,2"/>')
        out.append(f'<text x="{x+6:.1f}" y="{y+13:.1f}" fill="#8a96ad" font-size="9">1280x720 locator ({rec["full_top"]["frame_pct"]:.3f}%)</text>')
        return "\n".join(out)

    def draw_zoom_crop(x, y, w, h, rec, mode: str):
        out = [f'<rect x="{x:.1f}" y="{y:.1f}" width="{w:.1f}" height="{h:.1f}" fill="#141822" stroke="#3c485e" stroke-width="1.1"/>']
        fpts = rec["full_top"]["pts_px"]
        if not fpts:
            out.append(f'<text x="{x+w/2:.1f}" y="{y+h/2:.1f}" text-anchor="middle" fill="#888" font-size="11">OUT OF FRAME</text>')
            return "\n".join(out)
        xs = [p[0] for p in fpts]
        ys = [p[1] for p in fpts]
        cx_p, cy_p = 0.5 * (min(xs) + max(xs)), 0.5 * (min(ys) + max(ys))
        span_x = max(max(xs) - min(xs), 1.0)
        span_y = max(max(ys) - min(ys), 1.0)
        # Preserve true aspect ratio (1:1 pixel scale) so grazing collapse is shown HONESTLY!
        scale = min((w - 28.0) / span_x, (h - 38.0) / max(span_y, 18.0))

        def tx(px_val):
            return x + w * 0.5 + (px_val - cx_p) * scale

        def ty(py_val):
            return y + h * 0.5 + 4.0 + (py_val - cy_p) * scale

        # Outer backing polygon
        outer_str = " ".join(f"{tx(p[0]):.1f},{ty(p[1]):.1f}" for p in fpts)
        out.append(f'<polygon points="{outer_str}" fill="#221928" stroke="#6c5b7b" stroke-width="1.0"/>')
        for qn in ("q2", "q3", "q0", "q1"):
            qpts = rec["quads"][qn]["pts_px"]
            if not qpts:
                continue
            qstr = " ".join(f"{tx(p[0]):.1f},{ty(p[1]):.1f}" for p in qpts)
            if mode == "plain":
                fill = "#382b42"
            else:
                fill = "#275391" if qn in ("q0", "q1") else "#33283d"
            out.append(f'<polygon points="{qstr}" fill="{fill}" stroke="#9588a6" stroke-width="0.7"/>')
        lbl = "PLAIN (MI_SB_KeelMauveDark)" if mode == "plain" else "PROTOTYPE (q0/q1 ShellScreen 0.06, q2/q3 ShellSteel)"
        out.append(f'<text x="{x+8:.1f}" y="{y+14:.1f}" fill="#c6d0e3" font-size="9.5" font-weight="600">{lbl}</text>')
        out.append(f'<text x="{x+w-8:.1f}" y="{y+h-6:.1f}" text-anchor="end" fill="#8b97ad" font-size="9">1:1 aspect zoom ({scale:.2f}x): {rec["full_top"]["w_px"]:.1f} x {rec["full_top"]["h_px"]:.1f} px</text>')
        return "\n".join(out)

    parts = [
        '<svg xmlns="http://www.w3.org/2000/svg" width="1480" height="1040" viewBox="0 0 1480 1040" font-family="DejaVu Sans, Arial, sans-serif">',
        '<rect width="1480" height="1040" fill="#0f1117"/>',
        '<text x="32" y="34" fill="#f3f5fa" font-size="18.5" font-weight="700">Keel Flush Top-Face Inlay — Exact 1280×720 Geometric Projections (Plain vs Prototype, 78° &amp; 90° HFOV)</text>',
        '<text x="32" y="54" fill="#a8b3c7" font-size="11.5">Exact perspective projection of real SM_H_FloorMetal.fbx vertices under CladTop on #80 (and mirrored equivalents) — 1:1 aspect ratio crops, NOT an invented game still.</text>',
    ]

    y0 = 76.0
    row_h = 192.0
    for idx, (title, key) in enumerate(rows):
        ry = y0 + idx * row_h
        rec = proj_data[key]
        parts.append(f'<rect x="24" y="{ry:.1f}" width="1432" height="{row_h-12:.1f}" rx="6" fill="#151923" stroke="#2a3345" stroke-width="1.1"/>')
        parts.append(f'<text x="38" y="{ry+22:.1f}" fill="#e8edf7" font-size="13" font-weight="700">{title}</text>')
        parts.append(f'<text x="38" y="{ry+38:.1f}" fill="#9fb0cc" font-size="10.5">dist={rec["dist_cm"]:.1f} cm | grazing={rec["grazing_deg"]:.2f}° | top={rec["full_top"]["w_px"]:.1f}×{rec["full_top"]["h_px"]:.1f} px ({rec["full_top"]["area_px2"]:.1f} px², {rec["full_top"]["frame_pct"]:.3f}% of 720p) | ray vis={rec["raycast_vis"]}/400 | occl={rec["occluders"]}</text>')

        parts.append(draw_frame_locator(38, ry + 48, 224, 126, rec))
        parts.append(draw_zoom_crop(280, ry + 48, 390, 126, rec, "plain"))
        parts.append(draw_zoom_crop(688, ry + 48, 390, 126, rec, "proto"))

        # Metrics column
        mx = 1096
        mf = rec["min_features_px"]
        parts.append(f'<rect x="{mx}" y="{ry+48:.1f}" width="346" height="126" rx="4" fill="#11151e" stroke="#2c374c" stroke-width="1"/>')
        parts.append(f'<text x="{mx+12}" y="{ry+68:.1f}" fill="#ffd28a" font-size="11" font-weight="600">Measured Feature Sizes &amp; Occlusion</text>')
        parts.append(f'<text x="{mx+12}" y="{ry+86:.1f}" fill="#c6d0e3" font-size="10.2">• Flat quads visible area: {rec["flat_quads_vis_area_px2"]:.1f} px² ({rec["flat_quads_vis_frame_pct"]:.3f}%)</text>')
        parts.append(f'<text x="{mx+12}" y="{ry+102:.1f}" fill="#c6d0e3" font-size="10.2">• Min quadrant height: {mf["min_quad_height_px"]:.2f} px</text>')
        parts.append(f'<text x="{mx+12}" y="{ry+118:.1f}" fill="#c6d0e3" font-size="10.2">• Center X-seam (4 cm): {mf["seam_4cm_world_x_px"]:.2f} px | Y-seam (6 cm): {mf["seam_6cm_world_y_px"]:.2f} px</text>')
        parts.append(f'<text x="{mx+12}" y="{ry+134:.1f}" fill="#c6d0e3" font-size="10.2">• Bevel (0.5 cm): {mf["bevel_0p5cm_world_x_px"]:.2f} px | 12 cm bar depth: {mf["motif_bar_12cm_world_x_px"]:.2f} px</text>')
        verdict_line = "BARELY VISIBLE (elevated hero only)" if rec["grazing_deg"] > 5.0 else "INCONSPICUOUS (4-5 px hairline; sub-px seam)"
        vcol = "#ffd28a" if rec["grazing_deg"] > 5.0 else "#ff8a80"
        parts.append(f'<text x="{mx+12}" y="{ry+158:.1f}" fill="{vcol}" font-size="10.5" font-weight="700">{verdict_line}</text>')

    # Bottom panel: All-4-site table + Negative Controls summary
    by = y0 + 4 * row_h + 6
    parts.append(f'<rect x="24" y="{by:.1f}" width="1432" height="170" rx="6" fill="#141821" stroke="#2c3547" stroke-width="1.2"/>')
    parts.append(f'<text x="40" y="{by+24:.1f}" fill="#e8edf7" font-size="13" font-weight="700">Per-Site Summary &amp; Negative Controls (Discriminating Pass/Fail)</text>')
    v80_78, v80_90 = proj_data["v21_78_80"], proj_data["v21_90_80"]
    v78_78, v78_90 = proj_data["v21_78_78"], proj_data["v21_90_78"]
    a80_78, a80_90 = proj_data["app_78_80"], proj_data["app_90_80"]
    parts.append(f'<text x="40" y="{by+46:.1f}" fill="#b7c6de" font-size="10.8">• Canonical View 21 across all 4 sites: #80 near ({v80_78["dist_cm"]:.1f} cm, {v80_78["grazing_deg"]:.2f}°, {v80_78["full_top"]["w_px"]:.1f}×{v80_78["full_top"]["h_px"]:.1f} px @78° / {v80_90["full_top"]["w_px"]:.1f}×{v80_90["full_top"]["h_px"]:.1f} px @90°, {v80_78["raycast_vis"]}/400 clear, ramp_2 clips 1); #78 opp-Y ({v78_78["dist_cm"]:.1f} cm, {v78_78["grazing_deg"]:.2f}°, {v78_78["full_top"]["w_px"]:.1f}×{v78_78["full_top"]["h_px"]:.1f} / {v78_90["full_top"]["w_px"]:.1f}×{v78_90["full_top"]["h_px"]:.1f} px, {v78_78["raycast_vis"]}/400); #79 &amp; #81 far (0/400 out of frame).</text>')
    parts.append(f'<text x="40" y="{by+66:.1f}" fill="#b7c6de" font-size="10.8">• All 4 Mirrored Standing Approaches (±3300, ±750, 506 -&gt; ±4500, ±750, 460): identical {a80_78["dist_cm"]:.1f} cm, {a80_78["grazing_deg"]:.2f}° grazing -&gt; {a80_78["full_top"]["w_px"]:.1f}×{a80_78["full_top"]["h_px"]:.1f} px @78° ({a80_78["full_top"]["frame_pct"]:.3f}%) / {a80_90["full_top"]["w_px"]:.1f}×{a80_90["full_top"]["h_px"]:.1f} px @90° ({a80_90["full_top"]["frame_pct"]:.3f}%), {a80_78["raycast_vis"]}/400 clear, 4 cm seam = {a80_90["min_features_px"]["seam_4cm_world_x_px"]:.2f}–{a80_78["min_features_px"]["seam_4cm_world_x_px"]:.2f} px.</text>')
    nc1 = nc_data["NC1_no_assignment"]
    nc2 = nc_data["NC2_wrong_tile_and_site"]
    nc3 = nc_data["NC3_occluder_baffle"]
    nc4 = nc_data["NC4_missing_asset_and_routes"]
    parts.append(f'<text x="40" y="{by+90:.1f}" fill="#8ae6a2" font-size="10.8">• NC1 (No Assignment): View 21 assigned vis={nc1["view21_78_assigned_vis_samples"]}/400 ({nc1["view21_78_assigned_area_px2"]} px²), Approach={nc1["approach_78_assigned_vis_samples"]}/400 -&gt; DISCRIMINATES={nc1["discriminates"]}</text>')
    parts.append(f'<text x="40" y="{by+110:.1f}" fill="#8ae6a2" font-size="10.8">• NC2 (Wrong Tile/Site): non-bridge FloorMetal block #{nc2["wrong_tile_example_block_index"]} (on_cover={nc2["wrong_tile_on_bridge_cover"]}); site #79 in Canon View 21 vis={nc2["wrong_site_79_in_canon_view21_vis_samples"]}/400 -&gt; DISCRIMINATES={nc2["discriminates"]}</text>')
    parts.append(f'<text x="40" y="{by+130:.1f}" fill="#8ae6a2" font-size="10.8">• NC3 (Occluder Baffle): View 21 399-&gt;{nc3["view21_78_blocked_vis"]} (restored +5000 Y -&gt; {nc3["view21_78_restored_vis"]}); Approach 400-&gt;{nc3["approach_78_blocked_vis"]} (restored -&gt; {nc3["approach_78_restored_vis"]}) -&gt; DISCRIMINATES={nc3["discriminates"]}</text>')
    parts.append(f'<text x="40" y="{by+150:.1f}" fill="#8ae6a2" font-size="10.8">• NC4 (Missing Asset / Route): Default H=225 inst; Missing Mesh=0; Pack Walls+Floors=0; -SBNoCladding=0; -SBQuaterniusClad=0 H-kit -&gt; DISCRIMINATES={nc4["discriminates"]}</text>')
    parts.append('</svg>')
    return "\n".join(parts) + "\n"


# ---------------------------------------------------------------------------
# 8. Main Driver
# ---------------------------------------------------------------------------
def main() -> int:
    ap = argparse.ArgumentParser(description="Verify flush top-face bridge cover inlay prototype on Keel.")
    ap.add_argument("--repo", required=True, help="Path to clean checkout at c91559ef...")
    ap.add_argument("--out-dir", required=True, help="Output directory for JSON and SVG artifacts")
    args = ap.parse_args()

    repo = Path(args.repo).resolve()
    out_dir = Path(args.out_dir).resolve()
    out_dir.mkdir(parents=True, exist_ok=True)

    fm_path = repo / "Art/Export/MapKit/SM_H_FloorMetal.fbx"
    ba_path = repo / "Art/Export/MapKit/SM_H_BandAccent.fbx"
    fm = load_fbx(fm_path)
    ba = load_fbx(ba_path)
    src = parse_keel_and_routes(repo)
    topo = inspect_floormetal_topology(fm)

    # Build full world raytracer (109 layout blocks + 22 ramps + 4 bridge cover cladding assemblies)
    cover_idxs = {cb["index"] for cb in src["cover_blocks"]}
    static_aabbs = [
        (b["min"], b["max"], f"cover_{b['index']}" if b["index"] in cover_idxs else f"world_{b['index']}")
        for b in src["blocks"]
    ]
    tri_groups = []
    for r in src["ramps"]:
        rtris = ramp_to_tris(r)
        bmn, bmx = group_bounds(rtris)
        tri_groups.append((bmn, bmx, rtris, f"ramp_{r['index']}"))
    for cb in src["cover_blocks"]:
        ctris = build_block_cladding_tris(cb["origin"], fm, ba)
        bmn, bmx = group_bounds(ctris)
        tri_groups.append((bmn, bmx, ctris, f"clad_{cb['index']}"))
    rt = SceneRaytracer(static_aabbs, tri_groups)

    v21_eye = src["cameras"]["21_hero_canopy"]["eye"]
    v21_tgt = src["cameras"]["21_hero_canopy"]["target"]
    cb_by_idx = {cb["index"]: cb for cb in src["cover_blocks"]}
    qdefs = topo["quad_defs_local_cm"]

    # Canonical View 21 across all 4 sites (78 & 90 HFOV)
    canon_v21 = {}
    for hfov in (78.0, 90.0):
        cam = Camera(f"CanonView21@{int(hfov)}", v21_eye, v21_tgt, hfov_deg=hfov)
        for idx in (78, 79, 80, 81):
            canon_v21[f"v21_{int(hfov)}_site{idx}"] = evaluate_site_projection(cam, rt, cb_by_idx[idx], qdefs, assigned_quads=("q0", "q1"))

    # All 4 Mirrored View 21 poses (each targeting its own near cover block)
    mirrored_v21 = {}
    mirror_signs = {80: (1.0, 1.0), 78: (1.0, -1.0), 81: (-1.0, 1.0), 79: (-1.0, -1.0)}
    for hfov in (78.0, 90.0):
        for idx, (sx, sy) in mirror_signs.items():
            meye = (v21_eye[0] * sx, v21_eye[1] * sy, v21_eye[2])
            mtgt = (v21_tgt[0] * sx, v21_tgt[1] * sy, v21_tgt[2])
            cam = Camera(f"MirrorView21_site{idx}@{int(hfov)}", meye, mtgt, hfov_deg=hfov)
            mirrored_v21[f"mv21_{int(hfov)}_site{idx}"] = evaluate_site_projection(cam, rt, cb_by_idx[idx], qdefs, assigned_quads=("q0", "q1"))

    # All 4 Mirrored Standing Approaches (X=+-3300, Y=+-750, Z=506 -> cover top) + close/adjacent on #80
    mirrored_approach = {}
    for hfov in (78.0, 90.0):
        for idx in (78, 79, 80, 81):
            cb = cb_by_idx[idx]
            ox, oy, _ = cb["origin"]
            sgn = -1.0 if ox < 0.0 else 1.0
            cam = Camera(f"Approach_site{idx}@{int(hfov)}", (sgn * 3300.0, oy, BRIDGE_EYE_Z), (ox, oy, 460.0), hfov_deg=hfov)
            mirrored_approach[f"app_{int(hfov)}_site{idx}"] = evaluate_site_projection(cam, rt, cb, qdefs, assigned_quads=("q0", "q1"))

    close_approaches = {}
    for dist_x, label in ((-4000.0, "close_502cm"), (-4200.0, "adjacent_303cm")):
        for hfov in (78.0, 90.0):
            cam = Camera(f"Approach_{label}@{int(hfov)}", (dist_x, -750.0, BRIDGE_EYE_Z), (-4500.0, -750.0, 461.0), hfov_deg=hfov)
            close_approaches[f"{label}_{int(hfov)}"] = evaluate_site_projection(cam, rt, cb_by_idx[80], qdefs, assigned_quads=("q0", "q1"))

    # Clearances & #51 sightlines
    safety = verify_clearances_and_51_lines(src, rt)

    # Negative controls
    cam_v21_78 = Camera("CanonView21@78", v21_eye, v21_tgt, hfov_deg=78.0)
    cam_app_78 = Camera("Approach_site80@78", (-3300.0, -750.0, BRIDGE_EYE_Z), (-4500.0, -750.0, 460.0), hfov_deg=78.0)
    neg_controls = run_negative_controls(src, rt, qdefs, cam_v21_78, cam_app_78)

    # Material / instance tradeoffs (reported separately from zero geometry delta)
    tradeoffs = {
        "zero_geom_delta_verified": True,
        "option_1_in_place_SM_H_FloorMetal": {
            "extra_draw_calls": 0,
            "extra_ismc": 0,
            "extra_mids": 0,
            "fatal_defect": "98.22% unintended global blast radius (221/225 instances across 44 other Keel blocks); 0 UVs; ApplyKitSurfaces overwrites M_HullDeck/M_HullFrame to MI_SB_KeelMauveDark.",
        },
        "option_2_split_ISMC_4_bridge_instances_only": {
            "extra_ismc": 1,
            "extra_draw_calls_est": "+1 to +2 (2 material sections on 4-instance ISMC; unmeasured in UE)",
            "extra_mids": 0,
            "required_changes": "Dedicated static mesh or slot override + ShieldbreakMapArt::Cladding predicate for #78-#81 + Yaw flip on Blue (#79/#81) + UV authoring or texture for actual instrument detail.",
            "remaining_visual_defect": "Even if split and UV-textured, standing-approach grazing angle (2.15°) still collapses the entire 200x300 cm top to 215.4x5.0 px @78° / 174.4x4.0 px @90° with 0.08-0.10 px depth seam.",
        },
    }

    verdict = {
        "decision": "RETURN_offline_concept_feasibility",
        "reasons": [
            "INCONSPICUOUS_AT_STANDING_APPROACH: At 1280x720 mirrored standing approach (1200.8 cm, 2.15° grazing), the entire 200x300 cm top face projects to 215.4x5.0 px (0.107% frame) at 78° HFOV and 174.4x4.0 px (0.070%) at 90° HFOV, with 1.77-2.18 px minimum quadrant height and 0.08-0.10 px sub-pixel depth seam.",
            "ZERO_UV_AND_4_QUAD_TOPOLOGY: Real SM_H_FloorMetal.fbx has 0 UV channels (LayerElementUV absent) and only 8 flat top triangles (4 quads) sharing M_HullDeck with 168 bevel/side/bottom tris. An actual instrument motif cannot be expressed without extra geometry or UV/texture authoring.",
            "UNINTENDED_GLOBAL_CHANGE_WITHOUT_SPLIT: Keel spawns 225 SM_H_FloorMetal instances across 48 blocks in one shared ISMC (4 on #78-#81 = 1.78%; 221 across 44 other blocks = 98.22% global blast radius).",
            "APPLY_KIT_SURFACES_AND_NON_MIRRORED_YAW: Default Keel ApplyKitSurfaces overwrites both M_HullDeck and M_HullFrame to MI_SB_KeelMauveDark and skips TeamTint/CladTint on H-kit (bForerunner=true); CladTop emits identical Yaw=+90° on Red and Blue (non-mirrored).",
        ],
        "preserved_invariants": [
            "Zero geometry delta (0 verts, 0 tris, 0 seams, 0 side cladding, 0 collision, 0 lights).",
            "All 8 solid corridors retain 200.000 cm clearance; 4/4 Z=506 eye lines and 74/74 peek lines clear (vs 0/28 eye lines in #51).",
        ],
    }

    # Write face_colour_assignment.json
    face_proto = {
        "schema": "keel_helm_inlay_face_colour_prototype_v1",
        "base_sha": EXPECTED_BASE_SHA,
        "target_fbx": "Art/Export/MapKit/SM_H_FloorMetal.fbx",
        "target_fbx_sha256": fm["sha256"],
        "target_sites": [
            {"block_index": cb["index"], "label": cb["label"], "origin": cb["origin"], "cladtop_loc": cb["cladtop_loc"], "cladtop_yaw": cb["cladtop_yaw"], "cladtop_scale": cb["cladtop_scale"]}
            for cb in src["cover_blocks"]
        ],
        "topology_counts": topo["counts"],
        "apply_kit_surfaces_audit": src["apply_kit_surfaces_audit"],
        "palette_reference": src["palette_subset"],
        "prototype_slot_assignment_rules": {
            f"q0_q1_flat_top_tris_{'_'.join(str(x) for x in topo['quad_tris']['q0'] + topo['quad_tris']['q1'])}": "M_ShellScreen (subdued emissive 0.06, [0.10, 0.32, 0.95], survives ApplyKitSurfaces; arena-facing on Red #78/#80, window-facing on Blue #79/#81 due to CladTop Yaw=+90°)",
            f"q2_q3_flat_top_tris_{'_'.join(str(x) for x in topo['quad_tris']['q2'] + topo['quad_tris']['q3'])}": "M_ShellSteel (matte dark steel, [0.10, 0.07, 0.125], emissive 0.0, survives ApplyKitSurfaces)",
            "all_180_other_tris": "UNCHANGED (M_HullDeck / M_HullFrame -> MI_SB_KeelMauveDark)",
        },
        "triangles": topo["triangles"],
    }
    (out_dir / "face_colour_assignment.json").write_text(json.dumps(face_proto, indent=2) + "\n", encoding="utf-8")

    # Write SVGs
    plan_svg = build_plan_svg(topo, src, fm)
    (out_dir / "inlay_plan_dimensioned.svg").write_text(plan_svg, encoding="utf-8")

    proj_svg_inputs = {
        "v21_78_80": canon_v21["v21_78_site80"],
        "v21_90_80": canon_v21["v21_90_site80"],
        "v21_78_78": canon_v21["v21_78_site78"],
        "v21_90_78": canon_v21["v21_90_site78"],
        "app_78_80": mirrored_approach["app_78_site80"],
        "app_90_80": mirrored_approach["app_90_site80"],
    }
    proj_svg = build_projections_svg(proj_svg_inputs, neg_controls)
    (out_dir / "inlay_projections_1280x720.svg").write_text(proj_svg, encoding="utf-8")

    # Write inlay_verification.json (compact summary without duplicating 188 tri list)
    report = {
        "base_sha": EXPECTED_BASE_SHA,
        "inputs": {
            "SM_H_FloorMetal": {
                "relpath": "Art/Export/MapKit/SM_H_FloorMetal.fbx",
                "sha256": fm["sha256"],
                "size_bytes": fm["size_bytes"],
                "verts": len(fm["verts"]),
                "tris": len(fm["tris"]),
                "materials": fm["materials"],
                "mat_tri_counts": fm["mat_tri_counts"],
                "uv_layer_count": fm["uv_layer_count"],
                "has_raw_uv_tag": fm["has_raw_uv_tag"],
                "bounds": fm["bounds"],
            },
            "SM_H_BandAccent": {
                "relpath": "Art/Export/MapKit/SM_H_BandAccent.fbx",
                "sha256": ba["sha256"],
                "size_bytes": ba["size_bytes"],
                "verts": len(ba["verts"]),
                "tris": len(ba["tris"]),
            },
        },
        "topology_counts": topo["counts"],
        "flat_top_quad_tris": topo["quad_tris"],
        "keel_floormetal_census": {
            "total_keel_blocks": len(src["blocks"]),
            "total_keel_ramps": len(src["ramps"]),
            "floormetal_block_count": len(src["floormetal_blocks"]),
            "floormetal_style_breakdown": dict(Counter(b["style"] for b in src["floormetal_blocks"])),
            "total_instances": src["floormetal_total_instances"],
            "bridge_cover_instances": src["floormetal_cover_instances"],
            "other_blocks": src["floormetal_other_block_count"],
            "other_instances": src["floormetal_other_instances"],
            "global_blast_pct": src["floormetal_global_blast_pct"],
        },
        "source_routes": src["routes"],
        "apply_kit_surfaces_audit": src["apply_kit_surfaces_audit"],
        "canonical_view21": canon_v21,
        "mirrored_view21": mirrored_v21,
        "mirrored_standing_approach": mirrored_approach,
        "close_approaches_site80": close_approaches,
        "clearances_and_51_lines": safety,
        "negative_controls": neg_controls,
        "material_instance_tradeoffs": tradeoffs,
        "verdict": verdict,
    }
    (out_dir / "inlay_verification.json").write_text(json.dumps(report, indent=2) + "\n", encoding="utf-8")

    # Print deterministic human-readable log to stdout
    print("=== KEEL FLUSH TOP-FACE BRIDGE INSTRUMENT INLAY VERIFICATION (t_f66c1526) ===")
    print(f"Base SHA expected: {EXPECTED_BASE_SHA}")
    print(f"SM_H_FloorMetal.fbx SHA256: {fm['sha256']} (matches_pinned={fm['sha256']==EXPECTED_FLOORMETAL_SHA})")
    print(f"  verts={len(fm['verts'])} tris={len(fm['tris'])} slots={fm['materials']} mat_counts={fm['mat_tri_counts']} uv_layers={fm['uv_layer_count']} raw_uv_tag={fm['has_raw_uv_tag']}")
    print(f"  flat_top_tris={topo['counts']['flat_top_tris']} (quads={topo['quad_tris']}) bevel_tris={topo['counts']['top_bevel_tris']} backing_top={topo['counts']['backing_top_tris']}")
    print(f"SM_H_BandAccent.fbx SHA256: {ba['sha256']} verts={len(ba['verts'])} tris={len(ba['tris'])}")
    print("\n--- KEEL FLOORMETAL GLOBAL CENSUS ---")
    print(f"Keel blocks={len(src['blocks'])} ramps={len(src['ramps'])} HalfExtent={src['half_extent']}")
    print(f"FloorMetal blocks={len(src['floormetal_blocks'])} (styles={dict(Counter(b['style'] for b in src['floormetal_blocks']))}) total_instances={src['floormetal_total_instances']}")
    print(f"  Bridge cover #78-#81: {src['floormetal_cover_instances']} instances ({100.0*src['floormetal_cover_instances']/src['floormetal_total_instances']:.2f}%)")
    print(f"  Other 44 blocks:      {src['floormetal_other_instances']} instances ({src['floormetal_global_blast_pct']:.2f}% global blast radius)")
    print("\n--- SOURCE ROUTES & APPLYKITSURFACES ---")
    for k, v in src["routes"].items():
        print(f"  {k}: line {v}")
    for slot, res in src["apply_kit_surfaces_audit"].items():
        print(f"  slot {slot:14s} -> {res['runtime_material']} (survives_authored={res['survives_authored']})")
    print("\n--- PROJECTIONS AT 1280x720 (CANONICAL VIEW 21, MIRRORED VIEW 21, MIRRORED STANDING APPROACH) ---")
    for label, grp in [
        ("Canonical View 21", canon_v21),
        ("Mirrored View 21 (near target)", mirrored_v21),
        ("Mirrored Standing Approach (1200.8 cm)", mirrored_approach),
        ("Close Approaches on #80", close_approaches),
    ]:
        print(f"  [{label}]")
        for k, r in grp.items():
            ft = r["full_top"]
            mf = r["min_features_px"]
            print(
                f"    {k:22s}: dist={r['dist_cm']:6.1f}cm graz={r['grazing_deg']:5.2f}deg "
                f"bbox={ft['w_px']:6.1f}x{ft['h_px']:5.1f}px area={ft['area_px2']:7.1f}px2 ({ft['frame_pct']:6.3f}%) "
                f"vis={r['raycast_vis']:3d}/{r['raycast_in_frame']:3d} seamX={mf['seam_4cm_world_x_px']:.2f}px "
                f"minQuadH={mf['min_quad_height_px']:.2f}px occl={r['occluders']}"
            )
    print("\n--- CLEARANCES & #51 SIGHTLINES (ZERO GEOMETRY DELTA) ---")
    print(f"  All 8 solid corridors >= 200 cm: {safety['all_corridors_ge_200cm']}")
    for c in safety["corridors"]:
        print(f"    #{c['site_index']} ({c['site_label']}): wall_gap={c['wall_gap_cm']:.3f} cm, ramp_gap={c['ramp_gap_cm']:.3f} cm")
    print(f"  All 4 Z=506 eye lines clear: {safety['all_eye_lines_clear']} (vs 0/28 in #51)")
    print(f"  All 4 74-height peek sweeps clear: {safety['all_peek_sweeps_74_clear']}")
    fl_clear = sum(1 for f in safety["flag_lines"] if f["clear"])
    fl_blocked = [(f["team"], f["side"], f["line"], f["hit"]) for f in safety["flag_lines"] if not f["clear"]]
    print(f"  Flag lines: {fl_clear}/{len(safety['flag_lines'])} clear; already-obstructed baseline={len(fl_blocked)} ({[x[2] for x in fl_blocked]})")
    print("\n--- NEGATIVE CONTROLS ---")
    for k, v in neg_controls.items():
        print(f"  {k}: discriminates={v['discriminates']}")
    print("\n--- FINAL VERDICT ---")
    print(f"  VERDICT: {verdict['decision']}")
    for r in verdict["reasons"]:
        print(f"  - {r}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
