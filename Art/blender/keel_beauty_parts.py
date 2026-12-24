"""Keel beauty pass (2026-12-23): the sculpted replacements for Keel's last plain boxes.

The bridge helm console, the 11.5 m deck columns, the Cradle's hung pod, low cover and the wall panels were still boxes
with trim laid on them. These are built the other way round: a dark recessed core just outside the gameplay block, with
thick armour shells standing off it, so the gaps between shells are real depth that catches light and shadow.

One language for all of them:
  AlienHull   cast graphite hull (scanned surface in game): the big calm masses
  AlienDark   recesses and cores
  ShellPlate  purple armour: accents only, never a whole object
  ShellSteel  frames, ribs, clamps
  ShellLamp   warm-white strips, always housed in a slot; ShellGlowBlue only as thin edge lines
  ShellGlass / ShellHolo   displays: dark glass carrying thin glyph geometry, never a blank glowing slab

Library only: build_keel_depth.py (console), build_keel_columns.py (column, plinths, pod) and build_keel_alien.py
(wall panels) call these, so asset names, pivots, reports and import scripts are unchanged. Visual only.
Units: 1 = 1 cm.
"""
import math
import os
import random
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import bpy  # noqa: E402,F401
import bmesh  # noqa: E402
from mathutils import Vector  # noqa: E402

import sb_kit  # noqa: E402
import build_keel_shell_kit as kit  # noqa: E402

BEAUTY_PALETTE = {
    "ShellLamp": ((1.00, 0.86, 0.68), 0.0, 0.3, 1.8),
    "ShellGlass": ((0.006, 0.010, 0.018), 0.0, 0.08, 0.0),   # display glass: near black, mirror smooth
    "ShellHolo": ((0.22, 0.62, 1.00), 0.0, 0.3, 0.8),        # thin display glyphs and hologram lines
}
sb_kit.PALETTE.update(BEAUTY_PALETTE)
# Slots owned by build_keel_columns.py; only named here so every caller can use them.
sb_kit.PALETTE.setdefault("AlienHull", ((0.08, 0.03, 0.14), 0.85, 0.22, 0.0))
sb_kit.PALETTE.setdefault("AlienDark", ((0.03, 0.02, 0.04), 0.6, 0.3, 0.0))


# ---- Helpers --------------------------------------------------------------------------------------------------------
class Face:
    """A flat working plane: u and v in the plane, w out of it, from origin o."""

    def __init__(self, o, u, w, v=(0, 0, 1)):
        self.o, self.u, self.v, self.w = Vector(o), Vector(u).normalized(), Vector(v).normalized(), Vector(w).normalized()

    def at(self, s, t, d=0.0):
        return self.o + self.u * s + self.v * t + self.w * d


def cut(s0, s1, t0, t1, c, corners=(1, 1, 1, 1)):
    return kit.chamfer_rect(s0, s1, t0, t1, c, corners)


def slab(f, outline, d0, d1, mat, bevel=1.5, name="slab"):
    """Outline (s, t) on face f, extruded from d0 to d1 out of it."""
    return kit.loft(name, [[f.at(s, t, d0) for s, t in outline], [f.at(s, t, d1) for s, t in outline]], mat, bevel=bevel)


def frame(f, outer, inner, d0, d1, mat, bevel=1.5, lip=0.0):
    """A raised ring between two outlines of equal length; its inner reveal slopes back by lip."""
    bm = bmesh.new()

    def ring(loop, d):
        return [bm.verts.new(f.at(s, t, d)) for s, t in loop]
    cx = sum(p[0] for p in inner) / len(inner)
    cy = sum(p[1] for p in inner) / len(inner)
    deep = [(s + math.copysign(min(lip, abs(cx - s)), cx - s), t + math.copysign(min(lip, abs(cy - t)), cy - t)) for s, t in inner]
    o0, o1, i1, i0 = ring(outer, d0), ring(outer, d1), ring(inner, d1), ring(deep, d0)
    n = len(outer)
    for k in range(n):
        j = (k + 1) % n
        bm.faces.new((o0[k], o0[j], o1[j], o1[k]))
        bm.faces.new((o1[k], o1[j], i1[j], i1[k]))
        bm.faces.new((i1[k], i1[j], i0[j], i0[k]))
        bm.faces.new((i0[k], i0[j], o0[j], o0[k]))
    return kit._obj("frame", bm, mat, bevel, segments=1)


