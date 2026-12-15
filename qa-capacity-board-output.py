import json
import sys

for file in sys.argv[1:]:
    with open(file, encoding='utf-8') as fp:
        o = json.load(fp)
    print(o['task']['id'], o['task']['status'], o['task']['current_run_id'])
    for row in o['comments'][-4:]:
        print(json.dumps(row))
    for row in o['events'][-8:]:
        print(json.dumps(row))
