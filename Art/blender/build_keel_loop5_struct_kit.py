"""Keel loop 5: one structural language for the ship's plain boxes (ramps, cover, deck edges, pillars and band walls).

Original designs. Every piece is the same idea at a different job: a dark structural frame, a graphite armour plate set
into it, one thin recessed amber line, and a coping in the team's finish along the edge a player reads first.

  RampStringer    both sides of every ramp: top rail, lit channel, raked plates between gussets, angled kick plate
  CoverArmor      the faces of cover blocks: coping, lit groove, framed recess with a vent, ribs at the joints, kick plate
  PlatformFascia  deck, landing and catwalk edges: chamfered lip, lit channel, plates between brackets, bottom flange
  WallButtress    a pilaster for pillars and tall walls: stacks in courses, with bevelled joint bands and two recessed bays
  CornerCap       the bumper on a block's outside corner: coping, chamfered guard, conduit on two brackets

Units: 1 Blender unit = 1 cm in Unreal mesh space, like sb_kit. The pivot is on the block's face: X runs along the face,
+Y points out into the room, Z is up. Edge pieces (stringer, fascia) have Z 0 on the walking surface and wall pieces stand
on Z 0. CornerCap has its pivot on the block's corner, with the room on +X and +Y. The game repeats a piece along a face and
stretches it a little to fit, so each one is symmetric in X and its depth is never scaled.

The hull plating already on the blocks stands up to 14 cm proud, so nothing meant to be seen is shallower than that.

Slots: M_HullPlate, M_HullFrame, M_AlienDark, M_HullAmber, M_Ivory (the team finish) and, on the buttress only, M_ShellPlate
(the ship's purple). All are existing palette colours; the game binds Keel's shared materials to them.

Run: Tools/BuildKeelLoop5StructKit.ps1, or
  blender --background --factory-startup --python-exit-code 1 --python Art/blender/build_keel_loop5_struct_kit.py
Writes Art/Export/MapKit/SM_SB_Kit_KeelLoop5_<Name>.fbx and keel_loop5_struct_kit_report.txt.
Import: ImportKeelLoop5StructKit.bat.
"""
import math
import os
from pathlib import Path
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
sys.path.insert(1, os.path.join(os.path.dirname(os.path.abspath(__file__)), '../../Tools'))
import bpy  # noqa: E402  (first: registers bmesh and mathutils)

import check_keel_loop5_struct_kit as rules  # noqa: E402
import sb_kit  # noqa: E402
from build_keel_artifacts import AMBER, FRAME, PLATE, box_uvs, signed_volume, solid  # noqa: E402

OUT = Path(__file__).resolve().parents[2] / 'Art/Export/MapKit'
DARK, TEAM, PURPLE = 'AlienDark', 'Ivory', 'ShellPlate'
# The importer already owns these two (keel_beauty_parts.py); only a preview of the FBX needs the values.
sb_kit.PALETTE.setdefault(DARK, ((0.03, 0.02, 0.04), 0.6, 0.3, 0.0))
sb_kit.PALETTE.setdefault(PURPLE, ((0.10, 0.05, 0.165), 0.85, 0.34, 0.0))


# ---- Helpers --------------------------------------------------------------------------------------------------------
def rail(name, x0, x1, section, mat, tip=0.0):
    """A bar along X with the section [(y, z)]. tip pulls its two ends in by that much, toward the section's middle."""
    rings = [[(x, y, z) for y, z in section] for x in (x0, x1)]
    if tip:
        cy, cz = sum(y for y, _ in section) / len(section), sum(z for _, z in section) / len(section)
        reach = max(math.hypot(y - cy, z - cz) for y, z in section)
        shrink = [(cy + (y - cy) * (1 - tip / reach), cz + (z - cz) * (1 - tip / reach)) for y, z in section]
        rings = [[(x0, y, z) for y, z in shrink], [(x0 + tip, y, z) for y, z in section],
                 [(x1 - tip, y, z) for y, z in section], [(x1, y, z) for y, z in shrink]]
    return solid(name, rings, mat)


def cut_corners(x0, x1, z0, z1, cut):
    """A rectangle with its corners cut at 45 degrees."""
    if not cut:
        return [(x0, z0), (x1, z0), (x1, z1), (x0, z1)]
    return [(x0 + cut, z0), (x1 - cut, z0), (x1, z0 + cut), (x1, z1 - cut), (x1 - cut, z1), (x0 + cut, z1), (x0, z1 - cut), (x0, z0 + cut)]


