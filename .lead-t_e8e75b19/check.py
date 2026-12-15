"""Independent readback of raw lead C++ output; no import of Engine's parser or scorer. Run with -I -B."""
from pathlib import Path
from collections import Counter,defaultdict
import sys,os,re,hashlib,difflib
assert __debug__ and os.getpriority(os.PRIO_PROCESS,0)==19 and len(os.sched_getaffinity(0))==1
out=Path(__file__).resolve().parent/sys.argv[1]
head=(out/'head.cpp').read_text()
for mut,src,dst in [('noactor',' && Support.HitResult.GetActor() == CurbActor',''),('cached','Move->FindFloor(Loc, Support, false);','Move->FindFloor(Loc, Support, true);')]:
    edit=(out/(mut+'.cpp')).read_text()
    assert head.count(src)==1 and edit==head.replace(src,dst)
    print(''.join(difflib.unified_diff(head.splitlines(True),edit.splitlines(True),'head',mut,n=0)))
# Verify verbatim source cuts independently of the extraction routine.
source=Path('Source/Shieldbreak/Test/ShieldbreakSelfTest.cpp').read_text(encoding='utf-8-sig')
for a,b in [('\t{\n\t\tstruct FCurbSlide\n','}, 8.f, 4 });\n\t}\n'),('\tif (StepIndex >= 0 && Steps.IsValidIndex(StepIndex))','\n}\n\nvoid AShieldbreakSelfTest::Finish()')]:
    i=source.index(a); j=source.index(b,i)+(len(b) if a.startswith('\t{') else 0)
    cut=source[i:j];assert head.count(cut)==1
    print('exact cut',hashlib.sha256(cut.encode()).hexdigest())
clocks=['10.0','1.0','3.7','25.3','100.9','517.2']
inputs={}
for part in (out/'cases').read_text().split('scenario ')[1:]:
    key, *lines=part.splitlines();assert key not in inputs
    assert 't0 '+clocks[int(key.split('@t')[1])] in lines
    inputs[key]=lines
