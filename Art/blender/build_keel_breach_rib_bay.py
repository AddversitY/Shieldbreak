"""Keel Breach Rib Bay — Editable Blender Scene Builder & Cycles Renderer.

Builds and saves `Art/blender/keel_breach_rib_bay.blend` in metres (1 BU = 1 m, matching
`render_keel_shell_kit.py` so Cycles physical light falloff, bevels, and procedural grain
behave accurately) using the exact exported `SM_SB_Kit_KeelShell_*.fbx` assets from
`Art/Export/MapKit/` and the exact layout coordinates from `Design/maps/shieldbreak_maps.py`
and `Source/Shieldbreak/Game/ShieldbreakArena.cpp`.

Collections created inside `Art/blender/keel_breach_rib_bay.blend`:
  01_Hero_Breach_Ribs    — 5x TornRib instances at x={-28,-13,0,13,28}, y=26, z=15, scale=1.6
  02_Hero_Catwalk_Truss  — 16x CatwalkTruss segments + catwalk deck, cover, under-ribs, rail pad
  03_Breach_Architecture — 4x TallColumn assets, FloorPlate/FloorGrate deck, south band wall +
                           open trench mouth & approach doors/ramps, west/east dock ramps,
                           central low cover, north panoramic window wall + space backdrop
  04_Breach_Ceiling      — Coffered ceiling slab with structural pockets (hidden in overhead shot)
  05_Lighting_Practicals — Fixture-seated luminaire coves, rib belly strips, sheared amber cores,
                           and cool deep-space window rim lighting (zero floating lamps)
  06_Cameras             — View22 floor matched, View22 legacy occluded diagnostic, Bridge/Catwalk,
                           View11 Breach matched, Overhead routing cutaway, and Hero close-up

Run headless (from repo root):
  blender --background --factory-startup --python-exit-code 1 --python Art/blender/build_keel_breach_rib_bay.py
Flags after `--`:
  --no-render            Build and save .blend only
  --samples=96           Cycles sample count (default 96)
  --only=view22,bridge   Render only selected shots (keys: view22, legacy22, bridge, view11, overhead, closeup)
"""
import math
import os
import sys
from pathlib import Path

import bpy
import bmesh
from mathutils import Euler, Matrix, Vector

ROOT = Path(__file__).resolve().parents[2]
MAPKIT = ROOT / "Art/Export/MapKit"
BLEND_OUT = ROOT / "Art/blender/keel_breach_rib_bay.blend"
SHOT_DIR = ROOT / "docs/playtests/2026-12-11_keel_breach_ribs"
CM = 0.01  # kit FBXs are authored in cm; render scene is in metres


def parse_args():
    opts = {"render": True, "samples": 96, "only": None, "res_x": 1600, "res_y": 900}
    argv = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else sys.argv[1:]
    for a in argv:
        if a == "--no-render":
            opts["render"] = False
        elif a.startswith("--samples="):
            opts["samples"] = int(a.split("=", 1)[1])
        elif a.startswith("--only="):
            opts["only"] = {x.strip().lower() for x in a.split("=", 1)[1].split(",") if x.strip()}
        elif a.startswith("--res="):
            w, h = a.split("=", 1)[1].lower().split("x")
            opts["res_x"], opts["res_y"] = int(w), int(h)
    return opts


def make_collection(name, parent=None):
    col = bpy.data.collections.new(name)
    (parent or bpy.context.scene.collection).children.link(col)
    return col


def link_obj(obj, col):
    for c in list(obj.users_collection):
        c.objects.unlink(obj)
    col.objects.link(obj)
    return obj


# ---- Grounded procedural brushed-hull Cycles shaders ---------------------------------------------------------
def _clear_nodes(mat):
    mat.use_nodes = True
    nt = mat.node_tree
    nt.nodes.clear()
    return nt, nt.nodes, nt.links


