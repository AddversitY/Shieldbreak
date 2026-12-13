"""Offline red/green controls for the two Python stages of Tools/ImportKeelShell.bat (t_6216d6fa).

Usage (from the repo root, WSL, no Unreal):
    timeout -k 2 120s nice -n 19 python3 -I -B docs/playtests/map-save/run.py OUTDIR [BASE_SHA]
OUTDIR must not exist. BASE defaults to c91559ef1c7d29367ad0064d3cd1bf9396abd9c8; its two scripts come from
`git show BASE:path`, the candidate scripts from the working tree. Every scenario runs each script, unmodified, in
its own child process (import_child.py / nanite_child.py simulate only the `unreal` module). The driver judges true
exit codes, stderr, the report file on disk and (Nanite stage) a JSON package store it reopens after the child exits.
Writes OUTDIR/runs/<case>/{stdout,stderr,report,state.json,store.json}, OUTDIR/summary.log and OUTDIR/SHA256SUMS.
Exits 0 only if every check passes. A model: not a native commandlet, editor reload or render.
"""
import hashlib
import tempfile
import json
import subprocess
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
REPO = HERE.parents[2]
OUT = Path(sys.argv[1]).resolve()
BASE = sys.argv[2] if len(sys.argv) > 2 else "c91559ef1c7d29367ad0064d3cd1bf9396abd9c8"
IMPORT, NANITE = "Tools/import_map_art.py", "Tools/enable_keel_shell_nanite.py"
KIT = "Art/Export/MapKit/"
PREFIX = "SM_SB_Kit_KeelShell_"
STALE_IMPORT = "STALE report from an earlier run\nRESULT OK, 25 meshes\n"
STALE_NANITE = "STALE report from an earlier run\nRESULT 25 meshes\n"
OUT.mkdir(parents=True)
PROJ = Path(tempfile.mkdtemp(prefix="map_save_projects_"))  # scratch projects stay out of OUTDIR
summary = open(OUT / "summary.log", "w")
failures = []


def say(text=""):
    print(text)
    summary.write(text.rstrip() + "\n")


def git(*args):
    return subprocess.check_output(["git", "-C", str(REPO), *args], timeout=20)


def sha(data):
    return hashlib.sha256(data).hexdigest()


def check(case, ok, what):
    say("  %s %s" % ("PASS" if ok else "FAIL", what))
    if not ok:
        failures.append("%s: %s" % (case, what))


sources = {}
for side in ("base", "cand"):
    for rel in (IMPORT, NANITE):
        data = git("show", BASE + ":" + rel) if side == "base" else (REPO / rel).read_bytes()
        path = OUT / "src" / side / Path(rel).name
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_bytes(data)
        sources[side, rel] = path
        say("source %s %s sha256 %s" % (side, rel, sha(data)))
say("base commit " + BASE + "; candidate = working tree of " + git("rev-parse", "HEAD").decode().strip())
tree = git("ls-tree", "-r", "--name-only", BASE, KIT).decode().splitlines()
fbxs = [p for p in tree if Path(p).name.startswith(PREFIX) and p.endswith(".fbx")]
names = sorted(Path(p).stem for p in fbxs)
assert len(names) == 25, len(names)
reports = [p for p in tree if p.endswith("_report.txt")]


def run(case, argv, project):
    d = OUT / "runs" / case
    d.mkdir(parents=True)
    proc = subprocess.run([sys.executable, "-I", "-B", *argv], capture_output=True, timeout=60)
    (d / "stdout").write_bytes(proc.stdout)
    (d / "stderr").write_bytes(proc.stderr)
    state = json.loads((project / "state.json").read_text())
    (d / "state.json").write_text(json.dumps(state, indent=1, sort_keys=True) + "\n")
    err = proc.stderr.decode().strip().splitlines()
    return dict(exit=proc.returncode, err=err[-1] if err else "", state=state, dir=d)


