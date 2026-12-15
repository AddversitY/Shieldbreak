"""Creekbed prep: procedural Dry Upper Bank vs Damp Creek Edge sandstone reference board.

Blender-only offline lookdev prep (Blender 5.3.0+, Cycles CPU, zero external assets).
Builds an editable .blend containing:
  - One shared procedural weathered-sandstone coupon mesh (`Mesh_SandstoneCoupon`, 1.00 m x 1.00 m)
    linked to both `Coupon_DryUpperBank` (left) and `Coupon_DampCreekEdge` (right) with identical
    transform scale (1, 1, 1) and OBJECT-linked material slots.
  - One shared procedural strata/grain node group (`NG_Sandstone_Strata_Pattern`) so both materials
    sample the exact same geological bedding, meso sand-pitting, and fine quartz sand grain in local
    Object space.
  - Two editable procedural materials:
      * `M_Creekbed_Sandstone_DryUpperBank`  (matte sun-baked buff-tan, dusty ledges, R 0.80-0.96)
      * `M_Creekbed_Sandstone_DampCreekEdge` (porosity-darkened, spatial capillary waterline +
        vertical crack wicking, gritty water-film Coat IOR 1.333, R 0.18-0.72)
  - Single neutral D65 raking SUN light (parallel rays -> identical incidence & irradiance on both
    coupons, single clean specular highlight), pure achromatic neutral sky dome fill, orthographic
    camera (identical view vector & pixel scale), aligned 1.00 m scale bar (0.10 m segments),
    neutral reflectance swatches, calibration spheres (18% matte grey + H2O water coat), and crisp
    in-scene labels with full shadow clearance.

Usage (from WSL via Windows Blender 5.3.0):
  blender.exe --background --factory-startup --python <script> -- \
      --save-blend <path/to/creekbed_sandstone_reference_board.blend> \
      [--render-out <path/to/creekbed_sandstone_dry_vs_damp.png>] \
      [--samples 96]
"""

import argparse
import math
import os
import sys

import bmesh
import bpy
from mathutils import Euler, Vector, noise


# ---------------------------------------------------------------------------
# Constants (metric, 1 BU = 1 m)
# ---------------------------------------------------------------------------
COUPON_SIZE = 1.00          # 1.00 m x 1.00 m sandstone coupon
COUPON_HALF = COUPON_SIZE * 0.5
COUPON_X_OFFSET = 0.68      # Left at -0.68 m, Right at +0.68 m (0.36 m clean gap)
COUPON_Z_CENTER = 0.06      # Vertical center of coupons on the 16:9 board
COUPON_GRID_RES = 192       # 192 x 192 front relief grid (~74k tris, crisp stepped sandstone strata)
COUPON_BASE_THICK = 0.044   # Minimum solid slab thickness behind deepest recess
COUPON_RELIEF = 0.102       # Max additional sculpted relief depth -> total ~0.146 m

# Single neutral D65 raking sun: upper-left-front, ~54 deg azimuth off -Y, ~25 deg elevation.
# Parallel rays ensure identical incidence angle and irradiance on both coupons.
SUN_DIR_FROM = Vector((-0.73, -0.55, 0.41)).normalized()


# ---------------------------------------------------------------------------
# Scene & collection helpers
# ---------------------------------------------------------------------------
def clear_scene():
    bpy.ops.wm.read_factory_settings(use_empty=True)
    scene = bpy.context.scene
    scene.unit_settings.system = "METRIC"
    scene.unit_settings.scale_length = 1.0
    return scene


def make_collection(scene, name):
    col = bpy.data.collections.new(name)
    scene.collection.children.link(col)
    return col


def link_to_collection(obj, col):
    for existing in list(obj.users_collection):
        existing.objects.unlink(obj)
    col.objects.link(obj)


# ---------------------------------------------------------------------------
# Procedural weathered sandstone coupon mesh (100% deterministic, shared data-block)
# ---------------------------------------------------------------------------
def _fbm(p, octaves=4, lacunarity=2.05, gain=0.5):
    total = 0.0
    amp = 1.0
    freq = 1.0
    norm = 0.0
    for _ in range(octaves):
        total += amp * noise.noise(p * freq)
        norm += amp
        amp *= gain
        freq *= lacunarity
    return total / norm if norm > 0.0 else 0.0


def _ridged_fbm(p, octaves=3, lacunarity=2.15, gain=0.52):
    total = 0.0
    amp = 1.0
    freq = 1.0
    norm = 0.0
    for _ in range(octaves):
        n = 1.0 - abs(noise.noise(p * freq))
        total += amp * (n * n)
        norm += amp
        amp *= gain
        freq *= lacunarity
    return total / norm if norm > 0.0 else 0.0


def _smoothstep(edge0, edge1, x):
    if edge1 == edge0:
        return 0.0 if x < edge0 else 1.0
    t = max(0.0, min(1.0, (x - edge0) / (edge1 - edge0)))
    return t * t * (3.0 - 2.0 * t)


def _continuous_bed_step(phase):
    """Continuous asymmetric sedimentary sandstone terrace profile (zero wrap discontinuity).

    phase in [0, 1):
      0.00..0.14: crisp weathered riser (spans ~4.5 quads at 192 res -> sharp yet artifact-free)
      0.14..0.84: subtly terraced sandstone shelf
      0.84..1.00: crisp recessed bedding undercut back to 0.0 at phase == 1.0
    """
    p = phase % 1.0
    if p < 0.14:
        return _smoothstep(0.0, 0.14, p)
    elif p < 0.84:
        t = (p - 0.14) / 0.70
        return 1.0 - 0.14 * t
    else:
        return 0.86 * (1.0 - _smoothstep(0.84, 1.0, p))


def _sandstone_height(x, z):
    """Evaluate front protrusion depth (positive = toward -Y) for coupon local (x, z) in [-0.5, 0.5]."""
    # 1. Separable X * Z chamfer -> ZERO 45-degree corner miter pinch, crisp cut geological slab!
    dx = COUPON_HALF - abs(x)
    dz = COUPON_HALF - abs(z)
    chip_jitter = 0.0042 * _fbm(Vector((x * 12.0 + 3.1, z * 12.0 - 2.4, 1.7)), octaves=3)
    cx = _smoothstep(0.0, 0.015, dx + chip_jitter)
    cz = _smoothstep(0.0, 0.015, dz + chip_jitter)
    edge_chamfer = cx * cz

    # 2. Broad geological block form: diagonal canyon shelf + shallow water-worn concavity
    macro = 0.5 + 0.5 * _fbm(Vector((x * 1.75 + 1.2, z * 1.55 - 0.7, 0.4)), octaves=4)
    runnel_d = abs((x - 0.09) * 0.70 + (z + 0.06) * 0.48 + 0.055 * math.sin(z * 5.0))
    runnel = 1.0 - _smoothstep(0.035, 0.24, runnel_d)
    shoulder = 0.5 + 0.5 * math.cos(math.pi * min(1.0, math.hypot((x + 0.22) * 1.35, (z - 0.16) * 1.25)))

    # 3. Natural brittle fracture joints (tighter, crisp irregular fractures with subtle cleavage step)
    j1_curve = (
        -0.165
        + 0.044 * math.sin(z * 4.5 + 0.5)
        + 0.020 * _fbm(Vector((x * 5.0, z * 6.5, 11.4)), octaves=3)
    )
    j1_dist = x - j1_curve
    j1_active = _smoothstep(-0.20, -0.08, z + 0.07 * x)
    # Tight brittle groove (1.5 cm half-width) with angular chipped edge modulation
    j1_w = 0.0145 + 0.004 * abs(_fbm(Vector((x * 14.0, z * 14.0, 2.9)), octaves=2))
    j1_groove = (1.0 - _smoothstep(0.0, j1_w, abs(j1_dist))) * j1_active
    j1_step = (_smoothstep(-0.018, 0.018, j1_dist) - 0.5) * 0.11 * j1_active

    j2_curve = (
        0.195
        - 0.048 * math.cos(z * 4.0 - 0.3)
        + 0.019 * _fbm(Vector((x * 5.2, z * 6.0, 19.7)), octaves=3)
    )
    j2_dist = x - j2_curve
    j2_active = 1.0 - _smoothstep(0.14, 0.28, z - 0.06 * x)
    j2_w = 0.0135 + 0.0038 * abs(_fbm(Vector((x * 13.0, z * 13.0, 7.1)), octaves=2))
    j2_groove = (1.0 - _smoothstep(0.0, j2_w, abs(j2_dist))) * j2_active
    j2_step = (_smoothstep(-0.017, 0.017, j2_dist) - 0.5) * -0.095 * j2_active

    # 4. Cross-bedded sedimentary sandstone strata (continuous stepped ledges + fine laminations)
    warp = 0.044 * _fbm(Vector((x * 2.1 - 4.1, z * 1.8 + 2.6, 5.2)), octaves=3)
    u_bed = z + 0.062 * x + warp + 0.011 * _smoothstep(-0.018, 0.018, j1_dist) * j1_active

    # Primary blocky sandstone beds (~6.0 beds/m)
    bed_primary = _continuous_bed_step(u_bed * 6.0 + 2.10)
    bed_strength = 0.68 + 0.32 * _fbm(Vector((x * 1.8 + 7.2, z * 2.3, 3.3)), octaves=2)

    # Secondary thinner eroded sandstone laminations (~14.5 beds/m)
    bed_secondary = _continuous_bed_step(u_bed * 14.5 + 0.45)
    lam_weight = 0.50 + 0.50 * _fbm(Vector((x * 3.0 - 1.4, z * 3.8, 9.1)), octaves=2)

    # 5. Horizontal bedding-plane parting fissures (non-stacking union -> zero T-junction pit!)
    part1_z = -0.075 + 0.026 * math.sin(x * 3.9 + 0.4) + 0.015 * _fbm(Vector((x * 5.8, z * 5.8, 23.1)), octaves=3)
    part1 = 1.0 - _smoothstep(0.0, 0.0155, abs(z - part1_z))

    part2_z = 0.235 - 0.020 * math.cos(x * 3.4 - 0.7) + 0.013 * _fbm(Vector((x * 5.4, z * 5.4, 31.3)), octaves=3)
    part2 = (1.0 - _smoothstep(0.0, 0.014, abs(z - part2_z))) * _smoothstep(-0.34, 0.04, x)

    # Smooth-max / max union of fracture grooves prevents double-depth dark pits at crack intersections!
    fracture_depth = max(0.22 * j1_groove, 0.19 * j2_groove, 0.20 * part1, 0.13 * part2)

    # 6. Brittle rock angular cleavage + fine weathered spalling (no isolated round dimple dots)
    ridge = _ridged_fbm(Vector((x * 6.2 + 2.2, z * 9.0 - 1.5, 4.4)), octaves=3)
    meso = _fbm(Vector((x * 11.5 - 3.0, z * 13.0 + 1.8, 6.2)), octaves=3)
    fine_chip = _ridged_fbm(Vector((x * 18.0 - 5.1, z * 20.0 + 3.2, 8.7)), octaves=2)

    # Combine relief contributions
    h = (
        0.24 * macro
        + 0.17 * shoulder
        + 0.36 * bed_primary * bed_strength
        + 0.12 * bed_secondary * lam_weight
        + 0.13 * ridge
        + 0.06 * meso
        + 0.045 * fine_chip
        + j1_step
        + j2_step
        - 0.16 * runnel
        - fracture_depth
    )
    h = max(0.05, min(1.05, h))

    # Crisp cut slab edge: preserve ~80% relief up to perimeter with tight 1.5 cm chamfer
    slab_relief = COUPON_RELIEF * h * (0.26 + 0.74 * edge_chamfer)
    rim_base = COUPON_BASE_THICK * (0.80 + 0.20 * edge_chamfer)
    return rim_base + slab_relief


