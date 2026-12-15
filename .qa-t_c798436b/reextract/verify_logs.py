import collections
import json
import pathlib
import sys

p = pathlib.Path(sys.argv[1])

def rows(name):
    return [json.loads(x) for x in (p/name).read_text().splitlines() if x.startswith('{')]

keys = ('case','expect','actual','match')
o, n = rows('original/final.log'), rows('old84.stdout')
assert len(o) == len(n) == 33
assert [[r[k] for k in keys] for r in o] == [[r[k] for k in keys] for r in n]
print('Old oracle:', len(n), [r['case'] for r in n if not r['match']])
x, y = rows('exact.stdout'), rows('original/exact.log')
assert len(x) == len(y) == 22 and all(a['case']==b['case'] and a['expected']==b['expected'] and a['match'] for a,b in zip(x,y))
print('Exact changed outcomes:', [a['case'] for a,b in zip(x,y) if a['observed']!=b['observed']])
runs = rows('ticks.stdout')
print('Independent counts:', collections.Counter((r['version'],r['match']) for r in runs))
final_bad = {r['case'] for r in runs if r['version']=='final' and not r['match']}
assert final_bad == {f'decimal-{field}-equality' for field in ('gap','interval','age')}
for r in runs:
    if r['case']=='interior-exact-one-tick-uncovered' or r['case'] in final_bad:
        print(r['version'],r['case'],r.get('exit'),r.get('reasons'),r.get('coverage'))
for name in ('run80.stdout','window97.stdout','upstream-ticks.stdout'):
    print(name,(p/name).read_text().splitlines()[-2:])
for name, verdict, count in [('ok','QUIET',0),('busy','BUSY',3),('nan','INVALID',0)]:
    v = json.loads((p/f'passive-{name}.stdout').read_text())
    assert (v['verdict'],v['scoring'],v['passive']['verdict'],v['busy_count']) == ('INVALID','refused',verdict,count)
    print(name,verdict,count)
for case in ('100ns-gap','adjacent','array-gate'):
    assert (p/f'final-{case}.stderr').stat().st_size == 0
assert 'Traceback' in (p/'base-array-gate.stderr').read_text()
