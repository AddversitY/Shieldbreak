"""Generate independent integer-tick journals from a known valid sample shape; run CLI and direct API."""
import datetime as dt
import importlib.util
import json
import pathlib
import subprocess
import sys

base, final, fixture, out = (pathlib.Path(x).resolve() for x in sys.argv[1:])
out.mkdir()
src = [json.loads(x) for x in fixture.read_text().splitlines()]
T = 10_000_000
origin = dt.datetime(2026, 12, 12, 16, tzinfo=dt.timezone.utc)

def stamp(t, zone=0):
    sec, frac = divmod(t, T)
    wall = origin + dt.timedelta(seconds=sec, minutes=zone)
    return wall.strftime('%Y-%m-%dT%H:%M:%S') + f'.{frac:07}' + ('+05:30' if zone else 'Z')

def journal(points, start, end, *, gate='keel', interval=None, zone=0, receipt=None):
    rows = [dict(src[0], utc=stamp(start), gate=gate)]
    for i, p in enumerate(points):
        raw = json.loads(src[1]['raw'])
        a = points[i-1] if i else p-T
        if interval and i == interval[0]:
            a = interval[1]
        raw.update(timestamp_utc=stamp(p, zone), collected_utc=stamp(p), seq=i+1, interval_start_utc=stamp(a))
        r = p if receipt is None or i != receipt[0] else receipt[1]
        rows.append(dict(src[1], received_utc=stamp(r), raw=json.dumps(raw)))
    return rows + [dict(src[-1], utc=stamp(end))]

checks = []
def case(name, rows, exp, cov=None, options=None, reason=None):
    checks.append((name, rows, exp, cov or {}, options or {}, reason))

p = [3, T+7, 2*T+1, 3*T+8]
case('adjacent-offset', journal(p,p[0],p[-1],zone=330), 0, {'uncovered_s':0,'demonstrated_s':3.0000005,'provider_intervals':3})
case('first-hole', journal(p,p[0]-1,p[-1]), 2, {'uncovered_s':1e-7,'demonstrated_s':3.0000005}, reason='(0.0000001s)')
case('end-hole', journal(p,p[0],p[-1]+1), 2, {'uncovered_s':1e-7,'demonstrated_s':3.0000005}, reason='(0.0000001s)')
case('interior-hole', journal(p,p[0],p[-1],interval=(2,p[1]+1)), 2, {'provider_intervals':2,'uncovered_s':0.9999994}, reason='does not equal previous provider timestamp')
case('interior-overlap', journal(p,p[0],p[-1],interval=(2,p[1]-1)), 2, {'provider_intervals':2}, reason='does not equal previous provider timestamp')
rows = journal([p[0],p[1],p[1]+1,p[-1]],p[0],p[-1])
for index in (3,4):
    raw = json.loads(rows[index]['raw'])
    raw.update(query_id='fresh-after-one-tick',seq=index-2)
    rows[index]['raw'] = json.dumps(raw)
case('interior-exact-one-tick-uncovered',rows,2,{'uncovered_s':1e-7,'demonstrated_s':3.0000004,'provider_intervals':2},reason='(0.0000001s)')
case('one-tick-window', journal([5,6],5,6), 0, {'window_s':1e-7,'demonstrated_s':1e-7,'provider_intervals':1})
case('one-tick-reversed-window', journal([5,6],6,5), 2, {'window_s':-1e-7}, reason='empty or reversed')
case('clipped-window', journal(p,p[0]+1,p[-1]-1), 0, {'demonstrated_s':3.0000003,'in_window':2,'outside_window':2})
case('one-tick-backwards', journal([T+6,T+5],T,T+7,interval=(1,T)), 2, reason='duplicate/out-of-order timestamp')
for label, opt in [('gap','max_gap'), ('interval','max_interval')]:
    case(label+'-at-limit', journal([9,T+9],9,T+9),0,options={opt:'1'})
    case(label+'-above-limit', journal([9,T+10],9,T+10),2,options={opt:'1'},reason='1.0000001s')
