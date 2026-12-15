#!/usr/bin/env python3
"""Run from repo root: nice -n 19 python3 -I qa-evidence/independent.py.
Only production slices and the UE API shim; no Engine cutter or assertion code.
"""
import ast
from collections import Counter
from hashlib import sha256
import json
import math
from pathlib import Path
import re
import shlex
import subprocess
import sys

BASE='c91559ef1c7d29367ad0064d3cd1bf9396abd9c8'
UNFIXED='3c51b0282ceb31834b244f7a70f3ef4cc72683d9'
HEAD='669db713d4bd1df08db1e0de73f8b4385d6b8500'
VIS='460010034bbdc48e8674a901eb8844e14804bcb0'
P=Path(__file__).resolve().parent
G='Source/Shieldbreak/Game/'
SHIM=Path('docs/playtests/keel_fallback_deck/harness').resolve()

def blob(rev,path):
    return subprocess.check_output(['git','show',f'{rev}:{path}'])

def cut(src,sig,end):
    assert src.count(sig)==1, sig
    a=src.index(sig); b=src.index('\n'+end,a)+1+len(end)
    return src[a:b]+'\n'

def change(src,a,b):
    assert src.count(a)==1,a
    return src.replace(a,b)

MESHES=('Keel','Spire','Creekbed','Crucible','Bastion','Sanctum')