def build_brushed_metal(mat, base_a, base_b, metallic, r_min, r_max, aniso=0.58,
                        mottle_scale=0.48, grain_scale=(12.0, 12.0, 145.0), bump_str=0.095,
                        bevel_radius=0.010, thin_film=0.0, ao_dist=0.42, edge_wear=0.14):
    """Grounded brushed hull metal: directional anisotropic brush streaks + macro tonal mottling +
    panel micro-seam variation + AO crevice darkening + subtle beveled edge-wear catch."""
    nt, N, L = _clear_nodes(mat)
    out = N.new("ShaderNodeOutputMaterial")
    bsdf = N.new("ShaderNodeBsdfPrincipled")

    tex_coord = N.new("ShaderNodeTexCoord")
    geo = N.new("ShaderNodeNewGeometry")

    # Macro tonal mottling (subtle oxidized/anodized plate variation).
    macro_noise = N.new("ShaderNodeTexNoise")
    macro_noise.inputs["Scale"].default_value = mottle_scale
    macro_noise.inputs["Detail"].default_value = 5.0
    macro_noise.inputs["Roughness"].default_value = 0.60
    L.new(tex_coord.outputs["Object"], macro_noise.inputs["Vector"])

    # Strong directional brushed alloy grain (stretched high-frequency noise).
    mapping = N.new("ShaderNodeMapping")
    mapping.inputs["Scale"].default_value = grain_scale
    L.new(tex_coord.outputs["Object"], mapping.inputs["Vector"])

    grain_noise = N.new("ShaderNodeTexNoise")
    grain_noise.inputs["Scale"].default_value = 1.6
    grain_noise.inputs["Detail"].default_value = 10.0
    grain_noise.inputs["Roughness"].default_value = 0.68
    L.new(mapping.outputs["Vector"], grain_noise.inputs["Vector"])

    # Secondary fine scratch / micro-machining grain cross-scale.
    fine_map = N.new("ShaderNodeMapping")
    fine_map.inputs["Scale"].default_value = (grain_scale[0] * 2.5, grain_scale[1] * 2.5, grain_scale[2] * 0.45)
    L.new(tex_coord.outputs["Object"], fine_map.inputs["Vector"])
    fine_noise = N.new("ShaderNodeTexNoise")
    fine_noise.inputs["Scale"].default_value = 2.4
    fine_noise.inputs["Detail"].default_value = 6.0
    L.new(fine_map.outputs["Vector"], fine_noise.inputs["Vector"])

    # Combine directional brush + fine grain.
    brush_mix = N.new("ShaderNodeMix")
    brush_mix.data_type = "FLOAT"
    brush_mix.inputs["Factor"].default_value = 0.30
    L.new(grain_noise.outputs["Fac"], brush_mix.inputs["A"])
    L.new(fine_noise.outputs["Fac"], brush_mix.inputs["B"])

    # Base color ramp from macro mottling + brushed streak modulation.
    color_fac = N.new("ShaderNodeMix")
    color_fac.data_type = "FLOAT"
    color_fac.inputs["Factor"].default_value = 0.25
    L.new(macro_noise.outputs["Fac"], color_fac.inputs["A"])
    L.new(brush_mix.outputs["Result"], color_fac.inputs["B"])

    ramp = N.new("ShaderNodeValToRGB")
    ramp.color_ramp.elements[0].position = 0.28
    ramp.color_ramp.elements[0].color = (*base_a, 1.0)
    ramp.color_ramp.elements[1].position = 0.74
    ramp.color_ramp.elements[1].color = (*base_b, 1.0)
    L.new(color_fac.outputs["Result"], ramp.inputs["Fac"])

    # Subtle edge-wear brighten on sharp chamfered edges via Geometry Pointiness.
    wear_ramp = N.new("ShaderNodeValToRGB")
    wear_ramp.color_ramp.elements[0].position = 0.51
    wear_ramp.color_ramp.elements[0].color = (0.0, 0.0, 0.0, 1.0)
    wear_ramp.color_ramp.elements[1].position = 0.58
    wear_ramp.color_ramp.elements[1].color = (edge_wear, edge_wear, edge_wear, 1.0)
    L.new(geo.outputs["Pointiness"], wear_ramp.inputs["Fac"])

    edge_tint = N.new("ShaderNodeMix")
    edge_tint.data_type = "RGBA"
    edge_tint.blend_type = "ADD"
    edge_tint.inputs["Factor"].default_value = 1.0
    L.new(ramp.outputs["Color"], edge_tint.inputs["A"])
    L.new(wear_ramp.outputs["Color"], edge_tint.inputs["B"])

    # Crevice AO darkening so bevels, collars, Warren pockets, and luminaire baffles seat firmly.
    ao = N.new("ShaderNodeAmbientOcclusion")
    ao.samples = 8
    ao.inputs["Distance"].default_value = ao_dist
    ao_map = N.new("ShaderNodeMapRange")
    ao_map.inputs["From Min"].default_value = 0.12
    ao_map.inputs["From Max"].default_value = 0.96
    ao_map.inputs["To Min"].default_value = 0.42
    ao_map.inputs["To Max"].default_value = 1.0
    L.new(ao.outputs["AO"], ao_map.inputs["Value"])

    mul = N.new("ShaderNodeMix")
    mul.data_type = "RGBA"
    mul.blend_type = "MULTIPLY"
    mul.inputs["Factor"].default_value = 1.0
    L.new(edge_tint.outputs["Result"], mul.inputs["A"])
    L.new(ao_map.outputs["Result"], mul.inputs["B"])
    L.new(mul.outputs["Result"], bsdf.inputs["Base Color"])

    # Roughness: strong brushed grain contrast + crevice grime roughening.
    mix_r = N.new("ShaderNodeMix")
    mix_r.data_type = "FLOAT"
    mix_r.inputs["Factor"].default_value = 0.30
    L.new(brush_mix.outputs["Result"], mix_r.inputs["A"])
    L.new(macro_noise.outputs["Fac"], mix_r.inputs["B"])

    r_range = N.new("ShaderNodeMapRange")
    r_range.inputs["From Min"].default_value = 0.28
    r_range.inputs["From Max"].default_value = 0.74
    r_range.inputs["To Min"].default_value = r_min
    r_range.inputs["To Max"].default_value = r_max
    L.new(mix_r.outputs["Result"], r_range.inputs["Value"])

    ao_rough_inv = N.new("ShaderNodeMapRange")
    ao_rough_inv.inputs["To Min"].default_value = 0.14
    ao_rough_inv.inputs["To Max"].default_value = 0.0
    L.new(ao.outputs["AO"], ao_rough_inv.inputs["Value"])

    r_add = N.new("ShaderNodeMath")
    r_add.operation = "ADD"
    r_add.use_clamp = True
    L.new(r_range.outputs["Result"], r_add.inputs[0])
    L.new(ao_rough_inv.outputs["Result"], r_add.inputs[1])
    L.new(r_add.outputs["Value"], bsdf.inputs["Roughness"])

    # Micro-bevel + crisp directional brushed bump normal chain.
    bevel = N.new("ShaderNodeBevel")
    bevel.samples = 4
    bevel.inputs["Radius"].default_value = bevel_radius

    bump = N.new("ShaderNodeBump")
    bump.inputs["Strength"].default_value = bump_str
    bump.inputs["Distance"].default_value = 0.0024
    L.new(brush_mix.outputs["Result"], bump.inputs["Height"])
    L.new(bevel.outputs["Normal"], bump.inputs["Normal"])
    L.new(bump.outputs["Normal"], bsdf.inputs["Normal"])

    bsdf.inputs["Metallic"].default_value = metallic
    if "Anisotropic" in bsdf.inputs:
        bsdf.inputs["Anisotropic"].default_value = aniso
    if "Coat Weight" in bsdf.inputs:
        bsdf.inputs["Coat Weight"].default_value = 0.10 if metallic > 0.8 else 0.0
        bsdf.inputs["Coat Roughness"].default_value = 0.22
    if thin_film > 0 and "Thin Film Thickness" in bsdf.inputs:
        bsdf.inputs["Thin Film Thickness"].default_value = thin_film
        bsdf.inputs["Thin Film IOR"].default_value = 1.48

    L.new(bsdf.outputs["BSDF"], out.inputs["Surface"])
    mat.diffuse_color = (*base_b, 1.0)
    return mat


def build_emissive(mat, color, strength):
    nt, N, L = _clear_nodes(mat)
    out = N.new("ShaderNodeOutputMaterial")
    em = N.new("ShaderNodeEmission")
    em.inputs["Color"].default_value = (*color, 1.0)
    em.inputs["Strength"].default_value = strength
    L.new(em.outputs["Emission"], out.inputs["Surface"])
    mat.diffuse_color = (*color, 1.0)
    return mat


def build_space_backdrop_mat():
    mat = bpy.data.materials.new("M_BreachSpaceBackdrop")
    nt, N, L = _clear_nodes(mat)
    out = N.new("ShaderNodeOutputMaterial")
    em = N.new("ShaderNodeEmission")
    tc = N.new("ShaderNodeTexCoord")

    # Deep space nebula gradient (subtle indigo-violet + cold blue upper horizon).
    sep = N.new("ShaderNodeSeparateXYZ")
    L.new(tc.outputs["Generated"], sep.inputs["Vector"])

    neb_noise = N.new("ShaderNodeTexNoise")
    neb_noise.inputs["Scale"].default_value = 2.6
    neb_noise.inputs["Detail"].default_value = 5.0
    L.new(tc.outputs["Generated"], neb_noise.inputs["Vector"])

    neb_ramp = N.new("ShaderNodeValToRGB")
    neb_ramp.color_ramp.elements[0].position = 0.25
    neb_ramp.color_ramp.elements[0].color = (0.008, 0.012, 0.032, 1.0)
    e1 = neb_ramp.color_ramp.elements.new(0.62)
    e1.color = (0.035, 0.055, 0.140, 1.0)
    neb_ramp.color_ramp.elements[2].position = 0.88
    neb_ramp.color_ramp.elements[2].color = (0.095, 0.145, 0.280, 1.0)
    L.new(neb_noise.outputs["Fac"], neb_ramp.inputs["Fac"])

    # Crisp procedural starfield via high-frequency Voronoi distance.
    vor = N.new("ShaderNodeTexVoronoi")
    vor.inputs["Scale"].default_value = 140.0
    L.new(tc.outputs["Generated"], vor.inputs["Vector"])
    star_ramp = N.new("ShaderNodeValToRGB")
    star_ramp.color_ramp.elements[0].position = 0.0
    star_ramp.color_ramp.elements[0].color = (1.0, 0.96, 1.0, 1.0)
    star_ramp.color_ramp.elements[1].position = 0.048
    star_ramp.color_ramp.elements[1].color = (0.0, 0.0, 0.0, 1.0)
    L.new(vor.outputs["Distance"], star_ramp.inputs["Fac"])

    add_c = N.new("ShaderNodeMix")
    add_c.data_type = "RGBA"
    add_c.blend_type = "ADD"
    add_c.inputs["Factor"].default_value = 1.0
    L.new(neb_ramp.outputs["Color"], add_c.inputs["A"])
    L.new(star_ramp.outputs["Color"], add_c.inputs["B"])

    L.new(add_c.outputs["Result"], em.inputs["Color"])
    em.inputs["Strength"].default_value = 1.35
    L.new(em.outputs["Emission"], out.inputs["Surface"])
    return mat


