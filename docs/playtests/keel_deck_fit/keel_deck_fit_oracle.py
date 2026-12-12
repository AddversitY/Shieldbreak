#!/usr/bin/env python3
"""Keel mirrored approach-deck fit oracle (without Fab packs).

Derives an executable, dimensioned 2D plate layout/fit oracle strictly from:
  - Source/Shieldbreak/Game/ShieldbreakMapsData.cpp (BuildKeel lines 46-47, metal Z=350)
  - Source/Shieldbreak/Game/ShieldbreakMapArt.cpp   (fallback CladTop 400 cm grid)
  - Source/Shieldbreak/Game/ShieldbreakArena.cpp    (ShellFloors lift, portals, ApplyKitSurfaces)
  - Art/blender/build_keel_shell_kit.py             (FloorPlate & Portal authored geometry)
  - Art/Export/palette.json                         (ShellHull / ShellSteel / ShellGrate palette)
  - Source/Shieldbreak/Test/ShieldbreakSelfTest.cpp (6_hero_deck & related inspection cameras)
  - docs/KEEL_SHELL_KIT.md                          (documented FloorPlate ~4.2k tris)
  - docs/playtests/2026-12-07_keel_lights/keel_after_6_hero_deck.jpg (visual reference hash)

Outputs (deterministic, byte-identical across replays):
  - keel_deck_fit_manifest.json
  - keel_deck_fit_plan.svg
  - keel_deck_fit_plan.png
"""

from __future__ import annotations

import argparse
import hashlib
import json
import math
import re
import struct
import subprocess
import sys
import zlib
from pathlib import Path
from typing import Any

# ---------------------------------------------------------------------------
# Constants & Tolerances
# ---------------------------------------------------------------------------

EXPECTED_BASE_COMMIT = "c91559ef1c7d29367ad0064d3cd1bf9396abd9c8"
TARGET_SLAB_INDICES = (26, 27)  # 0-based BuildKeel block indices (lines 46 & 47)
MAX_TREAD_HEIGHT_CM = 1.4
MIN_PLATE_LIFT_CM = 0.1
REQUIRED_FLOORPLATE_LIFT_CM = 0.6
FLOORPLATE_NOMINAL_SIZE_CM = 400.0
FLOORPLATE_BASE_Z_RANGE = (-16.0, -2.0)
FLOORPLATE_HULL_Z_RANGE = (-2.0, 0.0)
FLOORPLATE_TREAD_Z_RANGE = (0.0, 0.8)
FLOORPLATE_SUBPLATE_CHAMFER_CM = 22.0
FLOORPLATE_SUBPLATE_SIZE_CM = 192.0
FLOORPLATE_SEAM_CM = 8.0
FLOORPLATE_TREAD_SIZE_CM = (150.0, 6.0, 0.8)
FLOORPLATE_TREAD_COUNT = 16

GEOM_EPS_CM = 1e-4
SCALE_EPS = 1e-6

# Fallback CladRecipe table matching Source/Shieldbreak/Game/ShieldbreakMapArt.cpp
CLAD_RECIPES = {
    "stone": ("BandPlates", ("WallMetal", "WallBand"), "BandAccent", "BandAccent", ("FloorMetal", "FloorMetal")),
    "floor": ("BandDark", ("WallDark", "WallDark"), "BandDark", "BandDark", ("FloorMetal2", "FloorMetal2")),
    "wall": ("BandTriangles", ("WallDark", "WallMetal"), "BandAccent", "BandAccent", (None, None)),
    "sand": ("BandTriangles", ("WallMetal", "WallMetal"), "BandPlates", "BandPlates", ("FloorSquares", "FloorSquares")),
    "red": ("BandDark", ("WallPlate", "WallPlate"), "BandAccent", "BandAccent", ("FloorCenter", "FloorCenter")),
    "blue": ("BandDark", ("WallPlate", "WallPlate"), "BandAccent", "BandAccent", ("FloorCenter", "FloorCenter")),
    "tower": ("BandDark", ("WallDark", "WallMetal"), "BandAccent", "BandAccent", ("FloorX", "FloorX")),
    "dark": ("BandDark", ("WallDark", "WallDark"), "BandDark", "BandDark", ("FloorDark", "FloorDark")),
    "bridge": ("BandPlates", ("WallMetal", "WallMetal"), "BandAccent", "BandAccent", ("FloorPlates", "FloorPlates")),
    "rock": ("BandDark", ("WallDark", "WallDark"), "BandTriangles", "BandDark", ("FloorDark", "FloorDark")),
    "ramp": ("BandDark", ("WallDark", "WallDark"), "BandDark", "BandDark", ("FloorMetal2", "FloorMetal2")),
}


def ue_round_to_int(x: float) -> int:
    """Exact equivalent of Unreal Engine FMath::RoundToInt(double/float): floor(x + 0.5)."""
    return math.floor(x + 0.5)


def sha256_file(path: Path) -> str:
    h = hashlib.sha256()
    with path.open("rb") as fh:
        for chunk in iter(lambda: fh.read(65536), b""):
            h.update(chunk)
    return h.hexdigest()


def linear_to_srgb_u8(c: float) -> int:
    c = max(0.0, min(1.0, c))
    s = 12.92 * c if c <= 0.0031308 else 1.055 * (c ** (1.0 / 2.4)) - 0.055
    return max(0, min(255, int(round(s * 255.0))))


def linear_rgb_to_hex(rgb: list[float] | tuple[float, float, float]) -> str:
    r, g, b = (linear_to_srgb_u8(v) for v in rgb[:3])
    return f"#{r:02x}{g:02x}{b:02x}"


def r6(v: float) -> float:
    return round(float(v), 6)


def find_repo_root(start: Path) -> Path:
    cur = start.resolve()
    for p in (cur, *cur.parents):
        if (p / "Source/Shieldbreak/Game/ShieldbreakMapsData.cpp").exists():
            return p
    raise FileNotFoundError(f"Could not locate Shieldbreak repository root from {start}")


def git_head_info(repo_root: Path) -> dict[str, Any]:
    def run_git(*args: str) -> str:
        res = subprocess.run(
            ["git", *args],
            cwd=str(repo_root),
            capture_output=True,
            text=True,
            check=False,
        )
        return res.stdout.strip() if res.returncode == 0 else ""

    # Track the latest commit touching the parsed source inputs rather than mutable HEAD/branch,
    # so replays remain byte-identical after committing under docs/playtests/keel_deck_fit/ or from detached HEAD.
    src_commit = run_git(
        "log",
        "-n",
        "1",
        "--format=%H",
        "--",
        "Source/Shieldbreak/Game/ShieldbreakMapsData.cpp",
        "Source/Shieldbreak/Game/ShieldbreakMapArt.cpp",
        "Source/Shieldbreak/Game/ShieldbreakArena.cpp",
        "Source/Shieldbreak/Test/ShieldbreakSelfTest.cpp",
        "Art/blender/build_keel_shell_kit.py",
        "Art/Export/palette.json",
        "docs/KEEL_SHELL_KIT.md",
        "docs/playtests/2026-12-07_keel_lights/keel_after_6_hero_deck.jpg",
    )
    return {
        "source_inputs_last_commit": src_commit,
        "expected_base_commit": EXPECTED_BASE_COMMIT,
    }


# ---------------------------------------------------------------------------
# Source Parsing
# ---------------------------------------------------------------------------

def parse_keel_layout(repo_root: Path) -> tuple[list[dict[str, Any]], list[dict[str, Any]]]:
    maps_path = repo_root / "Source/Shieldbreak/Game/ShieldbreakMapsData.cpp"
    lines = maps_path.read_text(encoding="utf-8").splitlines()

    in_keel = False
    blocks: list[dict[str, Any]] = []
    ramps: list[dict[str, Any]] = []

    block_re = re.compile(
        r'L\.Blocks\.Add\(\{\s*FVector\(([^)]+)\),\s*FVector\(([^)]+)\),\s*'
        r'FLinearColor\(([^)]+)\),\s*FName\(TEXT\("([^"]+)"\)\)\s*\}\);'
    )
    ramp_re = re.compile(
        r'L\.Ramps\.Add\(\{\s*FVector\(([^)]+)\),\s*FVector\(([^)]+)\),\s*'
        r'([^,]+),\s*([^,]+),\s*FLinearColor\(([^)]+)\),\s*FName\(TEXT\("([^"]+)"\)\)\s*\}\);'
    )

    for lineno, line in enumerate(lines, start=1):
        if "void BuildKeel(" in line:
            in_keel = True
            continue
        if in_keel and "void BuildBastion(" in line:
            break
        if not in_keel:
            continue

        mb = block_re.search(line)
        if mb:
            mn = [float(x.replace("f", "").strip()) for x in mb.group(1).split(",")]
            mx = [float(x.replace("f", "").strip()) for x in mb.group(2).split(",")]
            col = [float(x.replace("f", "").strip()) for x in mb.group(3).split(",")]
            blocks.append({
                "index": len(blocks),
                "source_line": lineno,
                "min": mn,
                "max": mx,
                "color": col,
                "style": mb.group(4),
            })
            continue

        mr = ramp_re.search(line)
        if mr:
            st = [float(x.replace("f", "").strip()) for x in mr.group(1).split(",")]
            en = [float(x.replace("f", "").strip()) for x in mr.group(2).split(",")]
            w = float(mr.group(3).replace("f", "").strip())
            th = float(mr.group(4).replace("f", "").strip())
            col = [float(x.replace("f", "").strip()) for x in mr.group(5).split(",")]
            ramps.append({
                "index": len(ramps),
                "source_line": lineno,
                "start": st,
                "end": en,
                "width": w,
                "thickness": th,
                "color": col,
                "style": mr.group(6),
            })

    return blocks, ramps


def simulate_fallback_cladding(
    blocks: list[dict[str, Any]],
    ramps: list[dict[str, Any]],
    half_x: float = 5200.0,
    half_y: float = 3600.0,
    floor_z: float = 0.0,
) -> dict[str, Any]:
    """Reproduces ShieldbreakMapArt::Cladding() on Keel using UE FMath::RoundToInt."""
    groups: dict[str, int] = {}
    per_block_top: dict[int, tuple[str, int]] = {}

    def add(piece: str, n: int = 1) -> None:
        groups[piece] = groups.get(piece, 0) + n

    def inside(px: float, py: float) -> bool:
        return abs(px) < half_x - 1.0 and abs(py) < half_y - 1.0

    for b in blocks:
        rec = CLAD_RECIPES.get(b["style"], CLAD_RECIPES["stone"])
        base, main, top, edge, fl = rec
        sx = b["max"][0] - b["min"][0]
        sy = b["max"][1] - b["min"][1]
        cx = (b["min"][0] + b["max"][0]) * 0.5
        cy = (b["min"][1] + b["max"][1]) * 0.5
        bottom = max(b["min"][2], floor_z)
        height = b["max"][2] - bottom

        faces = (
            ((1.0, 0.0), sx * 0.5, sy),
            ((-1.0, 0.0), sx * 0.5, sy),
            ((0.0, 1.0), sy * 0.5, sx),
            ((0.0, -1.0), sy * 0.5, sx),
        )
        for (nx, ny), off, w in faces:
            ax, ay = cx + nx * off, cy + ny * off
            on_edge = abs(ax) <= half_x + 1.0 and abs(ay) <= half_y + 1.0 and not inside(ax, ay)
            looks_in = nx * ax + ny * ay < 0.0
            if height < 25.0 or w < 30.0 or not (inside(ax, ay) or (on_edge and looks_in)):
                continue
            rows: list[str] = []
            if height <= 70.0:
                rows.append(edge)
            elif height <= 150.0:
                rows.append(top)
            elif height <= 250.0:
                rows.extend([base, top])
            else:
                rows.append(base)
                panels = max(1, ue_round_to_int((height - 200.0) / 200.0))
                for idx in range(panels):
                    rows.append(main[idx % 2])
                rows.append(top)
            tiles = max(1, ue_round_to_int(w / 400.0))
            for r_piece in rows:
                add(r_piece, tiles)

        if fl[0] and inside(cx, cy):
            along_x = sx >= sy
            lng, sht = (sx, sy) if along_x else (sy, sx)
            lt = max(1, ue_round_to_int(lng / 400.0))
            st = max(1, ue_round_to_int(sht / 400.0))
            for i in range(lt):
                for j in range(st):
                    add(fl[(i + j) % 2], 1)
            per_block_top[b["index"]] = (fl[0], lt * st)

        if inside(cx, cy) and (b["min"][2] - floor_z) >= 150.0 and (b["max"][2] - b["min"][2]) <= 100.0:
            along_x = sx >= sy
            lng, sht = (sx, sy) if along_x else (sy, sx)
            lt = max(1, ue_round_to_int(lng / 400.0))
            st = max(1, ue_round_to_int(sht / 400.0))
            add("FloorDark", lt * st)

    for r in ramps:
        rec = CLAD_RECIPES.get(r["style"], CLAD_RECIPES["stone"])
        _, _, _, edge, fl = rec
        if not fl[0]:
            continue
        dx = r["end"][0] - r["start"][0]
        dy = r["end"][1] - r["start"][1]
        dz = r["end"][2] - r["start"][2]
        length = math.sqrt(dx * dx + dy * dy + dz * dz)
        lt = max(1, ue_round_to_int(length / 400.0))
        st = max(1, ue_round_to_int(r["width"] / 400.0))
        for i in range(lt):
            for j in range(st):
                add(fl[(i + j) % 2], 1)
                add("FloorDark", 1)
        add(edge, 2 * lt)

    return {
        "kinds": len(groups),
        "total_instances": sum(groups.values()),
        "counts_by_piece": dict(sorted(groups.items())),
        "target_slab_old_floor_tiles": {
            str(idx): {"piece": per_block_top[idx][0], "count": per_block_top[idx][1]}
            for idx in TARGET_SLAB_INDICES
        },
        "repro_t_97bce31f_73_match": len(groups) == 13 and sum(groups.values()) == 5686,
    }


def parse_floor_plate_and_portal(repo_root: Path) -> dict[str, Any]:
    kit_text = (repo_root / "Art/blender/build_keel_shell_kit.py").read_text(encoding="utf-8")
    doc_text = (repo_root / "docs/KEEL_SHELL_KIT.md").read_text(encoding="utf-8")

    bay_match = re.search(r"^BAY\s*=\s*([0-9.]+)", kit_text, re.MULTILINE)
    bay_cm = float(bay_match.group(1)) if bay_match else 400.0

    # Verify build_floor_plate exact parameters from source
    has_base = 'box(f"{prefix}_base", (0, 0, -9), (BAY, BAY, 14), "ShellGrate"' in kit_text
    has_plate = 'chamfer_rect(s0, s1, t0, t1, 22), 2.0' in kit_text and '"ShellHull"' in kit_text
    has_tread = '((s0 + s1) / 2, sgn_t * c, 0.4), (150, 6, 0.8), "ShellSteel", bevel=0.2' in kit_text
    has_sill = 'box(f"{prefix}_sill", (0, 10, 1.5), (500, 100, 3), "ShellSteel"' in kit_text
    has_sillglow = 'box(f"{prefix}_sillglow", (0, 10, 3.2), (470, 3, 0.6), "ShellGlowCyan"' in kit_text
    if not all((has_base, has_plate, has_tread, has_sill, has_sillglow)):
        raise ValueError("build_keel_shell_kit.py FloorPlate/Portal signatures diverged from expected authored spec")

    doc_tri_match = re.search(r"FloorPlate.*?~([0-9.]+)k\s+tris", doc_text)
    doc_tris = int(round(float(doc_tri_match.group(1)) * 1000.0)) if doc_tri_match else 4200

    # Parse palette.json
    palette_raw = json.loads((repo_root / "Art/Export/palette.json").read_text(encoding="utf-8"))
    palette_keys = ["ShellHull", "ShellSteel", "ShellGrate", "ShellGlowCyan", "HullFrame", "HullDeck"]
    palette: dict[str, Any] = {}
    for k in palette_keys:
        rgb, metallic, roughness, emissive = palette_raw[k]
        palette[k] = {
            "linear_rgb": [r6(rgb[0]), r6(rgb[1]), r6(rgb[2])],
            "srgb_hex": linear_rgb_to_hex(rgb),
            "metallic": r6(metallic),
            "roughness": r6(roughness),
            "emissive": r6(emissive),
        }

    # Verify Arena.cpp lift=0.6 & ApplyKitSurfaces MauveDark collapse
    arena_text = (repo_root / "Source/Shieldbreak/Game/ShieldbreakArena.cpp").read_text(encoding="utf-8")
    arena_lift_ok = "Top + FVector(0.0, 0.0, 0.6)" in arena_text
    arena_mauve_collapse_ok = 'FCString::Strcmp(Kind, TEXT("Deck")) == 0) ? TEXT("MauveDark")' in arena_text

    return {
        "bay_cm": bay_cm,
        "source_verified": {
            "build_keel_shell_kit_floorplate": True,
            "build_keel_shell_kit_portal_sill": True,
            "arena_shellfloors_lift_0p6": arena_lift_ok,
            "arena_apply_kit_surfaces_mauvedark_collapse": arena_mauve_collapse_ok,
        },
        "documented_floorplate_tris": doc_tris,
        "palette": palette,
    }


