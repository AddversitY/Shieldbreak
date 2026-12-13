"""Offline controls for thrown saves in both Python stages of Tools/ImportKeelShell.bat (t_b70fc69c).

Usage (from the repo root, WSL, no Unreal):
    timeout -k 2 300s nice -n 19 python3 -I -B docs/playtests/map-throw/run.py OUTDIR [BASE_SHA]
OUTDIR must not exist. BASE defaults to 9dfd945de4995379e8b342e8338ab7bd3657fa90 (t_6216d6fa, QA'd in t_8dce38b3); its
two scripts come from `git show BASE:path`, the candidate scripts from the working tree, and the guard-reversal
mutants are textual edits of the candidate. Every scenario runs one script, unmodified, in its own child process
(import_child.py / nanite_child.py simulate only the `unreal` module and the report's `open`). Seeded cases start from
the real prior success reports in fixtures/ (QA #49 before-report bytes, SHA-256 pinned below).
The driver judges true exit codes, stderr, the report file on disk, the child's event log and (Nanite stage) a JSON
package store it reopens after the child exits. Writes OUTDIR/runs/<case>/..., OUTDIR/summary.log, OUTDIR/SHA256SUMS.
Exits 0 only if every check passes (RED-on-base checks pass when the base still shows the defect; each guard reversal
passes when at least one of its candidate checks fails). A model: not a native commandlet, editor reload or render.
"""
import hashlib
import json
import os
import subprocess
import sys
import tempfile
from pathlib import Path

HERE = Path(__file__).resolve().parent
REPO = HERE.parents[2]
OUT = Path(sys.argv[1]).resolve()
BASE = sys.argv[2] if len(sys.argv) > 2 else "9dfd945de4995379e8b342e8338ab7bd3657fa90"
IMPORT, NANITE = "Tools/import_map_art.py", "Tools/enable_keel_shell_nanite.py"
KIT = "Art/Export/MapKit/"
PREFIX = "SM_SB_Kit_KeelShell_"
MAT, MESH = "/Game/Shieldbreak/Art/Materials/", "/Game/Shieldbreak/Art/MapKit/"
PRIOR_IMPORT = (HERE / "fixtures/MapArtImport.prior-success.txt").read_bytes()
PRIOR_NANITE = (HERE / "fixtures/KeelShellNanite.prior-success.txt").read_bytes()
START_IMPORT = b"RESULT FAILED: import started but did not finish\n"
START_NANITE = b"RESULT FAILED: Nanite pass started but did not finish\n"
OUT.mkdir(parents=True)
PROJ = Path(tempfile.mkdtemp(prefix="map_throw_projects_"))  # scratch projects stay out of OUTDIR
summary = open(OUT / "summary.log", "w")
results = []  # (group, label, ok)


def say(text=""):
    print(text)
    summary.write(text.rstrip() + "\n")


def git(*args):
    return subprocess.check_output(["git", "-C", str(REPO), *args], timeout=20)


def sha(data):
    return hashlib.sha256(data).hexdigest() if data is not None else "absent"


def report(group, checks):
    for label, ok in checks:
        say("  %s %s" % ("PASS" if ok else "FAIL", label))
        results.append((group, label, bool(ok)))


assert sha(PRIOR_IMPORT) == "d16267c2bfff088fe1507ff745feead3de0c072b95b74b9bc1518b460d93ebd4"
assert sha(PRIOR_NANITE) == "7dad229491f889837da29f479bd77214d13cfd9c76dc645f62e4bcfa0b7ea40f"