def build_planet_rim_mat():
    """Atmospheric gas-giant limb with procedural cloud bands, terminator shading, and Fresnel rim scatter."""
    mat = bpy.data.materials.new("M_BreachPlanet")
    nt, N, L = _clear_nodes(mat)
    out = N.new("ShaderNodeOutputMaterial")
    em = N.new("ShaderNodeEmission")

    tc = N.new("ShaderNodeTexCoord")
    lw = N.new("ShaderNodeLayerWeight")
    lw.inputs["Blend"].default_value = 0.24

    # Banded planetary clouds (stretched noise along equatorial bands).
    mp = N.new("ShaderNodeMapping")
    mp.inputs["Scale"].default_value = (1.6, 1.6, 7.5)
    L.new(tc.outputs["Generated"], mp.inputs["Vector"])

    clouds = N.new("ShaderNodeTexNoise")
    clouds.inputs["Scale"].default_value = 3.2
    clouds.inputs["Detail"].default_value = 7.0
    clouds.inputs["Roughness"].default_value = 0.62
    clouds.inputs["Distortion"].default_value = 1.4
    L.new(mp.outputs["Vector"], clouds.inputs["Vector"])

    cloud_ramp = N.new("ShaderNodeValToRGB")
    cloud_ramp.color_ramp.elements[0].position = 0.25
    cloud_ramp.color_ramp.elements[0].color = (0.014, 0.022, 0.048, 1.0)
    e1 = cloud_ramp.color_ramp.elements.new(0.58)
    e1.color = (0.055, 0.110, 0.220, 1.0)
    cloud_ramp.color_ramp.elements[2].position = 0.84
    cloud_ramp.color_ramp.elements[2].color = (0.140, 0.235, 0.390, 1.0)
    L.new(clouds.outputs["Fac"], cloud_ramp.inputs["Fac"])

    # Terminator shading (upper-left solar lit side fading smoothly into dark night side).
    sep = N.new("ShaderNodeSeparateXYZ")
    L.new(tc.outputs["Generated"], sep.inputs["Vector"])
    term_map = N.new("ShaderNodeMapRange")
    term_map.inputs["From Min"].default_value = 0.18
    term_map.inputs["From Max"].default_value = 0.85
    term_map.inputs["To Min"].default_value = 0.12
    term_map.inputs["To Max"].default_value = 1.0
    L.new(sep.outputs["Z"], term_map.inputs["Value"])

    lit_body = N.new("ShaderNodeMix")
    lit_body.data_type = "RGBA"
    lit_body.blend_type = "MULTIPLY"
    lit_body.inputs["Factor"].default_value = 1.0
    L.new(cloud_ramp.outputs["Color"], lit_body.inputs["A"])
    L.new(term_map.outputs["Result"], lit_body.inputs["B"])

    # Soft blue-cyan atmospheric rim scatter at grazing angle.
    rim_ramp = N.new("ShaderNodeValToRGB")
    rim_ramp.color_ramp.elements[0].position = 0.62
    rim_ramp.color_ramp.elements[0].color = (0.0, 0.0, 0.0, 1.0)
    rim_ramp.color_ramp.elements[1].position = 0.96
    rim_ramp.color_ramp.elements[1].color = (0.28, 0.56, 0.95, 1.0)
    L.new(lw.outputs["Facing"], rim_ramp.inputs["Fac"])

    add_rim = N.new("ShaderNodeMix")
    add_rim.data_type = "RGBA"
    add_rim.blend_type = "ADD"
    add_rim.inputs["Factor"].default_value = 1.0
    L.new(lit_body.outputs["Result"], add_rim.inputs["A"])
    L.new(rim_ramp.outputs["Color"], add_rim.inputs["B"])

    L.new(add_rim.outputs["Result"], em.inputs["Color"])
    em.inputs["Strength"].default_value = 1.35
    L.new(em.outputs["Emission"], out.inputs["Surface"])
    return mat


def setup_keel_materials():
    """Upgrade all Keel shell palette materials to grounded brushed-hull Cycles shaders."""
    mats = {}
    def get_mat(name):
        m = bpy.data.materials.get(name)
        if m is None:
            m = bpy.data.materials.new(name)
        mats[name] = m
        return m

    build_brushed_metal(
        get_mat("M_ShellHull"),
        base_a=(0.078, 0.032, 0.125), base_b=(0.132, 0.056, 0.205),
        metallic=0.88, r_min=0.26, r_max=0.46, aniso=0.58,
        mottle_scale=0.44, grain_scale=(12.0, 12.0, 145.0), bump_str=0.095,
        bevel_radius=0.010, thin_film=380.0, ao_dist=0.42, edge_wear=0.14,
    )
    build_brushed_metal(
        get_mat("M_ShellPlate"),
        base_a=(0.185, 0.112, 0.275), base_b=(0.265, 0.168, 0.365),
        metallic=0.86, r_min=0.22, r_max=0.38, aniso=0.64,
        mottle_scale=0.55, grain_scale=(16.0, 16.0, 160.0), bump_str=0.080,
        bevel_radius=0.008, thin_film=430.0, ao_dist=0.34, edge_wear=0.16,
    )
    build_brushed_metal(
        get_mat("M_ShellSteel"),
        base_a=(0.118, 0.102, 0.152), base_b=(0.182, 0.160, 0.228),
        metallic=0.94, r_min=0.22, r_max=0.40, aniso=0.60,
        mottle_scale=0.62, grain_scale=(16.0, 130.0, 16.0), bump_str=0.090,
        bevel_radius=0.008, thin_film=0.0, ao_dist=0.36, edge_wear=0.18,
    )
    build_brushed_metal(
        get_mat("M_ShellGrate"),
        base_a=(0.028, 0.026, 0.038), base_b=(0.052, 0.048, 0.068),
        metallic=0.72, r_min=0.44, r_max=0.68, aniso=0.24,
        mottle_scale=0.95, grain_scale=(48.0, 48.0, 48.0), bump_str=0.095,
        bevel_radius=0.005, thin_film=0.0, ao_dist=0.32, edge_wear=0.08,
    )
    # Calibrated emissives under AgX so warm tungsten strips stay warm (not blown flat white) and veins stay saturated.
    build_emissive(get_mat("M_ShellLamp"), (1.00, 0.78, 0.52), 4.2)
    build_emissive(get_mat("M_ShellGlowBlue"), (0.10, 0.28, 1.00), 4.0)
    build_emissive(get_mat("M_ShellGlowCyan"), (0.24, 0.62, 1.00), 4.5)
    build_emissive(get_mat("M_ShellGlowAmber"), (1.00, 0.36, 0.04), 6.5)
    build_emissive(get_mat("M_ShellScreen"), (0.10, 0.32, 0.95), 0.6)
    return mats


# ---- FBX asset loader (exact sync with Art/Export/MapKit) ----------------------------------------------------
_MESH_CACHE = {}


