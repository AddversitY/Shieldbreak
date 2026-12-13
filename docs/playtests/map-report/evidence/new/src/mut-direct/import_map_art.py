"""Imports only the map set pieces (Art/Export/MapKit/*.fbx, made by Art/blender/build_map_kit.py) into
/Game/Shieldbreak/Art/MapKit, headless. Does not reimport the weapons, armor or other art.

- Material slots get the palette instance named by the slot (M_GlowCyan -> MI_SB_GlowCyan, ...); missing palette
  instances (e.g. MI_SB_Bark on a first run) are created from Art/Export/palette.json under M_SB_Surface.
  The game swaps the solid slots for its tinted world materials at runtime and keeps the M_Glow* ones.
- M_SB_Surface and M_SB_World are flagged for instanced static meshes (the arena draws the kit instanced).
- Writes Saved/Logs/MapArtImport.txt with each mesh's triangles, bounds and slots; fails if a mesh is missing, does
  not stand on its pivot, or comes in at the wrong scale (checked against Art/Export/MapKit/mapkit_report.txt).

Run with Tools/ImportMapArt.bat.
"""
import glob
import json
import os
import re

import unreal

PROJECT = unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_dir())
EXPORT = os.path.join(PROJECT, "Art", "Export")
DEST = "/Game/Shieldbreak/Art/MapKit"
MATERIALS = "/Game/Shieldbreak/Art/Materials"
tools = unreal.AssetToolsHelpers.get_asset_tools()
mel = unreal.MaterialEditingLibrary
eal = unreal.EditorAssetLibrary
lines = []


def log(text):
    lines.append(text)
    unreal.log("ImportMapArt: " + text)


def write_report(text=None):
    """With text (the start marker): overwrite the report in place, so a report that can't be written stops the run
    before any work. Without: publish the lines so far as a whole report (see publish), so a write that fails part
    way leaves the report as it was (the start marker) instead of empty or cut short."""
    out = os.path.join(PROJECT, "Saved", "Logs", "MapArtImport.txt")
    os.makedirs(os.path.dirname(out), exist_ok=True)
    if text is not None:
        with open(out, "w") as f:
            f.write(text)
        return
    with open(out, "w") as f:
        f.write("\n".join(lines) + "\n")


def publish(out, text):
    """Writes text to a new temporary file of this run's own in the report's folder (exclusive create, unique name),
    flushes and closes it, and only then renames it over the report. On any failure the report is not touched, only
    that temporary file is removed (never a file this call did not create), and the error is raised."""
    folder, name = os.path.split(out)
    temp = os.path.join(folder, ".%d-%s.%s" % (os.getpid(), os.urandom(8).hex(), name))
    f = open(temp, "x")
    try:
        try:
            f.write(text)
            f.flush()
        finally:
            f.close()
        os.replace(temp, out)
    except BaseException:
        try:
            os.remove(temp)
        except OSError:
            pass
        raise


def saved(save, path):
    """Runs one save (a no-argument call) and stops the import when Unreal refuses it (returns False) or it raises.
    Either way the failure is written over the report so an old RESULT OK can't read as this run's, and nothing after
    the failed asset is imported, logged or cached. A raised save keeps its own exception and traceback, even if the
    report can't be written (main() already replaced the old report before anything was changed)."""
    try:
        ok = save()
    except BaseException as error:
        try:
            log("RESULT FAILED: saving %s raised %s: %s" % (path, type(error).__name__, error))
            write_report()
        except Exception:
            pass
        raise
    if not ok:
        log("RESULT FAILED: could not save " + path)
        write_report()
        raise RuntimeError("Could not save " + path)


def instanced_usage():
    for name in ("M_SB_Surface", "M_SB_World"):
        material = unreal.load_asset("%s/%s" % (MATERIALS, name))
        if not material:
            raise RuntimeError("Missing %s/%s: run Tools/ImportArt.bat first" % (MATERIALS, name))
        usage = unreal.MaterialUsage.MATUSAGE_INSTANCED_STATIC_MESHES
        if not mel.has_material_usage(material, usage):
            mel.set_base_material_usage(material, usage, True)
            mel.recompile_material(material)
            saved(lambda: eal.save_loaded_asset(material), "%s/%s" % (MATERIALS, name))


