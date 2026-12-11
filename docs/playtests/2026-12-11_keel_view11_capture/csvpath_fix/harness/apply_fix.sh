#!/bin/bash
# Apply the fix commit to other instrumented SHAs without a checkout (private index), create-only branch refs,
# then prove the instrumentation is identical: fix patch-id, cumulative product->HEAD instrumentation patch-id
# (what Tools/CaptureViewFrameTime.ps1 prints) and the ShieldbreakViewCapture.cpp blob.
# Usage: apply_fix.sh <fix sha> <scratch dir> <instrumented sha>:<product sha>:<new branch> ...
set -euo pipefail
G="/mnt/c/Program Files/Git/cmd/git.exe"
R='C:\Users\addve\Documents\ChatGPT\Shieldbreak'
FIX=$1; SCR=$2; shift 2
F=Source/Shieldbreak/Test/ShieldbreakViewCapture.cpp
INSTR=(Source/Shieldbreak/Test/ShieldbreakSelfTest.cpp Source/Shieldbreak/Test/ShieldbreakSelfTest.h "$F"
       Tools/CaptureViewFrameTime.ps1 Tools/tests/test_validate_view_capture.py Tools/validate_view_capture.py)
mkdir -p "$SCR"
"$G" -C "$R" diff-tree -p --binary "$FIX^" "$FIX" > "$SCR/fix.patch"
"$G" -C "$R" show -s --format=%B "$FIX" > "$SCR/fix.msg"
echo "fix $FIX patch-id $("$G" -C "$R" patch-id --stable < "$SCR/fix.patch" | cut -d' ' -f1)"
base_parent=$("$G" -C "$R" rev-parse "$FIX^")
echo "fix parent $base_parent: $F blob $("$G" -C "$R" rev-parse "$base_parent:$F")"
for spec in "$@"; do
  IFS=: read -r inst product branch <<<"$spec"
  inst=$("$G" -C "$R" rev-parse --verify "$inst^{commit}")
  echo "-- $inst ($branch) $F blob before $("$G" -C "$R" rev-parse "$inst:$F")"
  export GIT_INDEX_FILE="$(wslpath -w "$SCR")\\${branch//\//_}.idx" WSLENV=GIT_INDEX_FILE
  "$G" -C "$R" read-tree "$inst"
  "$G" -C "$R" apply --cached --check "$(wslpath -w "$SCR/fix.patch")"
  "$G" -C "$R" apply --cached "$(wslpath -w "$SCR/fix.patch")"
  tree=$("$G" -C "$R" write-tree)
  unset GIT_INDEX_FILE
  c=$("$G" -C "$R" -c user.name=AddversitY -c user.email=341202389+AddversitY@users.noreply.github.com \
      commit-tree "$tree" -p "$inst" -F "$(wslpath -w "$SCR/fix.msg")")
  "$G" -C "$R" update-ref "refs/heads/$branch" "$c" 0000000000000000000000000000000000000000
  echo "   new $c on refs/heads/$branch"
done
echo "== identity (instrumented sha, fix patch-id, cumulative instrumentation patch-id, $F blob, non-docs files changed vs product)"
for spec in "$FIX:$("$G" -C "$R" rev-parse "$FIX^^"):wt/t_f943c33c" "$@"; do
  IFS=: read -r inst product branch <<<"$spec"
  head=$("$G" -C "$R" rev-parse "refs/heads/$branch")
  fpid=$("$G" -C "$R" diff "$head^" "$head" | "$G" -C "$R" patch-id --stable | cut -d' ' -f1)
  cpid=$("$G" -C "$R" diff "$product" "$head" -- "${INSTR[@]}" | "$G" -C "$R" patch-id --stable | cut -d' ' -f1)
  blob=$("$G" -C "$R" rev-parse "$head:$F")
  files=$("$G" -C "$R" diff --name-only "$product" "$head" | grep -v '^docs/' | tr '\n' ' ')
  echo "$branch head=$head product=$product fix=$fpid cumulative=$cpid blob=$blob files=[$files]"
done