# ------------------------------------------------------------------ sources and guard-reversal mutants
MUTANTS = {
    (IMPORT, "no-invalidate"): [('    write_report("RESULT FAILED: import started but did not finish\\n")\n', "")],
    (IMPORT, "no-named"): [('            log("RESULT FAILED: saving %s raised %s: %s" % (path, type(error).__name__, '
                            'error))\n            write_report()\n', "            pass\n")],
    (IMPORT, "swallow"): [("            pass\n        raise\n    if not ok:", "            pass\n        return\n"
                                                                            "    if not ok:")],
    (IMPORT, "secondary-escapes"): [("        except Exception:\n            pass\n        raise\n",
                                     "        finally:\n            pass\n        raise\n")],
    (IMPORT, "false-unchecked"): [("        raise\n    if not ok:\n", "        raise\n    if False:\n")],
    (NANITE, "no-invalidate"): [('write_report("RESULT FAILED: Nanite pass started but did not finish\\n")\n', "")],
    (NANITE, "no-named"): [('                lines.append("RESULT FAILED: %s saving %s raised %s: %s" % (name, path, '
                            'type(error).__name__, error))\n                write_report()\n', "                pass\n")],
    (NANITE, "swallow"): [("                pass\n            raise\n", "                pass\n            ok = True\n")],
    (NANITE, "secondary-escapes"): [("            except Exception:\n                pass\n            raise\n",
                                     "            finally:\n                pass\n            raise\n")],
    (NANITE, "false-unchecked"): [("        if not ok:\n            fail(", "        if False:\n            fail(")],
    (NANITE, "dirty-only"): [("eal.save_loaded_asset(mesh, only_if_is_dirty=False)", "eal.save_loaded_asset(mesh)")],
}
sources = {}
for rel in (IMPORT, NANITE):
    for side in ("base", "cand"):
        data = git("show", BASE + ":" + rel) if side == "base" else (REPO / rel).read_bytes()
        path = OUT / "src" / side / Path(rel).name
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_bytes(data)
        sources[side, rel] = path
        say("source %s %s sha256 %s" % (side, rel, sha(data)))
for (rel, name), edits in MUTANTS.items():
    text = sources["cand", rel].read_text()
    for a, b in edits:
        assert text.count(a) == 1, (rel, name, a)
        text = text.replace(a, b)
    path = OUT / "src" / ("mut-" + name) / Path(rel).name
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_text(text)
    sources["mut-" + name, rel] = path
say("base commit %s; candidate = working tree of %s (%s)" % (
    BASE, git("rev-parse", "HEAD").decode().strip(),
    "clean" if not git("status", "--porcelain", "--", IMPORT, NANITE) else "script edits uncommitted"))
tree = git("ls-tree", "-r", "--name-only", BASE, KIT).decode().splitlines()
fbxs = [p for p in tree if Path(p).name.startswith(PREFIX) and p.endswith(".fbx")]
names = sorted(Path(p).stem for p in fbxs)
assert len(names) == 25, len(names)
kit_reports = [p for p in tree if p.endswith("_report.txt")]
CHILD_TAIL = {IMPORT: str(HERE / "import_child.py"), NANITE: str(HERE / "nanite_child.py")}
RAISER = {IMPORT: [CHILD_TAIL[IMPORT], "go"], NANITE: [CHILD_TAIL[NANITE], "save_loaded_asset"]}


def run(rel, case, side, scenario, seed, chmod=False, store=None, project=None):
    """seed: "prior" (real prior success report), None (absent). Returns a result dict."""
    project = project or PROJ / case
    project.mkdir(parents=True, exist_ok=True)
    d = OUT / "runs" / case
    d.mkdir(parents=True)
    logname = "MapArtImport.txt" if rel == IMPORT else "KeelShellNanite.txt"
    log = project / "Saved/Logs" / logname
    argv = [sys.executable, "-I", "-B", CHILD_TAIL[rel], str(sources[side, rel]), str(project)]
    if rel == IMPORT:
        for p in kit_reports + ["Art/Export/palette.json"]:
            (project / p).parent.mkdir(parents=True, exist_ok=True)
            (project / p).write_bytes(git("show", BASE + ":" + p))
        for p in fbxs:
            (project / p).touch()
    else:
        log.parent.mkdir(parents=True, exist_ok=True)  # ImportKeelShell.bat creates Saved/Logs first
        store_path = project / "store.json"
        if store is not None:
            store_path.write_text(json.dumps(store, indent=1, sort_keys=True) + "\n")
        argv.append(str(store_path))
    argv.append(json.dumps(scenario))
    if seed == "prior":
        log.parent.mkdir(parents=True, exist_ok=True)
        log.write_bytes(PRIOR_IMPORT if rel == IMPORT else PRIOR_NANITE)
        (d / "before-report").write_bytes(log.read_bytes())
    if chmod:
        os.chmod(log, 0o444)
    writable = (not log.exists()) or os.access(log, os.W_OK)
    before = store_path.read_bytes() if rel == NANITE else None
    (d / "argv.json").write_text(json.dumps(argv[1:], indent=1) + "\n")
    proc = subprocess.run(argv, capture_output=True, timeout=60)
    if chmod:
        os.chmod(log, 0o644)
    (d / "stdout").write_bytes(proc.stdout)
    (d / "stderr").write_bytes(proc.stderr)
    (d / "exit").write_text("%d\n" % proc.returncode)
    sp = project / "state.json"
    state = json.loads(sp.read_text()) if sp.exists() else {}
    sp.unlink(missing_ok=True)
    (d / "state.json").write_text(json.dumps(state, indent=1, sort_keys=True) + "\n")
    rep = log.read_bytes() if log.exists() else None
    if rep is not None:
        (d / "report").write_bytes(rep)
    err = proc.stderr.decode().strip().splitlines()
    r = dict(exit=proc.returncode, err=err[-1] if err else "", stderr=proc.stderr.decode(), state=state,
             report=rep, text=(rep or b"").decode(), events=state.get("events", []), calls=state.get("calls", []),
             writable_before=writable, project=project)
    r["work"] = [e for e in r["events"] if e[0] != "report"]
    if rel == NANITE:
        after = store_path.read_bytes()  # reopened here, after the child process has exited
        (d / "store.json").write_bytes(after)
        r["before"], r["after"], r["store"] = before, after, json.loads(after)
        r["persisted"] = sum(r["store"]["assets"][n]["nanite_settings"]["enabled"] for n in names)
    say("%s: exit %d, work events %d, saves %d, report %s %r, stderr %r" % (
        case, r["exit"], len(r["work"]), sum(e[0] == "save" for e in r["events"]), sha(rep)[:16],
        r["text"].splitlines()[-1] if r["text"] else None, r["err"]))
    return r


