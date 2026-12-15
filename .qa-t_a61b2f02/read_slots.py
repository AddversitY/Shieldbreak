import json,sys
for name in sys.argv[1:]:
 with open(name) as f: d=json.load(f)
 print(d['task']['id'],d['task']['status'])
 for e in d['events'][-8:]:
  if e['kind'] in {'scheduled','claimed','worker_result'}: print(e['kind'],e['payload'])
 for c in d['comments'][-3:]: print(c['body'][:2300])
