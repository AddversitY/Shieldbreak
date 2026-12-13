"""Offline controls: both ImportKeelShell report writers keep their start marker when a later report write fails
(t_f9a9f4c2).

Usage (repo root, WSL, no Unreal):
    timeout -k 2 300s nice -n 19 python3 -I -B docs/playtests/map-report/run.py OUTDIR [BASE_SHA [CAND_SHA]]
OUTDIR must not exist. BASE defaults to fdceca7aafb6ad85c77283d7be291b5bf4c01e5d (t_b70fc69c, QA #55 RETURN). The base
scripts come from `git show BASE:path`, the candidate from the working tree (or `git show CAND_SHA:path`), mutants are
exact-once text edits of the candidate (skipped, and failed, when the candidate is not the fix, e.g. CAND = BASE).
Each scenario runs one script unmodified in its own child process: child.py adds real-file report faults around the
pinned docs/playtests/map-throw/{import,nanite}_child.py (which simulate only the `unreal` module). Seeded cases
start from the real #49 prior success reports (map-throw/fixtures, SHA-256 pinned). Two unrelated files sit in
Saved/Logs on every run: other.log and an old-looking temporary name, which is also the collision target.
The driver judges exit codes, stderr, the report and folder on disk after exit, the save/report event order, the
fault record (which file it hit, the report's bytes at that moment) and, for stage 2, the reopened JSON store.
Exits 0 only if every check passes. RED rows pass when the base shows the defect; a mutant passes when at least one
of its checks fails, except mutants declared equivalent (reported, not counted as kills). A model, not Unreal.
"""
import hashlib
import json
import os
import re
import subprocess
import sys
import tempfile
from pathlib import Path

HERE = Path(__file__).resolve().parent
REPO = HERE.parents[2]
THROW = REPO / "docs/playtests/map-throw"
OUT = Path(sys.argv[1]).resolve()
BASE = sys.argv[2] if len(sys.argv) > 2 else "fdceca7aafb6ad85c77283d7be291b5bf4c01e5d"
CAND = sys.argv[3] if len(sys.argv) > 3 else None  # a commit to take the candidate from instead of the working tree
IMPORT, NANITE = "Tools/import_map_art.py", "Tools/enable_keel_shell_nanite.py"
REPORT = {IMPORT: "MapArtImport.txt", NANITE: "KeelShellNanite.txt"}
PREFIX = "SM_SB_Kit_KeelShell_"
MAT, MESH = "/Game/Shieldbreak/Art/Materials/", "/Game/Shieldbreak/Art/MapKit/"
PRIOR = {IMPORT: (THROW / "fixtures/MapArtImport.prior-success.txt").read_bytes(),
         NANITE: (THROW / "fixtures/KeelShellNanite.prior-success.txt").read_bytes()}
START = {IMPORT: b"RESULT FAILED: import started but did not finish\n",
         NANITE: b"RESULT FAILED: Nanite pass started but did not finish\n"}
COLLIDE_PID, COLLIDE_HEX = 1, "0123456789abcdef"
DECOY = {"other.log": b"unrelated log, not the importer's\n"}
INNER = {IMPORT: THROW / "import_child.py", NANITE: THROW / "nanite_child.py"}
RAISER = {IMPORT: "go", NANITE: "save_loaded_asset"}
EFBIG = 27

assert hashlib.sha256(PRIOR[IMPORT]).hexdigest() == "d16267c2bfff088fe1507ff745feead3de0c072b95b74b9bc1518b460d93ebd4"
assert hashlib.sha256(PRIOR[NANITE]).hexdigest() == "7dad229491f889837da29f479bd77214d13cfd9c76dc645f62e4bcfa0b7ea40f"
OUT.mkdir(parents=True)
PROJ = Path(tempfile.mkdtemp(prefix="map_report_projects_"))
summary = open(OUT / "summary.log", "w")
results = []


def say(text=""):
    print(text, flush=True)
    summary.write(text.rstrip() + "\n")


def git(*args):
    return subprocess.check_output(["git", "-C", str(REPO), *args], timeout=20)


