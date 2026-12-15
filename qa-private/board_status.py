import json, sys
from datetime import datetime
from pathlib import Path
for arg in sys.argv[1:]:
    d=json.loads(Path(arg).read_text()); t=d['task']; event=d['events'][-1]
    wake=next((e['payload'].get('scheduled_until') for e in reversed(d['events']) if e['kind']=='scheduled'), None) if t['status']=='scheduled' else None
    print(t['id'],t['status'],datetime.fromtimestamp(wake).astimezone().isoformat() if wake else None,event['kind'],flush=True)
    assert t['status'] in {'scheduled','done','blocked','todo'}
    if t['status']=='scheduled': assert wake and wake-datetime.now().timestamp()>100
