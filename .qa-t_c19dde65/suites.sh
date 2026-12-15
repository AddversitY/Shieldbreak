#!/bin/bash
# Run from sparse checkout root. Arg1 is verified extracted #112 input; arg2 is fresh output.
set -eu
export LC_ALL=C.UTF-8
src=$(realpath "$1"); out=$(realpath -m "$2"); umask 077; mkdir "$out"
a=$PWD/docs/playtests/qa_gpu_samples
green=$a/gpu_samples.py
red=$(dirname "$src")/red.py
base=$src/base.py
run() {
  local label=$1 want=$2 secs=$3 rc=0; shift 3
  printf '%s ' "$label"; printf '%q ' timeout "$secs" nice -n 15 taskset -c "${QA_CPU:-0}" python3 -I -B "$@"; printf '\n'
  timeout "$secs" nice -n 15 taskset -c "${QA_CPU:-0}" python3 -I -B "$@" >"$out/$label.stdout" 2>"$out/$label.stderr" || rc=$?
  printf '%s exit=%s expected=%s\n' "$label" "$rc" "$want"
  if [[ $rc != "$want" ]]; then failure=1; fi
}
failure=0
for f in interval gap age; do
  j=$src/ticks-output/decimal-$f-equality.jsonl
  run old-$f 0 5s "$base" replay "$j" --max-"$f" 0.3
  run red-$f 2 5s "$red" replay "$j" --max-"$f" 0.3
  run green-$f 0 5s "$green" replay "$j" --max-"$f" 0.3
done
run qa112red 1 45s "$src/independent_ticks.py" "$base" "$red" "$src/original/minimum/adjacent.jsonl" "$out/qa112-red"
run qa112 0 45s "$src/independent_ticks.py" "$base" "$green" "$src/original/minimum/adjacent.jsonl" "$out/qa112"
run exact104 0 40s "$src/original/exact_controls.py" "$green" "$out/exact"
run old84 1 30s "$src/original/independent.py" "$green"
run tick39 0 60s "$a/controls/tick_controls.py" --out "$out/tick-output"
run run80 0 60s "$a/controls/run_controls.py" --impl adapter --out "$out/run-output"
run window97 0 60s "$a/controls/window_controls.py" --out "$out/window-output"
run engine234 0 100s "$a/controls/limit_controls.py" --out "$out/engine-limit-output"
for x in 100ns-gap adjacent array-gate; do
  want=2; [[ $x != adjacent ]] || want=0
  run minimum-$x "$want" 5s "$green" replay "$src/original/minimum/$x.jsonl"
done
for x in ok busy nan; do run passive-$x 2 5s "$green" replay "$a/examples/watch-$x.jsonl"; done
exit "$failure"