def build_shared_coupon_mesh(name="Mesh_SandstoneCoupon"):
    """Build one manifold, UV-mapped, procedurally sculpted sandstone slab mesh."""
    bm = bmesh.new()
    n = COUPON_GRID_RES
    uv_layer = bm.loops.layers.uv.new("UVMap")

    # Front surface grid (facing -Y; y = -depth)
    front = []
    for iz in range(n + 1):
        v = iz / n
        z = -COUPON_HALF + v * COUPON_SIZE
        row = []
        for ix in range(n + 1):
            u = ix / n
            x = -COUPON_HALF + u * COUPON_SIZE
            depth = _sandstone_height(x, z)
            row.append(bm.verts.new((x, -depth, z)))
        front.append(row)

    # Front faces (outward normal points toward -Y)
    for iz in range(n):
        for ix in range(n):
            f = bm.faces.new((
                front[iz][ix],
                front[iz][ix + 1],
                front[iz + 1][ix + 1],
                front[iz + 1][ix],
            ))
            f.smooth = True

    # Back perimeter ring at Y = 0.0 (for watertight solid rock slab)
    back_bottom = [bm.verts.new((-COUPON_HALF + (ix / n) * COUPON_SIZE, 0.0, -COUPON_HALF)) for ix in range(n + 1)]
    back_top = [bm.verts.new((-COUPON_HALF + (ix / n) * COUPON_SIZE, 0.0, COUPON_HALF)) for ix in range(n + 1)]
    back_left = [back_bottom[0]] + [
        bm.verts.new((-COUPON_HALF, 0.0, -COUPON_HALF + (iz / n) * COUPON_SIZE)) for iz in range(1, n)
    ] + [back_top[0]]
    back_right = [back_bottom[n]] + [
        bm.verts.new((COUPON_HALF, 0.0, -COUPON_HALF + (iz / n) * COUPON_SIZE)) for iz in range(1, n)
    ] + [back_top[n]]

    # Stitch 4 crisp sawn-rock side skirts (bottom, top, left, right)
    for ix in range(n):
        f_bot = bm.faces.new((back_bottom[ix], back_bottom[ix + 1], front[0][ix + 1], front[0][ix]))
        f_bot.smooth = False
        f_top = bm.faces.new((front[n][ix], front[n][ix + 1], back_top[ix + 1], back_top[ix]))
        f_top.smooth = False
    for iz in range(n):
        f_left = bm.faces.new((back_left[iz], front[iz][0], front[iz + 1][0], back_left[iz + 1]))
        f_left.smooth = False
        f_right = bm.faces.new((front[iz][n], back_right[iz], back_right[iz + 1], front[iz + 1][n]))
        f_right.smooth = False

    # Close back face at Y = 0
    back_loop = back_bottom[:-1] + back_right[:-1] + list(reversed(back_top[1:])) + list(reversed(back_left[1:]))
    f_back = bm.faces.new(list(reversed(back_loop)))
    f_back.smooth = False

    bmesh.ops.recalc_face_normals(bm, faces=bm.faces)

    # Planar UVs from local X, Z
    for face in bm.faces:
        for loop in face.loops:
            co = loop.vert.co
            loop[uv_layer].uv = ((co.x + COUPON_HALF) / COUPON_SIZE, (co.z + COUPON_HALF) / COUPON_SIZE)

    mesh = bpy.data.meshes.new(name)
    bm.to_mesh(mesh)
    bm.free()
    mesh.update()
    return mesh


# ---------------------------------------------------------------------------
# Procedural Sandstone Shader Library (100% node-based, clean & editable)
# ---------------------------------------------------------------------------
def _set_ramp(ramp, stops):
    """Configure a Blender ColorRamp with a list of (pos, (r, g, b, a)) tuples."""
    elems = ramp.elements
    while len(elems) > 2:
        elems.remove(elems[-1])
    elems[0].position, elems[0].color = stops[0]
    elems[1].position, elems[1].color = stops[-1]
    for pos, col in stops[1:-1]:
        e = elems.new(pos)
        e.color = col


