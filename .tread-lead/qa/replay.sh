#!/usr/bin/env bash
set -euxo pipefail
cd "${HERMES_KANBAN_WORKSPACE:-$PWD}"
export GIT_NO_LAZY_FETCH=1 GIT_OPTIONAL_LOCKS=0 PYTHONDONTWRITEBYTECODE=1
qa=.tread-qa-evidence
p=docs/playtests/keel_tread_lite
fit=docs/playtests/keel_deck_fit
base=460010034bbdc48e8674a901eb8844e14804bcb0
candidate=1aff5ebd379106ea9bdd4e18138569f7343efc5d
live=c91559ef1c7d29367ad0064d3cd1bf9396abd9c8
test "$(git rev-parse HEAD)" = "$candidate"
test "$(git rev-parse refs/heads/visuals/keel-tread-lite)" = "$candidate"
test "$(git rev-parse HEAD^)" = "$base"
test "$(git rev-parse "$base^")" = "$live"
if git symbolic-ref -q HEAD; then exit 1; else test "$?" -eq 1; fi
git diff --check "$base" HEAD
git diff --exit-code "$base" HEAD -- . ":!$p"
git diff --exit-code HEAD -- .
git diff --name-status "$base" HEAD
for f in Art/Export/MapKit/{SM_H_FloorMetal,SM_SB_Kit_KeelShell_FloorPlate}.fbx "$fit/keel_deck_fit_manifest.json"; do
  blob=$(git show "$base:$f" | sha256sum)
  working=$(sha256sum "$f")
  test "${blob%% *}" = "${working%% *}"
done
python3 -IB "$qa/independent.py" > "$qa/independent.json"
printf 'independent probe exit: %d\n' "$?"
export TMPDIR="$PWD/$qa"
a=$(mktemp -d "$TMPDIR/run-a.XXXXXX")
b=$(mktemp -d "$TMPDIR/run-b.XXXXXX")
PYTHONHASHSEED=1 nice -n 10 python3 -B "$p/keel_tread_lite_gen.py" --generate --verify --out-dir "$a"
printf 'replay A exit: %d\n' "$?"
PYTHONHASHSEED=77 nice -n 10 python3 -B "$p/keel_tread_lite_gen.py" --generate --verify --out-dir "$b"
printf 'replay B exit: %d\n' "$?"
for f in SM_SB_Kit_KeelShell_FloorPlate_Lite.{obj,mtl} keel_tread_lite_report.json keel_tread_lite_comparison.{svg,png}; do
  cmp "$p/$f" "$a/$f"
  cmp "$a/$f" "$b/$f"
  sha256sum "$p/$f"
done
printf 'all byte comparisons exit: %d\n' "$?"
nice -n 10 python3 -B "$p/test_keel_tread_lite.py"
printf 'upstream suite exit: %d\n' "$?"
git diff --exit-code HEAD -- .
git status --porcelain=v1