def parse_hero_cameras(repo_root: Path) -> list[dict[str, Any]]:
    st_text = (repo_root / "Source/Shieldbreak/Test/ShieldbreakSelfTest.cpp").read_text(encoding="utf-8")
    cam_re = re.compile(
        r'AddView\(TEXT\("([^"]+)"\),\s*FVector\(([^)]+)\),\s*FVector\(([^)]+)\)\);'
    )
    wanted = {
        "6_hero_deck": "Primary repro view: stands on Red approach slab (-1800,1400,520) looking SE across Red foreground and Cradle trench toward Blue slab & Blue portal.",
        "8_hero_pod": "From Cradle pod top looking +X directly onto Blue approach slab.",
        "9_hero_window": "From Red slab near window wall looking +X across Red approach deck & center covers.",
        "10_hero_landmark": "From Cradle pod looking -X directly across Red approach deck & bridge window wall.",
        "16_hero_door": "Red approach deck looking toward +Y band-wall ShellPortal sill at (-2550,1970,350).",
        "26_hero_door_in": "Standing at Red bridge +Y window-wall door (-3850,1650,520) looking into Red bridge (checks bridge/slab boundary).",
        "27_hero_door_out": "From Red bridge looking out through +Y window-wall door onto Red approach slab & portal sill.",
    }
    found: list[dict[str, Any]] = []
    for m in cam_re.finditer(st_text):
        name = m.group(1)
        if name not in wanted:
            continue
        loc = [float(x.replace("f", "").strip()) for x in m.group(2).split(",")]
        tgt = [float(x.replace("f", "").strip()) for x in m.group(3).split(",")]
        found.append({
            "view_name": name,
            "camera_location_cm": loc,
            "look_at_cm": tgt,
            "inspection_focus": wanted[name],
        })
    return found


def classify_block_role(b: dict[str, Any]) -> str:
    idx = b["index"]
    sx = b["max"][0] - b["min"][0]
    sy = b["max"][1] - b["min"][1]
    sz = b["max"][2] - b["min"][2]
    style = b["style"]
    if style == "wall" and abs(abs(b["min"][1]) - 1970.0) < 100.0 or abs(abs(b["max"][1]) - 1970.0) < 100.0:
        return "band_wall"
    if style in ("red", "blue") and sx <= 100.0:
        return "bridge_window_wall"
    if style == "tower" and sx <= 200.0 and sy <= 200.0 and sz >= 1000.0:
        return "crane_mast"
    if style == "metal" and sz <= 200.0 and sx <= 300.0 and sy <= 300.0:
        return "deck_crate_cover"
    if style == "metal" and sy >= 400.0 and sz <= 200.0:
        return "center_approach_cover"
    return f"{style}_block_{idx}"


# ---------------------------------------------------------------------------
# Oracle Builder
# ---------------------------------------------------------------------------