def build_sandstone_pattern_group(name="NG_Sandstone_Strata_Pattern"):
    """Shared procedural geology node group so Dry & Damp coupons share identical rock strata & sand grit."""
    ng = bpy.data.node_groups.new(name, "ShaderNodeTree")
    iface = ng.interface

    iface.new_socket(name="Vector", in_out="INPUT", socket_type="NodeSocketVector")
    iface.new_socket(name="Strata Scale", in_out="INPUT", socket_type="NodeSocketFloat").default_value = 1.0
    iface.new_socket(name="Meso Grit Scale", in_out="INPUT", socket_type="NodeSocketFloat").default_value = 54.0
    iface.new_socket(name="Grain Scale", in_out="INPUT", socket_type="NodeSocketFloat").default_value = 150.0

    for out_name in (
        "Strata_Bands",
        "Medium_Mottle",
        "Meso_Grit",
        "Fine_Grain",
        "Quartz_Sparkle",
        "Bedding_Fissures",
        "Macro_Bump_Height",
        "Micro_Bump_Height",
    ):
        iface.new_socket(name=out_name, in_out="OUTPUT", socket_type="NodeSocketFloat")

    nodes = ng.nodes
    links = ng.links

    gi = nodes.new("NodeGroupInput")
    gi.location = (-1420, 0)
    go = nodes.new("NodeGroupOutput")
    go.location = (1260, 0)

    # 1. Domain warp for organic cross-bedding
    warp_noise = nodes.new("ShaderNodeTexNoise")
    warp_noise.label = "Strata Domain Warp"
    warp_noise.location = (-1160, 360)
    warp_noise.inputs["Scale"].default_value = 2.0
    warp_noise.inputs["Detail"].default_value = 4.0
    warp_noise.inputs["Roughness"].default_value = 0.56
    links.new(gi.outputs["Vector"], warp_noise.inputs["Vector"])

    mix_warp = nodes.new("ShaderNodeMix")
    mix_warp.data_type = "VECTOR"
    mix_warp.label = "Apply Domain Warp"
    mix_warp.location = (-920, 300)
    mix_warp.inputs["Factor"].default_value = 0.10
    links.new(gi.outputs["Vector"], mix_warp.inputs[4])         # A (VECTOR)
    links.new(warp_noise.outputs["Color"], mix_warp.inputs[5])  # B (VECTOR)

    # 2. Anisotropic sedimentary bedding coordinates (tilted ~3.6 deg, compressed vertically)
    bed_map = nodes.new("ShaderNodeMapping")
    bed_map.label = "Sedimentary Bedding Coords"
    bed_map.location = (-680, 360)
    bed_map.inputs["Rotation"].default_value = (0.0, math.radians(-3.6), 0.0)
    bed_map.inputs["Scale"].default_value = (1.30, 1.30, 10.8)
    links.new(mix_warp.outputs[1], bed_map.inputs["Vector"])

    # Primary strata bands
    strata_scale_mul = nodes.new("ShaderNodeMath")
    strata_scale_mul.operation = "MULTIPLY"
    strata_scale_mul.location = (-680, 100)
    strata_scale_mul.inputs[1].default_value = 2.45
    links.new(gi.outputs["Strata Scale"], strata_scale_mul.inputs[0])

    strata_noise = nodes.new("ShaderNodeTexNoise")
    strata_noise.label = "Primary Strata Bands"
    strata_noise.location = (-420, 360)
    strata_noise.inputs["Detail"].default_value = 6.0
    strata_noise.inputs["Roughness"].default_value = 0.65
    strata_noise.inputs["Distortion"].default_value = 0.25
    links.new(bed_map.outputs["Vector"], strata_noise.inputs["Vector"])
    links.new(strata_scale_mul.outputs["Value"], strata_noise.inputs["Scale"])

    # Fine sedimentary laminations
    lam_noise = nodes.new("ShaderNodeTexNoise")
    lam_noise.label = "Fine Laminations"
    lam_noise.location = (-420, 90)
    lam_noise.inputs["Scale"].default_value = 11.0
    lam_noise.inputs["Detail"].default_value = 5.0
    lam_noise.inputs["Roughness"].default_value = 0.62
    lam_noise.inputs["Distortion"].default_value = 0.20
    links.new(bed_map.outputs["Vector"], lam_noise.inputs["Vector"])

    strata_blend = nodes.new("ShaderNodeMix")
    strata_blend.data_type = "FLOAT"
    strata_blend.label = "Combine Strata + Laminations"
    strata_blend.location = (-140, 260)
    strata_blend.inputs["Factor"].default_value = 0.34
    links.new(strata_noise.outputs["Factor"], strata_blend.inputs[2])
    links.new(lam_noise.outputs["Factor"], strata_blend.inputs[3])

    strata_contrast = nodes.new("ShaderNodeMapRange")
    strata_contrast.label = "Strata Contrast"
    strata_contrast.location = (120, 260)
    strata_contrast.inputs["From Min"].default_value = 0.24
    strata_contrast.inputs["From Max"].default_value = 0.76
    links.new(strata_blend.outputs[0], strata_contrast.inputs["Value"])

    # 3. Medium weathering mottle (isotropic iron-oxide & mineral variation)
    mottle_noise = nodes.new("ShaderNodeTexNoise")
    mottle_noise.label = "Medium Weathering Mottle"
    mottle_noise.location = (-420, -170)
    mottle_noise.inputs["Scale"].default_value = 4.0
    mottle_noise.inputs["Detail"].default_value = 6.0
    mottle_noise.inputs["Roughness"].default_value = 0.68
    links.new(gi.outputs["Vector"], mottle_noise.inputs["Vector"])

    # 4. Meso sandstone pitting & coarse eroded grit (clearly visible & tactile at 1080p!)
    meso_grit_noise = nodes.new("ShaderNodeTexNoise")
    meso_grit_noise.label = "Meso Sandstone Grit"
    meso_grit_noise.location = (-420, -400)
    meso_grit_noise.inputs["Detail"].default_value = 10.0
    meso_grit_noise.inputs["Roughness"].default_value = 0.78
    links.new(gi.outputs["Vector"], meso_grit_noise.inputs["Vector"])
    links.new(gi.outputs["Meso Grit Scale"], meso_grit_noise.inputs["Scale"])

    meso_vor_scale = nodes.new("ShaderNodeMath")
    meso_vor_scale.operation = "MULTIPLY"
    meso_vor_scale.location = (-680, -580)
    meso_vor_scale.inputs[1].default_value = 1.25
    links.new(gi.outputs["Meso Grit Scale"], meso_vor_scale.inputs[0])

    meso_vor = nodes.new("ShaderNodeTexVoronoi")
    meso_vor.label = "Meso Sandstone Pores"
    meso_vor.feature = "F1"
    meso_vor.location = (-420, -620)
    links.new(gi.outputs["Vector"], meso_vor.inputs["Vector"])
    links.new(meso_vor_scale.outputs["Value"], meso_vor.inputs["Scale"])

    # Contrast-boost Voronoi cells so sandstone pits & coarse sand granules read sharply (not soft noise)
    meso_vor_crisp = nodes.new("ShaderNodeMapRange")
    meso_vor_crisp.location = (-220, -620)
    meso_vor_crisp.inputs["From Min"].default_value = 0.15
    meso_vor_crisp.inputs["From Max"].default_value = 0.85
    links.new(meso_vor.outputs["Distance"], meso_vor_crisp.inputs["Value"])

    meso_mix = nodes.new("ShaderNodeMix")
    meso_mix.data_type = "FLOAT"
    meso_mix.label = "Combined Meso Grit"
    meso_mix.location = (20, -480)
    meso_mix.inputs["Factor"].default_value = 0.48
    links.new(meso_grit_noise.outputs["Factor"], meso_mix.inputs[2])
    links.new(meso_vor_crisp.outputs["Result"], meso_mix.inputs[3])

    # 5. Fine sugary quartz sand grain (isotropic cellular grains + sharp high-detail noise)
    grain_noise = nodes.new("ShaderNodeTexNoise")
    grain_noise.label = "Fine Quartz Sand Grain"
    grain_noise.location = (-420, -860)
    grain_noise.inputs["Detail"].default_value = 12.0
    grain_noise.inputs["Roughness"].default_value = 0.86
    links.new(gi.outputs["Vector"], grain_noise.inputs["Vector"])
    links.new(gi.outputs["Grain Scale"], grain_noise.inputs["Scale"])

    grain_vor_scale = nodes.new("ShaderNodeMath")
    grain_vor_scale.operation = "MULTIPLY"
    grain_vor_scale.location = (-680, -1080)
    grain_vor_scale.inputs[1].default_value = 1.35
    links.new(gi.outputs["Grain Scale"], grain_vor_scale.inputs[0])

    grain_vor = nodes.new("ShaderNodeTexVoronoi")
    grain_vor.label = "Micro Quartz Crystals"
    grain_vor.feature = "F1"
    grain_vor.location = (-420, -1080)
    links.new(gi.outputs["Vector"], grain_vor.inputs["Vector"])
    links.new(grain_vor_scale.outputs["Value"], grain_vor.inputs["Scale"])

    grain_vor_crisp = nodes.new("ShaderNodeMapRange")
    grain_vor_crisp.location = (-220, -1080)
    grain_vor_crisp.inputs["From Min"].default_value = 0.12
    grain_vor_crisp.inputs["From Max"].default_value = 0.82
    links.new(grain_vor.outputs["Distance"], grain_vor_crisp.inputs["Value"])

    grain_mix = nodes.new("ShaderNodeMix")
    grain_mix.data_type = "FLOAT"
    grain_mix.label = "Combined Fine Sand Grain"
    grain_mix.location = (20, -920)
    grain_mix.inputs["Factor"].default_value = 0.55
    links.new(grain_noise.outputs["Factor"], grain_mix.inputs[2])
    links.new(grain_vor_crisp.outputs["Result"], grain_mix.inputs[3])

    # Isolated pale quartz mineral flecks (for tiny sugary crystal glints on both dry & wet stone)
    sparkle_mask = nodes.new("ShaderNodeMapRange")
    sparkle_mask.label = "Quartz Mineral Flecks"
    sparkle_mask.location = (260, -1080)
    sparkle_mask.inputs["From Min"].default_value = 0.72
    sparkle_mask.inputs["From Max"].default_value = 0.94
    links.new(grain_vor.outputs["Distance"], sparkle_mask.inputs["Value"])

    # 6. Bedding-aligned hairline micro-fissures (subtle horizontal rock seams, never painted-on webs)
    fissure_map = nodes.new("ShaderNodeMapping")
    fissure_map.label = "Bedding Fissure Coords"
    fissure_map.location = (-680, -1320)
    fissure_map.inputs["Rotation"].default_value = (0.0, math.radians(-3.6), 0.0)
    fissure_map.inputs["Scale"].default_value = (1.1, 1.1, 5.2)
    links.new(mix_warp.outputs[1], fissure_map.inputs["Vector"])

    fissure_vor = nodes.new("ShaderNodeTexVoronoi")
    fissure_vor.label = "Bedding Hairline Cracks"
    fissure_vor.feature = "DISTANCE_TO_EDGE"
    fissure_vor.location = (-420, -1320)
    fissure_vor.inputs["Scale"].default_value = 2.6
    fissure_vor.inputs["Randomness"].default_value = 0.85
    links.new(fissure_map.outputs["Vector"], fissure_vor.inputs["Vector"])

    fissure_raw = nodes.new("ShaderNodeMapRange")
    fissure_raw.label = "Isolate Bedding Hairlines"
    fissure_raw.location = (-160, -1320)
    fissure_raw.inputs["From Min"].default_value = 0.0
    fissure_raw.inputs["From Max"].default_value = 0.022
    fissure_raw.inputs["To Min"].default_value = 1.0
    fissure_raw.inputs["To Max"].default_value = 0.0
    links.new(fissure_vor.outputs["Distance"], fissure_raw.inputs["Value"])

    fissure_gate = nodes.new("ShaderNodeMapRange")
    fissure_gate.location = (-160, -1120)
    fissure_gate.inputs["From Min"].default_value = 0.46
    fissure_gate.inputs["From Max"].default_value = 0.74
    links.new(mottle_noise.outputs["Factor"], fissure_gate.inputs["Value"])

    fissure_mask = nodes.new("ShaderNodeMath")
    fissure_mask.operation = "MULTIPLY"
    fissure_mask.label = "Organic Bedding Fissures"
    fissure_mask.location = (120, -1240)
    links.new(fissure_raw.outputs["Result"], fissure_mask.inputs[0])
    links.new(fissure_gate.outputs["Result"], fissure_mask.inputs[1])

    # 7. Multi-scale bump heights (Macro strata vs Granular sandstone grit)
    macro_m1 = nodes.new("ShaderNodeMath")
    macro_m1.operation = "MULTIPLY_ADD"
    macro_m1.location = (460, 120)
    macro_m1.inputs[1].default_value = 0.62
    links.new(strata_contrast.outputs["Result"], macro_m1.inputs[0])

    mottle_w = nodes.new("ShaderNodeMath")
    mottle_w.operation = "MULTIPLY"
    mottle_w.location = (200, -120)
    mottle_w.inputs[1].default_value = 0.28
    links.new(mottle_noise.outputs["Factor"], mottle_w.inputs[0])
    links.new(mottle_w.outputs["Value"], macro_m1.inputs[2])

    fissure_w = nodes.new("ShaderNodeMath")
    fissure_w.operation = "MULTIPLY"
    fissure_w.location = (400, -300)
    fissure_w.inputs[1].default_value = 0.30
    links.new(fissure_mask.outputs["Value"], fissure_w.inputs[0])

    macro_height = nodes.new("ShaderNodeMath")
    macro_height.operation = "SUBTRACT"
    macro_height.label = "Macro Height"
    macro_height.location = (720, 40)
    links.new(macro_m1.outputs["Value"], macro_height.inputs[0])
    links.new(fissure_w.outputs["Value"], macro_height.inputs[1])

    micro_mix = nodes.new("ShaderNodeMix")
    micro_mix.data_type = "FLOAT"
    micro_mix.label = "Meso + Fine Grain Height"
    micro_mix.location = (720, -520)
    micro_mix.inputs["Factor"].default_value = 0.50
    links.new(meso_mix.outputs[0], micro_mix.inputs[2])
    links.new(grain_mix.outputs[0], micro_mix.inputs[3])

    # Wire outputs
    links.new(strata_contrast.outputs["Result"], go.inputs["Strata_Bands"])
    links.new(mottle_noise.outputs["Factor"], go.inputs["Medium_Mottle"])
    links.new(meso_mix.outputs[0], go.inputs["Meso_Grit"])
    links.new(grain_mix.outputs[0], go.inputs["Fine_Grain"])
    links.new(sparkle_mask.outputs["Result"], go.inputs["Quartz_Sparkle"])
    links.new(fissure_mask.outputs["Value"], go.inputs["Bedding_Fissures"])
    links.new(macro_height.outputs["Value"], go.inputs["Macro_Bump_Height"])
    links.new(micro_mix.outputs[0], go.inputs["Micro_Bump_Height"])
    return ng