def after_event(events, event):
    """Events after the last occurrence of `event`, or None if it never happened."""
    idx = [i for i, e in enumerate(events) if e == event]
    return events[idx[-1] + 1:] if idx else None


def thrown_identity(k, target, rel):
    frames = k["state"].get("frames") or [["", ""]]
    return [("candidate re-raises the injected Fault itself, unchained, frames end at the injection; stderr says so",
             k["state"].get("is_injected") is True and k["state"].get("context") == "None"
             and k["state"].get("cause") == "None" and frames[-1] == RAISER[rel]
             and any(f[0] == rel for f in frames)
             and k["err"] == "Fault: boundary save exception " + target and "During handling" not in k["stderr"]
             and "PermissionError" not in k["stderr"])]


# ================================================================== stage 1: import_map_art.py
def path_of(target):
    return (MAT if target.startswith("M") and not target.startswith(PREFIX) else MESH) + target


def import_success_lines(side):
    r = run(IMPORT, "i-%s-success-lines" % side, side, {}, "prior")
    return r["text"].splitlines()


def import_throw(side, label, target, extra, seed):
    tag = "seeded" if seed else "absent"
    scen = dict(throw=target, **extra)
    b = run(IMPORT, "i-base-throw-%s-%s-%s" % (label, tag, side), "base", scen, seed)
    k = run(IMPORT, "i-%s-throw-%s-%s" % (side, label, tag), side, scen, seed)
    path = path_of(target)
    lines = k["text"].splitlines()
    want = "RESULT FAILED: saving %s raised Fault: boundary save exception %s" % (path, target)
    key = target[len("MI_SB_"):] if target.startswith("MI_SB_") else None
    tail = after_event(k["events"], ["save", target])
    good = SUCCESS_IMPORT[side]
    return [
        ("RED base: exit 1 but report is %s" % ("the prior success, byte for byte" if seed else "still absent"),
         b["exit"] == 1 and b["report"] == (PRIOR_IMPORT if seed else None)),
        ("candidate exit 1 with the same last stderr line as base", k["exit"] == 1 and k["err"] == b["err"]),
        *thrown_identity(k, target, IMPORT),
        ("report replaced: last line names %s and the raise; no RESULT OK" % path,
         lines[-1:] == [want] and b"RESULT OK" not in k["report"] and k["report"] != PRIOR_IMPORT),
        ("report lines before the failure equal the success report's prefix",
         len(lines) >= 1 and lines[:-1] == good[:len(lines) - 1]),
        ("old report replaced before any work; same work as base; nothing after the raising save but its report",
         k["events"][:1] == [["report", 1, "ok"]] and k["work"] == b["work"] and tail is not None
         and all(e[0] == "report" for e in tail)),
        ("no tris row, created or updated line, or cache key for the failed asset",
         not any(l.startswith(target + ":") or l.endswith("/" + target) for l in lines[:-1])
         and (key is None or key not in k["state"].get("cached", []))),
    ]


