"""Creekbed's Forerunner outposts (vertical slice step 1, 2026-12-05; docs/CREEKBED_SLICE_PLAN.md).

The outposts are open pavilions (Design/maps/shieldbreak_maps.py, creekbed()): a roof on pillars over the flag, a
drop hole over it, and waist-high walls in short runs. In game they were the plainest boxes in view. Each piece here is
authored at the exact size of the blocks it covers and is visual only: the blocks keep their collision, sightlines
and jumps, and the game hides them under these shells (AShieldbreakArena::BuildCreekbedOutposts).

  - SM_SB_Kit_CreekPillar_200x200x400: a chamfered (octagonal) shaft 12 cm outside the block, a sloped dark foot,
    a light slot on each face, a dark collar and a capital that flares into the roof's underside.
  - SM_SB_Kit_CreekWall_<W>x<D>x110: a cast wall with a slight batter, a dark angled cap and a light line along both
    long faces (the three sizes the layout uses).
  - SM_SB_Kit_CreekRoof: the whole roof (1500 x 3000 cm round a 500 x 500 drop hole) as one shell: walkable top at the
    block top, a chamfered lip, a fascia that leans in below the underside, dark coffer panels underneath and a light
    line round the drop hole. Pivot: the roof's centre at its underside; +X faces the creek (red side; blue turns 180).

Slots: Steel (silver alloy, the map's Metal tint), Gunmetal (dark insets, DarkMetal), GlowCyan (the map's KitGlow).
Pivot of pillars and walls: the block's bottom centre. Low poly (a few hundred to ~2k triangles each), shared slots.

Run: `blender --background --factory-startup --python Art/blender/build_creekbed_outpost.py` (or a bpy venv:
`python Art/blender/build_creekbed_outpost.py`); import with Tools/ImportCreekbedOutpost.bat.
"""
import os
from pathlib import Path
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import sb_kit
import bmesh
import bpy

ROOT = Path(__file__).resolve().parents[2]
OUT = ROOT / 'Art/Export/MapKit'

PILLAR = (200, 200, 400)
WALLS = [(100, 550, 110), (100, 400, 110), (400, 100, 110)]
ROOF = (1500, 3000, 40)   # X, Y, thickness
HOLE = 500


def ring(hw, hd, ch):
    """Footprint loop: half sizes hw x hd, corners cut by ch, counter-clockwise from +X."""
    ch = max(0.5, min(ch, hw - 0.5, hd - 0.5))
    return [(hw, -hd + ch), (hw, hd - ch), (hw - ch, hd), (-hw + ch, hd), (-hw, hd - ch), (-hw, -hd + ch), (-hw + ch, -hd), (hw - ch, -hd)]


def loft(name, rings, mat):
    """A closed solid through footprint loops [(z, loop)], bottom to top."""
    bm = bmesh.new()
    layers = [[bm.verts.new((x, y, z)) for x, y in loop] for z, loop in rings]
    n = len(layers[0])
    bm.faces.new(list(reversed(layers[0])))
    bm.faces.new(layers[-1])
    for a, b in zip(layers, layers[1:]):
        for i in range(n):
            j = (i + 1) % n
            bm.faces.new((a[i], a[j], b[j], b[i]))
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
    me = bpy.data.meshes.new(name)
    bm.to_mesh(me)
    bm.free()
    return sb_kit._finish(sb_kit._link(name, me), mat, 0.0)


def pillar(W, D, H):
    sb_kit.reset_scene()
    hw, hd = W / 2.0, D / 2.0
    ch = 45.0

    def at(o):
        return ring(hw + o, hd + o, ch + o * 0.4)

    collar = H - 125.0
    parts = [
        loft('foot', [(0.0, at(32)), (18.0, at(32)), (62.0, at(14))], 'Gunmetal'),
        loft('shaft', [(62.0, at(12)), (collar, at(12))], 'Steel'),
        loft('collar', [(collar, at(16)), (collar + 12.0, at(16))], 'Gunmetal'),
        # Capital: flares out into the roof's underside, so the pillar carries the roof instead of meeting it.
        loft('capital', [(collar + 12.0, at(12)), (H - 40.0, at(26)), (H, at(44))], 'Steel'),
    ]
    # A light slot down the middle of each face (1 cm proud of the shaft).
    for sx, sy in ((1, 0), (-1, 0), (0, 1), (0, -1)):
        if sx:
            centre, size = (sx * (hw + 12.5), 0.0, (100.0 + collar - 30.0) / 2), (1.5, 8.0, collar - 130.0)
        else:
            centre, size = (0.0, sy * (hd + 12.5), (100.0 + collar - 30.0) / 2), (8.0, 1.5, collar - 130.0)
        parts.append(sb_kit.box('slot', centre, size, 'GlowCyan', bevel=0.0))
    return parts


