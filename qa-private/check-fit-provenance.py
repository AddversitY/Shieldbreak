import json, sys
from pathlib import Path
old,new=(json.loads(Path(f).read_text()) for f in sys.argv[1:])
for data,commit in ((old,'cc89b7986372bfbca1b3402c9ff95ff0ddbaab32'),(new,'aa7f83728748ef344a316e375e7406e6dd7eb4d1')):
    p=data['provenance']; assert p['git'].pop('source_inputs_last_commit')==commit
    print(commit,p['input_files'].pop('Source/Shieldbreak/Game/ShieldbreakArena.cpp'))
assert old==new
print('Only expected Arena.cpp provenance fields changed; exit=0')
