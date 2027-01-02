"""Preview renders (Cycles CPU) of Keel's artifacts where the game hangs them, from the self-test's own cameras.

Everything shown is the exported FBX: the six artifacts, and the kit pieces each one has to sit beside. Placements and
cameras are read from ShieldbreakKeelArtifacts.cpp and the blocks from ShieldbreakMapsData.cpp with
the B1-B5 rework from ShieldbreakArena.cpp, so a preview cannot drift
from the code. Lighting and the plain wall material are stand-ins: judge shape, scale and clearance here, not the final look.

  blender --background --factory-startup --python-exit-code 1 --python Art/blender/render_keel_artifacts.py -- [--draft] [view ...]
--draft renders small and grainy, for a quick look. Views are camera names or prefixes (a01); none renders all of them. Writes docs/playtests/2027-01-02_keel_artifacts/.
"""
import math
import os
from pathlib import Path
import sys

sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), '../../Tools'))
import bpy
from mathutils import Matrix, Vector

import check_keel_artifacts as source

ROOT = Path(__file__).resolve().parents[2]
KIT = ROOT / 'Art/Export/MapKit'
SHOTS = ROOT / 'docs/playtests/2027-01-02_keel_artifacts'
CM = 0.01   # the scene is in metres, so light falloff is physical
LAMP = (1.0, 0.88, 0.74)

# The neighbours each view needs: (mesh, location, yaw, scale), as ShieldbreakArena.cpp places them.
SHELL = 'KeelShell_'
CONTEXT = [('AlienPod', (0, 0, 400), 0, 1), (SHELL + 'ReactorCrown', (0, -2800, 1500), 0, 1)]
CONTEXT += [(SHELL + 'VaultTruss', (x, 0, 1500), 0, 1) for x in (-3500, -1800, -1000, 1000, 1800, 3500)]
CONTEXT += [(SHELL + 'TornRib', (x, 2600, 1500), yaw, 1.6) for x, yaw in ((-1300, -14), (0, 4), (1300, 14))]
CONTEXT += [(SHELL + 'CommandCanopy', (side * 4300, 0, 1500), 0 if side < 0 else 180, 1) for side in (-1, 1)]
CONTEXT += [(SHELL + 'ReactorCell', (x, y, 0), 0, 1) for x, y in ((500, -2800), (250, -2367), (-250, -2367), (-500, -2800), (-250, -3233), (250, -3233))]
CONTEXT += [('AlienColumn_400x500x1150', (x, y, 350), 0, 1) for x in (-2100, 2100) for y in (-700, 700)]
CONTEXT += [(SHELL + 'TallColumn_400x300x1500', (x, 2710, 0), 0, 1) for x in (-1800, 1800)]
CONTEXT += [(SHELL + 'TallColumn_400x200x1500', (x, 2800, 0), 0, 1) for x in (-800, 800)]
CONTEXT += [(SHELL + 'TallColumn_300x300x1500', (x, -2710, 0), 0, 1) for x in (-2150, 2150)]
CONTEXT += [('KeelBrainTank', (-392, -3573, 562), 90, 1.13)]


def material(name, colour, metallic, roughness, glow=0.0):
    mat = bpy.data.materials.get('P_' + name) or bpy.data.materials.new('P_' + name)
    mat.use_nodes = True
    shader = mat.node_tree.nodes['Principled BSDF']
    shader.inputs['Base Color'].default_value = (*colour, 1)
    shader.inputs['Metallic'].default_value = metallic
    shader.inputs['Roughness'].default_value = roughness
    shader.inputs['Emission Color'].default_value = (*colour, 1)
    shader.inputs['Emission Strength'].default_value = glow
    return mat


