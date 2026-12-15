from pathlib import Path
import collections as C, hashlib, json, math, struct as S, subprocess, sys, zlib

BASE='c91559ef1c7d29367ad0064d3cd1bf9396abd9c8'
AUDIT=Path('docs/playtests/keel_tangent_audit')

def nodes(data, i):
    while True:
        end,n,size,k=S.unpack_from('<IIIB',data,i)
        if end==0: return
        start=i+13+k
        yield data[i+13:start].decode(), n, data[start:start+size], start+size, end
        i=end

def children(data,node):
    return {x[0]:x for x in nodes(data,node[3])} if node[3]+13<=node[4] else {}

def prop(node):
    b=node[2]; t=chr(b[0]); assert node[1]==1
    if t=='S': return b[5:].decode()
    n,enc,size=S.unpack_from('<III',b,1)
    assert len(b)==13+size and enc in (0,1)
    return S.unpack('<'+str(n)+t,zlib.decompress(b[13:]) if enc else b[13:])

def triples(a,n):
    assert len(a)%n==0
    return list(zip(*(a[i::n] for i in range(n)),strict=True))

def diff(a,b): return tuple(x-y for x,y in zip(a,b,strict=True))
def cross(a,b): return (a[1]*b[2]-a[2]*b[1],a[2]*b[0]-a[0]*b[2],a[0]*b[1]-a[1]*b[0])
def det(a,b,c):
    x,y=diff(b,a); u,v=diff(c,a)
    return x*v-y*u

def on_tri(p,u,tri):
    i,j,k=tri
    return (det(u[i],u[j],u[k]),cross(diff(p[j],p[i]),diff(p[k],p[i])))

def tangent_witness(p,u,tri):
    i,j,k=tri; dt,_=on_tri(p,u,tri)
    e,f=diff(p[j],p[i]),diff(p[k],p[i]); du,dv=diff(u[j],u[i]); ds,dw=diff(u[k],u[i]);
    return {'tri':tri,'uv_det':dt,'area_cm2':math.hypot(*on_tri(p,u,tri)[1])/2,
            'raw_UV_derivative_lengths':[math.hypot(*((dw*x-dv*y)/dt for x,y in zip(e,f))),math.hypot(*((du*y-ds*x)/dt for x,y in zip(e,f)))]}

def strict_intersection(a,b,c,d):
    return det(a,b,c)*det(a,b,d)<0 and det(c,d,a)*det(c,d,b)<0

def fbx(path, trace):
    d=path.read_bytes(); original=subprocess.check_output(['git','show',f'{BASE}:{path}']); assert d==original
    assert d[:23]==b'Kaydara FBX Binary  \x00\x1a\x00' and S.unpack_from('<I',d,23)==(7400,)
    files={x[0]:x for x in nodes(d,27)}
    objects=children(d,files['Objects']); g=children(d,objects['Geometry'])
    assert 'LayerElementTangent' not in g and 'LayerElementBinormal' not in g
    p=triples(prop(g['Vertices']),3); poly=prop(g['PolygonVertexIndex'])
    uv,norm=[] , []
    for kind,direct,index,width,out in [('UV','UV','UVIndex',2,uv),('Normal','Normals','NormalsIndex',3,norm)]:
        a=children(d,g['LayerElement'+kind]); assert prop(a['MappingInformationType'])=='ByPolygonVertex' and prop(a['ReferenceInformationType'])=='IndexToDirect'
        table=triples(prop(a[direct]),width); idx=prop(a[index]); assert len(idx)==len(poly) and all(0<=i<len(table) for i in idx)
        assert all(math.isfinite(x) for row in table for x in row)
        out.extend((i,table[i]) for i in idx)
    assert all(math.isfinite(x) for row in p for x in row)
    assert all(abs(math.hypot(*v)-1)<1e-6 for _,v in norm)
    faces=[]; start=0
    for i,v in enumerate(poly):
        vi=~v if v<0 else v
        assert 0<=vi<len(p)
        if v<0:
            faces.append((start,tuple(poly[start:i])+(vi,))); start=i+1
    assert start==len(poly) and all(len(set(v))==len(v)>=3 for _,v in faces)
    edges=C.Counter(); bow=[]; fold=[]; depth=[[],[]]; areas=[[],[]]; lowfaces=[[],[]]; ngons=[]; fan0=[0,0]; uvshort=math.inf; trace_data=None
    parent=list(range(len(p)))
    def root(x):
        while parent[x]!=x:
            parent[x]=parent[parent[x]]; x=parent[x]
        return x
    splits=(((0,1,2),(0,2,3)),((0,1,3),(1,2,3)))
    for pi,(s,a) in enumerate(faces):
        pp=[p[x] for x in a]; uu=[uv[i][1] for i in range(s,s+len(a))]
        for j,x in enumerate(a):
            k=(j+1)%len(a); y=a[k]
            edges[tuple(sorted((x,y)))]+=1; parent[root(y)]=root(x)
            uvshort=min(uvshort, math.dist(uu[j],uu[k]))
        if len(a)>4:
            ngons.append(pi)
            for j in range(1,len(a)-1):
                dt,nn=on_tri(pp,uu,(0,j,j+1)); fan0[0]+=dt==0; fan0[1]+=math.hypot(*nn)<1e-10
            continue
        state=[]
        for ix,spl in enumerate(splits if len(a)==4 else (((0,1,2),),)*2):
            results=[on_tri(pp,uu,t) for t in spl]
            for dt,nn in results:
                depth[ix].append(abs(dt)); areas[ix].append(math.hypot(*nn)/2)
                if abs(dt)<=1e-8: lowfaces[ix].append(pi)
            if len(a)==4:
                (d0,n0),(d1,n1)=results; state.append((d0*d1<0,math.fsum(x*y for x,y in zip(n0,n1))<0))
        crossing=len(a)==4 and (strict_intersection(uu[0],uu[1],uu[2],uu[3]) or strict_intersection(uu[1],uu[2],uu[3],uu[0]))
        assert crossing==bool(state and all(x[0] for x in state))
        if crossing: bow.append(pi)
        if state and all(x[1] for x in state): fold.append(pi)
        if pi==trace:
            trace_data={'polygon':pi,'corners':list(range(s,s+len(a))),'vertices':a,'uv_indices':[x[0] for x in uv[s:s+len(a)]], 'xyz':pp,'uv':uu,'triangle_witnesses':[[tangent_witness(pp,uu,t) for t in spl] for spl in splits], 'min_edge_cm':min(math.dist(x,y) for x,y in zip(pp,pp[1:]+pp[:1]))}
    assert all(x<=2 for x in edges.values())
    comps={}
    for i,(_,a) in enumerate(faces): comps.setdefault(root(a[0]),[]).append(i)
    def component_ranges(ids): return [[g[0],g[-1],len(g)] for g in comps.values() if set(g).intersection(ids)]
    return {'sha256':hashlib.sha256(d).hexdigest(),'vertices_polys_corners':[len(p),len(faces),len(poly)],'components':len(comps),'boundary_edges':sum(n==1 for n in edges.values()),'shortest_edge_cm':min(math.dist(p[a],p[b]) for a,b in edges),'shortest_uv_edge':uvshort,'min_area_A_B':[min(x) for x in areas],'min_abs_det_A_B':[min(x) for x in depth],'exact_det_zero_A_B':[x.count(0) for x in depth],'sub_1e8_triangles_A_B':[len(x) for x in lowfaces],'sub_epsilon_triangles_A_B':[sum(y<=2**-23 for y in x) for x in depth],'bowtie_faces':bow,'folded_faces':fold,'bowtie_components':component_ranges(bow),'sub_1e8_components_A_B':[component_ranges(x) for x in lowfaces],'ngons':len(ngons),'naive_ngon_fan_zero_det_area':fan0,'trace':trace_data}

