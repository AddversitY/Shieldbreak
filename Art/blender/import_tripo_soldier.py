"""Turns a full-body generated soldier (Tripo3D GLB: one mesh, real PBR textures, no rig) into SK_SB_Soldier2's source.

    blender -b --factory-startup -P Art/blender/import_tripo_soldier.py -- <model.glb>
        [--tris 120000] [--res 4096] [--high 2000000] [--preview DIR] [--no-export]

Unlike import_meshy.py (armor pieces over the mannequin), this model is the whole character: helmet, body and
gloves. The game wears it in third person by leader pose over a hidden mannequin (UShieldbreakBodyAnimator, sb.Soldier2),
so it only has to arrive in the mannequin's reference pose and mesh space; Tools/make_soldier_suit.py (SB_SUIT=2)
then copies SKM_Manny's skin weights onto it in Unreal and adds the LODs.

 1. Imports the GLB, faces it to +Y and scales it to the mannequin (import_meshy.normalise).
 2. Fits the mannequin's limbs into the model (import_meshy.fit_pose) on a lighter copy.
 3. Reposes the model smoothly into the reference pose: each vertex follows its bone's fitted rotation, with the
    weights diffused over the surface so shoulders and hips bend instead of tearing.
 4. LOD0 is the reposed model reduced to --tris, keeping the generator's UV atlas, so its own colour and roughness /
    metal maps apply unchanged. The normal map is baked from the dense reposed model (with its own normal map).
 5. Masks: the bare-metal armour plates (ORM blue) become team paint, white or black in game; the red eye lenses
    become the amber visor; the blue chest patch loses its hue. Writes Art/Export/Armor/SM_SB_Soldier2.fbx (slot
    M_Team_Soldier2) and Art/Export/Textures/Armor/T_SB_Soldier2_{BC,ORM,N,M}.png.

Licence: see docs/ASSET_CREDITS.md (Tripo3D output; the plan it was made on decides commercial use).
"""
import math
import os
import sys
import time

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
try:
    import PIL  # noqa: F401
except ImportError:
    # Blender's own Python has no PIL. Only weapon_decals imports it at module level (for gun decals, not used here),
    # and this script writes its PNGs through Blender, so a stand-in module is enough.
    import types
    _pil = types.ModuleType("PIL")
    for _name in ("Image", "ImageDraw", "ImageFont", "ImageFilter"):
        setattr(_pil, _name, types.ModuleType("PIL." + _name))
        sys.modules["PIL." + _name] = getattr(_pil, _name)
    sys.modules["PIL"] = _pil
import import_meshy as im  # noqa: E402  (imports bpy, sb_kit, build_armor)
import bpy  # noqa: E402
import numpy as np  # noqa: E402
from mathutils import Vector  # noqa: E402
from mathutils.bvhtree import BVHTree  # noqa: E402
from mathutils.kdtree import KDTree  # noqa: E402

k, ba = im.k, im.ba
REPO = im.REPO
EXPORT = im.EXPORT
NAME = "SM_SB_Soldier2"
SLOT = "M_Team_Soldier2"
TEX = "T_SB_Soldier2_"
AMBER = np.array([1.0, 0.42, 0.06])        # linear, as the old suit's visor (import_meshy.VISOR_AMBER)
PLATE_LIN = 0.34                           # linear median albedo of the paintable plates before the team tint
log = im.log


def opt(args, name, default):
    return args[args.index(name) + 1] if name in args else default


def copy_object(obj, name):
    c = bpy.data.objects.new(name, obj.data.copy())
    bpy.context.scene.collection.objects.link(c)
    return c


# ---------------------------------------------------------------------------------------------------------------------
# Smooth repose
# ---------------------------------------------------------------------------------------------------------------------
def face_vertex_arrays(me):
    nf = len(me.polygons)
    start = np.empty(nf, dtype=np.int64)
    total = np.empty(nf, dtype=np.int64)
    me.polygons.foreach_get("loop_start", start)
    me.polygons.foreach_get("loop_total", total)
    loops = np.empty(len(me.loops), dtype=np.int64)
    me.loops.foreach_get("vertex_index", loops)
    face_of_loop = np.repeat(np.arange(nf), total)
    return loops, face_of_loop