def _build_base_sandstone_albedo(nodes, links, pattern_node, y_offset=280):
    """Create the shared warm tan/buff Creekbed sandstone base albedo nodes (returns final color socket)."""
    strata_mottle = nodes.new("ShaderNodeMix")
    strata_mottle.data_type = "FLOAT"
    strata_mottle.label = "Strata + Mottle Lookup"
    strata_mottle.location = (-580, y_offset)
    strata_mottle.inputs["Factor"].default_value = 0.25
    links.new(pattern_node.outputs["Strata_Bands"], strata_mottle.inputs[2])
    links.new(pattern_node.outputs["Medium_Mottle"], strata_mottle.inputs[3])

    # Core Creekbed warm canyon sandstone ramp (linear RGB calibrated for AgX)
    sand_ramp = nodes.new("ShaderNodeValToRGB")
    sand_ramp.label = "Creekbed Sandstone Palette"
    sand_ramp.location = (-360, y_offset + 20)
    _set_ramp(sand_ramp.color_ramp, [
        (0.00, (0.235, 0.126, 0.064, 1.0)),  # Rich iron-ochre sandstone bed
        (0.30, (0.388, 0.246, 0.136, 1.0)),  # Core warm canyon tan
        (0.66, (0.518, 0.366, 0.222, 1.0)),  # Sun-baked buff sandstone
        (1.00, (0.635, 0.488, 0.336, 1.0)),  # Pale quartz-rich buff ledge
    ])
    links.new(strata_mottle.outputs[0], sand_ramp.inputs["Fac"])

    # Crisp granular mineral speckle from meso grit + fine quartz grain (0.78..1.20 multiplier)
    speckle_mix = nodes.new("ShaderNodeMix")
    speckle_mix.data_type = "FLOAT"
    speckle_mix.location = (-560, y_offset - 220)
    speckle_mix.inputs["Factor"].default_value = 0.55
    links.new(pattern_node.outputs["Meso_Grit"], speckle_mix.inputs[2])
    links.new(pattern_node.outputs["Fine_Grain"], speckle_mix.inputs[3])

    grain_tint = nodes.new("ShaderNodeMapRange")
    grain_tint.label = "Quartz Granular Speckle"
    grain_tint.location = (-340, y_offset - 220)
    grain_tint.inputs["To Min"].default_value = 0.78
    grain_tint.inputs["To Max"].default_value = 1.20
    links.new(speckle_mix.outputs[0], grain_tint.inputs["Value"])

    mul_speckle = nodes.new("ShaderNodeMix")
    mul_speckle.data_type = "RGBA"
    mul_speckle.blend_type = "MULTIPLY"
    mul_speckle.label = "Apply Grain Speckle"
    mul_speckle.location = (-60, y_offset)
    mul_speckle.inputs["Factor"].default_value = 1.0
    links.new(sand_ramp.outputs["Color"], mul_speckle.inputs[6])    # A (RGBA)
    links.new(grain_tint.outputs["Result"], mul_speckle.inputs[7])  # B (RGBA scalar broadcast)

    # Subtle pale quartz-crystal flecks (reads as sugary sandstone mineral grit)
    quartz_mix = nodes.new("ShaderNodeMix")
    quartz_mix.data_type = "RGBA"
    quartz_mix.label = "Pale Quartz Mineral Flecks"
    quartz_mix.location = (140, y_offset)
    quartz_mix.inputs[7].default_value = (0.78, 0.68, 0.55, 1.0)
    quartz_fac = nodes.new("ShaderNodeMath")
    quartz_fac.operation = "MULTIPLY"
    quartz_fac.location = (-60, y_offset - 220)
    quartz_fac.inputs[1].default_value = 0.24
    links.new(pattern_node.outputs["Quartz_Sparkle"], quartz_fac.inputs[0])
    links.new(quartz_fac.outputs["Value"], quartz_mix.inputs["Factor"])
    links.new(mul_speckle.outputs[2], quartz_mix.inputs[6])

    # Restrained warm-umber darkening inside bedding hairline fissures
    crack_darken = nodes.new("ShaderNodeMix")
    crack_darken.data_type = "RGBA"
    crack_darken.label = "Subtle Bedding Fissure Tint"
    crack_darken.location = (340, y_offset)
    crack_darken.inputs[7].default_value = (0.16, 0.10, 0.056, 1.0)
    crack_fac = nodes.new("ShaderNodeMath")
    crack_fac.operation = "MULTIPLY"
    crack_fac.location = (140, y_offset - 220)
    crack_fac.inputs[1].default_value = 0.24
    links.new(pattern_node.outputs["Bedding_Fissures"], crack_fac.inputs[0])
    links.new(crack_fac.outputs["Value"], crack_darken.inputs["Factor"])
    links.new(quartz_mix.outputs[2], crack_darken.inputs[6])

    return crack_darken.outputs[2]


def build_dry_sandstone_material(pattern_group, name="M_Creekbed_Sandstone_DryUpperBank"):
    """Dry Upper Bank sandstone: sun-baked matte tan, crisp dusty ledges, sugary quartz grit, R 0.80-0.96."""
    mat = bpy.data.materials.new(name)
    nt = mat.node_tree
    nodes = nt.nodes
    links = nt.links
    nodes.clear()

    tex_coord = nodes.new("ShaderNodeTexCoord")
    tex_coord.location = (-1220, 100)

    pat = nodes.new("ShaderNodeGroup")
    pat.node_tree = pattern_group
    pat.label = "Shared Sandstone Pattern"
    pat.location = (-940, 100)
    links.new(tex_coord.outputs["Object"], pat.inputs["Vector"])

    # Shared base sandstone albedo
    base_col = _build_base_sandstone_albedo(nodes, links, pat, y_offset=340)

    # Distinct upward-facing pale chalky silt/dust settled on horizontal sandstone benches (Normal.Z)
    geom = nodes.new("ShaderNodeNewGeometry")
    geom.location = (-580, -140)
    sep_n = nodes.new("ShaderNodeSeparateXYZ")
    sep_n.location = (-360, -140)
    links.new(geom.outputs["Normal"], sep_n.inputs["Vector"])

    up_mask = nodes.new("ShaderNodeMapRange")
    up_mask.label = "Upward Ledge Dust Mask"
    up_mask.interpolation_type = "SMOOTHSTEP"
    up_mask.location = (-140, -140)
    up_mask.inputs["From Min"].default_value = 0.20
    up_mask.inputs["From Max"].default_value = 0.64
    links.new(sep_n.outputs["Z"], up_mask.inputs["Value"])

    # Keep AO tight and gentle so crevices stay crisp and dusty without muddy dark halos
    ao = nodes.new("ShaderNodeAmbientOcclusion")
    ao.samples = 4
    ao.location = (-140, -380)
    ao.inputs["Distance"].default_value = 0.085

    dust_breakup = nodes.new("ShaderNodeMath")
    dust_breakup.operation = "MULTIPLY"
    dust_breakup.location = (100, -140)
    links.new(up_mask.outputs["Result"], dust_breakup.inputs[0])
    links.new(pat.outputs["Medium_Mottle"], dust_breakup.inputs[1])

    dust_strength = nodes.new("ShaderNodeMath")
    dust_strength.operation = "MULTIPLY"
    dust_strength.location = (300, -140)
    dust_strength.inputs[1].default_value = 0.66
    links.new(dust_breakup.outputs["Value"], dust_strength.inputs[0])

    mix_dust = nodes.new("ShaderNodeMix")
    mix_dust.data_type = "RGBA"
    mix_dust.label = "Dry Ledge Silt & Dust"
    mix_dust.location = (560, 300)
    mix_dust.inputs[7].default_value = (0.76, 0.64, 0.49, 1.0)  # Pale chalky sandstone dust on flat benches
    links.new(dust_strength.outputs["Value"], mix_dust.inputs["Factor"])
    links.new(base_col, mix_dust.inputs[6])

    ao_remap = nodes.new("ShaderNodeMapRange")
    ao_remap.label = "Dry Crevice AO"
    ao_remap.location = (100, -380)
    ao_remap.inputs["From Min"].default_value = 0.16
    ao_remap.inputs["From Max"].default_value = 1.00
    ao_remap.inputs["To Min"].default_value = 0.78
    ao_remap.inputs["To Max"].default_value = 1.00
    links.new(ao.outputs["AO"], ao_remap.inputs["Value"])

    final_col = nodes.new("ShaderNodeMix")
    final_col.data_type = "RGBA"
    final_col.blend_type = "MULTIPLY"
    final_col.label = "Apply Dry Crevice AO"
    final_col.location = (780, 300)
    final_col.inputs["Factor"].default_value = 1.0
    links.new(mix_dust.outputs[2], final_col.inputs[6])
    links.new(ao_remap.outputs["Result"], final_col.inputs[7])

    # Chalky porous sandstone roughness: 0.80 (quartz flecks) to 0.96 (powdery dusty ledges)
    rough_base = nodes.new("ShaderNodeMapRange")
    rough_base.label = "Dry Sandstone Roughness"
    rough_base.location = (320, -20)
    rough_base.inputs["To Min"].default_value = 0.80
    rough_base.inputs["To Max"].default_value = 0.94
    links.new(pat.outputs["Micro_Bump_Height"], rough_base.inputs["Value"])

    rough_dust = nodes.new("ShaderNodeMath")
    rough_dust.operation = "ADD"
    rough_dust.use_clamp = True
    rough_dust.location = (560, -20)
    links.new(rough_base.outputs["Result"], rough_dust.inputs[0])

    dust_r_add = nodes.new("ShaderNodeMath")
    dust_r_add.operation = "MULTIPLY"
    dust_r_add.location = (360, -240)
    dust_r_add.inputs[1].default_value = 0.08
    links.new(dust_breakup.outputs["Value"], dust_r_add.inputs[0])
    links.new(dust_r_add.outputs["Value"], rough_dust.inputs[1])

    # Crisp 3-stage granular sandstone bump (strong tactile meso-pitting + sugary quartz grain)
    bump_macro = nodes.new("ShaderNodeBump")
    bump_macro.label = "Macro Strata Bump"
    bump_macro.location = (180, -600)
    bump_macro.inputs["Strength"].default_value = 0.56
    bump_macro.inputs["Distance"].default_value = 0.018
    links.new(pat.outputs["Macro_Bump_Height"], bump_macro.inputs["Height"])

    bump_meso = nodes.new("ShaderNodeBump")
    bump_meso.label = "Meso Sandstone Grit Bump"
    bump_meso.location = (440, -600)
    bump_meso.inputs["Strength"].default_value = 0.72
    bump_meso.inputs["Distance"].default_value = 0.0080
    links.new(pat.outputs["Meso_Grit"], bump_meso.inputs["Height"])
    links.new(bump_macro.outputs["Normal"], bump_meso.inputs["Normal"])

    bump_fine = nodes.new("ShaderNodeBump")
    bump_fine.label = "Fine Quartz Grain Bump"
    bump_fine.location = (700, -600)
    bump_fine.inputs["Strength"].default_value = 0.78
    bump_fine.inputs["Distance"].default_value = 0.0042
    links.new(pat.outputs["Fine_Grain"], bump_fine.inputs["Height"])
    links.new(bump_meso.outputs["Normal"], bump_fine.inputs["Normal"])

    # Principled BSDF (dry porous dielectric, Oren-Nayar powdery diffuse, zero water coat)
    bsdf = nodes.new("ShaderNodeBsdfPrincipled")
    bsdf.location = (1020, 140)
    bsdf.inputs["Metallic"].default_value = 0.0
    bsdf.inputs["IOR"].default_value = 1.52
    bsdf.inputs["Specular IOR Level"].default_value = 0.30
    bsdf.inputs["Diffuse Roughness"].default_value = 0.82
    bsdf.inputs["Coat Weight"].default_value = 0.0
    links.new(final_col.outputs[2], bsdf.inputs["Base Color"])
    links.new(rough_dust.outputs["Value"], bsdf.inputs["Roughness"])
    links.new(bump_fine.outputs["Normal"], bsdf.inputs["Normal"])

    out = nodes.new("ShaderNodeOutputMaterial")
    out.location = (1360, 140)
    links.new(bsdf.outputs["BSDF"], out.inputs["Surface"])
    return mat