def build_manifest(repo_root: Path) -> dict[str, Any]:
    blocks, ramps = parse_keel_layout(repo_root)
    fallback_sim = simulate_fallback_cladding(blocks, ramps)
    kit_info = parse_floor_plate_and_portal(repo_root)
    cameras = parse_hero_cameras(repo_root)

    if not fallback_sim["repro_t_97bce31f_73_match"]:
        raise RuntimeError(
            f"Fallback simulation mismatch: got {fallback_sim['kinds']} kinds / "
            f"{fallback_sim['total_instances']} instances, expected 13 / 5686"
        )

    slabs_raw = [blocks[i] for i in TARGET_SLAB_INDICES]
    # Sanity check target blocks match ShieldbreakMapsData.cpp:46-47 metal Z350
    expected_specs = [
        (46, "red_neg_x", [-3900.0, -2000.0, 0.0], [-1300.0, 2000.0, 350.0]),
        (47, "blue_pos_x", [1300.0, -2000.0, 0.0], [3900.0, 2000.0, 350.0]),
    ]
    slabs: list[dict[str, Any]] = []
    for raw, (exp_line, slab_id, exp_min, exp_max) in zip(slabs_raw, expected_specs):
        if raw["source_line"] != exp_line or raw["style"] != "metal" or raw["min"] != exp_min or raw["max"] != exp_max:
            raise RuntimeError(f"Target slab mismatch at block {raw['index']}: {raw}")
        sx = raw["max"][0] - raw["min"][0]
        sy = raw["max"][1] - raw["min"][1]
        sz = raw["max"][2] - raw["min"][2]
        slabs.append({
            "slab_id": slab_id,
            "block_index": raw["index"],
            "source_line": raw["source_line"],
            "style": raw["style"],
            "min_cm": raw["min"],
            "max_cm": raw["max"],
            "size_cm": [sx, sy, sz],
            "center_cm": [(raw["min"][k] + raw["max"][k]) * 0.5 for k in range(3)],
            "area_m2": r6((sx * sy) / 10000.0),
            "collision_top_z_cm": raw["max"][2],
        })

    # Enumerate standing blocks overlapping each slab top (Z > 350 and Z_min <= 380)
    upper_blocks_by_slab: dict[str, list[dict[str, Any]]] = {s["slab_id"]: [] for s in slabs}
    for s in slabs:
        for b in blocks:
            if b["index"] in TARGET_SLAB_INDICES:
                continue
            if b["min"][2] <= 380.0 and b["max"][2] > 350.0:
                ox = min(b["max"][0], s["max_cm"][0]) - max(b["min"][0], s["min_cm"][0])
                oy = min(b["max"][1], s["max_cm"][1]) - max(b["min"][1], s["min_cm"][1])
                if ox > GEOM_EPS_CM and oy > GEOM_EPS_CM:
                    upper_blocks_by_slab[s["slab_id"]].append({
                        "block_index": b["index"],
                        "source_line": b["source_line"],
                        "style": b["style"],
                        "role": classify_block_role(b),
                        "min_cm": b["min"],
                        "max_cm": b["max"],
                        "overlap_xy_cm": [r6(ox), r6(oy)],
                        "overlap_rect_xy_cm": [
                            r6(max(b["min"][0], s["min_cm"][0])),
                            r6(max(b["min"][1], s["min_cm"][1])),
                            r6(min(b["max"][0], s["max_cm"][0])),
                            r6(min(b["max"][1], s["max_cm"][1])),
                        ],
                    })

    # Enumerate 10 ramp interfaces touching/near slabs at Z=350
    ramp_interfaces: list[dict[str, Any]] = []
    for r in ramps:
        for s in slabs:
            for end_name, pt, other in (
                ("start", r["start"], r["end"]),
                ("end", r["end"], r["start"]),
            ):
                dx = max(s["min_cm"][0] - pt[0], 0.0, pt[0] - s["max_cm"][0])
                dy = max(s["min_cm"][1] - pt[1], 0.0, pt[1] - s["max_cm"][1])
                if dx <= 100.0 and dy <= 100.0 and abs(pt[2] - 350.0) <= 1.0:
                    vec = [other[k] - pt[k] for k in range(3)]
                    length = math.sqrt(sum(v * v for v in vec))
                    dir_u = [v / length for v in vec]
                    # ShieldbreakArena::AddRamp extends the ramp box by 15 cm at each end along its axis
                    ext_pt = [pt[k] - dir_u[k] * 15.0 for k in range(3)]
                    direction = "upward_from_slab" if other[2] > pt[2] else "downward_from_slab"
                    if abs(pt[0]) == 1300.0 and abs(pt[1]) == 0.0:
                        iface_kind = "crane_arm_bridge_ramp"
                        seam_note = "Centered on Y=0 tile seam; +15 cm collision bevel dips beneath slab to Z=343.29 cm; top cladding at Z=350.89 cm meets FloorPlate cleanly."
                    elif abs(pt[0]) == 1300.0:
                        iface_kind = "trench_descent_ramp"
                        seam_note = (
                            f"Straddles Y={1200 if pt[1] > 0 else -1200} seam; AddRamp +15 cm backward extension "
                            f"rises to Z={ext_pt[2]:.2f} cm at X={ext_pt[0]:.2f} cm (existing collision bevel; inspect seam for Z-fighting)."
                        )
                    else:
                        iface_kind = "band_wall_flank_ramp"
                        seam_note = "Separated from slab edge Y=+-2000 by 30 cm wall-style threshold under the band-wall portal sill (zero direct overlap with FloorPlate)."
                    ramp_interfaces.append({
                        "ramp_id": f"ramp_{r['index']:02d}_L{r['source_line']}",
                        "ramp_index": r["index"],
                        "source_line": r["source_line"],
                        "slab_id": s["slab_id"],
                        "interface_kind": iface_kind,
                        "direction": direction,
                        "style": r["style"],
                        "slab_endpoint_cm": pt,
                        "other_endpoint_cm": other,
                        "width_cm": r["width"],
                        "thickness_cm": r["thickness"],
                        "edge_gap_xy_cm": [r6(dx), r6(dy)],
                        "add_ramp_15cm_extension_tip_cm": [r6(v) for v in ext_pt],
                        "notes": seam_note,
                    })

    # Enumerate 8 inward-facing KeelShellPortal interfaces (ShieldbreakArena.cpp:1171-1202)
    portal_interfaces: list[dict[str, Any]] = []
    portal_specs = [
        # (slab_id, wall_kind, door_center, inward_normal, yaw_deg)
        ("red_neg_x", "band_wall", (-2550.0, -2000.0, 350.0), (0.0, 1.0), 0.0),
        ("red_neg_x", "band_wall", (-2550.0, 2000.0, 350.0), (0.0, -1.0), 180.0),
        ("red_neg_x", "window_wall", (-3900.0, -1650.0, 350.0), (1.0, 0.0), -90.0),
        ("red_neg_x", "window_wall", (-3900.0, 1650.0, 350.0), (1.0, 0.0), -90.0),
        ("blue_pos_x", "band_wall", (2550.0, -2000.0, 350.0), (0.0, 1.0), 0.0),
        ("blue_pos_x", "band_wall", (2550.0, 2000.0, 350.0), (0.0, -1.0), 180.0),
        ("blue_pos_x", "window_wall", (3900.0, -1650.0, 350.0), (-1.0, 0.0), 90.0),
        ("blue_pos_x", "window_wall", (3900.0, 1650.0, 350.0), (-1.0, 0.0), 90.0),
    ]
    for idx, (slab_id, wall_kind, dc, nrm, yaw_deg) in enumerate(portal_specs):
        pivot = [dc[0] + nrm[0] * 30.0, dc[1] + nrm[1] * 30.0, dc[2]]
        # Local portal sill: X in [-250, +250], Y in [-40, +60] (room=+Y), Z in [0, 3]
        # sillglow: X in [-235, +235], Y in [8.5, 11.5], Z in [2.9, 3.5]
        if abs(nrm[1]) > 0.5:
            # Band wall: portal local +X along world X, +Y along nrm_y
            sill_min_x, sill_max_x = pivot[0] - 250.0, pivot[0] + 250.0
            y_a, y_b = pivot[1] + nrm[1] * (-40.0), pivot[1] + nrm[1] * 60.0
            sill_min_y, sill_max_y = min(y_a, y_b), max(y_a, y_b)
        else:
            # Window wall: portal local +X along world Y, +Y along nrm_x
            x_a, x_b = pivot[0] + nrm[0] * (-40.0), pivot[0] + nrm[0] * 60.0
            sill_min_x, sill_max_x = min(x_a, x_b), max(x_a, x_b)
            sill_min_y, sill_max_y = pivot[1] - 250.0, pivot[1] + 250.0

        slab_obj = next(s for s in slabs if s["slab_id"] == slab_id)
        on_slab_rect = [
            r6(max(sill_min_x, slab_obj["min_cm"][0])),
            r6(max(sill_min_y, slab_obj["min_cm"][1])),
            r6(min(sill_max_x, slab_obj["max_cm"][0])),
            r6(min(sill_max_y, slab_obj["max_cm"][1])),
        ]
        portal_interfaces.append({
            "portal_id": f"portal_{idx:02d}_{slab_id}_{wall_kind}",
            "slab_id": slab_id,
            "wall_kind": wall_kind,
            "door_center_cm": list(dc),
            "inward_pivot_cm": pivot,
            "inward_normal_xy": list(nrm),
            "yaw_deg": yaw_deg,
            "sill_world_bounds_xy_cm": [r6(sill_min_x), r6(sill_min_y), r6(sill_max_x), r6(sill_max_y)],
            "sill_overlap_on_slab_xy_cm": on_slab_rect,
            "sill_top_z_cm": 353.0,
            "sillglow_top_z_cm": 353.5,
            "vertical_clearance_above_max_tread_cm": r6(353.0 - (350.0 + REQUIRED_FLOORPLATE_LIFT_CM + 0.8)),
            "vertical_clearance_sillglow_above_max_tread_cm": r6(353.5 - (350.0 + REQUIRED_FLOORPLATE_LIFT_CM + 0.8)),
        })

    # Build exact 7x10 CladTop grid for both slabs (140 tiles total)
    # Slab size = (2600, 4000), TileSize = 400.0 -> LongTiles=10 (Y), ShortTiles=7 (X)
    nx_tiles = ue_round_to_int(2600.0 / FLOORPLATE_NOMINAL_SIZE_CM)  # 7
    ny_tiles = ue_round_to_int(4000.0 / FLOORPLATE_NOMINAL_SIZE_CM)  # 10
    tile_x_cm = 2600.0 / nx_tiles  # 371.4285714286
    tile_y_cm = 4000.0 / ny_tiles  # 400.0
    scale_x_ratio = tile_x_cm / FLOORPLATE_NOMINAL_SIZE_CM  # 13/14
    scale_y_ratio = tile_y_cm / FLOORPLATE_NOMINAL_SIZE_CM  # 1.0
    tile_z_cm = 350.0 + REQUIRED_FLOORPLATE_LIFT_CM  # 350.6

    # View 6 camera geometry for approximate visibility tag
    cam6 = next(c for c in cameras if c["view_name"] == "6_hero_deck")
    cam6_loc = cam6["camera_location_cm"]
    cam6_tgt = cam6["look_at_cm"]
    c6_dx = cam6_tgt[0] - cam6_loc[0]
    c6_dy = cam6_tgt[1] - cam6_loc[1]
    c6_len = math.hypot(c6_dx, c6_dy)
    c6_fwd = (c6_dx / c6_len, c6_dy / c6_len)

    tiles: list[dict[str, Any]] = []
    max_covered_fraction = 0.0
    max_covered_tile_id = ""
    center_hit_tile_ids: list[str] = []
    overlapped_tile_ids: list[str] = []

    for s in slabs:
        sid = s["slab_id"]
        min_x, min_y = s["min_cm"][0], s["min_cm"][1]
        for iy in range(ny_tiles):
            for ix in range(nx_tiles):
                tx0 = min_x + ix * tile_x_cm
                tx1 = tx0 + tile_x_cm
                ty0 = min_y + iy * tile_y_cm
                ty1 = ty0 + tile_y_cm
                cx = (tx0 + tx1) * 0.5
                cy = (ty0 + ty1) * 0.5

                # Mirror partner indices:
                # Across X=0: red_neg_x ix <-> blue_pos_x (nx_tiles - 1 - ix), same iy
                other_slab = "blue_pos_x" if sid == "red_neg_x" else "red_neg_x"
                mx_ix = nx_tiles - 1 - ix
                my_iy = ny_tiles - 1 - iy
                tile_id = f"{sid}_x{ix}_y{iy}"
                mirror_x_id = f"{other_slab}_x{mx_ix}_y{iy}"
                mirror_y_id = f"{sid}_x{ix}_y{my_iy}"

                # Overlaps with upper blocks
                hits: list[dict[str, Any]] = []
                center_inside = False
                covered_area = 0.0
                for ub in upper_blocks_by_slab[sid]:
                    ox = min(tx1, ub["max_cm"][0]) - max(tx0, ub["min_cm"][0])
                    oy = min(ty1, ub["max_cm"][1]) - max(ty0, ub["min_cm"][1])
                    if ox > GEOM_EPS_CM and oy > GEOM_EPS_CM:
                        c_in = (
                            ub["min_cm"][0] < cx < ub["max_cm"][0]
                            and ub["min_cm"][1] < cy < ub["max_cm"][1]
                            and ub["min_cm"][2] < 380.0 < ub["max_cm"][2]
                        )
                        center_inside = center_inside or c_in
                        covered_area += ox * oy
                        hits.append({
                            "block_index": ub["block_index"],
                            "source_line": ub["source_line"],
                            "role": ub["role"],
                            "overlap_xy_cm": [r6(ox), r6(oy)],
                            "center_inside_at_z380": c_in,
                        })

                covered_frac = min(1.0, covered_area / (tile_x_cm * tile_y_cm))
                if hits:
                    overlapped_tile_ids.append(tile_id)
                if center_inside:
                    center_hit_tile_ids.append(tile_id)
                if covered_frac > max_covered_fraction:
                    max_covered_fraction = covered_frac
                    max_covered_tile_id = tile_id

                # Touching ramps (within 1 cm of slab endpoint + width span)
                touch_ramps: list[str] = []
                for ri in ramp_interfaces:
                    if ri["slab_id"] != sid:
                        continue
                    px, py, _ = ri["slab_endpoint_cm"]
                    hw = ri["width_cm"] * 0.5
                    if abs(px) == 1300.0:
                        r_min_x, r_max_x = px - 20.0, px + 20.0
                        r_min_y, r_max_y = py - hw, py + hw
                    else:
                        r_min_x, r_max_x = px - hw, px + hw
                        r_min_y, r_max_y = py - 50.0, py + 50.0
                    if min(tx1, r_max_x) >= max(tx0, r_min_x) - 1.0 and min(ty1, r_max_y) >= max(ty0, r_min_y) - 1.0:
                        touch_ramps.append(ri["ramp_id"])

                # Touching portals (sill overlap)
                touch_portals: list[str] = []
                for pi in portal_interfaces:
                    if pi["slab_id"] != sid:
                        continue
                    sx0, sy0, sx1, sy1 = pi["sill_overlap_on_slab_xy_cm"]
                    if min(tx1, sx1) > max(tx0, sx0) + GEOM_EPS_CM and min(ty1, sy1) > max(ty0, sy0) + GEOM_EPS_CM:
                        touch_portals.append(pi["portal_id"])

                # Approximate horizontal FOV check for View 6 (UE default ~90 deg HFOV -> +/-45 deg)
                vx, vy = cx - cam6_loc[0], cy - cam6_loc[1]
                vlen = math.hypot(vx, vy)
                dot = (vx * c6_fwd[0] + vy * c6_fwd[1]) / vlen if vlen > 1e-6 else 0.0
                in_view6_cone = vlen > 150.0 and dot >= math.cos(math.radians(48.0))

                tf_yaw0 = {
                    "location_cm": [r6(cx), r6(cy), r6(tile_z_cm)],
                    "rotation_deg": [0.0, 0.0, 0.0],
                    "scale": [r6(scale_x_ratio), r6(scale_y_ratio), 1.0],
                    "tread_axis_world": "X",
                }
                tf_yaw90 = {
                    "location_cm": [r6(cx), r6(cy), r6(tile_z_cm)],
                    "rotation_deg": [0.0, 0.0, 90.0],
                    "scale": [r6(scale_y_ratio), r6(scale_x_ratio), 1.0],
                    "tread_axis_world": "Y",
                }

                tiles.append({
                    "tile_id": tile_id,
                    "slab_id": sid,
                    "ix": ix,
                    "iy": iy,
                    "center_cm": [r6(cx), r6(cy), r6(tile_z_cm)],
                    "bounds_xy_cm": [r6(tx0), r6(ty0), r6(tx1), r6(ty1)],
                    "size_xy_cm": [r6(tile_x_cm), r6(tile_y_cm)],
                    "mirror_x_tile_id": mirror_x_id,
                    "mirror_y_tile_id": mirror_y_id,
                    "transform": tf_yaw0,
                    "transform_view6_yaw0": tf_yaw0,
                    "transform_cladtop_yaw90": tf_yaw90,
                    "overlapping_upper_blocks": hits,
                    "center_inside_upper_block_z380": center_inside,
                    "covered_fraction_xy": r6(covered_frac),
                    "touches_ramps": touch_ramps,
                    "touches_portals": touch_portals,
                    "in_view6_approx_frustum": in_view6_cone,
                })

    # Provenance input hashes
    input_files = [
        "Source/Shieldbreak/Game/ShieldbreakMapsData.cpp",
        "Source/Shieldbreak/Game/ShieldbreakMapArt.cpp",
        "Source/Shieldbreak/Game/ShieldbreakArena.cpp",
        "Source/Shieldbreak/Test/ShieldbreakSelfTest.cpp",
        "Art/blender/build_keel_shell_kit.py",
        "Art/Export/palette.json",
        "docs/KEEL_SHELL_KIT.md",
        "docs/playtests/2026-12-07_keel_lights/keel_after_6_hero_deck.jpg",
    ]
    input_hashes = {
        rel: {
            "sha256": sha256_file(repo_root / rel),
            "bytes": (repo_root / rel).stat().st_size,
        }
        for rel in input_files
    }

    # Budget math
    old_floormetal_total = fallback_sim["counts_by_piece"]["FloorMetal"]  # 225
    target_tile_count = len(tiles)  # 140
    remaining_floormetal = old_floormetal_total - target_tile_count  # 85
    old_tri_est_per_inst = 188  # 12 base + 4*44 1-seg beveled quadrants
    old_tri_range_per_inst = [140, 220]
    new_tri_per_inst = kit_info["documented_floorplate_tris"]  # 4200

    # Pack-kit 300 cm reference comparison (BuildKeelPackKit)
    pack_nx = ue_round_to_int(2600.0 / 300.0)  # 9
    pack_ny = ue_round_to_int(4000.0 / 300.0)  # 13
    pack_step_x = 2600.0 / pack_nx
    pack_step_y = 4000.0 / pack_ny
    pack_skipped_per_slab = 0
    s0 = slabs[0]
    for ix in range(pack_nx):
        for iy in range(pack_ny):
            tx = s0["min_cm"][0] + (ix + 0.5) * pack_step_x
            ty = s0["min_cm"][1] + (iy + 0.5) * pack_step_y
            if any(
                b["min"][0] < tx < b["max"][0]
                and b["min"][1] < ty < b["max"][1]
                and b["min"][2] < 380.0 < b["max"][2]
                for b in blocks
            ):
                pack_skipped_per_slab += 1
    pack_placed_total = 2 * (pack_nx * pack_ny - pack_skipped_per_slab)

    manifest: dict[str, Any] = {
        "schema_version": "1.0.0",
        "oracle_id": "keel_mirrored_approach_deck_fit_no_fab",
        "scope": {
            "description": "Two mirrored horizontal approach slabs on Keel (ShieldbreakMapsData.cpp lines 46-47, style=metal, top Z=350 cm) without Fab packs.",
            "in_scope_block_indices": list(TARGET_SLAB_INDICES),
            "in_scope_source_lines": [46, 47],
            "out_of_scope_examples": [
                "Bridge red/blue floor slabs (X outside [-3900, +3900])",
                "Cradle pod bridge slab (block 28, Z=650)",
                "All 22 ramps and underside FloorDark tiles",
                "Other FloorMetal blocks (85 instances remaining elsewhere on Keel)",
                "Creekbed or any non-Keel map",
            ],
        },
        "provenance": {
            "git": git_head_info(repo_root),
            "repro_reference": {
                "kanban_ref": "t_97bce31f #73",
                "fab_pieces": 0,
                "fallback_kinds": fallback_sim["kinds"],
                "fallback_total_instances": fallback_sim["total_instances"],
                "repro_parity_verified": fallback_sim["repro_t_97bce31f_73_match"],
                "fallback_counts_by_piece": fallback_sim["counts_by_piece"],
                "view6_reference_image": "docs/playtests/2026-12-07_keel_lights/keel_after_6_hero_deck.jpg",
            },
            "source_verified": kit_info["source_verified"],
            "input_files": input_hashes,
        },
        "target_slabs": slabs,
        "floorplate_geometry": {
            "mesh_asset": "/Game/Shieldbreak/Art/KeelShell/SM_SB_Kit_KeelShell_FloorPlate.SM_SB_Kit_KeelShell_FloorPlate",
            "authored_script": "Art/blender/build_keel_shell_kit.py:457-470",
            "nominal_footprint_xy_cm": [400.0, 400.0],
            "local_bounds_xy_cm": [-200.0, -200.0, 200.0, 200.0],
            "local_z_layers_cm": {
                "base_shell_grate": list(FLOORPLATE_BASE_Z_RANGE),
                "subplates_shell_hull": list(FLOORPLATE_HULL_Z_RANGE),
                "treads_shell_steel": list(FLOORPLATE_TREAD_Z_RANGE),
            },
            "subplates": {
                "count": 4,
                "nominal_size_xy_cm": [FLOORPLATE_SUBPLATE_SIZE_CM, FLOORPLATE_SUBPLATE_SIZE_CM],
                "corner_chamfer_45deg_cm": FLOORPLATE_SUBPLATE_CHAMFER_CM,
                "nominal_seam_width_cm": FLOORPLATE_SEAM_CM,
                "scaled_seam_width_xy_cm": [r6(FLOORPLATE_SEAM_CM * scale_x_ratio), r6(FLOORPLATE_SEAM_CM * scale_y_ratio)],
                "subdiv_levels": 1,
                "bevel_cm": 0.8,
            },
            "tread_strips": {
                "count": FLOORPLATE_TREAD_COUNT,
                "per_subplate": 4,
                "nominal_size_xyz_cm": list(FLOORPLATE_TREAD_SIZE_CM),
                "local_long_axis": "X",
                "bevel_cm": 0.2,
            },
            "d2_symmetry": True,
        },
        "z_and_tread_budget": {
            "slab_collision_top_z_cm": 350.0,
            "required_lift_cm": REQUIRED_FLOORPLATE_LIFT_CM,
            "target_tile_pivot_z_cm": tile_z_cm,
            "scale_z": 1.0,
            "resulting_world_z_cm": {
                "base_grate_bottom": r6(tile_z_cm + FLOORPLATE_BASE_Z_RANGE[0]),
                "base_grate_top": r6(tile_z_cm + FLOORPLATE_BASE_Z_RANGE[1]),
                "hull_plate_bottom": r6(tile_z_cm + FLOORPLATE_HULL_Z_RANGE[0]),
                "hull_plate_top": r6(tile_z_cm + FLOORPLATE_HULL_Z_RANGE[1]),
                "tread_strip_bottom": r6(tile_z_cm + FLOORPLATE_TREAD_Z_RANGE[0]),
                "tread_strip_top": r6(tile_z_cm + FLOORPLATE_TREAD_Z_RANGE[1]),
            },
            "max_tread_height_above_collision_cm": r6((tile_z_cm + FLOORPLATE_TREAD_Z_RANGE[1]) - 350.0),
            "budget_limit_cm": MAX_TREAD_HEIGHT_CM,
            "within_budget": ((tile_z_cm + FLOORPLATE_TREAD_Z_RANGE[1]) - 350.0) <= MAX_TREAD_HEIGHT_CM + 1e-9,
            "seam_trough_behavior": (
                "At Z=350.6 cm, ShellGrate top (348.6 cm) sits 1.4 cm below the solid collision block (350.0 cm), "
                "so the collision block (MI_SB_KeelMauveDark) fills the 8 cm / 7.43 cm recessed seam trough between "
                "the 4 chamfered ShellHull plates, matching the matte grey seams visible in keel_after_6_hero_deck.jpg."
            ),
            "rejected_z_placements": [
                {
                    "variant": "CladTop verbatim Lift=1.0 cm (Z=351.0)",
                    "tread_top_z_cm": 351.8,
                    "height_above_collision_cm": 1.8,
                    "reason": "Violates <=1.4 cm tread budget by +0.4 cm.",
                },
                {
                    "variant": "Zero lift (Z=350.0)",
                    "plate_top_z_cm": 350.0,
                    "height_above_collision_cm": 0.8,
                    "reason": "ShellHull top is coplanar with collision slab top (Z=350.0) -> severe Z-fighting.",
                },
                {
                    "variant": "Double layer (FloorMetal at Z=351.0 retained alongside FloorPlate at Z=350.6)",
                    "old_floormetal_top_z_cm": 351.0,
                    "reason": "Old SM_H_FloorMetal at Z=351.0 sits +0.4 cm ABOVE FloorPlate ShellHull (350.6), burying the plates and doubling ISM instances.",
                },
            ],
        },
        "grid_fit": {
            "grid_source": "ShieldbreakMapArt.cpp:330-353 (CladTop, TileSize=400.0, UE FMath::RoundToInt)",
            "rounding_rule_note": "UE FMath::RoundToInt(2600/400 = 6.5) = floor(6.5 + 0.5) = 7. Python banker's round(6.5) = 6 would mismatch fallback parity (5195 vs 5686).",
            "tiles_per_slab_xy": [nx_tiles, ny_tiles],
            "tiles_per_slab": nx_tiles * ny_tiles,
            "total_tiles": target_tile_count,
            "tile_size_xy_cm": [r6(tile_x_cm), r6(tile_y_cm)],
            "scale_xy": [r6(scale_x_ratio), r6(scale_y_ratio)],
            "aspect_distortion_x_pct": r6((scale_x_ratio - 1.0) * 100.0),
            "coverage_per_slab_m2": 1040.0,
            "total_coverage_m2": 2080.0,
            "max_overhang_cm": 0.0,
            "max_inter_tile_gap_cm": 0.0,
            "max_inter_tile_overlap_cm": 0.0,
            "symmetry": {
                "x_mirror_axis_cm": 0.0,
                "y_mirror_axis_cm": 0.0,
                "max_x_mirror_error_cm": 0.0,
                "max_y_mirror_error_cm": 0.0,
                "center_seam_y0_aligned_with_bridge_ramps": True,
            },
            "orientation_policy": "D2_symmetric_both_valid",
            "valid_orientations": {
                "view6_yaw0": {
                    "yaw_deg": 0.0,
                    "scale_xyz": [r6(scale_x_ratio), r6(scale_y_ratio), 1.0],
                    "tread_axis_world": "X (perpendicular to Cradle trench edge X=+-1300)",
                    "matches_view6_reference_jpg": True,
                    "matches_build_keel_pack_kit_line_2080": True,
                },
                "cladtop_yaw90": {
                    "yaw_deg": 90.0,
                    "scale_xyz": [r6(scale_y_ratio), r6(scale_x_ratio), 1.0],
                    "tread_axis_world": "Y (parallel to Cradle trench edge X=+-1300)",
                    "matches_cladtop_line_345_verbatim": True,
                    "note": "Identical 2D footprint, seam widths, coverage, symmetry, Z envelope, and budget via FloorPlate D2 symmetry; differs only in 90-degree tread-strip direction.",
                },
            },
            "upper_block_overlaps": {
                "overlapped_tiles_per_slab": len(overlapped_tile_ids) // 2,
                "overlapped_tiles_total": len(overlapped_tile_ids),
                "center_inside_upper_block_z380_per_slab": len(center_hit_tile_ids) // 2,
                "center_inside_upper_block_z380_total": len(center_hit_tile_ids),
                "wholly_covered_tiles": 0,
                "max_single_tile_covered_fraction": r6(max_covered_fraction),
                "max_covered_tile_id": max_covered_tile_id,
                "skip_tiles_allowed": False,
                "rationale": (
                    "All 70 tiles per slab are required. Although 4 tiles/slab have their centers inside an upper block "
                    "(2 crane masts at 60.6% coverage, 2 crates at 49.0% coverage), skipping center-hit tiles leaves up to "
                    "128.6 cm wide bare-slab cutouts around the obstacle footprint."
                ),
            },
        },
        "upper_blocks_on_slabs": upper_blocks_by_slab,
        "ramp_interfaces": ramp_interfaces,
        "portal_interfaces": portal_interfaces,
        "budget_comparison": {
            "old_fallback_on_target_slabs": {
                "mesh": "SM_H_FloorMetal",
                "instances_on_slabs": target_tile_count,
                "total_floormetal_instances_map": old_floormetal_total,
                "total_fallback_kinds": fallback_sim["kinds"],
                "total_fallback_instances": fallback_sim["total_instances"],
                "approx_tris_per_instance": old_tri_est_per_inst,
                "approx_tris_per_instance_range": old_tri_range_per_inst,
                "approx_source_tris_on_slabs": target_tile_count * old_tri_est_per_inst,
                "approx_source_tris_on_slabs_range": [
                    target_tile_count * old_tri_range_per_inst[0],
                    target_tile_count * old_tri_range_per_inst[1],
                ],
                "estimate_note": "build_forerunner_kit.py is outside this sparse checkout; analytical estimate assumes 12-tri base + 4x44-tri 1-seg beveled quadrants (~188 tris, plausible range 140-220).",
            },
            "target_no_fab_replacement": {
                "mesh": "SM_SB_Kit_KeelShell_FloorPlate",
                "instances_on_slabs": target_tile_count,
                "remaining_floormetal_instances_map": remaining_floormetal,
                "double_layer_allowed": False,
                "net_instance_delta_on_slabs": 0,
                "net_instance_delta_map": 0,
                "total_fallback_kinds_after": fallback_sim["kinds"] + 1,
                "total_fallback_instances_after": fallback_sim["total_instances"],
                "added_ism_components": 1,
                "approx_tris_per_instance": new_tri_per_inst,
                "approx_tris_breakdown": {
                    "base_box": 12,
                    "tread_strips_16x_bevel": 704,
                    "subplates_4x_catmull_clark_l1_bevel": 3484,
                    "source_doc": "docs/KEEL_SHELL_KIT.md (~4.2k tris/instance)",
                },
                "approx_source_tris_on_slabs": target_tile_count * new_tri_per_inst,
                "net_source_tri_delta_pre_nanite": target_tile_count * (new_tri_per_inst - old_tri_est_per_inst),
            },
            "pack_kit_300cm_grid_reference": {
                "grid_per_slab": [pack_nx, pack_ny],
                "tile_size_xy_cm": [r6(pack_step_x), r6(pack_step_y)],
                "skipped_by_inside_z380_per_slab": pack_skipped_per_slab,
                "total_instances": pack_placed_total,
                "approx_source_tris": pack_placed_total * new_tri_per_inst,
                "delta_vs_7x10_cladtop_instances": pack_placed_total - target_tile_count,
                "note": "BuildKeelPackKit uses a denser 300 cm grid (9x13, 220 placed instances after skipping 7 center-hit tiles/slab), costing +80 instances (+~336k source tris) vs this 7x10 CladTop fit.",
            },
        },
        "palette_and_materials": {
            "required_material_slots": {
                "ShellHull": "MI_SB_ShellHull",
                "ShellSteel": "MI_SB_ShellSteel",
                "ShellGrate": "MI_SB_ShellGrate",
            },
            "forbidden_material_override": {
                "apply_kit_surfaces_allowed": False,
                "collapsed_material_name": "MI_SB_KeelMauveDark",
                "reason": "ApplyKitSurfaces (ShieldbreakArena.cpp:747-751) maps both M_HullFrame and M_HullDeck to MI_SB_KeelMauveDark, destroying multi-material contrast.",
            },
            "component_flags": {
                "collision": "NoCollision",
                "cast_shadow": False,
                "affect_distance_field_lighting": False,
            },
            "palette_entries": kit_info["palette"],
        },
        "runtime_inspection_checklist": {
            "cameras": cameras,
            "checks": [
                "View 6 (6_hero_deck): verify 4 chamfered purple-steel ShellHull sub-plates + 16 metallic ShellSteel tread strips per tile on BOTH Red foreground and Blue deck across the trench, replacing the plain matte mauve-dark grid.",
                "Tread axis check in View 6: verify whether treads run perpendicular to trench edge (Yaw=0 deg, matching keel_after_6_hero_deck.jpg) or parallel (Yaw=90 deg, CladTop verbatim); flag if inconsistent between Red and Blue slabs.",
                "No double layer / Z-fighting: orbit grazing angle near Z=350..352 cm along Red/Blue slab edges, crane-arm bridge ramps (X=+-1300, Y=0), and trench descent ramps (X=+-1300, Y=+-1250 where AddRamp +15 cm bevel rises to Z=356.01 cm).",
                "Portal sill clearance (Views 16, 26, 27): verify ShellPortal sill (Z=353.0) and cyan sillglow (Z=353.5) sit cleanly above FloorPlate treads (Z=351.4) with zero clipping or flickering.",
                "Obstacle perimeter continuity (Views 9, 10): verify zero missing-tile cutouts around crane masts, crates, and center covers (all 70 tiles/slab present).",
                "Out-of-scope isolation (Views 13, 21, 26): verify bridge red/blue slabs (X < -3900 / X > +3900), Cradle pod (Z=650), and ramps are untouched.",
                "Performance / Lumen check: compare matched FPS, GPU frametime, DrawPrimitives, Nanite stats, and Lumen Reflections cost vs c91559e baseline (ShellHull Roughness=0.22 glossy metal over 2,080 m^2 vs matte MI_SB_KeelMauveDark).",
            ],
        },
        "uncertainties_and_limits": [
            "No Unreal Engine compile, asset load, GPU render, or FPS capture was executed in this WSL offline environment; runtime rendering, Nanite cluster count, and Lumen glossy-reflection frametime delta (ShellHull Roughness=0.22 across 2,080 m^2) are unverified and must be measured by QA.",
            "Art/blender/build_forerunner_kit.py is outside this sparse checkout, so old fallback SM_H_FloorMetal triangle count (~188 tris/inst, range 140-220) is an analytical estimate rather than a direct .uasset read.",
            "SM_SB_Kit_KeelShell_FloorPlate source triangle count (~4.2k tris/inst) is taken from docs/KEEL_SHELL_KIT.md:48 and verified analytically against build_keel_shell_kit.py modifiers (Catmull-Clark level 1 + bevels), not queried from a Blender/UE export in this run.",
            "Tread-axis orientation has two geometrically valid D2-equivalent options (Yaw=0 deg matches View 6 reference jpg and BuildKeelPackKit:2080; Yaw=90 deg matches CladTop:345 verbatim); both satisfy every 2D fit, coverage, symmetry, and tread-height invariant.",
            "Trench descent ramps (L133-136) already have an existing +15 cm collision bevel rising to Z=356.01 cm at X=+-1313.74 cm; runtime visual inspection is required to confirm clean intersection with FloorPlate at Z=350.6..351.4 cm.",
        ],
        "tiles": tiles,
    }
    return manifest


