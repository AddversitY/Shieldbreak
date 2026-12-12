#!/usr/bin/env bash
# Build and run the ramp-probe harness against one source: a git revision or a working tree.
#   run.sh <label> rev <sha> <repo> [mutation]   |   run.sh <label> tree <dir> [mutation]
# Output goes to $OUTROOT/<label>/ (OUTROOT defaults to ./out); the directory must not exist yet.
# Exit: 0 GREEN, 1 RED, 2 cut/build failure.
set -u
HERE="$(cd "$(dirname "$0")" && pwd)"
LABEL="$1"; KIND="$2"
OUT="${OUTROOT:-$HERE/out}/$LABEL"
if [ "$KIND" = rev ]; then SRC=(--rev "$3" --repo "$4"); MUT="${5:-}"; else SRC=(--tree "$3"); MUT="${4:-}"; fi
mkdir -p "$(dirname "$OUT")"
python3 -I -B "$HERE/cut.py" "${SRC[@]}" --out "$OUT/cut" ${MUT:+--mutate "$MUT"} || exit 2
mkdir -p "$OUT/dumps"
nice -n 19 g++ -std=c++20 -O0 -Wall -Wextra -Wshadow -Werror=return-type -I"$OUT/cut" -I"$HERE" "$HERE/test_ramp_probe.cpp" -o "$OUT/test" \
	> "$OUT/build.log" 2>&1
BUILD=$?
echo "build exit $BUILD (warnings: $(grep -c 'warning:' "$OUT/build.log"))"
[ $BUILD -eq 0 ] || { cat "$OUT/build.log"; exit 2; }
"$OUT/test" "$OUT/dumps" > "$OUT/test.log" 2>&1
RC=$?
echo "test exit $RC"
tail -n 2 "$OUT/test.log"
exit $RC
