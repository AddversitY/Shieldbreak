#!/usr/bin/env bash
set -euo pipefail
cd "$HERMES_KANBAN_WORKSPACE"
export GIT_NO_LAZY_FETCH=1
lease=/mnt/c/Users/addve/Documents/ChatGPT/shieldbreak-desktop.lease
cutoff=$(date -d "$1" +%s)
test "$(git rev-parse HEAD)" = 7d558315dbb5b889e10e2b035067851f2eb3cc14
ulimit -c 0 -t 35 -v 1048576
cd qa-private
for label in base candidate mut_cached; do
    date -Ins
    test "$(tr -d '\r' < "$lease" | rg '^(released|holder)=')" = $'released=1\nholder=none'
    shopt -s nullglob nocaseglob
    for p in "${lease%/*}"/*claim*; do rg -qi '^released:' "$p"; done
    test -z "$(ps -eo comm= | rg -i '^(cc1|gcc|g\+\+|clang|blender|unreal|msbuild|shadercompile|livecoding)')"
    test "$(( $(date +%s) + 15 ))" -lt "$cutoff"
    cut="parent/$label/cut"
    if [[ $label = mut_cached ]]; then cut=$label; fi
    timeout -k 1 12 taskset -c 15 nice -n 19 chrt --idle 0 g++ -std=c++20 -O0 -Wall -Wextra -Werror -I"$cut" independent.cpp -o "independent_$label" >"independent_$label.build.log" 2>&1
    rc=0
    timeout -k 1 2 taskset -c 15 nice -n 19 chrt --idle 0 "./independent_$label" >"independent_$label.log" 2>&1 || rc=$?
    printf '%s test_exit=%d: ' "$label" "$rc"
    tail -n 1 "independent_$label.log"
    case "$label" in
        base) [[ $rc = 1 ]];;
        candidate) [[ $rc = 0 ]];;
        mut_cached) [[ $rc = 2 ]];;
    esac
done
cmp <(rg '^  ' independent_base.log) <(rg '^  ' independent_candidate.log)
date -Ins
