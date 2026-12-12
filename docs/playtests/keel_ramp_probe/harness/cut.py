#!/usr/bin/env python3
"""Cut AShieldbreakArena::ApplySurface and ShieldbreakArenaPrivate::SurfaceKind verbatim out of a Shieldbreak
revision (git show REV:path) or a working tree, for compiling off-engine against ue_stub.h.

Writes OUT/applysurface.inc, OUT/surfacekind.inc and OUT/SOURCE.txt (origin, line range, sha256 of each cut).
Every anchor must match exactly once or the cut fails (exit 2). --mutate NAME applies one named string mutation to
applysurface.inc (mutation controls); it must also match exactly once.

usage: cut.py (--rev SHA --repo DIR | --tree DIR) --out DIR [--mutate NAME]
"""
import argparse
import hashlib
import os
import subprocess
import sys

PATH = "Source/Shieldbreak/Game/ShieldbreakArena.cpp"
PROBE = 'FPackageName::DoesPackageExist(TEXT("/Game/Modular_Scifi_Mechanic_Base/Mesh/SM/SRTUCTURE/FLOOR/SM_FLOOR_08"))'

# Mutations of the candidate (lazy) code. Each must match exactly once.
MUTATIONS = {
    # Re-introduce an eager probe: evaluate the lambda once up front for every Keel face.
    "eager": ("\t\tconst TCHAR* Kind = Name == TEXT(\"floor\")",
              "\t\t(void)PackRamps();\n\t\tconst TCHAR* Kind = Name == TEXT(\"floor\")"),
    # Probe twice where it is read.
    "double": ("PackRamps() ? TEXT(\"Frame\")", "(PackRamps() && PackRamps()) ? TEXT(\"Frame\")"),
    # Drop the asset probe: assume the pack mesh exists (changes Frame/Hazard when it is absent).
    "drop_probe": (PROBE, "true"),
    # Ignore -SBNoKeelPackKit (probe and Frame although the pack kit is opted out).
    "ignore_packkit": ("!FParse::Param(FCommandLine::Get(), TEXT(\"SBNoKeelPackKit\"))\n", "true\n"),
    # Swap the Frame/Hazard choice.
    "swap_frame_hazard": ("PackRamps() ? TEXT(\"Frame\") : TEXT(\"Hazard\")", "PackRamps() ? TEXT(\"Hazard\") : TEXT(\"Frame\")"),
    # Default alien ramps lose MauveDark.
    "no_mauvedark_ramp": ("? TEXT(\"MauveDark\") : PackRamps()", "? TEXT(\"Mauve\") : PackRamps()"),
}


def read(args):
    if args.tree:
        with open(os.path.join(args.tree, PATH), "r", encoding="utf-8", newline="") as f:
            return f.read().replace("\r\n", "\n"), f"tree {os.path.abspath(args.tree)}"
    out = subprocess.run(["git", "-C", args.repo, "show", f"{args.rev}:{PATH}"], check=True, capture_output=True)
    blob = subprocess.run(["git", "-C", args.repo, "rev-parse", f"{args.rev}:{PATH}"], check=True, capture_output=True)
    return out.stdout.decode("utf-8").replace("\r\n", "\n"), f"rev {args.rev} blob {blob.stdout.decode().strip()}"


def between(text, start, end):
    if text.count(start) != 1:
        sys.exit(f"cut: start anchor matched {text.count(start)} times: {start!r}")
    a = text.index(start)
    if text.count(end, a) < 1:
        sys.exit(f"cut: end anchor not found after start: {end!r}")
    b = text.index(end, a)
    first = text.count("\n", 0, a) + 1
    last = text.count("\n", 0, b)
    return text[a:b], first, last


def main():
    p = argparse.ArgumentParser()
    p.add_argument("--rev")
    p.add_argument("--repo")
    p.add_argument("--tree")
    p.add_argument("--out", required=True)
    p.add_argument("--mutate")
    args = p.parse_args()
    if bool(args.tree) == bool(args.rev):
        sys.exit("cut: give exactly one of --rev/--tree")
    text, origin = read(args)
    apply_cut, a1, a2 = between(text, "UMaterialInstanceDynamic* AShieldbreakArena::ApplySurface(",
                                "\ntemplate <typename T>\nT* AShieldbreakArena::AddDecoration")
    kind_cut, k1, k2 = between(text, "\tFName SurfaceKind(FName Style)\n", "\n\t/** Built structures")
    if apply_cut.count("DoesPackageExist") != 1:
        sys.exit("cut: expected exactly one DoesPackageExist in ApplySurface")
    if args.mutate:
        old, new = MUTATIONS[args.mutate]
        n = apply_cut.count(old)
        if n != 1:
            print(f"cut: mutation {args.mutate} matched {n} times", file=sys.stderr)
            sys.exit(2)
        apply_cut = apply_cut.replace(old, new)
    os.makedirs(args.out, exist_ok=False)
    files = {"applysurface.inc": (apply_cut + "\n", a1, a2), "surfacekind.inc": (kind_cut + "\n", k1, k2)}
    with open(os.path.join(args.out, "SOURCE.txt"), "w", encoding="utf-8") as src:
        src.write(f"origin: {origin}\npath: {PATH}\nmutation: {args.mutate or 'none'}\n")
        for name, (body, first, last) in files.items():
            with open(os.path.join(args.out, name), "w", encoding="utf-8", newline="\n") as f:
                f.write(body)
            src.write(f"{name}: lines {first}-{last} sha256 {hashlib.sha256(body.encode()).hexdigest()}\n")


if __name__ == "__main__":
    main()
