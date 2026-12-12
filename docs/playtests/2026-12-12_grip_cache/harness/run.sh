#!/bin/sh
# Usage: run.sh <ShieldbreakBodyAnimator.cpp> <out-dir>   (out-dir must be new or empty; nothing is deleted)
# Cuts MeasurePistolGrip from the given source, builds the harness with warnings as errors, runs it.
set -e
H=$(cd "$(dirname "$0")" && pwd)
mkdir -p "$2"
python3 -I "$H/cut.py" "$1" "$2/grip.inc"
g++ -std=c++20 -Wall -Wextra -Wshadow -Werror -I "$H" -I "$2" -o "$2/harness" "$H/harness.cpp"
set +e
"$2/harness"
echo "exit $?"