def ring8(hw, hd, c, z):
    return [Vector((x, y, z)) for x, y in ((hw, -hd + c), (hw, hd - c), (hw - c, hd), (-hw + c, hd), (-hw, hd - c), (-hw, -hd + c), (-hw + c, -hd), (hw - c, -hd))]


def sweep(path, w, h, mat, side, bevel=0.0, name="sweep"):
    """A rectangular member along a polyline, w along side, h square to both."""
    sections = []
    side = Vector(side)
    path = [Vector(p) for p in path]
    last = None
    for i, p in enumerate(path):
        t = (path[min(i + 1, len(path) - 1)] - path[max(i - 1, 0)]).normalized()
        up = t.cross(side).normalized()
        if last is not None and up.dot(last) < 0:
            up = -up
        last = up
        sections.append([p - side * w / 2 - up * h / 2, p + side * w / 2 - up * h / 2, p + side * w / 2 + up * h / 2, p - side * w / 2 + up * h / 2])
    return kit.loft(name, sections, mat, bevel=bevel)


def wire(p0, p1, r, mat, name="wire"):
    """A thin three-sided line between two points: hologram and glyph strokes."""
    p0, p1 = Vector(p0), Vector(p1)
    t = (p1 - p0).normalized()
    a = t.cross(Vector((0, 0, 1)) if abs(t.z) < 0.9 else Vector((1, 0, 0))).normalized()
    b = t.cross(a)
    tri = [a * r * math.cos(k * math.tau / 3) + b * r * math.sin(k * math.tau / 3) for k in range(3)]
    return kit.loft(name, [[p + q for q in tri] for p in (p0, p1)], mat, bevel=0.0)


def tube(path, r, mat, n=10):
    sections = []
    path = [Vector(p) for p in path]
    ref = None
    for i, p in enumerate(path):
        t = (path[min(i + 1, len(path) - 1)] - path[max(i - 1, 0)]).normalized()
        a = (t.cross(Vector((1, 0, 0))) if ref is None else ref - t * ref.dot(t)).normalized()
        ref = a
        b = t.cross(a)
        sections.append([p + a * r * math.cos(k * math.tau / n) + b * r * math.sin(k * math.tau / n) for k in range(n)])
    return kit.loft("tube", sections, mat, bevel=0.0, smooth=True)


# ---- Bridge helm ----------------------------------------------------------------------------------------------------
def _glyphs(f, s0, s1, t0, t1, rng, d=0.35):
    """Readable display furniture on glass: a header rule, data bars, a trace and a dot matrix. Thin strokes only."""
    parts = []
    w, h = s1 - s0, t1 - t0

    def bar(a0, a1, b0, b1, mat="ShellHolo"):
        parts.append(slab(f, [(a0, b0), (a1, b0), (a1, b1), (a0, b1)], d, d + 0.25, mat, bevel=0.0, name="glyph"))
    bar(s0, s1, t1 - 1.0, t1)
    bar(s0, s0 + w * 0.3, t1 - 4.2, t1 - 2.4)
    rows = max(3, int(h * 0.42 / 4.0))
    for k in range(rows):
        t = t1 - 9.0 - k * 4.0
        bar(s0, s0 + w * rng.uniform(0.18, 0.42), t, t + 1.3)
        if rng.random() < 0.35:
            bar(s0 + w * 0.46, s0 + w * 0.5, t, t + 1.3, "ShellGlowAmber")
    n = 9
    pts = [(s0 + w * 0.56 + w * 0.44 * i / n, t1 - 9.0 - h * 0.36 * rng.uniform(0.0, 1.0)) for i in range(n + 1)]
    for a, b in zip(pts, pts[1:]):
        parts.append(wire(f.at(a[0], a[1], d + 0.3), f.at(b[0], b[1], d + 0.3), 0.35, "ShellHolo"))
    cols, rws = max(4, int(w / 6.0)), max(2, int(h * 0.3 / 6.0))
    for i in range(cols):
        for j in range(rws):
            if rng.random() < 0.55:
                s, t = s0 + i * w / cols, t0 + j * 6.0
                bar(s, s + 2.2, t, t + 2.2)
    return parts