def sha(data):
    return hashlib.sha256(data).hexdigest() if data is not None else "absent"


def report(group, checks):
    for label, ok in checks:
        say("  %s %s" % ("PASS" if ok else "FAIL", label))
        results.append((group, label, bool(ok)))


def decoys(rel):
    return dict(DECOY, **{".%d-%s.%s" % (COLLIDE_PID, COLLIDE_HEX, REPORT[rel]): b"an earlier file, not this run's\n"})


# ------------------------------------------------------------------ sources and mutants
PUB_I, PUB_N = '    publish(out, "\\n".join(lines) + "\\n")\n', '    publish("\\n".join(lines) + "\\n")\n'
DIRECT = '    with open(out, "w") as f:\n        f.write("\\n".join(lines) + "\\n")\n'
START_BRANCH = '    if text is not None:\n        with open(out, "w") as f:\n            f.write(text)\n        return\n'
COMMON = {
    "no-cleanup": [("            os.remove(temp)\n", "            pass\n")],
    "unowned-cleanup": [('    f = open(temp, "x")\n    try:\n        try:\n',
                         '    try:\n        f = open(temp, "x")\n        try:\n')],
    "non-exclusive": [('open(temp, "x")', 'open(temp, "w")')],
    "replace-before-close": [("            f.flush()\n        finally:\n            f.close()\n        os.replace(temp, out)\n",
                              "            f.flush()\n            os.replace(temp, out)\n        finally:\n"
                              "            f.close()\n")],
    "no-flush": [("            f.flush()\n", "")],
}
MUTANTS = {}
for rel, pub, start_pub in ((IMPORT, PUB_I, "        publish(out, text)\n"), (NANITE, PUB_N, "        publish(text)\n")):
    MUTANTS[rel, "direct"] = [(pub, DIRECT)]
    MUTANTS[rel, "start-published"] = [(START_BRANCH, "    if text is not None:\n" + start_pub + "        return\n")]
    for name, edits in COMMON.items():
        MUTANTS[rel, name] = edits
MUTANTS[IMPORT, "secondary-escapes"] = [("        except Exception:\n            pass\n        raise\n",
                                         "        finally:\n            pass\n        raise\n")]
MUTANTS[NANITE, "secondary-escapes"] = [("            except Exception:\n                pass\n            raise\n",
                                         "            finally:\n                pass\n            raise\n")]
sources = {}
for rel in (IMPORT, NANITE):
    for side in ("base", "cand"):
        data = (git("show", BASE + ":" + rel) if side == "base" else
                git("show", CAND + ":" + rel) if CAND else (REPO / rel).read_bytes())
        p = OUT / "src" / side / Path(rel).name
        p.parent.mkdir(parents=True, exist_ok=True)
        p.write_bytes(data)
        sources[side, rel] = p
        say("source %s %s sha256 %s" % (side, rel, sha(data)))
for (rel, name), edits in MUTANTS.items():
    text = sources["cand", rel].read_text()
    if any(text.count(a) != 1 for a, _ in edits):  # only when the candidate is not the fix (e.g. the base itself)
        say("mutant %s %s: not applicable to this candidate" % (name, rel))
        continue
    for a, b in edits:
        text = text.replace(a, b)
    p = OUT / "src" / ("mut-" + name) / Path(rel).name
    p.parent.mkdir(parents=True, exist_ok=True)
    p.write_text(text)
    compile(text, str(p), "exec")
    sources["mut-" + name, rel] = p
dirty = git("status", "--porcelain", "--", IMPORT, NANITE)
if CAND:
    say("base %s; candidate = commit %s" % (BASE, git("rev-parse", CAND).decode().strip()))
else:
    say("base %s; candidate = working tree of %s (%s)" % (BASE, git("rev-parse", "HEAD").decode().strip(),
                                                          "scripts clean" if not dirty else "script edits uncommitted"))
