"""Offline controls: python3 -I -B independent.py /absolute/path/to/gpu_samples.py"""
import datetime as dt
import hashlib
import importlib.util
import json
import os
from pathlib import Path
import subprocess
import sys
import tempfile
from unittest.mock import patch

adapter = Path(sys.argv[1]).resolve()
spec = importlib.util.spec_from_file_location('adapter', adapter)
g = importlib.util.module_from_spec(spec)
spec.loader.exec_module(g)
t0 = dt.datetime(2026, 12, 12, 12, tzinfo=dt.timezone.utc)
own = 42

def time(s):
    return t0 + dt.timedelta(seconds=s)

def row(pid, value='0', eng=0):
    name = f'pid_{pid}_luid_0x00000000_0x00001234_phys_0_eng_{eng}_engtype_3D'
    return {'path': f'\\gpu engine({name})\\utilization percentage', 'instance': name, 'value': value, 'status': 0}

def doc(rows, ts=0):
    return dict(schema='sb-gpu-sample/1', timestamp_utc=time(ts).isoformat(), collected_utc=time(ts).isoformat(), count=len(rows), readings=rows)

def raw(rows, ts=0):
    return json.dumps(doc(rows, ts))

checks = []

def check(label, expect, actual, detail=None):
    if isinstance(actual, dict):
        detail = {k: actual[k] for k in ('reasons','busy_evidence','coverage') if k in actual}
        actual = actual['verdict']
    checks.append(actual == expect)
    print(json.dumps(dict(case=label, expect=expect, actual=actual, match=checks[-1], detail=detail)))

def eval(s, gate='keel', pid=own, age=0):
    return g.evaluate_snapshot(s, time(age), pid, gate=gate, require_owner=True)

check('no collector document', 'INVALID', eval(''))
check('empty rows', 'INVALID', eval(raw([])))
check('missing row count mismatch', 'INVALID', eval(json.dumps(dict(doc([row(own), row(420)]), count=3))))
check('missing field', 'INVALID', eval(raw([row(own), {k:v for k,v in row(420).items() if k != 'status'}])))
check('bad instance key', 'INVALID', eval(raw([row(own), row('oops', '99')])))
check('bad top-level schema', 'INVALID', eval(json.dumps(dict(doc([row(own), row(420)]), schema='unknown'))))
check('duplicate instance', 'INVALID', eval(raw([row(own), row(420), row(420)])))
check('NaN plus independently valid busy row', 'INVALID', eval(raw([row(own), row(420,'11'), row(421,'NaN')])))
check('PID prefix does not exempt 420', 'BUSY', eval(raw([row(own, '99'), row(420, '11')])))
check('absent exact PID with prefix match', 'INVALID', eval(raw([row(420)])))
check('owner-only', 'INVALID', eval(raw([row(own)])))
check('unverified pid', 'INVALID', eval(raw([row(own), row(420)]), pid=None))
check('stale', 'INVALID', eval(raw([row(own), row(420)]), age=5.001))
check('Keel just above boundary', 'BUSY', eval(raw([row(own), row(420,'10.000001')])))
check('Keel per-engine, not sum', 'QUIET', eval(raw([row(own), row(420,'10'), row(421,'1')])))
check('Grip exactly 10 sum', 'QUIET', eval(raw([row(own), row(420,'6.25'), row(421,'3.75')]), 'grip'))
check('Grip just above 10 sum', 'BUSY', eval(raw([row(own), row(420,'6.25'), row(421,'3.750001')]), 'grip'))

def window(label, expect, samples, start, end):
    mon = g.Monitor(gate='keel', require_owner=True)
    for ts, rows in samples:
        mon.add(raw(rows,ts), time(ts), own)
    check(label, expect, mon.finish(time(start),time(end)))

