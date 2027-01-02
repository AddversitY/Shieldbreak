"""Keel loop 4: the gravity lifts' floor emitter, in place of the engine cylinder disc and its 4 m cyan pole.

Original design (docs/KEEL_LOOP4_ARTIFACTS.md). GravLiftPad is a chamfered floor ring round a shallow turbine, with six
low fins that carry a lit chevron pointing up. The fin at +X is taller and has two chevrons: the game turns +X toward the
place the lift throws you. Nothing stands over the middle, so the pad never covers a target.

Units: 1 Blender unit = 1 cm in Unreal mesh space, like sb_kit. The pivot is on the floor at the centre. Slots are existing
palette colours: M_HullPlate, M_HullFrame, M_HullAmber. Visual only; the lift's own trigger box does the work.

Run: Tools/BuildKeelLoop4Artifacts.ps1, or
  blender --background --factory-startup --python-exit-code 1 --python Art/blender/build_keel_loop4_artifacts.py
Writes Art/Export/MapKit/SM_SB_Kit_KeelLoop4_<Name>.fbx and keel_loop4_artifacts_report.txt.
Import: ImportKeelLoop4Artifacts.bat. Add `-- --preview <file.png>` for a draft render instead of the export.
"""
import math
import os
from pathlib import Path
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
sys.path.insert(1, os.path.join(os.path.dirname(os.path.abspath(__file__)), '../../Tools'))
import bpy  # noqa: E402  (first: registers bmesh and mathutils)
from mathutils import Matrix, Vector  # noqa: E402

import check_keel_loop4_artifacts as rules  # noqa: E402
import sb_kit  # noqa: E402
from build_keel_artifacts import AMBER, FRAME, PLATE, box_uvs, signed_volume, solid  # noqa: E402

OUT = Path(__file__).resolve().parents[2] / 'Art/Export/MapKit'
FINS = 6
VANES = 8


# ---- Helpers --------------------------------------------------------------------------------------------------------
def polar(radius, angle, z):
    return (radius * math.cos(angle), radius * math.sin(angle), z)


def turned(name, profile, mat, sides):
    """A capped part turned round Z: profile [(radius, z)] from the bottom up."""
    return solid(name, [[polar(r, 2 * math.pi * k / sides, z) for k in range(sides)] for r, z in profile], mat)


def ring(name, profile, mat, segments):
    """A closed ring round Z with the section profile [(radius, z)]."""
    return solid(name, [[polar(r, 2 * math.pi * k / segments, z) for r, z in profile] for k in range(segments)], mat, closed_path=True)


def place(part, matrix):
    part.data.transform(matrix)
    return part


# ---- Pieces ---------------------------------------------------------------------------------------------------------
def fin(angle, height, chevrons):
    """A house-shaped blade across the ring's radius, leaning out, with lit chevrons that show on both faces."""
    parts = [solid('fin', [[(x, y, z) for y, z in ((-15, 0), (15, 0), (15, height - 8), (0, height), (-15, height - 8))]
                           for x in (-2.5, 2.5)], FRAME)]
    for k in range(chevrons):
        top = height - 4.5 - 6.5 * k
        parts.append(solid('chevron', [[(x, y, z + dz) for x, dz in ((-3.3, 0), (3.3, 0), (3.3, 2.6), (-3.3, 2.6))]
                                       for y, z in ((-11.0, top - 8.1), (0.0, top - 2.6), (11.0, top - 8.1))], AMBER))
    stand = Matrix.Rotation(angle, 4, 'Z') @ Matrix.Translation(Vector((77.0, 0, 11.0))) @ Matrix.Rotation(math.radians(14), 4, 'Y')
    return [place(part, stand) for part in parts]