def import_secondary(side, target):
    scen = {"throw": target, "report_fail_from": 2}
    b = run(IMPORT, "i-base-secondary-%s-%s" % (target, side), "base", scen, "prior")
    k = run(IMPORT, "i-%s-secondary-%s" % (side, target), side, scen, "prior")
    return [
        ("RED base: exit 1 with the prior success report kept", b["exit"] == 1 and b["report"] == PRIOR_IMPORT),
        *thrown_identity(k, target, IMPORT),
        ("failure report write refused: report is the start marker, not the prior success",
         k["exit"] == 1 and k["report"] == START_IMPORT and after_event(k["events"], ["save", target]) ==
         [["report", 2, "refused"]] and k["work"] == b["work"]),
    ]


def import_refusal(side, how):
    scen = {"report_fail_from": 1} if how == "simulated" else {}
    b = run(IMPORT, "i-base-refusal-%s-%s" % (how, side), "base", scen, "prior", chmod=how == "chmod")
    k = run(IMPORT, "i-%s-refusal-%s" % (side, how), side, scen, "prior", chmod=how == "chmod")
    return [
        ("report not writable before the run (%s)" % how, not k["writable_before"] if how == "chmod" else True),
        ("contrast base: 35 saves first, then exit 1 on the report write",
         b["exit"] == 1 and sum(e[0] == "save" for e in b["work"]) == 35 and "PermissionError" in b["err"]),
        ("candidate: exit 1 PermissionError, zero work (no console, import, create, edit, delete or save)",
         k["exit"] == 1 and k["err"].startswith("PermissionError") and k["work"] == [] and k["calls"] == []),
        ("unwritable report left as it was", k["report"] == PRIOR_IMPORT),
    ]


def import_same(side, label, scen, seed, residual=False):
    tag = "seeded" if seed else "absent"
    b = run(IMPORT, "i-base-%s-%s-%s" % (label, tag, side), "base", scen, seed)
    k = run(IMPORT, "i-%s-%s-%s" % (side, label, tag), side, scen, seed)
    if residual:
        # The master usage save runs before the prefix is parsed, on base and candidate alike.
        return [("exit %d, stderr, calls and work unchanged vs base" % k["exit"],
                 k["exit"] == b["exit"] == 1 and k["err"] == b["err"] and k["calls"] == b["calls"]
                 and k["work"] == b["work"]),
                ("RED base keeps the prior success; candidate leaves the start marker",
                 b["report"] == PRIOR_IMPORT and k["report"] == START_IMPORT)]
    return [("unchanged vs base: exit %d, stderr, report bytes, calls, work" % k["exit"],
             all(b[x] == k[x] for x in ("exit", "err", "report", "calls", "work"))
             and k["state"].get("cached") == b["state"].get("cached"))]


def import_suite(side):
    out = []
    for label, target, extra in (("master-surface", "M_SB_Surface", {"usage_missing": ["M_SB_Surface", "M_SB_World"]}),
                                 ("master-world", "M_SB_World", {"usage_missing": ["M_SB_Surface", "M_SB_World"]}),
                                 ("palette-refreshed", "MI_SB_ShellScreen", {}),
                                 ("palette-created", "MI_SB_ShellScreen", {"missing": ["MI_SB_ShellScreen"]}),
                                 ("mesh-first", names[0], {}), ("mesh-last", names[-1], {})):
        for seed in ("prior", None):
            out.append(("import throw %s %s" % (label, seed or "absent"), import_throw(side, label, target, extra, seed)))
    for target in ("MI_SB_ShellScreen", names[-1]):
        out.append(("import throw %s, failure report also refused" % target, import_secondary(side, target)))
    for how in ("simulated", "chmod"):
        out.append(("import report I/O refusal (%s)" % how, import_refusal(side, how)))
    return out