def _holo_ship(cx, cz):
    """The ship itself as a line hologram over the helm, bow along +Y: hull stations, keel lines, a tower, engines."""
    stations = [(-84, 7, 8, 0), (-70, 17, 11, 0), (-40, 21, 12, 0), (0, 17, 10, 0), (36, 13, 8, -1), (66, 7, 5, -2), (90, 1.5, 1.2, -3)]
    parts = []
    loops = []
    for y, hw, hz, dz in stations:
        c = cz + dz
        loops.append([Vector((cx + hw, y, c)), Vector((cx + hw * .55, y, c + hz)), Vector((cx - hw * .55, y, c + hz)), Vector((cx - hw, y, c)),
                      Vector((cx - hw * .5, y, c - hz)), Vector((cx + hw * .5, y, c - hz))])
    for loop in loops:
        for a, b in zip(loop, loop[1:] + loop[:1]):
            parts.append(wire(a, b, 0.32, "ShellHolo"))
    for la, lb in zip(loops, loops[1:]):
        for a, b in zip(la, lb):
            parts.append(wire(a, b, 0.32, "ShellHolo"))
    tower = [Vector((cx + x, y, cz + z)) for x, y, z in ((6, -56, 12), (-6, -56, 12), (-6, -30, 12), (6, -30, 12), (3, -52, 24), (-3, -52, 24), (-3, -40, 24), (3, -40, 24))]
    for a, b in ((0, 1), (1, 2), (2, 3), (3, 0), (4, 5), (5, 6), (6, 7), (7, 4), (0, 4), (1, 5), (2, 6), (3, 7)):
        parts.append(wire(tower[a], tower[b], 0.3, "ShellHolo"))
    # You are here: one amber marker on the bridge.
    parts.append(sb_kit.box("marker", (cx, -46, cz + 29), (2.4, 2.4, 2.4), "ShellGlowAmber", bevel=0.0))
    return parts


