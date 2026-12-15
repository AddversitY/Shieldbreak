"""One-off t_4073c5bc offline check. No producer/QA imports or rendering."""
from collections import Counter, defaultdict
from fractions import Fraction as F
from pathlib import Path
from itertools import pairwise
import hashlib, json, math, struct, zlib

P = Path('docs/playtests/keel_tread_lite')
A = Path('Art/Export/MapKit')
plan = json.loads(Path('docs/playtests/keel_deck_fit/keel_deck_fit_manifest.json').read_text())
report = json.loads((P/'keel_tread_lite_report.json').read_text())
for name, fields in report['provenance']['input_files'].items():
    data = Path(name).read_bytes()
    assert len(data)==fields['bytes'] and hashlib.sha256(data).hexdigest()==fields['sha256']
G,H,S='M_ShellGrate','M_ShellHull','M_ShellSteel'

def fbx(stem,slots):
    # Only these two pinned single-mesh 7400 files. Unique typed array signatures,
    # checked against their node descriptors, not a general-purpose FBX reader.
    data=(A/(stem+'.fbx')).read_bytes()
    assert data.startswith(b'Kaydara FBX Binary  \0\x1a\0'+struct.pack('<I',7400))
    def array(name,t):
        sig=bytes([len(name)])+name+t.encode()
        assert data.count(sig)==1
        off=data.index(sig); end,n,plen=struct.unpack_from('<III',data,off-12)
        pos=off+len(sig); length,enc,size=struct.unpack_from('<III',data,pos)
        assert n==1 and enc in (0,1) and size+13==plen and end==pos+12+size
        blob=data[pos+12:end]
        return struct.unpack(f'<{length}{t}',zlib.decompress(blob) if enc else blob)
    xyz=array(b'Vertices','d'); v=list(zip(*[iter(xyz)]*3,strict=True))
    idx=array(b'PolygonVertexIndex','i'); mats=array(b'Materials','i')
    assert len(mats)==sum(i<0 for i in idx) and idx[-1]<0
    # Face sizes from polygon end offsets, and cost from total indices - 2 per polygon.
    ends=[0]+[j+1 for j,i in enumerate(idx) if i<0]
    faces=[]; counts=Counter()
    for (l,r),slot in zip(pairwise(ends),mats,strict=True):
        ids=idx[l:r-1]+(~idx[r-1],)
        assert len(set(ids))==len(ids) and 3<=len(ids)<=4 and 0<=min(ids)<=max(ids)<len(v)
        mat=slots[slot]; counts[mat]+=len(ids)-2; faces.append((mat,[v[i] for i in ids]))
    assert len(idx)-2*len(mats)==sum(counts.values())
    return faces,dict(counts),dict(Counter(len(poly) for _,poly in faces))

