"""Keel's six signature artifacts: one silhouette per zone, so a player can name the room from a glance at the ceiling.

Original designs for this ship (docs/KEEL_ARTIFACTS.md). Visual only: every piece hangs, or sits on a wall, above the
highest point a player's head can reach there (Tools/check_keel_artifacts.py checks that against the map data).

  Keelstone    Cradle      the ship's first-laid keel, hung over the pod: two blades, a lamp eye, a cage of bare ribs
  Tourniquet   Breach      a damage-control clamp holding the torn centre rib together: two crescent jaws on rams
  Choir        Galleries   the reactor's resonator stack: nine pipes in an arch on the hull behind the ring
  Astrolabe    Bridges     three tilted navigation rings round a spindle, under the command canopy
  Semaphore    Approach    a signal yard between the deck's two pillars: a lit eye and six hinged vanes
  MooringWinch Docks       a cable drum between two cheeks, with a docking grapple on its falls

Units: 1 Blender unit = 1 cm in Unreal mesh space, like sb_kit. Pivots sit on the mount (ceiling, wall or lens), so the
game places each piece at a plain coordinate. 600-2200 triangles each; slots M_HullPlate, M_HullFrame, M_HullAmber (and
M_ShellLamp on two), all existing palette colours, so nothing is added to palette.json.

Run: Tools/BuildKeelArtifacts.ps1, or
  blender --background --factory-startup --python-exit-code 1 --python Art/blender/build_keel_artifacts.py
Writes Art/Export/MapKit/SM_SB_Kit_KeelArtifact_<Name>.fbx and keel_artifacts_report.txt. Import: ImportKeelArtifacts.bat.
"""
import math
import os
from pathlib import Path
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
sys.path.insert(1, os.path.join(os.path.dirname(os.path.abspath(__file__)), '../../Tools'))
import bpy  # noqa: E402,F401  (first: registers bmesh and mathutils)
import bmesh  # noqa: E402
from mathutils import Matrix, Vector  # noqa: E402

import check_keel_artifacts as placing  # noqa: E402
import sb_kit  # noqa: E402

ROOT = Path(__file__).resolve().parents[2]
OUT = ROOT / 'Art/Export/MapKit'
PREFIX = 'SM_SB_Kit_KeelArtifact_'
MIN_TRIS, MAX_TRIS = 600, 2200
PLATE, FRAME, AMBER, LAMP = 'HullPlate', 'HullFrame', 'HullAmber', 'ShellLamp'
# The importer already owns this colour (build_keel_depth.py); only the preview here needs the value.
sb_kit.PALETTE.setdefault(LAMP, ((1.00, 0.86, 0.68), 0.0, 0.3, 1.8))


# ---- Helpers --------------------------------------------------------------------------------------------------------
def solid(name, sections, mat, smooth=False, closed_path=False):
    """Closed loft through equal-length rings of points (flat shaded unless smooth): capped, or looped if closed_path."""
    bm = bmesh.new()
    rings = [[bm.verts.new(p) for p in ring] for ring in sections]
    count = len(rings[0])
    for a, b in zip(rings, rings[1:] + ([rings[0]] if closed_path else [])):
        for i in range(count):
            j = (i + 1) % count
            bm.faces.new((a[i], a[j], b[j], b[i]))
    if not closed_path:
        bm.faces.new(rings[0])
        bm.faces.new(list(reversed(rings[-1])))
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
    mesh = bpy.data.meshes.new(name)
    bm.to_mesh(mesh)
    bm.free()
    obj = sb_kit._link(name, mesh)
    for polygon in mesh.polygons:
        polygon.use_smooth = smooth
    obj.data.materials.append(sb_kit.material(mat))
    return obj


def box(name, center, size, mat, bevel=3.0):
    return sb_kit.box(name, center, size, mat, bevel=bevel)