def emit(rev,label):
    arena=blob(rev,G+'ShieldbreakArena.cpp').decode()
    art=blob(rev,G+'ShieldbreakMapArt.cpp').decode()
    data=blob(rev,G+'ShieldbreakMapsData.cpp').decode()
    header=blob(rev,G+'ShieldbreakMapArt.h').decode()
    types=''.join(cut(header,'struct '+n+'\n{','};') for n in ('FShieldbreakMapLook','FShieldbreakArtGroup'))
    layout='static void Populate(const std::string& m, FShieldbreakMapLayout& L) {\n'
    for m in MESHES:
        body=cut(data,f'\tvoid Build{m}(FShieldbreakMapLayout& L)\n','\t}')
        layout+=f'if (m=="{m}") {{\n'+''.join(line+'\n' for line in body.splitlines() if re.match(r'^\t\tL\.(Blocks\.Add|Ramps\.Add|HalfExtent =|FloorZ =|MaxZ =|bIndoor =|DisplayName =)',line))+'return; }\n'
    layout+='throw std::runtime_error(m); }\n'
    if label=='split-mesh':
        art=change(art,'{ TEXT("FloorMetal"), TEXT("FloorMetal") }','{ TEXT("FloorMetal"), TEXT("FloorMetal2") }')
    priv=art[art.index('\tstruct FCladRecipe'):art.index('\t/** Sandstone skin')]
    helper=''.join(cut(arena,'\t'+n,'\t}') for n in ('bool UsesLumen()', 'UStaticMesh* LoadKeelShell(', 'bool KeelShellOn('))
    if rev!=BASE: helper+=cut(arena,'\tTArray<FBox> KeelFallbackDeckSlabs(', '\t}')
    pub=''.join(cut(art,sig,'}') for sig in ('const FShieldbreakMapLook& ShieldbreakMapArt::GetLook(', 'TArray<FShieldbreakArtGroup> ShieldbreakMapArt::Cladding('))
    production=types+'namespace ShieldbreakMapArt { const FShieldbreakMapLook& GetLook(FName); TArray<FShieldbreakArtGroup> Cladding(FName, const FShieldbreakMapLayout&); }\n'
    production+='namespace ShieldbreakMapArtPrivate {\n'+cut(art,'\tTArray<FTransform>& Group(', '\t}')+priv+'}\n'+pub
    production+='namespace ShieldbreakArenaPrivate {\n'+helper+'}\n'+layout
    pack=cut(arena,'bool AShieldbreakArena::BuildKeelPackKit()\n','}')
    assert pack.count('return false;')==1 and pack.endswith('\treturn true;\n}\n')
    prefix=pack[:pack.index('\tTArray<UInstancedStaticMeshComponent*> WallSets')]
    # Intercept after actual loads/branch inputs, BEFORE the unchanged full UE pack builder creates any components.
    prefix=change(prefix,'\tif (Walls.Num() == 0 || Floors.Num() == 0)', '\tWallsProbe:;\n\tthis->Walls=Walls.Num(); this->Floors=Floors.Num(); Season=bUsingSeasonFloors; ++Attempts;\n\tif (Walls.Num() == 0 || Floors.Num() == 0)').replace('\tWallsProbe:;\n','')
    build=cut(arena,'void AShieldbreakArena::BuildCladding()\n','}')
    if label=='default':
        build=change(build,'FParse::Param(FCommandLine::Get(), TEXT("SBKeelFallbackDeck"))','true')
    if label=='lost':
        build=change(build,'\t\t\t\tif (!FallbackDeck)', '\t\t\t\tif (std::abs(At.X + 3714.2857142857) < 0.001 && At.Y == -1800.0) continue;\n\t\t\t\tif (!FallbackDeck)')
    if label=='underside':
        build=change(build,' && Group.Piece != FName(TEXT("FloorDark"))','')
        # The authored room roof begins at Z=1500; CladTop on its underside emits Z=1499.
        build=change(build,'return At.X > S.Min.X','return (Group.Piece == FName(TEXT("FloorDark")) && At.Z == 1499.0) || At.X > S.Min.X')
        build=change(build,'[&At](const FBox& S)','[&At,&Group](const FBox& S)')
    if label=='ramp':
        build=change(build,'[&At](const FBox& S)','[&At,&Group](const FBox& S)')
        build=change(build,'return At.X > S.Min.X','return (Group.Piece == FName(TEXT("FloorMetal2")) && Instance.Rotator().Pitch != 0) || At.X > S.Min.X')
        build=change(build,'[&At,&Group](const FBox& S)','[&At,&Group,&Instance](const FBox& S)')
        build=change(build,'Instance.GetUnitAxis(EAxis::Z).Z < 0.999','(Group.Piece != FName(TEXT("FloorMetal2")) && Instance.GetUnitAxis(EAxis::Z).Z < 0.999)')
    if label=='overlay':
        build=change(build,'++DeckCount;','++DeckCount; Kept.Add(Instance);')
    if label=='z':
        build=change(build,'Slab->Max.Z + 0.6','Slab->Max.Z + 1.0')
    paths=prefix+'\treturn Pack=true;\n}\n'+build
    out=P/'independent'/label; out.mkdir(parents=True,exist_ok=True)
    for n,body in [('production.inc',production),('paths.inc',paths)]:
        (out/n).write_text(body); print(f'{label} {n} sha256={sha256(body.encode()).hexdigest()}')
    command=[str(P/'bounded-g++'),'-std=c++20','-O0','-Werror=return-type','-I'+str(out),'-I'+str(SHIM),str(P/'probe.cpp'),'-o',str(out/'probe')]
    print(shlex.join(command),flush=True)
    subprocess.run(command,check=True); print('compile exit=0')
    return out/'probe'


def capture(exe,scenario='',logs=None):
    args=[str(exe)]+([scenario] if scenario else [])
    print(shlex.join(args),flush=True)
    result=subprocess.check_output(args,timeout=12); print(f'capture exit=0 sha256={sha256(result).hexdigest()}')
    by={}; blocks={}
    for row in result.decode().splitlines():
        tag,*args=row.split('\t')
        if tag=='S':
            k,on,*meta=args; key=k,int(on); assert key not in by
            components=[]; by[key]=(tuple(map(int,meta)),components)
        elif tag=='B':
            i,style,*axes=args; blocks[int(i)]=(style,tuple(map(float,axes)))
        elif tag=='C':
            name,mesh,*properties=args; component=(name,mesh,tuple(map(int,properties))); ts=[]
            components.append((component,ts))
        elif tag=='T':
            assert len(args)==9; ts.append(tuple(map(float,args)))
        elif tag=='L':
            if logs is not None: logs.setdefault(key,[]).append(args[0])
        else: raise AssertionError(row)
    return by,blocks


