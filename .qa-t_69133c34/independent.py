"""Offline WSL only. Fresh-floor model around byte-for-byte fixture and runner cuts."""
import hashlib
import math
import os
from pathlib import Path
import runpy
import shlex
import subprocess
import sys

assert os.nice(0) == 19 and len(os.sched_getaffinity(0)) == 1
root = Path('docs/playtests/curb_height_witness')
src = Path('Source/Shieldbreak/Test/ShieldbreakSelfTest.cpp')
assert hashlib.sha256(src.read_bytes()).hexdigest() == '9c753acc1591dd6ed6e02f03e2fa3da59e3ab06e9c88a2195b0557eb6531ac7e'
out = Path(sys.argv[1]); out.mkdir()
v = runpy.run_path(str(root / 'harness/verify.py'))
text = v['load'](src)
runner, curb = v['runner'](text), v['curb_step'](text)
for name, cut in [('runner.cut', runner), ('curb.cut', curb)]:
    assert cut.encode() in src.read_bytes()
    (out / name).write_bytes(cut.encode())

def replace_exact(s, a, b):
    assert s.count(a) == 1, a
    return s.replace(a, b)

main = v['load'](root / 'harness/harness_main.inc')
for a, b in [
    ('double X = 0, Z = 0;', 'double X = 0, Y = 0, Z = 0;'),
    ('GPawn.X, 0, GPawn.Z', 'GPawn.X, GPawn.Y, GPawn.Z'),
    ('double T0 = 10.0;', 'double T0 = 10.0, Y = 0.0; int Mode = 0;'),
    ('FFrame Fr;', 'if (std::sscanf(Buf, "y %lf", &DV) == 1) { Sc.Y = DV; continue; }\n\tif (std::sscanf(Buf, "mode %d", &IV) == 1) { Sc.Mode = IV; continue; }\n\tFFrame Fr;'),
    ('FString GetName() const', 'bool Live = true; FString GetName() const'),
    ('struct UShieldbreakMovementComponent', r'''template<class T> struct TWeakObjectPtr {
    T* Ptr=nullptr;
    TWeakObjectPtr& operator=(T* P) { Ptr=P; return *this; }
    T* Get() const { return Ptr && Ptr->Live ? Ptr : nullptr; }
    bool IsValid() const { return Get()!=nullptr; }
};
struct FHitResult {
    AActor* Actor=nullptr;
    FVector ImpactPoint;
    AActor* GetActor() const { return Actor; }
};
struct FFindFloorResult {
    bool Blocking=false, Walkable=false;
    FHitResult HitResult;
    bool IsWalkableFloor() const { return Blocking && Walkable; }
};
static AActor Other, *Spawned=nullptr;
static FVector CurbCenter, CurbSize;
static int Mode=0, Queries=0, FreshCurb=0, OtherHits=0, LateQueries=0, PrePressQueries=0;
static size_t Sample=0;
static bool Replayed=false, WasClear=false;
struct UShieldbreakMovementComponent'''),
    ('float SprintSpeed = 1000.f;', r'''FFindFloorResult CurrentFloor;
    void FindFloor(const FVector& Pos, FFindFloorResult& R, bool CanUseCache) const {
        ++Queries;
        PrePressQueries += !Replayed;
        LateQueries += WasClear;
        if (CanUseCache) { R=CurrentFloor; return; }
        R={};
        const bool xTop=std::abs(Pos.X-CurbCenter.X)<CurbSize.X/2;
        const double bottom=Pos.Z-GHalf-CurbCenter.Z;
        const bool elevated=std::isfinite(bottom) && bottom >= 37 && bottom <= 43.2;
        if (!xTop || !elevated || GPawn.Falling || Mode==4 || (Mode==10 && Replayed) || (Mode==9 && !WasClear)) return;
        const bool lane=std::abs(Pos.Y-CurbCenter.Y)<CurbSize.Y/2;
        const bool shelf=std::abs(Pos.Y-300)<40;
        if (!lane && !shelf) return;
        R.Blocking=Mode!=5; R.Walkable=Mode!=6;
        R.HitResult.Actor=(shelf || Mode==1 || Mode==3 || (Mode==8 && Sample!=4)) ? &Other : Spawned;
        if (Mode==11) R.HitResult.Actor=nullptr;
        R.HitResult.ImpactPoint={Pos.X, Pos.Y, CurbCenter.Z+(Mode==7 ? 36.5 : (Mode==12 ? std::nan("") : CurbSize.Z))};
        if (R.IsWalkableFloor() && R.HitResult.Actor==&Other) ++OtherHits;
        if (R.IsWalkableFloor() && R.HitResult.Actor && R.HitResult.Actor==Spawned && R.HitResult.Actor->Live) ++FreshCurb;
    }
    float SprintSpeed = 1000.f;'''),
    ('SpawnTestBlock(const FVector&, const FVector&) { ++BlocksSpawned; return NullBlock ? nullptr : &BlockObj; }', 'SpawnTestBlock(const FVector& C, const FVector& S) { ++BlocksSpawned; CurbCenter=C; CurbSize=S; return Spawned=NullBlock ? nullptr : &BlockObj; }'),
    ('GPawn = FPawnState();', '''GPawn = FPawnState();
    GPawn.Y = Sc.Y; Mode=Sc.Mode; Other.N="Curb"; Spawned=nullptr;
    Queries=FreshCurb=OtherHits=LateQueries=PrePressQueries=0; Replayed=WasClear=false; Sample=0;'''),
    ('const FFrame& Fr =', '''Replayed=true; Sample=Next;
            if (Mode==13 && Spawned) Spawned->Live=false;
            const FFrame& Fr ='''),
    ('++Next;', '''auto& Cached=H.PawnObj.MoveObj.CurrentFloor;
            Cached.Blocking=Cached.Walkable=true;
            Cached.HitResult.Actor=Mode==2 ? &Other : Spawned;
            Cached.HitResult.ImpactPoint={GPawn.X,GPawn.Y,40.0};
            ++Next;'''),
    ('H.Now() - H.StepStartTime > 0.5f', 'H.Now() - H.StepStartTime > (Sc.StallHitch ? 0.3f : 0.5f)'),
    ('H.Tick();', 'H.Tick();\n        if (Replayed && GPawn.X>=1042.0) WasClear=true;'),
    ('for (FString& L : H.Lines.V)', r'''std::printf("   MODEL queries=%d curb=%d other=%d prepress=%d afterclear=%d\n", Queries, FreshCurb, OtherHits, PrePressQueries, LateQueries);
    for (FString& L : H.Lines.V)'''),
]:
    main = replace_exact(main, a, b)