def tube(name, center, radius, length, mat, axis='Z', verts=12, radius2=None):
    return sb_kit.cyl(name, center, radius, length, mat, axis=axis, verts=verts, bevel=0, radius2=radius2)


def rod(name, a, b, radius, mat, verts=8):
    """A round bar between two points."""
    a, b = Vector(a), Vector(b)
    obj = tube(name, (0, 0, 0), radius, (b - a).length, mat, verts=verts)
    obj.data.transform(Matrix.Translation((a + b) * 0.5) @ Vector((0, 0, 1)).rotation_difference(b - a).to_matrix().to_4x4())
    return obj


def horn(name, path, widths, depths, mat, x=0.0):
    """A curved member in the YZ plane along path [(y, z)]: X width and in-plane depth per point, with the inner side
    (left of the direction of travel) cut to a narrower face, so the chamfers catch light along the whole curve."""
    points = [Vector((0.0, y, z)) for y, z in path]
    sections = []
    for i, point in enumerate(points):
        along = (points[min(i + 1, len(points) - 1)] - points[max(i - 1, 0)]).normalized()
        side = Vector((0.0, -along.z, along.y))
        w, d = widths[i] * 0.5, depths[i] * 0.5
        sections.append([point + Vector((x + dx, 0, 0)) + side * ds for dx, ds in
                         ((-w, -d), (w, -d), (w, d * 0.3), (w * 0.5, d), (-w * 0.5, d), (-w, d * 0.3))])
    return solid(name, sections, mat)


def band(name, inner, outer, height, mat, segments=24, turn=None, center=(0, 0, 0)):
    """A flat ring of rectangular section round Z, then turned by a matrix and moved to center."""
    sections = []
    for i in range(segments):
        a = 2.0 * math.pi * i / segments
        c, s = math.cos(a), math.sin(a)
        sections.append([(r * c, r * s, z) for r, z in ((inner, -height / 2), (outer, -height / 2), (outer, height / 2), (inner, height / 2))])
    obj = solid(name, sections, mat, closed_path=True)
    obj.data.transform(Matrix.Translation(Vector(center)) @ (turn or Matrix.Identity(4)))
    return obj


def mirror_y(obj):
    """A copy reflected across Y = 0, faces still pointing out."""
    copy = obj.copy()
    copy.data = obj.data.copy()
    bpy.context.scene.collection.objects.link(copy)
    copy.data.transform(Matrix.Scale(-1.0, 4, Vector((0, 1, 0))))
    copy.data.flip_normals()
    return copy


def box_uvs(obj, scale=1.0 / 400.0):
    """UV0 by box projection at 1 UV = 4 m, the shell kit's density."""
    mesh = obj.data
    layer = mesh.uv_layers[0] if mesh.uv_layers else mesh.uv_layers.new(name='UVMap')
    for polygon in mesh.polygons:
        x, y, z = (abs(c) for c in polygon.normal)
        u, v = (0, 1) if z >= x and z >= y else (1, 2) if x >= y else (0, 2)
        for loop in polygon.loop_indices:
            co = mesh.vertices[mesh.loops[loop].vertex_index].co
            layer.data[loop].uv = (co[u] * scale, co[v] * scale)


def signed_volume(obj):
    """Positive when the faces point outward."""
    total = 0.0
    for polygon in obj.data.polygons:
        vs = [obj.data.vertices[i].co for i in polygon.vertices]
        for b, c in zip(vs[1:], vs[2:]):
            total += vs[0].dot(b.cross(c)) / 6.0
    return total


