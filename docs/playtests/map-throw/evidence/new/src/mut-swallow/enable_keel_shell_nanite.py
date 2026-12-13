"""Turns Nanite on for the Keel shell kit meshes (/Game/Shieldbreak/Art/MapKit/SM_SB_Kit_KeelShell_*), headless.

The kit's moulded edges come from real geometry (bevel + subdivision), 4k-44k triangles a piece, so it is built for
Nanite rather than LODs. Writes the result to Saved/Logs/KeelShellNanite.txt. Run from Tools/ImportKeelShell.bat.
"""
import os

import unreal

DEST = "/Game/Shieldbreak/Art/MapKit"
eal = unreal.EditorAssetLibrary
lines = []
out = os.path.join(unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_dir()), "Saved", "Logs", "KeelShellNanite.txt")


def write_report(text=None):
    with open(out, "w") as f:
        f.write("\n".join(lines) + "\n" if text is None else text)


def fail(name, why):
    # Written over any earlier report so an old success can't read as this run's; later meshes are not touched.
    lines.append("RESULT FAILED: %s %s" % (name, why))
    write_report()
    raise RuntimeError("KeelShellNanite: %s %s" % (name, why))


# Replace any earlier report before changing anything, so an old success can't outlive a run that stops early.
# If it can't be replaced, this raises and no mesh is changed or saved.
write_report("RESULT FAILED: Nanite pass started but did not finish\n")
for path in eal.list_assets(DEST, recursive=False):
    name = path.split("/")[-1].split(".")[0]
    if not name.startswith("SM_SB_Kit_KeelShell_"):
        continue
    mesh = unreal.load_asset(path)
    if not isinstance(mesh, unreal.StaticMesh):
        continue
    settings = mesh.get_editor_property("nanite_settings")
    if not settings.enabled:
        settings.enabled = True
        mesh.set_editor_property("nanite_settings", settings)
        if not mesh.get_editor_property("nanite_settings").enabled:
            fail(name, "nanite setting did not apply")
        # Save unconditionally: if the setter left the package clean (e.g. the struct was already changed in place),
        # the default dirty-only save skips the write and still returns True ("All files are already saved").
        try:
            ok = eal.save_loaded_asset(mesh, only_if_is_dirty=False)
        except BaseException as error:
            # Name the mesh in the report, then re-raise the save's own exception and traceback (even if the report
            # can't be written: it was already replaced above).
            try:
                lines.append("RESULT FAILED: %s saving %s raised %s: %s" % (name, path, type(error).__name__, error))
                write_report()
            except Exception:
                pass
            ok = True
        if not ok:
            fail(name, "could not save " + path)
        lines.append(name + ": nanite on")
    else:
        lines.append(name + ": nanite already on")
lines.append("RESULT %d meshes" % len(lines))
write_report()
