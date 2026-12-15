import json, sys
from datetime import datetime
for f in sys.argv[1:]:
    x = json.load(open(f)); t=x['task']; print(t['id'],t['status'])
    for e in x['events'][-7:]: print(datetime.fromtimestamp(e['created_at']).isoformat(),e['kind'],e['payload'])
    for c in x['comments'][-2:]: print(datetime.fromtimestamp(c['created_at']).isoformat(), c['body'][:1000])