def plate(name, outline, y0, y1, mat, bevel=1.6):
    """An XZ outline standing from y0 to y1, its front edge bevelled all round."""
    cx, cz = (sum(p[i] for p in outline) / len(outline) for i in (0, 1))
    wide, tall = (max(p[i] for p in outline) - min(p[i] for p in outline) for i in (0, 1))
    fx, fz = 1 - 2 * bevel / wide, 1 - 2 * bevel / tall
    front = [(cx + (x - cx) * fx, y1, cz + (z - cz) * fz) for x, z in outline]
    return solid(name, [[(x, y0, z) for x, z in outline], [(x, y1 - bevel, z) for x, z in outline], front], mat)


def surround(name, outline, width, y0, y1, mat, bevel=1.6):
    """A picture frame: a bevelled band of the given width just inside the outline, open in the middle."""
    cx, cz = (sum(p[i] for p in outline) / len(outline) for i in (0, 1))
    wide, tall = (max(p[i] for p in outline) - min(p[i] for p in outline) for i in (0, 1))

    def inset(d, point):
        return cx + (point[0] - cx) * (1 - 2 * d / wide), cz + (point[1] - cz) * (1 - 2 * d / tall)

    rings = []
    for point in outline:
        ring = []
        for d, y in ((0, y0), (0, y1 - bevel), (bevel, y1), (width - bevel, y1), (width, y1 - bevel * 1.8), (width, y0)):
            x, z = inset(d, point)
            ring.append((x, y, z))
        rings.append(ring)
    return solid(name, rings, mat, closed_path=True)


def post(name, x, width, z0, z1, y0, y1, mat, foot=0.0, bevel=2.0):
    """An upright rib with bevelled front edges. Its two ends are bevelled too, or lean back to the face over foot cm."""
    w, back = width * 0.5, y0 + 1.5 if foot else y1 - bevel * 1.5
    ring = [(-w, y0), (w, y0), (w, y1 - bevel), (w - bevel, y1), (-w + bevel, y1), (-w, y1 - bevel)]
    end = [(px, min(y, back)) for px, y in ring]
    lean = foot or bevel
    return solid(name, [[(x + px, y, z) for px, y in section]
                        for z, section in ((z0, end), (z0 + lean, ring), (z1 - lean, ring), (z1, end))], mat)


def bolt(x, y, z, radius=2.2, height=1.6):
    """A six-sided bolt head on a face that looks along +Y."""
    return solid('bolt', [[(x + r * math.cos(math.pi * k / 3), yy, z + r * math.sin(math.pi * k / 3)) for k in range(6)]
                          for r, yy in ((radius, y - 0.5), (radius * 0.8, y + height))], FRAME)


def upright(name, outline, rings, mat):
    """An XY outline stood up through rings [(z, grow)], grow moving every point away from the block's corner."""
    return solid(name, [[(x + grow * (x > 0), y + grow * (y > 0), z) for x, y in outline] for z, grow in rings], mat)


# ---- Pieces ---------------------------------------------------------------------------------------------------------
def ramp_stringer():
    """200 cm of ramp side. The slab is 40 cm thick; the kick plate hangs just under it. The whole piece tilts with the ramp."""
    parts = [
        rail('web', -100, 100, [(0, -43), (9, -43), (9, -2), (0, -2)], FRAME),
        # The rail returns 9 cm over the walking surface, 2.4 cm up, so the ramp's top has a drawn edge.
        rail('rail', -100, 100, [(-9, -1), (-9, 1.4), (-8, 2.4), (11, 2.4), (16, -2.6), (16, -8), (13, -11), (0, -11), (0, -1)], TEAM),
        rail('line', -96, 96, [(8.5, -15.6), (10.4, -15.6), (10.4, -13.4), (8.5, -13.4)], AMBER),
        # The lower edge of the lit channel, and the kick plate angled back under the slab.
        rail('sill', -100, 100, [(0, -21), (14, -21), (14, -19.4), (12.5, -18), (0, -18)], FRAME),
        rail('kick', -100, 100, [(0, -46), (6, -46), (15, -39), (15, -36.5), (13, -35), (0, -35)], DARK),
    ]
    # Raked plates: the cuts lean in toward the middle gusset, so a run of them reads as a truss.
    for s in (-1, 1):
        parts.append(plate('plate', [(s * 14, -34), (s * 87, -34), (s * 78, -22), (s * 23, -22)][::s], 8, 13.4, PLATE, bevel=1.3))
    for x in (-100 + 5.5, 0, 100 - 5.5):
        parts.append(post('gusset', x, 11, -38, -10, 8, 16, FRAME, bevel=2.2))
        parts.append(bolt(x, 16, -28.5, 1.9, 1.3))
    return parts


