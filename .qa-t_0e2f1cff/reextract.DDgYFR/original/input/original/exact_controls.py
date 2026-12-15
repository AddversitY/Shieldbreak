"""Independent offline adapter probes. Only collector payloads are substituted.
Run: python3 -I -B exact_controls.py <adapter> <fresh-output-dir>
"""
import datetime as dt
import hashlib
import importlib.util
import json
import os
from pathlib import Path
import subprocess
import sys
from unittest.mock import patch

adapter, out = (Path(p).resolve() for p in sys.argv[1:])
out.mkdir()
spec = importlib.util.spec_from_file_location('candidate', adapter)
g = importlib.util.module_from_spec(spec)
spec.loader.exec_module(g)
t0 = dt.datetime(2026, 12, 12, 16, tzinfo=dt.timezone.utc)

def at(s):
    return t0 + dt.timedelta(seconds=s)

def counter(pid, load, eng=0):
    name = f'pid_{pid}_luid_0x00000000_0x00003ace_phys_0_eng_{eng}_engtype_3D'
    return dict(instance=name, path=f'\\GPU Engine({name})\\Utilization Percentage', value=load, status=0)

def payload(i, rows, live, *, schema=2, begin=None, query='qa-local-65f7'):
    result = dict(schema=f'sb-gpu-sample/{schema}', readings=rows, count=len(rows),
                  timestamp_utc=at(i).isoformat(), collected_utc=at(i).isoformat())
    if schema == 2:
        result.update(interval_start_utc=at(i - 1 if begin is None else begin).isoformat(),
                      query_id=query, seq=i+1, live_pids=live)
    return result

checks = []

def verify(name, expected, observed, detail):
    ok = observed == expected
    checks.append(ok)
    print(json.dumps(dict(case=name, expected=expected, observed=observed, match=ok, detail=detail), allow_nan=False))

def window_sig(r):
    c = r['coverage']
    return (r['verdict'], r['scoring'], r['passive']['verdict'], c['demonstrated_s'],
            c['uncovered_s'], c['proven_exits'], c['unknown_churn'], c['owner_attributed'], r['busy_count'])

with subprocess.Popen([sys.executable, '-I', '-B', '-c', 'import sys;sys.stdin.buffer.read(1)'], stdin=subprocess.PIPE) as child:
    owner = g.OwnedChild(child)
    # Synthetic external PIDs; a real, inert local child is the only process sampled as owner.
    def chain(*, gate='keel', losing_pid=False, unknown=False, gapped=False, one=False,
              schema=2, asserted=False, load='4', right=20, proof_tick=False):
        monitor = g.Monitor(gate=gate, require_owner=True)
        for i in ([10] if one else range(21)):
            rows = [counter(child.pid, '99', i % 2), counter(91, '6'), counter(91, load, 1)]
            live = [child.pid, 91]
            if losing_pid and (i < 5 or unknown):
                live.append(92)
                if i < 5:
                    rows.append(counter(92, '0.125'))
            doc = payload(i, rows, live, schema=schema, query='qa-fresh-65f7' if gapped and i >= 10 else 'qa-local-65f7')
            if proof_tick and i == 10:
                doc['interval_start_utc'] = at(9).strftime('%Y-%m-%dT%H:%M:%S') + '.0000001Z'
            raw = json.dumps(doc)
            if asserted:
                monitor.add(raw, at(i), child.pid)
            else:
                with patch.object(g, 'collect', return_value=(raw, None, at(i))):
                    sample = monitor.sample(owner)
                assert sample['owner_proof'] == 'live-child' and sample['own_gpu_max'] == 99
        return monitor.finish(at(0), at(right))

    for label, kwargs, expect in [
        ('covered 20s; live owner 99%; proven external departure', dict(losing_pid=True), ('QUIET','eligible','QUIET',20,0,1,0,21,0)),
        ('same dropped instance; PID still present', dict(losing_pid=True, unknown=True), ('INVALID','refused','QUIET',20,0,0,1,21,0)),
        ('otherwise covered; caller asserts genuine PID', dict(asserted=True), ('INVALID','refused','QUIET',20,0,0,0,21,0)),
        ('gapped 20s; midpoint new query with unbracketed priming', dict(gapped=True), ('INVALID','refused','QUIET',19,1,0,0,21,0)),
        ('lone v2 point in 20s; no predecessor', dict(one=True), ('INVALID','refused','QUIET',0,20,0,0,1,0)),
        ('21 v1 points still only passive diagnostics', dict(schema=1), ('INVALID','refused','QUIET',0,20,0,0,21,0)),
        ('end beyond last sample by 1ms', dict(right=20.001), ('INVALID','refused','QUIET',20,0.001,0,0,21,0)),
        ('Grip exact 6+4 stays quiet', dict(gate='grip'), ('QUIET','eligible','QUIET',20,0,0,0,21,0)),
        ('Grip 6+4.000001 busy', dict(gate='grip', load='4.000001'), ('BUSY','eligible','BUSY',20,0,0,0,21,21)),
        ('Keel 6+10 at per-engine boundary stays quiet', dict(load='10'), ('QUIET','eligible','QUIET',20,0,0,0,21,0)),
        ('Keel per-engine 10.000001 busy', dict(load='10.000001'), ('BUSY','eligible','BUSY',20,0,0,0,21,21)),
    ]:
        r = chain(**kwargs)
        verify(label, expect, window_sig(r), dict(reasons=r['reasons'], peak=r['peak_external'], sum=r['peak_external_sum']))
    r = chain(proof_tick=True)
    verify('100 ns break: interval start does not exactly equal previous provider timestamp', ('INVALID','refused'),
           (r['verdict'],r['scoring']), r)
    child.stdin.close()
    child.wait(timeout=2)