# ---------------------------------------------------------------- stage 1: import_map_art.py
def import_case(case, side, scenario):
    project = PROJ / case
    for rel in reports + ["Art/Export/palette.json"]:
        (project / rel).parent.mkdir(parents=True, exist_ok=True)
        (project / rel).write_bytes(git("show", BASE + ":" + rel))
    for rel in fbxs:
        (project / rel).touch()  # placeholder names only; sizes and slots come from the reports
    log = project / "Saved/Logs/MapArtImport.txt"
    log.parent.mkdir(parents=True)
    log.write_text(STALE_IMPORT)
    r = run(case, [str(HERE / "import_child.py"), str(sources[side, IMPORT]), str(project), json.dumps(scenario)],
            project)
    r["report"] = log.read_bytes()
    (r["dir"] / "report").write_bytes(r["report"])
    r["text"] = r["report"].decode()
    say("%s: exit %d, saves %d, report sha256 %s, last report line %r, stderr %r" % (
        case, r["exit"], sum(c[0].startswith("save") for c in r["state"]["calls"]), sha(r["report"]),
        r["text"].splitlines()[-1], r["err"]))
    return r


SCREEN = "/Game/Shieldbreak/Art/Materials/MI_SB_ShellScreen"
CONSOLE = "/Game/Shieldbreak/Art/MapKit/SM_SB_Kit_KeelShell_BridgeConsole"
SURFACE = "/Game/Shieldbreak/Art/Materials/M_SB_Surface"
say("\n== Stage 1: Tools/import_map_art.py (narrow Keel shell import), stale report seeded in every case ==")
ok = {s: import_case("import_success_" + s, s, {}) for s in ("base", "cand")}
c = "import_success"
check(c, ok["base"]["exit"] == ok["cand"]["exit"] == 0, "both exit 0")
check(c, ok["cand"]["report"] == ok["base"]["report"], "candidate report byte-identical to base")
check(c, ok["cand"]["text"].endswith("RESULT OK, 25 meshes\n") and "updated " + SCREEN + "\n" in ok["cand"]["text"],
      "RESULT OK, 25 meshes and 'updated MI_SB_ShellScreen'")
check(c, ok["cand"]["state"]["calls"] == ok["base"]["state"]["calls"] and len(ok["cand"]["state"]["calls"]) == 35,
      "same 35 save calls in the same order")
check(c, "ShellScreen" in ok["cand"]["state"]["cached"] and ok["cand"]["state"]["repeat_screen_saves"] == 0,
      "ShellScreen cached on success; repeat palette request saves 0 more")
success_lines = ok["cand"]["text"].splitlines()

for label, target, path in (("screen", "MI_SB_ShellScreen", SCREEN), ("console", PREFIX + "BridgeConsole", CONSOLE),
                            ("surface", "M_SB_Surface", SURFACE)):
    c = "import_refuse_" + label
    r = {s: import_case(c + "_" + s, s, {"refuse": target}) for s in ("base", "cand")}
    b, k = r["base"], r["cand"]
    check(c, b["exit"] == 0 and b["text"].endswith("RESULT OK, 25 meshes\n"), "RED base: exit 0 with RESULT OK")
    check(c, k["exit"] == 1 and k["err"] == "RuntimeError: Could not save " + path, "candidate exit 1 naming " + path)
    lines = k["text"].splitlines()
    check(c, lines[-1] == "RESULT FAILED: could not save " + path and "RESULT OK" not in k["text"]
          and k["text"] != STALE_IMPORT, "report rewritten: last line names the refused asset, no RESULT OK")
    check(c, lines[:-1] == success_lines[:len(lines) - 1], "lines before the refusal equal the success report prefix")
    check(c, k["state"]["calls"][-1][1] == target and target in [n for _, n in b["state"]["calls"]],
          "no save attempted after the refused one")
    check(c, not any(l.startswith(target + ":") or l.endswith("/" + target) for l in lines[:-1]),
          "no tris row, created or updated line for the refused asset")
    check(c, target != "MI_SB_ShellScreen" or "ShellScreen" not in k["state"]["cached"],
          "refused palette instance not cached")

