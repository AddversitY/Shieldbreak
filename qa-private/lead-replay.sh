#!/bin/bash
set -euxo pipefail
cd "$HERMES_KANBAN_WORKSPACE"
src="$HOME/.hermes/kanban/boards/shieldbreak/attachments/t_efe580e2/lead.cpp.gz"
h=docs/playtests/keel_fallback_deck/harness
f="$1"; expected="$2"
out=$(mktemp -d -p "$PWD/qa-private" "lead-${f:0:7}.XXXXXXXX")
exec > >(tee "$out/replay.log") 2>&1
export TMPDIR="$out" GIT_NO_LAZY_FETCH=1
printf '%s  %s\n' 6ce5c7d445fde5fe16dac8aa58d015aef274f888909ac1dd5855fa1dff8a8638 "$src" | sha256sum -c -
git archive "$f" "$h" | tar -xf - -C "$out"
timeout -k 4 15s nice -n 19 python3 -I -B "$out/$h/cut.py" --rev "$f" --repo . --out "$out/cut"
gzip -dc "$src" | "$PWD/qa-private/bounded-g++" -std=c++20 -O0 -Werror=return-type -I"$out/cut" -I"$out/$h" -x c++ - -o "$out/lead"
rc=0; timeout -k 2 5s nice -n 19 "$out/lead" || rc=$?
printf 'Lead probe exit=%s expected=%s\n' "$rc" "$expected"
test "$rc" -eq "$expected"