tree = git("ls-tree", "-r", "--name-only", BASE, "Art/Export/MapKit/").decode().splitlines()
fbxs = [p for p in tree if Path(p).name.startswith(PREFIX) and p.endswith(".fbx")]
names = sorted(Path(p).stem for p in fbxs)
assert len(names) == 25, len(names)
kit_reports = [p for p in tree if p.endswith("_report.txt")]


def initial_store(enabled):
    assets = {}
    for i, n in enumerate(names):
        assets[n] = {"class": "StaticMesh", "nanite_settings": {
            "enabled": n in enabled, "keep_percent_triangles": 0.5 + i / 100.0,
            "fallback_relative_error": 1.0 + i, "position_precision": -i}}
    assets["SM_SB_Kit_Pillar"] = {"class": "StaticMesh", "nanite_settings": {
        "enabled": False, "keep_percent_triangles": 1.0, "fallback_relative_error": 1.0, "position_precision": 0}}
    assets["SM_SB_Kit_KeelShell_Notes"] = {"class": "DataAsset", "nanite_settings": {"enabled": False}}
    return {"assets": assets, "writes": 0}


FRESH = initial_store(set())
counter = [0]


def run(rel, case, side, scenario, fault, seed="prior", chmod=False):
    counter[0] += 1
    project = PROJ / ("%03d-%s" % (counter[0], case))
    d = OUT / "runs" / case
    d.mkdir(parents=True)
    logs = project / "Saved/Logs"
    logs.mkdir(parents=True)
    rep = logs / REPORT[rel]
    for n, data in decoys(rel).items():
        (logs / n).write_bytes(data)
    if seed == "prior":
        rep.write_bytes(PRIOR[rel])
    args = [str(sources[side, rel]), str(project)]
    if rel == IMPORT:
        for p in kit_reports + ["Art/Export/palette.json"]:
            (project / p).parent.mkdir(parents=True, exist_ok=True)
            (project / p).write_bytes(git("show", BASE + ":" + p))
        for p in fbxs:
            (project / p).touch()
    else:
        store_path = project / "store.json"
        store_path.write_text(json.dumps(FRESH, indent=1, sort_keys=True) + "\n")
        args.append(str(store_path))
    args.append(json.dumps(scenario))
    argv = [sys.executable, "-I", "-B", str(HERE / "child.py"), json.dumps(fault, sort_keys=True), str(INNER[rel])] + args
    if chmod:
        os.chmod(rep, 0o444)
    writable = os.access(rep, os.W_OK) if rep.exists() else None
    (d / "argv.json").write_text(json.dumps(argv[1:], indent=1) + "\n")
    proc = subprocess.run(argv, capture_output=True, timeout=60)
    if chmod:
        os.chmod(rep, 0o644)
    (d / "stdout").write_bytes(proc.stdout)
    (d / "stderr").write_bytes(proc.stderr)
    (d / "exit").write_text("%d\n" % proc.returncode)
    state = json.loads((project / "state.json").read_text())
    io = json.loads((project / "io.json").read_text())
    (d / "state.json").write_text(json.dumps(state, indent=1, sort_keys=True) + "\n")
    (d / "io.json").write_text(json.dumps(io, indent=1, sort_keys=True) + "\n")
    data = rep.read_bytes() if rep.exists() else None
    if data is not None:
        (d / "report").write_bytes(data)
    listing = {p.name: p.read_bytes() for p in logs.iterdir()}
    others = {n: b for n, b in listing.items() if n != REPORT[rel]}
    (d / "folder.json").write_text(json.dumps({n: sha(b) for n, b in sorted(listing.items())}, indent=1) + "\n")
    err = proc.stderr.decode().replace(str(project), "PROJECT").strip().splitlines()
    r = dict(exit=proc.returncode, err=err[-1] if err else "", stderr=proc.stderr.decode(), state=state, io=io,
             report=data, others=others, writable=writable, events=state.get("events", []))
    r["work"] = [e for e in r["events"] if e[0] != "report"]
    if rel == NANITE:
        r["store"] = json.loads(store_path.read_text())  # reopened after the child exited
        r["on"] = sum(r["store"]["assets"][n]["nanite_settings"]["enabled"] for n in names)
    fired = io["fired"]
    say("%s: exit %d, saves %d, report %s %d bytes, fault %s, stderr %r" % (
        case, r["exit"], sum(e[0] == "save" for e in r["events"]), sha(data)[:12], len(data or b""),
        ",".join("%s@%d/%s" % (f["op"], f["at"], f["path_kind"]) for f in fired) or "-", r["err"]))
    return r