def build_damp_sandstone_material(pattern_group, name="M_Creekbed_Sandstone_DampCreekEdge"):
    """Damp Creek Edge sandstone: identical rock pattern, organic capillary waterline + gritty wet stone coat."""
    mat = bpy.data.materials.new(name)
    nt = mat.node_tree
    nodes = nt.nodes
    links = nt.links
    nodes.clear()

    tex_coord = nodes.new("ShaderNodeTexCoord")
    tex_coord.location = (-1520, 100)

    pat = nodes.new("ShaderNodeGroup")
    pat.node_tree = pattern_group
    pat.label = "Shared Sandstone Pattern"
    pat.location = (-1240, 180)
    links.new(tex_coord.outputs["Object"], pat.inputs["Vector"])

    # Identical underlying dry sandstone albedo
    dry_base_col = _build_base_sandstone_albedo(nodes, links, pat, y_offset=460)

    # -----------------------------------------------------------------------
    # Spatial Capillary Creek-Edge Waterline, Porous Fingering & Crack Wicking
    # -----------------------------------------------------------------------
    sep_obj = nodes.new("ShaderNodeSeparateXYZ")
    sep_obj.label = "Local Z (Creek Waterline)"
    sep_obj.location = (-1240, -200)
    links.new(tex_coord.outputs["Object"], sep_obj.inputs["Vector"])

    # Ambient occlusion for concave crevice moisture retention & tall capillary plumes up vertical cracks
    ao = nodes.new("ShaderNodeAmbientOcclusion")
    ao.samples = 4
    ao.location = (-1240, -480)
    ao.inputs["Distance"].default_value = 0.14

    inv_ao = nodes.new("ShaderNodeMapRange")
    inv_ao.label = "Crevice Concavity Mask"
    inv_ao.location = (-980, -480)
    inv_ao.inputs["From Min"].default_value = 0.28
    inv_ao.inputs["From Max"].default_value = 0.92
    inv_ao.inputs["To Min"].default_value = 1.0
    inv_ao.inputs["To Max"].default_value = 0.0
    links.new(ao.outputs["AO"], inv_ao.inputs["Value"])

    # Broad horizontal slope + porous stone mottle + meso porous fingering along the damp leading edge
    slope_x = nodes.new("ShaderNodeMath")
    slope_x.operation = "MULTIPLY"
    slope_x.location = (-980, -60)
    slope_x.inputs[1].default_value = 0.14  # Natural slight diagonal creek-bank waterline tilt
    links.new(sep_obj.outputs["X"], slope_x.inputs[0])

    wick_mottle = nodes.new("ShaderNodeMapRange")
    wick_mottle.location = (-980, -260)
    wick_mottle.inputs["To Min"].default_value = -0.22
    wick_mottle.inputs["To Max"].default_value = 0.22
    links.new(pat.outputs["Medium_Mottle"], wick_mottle.inputs["Value"])

    wick_strata = nodes.new("ShaderNodeMapRange")
    wick_strata.location = (-980, -720)
    wick_strata.inputs["To Min"].default_value = -0.09
    wick_strata.inputs["To Max"].default_value = 0.09
    links.new(pat.outputs["Strata_Bands"], wick_strata.inputs["Value"])

    # Fine porous capillary fingering right at the damp edge (prevents airbrushed horizontal gradient!)
    wick_pores = nodes.new("ShaderNodeMapRange")
    wick_pores.label = "Porous Capillary Fingering"
    wick_pores.location = (-980, -940)
    wick_pores.inputs["To Min"].default_value = -0.065
    wick_pores.inputs["To Max"].default_value = 0.065
    links.new(pat.outputs["Meso_Grit"], wick_pores.inputs["Value"])

    # Tall capillary moisture plumes climbing up vertical fracture joints
    wick_crevice = nodes.new("ShaderNodeMath")
    wick_crevice.operation = "MULTIPLY"
    wick_crevice.location = (-720, -480)
    wick_crevice.inputs[1].default_value = -0.34
    links.new(inv_ao.outputs["Result"], wick_crevice.inputs[0])

    z_w0 = nodes.new("ShaderNodeMath")
    z_w0.operation = "ADD"
    z_w0.location = (-720, -180)
    links.new(sep_obj.outputs["Z"], z_w0.inputs[0])
    links.new(slope_x.outputs["Value"], z_w0.inputs[1])

    z_w1 = nodes.new("ShaderNodeMath")
    z_w1.operation = "ADD"
    z_w1.location = (-540, -180)
    links.new(z_w0.outputs["Value"], z_w1.inputs[0])
    links.new(wick_mottle.outputs["Result"], z_w1.inputs[1])

    z_w2 = nodes.new("ShaderNodeMath")
    z_w2.operation = "ADD"
    z_w2.location = (-360, -180)
    links.new(z_w1.outputs["Value"], z_w2.inputs[0])
    links.new(wick_strata.outputs["Result"], z_w2.inputs[1])

    z_w3 = nodes.new("ShaderNodeMath")
    z_w3.operation = "ADD"
    z_w3.location = (-180, -180)
    links.new(z_w2.outputs["Value"], z_w3.inputs[0])
    links.new(wick_pores.outputs["Result"], z_w3.inputs[1])

    z_capillary = nodes.new("ShaderNodeMath")
    z_capillary.operation = "ADD"
    z_capillary.label = "Effective Capillary Height"
    z_capillary.location = (-20, -180)
    links.new(z_w3.outputs["Value"], z_capillary.inputs[0])
    links.new(wick_crevice.outputs["Value"], z_capillary.inputs[1])

    # 1) Porosity Dampness Mask: organic broken waterline + capillary absorption fringe
    porosity_grad = nodes.new("ShaderNodeMapRange")
    porosity_grad.label = "Capillary Porosity Fringe"
    porosity_grad.interpolation_type = "SMOOTHSTEP"
    porosity_grad.location = (180, -180)
    porosity_grad.inputs["From Min"].default_value = -0.04
    porosity_grad.inputs["From Max"].default_value = 0.28
    porosity_grad.inputs["To Min"].default_value = 0.96
    porosity_grad.inputs["To Max"].default_value = 0.14
    links.new(z_capillary.outputs["Value"], porosity_grad.inputs["Value"])

    # Localized stone permeability variation (dense strata absorb less than porous sandy beds)
    perm_mod = nodes.new("ShaderNodeMapRange")
    perm_mod.label = "Rock Permeability Modulation"
    perm_mod.location = (180, -420)
    perm_mod.inputs["To Min"].default_value = 0.84
    perm_mod.inputs["To Max"].default_value = 1.08
    links.new(pat.outputs["Medium_Mottle"], perm_mod.inputs["Value"])

    porosity_mottled = nodes.new("ShaderNodeMath")
    porosity_mottled.operation = "MULTIPLY"
    porosity_mottled.location = (380, -220)
    links.new(porosity_grad.outputs["Result"], porosity_mottled.inputs[0])
    links.new(perm_mod.outputs["Result"], porosity_mottled.inputs[1])

    # Upward-facing horizontal benches hold moisture pools
    geom = nodes.new("ShaderNodeNewGeometry")
    geom.location = (-480, -820)
    sep_n = nodes.new("ShaderNodeSeparateXYZ")
    sep_n.location = (-260, -820)
    links.new(geom.outputs["Normal"], sep_n.inputs["Vector"])

    ledge_pool = nodes.new("ShaderNodeMapRange")
    ledge_pool.label = "Ledge Moisture Pooling"
    ledge_pool.location = (-20, -820)
    ledge_pool.inputs["From Min"].default_value = 0.35
    ledge_pool.inputs["From Max"].default_value = 0.85
    ledge_pool.inputs["To Min"].default_value = 0.00
    ledge_pool.inputs["To Max"].default_value = 0.22
    links.new(sep_n.outputs["Z"], ledge_pool.inputs["Value"])

    crev_damp = nodes.new("ShaderNodeMath")
    crev_damp.operation = "MULTIPLY"
    crev_damp.location = (180, -640)
    crev_damp.inputs[1].default_value = 0.38
    links.new(inv_ao.outputs["Result"], crev_damp.inputs[0])

    wet_add1 = nodes.new("ShaderNodeMath")
    wet_add1.operation = "ADD"
    wet_add1.location = (540, -260)
    links.new(porosity_mottled.outputs["Value"], wet_add1.inputs[0])
    links.new(crev_damp.outputs["Value"], wet_add1.inputs[1])

    wetness_mask = nodes.new("ShaderNodeMath")
    wetness_mask.operation = "ADD"
    wetness_mask.use_clamp = True
    wetness_mask.label = "Final Porosity Wetness"
    wetness_mask.location = (700, -260)
    links.new(wet_add1.outputs["Value"], wetness_mask.inputs[0])
    links.new(ledge_pool.outputs["Result"], wetness_mask.inputs[1])

    # 2) Active Surface Water Film Mask:
    #    Restrained on exposed porous wet stone faces (~0.52-0.65 broken up by sand grit -> sparkling wet
    #    sandstone, NEVER glazed clay!), rising to ~0.90 ONLY in pooled lower pockets & crevices!
    film_base = nodes.new("ShaderNodeMapRange")
    film_base.label = "Splash-Zone Water Film"
    film_base.interpolation_type = "SMOOTHSTEP"
    film_base.location = (180, 40)
    film_base.inputs["From Min"].default_value = -0.18
    film_base.inputs["From Max"].default_value = 0.05
    film_base.inputs["To Min"].default_value = 0.64
    film_base.inputs["To Max"].default_value = 0.00
    links.new(z_capillary.outputs["Value"], film_base.inputs["Value"])

    # Break up open-face water film by sandstone grit pores so highlights shatter across grains
    film_grit_breakup = nodes.new("ShaderNodeMapRange")
    film_grit_breakup.label = "Grit Film Breakup"
    film_grit_breakup.location = (380, -20)
    film_grit_breakup.inputs["To Min"].default_value = 0.62
    film_grit_breakup.inputs["To Max"].default_value = 1.12
    links.new(pat.outputs["Meso_Grit"], film_grit_breakup.inputs["Value"])

    film_faces = nodes.new("ShaderNodeMath")
    film_faces.operation = "MULTIPLY"
    film_faces.location = (560, 40)
    links.new(film_base.outputs["Result"], film_faces.inputs[0])
    links.new(film_grit_breakup.outputs["Result"], film_faces.inputs[1])

    # Pooled glassy water collects selectively in wet lower crevices & horizontal ledges
    pocket_src = nodes.new("ShaderNodeMath")
    pocket_src.operation = "MAXIMUM"
    pocket_src.location = (380, -760)
    links.new(ledge_pool.outputs["Result"], pocket_src.inputs[0])
    links.new(crev_damp.outputs["Value"], pocket_src.inputs[1])

    pocket_film = nodes.new("ShaderNodeMath")
    pocket_film.operation = "MULTIPLY"
    pocket_film.location = (560, -100)
    links.new(wetness_mask.outputs["Value"], pocket_film.inputs[0])
    links.new(pocket_src.outputs["Value"], pocket_film.inputs[1])

    film_mask = nodes.new("ShaderNodeMath")
    film_mask.operation = "ADD"
    film_mask.use_clamp = True
    film_mask.label = "Surface Water Film Mask"
    film_mask.location = (740, 20)
    links.new(film_faces.outputs["Value"], film_mask.inputs[0])
    links.new(pocket_film.outputs["Value"], film_mask.inputs[1])

    # -----------------------------------------------------------------------
    # Porosity Albedo Darkening & Deeper Mineral Chroma
    # -----------------------------------------------------------------------
    wet_hsv = nodes.new("ShaderNodeHueSaturation")
    wet_hsv.label = "Wet Porosity Darken + Enrich"
    wet_hsv.location = (520, 460)
    wet_hsv.inputs["Hue"].default_value = 0.494        # Tiny warm-deep shift
    wet_hsv.inputs["Saturation"].default_value = 1.25  # Richer wet mineral chroma
    wet_hsv.inputs["Value"].default_value = 0.32       # Physical internal-scattering pore darkening
    links.new(dry_base_col, wet_hsv.inputs["Color"])

    mix_wet_col = nodes.new("ShaderNodeMix")
    mix_wet_col.data_type = "RGBA"
    mix_wet_col.label = "Blend Dry -> Damp/Wet Albedo"
    mix_wet_col.location = (760, 400)
    links.new(wetness_mask.outputs["Value"], mix_wet_col.inputs["Factor"])
    links.new(dry_base_col, mix_wet_col.inputs[6])
    links.new(wet_hsv.outputs["Color"], mix_wet_col.inputs[7])

    # Restrained dark wet creek-silt patina strictly inside saturated bottom crevices & partings
    silt_src = nodes.new("ShaderNodeMath")
    silt_src.operation = "MAXIMUM"
    silt_src.location = (580, -560)
    links.new(inv_ao.outputs["Result"], silt_src.inputs[0])
    links.new(pat.outputs["Bedding_Fissures"], silt_src.inputs[1])

    silt_mask_mul = nodes.new("ShaderNodeMath")
    silt_mask_mul.operation = "MULTIPLY"
    silt_mask_mul.location = (780, -460)
    links.new(film_mask.outputs["Value"], silt_mask_mul.inputs[0])
    links.new(silt_src.outputs["Value"], silt_mask_mul.inputs[1])

    silt_fac = nodes.new("ShaderNodeMath")
    silt_fac.operation = "MULTIPLY"
    silt_fac.location = (960, -460)
    silt_fac.inputs[1].default_value = 0.34
    links.new(silt_mask_mul.outputs["Value"], silt_fac.inputs[0])

    mix_silt = nodes.new("ShaderNodeMix")
    mix_silt.data_type = "RGBA"
    mix_silt.label = "Creek-Edge Wet Silt Accent"
    mix_silt.location = (980, 380)
    mix_silt.inputs[7].default_value = (0.048, 0.048, 0.030, 1.0)
    links.new(silt_fac.outputs["Value"], mix_silt.inputs["Factor"])
    links.new(mix_wet_col.outputs[2], mix_silt.inputs[6])

    # Open crevice AO so damp fissure interiors remain legible instead of crushing pure black
    ao_remap = nodes.new("ShaderNodeMapRange")
    ao_remap.label = "Damp Crevice AO"
    ao_remap.location = (800, 140)
    ao_remap.inputs["From Min"].default_value = 0.16
    ao_remap.inputs["From Max"].default_value = 1.00
    ao_remap.inputs["To Min"].default_value = 0.66
    ao_remap.inputs["To Max"].default_value = 1.00
    links.new(ao.outputs["AO"], ao_remap.inputs["Value"])

    final_col = nodes.new("ShaderNodeMix")
    final_col.data_type = "RGBA"
    final_col.blend_type = "MULTIPLY"
    final_col.label = "Apply Damp Crevice AO"
    final_col.location = (1200, 360)
    final_col.inputs["Factor"].default_value = 1.0
    links.new(mix_silt.outputs[2], final_col.inputs[6])
    links.new(ao_remap.outputs["Result"], final_col.inputs[7])

    # -----------------------------------------------------------------------
    # Gritty Wet Roughness + Granular Water-Film Coat (IOR 1.333, sandstone meniscus!)
    # -----------------------------------------------------------------------
    wet_rough = nodes.new("ShaderNodeMapRange")
    wet_rough.label = "Wetness -> Base Roughness"
    wet_rough.location = (820, -140)
    wet_rough.inputs["From Min"].default_value = 0.14
    wet_rough.inputs["From Max"].default_value = 1.00
    wet_rough.inputs["To Min"].default_value = 0.78
    wet_rough.inputs["To Max"].default_value = 0.24
    links.new(wetness_mask.outputs["Value"], wet_rough.inputs["Value"])

    # High-contrast sand-grain roughness breakup -> specular shatters into sparkling sandstone grit!
    grain_r_mod = nodes.new("ShaderNodeMapRange")
    grain_r_mod.label = "Sand Grain Roughness Breakup"
    grain_r_mod.location = (820, -680)
    grain_r_mod.inputs["To Min"].default_value = -0.10
    grain_r_mod.inputs["To Max"].default_value = 0.16
    links.new(pat.outputs["Micro_Bump_Height"], grain_r_mod.inputs["Value"])

    final_rough = nodes.new("ShaderNodeMath")
    final_rough.operation = "ADD"
    final_rough.use_clamp = True
    final_rough.location = (1060, -140)
    links.new(wet_rough.outputs["Result"], final_rough.inputs[0])
    links.new(grain_r_mod.outputs["Result"], final_rough.inputs[1])

    # Coat roughness: granular satin-wet (0.12-0.28) on exposed wet stone, slicker (0.06) in pooled crevices
    coat_rough_base = nodes.new("ShaderNodeMapRange")
    coat_rough_base.label = "Water Film Coat Roughness"
    coat_rough_base.location = (820, -900)
    coat_rough_base.inputs["From Min"].default_value = 0.05
    coat_rough_base.inputs["From Max"].default_value = 0.90
    coat_rough_base.inputs["To Min"].default_value = 0.28
    coat_rough_base.inputs["To Max"].default_value = 0.08
    links.new(film_mask.outputs["Value"], coat_rough_base.inputs["Value"])

    coat_r_grain = nodes.new("ShaderNodeMapRange")
    coat_r_grain.location = (820, -1120)
    coat_r_grain.inputs["To Min"].default_value = -0.045
    coat_r_grain.inputs["To Max"].default_value = 0.095
    links.new(pat.outputs["Fine_Grain"], coat_r_grain.inputs["Value"])

    coat_rough = nodes.new("ShaderNodeMath")
    coat_rough.operation = "ADD"
    coat_rough.use_clamp = True
    coat_rough.location = (1060, -900)
    links.new(coat_rough_base.outputs["Result"], coat_rough.inputs[0])
    links.new(coat_r_grain.outputs["Result"], coat_rough.inputs[1])

    # 3-stage Base Normal (full porous granular sandstone grit beneath the water film)
    bump_macro_base = nodes.new("ShaderNodeBump")
    bump_macro_base.label = "Macro Strata Bump"
    bump_macro_base.location = (440, -1200)
    bump_macro_base.inputs["Strength"].default_value = 0.54
    bump_macro_base.inputs["Distance"].default_value = 0.017
    links.new(pat.outputs["Macro_Bump_Height"], bump_macro_base.inputs["Height"])

    bump_meso_base = nodes.new("ShaderNodeBump")
    bump_meso_base.label = "Meso Damp Grit Bump"
    bump_meso_base.location = (700, -1200)
    bump_meso_base.inputs["Strength"].default_value = 0.68
    bump_meso_base.inputs["Distance"].default_value = 0.0075
    links.new(pat.outputs["Meso_Grit"], bump_meso_base.inputs["Height"])
    links.new(bump_macro_base.outputs["Normal"], bump_meso_base.inputs["Normal"])

    bump_fine_base = nodes.new("ShaderNodeBump")
    bump_fine_base.label = "Fine Damp Quartz Bump"
    bump_fine_base.location = (960, -1200)
    bump_fine_base.inputs["Strength"].default_value = 0.68
    bump_fine_base.inputs["Distance"].default_value = 0.0038
    links.new(pat.outputs["Fine_Grain"], bump_fine_base.inputs["Height"])
    links.new(bump_meso_base.outputs["Normal"], bump_fine_base.inputs["Normal"])

    # Water-Film Coat Normal: follows wet sandstone micro-grain so highlights sparkle as wet grit, NOT clay!
    bump_coat_macro = nodes.new("ShaderNodeBump")
    bump_coat_macro.label = "Water Coat Macro Normal"
    bump_coat_macro.location = (700, -1440)
    bump_coat_macro.inputs["Strength"].default_value = 0.28
    bump_coat_macro.inputs["Distance"].default_value = 0.011
    links.new(pat.outputs["Macro_Bump_Height"], bump_coat_macro.inputs["Height"])

    bump_coat_grit = nodes.new("ShaderNodeBump")
    bump_coat_grit.label = "Water Coat Gritty Meniscus"
    bump_coat_grit.location = (960, -1440)
    bump_coat_grit.inputs["Strength"].default_value = 0.44
    bump_coat_grit.inputs["Distance"].default_value = 0.0038
    links.new(pat.outputs["Micro_Bump_Height"], bump_coat_grit.inputs["Height"])
    links.new(bump_coat_macro.outputs["Normal"], bump_coat_grit.inputs["Normal"])

    # Principled BSDF (damp porous sandstone + gritty water-film coat)
    bsdf = nodes.new("ShaderNodeBsdfPrincipled")
    bsdf.location = (1460, 140)
    bsdf.inputs["Metallic"].default_value = 0.0
    bsdf.inputs["IOR"].default_value = 1.52
    bsdf.inputs["Specular IOR Level"].default_value = 0.46
    bsdf.inputs["Diffuse Roughness"].default_value = 0.42
    bsdf.inputs["Coat IOR"].default_value = 1.333  # Water
    links.new(final_col.outputs[2], bsdf.inputs["Base Color"])
    links.new(final_rough.outputs["Value"], bsdf.inputs["Roughness"])
    links.new(bump_fine_base.outputs["Normal"], bsdf.inputs["Normal"])
    links.new(film_mask.outputs["Value"], bsdf.inputs["Coat Weight"])
    links.new(coat_rough.outputs["Value"], bsdf.inputs["Coat Roughness"])
    links.new(bump_coat_grit.outputs["Normal"], bsdf.inputs["Coat Normal"])

    out = nodes.new("ShaderNodeOutputMaterial")
    out.location = (1800, 140)
    links.new(bsdf.outputs["BSDF"], out.inputs["Surface"])
    return mat


