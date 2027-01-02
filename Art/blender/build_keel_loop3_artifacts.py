"""Keel loop 3: five set pieces for the parts of the ship that were still blank wall or dark ceiling.

Original designs (docs/KEEL_LOOP3_ARTIFACTS.md). Visual only: everything sits above the highest point a player's head can
reach there (Tools/check_keel_loop3_artifacts.py checks that against the map data).

  Figurehead    Bulkheads    raked wings either side of the painted bridge number, white on one base and black on the other
  Fairlead      Doors        two pairs of horns that sweep down to a plumb, pointing at the door below
  SoundingLine  Trench       ten heavy lead lines under a yoke, their lit waists drawing an arch over the trench mouth
  Floodgate     Flanks       the trench mouth's watertight gate, drawn up and locked over the opening
  Loom          Galleries    a cable loom: nine crossing warps through a reed, with lit shuttles on them

Units: 1 Blender unit = 1 cm in Unreal mesh space, like sb_kit. Wall pieces have the pivot on the wall and +Y out into the
room; hanging pieces have it on the ceiling. Slots are existing palette colours: M_HullPlate, M_HullFrame, M_HullAmber,
M_ShellLamp, and M_Ivory for the parts the game paints in the team's finish.

Run: Tools/BuildKeelLoop3Artifacts.ps1, or
  blender --background --factory-startup --python-exit-code 1 --python Art/blender/build_keel_loop3_artifacts.py
Writes Art/Export/MapKit/SM_SB_Kit_KeelLoop3_<Name>.fbx and keel_loop3_artifacts_report.txt.
Import: ImportKeelLoop3Artifacts.bat.
"""
import math
import os
from pathlib import Path
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
sys.path.insert(1, os.path.join(os.path.dirname(os.path.abspath(__file__)), '../../Tools'))
import bpy  # noqa: E402  (first: registers bmesh and mathutils)
from mathutils import Matrix, Vector  # noqa: E402

import check_keel_loop3_artifacts as placing  # noqa: E402
import sb_kit  # noqa: E402
from build_keel_artifacts import AMBER, FRAME, LAMP, PLATE, band, box, box_uvs, rod, signed_volume, solid, tube  # noqa: E402

OUT = Path(__file__).resolve().parents[2] / 'Art/Export/MapKit'
TEAM = 'Ivory'


# ---- Helpers --------------------------------------------------------------------------------------------------------
def sweep(name, path, widths, depths, mat):
    """A curved member along path [(x, y, z)] in a wall piece's face plane: width across the path in XZ, depth along Y.
    The front (+Y) edges are chamfered, so the curve catches light along its whole length."""
    points = [Vector(p) for p in path]
    sections = []
    for i, point in enumerate(points):
        along = points[min(i + 1, len(points) - 1)] - points[max(i - 1, 0)]
        side = Vector((-along.z, 0.0, along.x)).normalized()
        w, d = widths[i] * 0.5, depths[i] * 0.5
        sections.append([point + side * ds + Vector((0, dy, 0)) for ds, dy in
                         ((-w, -d), (w, -d), (w, d * 0.35), (w * 0.45, d), (-w * 0.45, d), (-w, d * 0.35))])
    return solid(name, sections, mat)


def bar(name, path, width, depth, mat):
    """A plain square-edged strip along path [(x, y, z)], for inlays and cables."""
    points = [Vector(p) for p in path]
    sections = []
    for i, point in enumerate(points):
        along = points[min(i + 1, len(points) - 1)] - points[max(i - 1, 0)]
        side = Vector((-along.z, 0.0, along.x)).normalized() * (width * 0.5)
        out = Vector((0, depth * 0.5, 0))
        sections.append([point - side - out, point + side - out, point + side + out, point - side + out])
    return solid(name, sections, mat)


def lathe(name, center, profile, mat, sides=6):
    """A turned part round Z: profile [(radius, z)] from the bottom up."""
    x, y, z0 = center
    return solid(name, [[(x + r * math.cos(2 * math.pi * k / sides), y + r * math.sin(2 * math.pi * k / sides), z0 + z)
                         for k in range(sides)] for r, z in profile], mat)


def slab(name, outline, y0, y1, mat, inset=0.0):
    """An XZ outline extruded from y0 to y1, the front shrunk toward its middle by inset (a fraction)."""
    cx = sum(x for x, _ in outline) / len(outline)
    cz = sum(z for _, z in outline) / len(outline)
    front = [(cx + (x - cx) * (1 - inset), y1, cz + (z - cz) * (1 - inset)) for x, z in outline]
    return solid(name, [[(x, y0, z) for x, z in outline], front], mat)


