"""Emit two minimal replay journals locally. Usage: python3 -I -B minimum.py OUT"""
import json
from pathlib import Path
import sys

out = Path(sys.argv[1]); out.mkdir()
t0, t1 = '2026-12-12T16:00:00Z', '2026-12-12T16:00:01Z'
start = dict(kind='start', utc=t0, gate='keel', require_owner=False)
end = dict(kind='end', utc=t1)
name = 'pid_91_luid_0x00000000_0x00003ace_phys_0_eng_0_engtype_3D'
row = dict(instance=name, path=f'\\GPU Engine({name})\\Utilization Percentage', value='0', status=0)

def sample(seq, ts, interval_start):
    return dict(kind='sample', received_utc=ts, own_pid=None, own_alive=False, collector_error=None,
                raw=json.dumps(dict(schema='sb-gpu-sample/2', timestamp_utc=ts, collected_utc=ts,
                                    query_id='qa-minimum', seq=seq, interval_start_utc=interval_start,
                                    live_pids=[91], count=1, readings=[row])))

for n, items in {
    'array-gate': [dict(start, gate=[]), end],
    '100ns-gap': [start, sample(1, t0, '2026-12-12T15:59:59Z'), sample(2, t1, '2026-12-12T16:00:00.0000001Z'), end],
    'adjacent': [start, sample(1, t0, '2026-12-12T15:59:59Z'), sample(2, t1, t0), end],
}.items():
    (out / (n + '.jsonl')).write_text(''.join(json.dumps(r)+'\n' for r in items), encoding='utf-8')