# ---- Pieces ---------------------------------------------------------------------------------------------------------
def keelstone():
    """Pivot at the rails' top, which the game sinks 28 cm into the ceiling over the pod's middle. Nothing within 480 cm of
    the long axis hangs lower than 270 cm (a lift rider or a Power Jump off the pod tops out at 1224, this ends at 1258);
    the rib tips drop further, but outside the pod."""
    parts = []

    def depth(x):   # the blade's drop under the ceiling: deep at the eye, shallow at the ends
        return 262.0 - 172.0 * ((abs(x) - 135.0) / 725.0) ** 1.4

    for side in (-1.0, 1.0):
        stations = [side * x for x in (135.0, 260.0, 400.0, 560.0, 720.0, 860.0)]
        blade, shoe = [], []
        for x in stations:
            d, w = depth(x), 46.0 - 20.0 * (abs(x) - 135.0) / 725.0
            blade.append([(x, y, z) for y, z in ((-w, -20), (-w, -20 - 0.36 * (d - 20)), (-9, -d + 8), (9, -d + 8), (w, -20 - 0.36 * (d - 20)), (w, -20))])
            shoe.append([(x, y, z) for y, z in ((-5, -d + 9), (-5, -d), (5, -d), (5, -d + 9))])
        parts.append(solid('blade', blade, PLATE))
        parts.append(solid('shoe', shoe, AMBER))
        parts.append(box('rail', (side * 480.0, 0, -12.0), (700.0, 150.0, 24.0), FRAME, bevel=5))
        # Bare ribs, in pairs, clear of the pod's ceiling struts (x +-460, y +-430).
        for x, reach, drop in ((215.0, 1.0, 1.0), (340.0, 0.97, 0.95), (585.0, 0.86, 0.78), (710.0, 0.68, 0.52)):
            path = [(28, -128), (150, -84), (320, -74), (470, -118), (572, -212), (628, -345)]
            path = [(y * reach, -60.0 + (z + 60.0) * drop) for y, z in path]
            rib = horn('rib', list(reversed(path)), [16, 26, 34, 38, 36, 30], [14, 28, 40, 46, 48, 48], PLATE, x=side * x)
            tip_y, tip_z = path[-1]
            tip = box('tip', (side * x, tip_y - 1.0, tip_z + 2.0), (19.0, 15.0, 18.0), AMBER, bevel=0)
            parts += [rib, mirror_y(rib), tip, mirror_y(tip)]
        for y in (-318.0, 318.0):
            parts.append(box('stringer', (side * 460.0, y, -66.0), (560.0, 16.0, 12.0), FRAME, bevel=0))
    # The eye: an open collar under the Cradle's own ceiling lamp, so that lamp shines down through the keel.
    parts.append(band('collar', 112.0, 158.0, 78.0, PLATE, segments=16, center=(0, 0, -212.0)))
    parts.append(band('iris', 104.0, 113.0, 10.0, AMBER, segments=16, center=(0, 0, -236.0)))
    for sx in (-1, 1):
        for sy in (-1, 1):
            parts.append(rod('stay', (sx * 96.0, sy * 96.0, -178.0), (sx * 150.0, sy * 60.0, -18.0), 9.0, FRAME, verts=6))
    return parts


