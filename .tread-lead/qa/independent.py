"""Offline standalone QA. No imports from either Keel generator."""
from collections import Counter, defaultdict
from copy import deepcopy
from decimal import Decimal as D
from hashlib import sha256
import json
import math
from pathlib import Path
import struct
import zlib

root = Path.cwd()
proto = root/'docs/playtests/keel_tread_lite'
obj = proto/'SM_SB_Kit_KeelShell_FloorPlate_Lite.obj'
mtl = obj.with_suffix('.mtl')
fit = root/'docs/playtests/keel_deck_fit/keel_deck_fit_manifest.json'
G,H,S = ('M_Shell'+s for s in ('Grate','Hull','Steel'))

def check(b, why):
    if not b:
        raise ValueError(why)

def fields(lines):
    for line in lines:
        row = line.split('#',1)[0].split()
        if row:
            yield row[0], row[1:]

def parse(lines):
    arrays = {'v':[], 'vt':[], 'vn':[]}
    faces, libs = [], []
    mat = None
    for k, args in fields(lines):
        if k in arrays:
            xyz = tuple(float(s) for s in args)
            check(len(xyz)==(2 if k=='vt' else 3) and all(map(math.isfinite,xyz)), 'record/finite')
            arrays[k].append(xyz)
        elif k=='mtllib':
            libs.extend(args)
        elif k=='usemtl':
            mat, = args
        elif k=='f':
            trip = [tuple(int(n)-1 for n in ref.split('/')) for ref in args]
            check(len(trip)==3 and all(len(ref)==3 and all(0<=i<len(arrays[key]) for i,key in zip(ref, arrays)) for ref in trip),'triangle/index')
            faces.append((mat,tuple(zip(*trip))))
    return arrays, faces, libs

def diff(a,b): return tuple(x-y for x,y in zip(a,b))
def cross(a,b): return tuple(a[i-2]*b[i-1]-a[i-1]*b[i-2] for i in range(3))
def dot(a,b): return sum(x*y for x,y in zip(a,b))
def limits(pts): return tuple((min(axis),max(axis)) for axis in zip(*pts))
def q(x): return D(str(x))
def near(a,b,tol=1e-6): return abs(a-b)<=tol

def ring(pts,z): return {(abs(x),abs(y)) for x,y,h in pts if h==z}
def clipped(a,b,c):
    return {(round(x,6),round(y,6)) for x,y in ((a+c,a),(b-c,a),(b,a+c),(b,b-c),(b-c,b),(a+c,b),(a,b-c),(a,a+c))}

