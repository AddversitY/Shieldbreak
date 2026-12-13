"""Runs one Tools/import_map_art.py source file, byte for byte, against a simulated `unreal` module (t_b70fc69c).

Usage: python3 -I -B import_child.py SOURCE PROJECT SCENARIO_JSON
Extends docs/playtests/map-save/import_child.py with thrown saves and report I/O refusal:
- scenario["throw"]: that asset's save raises Fault (an OSError subclass, like QA #49's injection).
- scenario["refuse"]: that asset's save returns False.  scenario["missing"]: palette instances that don't exist yet.
- scenario["usage_missing"]: masters without instanced-static-mesh usage (default: M_SB_Surface only, as map-save).
- scenario["report_fail_from"]: the Nth and later writes of Saved/Logs/MapArtImport.txt raise PermissionError.
Only the UE boundary and the report `open` are simulated; the importer runs unmodified. The process exits the way
the script does. Writes PROJECT/state.json: calls (map-save format), events (every mutation and report write in
order), palette cache, repeat-palette saves, the exception, whether it is the injected object, its traceback frames
and chaining.
"""
import builtins
import json
import re
import sys
import traceback
import types
from pathlib import Path
from types import SimpleNamespace as N

source_path, project, scenario = sys.argv[1], Path(sys.argv[2]), json.loads(sys.argv[3])
source = Path(source_path).read_bytes()
prefix = "SM_SB_Kit_KeelShell"
kit = project / "Art/Export/MapKit"
REPORT = "MapArtImport.txt"


class Fault(OSError):
    pass


injected = []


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
        self.name = row.split(":")[0]

    def get_editor_property(self, key):
        assert key == "static_materials"
        return self.slots

    def set_material(self, index, mi):
        events.append(["set_material", self.name, index])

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
events = []
report_writes = [0]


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
        events.append(["save", name])
        if name == scenario.get("throw"):
            injected.append(Fault("boundary save exception " + name))
            raise injected[-1]
        return name != scenario.get("refuse")
    return go


def mut(kind):
    def go(*args):
        events.append([kind] + [a if isinstance(a, (str, int, float)) else type(a).__name__ for a in args[:2]])
        return True
    return go


def guarded_open(file, mode="r", *args, **kwargs):
    if str(file).endswith(REPORT) and any(c in mode for c in "wax+"):
        report_writes[0] += 1
        n = report_writes[0]
        if scenario.get("report_fail_from") and n >= scenario["report_fail_from"]:
            events.append(["report", n, "refused"])
            raise PermissionError(13, "simulated read-only report", str(file))
        events.append(["report", n, "ok"])
    return builtins.open(file, mode, *args, **kwargs)


def create(name, package, cls, factory):
    calls.append(["create", name])
    events.append(["create", name])
    return package + "/" + name


def import_tasks(tasks):
    for t in tasks:
        events.append(["import", t.destination_name])


u = types.ModuleType("unreal")
sys.modules["unreal"] = u
missing = set(scenario.get("missing", []))
usage_missing = set(scenario.get("usage_missing", ["M_SB_Surface"]))
u.Paths = N(convert_relative_path_to_full=str, project_dir=lambda: str(project))
u.AssetToolsHelpers = N(get_asset_tools=lambda: N(import_asset_tasks=import_tasks, create_asset=create))
u.MaterialEditingLibrary = N(
    has_material_usage=lambda obj, usage: obj.rsplit("/", 1)[-1] not in usage_missing,
    set_base_material_usage=mut("set_usage"), recompile_material=mut("recompile"),
    set_material_instance_parent=mut("set_parent"), set_material_instance_vector_parameter_value=mut("set_vector"),
    set_material_instance_scalar_parameter_value=mut("set_scalar"))
u.EditorAssetLibrary = N(
    does_asset_exist=lambda path: path.rsplit("/", 1)[-1] not in missing,
    save_asset=save("save_asset"), save_loaded_asset=save("save_loaded_asset"),
    delete_asset=lambda path: (calls.append(["delete", path.rsplit("/", 1)[-1]]),
                               events.append(["delete", path.rsplit("/", 1)[-1]]), True)[2])
u.SystemLibrary = N(execute_console_command=mut("console"),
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

env = {"__name__": "__main__", "open": guarded_open}
error = None
info = {}
try:
    exec(compile(source, "Tools/import_map_art.py", "exec"), env)
except BaseException as e:
    error = "%s: %s" % (type(e).__name__, e)
    info = dict(is_injected=bool(injected) and e is injected[-1], context=repr(e.__context__),
                cause=repr(e.__cause__), frames=[[f.filename, f.name] for f in traceback.extract_tb(e.__traceback__)])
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
        dict(calls=calls, events=events, cached=cached, repeat_screen_saves=repeat, error=error, **info),
        sort_keys=True))