# ------------------------------------------------------------------ scenarios
def scenarios(rel):
    if rel == IMPORT:
        return [("throw-screen", {"throw": "MI_SB_ShellScreen"}, "MI_SB_ShellScreen"),
                ("throw-last", {"throw": names[-1]}, names[-1]),
                ("refuse-screen", {"refuse": "MI_SB_ShellScreen"}, None),
                ("success", {}, None)]
    return [("throw-alias-0", {"mode": "alias", "throw": names[0]}, names[0]),
            ("throw-clean-24", {"mode": "clean", "throw": names[24]}, names[24]),
            ("refuse-alias-24", {"mode": "alias", "refuse": names[24]}, None),
            ("success", {"mode": "alias"}, None)]


FAULTS = [("open", {"at": 2, "op": "open"}), ("write0", {"at": 2, "op": "write", "keep": 0}),
          ("write20", {"at": 2, "op": "write", "keep": 20}), ("flush20", {"at": 2, "op": "flush", "keep": 20}),
          ("close", {"at": 2, "op": "close"}), ("replace", {"at": 2, "op": "replace"}),
          ("rlimit20", {"at": 2, "op": "rlimit", "limit": 20})]
TAG = {IMPORT: "i", NANITE: "n"}


def same_ending(k, ref, thrown):
    """thrown: the save's own Fault must end the run (unchained, frames end at the injection), else the fault that
    hit the publication (the injected object, or the kernel's EFBIG for rlimit)."""
    st = k["state"]
    if thrown:
        frames = st.get("frames") or [["", ""]]
        return (st.get("is_injected") is True and st.get("context") == "None" and st.get("cause") == "None"
                and frames[-1] == [str(INNER[ref]), RAISER[ref]] and k["err"] == "Fault: boundary save exception "
                + thrown and "During handling" not in k["stderr"] and not k["io"]["ended_by_fault"])
    return k["io"]["ended_by_fault"] or k["io"]["ending_errno"] == EFBIG


def fault_reached(k, rel, fault, side):
    """Exactly one fault fired, at open #2, on this side's publication target: the candidate's own temporary file
    (dot name ending in the report's, same folder) or, on the base, the report itself."""
    fired = k["io"]["fired"]
    want = "temp" if side != "base" else "report"
    if fault["op"] == "rlimit":  # the kernel refused: EFBIG seen on that file with exactly `limit` bytes on disk
        hits = k["io"]["efbig"]
        return (fired == [] and len(hits) >= 1 and all(h["at"] == 2 and h["path_kind"] == want for h in hits)
                and hits[0]["on_disk"] == fault["limit"])
    return (len(fired) == 1 and fired[0]["at"] == 2 and fired[0]["op"] == fault["op"]
            and fired[0]["path_kind"] == want
            and (want == "report" or (fired[0]["name"].startswith(".") and fired[0]["name"].endswith(REPORT[rel]))))


def clean_folder(k, rel):
    return k["others"] == decoys(rel)


def removes(k):
    return [e for e in k["io"]["log"] if e[0] == "remove"]


