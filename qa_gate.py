import json, sys
from pathlib import Path
for arg in sys.argv[1:]:
    d = json.loads(Path(arg).read_text()); print({k:d['task'].get(k) for k in ('id','status','current_run_id','result')}); print(d['events'][-7:]); print([str(x.get('body'))[:600] for x in d['comments'][-4:]])
