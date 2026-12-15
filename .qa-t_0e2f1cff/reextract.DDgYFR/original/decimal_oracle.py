#!/usr/bin/env python3
"""Independent offline decimal/tick fixtures; no SUT timing helpers in oracle."""
from decimal import Decimal, localcontext
from fractions import Fraction
import importlib.util
import json
import math
from pathlib import Path
import shlex
import subprocess
import sys

adapter, out = map(lambda s: Path(s).resolve(), sys.argv[1:])
out.mkdir()
spec = importlib.util.spec_from_file_location('sut', adapter)
assert spec is not None and spec.loader is not None
m = importlib.util.module_from_spec(spec)
spec.loader.exec_module(m)
N = 10_000_000
BASE = 3_000_000
P = 'pid_316_luid_0x00000000_0x00001234_phys_0_eng_0_engtype_3D'

def stamp(t):
    s, frac = divmod(t, N)
    return f'2026-01-04T02:03:{10+s:02d}.{frac:07d}Z'

def journal(f, ticks):
    end, age = (N, ticks) if f == 'age' else (ticks, 0)
    r = [dict(kind='start', utc=stamp(0), gate='keel', require_owner=False)]
    for seq, when, start, receipt in ((1, 0, -1, 0), (2, end, 0, end+age)):
        data = dict(schema='sb-gpu-sample/2', timestamp_utc=stamp(when), collected_utc=stamp(when),
                    interval_start_utc=stamp(start), query_id='independent-bounds', seq=seq,
                    live_pids=[316], count=1, readings=[dict(instance=P, path=rf'\GPU Engine({P})\Utilization Percentage', value='4', status=0)])
        r.append(dict(kind='sample', received_utc=stamp(receipt), own_pid=None, own_alive=False,
                      collector_error=None, raw=json.dumps(data)))
    r.append(dict(kind='end', utc=stamp(end)))
    return ''.join(json.dumps(line)+'\n' for line in r)

def parse(text):
    def bad(s):
        raise ValueError(s)
    def pairs(seq):
        if len({k for k, v in seq}) != len(seq):
            raise ValueError('duplicate key')
        return dict(seq)
    return json.loads(text, parse_constant=bad, object_pairs_hook=pairs)

cases = {}
def check(label, got, want, duration=None):
    want_rc, config = want
    try:
        res = parse(got['stdout'])
        passed = (got['code'] == want_rc and not got['stderr']
                  and res['verdict'] == ('QUIET' if want_rc == 0 else 'INVALID')
                  and res['scoring'] == ('eligible' if want_rc == 0 else 'refused'))
        if config:
            passed &= res['reasons'][0].startswith('configuration invalid:')
        if want_rc == 0:
            passed &= res['coverage']['provider_intervals'] == 1 and res['coverage']['uncovered_s'] == 0
            passed &= Decimal(str(res['coverage']['demonstrated_s'])) * N == duration
        elif not config and got.get('flag'):
            passed &= any(got['flag'] in r for r in res['reasons'])
    except (KeyError, IndexError, TypeError, ValueError):
        passed = False
    cases[label] = dict(pass_=bool(passed), expected=want, **got)
    print(('PASS' if passed else 'FAIL'), label, f'exit={got["code"]}/{want_rc}', flush=True)

def cli(label, path, args, want, duration=None, flag=None):
    cmd = [sys.executable, '-I', '-B', str(adapter), 'replay', str(path), *args]
    p = subprocess.run(cmd, capture_output=True, text=True, timeout=5)
    check(label, dict(command=shlex.join(cmd), code=p.returncode, stdout=p.stdout, stderr=p.stderr, flag=flag), want, duration)

def api(label, path, key, value, want, duration=None, flag=None):
    try:
        data = m.replay(path.read_text().splitlines(), **{key: value})
        rc = {'QUIET': 0, 'INVALID': 2, 'BUSY': 3}[data['verdict']]
        got = dict(code=rc, stdout=json.dumps(data, allow_nan=False), stderr='')
    except Exception as e:
        got = dict(code=None, stdout='', stderr=f'{type(e).__name__}: {e}')
    check(label, dict(replay_kwarg=f'{key}={value!r}', journal=path.name, flag=flag, **got), want, duration)

def expectation(ticks, v):
    with localcontext() as ctx:
        ctx.prec = 1100
        return (0 if Decimal(ticks) <= Decimal(v)*N else 2, False)

for f in ('interval', 'gap', 'age'):
    key, option = f'max_{f}_s', f'--max-{f}'
    reason = {'interval': 'max_interval', 'gap': 'coverage gap', 'age': 'stale sample'}[f]
    numeric = [('base', '0.3'), ('sci-eq', '03.000E-1'), ('sci-below', '299999999999999999999e-21'),
               ('sci-above', '300000000000000000001e-21'), ('plain-below', '0.299999999999999999999'),
               ('plain-above', '0.300000000000000000001'), ('one-tick-short', '2999999e-7'),
               ('one-tick-long', '3000001e-7'), ('tiny-positive', '1e-999')]
    floats = [('base', 0.3), ('low-float', math.nextafter(0.3, 0)),
              ('high-float', math.nextafter(0.3, 1)), ('sum', 0.1+0.2), ('whole-int', 1), ('tiny', 5e-324)]
    for offset in (-1, 0, 1):
        ticks = BASE + offset
        path = out / f'{f}-{ticks}.jsonl'
        path.write_text(journal(f, ticks))
        duration = N if f == 'age' else ticks
        for name, text in numeric:
            cli(f'{f}/{offset}/cli/{name}', path, [option, text], expectation(ticks, text), duration, reason)
        for name, v in floats:
            api(f'{f}/{offset}/api/{name}', path, key, v, expectation(ticks, repr(v)), duration, reason)
    path = out / f'{f}-{BASE}.jsonl'
    for text in ('NaN', 'inf', '-inf', '0', '-1', '-0.3', '-1e0', '-.3', '1e400', '1e1000',
                 '1e9999999999', '1e-1000', '.3', '+0.3', '0.3 ', '0_3', '٠.٣', '0.3s', '0'*63+'2.0'):
        for style, args in (('separate', [option, text]), ('joined', [option+'='+text])):
            cli(f'{f}/malformed/{style}/{text!r}', path, args, (2, True))
    for name, v in [('nan', float('nan')), ('inf', float('inf')), ('-inf', -float('inf')), ('0', 0),
                    ('-0.0', -0.0), ('negative', -1), ('bool', True), ('none', None), ('string', '0.3'),
                    ('list', [0.3]), ('tuple', (0.3,)), ('dict', {}), ('decimal', Decimal('0.3')),
                    ('fraction', Fraction(3, 10)), ('huge-int', 10**400)]:
        api(f'{f}/malformed/api/{name}', path, key, v, (2, True))
    # The implementation exports Limit and explicitly accepts this exact type. Verify
    # direct construction cannot bypass the documented positivity/range constraints.
    if hasattr(m, 'Limit'):
        for name, v in [('limit-zero', m.Limit(0, '0')), ('limit-negative', m.Limit(-1, '-1')),
                        ('limit-out-of-range', m.Limit(10**400, '1e400'))]:
            api(f'{f}/malformed/api/{name}', path, key, v, (2, True))

(out/'cases.json').write_text(json.dumps(cases, indent=1, allow_nan=False)+'\n')
count = sum(c['pass_'] for c in cases.values())
print(f'{count}/{len(cases)}')
sys.exit(int(count != len(cases)))
