#!/usr/bin/env python3
"""Portable, no-delete control-flow model of Tools/Package.bat (stdlib only).

It never runs cmd.exe, RunUAT or any deletion. It interprets the narrow batch subset that
Package.bat uses, against an in-memory set of "existing" paths with stubbed rmdir/UAT
outcomes. Unknown command lines raise, so script drift fails loudly instead of passing.

Question tested: if the configuration's output folder (OUT) still exists after the cleanup
line, the script must stop with a nonzero exit before the archiver (RunUAT) is reached.

Usage: python3 package_bat_clean_guard_model.py [path/to/Package.bat]   (exit 0 = all cases pass)
"""
import ntpath
import re
import sys


class Unsupported(Exception):
    pass


def run(script, arg, root, existing, rmdir_rc=0, rmdir_removes=True, uat_rc=0):
    """Return dict(exit=int, uat_reached=bool, out=str, removed=[...], echoes=[...])."""
    lines = script.replace("\r\n", "\n").split("\n")
    # Join ^ continuations.
    joined, buf = [], ""
    for ln in lines:
        if ln.endswith("^"):
            buf += ln[:-1]
            continue
        joined.append(buf + ln)
        buf = ""
    env = {"USERPROFILE": r"C:\Users\tester", "ERRORLEVEL": "0"}
    fs = {p.lower() for p in existing}
    st: dict = {"uat": False, "removed": [], "echoes": [], "rmdir_calls": []}
    script_dir = root + "\\Tools\\"

    def expand(s):
        s = s.replace("%~dp0", script_dir).replace("%~1", arg.strip('"') if arg is not None else "")
        return re.sub(r"%([A-Za-z_]+)%", lambda m: env.get(m.group(1).upper(), ""), s)

    def exists(p):
        return p.lower() in fs

    labels = {ln.strip().lower(): i for i, ln in enumerate(joined) if ln.strip().startswith(":")}
    i = 0

    def do(cmd):
        """Execute one simple command. Return ('exit', code) | ('goto', label) | None."""
        cmd = cmd.strip()
        if " & " in cmd:
            for part in cmd.split(" & "):
                r = do(part)
                if r:
                    return r
            return None
        low = cmd.lower()
        if low in ("", "@echo off", "setlocal", "endlocal") or low.startswith("rem ") or low == "rem":
            return None
        m = re.fullmatch(r'set "([A-Za-z_]+)=(.*)"', cmd)
        if m:
            env[m.group(1).upper()] = expand(m.group(2))
            return None
        m = re.fullmatch(r"exit /b (\S+)", cmd, re.I)
        if m:
            return ("exit", int(expand(m.group(1))))
        m = re.fullmatch(r"goto (:\S+)", cmd, re.I)
        if m:
            return ("goto", m.group(1).lower())
        if low.startswith("echo"):
            st["echoes"].append(expand(cmd[4:].strip()))
            return None
        if low.startswith("findstr "):
            env["ERRORLEVEL"] = "0"
            return None
        m = re.fullmatch(r'for %%I in \("(.*)"\) do set "([A-Za-z_]+)=%%~fI"', cmd)
        if m:
            env[m.group(2).upper()] = ntpath.normpath(expand(m.group(1)))
            return None
        m = re.fullmatch(r'mkdir "(.*)"', cmd)
        if m:
            fs.add(expand(m.group(1)).lower())
            return None
        m = re.fullmatch(r'rmdir /s /q "(.*)"', cmd)
        if m:
            p = expand(m.group(1))
            st["rmdir_calls"].append(p)
            if rmdir_removes:
                pl = p.lower()
                for q in list(fs):
                    if q == pl or q.startswith(pl + "\\"):
                        fs.discard(q)
                st["removed"].append(p)
            env["ERRORLEVEL"] = str(rmdir_rc)
            return None
        if low.startswith("call ") and "runuat.bat" in low:
            st["uat"] = True
            st["uat_cmd"] = expand(cmd)
            env["ERRORLEVEL"] = str(uat_rc)
            return None
        raise Unsupported(cmd)

    def cond(c):
        c = c.strip()
        m = re.fullmatch(r'(not )?exist "(.*)"', c, re.I)
        if m:
            return exists(expand(m.group(2))) != bool(m.group(1))
        m = re.fullmatch(r'(/i )?"(.*)"=="(.*)"', c, re.I)
        if m:
            a, b = expand(m.group(2)), expand(m.group(3))
            return a.lower() == b.lower() if m.group(1) else a == b
        raise Unsupported("if " + c)

    while i < len(joined):
        ln = joined[i].strip()
        i += 1
        if ln.startswith(":"):
            continue
        m = re.fullmatch(r'if ((?:/i )?"[^"]*"=="[^"]*"|(?:not )?exist "[^"]*") (.*)', ln, re.I)
        if m:
            body = m.group(2).strip()
            if body == "(":  # block until a line that is exactly ")"
                block = []
                while joined[i].strip() != ")":
                    block.append(joined[i])
                    i += 1
                i += 1
                if not cond(m.group(1)):
                    continue
                cmds = block
            else:
                if not cond(m.group(1)):
                    continue
                cmds = [body]
            r = None
            for c in cmds:
                r = do(c)
                if r:
                    break
        else:
            r = do(ln)
        if r and r[0] == "exit":
            return dict(exit=r[1], uat_reached=st["uat"], out=env.get("OUT"), **st)
        if r and r[0] == "goto":
            i = labels[r[1]] + 1
    return dict(exit=int(env["ERRORLEVEL"]), uat_reached=st["uat"], out=env.get("OUT"), **st)


