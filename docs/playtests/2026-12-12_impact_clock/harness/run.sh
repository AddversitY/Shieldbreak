#!/usr/bin/env bash
# usage: run.sh <label> <ShieldbreakSelfTest.h> <ShieldbreakImpactFXShots.cpp> <out_dir>   (out_dir must be new or empty; exit = harness exit)
set -u
here="$(cd "$(dirname "$0")" && pwd)"
label="$1"; header="$2"; cpp="$3"; out="$4"
mkdir -p "$out"
echo "== $label: header=$header cpp=$cpp"
timeout 60 python3 -I "$here/cut_impact.py" "$header" "$cpp" "$out" || exit 3
timeout 120 g++ -std=c++20 -O0 -Wall -Wextra -Wshadow -Wconversion -Werror=format -I"$out" \
	"$here/harness.cpp" -o "$out/harness" 2> "$out/compile.txt"
rc=$?
cat "$out/compile.txt"
[ $rc -eq 0 ] || { echo "COMPILE FAILED"; exit 4; }
echo "compile warnings: $(grep -c 'warning:' "$out/compile.txt")"
timeout 120 "$out/harness"