def grav_lift_pad():
    parts = [
        # The floor of the well hides the deck, so the turbine reads as sunk into it.
        turned('pan', [(63, 0), (63, 4.5)], FRAME, 12),
        ring('housing', [(60, 0), (90, 0), (90, 5), (82, 13), (65, 13)], PLATE, 24),
        turned('hub', [(24, 3), (24, 9), (13, 14)], PLATE, 8),
    ]
    for k in range(VANES):
        # Each vane sweeps round as it goes out, and is pitched like a fan blade.
        a, sweep = 2 * math.pi * k / VANES, math.radians(24)
        sections = []
        for radius, angle, half, low, high in ((20, a, math.radians(13), 5.0, 10.0), (63, a + sweep, math.radians(10), 5.0, 11.5)):
            sections.append([polar(radius, angle - half, low), polar(radius, angle + half, high - 1.6),
                             polar(radius, angle + half, high), polar(radius, angle - half, low + 1.6)])
        parts.append(solid('vane', sections, FRAME))
    for k in range(FINS):
        front = k == 0
        parts += fin(2 * math.pi * k / FINS, 19.0 if front else 15.0, 2 if front else 1)
        # The conduit: a thin lit arc let into the ring's top between each pair of fins.
        middle = 2 * math.pi * (k + 0.5) / FINS
        parts.append(solid('conduit', [[polar(r, middle + math.radians(d), z) for r, z in ((71.5, 12), (74.5, 12), (74.5, 13.8), (71.5, 13.8))]
                                       for d in (-15.0, 0.0, 15.0)], AMBER))
    return parts


PIECES = {'GravLiftPad': grav_lift_pad}


def preview(path):
    """A draft Cycles render on a dark floor, from a standing player's height at about 4 m."""
    scene = bpy.context.scene
    bpy.ops.mesh.primitive_plane_add(size=2000)
    bpy.context.object.data.materials.append(sb_kit.material('HullPlate'))
    for spot, power in (((-250, 300, 420), 9e5), ((350, 150, 300), 5e5)):
        light = bpy.data.objects.new('light', bpy.data.lights.new('light', 'AREA'))
        light.data.energy, light.data.size, light.location = power, 200, spot
        light.rotation_euler = (-Vector(spot)).to_track_quat('-Z', 'Y').to_euler()
        scene.collection.objects.link(light)
    camera = bpy.data.objects.new('camera', bpy.data.cameras.new('camera'))
    camera.location = (290, -230, 165)
    camera.rotation_euler = (Vector((0, 0, 8)) - camera.location).to_track_quat('-Z', 'Y').to_euler()
    camera.data.lens, camera.data.clip_end = 62, 5000
    scene.collection.objects.link(camera)
    scene.camera = camera
    scene.render.engine, scene.cycles.samples = 'CYCLES', 12
    scene.render.resolution_x, scene.render.resolution_y = 880, 560
    scene.render.filepath = path
    bpy.ops.render.render(write_still=True)


def main():
    OUT.mkdir(parents=True, exist_ok=True)
    options = sys.argv[sys.argv.index('--') + 1:] if '--' in sys.argv else []
    lines = []
    if set(PIECES) != set(rules.LIMITS):
        raise RuntimeError('check_keel_loop4_artifacts.py and this script list different pieces')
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
        problems = rules.shape_problems(short, [tuple(v.co) for v in obj.data.vertices], sb_kit.triangle_count(obj))
        if problems:
            raise RuntimeError('; '.join(problems))
        if options[:1] == ['--preview']:
            preview(os.path.abspath(options[1]))
            continue
        # import_map_art.py reads this format: "<name>: ... X a..b Y c..d Z e..f, slots M_A, M_B".
        lines.append(f'{obj.name}: {sb_kit.triangle_count(obj)} tris, {len(obj.data.vertices)} verts, {sb_kit.bounds(obj)}, slots '
                     + ', '.join(m.name for m in obj.data.materials))
        sb_kit.export_fbx(str(OUT / (obj.name + '.fbx')), [obj])
        print(lines[-1])
    if lines:
        with open(OUT / 'keel_loop4_artifacts_report.txt', 'w', encoding='utf-8', newline='\n') as report:
            report.write('\n'.join(lines) + '\n')


if __name__ == '__main__':
    main()
