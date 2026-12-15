import importlib.util
import json
from fractions import Fraction
from pathlib import Path
import subprocess
import sys

adapter, fixture = map(lambda p: Path(p).resolve(), sys.argv[1:3])
spec = importlib.util.spec_from_file_location('gpuqa', adapter)
m = importlib.util.module_from_spec(spec)
spec.loader.exec_module(m)
rows = fixture.read_text().splitlines()
late = rows.copy()
sample = json.loads(late[2]); sample['received_utc'] = '2026-12-12T16:00:06.0000001Z'
late[2] = json.dumps(sample)
strict = lambda text: json.loads(text, parse_constant=lambda k: (_ for _ in ()).throw(ValueError(k)))
results = []
def probe(label, want, call):
    try:
        got = call()
    except Exception as e:
        got = (type(e).__name__, str(e)[:250])
    ok = got == want
    results.append(ok)
    print(json.dumps({'case':label, 'want':want, 'actual':got, 'ok':ok}, allow_nan=False))

def verdict(result):
    why = result.get('reasons', [])
    return (result['verdict'], result['scoring'], any(x.startswith('configuration invalid:') for x in why), any('stale sample' in x for x in why))

def refuses(call):
    try:
        call()
    except ValueError as e:
        return 'ValueError' if 'must be a finite number' in str(e) else ('ValueError unexpected', str(e))
    return 'accepted'

def cli(*options):
    p = subprocess.run([sys.executable, '-I', '-B', str(adapter), 'replay', str(fixture), *options], capture_output=True, text=True, timeout=3)
    if p.stderr or not p.stdout:
        return p.returncode, 'not strict JSON', p.stderr
    return p.returncode, *verdict(strict(p.stdout))

active = ('QUIET','eligible',False,False)
stale = ('INVALID','refused',False,True)
config = ('INVALID','refused',True,False)
probe('fresh default', active, lambda: verdict(m.replay(rows)))
probe('stale 5.0000001 default', stale, lambda: verdict(m.replay(late)))
probe('fresh default CLI', (0,*active), cli)
for key, positive in [('gap',15),('age',5),('interval',2)]:
    field = f'max_{key}_s'
    monitor = m.Monitor(gate='keel', require_owner=False)
    default = getattr(monitor, field)
    for label, v in [('huge',10**400),('zero',0),('negative',-1)]:
        wrapper=m.Limit(v, 'misleading-display')
        kw={field:wrapper}
        probe(f'{field} {label} replay fresh', config, lambda: verdict(m.replay(rows, **kw)))
        probe(f'{field} {label} replay stale', config, lambda: verdict(m.replay(late, **kw)))
        probe(f'{field} {label} constructor', 'ValueError', lambda: refuses(lambda: m.Monitor(gate='keel', require_owner=False, **kw)))
        probe(f'{field} {label} assignment', 'ValueError', lambda: refuses(lambda: setattr(monitor, field, wrapper)))
        probe(f'{field} {label} unchanged on rejected assignment', True, lambda: getattr(monitor, field) == default)
        if key == 'age':
            probe(f'{field} {label} snapshot', 'ValueError', lambda: refuses(lambda: m.evaluate_snapshot('{}', sample['received_utc'], gate='keel', require_owner=False, **kw)))
    wrapped=m.Limit(positive, 'misleading-display')
    probe(f'{field} valid wrapper replay', active, lambda: verdict(m.replay(rows, **{field:wrapped})))
    probe(f'{field} valid wrapper still stale', stale, lambda: verdict(m.replay(late, **{field:wrapped})))
    setattr(monitor, field, wrapped)
    probe(f'{field} wrapper copy and exact semantics', (True, True, str(float(positive))), lambda: (getattr(monitor,field) is not wrapped, getattr(monitor,field)==positive, str(getattr(monitor,field))))
    setattr(monitor, field, 0.1+0.2)
    probe(f'{field} shortest-repr float', True, lambda: getattr(monitor,field)==Fraction('0.30000000000000004'))
    flag=f'--max-{key}'
    for token in ('-inf','-Infinity','-nan','-NaN'):
        probe(f'{flag} split {token}', (2,*config), lambda: cli(flag,token))
        probe(f'{flag} joined {token}', (2,*config), lambda: cli(f'{flag}={token}'))
    probe(f'{flag} valid decimal', (0,*active), lambda: cli(flag,f'{positive}.00000000000000001'))

if len(sys.argv) > 3 and sys.argv[3] == 'extended':
    den = 10**sys.int_info.default_max_str_digits
    bound = m.Limit(Fraction(den + 1, den), '1 plus a positive decimal epsilon')
    probe('valid exact decimal wrapper just above interval 1, one digit beyond int display limit', active, lambda: verdict(m.replay(rows, max_interval_s=bound)))
print(f'{sum(results)}/{len(results)} independent cases')
sys.exit(not all(results))
