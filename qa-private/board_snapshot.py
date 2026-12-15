import json, sys
from pathlib import Path
for name in sys.argv[1:]:
    data=json.loads(Path(name).read_text())
    t=data['task']; print({k:t.get(k) for k in ('id','status','current_run_id','scheduled_until')})
    for r in data['runs'][-3:]: print(r['id'], r['status'], r.get('summary'))
    for c in data['comments'][-4:]: print(c['body'])
