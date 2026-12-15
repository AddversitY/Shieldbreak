#!/usr/bin/env python3
# Probe exact candidate API with one fixed synthetic interval journal.
import importlib.util
import json
from pathlib import Path
import sys

adapter, fixture = map(Path, sys.argv[1:])
spec = importlib.util.spec_from_file_location('sut', adapter.resolve())
assert spec is not None and spec.loader is not None
m = importlib.util.module_from_spec(spec)
spec.loader.exec_module(m)
rows = fixture.read_text().splitlines()
late = json.loads(rows[2]); late['received_utc'] = '2026-12-12T16:00:06.0000001Z'
rows[2] = json.dumps(late)
for label, kw in [('default', {}), ('int_age_10pow400', {'max_age_s':10**400}),
                  ('limit_age_10pow400', {'max_age_s':m.Limit(10**400, '1e400')}),
                  ('limit_interval_10pow400', {'max_interval_s':m.Limit(10**400, '1e400')})]:
    try:
        r = m.replay(rows, **kw)
        print(label, json.dumps({k:r[k] for k in ('verdict', 'scoring', 'reasons')}, allow_nan=False))
    except Exception as e:
        print(label, type(e).__name__, str(e))
