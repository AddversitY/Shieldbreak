from pathlib import Path
from datetime import datetime
import sqlite3, time, sys, re
now=time.time()
print(datetime.now().astimezone().isoformat(), flush=True)
# Do not read the board database. Without a permitted fresh snapshot, fail closed.
sys.exit('Compilation not authorized: required fresh board snapshot is unavailable in this wrapper')
if len(sys.argv)==1: sys.exit(0)
tracked={'t_97bce31f','t_812d5d25','t_811a7749'}
for ident,title,state,wake in rows:
    # t_52ef5972 is Python replay/adapter only; its scope expressly prohibits GPU and Windows.
    if ident in {'t_a5ce746b','t_52ef5972'}: continue
    if ident in tracked or re.search(r'Windows|Unreal|GPU|Blender|desktop|Grip.*QA|Keel.*QA',title,re.I):
        if state in {'running','ready','review'} or (wake and wake-now<125): sys.exit('Conflict: '+ident)
if now>=1797085100: sys.exit('09:18:20 cutoff reached; preserve lead margin')
lease_file=Path(sys.argv[1]); lease=lease_file.read_text(encoding='utf-8-sig').splitlines()
assert sorted(line for line in lease if line.startswith(('released=','holder=')))==['holder=none','released=1'], 'Lease not clear'
print('lease: released=1 holder=none',flush=True)
claims=sorted(p for p in lease_file.parent.iterdir() if 'claim' in p.name.lower())
for p in claims:
    assert p.read_text(encoding='utf-8-sig').splitlines()[0]=='released: shieldbreak-qa task '+p.stem[-10:], str(p)+' not released'
    print('released claim:',p.name,flush=True)
for p in Path('/proc').glob('[0-9]*/comm'):
    try: name=p.read_text().strip()
    except (FileNotFoundError,ProcessLookupError,PermissionError): continue
    if re.search(r'^(cc1|clang|gcc|g\+\+|blender|Unreal|ShaderCompile|MSBuild|LiveCoding)',name,re.I): sys.exit('Process conflict: '+str(p)+' '+name)
print('WSL compiler/UE/Blender process gate clear',flush=True)