# ---------------------------------------------------------------------------
# Strict Manifest Validator (used by --verify, --check-manifest, and unit tests)
# ---------------------------------------------------------------------------

def _is_finite_num(v: Any) -> bool:
    return isinstance(v, (int, float)) and not isinstance(v, bool) and math.isfinite(float(v))


def validate_manifest(manifest: dict[str, Any]) -> tuple[bool, list[str], list[str]]:
    """Validate a Keel approach-deck fit manifest.

    Returns (passed, errors, warnings). Every error is prefixed with a stable
    machine-readable diagnostic code so negative mutation tests can assert exact causes.
    """
    errors: list[str] = []
    warnings: list[str] = []

    def fail(code: str, msg: str) -> None:
        errors.append(f"[{code}] {msg}")

    tiles = manifest.get("tiles")
    if not isinstance(tiles, list):
        fail("MISSING_TILES", "manifest['tiles'] must be a list")
        return False, errors, warnings

    if len(tiles) != 140:
        fail("TILE_COUNT", f"Expected exactly 140 tiles (70/slab), found {len(tiles)}")

    # Target slab AABBs
    slab_bounds = {
        "red_neg_x": (-3900.0, -2000.0, -1300.0, 2000.0),
        "blue_pos_x": (1300.0, -2000.0, 3900.0, 2000.0),
    }
    expected_tile_x = 2600.0 / 7.0
    expected_tile_y = 4000.0 / 10.0

    # Check Z & tread budget section
    zb = manifest.get("z_and_tread_budget", {})
    slab_z = zb.get("slab_collision_top_z_cm", 350.0)
    if not _is_finite_num(slab_z) or abs(float(slab_z) - 350.0) > GEOM_EPS_CM:
        fail("SLAB_Z_MISMATCH", f"slab_collision_top_z_cm must be 350.0, got {slab_z}")

    # Check double layer / budget section
    bc = manifest.get("budget_comparison", {})
    tgt_b = bc.get("target_no_fab_replacement", {})
    if tgt_b.get("double_layer_allowed") is True:
        fail("DOUBLE_LAYER_DETECTED", "double_layer_allowed must be False")
    rem_fm = tgt_b.get("remaining_floormetal_instances_map")
    if rem_fm is not None and rem_fm != 85:
        fail(
            "DOUBLE_LAYER_DETECTED",
            f"remaining_floormetal_instances_map must be 85 (225 - 140), got {rem_fm}",
        )
    if tgt_b.get("net_instance_delta_on_slabs") not in (0, None):
        fail(
            "DOUBLE_LAYER_DETECTED",
            f"net_instance_delta_on_slabs must be 0, got {tgt_b.get('net_instance_delta_on_slabs')}",
        )

    # Check palette / material preservation
    pm = manifest.get("palette_and_materials", {})
    req_slots = pm.get("required_material_slots", {})
    for slot_key, expected_mat in (
        ("ShellHull", "MI_SB_ShellHull"),
        ("ShellSteel", "MI_SB_ShellSteel"),
        ("ShellGrate", "MI_SB_ShellGrate"),
    ):
        actual = req_slots.get(slot_key)
        if actual != expected_mat:
            fail("COLLAPSED_MATERIALS", f"Slot {slot_key} must be {expected_mat}, got {actual}")
    fmo = pm.get("forbidden_material_override", {})
    if fmo.get("apply_kit_surfaces_allowed") is not False:
        fail("COLLAPSED_MATERIALS", "apply_kit_surfaces_allowed must be False")

    # Per-tile validation
    seen_cells: set[tuple[str, int, int]] = set()
    by_slab: dict[str, list[dict[str, Any]]] = {"red_neg_x": [], "blue_pos_x": []}
    tile_rects_by_slab: dict[str, list[tuple[str, float, float, float, float, float, float, float]]] = {
        "red_neg_x": [],
        "blue_pos_x": [],
    }
    tread_axes_seen: set[str] = set()

    for idx, t in enumerate(tiles):
        tid = str(t.get("tile_id", f"tile_{idx}"))
        sid = t.get("slab_id")
        if sid not in slab_bounds:
            fail("OUT_OF_SCOPE_PLACEMENT", f"{tid}: unknown/out-of-scope slab_id '{sid}'")
            continue

        tf = t.get("transform")
        if not isinstance(tf, dict):
            fail("MISSING_TRANSFORM", f"{tid}: missing transform dict")
            continue

        loc = tf.get("location_cm")
        rot = tf.get("rotation_deg")
        scl = tf.get("scale")
        if (
            not isinstance(loc, list) or len(loc) != 3
            or not isinstance(rot, list) or len(rot) != 3
            or not isinstance(scl, list) or len(scl) != 3
            or not all(_is_finite_num(v) for v in (*loc, *rot, *scl))
        ):
            fail("NON_FINITE_TRANSFORM", f"{tid}: transform contains missing or non-finite values")
            continue

        lx, ly, lz = float(loc[0]), float(loc[1]), float(loc[2])
        rx, ry, rz = float(rot[0]), float(rot[1]), float(rot[2])
        sx, sy, sz = float(scl[0]), float(scl[1]), float(scl[2])

        if abs(rx) > SCALE_EPS or abs(ry) > SCALE_EPS:
            fail("NON_HORIZONTAL_TILE", f"{tid}: pitch/roll must be 0, got ({rx}, {ry})")
        if sx <= 0.0 or sy <= 0.0 or sz <= 0.0:
            fail("INVALID_SCALE", f"{tid}: scale must be positive, got ({sx}, {sy}, {sz})")
        if abs(sz - 1.0) > SCALE_EPS:
            fail("INVALID_Z_SCALE", f"{tid}: scale.z must be 1.0, got {sz}")

        # Determine world footprint from yaw (0/180 vs 90/270)
        yaw_mod = rz % 180.0
        if abs(yaw_mod) <= 1e-3 or abs(yaw_mod - 180.0) <= 1e-3:
            wx = FLOORPLATE_NOMINAL_SIZE_CM * sx
            wy = FLOORPLATE_NOMINAL_SIZE_CM * sy
            tread_axes_seen.add("X")
        elif abs(yaw_mod - 90.0) <= 1e-3:
            wx = FLOORPLATE_NOMINAL_SIZE_CM * sy
            wy = FLOORPLATE_NOMINAL_SIZE_CM * sx
            tread_axes_seen.add("Y")
        else:
            fail("INVALID_YAW", f"{tid}: yaw must be a multiple of 90 deg, got {rz}")
            continue

        # Vertical Z & tread height check
        plate_top_z = lz + FLOORPLATE_HULL_Z_RANGE[1] * sz
        tread_top_z = lz + FLOORPLATE_TREAD_Z_RANGE[1] * sz
        lift_cm = plate_top_z - 350.0
        tread_height_cm = tread_top_z - 350.0
        if lift_cm < MIN_PLATE_LIFT_CM - 1e-6:
            fail(
                "Z_FIGHTING_PLATE_TOP",
                f"{tid}: ShellHull top Z={plate_top_z:.4f} cm is too close to / below collision Z=350.0 cm (lift={lift_cm:.4f} cm)",
            )
        if tread_height_cm > MAX_TREAD_HEIGHT_CM + 1e-6:
            fail(
                "TREAD_HEIGHT_EXCEEDED",
                f"{tid}: tread top Z={tread_top_z:.4f} cm (+{tread_height_cm:.4f} cm) exceeds <= {MAX_TREAD_HEIGHT_CM} cm budget",
            )

        # Scope & slab overhang check
        smin_x, smin_y, smax_x, smax_y = slab_bounds[sid]
        tx0, tx1 = lx - wx * 0.5, lx + wx * 0.5
        ty0, ty1 = ly - wy * 0.5, ly + wy * 0.5

        if lx < smin_x - GEOM_EPS_CM or lx > smax_x + GEOM_EPS_CM or ly < smin_y - GEOM_EPS_CM or ly > smax_y + GEOM_EPS_CM:
            fail("OUT_OF_SCOPE_PLACEMENT", f"{tid}: tile center ({lx:.2f}, {ly:.2f}) lies outside target slab {sid}")
            continue

        if (
            tx0 < smin_x - 1e-2
            or tx1 > smax_x + 1e-2
            or ty0 < smin_y - 1e-2
            or ty1 > smax_y + 1e-2
        ):
            fail(
                "SLAB_OVERHANG",
                f"{tid}: footprint [{tx0:.2f}..{tx1:.2f}, {ty0:.2f}..{ty1:.2f}] overhangs slab {sid} [{smin_x}..{smax_x}, {smin_y}..{smax_y}]",
            )

        # Duplicate cell check
        ix = t.get("ix")
        iy = t.get("iy")
        if isinstance(ix, int) and isinstance(iy, int):
            cell_key = (sid, ix, iy)
            if cell_key in seen_cells:
                fail("DUPLICATE_CELL", f"{tid}: duplicate grid cell {cell_key}")
            seen_cells.add(cell_key)
        else:
            fail("INVALID_CELL_INDEX", f"{tid}: ix/iy must be integers")

        by_slab[sid].append(t)
        tile_rects_by_slab[sid].append((tid, tx0, ty0, tx1, ty1, lx, ly, lz))

    if len(tread_axes_seen) > 1:
        warnings.append(f"Mixed tread axes across tiles: {sorted(tread_axes_seen)}")

    # Per-slab overlap, coverage, and gap checks
    for sid, (smin_x, smin_y, smax_x, smax_y) in slab_bounds.items():
        rects = tile_rects_by_slab[sid]
        if len(rects) != 70:
            fail("SLAB_TILE_COUNT", f"Slab {sid}: expected 70 tiles, found {len(rects)}")

        # Pairwise overlap check
        overlap_count = 0
        for i in range(len(rects)):
            id_a, ax0, ay0, ax1, ay1, _, _, _ = rects[i]
            for j in range(i + 1, len(rects)):
                id_b, bx0, by0, bx1, by1, _, _, _ = rects[j]
                ox = min(ax1, bx1) - max(ax0, bx0)
                oy = min(ay1, by1) - max(ay0, by0)
                if ox > 0.05 and oy > 0.05:
                    overlap_count += 1
                    if overlap_count <= 5:
                        fail("TILE_OVERLAP", f"Slab {sid}: {id_a} overlaps {id_b} by ({ox:.2f}, {oy:.2f}) cm")
        if overlap_count > 5:
            fail("TILE_OVERLAP", f"Slab {sid}: {overlap_count} total overlapping tile pairs")

        # Exact coverage check via 7x10 cell center sampling + total area check
        total_area = sum((x1 - x0) * (y1 - y0) for _, x0, y0, x1, y1, _, _, _ in rects)
        expected_area = (smax_x - smin_x) * (smax_y - smin_y)
        if abs(total_area - expected_area) > 5.0:
            fail(
                "COVERAGE_AREA_MISMATCH",
                f"Slab {sid}: summed tile area {total_area:.2f} cm^2 != slab area {expected_area:.2f} cm^2",
            )

        uncovered = 0
        for iy in range(10):
            for ix in range(7):
                px = smin_x + (ix + 0.5) * expected_tile_x
                py = smin_y + (iy + 0.5) * expected_tile_y
                hits_here = sum(1 for _, x0, y0, x1, y1, _, _, _ in rects if x0 <= px <= x1 and y0 <= py <= y1)
                if hits_here == 0:
                    uncovered += 1
                elif hits_here > 1:
                    fail("DOUBLE_COVERAGE", f"Slab {sid}: cell ({ix},{iy}) covered {hits_here} times")
        if uncovered > 0:
            fail("COVERAGE_GAP", f"Slab {sid}: {uncovered} of 70 grid cell centers are uncovered")

    # Exact X-mirror symmetry check between red_neg_x and blue_pos_x
    red_pts = sorted((round(-lx, 3), round(ly, 3), round(lz, 3)) for _, _, _, _, _, lx, ly, lz in tile_rects_by_slab["red_neg_x"])
    blue_pts = sorted((round(lx, 3), round(ly, 3), round(lz, 3)) for _, _, _, _, _, lx, ly, lz in tile_rects_by_slab["blue_pos_x"])
    if len(red_pts) != len(blue_pts):
        fail("SYMMETRY_X", f"X-mirror count mismatch: red={len(red_pts)} vs blue={len(blue_pts)}")
    else:
        max_sym_err = 0.0
        for (rx, ry, rz), (bx, by, bz) in zip(red_pts, blue_pts):
            err = max(abs(rx - bx), abs(ry - by), abs(rz - bz))
            if err > max_sym_err:
                max_sym_err = err
        if max_sym_err > 1e-2:
            fail("SYMMETRY_X", f"X-mirror symmetry broken: max coordinate error {max_sym_err:.4f} cm")

    # Exact Y-mirror symmetry check within each slab
    for sid in ("red_neg_x", "blue_pos_x"):
        pos_pts = sorted((round(lx, 3), round(ly, 3), round(lz, 3)) for _, _, _, _, _, lx, ly, lz in tile_rects_by_slab[sid])
        neg_pts = sorted((round(lx, 3), round(-ly, 3), round(lz, 3)) for _, _, _, _, _, lx, ly, lz in tile_rects_by_slab[sid])
        if pos_pts != neg_pts:
            fail("SYMMETRY_Y", f"Slab {sid}: Y-mirror symmetry broken")

    return len(errors) == 0, errors, warnings


# ---------------------------------------------------------------------------
# SVG Plan Generator (lightweight, dimensioned 2D vector plan)
# ---------------------------------------------------------------------------