def import_controls(side):
    out = []
    for seed in ("prior", None):
        b = run(IMPORT, "i-base-success-%s-%s" % (seed or "absent", side), "base", {}, seed)
        k = run(IMPORT, "i-%s-success-%s" % (side, seed or "absent"), side, {}, seed)
        out.append(("import success %s" % (seed or "absent"), [
            ("exit 0, report byte-identical to base and to the real prior success",
             b["exit"] == k["exit"] == 0 and b["report"] == k["report"] == PRIOR_IMPORT),
            ("same 35 saves and work as base; ShellScreen cached; repeat palette request saves 0",
             k["calls"] == b["calls"] and k["work"] == b["work"] and sum(c[0].startswith("save") for c in k["calls"])
             == 35 and "ShellScreen" in k["state"]["cached"] and k["state"]["repeat_screen_saves"] == 0),
            ("start marker written first", k["events"][:1] == [["report", 1, "ok"]])]))
    out.append(("import created palette", import_same(side, "created", {"missing": ["MI_SB_ShellScreen"]}, "prior")))
    for label, target, extra in (("surface", "M_SB_Surface", {}),
                                 ("world", "M_SB_World", {"usage_missing": ["M_SB_Surface", "M_SB_World"]}),
                                 ("screen", "MI_SB_ShellScreen", {}),
                                 ("screen-created", "MI_SB_ShellScreen", {"missing": ["MI_SB_ShellScreen"]}),
                                 ("mesh-first", names[0], {}), ("mesh-last", names[-1], {})):
        out.append(("import False refusal %s" % label,
                    import_same(side, "refuse-" + label, dict(refuse=target, **extra), "prior")))
    out.append(("import size mismatch", import_same(side, "size", {"bad_size": names[0]}, "prior")))
    out.append(("import slot change", import_same(side, "slot", {"slot_change": names[0]}, "prior")))
    out.append(("import bad prefix", import_same(side, "bad-prefix", {"command_line": "-SBMapArtPrefix=Bad-Prefix"},
                                                 "prior", residual=True)))
    out.append(("import no match", import_same(side, "no-match", {"command_line": "-SBMapArtPrefix=SM_SB_Nope"},
                                               "prior", residual=True)))
    return out


# ================================================================== stage 2: enable_keel_shell_nanite.py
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


FRESH = initial_store(set())
EXPECT_ON = [n + ": nanite on" for n in names]


def preserved(r, initial):
    want = json.loads(json.dumps(initial))
    for n in names:
        want["assets"][n]["nanite_settings"]["enabled"] = r["store"]["assets"][n]["nanite_settings"]["enabled"]
    return r["store"]["assets"] == want["assets"]


def nanite_throw(side, mode, idx, seed):
    tag = "seeded" if seed else "absent"
    target = names[idx]
    scen = {"mode": mode, "throw": target}
    b = run(NANITE, "n-base-throw-%s-%d-%s-%s" % (mode, idx, tag, side), "base", scen, seed, store=FRESH)
    k = run(NANITE, "n-%s-throw-%s-%d-%s" % (side, mode, idx, tag), side, scen, seed, store=FRESH)
    want = "RESULT FAILED: %s saving %s%s.%s raised Fault: boundary save exception %s" % (target, MESH, target, target,
                                                                                         target)
    tail = after_event(k["events"], ["save", target])
    return [
        ("RED base: exit 1, report %s, %d/25 on disk" % ("is the prior success" if seed else "absent", idx),
         b["exit"] == 1 and b["report"] == (PRIOR_NANITE if seed else None) and b["persisted"] == idx),
        ("candidate exit 1 with the same last stderr line as base", k["exit"] == 1 and k["err"] == b["err"]),
        *thrown_identity(k, target, NANITE),
        ("report: earlier meshes 'nanite on', then FAILED naming %s and the raise" % target,
         k["text"].splitlines() == EXPECT_ON[:idx] + [want] and b"RESULT 25" not in k["report"]),
        ("store reopened: %d/25 on, same bytes as base, other settings/assets/inventory preserved" % idx,
         k["persisted"] == idx and k["after"] == b["after"] and preserved(k, FRESH)),
        ("old report replaced first; same work as base; nothing after the raising save but its report",
         k["events"][:1] == [["report", 1, "ok"]] and k["work"] == b["work"] and tail is not None
         and all(e[0] == "report" for e in tail) and all(c[1] is False for c in k["calls"])),
    ]


def nanite_secondary(side, idx):
    target = names[idx]
    scen = {"mode": "alias", "throw": target, "report_fail_from": 2}
    b = run(NANITE, "n-base-secondary-%d-%s" % (idx, side), "base", scen, "prior", store=FRESH)
    k = run(NANITE, "n-%s-secondary-%d" % (side, idx), side, scen, "prior", store=FRESH)
    return [
        ("RED base: exit 1 with the prior success report kept", b["exit"] == 1 and b["report"] == PRIOR_NANITE),
        *thrown_identity(k, target, NANITE),
        ("failure report write refused: report is the start marker, not the prior success; %d/25 on" % idx,
         k["exit"] == 1 and k["report"] == START_NANITE and after_event(k["events"], ["save", target]) ==
         [["report", 2, "refused"]] and k["persisted"] == idx and k["after"] == b["after"]),
    ]