def diffuse_weights(me, face_group, groups, iterations):
    """Per-vertex weights over the pose groups: each face votes for its bone's group, then the weights spread over
    the mesh edges (a few cm), so a joint blends between the two bones' rotations."""
    nv = len(me.vertices)
    loops, face_of_loop = face_vertex_arrays(me)
    w = np.zeros((nv, groups), dtype=np.float64)
    for g in range(groups):
        w[:, g] = np.bincount(loops, weights=(face_group[face_of_loop] == g).astype(np.float64), minlength=nv)
    w /= np.maximum(w.sum(1, keepdims=True), 1e-9)
    e = np.empty(len(me.edges) * 2, dtype=np.int64)
    me.edges.foreach_get("vertices", e)
    e = e.reshape(-1, 2)
    deg = np.bincount(e.ravel(), minlength=nv).astype(np.float64)
    lonely = deg == 0
    deg[lonely] = 1
    for _ in range(iterations):
        s = np.empty_like(w)
        for g in range(groups):
            s[:, g] = np.bincount(e[:, 0], weights=w[e[:, 1], g], minlength=nv) + np.bincount(e[:, 1], weights=w[e[:, 0], g], minlength=nv)
        s /= deg[:, None]
        s[lonely] = w[lonely]
        w = 0.5 * w + 0.5 * s
    return w


def repose(high, fit, pose, labels_bones, iterations):
    # Pose groups: bones with the same fitted matrix move together (identity for everything not fitted).
    keys, mats = [], []
    for bone, m in pose.items():
        for i, other in enumerate(mats):
            if all(abs(m[r][c] - other[r][c]) < 1e-6 for r in range(4) for c in range(4)):
                keys.append((bone, i))
                break
        else:
            keys.append((bone, len(mats)))
            mats.append(m)
    group_of = dict(keys)
    ident = next((i for i, m in enumerate(mats) if all(abs(m[r][c] - (1.0 if r == c else 0.0)) < 1e-6 for r in range(4) for c in range(4))), None)
    face_group = np.array([group_of.get(b, ident if ident is not None else 0) for b in labels_bones], dtype=np.int64)
    log("repose: %d pose groups over %d labelled faces" % (len(mats), len(face_group)))
    w_fit = diffuse_weights(fit.data, face_group, len(mats), iterations)

    # Carry the weights to the dense mesh by its nearest light-copy vertex.
    fv = im.coords(fit)
    kd = KDTree(len(fv))
    for i, p in enumerate(fv):
        kd.insert(p, i)
    kd.balance()
    hv = im.coords(high)
    nearest = np.fromiter((kd.find(p)[1] for p in hv), dtype=np.int64, count=len(hv))
    w = w_fit[nearest]
    # Loose vertices (no faces on the light copy) carry no weight: they stay where they are.
    total = w.sum(1, keepdims=True)
    w = np.where(total > 1e-6, w / np.maximum(total, 1e-6), np.eye(len(mats))[ident if ident is not None else 0])
    out = np.zeros_like(hv)
    for g, m in enumerate(mats):
        inv = np.array(m.inverted())
        moved = hv @ inv[:3, :3].T + inv[:3, 3]
        out += w[:, g:g + 1] * moved
    shift = np.linalg.norm(out - hv, axis=1)
    log("repose: max move %.1f cm, mean %.2f cm" % (shift.max(), shift.mean()))
    im.set_coords(high, out)
    # The light copy follows too (it is the fit's mesh, used again for nothing but keep it consistent).
    return w_fit


# ---------------------------------------------------------------------------------------------------------------------
# Textures
# ---------------------------------------------------------------------------------------------------------------------
def source_images(obj):
    """The glTF material's colour, ORM and normal images, by what they feed."""
    found = {}
    for mat in obj.data.materials:
        if not mat or not mat.use_nodes:
            continue
        for node in mat.node_tree.nodes:
            if node.type != "TEX_IMAGE" or not node.image:
                continue
            name = node.image.name.lower()
            if name.startswith("color") or "basecolor" in name or "base_color" in name:
                found["bc"] = node.image
            elif name.startswith("orm") or "metallicroughness" in name:
                found["orm"] = node.image
            elif "normal" in name:
                found["n"] = node.image
    log("source images: %s" % {key: (img.name, tuple(img.size)) for key, img in found.items()})
    return found


def image_array(img, res):
    if tuple(img.size) != (res, res):
        img = img.copy()
        img.scale(res, res)
    return im.bw.pixels(img)[:, :, :4].astype(np.float32)