scenarios, expect = [], {}
for hz in (30, 60, 120):
    frames = []
    for k in range(1, hz):
        x = -639 + k * 1500 / hz
        if not (-20 <= x < 0):
            frames.append(dict(dt=1/hz, x=x, gap=40.14 if x<0 else .14, v=1500, sl=1, fa=0, en=1, sc=1))
    assert frames[4]['x'] < -20 and frames[4]['x'] > -660
    for origin in (10, 100.9):
        def add(name, rows=frames, verdict='witness', reach=47.4, **kw):
            key=f'{name}_{hz}_{origin}'
            scenarios.append(v['emit'](key, rows, reach, t0=origin, **kw)); expect[key]=(name,verdict)
        add('clean_no_edge',verdict='ok')
        for arm in ('on','off'):
            log=v['parse_log'](root/'inputs'/f'b951fbe-curb40-fps{hz}-{arm}.txt')
            add(f'replay_{arm}',v['frames_from'](log,hz), 'ok' if arm=='on' else 'off',log['reach'])
        add('shelf',y=300)
        lg=v['parse_log'](root/'inputs'/f'b951fbe-curb40-fps{hz}-on.txt')
        add('same_lane',v['frames_from'](lg,hz),mode=1,reach=lg['reach'])
        add('fresh_curb_cached_other',mode=2,verdict='ok')
        add('fresh_other_cached_curb',mode=3)
        add('absent_fresh_cached_curb',mode=4)
        add('nonblocking_fresh',mode=5)
        add('unwalkable_fresh',mode=6)
        add('wrong_impact_height',mode=7)
        add('single_fresh_broad_sample',mode=8,verdict='ok')
        late=[dict(f) for f in frames]; late.insert(next(i for i,f in enumerate(late) if f['x']>=42)+1,dict(frames[4]))
        add('only_fresh_after_clear',late,mode=9)
        add('only_prepress_top',mode=10)
        add('no_hit_actor',mode=11)
        add('nan_hit_height',mode=12)
        add('destroyed_curb',mode=13)
        add('null_spawn',nullblock=1,verdict='spawn')
        height=lambda h: [dict(f,gap=h) if f['x']<0 else f for f in frames]
        add('flat',height(.14),approachgap=.14)
        add('wrong_pawn_height_low',height(36.9),approachgap=36.9)
        add('wrong_pawn_height_high',height(43.1),approachgap=43.1)
        add('nan_pawn_height',height(math.nan))
        add('missing_top', [f for f in frames if f['x']>=0])
        add('early_end', [f for f in frames if f['x']<-200],verdict='early')
        add('press_no_slide',[dict(f,sl=0,en=0,sc=0) for f in frames],verdict='noslide')
        add('zero_press_timeout',stallhitch=1,verdict='time')