_REFRESHED_PALETTE = set()


def palette_instance(slot, palette, master):
    key = next((k for k in palette if slot == "M_" + k or slot.startswith("M_" + k + "_")), None)
    if not key:
        return None
    path = "%s/MI_SB_%s" % (MATERIALS, key)
    existed = eal.does_asset_exist(path)
    # Own kit colours (Keel Hull*, Keel Shell*, Spire machinery) follow palette.json; shared colours are retained.
    if existed and (not key.startswith(("Hull", "Spire", "Shell")) or key in _REFRESHED_PALETTE):
        return unreal.load_asset(path)
    rgb, metallic, roughness, emissive = palette[key]
    if existed:
        mi = unreal.load_asset(path)
    else:
        mi = tools.create_asset("MI_SB_" + key, MATERIALS, unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
        mel.set_material_instance_parent(mi, master)
    mel.set_material_instance_vector_parameter_value(mi, "BaseColor", unreal.LinearColor(rgb[0], rgb[1], rgb[2], 1))
    mel.set_material_instance_scalar_parameter_value(mi, "Metallic", metallic)
    mel.set_material_instance_scalar_parameter_value(mi, "Roughness", roughness)
    mel.set_material_instance_vector_parameter_value(mi, "EmissiveColor", unreal.LinearColor(rgb[0], rgb[1], rgb[2], 1))
    mel.set_material_instance_scalar_parameter_value(mi, "EmissiveStrength", emissive)
    saved(lambda: eal.save_asset(path), path)
    _REFRESHED_PALETTE.add(key)
    log(("updated " if existed else "created ") + path)
    return mi


def expected_sizes():
    """name -> (size x, y, z) from the Blender reports' lines 'X a..b Y c..d Z e..f' (build_map_kit.py writes
    mapkit_report.txt, build_sanctum_kit.py sanctum_kit_report.txt)."""
    sizes = {}
    for report in glob.glob(os.path.join(EXPORT, "MapKit", "*_report.txt")):
        with open(report) as f:
            for line in f:
                match = re.match(r"(\S+): .*X (-?[\d.]+)\.\.(-?[\d.]+) Y (-?[\d.]+)\.\.(-?[\d.]+) Z (-?[\d.]+)\.\.(-?[\d.]+)", line)
                if match:
                    v = [float(x) for x in match.groups()[1:]]
                    sizes[match.group(1)] = (v[1] - v[0], v[3] - v[2], v[5] - v[4], v[4])
    return sizes


def expected_slots():
    """name -> [slot names] from the Blender reports' '..., slots M_A, M_B' endings."""
    slots = {}
    for report in glob.glob(os.path.join(EXPORT, "MapKit", "*_report.txt")):
        with open(report) as f:
            for line in f:
                match = re.match(r"(\S+): .*slots (.+)$", line.strip())
                if match:
                    slots[match.group(1)] = [s.strip() for s in match.group(2).split(",")]
    return slots


def import_fbx(fbx, want_slots=None):
    """Imports (or reimports) one mesh. A reimport keeps the old asset's material slots, so when the Blender report
    names different slots (a kit moved to other palette colours) the old asset is deleted and imported fresh."""
    name, mesh = _import_fbx(fbx)
    if want_slots and isinstance(mesh, unreal.StaticMesh):
        have = sorted(str(s.material_slot_name) for s in mesh.get_editor_property("static_materials"))
        if have != sorted(want_slots):
            log("%s: slots %s changed to %s, importing fresh" % (name, have, sorted(want_slots)))
            eal.delete_asset("%s/%s" % (DEST, name))
            name, mesh = _import_fbx(fbx)
    return name, mesh


def _import_fbx(fbx):
    name = os.path.splitext(os.path.basename(fbx))[0]
    task = unreal.AssetImportTask()
    task.filename = fbx
    task.destination_path = DEST
    task.destination_name = name
    task.automated = True
    task.replace_existing = True
    task.save = False
    ui = unreal.FbxImportUI()
    ui.import_mesh = True
    ui.import_as_skeletal = False
    ui.import_materials = False
    ui.import_textures = False
    ui.import_animations = False
    ui.mesh_type_to_import = unreal.FBXImportType.FBXIT_STATIC_MESH
    data = ui.static_mesh_import_data
    data.combine_meshes = True
    data.auto_generate_collision = False
    data.generate_lightmap_u_vs = False
    # Let Unreal compute the normals from the triangle winding. The exported normals come through export_fbx's mirror
    # pointing inward, which lit the kit from behind (sunlit tops rendered black).
    data.normal_import_method = unreal.FBXNormalImportMethod.FBXNIM_COMPUTE_NORMALS
    data.import_uniform_scale = 1.0
    task.options = ui
    tools.import_asset_tasks([task])
    return name, unreal.load_asset("%s/%s" % (DEST, name))


def main():
    # Replace any earlier report before changing anything, so an old RESULT OK can't outlive a run that stops early.
    # If it can't be replaced, this raises and nothing is imported or saved.
    write_report("RESULT FAILED: import started but did not finish\n")
    unreal.SystemLibrary.execute_console_command(None, "Interchange.FeatureFlags.Import.FBX 0")
    instanced_usage()
    master = unreal.load_asset(MATERIALS + "/M_SB_Surface")
    with open(os.path.join(EXPORT, "palette.json")) as f:
        palette = json.load(f)
    sizes = expected_sizes()
    want_slots = expected_slots()
    problems = []
    fbxs = sorted(glob.glob(os.path.join(EXPORT, "MapKit", "*.fbx")))
    # Optional narrow import for new hero work. Default behavior remains the complete kit import.
    command_line = unreal.SystemLibrary.get_command_line()
    prefix_match = re.search(r'(?:^|\s)-SBMapArtPrefix=([A-Za-z0-9_]+)(?:\s|$)', command_line)
    if '-SBMapArtPrefix=' in command_line and not prefix_match:
        raise RuntimeError('Invalid -SBMapArtPrefix (use a plain mesh-name prefix)')
    if prefix_match:
        prefix = prefix_match.group(1)
        fbxs = [path for path in fbxs if os.path.splitext(os.path.basename(path))[0].startswith(prefix)]
        sizes = {name: size for name, size in sizes.items() if name.startswith(prefix)}
        if not fbxs or not sizes:
            raise RuntimeError('No FBX/report entries matched '+prefix)
        log('narrow import: '+prefix)
    for fbx in fbxs:
        name, mesh = import_fbx(fbx, want_slots.get(os.path.splitext(os.path.basename(fbx))[0]))
        if not isinstance(mesh, unreal.StaticMesh):
            problems.append("import failed: " + name)
            continue
        slots = []
        for index, slot in enumerate(mesh.get_editor_property("static_materials")):
            slot_name = str(slot.material_slot_name)
            mi = palette_instance(slot_name, palette, master)
            if mi:
                mesh.set_material(index, mi)
            slots.append(slot_name + ("" if mi else " (unmatched)"))
        saved(lambda: eal.save_asset("%s/%s" % (DEST, name)), "%s/%s" % (DEST, name))
        box = mesh.get_bounding_box()
        size = (box.max.x - box.min.x, box.max.y - box.min.y, box.max.z - box.min.z)
        log("%s: tris %d, bounds (%.1f, %.1f, %.1f) .. (%.1f, %.1f, %.1f), slots %s" % (
            name, mesh.get_num_triangles(0), box.min.x, box.min.y, box.min.z, box.max.x, box.max.y, box.max.z, ", ".join(slots)))
        want = sizes.get(name)
        if want and any(abs(a - b) > 2.0 for a, b in zip(size, want[:3])):
            problems.append("%s: size %s, expected %s (axes or scale)" % (name, size, want[:3]))
        if want and abs(box.min.z - want[3]) > 2.0:
            problems.append("%s: base at z %.1f, expected %.1f" % (name, box.min.z, want[3]))
    if len(fbxs) != len(sizes):
        problems.append("%d FBX files but %d in the kit reports" % (len(fbxs), len(sizes)))
    log("RESULT " + ("OK, %d meshes" % len(fbxs) if not problems else "FAILED: " + "; ".join(problems)))
    write_report()
    if problems:
        raise RuntimeError("; ".join(problems))


main()