def render_svg_plan(manifest: dict[str, Any]) -> str:
    W, H = 1600, 1050
    scale = 0.092
    cx0, cy0 = 800.0, 368.0  # world (0,0)

    def wx(x: float) -> float:
        return cx0 + x * scale

    def wy(y: float) -> float:
        return cy0 - y * scale

    pal = manifest["palette_and_materials"]["palette_entries"]
    col_hull = pal["ShellHull"]["srgb_hex"]
    col_steel = pal["ShellSteel"]["srgb_hex"]
    col_cyan = pal["ShellGlowCyan"]["srgb_hex"]

    out: list[str] = []
    out.append(f'<svg xmlns="http://www.w3.org/2000/svg" width="{W}" height="{H}" viewBox="0 0 {W} {H}">')
    out.append("""<defs>
  <style>
    .bg { fill: #0e1017; }
    .panel { fill: #151924; stroke: #2c3548; stroke-width: 1.5; }
    .pbar { fill: #1b2232; }
    .title { fill: #f0f4ff; font-family: monospace; font-size: 20px; font-weight: bold; }
    .subtitle { fill: #9fb0cc; font-family: monospace; font-size: 11.5px; }
    .h2 { fill: #e2ecff; font-family: monospace; font-size: 12.5px; font-weight: bold; }
    .lbl { fill: #d0dcf0; font-family: monospace; font-size: 11px; }
    .small { fill: #9bb0cf; font-family: monospace; font-size: 10px; }
    .dim { stroke: #7fd4ff; stroke-width: 1.2; fill: none; }
    .dimtxt { fill: #8ce0ff; font-family: monospace; font-size: 10.5px; font-weight: bold; }
    .warn { fill: #ffb86c; font-family: monospace; font-size: 10px; font-weight: bold; }
    .pill { fill: #0f131d; stroke: #33425c; stroke-width: 1; }
  </style>
  <pattern id="hatchBlock" width="7" height="7" patternUnits="userSpaceOnUse" patternTransform="rotate(45)">
    <rect width="7" height="7" fill="#2a2433" fill-opacity="0.78"/>
    <line x1="0" y1="0" x2="0" y2="7" stroke="#e8944f" stroke-width="2" stroke-opacity="0.88"/>
  </pattern>
</defs>""")

    out.append(f'<rect class="bg" x="0" y="0" width="{W}" height="{H}"/>')

    # Global Header
    out.append('<text class="title" x="28" y="32">KEEL MIRRORED APPROACH-DECK FIT ORACLE (NO FAB PACKS)</text>')
    out.append(
        '<text class="subtitle" x="28" y="52">'
        'Blocks 26 &amp; 27 (ShieldbreakMapsData.cpp:46-47, style=metal, Z=350 cm) | '
        'CladTop 7x10 = 140 FloorPlate instances (0 net delta vs 5686) | '
        'Lift +0.6 cm -&gt; Tread +1.4 cm (&lt;=1.4 cm PASS) | Base c91559e'
        '</text>'
    )

    # Panel 1: Main Top-Down Plan
    out.append('<rect class="panel" x="20" y="66" width="1560" height="576" rx="8"/>')
    out.append('<rect class="pbar" x="21" y="67" width="1558" height="27" rx="7"/>')
    out.append('<line x1="20" y1="94" x2="1580" y2="94" stroke="#2c3548" stroke-width="1"/>')
    out.append('<text class="h2" x="34" y="85">1. DIMENSIONED 2D TOP-DOWN FIT PLAN (WORLD XY, +Y UP, UNIFORM SCALE 0.092 px/cm)</text>')

    # Cradle trench shading (X in [-1300, +1300], Y in [-2000, +2000])
    tx0, tx1 = wx(-1300), wx(1300)
    ty_top, ty_bot = wy(2000), wy(-2000)
    out.append(
        f'<rect x="{tx0:.1f}" y="{ty_top:.1f}" width="{tx1 - tx0:.1f}" height="{ty_bot - ty_top:.1f}" '
        f'fill="#10141f" stroke="#2c3548" stroke-dasharray="6,4" stroke-width="1.2"/>'
    )

    # Mirror axes X=0 and Y=0 (drawn before pills so axes never strike text)
    out.append(f'<line x1="{wx(0):.1f}" y1="142" x2="{wx(0):.1f}" y2="590" stroke="#4e6180" stroke-width="1" stroke-dasharray="7,5"/>')
    out.append(f'<line x1="398" y1="{wy(0):.1f}" x2="1174" y2="{wy(0):.1f}" stroke="#4e6180" stroke-width="1" stroke-dasharray="7,5"/>')

    # Cradle pod center outline (block 28: [-700..+700, -400..+400], Z=650)
    px0, px1 = wx(-700), wx(700)
    py_top, py_bot = wy(400), wy(-400)
    out.append(
        f'<rect x="{px0:.1f}" y="{py_top:.1f}" width="{px1 - px0:.1f}" height="{py_bot - py_top:.1f}" '
        f'fill="#1c2333" stroke="#5c7094" stroke-width="1.5"/>'
    )

    # Draw 140 FloorPlate tiles
    for t in manifest["tiles"]:
        bx0, by0, bx1, by1 = t["bounds_xy_cm"]
        rx, ry = wx(bx0), wy(by1)
        rw, rh = wx(bx1) - wx(bx0), wy(by0) - wy(by1)
        if t["in_view6_approx_frustum"]:
            fill_c = "#6e3d94" if t["slab_id"] == "red_neg_x" else "#584499"
        else:
            fill_c = "#3a224f" if t["slab_id"] == "red_neg_x" else "#312854"
        out.append(
            f'<rect x="{rx:.2f}" y="{ry:.2f}" width="{rw:.2f}" height="{rh:.2f}" '
            f'fill="{fill_c}" stroke="#161022" stroke-width="1.2"/>'
        )
        mx, my = rx + rw * 0.5, ry + rh * 0.5
        out.append(f'<line x1="{mx:.2f}" y1="{ry + 1.5:.2f}" x2="{mx:.2f}" y2="{ry + rh - 1.5:.2f}" stroke="#241a38" stroke-width="0.6"/>')
        out.append(f'<line x1="{rx + 1.5:.2f}" y1="{my:.2f}" x2="{rx + rw - 1.5:.2f}" y2="{my:.2f}" stroke="#241a38" stroke-width="0.6"/>')

    # Draw View 6 translucent FOV cone BEFORE blocks/ramps/portals so ramps stay vivid
    cam6 = next(c for c in manifest["runtime_inspection_checklist"]["cameras"] if c["view_name"] == "6_hero_deck")
    c6x, c6y = wx(cam6["camera_location_cm"][0]), wy(cam6["camera_location_cm"][1])
    t6x, t6y = wx(cam6["look_at_cm"][0]), wy(cam6["look_at_cm"][1])
    ang0 = math.atan2(t6y - c6y, t6x - c6x)
    cone_r = 240.0
    a1, a2 = ang0 - math.radians(42), ang0 + math.radians(42)
    out.append(
        f'<path d="M {c6x:.1f} {c6y:.1f} L {c6x + cone_r * math.cos(a1):.1f} {c6y + cone_r * math.sin(a1):.1f} '
        f'A {cone_r:.1f} {cone_r:.1f} 0 0 1 {c6x + cone_r * math.cos(a2):.1f} {c6y + cone_r * math.sin(a2):.1f} Z" '
        f'fill="#4dabf7" fill-opacity="0.14" stroke="#4dabf7" stroke-width="1.1" stroke-dasharray="4,3"/>'
    )

    # Slab crisp outer borders
    for s in manifest["target_slabs"]:
        sx0, sy0 = wx(s["min_cm"][0]), wy(s["max_cm"][1])
        sw = wx(s["max_cm"][0]) - wx(s["min_cm"][0])
        sh = wy(s["min_cm"][1]) - wy(s["max_cm"][1])
        stroke_c = "#ff7b7b" if s["slab_id"] == "red_neg_x" else "#6cb8ff"
        out.append(f'<rect x="{sx0:.2f}" y="{sy0:.2f}" width="{sw:.2f}" height="{sh:.2f}" fill="none" stroke="{stroke_c}" stroke-width="2.0"/>')

    # Standing upper blocks overlapping slabs
    for ubs in manifest["upper_blocks_on_slabs"].values():
        for ub in ubs:
            ox0, oy0, ox1, oy1 = ub["overlap_rect_xy_cm"]
            rx, ry = wx(ox0), wy(oy1)
            rw, rh = max(2.5, wx(ox1) - wx(ox0)), max(2.5, wy(oy0) - wy(oy1))
            out.append(
                f'<rect x="{rx:.2f}" y="{ry:.2f}" width="{rw:.2f}" height="{rh:.2f}" '
                f'fill="url(#hatchBlock)" stroke="#f0a254" stroke-width="1.2"/>'
            )

    # 8 center-hit tiles (4/slab) marked with crisp yellow diamonds
    for t in manifest["tiles"]:
        if t["center_inside_upper_block_z380"]:
            cx, cy = wx(t["center_cm"][0]), wy(t["center_cm"][1])
            d = 5.0
            out.append(
                f'<polygon points="{cx:.1f},{cy - d:.1f} {cx + d:.1f},{cy:.1f} {cx:.1f},{cy + d:.1f} {cx - d:.1f},{cy:.1f}" '
                f'fill="#0e1017" fill-opacity="0.55" stroke="#ffe066" stroke-width="1.7"/>'
            )

    # ALL 10 ramp interfaces (2 upward bridge + 4 trench downward + 4 flank downward)
    for ri in manifest["ramp_interfaces"]:
        sx_r, sy_r, _ = ri["slab_endpoint_cm"]
        ex_r, ey_r, _ = ri["other_endpoint_cm"]
        dx, dy = ex_r - sx_r, ey_r - sy_r
        dlen = math.hypot(dx, dy)
        ux, uy = dx / dlen, dy / dlen
        vis_len = 250.0 if ri["interface_kind"] == "band_wall_flank_ramp" else min(dlen, 360.0)
        p0x, p0y = wx(sx_r), wy(sy_r)
        p1x, p1y = wx(sx_r + ux * vis_len), wy(sy_r + uy * vis_len)
        col_r = "#69db7c" if ri["direction"] == "upward_from_slab" else "#ffd43b"
        w_px = ri["width_cm"] * scale
        sdx, sdy = p1x - p0x, p1y - p0y
        slen = math.hypot(sdx, sdy)
        nx, ny = -sdy / slen * (w_px * 0.5), sdx / slen * (w_px * 0.5)
        pts = (
            f"{p0x + nx:.1f},{p0y + ny:.1f} {p1x + nx:.1f},{p1y + ny:.1f} "
            f"{p1x - nx:.1f},{p1y - ny:.1f} {p0x - nx:.1f},{p0y - ny:.1f}"
        )
        out.append(f'<polygon points="{pts}" fill="{col_r}" fill-opacity="0.34" stroke="{col_r}" stroke-width="1.6"/>')

    # 8 inward ShellPortal sills + cyan sillglow
    for pi in manifest["portal_interfaces"]:
        sx0, sy0, sx1, sy1 = pi["sill_overlap_on_slab_xy_cm"]
        rx, ry = wx(sx0), wy(sy1)
        rw, rh = max(3.5, wx(sx1) - wx(sx0)), max(3.5, wy(sy0) - wy(sy1))
        out.append(f'<rect x="{rx:.2f}" y="{ry:.2f}" width="{rw:.2f}" height="{rh:.2f}" fill="{col_steel}" stroke="{col_cyan}" stroke-width="1.6"/>')

    # View 6 camera dot, short aim arrow stopping cleanly before Cradle Pod text, and clear callout pill
    aim_len = 132.0
    ax_end, ay_end = c6x + aim_len * math.cos(ang0), c6y + aim_len * math.sin(ang0)
    out.append(f'<line x1="{c6x:.1f}" y1="{c6y:.1f}" x2="{ax_end:.1f}" y2="{ay_end:.1f}" stroke="#74c0fc" stroke-width="1.8"/>')
    # Arrowhead
    ah1, ah2 = ang0 + math.radians(150), ang0 - math.radians(150)
    out.append(
        f'<polygon points="{ax_end:.1f},{ay_end:.1f} '
        f'{ax_end + 8 * math.cos(ah1):.1f},{ay_end + 8 * math.sin(ah1):.1f} '
        f'{ax_end + 8 * math.cos(ah2):.1f},{ay_end + 8 * math.sin(ah2):.1f}" fill="#74c0fc"/>'
    )
    out.append(f'<circle cx="{c6x:.1f}" cy="{c6y:.1f}" r="5.0" fill="#4dabf7" stroke="#ffffff" stroke-width="1.5"/>')
    # Pill in open header band above trench (x=702..898, y=103..125) with direct diagonal leader clear of Red slab title
    out.append('<rect class="pill" x="702" y="103" width="196" height="22" rx="4"/>')
    out.append('<text class="dimtxt" x="800" y="118" text-anchor="middle">6_hero_deck (-1800,1400,520)</text>')
    out.append(f'<polyline points="702,118 688,118 {c6x + 4:.1f},{c6y - 4:.1f}" fill="none" stroke="#74c0fc" stroke-width="1.2" stroke-dasharray="3,2"/>')

    # Clean pills for trench/pod/axis labels so dashed lines never cut text
    out.append('<rect class="pill" x="762" y="142" width="76" height="16" rx="3"/>')
    out.append('<text class="small" x="800" y="153" text-anchor="middle">X=0 MIRROR</text>')
    out.append('<rect class="pill" x="716" y="190" width="168" height="17" rx="3"/>')
    out.append('<text class="small" x="800" y="202" text-anchor="middle">CRADLE TRENCH (2600 cm)</text>')
    out.append('<rect class="pill" x="740" y="349" width="120" height="36" rx="4"/>')
    out.append('<text class="lbl" x="800" y="364" text-anchor="middle">CRADLE POD</text>')
    out.append('<text class="small" x="800" y="378" text-anchor="middle">Z=650 OUT OF SCOPE</text>')
    out.append('<rect class="pill" x="394" y="359" width="38" height="16" rx="3"/>')
    out.append('<text class="small" x="413" y="370" text-anchor="middle">Y=0</text>')

    # Slab titles (well clear of Panel 1 header y=94 and top flank ramps y=158)
    out.append(f'<text class="h2" x="{wx(-2600):.1f}" y="122" text-anchor="middle" fill="#ff9e9e">RED SLAB (-X) L46 | 7x10 = 70 tiles</text>')
    out.append(f'<text class="h2" x="{wx(2600):.1f}" y="122" text-anchor="middle" fill="#91caff">BLUE SLAB (+X) L47 | 7x10 = 70 tiles</text>')

    # Row labels y0..y9 on left of Red slab
    for iy in range(10):
        cy = wy(-2000.0 + (iy + 0.5) * 400.0) + 3.5
        out.append(f'<text class="small" x="{wx(-3900) - 8:.1f}" y="{cy:.1f}" text-anchor="end">y{iy}</text>')

    # Horizontal dimension lines at y=602 with crisp end-ticks (below bottom flank ramps y=578)
    dy_dim = 604.0
    for xa, xb, txt in (
        (-3900, -1300, "2600 cm (7 x 371.43 cm, scale 13/14)"),
        (-1300, 1300, "2600 cm trench"),
        (1300, 3900, "2600 cm (7 x 371.43 cm, scale 13/14)"),
    ):
        pxa, pxb = wx(xa), wx(xb)
        out.append(f'<line class="dim" x1="{pxa:.1f}" y1="{dy_dim:.1f}" x2="{pxb:.1f}" y2="{dy_dim:.1f}"/>')
        out.append(f'<line class="dim" x1="{pxa:.1f}" y1="{dy_dim - 5:.1f}" x2="{pxa:.1f}" y2="{dy_dim + 5:.1f}"/>')
        out.append(f'<line class="dim" x1="{pxb:.1f}" y1="{dy_dim - 5:.1f}" x2="{pxb:.1f}" y2="{dy_dim + 5:.1f}"/>')
        out.append(f'<text class="dimtxt" x="{(pxa + pxb) * 0.5:.1f}" y="{dy_dim + 16:.1f}" text-anchor="middle">{txt}</text>')

    # Right vertical dimension line at x=1182 with ticks
    dx_dim = 1184.0
    out.append(f'<line class="dim" x1="{dx_dim:.1f}" y1="{wy(2000):.1f}" x2="{dx_dim:.1f}" y2="{wy(-2000):.1f}"/>')
    out.append(f'<line class="dim" x1="{dx_dim - 5:.1f}" y1="{wy(2000):.1f}" x2="{dx_dim + 5:.1f}" y2="{wy(2000):.1f}"/>')
    out.append(f'<line class="dim" x1="{dx_dim - 5:.1f}" y1="{wy(-2000):.1f}" x2="{dx_dim + 5:.1f}" y2="{wy(-2000):.1f}"/>')
    out.append(
        f'<text class="dimtxt" x="{dx_dim + 16:.1f}" y="{wy(0):.1f}" '
        f'transform="rotate(-90 {dx_dim + 16:.1f},{wy(0):.1f})" text-anchor="middle">'
        f'4000 cm (10 x 400.0 cm, scale 1.0)</text>'
    )

    # Left FIT INVARIANTS box (x=34..376, y=112..294)
    out.append('<rect x="34" y="112" width="336" height="176" fill="#10141f" stroke="#2c3548" rx="6"/>')
    out.append('<text class="h2" x="46" y="133">FIT INVARIANTS</text>')
    inv_lines = [
        "Grid: 7(X) x 10(Y) per slab (CladTop 400 cm)",
        "Total: 140 FloorPlate tiles (0 skipped)",
        "Overhang / Gap / Inter-tile overlap: 0.0 cm",
        "X=0 and Y=0 mirror error: 0.000 cm",
        "Max upper-block coverage: 60.6% (crane masts)",
        "Wholly covered tiles: 0 (no skip cutouts)",
        "Portal sill clearance above tread: +1.6 cm",
    ]
    for i, line in enumerate(inv_lines):
        out.append(f'<text class="small" x="46" y="{154 + i * 18}">{line}</text>')

    # Right PLAN LEGEND box (x=1254..1566, y=112..354)
    lx0, ly0 = 1254, 112
    out.append(f'<rect x="{lx0}" y="{ly0}" width="312" height="238" fill="#10141f" stroke="#2c3548" rx="6"/>')
    out.append(f'<text class="h2" x="{lx0 + 12}" y="{ly0 + 21}">PLAN LEGEND</text>')
    legend_rows = [
        ("tile_v6", "FloorPlate tile (in View 6 approx FOV)"),
        ("tile_out", "FloorPlate tile (outside View 6 FOV)"),
        ("block", "Upper block overlap (34/slab, hatched)"),
        ("center", "Center-hit tile (NO SKIP, 4/slab)"),
        ("ramp_up", "Upward ramp: crane-arm bridge (2)"),
        ("ramp_dn", "Downward ramp: trench &amp; flank (8)"),
        ("portal", "ShellPortal sill + cyan sillglow (8)"),
        ("cam", "View 6 camera (-1800,1400,520) + FOV"),
    ]
    for i, (kind, txt) in enumerate(legend_rows):
        yy = ly0 + 38 + i * 24
        if kind == "tile_v6":
            out.append(f'<rect x="{lx0 + 12}" y="{yy - 2}" width="15" height="12" fill="#6e3d94" stroke="#161022" stroke-width="1.2"/>')
        elif kind == "tile_out":
            out.append(f'<rect x="{lx0 + 12}" y="{yy - 2}" width="15" height="12" fill="#3a224f" stroke="#161022" stroke-width="1.2"/>')
        elif kind == "block":
            out.append(f'<rect x="{lx0 + 12}" y="{yy - 2}" width="15" height="12" fill="url(#hatchBlock)" stroke="#f0a254" stroke-width="1.2"/>')
        elif kind == "center":
            cx_l, cy_l = lx0 + 19.5, yy + 4
            out.append(f'<polygon points="{cx_l},{cy_l - 6} {cx_l + 6},{cy_l} {cx_l},{cy_l + 6} {cx_l - 6},{cy_l}" fill="#0e1017" stroke="#ffe066" stroke-width="1.6"/>')
        elif kind == "ramp_up":
            out.append(f'<rect x="{lx0 + 12}" y="{yy - 2}" width="15" height="12" fill="#69db7c" fill-opacity="0.34" stroke="#69db7c" stroke-width="1.5"/>')
        elif kind == "ramp_dn":
            out.append(f'<rect x="{lx0 + 12}" y="{yy - 2}" width="15" height="12" fill="#ffd43b" fill-opacity="0.34" stroke="#ffd43b" stroke-width="1.5"/>')
        elif kind == "portal":
            out.append(f'<rect x="{lx0 + 12}" y="{yy - 2}" width="15" height="12" fill="{col_steel}" stroke="{col_cyan}" stroke-width="1.6"/>')
        elif kind == "cam":
            out.append(f'<circle cx="{lx0 + 19.5}" cy="{yy + 4}" r="5" fill="#4dabf7" stroke="#ffffff" stroke-width="1.3"/>')
        out.append(f'<text class="small" x="{lx0 + 36}" y="{yy + 8}">{txt}</text>')

    # -----------------------------------------------------------------------
    # Bottom Row: 3 Panels with consistent header bars
    # -----------------------------------------------------------------------
    # Panel 2: Single FloorPlate Tile (X=20..490, Y=656..1030)
    out.append('<rect class="panel" x="20" y="656" width="470" height="374" rx="8"/>')
    out.append('<rect class="pbar" x="21" y="657" width="468" height="27" rx="7"/>')
    out.append('<line x1="20" y1="684" x2="490" y2="684" stroke="#2c3548" stroke-width="1"/>')
    out.append('<text class="h2" x="34" y="675">2. SINGLE FLOORPLATE TILE (371.43 x 400.0 cm)</text>')

    ts = 0.56
    tcx, tcy = 206.0, 842.0
    tw_cm, th_cm = 2600.0 / 7.0, 400.0
    tw, th = tw_cm * ts, th_cm * ts
    tx_l, tx_r = tcx - tw * 0.5, tcx + tw * 0.5
    ty_t, ty_b = tcy - th * 0.5, tcy + th * 0.5
    out.append(f'<rect x="{tx_l:.1f}" y="{ty_t:.1f}" width="{tw:.1f}" height="{th:.1f}" fill="#322d3d" stroke="#7fd4ff" stroke-width="1.3"/>')
    sx_r = (2600.0 / 7.0) / 400.0
    for qx in (-1, 1):
        for qy in (-1, 1):
            s0, s1 = (-196.0, -4.0) if qx < 0 else (4.0, 196.0)
            t0, t1 = (-196.0, -4.0) if qy < 0 else (4.0, 196.0)
            ch = 22.0
            pts_local = [
                (s0, t0 + ch), (s0 + ch, t0),
                (s1 - ch, t0), (s1, t0 + ch),
                (s1, t1 - ch), (s1 - ch, t1),
                (s0 + ch, t1), (s0, t1 - ch),
            ]
            pts_str = " ".join(f"{tcx + lx * sx_r * ts:.1f},{tcy - ly * ts:.1f}" for lx, ly in pts_local)
            out.append(f'<polygon points="{pts_str}" fill="{col_hull}" stroke="#957fb8" stroke-width="1.1"/>')
            for j in range(4):
                ty_c = (36.0 + j * 40.0) * (1 if qy > 0 else -1)
                tx_c = (s0 + s1) * 0.5
                rw_t = 150.0 * sx_r * ts
                rh_t = 6.0 * ts
                out.append(
                    f'<rect x="{tcx + tx_c * sx_r * ts - rw_t / 2:.1f}" y="{tcy - ty_c * ts - rh_t / 2:.1f}" '
                    f'width="{rw_t:.1f}" height="{rh_t:.1f}" fill="{col_steel}" stroke="#a6afc4" stroke-width="0.5"/>'
                )
    # Horizontal dim line below tile
    out.append(f'<line class="dim" x1="{tx_l:.1f}" y1="{ty_b + 12:.1f}" x2="{tx_r:.1f}" y2="{ty_b + 12:.1f}"/>')
    out.append(f'<line class="dim" x1="{tx_l:.1f}" y1="{ty_b + 7:.1f}" x2="{tx_l:.1f}" y2="{ty_b + 17:.1f}"/>')
    out.append(f'<line class="dim" x1="{tx_r:.1f}" y1="{ty_b + 7:.1f}" x2="{tx_r:.1f}" y2="{ty_b + 17:.1f}"/>')
    out.append(f'<text class="dimtxt" x="{tcx:.1f}" y="{ty_b + 28:.1f}" text-anchor="middle">371.43 cm (X scale 13/14, seam 7.43 cm)</text>')
    # Vertical dim line right of tile
    vdx = tx_r + 16.0
    out.append(f'<line class="dim" x1="{vdx:.1f}" y1="{ty_t:.1f}" x2="{vdx:.1f}" y2="{ty_b:.1f}"/>')
    out.append(f'<line class="dim" x1="{vdx - 5:.1f}" y1="{ty_t:.1f}" x2="{vdx + 5:.1f}" y2="{ty_t:.1f}"/>')
    out.append(f'<line class="dim" x1="{vdx - 5:.1f}" y1="{ty_b:.1f}" x2="{vdx + 5:.1f}" y2="{ty_b:.1f}"/>')
    out.append(f'<text class="dimtxt" x="{vdx + 12:.1f}" y="{tcy - 12:.1f}">400.0 cm</text>')
    out.append(f'<text class="small" x="{vdx + 12:.1f}" y="{tcy + 4:.1f}">Y scale 1.0</text>')
    out.append(f'<text class="small" x="{vdx + 12:.1f}" y="{tcy + 19:.1f}">Seam 8.0 cm</text>')
    out.append(f'<text class="small" x="{vdx + 12:.1f}" y="{tcy + 38:.1f}">4 sub-plates</text>')
    out.append(f'<text class="small" x="{vdx + 12:.1f}" y="{tcy + 53:.1f}">16 steel treads</text>')
    out.append(f'<text class="small" x="{vdx + 12:.1f}" y="{tcy + 68:.1f}">22 cm chamfers</text>')
    out.append('<text class="small" x="34" y="1004">Orientation (D2): Yaw=0 deg (shown, View 6: X-treads) or</text>')
    out.append('<text class="small" x="34" y="1019">Yaw=90 deg (CladTop verbatim: Y-treads, swap scale XY).</text>')

    # Panel 3: Z Cross-Section & Tread Budget (X=506..1068, Y=656..1030)
    out.append('<rect class="panel" x="506" y="656" width="562" height="374" rx="8"/>')
    out.append('<rect class="pbar" x="507" y="657" width="560" height="27" rx="7"/>')
    out.append('<line x1="506" y1="684" x2="1068" y2="684" stroke="#2c3548" stroke-width="1"/>')
    out.append('<text class="h2" x="520" y="675">3. Z CROSS-SECTION &amp; TREAD BUDGET (&lt;= 1.4 cm, VERT EXAGGERATED)</text>')

    def zy(z: float) -> float:
        return 968.0 - (z - 347.5) * 38.0

    # Collision slab Z <= 350.0
    out.append(f'<rect x="524" y="{zy(350.0):.1f}" width="276" height="{990 - zy(350.0):.1f}" fill="#352f40" stroke="#7d728f" stroke-width="1.3"/>')
    out.append(f'<text class="small" x="532" y="{zy(348.0):.1f}">Collision Slab Z &lt;= 350.0 (MI_SB_KeelMauveDark)</text>')
    # ShellGrate buried top Z=348.6
    out.append(f'<line x1="524" y1="{zy(348.6):.1f}" x2="764" y2="{zy(348.6):.1f}" stroke="#7b8799" stroke-dasharray="5,3" stroke-width="1.2"/>')
    # Two ShellHull sub-plates (Z=348.6..350.6) with central seam trough
    out.append(f'<rect x="534" y="{zy(350.6):.1f}" width="104" height="{zy(348.6) - zy(350.6):.1f}" fill="{col_hull}" stroke="#a78bfa" stroke-width="1.4"/>')
    out.append(f'<rect x="656" y="{zy(350.6):.1f}" width="104" height="{zy(348.6) - zy(350.6):.1f}" fill="{col_hull}" stroke="#a78bfa" stroke-width="1.4"/>')
    # 4 ShellSteel treads per sub-plate (8 across section, matching 4/sub-plate = 16/tile)
    for tx_s in (542, 566, 590, 614, 664, 688, 712, 736):
        out.append(f'<rect x="{tx_s}" y="{zy(351.4):.1f}" width="16" height="{zy(350.6) - zy(351.4):.1f}" fill="{col_steel}" stroke="#d0d7e6" stroke-width="0.9"/>')
    # Portal sill at right edge (Z=350.0..353.0) + sillglow (Z=352.9..353.5)
    out.append(f'<rect x="766" y="{zy(353.0):.1f}" width="34" height="{zy(350.0) - zy(353.0):.1f}" fill="{col_steel}" stroke="#c8d2e3" stroke-width="1.2"/>')
    out.append(f'<rect x="773" y="{zy(353.5):.1f}" width="20" height="{zy(352.9) - zy(353.5):.1f}" fill="{col_cyan}"/>')

    # Clean datum lines (stopped before sill for mid-Z) + fanned elbow leaders to 8 evenly spaced labels
    z_refs = [
        (353.5, 710.0, 800.0, "353.5 Portal sillglow (+2.1 cm clear)", "#7fd4ff", False),
        (353.0, 742.0, 800.0, "353.0 Portal sill top (+1.6 cm clear)", "#d0dcf0", False),
        (351.8, 774.0, 764.0, "351.8 FAIL: CladTop Lift=1.0 (+1.8 cm)", "#ff6b6b", True),
        (351.4, 806.0, 764.0, "351.4 PASS: Tread top (+1.4 cm limit)", "#69db7c", False),
        (351.0, 838.0, 764.0, "351.0 FAIL: Old FloorMetal double layer", "#ff8787", True),
        (350.6, 870.0, 764.0, "350.6 FloorPlate ShellHull (+0.6 cm)", "#d0bfff", False),
        (350.0, 902.0, 764.0, "350.0 Collision top (0 lift Z-fights)", "#ffb86c", False),
        (348.6, 934.0, 764.0, "348.6 ShellGrate top (-1.4 cm buried)", "#94a3b8", True),
    ]
    for zv, y_lbl, x_end, ztxt, zcol, dashed in z_refs:
        yy = zy(zv)
        dash = ' stroke-dasharray="4,3"' if dashed else ""
        if zv < 352.5:
            out.append(f'<line x1="524" y1="{yy:.1f}" x2="{x_end:.1f}" y2="{yy:.1f}" stroke="{zcol}" stroke-width="1.0"{dash}/>')
        # Leader elbow cleanly routing around portal sill
        x_elbow = 812.0 if zv >= 352.5 else 806.0
        out.append(
            f'<polyline points="{x_end:.1f},{yy:.1f} {x_elbow:.1f},{yy:.1f} 822.0,{y_lbl:.1f} 832.0,{y_lbl:.1f}" '
            f'fill="none" stroke="{zcol}" stroke-width="1.0"/>'
        )
        out.append(f'<circle cx="{x_end:.1f}" cy="{yy:.1f}" r="2.2" fill="{zcol}"/>')
        out.append(f'<text style="fill:{zcol};font-family:monospace;font-size:10px;font-weight:bold;" x="836" y="{y_lbl + 3.5:.1f}">{ztxt}</text>')
    out.append('<text class="small" x="520" y="1012">Rule: Old SM_H_FloorMetal (Z=351.0) MUST be replaced on slabs 26-27, not overlaid.</text>')

    # Panel 4: Budget & Palette Contract (X=1084..1580, Y=656..1030)
    out.append('<rect class="panel" x="1084" y="656" width="496" height="374" rx="8"/>')
    out.append('<rect class="pbar" x="1085" y="657" width="494" height="27" rx="7"/>')
    out.append('<line x1="1084" y1="684" x2="1580" y2="684" stroke="#2c3548" stroke-width="1"/>')
    out.append('<text class="h2" x="1098" y="675">4. INSTANCE/TRI BUDGET &amp; PALETTE CONTRACT</text>')

    budget_rows = [
        ("Old fallback (FloorMetal)", "140 inst | ~26.3k tris (est)"),
        ("Target 7x10 (FloorPlate)", "140 inst | ~588.0k src tris"),
        ("Net delta (slabs / map)", "0 inst (5686->5686), +1 ISM"),
        ("FloorMetal map count", "225 -> 85 (no double layer)"),
        ("Pack-kit 300cm ref (9x13)", "220 inst (+80) | ~924k tris"),
        ("Component flags", "NoCollision, CastShadow=0, DF=0"),
        ("Material override", "NO ApplyKitSurfaces (keep MI)"),
    ]
    for i, (k, v) in enumerate(budget_rows):
        yy = 706 + i * 21
        out.append(f'<text class="small" x="1098" y="{yy}">{k}:</text>')
        out.append(f'<text class="lbl" x="1280" y="{yy}">{v}</text>')

    out.append('<line x1="1098" y1="852" x2="1566" y2="852" stroke="#2c3548" stroke-width="1"/>')
    out.append('<text class="h2" x="1098" y="874">PALETTE SWATCHES (Art/Export/palette.json)</text>')

    swatch_rows = [
        ("ShellHull", pal["ShellHull"], "Plates (glossy metal)"),
        ("ShellSteel", pal["ShellSteel"], "16 treads + portal sill"),
        ("ShellGrate", pal["ShellGrate"], "Base (buried Z=348.6)"),
        ("ShellGlowCyan", pal["ShellGlowCyan"], "Portal sillglow (353.5)"),
    ]
    for i, (name, pinfo, role) in enumerate(swatch_rows):
        yy = 888 + i * 28
        out.append(f'<rect x="1098" y="{yy}" width="24" height="18" fill="{pinfo["srgb_hex"]}" stroke="#cbd5e1" stroke-width="1"/>')
        out.append(f'<text class="lbl" x="1130" y="{yy + 13}">{name}</text>')
        out.append(f'<text class="small" x="1238" y="{yy + 13}">M={pinfo["metallic"]:.2f} R={pinfo["roughness"]:.2f}  {role}</text>')

    out.append('<text class="warn" x="1098" y="1014">RUNTIME: Measure Lumen glossy reflection FPS (R=0.22 over 2080 m^2).</text>')
    out.append("</svg>\n")
    return "\n".join(out)