(out/'scenarios.txt').write_text(''.join(scenarios))
for key in ('shelf_30_10','same_lane_30_10'):
    (out/f'{key}.txt').write_text(scenarios[list(expect).index(key)])

prefix='FAIL  Curb slide test crossed the 40 cm curb top before clearing its edge'
outcomes={'ok':(4,0),'off':(2,2),'witness':(4,1),'spawn':(0,2),'early':(3,1),'noslide':(1,3),'time':(0,2)}
variant=sys.argv[2]
step=curb if variant=='candidate' else replace_exact(curb, ' && Support.HitResult.GetActor() == CurbActor', '')
if variant not in ('candidate','no_actor'): raise ValueError(variant)
cpp=main.replace('/*@RUNNER@*/',runner).replace('/*@CURB_STEP@*/',step)
assert cpp.count(runner)==cpp.count(step)==1
(out/'cut.cpp').write_bytes(cpp.encode())
raw=''
for name, cmd in [('build',['timeout','10s','g++','-std=c++17','-O0','-Wall','-Wextra','cut.cpp','-o','cut.bin']), ('run',['timeout','3s','./cut.bin','scenarios.txt'])]:
    p=subprocess.run(cmd,cwd=out,capture_output=True,text=True)
    (out/f'{name}.stdout').write_text(p.stdout); (out/f'{name}.stderr').write_text(p.stderr)
    print(shlex.join(cmd), 'exit',p.returncode,flush=True)
    p.check_returncode(); assert not p.stderr
    raw=p.stdout

results=v['parse_out'](raw)
assert list(results)==list(expect)
wrong=[]
for key,(name,verdict) in expect.items():
    r=results[key]; flags=[x.split('  -- ')[0] for x in r['lines'] if x.startswith('FAIL')]
    d={k:int(val) for k,val in (token.split('=') for token in r['lines'][0].removeprefix('MODEL ').split())}
    assert r['finished']==1 and r['presses']==(0 if verdict in ('spawn','time') else 1), (key,r)
    assert d['prepress']==d['afterclear']==0, (key,d)
    if name in ('shelf','same_lane','fresh_other_cached_curb'):
        assert d['curb']==0 and d['other']>0, (key,d)
    if name=='single_fresh_broad_sample': assert d['curb']==1 and d['other']>0, (key,d)
    if verdict in ('ok','off'): assert d['curb']>0, (key,d)
    if verdict=='time': assert not d['queries'] and any('finished in time' in f for f in flags) and any('ran all its checks' in f for f in flags)
    if verdict=='spawn': assert not d['queries'] and any('spawned its 40 cm curb' in f for f in flags)
    ok = (r['passed'],r['failed'])==outcomes[verdict]
    if verdict=='off': ok &= flags==v['OFF_FAILS']
    if verdict=='witness': ok &= flags==[prefix]
    if not ok: wrong.append(key)
    print(key, f"{r['passed']}/{r['failed']}", f"presses={r['presses']}", d, 'OK' if ok else 'FAIL REGRESSION', *flags)
print(f'{variant}: {len(expect)-len(wrong)}/{len(expect)} met expected verdicts; mismatches={wrong}')
if variant=='no_actor':
    assert all(key in wrong and (results[key]['passed'],results[key]['failed'])==(4,0)
               for key,(name,_) in expect.items() if name in ('shelf','same_lane','fresh_other_cached_curb'))
sys.exit(bool(wrong))