def art_model(manifest):
    path='Art/blender/build_keel_shell_kit.py'; text=blob(BASE,path).decode(); module=ast.parse(text)
    n=next(n for n in module.body if isinstance(n,ast.FunctionDef) and n.name=='build_floor_plate')
    bay=next(n for n in module.body if isinstance(n,ast.Assign) and any(isinstance(a,ast.Name) and a.id=='BAY' for a in n.targets))
    def box(name,c,d,mat,**kw):
        return dict(mat=mat, bounds=tuple(c[i]+sgn*d[i]/2 for sgn in [-1,1] for i in range(3)))
    def plate(name,o,x,y,rect,t,mat,**kw):
        x0,x1,y0,y1,_=rect
        return dict(mat=mat,bounds=(x0,y0,o[2],x1,y1,o[2]+t))
    env=dict(PREFIX='',Vector=tuple,box=box,soft=lambda p,**k:p,planar_plate=plate,chamfer_rect=lambda *p:p)
    exec(compile(ast.Module(body=[bay,n],type_ignores=[]),path,'exec'),env)
    layers=env['build_floor_plate']()
    assert Counter(x['mat'] for x in layers)=={'ShellGrate':1,'ShellHull':4,'ShellSteel':16}
    grate=layers[0]['bounds']; mesh_z=max(l['bounds'][-1] for l in layers)
    assert grate==(-200,-200,-16,200,200,-2) and mesh_z==manifest['floorplate_geometry']['local_z_layers_cm']['treads_shell_steel'][1]==0.8
    assert min(l['bounds'][0] for l in layers[1:] if l['mat']=='ShellHull')==-196  # 4 cm edge, 8 cm internal authored seam
    return grate,mesh_z


def decks(cs): return [(c,t) for c,ts in cs if c[0]=='KeelFallbackDeck' for t in ts]
def instances(cs): return sum(len(ts) for _,ts in cs)

def near(a,b,tol=1e-6):
    return math.isclose(a,b,rel_tol=0,abs_tol=tol)


def exact_fit(off,on,block_data,manifest,geomet):
    # Check actual captured target block source, not only manifest labels/counts.
    for s in manifest['target_slabs']:
        assert block_data[s['block_index']]==(s['style'], tuple(s['min_cm']+s['max_cm']))
    grate,tread=geomet
    expected=sorted(manifest['tiles'],key=lambda t: t['center_cm'])
    got=sorted(decks(on),key=lambda d: d[1])
    assert len(got)==len(expected)==140, f'deck tiles expected 140, observed {len(got)}'
    assert len(on)==len(off)+1==14 and instances(off)==instances(on)==5686, 'ISM/instance budget or double-layer'
    by_id={}; leftovers=[]; removed=[]
    for c,ts in off:
        kept=[]
        for t in ts:
            x,y,z,p,yaw,r,sx,sy,sz=t
            # Exact source slab membership, exact expected hull piece, 1 cm lift and yaw 90.
            if c[1].endswith('/SM_H_FloorMetal.SM_H_FloorMetal') and z==351 and p==r==0 and yaw==90 and any(
              s['min_cm'][0]<x<s['max_cm'][0] and s['min_cm'][1]<y<s['max_cm'][1] for s in manifest['target_slabs']):
                removed.append((x,y,400*sy,400*sx))
            else: kept.append(t)
        leftovers.append((c,kept))
    assert [(c,t) for c,t in on if c[0]!='KeelFallbackDeck']==leftovers, 'other transforms/components changed (including ramps/undersides)'
    assert len(removed)==140
    assert sum(len(ts) for c,ts in leftovers if c[1].endswith('/SM_H_FloorMetal.SM_H_FloorMetal'))==85
    max_z=0.0
    for (c,t),e,h in zip(got,expected,sorted(removed),strict=True):
        x,y,z,p,yaw,r,sx,sy,sz=t
        assert all(map(math.isfinite,t)) and min(sx,sy,sz)>0
        assert c==('KeelFallbackDeck','/Game/Shieldbreak/Art/MapKit/SM_SB_Kit_KeelShell_FloorPlate.SM_SB_Kit_KeelShell_FloorPlate',(0,0,0,1,0,0)),c
        env=z+tread*sz-350
        max_z=max(max_z,env)
        assert env<=1.4+1e-9 and near(env,1.4) and z+grate[-1]*sz<350, f'bad tread envelope {env}'
        assert (p,yaw,r,sz)==(0,0,0,1)
        assert all(near(a,b) for a,b in zip((x,y,z),e['center_cm'],strict=True)),e['tile_id']
        footprint=tuple((x if i%2==0 else y)+q*(sx if i%2==0 else sy) for i,q in enumerate((grate[0],grate[1],grate[3],grate[4])))
        assert all(near(a,b) for a,b in zip(footprint,e['bounds_xy_cm'],strict=True)),e['tile_id']
        assert all(near(a,b) for a,b in zip((x,y,400*sx,400*sy),h,strict=True)),e['tile_id']
        by_id[e['tile_id']]=(t,footprint)
    max_error=0.0
    for slab in manifest['target_slabs']:
        grid={(e['ix'],e['iy']):by_id[e['tile_id']][1] for e in expected if e['slab_id']==slab['slab_id']}
        nx,ny=manifest['grid_fit']['tiles_per_slab_xy']; assert len(grid)==nx*ny
        for i in range(nx):
            for j in range(ny):
                x0,y0,x1,y1=grid[i,j]
                ds=(x0-(grid[i-1,j][2] if i else slab['min_cm'][0]), y0-(grid[i,j-1][3] if j else slab['min_cm'][1]),
                    x1-(grid[i+1,j][0] if i+1<nx else slab['max_cm'][0]), y1-(grid[i,j+1][1] if j+1<ny else slab['max_cm'][1]))
                max_error=max(max_error,*map(abs,ds)); assert all(abs(d)<1e-9 for d in ds)
    for e in expected:
        x,y,z,*other=by_id[e['tile_id']][0]
        tx,ty,tz,*ot=by_id[e['mirror_x_tile_id']][0]
        ux,uy,uz,*ou=by_id[e['mirror_y_tile_id']][0]
        assert all(near(a,b) for a,b in zip((-x,y,z,*other),(tx,ty,tz,*ot),strict=True))
        assert all(near(a,b) for a,b in zip((x,-y,z,*other),(ux,uy,uz,*ou),strict=True))
    return max_z,max_error


