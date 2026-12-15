"""Read-only report mutation, NOT a game run. Run only on the recorded b951fbe artifacts."""
import re, sys
from pathlib import Path
p=Path(sys.argv[1]); src=(p/'Source/Shieldbreak/Test/ShieldbreakSelfTest.cpp').read_text(encoding='utf-8-sig').splitlines()
assert src[5161].strip().startswith('SpawnTestBlock(')
assert [i for i in range(5145,5269) if re.search(r'\bGap\b',src[i-1])] == [5178,5230,5237]
assert 'Gap <= 3.f' in src[5236] and 'X >= Clear' in src[5232]
checks=['S->EntryFrames >= 0 && S->EntryFrames <= 1','Entries == 1 && Scrapes == 1 && S->FallFrames == 0','S->LandFrames >= 0 && S->LandFrames <= 1 && Move->IsSliding() && S->SpeedAfter > S->SpeedEdge * 0.8f','S->PenFrames == 0']
for j,line in enumerate([5249,5252,5256,5259]): assert checks[j] in src[line-1]
misses=[]
for cap in (30,60,120):
 for arm in ('on','off'):
  s=(p/'Saved/Logs'/f'b951fbe-curb40-fps{cap}-{arm}.txt').read_text(encoding='utf-8-sig')
  rows=[(int(f),float(x),float(h)) for f,x,h in re.findall(r'curb slide: frame (\d+), dt [\d.]+ ms, x ([-.\d]+) past the edge, gap ([-.\d]+) cm',s)]
  entry,starts,scrapes,falls,pens,land=map(int,re.search(r'entry after (\d+) frames, scrape after \d+, (\d+) starts, (\d+) scrapes, (\d+) falling frames, (\d+) penetrating frames, landed (\d+) frames',s).groups())
  dist,sliding,after,edge=map(float,re.search(r'landed \d+ frames / ([.\d]+) cm after clearing .*?sliding=(\d), ([.\d]+) uu/s 0.1 s after, ([.\d]+) at the edge',s).groups())
  clear=42.0 # edge-relative 40 cm capsule radius + 2; cross-check against every landing distance
  def judge(trajectory):
   frame0=next(f for f,x,h in trajectory if x>=clear)
   frame,x=next((f,x) for f,x,h in trajectory if x>=clear and h<=3)
   return (frame-frame0,x-clear,[0<=entry<=1,starts==scrapes==1 and falls==0,0<=frame-frame0<=1 and bool(sliding) and after>edge*.8,pens==0])
  t,d,ok=judge(rows); assert land==t and abs(d-dist)<.02, (cap,arm,land,t,d,dist)
  assert ok==[True,arm=='on',arm=='on',True]
  flat=[(f,x,0.14) for f,x,h in rows]; ft,fd,fok=judge(flat)
  print(cap,arm,'observed pre-edge gap',max(h for f,x,h in rows if x<0),'original',ok,'flat-gap mutation (other observations held fixed)',fok)
  if all(fok): misses.append((cap,arm))
print('Flat controls not rejected by four predicates:',misses)
sys.exit(1 if misses else 0)
