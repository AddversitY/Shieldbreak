#!/usr/bin/env python3
"""Cut the code under test verbatim out of a Shieldbreak revision (or working tree) by text anchors.

Writes into OUT/:
  look_types.inc      FShieldbreakMapLook + FShieldbreakArtGroup     (Game/ShieldbreakMapArt.h)
  mapart_private.inc  Group, FCladRecipe..CladTop                    (Game/ShieldbreakMapArt.cpp)
  mapart_public.inc   ShieldbreakMapArt::GetLook + ::Cladding        (Game/ShieldbreakMapArt.cpp)
  arena_private.inc   ShieldbreakArenaPrivate UsesLumen..KeelShellOn (+ anything added before MountainSelfLight)
  buildcladding.inc   AShieldbreakArena::BuildCladding               (Game/ShieldbreakArena.cpp)
  layout_keel.inc / layout_spire.inc  block/ramp/extent lines of BuildKeel / BuildSpire (ShieldbreakMapsData.cpp)
  SOURCE.txt          where every cut came from (rev or tree, path, line range, sha256 of the cut)

Every anchor must match exactly once or the cut fails (exit 2). --mutate NAME applies one named string mutation to
the arena cuts (for mutation controls); it must also match exactly once.

usage: cut.py (--rev SHA --repo DIR | --tree DIR) --out DIR [--mutate NAME]
"""
import argparse
import hashlib
import os
import re
import subprocess
import sys

GAME = "Source/Shieldbreak/Game/"

# Mutations of the candidate code (applied to arena_private.inc + buildcladding.inc). Each must match exactly once.
MUTATIONS = {
    # Overlay instead of replace: keep every hull plate even when a deck plate is placed for it.
    "overlay": ("\t\t\t\t++DeckCount;\n", "\t\t\t\t++DeckCount;\n\t\t\t\tKept.Add(Instance);\n"),
    # Default-on: no opt-in flag needed.
    "default_on": ("FParse::Param(FCommandLine::Get(), TEXT(\"SBKeelFallbackDeck\"))", "true"),
    # Ignore the explicit pack opt-outs (-SBNoKeelPacks / -SBNoKeelPackKit) for the deck.
    "ignore_pack_optout": ("\t\tif (!bTriedKeelPacks)\n", "\t\tif (MapId != FName(TEXT(\"Keel\")))\n"),
    # Any flat Floor* plate 1 cm over a 350 cm top (the red/blue bases too), not just the two approach slabs.
    "all_tops": ("return At.X > S.Min.X && At.X < S.Max.X && At.Y > S.Min.Y && At.Y < S.Max.Y &&", "return"),
    # Deck pivot at the hull plates' lift (top 1.8 cm, over the 1.4 cm envelope).
    "high_deck": ("Slab->Max.Z + 0.6", "Slab->Max.Z + 1.0"),
    # Deck casts shadows.
    "shadow": ("\t\t\t\t\tFallbackDeck->SetCastShadow(false);", "\t\t\t\t\tFallbackDeck->SetCastShadow(true);"),
    # Accept slabs that are not a mirrored pair.
    "no_pair": ("return bMirroredPair ? Slabs : TArray<FBox>();", "return Slabs;"),
    # Keep the FloorPlate even when the shell kit is off (-SBNoKeelShell, missing WallBay).
    "ignore_shell_off": ("ShieldbreakArenaPrivate::KeelShellOn(MapId) ? ShieldbreakArenaPrivate::LoadKeelShell(TEXT(\"FloorPlate\"))",
                         "true ? ShieldbreakArenaPrivate::LoadKeelShell(TEXT(\"FloorPlate\"))"),
    # Remove the -SBKeelAlienBridgesOnly veto (t_d1502112): the deck would cover the approach slabs outside the bridges.
    "ignore_bridges_only": ("\t\telse if (FParse::Param(FCommandLine::Get(), TEXT(\"SBKeelAlienBridgesOnly\")))\n",
                            "\t\telse if (false)\n"),
}


def read(args, path):
    if args.tree:
        with open(os.path.join(args.tree, path), "r", encoding="utf-8", newline="") as f:
            return f.read().replace("\r\n", "\n")
    out = subprocess.run(["git", "-C", args.repo, "show", f"{args.rev}:{path}"], check=True, capture_output=True)
    return out.stdout.decode("utf-8").replace("\r\n", "\n")


