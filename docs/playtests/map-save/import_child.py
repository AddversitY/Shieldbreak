"""Runs one Tools/import_map_art.py source file, byte for byte, against a simulated `unreal` module.

Usage: python3 -I -B import_child.py SOURCE PROJECT SCENARIO_JSON
Only the UE boundary is simulated (saves, loads, imports); the importer's own Python runs unmodified, including its
report and palette cache. Mesh triangles, bounds and slots come from the checked-in Blender reports in PROJECT.
The process exits the way the script does (a raised exception gives Python's own exit 1 and traceback).
Writes PROJECT/state.json: save/delete calls, palette cache, repeat-palette save count, exception text.
"""
import json
import re
import sys
import types
from pathlib import Path
from types import SimpleNamespace as N

source_path, project, scenario = sys.argv[1], Path(sys.argv[2]), json.loads(sys.argv[3])
source = Path(source_path).read_bytes()
prefix = "SM_SB_Kit_KeelShell"
kit = project / "Art/Export/MapKit"


class Mesh:
    def __init__(self, row, slots=None):
        self.tris = int(re.search(r"(\d+) tris", row)[1])
        names = slots or [s.strip() for s in row.split("slots ")[1].split(",")]
        self.slots = [N(material_slot_name=s) for s in names]
        xyz = [tuple(map(float, t)) for t in re.findall(r"[XYZ] (-?[\d.]+)\.\.(-?[\d.]+)", row)]
        lo, hi = [t[0] for t in xyz], [t[1] for t in xyz]
        if scenario.get("bad_size") and row.startswith(scenario["bad_size"] + ":"):
            hi = [hi[0] + 50.0, hi[1], hi[2]]
        self.bounds = N(min=N(**dict(zip("xyz", lo))), max=N(**dict(zip("xyz", hi))))
        self.set = []

    def get_editor_property(self, key):
        assert key == "static_materials"
        return self.slots

    def set_material(self, index, mi):
        self.set.append((index, mi))

    def get_bounding_box(self):
        return self.bounds

    def get_num_triangles(self, lod):
        return self.tris


rows = {}
for report in sorted(kit.glob("*_report.txt")):
    for row in report.read_text().splitlines():
        if row.startswith(prefix):
            rows[row.split(":")[0]] = row
loads = {}
calls = []
cache_probe = {}


def load(path):
    name = path.rsplit("/", 1)[-1]
    if name not in rows:
        return path
    loads[name] = loads.get(name, 0) + 1
    if scenario.get("slot_change") == name and loads[name] == 1:
        return Mesh(rows[name], ["M_Old_Slot"])
    return Mesh(rows[name])


def save(kind):
    def go(target):
        path = target if isinstance(target, str) else str(target)
        name = path.rsplit("/", 1)[-1]
        calls.append([kind, name])
        if name == scenario.get("raise"):
            raise RuntimeError("injected save exception " + name)
        return name != scenario.get("refuse")
    return go


def yes(*args):
    return True


u = types.ModuleType("unreal")
sys.modules["unreal"] = u
missing = set(scenario.get("missing", []))
u.Paths = N(convert_relative_path_to_full=str, project_dir=lambda: str(project))
u.AssetToolsHelpers = N(get_asset_tools=lambda: N(
    import_asset_tasks=lambda tasks: None,
    create_asset=lambda name, package, cls, factory: (calls.append(["create", name]), package + "/" + name)[1]))
u.MaterialEditingLibrary = N(
    has_material_usage=lambda obj, usage: not obj.endswith("/M_SB_Surface"),
    set_base_material_usage=yes, recompile_material=yes, set_material_instance_parent=yes,
    set_material_instance_vector_parameter_value=yes, set_material_instance_scalar_parameter_value=yes)
u.EditorAssetLibrary = N(
    does_asset_exist=lambda path: path.rsplit("/", 1)[-1] not in missing,
    save_asset=save("save_asset"), save_loaded_asset=save("save_loaded_asset"),
    delete_asset=lambda path: (calls.append(["delete", path.rsplit("/", 1)[-1]]), True)[1])
u.SystemLibrary = N(execute_console_command=yes,
                    get_command_line=lambda: scenario.get("command_line", "-SBMapArtPrefix=" + prefix))
u.MaterialUsage = N(MATUSAGE_INSTANCED_STATIC_MESHES=1)
u.FBXImportType = N(FBXIT_STATIC_MESH=1)
u.FBXNormalImportMethod = N(FBXNIM_COMPUTE_NORMALS=1)
u.AssetImportTask = N
u.FbxImportUI = lambda: N(static_mesh_import_data=N())
u.StaticMesh = Mesh
u.MaterialInstanceConstant = object
u.MaterialInstanceConstantFactoryNew = lambda: None
u.load_asset = load
u.log = lambda text: None
u.LinearColor = lambda *c: c

env = {"__name__": "__main__"}
error = None
try:
    exec(compile(source, "Tools/import_map_art.py", "exec"), env)
except BaseException as e:
    error = "%s: %s" % (type(e).__name__, e)
    raise
finally:
    cached = sorted(env.get("_REFRESHED_PALETTE", []))
    repeat = None
    if error is None and "palette_instance" in env:
        # Cache-on-success control: a second request for a refreshed Shell colour must not save again.
        before = len(calls)
        palette = json.loads((project / "Art/Export/palette.json").read_bytes())
        env["palette_instance"]("M_ShellScreen", palette, "master")
        repeat = len(calls) - before
    (project / "state.json").write_text(json.dumps(
        dict(calls=calls, cached=cached, repeat_screen_saves=repeat, error=error), sort_keys=True))
