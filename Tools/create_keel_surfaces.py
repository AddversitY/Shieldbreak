"""Build the Keel hull family with Tools/MakeKeelSurfaces.bat (bakes masks first).

The existing master keeps its original defaults, mask and graph path for Loop 4.
Only the Loop5 instances enable the layered packed masks (three triplanar taps)
or the sampler-free trim path. The C++ switch selects those instances at build time.
"""
from pathlib import Path
import unreal

ROOT = Path(unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_dir()))
DEST = '/Game/Shieldbreak/Art/Keel'
TOOLS = unreal.AssetToolsHelpers.get_asset_tools()
MEL = unreal.MaterialEditingLibrary
EAL = unreal.EditorAssetLibrary

# Tint, metallic, min/max roughness, world pitch and relief in cm, contrast.
# Satin rather than mirror finishes, including on the polished shoulders.
SURFACES = {
    'Plate': ((.112, .114, .119), .60, .41, .74, 510., .66, 1.02),
    'Deck': ((.061, .062, .066), .54, .47, .79, 265., .32, .80),
    'Frame': ((.046, .047, .051), .66, .42, .71, 310., .38, .82),
    'Mauve': ((.105, .106, .116), .62, .42, .73, 610., .80, .98),
    'MauveDark': ((.032, .032, .038), .58, .44, .74, 410., .51, .79),
}
MASKS = {'Plate': 'Plate', 'Deck': 'Deck', 'Frame': 'Frame', 'Mauve': 'Alien', 'MauveDark': 'Alien'}

# P is world cm. Three oblique triangle waves with different periods form broad
# lobes (roughly 9, 12 and 15 m). Neither the field nor the zone bias restarts
# at an instance boundary. Avoid noise textures, trigonometry and extra ddx/ddy.
FINISH = """
float3 q = float3(dot(P,float3(.00089,.00049,-.00036)),
                  dot(P,float3(-.00032,.00052,.00058)),
                  dot(P,float3(.00038,-.00048,.00023)));
float3 t = abs(frac(q + float3(.17,.53,.81)) * 2 - 1);
float field = dot(t*t*(3-2*t), float3(.82,.70,.48)) - 1;
float side = clamp(P.x / 3600, -1, 1);
float flank = clamp(P.y / 2800, -1, 1);
float wear = saturate((Masks.b - .66) * 5);
float seam = saturate((.46 - Masks.b) * 3);
return float3(saturate(Masks.r + field*.088 - side*.045 + wear*.092 - seam*.075),
              saturate(Masks.g - field*.14 + flank*.05 - wear*.12 + seam*.11), Masks.b);
"""

# Profile = authored slot centre Z, inverse half-height (0 for narrow lines),
# peak output. Instance space keeps the reveal parallel on stretched, tilted ramps.
TRIM = """
float d = abs(LocalPos.z - Profile.x) * Profile.y;
float aa = max(.065, min(.42, fwidth(d)));
float slit = 1 - smoothstep(.32-aa,.32+aa,d);
float lip = saturate(1 - abs(d-.62)*11);
float3 pearl = float3(1,.86,.66);
float3 ivory = float3(1,.98,.91);
float3 amber = float3(1,.57,.20);
float3 hue = lerp(pearl,ivory,saturate((-P.x-700)/1900));
hue = lerp(hue,amber,saturate((P.x-700)/1900));
return hue * Profile.z * (slit + lip*.08);
"""


def save(asset):
    if not EAL.save_loaded_asset(asset, only_if_is_dirty=False):
        raise RuntimeError('Could not save ' + asset.get_path_name())


def import_masks(surface):
    name = 'T_SB_KeelLoop5%sMasks' % surface
    task = unreal.AssetImportTask()
    task.filename = str(ROOT / ('Art/Export/Textures/%s.png' % name))
    if not Path(task.filename).is_file():
        raise FileNotFoundError(task.filename)
    task.destination_path = DEST
    task.destination_name = name
    task.automated = True
    task.replace_existing = True
    task.save = False
    TOOLS.import_asset_tasks([task])
    texture = unreal.load_asset('%s/%s' % (DEST, name))
    if not task.imported_object_paths or not isinstance(texture, unreal.Texture2D):
        raise RuntimeError('%s was not imported' % name)
    texture.set_editor_property('srgb', False)
    texture.set_editor_property('compression_settings', unreal.TextureCompressionSettings.TC_MASKS)
    texture.set_editor_property('address_x', unreal.TextureAddress.TA_WRAP)
    texture.set_editor_property('address_y', unreal.TextureAddress.TA_WRAP)
    texture.set_editor_property('lod_group', unreal.TextureGroup.TEXTUREGROUP_WORLD)
    save(texture)
    return texture


