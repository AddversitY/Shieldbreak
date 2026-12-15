import collections,hashlib,os,re,sys,subprocess as sp
from pathlib import Path
D=Path(__file__).parent; e=D/'engine/out'; q=D/'qa2/out'
assert os.nice(0)==19 and len(os.sched_getaffinity(0))==1
f=Path('Source/Shieldbreak/Test/ShieldbreakSelfTest.cpp'); s=f.read_bytes(); b=(D/'base.cpp').read_bytes()
# Remove only the 4 changed hunk fragments; compare the rest, including runner and all scoring bytes.
B=b.splitlines(keepends=True); C=s.splitlines(keepends=True)
for i,v in enumerate(C,1):
    if any(t in v for t in [b'S->bCurb = SpawnTestBlock',b'bool bCurb = false',b'if (!S->bCurb)',b'// Traversal witness:',b'// Only reported when it fails']): print('fragment',i,v.strip())
idx=[i for i,x in enumerate(C) if b'bool bCurb = false' in x or b'if (!S->bCurb)' in x]
assert len(idx)==2
C[5162]=C[5162].replace(b'S->bCurb = ',b'').replace(b' != nullptr;',b';'); del C[5257:5263]; del C[5227:5234]
for i in reversed(idx): del C[i]
assert B==C
print('Bytes unchanged outside witness edits: runner, phase/press, camera/filter, 8s/MinChecks 4, four checks, timings and thresholds')
print('source SHA256s',hashlib.sha256(b).hexdigest(),hashlib.sha256(s).hexdigest())
for n in ['runner','curb']:
    start,end=(b'\tif (StepIndex >= 0 && Steps.IsValidIndex(StepIndex))',b'\n}\n\nvoid AShieldbreakSelfTest::Finish()') if n=='runner' else (b'\t{\n\t\tstruct FCurbSlide\n',b'}, 8.f, 4 });\n\t}\n')
    a=s.index(start);z=s.index(end,a)+(len(end) if n=='curb' else 0);cut=s[a:z]
    for path in [e/'cand.cpp',q/'candidate.cpp',D/'support/lead.cpp']:assert path.read_bytes().count(cut)==1
    print(n,'verbatim all three',hashlib.sha256(cut).hexdigest())
assert (D/'qa2/minimum.out').read_bytes()==(D/'qa/qa-minimum.out').read_bytes()
for a in ['candidate.run.txt','mutant.run.txt']:
    assert (q/a).read_bytes().splitlines()[1:]==(D/'qa/qa-independent-v2'/a).read_bytes().splitlines()[1:]
print('QA minimum byte identical, candidate and mutant outputs identical excluding path-bearing command')
for a in ['base','cand','m1_no_witness_check']:
    results=collections.defaultdict(collections.Counter)
    for sc in (e/(a+'.out.txt')).read_text().split('== ')[1:]:
        name=sc.split('@')[0]; key=tuple(map(int,re.search(r'presses=(\d+).*finished=1 passed=(\d+) failed=(\d+)',sc).groups()))
        results[name][key]+=1
        if a=='cand' and name.endswith('_off'):
            assert [l.strip().split('  -- ')[0] for l in sc.splitlines() if l.startswith('   FAIL')]==['FAIL  One crouch over a 40 cm curb is one slide: one start, one scrape, never airborne','FAIL  ...down on the lower floor within a frame of clearing the edge, still sliding, keeping its speed']
    assert len(results)==60 and all(sum(c.values())==6 for c in results.values())
    print(a,'(presses,passes,failures):count',len(results),'x6 origins')
    for k,v in results.items():
        if a=='cand' or k.startswith('flat_'): print(k,dict(v))
        if k.startswith('flat_'):assert v=={(1,4,int(a=='cand')):6}
print('audit OK')