def nanite_refusal(side, how):
    scen = {"mode": "alias", **({"report_fail_from": 1} if how == "simulated" else {})}
    b = run(NANITE, "n-base-refusal-%s-%s" % (how, side), "base", scen, "prior", chmod=how == "chmod", store=FRESH)
    k = run(NANITE, "n-%s-refusal-%s" % (side, how), side, scen, "prior", chmod=how == "chmod", store=FRESH)
    return [
        ("report not writable before the run (%s)" % how, not k["writable_before"] if how == "chmod" else True),
        ("contrast base: 25 written to the store, then exit 1 on the report write",
         b["exit"] == 1 and b["persisted"] == 25 and "PermissionError" in b["err"]),
        ("candidate: exit 1 PermissionError, no setter or save, store bytes unchanged",
         k["exit"] == 1 and k["err"].startswith("PermissionError") and k["work"] == [] and k["after"] == k["before"]),
        ("unwritable report left as it was", k["report"] == PRIOR_NANITE),
    ]


def nanite_same(side, label, scen, store, seed="prior"):
    b = run(NANITE, "n-base-%s-%s" % (label, side), "base", scen, seed, store=store)
    k = run(NANITE, "n-%s-%s" % (side, label), side, scen, seed, store=store)
    return b, k, [("unchanged vs base: exit %d, stderr, report bytes, store after, calls" % k["exit"],
                   all(b[x] == k[x] for x in ("exit", "err", "report", "after", "calls", "work")))]


def nanite_suite(side):
    out = []
    for mode in ("alias", "detached", "clean"):
        for idx in (0, 24):
            out.append(("nanite throw %s mesh %d seeded" % (mode, idx), nanite_throw(side, mode, idx, "prior")))
    for idx in (0, 24):
        out.append(("nanite throw alias mesh %d absent" % idx, nanite_throw(side, "alias", idx, None)))
    for idx in (0, 24):
        out.append(("nanite throw mesh %d, failure report also refused" % idx, nanite_secondary(side, idx)))
    for how in ("simulated", "chmod"):
        out.append(("nanite report I/O refusal (%s)" % how, nanite_refusal(side, how)))
    return out


def nanite_controls(side):
    out = []
    for mode in ("alias", "detached", "clean"):
        b, k, checks = nanite_same(side, "success-" + mode, {"mode": mode}, FRESH)
        out.append(("nanite success %s" % mode, checks + [
            ("exit 0, report = real prior success bytes; 25/25 reopened on, 25 forced writes, store preserved",
             k["exit"] == 0 and k["report"] == PRIOR_NANITE and k["persisted"] == 25 and k["store"]["writes"] == 25
             and all(c[1] is False and c[-1] == "written" for c in k["calls"]) and preserved(k, FRESH)),
            ("start marker written first", k["events"][:1] == [["report", 1, "ok"]])]))
        if mode == "alias":
            s2 = run(NANITE, "n-%s-repeat" % side, side, {"mode": "alias"}, None, project=k["project"])
            out.append(("nanite repeat run", [
                ("second run on the saved store: all already on, no setter or save, store bytes same",
                 s2["exit"] == 0 and s2["text"].splitlines() == [n + ": nanite already on" for n in names]
                 + ["RESULT 25 meshes"] and s2["work"] == [] and s2["after"] == s2["before"])]))
    _, k, checks = nanite_same(side, "success-absent", {"mode": "alias"}, FRESH, seed=None)
    out.append(("nanite success absent report", checks + [("report = real prior success bytes",
                                                           k["report"] == PRIOR_NANITE)]))
    for mode in ("alias", "detached"):
        for idx in (0, 24):
            _, k, checks = nanite_same(side, "refuse-%s-%d" % (mode, idx), {"mode": mode, "refuse": names[idx]}, FRESH)
            out.append(("nanite False refusal %s mesh %d" % (mode, idx), checks + [
                ("exit 1 naming the mesh, %d/25 on" % idx, k["exit"] == 1 and k["persisted"] == idx and
                 k["text"].splitlines()[-1].startswith("RESULT FAILED: %s could not save" % names[idx]))]))
    _, k, checks = nanite_same(side, "ignored", {"mode": "ignored"}, FRESH)
    out.append(("nanite ignored setter", checks + [("exit 1, nothing saved", k["exit"] == 1 and k["calls"] == []
                                                     and k["after"] == k["before"])]))
    on = initial_store(set(names))
    _, k, checks = nanite_same(side, "already-on", {"mode": "alias"}, on)
    out.append(("nanite already on", checks + [("no save, store unchanged", k["calls"] == [] and
                                                 k["after"] == k["before"] and k["exit"] == 0)]))
    some = set(names[::5])
    mixed = initial_store(some)
    _, k, checks = nanite_same(side, "mixed", {"mode": "alias"}, mixed)
    out.append(("nanite mixed", checks + [("writes only the %d off meshes" % (25 - len(some)),
                                           k["persisted"] == 25 and len(k["calls"]) == 25 - len(some)
                                           and preserved(k, mixed))]))
    return out


