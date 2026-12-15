#!/usr/bin/env python3
"""Read the two exact Git blobs (no checkout/import); audit FBX geometry/index streams."""
from collections import Counter
from hashlib import sha256
import math
import struct
import subprocess
import zlib

BASE='c91559ef1c7d29367ad0064d3cd1bf9396abd9c8'
HEAD='3c51b0282ceb31834b244f7a70f3ef4cc72683d9'

def read_node(data,pos):
    end,nprops,nbytes,nlen=struct.unpack_from('<IIIB',data,pos)
    if not end: return None,pos+13
    at=pos+13; name=data[at:at+nlen]; at+=nlen
    props=[]; start=at
    for _ in range(nprops):
        typ=chr(data[at]); at+=1
        if typ in 'YCBIFDL':
            fmt={'Y':'h','C':'?','B':'b','I':'i','F':'f','D':'d','L':'q'}[typ]
            props.append(struct.unpack_from('<'+fmt,data,at)[0]); at+=struct.calcsize('<'+fmt)
        elif typ in 'SR':
            size,=struct.unpack_from('<I',data,at); at+=4; props.append(data[at:at+size]); at+=size
        else:
            assert typ in 'fdlibc',typ
            size,encoding,n=struct.unpack_from('<III',data,at); at+=12
            assert encoding in (0,1)
            payload=data[at:at+n]; at+=n
            if encoding: payload=zlib.decompress(payload)
            fmt={'f':'f','d':'d','l':'q','i':'i','b':'B','c':'B'}[typ]
            assert len(payload)==size*struct.calcsize('<'+fmt)
            props.append(struct.unpack('<'+str(size)+fmt,payload))
    assert at==start+nbytes
    children=[]
    while at<end:
        child,at=read_node(data,at)
        if child is None: break
        children.append(child)
    assert at==end
    return (name,props,children),at

def nodes_by(nodes,name): return [n for n in nodes if n[0]==name]

for mesh,counts in [('SM_H_FloorMetal',{4:78,3:32}),('SM_SB_Kit_KeelShell_FloorPlate',{4:2022,3:128})]:
    path=f'Art/Export/MapKit/{mesh}.fbx'
    def snap(rev): return subprocess.check_output(['git','show',rev+':'+path])
    raw=snap(BASE); assert raw==snap(HEAD)
    assert raw[:23]==b'Kaydara FBX Binary  \x00\x1a\x00' and struct.unpack_from('<I',raw,23)==(7400,)
    roots=[]; at=27
    while True:
        n,at=read_node(raw,at)
        if n is None: break
        roots.append(n)
    (obj,)=nodes_by(roots,b'Objects'); (geo,)=nodes_by(obj[2],b'Geometry')
    (vs,)=nodes_by(geo[2],b'Vertices'); (ps,)=nodes_by(geo[2],b'PolygonVertexIndex')
    xyz=vs[1][0]; polys=ps[1][0]; assert len(xyz)%3==0 and all(map(math.isfinite,xyz))
    nverts=len(xyz)//3; current=[]; faces=Counter()
    for ind in polys:
        v=-1-ind if ind<0 else ind; assert 0<=v<nverts
        current.append(v)
        if ind<0:
            assert len(current)>=3 and len(set(current))==len(current)
            faces[len(current)]+=1; current=[]
    assert not current and faces==counts
    tris=sum((n-2)*f for n,f in faces.items())
    bounds=[(min(xyz[a::3]),max(xyz[a::3])) for a in range(3)]
    materials=[x[1][1].decode() for x in nodes_by(obj[2],b'Material')]
    print(f'{mesh} sha256={sha256(raw).hexdigest()} FBX-local bounds={bounds} vertex_count={nverts} faces={dict(sorted(faces.items()))} tris/mesh={tris} tris/140={140*tris} materials={materials}')
    if mesh=='SM_H_FloorMetal': before=140*tris
    else: after=140*tris
print(f'PRE-NANITE SOURCE TRIANGLE DELTA +{after-before}; not draw calls or measured timing')
