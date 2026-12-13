"""Runs one Tools/enable_keel_shell_nanite.py source file, byte for byte, against a simulated `unreal` module whose
packages live in a persistent JSON store on disk (STORE), not in this process (t_b70fc69c).

Usage: python3 -I -B nanite_child.py SOURCE PROJECT STORE SCENARIO_JSON
Extends docs/playtests/map-save/nanite_child.py (same store, same "detached"/"alias"/"clean"/"ignored" modes and the
same dirty-only save model) with:
- scenario["throw"]: that mesh's save raises Fault (an OSError subclass, like QA #49's injection), before writing.
- scenario["refuse"]: that mesh's save returns False.
- scenario["report_fail_from"]: the Nth and later writes of Saved/Logs/KeelShellNanite.txt raise PermissionError.
Writes PROJECT/state.json: save calls (name, only_if_is_dirty, outcome), events (setter/save/report writes in order),
the exception, whether it is the injected object, its traceback frames and chaining.
"""
import builtins
import copy
import json
import sys
import traceback
import types
from pathlib import Path
from types import SimpleNamespace as N

source_path, project, store_path, scenario = sys.argv[1], Path(sys.argv[2]), Path(sys.argv[3]), json.loads(sys.argv[4])
source = Path(source_path).read_bytes()
mode = scenario["mode"]
DEST = "/Game/Shieldbreak/Art/MapKit"
REPORT = "KeelShellNanite.txt"
calls = []
events = []
report_writes = [0]


class Fault(OSError):
    pass


injected = []


def read_store():
    return json.loads(store_path.read_text())


class StaticMesh:
    def __init__(self, name, record):
        self.name = name
        self.settings = N(**copy.deepcopy(record["nanite_settings"]))
        self.dirty = False

    def get_editor_property(self, key):
        assert key == "nanite_settings", key
        return self.settings if mode == "alias" else copy.deepcopy(self.settings)

    def set_editor_property(self, key, value):
        assert key == "nanite_settings", key
        events.append(["set", self.name])
        if mode == "ignored":
            return
        changed = vars(self.settings) != vars(value)
        self.settings = copy.deepcopy(value)
        if changed and mode != "clean":
            self.dirty = True


class Other:
    def __init__(self, name):
        self.name = name


def load_asset(path):
    name = path.split("/")[-1].split(".")[0]
    record = read_store()["assets"][name]
    return StaticMesh(name, record) if record["class"] == "StaticMesh" else Other(name)


def save_loaded_asset(asset, only_if_is_dirty=True):
    call = [asset.name, only_if_is_dirty]
    calls.append(call)
    events.append(["save", asset.name])
    if asset.name == scenario.get("throw"):
        call.append("raised")
        injected.append(Fault("boundary save exception " + asset.name))
        raise injected[-1]
    if asset.name == scenario.get("refuse"):
        call.append("refused")
        return False
    if only_if_is_dirty and not asset.dirty:
        call.append("skipped-clean")
        return True
    data = read_store()
    data["assets"][asset.name]["nanite_settings"] = copy.deepcopy(vars(asset.settings))
    data["writes"] = data.get("writes", 0) + 1
    store_path.write_text(json.dumps(data, indent=1, sort_keys=True) + "\n")
    asset.dirty = False
    call.append("written")
    return True


def guarded_open(file, mode="r", *args, **kwargs):
    if str(file).endswith(REPORT) and any(c in mode for c in "wax+"):
        report_writes[0] += 1
        n = report_writes[0]
        if scenario.get("report_fail_from") and n >= scenario["report_fail_from"]:
            events.append(["report", n, "refused"])
            raise PermissionError(13, "simulated read-only report", str(file))
        events.append(["report", n, "ok"])
    return builtins.open(file, mode, *args, **kwargs)


u = types.ModuleType("unreal")
sys.modules["unreal"] = u
u.EditorAssetLibrary = N(
    list_assets=lambda dest, recursive=True: [
        DEST + "/" + n + "." + n for n in sorted(read_store()["assets"])] if dest == DEST and not recursive else [],
    save_loaded_asset=save_loaded_asset)
u.StaticMesh = StaticMesh
u.load_asset = load_asset
u.Paths = N(project_dir=lambda: str(project), convert_relative_path_to_full=lambda p: p)

error = None
info = {}
try:
    exec(compile(source, "Tools/enable_keel_shell_nanite.py", "exec"), {"__name__": "__main__", "open": guarded_open})
except BaseException as e:
    error = "%s: %s" % (type(e).__name__, e)
    info = dict(is_injected=bool(injected) and e is injected[-1], context=repr(e.__context__),
                cause=repr(e.__cause__), frames=[[f.filename, f.name] for f in traceback.extract_tb(e.__traceback__)])
    raise
finally:
    (project / "state.json").write_text(json.dumps(dict(calls=calls, events=events, error=error, **info),
                                                   sort_keys=True))
