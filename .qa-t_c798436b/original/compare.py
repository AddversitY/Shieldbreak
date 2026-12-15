"""Compare old and new captures without changing legacy expectations."""
import json
from pathlib import Path
import sys

p = Path(sys.argv[1])

def rows(name):
    return [json.loads(line) for line in (p/name).read_text().splitlines() if line.startswith('{')]

for name in ('original-independent.log','base.log','final.log'):
    print(name, [r['case'] for r in rows(name) if not r['match']])
a,b,c=(rows(n) for n in ('original-independent.log','base.log','final.log'))
assert len(a)==len(b)==len(c)==33
assert [(r['case'],r['expect'],r['actual'],r['match']) for r in a] == [(r['case'],r['expect'],r['actual'],r['match']) for r in b]
assert [(r['case'],r['expect']) for r in b]==[(r['case'],r['expect']) for r in c]
assert sum(r['match'] for r in b)==26 and sum(r['match'] for r in c)==32
assert all(r['match'] for r in c if r['case'].startswith('RED '))
print('original and base: all 33 labels, expectations, actuals and matches agree; all 7 original RED cases match on final')
for scenario in ('100ns-gap','adjacent'):
    r=json.loads((p/'minimum'/f'{scenario}.stdout').read_text())
    print(scenario, r['verdict'],r['scoring'],r['coverage'])
for scenario in ('ok','busy','nan'):
    r=json.loads((p/f'example-{scenario}-final.log').read_text())
    print(scenario,r['verdict'],r['scoring'],r.get('passive'),r.get('busy_count'))
print((p/'minimum/array-gate.stderr').read_text().splitlines()[-1])
