"""Independent one-second matrix; offline synthesized sb/2, never a live collector."""
import importlib.util
import json
import sys
from fractions import Fraction
from pathlib import Path


def load(path, name):
    spec = importlib.util.spec_from_file_location(name, path)
    mod = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(mod)
    return mod


digit_guard = sys.get_int_max_str_digits()
m = load(sys.argv[1], 'candidate')
base = load(sys.argv[2], 'base')
fixtures = list(map(json.loads, Path(sys.argv[3]).read_text().splitlines()))
checks = []
poison = 'UNTRUSTED-PRETENDS-10000s\n' * 12


def check(label, actual, expected):
    good = actual == expected
    checks.append(good)
    print(json.dumps(dict(case=label, got=actual, want=expected, pass_=good), allow_nan=False))


def monitor(mod=m, **kw):
    return mod.Monitor(gate='keel', require_owner=False, **kw)


def stamp(seconds, ticks=0):
    return f'2026-12-12T16:00:{seconds:02d}.{ticks:07d}Z'


def journal(age_ticks=0):
    rows = json.loads(json.dumps(fixtures))
    rows[2]['received_utc'] = stamp(1 + age_ticks // 10_000_000, age_ticks % 10_000_000)
    return rows


def replay(rows, **kw):
    return m.replay([json.dumps(r) for r in rows], **kw)


def verdict(res, timing, display=None):
    json.dumps(res, allow_nan=False)
    why = res['reasons']
    matched = [r for r in why if timing in r]
    return (res['verdict'], res['scoring'], any('configuration invalid:' in r for r in why),
            bool(matched), bool(display and any(display+'s' in r for r in matched)), 'UNTRUSTED-PRETENDS-10000s' not in json.dumps(res))


def assigned(mon, rows):
    def at(s):
        return m.parse_utc(s, 'fixture')
    for row in rows[1:-1]:
        mon.add(row['raw'], at(row['received_utc']))
    return mon.finish(at(rows[0]['utc']), at(rows[-1]['utc']))


def rejection(fn):
    try:
        fn()
    except ValueError as exc:
        return 'must be a finite number' in str(exc) and 'UNTRUSTED' not in str(exc)
    return False


for key, timing, default in [('interval','max_interval','2.0'), ('gap','coverage gap','15.0'), ('age','stale sample','5.0')]:
    field = f'max_{key}_s'
    rows = journal(10_000_000 if key == 'age' else 0)
    stale = journal(50_000_001)
    check(key+'/default', str(getattr(monitor(),field)), default)
    for value in (1, 15, 0.3, 0.1+0.2, 5e-324, '1e-999', '0.3000000000000000000001', '1.0000000000000001', '17976931348623157e292'):
        def normal(mod):
            try:
                wrapped = mod.limit_from_text(field, value) if isinstance(value, str) else value
                return str(getattr(monitor(mod, **{field: wrapped}), field))
            except ValueError as exc:
                return str(exc)
        check(f'{key}/normal/{value}', normal(m), normal(base))
    for power in (4299, 4300, 4301):
        d = 10**power
        for offset in (-1, 0, 1):
            # Decimal-string oracle from the known decimal expansion, no SUT digit helpers or floats.
            expected_display = { -1: '9.' + '9'*16 + f'...({power} digits)e-1', 0: '1.0',
                                  1: '1.' + '0'*16 + f'...({power+1} digits)e0'}[offset]
            q = Fraction(d+offset, d)
            wrapped = m.Limit(q, poison)
            kw = {field: wrapped}
            ident = f'{key}/{power}/{offset:+}'
            new = monitor(**kw)
            mon = monitor()
            setattr(mon,field,wrapped)
            for label, obj in [('constructor',new),('assignment',mon)]:
                got = getattr(obj,field)
                check(ident+'/'+label, [got == q, got is not wrapped, len(str(got)) < 80, str(got)], [True,True,True,expected_display])
            want = ('INVALID','refused',False,True,True,True) if offset < 0 else ('QUIET','eligible',False,False,False,True)
            for label, res in [('assigned-window',assigned(mon,rows)),('replay',replay(rows,**kw))]:
                check(ident+'/'+label, verdict(res,timing,expected_display),want)
                if offset >= 0:
                    check(ident+'/'+label+'/coverage', [res['coverage']['provider_intervals'],res['coverage']['uncovered_s'],res['coverage']['demonstrated_s']], [1,0,1])
            check(ident+'/stale', verdict(replay(stale,**kw),'stale sample')[:4],('INVALID','refused',False,True))
    for label, bad in [('wrapped-third',m.Limit(Fraction(1,3),poison)), ('wrapped-zero',m.Limit(0,poison)),
                       ('wrapped-huge',m.Limit(10**400,poison)), ('negative',m.Limit(Fraction(-1,10**4301),poison)),
                       ('raw-fraction',Fraction(1,2)), ('unsupported-bool',True), ('unsupported-long-cli-text','1.'+'0'*4299+'1')]:
        kw = {field:bad}
        mon = monitor()
        old = getattr(mon,field)
        check(f'{key}/{label}/constructor',rejection(lambda: monitor(**kw)),True)
        check(f'{key}/{label}/assignment',[rejection(lambda: setattr(mon,field,bad)),getattr(mon,field) is old],[True,True])
        for name, rs in [('fresh',rows),('stale',stale)]:
            check(f'{key}/{label}/{name}',verdict(replay(rs,**kw),timing)[:3],('INVALID','refused',True))
check('interpreter digit guard unchanged',sys.get_int_max_str_digits(),digit_guard)
print(f'{sum(checks)}/{len(checks)} independent checks; initial digit guard {digit_guard}')
sys.exit(not all(checks))