def mirror_x(obj):
    """A copy reflected across X = 0, faces still pointing out."""
    copy = obj.copy()
    copy.data = obj.data.copy()
    bpy.context.scene.collection.objects.link(copy)
    copy.data.transform(Matrix.Scale(-1.0, 4, Vector((1, 0, 0))))
    copy.data.flip_normals()
    return copy


def both(parts):
    return parts + [mirror_x(part) for part in parts]


# ---- Pieces ---------------------------------------------------------------------------------------------------------
def figurehead():
    """Pivot on the bulkhead, 1.1 m over the window. The space within 3.3 m of the middle stays empty above z 78, because
    the bridge's painted number is there. Each wing is six strakes that reach further and stand further off the wall
    toward the top, like planking at a bow."""
    half = []
    for i in range(6):
        root, t = 52.0 + i * 74.0, i / 5.0
        reach, rise = 560.0 + 300.0 * t ** 0.8, 26.0 + 34.0 * t
        off = 66.0 + 62.0 * t
        path = [(352, 52, root), (450, off, root + rise * 0.10), (352 + (reach - 352) * 0.62, off + 34 + 20 * t, root + rise * 0.45),
                (reach, off + 52 + 42 * t, root + rise)]
        half.append(sweep('strake', path, [60, 66, 54, 14], [42, 46, 36, 16], TEAM))
        # The lit edge runs under each strake, so it reads from the deck below without facing the player.
        edge = [(x, y + 6, z - w * 0.5 - 3) for (x, y, z), w in zip(path[:3], (60, 66, 54))]
        half.append(bar('edge', edge, 7, 14, AMBER))
    half.append(slab('spar', [(334, 4), (392, 4), (408, 60), (408, 486), (378, 530), (334, 500)], 0, 62, FRAME, inset=0.12))
    for z in (126.0, 274.0, 422.0):
        half.append(tube('bolt', (364, 62, z), 13, 20, PLATE, axis='Y', verts=8))
    parts = both(half)
    # The stem: a low prow that joins the wings under the number.
    parts.append(solid('stem', [[(x, 0, 0), (x, d, 8), (x, d * 0.8, h), (x, 0, h + 8)] for x, d, h in
                                ((-338, 44, 40), (-170, 78, 46), (0, 144, 60), (170, 78, 46), (338, 44, 40))], FRAME))
    parts.append(bar('stem_line', [(-330, 47, 22), (-170, 80, 24), (0, 143, 28), (170, 80, 24), (330, 47, 22)], 8, 8, AMBER))
    return parts


def fairlead():
    """Pivot on the wall, 2.3 m over a door's opening. Everything leads down and in to the plumb on the door's centre line."""
    half = [
        sweep('horn', [(40, 74, 128), (86, 88, 190), (146, 92, 262), (196, 84, 352), (218, 64, 452)],
              [26, 42, 44, 36, 12], [36, 48, 50, 42, 18], TEAM),
        sweep('tine', [(36, 66, 236), (72, 76, 290), (110, 72, 360), (126, 56, 432)], [18, 30, 26, 10], [28, 36, 32, 14], TEAM),
        bar('guide', [(68, 117, 166), (116, 121, 226), (171, 114, 308), (203, 94, 400)], 6, 8, AMBER),
    ]
    parts = both(half)
    parts.append(slab('mount', [(-60, 96), (60, 96), (150, 262), (150, 424), (96, 462), (-96, 462), (-150, 424), (-150, 262)],
                      0, 46, FRAME, inset=0.1))
    parts.append(box('throat', (0, 66, 196), (44, 60, 210), FRAME, bevel=0))
    parts.append(lathe('plumb', (0, 90, 0), [(3, 8), (26, 62), (34, 92), (22, 122), (12, 134)], PLATE, sides=6))
    parts.append(lathe('tip', (0, 90, 0), [(2, 2), (13, 34), (13, 37)], AMBER, sides=6))
    parts.append(box('lamp', (0, 99, 246), (16, 10, 92), LAMP, bevel=0))
    return parts


