import datetime as t
import json
import sys
from pathlib import Path
for p in sys.argv[1:]:
    d=json.loads(Path(p).read_text())
    print(d['task']['id'], d['task']['status'])
    for e in [e for e in d['events'] if e['kind']=='scheduled'][-1:]:
        print(t.datetime.fromtimestamp(e['payload']['scheduled_until']).astimezone().isoformat(),e['payload']['reason'])
    print('latest run',d['runs'][-1]['id'],d['runs'][-1]['summary'])