def save_png(arr, path, channels):
    """8-bit PNG through Blender (its Python has no PIL). arr: rows from the bottom, values 0..1, already encoded."""
    h, w = arr.shape[:2]
    img = bpy.data.images.new("SAVE", w, h, alpha=channels == 4, float_buffer=False)
    img.colorspace_settings.name = "Non-Color"
    rgba = np.ones((h, w, 4), dtype=np.float32)
    rgba[:, :, :channels] = np.clip(arr[:, :, :channels], 0, 1)
    img.pixels.foreach_set(rgba.ravel())
    img.filepath_raw = path
    img.file_format = "PNG"
    bpy.context.scene.render.image_settings.color_mode = "RGBA" if channels == 4 else "RGB"
    img.save()
    bpy.data.images.remove(img)


def srgb_to_linear(x):
    x = np.clip(x, 0, 1)
    return np.where(x <= 0.04045, x / 12.92, ((x + 0.055) / 1.055) ** 2.4)


def bake_normal(low, high, res):
    scene = im.bw.setup_cycles(4)
    target = im.bw.new_image("SB_N", res)
    mat = im.bw.single_slot(low, SLOT)
    mat.use_nodes = True
    node = mat.node_tree.nodes.new("ShaderNodeTexImage")
    node.image = target
    mat.node_tree.nodes.active = node
    bpy.ops.object.select_all(action="DESELECT")
    high.select_set(True)
    low.select_set(True)
    bpy.context.view_layer.objects.active = low
    b = scene.render.bake
    b.use_selected_to_active = True
    b.use_cage = False
    b.cage_extrusion = 0.8
    b.max_ray_distance = 2.5
    b.normal_space = "TANGENT"
    t0 = time.time()
    bpy.ops.object.bake(type="NORMAL")
    log("normal baked (%.0fs)" % (time.time() - t0))
    n = im.bw.pixels(target)[:, :, :3].copy()
    n[:, :, 1] = 1.0 - n[:, :, 1]          # OpenGL (Blender) -> DirectX (Unreal) green
    return im.bw.fix_normal_misses(n)


def write_textures(src, n, res, out_dir):
    os.makedirs(out_dir, exist_ok=True)
    t0 = time.time()
    bc = image_array(src["bc"], res)[:, :, :3]          # stored (sRGB-encoded) values
    orm = image_array(src["orm"], res)[:, :, :3]
    ao, rough, metal = orm[:, :, 0], orm[:, :, 1], orm[:, :, 2]
    h, sat, val = im.rgb_to_hsv(bc)
    # Eye lenses: the only saturated red on the model. They become the amber visor.
    red = ((h < 0.04) | (h > 0.94)) & (sat > 0.45) & (val > 0.12)
    eyes = im.smooth(im.blur(red.astype(np.float32), 1.0), 0.2, 0.45)
    # Blue patch (chest badge): the team colours must not show anywhere on the armour.
    blue = im.smooth(((h > 0.5) & (h < 0.75)).astype(np.float32) * im.smooth(sat, 0.15, 0.35), 0.3, 0.6)
    lum = (bc * np.array([0.2126, 0.7152, 0.0722])).sum(-1)
    bc = bc * (1 - blue[..., None]) + lum[..., None] * blue[..., None]
    # Team paint: the bare-metal plates (ORM blue), as whole patches, not speckle.
    team = im.smooth(im.blur(metal, 1.5), 0.34, 0.54) * (1 - eyes)
    log("masks: team %.0f%%, eyes %d texels, blue %d texels of %d" % (100 * team.mean(), int((eyes > 0.5).sum()),
                                                                     int((blue > 0.5).sum()), res * res))
    # Painted plates: a neutral grey with the source's broad light/dark (scuffs, panel lines) kept, so the team tint
    # (white or black in game) reads as one paint job; the material multiplies the tint in where M.r is set.
    lin = srgb_to_linear(lum)
    on = team > 0.5
    med = float(np.median(lin[on])) if on.sum() > 100 else 0.2
    plate = np.clip(lin * (PLATE_LIN / max(med, 1e-3)), 0.08, 0.8)
    plate = 0.7 * im.blur(plate, 2.0) + 0.3 * plate
    bc_lin = srgb_to_linear(bc)
    bc_lin = bc_lin * (1 - team[..., None]) + plate[..., None] * team[..., None]
    # Amber lenses, glowing (BC alpha is the emissive mask in M_SB_ArmorPBR).
    bc_lin = bc_lin * (1 - eyes[..., None]) + (0.55 * AMBER) * eyes[..., None]
    bc_out = np.concatenate([im.bw.linear_to_srgb(bc_lin), eyes[..., None]], axis=2)
    save_png(bc_out, os.path.join(out_dir, TEX + "BC.png"), 4)
    # Paint is a dielectric, semi-gloss; lenses are smooth glass.
    rough_out = rough * (1 - team) + (0.3 + 0.25 * rough) * team
    rough_out = rough_out * (1 - eyes) + 0.08 * eyes
    metal_out = metal * (1 - team) * (1 - eyes)
    save_png(np.stack([ao, np.clip(rough_out, 0.06, 1), metal_out], axis=2), os.path.join(out_dir, TEX + "ORM.png"), 3)
    save_png(n, os.path.join(out_dir, TEX + "N.png"), 3)
    save_png(np.stack([team, eyes, np.zeros_like(team)], axis=2), os.path.join(out_dir, TEX + "M.png"), 3)
    log("textures written to %s (%.0fs)" % (out_dir, time.time() - t0))