assert len(inputs)==612
names=['A crouch at sprint speed starts the slide within one frame','One crouch over a 40 cm curb is one slide: one start, one scrape, never airborne','...down on the lower floor within a frame of clearing the edge, still sliding, keeping its speed','...and the capsule never sinks into the curb or floor']
w='Curb slide test crossed the 40 cm curb top before clearing its edge'
title='One crouch is one slide over a 40 cm curb'
worlds='shelf swap stale preonly nocollide unwalkable invalid nullactor destroyed destroyed_null lowcurb hover'.split()
expected_changes={'base':set('support_'+s for s in worlds[:-1]),'noactor':set('support_'+s for s in ['shelf','swap','stale','preonly','nullactor']),'cached':{'support_stale','fresh_badcache'},'head':set()}
parsed={}; profile={}; table=defaultdict(set); byrate=defaultdict(set); totals=Counter(); exact=Counter()
for kind in ('head','base','noactor','cached'):
    rows=parsed[kind]={}; delta=Counter()
    for part in (out/(kind+'.log')).read_text().split('== ')[1:]:
        first,model,h,*lines=part.splitlines(); key=first.split()[0]
        assert key not in rows and key in inputs and h.strip()=='-- '+title
        m=re.fullmatch(r'(.*?)_fps(30|60|120)(_on|_off)?@t([0-5])',key); assert m,key
        case=m[1]+(m[3] or ''); rate=int(m[2]); idx=int(m[4]); ctx=(kind,key)
        data={k:int(v) for k,v in re.findall(r'(\w+)=(\d+)',first+' '+model)}
        p,f,q,c,o,press=[data[k] for k in ('passed','failed','fresh_queries','curb_top','other_top','presses')]
        assert data['finished']==data['blocks']==1 and data['replayed']>=0,ctx
        lines=[l.strip() for l in lines]; verdicts=[(l[:4],l[6:].split('  -- ')[0]) for l in lines if l.startswith(('PASS  ','FAIL  '))]
        assert (p,f)==(sum(k=='PASS' for k,l in verdicts),sum(k=='FAIL' for k,l in verdicts)),ctx
        assert press==int(not case.startswith(('null_','zero_press'))),ctx
        assert q==(0 if kind in ('base','cached') else c+o), (ctx,q,c,o)
        if case in ['support_shelf','support_swap','support_stale','fresh_badcache']:
            valid=case=='fresh_badcache'; assert (c>0)==valid and (o>0)!=valid,ctx
            assert [l for l in inputs[key] if l.startswith('f ')]==[l for l in inputs[f'replay_fps{rate}_on@t{idx}'] if l.startswith('f ')],ctx
            if case=='support_shelf':assert 'y 300' in inputs[key] and 'world 1' in inputs[key]
            if case=='support_swap':assert 'world 2' in inputs[key] and not any(l.startswith('y ') for l in inputs[key])
            byrate[kind,case,rate].add((p,f,c,o,q))
        if case=='valid_no_edge_window_sample':assert c>0 and not any(-20<=float(l.split()[2])<0 for l in inputs[key] if l.startswith('f ')),ctx
        if case.startswith('replay_'):
            assert c>0,ctx
            if kind=='head':
                report=Path(f'docs/playtests/curb_height_witness/inputs/b951fbe-curb40-fps{rate}-{case[7:]}.txt').read_text(encoding='utf-8-sig').splitlines()
                rec=[l for l in report[report.index('-- '+title)+1:] if l.startswith(('INFO  curb slide summary:','PASS  ','FAIL  '))][:5]
                got=[l for l in lines if l.startswith(('INFO  curb slide summary:','PASS  ','FAIL  '))]
                if got==rec:exact[rate,case]+=1
        if case in ('zero_press_timeout','timeout_hitch'):
            want=[('FAIL',title+' finished in time'),('FAIL',title+' ran all its checks')];assert q==0 and any('0 of 4 checks' in l for l in lines) and any('timed out after 8.0 s' in l for l in lines),ctx
        elif case.startswith('null_'):
            want=[('FAIL','Curb slide test '+('has a moving pawn with audio' if case=='null_pawn' else 'spawned its 40 cm curb')),('FAIL',title+' ran all its checks')]; assert q==0 and any('1 of 4 checks' in l for l in lines),ctx
        else:
            movement={'replay_off':{1,2},'early_end_on_top':{2},'unpressed_no_slide':{0,1,2},'invalid_falling_top_samples':{1}}.get(case,set())
            witness=case.startswith(('support_','wrong_height_','invalid_','elevated_','flat_'))
            if case in expected_changes[kind]:witness=not witness
            want=([('FAIL',w)] if witness else [])+[('FAIL' if i in movement else 'PASS',n) for i,n in enumerate(names)]
        assert verdicts==want,(ctx,verdicts,want)
        if kind=='head':
            table[case].add((press,p,f));totals[case,rate]+=1
            if case.startswith('support_'):assert c==0,ctx
        else:
            old=parsed['head'][key];assert old[1:]==(c,o,press,[l for l in lines if w not in l]),ctx
            if old[0]!=verdicts:delta[case]+=1
        rows[key]=(verdicts,c,o,press,[l for l in lines if w not in l])
    assert rows.keys()==inputs.keys() and delta==Counter({s:18 for s in expected_changes[kind]}),(kind,delta)
    print(kind,'rows',len(rows),'changed verdicts vs head',sum(delta.values()),dict(delta))
assert len(table)==34 and all(totals[s,r]==6 for s in table for r in (30,60,120))
assert len(exact)==6;print('exact summary + checks matches by rate and arm (of six clock origins):',dict(exact))
print('HEAD at 30/60/120 and all six origins: case -> presses,pass,fail')
for s,vals in sorted(table.items()):print(s,sorted(vals))
print('Per arm/rate: pass,fail,model_curb,model_other,fresh')
for k,v in sorted(byrate.items()):print(*k,sorted(v))
print('OK: raw fixtures, variants, coverage, counts and named failures verified.')