def cli_case(label, name, records, expected, *, opts=(), test=None):
    journal = out / (name + '.jsonl')
    journal.write_bytes(records if isinstance(records, bytes) else ''.join(json.dumps(r)+'\n' for r in records).encode())
    command = [sys.executable, '-I', '-B', str(adapter), 'replay', str(journal), *opts]
    p = subprocess.run(command, text=True, capture_output=True, timeout=5)
    (out / (name+'.stdout')).write_text(p.stdout)
    (out / (name+'.stderr')).write_text(p.stderr)
    try:
        result = json.loads(p.stdout, parse_constant=lambda c: (_ for _ in ()).throw(ValueError(c)))
    except ValueError:
        result = {}
    verify(label, (expected, 'INVALID', 'refused', False, True),
           (p.returncode, result.get('verdict'), result.get('scoring'), 'Traceback' in p.stderr,
            bool(result.get('reasons')) and (test is None or bool(test(result)))),
           dict(argv=command, result=result, stderr=p.stderr))

head = dict(kind='start', utc=at(0).isoformat(), gate='keel', require_owner=False)
end = dict(kind='end', utc=at(1).isoformat())

def sample(i, doc, **updates):
    return dict(dict(kind='sample', received_utc=at(i).isoformat(), raw=json.dumps(doc), own_pid=None,
                     own_alive=False, collector_error=None), **updates)

hot = [sample(i,payload(i,[counter(91,'99'),counter(93,'1')],[91,93]), own_pid=91, own_alive=True) for i in (0,1)]
cli_case('fully shaped and covered forged owner: refused; hot PID remains BUSY in evidence', 'forged',
         [head,*hot,end], 2, test=lambda r: r['busy_count']==2 and {b['pid'] for b in r['busy_evidence']} == {91}
         and 'journal line 2 claims' in r['reasons'][0])
cli_case('NaN CLI gap', 'nan', [head,end], 2, opts=('--max-gap','nan'))
cli_case('null journal line', 'null', [None,end], 2)
cli_case('fully shaped start with array gate', 'array-gate', [dict(head,gate=[]),end], 2)
cli_case('malformed UTF-8', 'encoding', b'\xff\n', 2)
for k in ('max_age_s', 'max_gap_s', 'max_interval_s'):
    try:
        g.Monitor(gate='keel',require_owner=False,**{k:float('nan')})
    except ValueError:
        verify('Monitor rejects NaN '+k, True, True, None)
    else:
        verify('Monitor rejects NaN '+k, True, False, None)

m = g.Monitor(gate='keel',require_owner=False,raw_dir=out/'raw')
bad = r'not JSON \\QA65F7-HOST\share C:\Users\QA65F7-USER\file'
hotdoc = json.dumps(payload(1,[counter(91,'17'),counter(93,'NaN')],[91,93]))
with patch.dict(os.environ, {'COMPUTERNAME':'QA65F7-HOST','USERNAME':'QA65F7-USER'}):
    for i, raw in enumerate((bad,hotdoc)):
        r = m.add(raw,at(i))
        doc = json.loads(Path(r['raw_kept']).read_text())
        body = doc['raw_redacted']
        verify('malformed snapshot retained '+str(i), ('INVALID',True,True, i),
               (r['verdict'],hashlib.sha256(body.encode()).hexdigest()==doc['sha256_redacted'],
                (body==hotdoc if i else 'QA65F7-' not in body and '<host>' in body and '<user>' in body),
                len(r['busy_evidence'])), r)

print(f'{sum(checks)}/{len(checks)} matched')
sys.exit(not all(checks))