def cover_armor():
    """150 x 160 cm of cover face, 20 cm deep. The game stretches it to 100..260 cm tall, one plate per block height."""
    frame = cut_corners(-64, 64, 30, 122, 13)
    parts = [
        rail('back', -75, 75, [(0, 0), (12.8, 0), (12.8, 150), (0, 150)], FRAME),
        # Coping: returns over the top of the block, so cover has a drawn rim from above as well.
        rail('coping', -75, 75, [(-10, 158), (-10, 161.2), (-9, 162.2), (14, 162.2), (20, 156), (20, 141), (16.5, 137), (0, 137), (0, 158)], TEAM),
        rail('line', -66, 66, [(12, 129.4), (14.2, 129.4), (14.2, 132.2), (12, 132.2)], AMBER),
        rail('kick', -75, 75, [(0, 0), (20, 0), (20, 13), (15.5, 21), (0, 21)], DARK),
        surround('surround', frame, 11, 12, 18.6, PLATE, bevel=2.0),
        plate('inset', cut_corners(-50, 50, 44, 108, 9), 12, 15.0, PLATE, bevel=1.2),
    ]
    # The vent sits low in the recess, where the block's machinery would breathe.
    parts.append(plate('vent_back', cut_corners(-27, 27, 49, 71, 4), 14.5, 15.8, DARK, bevel=0.6))
    for k in range(3):
        z = 53.0 + 5.6 * k
        parts.append(rail('louvre', -22, 22, [(15, z), (18.0, z), (15.6, z + 3.8), (15, z + 3.8)], FRAME))
    # Half ribs at both ends: two plates side by side make one 14 cm rib over the joint.
    for s in (-1, 1):
        parts.append(rail('rib_foot', s * 71.5 - 3.5, s * 71.5 + 3.5, [(12, 21), (19, 21), (19, 128), (16, 134), (12, 134)], FRAME))
    for x in (-57.5, 57.5):
        for z in (47.0, 105.0):
            parts.append(bolt(x, 18.6, z))
    return parts


def platform_fascia():
    """200 cm of deck edge, 58 cm tall. On a 40 cm walkway slab the game shortens it to fit."""
    parts = [
        rail('back', -100, 100, [(0, -54), (12.8, -54), (12.8, -4), (0, -4)], FRAME),
        rail('lip', -100, 100, [(-9, -1), (-9, 1.4), (-8, 2.4), (14, 2.4), (20, -3.6), (20, -12), (15.5, -17), (0, -17), (0, -1)], TEAM),
        rail('line', -97, 97, [(12, -22.4), (14.0, -22.4), (14.0, -20), (12, -20)], AMBER),
        rail('flange', -100, 100, [(0, -58), (9, -58), (19, -50), (19, -46.5), (16.5, -44), (0, -44)], DARK),
    ]
    for s in (-1, 1):
        parts.append(plate('plate', cut_corners(*sorted((s * 11, s * 89)), -43, -26, 4), 12, 17.0, PLATE, bevel=1.4))
        parts.append(plate('tread', cut_corners(*sorted((s * 24, s * 76)), -38.5, -30.5, 2), 16.5, 18.2, FRAME, bevel=0.7))
    for x in (-100 + 6.5, 0, 100 - 6.5):
        parts.append(post('bracket', x, 13, -51, -14, 12, 19.6, FRAME, bevel=2.4))
        parts.append(bolt(x, 19.6, -27, 2.1, 1.2))
        parts.append(bolt(x, 19.6, -40, 2.1, 1.2))
    return parts


def wall_buttress():
    """A 160 x 380 cm course of a pilaster, 23 cm deep. Courses stack: a foot and a head meet as one bevelled joint. It has no
    amber: a pillar shows a dozen of these at once, and the quiet ones have to stay quiet."""
    parts = [
        rail('back', -72, 72, [(0, 0), (15, 0), (15, 380), (0, 380)], FRAME),
        rail('foot', -80, 80, [(0, 0), (23, 0), (23, 11), (17, 19), (0, 19)], DARK, tip=3.0),
        rail('head', -80, 80, [(0, 361), (17, 361), (23, 368), (23, 380), (0, 380)], FRAME, tip=3.0),
        # The trim cap under each joint carries the team finish across the pillar.
        rail('cap', -74, 74, [(0, 345), (17, 345), (21, 348.5), (21, 357), (18, 361), (0, 361)], TEAM, tip=2.0),
        rail('belt', -62, 62, [(14, 268), (18, 268), (20, 270), (20, 278), (18, 280), (14, 280)], PLATE),
    ]
    for s in (-1, 1):
        parts.append(post('flange', s * 70, 20, 17, 347, 0, 20.5, PLATE, bevel=4.0))
        parts.append(post('strake', s * 70, 7, 60, 300, 19.5, 22.6, FRAME, foot=6.0, bevel=1.2))
    parts.append(surround('bay', cut_corners(-55, 55, 30, 260, 14), 9, 14, 18.5, PLATE, bevel=1.8))
    parts.append(plate('bay_plate', cut_corners(-41, 41, 46, 244, 10), 14, 16.6, DARK, bevel=1.0))
    parts.append(surround('upper', cut_corners(-55, 55, 288, 336, 9), 7, 14, 18.0, PLATE, bevel=1.5))
    # The ship's purple, once per course and never lit.
    parts.append(plate('inlay', cut_corners(-38, 38, 305, 319, 4), 14, 16.2, PURPLE, bevel=0.8))
    for s in (-1, 1):
        parts.append(post('fin', s * 14, 6, 60, 230, 15.5, 19.0, FRAME, foot=6.0, bevel=1.0))
        for z in (90, 200):
            parts.append(bolt(s * 50.2, 18.5, z))
    return parts