def bridge_console():
    """The helm. Encloses the 200 x 300 x 110 block: a recessed toe kick, armoured flanks with a lit slot under the desk, a
    desk rising from 112 at the crew side (-X) to 126 at the window side (+X), three glass displays in raised bezels, a
    projector cowl along the window side and the ship floating over it as a line hologram."""
    sb_kit.reset_scene()
    rng = random.Random(11)
    parts = []
    parts.append(kit.loft("toe", [ring8(102, 152, 4, 0), ring8(102, 152, 4, 104)], "AlienDark"))
    parts.append(kit.soft(kit.loft("foot", [ring8(116, 166, 22, 0), ring8(116, 166, 22, 7), ring8(107, 157, 14, 13)], "ShellSteel"), levels=1, bevel=1.2))
    faces = {"crew": (Face((-102, 0, 0), (0, 1, 0), (-1, 0, 0)), 150.0), "window": (Face((102, 0, 0), (0, 1, 0), (1, 0, 0)), 150.0),
             "left": (Face((0, -152, 0), (1, 0, 0), (0, -1, 0)), 100.0), "right": (Face((0, 152, 0), (1, 0, 0), (0, 1, 0)), 100.0)}
    for key, (f, half) in faces.items():
        n = 3 if half > 120 else 2
        w = 2 * half / n
        for k in range(n):
            a, b = -half + k * w + 3, -half + (k + 1) * w - 3
            centre = n == 3 and k == 1
            outer, inner = cut(a, b, 19, 90, 14), cut(a + 15, b - 15, 33, 78, 9)
            parts.append(kit.soft(frame(f, outer, inner, 1, 10, "AlienHull", bevel=1.4, lip=3), levels=1))
            parts.append(slab(f, inner, 0.5, 3.0, "ShellPlate" if centre else "AlienDark", bevel=0.0))
            if centre:
                parts.append(slab(f, cut(a + 28, b - 28, 44, 67, 6), 2.5, 5.0, "ShellPlate", bevel=1.0))
            else:
                for j in range(5):
                    parts.append(slab(f, [(a + 19, 38 + j * 7.6), (b - 19, 38 + j * 7.6), (b - 19, 41 + j * 7.6), (a + 19, 41 + j * 7.6)], 2.0, 7.0, "ShellSteel", bevel=0.5))
        # The lit slot under the desk's overhang: warm, housed, washing the flank below it.
        parts.append(slab(f, [(-half + 12, 96), (half - 12, 96), (half - 12, 99), (-half + 12, 99)], 0.5, 3.0, "ShellLamp", bevel=0.0))
    slope = math.atan2(14.0, 236.0)

    def tilt(z_low, z_high, hw, hd, c, z=None):
        out = []
        for p in ring8(hw, hd, c, 0.0):
            out.append(Vector((p.x, p.y, z_low + (z_high - z_low) * (p.x + 118.0) / 236.0)))
        return out
    parts.append(kit.soft(kit.loft("desk", [ring8(108, 158, 18, 101), tilt(105, 113, 119, 169, 28), tilt(110, 124, 119, 169, 28), tilt(112, 126, 113, 163, 26)],
                                   "AlienHull"), levels=2, bevel=1.6))
    desk = Face((0, 0, 119.0), (0, 1, 0), (-math.sin(slope), 0, math.cos(slope)), v=(math.cos(slope), 0, math.sin(slope)))
    for s0, s1, t0, t1 in ((-151, -62, -92, 34), (-56, 56, -100, 34), (62, 151, -92, 34)):
        parts.append(kit.soft(frame(desk, cut(s0, s1, t0, t1, 12), cut(s0 + 6, s1 - 6, t0 + 6, t1 - 6, 8), -1.0, 3.2, "ShellSteel", bevel=0.8, lip=1.5), levels=1))
        parts.append(slab(desk, cut(s0 + 5, s1 - 5, t0 + 5, t1 - 5, 8), -0.5, 1.0, "ShellGlass", bevel=0.0))
        parts += _glyphs(desk, s0 + 15, s1 - 15, t0 + 15, t1 - 15, rng, d=1.0)
    # Projector cowl along the window side, with its emitter slot.
    cowl = [(44, 118), (56, 134), (92, 139), (110, 126), (110, 116), (44, 114)]
    parts.append(kit.soft(kit.loft("cowl", [[Vector((x, y, z if abs(y) < 120 else min(z, 124))) for x, z in cowl] for y in (-140, -118, 118, 140)], "ShellSteel"), levels=1, bevel=1.6))
    parts.append(kit.box("slot", (74, 0, 137.2), (14, 190, 2.4), "AlienDark", bevel=0.4))
    parts.append(kit.box("emitter", (74, 0, 138.4), (3.0, 180, 0.8), "ShellHolo", bevel=0.0))
    for y in (-84, 84):
        parts.append(wire((74, y, 138.5), (74, y * 0.9, 160), 0.25, "ShellHolo"))
    parts += _holo_ship(74.0, 174.0)
    # Grab rails on both ends.
    for sy in (-1, 1):
        y = sy * 178
        parts.append(tube([(-78, sy * 160, 104), (-78, y - sy * 5, 106), (-72, y, 108), (60, y, 114), (66, y - sy * 5, 113), (66, sy * 160, 111)], 2.3, "ShellSteel"))
    return parts