# ---------------------------------------------------------------------------
# Studio presentation board, neutral calibration tools, and in-scene labels
# ---------------------------------------------------------------------------
def _make_simple_mat(name, color, roughness=0.9, specular=0.25, emission=False, emission_strength=1.0):
    mat = bpy.data.materials.new(name)
    nt = mat.node_tree
    nodes = nt.nodes
    links = nt.links
    nodes.clear()
    out = nodes.new("ShaderNodeOutputMaterial")
    out.location = (300, 0)
    if emission:
        em = nodes.new("ShaderNodeEmission")
        em.inputs["Color"].default_value = (*color, 1.0)
        em.inputs["Strength"].default_value = emission_strength
        links.new(em.outputs["Emission"], out.inputs["Surface"])
    else:
        bsdf = nodes.new("ShaderNodeBsdfPrincipled")
        bsdf.inputs["Base Color"].default_value = (*color, 1.0)
        bsdf.inputs["Roughness"].default_value = roughness
        bsdf.inputs["Specular IOR Level"].default_value = specular
        links.new(bsdf.outputs["BSDF"], out.inputs["Surface"])
    return mat


def _make_plane_rect(name, center, size_x, size_z, mat, col):
    mesh = bpy.data.meshes.new(name)
    hx, hz = size_x * 0.5, size_z * 0.5
    verts = [(-hx, 0.0, -hz), (hx, 0.0, -hz), (hx, 0.0, hz), (-hx, 0.0, hz)]
    mesh.from_pydata(verts, [], [(0, 1, 2, 3)])
    mesh.update()
    obj = bpy.data.objects.new(name, mesh)
    obj.location = center
    obj.data.materials.append(mat)
    link_to_collection(obj, col)
    return obj


