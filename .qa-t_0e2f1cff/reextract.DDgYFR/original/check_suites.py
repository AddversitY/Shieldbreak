from collections import Counter
import json
from pathlib import Path
import sys

q = Path(sys.argv[1]); s = q/'suites'; old=q/'input'
def load(path):
    return json.loads(path.read_text(), parse_constant=lambda x: (_ for _ in ()).throw(ValueError(x)))
def rows(path):
    return [json.loads(l) for l in path.read_text().splitlines() if l.startswith('{')]
keys = ('case','expect','actual','match')
a,b=rows(old/'old84.stdout'),rows(s/'old84.stdout')
assert len(a)==len(b)==33 and [[r[k] for k in keys] for r in a]==[[r[k] for k in keys] for r in b]
assert sum(r['match'] for r in b)==32
print('#84 all 33 tuples unchanged; mismatch:',[r['case'] for r in b if not r['match']])
a,b=rows(old/'exact.stdout'),rows(s/'exact104.stdout')
assert len(a)==len(b)==22 and [[r,k['case'],k['expected']] for r,k in enumerate(a)]==[[r,k['case'],k['expected']] for r,k in enumerate(b)]
assert all(r['match'] for r in b)
print('#104 22/22; changed observed results:', [a['case'] for a,b in zip(a,b) if a['observed']!=b['observed']])
for name, want in [('qa112red',56),('qa112',59)]:
    a=[r for r in rows(s/f'{name}.stdout') if r['version']=='final']
    assert len(a)==59 and sum(r['match'] for r in a)==want
    print(name, want, '/59 fail:',[r['case'] for r in a if not r['match']])
    hole=next(r for r in a if r['case']=='interior-exact-one-tick-uncovered')
    assert hole['coverage']['uncovered_s']==0.0000001
for name, count in [('tick39', '39/39'),('run80','80/80'),('window97','97/97'),('engine234','234/234')]:
    text=(s/f'{name}.stdout').read_text()
    assert count in text
    print(name, text.splitlines()[-1])
for name,status,n in [('ok','QUIET',0),('busy','BUSY',3),('nan','INVALID',0)]:
    r=load(s/f'passive-{name}.stdout')
    assert (r['verdict'],r['scoring'],r['passive']['verdict'],r['busy_count'])==('INVALID','refused',status,n)
    print('passive',name,status,n)
for name,status in [('100ns-gap','INVALID'),('adjacent','QUIET'),('array-gate','INVALID')]:
    r=load(s/f'minimum-{name}.stdout')
    assert r['verdict']==status and not (s/f'minimum-{name}.stderr').stat().st_size
    print('minimum',name,status,r['reasons'])
for f in ('interval','gap','age'):
    for prefix, v in [('old','QUIET'),('red','INVALID'),('green','QUIET')]:
        r=load(s/f'{prefix}-{f}.stdout')
        assert r['verdict']==v and not (s/f'{prefix}-{f}.stderr').stat().st_size
print('Default coverage gap/interval (green):', load(s/'minimum-adjacent.stdout')['coverage']['gap_limit_s'],load(s/'minimum-adjacent.stdout')['coverage']['interval_limit_s'])
