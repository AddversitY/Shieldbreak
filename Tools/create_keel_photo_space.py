"""Keel's photoreal windows (2026-12-07, Vincent: "the windows should be filled with hyper-realistic, photorealistic
ones that we change in Blender or wherever"): M_SB_KeelPhotoSpace.

Same ray-cast idea as M_SB_KeelDeepSpace (Tools/create_keel_deep_space.py: every pixel of the window panel casts the
camera's ray into a small 3D scene, so everything has true perspective and parallax), but every surface is a real
photograph instead of a painted procedural:

  - the sky: NASA SVS "Deep Star Maps 2020" (public domain), an all-sky HDR star map, Milky Way included, looked up by
    the ray's world direction (it never moves with the window, like a real sky at infinity)
  - the gas giant: NASA/JPL Cassini's cylindrical map of Jupiter (PIA07782, public domain) on a real sphere 1.2 km out,
    lit by a sun from the left with a physical-looking terminator and limb darkening, turning very slowly
  - the moon: NASA LRO's colour map of the Moon (CGI Moon Kit, public domain) on a sphere 250 m out

Nothing is a flat picture on the glass: the view depends on where the player stands and looks. The sky turns with the
view direction (it is at infinity, like a real sky), and the moon and planet are real spheres at different depths,
brought close (2026-12-07, Vincent: the view "should change based on the player's position") so that walking along
a window visibly slides the moon across the planet and both across the stars.

The painted nebula, procedural stars and the drifting debris silhouettes are gone (they were what read as fake).

Source images live in Art/Export/Textures/Space/ (downloaded by Tools/DownloadSpacePhotos.ps1). To change the view,
replace those files (edit them in any image tool or render new ones in Blender, same projection: equirectangular, 2:1)
and re-run Tools/MakeKeelPhotoSpace.bat. Credits: docs/ASSET_CREDITS.md. Writes Saved/Logs/KeelPhotoSpace.txt.
"""
import os

import unreal

PROJECT = unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_dir())
SOURCE = os.path.join(PROJECT, "Art", "Export", "Textures", "Space")
DEST = "/Game/Shieldbreak/Art/Keel"
TOOLS = unreal.AssetToolsHelpers.get_asset_tools()
MEL = unreal.MaterialEditingLibrary
EAL = unreal.EditorAssetLibrary

CODE = r"""
// Window frame: out of the window is whichever side of the panel the camera is not on.
float3 F = normalize(N);
if (dot(RO, F) > 0.0) F = -F;
float3 R = normalize(cross(float3(0, 0, 1), F));
float3 U = cross(F, R);
float3 w = normalize(V);
float3 rd = float3(dot(w, R), dot(w, U), dot(w, F));
float3 ro = float3(dot(RO, R), dot(RO, U), dot(RO, F));
rd.z = max(rd.z, 0.02);
rd = normalize(rd);
float3 L = normalize(float3(-0.80, 0.45, 0.15));

// Sky at infinity: the star map by world direction, tilted so the Milky Way crosses the hull windows diagonally.
float ct = cos(SkyTilt), st = sin(SkyTilt);
float3 sw = float3(w.x, ct * w.y - st * w.z, st * w.y + ct * w.z);
float2 suv = float2(atan2(sw.y, sw.x) / 6.2831853 + 0.5 + SkyYaw, 0.5 - asin(clamp(sw.z, -1.0, 1.0)) / 3.14159265);
float3 col = Texture2DSampleLevel(Stars, StarsSampler, suv, 0).rgb * StarGain;

// The gas giant (a real photographed map on a real sphere).
float Dp = 120000.0;   // 1.2 km: close enough that walking along a window slides it against the stars
float3 Cp = float3(0.30, 0.22, 1.0) * Dp;
float Rp = 0.22 * Dp;
float3 oc = ro - Cp;
float b = dot(oc, rd);
float3 q = oc - b * rd;
float h = Rp * Rp - dot(q, q);
float tP = 1e12;
if (h > 0.0 && b < 0.0)
{
    tP = -b - sqrt(h);
    float3 n = (ro + rd * tP - Cp) / Rp;
    float3 ax = normalize(float3(0.22, 1.0, 0.12));
    float3 e1 = normalize(cross(ax, float3(0, 0, 1)));
    float3 e2 = cross(ax, e1);
    float2 buv = float2(atan2(dot(n, e2), dot(n, e1)) / 6.2831853 + T * 0.00015, 0.5 - asin(clamp(dot(n, ax), -1.0, 1.0)) / 3.14159265);
    float3 alb = Texture2DSampleLevel(Planet, PlanetSampler, buv, 0).rgb;
    float ndl = dot(n, L);
    float mu = saturate(dot(n, -rd));
    // Gas giants darken toward the limb and fade through a soft but narrow terminator; no painted rim.
    float lit = smoothstep(-0.04, 0.22, ndl) * pow(saturate(ndl * 0.85 + 0.15), 0.9);
    float limb = pow(mu, 0.28);
    col = alb * lit * limb * PlanetGain + alb * 0.004;
}

// The moon (photographed map), in front of the planet only where it is nearer.
float Dm = 25000.0;    // 250 m: the moon visibly shifts against the planet and stars as the player moves
float3 Cm = float3(-0.62, 0.48, 1.0) * Dm;
float Rm = 0.03 * Dm;
float3 om = ro - Cm;
float bm = dot(om, rd);
float3 qm = om - bm * rd;
float hm = Rm * Rm - dot(qm, qm);
if (hm > 0.0 && bm < 0.0)
{
    float tM = -bm - sqrt(hm);
    if (tM < tP)
    {
        float3 n = (ro + rd * tM - Cm) / Rm;
        float2 muv = float2(atan2(n.x, -n.z) / 6.2831853 + 0.5, 0.5 - asin(clamp(n.y, -1.0, 1.0)) / 3.14159265);
        float3 alb = Texture2DSampleLevel(Moon, MoonSampler, muv, 0).rgb;
        float ndl = saturate(dot(n, L));
        float ndv = saturate(dot(n, -rd));
        // Lommel-Seeliger: airless regolith stays bright to the limb.
        float ls = ndl / max(ndl + ndv, 1e-3) * 2.0;
        col = alb * ls * MoonGain;
    }
}
return col * Brightness;
"""