def _add_text(name, body, location, size, mat, col, align_x="CENTER", align_y="CENTER"):
    curve = bpy.data.curves.new(name=name, type="FONT")
    curve.body = body
    curve.size = size
    curve.align_x = align_x
    curve.align_y = align_y
    curve.extrude = 0.0
    curve.space_character = 1.03
    obj = bpy.data.objects.new(name, curve)
    obj.location = location
    obj.rotation_euler = (math.radians(90.0), 0.0, 0.0)
    obj.data.materials.append(mat)
    obj.visible_shadow = False
    link_to_collection(obj, col)
    return obj


def build_board_and_labels(board_col, label_col):
    # Matte neutral studio charcoal backdrop (pure achromatic grey, lifted enough that raking
    # cast shadows stay legible dark charcoal under AgX instead of crushing to pure black)
    mat_bg = _make_simple_mat("M_Board_Backdrop", (0.055, 0.055, 0.055), roughness=0.94, specular=0.10)
    _make_plane_rect("Board_Backdrop", (0.0, 0.0, 0.0), 4.6, 3.0, mat_bg, board_col)

    # Crisp self-lit neutral label materials (AgX-calibrated: pure achromatic greys)
    mat_txt_hi = _make_simple_mat("M_Label_Primary", (0.88, 0.88, 0.88), emission=True, emission_strength=1.15)
    mat_txt_sub = _make_simple_mat("M_Label_Secondary", (0.54, 0.54, 0.54), emission=True, emission_strength=1.05)
    mat_txt_dim = _make_simple_mat("M_Label_Caption", (0.42, 0.42, 0.42), emission=True, emission_strength=1.00)
    mat_rule = _make_simple_mat("M_Label_Rule", (0.18, 0.18, 0.18), emission=True, emission_strength=1.00)

    # Header band
    _add_text(
        "Label_Title",
        "CREEKBED SANDSTONE REFERENCE BOARD  |  DRY UPPER BANK vs DAMP CREEK EDGE",
        (0.0, -0.01, 0.745), 0.056, mat_txt_hi, label_col,
    )
    _add_text(
        "Label_Subtitle",
        "Shared Procedural Mesh (1.00 m x 1.00 m)   •   Neutral D65 Raking Sun   •   Orthographic Camera   •   Cycles CPU (AgX)",
        (0.0, -0.01, 0.678), 0.031, mat_txt_sub, label_col,
    )
    rule_top = _make_plane_rect("Board_HeaderRule", (0.0, -0.005, 0.635), 2.36, 0.004, mat_rule, label_col)
    rule_top.visible_shadow = False

    # Coupon titles & material spec captions
    _add_text("Label_Dry_Title", "DRY UPPER BANK", (-COUPON_X_OFFSET, -0.01, -0.520), 0.050, mat_txt_hi, label_col)
    _add_text("Label_Dry_Mat", "M_Creekbed_Sandstone_DryUpperBank", (-COUPON_X_OFFSET, -0.01, -0.574), 0.027, mat_txt_sub, label_col)
    _add_text(
        "Label_Dry_Spec",
        "Sun-baked matte tan  •  Dusty ledges  •  Roughness 0.80–0.96  •  Coat 0.0",
        (-COUPON_X_OFFSET, -0.01, -0.614), 0.0225, mat_txt_dim, label_col,
    )

    _add_text("Label_Damp_Title", "DAMP CREEK EDGE", (COUPON_X_OFFSET, -0.01, -0.520), 0.050, mat_txt_hi, label_col)
    _add_text("Label_Damp_Mat", "M_Creekbed_Sandstone_DampCreekEdge", (COUPON_X_OFFSET, -0.01, -0.574), 0.027, mat_txt_sub, label_col)
    _add_text(
        "Label_Damp_Spec",
        "Porosity-darkened  •  Capillary waterline  •  Roughness 0.24–0.78  •  Water Coat IOR 1.333",
        (COUPON_X_OFFSET, -0.01, -0.614), 0.0225, mat_txt_dim, label_col,
    )

    # Bottom physical 1.00 m scale bar aligned directly beneath the left 1.00 m coupon.
    # Strict single-unit consistency: 0.10 m segments, ticks at 0.00 m, 0.20 m, ..., 1.00 m.
    scale_z = -0.718
    mat_sw_border = _make_simple_mat("M_NeutralSwatch_Border", (0.18, 0.18, 0.18), emission=True, emission_strength=1.0)
    mat_bar_dark = _make_simple_mat("M_ScaleBar_Dark", (0.11, 0.11, 0.11), emission=True, emission_strength=1.0)
    mat_bar_light = _make_simple_mat("M_ScaleBar_Light", (0.64, 0.64, 0.64), emission=True, emission_strength=1.0)
    seg_w = COUPON_SIZE / 10.0  # 0.10 m per segment
    x_start = -COUPON_X_OFFSET - COUPON_HALF

    # Hairline outer frame matching the neutral reflectance swatches so 1.00 m right edge pops cleanly
    bar_frame = _make_plane_rect(
        "ScaleBar_Frame",
        (-COUPON_X_OFFSET, -0.005, scale_z),
        COUPON_SIZE + 0.006, 0.026, mat_sw_border, label_col,
    )
    bar_frame.visible_shadow = False

    for i in range(10):
        m = mat_bar_light if (i % 2 == 0) else mat_bar_dark
        seg = _make_plane_rect(
            f"ScaleBar_Seg_{i:02d}",
            (x_start + (i + 0.5) * seg_w, -0.008, scale_z),
            seg_w, 0.020, m, label_col,
        )
        seg.visible_shadow = False

    for step in range(0, 11, 2):
        frac = step / 10.0
        tx = x_start + frac * COUPON_SIZE
        txt = f"{frac:.2f} m"
        tick = _make_plane_rect(
            f"ScaleBar_TickMark_{step:02d}",
            (tx, -0.009, scale_z - 0.017),
            0.003, 0.012, mat_txt_sub, label_col,
        )
        tick.visible_shadow = False
        _add_text(
            f"ScaleBar_Tick_{step:02d}",
            txt,
            (tx, -0.01, scale_z - 0.044),
            0.0225, mat_txt_dim, label_col,
        )

    _add_text(
        "ScaleBar_Title",
        "SCALE BAR (1.00 m COUPON WIDTH  •  0.10 m SEGMENTS)",
        (-COUPON_X_OFFSET, -0.01, scale_z + 0.038), 0.021, mat_txt_dim, label_col,
    )

    # Bottom-right Neutral Reflectance Calibration Strip with subtle hairline swatch frames
    # so the 4% dark patch separates cleanly from the matte charcoal board backdrop!
    swatches = (
        ("04", 0.04, "4%"),
        ("18", 0.18, "18%"),
        ("36", 0.36, "36%"),
        ("60", 0.60, "60%"),
        ("85", 0.85, "85%"),
    )
    sw_total = 0.86
    sw_w = sw_total / len(swatches)
    sw_x0 = COUPON_X_OFFSET - sw_total * 0.5
    for idx, (tag, refl, lbl) in enumerate(swatches):
        cx = sw_x0 + (idx + 0.5) * sw_w
        border = _make_plane_rect(
            f"NeutralSwatch_Frame_{tag}",
            (cx, -0.004, scale_z),
            sw_w - 0.007, 0.050, mat_sw_border, label_col,
        )
        border.visible_shadow = False
        mat_sw = _make_simple_mat(f"M_NeutralSwatch_{tag}", (refl, refl, refl), roughness=0.95, specular=0.15)
        sw = _make_plane_rect(
            f"NeutralSwatch_{tag}",
            (cx, -0.006, scale_z),
            sw_w - 0.012, 0.044, mat_sw, board_col,
        )
        sw.visible_shadow = False
        _add_text(
            f"NeutralSwatch_Lbl_{tag}", lbl,
            (cx, -0.01, scale_z - 0.044),
            0.0225, mat_txt_dim, label_col,
        )
    _add_text(
        "NeutralSwatch_Title", "NEUTRAL REFLECTANCE (LIT BY RAKING SUN)",
        (COUPON_X_OFFSET, -0.01, scale_z + 0.038), 0.021, mat_txt_dim, label_col,
    )

    # Center-bottom Neutral Lookdev Calibration Spheres (18% Matte Grey + H2O Water-IOR Coat)
    # Labels sit ABOVE the spheres on the EXACT shared header baseline (`scale_z + 0.038`) ->
    # 100% immune to down-right cast shadows AND vertically aligned across the bottom strip!
    bm_sph = bmesh.new()
    bmesh.ops.create_uvsphere(bm_sph, u_segments=40, v_segments=20, radius=0.034)
    for f in bm_sph.faces:
        f.smooth = True
    sph_mesh = bpy.data.meshes.new("Mesh_CalibrationSphere")
    bm_sph.to_mesh(sph_mesh)
    bm_sph.free()

    mat_grey_ball = _make_simple_mat("M_Calib_18PctGrey", (0.18, 0.18, 0.18), roughness=0.88, specular=0.30)
    mat_wet_ball = bpy.data.materials.new("M_Calib_WaterIOR")
    nt = mat_wet_ball.node_tree
    bsdf = nt.nodes["Principled BSDF"]
    bsdf.inputs["Base Color"].default_value = (0.090, 0.090, 0.090, 1.0)
    bsdf.inputs["Roughness"].default_value = 0.18
    bsdf.inputs["IOR"].default_value = 1.50
    bsdf.inputs["Coat Weight"].default_value = 1.0
    bsdf.inputs["Coat IOR"].default_value = 1.333
    bsdf.inputs["Coat Roughness"].default_value = 0.045

    sph_z = scale_z - 0.008
    for sname, sx, smat in (
        ("CalibSphere_18Grey", -0.068, mat_grey_ball),
        ("CalibSphere_WaterGloss", 0.068, mat_wet_ball),
    ):
        sobj = bpy.data.objects.new(sname, sph_mesh)
        sobj.location = (sx, -0.035, sph_z)
        sobj.data.materials.append(smat)
        sobj.material_slots[0].link = "OBJECT"
        sobj.material_slots[0].material = smat
        link_to_collection(sobj, board_col)

    _add_text("CalibSphere_Lbl_18", "18% GREY", (-0.068, -0.01, scale_z + 0.038), 0.021, mat_txt_dim, label_col)
    _add_text("CalibSphere_Lbl_H2O", "H2O COAT", (0.068, -0.01, scale_z + 0.038), 0.021, mat_txt_dim, label_col)