def tourniquet():
    """Pivot on the ceiling, 50 cm off the torn centre rib's anchor toward the band wall (Breach). Jaws in the YZ plane,
    so both ends of the lane see the full claw. The rib hangs off centre (local y -32..83 where the pads meet it) and a
    ceiling lamp burns at local y -250, so the two jaws differ: each is drawn from its own hinge to its own pad."""
    parts = []
    for side, hinge, grip, ram in ((-1.0, 345.0, 34.0, 158.0), (1.0, 296.0, 86.0, 196.0)):
        reach = hinge - grip   # all measured outward from Y = 0 on this jaw's side
        path = [(hinge, -150), (hinge + 50, -232), (hinge + 48, -322), (grip + reach * .80, -400), (grip + reach * .46, -432),
                (grip + reach * .18, -412), (grip + 14, -352)]
        out = list(reversed(path))
        jaw_bottom = next(z for y, z in path if y <= ram + 60)
        half = [horn('jaw', out, [92, 84, 88, 100, 112, 118, 104], [40, 54, 62, 70, 76, 76, 64], PLATE)]
        # Amber load line inlaid on both faces of the jaw: the crescent reads from either end of the Breach.
        for x in (-1.0, 1.0):
            half.append(horn('load_line', out[1:6], [6] * 5, [9, 10, 11, 12, 10], AMBER, x=x * 56.0))
        half += [
            tube('hinge', (0, hinge, -150), 44, 156, FRAME, axis='X', verts=14),
            tube('hinge_cap', (0, hinge, -150), 24, 172, PLATE, axis='X', verts=10),
            box('foot', (0, hinge, -10), (210, 76, 20), FRAME, bevel=4),
            box('clevis', (70, hinge, -76), (20, 70, 128), FRAME, bevel=4),
            box('clevis', (-70, hinge, -76), (20, 70, 128), FRAME, bevel=4),
            # The ram that keeps the jaw shut: ceiling shoe, barrel, collar, polished rod down onto the jaw.
            box('ram_shoe', (0, ram, -10), (96, 60, 20), FRAME, bevel=3),
            rod('ram_barrel', (0, ram, -16), (0, ram, -230), 26, PLATE, verts=12),
            rod('ram_collar', (0, ram, -212), (0, ram, -240), 33, FRAME, verts=12),
            rod('ram_rod', (0, ram, -230), (0, ram, jaw_bottom + 10), 14, FRAME, verts=10),
            box('pad', (0, grip + 14, -340), (168, 26, 92), FRAME, bevel=5),
        ]
        for z in (-372.0, -340.0, -308.0):
            half.append(box('tooth', (0, grip + 1, z), (150, 12, 14), PLATE, bevel=3))
        parts += half if side > 0 else [mirror_y(part) for part in half]
        if side < 0:
            for part in half:
                bpy.data.objects.remove(part, do_unlink=True)
    for x in (-78.0, 78.0):
        parts.append(box('tie', (x, -24.5, -112), (12, 641, 16), FRAME, bevel=0))
    return parts


def choir():
    """Pivot on the hull at the bottom centre, +Y out into the Galleries. Nine pipes, 155 cm deep at most."""
    parts = []
    outline = [(-430, 0), (430, 0), (505, 70), (505, 400), (310, 742), (-310, 742), (-505, 400), (-505, 70)]
    parts.append(solid('back', [[(x, y, z) for x, z in outline] for y in (0.0, 34.0)], FRAME))
    rim = [(x * 0.94, 24 + z * 0.94) for x, z in outline]
    parts.append(solid('field', [[(x, y, z) for x, z in rim] for y in (30.0, 42.0)], PLATE))
    for index in range(-4, 5):
        x, rank = index * 104.0, abs(index)
        foot, top = 58.0 + rank * 26.0, 768.0 - rank * rank * 21.0
        radius = 40.0 - rank * 2.0
        y = 92.0
        parts.append(tube('pipe', (x, y, (foot + 56 + top) / 2), radius, top - foot - 56, PLATE, verts=12))
        parts.append(tube('boot', (x, y, foot + 28), 14, 56, FRAME, verts=12, radius2=radius))
        parts.append(tube('crown', (x, y, top + 5), radius + 6, 22, FRAME, verts=12, radius2=radius - 4))
        # The mouth: a lit slot under a hooded lip, like a voiced pipe. The game breathes these (MI_SB_KeelPulse).
        mouth = foot + 132.0
        parts.append(box('mouth', (x, y + radius - 3, mouth), (36, 10, 118), AMBER, bevel=0))
        parts.append(solid('lip', [[(x + dx, y + radius - 6, mouth + 58), (x + dx, y + radius + 20, mouth + 58), (x + dx, y + radius - 2, mouth + 96)]
                                   for dx in (-26.0, 26.0)], FRAME))
    for z, half in ((352.0, 460.0), (462.0, 400.0)):
        parts.append(box('clamp', (0, 74, z), (2 * half, 84, 24), FRAME, bevel=4))
    parts.append(box('manifold', (0, 66, 24), (800, 72, 44), FRAME, bevel=8))
    return parts