def inspect(arrays, faces, libs, mats, plan):
    check(len(faces)<=800,'budget')
    v,vt,vn = arrays.values()
    xyz = limits(v)
    check(xyz[:2]==((-200,200),(-200,200)), 'footprint')
    z = plan['z_and_tread_budget']
    height = q(xyz[2][1])*q(z['scale_z'])+q(z['required_lift_cm'])
    check(height<=q(z['budget_limit_cm']),'height')
    check(xyz[2]==(-16,.8),'bounds Z')
    check(libs==[mtl.name] and set(mats)=={G,H,S} and {m for m,_ in faces}==set(mats),'material library/slots')
    check(len(v)==len(set(v)), 'duplicate positions')
    geometry = Counter((mat,v[i]) for mat,ids in faces for i in ids[0])
    # Reflect geometric vertices separately, not multiplicity of incidental face diagonals.
    points = set(geometry)
    for sx,sy in ((-1,1),(1,-1)):
        check(points=={(mat,(sx*x,sy*y,z0)) for mat,(x,y,z0) in points},'mirror')
    edges = defaultdict(list)
    a_min = uv_min = n_min = math.inf
    for f,(mat,(a,b,c)) in enumerate(faces):
        p0,p1,p2 = [v[i] for i in a]
        normal = cross(diff(p1,p0),diff(p2,p0))
        length = math.hypot(*normal)
        check(length>1e-10,'area')
        a_min = min(a_min,length/2)
        for i in c:
            n = vn[i]
            alignment = dot(normal,n)/length
            n_min = min(n_min,alignment)
            check(near(math.hypot(*n),1,2e-6) and near(alignment,1,2e-6),'normal direction/unit')
        u0,u1,u2 = [vt[i] for i in b]
        (dx,dy),(ex,ey) = diff(u1,u0),diff(u2,u0)
        uv_area = abs(dx*ey-dy*ex)/2
        check(uv_area>1e-12,'UV area')
        uv_min = min(uv_min,uv_area)
        # Dominant-axis projection; accept either axis at a geometric tie.
        proj = [(i,j) for n,(i,j) in enumerate(((1,2),(0,2),(0,1))) if abs(normal[n])>=max(map(abs,normal))-1e-8]
        check(any(all(near(v[vi][i]/400,vt[ti][0],5.01e-7) and near(v[vi][j]/400,vt[ti][1],5.01e-7) for vi,ti in zip(a,b)) for i,j in proj),'UV projection/scale')
        for u,w in zip(a,a[1:]+a[:1]):
            edges[min(u,w),max(u,w)].append((f,u<w))
    nbr = defaultdict(set)
    for e, incidents in edges.items():
        check(len(incidents)==2 and incidents[0][1]!=incidents[1][1],f'edge/winding {e}')
        (f,_),(g,_) = incidents
        nbr[f].add(g); nbr[g].add(f)
    left=set(range(len(faces))); comps=Counter(); cc=Counter(); strips=set(); plate_quadrants=set(); volumes=[]
    while left:
        work=[left.pop()]; fs=[]
        while work:
            f=work.pop(); fs.append(f)
            more=nbr[f]&left; work.extend(more); left-=more
        material, = {faces[f][0] for f in fs}
        inds={i for f in fs for i in faces[f][1][0]}
        check(len(inds)-3*len(fs)//2+len(fs)==2,'sphere Euler')
        pts=[v[i] for i in inds]
        volume=0
        for f in fs:
            a,b,c = (v[i] for i in faces[f][1][0])
            n = cross(diff(b,a),diff(c,a))
            volume+=dot(a,cross(b,c))/6
            check(max(dot(n,diff(p,a)) for p in pts)/math.hypot(*n)<2e-6,'outward convex support')
        check(volume>0,'signed volume')
        volumes.append(volume); comps[material]+=1; cc[material]+=len(fs)
        box=limits(pts)
        if material==G:
            check(box==((-200,200),(-200,200),(-16,-2)) and len(pts)==8,'base shape')
        elif material==H:
            plate_quadrants.add(tuple(math.copysign(1,sum(b)) for b in box[:2]))
            check(len(pts)==24 and box[2]==(-2,0) and ring(pts,-2)==ring(pts,-.6)==clipped(4,196,22),'chamfer shoulder')
            check(ring(pts,0)==clipped(4.8,195.2,22-.8*(2-math.sqrt(2))),'plate bevel')
        else:
            (x0,x1),(y0,y1),zb=box
            strips.add(((x0+x1)/2,(y0+y1)/2))
            check(len(pts)==12 and x1-x0==150 and y1-y0==6 and zb==(0,.8),'strip dimensions')
            outer={(abs(x),abs(y)) for x in (x0,x1) for y in (y0,y1)}
            top={(abs(x),abs(y)) for x in (x0+.2,x1-.2) for y in (y0+.2,y1-.2)}
            check(ring(pts,0)==ring(pts,.6)==outer and ring(pts,.8)==top,'strip bevel')
    check(comps=={G:1,H:4,S:16},'piece distribution')
    check(plate_quadrants=={(x,y) for x in (-1,1) for y in (-1,1)},'plate quadrants')
    check(strips=={(x,y) for x in (-100,100) for y in (-156,-116,-76,-36,36,76,116,156)},'strip positions')
    return dict(vertices=len(v), triangles=len(faces), bounds=xyz, closed_components=dict(comps), faces_by_material=dict(cc), minimum_piece_signed_volume_cm3=min(volumes), min_area_cm2=a_min,min_uv_area=uv_min,min_normal_alignment=n_min,uv_bounds=limits(vt),height_cm=str(height),tread_centers=sorted(strips))

def read_mtl():
    mats={}
    for k,data in fields(mtl.read_text().splitlines()):
        if k=='newmtl':
            name,=data; check(name not in mats,'duplicate MTL'); mats[name]={}
        else:
            mats[name][k]=tuple(map(float,data))
    palette=json.loads((root/'Art/Export/palette.json').read_text())
    for name,props in mats.items():
        rgb,metal,rough,emit=palette[name[2:]]
        srgb=tuple(12.92*c if c<=.0031308 else 1.055*c**(1/2.4)-.055 for c in rgb)
        check(all(near(a,b) for a,b in zip(srgb,props['Kd'])) and props['Pm']==(metal,) and props['Pr']==(rough,) and props['Ke']==(emit,)*3 and props['d']==(1,), 'MTL palette')
    return mats

def fbx(path):
    # FBX 7400 narrow node headers; traverse children using absolute node ends.
    raw=path.read_bytes()
    check(raw[:23]==b'Kaydara FBX Binary  \0\x1a\0' and struct.unpack_from('<I',raw,23)==(7400,),'FBX header')
    def walk(start,stop):
        p=start
        while p+13<=stop:
            end,n,size,nlen=struct.unpack_from('<IIIB',raw,p)
            if not end: break
            name=raw[p+13:p+13+nlen]
            start_prop=p+13+nlen
            check(start_prop+size<=end<=stop,'FBX node limits')
            yield name,raw[start_prop:start_prop+size],n
            yield from walk(start_prop+size,end)
            p=end
    def decoded(data,fmt):
        count,enc,size=struct.unpack_from('<III',data,1)
        check(data[0:1]==fmt.encode() and enc in (0,1) and len(data)==13+size,'FBX array header')
        return struct.unpack(f'<{count}{fmt}',zlib.decompress(data[13:]) if enc else data[13:])
    vals=defaultdict(list)
    for name,prop,n in walk(27,len(raw)):
        if name in (b'Vertices',b'PolygonVertexIndex'):
            check(n==1,'FBX array property count')
            vals[name].append(decoded(prop,'d' if name==b'Vertices' else 'i'))
    (verts,), (ind,)=vals[b'Vertices'], vals[b'PolygonVertexIndex']
    check(len(verts)%3==0,'FBX vertices triple')
    polys=Counter(); cur=[]
    for idx in ind:
        vi=idx if idx>=0 else ~idx
        check(0<=vi<len(verts)//3,'FBX index')
        cur.append(vi)
        if idx<0:
            check(len(cur)>=3 and len(set(cur))==len(cur),'FBX polygon')
            polys[len(cur)]+=1; cur=[]
    check(not cur,'FBX end of polygon')
    return dict(sha256=sha256(raw).hexdigest(),vertices=len(verts)//3,polygon_arity=dict(polys),triangles=sum((n-2)*c for n,c in polys.items()))

def fit_check(plan, bbox):
    tiles={t['tile_id']:t for t in plan['tiles']}
    check(len(tiles)==len(plan['tiles'])==140,'fit count')
    summary={}
    for variant,yaw in (('transform_view6_yaw0',0),('transform_cladtop_yaw90',90)):
        rect={}; worst=0.; zs=[]; gaps=[]; overlaps=[]; overhang=[]
        for slab in plan['target_slabs']:
            lo=slab['min_cm']; hi=slab['max_cm']; grid={}
            for name,t in tiles.items():
                if t['slab_id']!=slab['slab_id']: continue
                tf=t[variant]; x,y,z=tf['location_cm']; sx,sy,sz=tf['scale']
                check(tf['rotation_deg']==[0,0,yaw] and sz==1,'fit rotation/scale')
                pointlist=[]
                for xx in bbox[0]:
                    for yy in bbox[1]:
                        u,w=(xx*sx,yy*sy) if yaw==0 else (-yy*sy,xx*sx)
                        pointlist.append((x+u,y+w))
                (x0,x1),(y0,y1)=limits(pointlist)
                actual=(x0,y0,x1,y1)
                rect[name]=actual
                i,j=t['ix'],t['iy']
                expected=(lo[0]+(hi[0]-lo[0])*i/7,lo[1]+400*j,lo[0]+(hi[0]-lo[0])*(i+1)/7,lo[1]+400*(j+1))
                worst=max(worst,*[abs(a-b) for a,b in zip(actual,expected)])
                check(max(abs(a-b) for a,b in zip(actual,t['bounds_xy_cm']))<0.0001,'serialized fit rect')
                overhang.extend([lo[0]-x0,lo[1]-y0,x1-hi[0],y1-hi[1]])
                check((i,j) not in grid,'duplicate cell'); grid[i,j]=actual
                zs.append(q(z)+q(bbox[2][1])*q(sz))
                check(q(z)-q(slab['collision_top_z_cm'])==D('.6'),'fit lift')
            check(set(grid)=={(i,j) for i in range(7) for j in range(10)},'missing grid cell')
            for (i,j),(x0,y0,x1,y1) in grid.items():
                for delta in ([grid[i+1,j][0]-x1] if i<6 else [])+([grid[i,j+1][1]-y1] if j<9 else []):
                    gaps.append(delta); overlaps.append(-delta)
        for name,t in tiles.items():
            a,b,c,d=rect[name]
            check(all(near(p,q0) for p,q0 in zip((-c,b,-a,d),rect[t['mirror_x_tile_id']])) and all(near(p,q0) for p,q0 in zip((a,-d,c,-b),rect[t['mirror_y_tile_id']])), 'fit mirror')
        check(len(zs)==140 and set(zs)=={D('351.4')} and max(gaps)<.0002 and max(overlaps)<=1e-8 and max(overhang)<=1e-8,'fit tolerances')
        summary[variant]=dict(tiles=len(zs), max_edge_rounding_delta_cm=worst,max_adjacent_gap_cm=max(gaps),max_overlap_cm=max(0,*overlaps),max_overhang_cm=max(0,*overhang),top_world_cm=str(max(zs)))
    return summary

def main():
    plan=json.loads(fit.read_text()); mats=read_mtl()
    mesh=parse(obj.read_text().splitlines()); measured=inspect(*mesh,mats,plan)
    controls={}
    def reject(label, expect, mut):
        v,f,l=deepcopy(mesh); m=deepcopy(mats)
        mut(v,f,m)
        try: inspect(v,f,l,m,plan)
        except ValueError as exc:
            check(str(exc).startswith(expect),f'wrong failure for {label}: {exc}'); controls[label]=str(exc)
        else: raise RuntimeError(f'escaped control {label}')
    reject('808 tris','budget',lambda v,f,m:f.extend(f[:300]))
    reject('raised tread +0.2 cm','height',lambda v,f,m:v['v'].__setitem__(slice(None),[(x,y,1. if z==.8 else z) for x,y,z in v['v']]))
    reject('wrong footprint','footprint',lambda v,f,m:v['v'].__setitem__(0,(-201.,*v['v'][0][1:])))
    reject('missing face','edge/winding',lambda v,f,m:f.pop())
    reject('reverse one face','normal direction/unit',lambda v,f,m:f.__setitem__(0,(f[0][0],tuple(tuple(reversed(i)) for i in f[0][1]))))
    reject('degenerate UV','UV area',lambda v,f,m:f.__setitem__(0,(f[0][0],(f[0][1][0],(0,0,0),f[0][1][2]))))
    reject('collapsed tread material','material library/slots',lambda v,f,m:f.__setitem__(slice(None),[(H if a==S else a,b) for a,b in f]))
    reject('zero-area face','area',lambda v,f,m:f.__setitem__(0,(f[0][0],((f[0][1][0][0],)*3,f[0][1][1],f[0][1][2]))))
    def strip_removed(v,f,m):
        # Remove one whole connected tread while retaining other three material slots.
        f[:]=[(mat,idx) for mat,idx in f if not (mat==S and all(v['v'][i][0]>0 and 32<=v['v'][i][1]<=40 for i in idx[0]))]
    reject('one missing strip','mirror',strip_removed)
    fit_metrics=fit_check(plan,measured['bounds'])
    top=D(fit_metrics['transform_view6_yaw0']['top_world_cm'])
    portals=plan['portal_interfaces']
    check(len(portals)==8 and all(q(p['sill_top_z_cm'])-top==D('1.6') and q(p['sillglow_top_z_cm'])-top==D('2.1') for p in portals),'portal clearance')
    fit_metrics['portal_clearance_cm']=dict(portals=len(portals),sill='1.6',sillglow='2.1')
    for label, expected in [('missing plan tile','fit count'),('legacy +1.0 cm lift','fit lift')]:
        bad=deepcopy(plan)
        if label.startswith('missing'):
            bad['tiles'].pop(0)
        else:
            bad['tiles'][0]['transform_view6_yaw0']['location_cm'][2]=351.0
        try: fit_check(bad,measured['bounds'])
        except ValueError as exc:
            check(str(exc)==expected,f'wrong failure for {label}: {exc}'); controls[label]=str(exc)
        else: raise RuntimeError(f'escaped control {label}')
    source={name:fbx(root/'Art/Export/MapKit'/f'{name}.fbx') for name in ('SM_SB_Kit_KeelShell_FloorPlate','SM_H_FloorMetal')}
    original,fallback=(x['triangles'] for x in source.values()); lite=measured['triangles']; count=len(plan['tiles'])
    check((original,fallback,lite)==(4172,188,508),'triangle cost mismatch')
    result=dict(verdict='PASS',mesh=measured,controls=controls,fit=fit_metrics,fbx=source,cost_140=dict(original=original*count,lite=lite*count,fallback=fallback*count,saved=(original-lite)*count,over_fallback=(lite-fallback)*count,reduction_pct=100*(original-lite)/original),hashes={str(p.relative_to(root)):sha256(p.read_bytes()).hexdigest() for p in [fit,*sorted(proto.iterdir())] if p.is_file()})
    print(json.dumps(result,indent=2))

if __name__=='__main__': main()
