import collections, csv, datetime, hashlib, json, math, re, sys
from pathlib import Path

p = Path(sys.argv[1]); raw = p.read_bytes()
rows = list(csv.reader(raw.decode('utf-8-sig').splitlines()))
header = next((r for r in rows if r and r[0].startswith('(PDH-CSV')), None)
if header is None:
    print(json.dumps({'sha256': hashlib.sha256(raw).hexdigest(), 'error': 'missing PDH-CSV header', 'data_rows': 0, 'stdout_bytes': len(raw)}))
    sys.exit(2)
cols = header[1:]
keys = [re.sub(r'^\\\\[^\\]*', '', c).casefold() for c in cols]
assert all(re.fullmatch(r'\\gpu engine\(pid_\d+_.*\)\\utilization percentage', c) for c in keys)
report = {'sha256': hashlib.sha256(raw).hexdigest(), 'counter_columns': len(cols), 'unique_columns': len(set(keys)), 'data_rows': [], 'non_counter_tail': []}
prior = None
for r in rows[rows.index(header)+1:]:
    if not r: continue
    if not re.match(r'^\d\d/\d\d/\d{4} ', r[0]):
        if len(r)==1: report['non_counter_tail'].append(r[0]); continue
        raise ValueError('unexpected CSV record')
    ts = datetime.datetime.strptime(r[0], '%m/%d/%Y %H:%M:%S.%f')
    vals = [float(v) if v.strip() else math.nan for v in r[1:]]
    finite = [v for v in vals if math.isfinite(v)]
    report['data_rows'].append({'provider_local_timestamp': ts.isoformat(), 'delta_s': None if prior is None else (ts-prior).total_seconds(), 'value_columns': len(vals), 'finite_values': len(finite), 'in_range': sum(0 <= v <= 100 for v in finite), 'max': max(finite, default=None), 'sum': math.fsum(finite)})
    prior = ts
print(json.dumps(report, indent=2))
sys.exit(0 if len(cols)==len(set(keys))>0 and len(report['data_rows'])==3 and all(row['value_columns']==row['finite_values']==row['in_range']==len(cols) and (row['delta_s'] is None or row['delta_s']>0) for row in report['data_rows']) else 2)