w=Path(sys.argv[1]).read_bytes(); whash=hashlib.sha256(w).hexdigest()
assert whash=='4d9c26f9471c021393b62bcc13c211b39909819b04c2b68e625474dd3589f29d'
primary,echo=(C.Counter(l.partition(b'FBXImport: Warning: ')[2].strip().decode() for l in w.splitlines() if (b'LogInit: Display:' in l)==flag) for flag in (False,True))
assert len(primary)==6 and primary==echo and set(primary.values())=={1}
assert all('Tolerance of 1E-4' in s for s in primary)
for asset in ('TornRib','WallBayVent','WallBayWindow','CatwalkTruss'):
    matches=[s.split('nearly zero ')[1].split()[0] for s in primary if f'KeelShell_{asset} ' in s]
    assert sorted(matches)==([] if asset=='CatwalkTruss' else ['bi-normals','tangents'])
prefix=Path('Art/Export/MapKit'); m={}
for a,t in [('TornRib',1703),('WallBayVent',16917),('WallBayWindow',15452),('CatwalkTruss',None)]:
    m[a]=fbx(prefix/f'SM_SB_Kit_KeelShell_{a}.fbx',t)
assert [len(r['bowtie_faces']) for r in m.values()]==[32,10,16,0]
assert [len(r['folded_faces']) for r in m.values()]==[32,12,24,0]
assert [r['sub_1e8_triangles_A_B'] for r in m.values()]==[[63,62],[0,0],[0,0],[0,0]]
assert [r['sub_epsilon_triangles_A_B'] for r in m.values()]==[[182,182],[0,0],[0,0],[0,0]]
sources={}
for path in ['Art/blender/sb_kit.py','Art/blender/build_keel_shell_kit.py','Art/blender/build_keel_depth.py','Tools/import_map_art.py','Tools/ImportKeelShell.bat','Tools/enable_keel_shell_nanite.py']:
    data=subprocess.check_output(['git','show',f'HEAD:{path}']); assert data==subprocess.check_output(['git','show',f'{BASE}:{path}']); sources[path]=hashlib.sha256(data).hexdigest()
a,b=[json.loads(p.read_text()) for p in (AUDIT/'keel_tangent_audit_report.json',Path('qa_replay.json'))]
assert {k for k in a.keys()|b.keys() if a.get(k)!=b.get(k)}=={'repo_root_name','git_head_sha'}
assert b['git_head_sha']==subprocess.check_output(['git','rev-parse','HEAD'],text=True).strip()
print(json.dumps({'warnings_sha256':whash,'primary_and_echo_each':dict(primary),'source_git_blobs':sources,'replay_diff_only':['repo_root_name','git_head_sha'],'meshes':m},indent=2))
