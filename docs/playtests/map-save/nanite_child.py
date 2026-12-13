"""Runs one Tools/enable_keel_shell_nanite.py source file, byte for byte, against a simulated `unreal` module whose
packages live in a persistent JSON store on disk (STORE), not in this process.

Usage: python3 -I -B nanite_child.py SOURCE PROJECT STORE SCENARIO_JSON
- load_asset builds a fresh in-memory mesh from the store; a save rewrites that mesh's whole settings record into
  the store file. The driver reopens STORE itself after this process has exited.
- scenario["mode"]:
    "detached": get_editor_property returns a copy; set_editor_property dirties the package if the value changed.
    "alias":    get_editor_property returns the live struct (a hypothesis about the Python bridge, not proven), so
                the in-place edit makes the setter see the same value and leave the package clean.
    "clean":    the setter applies the value but never dirties the package.
    "ignored":  the setter does nothing (value never applied).
- save_loaded_asset(asset, only_if_is_dirty=True) models FileHelpers' dirty-only filter: a clean package is skipped
  and True is returned without writing ("All files are already saved.").
- scenario["refuse"] makes that mesh's save return False; scenario["raise"] makes it raise.
Writes PROJECT/state.json with the save calls (name, only_if_is_dirty, outcome) and the exception text.
"""
import copy
import json
import sys
import types
from pathlib import Path
from types import SimpleNamespace as N

source_path, project, store_path, scenario = sys.argv[1], Path(sys.argv[2]), Path(sys.argv[3]), json.loads(sys.argv[4])
source = Path(source_path).read_bytes()
mode = scenario["mode"]
DEST = "/Game/Shieldbreak/Art/MapKit"
calls = []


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
    if asset.name == scenario.get("raise"):
        call.append("raised")
        raise RuntimeError("injected save exception " + asset.name)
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
try:
    exec(compile(source, "Tools/enable_keel_shell_nanite.py", "exec"), {"__name__": "__main__"})
except BaseException as e:
    error = "%s: %s" % (type(e).__name__, e)
    raise
finally:
    (project / "state.json").write_text(json.dumps(dict(calls=calls, error=error), sort_keys=True))