c = "import_created"
r = {s: import_case(c + "_" + s, s, {"missing": ["MI_SB_ShellScreen"]}) for s in ("base", "cand")}
check(c, r["base"]["exit"] == r["cand"]["exit"] == 0 and r["cand"]["report"] == r["base"]["report"]
      and "created " + SCREEN + "\n" in r["cand"]["text"], "created palette: exit 0, 'created' line, identical to base")
check(c, r["cand"]["state"]["calls"] == r["base"]["state"]["calls"] and "ShellScreen" in r["cand"]["state"]["cached"],
      "same create/save calls; cached")
c = "import_created_refused"
r = {s: import_case(c + "_" + s, s, {"missing": ["MI_SB_ShellScreen"], "refuse": "MI_SB_ShellScreen"})
     for s in ("base", "cand")}
check(c, r["base"]["exit"] == 0 and "created " + SCREEN + "\n" in r["base"]["text"], "RED base: logs 'created' anyway")
check(c, r["cand"]["exit"] == 1 and "created " + SCREEN not in r["cand"]["text"]
      and r["cand"]["text"].splitlines()[-1] == "RESULT FAILED: could not save " + SCREEN
      and "ShellScreen" not in r["cand"]["state"]["cached"], "candidate: exit 1, no 'created', not cached")

for c, scenario in (("import_exception", {"raise": PREFIX + "BridgeConsole"}),
                    ("import_size_mismatch", {"bad_size": PREFIX + "BridgeConsole"}),
                    ("import_slot_change", {"slot_change": PREFIX + "BridgeConsole"}),
                    ("import_bad_prefix", {"command_line": "-SBMapArtPrefix=Bad-Prefix"}),
                    ("import_no_match", {"command_line": "-SBMapArtPrefix=SM_SB_Nope"})):
    r = {s: import_case(c + "_" + s, s, scenario) for s in ("base", "cand")}
    same = all(r["base"][k] == r["cand"][k] for k in ("exit", "err", "report")) and \
        r["base"]["state"]["calls"] == r["cand"]["state"]["calls"]
    check(c, same, "unchanged vs base (exit %d, stderr, report bytes, calls)" % r["cand"]["exit"])
    if c == "import_exception":
        check(c, r["cand"]["exit"] == 1 and r["cand"]["err"].startswith("RuntimeError: injected save exception"),
              "save exception propagates unchanged")
        say("  NOTE unchanged residual: an exception (not a False return) still leaves the earlier report in place: "
            "report == stale seed: %s" % (r["cand"]["text"] == STALE_IMPORT))
    if c == "import_slot_change":
        check(c, ["delete", PREFIX + "BridgeConsole"] in r["cand"]["state"]["calls"] and r["cand"]["exit"] == 0,
              "slot change still deletes and reimports fresh")
    if c == "import_size_mismatch":
        check(c, r["cand"]["exit"] == 1 and "RESULT FAILED: " + PREFIX + "BridgeConsole: size" in r["cand"]["text"],
              "size validation still fails the run")


# ---------------------------------------------------------------- stage 2: enable_keel_shell_nanite.py
def initial_store(enabled_names):
    assets = {}
    for i, n in enumerate(names):
        assets[n] = {"class": "StaticMesh", "nanite_settings": {
            "enabled": n in enabled_names, "keep_percent_triangles": 0.5 + i / 100.0,
            "fallback_relative_error": 1.0 + i, "position_precision": -i}}
    assets["SM_SB_Kit_Pillar"] = {"class": "StaticMesh", "nanite_settings": {
        "enabled": False, "keep_percent_triangles": 1.0, "fallback_relative_error": 1.0, "position_precision": 0}}
    assets["SM_SB_Kit_KeelShell_Notes"] = {"class": "DataAsset", "nanite_settings": {"enabled": False}}
    return {"assets": assets, "writes": 0}