def load_keel_mesh(piece_short, mats):
    """Import SM_SB_Kit_KeelShell_<piece_short>.fbx into metres, undoing sb_kit.export_fbx's Unreal Y-flip."""
    if piece_short in _MESH_CACHE:
        return _MESH_CACHE[piece_short]
    fbx_path = MAPKIT / f"SM_SB_Kit_KeelShell_{piece_short}.fbx"
    if not fbx_path.exists():
        raise FileNotFoundError(f"Missing required Keel FBX: {fbx_path}")
    before = set(bpy.data.objects)
    bpy.ops.import_scene.fbx(filepath=str(fbx_path))
    added = [o for o in bpy.data.objects if o not in before]
    mesh_objs = [o for o in added if o.type == "MESH"]
    if not mesh_objs:
        raise RuntimeError(f"No mesh found in {fbx_path}")
    src = mesh_objs[0]
    me = src.data.copy()
    me.name = f"Mesh_KeelShell_{piece_short}"
    # Bake FBX world transform (which is in metres, with Y mirrored by sb_kit.export_fbx), then mirror Y back
    # and flip normals so the mesh matches authored Unreal (X, Y, Z) coordinates with strictly outward normals.
    me.transform(src.matrix_world)
    me.transform(Matrix.Diagonal((1.0, -1.0, 1.0, 1.0)))
    me.flip_normals()
    # Rebind material slots to our unified grounded Cycles shaders by canonical prefix.
    for idx, slot_mat in enumerate(me.materials):
        if not slot_mat:
            continue
        base_name = slot_mat.name.split(".")[0]
        if base_name in mats:
            me.materials[idx] = mats[base_name]
    # Remove temporary imported objects.
    for o in added:
        bpy.data.objects.remove(o, do_unlink=True)
    _MESH_CACHE[piece_short] = me
    return me


def spawn_instance(name, mesh, col, loc=(0, 0, 0), rot_deg=(0, 0, 0), scale=(1, 1, 1)):
    obj = bpy.data.objects.new(name, mesh)
    obj.location = Vector(loc)
    obj.rotation_euler = Euler(tuple(math.radians(a) for a in rot_deg), "XYZ")
    obj.scale = Vector(scale)
    col.objects.link(obj)
    return obj


def make_box(name, center, size, mat, col, bevel=0.025, segments=2):
    bm = bmesh.new()
    bmesh.ops.create_cube(bm, size=1.0)
    for v in bm.verts:
        v.co = Vector((v.co.x * size[0], v.co.y * size[1], v.co.z * size[2])) + Vector(center)
    me = bpy.data.meshes.new(name)
    bm.to_mesh(me)
    bm.free()
    obj = bpy.data.objects.new(name, me)
    obj.data.materials.append(mat)
    col.objects.link(obj)
    if bevel > 0:
        for p in me.polygons:
            p.use_smooth = True
        mod = obj.modifiers.new("Bevel", "BEVEL")
        mod.width = bevel
        mod.segments = segments
        mod.limit_method = "ANGLE"
        mod.angle_limit = math.radians(35.0)
        mod.harden_normals = True
    return obj


def make_ramp(name, x0, x1, y0, y1, z0, z1, thick, mat, col, axis="Y"):
    """Sloped ramp slab matching shieldbreak_maps.py ramp geometry."""
    bm = bmesh.new()
    if axis == "Y":
        pts = [
            (x0, y0, z0), (x1, y0, z0), (x1, y1, z1), (x0, y1, z1),
            (x0, y0, z0 - thick), (x1, y0, z0 - thick), (x1, y1, z1 - thick), (x0, y1, z1 - thick),
        ]
    else:
        pts = [
            (x0, y0, z0), (x0, y1, z0), (x1, y1, z1), (x1, y0, z1),
            (x0, y0, z0 - thick), (x0, y1, z0 - thick), (x1, y1, z1 - thick), (x1, y0, z1 - thick),
        ]
    vs = [bm.verts.new(p) for p in pts]
    for face in ((0, 1, 2, 3), (7, 6, 5, 4), (0, 4, 5, 1), (1, 5, 6, 2), (2, 6, 7, 3), (3, 7, 4, 0)):
        bm.faces.new([vs[i] for i in face])
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
    me = bpy.data.meshes.new(name)
    bm.to_mesh(me)
    bm.free()
    obj = bpy.data.objects.new(name, me)
    obj.data.materials.append(mat)
    col.objects.link(obj)
    return obj


