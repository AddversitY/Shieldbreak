#!/bin/bash
# Build the verbatim cut against the stubs and run it on QA's two real (read-only) CSVs.
# Usage: run.sh <worktree root> <build dir>
set -euo pipefail
ROOT="$1"; OUT="$2"
H="$ROOT/docs/playtests/2026-12-11_keel_view11_capture/csvpath_fix/harness"
mkdir -p "$OUT/scratch"
python3 -I "$H/cut.py" "$ROOT/Source/Shieldbreak/Test/ShieldbreakViewCapture.cpp" "$OUT/cut.inc"
g++ -std=c++17 -Wall -Wextra -Wshadow -Werror -I"$H" -I"$OUT" -o "$OUT/test_written_csv" "$H/test_written_csv.cpp"
QA=/mnt/c/Users/addve/Documents/ChatGPT
"$OUT/test_written_csv" \
  "$QA/Shieldbreak-qa-v11-base/Saved/Profiling/CSV/ViewCapture_keel_v11-b0-p1_11_hero_breach_20261211_042452.csv" ViewCapture_keel_v11-b0-p1_11_hero_breach_20261211_042452 \
  "$QA/Shieldbreak-qa-v11-ad69/Saved/Profiling/CSV/ViewCapture_keel_v11-c0-p1_11_hero_breach_20261211_043137.csv" ViewCapture_keel_v11-c0-p1_11_hero_breach_20261211_043137 \
  "$OUT/scratch"