def nanite_case(case, side, scenario, store=None, project=None):
    project = project or PROJ / case
    project.mkdir(parents=True, exist_ok=True)
    store_path = project / "store.json"
    if store is not None:
        store_path.write_text(json.dumps(store, indent=1, sort_keys=True) + "\n")
    log = project / "Saved/Logs/KeelShellNanite.txt"
    log.parent.mkdir(parents=True, exist_ok=True)
    log.write_text(STALE_NANITE)
    before = store_path.read_bytes()
    r = run(case, [str(HERE / "nanite_child.py"), str(sources[side, NANITE]), str(project), str(store_path),
                   json.dumps(scenario)], project)
    after = store_path.read_bytes()  # reopened here, after the child process has exited
    (r["dir"] / "store.json").write_bytes(after)
    r["report"] = log.read_bytes()
    (r["dir"] / "report").write_bytes(r["report"])
    r["text"] = r["report"].decode()
    r["before"], r["after"], r["store"], r["project"] = before, after, json.loads(after), project
    r["persisted"] = sum(r["store"]["assets"][n]["nanite_settings"]["enabled"] for n in names)
    calls = r["state"]["calls"]
    say("%s: exit %d, save calls %d (written %d, skipped-clean %d), disk enabled %d/25, store writes %d, "
        "report sha256 %s, last %r, stderr %r" % (
            case, r["exit"], len(calls), sum(c[-1] == "written" for c in calls),
            sum(c[-1] == "skipped-clean" for c in calls), r["persisted"], r["store"]["writes"], sha(r["report"]),
            r["text"].splitlines()[-1], r["err"]))
    return r


def preserved(c, r, initial):
    """Unrelated fields, non-shell assets and the inventory are unchanged on disk; only shell 'enabled' may flip."""
    want = json.loads(json.dumps(initial))
    for n in names:
        want["assets"][n]["nanite_settings"]["enabled"] = r["store"]["assets"][n]["nanite_settings"]["enabled"]
    check(c, r["store"]["assets"] == want["assets"], "store: unrelated settings, non-shell assets, inventory preserved")


EXPECT_ON = "\n".join(n + ": nanite on" for n in names) + "\nRESULT 25 meshes\n"
EXPECT_ALREADY = "\n".join(n + ": nanite already on" for n in names) + "\nRESULT 25 meshes\n"
say("\n== Stage 2: Tools/enable_keel_shell_nanite.py, persistent JSON store reopened by the driver ==")
fresh = initial_store(set())
for mode in ("detached", "alias", "clean"):
    c = "nanite_" + mode
    r = {s: nanite_case(c + "_" + s, s, {"mode": mode}, fresh) for s in ("base", "cand")}
    b, k = r["base"], r["cand"]
    check(c, b["exit"] == k["exit"] == 0 and b["text"] == k["text"] == EXPECT_ON, "both exit 0, report '25 nanite on'")
    if mode == "detached":
        check(c, b["persisted"] == 25, "control: base persists 25 when the setter dirties the package")
    else:
        check(c, b["persisted"] == 0, "RED base: 25 'nanite on' but 0 persisted (dirty-only save skipped clean)")
    check(c, k["persisted"] == 25 and k["store"]["writes"] == 25, "candidate: 25 enabled on disk, 25 writes")
    check(c, all(call[1] is False and call[-1] == "written" for call in k["state"]["calls"]),
          "candidate saves with only_if_is_dirty=False")
    preserved(c, k, fresh)
    if mode == "alias":
        c2 = "nanite_second_run"
        s2 = nanite_case(c2 + "_cand", "cand", {"mode": "alias"}, None, k["project"])
        check(c2, s2["exit"] == 0 and s2["text"] == EXPECT_ALREADY and s2["state"]["calls"] == []
              and s2["after"] == s2["before"], "second run on the saved store: all already on, no save, store bytes same")

