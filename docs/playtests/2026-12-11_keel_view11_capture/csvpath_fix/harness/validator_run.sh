#!/bin/bash
# Unchanged validator on QA's original reports (expect exit 1) and on the emulated fixed-code reports (expect exit 0),
# plus a wrong-file control (expect exit 1). QA trees are only read. Usage: validator_run.sh <worktree root> <out dir>
set -uo pipefail
ROOT="$1"; OUT="$2"; mkdir -p "$OUT"
H="$ROOT/docs/playtests/2026-12-11_keel_view11_capture/csvpath_fix/harness"
V="$ROOT/Tools/validate_view_capture.py"
QA=/mnt/c/Users/addve/Documents/ChatGPT
PIN=(--view 11_hero_breach --from=-700/2500/820 --at=1200/3600/1050 --bots 0 --frames 9000 --warmup 30 --map keel)
fail=0
run() { # name expected-exit args...
  local name=$1 want=$2; shift 2
  echo "== $name (expect exit $want)"
  python3 -I "$V" check "$@" "${PIN[@]}" --json "$OUT/$name.json"
  local got=$?
  echo "exit=$got"
  [ "$got" = "$want" ] || { echo "UNEXPECTED"; fail=1; }
}
for t in "b0:Shieldbreak-qa-v11-base:042452" "c0:Shieldbreak-qa-v11-ad69:043137"; do
  IFS=: read -r id tree stamp <<<"$t"
  name="ViewCapture_keel_v11-$id-p1_11_hero_breach_20261211_$stamp"
  csv="$QA/$tree/Saved/Profiling/CSV/$name.csv"
  rep="$QA/$tree/Saved/Logs/ViewCapture-v11-$id-p1.txt"
  rel=$(grep -o "Writing CSV to file : .*\.csv" "$QA/$tree/Saved/Logs/ViewCapture-v11-$id-p1-engine.log" | head -1 | sed 's/^Writing CSV to file : //')
  [ -n "$rel" ] || rel="../../../../../Documents/ChatGPT/$tree/Saved/Profiling/CSV/$name.csv"
  bytes=$(stat -c %s "$csv")
  run "$id-original" 1 --report "$rep" --csv "$csv"
  python3 -I "$H/emulate_report.py" "$rep" "$OUT/$id-emulated.txt" "C:/Users/addve/Documents/ChatGPT/$tree/Saved/Profiling/CSV/$name.csv" "$rel" "$bytes"
  run "$id-emulated-fix" 0 --report "$OUT/$id-emulated.txt" --csv "$csv"
  sed "s#file=C:/.*#file=C:/elsewhere/ViewCapture_other.csv#" "$OUT/$id-emulated.txt" > "$OUT/$id-wrongfile.txt"
  run "$id-emulated-wrong-file" 1 --report "$OUT/$id-wrongfile.txt" --csv "$csv"
done
echo "VALIDATOR RUNS $([ $fail = 0 ] && echo AS EXPECTED || echo NOT AS EXPECTED)"
exit $fail