ROOT = r"C:\Work Dir\Shield break"  # spaces on purpose


def main():
    path = sys.argv[1] if len(sys.argv) > 1 else ntpath.join(__file__.rsplit("/", 2)[0], "Package.bat").replace("\\", "/")
    script = open(path, encoding="utf-8").read()
    dev = ROOT + r"\Saved\Packaged\Development"
    ship = ROOT + r"\Saved\Packaged\Shipping"
    logs = ROOT + r"\Saved\Logs"
    cases = []

    def case(name, expect_exit, expect_uat, expect_out=None, **kw):
        cases.append((name, expect_exit, expect_uat, expect_out, kw))

    # Surviving output must stop before UAT (any nonzero exit), regardless of cleanup's own rc.
    for rc in (5, 0, 32):
        case(f"dev survives, rmdir rc={rc}", "nonzero", False, dev,
             arg="Development", existing=[dev, dev + r"\Windows\Shieldbreak.exe"], rmdir_rc=rc, rmdir_removes=False)
    case("ship survives (mixed case arg)", "nonzero", False, ship,
         arg="sHiPpInG", existing=[ship], rmdir_rc=5, rmdir_removes=False)
    case("omitted arg = dev survives", "nonzero", False, dev,
         arg=None, existing=[dev], rmdir_rc=0, rmdir_removes=False)
    # Absent and successfully cleaned outputs proceed and propagate the UAT code.
    for uat in (0, 1, 25):
        case(f"dev absent, uat={uat}", uat, True, dev, arg="Development", existing=[logs], uat_rc=uat)
        case(f"dev cleaned, uat={uat}", uat, True, dev, arg="development", existing=[dev], uat_rc=uat)
    case("ship cleaned, uat=0", 0, True, ship, arg="Shipping", existing=[ship], uat_rc=0)
    case("omitted arg, absent", 0, True, dev, arg=None, existing=[], uat_rc=0)
    # Isolation: the other config's leftover never blocks or gets deleted.
    case("dev run, only shipping exists", 0, True, dev, arg="Development", existing=[ship], rmdir_removes=False)
    case("ship run, only dev exists", 0, True, ship, arg="Shipping", existing=[dev], rmdir_removes=False)
    # Invalid config: usage exit 2, nothing removed, no UAT.
    for bad in ("Debug", "Test", "Shipping Development"):
        case(f"invalid {bad!r}", 2, False, None, arg=bad, existing=[dev, ship], rmdir_removes=False)

    fails = 0
    for name, ee, eu, eo, kw in cases:
        try:
            r = run(script, root=ROOT, **kw)
        except Unsupported as e:
            print(f"FAIL {name}: unsupported line {e}")
            fails += 1
            continue
        ok = (r["exit"] != 0 if ee == "nonzero" else r["exit"] == ee) and r["uat_reached"] == eu
        ok = ok and (eo is None or (r["out"] or "").lower() == eo.lower())
        # Deletion scope: only this config's OUT may ever be targeted.
        ok = ok and all(p.lower() == (eo or "").lower() for p in r["rmdir_calls"])
        if eu and r.get("uat_cmd"):
            ok = ok and f'-archivedirectory="{eo}"'.lower() in r["uat_cmd"].lower()
        print(f"{'PASS' if ok else 'FAIL'} {name}: exit={r['exit']} uat_reached={r['uat_reached']} rmdir={r['rmdir_calls']}")
        if ee == "nonzero" and not eu:
            print("     last echo: " + (r["echoes"][-1] if r["echoes"] else "<none>"))
        fails += not ok
    print(f"{len(cases) - fails}/{len(cases)} passed")
    return 1 if fails else 0


if __name__ == "__main__":
    sys.exit(main())
