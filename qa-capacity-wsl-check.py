"""Read-only WSL process and lock check; paired with native Windows checks."""
import json
from pathlib import Path
import re
import subprocess
import sys
import time

names = re.compile(r'^(?:unreal.*|shadercompileworker|livecoding.*|cl|cc1(?:plus)?|(?:.*-)?gcc(?:-\d+)?|(?:.*-)?g\+\+(?:-\d+)?|clang(?:\+\+)?(?:-\d+)?|cmake|ninja|msbuild|blender.*|cycles|dotnet|compact\.exe)$', re.I)
work = re.compile(r'UnrealBuildTool|UnrealEditor|ShaderCompileWorker|AutomationTool|RunUAT|RunUBT|BuildEditor\.bat|ImportKeelShell|compact\.exe', re.I)


def check():
    busy = []
    count = 0
    for process in Path('/proc').iterdir():
        if not process.name.isdecimal():
            continue
        try:
            argv = (process / 'cmdline').read_bytes().strip(b'\0').split(b'\0')
            comm = (process / 'comm').read_text().strip()
        except (FileNotFoundError, ProcessLookupError):
            continue
        count += 1
        binary = Path(argv[0].decode(errors='replace')).name if argv and argv[0] else ''
        # Separate a context match from arbitrary long prompts passed to agents.
        if names.fullmatch(comm) or names.fullmatch(binary) or any(work.search(x.decode(errors='replace')) for x in argv[:5] if 0 < len(x) < 400):
            busy.append([process.name, comm])
    locks = len(Path('/proc/locks').read_text().splitlines())
    print(json.dumps({'epoch': time.time(), 'wsl_processes_scanned': count, 'wsl_busy': busy, 'wsl_kernel_lock_rows': locks}), flush=True)
    if count < 2 or busy:
        return 2
    if len(sys.argv) > 1:
        path = sys.argv[1]
        p = subprocess.run(['lsof', '-nP', '--', path], capture_output=True, text=True, timeout=8)
        print(json.dumps({'epoch': time.time(), 'wsl_lsof_exit': p.returncode, 'wsl_lsof_stdout': p.stdout, 'wsl_lsof_stderr': p.stderr}), flush=True)
        if p.returncode != 1 or p.stdout or p.stderr:
            return 2
    return 0


if __name__ == '__main__':
    sys.exit(check())