def stage(rel):
    t = TAG[rel]
    out = []
    for label, scen, thrown in scenarios(rel):
        b0 = run(rel, "%s-base-%s-none" % (t, label), "base", scen, {})
        k0 = run(rel, "%s-cand-%s-none" % (t, label), "cand", scen, {})
        final = k0["report"]
        ok_exit = 0 if label == "success" else 1
        out.append(("%s %s, no fault (adjacent control)" % (t, label), [
            ("exit %d, report bytes, events, stderr and store identical to base" % ok_exit,
             k0["exit"] == b0["exit"] == ok_exit and final == b0["report"] and k0["events"] == b0["events"]
             and k0["err"] == b0["err"] and (rel == IMPORT or k0["store"] == b0["store"])
             and k0["state"].get("cached") == b0["state"].get("cached")),
            ("success bytes equal the real #49 prior report" if label == "success" else
             "named failure report published, not the start marker or the prior success",
             final == PRIOR[rel] if label == "success" else
             (final not in (START[rel], PRIOR[rel]) and final.endswith(b"\n")
              and final.splitlines()[-1].startswith(b"RESULT FAILED: "))),
            ("published through one owned temporary file (opened 'x', same folder, renamed over the report), no "
             "remove, unrelated files untouched, no leftovers",
             [e[:4] for e in k0["io"]["log"] if e[0] == "open"] == [["open", 1, "report", "w"], ["open", 2, "temp", "x"]]
             and [e for e in k0["io"]["log"] if e[0] == "replace"] == [["replace", 2, "temp", "report"]]
             and removes(k0) == [] and clean_folder(k0, rel) and clean_folder(b0, rel)),
            ("start marker written first, in place", k0["events"][:1] == [["report", 1, "ok"]]
             and k0["io"]["log"][0][:3] == ["open", 1, "report"]),
        ]))
        if thrown:
            out[-1][1].append(("thrown save: original Fault, unchained", same_ending(k0, rel, thrown)))
        for fname, fault in FAULTS:
            b = run(rel, "%s-base-%s-%s" % (t, label, fname), "base", scen, fault)
            k = run(rel, "%s-cand-%s-%s" % (t, label, fname), "cand", scen, fault)
            checks = [
                ("fault reached the candidate's publication (its own temporary file, open #2)",
                 fault_reached(k, rel, fault, "cand")),
                ("candidate exit 1, report is exactly the start marker (no stale or partial success)",
                 k["exit"] == 1 and k["report"] == START[rel]),
                ("same saves and events as without the fault%s" % ("; store reopened identical" if rel == NANITE else ""),
                 k["events"] == k0["events"] and k["state"].get("cached") == k0["state"].get("cached")
                 and (rel == IMPORT or k["store"] == k0["store"])),
                ("thrown save's own Fault and traceback end the run" if thrown else
                 "the publication error ends the run (fail closed)", same_ending(k, rel, thrown)),
                ("only the owned temporary file removed%s; unrelated files intact, no leftovers" %
                 (" (none created)" if fname == "open" else ""),
                 clean_folder(k, rel) and (removes(k) == [] if fname == "open" else
                                           [e[:3] for e in removes(k)] == [["remove", 2, "temp"]])),
            ]
            if not thrown and fname != "replace":
                # An open error names the file: the candidate's own temporary file instead of the report.
                temp_named = re.sub(r"/\.\d+-[0-9a-f]{16}\.(?=%s')" % re.escape(REPORT[rel]), "/", k["err"])
                checks.append(("same last stderr line as base (same error type and text%s)" % (
                    "; the path is the candidate's temporary file" if fname == "open" else ""),
                    (temp_named if fname == "open" else k["err"]) == b["err"]
                    and (fname != "open" or temp_named != k["err"])))
            # base observation under the same fault
            if fname == "open":
                checks.append(("base control: open refused before truncation keeps the start marker too",
                               fault_reached(b, rel, fault, "base") and b["report"] == START[rel]))
            elif fname == "replace":
                checks.append(("base never renames: fault not reachable there, base publishes directly",
                               b["io"]["fired"] == [] and b["report"] == final and b["exit"] == ok_exit))
            elif fname == "close":
                checks.append(("%s: whole %s written in place, then exit 1" % (
                               ("RED base", "success report (RESULT OK / RESULT 25)") if label == "success"
                               else ("base", "named failure report")),
                               fault_reached(b, rel, fault, "base") and b["exit"] == 1 and b["report"] == final))
            else:
                keep = 0 if fname == "write0" else 20
                checks.append(("RED base: fault after truncation leaves %d bytes, start marker lost" % keep,
                               fault_reached(b, rel, fault, "base") and b["exit"] == 1
                               and b["report"] == final[:keep] and b["report"] != START[rel]))
            out.append(("%s %s, %s" % (t, label, fname), checks))
        # real kernel size limit exactly at, and one byte under, the full report (down to the missing last LF)
        n = len(final)
        b = run(rel, "%s-base-%s-rlimit-full" % (t, label), "base", scen, {"at": 2, "op": "rlimit", "limit": n})
        k = run(rel, "%s-cand-%s-rlimit-full" % (t, label), "cand", scen, {"at": 2, "op": "rlimit", "limit": n})
        out.append(("%s %s, RLIMIT_FSIZE = %d (adjacent pass)" % (t, label, n), [
            ("candidate and base: no EFBIG; same exit, report bytes and events as with no limit",
             k["io"]["efbig"] == [] and b["io"]["efbig"] == []
             and k["exit"] == k0["exit"] and k["report"] == final and k["events"] == k0["events"]
             and b["report"] == final and b["exit"] == b0["exit"] and clean_folder(k, rel))]))
        b = run(rel, "%s-base-%s-rlimit-lf" % (t, label), "base", scen, {"at": 2, "op": "rlimit", "limit": n - 1})
        k = run(rel, "%s-cand-%s-rlimit-lf" % (t, label), "cand", scen, {"at": 2, "op": "rlimit", "limit": n - 1})
        out.append(("%s %s, RLIMIT_FSIZE = %d (last LF refused by the kernel)" % (t, label, n - 1), [
            ("kernel EFBIG at %d bytes reached the candidate's temporary file and the base's report" % (n - 1),
             fault_reached(k, rel, {"op": "rlimit", "limit": n - 1}, "cand")
             and fault_reached(b, rel, {"op": "rlimit", "limit": n - 1}, "base")),
            ("RED base: exit 1 with the report minus its last LF left in place%s" %
             (" (success-looking footer)" if label == "success" else ""),
             b["exit"] == 1 and b["report"] == final[:-1]),
            ("candidate: exit 1, start marker exactly, same events, owned temp removed, folder clean",
             k["exit"] == 1 and k["report"] == START[rel] and k["events"] == k0["events"]
             and same_ending(k, rel, thrown) and [e[:3] for e in removes(k)] == [["remove", 2, "temp"]]
             and clean_folder(k, rel))]))
    # start marker path unchanged: refusals before any work, seeded and absent, simulated and real chmod
    for fname, fault, seed, chmod in (("start-open", {"at": 1, "op": "open"}, "prior", False),
                                      ("start-write0", {"at": 1, "op": "write", "keep": 0}, "prior", False),
                                      ("start-open-absent", {"at": 1, "op": "open"}, None, False),
                                      ("start-chmod", {}, "prior", True)):
        scen = scenarios(rel)[-1][1]
        b = run(rel, "%s-base-%s" % (t, fname), "base", scen, fault, seed, chmod)
        k = run(rel, "%s-cand-%s" % (t, fname), "cand", scen, fault, seed, chmod)
        out.append(("%s start marker refused: %s" % (t, fname), [
            ("report not writable before the run" if chmod else "fault injected on the start write",
             k["writable"] is False if chmod else (k["io"]["fired"] and k["io"]["fired"][0]["at"] == 1
                                                     and k["io"]["fired"][0]["path_kind"] == "report")),
            ("candidate exit 1, zero work, no temporary file, same as base (exit, stderr, report bytes)",
             k["exit"] == 1 and k["work"] == [] and k["io"]["opens"] == 1 and removes(k) == []
             and (k["exit"], k["err"], k["report"], k["work"]) == (b["exit"], b["err"], b["report"], b["work"])
             and clean_folder(k, rel) and (rel == IMPORT or k["store"] == FRESH))]))
    # collision with a file the run does not own
    coll = {"collide": COLLIDE_HEX, "pid": COLLIDE_PID}
    scen = scenarios(rel)[-1][1]
    k = run(rel, "%s-cand-success-collision" % t, "cand", scen, coll)
    out.append(("%s success, temporary name already taken" % t, [
        ("exclusive create refuses: exit 1 FileExistsError, start marker kept, the other file untouched, no remove",
         k["exit"] == 1 and k["err"].startswith("FileExistsError") and k["report"] == START[rel]
         and clean_folder(k, rel) and removes(k) == [])]))
    return out


