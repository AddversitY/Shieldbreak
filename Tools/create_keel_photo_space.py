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

NebulaGain optionally mixes in DeepSpace's existing nebula behind the bodies. It defaults to pure photography.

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

PHOTOS = (
    ("T_SB_SpaceStars.exr", 8192, False),
    ("T_SB_SpacePlanet.tif", 4096, True),
    ("T_SB_SpaceMoon.tif", 4096, True),
)
PHOTO_BUDGET = 80 * 1024 * 1024

NEBULA = r"""
// DeepSpace's 3 km plane. The gain is uniform across the draw, so the default skips the fine octave and shaping.
float2 plane = (ro.xy + rd.xy * ((300000.0 - ro.z) / rd.z)) / 300000.0;
float3 cloud = Texture2DSample(Neb, NebSampler, plane * 0.35 + float2(0.21, 0.63)).rgb;
float gain = clamp(NebulaGain, 0.0, 0.35);
[branch] if (gain > 0.0)
{
    float3 fine = Texture2DSample(Neb, NebSampler, plane * 1.1 + float2(0.71, 0.18)).rgb;
    float mass = dot(cloud, float3(0.3, 0.4, 0.3));
    cloud *= smoothstep(0.02, 0.22, mass) * (0.55 + 1.6 * dot(fine, float3(0.33, 0.33, 0.33)));
    col += cloud * gain;
}
"""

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
float2 dSdx = ddx(suv), dSdy = ddy(suv);
if (abs(dSdx.x) > 0.5) dSdx.x = 0.0;
if (abs(dSdy.x) > 0.5) dSdy.x = 0.0;
float3 col = Texture2DSampleGrad(Stars, StarsSampler, suv, dSdx, dSdy).rgb * clamp(StarGain, 0.0, 2.0);

// OPTIONAL_NEBULA

// The gas giant (a real photographed map on a real sphere).
float Dp = 120000.0;   // 1.2 km: close enough that walking along a window slides it against the stars
float3 Cp = float3(0.30, 0.22, 1.0) * Dp;
float Rp = 0.22 * Dp * PlanetScale;
float3 oc = ro - Cp;
float b = dot(oc, rd);
float3 q = oc - b * rd;
float h = Rp * Rp - dot(q, q);
float tP = 1e12;
// Evaluate gradients outside the hit branches so all four pixels participate, even at the limb.
bool hitP = h > 0.0 && b < 0.0;
float2 buv = 0.0;
float3 pn = 0.0;
if (hitP)
{
    tP = -b - sqrt(h);
    pn = (ro + rd * tP - Cp) / Rp;
    float3 ax = normalize(float3(0.22, 1.0, 0.12));
    float3 e1 = normalize(cross(ax, float3(0, 0, 1)));
    float3 e2 = cross(ax, e1);
    buv = float2(atan2(dot(pn, e2), dot(pn, e1)) / 6.2831853 + T * 0.00015, 0.5 - asin(clamp(dot(pn, ax), -1.0, 1.0)) / 3.14159265);
}
float2 dBdx = ddx(buv), dBdy = ddy(buv);
if (abs(dBdx.x) > 0.5) dBdx.x = 0.0;
if (abs(dBdy.x) > 0.5) dBdy.x = 0.0;
if (hitP)
{
    float3 n = pn;
    float3 alb = Texture2DSampleGrad(Planet, PlanetSampler, buv, dBdx, dBdy).rgb;
    float ndl = dot(n, L);
    float mu = saturate(dot(n, -rd));
    // Gas giants darken toward the limb and fade through a soft but narrow terminator; no painted rim.
    float lit = smoothstep(-0.04, 0.22, ndl) * pow(saturate(ndl * 0.85 + 0.15), 0.9);
    float limb = pow(mu, 0.28);
    col = alb * lit * limb * clamp(PlanetGain, 0.0, 2.0) + alb * 0.004;
}