def sounding_line():
    """Pivot on the ceiling over the trench mouth. Nothing but the yoke hangs within 1.95 m of the middle, where lift riders
    pass; the leads outside it get longer toward the sides, so their weights draw an arch."""
    parts = []

    def chord(x):
        return -92.0 - 62.0 * (1.0 - (x / 790.0) ** 2)

    stations = [-790, -590, -395, -195, 0, 195, 395, 590, 790]
    for y in (-46.0, 46.0):
        parts.append(bar('chord', [(x, y, chord(x)) for x in stations], 46, 24, PLATE))
    for x in stations[1:-1]:
        parts.append(box('tie', (x, 0, chord(x)), (16, 84, 14), FRAME, bevel=0))
    for x in (-690, -300, 300, 690):
        for y in (-46.0, 46.0):
            parts.append(rod('hanger', (x, y, 0), (x, y, chord(x) + 8), 8, FRAME, verts=4))
    for x in (-790, 790):
        parts.append(box('cap', (x * 0.99, 0, chord(790)), (18, 130, 50), FRAME, bevel=5))
    for side in (-1, 1):
        for i in range(5):
            x = side * (240.0 + 129.0 * i)
            end = -296.0 - 406.0 * (i / 4.0) ** 1.5
            parts.append(tube('sheave', (x, 0, chord(x) - 8), 30, 26, FRAME, axis='Y', verts=6))
            parts.append(rod('line', (x, 0, chord(x) - 20), (x, 0, end + 150), 5, FRAME, verts=4))
            # Fathom marks: collars at the same heights on every line, so the curtain reads as a scale.
            for z in (-300.0, -400.0, -500.0):
                if z > end + 180.0:
                    parts.append(tube('mark', (x, 0, z), 14, 18, PLATE, verts=6))
            # The weights are heavy and faceted. Only the band at each waist is lit, so the ten bands draw the arch.
            parts.append(lathe('lead', (x, 0, end), [(7, 0), (35, 44), (38, 62), (22, 132), (9, 160)], PLATE, sides=6))
            parts.append(lathe('waist', (x, 0, end), [(40, 51), (40, 60)], AMBER, sides=6))
    return parts


def floodgate():
    """Pivot on the wall, 6.4 m over the trench floor's opening. The gate hangs in its guides with the teeth just under it;
    the wheel in the middle is its lock."""
    parts = []
    for side in (-1, 1):
        parts.append(slab('guide', [(side * 850, 20), (side * 934, 20), (side * 934, 398), (side * 850, 398)], 0, 96, FRAME, inset=0.06))
        for z in (110.0, 300.0):
            parts.append(tube('roller', (side * 846, 84, z), 27, 46, PLATE, axis='Y', verts=10))
    # Six staves stepped back from the middle, so the gate has a bowed front like a ship's side.
    edges = (0, 282, 560, 836)
    for side in (-1, 1):
        for k, depth in enumerate((92.0, 76.0, 60.0)):
            x0, x1 = side * (edges[k] + 4), side * (edges[k + 1] - 4)
            xm = (x0 + x1) * 0.5
            parts.append(slab('stave', [(x0, 104), (x1, 104), (x1, 372), (x0, 372)], 18, depth, PLATE, inset=0.07))
            for dx in (-0.25, 0.25):
                x = xm + dx * (x1 - x0)
                parts.append(slab('tooth', [(x - 58, 112), (x - 50, 40), (x, 6), (x + 50, 40), (x + 58, 112)], 22, depth - 10, FRAME, inset=0.14))
            parts.append(box('sill_line', (xm, depth - 1, 122), (232, 8, 9), AMBER, bevel=0))
    for z, h in ((178.0, 26.0), (338.0, 26.0)):
        parts.append(solid('waler', [[(x, 20, z - h / 2), (x, d, z - h / 2), (x, d, z + h / 2), (x, 20, z + h / 2)]
                                     for x, d in ((-838, 78), (-560, 94), (0, 110), (560, 94), (838, 78))], FRAME))
    upright = Matrix.Rotation(math.radians(90), 4, 'X')
    parts.append(band('wheel', 92, 118, 24, PLATE, segments=20, turn=upright, center=(0, 132, 258)))
    parts.append(tube('hub', (0, 122, 258), 34, 50, FRAME, axis='Y', verts=12))
    parts.append(tube('hub_lamp', (0, 146, 258), 15, 6, LAMP, axis='Y', verts=10))
    for k in range(5):
        a = math.radians(90 + 72 * k)
        parts.append(rod('spoke', (28 * math.cos(a), 130, 258 + 28 * math.sin(a)), (98 * math.cos(a), 130, 258 + 98 * math.sin(a)), 8, PLATE, verts=6))
    for side in (-1, 1):
        for x in (330.0, 640.0):
            parts.append(rod('dog', (side * (x - 90), 112, 258), (side * (x + 90), 104 if x < 500 else 92, 258), 10, FRAME, verts=6))
            parts.append(box('keeper', (side * x, 92, 258), (34, 44, 56), PLATE, bevel=5))
    return parts