def game_material(slot):
    """What the game binds: the scanned Plate / Frame instances on artifacts (Tools/create_keel_surfaces.py values), and a
    neutral graphite or the slot's own glow on everything round them."""
    if slot.startswith('M_HullPlate'):
        return material('Plate', (.10, .108, .122), .55, .55)
    if slot.startswith('M_HullFrame'):
        return material('Frame', (.065, .07, .08), .55, .5)
    if slot.startswith('M_HullAmber'):
        return material('Amber', (1.0, .5, .12), 0, .4, 3.0)
    if slot.startswith('M_ShellLamp'):
        return material('Lamp', (1.0, .86, .68), 0, .3, 3.0)
    if 'Amber' in slot:
        return material('ShellAmber', (1.0, .46, .11), 0, .3, 3.0)
    if 'Glow' in slot:
        return material('Seam', (.3, .3, .3), 0, .45, 1.0)
    return material('Hull', (.082, .085, .099), .6, .5)


MESHES = {}


def place(name, location, yaw, scale):
    if name not in MESHES:
        before = set(bpy.data.objects)
        bpy.ops.import_scene.fbx(filepath=str(KIT / f'SM_SB_Kit_{name}.fbx'))
        new = [o for o in bpy.data.objects if o not in before]
        obj = next(o for o in new if o.type == 'MESH')
        mesh = obj.data
        # Back to the game's numbers: the exporter mirrors Y for Unreal, and the importer's unit scale varies.
        mesh.transform(obj.matrix_world)
        size = max(max(abs(c) for c in v.co) for v in mesh.vertices)
        mesh.transform(Matrix.Diagonal((1, -1, 1, 1)) @ Matrix.Scale(1.0 if size < 30.0 else CM, 4))
        mesh.flip_normals()
        for i, slot in enumerate(mesh.materials):
            mesh.materials[i] = game_material(slot.name)
        for o in new:
            bpy.data.objects.remove(o, do_unlink=True)
        MESHES[name] = mesh
    obj = bpy.data.objects.new(name, MESHES[name])
    bpy.context.scene.collection.objects.link(obj)
    obj.matrix_world = Matrix.Translation(Vector(location) * CM) @ Matrix.Rotation(math.radians(yaw), 4, 'Z') @ Matrix.Scale(scale, 4)


def cube(low, high, mat):
    bpy.ops.mesh.primitive_cube_add(size=1)
    obj = bpy.context.active_object
    obj.scale = [(b - a) * CM for a, b in zip(low, high)]
    obj.location = [(a + b) * 0.5 * CM for a, b in zip(low, high)]
    obj.data.materials.append(mat)


def slab(flight, mat):
    """A flight of stairs as a plain 40 cm slab."""
    start, end, width = flight
    a, b = Vector(start), Vector(end)
    side = Vector((b.y - a.y, a.x - b.x, 0)).normalized() * (width / 2)
    down = Vector((0, 0, -40))
    points = [p + s + d for d in (Vector(), down) for p, s in ((a, side), (a, -side), (b, -side), (b, side))]
    mesh = bpy.data.meshes.new('slab')
    mesh.from_pydata([p * CM for p in points], [], [(0, 1, 2, 3), (7, 6, 5, 4), (0, 4, 5, 1), (1, 5, 6, 2), (2, 6, 7, 3), (3, 7, 4, 0)])
    mesh.materials.append(mat)
    bpy.context.scene.collection.objects.link(bpy.data.objects.new('slab', mesh))


def lamp(kind, at, power, aim=None, size=0.3, colour=LAMP):
    data = bpy.data.lights.new('lamp', kind)
    data.energy, data.color = power, colour
    if kind == 'SPOT':
        data.spot_size, data.spot_blend, data.shadow_soft_size = math.radians(144), 0.9, size
    elif kind == 'AREA':
        data.size = size
    else:
        data.shadow_soft_size = size
    obj = bpy.data.objects.new('lamp', data)
    bpy.context.scene.collection.objects.link(obj)
    obj.location = Vector(at) * CM
    if aim:
        obj.rotation_euler = (Vector(aim) - Vector(at)).to_track_quat('-Z', 'Y').to_euler()