def obj():
    v=[]; vn=[]; vt=[]; faces=[]; edges=Counter(); groups=defaultdict(list); dots=[]
    for line in next(P.glob('*.obj')).read_bytes().decode('ascii').splitlines():
        row=line.split();
        if not row or row[0].startswith('#'): continue
        tag,*values=row
        if tag in ('v','vn','vt'):
            pt=tuple(map(float,values)); assert all(math.isfinite(x) for x in pt)
            {'v':v,'vn':vn,'vt':vt}[tag].append(pt)
        if tag=='g': group,=values
        if tag=='usemtl': mat,=values
        if tag=='f':
            assert len(values)==3
            idx,tex,norm=zip(*(tuple(int(i)-1 for i in ref.split('/')) for ref in values),strict=True)
            assert min(idx+tex+norm)>=0
            points=[v[i] for i in idx]; faces.append((mat,points)); groups[group].append(points)
            edges.update(pairwise(idx+idx[:1]))
            # Newell normal and UV shoelace; orientation tested against group centroid below.
            def area2(poly,i,j): return sum(a[i]*b[j]-b[i]*a[j] for a,b in pairwise(poly+poly[:1]))
            n=tuple(area2(points,(i+1)%3,(i+2)%3) for i in range(3))
            assert abs(area2([vt[i] for i in tex],0,1))>0 and math.hypot(*n)>0
            for i in norm:
                assert abs(math.hypot(*vn[i])-1)<1e-6
                dots.append(sum(a*b for a,b in zip(n,vn[i]))/math.hypot(*n))
    assert len(v)==len({p for _,poly in faces for p in poly})==296 and min(dots)>.999999
    assert all(k==edges[b,a]==1 for (a,b),k in edges.items())
    assert len(groups)==21
    for polys in groups.values():
        vertices={pt for pts in polys for pt in pts}
        center=[sum(coords)/len(vertices) for coords in zip(*vertices)]
        for poly in polys:
            a,b,c=[[x-y for x,y in zip(pt,center)] for pt in poly]
            assert sum(a[i]*(b[i-2]*c[i-1]-b[i-1]*c[i-2]) for i in range(3))>0
    return faces,dict(Counter(m for m,_ in faces)),dict(verts=len(v),groups=len(groups),opposed_edges=len(edges)//2,min_dot=min(dots))

def points_for(faces,mat): return {v for name,poly in faces if name==mat for v in poly}
def bounds(v): return [[min(axis),max(axis)] for axis in zip(*v)]
def section(faces,mat,axis,cut,low,high):
    out=set()
    for m,poly in faces:
        if m!=mat: continue
        for a,b in pairwise(poly+poly[:1]):
            if a[axis]==b[axis]: continue
            u=(cut-a[axis])/(b[axis]-a[axis])
            if 0<=u<=1:
                x,z=[a[j]+u*(b[j]-a[j]) for j in (1-axis,2)]
                if low<=x<=high: out.add((round(x,5),round(z,5)))
    return sorted(out)

def strip_boxes(faces):
    strips=defaultdict(list)
    for x,y,z in points_for(faces,S):
        k=(100 if x>0 else -100,min((s*(36+40*j) for s in (1,-1) for j in range(4)),key=lambda c:abs(c-y)))
        strips[k].append((x,y,z))
    assert len(strips)==plan['floorplate_geometry']['tread_strips']['count']
    for (cx,cy),pts in strips.items():
        for sub,expected in [(pts,[[cx-75,cx+75],[cy-3,cy+3],[0,.8]]),([p for p in pts if p[2]>.79],[[cx-74.8,cx+74.8],[cy-2.8,cy+2.8],[.8,.8]])]:
            assert all(abs(a-b)<.0001 for block,goal in zip(bounds(sub),expected,strict=True) for a,b in zip(block,goal))
    return sorted(strips)

orig,oc,oa=fbx('SM_SB_Kit_KeelShell_FloorPlate',[G,H,S]); fallback,fc,fa=fbx('SM_H_FloorMetal',['M_HullFrame','M_HullDeck'])
lite,lc,checks=obj()
assert strip_boxes(orig)==strip_boxes(lite)
assert oc=={G:12,H:3456,S:704} and lc=={G:12,H:176,S:320} and fc=={'M_HullFrame':12,'M_HullDeck':176}
profile={}
for name,fs in [('original_fbx',orig),('prototype_lite',lite)]:
    bb=bounds({p for _,poly in fs for p in poly})
    assert all(abs(a-b)<.0001 for pair,goal in zip(bb,((-200,200),(-200,200),(-16,.8))) for a,b in zip(pair,goal))
    rim=section(fs,H,1,100,3,35); tread=section(fs,S,0,100,32,40)
    def close(pt,points): return any(math.dist(pt,x)<.0001 for x in points)
    # Tessellation adds interior samples, but every tread corner in the preview must be present.
    assert all(close(p,tread) for p in report['profiles'][name]['tread_yz'])
    if name=='original_fbx': assert all(close(p,rim) for p in report['profiles'][name]['plate_rim_xz'])
    else: assert all(close(p,rim) for p in [(4,-2),(4,-.6),(4.8,0)])
    profile[name]=dict(bounds_cm=bb,hull_max_z=max(z for x,y,z in points_for(fs,H)),hull_y100=rim,tread_x100=tread)
# Compare the last plotted point at x=11 to the section at that coordinate; avoid treating a clamped plot as metrology.
top=[(x,z) for x,z in profile['original_fbx']['hull_y100'] if z>-.5]
(x0,z0),(x1,z1)=next((p,q) for p,q in pairwise(top) if p[0]<11<q[0])
actual=z0+(11-x0)*(z1-z0)/(x1-x0); drawn=report['profiles']['original_fbx']['plate_rim_xz'][-1][1]
assert abs(actual-drawn)<.1
slabs=plan['target_slabs']; grid=plan['grid_fit']['tiles_per_slab_xy']; count=len(plan['tiles'])
assert [s['block_index'] for s in slabs]==[26,27] and grid==[7,10] and count==len(slabs)*math.prod(grid)==140
pitch=F(400)*F(13,14); assert pitch*grid[0]==2600
for slab in slabs:
    tiles=[t for t in plan['tiles'] if t['slab_id']==slab['slab_id']]
    assert len(tiles)==70 and {(t['ix'],t['iy']) for t in tiles}=={(i,j) for i in range(7) for j in range(10)}
    for t in tiles:
        for key,rot in [('transform_view6_yaw0',0),('transform_cladtop_yaw90',90)]:
            tf=t[key]; x,y,z=map(lambda x:F(str(x)),tf['location_cm']); sx,sy,sz=tf['scale']
            assert tf['rotation_deg']==[0,0,rot] and sz==1 and abs((sy if rot else sx)-13/14)<5e-7 and (sx if rot else sy)==1
            assert abs(x-slab['min_cm'][0]-pitch*(t['ix']+F(1,2)))<F(1,10**6) and y==-1800+400*t['iy']
            assert z+F(str(profile['prototype_lite']['bounds_cm'][2][1]))-F(str(slab['collision_top_z_cm']))==F('1.4')
totals={label:sum(n.values())*count for label,n in [('original',oc),('lite',lc),('fallback',fc)]}
saved=totals['original']-totals['lite']; extra=totals['lite']-totals['fallback']
assert saved==512960 and extra==44800
print(json.dumps(dict(tiles=count,pitch_cm=str(pitch),fbx_polygon_arity=dict(original=oa,fallback=fa),triangles_per_tile=dict(original=oc,lite=lc,fallback=fc),source_totals=totals,saved_vs_original=saved,saved_per_material={m:count*(oc[m]-lc[m]) for m in oc},saved_pct_vs_original=100*saved/totals['original'],extra_vs_fallback=extra,ratio_to_fallback=totals['lite']/totals['fallback'],top_and_outer_strip_boxes_matched=len(strip_boxes(lite)),obj_checks=checks,sections_cm=profile,panel4_original_at_x11_cm=dict(slice_z=actual,clamped_z=drawn,difference=drawn-actual)),indent=2))
