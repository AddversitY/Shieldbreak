#!/usr/bin/env python3
"""Reproducible offline visual comparison guide generator & validator for Keel QA (t_97bce31f).

Reads docs/playtests/keel_visual_reference/keel_visual_checklist.json as the single
source of truth, validates all image paths, dimensions, SHA-256 digests, normalized ROI
coordinates, C++ camera definitions (ShieldbreakSelfTest.cpp), and runtime CLI flags
(ShieldbreakArena.cpp), and deterministically renders keel_visual_reference_sheet.jpg.

By default, fresh c91559ef QA capture slots remain intentionally EMPTY so no fresh
Unreal evidence is ever manufactured offline. Optional --fresh-default-dir /
--fresh-flat-dir / --fresh-painted-dir flags allow future QA (t_97bce31f) to reuse
this generator to composite genuine captures into the prepared slots.
"""

from __future__ import annotations

import argparse
import hashlib
import json
import math
import re
import sys
from pathlib import Path
from typing import Any

from PIL import Image, ImageDraw, ImageFont

SCRIPT_DIR = Path(__file__).resolve().parent
REPO_ROOT = SCRIPT_DIR.parents[2]
CHECKLIST_PATH = SCRIPT_DIR / "keel_visual_checklist.json"
DEFAULT_OUTPUT_PATH = SCRIPT_DIR / "keel_visual_reference_sheet.jpg"

FONT_SANS_REG = "/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf"
FONT_SANS_BOLD = "/usr/share/fonts/truetype/dejavu/DejaVuSans-Bold.ttf"
FONT_MONO_REG = "/usr/share/fonts/truetype/dejavu/DejaVuSansMono.ttf"
FONT_MONO_BOLD = "/usr/share/fonts/truetype/dejavu/DejaVuSansMono-Bold.ttf"

# Canvas layout constants (2560 px wide, 3 columns x 810 px with 29 px gaps)
CANVAS_W = 2560
MARGIN_X = 36
GAP_X = 29
CARD_W = 810
INNER_PAD = 8
IMG_W = CARD_W - 2 * INNER_PAD  # 794
IMG_H = 447  # 16:9 (794 / 447 = 1.7763)
BADGE_H = 30
FOOTER_H = 110
CARD_H = BADGE_H + INNER_PAD + IMG_H + FOOTER_H  # 595
ROW_TITLE_H = 32
ROW_GAP_Y = 18
ROW_TOTAL_H = ROW_TITLE_H + CARD_H + ROW_GAP_Y  # 645
SECTION_H = 46
HEADER_H = 192
BOTTOM_FOOTER_H = 56

BG_COLOR = (11, 15, 23)
CARD_BG = (19, 26, 38)
CARD_BORDER = (46, 59, 82)
EMPTY_SLOT_BG = (15, 21, 33)
MISSING_BG = (33, 21, 15)
TEXT_PRIMARY = (238, 242, 248)
TEXT_MUTED = (165, 178, 199)
TEXT_DIM = (128, 144, 168)

BADGE_STYLES = {
    "rendered_unreal_historical": ((29, 78, 216), (239, 246, 255)),
    "rendered_unreal_occluded": ((185, 28, 28), (254, 242, 242)),
    "authored_blender_cycles": ((109, 40, 217), (245, 243, 255)),
    "missing_evidence": ((146, 64, 14), (255, 251, 235)),
    "empty_slot": ((30, 64, 78), (207, 250, 254)),
    "controls_card": ((30, 41, 59), (226, 232, 240)),
}


def hex_to_rgb(color_hex: str) -> tuple[int, int, int]:
    h = color_hex.lstrip("#")
    return (int(h[0:2], 16), int(h[2:4], 16), int(h[4:6], 16))


def sha256_file(path: Path) -> str:
    digest = hashlib.sha256()
    with path.open("rb") as f:
        for chunk in iter(lambda: f.read(65536), b""):
            digest.update(chunk)
    return digest.hexdigest()


def load_font(path: str, size: int) -> ImageFont.FreeTypeFont:
    p = Path(path)
    if not p.exists():
        raise FileNotFoundError(f"Required font missing: {p}")
    return ImageFont.truetype(str(p), size)


def parse_cpp_cameras(selftest_path: Path) -> dict[str, dict[str, Any]]:
    """Extract AddView(TEXT("..."), FVector(...), FVector(...)) calls from ShieldbreakSelfTest.cpp."""
    text = selftest_path.read_text(encoding="utf-8")
    pattern = re.compile(
        r'AddView\(TEXT\("([^"]+)"\),\s*'
        r'FVector\(\s*([-0-9.]+)f?,\s*([-0-9.]+)f?,\s*([-0-9.]+)f?\s*\),\s*'
        r'FVector\(\s*([-0-9.]+)f?,\s*([-0-9.]+)f?,\s*([-0-9.]+)f?\s*\)\);'
    )
    cameras: dict[str, dict[str, Any]] = {}
    for line_no, line in enumerate(text.splitlines(), start=1):
        m = pattern.search(line)
        if m:
            name = m.group(1)
            cameras[name] = {
                "from_cm": [float(m.group(2)), float(m.group(3)), float(m.group(4))],
                "look_at_cm": [float(m.group(5)), float(m.group(6)), float(m.group(7))],
                "source_line": line_no,
            }
    return cameras


def validate_bbox(bbox: Any, label: str, errors: list[str]) -> None:
    if not isinstance(bbox, list) or len(bbox) != 4:
        errors.append(f"Invalid bbox format for {label}: {bbox!r}")
        return
    if not all(isinstance(v, (int, float)) and math.isfinite(v) for v in bbox):
        errors.append(f"Non-finite bbox coordinate for {label}: {bbox!r}")
        return
    x0, y0, x1, y1 = [float(v) for v in bbox]
    if not (0.0 <= x0 < x1 <= 1.0 and 0.0 <= y0 < y1 <= 1.0):
        errors.append(f"Out-of-range or degenerate bbox for {label}: {bbox!r}")


def validate_checklist(checklist: dict[str, Any], repo_root: Path) -> tuple[list[str], dict[str, Any]]:
    errors: list[str] = []
    stats: dict[str, Any] = {
        "inventory_checked": 0,
        "views_checked": 0,
        "rois_checked": 0,
        "cameras_verified_against_cpp": 0,
        "flags_verified_against_cpp": 0,
        "empty_fresh_slots": 0,
    }

    # 1. Validate provenance inventory paths, dimensions, bytes, sha256
    inv_by_id: dict[str, dict[str, Any]] = {}
    for item in checklist.get("provenance_inventory", []):
        item_id = item["id"]
        if item_id in inv_by_id:
            errors.append(f"Duplicate provenance_inventory id: {item_id}")
        inv_by_id[item_id] = item
        img_path = repo_root / item["path"]
        if not img_path.is_file():
            errors.append(f"Missing image file for {item_id}: {item['path']}")
            continue
        actual_bytes = img_path.stat().st_size
        if actual_bytes != item["bytes"]:
            errors.append(
                f"Byte size mismatch for {item_id} ({item['path']}): "
                f"expected {item['bytes']}, actual {actual_bytes}"
            )
        actual_sha = sha256_file(img_path)
        if actual_sha != item["sha256"]:
            errors.append(
                f"SHA-256 mismatch for {item_id} ({item['path']}): "
                f"expected {item['sha256']}, actual {actual_sha}"
            )
        with Image.open(img_path) as im:
            w, h = im.size
        if (w, h) != (item["width"], item["height"]):
            errors.append(
                f"Dimension mismatch for {item_id} ({item['path']}): "
                f"expected {item['width']}x{item['height']}, actual {w}x{h}"
            )
        stats["inventory_checked"] += 1

    # 2. Verify C++ camera source coordinates & line numbers
    selftest_rel = checklist["provenance"]["camera_source_file"]
    selftest_path = repo_root / selftest_rel
    if not selftest_path.is_file():
        errors.append(f"Missing camera source file: {selftest_rel}")
        cpp_cameras: dict[str, dict[str, Any]] = {}
    else:
        cpp_cameras = parse_cpp_cameras(selftest_path)

    # 3. Verify CLI flag symbols in ShieldbreakArena.cpp
    arena_rel = checklist["provenance"]["arena_source_file"]
    arena_path = repo_root / arena_rel
    if not arena_path.is_file():
        errors.append(f"Missing arena source file: {arena_rel}")
        arena_text = ""
    else:
        arena_text = arena_path.read_text(encoding="utf-8")

    for flag_entry in checklist.get("qa_controls", {}).get("cli_flags", []):
        sym = flag_entry.get("arena_symbol", "")
        if sym and sym in arena_text:
            stats["flags_verified_against_cpp"] += 1
        else:
            errors.append(f"CLI flag symbol {sym!r} not found in {arena_rel}")

    # 4. Validate views, references, ROIs, chirality mirrors, and empty fresh slots
    roi_categories = checklist.get("roi_categories", {})
    seen_view_ids: set[str] = set()
    for view in checklist.get("views", []):
        vid = view["view_id"]
        if vid in seen_view_ids:
            errors.append(f"Duplicate view_id: {vid}")
        seen_view_ids.add(vid)
        stats["views_checked"] += 1

        cam = view.get("camera", {})
        if vid not in cpp_cameras:
            errors.append(f"View {vid} not found in {selftest_rel}")
        else:
            cpp_cam = cpp_cameras[vid]
            if cam.get("from_cm") != cpp_cam["from_cm"] or cam.get("look_at_cm") != cpp_cam["look_at_cm"]:
                errors.append(
                    f"Camera mismatch for {vid}: checklist={cam.get('from_cm')}->{cam.get('look_at_cm')}, "
                    f"cpp={cpp_cam['from_cm']}->{cpp_cam['look_at_cm']}"
                )
            elif cam.get("source_line") != cpp_cam["source_line"]:
                errors.append(
                    f"Camera line number mismatch for {vid}: checklist={cam.get('source_line')}, "
                    f"cpp={cpp_cam['source_line']}"
                )
            else:
                stats["cameras_verified_against_cpp"] += 1

        for key in ("primary_reference_id", "incomparable_historical_reference_id"):
            ref_id = view.get(key)
            if ref_id is not None and ref_id not in inv_by_id:
                errors.append(f"View {vid} references unknown {key}: {ref_id}")
        for ref_id in view.get("secondary_reference_ids", []):
            if ref_id not in inv_by_id:
                errors.append(f"View {vid} references unknown secondary_reference_id: {ref_id}")

        seen_roi_ids: set[str] = set()
        for roi_list_key in ("inspection_regions", "legacy_occluded_regions"):
            for roi in view.get(roi_list_key, []):
                rid = roi["roi_id"]
                if rid in seen_roi_ids:
                    errors.append(f"Duplicate roi_id in {vid}: {rid}")
                seen_roi_ids.add(rid)
                if roi["category"] not in roi_categories:
                    errors.append(f"Unknown ROI category {roi['category']!r} in {rid}")
                validate_bbox(roi.get("bbox"), f"{vid}.{rid}.bbox", errors)
                if "sub_bbox" in roi:
                    validate_bbox(roi["sub_bbox"], f"{vid}.{rid}.sub_bbox", errors)
                if "ue_mirrored_x_hint" in roi:
                    validate_bbox(roi["ue_mirrored_x_hint"], f"{vid}.{rid}.ue_mirrored_x_hint", errors)
                    bx = roi["bbox"]
                    mx = roi["ue_mirrored_x_hint"]
                    if (
                        abs((1.0 - bx[2]) - mx[0]) > 0.002
                        or abs((1.0 - bx[0]) - mx[2]) > 0.002
                        or abs(bx[1] - mx[1]) > 0.002
                        or abs(bx[3] - mx[3]) > 0.002
                    ):
                        errors.append(
                            f"Mirrored X hint mismatch for {vid}.{rid}: bbox={bx}, hint={mx}"
                        )
                stats["rois_checked"] += 1

        for slot in view.get("fresh_capture_slots", []):
            if slot.get("captured_path") is None and slot.get("captured_sha256") is None:
                stats["empty_fresh_slots"] += 1
            else:
                errors.append(f"Non-empty fresh slot in offline checklist: {slot.get('slot_id')}")

    return errors, stats


