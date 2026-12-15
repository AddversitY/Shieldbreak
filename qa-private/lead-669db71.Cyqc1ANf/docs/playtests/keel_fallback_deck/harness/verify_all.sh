#!/usr/bin/env bash
# Full offline evidence run for -SBKeelFallbackDeck.
#   verify_all.sh <repo> <baseline-sha> <candidate: tree DIR | rev SHA>
# 1. baseline revision must be RED (the opt-in does not exist there);
# 2. candidate must be GREEN;
# 3. every scenario dump except the two flagged positives must be byte-identical between baseline and candidate
#    (unflagged and all negative controls: same components, same instances, same hull log line);
# 4. every named mutation of the candidate must be RED.
# OUTROOT (default ./out) must not contain earlier results for these labels.
set -u
HERE="$(cd "$(dirname "$0")" && pwd)"
REPO="$1"; BASE="$2"; KIND="$3"; CAND="$4"
export OUTROOT="${OUTROOT:-$HERE/out}"
FAIL=0
expect() { # label expected-rc actual-rc
	if [ "$3" -eq "$2" ]; then echo "OK   $1 (exit $3)"; else echo "BAD  $1 (exit $3, wanted $2)"; FAIL=1; fi
}
echo "== baseline $BASE"
bash "$HERE/run.sh" baseline rev "$BASE" "$REPO"; expect baseline-red 1 $?
echo "== candidate $KIND $CAND"
if [ "$KIND" = rev ]; then bash "$HERE/run.sh" candidate rev "$CAND" "$REPO"; else bash "$HERE/run.sh" candidate tree "$CAND"; fi
expect candidate-green 0 $?
echo "== cross-revision dumps (baseline vs candidate)"
SAME=0; DIFF=0
for F in "$OUTROOT/baseline/dumps/"*.dump; do
	N="$(basename "$F")"
	case "$N" in S1_flag_missing_packs.dump) continue;; esac
	if cmp -s "$F" "$OUTROOT/candidate/dumps/$N"; then SAME=$((SAME+1)); else DIFF=$((DIFF+1)); echo "DIFF $N"; fi
done
echo "identical $SAME, different $DIFF"
# 29 original dumps plus the four B16 bridges-only dumps (t_d1502112).
[ $DIFF -eq 0 ] && [ $SAME -ge 33 ] || FAIL=1
if cmp -s "$OUTROOT/baseline/dumps/S1_flag_missing_packs.dump" "$OUTROOT/candidate/dumps/S1_flag_missing_packs.dump"; then
	echo "BAD  flagged dump unchanged by candidate"; FAIL=1
else
	echo "OK   flagged dump differs (expected: the replacement)"
fi
echo "== mutations of the candidate (each must be RED)"
for M in overlay default_on ignore_pack_optout all_tops high_deck shadow no_pair ignore_shell_off ignore_bridges_only; do
	if [ "$KIND" = rev ]; then bash "$HERE/run.sh" "mut_$M" rev "$CAND" "$REPO" "$M" > /dev/null; else bash "$HERE/run.sh" "mut_$M" tree "$CAND" "$M" > /dev/null; fi
	RC=$?
	expect "mutation $M -> $(tail -n 1 "$OUTROOT/mut_$M/test.log")" 1 $RC
	grep '\[FAIL\]' "$OUTROOT/mut_$M/test.log" | head -n 3 | sed 's/^/       /'
done
echo
[ $FAIL -eq 0 ] && echo "VERIFY: ALL EXPECTATIONS MET" || echo "VERIFY: EXPECTATION FAILED"
exit $FAIL