for mode in ("alias", "detached"):
    for where, idx in (("first", 0), ("late", 24)):
        c = "nanite_refuse_%s_%s" % (where, mode)
        target = names[idx]
        r = {s: nanite_case(c + "_" + s, s, {"mode": mode, "refuse": target}, fresh) for s in ("base", "cand")}
        b, k = r["base"], r["cand"]
        check(c, b["exit"] == 0 and b["text"] == EXPECT_ON, "RED base: exit 0, report claims 25 nanite on")
        check(c, k["exit"] == 1 and k["err"] == "RuntimeError: KeelShellNanite: %s could not save "
              "/Game/Shieldbreak/Art/MapKit/%s.%s" % (target, target, target), "candidate exit 1 naming " + target)
        lines = k["text"].splitlines()
        check(c, lines[-1].startswith("RESULT FAILED: " + target + " could not save") and "RESULT 25" not in k["text"]
              and lines[:-1] == EXPECT_ON.splitlines()[:idx], "report: only earlier meshes 'on', then FAILED naming it")
        check(c, len(k["state"]["calls"]) == idx + 1 and k["persisted"] == idx,
              "stopped at the refusal; %d enabled on disk" % idx)
        preserved(c, k, fresh)

c = "nanite_exception"
r = {s: nanite_case(c + "_" + s, s, {"mode": "detached", "raise": names[2]}, fresh) for s in ("base", "cand")}
check(c, r["base"]["exit"] == r["cand"]["exit"] == 1 and r["base"]["err"] == r["cand"]["err"]
      == "RuntimeError: injected save exception " + names[2], "save exception propagates unchanged")
check(c, r["base"]["after"] == r["cand"]["after"] and r["cand"]["persisted"] == 2, "same store as base (2 written)")
say("  NOTE unchanged residual: an exception (not a False return) still leaves the earlier report: %s"
    % (r["cand"]["text"] == STALE_NANITE))

c = "nanite_setter_ignored"
r = {s: nanite_case(c + "_" + s, s, {"mode": "ignored"}, fresh) for s in ("base", "cand")}
check(c, r["base"]["exit"] == 0 and r["base"]["persisted"] == 0 and r["base"]["text"] == EXPECT_ON,
      "RED base: claims 25 on, 0 persisted")
check(c, r["cand"]["exit"] == 1 and r["cand"]["err"] == "RuntimeError: KeelShellNanite: %s nanite setting did not "
      "apply" % names[0] and r["cand"]["state"]["calls"] == [] and r["cand"]["after"] == r["cand"]["before"],
      "candidate exit 1 naming the first mesh, nothing saved")

c = "nanite_enabled"
on = initial_store(set(names))
r = {s: nanite_case(c + "_" + s, s, {"mode": "alias"}, on) for s in ("base", "cand")}
check(c, all(x["exit"] == 0 and x["text"] == EXPECT_ALREADY and x["state"]["calls"] == [] and x["after"] == x["before"]
             for x in r.values()), "already on: both exit 0, no save, store bytes unchanged")

c = "nanite_mixed"
some = set(names[::5])
mixed = initial_store(some)
r = {s: nanite_case(c + "_" + s, s, {"mode": "alias"}, mixed) for s in ("base", "cand")}
want = "\n".join(n + (": nanite already on" if n in some else ": nanite on") for n in names) + "\nRESULT 25 meshes\n"
check(c, r["base"]["text"] == r["cand"]["text"] == want and r["cand"]["exit"] == 0, "same mixed report as base")
check(c, r["base"]["persisted"] == len(some) and r["cand"]["persisted"] == 25
      and len(r["cand"]["state"]["calls"]) == 25 - len(some), "candidate writes only the %d off meshes" % (25 - len(some)))
preserved(c, r["cand"], mixed)

say("\nRESULT %s: %d failed checks" % ("PASS" if not failures else "FAIL", len(failures)))
for f in failures:
    say("  " + f)
summary.close()
with open(OUT / "SHA256SUMS", "w") as f:
    for p in sorted(x for x in OUT.rglob("*") if x.is_file() and x.name != "SHA256SUMS"):
        f.write("%s  %s\n" % (sha(p.read_bytes()), p.relative_to(OUT).as_posix()))
sys.exit(1 if failures else 0)