# ---- Scene Assembly ------------------------------------------------------------------------------------------
def build_breach_scene():
    bpy.ops.wm.read_factory_settings(use_empty=True)
    scene = bpy.context.scene
    scene.unit_settings.system = "METRIC"
    scene.unit_settings.scale_length = 1.0

    mats = setup_keel_materials()
    space_mat = build_space_backdrop_mat()
    planet_mat = build_planet_rim_mat()

    col_ribs = make_collection("01_Hero_Breach_Ribs")
    col_catwalk = make_collection("02_Hero_Catwalk_Truss")
    col_arch = make_collection("03_Breach_Architecture")
    col_ceil = make_collection("04_Breach_Ceiling")
    col_lights = make_collection("05_Lighting_Practicals")
    col_cams = make_collection("06_Cameras")

    # Load real exported Keel Shell Kit meshes from Art/Export/MapKit/.
    me_rib = load_keel_mesh("TornRib", mats)
    me_catwalk = load_keel_mesh("CatwalkTruss", mats)
    me_col43 = load_keel_mesh("TallColumn_400x300x1500", mats)
    me_col42 = load_keel_mesh("TallColumn_400x200x1500", mats)
    me_floor = load_keel_mesh("FloorPlate", mats)
    me_grate = load_keel_mesh("FloorGrate", mats)
    me_edge = load_keel_mesh("EdgeStrip", mats)
    me_wall = load_keel_mesh("WallBay", mats)
    me_wall_vent = load_keel_mesh("WallBayVent", mats)
    me_wall_mach = load_keel_mesh("WallBayMachine", mats)
    me_portal = load_keel_mesh("Portal", mats)

    # 1. Hero Breach Torn Ribs (exact ShieldbreakArena.cpp:2555-2561 transforms).
    rib_specs = [
        ("TornRib_01_W28", -28.0, 8.0),
        ("TornRib_02_W13", -13.0, -14.0),
        ("TornRib_03_C00", 0.0, 4.0),
        ("TornRib_04_E13", 13.0, 14.0),
        ("TornRib_05_E28", 28.0, -8.0),
    ]
    for rname, rx, ryaw in rib_specs:
        spawn_instance(rname, me_rib, col_ribs, loc=(rx, 26.0, 15.0), rot_deg=(0.0, 0.0, ryaw), scale=(1.6, 1.6, 1.6))

    # 2. Hero Catwalk Truss (16 segments at x = -30..+30 step 4, y = 33.5, z = 6.1) + catwalk deck & under-ribs.
    for seg in range(16):
        cx = -30.0 + 4.0 * seg
        spawn_instance(f"CatwalkTruss_{seg:02d}", me_catwalk, col_catwalk, loc=(cx, 33.5, 6.1))
        # Deck plates along catwalk top (y 31..36, z 6.5).
        spawn_instance(f"CatwalkDeck_{seg:02d}", me_floor, col_catwalk, loc=(cx, 33.5, 6.5), scale=(1.0, 1.25, 1.0))
        # Walkable cyan EdgeStrip along the south combat edge of the catwalk (y = 31.0, z = 6.5).
        spawn_instance(f"CatwalkEdge_{seg:02d}", me_edge, col_catwalk, loc=(cx, 31.0, 6.5), rot_deg=(0.0, 0.0, -90.0))

    # Solid catwalk structural slab core (x -32..32, y 31..36, z 6.1..6.5) so no light leaks between plates.
    make_box("Catwalk_SlabCore", (0.0, 33.5, 6.30), (64.0, 5.0, 0.40), mats["M_ShellHull"], col_catwalk, bevel=0.02)
    # Catwalk top low cover (shieldbreak_maps.py:324: +-20..-18, 34.5..36.0, 6.5..7.6).
    for sx, tag in ((-1, "W"), (1, "E")):
        make_box(f"Catwalk_TopCover_{tag}", (sx * 19.0, 35.25, 7.05), (2.0, 1.5, 1.1), mats["M_ShellHull"], col_catwalk, bevel=0.04)
        make_box(f"Catwalk_TopCoverCap_{tag}", (sx * 19.0, 35.25, 7.62), (1.85, 1.35, 0.08), mats["M_ShellPlate"], col_catwalk, bevel=0.015)
        # Under-catwalk hull ribs (shieldbreak_maps.py:325: +-15.3..+-14.7, 33.0..36.0, 0..6.1).
        make_box(f"UnderCatwalk_Rib_{tag}", (sx * 15.0, 34.5, 3.05), (0.64, 3.0, 6.10), mats["M_ShellSteel"], col_catwalk, bevel=0.04)
        make_box(f"UnderCatwalk_RibPlate_{tag}", (sx * 15.0, 33.0, 3.05), (0.72, 0.14, 5.40), mats["M_ShellPlate"], col_catwalk, bevel=0.02)
    # Rail Lance pickup plinth at center of catwalk (0, 33.5, 6.5).
    make_box("RailLance_PadBase", (0.0, 33.5, 6.58), (1.5, 1.5, 0.14), mats["M_ShellSteel"], col_catwalk, bevel=0.03)
    make_box("RailLance_PadGlow", (0.0, 33.5, 6.66), (1.1, 1.1, 0.03), mats["M_ShellGlowCyan"], col_catwalk, bevel=0.0)

    # 3. Breach Architecture: 4 Tall Columns, Floor, South Band Wall, North Window Wall, Docks/Ramps, Central Cover.
    for sx, tag in ((-1, "W"), (1, "E")):
        spawn_instance(f"TallColumn_400x300_{tag}", me_col43, col_arch, loc=(sx * 18.0, 24.5, 0.0))
        spawn_instance(f"TallColumn_400x200_{tag}", me_col42, col_arch, loc=(sx * 8.0, 28.0, 0.0))

    # Central low cover (shieldbreak_maps.py:322: -2..2, 23..25, 0..1.3).
    make_box("Breach_CentralCover", (0.0, 24.0, 0.65), (4.0, 2.0, 1.30), mats["M_ShellHull"], col_arch, bevel=0.06, segments=3)
    make_box("Breach_CentralCoverCap", (0.0, 24.0, 1.32), (3.6, 1.6, 0.08), mats["M_ShellPlate"], col_arch, bevel=0.02)
    make_box("Breach_CentralCoverTrim", (0.0, 24.0, 0.14), (4.12, 2.12, 0.24), mats["M_ShellSteel"], col_arch, bevel=0.03)

    # Breach floor deck (x -39..39, y 20..36, z 0) + sub-floor backing slab.
    make_box("Breach_FloorBacking", (0.0, 28.0, -0.35), (82.0, 18.0, 0.66), mats["M_ShellGrate"], col_arch, bevel=0.0)
    for ix in range(-9, 10):
        fx = ix * 4.0
        for fy in (22.0, 26.0, 30.0, 34.0):
            use_grate = (abs(fx) <= 8.0 and fy in (22.0, 26.0))
            spawn_instance(f"Floor_{ix:+03d}_{int(fy)}", me_grate if use_grate else me_floor, col_arch, loc=(fx, fy, 0.0))

    # South band wall (y = 20.0, north face at 20.3): open trench mouth (x -10..10, z 0..4.5) and approach doors (x +-28..+-23, z 3.5..7.0).
    # Solid wall segments matching exact door clearances.
    make_box("BandWall_CenterLintel", (0.0, 20.0, 9.75), (20.0, 0.60, 10.50), mats["M_ShellHull"], col_arch, bevel=0.03)
    for sx, tag in ((-1, "W"), (1, "E")):
        # Pier between trench mouth (+-10) and approach door (+-23): x 10..23, full height 0..15.
        make_box(f"BandWall_PierInner_{tag}", (sx * 16.5, 20.0, 7.5), (13.0, 0.60, 15.0), mats["M_ShellHull"], col_arch, bevel=0.03)
        # Sill under approach door (x 23..28, z 0..3.5) and lintel above (z 7.0..15.0).
        make_box(f"BandWall_DoorSill_{tag}", (sx * 25.5, 20.0, 1.75), (5.0, 0.60, 3.5), mats["M_ShellSteel"], col_arch, bevel=0.03)
        make_box(f"BandWall_DoorLintel_{tag}", (sx * 25.5, 20.0, 11.0), (5.0, 0.60, 8.0), mats["M_ShellHull"], col_arch, bevel=0.03)
        # Outer pier (x 28..39, full height 0..15).
        make_box(f"BandWall_PierOuter_{tag}", (sx * 33.5, 20.0, 7.5), (11.0, 0.60, 15.0), mats["M_ShellHull"], col_arch, bevel=0.03)
        # Real Keel Portal surrounds on the approach ramp doors (500 x 350 cm opening at x=+-25.5, y=20.3, z=3.5).
        spawn_instance(f"ApproachDoor_Portal_{tag}", me_portal, col_arch, loc=(sx * 25.5, 20.3, 3.5), rot_deg=(0.0, 0.0, 90.0))
        # Real Keel WallBay cladding along the solid inner/outer piers facing +Y (rot Z = +90 deg so +X points +Y).
        for k, bx in enumerate((12.0, 16.0, 20.0, 30.0, 34.0, 38.0)):
            bay_mesh = me_wall_mach if bx == 16.0 else (me_wall_vent if bx in (12.0, 34.0) else me_wall)
            spawn_instance(f"BandWallBay_{tag}_{k}", bay_mesh, col_arch,
                           loc=(sx * bx, 20.3, 0.0), rot_deg=(0.0, 0.0, 90.0), scale=(1.0, 1.0, 15.0 / 7.6))
        # Approach ramp from door (y 20.3, z 3.5) down to Breach floor (y 28.3, z 0.0), width 5 m (x 23..28).
        make_ramp(f"ApproachRamp_{tag}", sx * 25.5 - 2.5, sx * 25.5 + 2.5, 20.3, 28.3, 3.5, 0.0, 0.32, mats["M_ShellSteel"], col_arch, axis="Y")
        # Glowing cyan side guide curbs along approach ramp edges.
        for edge_x in (sx * 25.5 - 2.45, sx * 25.5 + 2.45):
            make_ramp(f"ApproachRamp_Guide_{tag}_{edge_x:+.1f}", edge_x - 0.06, edge_x + 0.06, 20.4, 28.2, 3.54, 0.04, 0.05, mats["M_ShellGlowCyan"], col_arch, axis="Y")

    # Trench mouth side frame pillars + overhead arch beam (x +-10, y 20.3, z 0..4.5).
    for sx, tag in ((-1, "W"), (1, "E")):
        make_box(f"TrenchMouth_Jamb_{tag}", (sx * 10.15, 20.45, 2.25), (0.45, 0.70, 4.50), mats["M_ShellSteel"], col_arch, bevel=0.04)
    make_box("TrenchMouth_Header", (0.0, 20.45, 4.72), (20.8, 0.78, 0.50), mats["M_ShellSteel"], col_arch, bevel=0.04)
    make_box("TrenchMouth_HeaderGlow", (0.0, 20.82, 4.55), (19.6, 0.05, 0.06), mats["M_ShellGlowBlue"], col_arch, bevel=0.0)
    # Dark Cradle hall backing behind the south band wall so the open trench mouth has believable spatial depth.
    make_box("Cradle_HallFloor", (0.0, 12.0, -0.05), (44.0, 16.0, 0.10), mats["M_ShellGrate"], col_arch, bevel=0.0)
    make_box("Cradle_HallBackdrop", (0.0, 4.0, 7.5), (44.0, 0.5, 15.0), mats["M_ShellHull"], col_arch, bevel=0.0)

    # West & East Docks (x +-39..+-50, y 20..36, z 0..3.5) and Dock-to-Breach + Dock-to-Catwalk ramps.
    for sx, tag in ((-1, "W"), (1, "E")):
        make_box(f"Dock_Deck_{tag}", (sx * 44.5, 28.0, 1.75), (11.0, 16.0, 3.50), mats["M_ShellHull"], col_arch, bevel=0.03)
        make_box(f"Dock_EndWall_{tag}", (sx * 50.0, 28.0, 7.5), (0.60, 16.0, 15.0), mats["M_ShellHull"], col_arch, bevel=0.03)
        # Floor dock ramp: x +-39 (z 3.5) -> +-32 (z 0.0), y 22.5..27.5.
        x_hi, x_lo = sx * 39.0, sx * 32.0
        make_ramp(f"DockFloorRamp_{tag}", x_hi, x_lo, 22.5, 27.5, 3.5, 0.0, 0.30, mats["M_ShellSteel"], col_arch, axis="X")
        # Catwalk dock ramp: x +-39 (z 3.5) -> +-32 (z 6.5), y 31.0..36.0.
        make_ramp(f"DockCatwalkRamp_{tag}", x_hi, x_lo, 31.0, 36.0, 3.5, 6.5, 0.32, mats["M_ShellSteel"], col_arch, axis="X")
        # End wall bays framing the west/east Breach ends above the dock decks.
        for by in (22.0, 26.0, 30.0, 34.0):
            spawn_instance(f"DockWallBay_{tag}_{int(by)}", me_wall, col_arch,
                           loc=(sx * 49.5, by, 3.5), rot_deg=(0.0, 0.0, 0.0 if sx < 0 else 180.0), scale=(1.0, 1.0, 11.5 / 7.6))

    # North panoramic space-window wall (y = 36.0, window opening x -32..32, z 7.6..13.8).
    make_box("NorthWall_LowerBulkhead", (0.0, 36.3, 3.80), (78.0, 0.65, 7.60), mats["M_ShellHull"], col_arch, bevel=0.04)
    # Architectural panel pilasters, dado beam & baseboard trim along the lower bulkhead under the catwalk (no smooth flat wall).
    make_box("NorthWall_LowerDado", (0.0, 35.92, 3.20), (64.0, 0.16, 0.28), mats["M_ShellSteel"], col_arch, bevel=0.025)
    make_box("NorthWall_LowerSkirt", (0.0, 35.88, 0.32), (64.0, 0.24, 0.64), mats["M_ShellSteel"], col_arch, bevel=0.03)
    for px in range(-32, 33, 4):
        make_box(f"NorthWall_Pilaster_{px:+03d}", (float(px), 35.88, 3.10), (0.34, 0.26, 6.10), mats["M_ShellSteel"], col_arch, bevel=0.03)
        if px < 32:
            make_box(f"NorthWall_PanelHi_{px:+03d}", (float(px) + 2.0, 35.94, 4.65), (3.30, 0.10, 2.35), mats["M_ShellPlate"], col_arch, bevel=0.025)
            make_box(f"NorthWall_PanelLo_{px:+03d}", (float(px) + 2.0, 35.94, 1.85), (3.30, 0.10, 2.15), mats["M_ShellHull"], col_arch, bevel=0.025)
    make_box("NorthWall_UpperLintel", (0.0, 36.3, 14.40), (78.0, 0.72, 1.25), mats["M_ShellSteel"], col_arch, bevel=0.04)
    make_box("NorthWall_WindowSill", (0.0, 36.1, 7.55), (65.0, 0.85, 0.28), mats["M_ShellSteel"], col_arch, bevel=0.03)
    make_box("NorthWall_SillVein", (0.0, 35.66, 7.58), (64.0, 0.05, 0.06), mats["M_ShellGlowBlue"], col_arch, bevel=0.0)
    for sx, tag in ((-1, "W"), (1, "E")):
        make_box(f"NorthWall_Flank_{tag}", (sx * 35.5, 36.3, 10.7), (7.0, 0.70, 6.4), mats["M_ShellHull"], col_arch, bevel=0.04)
    # Sculpted vertical mullions framing the panoramic window every 8 m (aligned cleanly with rib rhythm).
    for mx in (-32.0, -24.0, -16.0, -8.0, 0.0, 8.0, 16.0, 24.0, 32.0):
        make_box(f"WindowMullion_{mx:+.0f}", (mx, 36.25, 10.7), (0.58, 0.92, 6.50), mats["M_ShellSteel"], col_arch, bevel=0.04, segments=3)
        make_box(f"WindowMullionPlate_{mx:+.0f}", (mx, 35.75, 10.7), (0.36, 0.14, 5.80), mats["M_ShellPlate"], col_arch, bevel=0.02)
    # Horizontal transoms across the panoramic window for scale depth.
    make_box("WindowTransom_Upper", (0.0, 36.28, 12.1), (64.0, 0.44, 0.24), mats["M_ShellSteel"], col_arch, bevel=0.02)
    # Exterior space backdrop + distant blue-lit atmospheric gas-giant rim arcing visibly across the panoramic windows.
    make_box("Space_BackdropPlane", (0.0, 72.0, 14.0), (160.0, 0.2, 62.0), space_mat, col_arch, bevel=0.0)
    bpy.ops.mesh.primitive_uv_sphere_add(segments=56, ring_count=36, radius=16.5, location=(14.0, 60.0, 8.5))
    planet = bpy.context.active_object
    planet.name = "Space_DistantPlanet"
    planet.data.materials.append(planet_mat)
    for p in planet.data.polygons:
        p.use_smooth = True
    link_obj(planet, col_arch)

    # 4. Coffered Breach Ceiling (separate collection so overhead cutaway hides ceiling camera visibility cleanly).
    make_box("Ceiling_MainSlab", (0.0, 28.0, 15.35), (84.0, 17.5, 0.70), mats["M_ShellGrate"], col_ceil, bevel=0.0)
    # Longitudinal ceiling girders running east-west flanking the rib anchor line (y = 26).
    for cy in (21.6, 24.2, 27.8, 31.2, 34.6):
        make_box(f"Ceiling_Girder_Y{cy:.1f}", (0.0, cy, 14.88), (78.0, 0.65, 0.42), mats["M_ShellHull"], col_ceil, bevel=0.04)
    # Transverse ceiling structural bays framing each of the 5 TornRib anchor collars.
    for cx in (-35.0, -21.0, -6.5, 6.5, 21.0, 35.0):
        make_box(f"Ceiling_CrossBeam_X{cx:+.1f}", (cx, 28.0, 14.82), (0.85, 16.0, 0.52), mats["M_ShellSteel"], col_ceil, bevel=0.04)
    # Recessed ceiling coffer frames centered around each TornRib root (x = -28,-13,0,13,28, y = 26).
    for rname, rx, ryaw in rib_specs:
        cframe = make_box(f"Ceiling_RibPocket_{rname}", (rx, 26.0, 14.96), (3.4, 4.0, 0.18), mats["M_ShellSteel"], col_ceil, bevel=0.03)
        cframe.rotation_euler = (0.0, 0.0, math.radians(ryaw))

    # 5. Fixture-Seated Practical Lighting (zero floating lights!).
    def add_area(name, loc, rot_deg, color, power, size_x, size_y, spread_deg=110.0):
        ld = bpy.data.lights.new(name, type="AREA")
        ld.shape = "RECTANGLE"
        ld.size = size_x
        ld.size_y = size_y
        ld.color = color
        ld.energy = power
        if hasattr(ld, "spread"):
            ld.spread = math.radians(spread_deg)
        lo = bpy.data.objects.new(name, ld)
        lo.location = Vector(loc)
        lo.rotation_euler = Euler(tuple(math.radians(a) for a in rot_deg), "XYZ")
        col_lights.objects.link(lo)
        return lo

    def add_point(name, loc, color, power, radius=0.22):
        ld = bpy.data.lights.new(name, type="POINT")
        ld.color = color
        ld.energy = power
        ld.shadow_soft_size = radius
        lo = bpy.data.objects.new(name, ld)
        lo.location = Vector(loc)
        col_lights.objects.link(lo)
        return lo

    lamp_warm = (1.0, 0.86, 0.68)
    amber_core = (1.0, 0.48, 0.12)
    space_cool = (0.44, 0.66, 1.0)
    cradle_violet = (0.58, 0.46, 0.92)

    # 5a. CatwalkTruss recessed luminaire cove lights (tucked inside the Z=5.32 baffled coves on south & north girders).
    for cx in (-24.0, -12.0, 0.0, 12.0, 24.0):
        # South-facing cove (y = 33.5 - 1.88 = 31.62, z = 6.1 - 0.85 = 5.25), tilted slightly south into the Breach floor.
        add_area(f"Light_CatwalkCove_S_{cx:+.0f}", (cx, 31.62, 5.24), (-16.0, 0.0, 0.0),
                 lamp_warm, 1550.0, 10.5, 0.14, spread_deg=110.0)
        # Soft upward-grazing truss fill tucked right below the catwalk soffit so Warren pockets & yokes never crush to black.
        add_area(f"Light_CatwalkTrussBounce_{cx:+.0f}", (cx, 30.80, 4.70), (138.0, 0.0, 0.0),
                 lamp_warm, 260.0, 9.5, 0.30, spread_deg=120.0)
        # North-facing cove under catwalk (y = 35.38, z = 5.24).
        add_area(f"Light_CatwalkCove_N_{cx:+.0f}", (cx, 35.38, 5.24), (8.0, 0.0, 0.0),
                 lamp_warm, 680.0, 10.5, 0.14, spread_deg=100.0)

    # 5b. TornRib recessed floor-facing (-Y) luminaire strips + localized sheared amber core point lights.
    for rname, rx, ryaw in rib_specs:
        yr = math.radians(ryaw)
        c, s = math.cos(yr), math.sin(yr)
        def rib_world(lx, ly, lz):
            return (rx + (lx * c - ly * s) * 1.6, 26.0 + (lx * s + ly * c) * 1.6, 15.0 + lz * 1.6)
        # Warm luminaire strip tucked just outside the rib's recessed -Y belly baffle (local y ~ -0.05, z ~ -1.70 -> world z ~ 12.28).
        lpos = rib_world(0.0, -0.06, -1.70)
        add_area(f"Light_RibLuminaire_{rname}", lpos, (-42.0, 0.0, ryaw),
                 lamp_warm, 1850.0, 0.22, 3.1, spread_deg=95.0)
        # Upward coffer bounce from the rib luminaire onto ceiling girders, anchor collar & neighbor rib cheeks.
        add_area(f"Light_RibCeilingBounce_{rname}", rib_world(0.0, -0.35, -1.30), (180.0, 0.0, ryaw),
                 (0.76, 0.72, 0.94), 680.0, 2.8, 2.8, spread_deg=135.0)
        # Localized warm amber core light inside the exposed multi-tube sheared core tip (lights torn shards & sagging cables).
        apos = rib_world(0.0, 0.58, -3.90)
        add_point(f"Light_RibAmberCore_{rname}", apos, amber_core, 1950.0, radius=0.22)
        # Secondary low cable rim fill slightly beneath the sheared core so sagging cables catch warm amber edge glints.
        add_point(f"Light_RibCableRim_{rname}", rib_world(0.0, 0.40, -4.55), amber_core, 520.0, radius=0.18)

    # 5c. Cool deep-space starlight streaming steeply through the y = 36 panoramic window mullions onto ribs, catwalk & columns.
    for wx in (-20.0, 0.0, 20.0):
        add_area(f"Light_SpaceWindowRim_{wx:+.0f}", (wx, 37.2, 11.4), (-52.0, 0.0, 180.0),
                 space_cool, 2800.0, 18.0, 5.2, spread_deg=95.0)

    # 5d. Subtle indirect architectural spill from Cradle trench mouth (y = 20) & west/east bridge docks (x = +-39).
    add_area("Light_TrenchMouthSpill", (0.0, 19.6, 2.4), (72.0, 0.0, 0.0), cradle_violet, 1050.0, 16.0, 3.6, spread_deg=115.0)
    for sx, tag in ((-1, "W"), (1, "E")):
        add_area(f"Light_DockSpill_{tag}", (sx * 41.0, 27.0, 6.2), (0.0, -sx * 68.0, 0.0),
                 lamp_warm, 1150.0, 10.0, 4.5, spread_deg=115.0)

    # 5e. Overhead cutaway inspection fill (disabled in all in-room hero shots; enabled ONLY during overhead routing render).
    overhead_fill = add_area("Light_OverheadRoutingFill", (0.0, 28.0, 46.0), (0.0, 0.0, 0.0),
                             (0.86, 0.88, 0.98), 22000.0, 96.0, 28.0, spread_deg=145.0)
    overhead_fill.hide_render = True
    overhead_fill.hide_viewport = True

    # World: low deep-violet ambient so shadows remain grounded & readable without washing out specular contrast.
    world = bpy.data.worlds.new("World_KeelBreach")
    scene.world = world
    world.use_nodes = True
    wnt = world.node_tree
    bg = wnt.nodes.get("Background")
    if bg:
        bg.inputs["Color"].default_value = (0.018, 0.015, 0.032, 1.0)
        bg.inputs["Strength"].default_value = 0.55

    # 6. Named Cameras (matching Unreal 90 deg HFOV = 18 mm lens on 36 mm sensor).
    def add_camera(name, loc, target, lens=18.0, clip_end=250.0):
        cd = bpy.data.cameras.new(name)
        cd.lens = lens
        cd.sensor_width = 36.0
        cd.clip_start = 0.1
        cd.clip_end = clip_end
        co = bpy.data.objects.new(name, cd)
        co.location = Vector(loc)
        direction = (Vector(target) - Vector(loc)).normalized()
        co.rotation_euler = direction.to_track_quat("-Z", "Y").to_euler()
        col_cams.objects.link(co)
        return co

    cams = {
        # Matched unobstructed floor-level View 22: stands in the open Breach floor (-5.8, 24.0, 1.8), 100% clear of
        # all 4 TallColumns, the south band wall jambs, and central cover; frames TornRib_03/04/05, full CatwalkTruss
        # underside/coves, tall columns, and north panoramic space window.
        "view22": add_camera("Cam_View22_Floor_Matched", (-5.80, 24.00, 1.80), (12.50, 29.20, 8.80), lens=18.0),
        # Diagnostic legacy View 22 (sits 25 cm inside TallColumn_400x300 SW corner at (-20.0, 23.0, 2.5)).
        "legacy22": add_camera("Cam_View22_Legacy_Occluded", (-20.00, 23.00, 2.50), (0.00, 27.00, 12.50), lens=18.0),
        # Elevated catwalk-bridge view from the west catwalk entry (-33.5, 32.0, 8.1) showing the walkable catwalk deck
        # + panoramic window/planet on the left, CatwalkTruss drop-off, and receding TornRib bays & tall columns across the hall.
        "bridge": add_camera("Cam_Bridge_Catwalk", (-33.50, 32.00, 8.10), (6.00, 27.20, 8.40), lens=18.0),
        # Matched Unreal 11_hero_breach camera for direct before/after comparison.
        "view11": add_camera("Cam_View11_Breach_Matched", (-7.00, 25.00, 8.20), (12.00, 36.00, 10.50), lens=18.0),
        # Overhead cutaway routing view (slightly angled steep telephoto so ramp slopes, door portals, catwalk, columns
        # and all 5 TornRib bays read cleanly without crushing or blowing out).
        "overhead": add_camera("Cam_Overhead_Routing", (0.00, 13.50, 56.00), (0.00, 28.00, 3.00), lens=23.5),
        # Tight unobstructed hero close-up of central TornRib from south-west (-5.6, 21.8, 7.4 -> 0.0, 27.6, 10.1):
        # clears the west column completely and frames the full TornRib (full ceiling anchor collar + gussets down to
        # sheared amber core & hanging cables) PLUS the sculpted CatwalkTruss beneath the panoramic window.
        "closeup": add_camera("Cam_Hero_Closeup", (-5.60, 21.80, 7.40), (0.00, 27.60, 10.10), lens=18.0),
    }
    scene.camera = cams["view22"]
    return scene, cams, col_ceil, overhead_fill