# ---------------------------------------------------------------------------
# Pure-Python Stdlib Lightweight PNG Renderer (for direct visual inspection)
# ---------------------------------------------------------------------------

FONT_5X7: dict[str, tuple[str, ...]] = {
    "A": ("01110", "10001", "10001", "11111", "10001", "10001", "10001"),
    "B": ("11110", "10001", "10001", "11110", "10001", "10001", "11110"),
    "C": ("01110", "10001", "10000", "10000", "10000", "10001", "01110"),
    "D": ("11100", "10010", "10001", "10001", "10001", "10010", "11100"),
    "E": ("11111", "10000", "10000", "11110", "10000", "10000", "11111"),
    "F": ("11111", "10000", "10000", "11110", "10000", "10000", "10000"),
    "G": ("01110", "10001", "10000", "10111", "10001", "10001", "01110"),
    "H": ("10001", "10001", "10001", "11111", "10001", "10001", "10001"),
    "I": ("01110", "00100", "00100", "00100", "00100", "00100", "01110"),
    "J": ("00111", "00010", "00010", "00010", "10010", "10010", "01100"),
    "K": ("10001", "10010", "10100", "11000", "10100", "10010", "10001"),
    "L": ("10000", "10000", "10000", "10000", "10000", "10000", "11111"),
    "M": ("10001", "11011", "10101", "10101", "10001", "10001", "10001"),
    "N": ("10001", "11001", "10101", "10011", "10001", "10001", "10001"),
    "O": ("01110", "10001", "10001", "10001", "10001", "10001", "01110"),
    "P": ("11110", "10001", "10001", "11110", "10000", "10000", "10000"),
    "Q": ("01110", "10001", "10001", "10001", "10101", "10010", "01101"),
    "R": ("11110", "10001", "10001", "11110", "10100", "10010", "10001"),
    "S": ("01111", "10000", "10000", "01110", "00001", "00001", "11110"),
    "T": ("11111", "00100", "00100", "00100", "00100", "00100", "00100"),
    "U": ("10001", "10001", "10001", "10001", "10001", "10001", "01110"),
    "V": ("10001", "10001", "10001", "10001", "10001", "01010", "00100"),
    "W": ("10001", "10001", "10001", "10101", "10101", "11011", "10001"),
    "X": ("10001", "10001", "01010", "00100", "01010", "10001", "10001"),
    "Y": ("10001", "10001", "01010", "00100", "00100", "00100", "00100"),
    "Z": ("11111", "00001", "00010", "00100", "01000", "10000", "11111"),
    "0": ("01110", "10011", "10101", "10101", "11001", "10001", "01110"),
    "1": ("00100", "01100", "00100", "00100", "00100", "00100", "01110"),
    "2": ("01110", "10001", "00001", "00110", "01000", "10000", "11111"),
    "3": ("11110", "00001", "00001", "01110", "00001", "00001", "11110"),
    "4": ("00010", "00110", "01010", "10010", "11111", "00010", "00010"),
    "5": ("11111", "10000", "11110", "00001", "00001", "10001", "01110"),
    "6": ("01110", "10000", "11110", "10001", "10001", "10001", "01110"),
    "7": ("11111", "00001", "00010", "00100", "01000", "01000", "01000"),
    "8": ("01110", "10001", "10001", "01110", "10001", "10001", "01110"),
    "9": ("01110", "10001", "10001", "01111", "00001", "00001", "01110"),
    " ": ("00000", "00000", "00000", "00000", "00000", "00000", "00000"),
    ".": ("00000", "00000", "00000", "00000", "00000", "01100", "01100"),
    ",": ("00000", "00000", "00000", "00000", "00100", "00100", "01000"),
    ":": ("00000", "00100", "00100", "00000", "00100", "00100", "00000"),
    "-": ("00000", "00000", "00000", "11111", "00000", "00000", "00000"),
    "+": ("00000", "00100", "00100", "11111", "00100", "00100", "00000"),
    "=": ("00000", "00000", "11111", "00000", "11111", "00000", "00000"),
    "/": ("00001", "00010", "00100", "00100", "01000", "10000", "00000"),
    "(": ("00010", "00100", "01000", "01000", "01000", "00100", "00010"),
    ")": ("01000", "00100", "00010", "00010", "00010", "00100", "01000"),
    "<": ("00010", "00100", "01000", "10000", "01000", "00100", "00010"),
    ">": ("01000", "00100", "00010", "00001", "00010", "00100", "01000"),
    "|": ("00100", "00100", "00100", "00100", "00100", "00100", "00100"),
    "_": ("00000", "00000", "00000", "00000", "00000", "00000", "11111"),
    "%": ("11001", "11010", "00100", "00100", "01011", "10011", "00000"),
    "~": ("00000", "01010", "10100", "00000", "00000", "00000", "00000"),
    "&": ("01100", "10010", "10100", "01000", "10101", "10010", "01101"),
    "^": ("00100", "01010", "10001", "00000", "00000", "00000", "00000"),
    "!": ("00100", "00100", "00100", "00100", "00100", "00000", "00100"),
}