def wall(W, D, H):
    sb_kit.reset_scene()
    hw, hd = W / 2.0, D / 2.0
    along_x = W >= D
    # Long-face offsets out; the short (end) faces chamfer in.
    def at(o_long, o_short, ch):
        return ring(hw + (o_short if along_x else o_long), hd + (o_long if along_x else o_short), ch)

    cap = H - 22.0
    parts = [
        loft('body', [(0.0, at(7, 4, 14)), (14.0, at(7, 4, 14)), (cap, at(2, 2, 12))], 'Steel'),
        # Angled cap: overhangs the faces, then slopes in to a narrow ridge just over the block top.
        loft('cap', [(cap, at(6, 4, 12)), (cap + 9.0, at(6, 4, 12)), (H + 2.0, at(-18, -6, 6))], 'Gunmetal'),
    ]
    # A light line along both long faces under the cap.
    length = (W if along_x else D) - 40.0
    for s in (-1, 1):
        if along_x:
            parts.append(sb_kit.box('line', (0.0, s * (hd + 3.0), cap - 18.0), (length, 1.5, 3.0), 'GlowCyan', bevel=0.0))
        else:
            parts.append(sb_kit.box('line', (s * (hw + 3.0), 0.0, cap - 18.0), (1.5, length, 3.0), 'GlowCyan', bevel=0.0))
    return parts


def boolean_cut(obj, cutter):
    mod = obj.modifiers.new('Cut', 'BOOLEAN')
    mod.operation = 'DIFFERENCE'
    mod.solver = 'EXACT'
    mod.object = cutter
    bpy.context.view_layer.objects.active = obj
    bpy.ops.object.modifier_apply(modifier=mod.name)
    bpy.data.objects.remove(cutter, do_unlink=True)


def roof():
    sb_kit.reset_scene()
    X, Y, T = ROOF
    hx, hy, hh = X / 2.0, Y / 2.0, HOLE / 2.0
    top = T + 1.0
    # Slab with a chamfered lip (8 cm proud of the block at the top edge), then a fascia that leans in to 50 cm below.
    slab = loft('slab', [(-50.0, ring(hx - 30.0, hy - 30.0, 60.0)), (8.0, ring(hx + 8.0, hy + 8.0, 80.0)),
                         (top - 6.0, ring(hx + 8.0, hy + 8.0, 80.0)), (top, ring(hx + 2.0, hy + 2.0, 76.0))], 'Steel')
    hole = loft('hole', [(-60.0, ring(hh - 20.0, hh - 20.0, 40.0)), (2.0, ring(hh, hh, 50.0)),
                         (top - 4.0, ring(hh, hh, 50.0)), (top + 10.0, ring(hh + 6.0, hh + 6.0, 54.0))], 'Steel')
    boolean_cut(slab, hole)
    parts = [slab]
    # Light line round the drop hole, on its inner wall just under the top.
    for sx, sy in ((1, 0), (-1, 0), (0, 1), (0, -1)):
        if sx:
            parts.append(sb_kit.box('holeline', (sx * (hh - 1.0), 0.0, top - 14.0), (2.0, HOLE - 120.0, 4.0), 'GlowCyan', bevel=0.0))
        else:
            parts.append(sb_kit.box('holeline', (0.0, sy * (hh - 1.0), top - 14.0), (HOLE - 120.0, 2.0, 4.0), 'GlowCyan', bevel=0.0))
    # A light line along the outer lip on the long sides and the front, in runs between the pillars.
    for y0, y1 in ((-hy + 220.0, -360.0), (360.0, hy - 220.0)):
        parts.append(sb_kit.box('lipline', (hx + 9.0, (y0 + y1) / 2, 18.0), (1.5, y1 - y0, 4.0), 'GlowCyan', bevel=0.0))
    for s in (-1, 1):
        parts.append(sb_kit.box('lipline', (0.0, s * (hy + 9.0), 18.0), (X - 440.0, 1.5, 4.0), 'GlowCyan', bevel=0.0))
    # Dark coffer panels under the roof (2 cm proud of the underside), round the hole.
    for cx in (-hx * 0.5, hx * 0.5):
        for cy in (-hy * 0.72, -hy * 0.36, hy * 0.36, hy * 0.72):
            parts.append(sb_kit.box('coffer', (cx, cy, -2.5), (hx * 0.62, hy * 0.26, 5.0), 'Gunmetal', bevel=1.0))
    return parts


def build_one(name, parts, lines):
    obj = sb_kit.join(name, parts)
    line = f'{name}: {sb_kit.triangle_count(obj)} tris, {sb_kit.bounds(obj)}, slots ' + ', '.join(m.name for m in obj.data.materials)
    sb_kit.export_fbx(str(OUT / (name + '.fbx')), [obj])
    lines.append(line)
    print(line)


def main():
    OUT.mkdir(parents=True, exist_ok=True)
    lines = []
    build_one('SM_SB_Kit_CreekPillar_%dx%dx%d' % PILLAR, pillar(*PILLAR), lines)
    for W, D, H in WALLS:
        build_one('SM_SB_Kit_CreekWall_%dx%dx%d' % (W, D, H), wall(W, D, H), lines)
    build_one('SM_SB_Kit_CreekRoof', roof(), lines)
    (OUT / 'creekbed_outpost_report.txt').write_text('\n'.join(lines) + '\n', encoding='utf-8')


main()