def build_master(default_texture):
    path = DEST + '/M_SB_KeelHull'
    material = unreal.load_asset(path) if EAL.does_asset_exist(path) else TOOLS.create_asset(
        'M_SB_KeelHull', DEST, unreal.Material, unreal.MaterialFactoryNew())
    MEL.delete_all_material_expressions(material)
    material.set_editor_property('tangent_space_normal', False)

    def node(kind, x, y, **props):
        result = MEL.create_material_expression(material, kind, x, y)
        for key, value in props.items():
            result.set_editor_property(key, value)
        return result

    def link(a, b, pin, output=''):
        if not MEL.connect_material_expressions(a, output, b, pin):
            raise RuntimeError('Cannot connect %s to %s.%s' % (a.get_name(), b.get_name(), pin))

    def scalar(name, value, x, y):
        return node(unreal.MaterialExpressionScalarParameter, x, y, parameter_name=name, default_value=value)

    def custom(label, code, x, y, **sources):
        inputs = []
        for name in sources:
            pin = unreal.CustomInput()
            pin.set_editor_property('input_name', name)
            inputs.append(pin)
        expression = node(unreal.MaterialExpressionCustom, x, y, description=label, code=code,
                          inputs=inputs, output_type=unreal.CustomMaterialOutputType.CMOT_FLOAT3)
        for name, source in sources.items():
            link(source, expression, name)
        return expression

    def switch(name, enabled, disabled, x, y):
        expr = node(unreal.MaterialExpressionStaticSwitchParameter, x, y, parameter_name=name, default_value=False)
        # UMaterialExpressionStaticSwitchParameter inputs A (true), B (false).
        on, off = MEL.get_material_expression_input_names(expr)
        link(enabled, expr, on)
        link(disabled, expr, off)
        return expr

    position = node(unreal.MaterialExpressionWorldPosition, -1600, 0)
    normal = node(unreal.MaterialExpressionVertexNormalWS, -1600, 600)
    uvw = node(unreal.MaterialExpressionDivide, -1400, 0)
    link(position, uvw, 'A'); link(scalar('TileSize', 200.0, -1600, 150), uvw, 'B')
    absolute = node(unreal.MaterialExpressionAbs, -1400, 600); link(normal, absolute, '')
    power = node(unreal.MaterialExpressionPower, -1200, 600, const_exponent=8.0); link(absolute, power, 'Base')
    ones = node(unreal.MaterialExpressionConstant3Vector, -1200, 760, constant=unreal.LinearColor(1, 1, 1, 1))
    total = node(unreal.MaterialExpressionDotProduct, -1000, 650); link(power, total, 'A'); link(ones, total, 'B')
    weights = node(unreal.MaterialExpressionDivide, -800, 600); link(power, weights, 'A'); link(total, weights, 'B')
    packed = None
    for index, channels in enumerate(((False, True, True), (True, False, True), (True, True, False))):
        uv = node(unreal.MaterialExpressionComponentMask, -1200, -450 + index * 280,
                  r=channels[0], g=channels[1], b=channels[2], a=False); link(uvw, uv, '')
        sample = node(unreal.MaterialExpressionTextureSampleParameter2D, -1000, -450 + index * 280,
                      parameter_name='SurfaceMasks', texture=default_texture,
                      sampler_type=unreal.MaterialSamplerType.SAMPLERTYPE_MASKS); link(uv, sample, 'UVs')
        mask = node(unreal.MaterialExpressionComponentMask, -600, 500 + index * 120,
                    r=index == 0, g=index == 1, b=index == 2, a=False); link(weights, mask, '')
        weighted = node(unreal.MaterialExpressionMultiply, -600, -450 + index * 280)
        link(sample, weighted, 'A', 'RGB'); link(mask, weighted, 'B')
        if packed is None:
            packed = weighted
        else:
            added = node(unreal.MaterialExpressionAdd, -400, -350 + index * 240)
            link(packed, added, 'A'); link(weighted, added, 'B'); packed = added

    layered = custom('Keel satin, worn shoulders and macro variation', FINISH, -360, -850,
                     P=position, Masks=packed)
    packed = switch('LayeredHull', layered, packed, -180, -950)

    # Original value, roughness and gradient chain on both hull paths.
    tint = node(unreal.MaterialExpressionVectorParameter, -200, -700,
                parameter_name='BaseColor', default_value=unreal.LinearColor(.16, .17, .19, 1))
    detail = node(unreal.MaterialExpressionComponentMask, -200, -420, r=True, g=False, b=False, a=False)
    link(packed, detail, '')
    centred = node(unreal.MaterialExpressionSubtract, 0, -420, const_b=.5); link(detail, centred, 'A')
    contrast = node(unreal.MaterialExpressionMultiply, 180, -420); link(centred, contrast, 'A')
    link(scalar('DetailContrast', 1.0, 0, -300), contrast, 'B')
    bias = node(unreal.MaterialExpressionAdd, 360, -420, const_b=1.0); link(contrast, bias, 'A')
    base = node(unreal.MaterialExpressionMultiply, 540, -600); link(tint, base, 'A'); link(bias, base, 'B')

    rough_mask = node(unreal.MaterialExpressionComponentMask, -200, 50, r=False, g=True, b=False, a=False)
    link(packed, rough_mask, '')
    rough = node(unreal.MaterialExpressionLinearInterpolate, 360, -80)
    link(scalar('RoughnessMin', .32, 0, -120), rough, 'A'); link(scalar('RoughnessMax', .78, 0, -40), rough, 'B')
    link(rough_mask, rough, 'Alpha')
    metallic = scalar('Metallic', .55, 360, -240)

    height = node(unreal.MaterialExpressionComponentMask, -200, 260, r=False, g=False, b=True, a=False)
    link(packed, height, '')
    bump = custom('Filtered surface-gradient relief (world space)',
                  'float3 dx=ddx(P),dy=ddy(P); float3 a=cross(dy,N),b=cross(N,dx); '
                  'float det=dot(dx,a); float3 grad=sign(det)*(ddx(H)*a+ddy(H)*b); '
                  'return normalize(max(abs(det),1e-8)*N-Depth*grad);', 360, 300,
                  P=position, N=normal, H=height, Depth=scalar('ReliefDepth', .0016, 0, 400))

    space = unreal.MaterialPositionTransformSource
    local = node(unreal.MaterialExpressionTransformPosition, 0, 880,
                 transform_source_type=space.TRANSFORMPOSSOURCE_WORLD, transform_type=space.TRANSFORMPOSSOURCE_INSTANCE)
    link(position, local, MEL.get_material_expression_input_names(local)[0])
    profile = node(unreal.MaterialExpressionVectorParameter, 0, 1080, parameter_name='TrimProfile',
                   default_value=unreal.LinearColor(0, 0, .24, 1))
    trim = custom('Keel recessed guide light', TRIM, 420, 910, P=position, LocalPos=local, Profile=profile)
    props = unreal.MaterialProperty
    # Prune the entire triplanar network from lights, including height derivatives.
    for index, (prop, light, hull) in enumerate((
            (props.MP_BASE_COLOR, node(unreal.MaterialExpressionConstant3Vector, 740, -650,
                                      constant=unreal.LinearColor(.035, .034, .032, 1)), base),
            (props.MP_METALLIC, node(unreal.MaterialExpressionConstant, 740, -340, r=.39), metallic),
            (props.MP_ROUGHNESS, node(unreal.MaterialExpressionConstant, 740, -60, r=.53), rough),
            (props.MP_NORMAL, normal, bump),
            (props.MP_EMISSIVE_COLOR, trim, node(unreal.MaterialExpressionConstant, 740, 750, r=0.)),
    )):
        output = switch('RecessedTrim', light, hull, 1010, -600 + index * 330)
        if not MEL.connect_material_property(output, '', prop):
            raise RuntimeError('Could not connect ' + str(prop))
    MEL.set_base_material_usage(material, unreal.MaterialUsage.MATUSAGE_INSTANCED_STATIC_MESHES, True)
    errors = MEL.recompile_material(material)
    if errors:
        raise RuntimeError(str(errors))
    save(material)
    return material


