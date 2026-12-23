"""Pushes Art/Export/palette.json onto Keel's existing material instances, and turns Nanite on for the sculpted pieces.

import_map_art.py only creates a Shell* / Alien* instance the first time it meets the slot and never updates it, so a
colour or glow edited in the Blender palette used to stay on paper (the 2026-12 "dim" screens still rendered at full
strength). Run after an import: Tools/ApplyKeelPalette.bat. Also sets the scanned hull tints and the window pane, which
are plain instance values (no texture import needed). Writes Saved/Logs/KeelPalette.txt.
"""
import json
import os

import unreal

PROJECT = unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_dir())
MEL = unreal.MaterialEditingLibrary
EAL = unreal.EditorAssetLibrary
KEEL = "/Game/Shieldbreak/Art/Keel/"
KIT = "/Game/Shieldbreak/Art/MapKit/"
lines = []

# Keep in step with SURFACES in create_keel_surfaces.py.
HULL = {
    "MI_SB_KeelMauve": ((.082, .085, .099), {"Metallic": .72, "RoughnessMin": .27, "RoughnessMax": .52, "DetailContrast": .7}),
    "MI_SB_KeelMauveDark": ((.020, .021, .026), {"Metallic": .60, "RoughnessMin": .36, "RoughnessMax": .66, "DetailContrast": .8}),
}
# Keep in step with build_window_glass in create_keel_deep_space.py.
GLASS = {"FacingOpacity": .02, "EdgeOpacity": .10, "EdgeTintStrength": .03, "Roughness": .10, "Specular": .02}


def apply(path, vectors, scalars):
    mi = unreal.load_asset(path)
    if not isinstance(mi, unreal.MaterialInstanceConstant):
        lines.append("missing " + path)
        return
    for name, rgb in vectors.items():
        MEL.set_material_instance_vector_parameter_value(mi, name, unreal.LinearColor(rgb[0], rgb[1], rgb[2], 1))
    for name, value in scalars.items():
        MEL.set_material_instance_scalar_parameter_value(mi, name, value)
    MEL.update_material_instance(mi)
    EAL.save_loaded_asset(mi)
    lines.append("set " + path)


with open(os.path.join(PROJECT, "Art", "Export", "palette.json")) as f:
    palette = json.load(f)
for key, (rgb, metallic, roughness, emission) in palette.items():
    path = "/Game/Shieldbreak/Art/Materials/MI_SB_" + key
    if key.startswith("Shell") and EAL.does_asset_exist(path):
        apply(path, {"BaseColor": rgb, "EmissiveColor": rgb}, {"Metallic": metallic, "Roughness": roughness, "EmissiveStrength": emission})
for name, (tint, scalars) in HULL.items():
    apply(KEEL + name, {"BaseColor": tint}, scalars)
apply(KEEL + "MI_SB_KeelWindowGlass", {}, GLASS)
# The last rose accents (vault wedges, older kit pieces) join the purple armour.
apply("/Game/Shieldbreak/Art/Materials/MI_SB_AlienRose", {"BaseColor": palette["ShellPlate"][0]}, {"Metallic": .85, "Roughness": .34})

for path in EAL.list_assets(KIT, recursive=False):
    name = path.split("/")[-1].split(".")[0]
    if not (name.startswith("SM_SB_Kit_AlienPlinth_") or name in ("SM_SB_Kit_AlienPod", "SM_SB_Kit_AlienColumn_400x500x1150")):
        continue
    mesh = unreal.load_asset(path)
    settings = mesh.get_editor_property("nanite_settings")
    if not settings.enabled:
        settings.enabled = True
        mesh.set_editor_property("nanite_settings", settings)
        EAL.save_loaded_asset(mesh)
        lines.append("nanite on " + name)
missing = [line for line in lines if line.startswith("missing")]
lines.append("RESULT " + ("FAILED" if missing else "OK"))
with open(os.path.join(PROJECT, "Saved", "Logs", "KeelPalette.txt"), "w") as f:
    f.write("\n".join(lines) + "\n")