def configure_cycles(scene, samples, res_x, res_y):
    scene.render.engine = "CYCLES"
    prefs = bpy.context.preferences.addons["cycles"].preferences
    device_used = "CPU"
    for backend in ("OPTIX", "CUDA"):
        try:
            prefs.compute_device_type = backend
            prefs.get_devices()
            gpu_devices = [d for d in prefs.devices if d.type == backend]
            if gpu_devices:
                for d in prefs.devices:
                    d.use = (d.type == backend)
                scene.cycles.device = "GPU"
                device_used = f"GPU ({backend}: {gpu_devices[0].name})"
                break
        except Exception:
            pass
    if device_used == "CPU":
        scene.cycles.device = "CPU"

    scene.cycles.samples = samples
    scene.cycles.use_adaptive_sampling = True
    scene.cycles.adaptive_threshold = 0.02
    scene.cycles.use_denoising = True
    scene.cycles.max_bounces = 8
    scene.cycles.diffuse_bounces = 3
    scene.cycles.glossy_bounces = 4
    scene.cycles.transmission_bounces = 4
    scene.cycles.sample_clamp_indirect = 8.0

    scene.render.resolution_x = res_x
    scene.render.resolution_y = res_y
    scene.render.resolution_percentage = 100
    scene.render.image_settings.file_format = "JPEG"
    scene.render.image_settings.quality = 93

    # Filmic / AgX balanced contrast for dark metallic sci-fi architecture.
    view_settings = scene.view_settings
    for view_xform in ("AgX", "Filmic"):
        try:
            view_settings.view_transform = view_xform
            break
        except Exception:
            pass
    for look_name in ("AgX - Medium High Contrast", "Medium High Contrast", "None"):
        try:
            view_settings.look = look_name
            break
        except Exception:
            pass
    view_settings.exposure = 0.25
    print(f"Cycles configured: {device_used}, {samples} samples, {res_x}x{res_y}, transform={view_settings.view_transform}, look={view_settings.look}")