# ================================================================== run
SUCCESS_IMPORT = {"cand": import_success_lines("cand")}
say("\n== Stage 1 thrown saves and report refusal: base %s vs candidate ==" % BASE[:7])
for group, checks in import_suite("cand"):
    report(group, checks)
say("\n== Stage 1 controls unchanged from base ==")
for group, checks in import_controls("cand"):
    report(group, checks)
say("\n== Stage 2 thrown saves and report refusal: base %s vs candidate ==" % BASE[:7])
for group, checks in nanite_suite("cand"):
    report(group, checks)
say("\n== Stage 2 controls unchanged from base ==")
for group, checks in nanite_controls("cand"):
    report(group, checks)

# ------------------------------------------------------------------ guard reversals: each must turn something RED
say("\n== Guard reversals (candidate source with one guard reverted; each must fail at least one check) ==")
REVERSALS = [
    ("mut-no-invalidate", IMPORT, lambda s: import_secondary(s, "MI_SB_ShellScreen") + import_refusal(s, "simulated")),
    ("mut-no-named", IMPORT, lambda s: import_throw(s, "palette-refreshed", "MI_SB_ShellScreen", {}, "prior")),
    ("mut-swallow", IMPORT, lambda s: import_throw(s, "mesh-first", names[0], {}, "prior")),
    ("mut-secondary-escapes", IMPORT, lambda s: import_secondary(s, names[-1])),
    ("mut-false-unchecked", IMPORT, lambda s: import_same(s, "refuse-screen", {"refuse": "MI_SB_ShellScreen"}, "prior")),
    ("mut-no-invalidate", NANITE, lambda s: nanite_secondary(s, 24) + nanite_refusal(s, "simulated")),
    ("mut-no-named", NANITE, lambda s: nanite_throw(s, "alias", 0, "prior")),
    ("mut-swallow", NANITE, lambda s: nanite_throw(s, "alias", 24, "prior")),
    ("mut-secondary-escapes", NANITE, lambda s: nanite_secondary(s, 0)),
    ("mut-false-unchecked", NANITE, lambda s: nanite_same(s, "refuse-alias-24", {"mode": "alias",
                                                                                "refuse": names[24]}, FRESH)[2]),
    ("mut-dirty-only", NANITE, lambda s: nanite_same(s, "success-alias", {"mode": "alias"}, FRESH)[2]),
]
for side, rel, fn in REVERSALS:
    if rel == IMPORT:
        SUCCESS_IMPORT[side] = SUCCESS_IMPORT["cand"]
    sub = fn(side)
    red = [label for label, ok in sub if not ok]
    report("reversal %s %s" % (side, Path(rel).name), [
        ("%s in %s turns RED (%d of %d checks fail: %s)" % (side, Path(rel).name, len(red), len(sub), "; ".join(red)),
         bool(red))])

failed = [(g, l) for g, l, ok in results if not ok]
say("\nRESULT %s: %d individual checks, %d passed, %d failed" % ("PASS" if not failed else "FAIL", len(results),
                                                                  len(results) - len(failed), len(failed)))
for g, l in failed:
    say("  FAILED %s: %s" % (g, l))
summary.close()
with open(OUT / "SHA256SUMS", "w") as f:
    for p in sorted(x for x in OUT.rglob("*") if x.is_file() and x.name != "SHA256SUMS"):
        f.write("%s  %s\n" % (sha(p.read_bytes()), p.relative_to(OUT).as_posix()))
sys.exit(1 if failed else 0)
