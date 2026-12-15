"""Offline only. From private root: nice -n 19 taskset -c 15 timeout 30s python3 -I -B .lead-t_e8e75b19/replay.py NEW_DIR. Recheck reservations first."""
import os,sys,sqlite3,time,subprocess as sp,hashlib,datetime,shlex
from pathlib import Path
assert __debug__ and os.getpriority(os.PRIO_PROCESS,0)==19 and len(os.sched_getaffinity(0))==1
assert Path.cwd()==Path(os.environ['HERMES_KANBAN_WORKSPACE']) and os.environ['HERMES_KANBAN_BOARD']=='shieldbreak'
def gate():
    with sqlite3.connect('file:'+os.environ['HERMES_KANBAN_DB']+'?mode=ro',uri=True,timeout=.2) as db:
        rows=db.execute("select id,status,scheduled_until from tasks where status in ('running','ready','scheduled')").fetchall()
    print(datetime.datetime.now().astimezone().isoformat(),rows,flush=True)
    assert any(i=='t_e8e75b19' and s=='running' for i,s,t in rows)
    # Unreserved WSL-only cleanup script review is not a desktop reservation.
    assert all(i=='t_e8e75b19' or (i=='t_8c5e0caa' and s in ('ready','running')) or (s=='scheduled' and t and t-time.time()>300) for i,s,t in rows), 'yield'
audit=sys.argv[1]=='--audit'
if not audit:gate()
os.environ.update(GIT_OPTIONAL_LOCKS='0',GIT_NO_LAZY_FETCH='1')
sha=lambda b:hashlib.sha256(b).hexdigest()
def git(*args):return sp.check_output(['git',*args],timeout=3)
path='Source/Shieldbreak/Test/ShieldbreakSelfTest.cpp'
assert git('rev-parse','HEAD').strip()==b'2121bcf1c43a9d02a90e3f32a70ae0732065c42e'
assert git('-c','core.fsmonitor=false','status','-uno','--porcelain','-b').strip()==b'## HEAD (no branch)'
assert sha(Path('../curb-witness-qa/.qa-t_69133c34/QA-VERDICT.md').read_bytes())=='106ad1717c07c2d4298c8107e0c5816f48779b8a750b8368f6356247c653a534'
H=Path('docs/playtests/curb_height_witness')
sys.path.insert(0,str(H/'attribution'))
import attribution as A
V=A.V
sources=[]
for ref in ('b951fbe','b744d60','HEAD'):
    raw=git('show',ref+':'+path); s=raw.decode('utf-8-sig');sources.append(s)
    print(ref,sha(raw),'runner',sha(V.runner(s).encode()),'curb',sha(V.curb_step(s).encode()))
    assert all(p in (path,'docs/COORDINATION.md') or p.startswith(str(H)+'/') for p in git('diff','--name-only',ref,'HEAD').decode().splitlines())
    git('diff','--check',ref,'HEAD')
assert raw==Path(path).read_bytes() and sha(raw)=='9c753acc1591dd6ed6e02f03e2fa3da59e3ab06e9c88a2195b0557eb6531ac7e'
assert len({s.replace(V.curb_step(s),'') for s in sources})==1
for a,b in [('const float Edge = RunwayStart.X + 1000.f;', '// Traversal witness:'),('if (X < Edge - 40.f)', '// Only reported'),('Check(TEXT("A crouch at sprint speed starts',None)]:
    chunks=[V.curb_step(s).split(a,1)[1] for s in sources]
    if b:
        end='if (X < Edge - 40.f)' if b.startswith('// Traversal') else 'Check(TEXT("A crouch at sprint speed starts'
        chunks=[c.split(b if b in c else end)[0].rstrip() for c in chunks]
    assert len(set(chunks))==1,a
    print('unchanged:',a,sha(chunks[0].encode()))
if audit:sys.exit(0)
out=Path(__file__).resolve().parent/sys.argv[1];assert out.parent==Path(__file__).resolve().parent
out.mkdir();os.environ['TMPDIR']=str(out)
sc,kinds,logs=A.scenarios(H/'inputs')
# Two-way stale controls. Keep the actual test untouched; a true cache flag now actively returns the stale cache.
m=A.make_main().replace('bool, const FHitResult* = nullptr) const','bool cache, const FHitResult* = nullptr) const').replace('++GFreshQueries; OracleFloor','if(cache){ OutFloorResult=CurrentFloor; return; } ++GFreshQueries; OracleFloor')
m=m.replace('M.CurrentFloor = Fresh;', 'M.CurrentFloor = Fresh; if(GWorld==13) M.CurrentFloor.HitResult.ActorPtr=&H.OtherObj;')
for rate in (30,60,120):
    lg=logs[rate,'on']; n='fresh_badcache_fps%d'%rate;kinds[n]='valid'
    for j,t in enumerate(V.T0S):sc+=V.emit(n+'@t%d'%j,V.frames_from(lg,rate),lg['reach'],t0=t,world=13)
(out/'cases').write_text(sc)
for label,text in [('base',sources[1]),('head',sources[2]),('noactor',sources[2].replace(' && Support.HitResult.GetActor() == CurbActor','')),('cached',sources[2].replace('Move->FindFloor(Loc, Support, false);','Move->FindFloor(Loc, Support, true);'))]:
    cpp=m.replace('/*@RUNNER@*/',V.runner(text)).replace('/*@CURB_STEP@*/',V.curb_step(text))
    (out/(label+'.cpp')).write_text(cpp)
    gate()
    for cmd in [['timeout','6s','g++','-std=c++17','-O0','-Wall','-Wextra',label+'.cpp','-o',label],['timeout','2s','./'+label,'cases']]:
        p=sp.run(cmd,cwd=out,capture_output=True,text=True);print(shlex.join(cmd),'exit',p.returncode,p.stderr,flush=True);p.check_returncode()
    (out/(label+'.log')).write_text(p.stdout)
    results=V.parse_out(p.stdout);assert len(results)==len(kinds)*len(V.T0S)
    for r in results.values():r['model']=A.model_line(r);r['lines'].pop(0)
    v=A.judge(results,kinds,logs);bad=[k for k,z in v.items() if z!='ok'];print(label,len(results),'rows',len(bad),'unexpected groups',bad)
    if label=='head':assert not bad