def mutant_rows(rel):
    t = TAG[rel]
    label, scen, thrown = scenarios(rel)[0]
    succ = scenarios(rel)[-1][1]
    k0 = run(rel, "%s-mutref-none" % t, "cand", succ, {})

    def write0(side, s=scen):
        k = run(rel, "%s-%s-write0" % (t, side), side, s, {"at": 2, "op": "write", "keep": 0})
        return [("write fault: start marker kept", k["report"] == START[rel]),
                ("write fault: owned temp removed, folder clean", clean_folder(k, rel)),
                ("write fault: original ending", same_ending(k, rel, thrown if s is scen else None))]

    def collision(side):
        k = run(rel, "%s-%s-collision" % (t, side), side, succ, {"collide": COLLIDE_HEX, "pid": COLLIDE_PID})
        return [("collision: exit 1, marker kept, other file intact", k["exit"] == 1 and k["report"] == START[rel]
                 and clean_folder(k, rel))]

    def close(side):
        k = run(rel, "%s-%s-close" % (t, side), side, succ, {"at": 2, "op": "close"})
        return [("close fault: marker kept, folder clean", k["exit"] == 1 and k["report"] == START[rel]
                 and clean_folder(k, rel))]

    def flush(side):
        k = run(rel, "%s-%s-flush" % (t, side), side, succ, {"at": 2, "op": "flush", "keep": 20})
        return [("flush fault: marker kept, folder clean", k["exit"] == 1 and k["report"] == START[rel]
                 and clean_folder(k, rel))]

    def chmod(side):
        k = run(rel, "%s-%s-chmod" % (t, side), side, succ, {}, "prior", True)
        return [("chmod 444: exit 1, zero work, report untouched", k["exit"] == 1 and k["work"] == []
                 and k["report"] == PRIOR[rel])]

    def success(side):
        k = run(rel, "%s-%s-success" % (t, side), side, succ, {})
        return [("success unchanged", k["exit"] == 0 and k["report"] == PRIOR[rel] and k["events"] == k0["events"]
                 and clean_folder(k, rel))]

    plan = [("mut-direct", lambda s: write0(s) + success(s), False),
            ("mut-no-cleanup", lambda s: write0(s) + success(s), False),
            ("mut-unowned-cleanup", lambda s: collision(s) + success(s), False),
            ("mut-non-exclusive", lambda s: collision(s) + success(s), False),
            ("mut-replace-before-close", lambda s: close(s) + success(s), False),
            ("mut-start-published", lambda s: chmod(s) + success(s), False),
            ("mut-secondary-escapes", lambda s: write0(s), False),
            ("mut-no-flush", lambda s: flush(s) + close(s) + success(s), True)]
    rows = []
    for side, fn, equivalent in plan:
        if (side, rel) not in sources:
            rows.append(("%s %s" % (t, side), [("mutant applies to the candidate", False)]))
            continue
        sub = fn(side)
        red = [l for l, ok in sub if not ok]
        if equivalent:
            rows.append(("%s %s (declared equivalent: close() flushes)" % (t, side), [
                ("no check distinguishes it (%d of %d pass)" % (len(sub) - len(red), len(sub)), not red)]))
        else:
            rows.append(("%s %s" % (t, side), [
                ("turns RED (%d of %d fail: %s)" % (len(red), len(sub), "; ".join(red)), bool(red))]))
    return rows


for rel in (IMPORT, NANITE):
    say("\n== %s: base %s vs candidate, faults on the report publication ==" % (rel, BASE[:7]))
    for group, checks in stage(rel):
        report(group, checks)
for rel in (IMPORT, NANITE):
    say("\n== %s: guard reversals (each must turn RED unless declared equivalent) ==" % rel)
    for group, checks in mutant_rows(rel):
        report(group, checks)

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