def astrolabe():
    """Pivot on the canopy's lens over the bridge flag. Drawn at 320 cm radius, built at three quarters of that: the rim
    stays 59 cm inside the Overwatch landing's edge and the lowest point level with the eyes of a player jumping off it."""
    parts = []
    middle = Vector((0, 0, -88.0))
    outer_turn = Matrix.Rotation(math.radians(11), 4, 'Y')
    mid_turn = Matrix.Rotation(math.radians(-15), 4, 'X')
    inner_turn = Matrix.Rotation(math.radians(45), 4, 'Z') @ Matrix.Rotation(math.radians(25), 4, 'X')
    parts.append(band('limb', 280, 320, 26, PLATE, segments=32, turn=outer_turn, center=middle))
    parts.append(band('limb_line', 273, 281, 7, AMBER, segments=32, turn=outer_turn, center=middle))
    parts.append(band('ecliptic', 192, 224, 20, FRAME, segments=28, turn=mid_turn, center=middle))
    parts.append(band('horizon', 112, 136, 16, PLATE, segments=24, turn=inner_turn, center=middle))

    def on(turn, radius, degrees):
        a = math.radians(degrees)
        return middle + turn @ Vector((radius * math.cos(a), radius * math.sin(a), 0.0))

    # Graduations stand on the limb; three bodies ride the rings, the brightest on the ecliptic.
    for index in range(12):
        mark = box('mark', (301, 0, 17), (28, 8 if index % 3 else 18, 14), FRAME, bevel=0)
        mark.data.transform(Matrix.Translation(middle) @ outer_turn @ Matrix.Rotation(math.radians(index * 30 + 15), 4, 'Z'))
        parts.append(mark)
    for turn, radius, degrees, size, mat in ((mid_turn, 212, 118, 19, LAMP), (outer_turn, 303, 232, 23, PLATE), (inner_turn, 127, 20, 14, LAMP)):
        at = on(turn, radius, degrees)
        parts.append(solid('body', [[at + Vector((r * math.cos(k * math.pi / 4), r * math.sin(k * math.pi / 4), h)) for k in range(8)]
                                    for r, h in ((size * .45, -size), (size, -size * .4), (size, size * .4), (size * .45, size))], mat))
    # Trunnions carry each ring on the next one in; the alidade sweeps across all three.
    for turn, a, b, degrees in ((outer_turn, 222, 288, 90), (outer_turn, 222, 288, 270), (mid_turn, 134, 202, 0), (mid_turn, 134, 202, 180),
                                (inner_turn, 40, 120, 90), (inner_turn, 40, 120, 270)):
        parts.append(rod('trunnion', on(turn, a, degrees), on(turn, b, degrees), 7, FRAME, verts=6))
    alidade = solid('alidade', [[(x, y, z) for y, z in ((-w, 12), (w, 12), (w * .5, 24), (-w * .5, 24))] for x, w in ((-262, 4), (-60, 17), (60, 17), (262, 4))], PLATE)
    alidade.data.transform(Matrix.Translation(middle) @ outer_turn @ Matrix.Rotation(math.radians(38), 4, 'Z'))
    parts.append(alidade)
    parts.append(solid('spindle', [[(r * math.cos(k * math.pi / 4), r * math.sin(k * math.pi / 4), z) for k in range(8)]
                                   for r, z in ((10, -160), (34, -122), (48, -92), (48, -80), (32, -54), (15, -40), (15, -12), (58, -8), (58, 6))], FRAME))
    parts.append(band('equator', 46, 52, 7, AMBER, segments=16, center=(0, 0, -86)))
    for part in parts:
        part.data.transform(Matrix.Scale(0.75, 4))
    return parts