# ---- Deck columns ---------------------------------------------------------------------------------------------------
def deck_column(W, D, H):
    """A floor-to-ceiling pillar built like ship structure: dark core, four L-shaped corner armours in three stacked
    casts, framed service bays between them with a purple armour door or cooling louvres, a housed blue line in the
    recess, and a capital that braces out into the ceiling. The corner armour keeps outside the block's corners."""
    sb_kit.reset_scene()
    hw, hd = W / 2.0, D / 2.0
    parts = [kit.loft("core", [ring8(hw + 4, hd + 4, 6, 0), ring8(hw + 4, hd + 4, 6, H)], "AlienDark")]
    parts.append(kit.soft(kit.loft("foot", [ring8(hw + 44, hd + 44, 62, 0), ring8(hw + 44, hd + 44, 62, 18), ring8(hw + 34, hd + 34, 56, 34), ring8(hw + 14, hd + 14, 24, 74)],
                                   "ShellSteel"), levels=1, bevel=2.0))
    cap0 = H - 235.0
    leg = min(120.0, min(W, D) * 0.27)

    def corner(sx, sy, o, z):
        pts = [(hw + o, hd - leg), (hw + o, hd - 12), (hw - 12, hd + o), (hw - leg, hd + o), (hw - leg - 9, hd + 3), (hw + 3, hd + 3), (hw + 3, hd - leg - 9)]
        pts = pts if sx * sy > 0 else list(reversed(pts))
        return [Vector((sx * x, sy * y, z)) for x, y in pts]
    casts = [(66.0, 372.0, 34.0), (388.0, 0.5 * (388.0 + cap0) + 90.0, 29.0), (0.5 * (388.0 + cap0) + 106.0, cap0 + 8.0, 26.0)]
    for z0, z1, o in casts:
        for sx in (-1, 1):
            for sy in (-1, 1):
                parts.append(kit.soft(kit.loft("corner", [corner(sx, sy, o - 7, z0), corner(sx, sy, o, z0 + 16), corner(sx, sy, o, z1 - 16), corner(sx, sy, o - 7, z1)],
                                               "AlienHull"), levels=1, bevel=2.2))
    # A steel collar in each joint between casts.
    for (_, z1, _), (z2, _, _) in zip(casts, casts[1:]):
        parts.append(kit.loft("collar", [ring8(hw + 17, hd + 17, 26, z1 - 5), ring8(hw + 17, hd + 17, 26, z2 + 5)], "ShellSteel"))
    for f, span in ((Face((hw + 4, 0, 0), (0, 1, 0), (1, 0, 0)), hd), (Face((-hw - 4, 0, 0), (0, 1, 0), (-1, 0, 0)), hd),
                    (Face((0, hd + 4, 0), (1, 0, 0), (0, 1, 0)), hw), (Face((0, -hd - 4, 0), (1, 0, 0), (0, -1, 0)), hw)):
        a = span - leg - 14.0
        for k, (z0, z1, o) in enumerate(casts):
            lo, hi = z0 + 14, z1 - 14
            outer, inner = cut(-a, a, lo, hi, 20), cut(-a + 16, a - 16, lo + 18, hi - 18, 14)
            parts.append(kit.soft(frame(f, outer, inner, 0, 14, "ShellSteel", bevel=1.4, lip=5), levels=1))
            if k == 0:
                # Armour door: two purple leaves split by the recess and its line.
                for s in (-1, 1):
                    leaf = cut(min(s * 7, s * (a - 20)), max(s * 7, s * (a - 20)), lo + 24, hi - 24, 12)
                    parts.append(kit.soft(slab(f, leaf, 0, 9, "ShellPlate", bevel=1.8), levels=1))
                parts.append(slab(f, [(-1.6, lo + 34), (1.6, lo + 34), (1.6, hi - 34), (-1.6, hi - 34)], 0.5, 3.5, "ShellGlowBlue", bevel=0.0))
            elif k == 1:
                n = max(5, int((hi - lo - 60) / 26))
                for j in range(n):
                    t = lo + 32 + j * (hi - lo - 64) / n
                    parts.append(kit.loft("louvre", [[f.at(s, t, 1), f.at(s, t + 5, 1), f.at(s, t + 17, 11), f.at(s, t + 12, 12)] for s in (-a + 18, a - 18)], "AlienHull", bevel=0.6))
            else:
                parts.append(kit.soft(slab(f, cut(-a + 22, a - 22, lo + 26, hi - 26, 16), 0, 8, "AlienHull", bevel=1.8), levels=1))
    # Capital: the shaft gathers, then braces out into the ceiling.
    parts.append(kit.soft(kit.loft("capital", [ring8(hw + 14, hd + 14, 20, cap0), ring8(hw + 20, hd + 20, 30, cap0 + 40), ring8(hw + 46, hd + 46, 52, H - 74), ring8(hw + 78, hd + 78, 74, H - 12),
                                               ring8(hw + 78, hd + 78, 74, H)], "AlienHull"), levels=1, bevel=2.5))
    parts.append(kit.loft("capslot", [ring8(hw + 25, hd + 25, 34, cap0 + 15), ring8(hw + 25, hd + 25, 34, cap0 + 19)], "ShellLamp"))
    parts.append(kit.loft("caplip", [ring8(hw + 30, hd + 30, 38, cap0 + 20), ring8(hw + 30, hd + 30, 38, cap0 + 30)], "ShellSteel"))
    for sx, sy in ((1, 0), (-1, 0), (0, 1), (0, -1)):
        side = (0, 1, 0) if sx else (1, 0, 0)
        reach = lambda o, z: (sx * (hw + o), sy * (hd + o), z)  # noqa: E731
        parts.append(kit.soft(sweep([reach(26, cap0 + 24), reach(52, cap0 + 92), reach(108, H - 60), reach(168, H - 8)], 34, 20, "ShellSteel", side), levels=1, bevel=2.0))
    return parts