def main():
    manifest_raw=blob(VIS,'docs/playtests/keel_deck_fit/keel_deck_fit_manifest.json')
    m=json.loads(manifest_raw); geom=art_model(m)
    print(f'manifest sha256={sha256(manifest_raw).hexdigest()}')
    for path,info in m['provenance']['input_files'].items():
        raw=blob(BASE,path); actual=sha256(raw).hexdigest(); assert actual==info['sha256'],path
        if not path.endswith('ShieldbreakArena.cpp'): assert raw==blob(HEAD,path),path
        print(f'input {path} sha256={actual}')
    b,bb=capture(emit(BASE,'base')); ul={}; cl={}
    u,ub=capture(emit(UNFIXED,'unfixed'),logs=ul)
    c,cb=capture(emit(HEAD,'candidate'),logs=cl)
    assert c.keys()==b.keys()==u.keys() and bb==cb==ub
    def fit(rs,blocks=cb): return exact_fit(rs['missing',0][1],rs['missing',1][1],blocks,m,geom)
    try: fit(b,bb)
    except AssertionError as e: assert 'observed 0' in str(e); print(f'BASE RED (logical exit 1): {e}')
    else: raise AssertionError('base fit unexpectedly passes')
    z,xy=fit(c); print(f'EXACT FIT GREEN: 140 matched transforms and rectangles, 140 exact removals, max Z above slab={z:.9f} cm, max XY grid edge error={xy:.12g} cm')
    assert fit(u)==(z,xy) and all(c['missing',i]==u['missing',i] for i in (0,1))
    centers=[t['center_cm'] for t in m['tiles']]
    assert not any(abs(x)>3860 and abs(y)<2000 for x,y,z in centers)
    print('InSlice eligible=0 maxAbsX=',max(abs(x) for x,y,z in centers))
    bridges={'bridges-only','bridges-deck-first'}
    for s in sorted(bridges):
        off,on=(s,0),(s,1)
        assert u[off]==c[off]==b[off]==b[on]
        assert instances(u[off][1])==5686 and len(u[off][1])==13
        assert len(decks(u[on][1]))==140 and instances(u[on][1])==5686 and len(u[on][1])==14
        assert u[off]!=u[on] and '(visual only)' in ul[on][0]
        assert c[off]==c[on] and not any(k[0]=='KeelFallbackDeck' for k,_ in c[on][1])
        assert off not in cl and cl[on]==['Keel fallback deck: 0 approach-slab top plates replaced by shell FloorPlate on 0 slabs (off: -SBKeelAlienBridgesOnly keeps the shell deck to the bridges).']
        print(f'{s}: OLD RED 5546 hull + 140 deck; FINAL GREEN identical 5686 hull transforms, 13 components, no deck component: {cl[on][0]}')
    assert {k for k in c if c[k]!=u[k]}=={(s,1) for s in bridges}
    full={'minimal-mech':(1,1,0),'wall-season':(1,1,1),'full':(4,3,1),'full-mech':(4,3,0),'full-mech-override':(4,3,0)}
    partial={'missing':(0,0,0),'wall-only':(1,0,0),'mech-floor-only':(0,1,0),'season-only':(0,1,1),'season-disabled':(1,0,0)}
    positive=set(partial)|{'listen','client','legacy-walls','legacy-window','depth-off','tint','split-mesh'}
    future={'shift':140,'resize':168}
    for name,on in c:
        meta,cs=c[name,on]; d=decks(cs); assert meta[-2]==meta[-1]==len(cs)
        old_meta,old_cs=b[name,on]; assert meta[:5]==old_meta[:5]
        if name in full or name in partial:
            assert meta[:5]==(1,*((full|partial)[name]),int(name in full)), (name,meta)
        if name in full | dict.fromkeys(('explicit-packs-off','explicit-packkit-off','cladding-off','dedicated')) or name in MESHES[1:]:
            assert not d
            if name not in full: assert meta[:5]==(0,-1,-1,0,0)
        expected=(140 if name in positive else future.get(name,0)) if on else 0
        assert len(d)==expected,(name,on,len(d),expected)
        assert (meta,cs)==(old_meta,old_cs) if not expected else instances(cs)==instances(old_cs),(name,on)
        if on:
            print(f'{name:24} loads/pack={meta[:5]} OLD->NEW components {len(old_cs)}->{len(cs)}, instances {instances(old_cs)}->{instances(cs)}, deck={len(d)}')
    # Future-only layouts: a synthetic checkerboard with second required hull mesh missing has partial conversion.
    split,_=capture(emit(HEAD,'split-mesh'),'split-mesh')
    split_counts=tuple(len(decks(split['split-mesh',i][1])) for i in (0,1))
    assert split_counts==(0,70),split_counts
    print(f'FUTURE split-recipe with missing FloorMetal2: deck counts {split_counts}; not an authored-layout failure')
    print(f'{len(c)} scenario runs per revision; all {len(c)-len(positive)-len(future)} zero-deck runs identical including parsed 17-digit transforms')
    for mutant in ('default','lost','underside','ramp','overlay','z'):
        rs,blocks=capture(emit(HEAD,mutant),'missing')
        try:
            assert not decks(rs['missing',0][1]),'deck appeared without opt-in'
            fit(rs,blocks)
        except AssertionError as e: print(f'MUTATION {mutant} RED (logical exit 1): {e}')
        else: raise AssertionError(f'mutant survived: {mutant}')
    budget=m['budget_comparison']; old=budget['old_fallback_on_target_slabs']; new=budget['target_no_fab_replacement']
    n=140*new['approx_tris_per_instance']; lo,hi=old['approx_source_tris_on_slabs_range']
    print(f'ESTIMATED SOURCE TRIS ONLY: {n} replacement; delta {n-hi}..{n-lo} (nominal {n-old["approx_source_tris_on_slabs"]}); not GPU/Nanite/FPS')
    print('INDEPENDENT VERDICT: exact authored scope GREEN; explicitly flagged future layout/partial-input risks')

if __name__=='__main__': main()