# ---------------------------------------------------------------------------
# Neutral Raking Lighting & Orthographic Camera
# ---------------------------------------------------------------------------
def build_lighting_and_camera(scene, light_col, cam_col):
    # Strictly neutral achromatic sky dome (R=G=B everywhere -> zero color cast, lifts deep crevices
    # & cast shadows cleanly to legible dark charcoal/umber while keeping ONE crisp sun highlight!)
    world = bpy.data.worlds.new("World_NeutralStudio")
    scene.world = world
    nt = world.node_tree
    nodes = nt.nodes
    links = nt.links
    nodes.clear()

    tex_coord = nodes.new("ShaderNodeTexCoord")
    tex_coord.location = (-720, 0)
    sep_z = nodes.new("ShaderNodeSeparateXYZ")
    sep_z.location = (-480, 0)
    links.new(tex_coord.outputs["Generated"], sep_z.inputs["Vector"])

    # Neutral achromatic hemisphere gradient (pure grey R=G=B) for natural shadow lift & wet Fresnel
    sky_ramp = nodes.new("ShaderNodeValToRGB")
    sky_ramp.location = (-240, 0)
    _set_ramp(sky_ramp.color_ramp, [
        (0.00, (0.36, 0.36, 0.36, 1.0)),
        (0.48, (0.56, 0.56, 0.56, 1.0)),
        (1.00, (0.84, 0.84, 0.84, 1.0)),
    ])
    links.new(sep_z.outputs["Z"], sky_ramp.inputs["Fac"])

    bg = nodes.new("ShaderNodeBackground")
    bg.location = (80, 0)
    bg.inputs["Strength"].default_value = 0.72
    links.new(sky_ramp.outputs["Color"], bg.inputs["Color"])

    out = nodes.new("ShaderNodeOutputWorld")
    out.location = (320, 0)
    links.new(bg.outputs["Background"], out.inputs["Surface"])

    # Single Primary Neutral D65 Raking Sun (parallel rays -> identical incidence on both coupons)
    sun_data = bpy.data.lights.new("Light_NeutralRakingSun", type="SUN")
    sun_data.color = (1.0, 1.0, 1.0)           # Pure neutral D65 white
    sun_data.energy = 4.35
    sun_data.angle = math.radians(3.4)         # Crisp yet natural raking shadow penumbra
    sun_obj = bpy.data.objects.new("Light_NeutralRakingSun", sun_data)
    sun_obj.location = (0.0, -2.0, 2.0)        # Position irrelevant for SUN, kept neat for viewport
    # SUN shines along its local -Z axis -> align -Z to (-SUN_DIR_FROM)
    sun_obj.rotation_euler = (-SUN_DIR_FROM).to_track_quat("-Z", "Y").to_euler()
    link_to_collection(sun_obj, light_col)

    # Orthographic Reference Camera (zero perspective parallax difference between left & right coupons)
    cam_data = bpy.data.cameras.new("Camera_ReferenceBoard")
    cam_data.type = "ORTHO"
    cam_data.ortho_scale = 2.96
    cam_data.clip_start = 0.1
    cam_data.clip_end = 50.0
    cam_obj = bpy.data.objects.new("Camera_ReferenceBoard", cam_data)
    cam_obj.location = (0.0, -3.5, -0.015)
    cam_obj.rotation_euler = Euler((math.radians(90.0), 0.0, 0.0), "XYZ")
    link_to_collection(cam_obj, cam_col)
    scene.camera = cam_obj


def configure_render(scene, samples=96, width=1920, height=1080):
    scene.render.engine = "CYCLES"
    scene.cycles.device = "CPU"
    scene.cycles.samples = samples
    scene.cycles.use_adaptive_sampling = True
    scene.cycles.adaptive_threshold = 0.010
    scene.cycles.use_denoising = True
    scene.cycles.max_bounces = 4
    scene.cycles.diffuse_bounces = 2
    scene.cycles.glossy_bounces = 2
    scene.cycles.transmission_bounces = 2

    scene.render.resolution_x = width
    scene.render.resolution_y = height
    scene.render.resolution_percentage = 100
    scene.render.image_settings.file_format = "PNG"
    scene.render.image_settings.color_mode = "RGB"
    scene.render.image_settings.color_depth = "8"
    scene.render.film_transparent = False

    scene.view_settings.view_transform = "AgX"
    scene.view_settings.look = "AgX - Base Contrast"
    scene.view_settings.exposure = 0.0
    scene.view_settings.gamma = 1.0
    scene.frame_start = 1
    scene.frame_end = 1
    scene.frame_current = 1


# ---------------------------------------------------------------------------
# Main build entry point
# ---------------------------------------------------------------------------
def build_scene(save_blend_path, render_out_path=None, samples=96):
    scene = clear_scene()

    col_coupons = make_collection(scene, "01_Sandstone_Coupons")
    col_board = make_collection(scene, "02_Studio_Board_And_Calib")
    col_labels = make_collection(scene, "03_Labels_And_Scale")
    col_lights = make_collection(scene, "04_Neutral_Raking_Lighting")
    col_cam = make_collection(scene, "05_Reference_Camera")

    # 1. Shared procedural mesh (1.00 m x 1.00 m weathered sandstone coupon)
    shared_mesh = build_shared_coupon_mesh("Mesh_SandstoneCoupon")

    # 2. Shared procedural pattern group & two materials
    pat_group = build_sandstone_pattern_group("NG_Sandstone_Strata_Pattern")
    mat_dry = build_dry_sandstone_material(pat_group, "M_Creekbed_Sandstone_DryUpperBank")
    mat_damp = build_damp_sandstone_material(pat_group, "M_Creekbed_Sandstone_DampCreekEdge")

    # Ensure shared mesh has 1 material slot so OBJECT-level assignment keeps data-block truly shared
    shared_mesh.materials.append(mat_dry)

    # 3. Create both coupon objects referencing the EXACT SAME mesh data-block and scale
    coupon_dry = bpy.data.objects.new("Coupon_DryUpperBank", shared_mesh)
    coupon_dry.location = (-COUPON_X_OFFSET, 0.0, COUPON_Z_CENTER)
    coupon_dry.scale = (1.0, 1.0, 1.0)
    coupon_dry.material_slots[0].link = "OBJECT"
    coupon_dry.material_slots[0].material = mat_dry
    if hasattr(coupon_dry, "shadow_terminator_geometry_offset"):
        coupon_dry.shadow_terminator_geometry_offset = 0.08
    link_to_collection(coupon_dry, col_coupons)

    coupon_damp = bpy.data.objects.new("Coupon_DampCreekEdge", shared_mesh)
    coupon_damp.location = (COUPON_X_OFFSET, 0.0, COUPON_Z_CENTER)
    coupon_damp.scale = (1.0, 1.0, 1.0)
    coupon_damp.material_slots[0].link = "OBJECT"
    coupon_damp.material_slots[0].material = mat_damp
    if hasattr(coupon_damp, "shadow_terminator_geometry_offset"):
        coupon_damp.shadow_terminator_geometry_offset = 0.08
    link_to_collection(coupon_damp, col_coupons)

    # 4. Studio board, calibration strip, scale bar, and crisp in-scene labels
    build_board_and_labels(col_board, col_labels)

    # 5. Neutral raking lighting, orthographic camera, and Cycles CPU settings
    build_lighting_and_camera(scene, col_lights, col_cam)
    configure_render(scene, samples=samples, width=1920, height=1080)

    # 6. Save editable .blend
    if save_blend_path:
        os.makedirs(os.path.dirname(os.path.abspath(save_blend_path)), exist_ok=True)
        bpy.ops.wm.save_as_mainfile(filepath=os.path.abspath(save_blend_path))
        print(f"SAVED_BLEND: {os.path.abspath(save_blend_path)}")

    # 7. Optional immediate render
    if render_out_path:
        os.makedirs(os.path.dirname(os.path.abspath(render_out_path)), exist_ok=True)
        scene.render.filepath = os.path.abspath(render_out_path)
        bpy.ops.render.render(write_still=True)
        print(f"RENDERED_PNG: {os.path.abspath(render_out_path)}")


def parse_args():
    argv = sys.argv
    if "--" in argv:
        argv = argv[argv.index("--") + 1:]
    else:
        argv = []
    parser = argparse.ArgumentParser(description="Build Creekbed Dry vs Damp Sandstone Reference Board.")
    parser.add_argument("--save-blend", required=True, help="Output path for the editable .blend file.")
    parser.add_argument("--render-out", default=None, help="Optional PNG render output path.")
    parser.add_argument("--samples", type=int, default=96, help="Cycles CPU sample count (default: 96).")
    return parser.parse_args(argv)


if __name__ == "__main__":
    args = parse_args()
    build_scene(save_blend_path=args.save_blend, render_out_path=args.render_out, samples=args.samples)
