#!/usr/bin/env bash
set -euo pipefail
umask 077
cd "$HERMES_KANBAN_WORKSPACE"
tmp=$TMPDIR/t_dc63ec5f.hbiGnpvr
[[ "$PWD" == /home/addversity/projects/Shieldbreak-fps-precision/curb-witness-review && "$HERMES_KANBAN_TASK" == t_dc63ec5f ]]
export GIT_NO_LAZY_FETCH=1 GIT_OPTIONAL_LOCKS=0 GIT_LFS_SKIP_SMUDGE=1
B=b951fbe32615f186dabb29a1b6701e8e0a8d2c37
C=b744d60a7a4506f772b0c8b8110a648485dd4a11
F=Source/Shieldbreak/Test/ShieldbreakSelfTest.cpp
H=docs/playtests/curb_height_witness
O=$tmp/$1
mkdir "$O"
exec > "$O/trace" 2>&1
set -x
date -Is
timeout 4s python3 -I -B "$tmp/gate.py"
[[ -z $(git status --porcelain) ]]
case "$1" in
red)
 [[ $(git rev-parse HEAD) == "$B" && $(git hash-object "$F") == 45e1c30929b469ec12e189876de179a356f92512 && $(readlink -f "$tmp/Source") == "$PWD/Source" ]]
 cmp "$tmp/base.cpp" "$F"
 rc=0; timeout 5s nice -n 19 python3 -I -B "$tmp/lead_curb_gap_1000.py" "$tmp" > "$O/result" || rc=$?
 [[ $rc == 1 ]]; cmp "$O/result" "$tmp/qa/qa-lead-base.out"
 unlink "$tmp/Source"
 timeout 8s git -c core.hooksPath=/dev/null -c submodule.recurse=false switch --detach "$C"
 [[ $(git rev-parse HEAD) == "$C" && $(git hash-object "$F") == 48576de0767bcca14306f183548953a0ea5cea7d ]]
 git diff --check "$B" "$C"
 sha256sum "$F" "$O/result"
 for i in "$tmp"/Saved/Logs/*.txt; do cmp "$i" "$H/inputs/${i##*/}"; done
 ;;
engine|qa2)
 [[ $(git rev-parse HEAD) == "$C" && $(git hash-object "$F") == 48576de0767bcca14306f183548953a0ea5cea7d ]]
 if [[ $1 == engine ]]; then
  timeout 35s nice -n 19 python3 -I -B "$H/harness/verify.py" "$tmp/base.cpp" "$F" "$tmp/Saved/Logs" "$O/out" > "$O/result"
  cmp "$O/out/report.txt" "$tmp/qa/qa-engine/report.txt"
  sha256sum "$O/out/report.txt"
 else
  rc=0; timeout 28s nice -n 19 python3 -I -B "$tmp/qa/qa_independent.py" "$F" "$H/harness" "$O/out" > "$O/result" || rc=$?
  [[ $rc == 1 ]]; cmp "$O/out/candidate.cpp" "$tmp/qa/qa-independent-v2/candidate.cpp"
  timeout 3s nice -n 19 "$O/out/candidate.bin" "$tmp/qa/qa-minimum.txt" > "$O/minimum.out"
  sha256sum "$O/minimum.out"
 fi
 sha256sum "$O/result"
 ;;
*) exit 3;;
esac
git status -sb
date -Is