def render_shots(scene, cams, col_ceil, overhead_fill, only=None):
    SHOT_DIR.mkdir(parents=True, exist_ok=True)
    # High south/north wall lintels & ceiling-reaching WallBay haunches to hide ONLY during the overhead routing cutaway.
    overhead_cutaway_prefixes = (
        "BandWall_CenterLintel",
        "BandWall_DoorLintel_",
        "BandWallBay_",
        "NorthWall_UpperLintel",
        "BandWall_PierInner_",
        "BandWall_PierOuter_",
    )
    cutaway_objs = [o for o in bpy.data.objects if o.name.startswith(overhead_cutaway_prefixes)]

    shot_map = [
        ("view22", "breach_01_view22_floor.jpg", False),
        ("bridge", "breach_02_bridge_catwalk.jpg", False),
        ("view11", "breach_03_view11_matched.jpg", False),
        ("overhead", "breach_04_overhead_routing.jpg", True),
        ("closeup", "breach_05_hero_closeup.jpg", False),
    ]
    for key, filename, is_overhead in shot_map:
        if only is not None and key not in only:
            continue
        scene.camera = cams[key]
        for obj in col_ceil.objects:
            obj.hide_render = is_overhead
        for obj in cutaway_objs:
            obj.hide_render = is_overhead
        overhead_fill.hide_render = not is_overhead
        out_path = SHOT_DIR / filename
        scene.render.filepath = str(out_path)
        print(f"Rendering {key} -> {out_path} (overhead_cutaway={is_overhead})...")
        bpy.ops.render.render(write_still=True)
        print(f"Saved {out_path} ({out_path.stat().st_size} bytes)")
    # Restore visibility for saved/interactive state.
    for obj in col_ceil.objects:
        obj.hide_render = False
    for obj in cutaway_objs:
        obj.hide_render = False
    overhead_fill.hide_render = True
    scene.camera = cams["view22"]


def main():
    opts = parse_args()
    scene, cams, col_ceil, overhead_fill = build_breach_scene()
    configure_cycles(scene, opts["samples"], opts["res_x"], opts["res_y"])
    BLEND_OUT.parent.mkdir(parents=True, exist_ok=True)
    bpy.ops.wm.save_as_mainfile(filepath=str(BLEND_OUT), compress=True)
    print(f"Saved editable Blender scene: {BLEND_OUT} ({BLEND_OUT.stat().st_size} bytes)")
    if opts["render"]:
        render_shots(scene, cams, col_ceil, overhead_fill, only=opts["only"])


if __name__ == "__main__":
    main()