lines = []


def log(text):
    lines.append(text)
    unreal.log("KeelPhotoSpace: " + text)


def import_texture(name, srgb, hdr=False):
    source = None
    for ext in (".exr", ".hdr", ".tif", ".tiff", ".png", ".jpg"):
        candidate = os.path.join(SOURCE, name + ext)
        if os.path.exists(candidate):
            source = candidate
            break
    if not source:
        raise RuntimeError("missing source image %s.* in %s (run Tools/DownloadSpacePhotos.ps1)" % (name, SOURCE))
    task = unreal.AssetImportTask()
    task.filename = source
    task.destination_path = DEST
    task.destination_name = name
    task.automated = True
    task.replace_existing = True
    task.save = False
    TOOLS.import_asset_tasks([task])
    texture = unreal.load_asset(DEST + "/" + name)
    if not isinstance(texture, unreal.Texture2D):
        raise RuntimeError(name + " was not imported")
    if not hdr:
        texture.set_editor_property("srgb", srgb)
    texture.set_editor_property("lod_group", unreal.TextureGroup.TEXTUREGROUP_WORLD)
    texture.set_editor_property("max_texture_size", 8192)
    texture.set_editor_property("address_y", unreal.TextureAddress.TA_CLAMP)
    texture.set_editor_property("mip_gen_settings", unreal.TextureMipGenSettings.TMGS_FROM_TEXTURE_GROUP)
    EAL.save_loaded_asset(texture)
    log("imported %s from %s (%s)" % (name, os.path.basename(source), texture.get_editor_property("compression_settings")))
    return texture


def build(stars, planet, moon):
    path = DEST + "/M_SB_KeelPhotoSpace"
    m = unreal.load_asset(path) if EAL.does_asset_exist(path) else TOOLS.create_asset(
        "M_SB_KeelPhotoSpace", DEST, unreal.Material, unreal.MaterialFactoryNew())
    MEL.delete_all_material_expressions(m)
    m.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_UNLIT)

    def node(kind, x, y, **props):
        result = MEL.create_material_expression(m, kind, x, y)
        for key, value in props.items():
            result.set_editor_property(key, value)
        return result

    def link(a, b, pin, output=""):
        if not MEL.connect_material_expressions(a, output, b, pin):
            raise RuntimeError("Cannot connect %s to %s.%s" % (a.get_name(), b.get_name(), pin))

    custom = node(unreal.MaterialExpressionCustom, -300, 0)
    custom.set_editor_property("code", CODE)
    custom.set_editor_property("output_type", unreal.CustomMaterialOutputType.CMOT_FLOAT3)
    custom.set_editor_property("description", "KeelPhotoSpace")
    scalars = (("Brightness", 1.0), ("StarGain", 1.0), ("PlanetGain", 1.0), ("MoonGain", 0.9), ("SkyTilt", 0.9), ("SkyYaw", 0.12))
    names = ["V", "RO", "N", "T", "Stars", "Planet", "Moon"] + [s[0] for s in scalars]
    inputs = []
    for name in names:
        ci = unreal.CustomInput()
        ci.set_editor_property("input_name", name)
        inputs.append(ci)
    custom.set_editor_property("inputs", inputs)

    world = node(unreal.MaterialExpressionWorldPosition, -1100, -200)
    camera = node(unreal.MaterialExpressionCameraPositionWS, -1100, -80)
    obj = node(unreal.MaterialExpressionObjectPositionWS, -1100, 40)
    view = node(unreal.MaterialExpressionSubtract, -850, -150); link(world, view, "A"); link(camera, view, "B")
    origin = node(unreal.MaterialExpressionSubtract, -850, 0); link(camera, origin, "A"); link(obj, origin, "B")
    link(view, custom, "V")
    link(origin, custom, "RO")
    link(node(unreal.MaterialExpressionVertexNormalWS, -850, 120), custom, "N")
    link(node(unreal.MaterialExpressionTime, -850, 200), custom, "T")
    for i, (pin, tex) in enumerate((("Stars", stars), ("Planet", planet), ("Moon", moon))):
        link(node(unreal.MaterialExpressionTextureObjectParameter, -850, 300 + 120 * i, parameter_name=pin, texture=tex), custom, pin)
    for i, (name, value) in enumerate(scalars):
        link(node(unreal.MaterialExpressionScalarParameter, -850, 680 + 80 * i, parameter_name=name, default_value=value), custom, name)
    MEL.connect_material_property(custom, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)
    MEL.recompile_material(m)
    EAL.save_loaded_asset(m)
    log("built " + path)


try:
    build(import_texture("T_SB_SpaceStars", False, hdr=True), import_texture("T_SB_SpacePlanet", True),
          import_texture("T_SB_SpaceMoon", True))
    log("RESULT OK")
except Exception as error:
    log("RESULT FAILED: %s" % error)
    raise
finally:
    with open(os.path.join(PROJECT, "Saved", "Logs", "KeelPhotoSpace.txt"), "w") as f:
        f.write("\n".join(lines) + "\n")