def corner_cap():
    """A 160 cm tall bumper on an outside corner, reaching 19 cm back along both faces and 22 cm out."""
    guard = [(-17, -17), (18.5, -17), (20, -15.5), (20, 8), (8, 20), (-15.5, 20), (-17, 18.5)]
    coping = [(-19, -19), (20, -19), (22, -17), (22, 9), (9, 22), (-17, 22), (-19, 20)]
    parts = [
        upright('post', guard, [(0, 0), (150, 0)], FRAME),
        upright('coping', coping, [(135, -3), (139, 0), (156.5, 0), (162.4, -5)], TEAM),
        upright('kick', coping, [(0, 0), (14, 0), (22, -2)], DARK),
        upright('guard_low', coping, [(28, -2), (31, 0), (68, 0), (71, -2)], PLATE),
        upright('guard_high', coping, [(76, -2), (79, 0), (116, 0), (119, -2)], PLATE),
    ]

    # On the chamfer: a conduit between two brackets, and the lit line carried round from the plates on both sides.
    def chamfer(a, out, z):
        """A point a cm along the chamfer's face and out cm in front of it."""
        h = math.sqrt(0.5)
        return 15.5 + (-a + out) * h, 15.5 + (a + out) * h, z

    parts.append(solid('conduit', [[chamfer(1.9 * math.cos(math.pi * k / 3), 1.4 + 1.9 * math.sin(math.pi * k / 3), z) for k in range(6)]
                                   for z in (20, 126)], DARK))
    for z in (40, 92):
        parts.append(solid('bracket', [[chamfer(a, out, z + dz) for a, out in ((-4.6, -2), (4.6, -2), (4.6, 2.2), (3, 4), (-3, 4), (-4.6, 2.2))]
                                       for dz in (0, 9)], FRAME))
    parts.append(upright('line', [(-16, -16), (20.6, -16), (20.6, 8.3), (8.3, 20.6), (-16, 20.6)], [(129.4, 0), (132.2, 0)], AMBER))
    return parts


PIECES = {'RampStringer': ramp_stringer, 'CoverArmor': cover_armor, 'PlatformFascia': platform_fascia,
          'WallButtress': wall_buttress, 'CornerCap': corner_cap}


def main():
    OUT.mkdir(parents=True, exist_ok=True)
    if set(PIECES) != set(rules.LIMITS):
        raise RuntimeError('check_keel_loop5_struct_kit.py and this script list different pieces')
    lines, total = [], 0
    for short, build in PIECES.items():
        sb_kit.reset_scene()
        parts = build()
        bpy.context.view_layer.update()
        for part in parts:
            if signed_volume(part) <= 0.0:
                raise RuntimeError(f'{short}: part {part.name} is inside out')
        obj = sb_kit.join(rules.PREFIX + short, parts)
        box_uvs(obj)
        if any(p.area < 1e-3 for p in obj.data.polygons):
            raise RuntimeError(f'{short}: degenerate faces')
        tris = sb_kit.triangle_count(obj)
        problems = rules.shape_problems(short, [tuple(v.co) for v in obj.data.vertices], tris)
        if problems:
            raise RuntimeError('; '.join(problems))
        total += tris
        # import_map_art.py reads this format: "<name>: ... X a..b Y c..d Z e..f, slots M_A, M_B".
        lines.append(f'{obj.name}: {tris} tris, {len(obj.data.vertices)} verts, {sb_kit.bounds(obj)}, slots '
                     + ', '.join(m.name for m in obj.data.materials))
        sb_kit.export_fbx(str(OUT / (obj.name + '.fbx')), [obj])
        print(lines[-1])
    if total > rules.KIT_TRIS:
        raise RuntimeError(f'{total} triangles in the kit, over {rules.KIT_TRIS}')
    with open(OUT / 'keel_loop5_struct_kit_report.txt', 'w', encoding='utf-8', newline='\n') as report:
        report.write('\n'.join(lines) + '\n')
    print(f'Kit: {total} triangles')


if __name__ == '__main__':
    main()
