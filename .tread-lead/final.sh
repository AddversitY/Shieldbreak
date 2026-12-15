#!/usr/bin/env bash
# t_4073c5bc: rerun from this private detached review tree after handoff replay.
set -euxo pipefail
cd "$HERMES_KANBAN_WORKSPACE"
export GIT_NO_LAZY_FETCH=1 GIT_LFS_SKIP_SMUDGE=1 GIT_OPTIONAL_LOCKS=0 GIT_ALLOW_PROTOCOL=none
D=.tread-lead
q=.tread-qa-evidence
p=docs/playtests/keel_tread_lite
fit=docs/playtests/keel_deck_fit
head=1aff5ebd379106ea9bdd4e18138569f7343efc5d
base=460010034bbdc48e8674a901eb8844e14804bcb0
live=c91559ef1c7d29367ad0064d3cd1bf9396abd9c8
separate=3c51b0282ceb31834b244f7a70f3ef4cc72683d9
test "$(git rev-parse HEAD)" = "$head"
test "$(git rev-parse refs/heads/visuals/keel-tread-lite)" = "$head"
test "$(git rev-parse HEAD^)" = "$base"
test "$(git rev-parse HEAD^^)" = "$live"
test "$(git merge-base "$separate" HEAD)" = "$live"
git diff --name-status "$base" HEAD
test "$(git diff --diff-filter=A --name-only "$base" HEAD | wc -l)" -eq 8
git diff --check "$base" HEAD
git diff --exit-code "$base" HEAD -- . ":!$p"
git diff --exit-code "$live" HEAD -- . ":!$p" ":!$fit"
for f in "$p"/*; do git cat-file blob "HEAD:$f" | cmp - "$f"; done
for f in "$fit"/keel_deck_fit_{plan.png,manifest.json} Art/Export/MapKit/*.fbx Art/Export/palette.json Art/blender/build_keel_shell_kit.py; do git cat-file blob "$base:$f" | cmp - "$f"; done
printf '%s  %s\n' 9e4730fff9e5fc95af7bc250eea9fe69124192871b24e65ca85f3b219ef4cffe "$D/t_b30268b4-qa.tar.gz" | sha256sum -c -
for f in independent.py independent.json replay.sh replay.log; do tar -xOzf "$D/t_b30268b4-qa.tar.gz" "$f" | cmp - "$D/qa/$f"; done
cmp "$q/independent.py" "$D/qa/independent.py"
cmp "$q/independent.json" "$D/qa/independent.json"
nice -n 19 python3 -IB "$q/independent.py" | cmp - "$D/qa/independent.json"
nice -n 19 python3 -IB "$D/challenge.py" | cmp - "$D/challenge.json"
nice -n 19 python3 -IB "$D/sections.py" | cmp - "$D/sections.json"
python3 -IB -c 'import contextlib,runpy,io,math,json,pathlib,xml.etree.ElementTree as ET
from itertools import pairwise
with contextlib.redirect_stdout(io.StringIO()): d=runpy.run_path(".tread-lead/sections.py")
top=[]
for m,poly in d["orig"]:
 if m==d["H"]:
  for a,b in pairwise(poly+poly[:1]):
   if abs(a[1]-100)<.0001 and abs(b[1]-100)<.0001 and a[0]<11<b[0]:
    z=a[2]+(11-a[0])*(b[2]-a[2])/(b[0]-a[0]); print("FBX edge near Y=100",a,b,"X=11 interpolated Z=",z); top.append(z)
assert len(top)==2 and abs(max(top)-d["actual"])<.00001
svg=ET.parse(d["P"]/"keel_tread_lite_comparison.svg"); orig=svg.find(".//{*}polyline"); x,y=map(float,orig.attrib["points"].split()[-1].split(","))
assert x==764 and abs(832-(d["drawn"]+2.3)/2.55*216-y)<.051
print("Panel 4 SVG endpoint",x,y,"drawn local Z",d["drawn"],"vs interpolated",max(top))
qa=json.loads(pathlib.Path(".tread-lead/qa/independent.json").read_text()); lead=json.loads(pathlib.Path(".tread-lead/challenge.json").read_text()); assert len(qa["controls"])==11 and len(lead["qa_rejections"])==4
logs=[pathlib.Path(".tread-lead/"+prefix+"replay.log").read_text().splitlines() for prefix in ("qa/", "")]; tests=[[s for s in log if s.startswith("test_") and s.endswith(" ... ok")] for log in logs]; assert tests[0]==tests[1] and len(set(tests[0]))==21
for log in logs:
 assert all(k+" exit: 0" in log for k in ["independent probe","replay A","replay B","all byte comparisons","upstream suite"])
 assert sum(s.startswith("+ cmp ") for s in log)==10
print("Reproduced QA JSON, controls and lead results; QA and Lead identical 21 test names/outcomes and 10 file comparisons each.")'
git diff --exit-code HEAD -- .
git status --porcelain=v1
printf 'PASS t_4073c5bc local geometry evidence only\n'
