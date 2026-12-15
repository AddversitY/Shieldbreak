#!/bin/bash
set -euxo pipefail
cd "$HERMES_KANBAN_WORKSPACE"
export GIT_NO_LAZY_FETCH=1
vis=460010034bbdc48e8674a901eb8844e14804bcb0
final=669db713d4bd1df08db1e0de73f8b4385d6b8500
d=docs/playtests/keel_deck_fit
out=$(mktemp -d -p "$PWD/qa-private" fit.XXXXXXXX)
export TMPDIR="$out"
exec > >(tee "$out/replay.log") 2>&1
export GIT_ALTERNATE_OBJECT_DIRECTORIES="$(git rev-parse --path-format=absolute --git-common-dir)/objects"
for revision in "$vis" "$final"; do
  root="$out/$revision"; mkdir "$root"
  git archive "$revision" Source/Shieldbreak/Game/ShieldbreakMapsData.cpp Source/Shieldbreak/Game/ShieldbreakMapArt.cpp Source/Shieldbreak/Game/ShieldbreakArena.cpp Source/Shieldbreak/Test/ShieldbreakSelfTest.cpp Art/blender/build_keel_shell_kit.py Art/Export/palette.json docs/KEEL_SHELL_KIT.md docs/playtests/2026-12-07_keel_lights/keel_after_6_hero_deck.jpg | tar -xf - -C "$root"
  git archive "$vis" "$d" | tar -xf - -C "$root"
  git -C "$root" init --quiet
  git -C "$root" update-ref --no-deref HEAD "$revision"
  git -C "$root" rev-parse HEAD
  timeout -k 2 25s nice -n 19 python3 -I -B "$root/$d/keel_deck_fit_oracle.py" --check-manifest "$root/$d/keel_deck_fit_manifest.json"
  timeout -k 2 25s nice -n 19 python3 -I -B "$root/$d/keel_deck_fit_oracle.py" --repo-root "$root" --out-dir "$root/generated" --generate --verify
  cmp "$root/$d/keel_deck_fit_plan.png" "$root/generated/keel_deck_fit_plan.png"
  cmp "$root/$d/keel_deck_fit_plan.svg" "$root/generated/keel_deck_fit_plan.svg"
  if [[ "$revision" == "$vis" ]]; then
    cmp "$root/$d/keel_deck_fit_manifest.json" "$root/generated/keel_deck_fit_manifest.json"
    timeout -k 2 35s nice -n 19 python3 -B "$root/$d/test_keel_deck_fit.py"
  else
    diff -u "$root/$d/keel_deck_fit_manifest.json" "$root/generated/keel_deck_fit_manifest.json" || [[ "$?" == 1 ]]
  fi
done
printf 'fit replay exit=0\n'