# ---------------------------------------------------------------------------------------------------------------------
# Preview: the in-game material (M_SB_ArmorPBR) approximated in Cycles, white and black teams
# ---------------------------------------------------------------------------------------------------------------------
def preview(low, tex_dir, out_dir, tints):
    import sb_render
    import build_soldier as bs
    os.makedirs(out_dir, exist_ok=True)
    imgs = {s: bpy.data.images.load(os.path.join(tex_dir, TEX + s + ".png")) for s in ("BC", "ORM", "N", "M")}
    for s in ("ORM", "N", "M"):
        imgs[s].colorspace_settings.name = "Non-Color"
    # BC's alpha is the emissive mask, not coverage: without this Blender drops the colour where alpha is 0.
    imgs["BC"].alpha_mode = "CHANNEL_PACKED"
    for label, tint in tints:
        mat = bpy.data.materials.new("PREVIEW_" + label)
        mat.use_nodes = True
        nt = mat.node_tree
        bsdf = next(n for n in nt.nodes if n.type == "BSDF_PRINCIPLED")

        def tex(s):
            t = nt.nodes.new("ShaderNodeTexImage")
            t.image = imgs[s]
            return t
        bc, orm, nrm, msk = tex("BC"), tex("ORM"), tex("N"), tex("M")
        sep_orm = nt.nodes.new("ShaderNodeSeparateColor")
        nt.links.new(orm.outputs["Color"], sep_orm.inputs[0])
        sep_m = nt.nodes.new("ShaderNodeSeparateColor")
        nt.links.new(msk.outputs["Color"], sep_m.inputs[0])
        tinted = nt.nodes.new("ShaderNodeMix")
        tinted.data_type = "RGBA"
        tinted.blend_type = "MULTIPLY"
        tinted.inputs["Factor"].default_value = 1.0
        nt.links.new(bc.outputs["Color"], tinted.inputs[6])
        tinted.inputs[7].default_value = (*[c * 0.55 * 3.2 for c in tint], 1)
        mix = nt.nodes.new("ShaderNodeMix")
        mix.data_type = "RGBA"
        nt.links.new(sep_m.outputs[0], mix.inputs["Factor"])
        nt.links.new(bc.outputs["Color"], mix.inputs[6])
        nt.links.new(tinted.outputs[2], mix.inputs[7])
        nt.links.new(mix.outputs[2], bsdf.inputs["Base Color"])
        nt.links.new(sep_orm.outputs[1], bsdf.inputs["Roughness"])
        nt.links.new(sep_orm.outputs[2], bsdf.inputs["Metallic"])
        # Unreal's normal map is DirectX: flip green back for Blender.
        flip = nt.nodes.new("ShaderNodeSeparateColor")
        nt.links.new(nrm.outputs["Color"], flip.inputs[0])
        inv = nt.nodes.new("ShaderNodeMath")
        inv.operation = "SUBTRACT"
        inv.inputs[0].default_value = 1.0
        nt.links.new(flip.outputs[1], inv.inputs[1])
        comb = nt.nodes.new("ShaderNodeCombineColor")
        nt.links.new(flip.outputs[0], comb.inputs[0])
        nt.links.new(inv.outputs[0], comb.inputs[1])
        nt.links.new(flip.outputs[2], comb.inputs[2])
        nmap = nt.nodes.new("ShaderNodeNormalMap")
        nt.links.new(comb.outputs[0], nmap.inputs["Color"])
        nt.links.new(nmap.outputs["Normal"], bsdf.inputs["Normal"])
        nt.links.new(bc.outputs["Color"], bsdf.inputs["Emission Color"])
        em = nt.nodes.new("ShaderNodeMath")
        em.operation = "MULTIPLY"
        em.inputs[1].default_value = 6.0
        nt.links.new(sep_m.outputs[1], em.inputs[0])
        nt.links.new(em.outputs[0], bsdf.inputs["Emission Strength"])
        low.data.materials.clear()
        low.data.materials.append(mat)
        for name in list(bpy.data.objects.keys()):
            if name.startswith(("Cam", "Key", "Rim", "Fill", "Plane")):
                bpy.data.objects.remove(bpy.data.objects[name], do_unlink=True)
        sb_render.render_views([low], os.path.join(out_dir, "Soldier2_%s.png" % label), bs.VIEWS, resolution=(800, 1200), floor=True)
        log("preview %s" % label)