def semaphore():
    """Pivot at the eye's centre, between the two deck pillars (their inner faces stand at local y +-400..422). The full
    shape faces along X: the deck's line of travel."""
    parts = []
    yard = [[(x, y, z) for x, z in ((-w, 86 - h), (w, 86 - h), (w * 1.25, 86), (w, 86 + h), (-w, 86 + h), (-w * 1.25, 86))]
            for y, w, h in ((-428, 16, 20), (-150, 26, 34), (150, 26, 34), (428, 16, 20))]
    parts.append(solid('yard', yard, PLATE))
    parts.append(box('jackstay', (0, 0, 156), (20, 790, 14), FRAME, bevel=0))
    for y in (-330.0, -210.0, 210.0, 330.0):
        parts.append(rod('strut', (0, y, 100), (0, y + (44 if y < 0 else -44), 152), 7, FRAME, verts=6))
    for y in (-412.0, 412.0):
        parts.append(box('socket', (0, y, 98), (110, 30, 150), FRAME, bevel=8))
    for y in (-96.0, 96.0):
        parts.append(box('hanger', (0, y, 172), (34, 30, 76), FRAME, bevel=4))
    # The eye: a heavy collar round a dark disc, split by one tall lit slot through both faces.
    upright = Matrix.Rotation(math.radians(90), 4, 'Y')
    parts.append(band('collar', 112, 160, 84, PLATE, segments=16, turn=upright))
    parts.append(tube('disc', (0, 0, 0), 116, 34, FRAME, axis='X', verts=16))
    parts.append(box('slot', (0, 0, 0), (46, 20, 176), AMBER, bevel=0))
    for z in (-50.0, 50.0):
        parts.append(box('slot_bar', (0, 0, z), (54, 120, 14), FRAME, bevel=2))
    for side in (-1.0, 1.0):
        for y, length, lean in ((206.0, 236.0, 7.0), (286.0, 196.0, 17.0), (360.0, 150.0, 27.0)):
            turn = Matrix.Translation(Vector((0, side * y, 62))) @ Matrix.Rotation(math.radians(side * lean), 4, 'X')
            outline = [(-15, 0), (15, 0), (33, -44), (33, -length + 34), (0, -length), (-33, -length + 52), (-33, -44)]
            vane = solid('vane', [[(x, side * py, pz) for py, pz in outline] for x in (-9.0, 9.0)], PLATE)
            spine = box('vane_spine', (0, 0, -length * 0.45), (28, 12, length * 0.66), FRAME, bevel=2)
            tip = box('vane_tip', (0, side * 16, -length + 46), (21, 20, 9), LAMP, bevel=0)
            pin = tube('pin', (0, 0, 0), 17, 48, FRAME, axis='X', verts=10)
            for part in (vane, spine, tip, pin):
                part.data.transform(turn)
                parts.append(part)
    return parts


