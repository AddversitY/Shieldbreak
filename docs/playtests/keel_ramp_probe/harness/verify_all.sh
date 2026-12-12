#!/usr/bin/env bash
# Full red/green + equivalence + mutation-control run for the SM_FLOOR_08 lazy probe.
#   verify_all.sh <repo> <base_sha> (rev <cand_sha> | tree <dir>)
# Expectations:
#   base       RED   (probe runs on faces that cannot read it)
#   candidate  GREEN (0 unused calls, exactly 1 where read)
#   behavior.txt of base and candidate byte-identical (materials, loads, MID params, return values, fallback)
#   every mutation of the candidate is caught: RED, or behavior.txt differs from base
# OUTROOT (default ./out) must not contain the labels yet. Exit 0 only if every expectation holds.
set -u
HERE="$(cd "$(dirname "$0")" && pwd)"
REPO="$1"; BASE="$2"; KIND="$3"; CAND="$4"
export OUTROOT="${OUTROOT:-$HERE/out}"
FAIL=0
"$HERE/run.sh" base rev "$BASE" "$REPO"; RC=$?
echo "base exit $RC (want 1)"; [ $RC -eq 1 ] || FAIL=1
if [ "$KIND" = rev ]; then CSRC=(rev "$CAND" "$REPO"); else CSRC=(tree "$CAND"); fi
"$HERE/run.sh" candidate "${CSRC[@]}"; RC=$?
echo "candidate exit $RC (want 0)"; [ $RC -eq 0 ] || FAIL=1
if cmp "$OUTROOT/base/dumps/behavior.txt" "$OUTROOT/candidate/dumps/behavior.txt"; then
	echo "behavior identical: $(wc -l < "$OUTROOT/candidate/dumps/behavior.txt") scenarios"
else
	echo "behavior DIFFERS"; FAIL=1
fi
for M in eager double drop_probe ignore_packkit swap_frame_hazard no_mauvedark_ramp; do
	"$HERE/run.sh" "mut_$M" "${CSRC[@]}" "$M" > "$OUTROOT/mut_$M.run.log" 2>&1; RC=$?
	SAME=identical
	cmp -s "$OUTROOT/base/dumps/behavior.txt" "$OUTROOT/mut_$M/dumps/behavior.txt" || SAME=differs
	if [ $RC -eq 1 ] || { [ $RC -eq 0 ] && [ $SAME = differs ]; }; then V=CAUGHT; else V=MISSED; FAIL=1; fi
	echo "mutation $M: exit $RC behavior $SAME -> $V ($(tail -n 2 "$OUTROOT/mut_$M/test.log" 2>/dev/null | head -n 1))"
done
echo "verify_all $([ $FAIL -eq 0 ] && echo PASS || echo FAIL)"
exit $FAIL