def square_up(obj):
    """import_meshy.normalise turns a model only by 180 degrees. Tripo's GLB arrives facing +X in Blender (shoulders
    along Y): turn it a quarter so the shoulders run along X; normalise then picks the facing from the toes."""
    v = im.coords(obj)
    ext = v.max(0) - v.min(0)
    if ext[0] < ext[1] * 0.8:
        im.set_coords(obj, np.stack([-v[:, 1], v[:, 0], v[:, 2]], axis=1))
        log("turned a quarter: shoulders were along Y (%.2f x %.2f)" % (ext[0], ext[1]))


def main():
    args = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else sys.argv[1:]
    if not args or args[0].startswith("--"):
        sys.exit(__doc__)
    model = args[0]
    budget = int(opt(args, "--tris", 120000))
    res = int(opt(args, "--res", 4096))
    dense_tris = int(opt(args, "--high", 2000000))
    iterations = int(opt(args, "--smooth", 300))
    preview_dir = opt(args, "--preview", None)
    export = "--no-export" not in args
    tex_dir = os.path.join(EXPORT, "Textures", "Armor") if export else os.path.join(preview_dir or ".", "textures")
    t0 = time.time()

    k.reset_scene()
    j = ba.load_bones(os.path.join(REPO, "Art", "Reference", "manny_bones.json"))
    skin = ba.load_skin(os.path.join(REPO, "Art", "Reference", "SKM_Manny.obj"), j)
    high = im.import_model(model)
    src = source_images(high)
    for key in ("bc", "orm", "n"):
        if key not in src:
            sys.exit("the model has no %s texture" % key)
    square_up(high)
    im.normalise(high, opt(args, "--yaw", "auto"))
    im.decimate(high, dense_tris)
    log("dense: %d tris (%.0fs)" % (k.triangle_count(high), time.time() - t0))

    fit = im.decimate(copy_object(high, "FIT"), 300000)
    depsgraph = bpy.context.evaluated_depsgraph_get()
    bvh = BVHTree.FromObject(fit, depsgraph)
    log("pose fit:")
    pose, j_posed = im.fit_pose(bvh, skin, j)
    _, bones = im.label_faces(fit, j_posed, True)
    repose(high, fit, pose, bones, iterations)
    bpy.data.objects.remove(fit, do_unlink=True)
    log("reposed (%.0fs)" % (time.time() - t0))

    low = im.decimate(copy_object(high, NAME), budget)
    for p in high.data.polygons:
        p.use_smooth = True
    for p in low.data.polygons:
        p.use_smooth = True
    log("LOD0 %d tris, %d verts (%.0fs)" % (k.triangle_count(low), len(low.data.vertices), time.time() - t0))
    n = bake_normal(low, high, res)
    write_textures(src, n, res, tex_dir)
    bpy.data.objects.remove(high, do_unlink=True)
    im.bw.single_slot(low, SLOT)
    report = ["source: %s (import_tripo_soldier.py)" % os.path.basename(model),
              "%s: %d tris, %d verts, bounds %s" % (NAME, k.triangle_count(low), len(low.data.vertices), k.bounds(low)),
              "textures: %s{BC,ORM,N,M} %d px" % (TEX, res)]
    log("\n".join(report))
    if export:
        arm = os.path.join(EXPORT, "Armor")
        k.export_fbx(os.path.join(arm, NAME + ".fbx"), [low])
        with open(os.path.join(arm, "soldier2_report.txt"), "w") as f:
            f.write("\n".join(report) + "\n")
    if preview_dir:
        bpy.ops.wm.save_as_mainfile(filepath=os.path.join(preview_dir, "Soldier2.blend"), compress=True)
        preview(low, tex_dir, preview_dir, (("white", (1.15, 1.15, 1.12)), ("black", (0.05, 0.05, 0.055))))
    log("done (%.0fs)" % (time.time() - t0))


if __name__ == "__main__":
    main()
