#!/usr/bin/env bash
set -euo pipefail
cd "$HERMES_KANBAN_WORKSPACE"
date -Ins
export GIT_NO_LAZY_FETCH=1
lease=/mnt/c/Users/addve/Documents/ChatGPT/shieldbreak-desktop.lease
test "$(tr -d '\r' < "$lease" | rg '^(released|holder)=')" = $'released=1\nholder=none'
shopt -s nullglob nocaseglob
for p in "${lease%/*}"/*claim*; do rg -qi '^released:' "$p"; done
test -z "$(ps -eo comm= | rg -i '^(cc1|gcc|g\+\+|clang|blender|unreal|msbuild|shadercompile|livecoding)')"
test "$(date +%s)" -lt "$(date -d "$1" +%s)"
base=c91559ef1c7d29367ad0064d3cd1bf9396abd9c8
head=7d558315dbb5b889e10e2b035067851f2eb3cc14
test "$(git rev-parse HEAD)" = "$head"
export OUTROOT="$PWD/qa-private/parent"
ulimit -c 0 -t 65 -v 1048576
g++ --version
set +e
timeout -k 2 55 taskset -c 15 nice -n 19 chrt --idle 0 bash docs/playtests/keel_ramp_probe/harness/verify_all.sh "$PWD" "$base" rev "$head" 2>&1 | tee qa-private/parent-replay.log
rc=$?
date -Ins
printf 'wrapper exit %s\n' "$rc"
exit "$rc"