case('age-at-limit', journal([4,T+4],4,T+4,receipt=(1,2*T+4)),0,options={'max_age':'1'})
case('age-above-limit', journal([4,T+4],4,T+4,receipt=(1,2*T+5)),2,options={'max_age':'1'},reason='1.0000001s')
case('future-at-tolerance', journal([4,T+4],4,T+4,receipt=(1,4)),0)
case('future-above-tolerance', journal([4,T+4],4,T+4,receipt=(1,3)),2,reason='in the future')
case('unsupported-eight-digits', journal([0,T],0,T),2,reason='not ISO-8601')
checks[-1][1][-1]['utc'] = '2026-12-12T16:00:01.00000001Z'
for label, value in [('array',[]),('array-valid-name',['keel']),('object',{}),('object-valid-name',{'gate':'keel'}),('int',10),('float',1.2),('false',False),('null',None),('empty',''),('unknown','other'),('case','Keel'),('space','grip ')]:
    case('gate-'+label, journal([0,T],0,T,gate=value),2,reason='gate/require_owner invalid')
for gate in ('keel','grip'):
    case('allowed-'+gate,journal([0,T],0,T,gate=gate),0)
rows = journal([0,T],0,T)
del rows[0]['gate']
case('gate-absent',rows,2,reason='record keys')
rows = journal([0,T],0,T)
rows[0]['require_owner'] = []
case('gate-valid-owner-array',rows,2,reason='gate/require_owner invalid')
# Decimal configuration and an exactly equal microsecond provider interval.
for label, opt in [('gap','max_gap'), ('interval','max_interval')]:
    for tag, offset, verdict in [('below',-1,0),('equality',0,0),('above',1,2)]:
        end = 3*T//10 + offset
        case('decimal-'+label+'-'+tag,journal([0,end],0,end),verdict,options={opt:'0.3'})
for tag, offset, verdict in [('below',-1,0),('equality',0,0),('above',1,2)]:
    case('decimal-age-'+tag,journal([0,T],0,T,receipt=(1,T+3*T//10+offset)),verdict,options={'max_age':'0.3'})

failed = 0
for version, adapter in [('base',base),('final',final)]:
    spec = importlib.util.spec_from_file_location(version,adapter)
    assert spec is not None and spec.loader is not None
    mod = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(mod)
    target = out / version
    target.mkdir()
    for name, rows, exp, cov, opts, reason in checks:
        text = '\n'.join(map(json.dumps,rows))+'\n'
        path = out / (name + '.jsonl')
        if version == 'base':
            path.write_text(text)
        flags = [y for k,v in opts.items() for y in ('--'+k.replace('_','-'),v)]
        argv = [sys.executable,'-I','-B',str(adapter),'replay',str(path),*flags]
        r = subprocess.run(argv, text=True, capture_output=True, timeout=4)
        (target / (name+'.stdout')).write_text(r.stdout)
        (target / (name+'.stderr')).write_text(r.stderr)
        cli = json.loads(r.stdout) if r.stdout else {}
        try:
            api = mod.replay(text.splitlines(), **{k+'_s':float(v) for k,v in opts.items()})
        except Exception as exc:
            api = {'exception':type(exc).__name__,'detail':str(exc)}
        (target / (name+'.api.json')).write_text(json.dumps(api, indent=1)+'\n')
        wanted = ('QUIET','eligible') if exp == 0 else ('INVALID','refused')
        ok = (r.returncode == exp and not r.stderr and cli == api and
              (cli.get('verdict'),cli.get('scoring')) == wanted and
              all(cli.get('coverage',{}).get(k) == v for k,v in cov.items()) and
              (reason is None or any(reason in s for s in cli.get('reasons',[]))))
        print(json.dumps(dict(version=version,case=name,command=argv,exit=r.returncode,expected=exp,verdict=cli.get('verdict'),coverage={k:cli.get('coverage',{}).get(k) for k in cov},reasons=cli.get('reasons'),api_exception=api.get('exception'),match=ok)))
        failed += version == 'final' and not ok
    for x in ([],{},None,False,42,1.2,b'keel',('keel',),object(),'','Keel','grip ','keel','grip'):
        expected = 'accepted' if type(x) is str and x in ('keel','grip') else 'ValueError'
        try:
            mod.Monitor(gate=x,require_owner=False)
            got = 'accepted'
        except Exception as exc:
            got = type(exc).__name__
        print(json.dumps(dict(version=version,case='Monitor(gate)',gate=repr(x),expected=expected,result=got,match=got==expected)))
        failed += version == 'final' and got != expected
    mark = mod.parse_utc(stamp(p[1],330),'probe')
    eq = mark.isoformat() == '2026-12-12T16:00:01.0000007+00:00'
    print(json.dumps(dict(version=version,case='parse_utc offset roundtrip',observed=mark.isoformat(),match=eq)))
    failed += version == 'final' and not eq
print('final mismatches:',failed)
raise SystemExit(bool(failed))