# ---- Low cover ------------------------------------------------------------------------------------------------------
def plinth(W, D, H):
    """Cover that reads as a ship's equipment case: a recessed toe kick, corner castings, framed flanks and a heavy lid
    whose walkable top stays at the block's height."""
    sb_kit.reset_scene()
    hw, hd = W / 2.0, D / 2.0
    parts = [kit.loft("core", [ring8(hw + 1.5, hd + 1.5, 2, 0), ring8(hw + 1.5, hd + 1.5, 2, H - 4)], "AlienDark")]
    lid = 20.0
    parts.append(kit.soft(kit.loft("lid", [ring8(hw + 8, hd + 8, 13, H - lid), ring8(hw + 12, hd + 12, 17, H - lid + 5), ring8(hw + 11, hd + 11, 16, H - 5), ring8(hw + 4, hd + 4, 14, H)],
                                   "AlienHull"), levels=1, bevel=1.2))
    parts.append(kit.loft("inlay", [ring8(hw - 16, hd - 16, 12, H - 1), ring8(hw - 16, hd - 16, 12, H + 0.6)], "ShellSteel"))
    for sx in (-1, 1):
        for sy in (-1, 1):
            leg = min(34.0, min(W, D) * 0.2)

            def foot(o, z):
                pts = [(hw + o, hd - leg), (hw + o, hd - 4), (hw - 4, hd + o), (hw - leg, hd + o), (hw - leg - 5, hd), (hw, hd), (hw, hd - leg - 5)]
                pts = pts if sx * sy > 0 else list(reversed(pts))
                return [Vector((sx * x, sy * y, z)) for x, y in pts]
            parts.append(kit.soft(kit.loft("post", [foot(13, 0), foot(13, 10), foot(9, 20), foot(9, H - lid + 1)], "ShellSteel"), levels=1, bevel=1.2))
    for f, span in ((Face((hw + 1.5, 0, 0), (0, 1, 0), (1, 0, 0)), hd), (Face((-hw - 1.5, 0, 0), (0, 1, 0), (-1, 0, 0)), hd),
                    (Face((0, hd + 1.5, 0), (1, 0, 0), (0, 1, 0)), hw), (Face((0, -hd - 1.5, 0), (1, 0, 0), (0, -1, 0)), hw)):
        a = span - min(34.0, min(W, D) * 0.2) - 8.0
        n = max(1, round(2 * a / 120.0))
        for k in range(n):
            s0, s1 = -a + 2 * a * k / n + 2, -a + 2 * a * (k + 1) / n - 2
            parts.append(kit.soft(slab(f, cut(s0, s1, 14, H - lid - 5, 9), 0, 6, "AlienHull", bevel=1.4), levels=1))
            if s1 - s0 > 44:
                parts.append(slab(f, cut(s0 + 13, s1 - 13, 32, H - lid - 22, 6), 5.5, 7.4, "ShellPlate" if k == n // 2 else "AlienDark", bevel=0.6))
    return parts


# ---- The Cradle's pod -----------------------------------------------------------------------------------------------
def alien_pod():
    """The hung pod (1400 x 800 x 250): eight structural hoops wrap flanks and belly, armour plates sit between them, a warm
    lamp line runs in the waist recess, and the belly, which the pit looks straight up at, carries two rows of housed
    lamps. Ends stay inside 12 cm of the block so the crane-arm ramps meet it cleanly. Pivot: block bottom centre."""
    sb_kit.reset_scene()
    hw, hd, H = 700.0, 400.0, 250.0
    parts = [kit.loft("core", [ring8(hw + 2, hd + 2, 3, -1.5), ring8(hw + 2, hd + 2, 3, H - 6)], "AlienDark")]
    # Rim round the walkable top.
    parts.append(kit.soft(kit.loft("rim", [ring8(hw + 6, hd + 12, 14, 226), ring8(hw + 9, hd + 20, 22, 232), ring8(hw + 8, hd + 18, 20, 245), ring8(hw + 3, hd + 8, 8, H)], "ShellSteel"), levels=1, bevel=1.5))
    bays = 7
    step = 2 * (hw - 60) / bays
    hoops = [-(hw - 60) + k * step for k in range(bays + 1)]
    for x in hoops:
        path = [(x, -hd - 13, 238), (x, -hd - 17, 150), (x, -hd - 17, 40), (x, -hd - 9, 6), (x, -hd + 20, -14), (x, 0, -16), (x, hd - 20, -14), (x, hd + 9, 6), (x, hd + 17, 40),
                (x, hd + 17, 150), (x, hd + 13, 238)]
        parts.append(kit.soft(sweep(path, 24, 22, "ShellSteel", (1, 0, 0)), levels=1, bevel=2.0))
    for sy in (-1, 1):
        up = Face((0, sy * (hd + 1), 0), (1, 0, 0), (0, sy, 0))
        for k in range(bays):
            a, b = hoops[k] + 15, hoops[k + 1] - 15
            mat = "ShellPlate" if k % 3 == 0 else "AlienHull"
            parts.append(kit.soft(slab(up, cut(a, b, 144, 224, 16), 2, 16, mat, bevel=2.0), levels=1))
            parts.append(slab(up, cut(a + 20, b - 20, 162, 206, 9), 15, 17.5, "AlienDark", bevel=0.6))
            for j in range(3):
                parts.append(slab(up, [(a + 30, 170 + j * 11), (b - 30, 170 + j * 11), (b - 30, 174 + j * 11), (a + 30, 174 + j * 11)], 17, 19, "ShellSteel", bevel=0.4))
            parts.append(kit.soft(slab(up, cut(a, b, 6, 112, 18), 0, 12, "AlienHull", bevel=2.0), levels=1))
            parts.append(slab(up, cut(a + 22, b - 22, 28, 90, 12), 11, 13.5, "ShellPlate" if k % 3 == 0 else "AlienDark", bevel=0.8))
        # Waist recess: the lamp line, under a brow.
        parts.append(kit.box("waistlamp", (0, sy * (hd + 1.5), 128), (2 * (hw - 70), 3, 5), "ShellLamp", bevel=0.0))
        parts.append(kit.box("brow", (0, sy * (hd + 5), 136), (2 * (hw - 60), 16, 5), "ShellSteel", bevel=1.0))
    belly = Face((0, 0, -1), (1, 0, 0), (0, 0, -1), v=(0, 1, 0))
    for k in range(bays):
        a, b = hoops[k] + 16, hoops[k + 1] - 16
        for t0, t1 in ((-386, -196), (-104, 104), (196, 386)):
            parts.append(kit.soft(slab(belly, cut(a, b, t0, t1, 16), 0, 7, "AlienHull", bevel=1.8), levels=1))
        for t in (-150, 150):
            parts.append(kit.soft(frame(belly, cut(a, b, t - 38, t + 38, 12), cut(a + 14, b - 14, t - 14, t + 14, 6), 0, 10, "ShellSteel", bevel=1.0, lip=3), levels=1))
            parts.append(slab(belly, cut(a + 14, b - 14, t - 14, t + 14, 6), 0.5, 2.0, "ShellLamp", bevel=0.0))
        parts.append(slab(belly, cut(a + 30, b - 30, -56, 56, 14), 6.5, 9.0, "ShellPlate" if k % 3 == 0 else "AlienDark", bevel=0.8))
    for sx in (-1, 1):
        end = Face((sx * (hw + 1), 0, 0), (0, 1, 0), (sx, 0, 0))
        for t0, t1 in ((-392, -204), (-196, -4), (4, 196), (204, 392)):
            for z0, z1 in ((6, 112), (144, 222)):
                parts.append(kit.soft(slab(end, cut(t0, t1, z0, z1, 14), 0, 8, "AlienHull", bevel=1.8), levels=1))
        parts.append(slab(end, [(-390, 126), (390, 126), (390, 130), (-390, 130)], 0, 4, "ShellLamp", bevel=0.0))
    # Hangers: a clevis on the hoops, a clean two-stage strut, a flared ceiling foot.
    for sx in (-1, 1):
        x = sx * abs(hoops[1])
        for sy in (-1, 1):
            y = sy * (hd + 36)

            def sq(r, c, z):
                return [p + Vector((x, y, 0)) for p in ring8(r, r, c, z)]
            parts.append(kit.soft(kit.loft("clevis", [sq(20, 7, 104), sq(30, 10, 122), sq(30, 10, 236), sq(19, 7, 268)], "ShellSteel"), levels=1, bevel=1.6))
            parts.append(kit.loft("strut", [sq(13, 5, 262), sq(13, 5, 1060)], "AlienHull"))
            for z in (300, 660, 1020):
                parts.append(kit.soft(kit.loft("sleeve", [sq(17, 6, z), sq(19, 7, z + 6), sq(19, 7, z + 44), sq(17, 6, z + 50)], "ShellSteel"), levels=1, bevel=1.0))
            parts.append(kit.soft(kit.loft("ceilfoot", [sq(15, 5, 1056), sq(36, 12, 1092), sq(36, 12, 1100)], "ShellSteel"), levels=1, bevel=1.5))
    return parts


# ---- Wall panels ----------------------------------------------------------------------------------------------------
WALL = Face((0, 0, 0), (1, 0, 0), (0, 1, 0))


def _wall_base():
    """What every 4 x 4 m cell shares, so the walls read as one ship: dark backing, a kick plate, the trim line at 1.2 m."""
    parts = [sb_kit.box("backing", (0, 4, 200), (400, 8, 400), "AlienDark", bevel=0)]
    parts.append(slab(WALL, cut(-197, 197, 3, 112, 16, (1, 1, 0, 0)), 8, 25, "AlienHull", bevel=2.5))
    parts.append(sb_kit.box("trim", (0, 13, 119), (400, 12, 7), "ShellSteel", bevel=0.0))
    for x in (-150, 150):
        parts.append(sb_kit.box("clamp", (x, 25.5, 100), (26, 4, 10), "ShellSteel", bevel=0.8))
    return parts


def wall_panel_plain():
    """Panel D: the calm majority. One large plate split off centre, over the shared kick."""
    sb_kit.reset_scene()
    parts = _wall_base()
    parts.append(slab(WALL, cut(-197, -73, 126, 397, 26, (0, 0, 0, 1)), 8, 22, "AlienHull", bevel=2.5))
    parts.append(slab(WALL, cut(-67, 197, 126, 397, 26, (0, 0, 1, 0)), 8, 22, "AlienHull", bevel=2.5))
    return parts


def wall_panel_vent():
    """Panel B: the same cell with a framed louvre bank in the upper plate."""
    sb_kit.reset_scene()
    parts = _wall_base()
    outer, inner = cut(-197, 197, 126, 397, 26), cut(-140, 140, 176, 316, 18)
    parts.append(frame(WALL, outer, inner, 8, 22, "AlienHull", bevel=2.0, lip=4))
    for k in range(7):
        t = 180 + k * 19
        parts.append(kit.loft("louvre", [[WALL.at(s, t, 9), WALL.at(s, t + 4, 9), WALL.at(s, t + 15, 19), WALL.at(s, t + 11, 20)] for s in (-138, 138)], "ShellSteel", bevel=0.0))
    return parts


def wall_panel_armour():
    """Panel C: the accent. A framed recess holding one faceted purple armour plate with a steel strap."""
    sb_kit.reset_scene()
    parts = _wall_base()
    outer, inner = cut(-197, 197, 126, 397, 26), cut(-150, 150, 160, 363, 34)
    parts.append(frame(WALL, outer, inner, 8, 22, "AlienHull", bevel=2.0, lip=5))
    parts.append(slab(WALL, cut(-138, 138, 172, 351, 30), 8, 17, "ShellPlate", bevel=3.0))
    for x in (-92, 92):
        parts.append(slab(WALL, [(x - 7, 166), (x + 7, 166), (x + 7, 357), (x - 7, 357)], 9, 20.5, "ShellSteel", bevel=1.2))
    return parts