// The moon (photographed map), in front of the planet only where it is nearer.
float Dm = 25000.0;    // 250 m: the moon visibly shifts against the planet and stars as the player moves
float3 Cm = float3(-0.62, 0.48, 1.0) * Dm;
float Rm = 0.03 * Dm;
float3 om = ro - Cm;
float bm = dot(om, rd);
float3 qm = om - bm * rd;
float hm = Rm * Rm - dot(qm, qm);
float2 muv = 0.0;
float3 mn = 0.0;
bool hitM = hm > 0.0 && bm < 0.0;
if (hitM)
{
    float tM = -bm - sqrt(hm);
    hitM = tM < tP;
    if (hitM)
    {
        mn = (ro + rd * tM - Cm) / Rm;
        muv = float2(atan2(mn.x, -mn.z) / 6.2831853 + 0.5, 0.5 - asin(clamp(mn.y, -1.0, 1.0)) / 3.14159265);
    }
}
float2 dMdx = ddx(muv), dMdy = ddy(muv);
if (abs(dMdx.x) > 0.5) dMdx.x = 0.0;
if (abs(dMdy.x) > 0.5) dMdy.x = 0.0;
if (hitM)
{
    float3 alb = Texture2DSampleGrad(Moon, MoonSampler, muv, dMdx, dMdy).rgb;
    float ndl = saturate(dot(mn, L));
    float ndv = saturate(dot(mn, -rd));
    // Lommel-Seeliger: airless regolith stays bright to the limb.
    float ls = ndl / max(ndl + ndv, 1e-3) * 2.0;
    col = alb * ls * clamp(MoonGain, 0.0, 2.0);
}
return min(col * Brightness, 4.0);
"""

lines = []


def log(text):
    lines.append(text)
    unreal.log("KeelPhotoSpace: " + text)


def check_sources():
    # Check the entire set before replacing anything, including when the .bat is run directly.
    for filename, _, _ in PHOTOS:
        path = os.path.join(SOURCE, filename)
        if not os.path.isfile(path):
            raise RuntimeError(f"Missing {path} (run Tools/DownloadSpacePhotos.ps1)")
        with open(path, "rb") as source:
            header = source.read(4)
        valid = (b"\x76\x2f\x31\x01",) if filename.endswith(".exr") else (b"II*\0", b"MM\0*")
        if os.path.getsize(path) < 1024 * 1024 or header not in valid:
            raise RuntimeError(f"Invalid or incomplete photo {path} (check the download or Git LFS)")


def mip_bytes(width, height):
    # BC6H and BC7 use 16 bytes per 4x4 block. This also bounds BC1/BC3, including the mip tail.
    total = 0
    while True:
        total += ((width + 3) // 4) * ((height + 3) // 4) * 16
        if width == height == 1:
            return total
        width, height = max(1, width // 2), max(1, height // 2)


def import_texture(filename, max_size, srgb):
    name = os.path.splitext(filename)[0]
    task = unreal.AssetImportTask()
    task.filename = os.path.join(SOURCE, filename)
    task.destination_path = DEST
    task.destination_name = name
    task.automated = True
    task.replace_existing = True
    task.save = False
    TOOLS.import_asset_tasks([task])
    # Loading by name alone could silently reuse an old asset after a failed reimport.
    texture = next((obj for obj in task.get_objects() if isinstance(obj, unreal.Texture2D)
                    and obj.get_path_name() == f"{DEST}/{name}.{name}"), None)
    if texture is None:
        raise RuntimeError(f"{filename} did not import as {DEST}/{name}")
    settings = unreal.TextureCompressionSettings
    original = texture.get_editor_property("compression_settings")
    if not srgb and original not in (settings.TC_HDR, settings.TC_HDR_F32, settings.TC_HDR_COMPRESSED):
        raise RuntimeError(f"{filename} imported as {original}, expected HDR")
    expected = settings.TC_DEFAULT if srgb else settings.TC_HDR_COMPRESSED
    texture.set_editor_property("compression_settings", expected)
    texture.set_editor_property("srgb", srgb)
    texture.set_editor_property("virtual_texture_streaming", False)
    texture.set_editor_property("lod_group", unreal.TextureGroup.TEXTUREGROUP_WORLD)
    texture.set_editor_property("max_texture_size", max_size)
    texture.set_editor_property("address_x", unreal.TextureAddress.TA_WRAP)
    texture.set_editor_property("address_y", unreal.TextureAddress.TA_CLAMP)
    # Mips and block compression need suitable dimensions, and NASA's Jupiter map is 3601x1801. Stretching keeps the
    # equirectangular UVs valid (padding would not). The 8192x4096 and 4096x2048 maps are already powers of two.
    texture.set_editor_property("power_of_two_mode", unreal.TexturePowerOfTwoSetting.STRETCH_TO_POWER_OF_TWO)
    texture.set_editor_property("mip_gen_settings", unreal.TextureMipGenSettings.TMGS_FROM_TEXTURE_GROUP)
    width, height = texture.blueprint_get_size_x(), texture.blueprint_get_size_y()
    compression = texture.get_editor_property("compression_settings")
    registry = unreal.AssetRegistryHelpers
    pixel_format = registry.get_tag_value(registry.create_asset_data(texture), "Format")
    log(f"imported {name} from {filename}: {width}x{height}, max {max_size}, "
        f"compression_settings={compression}, format={pixel_format}")
    if compression != expected or texture.get_editor_property("srgb") != srgb:
        raise RuntimeError(f"{name} needs {expected}, sRGB={srgb} to meet the photo budget")
    # A null-RHI commandlet may have no platform format. Reject any reported incompatible format.
    formats = ("DXT1", "DXT5", "BC1", "BC3", "BC7") if srgb else ("BC6H",)
    if not pixel_format or pixel_format.upper() in ("UNKNOWN", "PF_UNKNOWN"):
        log(f"Check the rendered desktop format for {name} before accepting the memory estimate")
    elif not any(fmt in pixel_format.upper() for fmt in formats):
        raise RuntimeError(f"{name} format {pixel_format} is outside the compressed photo budget")
    if texture.get_editor_property("mip_gen_settings") != unreal.TextureMipGenSettings.TMGS_FROM_TEXTURE_GROUP:
        raise RuntimeError(f"{name} needs texture group mips for gradient sampling")
    if not (0 < width <= max_size and 0 < height <= max_size):
        raise RuntimeError(f"{name} invalid size or exceeds {max_size} cap")
    if width < 1024:
        # The game rejects photos under 1024 wide (KeelPhotoSpaceProblem). The engine also reports a small stand-in size
        # while a texture is still building, so this may not be the photo's real size.
        log(f"WARNING {name} reports {width}x{height}, so the memory estimate is too low. Check its size in the editor")
    return texture, mip_bytes(width, height)


def save(asset):
    if not EAL.save_loaded_asset(asset):
        raise RuntimeError("Could not save " + asset.get_path_name())


def build(stars, planet, moon):
    textures = [("Stars", stars), ("Planet", planet), ("Moon", moon)]
    neb_path = DEST + "/T_SB_KeelNebula"
    neb = unreal.load_asset(neb_path) if EAL.does_asset_exist(neb_path) else None
    if isinstance(neb, unreal.Texture2D):
        textures.append(("Neb", neb))
        layer = NEBULA
    else:
        log("T_SB_KeelNebula unavailable, compiling without nebula")
        layer = ""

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
    custom.set_editor_property("code", CODE.replace("// OPTIONAL_NEBULA", layer))
    custom.set_editor_property("output_type", unreal.CustomMaterialOutputType.CMOT_FLOAT3)
    custom.set_editor_property("description", "KeelPhotoSpace")
    scalars = (("Brightness", 1.0), ("StarGain", 1.0), ("PlanetGain", 1.0), ("MoonGain", 0.9),
               ("SkyTilt", 0.9), ("SkyYaw", 0.12), ("NebulaGain", 0.0), ("PlanetScale", 1.0))
    names = ["V", "RO", "N", "T"] + [pin for pin, _ in textures + list(scalars)]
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
    for i, (pin, tex) in enumerate(textures):
        sampler = (unreal.MaterialSamplerType.SAMPLERTYPE_COLOR if tex.get_editor_property("srgb")
                   else unreal.MaterialSamplerType.SAMPLERTYPE_LINEAR_COLOR)
        link(node(unreal.MaterialExpressionTextureObjectParameter, -850, 300 + 120 * i,
                  parameter_name=pin, texture=tex, sampler_type=sampler), custom, pin)
    for i, (name, value) in enumerate(scalars):
        link(node(unreal.MaterialExpressionScalarParameter, -850, 800 + 80 * i, parameter_name=name, default_value=value), custom, name)
    if not MEL.connect_material_property(custom, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR):
        raise RuntimeError("Could not connect PhotoSpace to emissive")
    MEL.recompile_material(m)
    for _, texture in textures[:3]:
        save(texture)
    save(m)
    log("built " + path)


try:
    check_sources()
    photos = [import_texture(*spec) for spec in PHOTOS]
    total = sum(size for _, size in photos)
    log(f"Photo texture estimate including all mips: {total / 1024**2:.2f} MiB (80 MiB limit)")
    if total > PHOTO_BUDGET:
        raise RuntimeError("Photo textures exceed the 80 MiB budget")
    build(*(texture for texture, _ in photos))
    log("RESULT OK")
except Exception as error:
    log("RESULT FAILED: %s" % error)
    raise
finally:
    with open(os.path.join(PROJECT, "Saved", "Logs", "KeelPhotoSpace.txt"), "w") as f:
        f.write("\n".join(lines) + "\n")