ok = [row(own), row(420)]
window('no data', 'INVALID', [], 0, 1)
window('out of window', 'INVALID', [(0,ok)], 1, 11)
window('reversed', 'INVALID', [(0,ok)], 1, 0)
window('duplicate timestamps', 'INVALID', [(0,ok),(0,ok)], 0, 1)
window('gap over configured max', 'INVALID', [(0,ok),(16,ok)], 0, 16)
window('late owner', 'INVALID', [(0,[row(420)]),(1,ok)], 0, 1)
window('valid owner-engine and external-PID churn', 'QUIET', [(0,ok),(1,[row(own,eng=2),row(420),row(421)]),(2,ok)], 0, 2)
window('RED one valid point does not cover a 20s scored window', 'INVALID', [(10,ok)], 0, 20)
window('RED external hot engine drops but self-count decreases consistently', 'INVALID', [(0,[*ok,row(421)]),(1,ok),(2,[*ok,row(421)])], 0, 2)
check('RED contradictory duplicate external value key', 'INVALID', eval(raw([row(own),row(420)]).replace(json.dumps(row(420)), json.dumps(row(420)).replace('"value": "0"','"value": "99", "value": "0"'))))

class Lookalike:
    pid = 420
    def poll(self):
        return None
try:
    fake_owner = g.OwnedChild(Lookalike())
except ValueError:
    check('RED owner without a Popen', 'REJECTED', 'REJECTED')
else:
    m = g.Monitor(gate='keel', require_owner=True)
    with patch.object(g, 'collect', return_value=(raw([row(420,'99'),row(421)]), None, time(0))):
        result = m.sample(fake_owner)
    check('RED owner without a Popen', 'REJECTED', result)

with tempfile.TemporaryDirectory(dir=Path(__file__).resolve().parent) as name:
    p = Path(name)
    with patch.dict(os.environ, {'COMPUTERNAME':'QA-PROBE-HOST', 'USERNAME':'QA_PROBE_USER'}):
        m = g.Monitor(gate='keel', require_owner=True, raw_dir=str(p / 'raw'))
        bad = r'bad payload \\QA-PROBE-HOST\private C:\Users\QA_PROBE_USER\data'
        r1 = m.add(bad,time(0),own)
        r2 = m.add(raw([row(own),row(420,'11')],1),time(1),own)
        docs = [json.loads(Path(r['raw_kept']).read_text()) for r in (r1,r2)]
        check('BUSY and INVALID raw files and exact redacted hashes','OK','OK' if all(d['sha256_redacted']==hashlib.sha256(d['raw_redacted'].encode()).hexdigest() for d in docs) and docs[1]['raw_redacted']==raw([row(own),row(420,'11')],1) and len(list((p/'raw').glob('*.json')))==2 else 'FAILED')
        check('redacted body and useful invalid diagnostic','OK','OK' if not any(x in json.dumps(docs) for x in ('QA-PROBE-HOST','QA_PROBE_USER')) and 'not one JSON' in docs[0]['reasons'][0] else 'FAILED')
    journal = p / 'journal.jsonl'
    def run_cli(label, expected, records, extra=()):
        journal.write_text(''.join(json.dumps(d)+'\n' for d in records))
        proc = subprocess.run([sys.executable, '-I','-B',str(adapter),'replay',str(journal),*extra], capture_output=True, text=True, timeout=5)
        check(label, expected, proc.returncode, dict(stdout=proc.stdout, stderr=proc.stderr.replace(str(journal),'journal.jsonl')))
    def rec(ts, rows, **kw):
        return dict(kind='sample', received_utc=time(ts).isoformat(), raw=raw(rows,ts), **kw)
    head = dict(kind='start', gate='keel', require_owner=False, utc=time(0).isoformat())
    end = dict(kind='end', utc=time(16).isoformat())
    run_cli('RED NaN max-gap disables 16s gap rejection', 2,[head,rec(0,ok),rec(16,ok),end], ('--max-gap','nan'))
    run_cli('RED non-object journal: INVALID diagnostics, not traceback', 2,[None,rec(0,ok),end])
    run_cli('RED CLI cannot claim an owned PID in replay of ownerless watch', 2, [head,rec(0,[row(420,'99'),row(421)],own_pid=420,own_alive=True),dict(end,utc=time(1).isoformat())])

print(f'{sum(checks)}/{len(checks)} matched')
sys.exit(0 if all(checks) else 1)
