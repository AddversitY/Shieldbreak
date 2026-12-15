#!/bin/bash
# Run from repository root with extracted evidence directory as $1.
set -eu
export LC_ALL=C.UTF-8
q=$(realpath "$1")
a=$PWD/docs/playtests/qa_gpu_samples/gpu_samples.py
j=$q/minimum-fixture.jsonl
for phase in separate joined; do
  case "$phase" in separate) opts=(--max-interval -inf);; joined) opts=(--max-interval=-inf);; esac
  rc=0
  printf 'CLI %s\n' "$phase"
  timeout 5s nice -n 15 taskset -c "${QA_CPU:-0}" python3 -I -B "$a" replay "$j" "${opts[@]}" || rc=$?
  printf 'CLI %s exit=%s\n' "$phase" "$rc"
done
timeout 5s nice -n 15 taskset -c "${QA_CPU:-0}" python3 -I -B "$q/minimum_api.py" "$a" "$j"