def build():
    bpy.ops.wm.read_factory_settings(use_empty=True)
    wall = material('Wall', (.104, .108, .122), .3, .55)
    deck = material('Deck', (.05, .052, .06), .6, .35)
    hidden = source.dressed_block
    solid, flights = source.layout()
    for low, high in solid:
        if not hidden(low, high):
            cube(low, high, deck if high[2] <= 700 and high[2] - low[2] > 30 and min(high[0] - low[0], high[1] - low[1]) > 300 else wall)
    for flight in flights:
        slab(flight, deck)
    for name, at, yaw, scale in CONTEXT:
        place(name, at, yaw, scale)
    for name, at, yaw in source.placements():
        place('KeelArtifact_' + name, at, yaw, 1)
    # The game's lamp grid and truss strips, roughly.
    for x in (-4160, -2080, 0, 2080, 4160):
        for y in (-2400, 0, 2400):
            if abs(x) != 4160 or y:
                lamp('SPOT', (x if (abs(x), y) != (2080, 2400) else math.copysign(2400, x), y, 1425), 900, (x, y, 0))
    for x in (-3500, -1800, -1000, 1000, 1800, 3500):
        for y in (-1100, 0, 1100):
            lamp('POINT', (x, y, 1180), 110)
    for x in (-4300, 4300):
        for y in (-240, 240):
            lamp('SPOT', (x, y, 1225), 260, (x, y, 0))
    for x in (-2400, 0, 2400):
        lamp('POINT', (x, 3300, 1050), 260, size=2.0, colour=(.55, .68, 1))
    lamp('POINT', (0, -2800, 1100), 260, size=2.0, colour=(.7, .7, 1))
    world = bpy.data.worlds.new('World')
    bpy.context.scene.world = world
    world.use_nodes = True
    world.node_tree.nodes['Background'].inputs[0].default_value = (.10, .105, .12, 1)


def main():
    options = sys.argv[sys.argv.index('--') + 1:] if '--' in sys.argv else []
    draft, wanted = '--draft' in options, [o for o in options if not o.startswith('--')]
    build()
    scene = bpy.context.scene
    scene.render.engine = 'CYCLES'
    scene.cycles.device = 'CPU'
    scene.cycles.samples = 10 if draft else 16
    scene.cycles.use_adaptive_sampling = True
    scene.cycles.adaptive_threshold = 0.05
    scene.cycles.use_light_tree = True
    scene.cycles.use_denoising = True
    scene.cycles.max_bounces = 3
    scene.render.resolution_x, scene.render.resolution_y = (640, 360) if draft else (960, 540)
    scene.render.use_persistent_data = True   # several views per run share one scene
    scene.view_settings.view_transform = 'Filmic'
    scene.view_settings.look = 'Medium High Contrast'
    scene.view_settings.exposure = 2.3
    scene.render.image_settings.file_format = 'JPEG'
    scene.render.image_settings.quality = 88
    data = bpy.data.cameras.new('Camera')
    data.angle = math.radians(90)   # the self-test camera's horizontal field of view
    data.clip_end = 300
    camera = bpy.data.objects.new('Camera', data)
    scene.collection.objects.link(camera)
    scene.camera = camera
    # Unreal is left-handed: mirror the whole scene across Y once, so screen left and right match the game's.
    flip = bpy.data.objects.new('Flip', None)
    scene.collection.objects.link(flip)
    for obj in list(scene.collection.objects):
        if obj not in (flip, camera):
            obj.parent = flip
    flip.scale.y = -1
    SHOTS.mkdir(parents=True, exist_ok=True)
    for name, eye, target in source.cameras():
        if wanted and not any(name.startswith(w) for w in wanted):
            continue
        eye, target = (Vector((p[0], -p[1], p[2])) * CM for p in (eye, target))
        camera.location = eye
        camera.rotation_euler = (target - eye).to_track_quat('-Z', 'Y').to_euler()
        scene.render.filepath = str(SHOTS / f'{name}.jpg')
        bpy.ops.render.render(write_still=True)
        print('RENDERED', name)


main()