def make_instance(master, suffix, switch):
    name = 'MI_SB_KeelLoop5' + suffix
    path = DEST + '/' + name
    instance = unreal.load_asset(path) if EAL.does_asset_exist(path) else TOOLS.create_asset(
        name, DEST, unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
    MEL.set_material_instance_parent(instance, master)
    MEL.set_material_instance_static_switch_parameter_value(instance, switch, True)
    if not MEL.get_material_instance_static_switch_parameter_value(instance, switch):
        raise RuntimeError('Cannot enable ' + switch + ' on ' + path)
    return instance


def main():
    original = unreal.load_asset(DEST + '/T_SB_KeelPlateMasks')
    if not isinstance(original, unreal.Texture2D):
        raise RuntimeError('Missing Loop 4 default mask. Check the LFS checkout before importing.')
    textures = {surface: import_masks(surface) for surface in sorted(set(MASKS.values()))}
    master = build_master(original)
    save(make_instance(master, 'Trim', 'RecessedTrim'))
    for surface, (tint, metal, rmin, rmax, tile, depth, contrast) in SURFACES.items():
        instance = make_instance(master, surface, 'LayeredHull')
        mask = textures[MASKS[surface]]
        MEL.set_material_instance_texture_parameter_value(instance, 'SurfaceMasks', mask)
        MEL.set_material_instance_vector_parameter_value(instance, 'BaseColor', unreal.LinearColor(*tint, 1))
        for name, value in (('Metallic', metal), ('RoughnessMin', rmin), ('RoughnessMax', rmax), ('TileSize', tile),
                            ('ReliefDepth', depth), ('DetailContrast', contrast)):
            MEL.set_material_instance_scalar_parameter_value(instance, name, value)
        MEL.update_material_instance(instance)
        if MEL.get_material_instance_texture_parameter_value(instance, 'SurfaceMasks') != mask:
            raise RuntimeError('Missing packed mask for ' + surface)
        if abs(MEL.get_material_instance_scalar_parameter_value(instance, 'ReliefDepth') - depth) > 1e-4:
            raise RuntimeError('Incorrect relief depth for ' + surface)
        save(instance)
    report = 'RESULT OK: M_SB_KeelHull and MI_SB_KeelLoop5Trim/%s' % '/'.join(SURFACES)
    (ROOT / 'Saved/Logs/KeelSurfaces.txt').write_text(report + '\n', encoding='utf-8')
    unreal.log(report)


main()
