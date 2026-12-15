"""Check QA's checks, changing data in memory only, no production imports."""
from copy import deepcopy
import json, runpy
from pathlib import Path
from hashlib import sha256
qfile=Path('.tread-lead/qa/independent.py')
assert sha256(qfile.read_bytes()).hexdigest()=='43e62fe3259d01b89027d4e21673f25bd6168a1914532a7abf53bfc0a94eb1c0'
qa=runpy.run_path(str(qfile))
plan=json.loads(qa['fit'].read_text()); mats=qa['read_mtl']()
a,f,lib=qa['parse'](qa['obj'].read_text().splitlines())
base=qa['inspect'](a,f,lib,mats,plan); qa['fit_check'](plan,base['bounds'])
results={}
def reject(label,expect,fun,*args):
    try: fun(*args)
    except ValueError as e:
        assert str(e).startswith(expect), (label,str(e))
        results[label]=str(e)
    else: raise AssertionError(label+' accepted')
# Preserve the X and Y mirrors, material slots and outer bounds; unlike removing one strip this reaches component count.
fewer=[(m,ix) for m,ix in f if not(m==qa['S'] and all(abs(a['v'][i][1])<40 for i in ix[0]))]
assert len(f)-len(fewer)==80
reject('four mirrored strips missing','piece distribution',qa['inspect'],a,fewer,lib,mats,plan)
# Invert all triangles AND the referenced normals on the whole closed base; local normals and paired edges still agree.
rev=deepcopy(a); rev['vn'] += [tuple(-x for x in vec) for vec in a['vn']]; n=len(a['vn'])
flip=[(m,(x[::-1],u[::-1],tuple(i+n for i in ns[::-1]))) if m==qa['G'] else (m,(x,u,ns)) for m,(x,u,ns) in f]
reject('closed inward base with matching normals','outward convex support',qa['inspect'],rev,flip,lib,mats,plan)
# Keep non-zero UV areas but break world scale.
uv=deepcopy(a); uv['vt']=[(x*0.8,y*0.8) for x,y in uv['vt']]
reject('nondegenerate wrong UV scale','UV projection/scale',qa['inspect'],uv,f,lib,mats,plan)
bad=deepcopy(plan); bad['tiles'][-1]['transform_cladtop_yaw90']['scale']=bad['tiles'][-1]['transform_view6_yaw0']['scale']
reject('unswapped scale on last 90-degree tile only','serialized fit rect',qa['fit_check'],bad,base['bounds'])
print(json.dumps({'baseline':'pass','qa_rejections':results},indent=2))