def mooring_winch():
    """Pivot on the dock ceiling over the drum. Clear of the shell bays' haunches, which fill 3.6 m out from each wall."""
    parts = []
    for y in (-150.0, 150.0):
        parts.append(box('rail', (0, y, -13), (720, 54, 26), FRAME, bevel=5))
    drum_z = -196.0
    parts.append(tube('drum', (0, 0, drum_z), 100, 390, FRAME, axis='X', verts=16))
    for index in range(7):
        parts.append(tube('wrap', ((index - 3) * 47.0, 0, drum_z), 120, 39, PLATE if index % 2 == 0 else FRAME, axis='X', verts=16))
    for x in (-180.0, 180.0):
        parts.append(tube('flange', (x, 0, drum_z), 158, 20, PLATE, axis='X', verts=20))
    for side in (-1.0, 1.0):
        cheek = [(-190, -24), (190, -24), (176, -70), (64, -262), (34, -286), (-34, -286), (-64, -262), (-176, -70)]
        parts.append(solid('cheek', [[(side * 226.0 + dx, y, z) for y, z in cheek] for dx in (-17.0, 17.0)], PLATE))
        parts.append(tube('bearing', (side * 250.0, 0, drum_z), 58, 40, FRAME, axis='X', verts=14))
    # Motor on one end, brake disc with its amber band on the other.
    parts.append(tube('motor', (316, 0, drum_z), 82, 100, PLATE, axis='X', verts=14))
    parts.append(tube('motor_band', (322, 0, drum_z), 86, 16, AMBER, axis='X', verts=14))
    parts.append(tube('motor_cap', (372, 0, drum_z), 82, 26, FRAME, axis='X', verts=14, radius2=54))
    parts.append(tube('brake', (-292, 0, drum_z), 104, 30, FRAME, axis='X', verts=16))
    parts.append(tube('brake_band', (-309, 0, drum_z), 74, 12, AMBER, axis='X', verts=16))
    parts.append(tube('brake_hub', (-318, 0, drum_z), 64, 24, PLATE, axis='X', verts=16, radius2=46))
    parts.append(box('caliper', (-292, 0, drum_z + 104), (56, 74, 44), PLATE, bevel=5))
    # Two falls to the grapple block, and the grapple's four hooked fingers.
    for x in (-47.0, 47.0):
        parts.append(rod('fall', (x, 118, drum_z), (x, 118, -372), 7, FRAME, verts=6))
    parts.append(box('block', (0, 118, -378), (196, 96, 58), PLATE, bevel=10))
    parts.append(box('block_line', (0, 118, -378), (146, 99, 9), AMBER, bevel=0))
    for turn in (0.0, 90.0):
        for side in (-1.0, 1.0):
            finger = horn('finger', [(16, -518), (62, -496), (88, -452), (68, -402)], [14, 28, 36, 42], [12, 24, 32, 34], FRAME)
            finger.data.transform(Matrix.Translation(Vector((0, 118, 0))) @ Matrix.Rotation(math.radians(turn + (180 if side < 0 else 0)), 4, 'Z'))
            parts.append(finger)
    return parts


PIECES = (('Keelstone', keelstone), ('Tourniquet', tourniquet), ('Choir', choir), ('Astrolabe', astrolabe),
          ('Semaphore', semaphore), ('MooringWinch', mooring_winch))


def main():
    OUT.mkdir(parents=True, exist_ok=True)
    lines, tables = [], placing.pieces()
    for short, build in PIECES:
        sb_kit.reset_scene()
        parts = build()
        bpy.context.view_layer.update()
        for part in parts:
            if signed_volume(part) <= 0.0:
                raise RuntimeError(f'{short}: part {part.name} is inside out')
        obj = sb_kit.join(PREFIX + short, parts)
        box_uvs(obj)
        triangles = sb_kit.triangle_count(obj)
        if not MIN_TRIS <= triangles <= MAX_TRIS:
            raise RuntimeError(f'{short}: {triangles} triangles, outside {MIN_TRIS}-{MAX_TRIS}')
        if any(p.area < 1e-3 for p in obj.data.polygons):
            raise RuntimeError(f'{short}: degenerate faces')
        # The clearances in ShieldbreakKeelArtifacts.cpp hold for these volumes only.
        for vertex in obj.data.vertices:
            if not any(all(low[i] <= vertex.co[i] <= high[i] for i in range(3)) for low, high in tables[short][0]):
                raise RuntimeError(f'{short}: vertex {tuple(vertex.co)} leaves the volumes declared in ShieldbreakKeelArtifacts.cpp')
        # import_map_art.py reads this format: "<name>: ... X a..b Y c..d Z e..f, slots M_A, M_B".
        lines.append(f'{obj.name}: {triangles} tris, {len(obj.data.vertices)} verts, {sb_kit.bounds(obj)}, slots '
                     + ', '.join(m.name for m in obj.data.materials))
        sb_kit.export_fbx(str(OUT / (obj.name + '.fbx')), [obj])
        print(lines[-1])
    with open(OUT / 'keel_artifacts_report.txt', 'w', encoding='utf-8', newline='\n') as report:
        report.write('\n'.join(lines) + '\n')


if __name__ == '__main__':
    main()
