import datetime, json, sys
from pathlib import Path
for p in sys.argv[1:]:
    record=json.loads(Path(p).read_text())
    print(record['task']['id'], record['task']['status'])
    for event in reversed(record['events']):
        if event['kind']=='scheduled':
            e=event['payload']
            print(datetime.datetime.fromtimestamp(e['scheduled_until']).astimezone().isoformat(), e['reason'][:180])
            break
