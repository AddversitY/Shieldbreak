"""Same-lane actor substitution. MODEL only, not a UE simulation. Run from exact b744d60 root, output in supplied NEW directory."""
from pathlib import Path
import os, sys, subprocess as sp, runpy, re, shlex, hashlib
assert os.nice(0)==19 and len(os.sched_getaffinity(0))==1
p=Path('docs/playtests/curb_height_witness'); src=Path('Source/Shieldbreak/Test/ShieldbreakSelfTest.cpp')
assert hashlib.sha256(src.read_bytes()).hexdigest()=='8ac635f821af00840bfe73b43ab9bc12df708c6d744cac5eb5039b1bb698d594'
out=Path(sys.argv[1]); out.mkdir()
v=runpy.run_path(str(p/'harness/verify.py')); text=v['load'](src)
# Stub world: two distinct actor instances; one active collider. Downward centre sample at Y=0.
# Use actual SpawnTestBlock input dimensions; the duplicate surface stays fixed at the same coordinates.
# No position, movement, scrape, clock, overlap, runner or scoring edits between paired cases.
m=v['load'](p/'harness/harness_main.inc')
for a,b in [
('AActor BlockObj;', '''AActor BlockObj, Substitute;
    bool Swap = false;
    FVector Center, Size;
    int CurbSamples=0, ReplacementSamples=0;
    void Sample() {
        const FVector P=A->GetActorLocation();
        if (std::abs(P.X-Center.X)>=Size.X/2 || std::abs(P.Y-Center.Y)>=Size.Y/2 || GPawn.Falling) return;
        const double bottom=P.Z-GHalf;
        if (!(bottom >= Center.Z+Size.Z && bottom <= Center.Z+Size.Z+0.25)) return;
        auto* hit=Swap ? &Substitute : &BlockObj;
        if (hit==&BlockObj) ++CurbSamples; else ++ReplacementSamples;
    }'''),
('SpawnTestBlock(const FVector&, const FVector&) { ++BlocksSpawned;', 'SpawnTestBlock(const FVector& C, const FVector& S) { Center=C; Size=S; ++BlocksSpawned;'),
('H.BuildCurb();','H.Swap = Sc.Name.rfind("swap_",0)==0; H.Substitute.N="Other"; H.BuildCurb();'),
('++Next;', 'H.Sample(); ++Next;'),
('for (FString& L : H.Lines.V)',r'''std::printf("   MODEL curb=%d substitute=%d\n",H.CurbSamples,H.ReplacementSamples);
    for (FString& L : H.Lines.V)''')]:
    assert m.count(a)==1,a
    m=m.replace(a,b)
step=v['curb_step'](text); runner=v['runner'](text)
cpp=m.replace('/*@RUNNER@*/',runner).replace('/*@CURB_STEP@*/',step)
assert cpp.count(step)==cpp.count(runner)==1
(out/'lead.cpp').write_text(cpp)
rows=[]; cases=[]
for hz in (30,60,120):
    for arm in ('on','off'):
        lg=v['parse_log'](p/f'inputs/b951fbe-curb40-fps{hz}-{arm}.txt'); fs=v['frames_from'](lg,hz)
        key=f'{hz}_{arm}'; cases.append(key)
        for mode in (('control','swap') if arm=='on' else ('control',)):
            rows.append(v['emit'](mode+'_'+key,fs,lg['reach']))
(out/'input.txt').write_text(''.join(rows))
for label,cmd in [('build',['timeout','10s','nice','-n','19','g++','-std=c++17','-O0','-Wall','-Wextra','lead.cpp','-o','lead.bin']),('raw',['timeout','3s','nice','-n','19','./lead.bin','input.txt'])]:
    x=sp.run(cmd,cwd=out,capture_output=True,text=True);print(out,shlex.join(cmd),'exit',x.returncode,flush=True)
    (out/(label+'.txt')).write_text(x.stdout+x.stderr); x.check_returncode(); assert not x.stderr
res=v['parse_out'](x.stdout); wrong=[]
assert len(res)==len(rows)
for k,r in res.items():
    hit,other=map(int,re.fullmatch(r'MODEL curb=(\d+) substitute=(\d+)',r['lines'][0]).groups()); assert r['finished'] and r['presses']==1
    print(k,'curb',hit,'substitute',other,'pass',r['passed'],'fail',r['failed'])
    if k.startswith('swap_'):
        ref=res[k.replace('swap_', 'control_')]; assert hit==0 and other>0 and ref['lines'][0]==f'MODEL curb={other} substitute=0'
        print('  identical fixture output:',r['lines'][1:]==ref['lines'][1:])
        if r['failed']==0: wrong.append(k)
    else:
        assert hit>0 and other==0 and r['passed']+r['failed']==4
        assert [l.split('  -- ')[0] for l in r['lines'] if l.startswith('FAIL')]==(v['OFF_FAILS'] if k.endswith('off') else [])
print('FALSE GREEN:',wrong); sys.exit(int(bool(wrong)))