def draw_dashed_rect(
    draw: ImageDraw.ImageDraw,
    rect: tuple[int, int, int, int],
    color: tuple[int, int, int] | tuple[int, int, int, int],
    width: int = 2,
    dash: int = 8,
    gap: int = 5,
) -> None:
    x0, y0, x1, y1 = rect
    x = x0
    while x < x1:
        xe = min(x + dash, x1)
        draw.line([(x, y0), (xe, y0)], fill=color, width=width)
        draw.line([(x, y1), (xe, y1)], fill=color, width=width)
        x += dash + gap
    y = y0
    while y < y1:
        ye = min(y + dash, y1)
        draw.line([(x0, y), (x0, ye)], fill=color, width=width)
        draw.line([(x1, y), (x1, ye)], fill=color, width=width)
        y += dash + gap


def rects_overlap(a: tuple[int, int, int, int], b: tuple[int, int, int, int], pad: int = 3) -> bool:
    return not (
        a[2] + pad <= b[0]
        or b[2] + pad <= a[0]
        or a[3] + pad <= b[1]
        or b[3] + pad <= a[1]
    )


def place_pill(
    bx0: int,
    by0: int,
    bx1: int,
    by1: int,
    pill_w: int,
    pill_h: int,
    vp_w: int,
    vp_h: int,
    occupied: list[tuple[int, int, int, int]],
    is_tiny: bool = False,
    allow_fallback: bool = True,
) -> tuple[int, int, int, int] | None:
    """Choose a non-overlapping pill position.

    - Large boxes prefer INSIDE corners (tl, bl, tr, br) so pills never drift into a
      neighboring box or appear swapped with an adjacent ROI.
    - Tiny boxes (e.g. ShellLamp discs) prefer neatly staggered RIGHT-offset positions
      with leader lines so adjacent discs are never covered.
    """
    bw = bx1 - bx0
    bh = by1 - by0
    cy = (by0 + by1) // 2

    if is_tiny:
        candidates = [
            (bx1 + 18, cy - pill_h // 2),
            (bx1 + 18, cy - pill_h // 2 + 18),
            (bx1 + 18, cy - pill_h // 2 - 18),
            (bx1 + 18, cy - pill_h // 2 + 36),
            (bx1 + 18, cy - pill_h // 2 - 36),
            (bx1 + 18, cy - pill_h // 2 - 54),
            (bx0 - pill_w - 18, cy - pill_h // 2),
            (bx0 - pill_w - 18, cy - pill_h // 2 + 18),
            (bx0 - pill_w - 18, cy - pill_h // 2 - 18),
            (bx0 - pill_w - 18, cy - pill_h // 2 - 36),
            (bx0 - pill_w - 18, cy - pill_h // 2 - 54),
            (bx1 + 52, cy - pill_h // 2 - 18),
            (bx1 + 52, cy - pill_h // 2 - 36),
            (bx1 + 52, cy - pill_h // 2 - 54),
            (bx1 + 52, cy - pill_h // 2),
            (bx1 + 52, cy - pill_h // 2 + 20),
        ]
    elif bw >= pill_w + 10 and bh >= pill_h + 10:
        # Large box: stay INSIDE its own bounds first!
        candidates = [
            (bx0 + 4, by0 + 4),
            (bx1 - pill_w - 4, by0 + 4),
            (bx0 + 4, by1 - pill_h - 4),
            (bx1 - pill_w - 4, by1 - pill_h - 4),
            ((bx0 + bx1 - pill_w) // 2, by0 + 4),
            ((bx0 + bx1 - pill_w) // 2, by1 - pill_h - 4),
            (bx0 + 4, by0 + 26),
            (bx1 - pill_w - 4, by0 + 26),
            (bx0 + 4, by1 - pill_h - 26),
            (bx1 - pill_w - 4, by1 - pill_h - 26),
            (bx0, by0 - pill_h - 4),
            (bx0, by1 + 4),
        ]
    else:
        # Medium box: prefer directly above/below aligned with box, then side offsets
        candidates = [
            (bx0, by0 - pill_h - 4),
            (bx0, by1 + 4),
            (bx1 - pill_w, by0 - pill_h - 4),
            (bx1 - pill_w, by1 + 4),
            (bx1 + 6, by0),
            (bx0 - pill_w - 6, by0),
            (bx1 + 6, cy - pill_h // 2),
            (bx0 - pill_w - 6, cy - pill_h // 2),
            (bx0 + 3, by0 + 3),
        ]

    for px, py in candidates:
        px = max(4, min(vp_w - pill_w - 4, px))
        py = max(4, min(vp_h - pill_h - 4, py))
        cand = (px, py, px + pill_w, py + pill_h)
        if not any(rects_overlap(cand, occ) for occ in occupied):
            occupied.append(cand)
            return cand

    if not allow_fallback:
        return None

    # Fallback scan near box center
    for radius in range(20, 140, 18):
        for dx, dy in ((radius, 0), (0, radius), (-radius, 0), (0, -radius), (radius, radius), (-radius, radius)):
            px = max(4, min(vp_w - pill_w - 4, bx0 + dx))
            py = max(4, min(vp_h - pill_h - 4, by0 + dy))
            cand = (px, py, px + pill_w, py + pill_h)
            if not any(rects_overlap(cand, occ) for occ in occupied):
                occupied.append(cand)
                return cand

    px = max(4, min(vp_w - pill_w - 4, bx0))
    py = max(4, min(vp_h - pill_h - 4, by0))
    cand = (px, py, px + pill_w, py + pill_h)
    occupied.append(cand)
    return cand


def wrap_text(draw: ImageDraw.ImageDraw, text: str, font: ImageFont.FreeTypeFont, max_w: int) -> list[str]:
    words = text.split()
    lines: list[str] = []
    cur = ""
    for w in words:
        trial = f"{cur} {w}".strip()
        bbox = draw.textbbox((0, 0), trial, font=font)
        if bbox[2] - bbox[0] <= max_w or not cur:
            cur = trial
        else:
            lines.append(cur)
            cur = w
    if cur:
        lines.append(cur)
    return lines


def annotate_viewport(
    base_img: Image.Image,
    rois: list[dict[str, Any]],
    roi_categories: dict[str, dict[str, str]],
    pill_font: ImageFont.FreeTypeFont,
    corner_stamp: str | None = None,
) -> Image.Image:
    vp = base_img.convert("RGB").resize((IMG_W, IMG_H), Image.Resampling.LANCZOS)
    overlay = Image.new("RGBA", (IMG_W, IMG_H), (0, 0, 0, 0))
    odraw = ImageDraw.Draw(overlay)

    ordered = sorted(
        rois,
        key=lambda r: (r["bbox"][2] - r["bbox"][0]) * (r["bbox"][3] - r["bbox"][1]),
        reverse=True,
    )
    for roi in ordered:
        rgb = hex_to_rgb(roi_categories[roi["category"]]["color_hex"])
        x0 = int(round(roi["bbox"][0] * (IMG_W - 1)))
        y0 = int(round(roi["bbox"][1] * (IMG_H - 1)))
        x1 = int(round(roi["bbox"][2] * (IMG_W - 1)))
        y1 = int(round(roi["bbox"][3] * (IMG_H - 1)))
        fill_alpha = 24 if roi["category"] == "window_artifact_or_occlusion" else 14
        odraw.rectangle([x0, y0, x1, y1], fill=(rgb[0], rgb[1], rgb[2], fill_alpha))

        if "sub_bbox" in roi:
            sx0 = int(round(roi["sub_bbox"][0] * (IMG_W - 1)))
            sy0 = int(round(roi["sub_bbox"][1] * (IMG_H - 1)))
            sx1 = int(round(roi["sub_bbox"][2] * (IMG_W - 1)))
            sy1 = int(round(roi["sub_bbox"][3] * (IMG_H - 1)))
            draw_dashed_rect(odraw, (sx0, sy0, sx1, sy1), (rgb[0], rgb[1], rgb[2], 195), width=1, dash=6, gap=4)

    vp = Image.alpha_composite(vp.convert("RGBA"), overlay).convert("RGB")
    draw = ImageDraw.Draw(vp)

    # Crisp outlines + record tiny boxes as protected regions so pills never cover tiny discs
    occupied: list[tuple[int, int, int, int]] = []
    for roi in ordered:
        rgb = hex_to_rgb(roi_categories[roi["category"]]["color_hex"])
        x0 = int(round(roi["bbox"][0] * (IMG_W - 1)))
        y0 = int(round(roi["bbox"][1] * (IMG_H - 1)))
        x1 = int(round(roi["bbox"][2] * (IMG_W - 1)))
        y1 = int(round(roi["bbox"][3] * (IMG_H - 1)))
        if roi["category"] == "hotspot_or_emissive":
            draw_dashed_rect(draw, (x0, y0, x1, y1), rgb, width=2, dash=8, gap=4)
        else:
            draw.rectangle([x0, y0, x1, y1], outline=rgb, width=2)
        if (x1 - x0) <= 28 or (y1 - y0) <= 24:
            occupied.append((max(0, x0 - 3), max(0, y0 - 3), min(IMG_W, x1 + 3), min(IMG_H, y1 + 3)))

    if corner_stamp:
        tb = draw.textbbox((0, 0), corner_stamp, font=pill_font)
        cw = (tb[2] - tb[0]) + 12
        ch = (tb[3] - tb[1]) + 8
        cbox = (IMG_W - cw - 6, IMG_H - ch - 6, IMG_W - 6, IMG_H - 6)
        draw.rectangle(cbox, fill=(10, 14, 22), outline=(148, 163, 184), width=1)
        draw.text((cbox[0] + 6, cbox[1] + 3), corner_stamp, font=pill_font, fill=(226, 232, 240))
        occupied.append(cbox)

    # Place tiny boxes first (ordered top-to-bottom so F1..F4 stay monotonic), then smaller boxes
    pill_order = sorted(
        rois,
        key=lambda r: (
            0 if ((r["bbox"][2] - r["bbox"][0]) * (IMG_W - 1) <= 28 or (r["bbox"][3] - r["bbox"][1]) * (IMG_H - 1) <= 24) else 1,
            r["bbox"][1] if ((r["bbox"][2] - r["bbox"][0]) * (IMG_W - 1) <= 28 or (r["bbox"][3] - r["bbox"][1]) * (IMG_H - 1) <= 24) else (r["bbox"][2] - r["bbox"][0]) * (r["bbox"][3] - r["bbox"][1]),
            r["bbox"][0],
        ),
    )
    for roi in pill_order:
        rgb = hex_to_rgb(roi_categories[roi["category"]]["color_hex"])
        x0 = int(round(roi["bbox"][0] * (IMG_W - 1)))
        y0 = int(round(roi["bbox"][1] * (IMG_H - 1)))
        x1 = int(round(roi["bbox"][2] * (IMG_W - 1)))
        y1 = int(round(roi["bbox"][3] * (IMG_H - 1)))
        is_tiny = (x1 - x0) <= 28 or (y1 - y0) <= 24
        label = roi["short_label"]
        tb = draw.textbbox((0, 0), label, font=pill_font)
        pw = (tb[2] - tb[0]) + 10
        ph = (tb[3] - tb[1]) + 6
        rid = roi.get("roi_id", "")
        if rid == "22OLD_G1":
            # Tuck clearly left of the slit in lower dark area (below O1, clear of O1/O3 borders)
            px0 = max(4, x0 - pw - 16)
            py0 = max(4, min(IMG_H - ph - 4, y1 - ph - 42))
            placed = (px0, py0, px0 + pw, py0 + ph)
            occupied.append(placed)
        elif rid == "22OLD_O3":
            # Place top-right inside O3, well clear of G1's right border
            px0 = max(4, min(IMG_W - pw - 4, x1 - pw - 8))
            py0 = max(4, min(IMG_H - ph - 4, y0 + 6))
            placed = (px0, py0, px0 + pw, py0 + ph)
            occupied.append(placed)
        elif rid in ("21_F1", "21_F2", "21_F3", "21_F4"):
            idx = int(rid[-1]) - 1
            # Clean monotonic top-to-bottom stack right of canopy discs (F1 -> F2 -> F3 -> F4)
            px0 = min(IMG_W - pw - 4, int(round(0.552 * (IMG_W - 1))))
            py0 = 78 + idx * (ph + 4)
            placed = (px0, py0, px0 + pw, py0 + ph)
            occupied.append(placed)
        else:
            placed = place_pill(x0, y0, x1, y1, pw, ph, IMG_W, IMG_H, occupied, is_tiny=is_tiny)
        assert placed is not None
        px0, py0, px1, py1 = placed

        # Draw subtle leader line from edge of box to edge of pill when displaced
        if not rects_overlap((x0, y0, x1, y1), (px0, py0, px1, py1), pad=4):
            bcx, bcy = (x0 + x1) // 2, (y0 + y1) // 2
            lx_start = x1 if px0 > x1 else (x0 if px1 < x0 else bcx)
            ly_start = (py0 + py1) // 2 if (y0 <= (py0 + py1) // 2 <= y1 and (px0 > x1 or px1 < x0)) else (bcy if (px0 > x1 or px1 < x0) else (y0 if py1 < y0 else y1))
            lx_end = px0 if px0 > x1 else (px1 if px1 < x0 else (px0 + px1) // 2)
            ly_end = (py0 + py1) // 2
            draw.line([(lx_start, ly_start), (lx_end, ly_end)], fill=rgb, width=1)

        draw.rectangle([px0, py0, px1, py1], fill=(10, 14, 22), outline=rgb, width=1)
        draw.text((px0 + 5, py0 + 2), label, font=pill_font, fill=rgb)

    return vp


def render_empty_slot_viewport(
    slot_title: str,
    subtitle: str,
    bullet_lines: list[str],
    guide_rois: list[dict[str, Any]],
    roi_categories: dict[str, dict[str, str]],
    fonts: dict[str, ImageFont.FreeTypeFont],
    use_mirrored_x: bool = False,
) -> Image.Image:
    vp = Image.new("RGB", (IMG_W, IMG_H), EMPTY_SLOT_BG)
    draw = ImageDraw.Draw(vp)

    # Subtle 10% normalized inspection grid
    for i in range(1, 10):
        gx = int(round(IMG_W * i / 10.0))
        gy = int(round(IMG_H * i / 10.0))
        draw.line([(gx, 0), (gx, IMG_H)], fill=(25, 34, 50), width=1)
        draw.line([(0, gy), (IMG_W, gy)], fill=(25, 34, 50), width=1)

    # Centered modal card coordinates (pre-reserved so ghost labels NEVER overlap/clip into it)
    box_w, box_h = 626, 218
    cx0 = (IMG_W - box_w) // 2
    cy0 = (IMG_H - box_h) // 2
    modal_rect = (cx0 - 4, cy0 - 4, cx0 + box_w + 4, cy0 + box_h + 4)

    # Draw dashed ROI guides first
    for roi in guide_rois:
        rgb = hex_to_rgb(roi_categories[roi["category"]]["color_hex"])
        muted = (int(rgb[0] * 0.58), int(rgb[1] * 0.58), int(rgb[2] * 0.58))
        box = roi.get("ue_mirrored_x_hint", roi["bbox"]) if use_mirrored_x else roi["bbox"]
        x0 = int(round(box[0] * (IMG_W - 1)))
        y0 = int(round(box[1] * (IMG_H - 1)))
        x1 = int(round(box[2] * (IMG_W - 1)))
        y1 = int(round(box[3] * (IMG_H - 1)))
        draw_dashed_rect(draw, (x0, y0, x1, y1), muted, width=1, dash=6, gap=5)

    # Place non-overlapping ghost labels strictly OUTSIDE the centered modal card
    occupied: list[tuple[int, int, int, int]] = [modal_rect]
    for roi in guide_rois:
        rgb = hex_to_rgb(roi_categories[roi["category"]]["color_hex"])
        muted_fg = (min(255, int(rgb[0] * 0.78 + 30)), min(255, int(rgb[1] * 0.78 + 30)), min(255, int(rgb[2] * 0.78 + 30)))
        muted_bd = (int(rgb[0] * 0.55), int(rgb[1] * 0.55), int(rgb[2] * 0.55))
        box = roi.get("ue_mirrored_x_hint", roi["bbox"]) if use_mirrored_x else roi["bbox"]
        x0 = int(round(box[0] * (IMG_W - 1)))
        y0 = int(round(box[1] * (IMG_H - 1)))
        x1 = int(round(box[2] * (IMG_W - 1)))
        y1 = int(round(box[3] * (IMG_H - 1)))
        is_tiny = (x1 - x0) <= 28 or (y1 - y0) <= 24
        label = roi["short_label"]
        tb = draw.textbbox((0, 0), label, font=fonts["mono_xs"])
        pw = (tb[2] - tb[0]) + 8
        ph = (tb[3] - tb[1]) + 4
        placed = place_pill(x0, y0, x1, y1, pw, ph, IMG_W, IMG_H, occupied, is_tiny=is_tiny, allow_fallback=False)
        if placed is not None:
            px0, py0, px1, py1 = placed
            draw.rectangle([px0, py0, px1, py1], fill=(14, 20, 32), outline=muted_bd, width=1)
            draw.text((px0 + 4, py0 + 1), label, font=fonts["mono_xs"], fill=muted_fg)

    # Dashed outer slot border
    draw_dashed_rect(draw, (6, 6, IMG_W - 7, IMG_H - 7), (71, 85, 105), width=2, dash=10, gap=6)

    # Centered semi-opaque status card
    draw.rectangle([cx0, cy0, cx0 + box_w, cy0 + box_h], fill=(12, 18, 30), outline=(56, 189, 248), width=2)
    draw.text((cx0 + 16, cy0 + 13), slot_title, font=fonts["sans_bold_14"], fill=(125, 211, 252))
    draw.text((cx0 + 16, cy0 + 36), subtitle, font=fonts["mono_11"], fill=(226, 232, 240))
    draw.line([(cx0 + 16, cy0 + 56), (cx0 + box_w - 16, cy0 + 56)], fill=(38, 53, 74), width=1)

    y = cy0 + 64
    for b in bullet_lines:
        wrapped = wrap_text(draw, b, fonts["sans_12"], box_w - 44)
        for idx, line in enumerate(wrapped):
            if y < cy0 + box_h - 14:
                prefix = "- " if idx == 0 else "  "
                draw.text((cx0 + 16, y), prefix + line, font=fonts["sans_12"], fill=(203, 213, 225))
                y += 17

    return vp


def render_missing_panel_viewport(
    title: str,
    badge_line: str,
    lines: list[str],
    fonts: dict[str, ImageFont.FreeTypeFont],
) -> Image.Image:
    vp = Image.new("RGB", (IMG_W, IMG_H), MISSING_BG)
    draw = ImageDraw.Draw(vp)

    for offset in range(-IMG_H, IMG_W, 28):
        draw.line([(offset, 0), (offset + IMG_H, IMG_H)], fill=(45, 29, 20), width=1)

    draw_dashed_rect(draw, (8, 8, IMG_W - 9, IMG_H - 9), (217, 119, 6), width=2, dash=10, gap=6)
    pad = 24
    draw.rectangle([pad, pad, IMG_W - pad, IMG_H - pad], fill=(24, 17, 13), outline=(245, 158, 11), width=2)
    draw.text((pad + 18, pad + 18), title, font=fonts["sans_bold_16"], fill=(253, 224, 71))
    draw.text((pad + 18, pad + 44), badge_line, font=fonts["mono_bold_12"], fill=(251, 191, 36))
    draw.line([(pad + 18, pad + 68), (IMG_W - pad - 18, pad + 68)], fill=(120, 53, 15), width=1)

    y = pad + 82
    for entry in lines:
        for wrapped in wrap_text(draw, entry, fonts["sans_13"], IMG_W - 2 * pad - 42):
            if y < IMG_H - pad - 18:
                draw.text((pad + 18, y), wrapped, font=fonts["sans_13"], fill=(254, 243, 199))
                y += 20
        y += 6

    return vp


def render_controls_panel_viewport(
    title: str,
    sections: list[tuple[str, list[str]]],
    fonts: dict[str, ImageFont.FreeTypeFont],
) -> Image.Image:
    vp = Image.new("RGB", (IMG_W, IMG_H), (14, 20, 31))
    draw = ImageDraw.Draw(vp)
    draw.rectangle([0, 0, IMG_W - 1, IMG_H - 1], outline=(71, 85, 105), width=2)
    draw.text((16, 12), title, font=fonts["sans_bold_14"], fill=(248, 250, 252))
    draw.line([(16, 34), (IMG_W - 16, 34)], fill=(51, 65, 85), width=1)

    y = 42
    max_text_w = IMG_W - 56
    for sec_title, items in sections:
        draw.text((16, y), sec_title, font=fonts["mono_bold_11"], fill=(56, 189, 248))
        y += 17
        for item in items:
            wrapped = wrap_text(draw, item, fonts["sans_11"], max_text_w)
            for idx, line in enumerate(wrapped):
                if y < IMG_H - 14:
                    if idx == 0:
                        draw.text((18, y), "•", font=fonts["sans_11"], fill=(125, 211, 252))
                    draw.text((30, y), line, font=fonts["sans_11"], fill=(203, 213, 225))
                    y += 15
        y += 6

    return vp


def draw_card(
    canvas: Image.Image,
    x: int,
    y: int,
    badge_text: str,
    badge_style_key: str,
    viewport_img: Image.Image,
    footer_lines: list[tuple[str, tuple[int, int, int], str]],
    fonts: dict[str, ImageFont.FreeTypeFont],
) -> None:
    draw = ImageDraw.Draw(canvas)
    draw.rectangle([x, y, x + CARD_W, y + CARD_H], fill=CARD_BG, outline=CARD_BORDER, width=1)

    bg_b, fg_b = BADGE_STYLES[badge_style_key]
    draw.rectangle([x + 1, y + 1, x + CARD_W - 1, y + BADGE_H], fill=bg_b)
    draw.text((x + 12, y + 7), badge_text, font=fonts["mono_bold_12"], fill=fg_b)

    canvas.paste(viewport_img, (x + INNER_PAD, y + BADGE_H + INNER_PAD))

    fy = y + BADGE_H + INNER_PAD + IMG_H + 6
    for text, color, font_key in footer_lines:
        draw.text((x + 10, fy), text, font=fonts[font_key], fill=color)
        fy += 17 if font_key.startswith("mono") else 18


def short_prov_path(path_str: str) -> str:
    prefix = "docs/playtests/"
    return path_str[len(prefix):] if path_str.startswith(prefix) else path_str


def format_roi_all(rois: list[dict[str, Any]], max_chars: int = 122) -> list[str]:
    """Format EVERY ROI without silent truncation into compact 3-decimal lines."""
    parts = []
    for r in rois:
        short_id = r["short_label"].split()[0]
        b = r["bbox"]
        parts.append(f"{short_id}[{b[0]:.3f},{b[1]:.3f},{b[2]:.3f},{b[3]:.3f}]")
    lines: list[str] = []
    cur = "ROIs:"
    for p in parts:
        trial = f"{cur} {p}"
        if len(trial) <= max_chars or cur == "ROIs:":
            cur = trial
        else:
            lines.append(cur)
            cur = f"      {p}"
    if cur:
        lines.append(cur)
    return lines


def maybe_load_fresh_image(fresh_dir: Path | None, view_id: str) -> Image.Image | None:
    if fresh_dir is None or not fresh_dir.is_dir():
        return None
    for ext in (".png", ".jpg", ".jpeg"):
        candidates = sorted(fresh_dir.glob(f"*{view_id}*{ext}"))
        if candidates:
            with Image.open(candidates[0]) as im:
                return im.convert("RGB")
    return None


def build_sheet(
    checklist: dict[str, Any],
    repo_root: Path,
    output_path: Path,
    fresh_default_dir: Path | None = None,
    fresh_flat_dir: Path | None = None,
    fresh_painted_dir: Path | None = None,
) -> Path:
    fonts = {
        "title": load_font(FONT_SANS_BOLD, 28),
        "subtitle": load_font(FONT_SANS_REG, 15),
        "section": load_font(FONT_SANS_BOLD, 18),
        "row_title": load_font(FONT_SANS_BOLD, 16),
        "sans_bold_16": load_font(FONT_SANS_BOLD, 16),
        "sans_bold_15": load_font(FONT_SANS_BOLD, 15),
        "sans_bold_14": load_font(FONT_SANS_BOLD, 14),
        "sans_13": load_font(FONT_SANS_REG, 13),
        "sans_12": load_font(FONT_SANS_REG, 12),
        "sans_11": load_font(FONT_SANS_REG, 11),
        "mono_bold_12": load_font(FONT_MONO_BOLD, 12),
        "mono_bold_11": load_font(FONT_MONO_BOLD, 11),
        "mono_12": load_font(FONT_MONO_REG, 12),
        "mono_11": load_font(FONT_MONO_REG, 11),
        "mono_10": load_font(FONT_MONO_REG, 10),
        "mono_xs": load_font(FONT_MONO_BOLD, 10),
        "pill": load_font(FONT_MONO_BOLD, 11),
    }

    inv = {item["id"]: item for item in checklist["provenance_inventory"]}
    views = {v["view_id"]: v for v in checklist["views"]}
    roi_cats = checklist["roi_categories"]

    total_h = (
        HEADER_H
        + 4 * SECTION_H
        + 9 * ROW_TOTAL_H
        + BOTTOM_FOOTER_H
        + 32
    )
    canvas = Image.new("RGB", (CANVAS_W, total_h), BG_COLOR)
    draw = ImageDraw.Draw(canvas)

    # ---- HEADER BANNER ----
    draw.rectangle([0, 0, CANVAS_W, HEADER_H], fill=(15, 23, 38))
    draw.line([(0, HEADER_H - 1), (CANVAS_W, HEADER_H - 1)], fill=(56, 189, 248), width=2)
    draw.text(
        (MARGIN_X, 18),
        "KEEL OFFLINE VISUAL COMPARISON GUIDE — ANNOTATED REFERENCE SHEET FOR QA (t_97bce31f)",
        font=fonts["title"],
        fill=(248, 250, 252),
    )
    prov = checklist["provenance"]
    draw.text(
        (MARGIN_X, 58),
        f"Prepared by {prov['prepared_by']} ({prov['prep_task_id']}) on branch {prov['branch']} @ {prov['base_commit'][:12]}  |  "
        "Provenance root: docs/playtests/  |  Camera source: ShieldbreakSelfTest.cpp",
        font=fonts["subtitle"],
        fill=(186, 204, 228),
    )
    draw.rectangle([MARGIN_X, 88, CANVAS_W - MARGIN_X, 124], fill=(42, 18, 24), outline=(244, 63, 94), width=1)
    draw.text(
        (MARGIN_X + 14, 98),
        "STRICT EVIDENCE BOUNDARY: OFFLINE PREPARATION ONLY — NO FRESH UNREAL CAPTURES, NO FPS VERDICT, NO SIGNOFF. "
        "Historical 1280x720 UE stills (f1f7da8) and Authored 1600x900 Blender Cycles targets (ad69b9ab) are explicitly labeled; "
        "fresh c91559ef slots remain EMPTY.",
        font=fonts["mono_bold_11"],
        fill=(254, 205, 211),
    )

    # ROI color legend pills (dashed yellow border for hotspot_or_emissive to match overlays)
    lx = MARGIN_X
    ly = 140
    draw.text((lx, ly + 5), "ROI LEGEND:", font=fonts["mono_bold_12"], fill=TEXT_MUTED)
    lx += 108
    for cat_key, cat in roi_cats.items():
        rgb = hex_to_rgb(cat["color_hex"])
        label = f"{cat['short_tag']}: {cat['label']}"
        tb = draw.textbbox((0, 0), label, font=fonts["mono_11"])
        pw = (tb[2] - tb[0]) + 28
        draw.rectangle([lx, ly, lx + pw, ly + 28], fill=(19, 26, 38))
        if cat_key == "hotspot_or_emissive":
            draw_dashed_rect(draw, (lx, ly, lx + pw, ly + 28), rgb, width=2, dash=6, gap=3)
        else:
            draw.rectangle([lx, ly, lx + pw, ly + 28], outline=rgb, width=2)
        draw.rectangle([lx + 6, ly + 7, lx + 16, ly + 21], fill=rgb)
        draw.text((lx + 22, ly + 7), label, font=fonts["mono_11"], fill=TEXT_PRIMARY)
        lx += pw + 14

    y = HEADER_H + 12

    def draw_section_bar(sec_title: str, sec_note: str) -> None:
        nonlocal y
        draw.rectangle([MARGIN_X, y, CANVAS_W - MARGIN_X, y + SECTION_H - 6], fill=(22, 33, 52), outline=(59, 130, 246), width=1)
        draw.text((MARGIN_X + 14, y + 9), sec_title, font=fonts["section"], fill=(241, 245, 249))
        tb = draw.textbbox((0, 0), sec_note, font=fonts["mono_11"])
        draw.text((CANVAS_W - MARGIN_X - (tb[2] - tb[0]) - 14, y + 14), sec_note, font=fonts["mono_11"], fill=(147, 197, 253))
        y += SECTION_H

    def draw_row_header(title: str, cam_info: str) -> None:
        nonlocal y
        draw.text((MARGIN_X, y + 4), title, font=fonts["row_title"], fill=TEXT_PRIMARY)
        tb = draw.textbbox((0, 0), cam_info, font=fonts["mono_11"])
        draw.text((CANVAS_W - MARGIN_X - (tb[2] - tb[0]), y + 7), cam_info, font=fonts["mono_11"], fill=TEXT_MUTED)
        y += ROW_TITLE_H

    def cam_str(view: dict[str, Any]) -> str:
        c = view["camera"]
        f = [int(v) for v in c["from_cm"]]
        t = [int(v) for v in c["look_at_cm"]]
        return f"SelfTest.cpp:L{c['source_line']} | From ({f[0]},{f[1]},{f[2]}) -> Look ({t[0]},{t[1]},{t[2]}) cm"

    def prov_line(ref: dict[str, Any]) -> str:
        return (
            f"PROV: {short_prov_path(ref['path'])} | {ref['width']}x{ref['height']} | "
            f"{ref['git_commit'][:7]} | sha256:{ref['sha256'][:12]}"
        )

    def col_x(idx: int) -> int:
        return MARGIN_X + idx * (CARD_W + GAP_X)

    # =========================================================================
    # SECTION 1: CANOPY, FIXTURE DISCS, VAULT HOTSPOTS & CONSOLE SCREENS (13/18/21)
    # =========================================================================
    draw_section_bar(
        "SECTION 1 — CANOPY RECESS, 4 FIXTURE DISCS, VAULT HOTSPOT WATCH & CONSOLE 0.06 (VIEWS 13 / 18 / 21)",
        "c6e0009 A/B captures are external (not in repo) | Compare fresh Default vs -SBNoKeelCanopyDepth",
    )

    for vid in ("13_hero_bridge", "18_hero_overwatch", "21_hero_canopy"):
        v = views[vid]
        ref = inv[v["primary_reference_id"]]
        draw_row_header(v["display_name"], cam_str(v))

        with Image.open(repo_root / ref["path"]) as im:
            vp_ref = annotate_viewport(im, v["inspection_regions"], roi_cats, fonts["pill"], corner_stamp=f"HISTORICAL {ref['width']}x{ref['height']}")
        roi_lines = format_roi_all(v["inspection_regions"])
        footer_ref: list[tuple[str, tuple[int, int, int], str]] = [
            (prov_line(ref), TEXT_PRIMARY, "mono_10"),
        ]
        for rl in roi_lines[:3]:
            footer_ref.append((rl, (165, 212, 255), "mono_10"))
        footer_ref.append(("LIMIT: Historical f1f7da8 predates ShellScreen 0.06 & painted-window fallback; use for ROI placement only.", (253, 224, 71), "sans_11"))
        draw_card(canvas, col_x(0), y, f"{ref['source_label']}  |  {ref['width']}x{ref['height']}", "rendered_unreal_historical", vp_ref, footer_ref, fonts)

        # Col 2: Fresh Default slot
        fresh_def = maybe_load_fresh_image(fresh_default_dir, vid)
        if fresh_def is not None:
            vp_def = annotate_viewport(fresh_def, v["inspection_regions"], roi_cats, fonts["pill"], corner_stamp="FRESH DEFAULT")
            badge_def, style_def = f"FRESH CAPTURE — DEFAULT ({fresh_def.width}x{fresh_def.height})", "rendered_unreal_historical"
        else:
            vp_def = render_empty_slot_viewport(
                f"EMPTY SLOT: FRESH c91559ef DEFAULT — {vid}",
                "Expected: 1280x720 UE 5.8  |  CLI: (default, no override)",
                v["qa_pass_criteria"][:4],
                v["inspection_regions"],
                roi_cats,
                fonts,
            )
            badge_def, style_def = "EMPTY SLOT — AWAITING t_97bce31f FRESH DEFAULT (1280x720)", "empty_slot"
        draw_card(
            canvas,
            col_x(1),
            y,
            badge_def,
            style_def,
            vp_def,
            [
                (f"TARGET FILE: {v['fresh_capture_slots'][0]['expected_filename_pattern']}  |  STATUS: {v['fresh_capture_slots'][0]['status']}", TEXT_PRIMARY, "mono_10"),
                ("CHECK: Dark flat recess, all in-frustum ShellLamp discs visible, 0 vault coffer uplight hotspot.", TEXT_MUTED, "sans_11"),
                ("CHECK: Eye-level console screen (S1) dimmed to ShellScreen 0.06 (no white slab); sightlines intact.", TEXT_MUTED, "sans_11"),
                ("LOG CHECK: 'Keel depth: ... 28 lamps.' (47 total Keel lights; -8 spotlights vs c6e0009 default).", (125, 211, 252), "mono_10"),
                ("NOTE: Ghost ROI labels above are de-conflicted outside the modal; full coordinates in JSON.", TEXT_DIM, "mono_10"),
            ],
            fonts,
        )

        # Col 3: Fresh Flat Override slot
        fresh_flat = maybe_load_fresh_image(fresh_flat_dir, vid)
        if fresh_flat is not None:
            vp_flat = annotate_viewport(fresh_flat, v["inspection_regions"], roi_cats, fonts["pill"], corner_stamp="FRESH FLAT")
            badge_flat, style_flat = f"FRESH CAPTURE — -SBNoKeelCanopyDepth ({fresh_flat.width}x{fresh_flat.height})", "rendered_unreal_historical"
        else:
            vp_flat = render_empty_slot_viewport(
                f"EMPTY SLOT: FRESH FLAT CONTROL — {vid}",
                "Expected: 1280x720 UE 5.8  |  CLI: -SBNoKeelCanopyDepth",
                [
                    "Must match Fresh c91559ef Default pixel-for-pixel across canopy, lamps, and vault.",
                    "Optional diagnostic: run -SBKeelCanopyDepth to confirm rejected vault hotspot stays opt-in only.",
                    "Note: c6e0009 accepted flat / rejected default pairs are external (t_af219d3c), not in this repo.",
                    "Disclose untested +X blue-bridge mirror explicitly in t_97bce31f report.",
                ],
                v["inspection_regions"],
                roi_cats,
                fonts,
            )
            badge_flat, style_flat = "EMPTY SLOT — AWAITING t_97bce31f FRESH -SBNoKeelCanopyDepth (1280x720)", "empty_slot"
        draw_card(
            canvas,
            col_x(2),
            y,
            badge_flat,
            style_flat,
            vp_flat,
            [
                (f"TARGET FILE: {v['fresh_capture_slots'][1]['expected_filename_pattern']}  |  STATUS: {v['fresh_capture_slots'][1]['status']}", TEXT_PRIMARY, "mono_10"),
                ("PARITY RULE: Default == -SBNoKeelCanopyDepth (accepted flat canopy is now normal look, eda454f).", TEXT_MUTED, "sans_11"),
                ("OPT-IN DIAG: -SBKeelCanopyDepth restores rejected 4-spot + 2-uplight canopy depth pass if needed.", TEXT_MUTED, "sans_11"),
                ("HISTORICAL CONTRAST: keel_before_* used -SBNoKeelDepth (no canopy; incomparable flat target).", (253, 224, 71), "mono_10"),
                ("MIRROR DISCLOSURE: +X blue-bridge mirror is not captured by red-side cameras 13/18/21.", TEXT_DIM, "mono_10"),
            ],
            fonts,
        )
        y += CARD_H + ROW_GAP_Y

    # =========================================================================
    # SECTION 2: BREACH WINDOWS & PAINTED-FALLBACK PARALLAX PAIR (28 / 29)
    # =========================================================================
    draw_section_bar(
        "SECTION 2 — BREACH WINDOWS & 10 m TRANSLATION PAIR (VIEWS 28 / 29 — SAME ORIENTATION, NO PHOTO ASSETS)",
        "Eliminate moving grey glare disc & cream crescents/wedge | Do NOT require parallax from painted sky",
    )

    for vid in ("28_hero_parallax_a", "29_hero_parallax_b"):
        v = views[vid]
        ref = inv[v["primary_reference_id"]]
        draw_row_header(v["display_name"], cam_str(v))

        with Image.open(repo_root / ref["path"]) as im:
            vp_ref = annotate_viewport(im, v["inspection_regions"], roi_cats, fonts["pill"], corner_stamp=f"PRE-FIX DEFECTS {ref['width']}x{ref['height']}")
        roi_lines = format_roi_all(v["inspection_regions"])
        footer_ref = [(prov_line(ref), TEXT_PRIMARY, "mono_10")]
        for rl in roi_lines[:3]:
            footer_ref.append((rl, (253, 180, 190), "mono_10"))
        footer_ref.append(("DEFECT BASELINE: Red D* boxes mark moving artifacts fixed in 205bf90; P1/P2 are stationary painted sky.", (253, 224, 71), "sans_11"))
        draw_card(canvas, col_x(0), y, f"{ref['source_label']}  |  {ref['width']}x{ref['height']}", "rendered_unreal_historical", vp_ref, footer_ref, fonts)

        # Col 2: Fresh Default Painted Fallback
        fresh_def = maybe_load_fresh_image(fresh_default_dir, vid)
        if fresh_def is not None:
            vp_def = annotate_viewport(fresh_def, v["inspection_regions"], roi_cats, fonts["pill"], corner_stamp="FRESH DEFAULT")
            badge_def, style_def = f"FRESH CAPTURE — DEFAULT ({fresh_def.width}x{fresh_def.height})", "rendered_unreal_historical"
        else:
            vp_def = render_empty_slot_viewport(
                f"EMPTY SLOT: FRESH DEFAULT PAINTED-FALLBACK — {vid}",
                "Expected: 1280x720 UE 5.8  |  CLI: (default, 0 photo assets tracked)",
                v["qa_pass_criteria"],
                v["inspection_regions"],
                roi_cats,
                fonts,
            )
            badge_def, style_def = "EMPTY SLOT — AWAITING t_97bce31f FRESH DEFAULT PAINTED (1280x720)", "empty_slot"
        draw_card(
            canvas,
            col_x(1),
            y,
            badge_def,
            style_def,
            vp_def,
            [
                (f"TARGET FILE: {v['fresh_capture_slots'][0]['expected_filename_pattern']}  |  STATUS: {v['fresh_capture_slots'][0]['status']}", TEXT_PRIMARY, "mono_10"),
                ("CHECK: All red-boxed glare discs, cream crescents, and dark debris wedge are 100% ABSENT.", TEXT_MUTED, "sans_11"),
                ("CHECK: Mullion M1 shifts rightward 28 -> 29; painted planet P1 & moon P2 stay fixed (no parallax req.).", TEXT_MUTED, "sans_11"),
                ("LOG CHECK: 'Keel windows: painted-fallback (M_SB_KeelSpace) (glass=off).'", (125, 211, 252), "mono_10"),
                ("ROOT CAUSE FIXED (205bf90): MI_SB_KeelWindowGlass specular glare + M_SB_KeelDeepSpace debris off.", TEXT_DIM, "mono_10"),
            ],
            fonts,
        )

        # Col 3: Fresh Explicit Painted Control
        fresh_pnt = maybe_load_fresh_image(fresh_painted_dir, vid)
        if fresh_pnt is not None:
            vp_pnt = annotate_viewport(fresh_pnt, v["inspection_regions"], roi_cats, fonts["pill"], corner_stamp="FRESH PAINTED")
            badge_pnt, style_pnt = f"FRESH CAPTURE — PAINTED CONTROL ({fresh_pnt.width}x{fresh_pnt.height})", "rendered_unreal_historical"
        else:
            vp_pnt = render_empty_slot_viewport(
                f"EMPTY SLOT: EXPLICIT PAINTED CONTROL — {vid}",
                "Expected: 1280x720 UE 5.8  |  CLI: -SBKeelPaintedSpace / -SBKeelFlatSpace",
                [
                    "Must match Fresh Default Painted-Fallback identically (M_SB_KeelSpace, WindowGlass=nullptr).",
                    "Zero grey glare discs, zero cream crescents, zero blocky debris wedge.",
                    "Photo parallax (M_SB_KeelPhotoSpace + NASA textures) is UNTESTED without Vincent authorization.",
                    "Optional diagnostic: -SBKeelLegacyDeepSpace keeps legacy debris opt-in with translucent glare off.",
                ],
                v["inspection_regions"],
                roi_cats,
                fonts,
            )
            badge_pnt, style_pnt = "EMPTY SLOT — AWAITING t_97bce31f -SBKeelPaintedSpace / -SBKeelFlatSpace", "empty_slot"
        draw_card(
            canvas,
            col_x(2),
            y,
            badge_pnt,
            style_pnt,
            vp_pnt,
            [
                (f"TARGET FILE: {v['fresh_capture_slots'][1]['expected_filename_pattern']}  |  STATUS: {v['fresh_capture_slots'][1]['status']}", TEXT_PRIMARY, "mono_10"),
                ("PARITY RULE: Default == -SBKeelPaintedSpace == -SBKeelFlatSpace when photo textures are absent.", TEXT_MUTED, "sans_11"),
                ("POLICY: Do NOT download NASA photos or expect celestial parallax from painted M_SB_KeelSpace.", (253, 224, 71), "sans_11"),
                ("PROVENANCE: keel_before_28/29 confirm artifacts persisted under -SBNoKeelDepth before 205bf90.", TEXT_DIM, "mono_10"),
                ("OPT-IN DIAG: -SBKeelLegacyDeepSpace verifies zone-light SetAffectTranslucentLighting(false).", TEXT_DIM, "mono_10"),
            ],
            fonts,
        )
        y += CARD_H + ROW_GAP_Y

    # =========================================================================
    # SECTION 3: BREACH RIB BAY — REVISED 22 / 11 / 30 VS OLD OCCLUDED & AUTHORED
    # =========================================================================
    draw_section_bar(
        "SECTION 3 — BREACH RIB BAY: REVISED 22 / 11 / 30 VS OLD OCCLUDED 22 & AUTHORED BLENDER CYCLES TARGETS",
        "Blender Cycles 1600x900 are AUTHORED targets (NOT UE QA renders) & horizontally X-mirrored (x_ue ~= 1 - x_bl)",
    )

    # Row 3a: View 22
    v22 = views["22_hero_ribs"]
    old22 = inv[v22["incomparable_historical_reference_id"]]
    auth22 = inv[v22["primary_reference_id"]]
    draw_row_header(v22["display_name"], cam_str(v22))

    with Image.open(repo_root / old22["path"]) as im:
        vp_old22 = annotate_viewport(im, v22["legacy_occluded_regions"], roi_cats, fonts["pill"], corner_stamp="INCOMPARABLE LEGACY 22")
    old22_rois = format_roi_all(v22["legacy_occluded_regions"])
    draw_card(
        canvas,
        col_x(0),
        y,
        f"RENDERED — UE 5.8 LEGACY OCCLUDED (INCOMPARABLE)  |  {old22['width']}x{old22['height']}",
        "rendered_unreal_occluded",
        vp_old22,
        [
            (prov_line(old22), TEXT_PRIMARY, "mono_10"),
            (old22_rois[0], (253, 180, 190), "mono_10"),
            ("LEGACY CAM (f1f7da8/c6e0009): (-2000,2300,250)->(0,2700,1250) sat 25 cm INSIDE TallColumn_400x300x1500.", (253, 164, 175), "sans_11"),
            ("2nd OLDER 22 (81f21a2, NOT PORTED): (-550,2200,170)->(0,2600,1150) — no still checked into this repo.", (253, 224, 71), "sans_11"),
            ("INCOMPARABLE: Never compare pixels or FPS against revised c91559ef View 22 (-580,2400,180)->(1250,2920,880).", (254, 202, 202), "mono_10"),
        ],
        fonts,
    )

    with Image.open(repo_root / auth22["path"]) as im:
        vp_auth22 = annotate_viewport(im, v22["inspection_regions"], roi_cats, fonts["pill"], corner_stamp="AUTHORED CYCLES 1600x900 (X-MIRROR)")
    roi_22_lines = format_roi_all(v22["inspection_regions"])
    footer_auth22 = [(prov_line(auth22), TEXT_PRIMARY, "mono_10")]
    for rl in roi_22_lines[:2]:
        footer_auth22.append((rl, (216, 180, 254), "mono_10"))
    footer_auth22.append(("DISAMBIGUATION: TornRibs (R1/R2) hang from ceiling (7.14 m tip); TallColumn (C1) touches floor.", TEXT_MUTED, "sans_11"))
    footer_auth22.append(("CHIRALITY: X mirrored in Unreal (x_ue ~= 1-x_bl); low-tri 6,360 TornRib / 2,212 CatwalkTruss, 0 Breach lights.", (253, 224, 71), "mono_10"))
    draw_card(
        canvas,
        col_x(1),
        y,
        f"{auth22['source_label']}  |  {auth22['width']}x{auth22['height']}  |  NOT UNREAL QA",
        "authored_blender_cycles",
        vp_auth22,
        footer_auth22,
        fonts,
    )

    fresh_22 = maybe_load_fresh_image(fresh_default_dir, "22_hero_ribs")
    if fresh_22 is not None:
        vp_f22 = annotate_viewport(fresh_22, [], roi_cats, fonts["pill"], corner_stamp="FRESH REVISED 22")
        b22, s22 = f"FRESH CAPTURE — REVISED 22 ({fresh_22.width}x{fresh_22.height})", "rendered_unreal_historical"
    else:
        vp_f22 = render_empty_slot_viewport(
            "EMPTY SLOT: FRESH REVISED 22_hero_ribs (X-MIRRORED GUIDES)",
            "Expected: 1280x720 UE 5.8  |  Cam: (-580,2400,180) -> (1250,2920,880)",
            v22["qa_pass_criteria"],
            v22["inspection_regions"],
            roi_cats,
            fonts,
            use_mirrored_x=True,
        )
        b22, s22 = "EMPTY SLOT — AWAITING t_97bce31f FRESH REVISED 22_hero_ribs (1280x720)", "empty_slot"
    draw_card(
        canvas,
        col_x(2),
        y,
        b22,
        s22,
        vp_f22,
        [
            (f"TARGET FILE: {v22['fresh_capture_slots'][0]['expected_filename_pattern']}  |  STATUS: {v22['fresh_capture_slots'][0]['status']}", TEXT_PRIMARY, "mono_10"),
            ("NOTE: Dashed guide boxes above are pre-mirrored (x_ue = 1 - x_blender) for Unreal LH Z-up framing.", (125, 211, 252), "sans_11"),
            ("CHECK: Unobstructed floor shot, segmented TornRibs, open CatwalkTruss, clean painted Breach window.", TEXT_MUTED, "sans_11"),
            ("DOCUMENT IN QA: Explicitly contrast revised (-580,2400,180) vs legacy (-2000,2300,250) & 81f21a2 (-550,2200,170).", (253, 224, 71), "mono_10"),
            ("SECONDARY AUTHORED REF: 2026-12-11_keel_breach_ribs/breach_05_hero_closeup.jpg (1600x900, ad69b9a).", TEXT_DIM, "mono_10"),
        ],
        fonts,
    )
    y += CARD_H + ROW_GAP_Y

    # Row 3b: View 11
    v11 = views["11_hero_breach"]
    auth11 = inv[v11["primary_reference_id"]]
    draw_row_header(v11["display_name"], cam_str(v11))

    vp_miss11 = render_missing_panel_viewport(
        "MISSING: NO CHECKED-IN HISTORICAL UNREAL STILL FOR 11_hero_breach",
        "docs/playtests/2026-12-08_keel_canopy_ribs/ omits View 11",
        [
            "Camera 11_hero_breach (-700, 2500, 820) -> (1200, 3600, 1050) already existed in ShieldbreakSelfTest.cpp (L4130), but was NOT archived in 2026-12-08_keel_canopy_ribs/.",
            "External c6e0009 and c19d182 View 11 QA captures from t_edb4e592 are NOT checked into this git repository.",
            "Use the Blender Cycles authored target (center panel, X-mirrored) strictly for geometry/silhouette layout reference, NOT as a rendered Unreal baseline.",
            "Fresh c91559ef 11_hero_breach capture is required in t_97bce31f.",
        ],
        fonts,
    )
    draw_card(
        canvas,
        col_x(0),
        y,
        "MISSING EVIDENCE — NO HISTORICAL UNREAL STILL IN REPO",
        "missing_evidence",
        vp_miss11,
        [
            ("STATUS: missing_historical_unreal_still (11_hero_breach absent from 2026-12-08_keel_canopy_ribs/).", (253, 224, 71), "mono_10"),
            ("DO NOT FABRICATE: Only Blender Cycles authored reference breach_03_view11_matched.jpg exists here.", TEXT_MUTED, "sans_11"),
            ("IMPORTS REQ: SM_SB_Kit_KeelShell_TornRib (6,360 tris) & CatwalkTruss (2,212 tris), Nanite ON.", TEXT_MUTED, "sans_11"),
            ("SECONDARY AUTHORED REF: 2026-12-11_keel_breach_ribs/breach_04_overhead_routing.jpg (1600x900, ad69b9a).", TEXT_DIM, "mono_10"),
            ("NO EXTERNAL FILES ASSUMED: Compare fresh c91559ef against QA archive inside t_97bce31f.", TEXT_DIM, "mono_10"),
        ],
        fonts,
    )

    with Image.open(repo_root / auth11["path"]) as im:
        vp_auth11 = annotate_viewport(im, v11["inspection_regions"], roi_cats, fonts["pill"], corner_stamp="AUTHORED CYCLES 1600x900 (X-MIRROR)")
    roi_11_lines = format_roi_all(v11["inspection_regions"])
    footer_auth11 = [(prov_line(auth11), TEXT_PRIMARY, "mono_10")]
    for rl in roi_11_lines[:2]:
        footer_auth11.append((rl, (216, 180, 254), "mono_10"))
    footer_auth11.append(("DISAMBIGUATION: TornRibs (R1) hang from ceiling; TallCols (C1) touch floor; Truss (T1) & Pickup (P1) below window.", TEXT_MUTED, "sans_11"))
    footer_auth11.append(("CHIRALITY: X mirrored in Unreal (x_ue ~= 1 - x_bl). Cycles AgX != Unreal deferred shading.", (253, 224, 71), "mono_10"))
    draw_card(
        canvas,
        col_x(1),
        y,
        f"{auth11['source_label']}  |  {auth11['width']}x{auth11['height']}  |  NOT UNREAL QA",
        "authored_blender_cycles",
        vp_auth11,
        footer_auth11,
        fonts,
    )

    fresh_11 = maybe_load_fresh_image(fresh_default_dir, "11_hero_breach")
    if fresh_11 is not None:
        vp_f11 = annotate_viewport(fresh_11, [], roi_cats, fonts["pill"], corner_stamp="FRESH VIEW 11")
        b11, s11 = f"FRESH CAPTURE — 11_hero_breach ({fresh_11.width}x{fresh_11.height})", "rendered_unreal_historical"
    else:
        vp_f11 = render_empty_slot_viewport(
            "EMPTY SLOT: FRESH 11_hero_breach (X-MIRRORED GUIDES)",
            "Expected: 1280x720 UE 5.8  |  Cam: (-700,2500,820) -> (1200,3600,1050)",
            v11["qa_pass_criteria"],
            v11["inspection_regions"],
            roi_cats,
            fonts,
            use_mirrored_x=True,
        )
        b11, s11 = "EMPTY SLOT — AWAITING t_97bce31f FRESH 11_hero_breach (1280x720)", "empty_slot"
    draw_card(
        canvas,
        col_x(2),
        y,
        b11,
        s11,
        vp_f11,
        [
            (f"TARGET FILE: {v11['fresh_capture_slots'][0]['expected_filename_pattern']}  |  STATUS: {v11['fresh_capture_slots'][0]['status']}", TEXT_PRIMARY, "mono_10"),
            ("NOTE: Dashed guide boxes above are pre-mirrored (x_ue = 1 - x_blender) for Unreal LH Z-up framing.", (125, 211, 252), "sans_11"),
            ("CHECK: Segmented TornRib silhouette, open CatwalkTruss, pickup readability, zero Breach practical glare.", TEXT_MUTED, "sans_11"),
            ("CHECK: Window (W1) clean M_SB_KeelSpace painted fallback (glass=off).", TEXT_MUTED, "mono_10"),
            ("LIGHT PARITY: 0 extra Breach practical lights / 0 Breach dynamic MIDs retained from ad69b9ab.", TEXT_DIM, "mono_10"),
        ],
        fonts,
    )
    y += CARD_H + ROW_GAP_Y

    # Row 3c: View 30
    v30 = views["30_hero_breach_bridge"]
    auth30 = inv[v30["primary_reference_id"]]
    draw_row_header(v30["display_name"], cam_str(v30))

    vp_miss30 = render_missing_panel_viewport(
        "MISSING: NEW CAMERA 30_hero_breach_bridge (NO PRIOR UNREAL STILL)",
        "Added in c19d182 (2026-12-11) — never captured in 2026-12-08 run",
        [
            "Camera 30_hero_breach_bridge (-3350, 3200, 810) -> (600, 2720, 840) was added in c19d182 (ShieldbreakSelfTest.cpp L4164) to match Blender's Cam_Bridge_Catwalk.",
            "No historical Unreal render of View 30 exists in this repository.",
            "Use breach_02_bridge_catwalk.jpg (center panel, Blender Cycles 1600x900, X-mirrored) as an authored composition target only.",
            "Also archived in 2026-12-11_keel_breach_ribs/: breach_05_hero_closeup.jpg (Blender detail study, no UE camera).",
        ],
        fonts,
    )
    draw_card(
        canvas,
        col_x(0),
        y,
        "MISSING EVIDENCE — NEW CAMERA, NO PRIOR UNREAL STILL",
        "missing_evidence",
        vp_miss30,
        [
            ("STATUS: new_in_c19d182_no_unreal_still (first Unreal capture on c91559ef awaits t_97bce31f).", (253, 224, 71), "mono_10"),
            ("INCOMPARABLE: Do not substitute Blender Cycles 1600x900 render for Unreal 1280x720 QA evidence.", TEXT_MUTED, "sans_11"),
            ("CHECK CLEARANCES: TornRib bottom 7.14 m; CatwalkTruss headroom 5.23 m; door_clearance == 0.", TEXT_MUTED, "sans_11"),
            ("SECONDARY AUTHORED REF: 2026-12-11_keel_breach_ribs/breach_05_hero_closeup.jpg (sha256:1dd3f66b8651).", TEXT_DIM, "mono_10"),
            ("NO FABRICATION: Fresh Unreal View 30 slot remains empty on right.", TEXT_DIM, "mono_10"),
        ],
        fonts,
    )

    with Image.open(repo_root / auth30["path"]) as im:
        vp_auth30 = annotate_viewport(im, v30["inspection_regions"], roi_cats, fonts["pill"], corner_stamp="AUTHORED CYCLES 1600x900 (X-MIRROR)")
    roi_30_lines = format_roi_all(v30["inspection_regions"])
    footer_auth30 = [(prov_line(auth30), TEXT_PRIMARY, "mono_10")]
    for rl in roi_30_lines[:2]:
        footer_auth30.append((rl, (216, 180, 254), "mono_10"))
    footer_auth30.append(("DISAMBIGUATION: TornRib bays (R1) hang from ceiling on right aisle; TallCols (C1) run ceiling-to-floor.", TEXT_MUTED, "sans_11"))
    footer_auth30.append(("CHIRALITY: X mirrored in Unreal (x_ue ~= 1 - x_bl). Cycles lighting != Unreal deferred lighting.", (253, 224, 71), "mono_10"))
    draw_card(
        canvas,
        col_x(1),
        y,
        f"{auth30['source_label']}  |  {auth30['width']}x{auth30['height']}  |  NOT UNREAL QA",
        "authored_blender_cycles",
        vp_auth30,
        footer_auth30,
        fonts,
    )

    fresh_30 = maybe_load_fresh_image(fresh_default_dir, "30_hero_breach_bridge")
    if fresh_30 is not None:
        vp_f30 = annotate_viewport(fresh_30, [], roi_cats, fonts["pill"], corner_stamp="FRESH VIEW 30")
        b30, s30 = f"FRESH CAPTURE — 30_hero_breach_bridge ({fresh_30.width}x{fresh_30.height})", "rendered_unreal_historical"
    else:
        vp_f30 = render_empty_slot_viewport(
            "EMPTY SLOT: FRESH 30_hero_breach_bridge (X-MIRRORED GUIDES)",
            "Expected: 1280x720 UE 5.8  |  Cam: (-3350,3200,810) -> (600,2720,840)",
            v30["qa_pass_criteria"],
            v30["inspection_regions"],
            roi_cats,
            fonts,
            use_mirrored_x=True,
        )
        b30, s30 = "EMPTY SLOT — AWAITING t_97bce31f FRESH 30_hero_breach_bridge (1280x720)", "empty_slot"
    draw_card(
        canvas,
        col_x(2),
        y,
        b30,
        s30,
        vp_f30,
        [
            (f"TARGET FILE: {v30['fresh_capture_slots'][0]['expected_filename_pattern']}  |  STATUS: {v30['fresh_capture_slots'][0]['status']}", TEXT_PRIMARY, "mono_10"),
            ("NOTE: Dashed guide boxes above are pre-mirrored (x_ue = 1 - x_blender) for Unreal LH Z-up framing.", (125, 211, 252), "sans_11"),
            ("CHECK: Catwalk-bridge vista clear, receding TornRibs readable, clean painted north window (W1).", TEXT_MUTED, "sans_11"),
            ("NO FPS CROSS-COMPARE: View 30 is visual inspection only; FPS belongs on controlled fixed-view/4-bot runs.", TEXT_DIM, "mono_10"),
            ("REUSABLE: Pass --fresh-default-dir <dir> after t_97bce31f captures to populate slots cleanly.", TEXT_DIM, "mono_10"),
        ],
        fonts,
    )
    y += CARD_H + ROW_GAP_Y

    # =========================================================================
    # SECTION 4: #25 FOLLOW-UPS (6/25/26/27), MISSING LEDGER & QA CONTROLS
    # =========================================================================
    draw_section_bar(
        "SECTION 4 — #25 FOLLOW-UPS (VIEWS 6 / 25 / 26 / 27), MISSING/INCOMPARABLE LEDGER & QA CONTROLS",
        "Views 25, 26, 27 absent from checked-in stills | Disclose untested mirrors & photo-parallax hold",
    )

    v6 = views["6_hero_deck"]
    ref6 = inv[v6["primary_reference_id"]]
    draw_row_header(
        "#25 Follow-Up Views (6 Archived; 25 / 26 / 27 Missing) & Master QA Control Card",
        f"View 6 Cam ({cam_str(v6)}) | Views 25/26/27 in Middle Card",
    )

    with Image.open(repo_root / ref6["path"]) as im:
        vp_6 = annotate_viewport(im, v6["inspection_regions"], roi_cats, fonts["pill"], corner_stamp=f"HISTORICAL {ref6['width']}x{ref6['height']}")
    roi_6_lines = format_roi_all(v6["inspection_regions"])
    footer_6: list[tuple[str, tuple[int, int, int], str]] = [
        (prov_line(ref6), TEXT_PRIMARY, "mono_10"),
    ]
    for rl in roi_6_lines[:2]:
        footer_6.append((rl, (165, 212, 255), "mono_10"))
    footer_6.append(("#25 CHECK: Girder truss strips (F1) aligned; watch brighter top-left curved strip (H1) & portal (G1).", TEXT_MUTED, "sans_11"))
    footer_6.append(("FRESH SLOT REQ: Keel_default_6_hero_deck.png (1280x720) in t_97bce31f; disclose +X mirror untested.", (125, 211, 252), "mono_10"))
    draw_card(
        canvas,
        col_x(0),
        y,
        f"VIEW 6 — {ref6['source_label']}  |  {ref6['width']}x{ref6['height']}",
        "rendered_unreal_historical",
        vp_6,
        footer_6,
        fonts,
    )

    vp_miss25 = render_missing_panel_viewport(
        "MISSING ARCHIVED STILLS & EMPTY #25 SLOTS (VIEWS 25 / 26 / 27)",
        "Absent from 2026-12-08_keel_canopy_ribs & 2026-12-11_keel_breach_ribs",
        [
            "25_hero_reactor (SelfTest.cpp:L4154): From (120,-2560,170) -> Look (-80,-2950,1250). EMPTY FRESH SLOT: Keel_default_25_hero_reactor.png. Check warm reactor cell lamps & crown vs archived #25 evidence.",
            "26_hero_door_in (SelfTest.cpp:L4157): From (-3850,1650,520) -> Look (-4600,1650,480). EMPTY FRESH SLOT: Keel_default_26_hero_door_in.png. Check red bridge +Y side door clearance inward.",
            "27_hero_door_out (SelfTest.cpp:L4158): From (-4550,1650,520) -> Look (-3600,1650,480). EMPTY FRESH SLOT: Keel_default_27_hero_door_out.png. Check outward clearance beside overwatch stairs.",
            "UNTESTED MIRRORS TO DISCLOSE: Cameras 6, 13, 18, 21, 26, 27 target red (-X) bridge/approach; +X blue-side mirrors and opposite doors are NOT covered by these fixed hero cameras.",
        ],
        fonts,
    )
    draw_card(
        canvas,
        col_x(1),
        y,
        "MISSING EVIDENCE & EMPTY SLOTS — VIEWS 25 / 26 / 27 (#25 RECHECK)",
        "missing_evidence",
        vp_miss25,
        [
            ("STATUS: missing_historical_unreal_still for 25_hero_reactor, 26_hero_door_in, 27_hero_door_out.", (253, 224, 71), "mono_10"),
            ("CHECK IN t_97bce31f: Recheck 6, 25, 26, 27 against archived #25 QA evidence; keep fresh slots 1280x720.", TEXT_MUTED, "sans_11"),
            ("MIRROR DISCLOSURE: Explicitly report untested +X blue bridge canopy/consoles and opposite doors.", TEXT_MUTED, "sans_11"),
            ("INVENTORY COMPLETENESS: All 20 checked-in stills (15 UE historical + 5 Cycles) hashed in JSON.", TEXT_DIM, "mono_10"),
            ("NO FABRICATION: Zero synthetic stills generated here.", (253, 164, 175), "mono_10"),
        ],
        fonts,
    )

    vp_ctrl = render_controls_panel_viewport(
        "t_97bce31f QA CONTROLS, REQUIRED IMPORTS & INCOMPARABILITY RULES",
        [
            (
                "1. REQUIRED IMPORTS & BUILD (exact SHA c91559ef)",
                [
                    "Run Tools\\ImportKeelShell.bat -> SM_SB_Kit_KeelShell_TornRib (6,360 tris), CatwalkTruss (2,212 tris), and log 'updated /Game/Shieldbreak/Art/Materials/MI_SB_ShellScreen' (0.06).",
                    "Run Tools\\BuildEditor.bat. Do NOT download NASA photos or run MakeKeelPhotoSpace.bat.",
                ],
            ),
            (
                "2. EXACT CLI CONTROLS (1280x720 same-camera repeats)",
                [
                    "Canopy (13/18/21): Default == -SBNoKeelCanopyDepth (flat, 28 depth lamps). Opt-in diag: -SBKeelCanopyDepth.",
                    "Windows (28/29): Default == -SBKeelPaintedSpace == -SBKeelFlatSpace (logs 'painted-fallback (M_SB_KeelSpace) (glass=off).'). Opt-in diag: -SBKeelLegacyDeepSpace.",
                ],
            ),
            (
                "3. INCOMPARABLE & UNTESTED GUARDRAILS",
                [
                    "Never cross-compare legacy occluded 22 (-2000,2300,250), 81f21a2 (-550,2200,170), and revised 22 (-580,2400,180).",
                    "Blender Cycles 1600x900 renders (breach_01..05) are authored art targets, NOT Unreal QA renders, and are X-mirrored.",
                    "Photo parallax is UNTESTED without Vincent OK; do not expect parallax from painted sky. Never compare FPS across different cameras; report warmup & smoke failures.",
                ],
            ),
        ],
        fonts,
    )
    draw_card(
        canvas,
        col_x(2),
        y,
        "QA CONTROLS, IMPORTS & INCOMPARABLE EVIDENCE LEDGER",
        "controls_card",
        vp_ctrl,
        [
            ("CHECKLIST JSON: docs/playtests/keel_visual_reference/keel_visual_checklist.json (20 stills hashed).", (125, 211, 252), "mono_10"),
            ("GENERATOR: python3 docs/playtests/keel_visual_reference/build_keel_visual_reference.py", TEXT_MUTED, "mono_10"),
            ("VERIFY ONLY: python3 docs/playtests/keel_visual_reference/build_keel_visual_reference.py --verify-only", TEXT_MUTED, "mono_10"),
            ("VALIDATION: Verifies paths, WxH, bytes, SHA-256s, ROI bounds, C++ cameras, & CLI flags.", TEXT_MUTED, "sans_11"),
            ("FPS & SIGNOFF: Deferred exclusively to Windows QA (t_97bce31f) & Lead gate (t_d414fbe4).", (253, 224, 71), "mono_10"),
        ],
        fonts,
    )
    y += CARD_H + ROW_GAP_Y

    # ---- BOTTOM FOOTER ----
    draw.line([(MARGIN_X, y + 4), (CANVAS_W - MARGIN_X, y + 4)], fill=(46, 59, 82), width=1)
    draw.text(
        (MARGIN_X, y + 16),
        "Reproducible artifact generated by docs/playtests/keel_visual_reference/build_keel_visual_reference.py from keel_visual_checklist.json  |  "
        f"Base SHA: {prov['base_commit']}  |  Canvas: {CANVAS_W}x{total_h} px",
        font=fonts["mono_11"],
        fill=TEXT_DIM,
    )

    output_path.parent.mkdir(parents=True, exist_ok=True)
    canvas.save(output_path, format="JPEG", quality=92, subsampling=0, optimize=True)
    return output_path


def main() -> int:
    parser = argparse.ArgumentParser(description="Validate Keel visual checklist and generate annotated reference sheet.")
    parser.add_argument("--checklist", type=Path, default=CHECKLIST_PATH, help="Path to keel_visual_checklist.json")
    parser.add_argument("--output", type=Path, default=DEFAULT_OUTPUT_PATH, help="Output JPEG sheet path")
    parser.add_argument("--verify-only", action="store_true", help="Validate checklist, paths, hashes, and C++ cameras without writing image")
    parser.add_argument("--fresh-default-dir", type=Path, default=None, help="Optional directory of fresh default 1280x720 captures for future QA reuse")
    parser.add_argument("--fresh-flat-dir", type=Path, default=None, help="Optional directory of fresh -SBNoKeelCanopyDepth captures for future QA reuse")
    parser.add_argument("--fresh-painted-dir", type=Path, default=None, help="Optional directory of fresh -SBKeelPaintedSpace captures for future QA reuse")
    args = parser.parse_args()

    checklist = json.loads(args.checklist.read_text(encoding="utf-8"))
    errors, stats = validate_checklist(checklist, REPO_ROOT)
    if errors:
        print("VALIDATION FAILED:", file=sys.stderr)
        for err in errors:
            print(f"  - {err}", file=sys.stderr)
        return 1

    print("VALIDATION PASSED:")
    for k, v in stats.items():
        print(f"  {k}: {v}")

    if args.verify_only:
        if args.output.is_file():
            with Image.open(args.output) as im:
                w, h = im.size
                mode = im.mode
            print(f"EXISTING SHEET VERIFIED: {args.output.relative_to(REPO_ROOT)} ({w}x{h}, {mode}, {args.output.stat().st_size} bytes, sha256={sha256_file(args.output)})")
        return 0

    out = build_sheet(
        checklist,
        REPO_ROOT,
        args.output,
        fresh_default_dir=args.fresh_default_dir,
        fresh_flat_dir=args.fresh_flat_dir,
        fresh_painted_dir=args.fresh_painted_dir,
    )
    with Image.open(out) as reopened:
        reopened.load()
        w, h = reopened.size
        mode = reopened.mode
    out_bytes = out.stat().st_size
    out_sha = sha256_file(out)
    print(f"GENERATED & REOPENED SHEET: {out.relative_to(REPO_ROOT)}")
    print(f"  dimensions: {w}x{h}")
    print(f"  mode: {mode}")
    print(f"  bytes: {out_bytes}")
    print(f"  sha256: {out_sha}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
