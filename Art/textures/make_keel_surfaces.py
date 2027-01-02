"""Bake original, periodic Keel panels offline. Run with Python 3, numpy and Pillow.

RGB = value about 0.5, satin roughness, relief. B reserves the bottom of the range
for shadow gaps and the top for polished shoulders. No alpha or separate normals.
Keep the imported Loop 4 scans intact for -SBNoKeelLoop5Materials.
"""
from pathlib import Path

import numpy as np
from PIL import Image

OUT = Path(__file__).resolve().parents[2] / "Art/Export/Textures"
SIZE = 2048
# Draft in 1024 units. Vary proportions and service pockets by role. Long plates
# interlock at a jog in the joint instead of repeating staggered brick courses.
# (left, top, right, bottom, signed step in right edge, finish offset, access side)
PANELS = {
    "Plate": [(0, 0, 680, 600, 84, 0.04, -1), (680, 0, 1024, 600, 0, -0.05, 0),
              (0, 600, 370, 1024, -52, -0.03, 0), (370, 600, 1024, 1024, 0, 0.01, 1)],
    "Alien": [(0, 0, 310, 1024, 80, -0.05, 0), (310, 0, 1024, 430, 0, 0.04, 1),
              (310, 430, 1024, 840, 0, 0.00, 0), (310, 840, 1024, 1024, 0, -0.04, 0)],
    "Deck": [(0, 0, 560, 1024, -64, 0.02, 0), (560, 0, 1024, 1024, 0, -0.03, 0)],
    "Frame": [(0, 0, 1024, 270, 0, -0.04, 0), (0, 270, 1024, 1024, 0, 0.02, -1)],
}


def noise(rng, width, height):
    """Bicubic interpolation with enough wrapped neighbours for the filter."""
    pad = 2
    values = np.pad(rng.random((height, width), dtype=np.float32), pad, mode="wrap")
    return np.asarray(Image.fromarray(values).resize(
        (SIZE, SIZE), Image.Resampling.BICUBIC, box=(pad, pad, width + pad, height + pad))) - 0.5


def smooth(x):
    t = np.clip(x, 0, 1)
    return t * t * (3 - 2 * t)


def pocket(x, y, half_width, half_height, cut):
    """Positive inside a clipped-corner rectangle."""
    u, v = half_width - np.abs(x), half_height - np.abs(y)
    return np.minimum(np.minimum(u, v), (u + v - cut) * 0.707107)


def bake(surface, panels, seed):
    rng = np.random.default_rng(seed)
    axis = (np.arange(SIZE, dtype=np.float32) + 0.5) * (1024 / SIZE)
    x, y = axis[None, :], axis[:, None]
    finish = np.zeros((SIZE, SIZE), np.float32)
    gap = np.zeros_like(finish)
    lip = np.zeros_like(finish)
    recess = np.zeros_like(finish)
    # Shared vertical boundaries use the same 45-degree dogleg on both plates,
    # including the joint that runs past two shorter plates on the wall sheet.
    edges = {0: x}
    for _, top, right, bottom, step, _, _ in panels:
        edges[right] = x - right
        if step:
            start = (top + bottom - abs(step)) * 0.5
            sign = 1 if step > 0 else -1
            edges[right] = x - right - sign * np.clip(y - start, 0, abs(step))

    def cut_joint(distance, width, depth):
        # Flat-bottomed groove, wide bevel, then a narrow rolled shoulder.
        d = np.abs(distance) / width
        np.maximum(gap, depth * (1 - smooth((d - 1) * 0.55)), out=gap)
        np.maximum(lip, depth * smooth(d - 1.6) * smooth(4.1 - d), out=lip)

    for left, top, right, bottom, _, tone, access in panels:
        u, v = edges[left], -edges[right]
        h = np.minimum(y - top, bottom - y)
        w = np.minimum(u, v)
        inside = (h > 0) & (w > 0)
        finish[inside] = tone
        # Tiny mitred clearance between the chamfers at each corner.
        distance = np.minimum(np.minimum(w, h), (w + h - 13) * 0.707107)
        cut_joint(np.where(inside, np.maximum(distance, 0), 100), 2.0, 1.0)
        if access:
            # Flush service key, with a nested finger pull. Keep most of the plate calm.
            a = (u if access < 0 else v) - 104
            b = y - top - 76
            outline = pocket(a, b, 75, 45, 15)
            cut_joint(outline, 1.3, 0.72)
            recess += 0.095 * smooth(outline / 4)
            cut_joint(pocket(a, b, 38, 6, 5), 1.15, 0.65)
        if surface == "Deck":
            # Narrow anti-slip cuts on the running faces only.
            for offset in (-42, -14, 14, 42):
                cut_joint(pocket(u - 195, y - 248 - offset, 140, 4, 4), 1.0, 0.48)
        # Captive fasteners at the joint ends. Work in local patches to keep the
        # counterbore, head and central drive crisp without full-sheet distance fields.
        for row in (top + 25, bottom - 25):
            for edge in (u - 25, v - 25):
                iy = int(row * SIZE / 1024)
                ix = int(np.argmin(np.abs(edge[0 if len(edge) == 1 else iy])))
                patch = np.s_[iy-22:iy+22, ix-22:ix+22]
                r = np.hypot(x[:, ix-22:ix+22] - axis[ix], y[iy-22:iy+22] - row)
                gap[patch] = 0.8 * smooth(8 - r) * smooth(r - 3.5) + 0.7 * smooth(2.7 - r)
                lip[patch] = 0.95 * smooth(9.5 - r) * smooth(r - 6.8) + 0.6 * smooth(5 - r) * smooth(r - 2)

    # Low contrast brushing, denser in roughness than colour. Keep height quiet
    # between joints so distant specular highlights don't turn into grain.
    cloud = noise(rng, 8, 8)
    brush = noise(rng, 16, 1024)
    grain = noise(rng, 512, 512)
    shoulder = lip * (0.86 + 0.24 * grain)
    detail = 0.50 + finish + 0.055 * cloud + 0.024 * brush + 0.016 * grain - 0.34 * gap + 0.12 * shoulder - recess
    rough = 0.47 - finish + 0.16 * cloud + 0.10 * brush + 0.06 * grain + 0.38 * gap - 0.30 * shoulder + recess
    height = 0.60 + 0.02 * grain - 0.53 * gap + 0.34 * shoulder - recess
    rgb = np.stack((detail, rough, height), axis=-1)
    if not np.isfinite(rgb).all():
        raise ValueError(f"Invalid values in {surface}")
    # Break the alignment between world origin, deck seams and the plate borders.
    return np.roll((np.clip(rgb, 0, 1) * 255 + 0.5).astype(np.uint8), (341, 613), (0, 1))


def main():
    OUT.mkdir(parents=True, exist_ok=True)
    for seed, (surface, panels) in enumerate(PANELS.items(), start=501):
        packed = bake(surface, panels, seed)
        path = OUT / f"T_SB_KeelLoop5{surface}Masks.png"
        Image.fromarray(packed).save(path)
        print(f"{path.name}  {SIZE}x{SIZE}, RGB means {packed.mean(axis=(0, 1)).round(1)}")


if __name__ == "__main__":
    main()
