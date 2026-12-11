#!/bin/bash
# Proves the view-capture instrumentation is identical on base and candidate, using git only (no checkout,
# no Unreal). Usage from WSL: bash verify_instrumentation.sh <repo dir as Windows path> [git]
# Default git is Windows Git (has LFS); any git that can read the repo works.
set -e
W=${1:-'C:\Users\addve\Documents\ChatGPT\Shieldbreak-keel-view11-probe'}
G=${2:-"/mnt/c/Program Files/Git/cmd/git.exe"}
B=c6e00098aa9190eed810af370fd578d02e652736   # product base
C=c19d1828ad935da34aa15394631809b7a7b493a0   # product candidate
BI=0a1d3f787620fbbb87a150a78a8de89e9a3b8570  # base + instrumentation      (wt/t_c9a775ba~1)
CI=407bbd5bc2a4763772fb143bf0c508361e1e1646  # candidate + instrumentation (wt/t_c9a775ba-c19d182)
LIST="Source/Shieldbreak/Test/ShieldbreakSelfTest.cpp Source/Shieldbreak/Test/ShieldbreakSelfTest.h Source/Shieldbreak/Test/ShieldbreakViewCapture.cpp Tools/CaptureViewFrameTime.ps1 Tools/tests/test_validate_view_capture.py Tools/validate_view_capture.py"
WANT=$(echo $LIST | tr ' ' '\n' | sort | tr '\n' ' ')
for pair in "$B $BI" "$C $CI"; do
  set -- $pair
  echo "$1 -> $2"
  [ "$("$G" -C "$W" rev-parse $2^)" = "$1" ] && echo "  parent is the product SHA"
  CH=$("$G" -C "$W" diff --name-only $1 $2 | tr -d '\r' | grep -v '^docs/' | sort | tr '\n' ' ')
  [ "$CH" = "$WANT" ] && echo "  changed files (outside docs/) = the six instrumentation files" || { echo "  MISMATCH: $CH"; exit 1; }
  echo "  instrumentation patch-id $("$G" -C "$W" diff $1 $2 -- $LIST | "$G" -C "$W" patch-id --stable | cut -d' ' -f1)"
  "$G" -C "$W" grep -n '11_hero_breach' $2 -- Source/Shieldbreak/Test/ShieldbreakSelfTest.cpp | tr -d '\r'
done
if diff <("$G" -C "$W" diff $BI $CI | grep -v '^index ') <("$G" -C "$W" diff $B $C | grep -v '^index '); then
  echo "product delta $BI..$CI == $B..$C (index lines aside)"
fi
for f in Source/Shieldbreak/Test/ShieldbreakViewCapture.cpp Tools/CaptureViewFrameTime.ps1 Tools/validate_view_capture.py Tools/tests/test_validate_view_capture.py; do
  [ "$("$G" -C "$W" rev-parse $BI:$f)" = "$("$G" -C "$W" rev-parse $CI:$f)" ] && echo "same blob: $f"
done