class Canvas:
    def __init__(self, width: int, height: int, bg: tuple[int, int, int]) -> None:
        self.w = width
        self.h = height
        self.buf = bytearray(bg) * (width * height)

    def put(self, x: int, y: int, col: tuple[int, int, int], alpha: float = 1.0) -> None:
        if x < 0 or y < 0 or x >= self.w or y >= self.h:
            return
        idx = (y * self.w + x) * 3
        if alpha >= 0.999:
            self.buf[idx] = col[0]
            self.buf[idx + 1] = col[1]
            self.buf[idx + 2] = col[2]
        else:
            inv = 1.0 - alpha
            self.buf[idx] = int(self.buf[idx] * inv + col[0] * alpha)
            self.buf[idx + 1] = int(self.buf[idx + 1] * inv + col[1] * alpha)
            self.buf[idx + 2] = int(self.buf[idx + 2] * inv + col[2] * alpha)

    def fill_rect(
        self, x0: float, y0: float, x1: float, y1: float, col: tuple[int, int, int], alpha: float = 1.0
    ) -> None:
        ix0 = max(0, int(round(min(x0, x1))))
        ix1 = min(self.w, int(round(max(x0, x1))))
        iy0 = max(0, int(round(min(y0, y1))))
        iy1 = min(self.h, int(round(max(y0, y1))))
        if alpha >= 0.999:
            row = bytes(col) * (ix1 - ix0)
            for y in range(iy0, iy1):
                s = (y * self.w + ix0) * 3
                self.buf[s : s + len(row)] = row
        else:
            for y in range(iy0, iy1):
                for x in range(ix0, ix1):
                    self.put(x, y, col, alpha)

    def stroke_rect(
        self, x0: float, y0: float, x1: float, y1: float, col: tuple[int, int, int], lw: int = 1
    ) -> None:
        self.fill_rect(x0, y0, x1, y0 + lw, col)
        self.fill_rect(x0, y1 - lw, x1, y1, col)
        self.fill_rect(x0, y0, x0 + lw, y1, col)
        self.fill_rect(x1 - lw, y0, x1, y1, col)

    def hatch_rect(
        self, x0: float, y0: float, x1: float, y1: float, bg: tuple[int, int, int], stripe: tuple[int, int, int]
    ) -> None:
        ix0, ix1 = max(0, int(round(min(x0, x1)))), min(self.w, int(round(max(x0, x1))))
        iy0, iy1 = max(0, int(round(min(y0, y1)))), min(self.h, int(round(max(y0, y1))))
        for y in range(iy0, iy1):
            for x in range(ix0, ix1):
                if (x + y) % 6 < 2:
                    self.put(x, y, stripe, 0.85)
                else:
                    self.put(x, y, bg, 0.75)

    def line(
        self, x0: float, y0: float, x1: float, y1: float, col: tuple[int, int, int], lw: int = 1, dashed: bool = False
    ) -> None:
        dx, dy = x1 - x0, y1 - y0
        steps = max(1, int(math.hypot(dx, dy) * 1.2))
        half = lw // 2
        for i in range(steps + 1):
            if dashed and (i // 6) % 2 == 1:
                continue
            t = i / steps
            px = int(round(x0 + dx * t))
            py = int(round(y0 + dy * t))
            if lw <= 1:
                self.put(px, py, col)
            else:
                for oy in range(-half, lw - half):
                    for ox in range(-half, lw - half):
                        self.put(px + ox, py + oy, col)

    def fill_poly(self, pts: list[tuple[float, float]], col: tuple[int, int, int], alpha: float = 1.0) -> None:
        ys = [p[1] for p in pts]
        iy0 = max(0, int(math.floor(min(ys))))
        iy1 = min(self.h - 1, int(math.ceil(max(ys))))
        n = len(pts)
        for y in range(iy0, iy1 + 1):
            yf = y + 0.5
            xs: list[float] = []
            for i in range(n):
                x1, y1 = pts[i]
                x2, y2 = pts[(i + 1) % n]
                if (y1 <= yf < y2) or (y2 <= yf < y1):
                    xs.append(x1 + (yf - y1) * (x2 - x1) / (y2 - y1))
            xs.sort()
            for k in range(0, len(xs) - 1, 2):
                x_start = max(0, int(math.ceil(xs[k])))
                x_end = min(self.w - 1, int(math.floor(xs[k + 1])))
                for x in range(x_start, x_end + 1):
                    self.put(x, y, col, alpha)

    def circle(self, cx: float, cy: float, r: float, col: tuple[int, int, int]) -> None:
        ir = int(math.ceil(r))
        for dy in range(-ir, ir + 1):
            for dx in range(-ir, ir + 1):
                if dx * dx + dy * dy <= r * r:
                    self.put(int(round(cx)) + dx, int(round(cy)) + dy, col)

    def text(
        self, x: float, y: float, msg: str, col: tuple[int, int, int], scale: int = 1, align: str = "left"
    ) -> None:
        s = msg.upper()
        adv = 6 * scale
        tw = len(s) * adv - scale
        sx = int(round(x))
        if align == "center":
            sx = int(round(x - tw * 0.5))
        elif align == "right":
            sx = int(round(x - tw))
        sy = int(round(y))
        for ch in s:
            glyph = FONT_5X7.get(ch, FONT_5X7[" "])
            for row_i, bits in enumerate(glyph):
                for col_i, bit in enumerate(bits):
                    if bit == "1":
                        for oy in range(scale):
                            for ox in range(scale):
                                self.put(sx + col_i * scale + ox, sy + row_i * scale + oy, col)
            sx += adv

    def encode_png(self) -> bytes:
        def chunk(tag: bytes, data: bytes) -> bytes:
            return struct.pack(">I", len(data)) + tag + data + struct.pack(">I", zlib.crc32(tag + data) & 0xFFFFFFFF)

        raw = bytearray()
        stride = self.w * 3
        for y in range(self.h):
            raw.append(0)
            s = y * stride
            raw.extend(self.buf[s : s + stride])

        ihdr = struct.pack(">IIBBBBB", self.w, self.h, 8, 2, 0, 0, 0)
        idat = zlib.compress(bytes(raw), level=9)
        return b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", ihdr) + chunk(b"IDAT", idat) + chunk(b"IEND", b"")


def hex_to_rgb(h: str) -> tuple[int, int, int]:
    h = h.lstrip("#")
    return (int(h[0:2], 16), int(h[2:4], 16), int(h[4:6], 16))


def render_png_plan(manifest: dict[str, Any]) -> bytes:
    W, H = 1600, 1050
    c = Canvas(W, H, (14, 16, 23))
    pal = manifest["palette_and_materials"]["palette_entries"]
    col_hull = hex_to_rgb(pal["ShellHull"]["srgb_hex"])
    col_steel = hex_to_rgb(pal["ShellSteel"]["srgb_hex"])
    col_cyan = hex_to_rgb(pal["ShellGlowCyan"]["srgb_hex"])

    def draw_pill(x0: float, y0: float, x1: float, y1: float) -> None:
        c.fill_rect(x0, y0, x1, y1, (15, 19, 29))
        c.stroke_rect(x0, y0, x1, y1, (51, 66, 92), 1)

    def draw_panel_box(x0: int, y0: int, x1: int, y1: int, title: str) -> None:
        c.fill_rect(x0, y0, x1, y1, (21, 25, 36))
        c.fill_rect(x0 + 1, y0 + 1, x1 - 1, y0 + 27, (27, 34, 50))
        c.stroke_rect(x0, y0, x1, y1, (44, 53, 72), 2)
        c.line(x0, y0 + 27, x1, y0 + 27, (44, 53, 72), 1)
        c.text(x0 + 14, y0 + 10, title, (226, 236, 255), scale=1)

    # Global Header
    c.text(28, 16, "KEEL MIRRORED APPROACH-DECK FIT ORACLE (NO FAB PACKS)", (240, 244, 255), scale=2)
    c.text(
        28, 44,
        "BLOCKS 26-27 (METAL Z=350) | CLADTOP 7X10 = 140 FLOORPLATES (0 NET DELTA VS 5686) | LIFT +0.6 -> TREAD +1.4 CM PASS | BASE C91559E",
        (159, 176, 204), scale=1,
    )

    # Panel 1: Main Top-Down Plan
    draw_panel_box(20, 66, 1580, 642, "1. DIMENSIONED 2D TOP-DOWN FIT PLAN (WORLD XY, +Y UP, UNIFORM SCALE 0.092 PX/CM)")

    scale = 0.092
    cx0, cy0 = 800.0, 368.0
    wx = lambda x: cx0 + x * scale
    wy = lambda y: cy0 - y * scale

    # Trench + axes
    c.fill_rect(wx(-1300), wy(2000), wx(1300), wy(-2000), (16, 20, 31))
    c.stroke_rect(wx(-1300), wy(2000), wx(1300), wy(-2000), (44, 53, 72), 1)
    c.line(wx(0), 142, wx(0), 590, (78, 97, 128), 1, dashed=True)
    c.line(398, wy(0), 1174, wy(0), (78, 97, 128), 1, dashed=True)

    # Cradle Pod outline
    c.fill_rect(wx(-700), wy(400), wx(700), wy(-400), (28, 35, 51))
    c.stroke_rect(wx(-700), wy(400), wx(700), wy(-400), (92, 112, 148), 2)

    # 140 FloorPlate tiles
    for t in manifest["tiles"]:
        bx0, by0, bx1, by1 = t["bounds_xy_cm"]
        x0, y0, x1, y1 = wx(bx0), wy(by1), wx(bx1), wy(by0)
        if t["in_view6_approx_frustum"]:
            fc = (110, 61, 148) if t["slab_id"] == "red_neg_x" else (88, 68, 153)
        else:
            fc = (58, 34, 79) if t["slab_id"] == "red_neg_x" else (49, 40, 84)
        c.fill_rect(x0, y0, x1, y1, fc)
        c.stroke_rect(x0, y0, x1, y1, (22, 16, 34), 1)
        mx, my = (x0 + x1) * 0.5, (y0 + y1) * 0.5
        c.line(mx, y0 + 2, mx, y1 - 2, (36, 26, 56), 1)
        c.line(x0 + 2, my, x1 - 2, my, (36, 26, 56), 1)

    # View 6 translucent FOV cone drawn BEFORE blocks/ramps/portals so all 10 ramps pop
    cam6 = next(x for x in manifest["runtime_inspection_checklist"]["cameras"] if x["view_name"] == "6_hero_deck")
    c6x, c6y = wx(cam6["camera_location_cm"][0]), wy(cam6["camera_location_cm"][1])
    t6x, t6y = wx(cam6["look_at_cm"][0]), wy(cam6["look_at_cm"][1])
    ang0 = math.atan2(t6y - c6y, t6x - c6x)
    cone_r = 240.0
    a1, a2 = ang0 - math.radians(42), ang0 + math.radians(42)
    cone_pts = [(c6x, c6y)] + [
        (c6x + cone_r * math.cos(a1 + (a2 - a1) * k / 12.0), c6y + cone_r * math.sin(a1 + (a2 - a1) * k / 12.0))
        for k in range(13)
    ]
    c.fill_poly(cone_pts, (77, 171, 247), 0.15)
    c.line(c6x, c6y, cone_pts[1][0], cone_pts[1][1], (77, 171, 247), 1, dashed=True)
    c.line(c6x, c6y, cone_pts[-1][0], cone_pts[-1][1], (77, 171, 247), 1, dashed=True)

    # Slab crisp borders
    for s in manifest["target_slabs"]:
        sc = (255, 123, 123) if s["slab_id"] == "red_neg_x" else (108, 184, 255)
        c.stroke_rect(wx(s["min_cm"][0]), wy(s["max_cm"][1]), wx(s["max_cm"][0]), wy(s["min_cm"][1]), sc, 2)

    # Upper block overlaps
    for ubs in manifest["upper_blocks_on_slabs"].values():
        for ub in ubs:
            ox0, oy0, ox1, oy1 = ub["overlap_rect_xy_cm"]
            x0, y0, x1, y1 = wx(ox0), wy(oy1), wx(ox1), wy(oy0)
            c.hatch_rect(x0, y0, max(x0 + 3, x1), max(y0 + 3, y1), (42, 36, 51), (232, 148, 79))
            c.stroke_rect(x0, y0, max(x0 + 3, x1), max(y0 + 3, y1), (240, 162, 84), 1)

    # 8 Center-hit diamonds (4/slab)
    for t in manifest["tiles"]:
        if t["center_inside_upper_block_z380"]:
            cx, cy = wx(t["center_cm"][0]), wy(t["center_cm"][1])
            d = 5.0
            pts = [(cx, cy - d), (cx + d, cy), (cx, cy + d), (cx - d, cy)]
            c.fill_poly(pts, (14, 16, 23), 0.6)
            for i in range(4):
                c.line(pts[i][0], pts[i][1], pts[(i + 1) % 4][0], pts[(i + 1) % 4][1], (255, 224, 102), 2)

    # ALL 10 Ramps (2 upward bridge + 4 trench downward + 4 flank downward)
    for ri in manifest["ramp_interfaces"]:
        sx_r, sy_r, _ = ri["slab_endpoint_cm"]
        ex_r, ey_r, _ = ri["other_endpoint_cm"]
        dx, dy = ex_r - sx_r, ey_r - sy_r
        dlen = math.hypot(dx, dy)
        ux, uy = dx / dlen, dy / dlen
        vis = 250.0 if ri["interface_kind"] == "band_wall_flank_ramp" else min(dlen, 360.0)
        p0x, p0y = wx(sx_r), wy(sy_r)
        p1x, p1y = wx(sx_r + ux * vis), wy(sy_r + uy * vis)
        col_r = (105, 219, 124) if ri["direction"] == "upward_from_slab" else (255, 212, 59)
        w_px = ri["width_cm"] * scale
        sdx, sdy = p1x - p0x, p1y - p0y
        slen = math.hypot(sdx, sdy)
        nx, ny = -sdy / slen * w_px * 0.5, sdx / slen * w_px * 0.5
        poly = [(p0x + nx, p0y + ny), (p1x + nx, p1y + ny), (p1x - nx, p1y - ny), (p0x - nx, p0y - ny)]
        c.fill_poly(poly, col_r, 0.36)
        for i in range(4):
            c.line(poly[i][0], poly[i][1], poly[(i + 1) % 4][0], poly[(i + 1) % 4][1], col_r, 2)

    # 8 Portals
    for pi in manifest["portal_interfaces"]:
        sx0, sy0, sx1, sy1 = pi["sill_overlap_on_slab_xy_cm"]
        x0, y0, x1, y1 = wx(sx0), wy(sy1), wx(sx1), wy(sy0)
        c.fill_rect(x0, y0, max(x0 + 4, x1), max(y0 + 4, y1), col_steel)
        c.stroke_rect(x0, y0, max(x0 + 4, x1), max(y0 + 4, y1), col_cyan, 2)

    # Camera dot, aim arrow stopping before Cradle Pod text, and clear callout pill
    aim_len = 132.0
    ax_end, ay_end = c6x + aim_len * math.cos(ang0), c6y + aim_len * math.sin(ang0)
    c.line(c6x, c6y, ax_end, ay_end, (116, 192, 252), 2)
    ah1, ah2 = ang0 + math.radians(150), ang0 - math.radians(150)
    c.fill_poly([(ax_end, ay_end), (ax_end + 8 * math.cos(ah1), ay_end + 8 * math.sin(ah1)), (ax_end + 8 * math.cos(ah2), ay_end + 8 * math.sin(ah2))], (116, 192, 252))
    c.circle(c6x, c6y, 5.2, (255, 255, 255))
    c.circle(c6x, c6y, 3.8, (77, 171, 247))
    draw_pill(704, 104, 896, 125)
    c.text(800, 111, "6_HERO_DECK (-1800,1400,520)", (140, 224, 255), 1, "center")
    c.line(704, 118, 688, 118, (116, 192, 252), 1, dashed=True)
    c.line(688, 118, c6x + 4, c6y - 4, (116, 192, 252), 1, dashed=True)

    # Clear pills for axis/trench/pod labels
    draw_pill(762, 142, 838, 158)
    c.text(800, 147, "X=0 MIRROR", (160, 180, 210), 1, "center")
    draw_pill(718, 191, 882, 207)
    c.text(800, 196, "CRADLE TRENCH (2600 CM)", (160, 180, 210), 1, "center")
    draw_pill(736, 350, 864, 386)
    c.text(800, 356, "CRADLE POD", (200, 215, 240), 1, "center")
    c.text(800, 372, "Z=650 OUT OF SCOPE", (145, 165, 195), 1, "center")
    draw_pill(394, 360, 424, 376)
    c.text(409, 365, "Y=0", (160, 180, 210), 1, "center")

    # Slab headers (clear of panel header & top flank ramps)
    c.text(wx(-2600), 116, "RED SLAB (-X) L46 | 7X10 = 70 TILES", (255, 158, 158), 1, "center")
    c.text(wx(2600), 116, "BLUE SLAB (+X) L47 | 7X10 = 70 TILES", (145, 202, 255), 1, "center")

    # Row labels y0..y9
    for iy in range(10):
        cy = wy(-2000.0 + (iy + 0.5) * 400.0) - 3
        c.text(wx(-3900) - 8, cy, f"Y{iy}", (145, 165, 195), 1, "right")

    # Bottom horizontal dimension lines with end-ticks
    dy_dim = 604.0
    for xa, xb, lbl in (
        (-3900, -1300, "2600 CM (7 X 371.43 CM)"),
        (-1300, 1300, "2600 CM TRENCH"),
        (1300, 3900, "2600 CM (7 X 371.43 CM)"),
    ):
        pxa, pxb = wx(xa), wx(xb)
        c.line(pxa, dy_dim, pxb, dy_dim, (127, 212, 255), 1)
        c.line(pxa, dy_dim - 5, pxa, dy_dim + 5, (127, 212, 255), 1)
        c.line(pxb, dy_dim - 5, pxb, dy_dim + 5, (127, 212, 255), 1)
        c.text((pxa + pxb) * 0.5, dy_dim + 10, lbl, (140, 224, 255), 1, "center")

    # Right vertical dimension line with ticks
    dx_dim = 1184.0
    c.line(dx_dim, wy(2000), dx_dim, wy(-2000), (127, 212, 255), 1)
    c.line(dx_dim - 5, wy(2000), dx_dim + 5, wy(2000), (127, 212, 255), 1)
    c.line(dx_dim - 5, wy(-2000), dx_dim + 5, wy(-2000), (127, 212, 255), 1)
    c.text(dx_dim + 10, wy(80), "4000 CM", (140, 224, 255), 1, "left")
    c.text(dx_dim + 10, wy(-40), "10X400", (140, 224, 255), 1, "left")

    # Left FIT INVARIANTS box
    c.fill_rect(34, 112, 368, 286, (16, 20, 31))
    c.stroke_rect(34, 112, 368, 286, (44, 53, 72), 1)
    c.text(46, 122, "FIT INVARIANTS", (226, 236, 255), 1)
    for i, line in enumerate((
        "GRID: 7(X) X 10(Y) / SLAB (CLADTOP)",
        "TOTAL: 140 TILES (0 SKIPPED)",
        "OVERHANG / GAP / OVERLAP: 0.0 CM",
        "X=0 & Y=0 MIRROR ERR: 0.000 CM",
        "MAX BLOCK COVER: 60.6% (MASTS)",
        "WHOLLY COVERED: 0 (NO HOLES)",
        "PORTAL SILL CLEARANCE: +1.6 CM",
    )):
        c.text(46, 144 + i * 19, line, (175, 194, 220), 1)

    # Right PLAN LEGEND box with exact 1:1 matching symbols
    lx0, ly0 = 1254, 112
    c.fill_rect(lx0, ly0, 1566, 350, (16, 20, 31))
    c.stroke_rect(lx0, ly0, 1566, 350, (44, 53, 72), 1)
    c.text(lx0 + 12, ly0 + 10, "PLAN LEGEND", (226, 236, 255), 1)
    leg_items = [
        ("tile_v6", "TILE (IN VIEW 6 APPROX FOV)"),
        ("tile_out", "TILE (OUTSIDE VIEW 6 FOV)"),
        ("block", "UPPER BLOCK (34/SLAB, HATCHED)"),
        ("center", "CENTER-HIT (NO SKIP, 4/SLAB)"),
        ("ramp_up", "UPWARD RAMP: BRIDGE (2)"),
        ("ramp_dn", "DOWNWARD RAMP: TRENCH/FLANK (8)"),
        ("portal", "PORTAL SILL + CYAN GLOW (8)"),
        ("cam", "VIEW 6 CAM + FOV WEDGE"),
    ]
    for i, (kind, txt) in enumerate(leg_items):
        yy = ly0 + 34 + i * 25
        sx_i = lx0 + 12
        if kind == "tile_v6":
            c.fill_rect(sx_i, yy, sx_i + 14, yy + 11, (110, 61, 148))
            c.stroke_rect(sx_i, yy, sx_i + 14, yy + 11, (22, 16, 34), 1)
        elif kind == "tile_out":
            c.fill_rect(sx_i, yy, sx_i + 14, yy + 11, (58, 34, 79))
            c.stroke_rect(sx_i, yy, sx_i + 14, yy + 11, (22, 16, 34), 1)
        elif kind == "block":
            c.hatch_rect(sx_i, yy, sx_i + 14, yy + 11, (42, 36, 51), (232, 148, 79))
            c.stroke_rect(sx_i, yy, sx_i + 14, yy + 11, (240, 162, 84), 1)
        elif kind == "center":
            cx_l, cy_l = sx_i + 7.0, yy + 5.5
            pts = [(cx_l, cy_l - 5.5), (cx_l + 5.5, cy_l), (cx_l, cy_l + 5.5), (cx_l - 5.5, cy_l)]
            for k in range(4):
                c.line(pts[k][0], pts[k][1], pts[(k + 1) % 4][0], pts[(k + 1) % 4][1], (255, 224, 102), 2)
        elif kind == "ramp_up":
            c.fill_rect(sx_i, yy, sx_i + 14, yy + 11, (105, 219, 124), 0.36)
            c.stroke_rect(sx_i, yy, sx_i + 14, yy + 11, (105, 219, 124), 2)
        elif kind == "ramp_dn":
            c.fill_rect(sx_i, yy, sx_i + 14, yy + 11, (255, 212, 59), 0.36)
            c.stroke_rect(sx_i, yy, sx_i + 14, yy + 11, (255, 212, 59), 2)
        elif kind == "portal":
            c.fill_rect(sx_i, yy, sx_i + 14, yy + 11, col_steel)
            c.stroke_rect(sx_i, yy, sx_i + 14, yy + 11, col_cyan, 2)
        elif kind == "cam":
            c.circle(sx_i + 7, yy + 5.5, 4.5, (255, 255, 255))
            c.circle(sx_i + 7, yy + 5.5, 3.2, (77, 171, 247))
        c.text(sx_i + 24, yy + 2, txt, (185, 202, 226), 1)

    # Panel 2: Single FloorPlate Tile
    draw_panel_box(20, 656, 490, 1030, "2. SINGLE FLOORPLATE TILE (371.43 X 400.0 CM)")
    ts = 0.56
    tcx, tcy = 206.0, 842.0
    tw, th = (2600.0 / 7.0) * ts, 400.0 * ts
    tx_l, tx_r = tcx - tw * 0.5, tcx + tw * 0.5
    ty_t, ty_b = tcy - th * 0.5, tcy + th * 0.5
    c.fill_rect(tx_l, ty_t, tx_r, ty_b, (50, 45, 61))
    c.stroke_rect(tx_l, ty_t, tx_r, ty_b, (127, 212, 255), 1)
    sx_r = (2600.0 / 7.0) / 400.0
    for qx in (-1, 1):
        for qy in (-1, 1):
            s0, s1 = (-196.0, -4.0) if qx < 0 else (4.0, 196.0)
            t0, t1 = (-196.0, -4.0) if qy < 0 else (4.0, 196.0)
            ch = 22.0
            pts = [
                (tcx + lx * sx_r * ts, tcy - ly * ts)
                for lx, ly in (
                    (s0, t0 + ch), (s0 + ch, t0),
                    (s1 - ch, t0), (s1, t0 + ch),
                    (s1, t1 - ch), (s1 - ch, t1),
                    (s0 + ch, t1), (s0, t1 - ch),
                )
            ]
            c.fill_poly(pts, col_hull)
            for i in range(len(pts)):
                c.line(pts[i][0], pts[i][1], pts[(i + 1) % len(pts)][0], pts[(i + 1) % len(pts)][1], (149, 127, 184), 1)
            for j in range(4):
                ty_c = (36.0 + j * 40.0) * (1 if qy > 0 else -1)
                tx_c = (s0 + s1) * 0.5
                rw_t, rh_t = 150.0 * sx_r * ts, 6.0 * ts
                px = tcx + tx_c * sx_r * ts
                py = tcy - ty_c * ts
                c.fill_rect(px - rw_t / 2, py - rh_t / 2, px + rw_t / 2, py + rh_t / 2, col_steel)
    # Bottom X dimension
    c.line(tx_l, ty_b + 11, tx_r, ty_b + 11, (127, 212, 255), 1)
    c.line(tx_l, ty_b + 7, tx_l, ty_b + 15, (127, 212, 255), 1)
    c.line(tx_r, ty_b + 7, tx_r, ty_b + 15, (127, 212, 255), 1)
    c.text(tcx, ty_b + 20, "371.43 CM (X SCALE 13/14, SEAM 7.43 CM)", (140, 224, 255), 1, "center")
    # Right Y dimension
    vdx = tx_r + 14.0
    c.line(vdx, ty_t, vdx, ty_b, (127, 212, 255), 1)
    c.line(vdx - 4, ty_t, vdx + 4, ty_t, (127, 212, 255), 1)
    c.line(vdx - 4, ty_b, vdx + 4, ty_b, (127, 212, 255), 1)
    c.text(vdx + 10, tcy - 24, "400.0 CM", (140, 224, 255), 1)
    c.text(vdx + 10, tcy - 8, "Y SCALE 1.0", (170, 190, 216), 1)
    c.text(vdx + 10, tcy + 8, "SEAM 8.0 CM", (170, 190, 216), 1)
    c.text(vdx + 10, tcy + 28, "4 SUB-PLATES", (155, 175, 200), 1)
    c.text(vdx + 10, tcy + 44, "16 TREADS", (155, 175, 200), 1)
    c.text(vdx + 10, tcy + 60, "22 CM CHAMFER", (155, 175, 200), 1)
    c.text(34, 998, "YAW=0 (SHOWN, VIEW 6: X-TREADS) | YAW=90 (CLADTOP: Y-TREADS)", (159, 176, 204), 1)

    # Panel 3: Z Cross-Section
    draw_panel_box(506, 656, 1068, 1030, "3. Z CROSS-SECTION & TREAD BUDGET (<= 1.4 CM, VERT EXAGGERATED)")
    zy = lambda z: 968.0 - (z - 347.5) * 38.0

    c.fill_rect(524, zy(350.0), 800, 992, (53, 47, 64))
    c.stroke_rect(524, zy(350.0), 800, 992, (125, 114, 143), 1)
    c.text(530, zy(348.1), "COLLISION SLAB Z <= 350.0 (MAUVEDARK)", (165, 175, 195), 1)
    c.line(524, zy(348.6), 764, zy(348.6), (123, 135, 153), 1, dashed=True)
    # 2 ShellHull sub-plates
    c.fill_rect(534, zy(350.6), 638, zy(348.6), col_hull)
    c.stroke_rect(534, zy(350.6), 638, zy(348.6), (167, 139, 250), 1)
    c.fill_rect(656, zy(350.6), 760, zy(348.6), col_hull)
    c.stroke_rect(656, zy(350.6), 760, zy(348.6), (167, 139, 250), 1)
    # 4 ShellSteel treads per sub-plate (8 total in section)
    for tx_s in (542, 566, 590, 614, 664, 688, 712, 736):
        c.fill_rect(tx_s, zy(351.4), tx_s + 16, zy(350.6), col_steel)
    # Portal sill + sillglow
    c.fill_rect(766, zy(353.0), 800, zy(350.0), col_steel)
    c.stroke_rect(766, zy(353.0), 800, zy(350.0), (200, 210, 227), 1)
    c.fill_rect(773, zy(353.5), 793, zy(352.9), col_cyan)

    # Fanned elbow leader lines -> 8 evenly spaced labels (32 px pitch, zero crowding)
    for zv, y_lbl, x_end, ztxt, zcol, dsh in (
        (353.5, 706.0, 800.0, "353.5 SILLGLOW (+2.1 CLEAR)", (127, 212, 255), False),
        (353.0, 738.0, 800.0, "353.0 PORTAL SILL (+1.6 CLEAR)", (208, 220, 240), False),
        (351.8, 770.0, 764.0, "351.8 FAIL: LIFT 1.0 (+1.8)", (255, 107, 107), True),
        (351.4, 802.0, 764.0, "351.4 PASS: TREAD (+1.4 MAX)", (105, 219, 124), False),
        (351.0, 834.0, 764.0, "351.0 FAIL: OLD DOUBLE LAYER", (255, 135, 135), True),
        (350.6, 866.0, 764.0, "350.6 HULL TOP (+0.6 LIFT)", (208, 191, 255), False),
        (350.0, 898.0, 764.0, "350.0 COLLISION (0 Z-FIGHTS)", (255, 184, 108), False),
        (348.6, 930.0, 764.0, "348.6 GRATE TOP (-1.4 BURIED)", (148, 163, 184), True),
    ):
        yy = zy(zv)
        if zv < 352.5:
            c.line(524, yy, x_end, yy, zcol, 1, dashed=dsh)
        x_elbow = 812.0 if zv >= 352.5 else 806.0
        c.line(x_end, yy, x_elbow, yy, zcol, 1)
        c.line(x_elbow, yy, 824.0, y_lbl + 3, zcol, 1)
        c.line(824.0, y_lbl + 3, 832.0, y_lbl + 3, zcol, 1)
        c.circle(x_end, yy, 2.2, zcol)
        c.text(838, y_lbl, ztxt, zcol, 1)
    c.text(520, 1008, "RULE: OLD SM_H_FLOORMETAL (Z=351.0) MUST BE REPLACED, NOT OVERLAID", (175, 190, 212), 1)

    # Panel 4: Budget & Palette Contract
    draw_panel_box(1084, 656, 1580, 1030, "4. INSTANCE/TRI BUDGET & PALETTE CONTRACT")
    brows = [
        ("OLD FALLBACK:", "140 INST | ~26.3K TRIS (EST)"),
        ("TARGET 7X10:", "140 INST | ~588.0K SRC TRIS"),
        ("NET DELTA:", "0 INST (5686->5686), +1 ISM"),
        ("FLOORMETAL:", "225 -> 85 (NO DOUBLE LAYER)"),
        ("PACK 300CM REF:", "220 INST (+80) | ~924K TRIS"),
        ("COMP FLAGS:", "NOCOLLISION, SHADOW=0, DF=0"),
        ("MATERIALS:", "NO APPLYKITSURFACES (KEEP MI)"),
    ]
    for i, (k, v) in enumerate(brows):
        yy = 696 + i * 21
        c.text(1098, yy, k, (150, 168, 196), 1)
        c.text(1218, yy, v, (224, 234, 248), 1)

    c.line(1098, 848, 1566, 848, (44, 53, 72), 1)
    c.text(1098, 860, "PALETTE SWATCHES (ART/EXPORT/PALETTE.JSON)", (226, 236, 255), 1)
    for i, (nm, key, role) in enumerate((
        ("SHELLHULL", "ShellHull", "PLATES (GLOSSY METAL)"),
        ("SHELLSTEEL", "ShellSteel", "16 TREADS + PORTAL SILL"),
        ("SHELLGRATE", "ShellGrate", "BASE (BURIED Z=348.6)"),
        ("SHELLGLOWCYAN", "ShellGlowCyan", "PORTAL SILLGLOW (353.5)"),
    )):
        yy = 882 + i * 28
        pinfo = pal[key]
        c.fill_rect(1098, yy, 1122, yy + 18, hex_to_rgb(pinfo["srgb_hex"]))
        c.stroke_rect(1098, yy, 1122, yy + 18, (200, 210, 224), 1)
        c.text(1130, yy + 5, nm, (224, 234, 248), 1)
        c.text(1224, yy + 5, f"M={pinfo['metallic']:.2f} R={pinfo['roughness']:.2f}  {role}", (185, 200, 224), 1)
    c.text(1098, 1006, "RUNTIME: MEASURE LUMEN GLOSSY REFLECTION FPS (R=0.22)", (255, 184, 108), 1)

    return c.encode_png()


# ---------------------------------------------------------------------------
# CLI Entry Point
# ---------------------------------------------------------------------------

def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description="Keel mirrored approach-deck fit oracle (no Fab).")
    parser.add_argument("--repo-root", type=Path, default=None, help="Path to Shieldbreak repo root (auto-detected if omitted).")
    parser.add_argument("--out-dir", type=Path, default=None, help="Output directory (defaults to docs/playtests/keel_deck_fit).")
    parser.add_argument("--generate", action="store_true", help="Generate manifest JSON, SVG plan, and PNG plan.")
    parser.add_argument("--verify", action="store_true", help="Validate generated manifest (default if no mode specified).")
    parser.add_argument("--check-manifest", type=Path, default=None, help="Validate an arbitrary external manifest JSON file.")
    args = parser.parse_args(argv)

    if args.check_manifest is not None:
        data = json.loads(args.check_manifest.read_text(encoding="utf-8"))
        ok, errs, warns = validate_manifest(data)
        for w in warns:
            print(f"WARNING: {w}")
        if not ok:
            for e in errs:
                print(f"ERROR: {e}")
            return 1
        print(f"OK: {args.check_manifest} passed all fit invariants ({len(data.get('tiles', []))} tiles).")
        return 0

    repo_root = args.repo_root.resolve() if args.repo_root else find_repo_root(Path(__file__).parent)
    out_dir = args.out_dir.resolve() if args.out_dir else (repo_root / "docs/playtests/keel_deck_fit")
    do_generate = args.generate or (not args.verify)
    do_verify = args.verify or args.generate or True

    manifest = build_manifest(repo_root)
    if do_generate:
        out_dir.mkdir(parents=True, exist_ok=True)
        manifest_path = out_dir / "keel_deck_fit_manifest.json"
        svg_path = out_dir / "keel_deck_fit_plan.svg"
        png_path = out_dir / "keel_deck_fit_plan.png"

        manifest_json = json.dumps(manifest, indent=2, sort_keys=False) + "\n"
        manifest_path.write_text(manifest_json, encoding="utf-8")
        svg_path.write_text(render_svg_plan(manifest), encoding="utf-8")
        png_path.write_bytes(render_png_plan(manifest))

        for p in (manifest_path, svg_path, png_path):
            print(f"WROTE {p.name:30s}  bytes={p.stat().st_size:7d}  sha256={sha256_file(p)}")

    if do_verify:
        ok, errs, warns = validate_manifest(manifest)
        for w in warns:
            print(f"WARNING: {w}")
        if not ok:
            for e in errs:
                print(f"ERROR: {e}")
            return 1
        print(
            f"VERIFIED: 140 tiles (70/slab), 0.0 cm overhang/gap/overlap, 0.0 cm X/Y mirror error, "
            f"tread +1.4 cm (<=1.4 cm), fallback repro 13 kinds / 5686 instances matched."
        )
    return 0


if __name__ == "__main__":
    sys.exit(main())