def loom():
    """Pivot on the ceiling. Warps run along X between two end frames and cross in the middle, where the reed stands."""
    parts = []
    for side in (-1, 1):
        x = side * 620.0
        for y in (-392.0, 392.0):
            parts.append(box('post', (x, y, -170), (52, 46, 340), FRAME, bevel=7))
        parts.append(box('beam', (x, 0, -322), (64, 800, 54), PLATE, bevel=10))
        parts.append(box('beam_line', (x + side * -33, 0, -322), (6, 620, 9), AMBER, bevel=0))
        parts.append(rod('brace', (x, -392, -40), (x, -210, -300), 12, FRAME, verts=6))
        parts.append(rod('brace', (x, 392, -40), (x, 210, -300), 12, FRAME, verts=6))
    shuttles = {0: -330.0, 2: 250.0, 4: -120.0, 5: 390.0, 7: -400.0}
    for i in range(9):
        y, lift = -304.0 + 76.0 * i, 1.0 if i % 2 else -1.0

        def height(x, lift=lift):
            return -330.0 + lift * 92.0 * math.cos(x / 600.0 * math.pi / 2) - 24.0 * math.cos(x / 600.0 * math.pi / 2)

        parts.append(bar('warp', [(x, y, height(x)) for x in (-600, -400, -200, 0, 200, 400, 600)], 11, 11, FRAME))
        if i in shuttles:
            x = shuttles[i]
            z, slope = height(x), math.atan2(height(x + 20) - height(x - 20), 40.0)
            turn = Matrix.Translation(Vector((x, y, z))) @ Matrix.Rotation(-slope, 4, 'Y')
            hull = solid('shuttle', [[(dx, w * c, h * s) for c, s in ((1, 0), (.5, .87), (-.5, .87), (-1, 0), (-.5, -.87), (.5, -.87))]
                                     for dx, w, h in ((-118, 4, 4), (-62, 27, 21), (62, 27, 21), (118, 4, 4))], TEAM)
            core = box('core', (0, 0, -18), (104, 12, 10), AMBER, bevel=0)
            for part in (hull, core):
                part.data.transform(turn)
                parts.append(part)
    # The reed: a tall comb across the crossing, hung from two straps.
    for z in (-176.0, -482.0):
        parts.append(box('reed_rail', (0, 0, z), (34, 760, 26), PLATE, bevel=6))
    parts.append(box('reed_lamp', (0, 0, -497), (12, 700, 6), LAMP, bevel=0))
    for k in range(10):
        parts.append(box('dent', (0, -342.0 + 76.0 * k, -329), (22, 9, 284), FRAME, bevel=0))
    for y in (-300.0, 300.0):
        parts.append(box('strap', (0, y, -84), (22, 40, 166), FRAME, bevel=0))
    return parts


PIECES = {'Figurehead': figurehead, 'Fairlead': fairlead, 'SoundingLine': sounding_line, 'Floodgate': floodgate, 'Loom': loom}


def main():
    OUT.mkdir(parents=True, exist_ok=True)
    lines, tables = [], placing.pieces()
    if set(tables) != set(PIECES):
        raise RuntimeError('ShieldbreakKeelLoop3Artifacts.cpp and this script list different pieces')
    for short, build in PIECES.items():
        sb_kit.reset_scene()
        parts = build()
        bpy.context.view_layer.update()
        for part in parts:
            if signed_volume(part) <= 0.0:
                raise RuntimeError(f'{short}: part {part.name} is inside out')
        obj = sb_kit.join(placing.PREFIX + short, parts)
        box_uvs(obj)
        if any(p.area < 1e-3 for p in obj.data.polygons):
            raise RuntimeError(f'{short}: degenerate faces')
        # The clearances in Tools/check_keel_loop3_artifacts.py hold for these volumes only.
        for vertex in obj.data.vertices:
            if not any(all(low[i] <= vertex.co[i] <= high[i] for i in range(3)) for low, high in tables[short].volumes):
                raise RuntimeError(f'{short}: vertex {tuple(vertex.co)} leaves the volumes in ShieldbreakKeelLoop3Artifacts.cpp')
        # import_map_art.py reads this format: "<name>: ... X a..b Y c..d Z e..f, slots M_A, M_B".
        lines.append(f'{obj.name}: {sb_kit.triangle_count(obj)} tris, {len(obj.data.vertices)} verts, {sb_kit.bounds(obj)}, slots '
                     + ', '.join(m.name for m in obj.data.materials))
        sb_kit.export_fbx(str(OUT / (obj.name + '.fbx')), [obj])
        print(lines[-1])
    with open(OUT / 'keel_loop3_artifacts_report.txt', 'w', encoding='utf-8', newline='\n') as report:
        report.write('\n'.join(lines) + '\n')


if __name__ == '__main__':
    main()