def between(text, start, end, path, include_end=False):
    if text.count(start) != 1:
        sys.exit(f"cut: start anchor matches {text.count(start)}x in {path}: {start[:70]!r}")
    a = text.index(start)
    b = text.find(end, a + len(start))
    if b < 0 or text.count(end) < 1:
        sys.exit(f"cut: end anchor missing in {path}: {end[:70]!r}")
    if include_end:
        b += len(end)
    first = text.count("\n", 0, a) + 1
    last = text.count("\n", 0, b) + 1
    return text[a:b], (first, last)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--rev")
    ap.add_argument("--repo", default=".")
    ap.add_argument("--tree")
    ap.add_argument("--out", required=True)
    ap.add_argument("--mutate", choices=sorted(MUTATIONS))
    args = ap.parse_args()
    if bool(args.rev) == bool(args.tree):
        sys.exit("cut: give exactly one of --rev or --tree")
    os.makedirs(args.out, exist_ok=False)
    source = []

    def emit(name, body, path, lines, prefix="", suffix=""):
        with open(os.path.join(args.out, name), "w", encoding="utf-8", newline="\n") as f:
            f.write(f"// cut from {path} lines {lines[0]}-{lines[1]}\n{prefix}{body}{suffix}\n")
        source.append(f"{name}\t{path}:{lines[0]}-{lines[1]}\tsha256={hashlib.sha256(body.encode()).hexdigest()}")

    header = read(args, GAME + "ShieldbreakMapArt.h")
    body, lines = between(header, "struct FShieldbreakMapLook\n{", "\n};\n", "ShieldbreakMapArt.h", True)
    body2, lines2 = between(header, "struct FShieldbreakArtGroup\n{", "\n};\n", "ShieldbreakMapArt.h", True)
    emit("look_types.inc", body + "\n" + body2, GAME + "ShieldbreakMapArt.h", (lines[0], lines2[1]))

    mapart = read(args, GAME + "ShieldbreakMapArt.cpp")
    group, gl = between(mapart, "\tTArray<FTransform>& Group(TArray<FShieldbreakArtGroup>& Groups, const TCHAR* Piece",
                        "\t/** Hull ribs", "ShieldbreakMapArt.cpp")
    clad, cl = between(mapart, "\t/** The kit pieces that clad one block style", "\t/** Sandstone skin over", "ShieldbreakMapArt.cpp")
    emit("mapart_private.inc", group + clad, GAME + "ShieldbreakMapArt.cpp", (gl[0], cl[1]),
         "namespace ShieldbreakMapArtPrivate\n{\n", "}\n")
    public, pl = between(mapart, "const FShieldbreakMapLook& ShieldbreakMapArt::GetLook(FName MapId)",
                         "float ShieldbreakMapArt::PerimeterWallHeight(", "ShieldbreakMapArt.cpp")
    emit("mapart_public.inc", public, GAME + "ShieldbreakMapArt.cpp", pl)

    arena = read(args, GAME + "ShieldbreakArena.cpp")
    private, al = between(arena, "\t/** Lumen bounce light and reflections", "\t/** Emissive share of the mountain ring", "ShieldbreakArena.cpp")
    build, bl = between(arena, "void AShieldbreakArena::BuildCladding()\n", "void AShieldbreakArena::BuildBackdrop()", "ShieldbreakArena.cpp")
    if args.mutate:
        old, new = MUTATIONS[args.mutate]
        hits = private.count(old) + build.count(old)
        if hits != 1:
            sys.exit(f"cut: mutation {args.mutate} matches {hits}x")
        private, build = private.replace(old, new), build.replace(old, new)
        source.append(f"mutation\t{args.mutate}")
    emit("arena_private.inc", private, GAME + "ShieldbreakArena.cpp", al, "namespace ShieldbreakArenaPrivate\n{\n", "}\n")
    emit("buildcladding.inc", build, GAME + "ShieldbreakArena.cpp", bl)

    data = read(args, GAME + "ShieldbreakMapsData.cpp")
    keep = re.compile(r"^\t\tL\.(Blocks\.Add|Ramps\.Add|HalfExtent =|FloorZ =|MaxZ =|bIndoor =|DisplayName =)")
    for name, fn in (("layout_keel.inc", "BuildKeel"), ("layout_spire.inc", "BuildSpire")):
        fbody, fl = between(data, f"\tvoid {fn}(FShieldbreakMapLayout& L)\n", "\n\t}\n", "ShieldbreakMapsData.cpp")
        kept = [line for line in fbody.split("\n") if keep.match(line)]
        emit(name, "\n".join(kept), GAME + "ShieldbreakMapsData.cpp", fl)

    origin = f"rev {args.rev}" if args.rev else f"tree {os.path.abspath(args.tree)}"
    with open(os.path.join(args.out, "SOURCE.txt"), "w", encoding="utf-8", newline="\n") as f:
        f.write(f"origin\t{origin}\n" + "\n".join(source) + "\n")
    print(f"cut: {origin} -> {args.out} ({len(source)} entries)")


if __name__ == "__main__":
    main()
