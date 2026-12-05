"""Keel visual-depth pieces (2026-12-05; Vincent: "We need more visual depth to the map and things created through blender").

Keel's big rooms read flat because nothing stands between the floor and the ceiling grid. These pieces add layered,
overhead structure in the shell kit's style and materials (build_keel_shell_kit.py: glossy purple hull, lilac plates,
violet steel, small blue / amber accents), all visual only and out of the jump space:

  VaultTruss    a curved truss hung across the 40 m hall (y = +-19.7 m, band wall to band wall) under the ceiling: top chord,
                an arched bottom chord (2.7 m deep at mid-span), Warren web struts, a blue vein under the arch, three hanging
                lamp pods with amber lenses, and a moulded corbel at each end that braces into the band wall down to 6 m
                under the ceiling. Pivot: mid-span at the ceiling's underside (Z down). Lowest point 3.45 m under the ceiling.
  CableDrape    three sagging cables between two trusses, authored for a 10 m span (scaled along X in game).
                Pivot: span centre at the attachment height.
  CatwalkTruss  a 4 m segment of truss under the Breach catwalk (5 m wide): two girders, a crossbeam, braces and a blue
                under-glow. Pivot: segment centre at the catwalk's underside; hangs 95 cm.

Names use the shell prefix (SM_SB_Kit_KeelShell_*) so Tools/ImportKeelShell.bat imports them, turns Nanite on and binds
the shell palette instances. Placement: AShieldbreakArena::BuildKeelDepth.

Run after the shell kit (Tools/BuildKeelShell.ps1 runs both):
  blender --background --factory-startup --python Art/blender/build_keel_depth.py   (or: python build_keel_depth.py)
"""
import math
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import bpy  # noqa: E402,F401
import bmesh  # noqa: E402
from mathutils import Vector  # noqa: E402

import sb_kit  # noqa: E402
import build_keel_shell_kit as kit  # noqa: E402

WALL_Y = 1970.0          # band wall faces (walls at y = +-2000, 60 cm thick)
CHORD_END = 1700.0       # where the arched chord meets the corbels
ARCH_TOP, ARCH_MID = -110.0, -270.0


def section_rect(c, side, up, w, h):
    """Rectangle (4 points) centred on c, w along `side`, h along `up`."""
    return [c - side * w / 2 - up * h / 2, c + side * w / 2 - up * h / 2, c + side * w / 2 + up * h / 2, c - side * w / 2 + up * h / 2]


def sweep(name, path, w, h, mat, side=Vector((1, 0, 0)), bevel=0.0):
    """A rectangular member along a 3D polyline; sections stay square to the path in the plane holding `side`."""
    sections = []
    for i, p in enumerate(path):
        a = path[max(i - 1, 0)]
        b = path[min(i + 1, len(path) - 1)]
        t = (b - a).normalized()
        up = t.cross(side).normalized()
        if up.z < 0:
            up = -up
        sections.append(section_rect(p, side, up, w, h))
    return kit.loft(name, sections, mat, bevel=bevel)


def strut(name, p0, p1, w, h, mat):
    return sweep(name, [Vector(p0), Vector(p1)], w, h, mat)


def arch_z(y):
    u = max(-1.0, min(1.0, y / CHORD_END))
    return ARCH_TOP + (ARCH_MID - ARCH_TOP) * (1.0 - u * u)


def plate_yz(name, outline, x0, x1, mat):
    """A plate in the YZ plane from outline [(y, z)], extruded along X from x0 to x1."""
    bm = bmesh.new()
    front = [bm.verts.new((x1, y, z)) for y, z in outline]
    back = [bm.verts.new((x0, y, z)) for y, z in outline]
    bm.faces.new(front)
    bm.faces.new(list(reversed(back)))
    n = len(outline)
    for i in range(n):
        j = (i + 1) % n
        bm.faces.new((front[i], back[i], back[j], front[j]))
    return kit._obj(name, bm, mat)


def lamp_pod(name, y, z_top):
    """A teardrop pod hanging on a short stem, amber lens underneath."""
    rings = []
    for dz, r in ((0.0, 5.0), (-14.0, 5.0), (-20.0, 15.0), (-40.0, 19.0), (-58.0, 13.0), (-66.0, 8.0)):
        rings.append([Vector((r * math.cos(a), y + r * math.sin(a), z_top + dz)) for a in (k * math.pi / 4 for k in range(8))])
    pod = kit.soft(kit.loft(name, rings, "ShellSteel"), levels=1)
    lens = sb_kit.cyl(name + "_lens", (0.0, y, z_top - 67.0), 7.5, 3.0, "ShellGlowAmber", axis="Z", verts=12, bevel=0.0)
    return [pod, lens]


def vault_truss():
    sb_kit.reset_scene()
    parts = []
    # Top chord under the ceiling, wall to wall.
    parts.append(kit.soft(kit.box("top", (0.0, 0.0, -24.0), (70.0, 2 * WALL_Y - 20.0, 44.0), "ShellSteel", bevel=3.0), levels=1))
    # Arched bottom chord.
    ys = [CHORD_END * (2.0 * i / 24 - 1.0) for i in range(25)]
    chord = [Vector((0.0, y, arch_z(y))) for y in ys]
    parts.append(kit.soft(sweep("chord", chord, 56.0, 40.0, "ShellHull", bevel=2.0), levels=1))
    # Blue vein under the arch.
    vein = [Vector((0.0, y, arch_z(y) - 21.0)) for y in ys[2:-2]]
    parts.append(sweep("vein", vein, 8.0, 3.0, "ShellGlowBlue"))
    # Warren web: verticals and alternating diagonals between the chords.
    nodes = [CHORD_END * (k / 5.0) for k in range(-5, 6)]
    for k, y in enumerate(nodes):
        lo = arch_z(y) + 18.0
        parts.append(strut("vert", (0.0, y, lo), (0.0, y, -46.0), 30.0, 16.0, "ShellSteel"))
        if k + 1 < len(nodes):
            y2 = nodes[k + 1]
            a, b = ((y, lo), (y2, -46.0)) if k % 2 == 0 else ((y, -46.0), (y2, arch_z(y2) + 18.0))
            parts.append(strut("diag", (0.0, a[0], a[1]), (0.0, b[0], b[1]), 22.0, 12.0, "ShellSteel"))
    # Lilac armour plates on the chord's sides over the middle third, to carry highlights.
    for s in (-1, 1):
        mid = [Vector((s * 30.0, y, arch_z(y) + 2.0)) for y in ys[8:17]]
        parts.append(kit.soft(sweep("plate", mid, 4.0, 28.0, "ShellPlate", side=Vector((1, 0, 0))), levels=1))
    # Corbels bracing into each band wall.
    for s in (-1, 1):
        outline = [(WALL_Y, 0.0), (WALL_Y - 150.0, 0.0), (CHORD_END - 20.0, ARCH_TOP + 10.0), (CHORD_END + 20.0, ARCH_TOP - 60.0),
                   (WALL_Y - 110.0, -300.0), (WALL_Y - 40.0, -520.0), (WALL_Y - 25.0, -600.0), (WALL_Y, -600.0)]
        outline = [(s * y, z) for y, z in outline]
        if s < 0:
            outline.reverse()
        parts.append(kit.soft(plate_yz("corbel", outline, -38.0, 38.0, "ShellHull"), levels=2, bevel=4.0, segments=2))
        inset = [(WALL_Y - 60.0, -60.0), (WALL_Y - 120.0, -110.0), (WALL_Y - 90.0, -290.0), (WALL_Y - 40.0, -480.0), (WALL_Y - 25.0, -480.0)]
        inset = [(s * y, z) for y, z in inset]
        if s < 0:
            inset.reverse()
        for x0, x1 in ((38.0, 42.0), (-42.0, -38.0)):
            parts.append(kit.soft(plate_yz("corbelplate", inset, x0, x1, "ShellPlate"), levels=1, bevel=1.0))
        # A blue line down the corbel's inner edge.
        edge = [Vector((0.0, s * y, z)) for y, z in ((WALL_Y - 118.0, -120.0), (WALL_Y - 88.0, -300.0), (WALL_Y - 38.0, -500.0))]
        parts.append(sweep("corbelvein", edge, 6.0, 3.0, "ShellGlowBlue"))
    # Lamp pods under the arch.
    for y in (-900.0, 0.0, 900.0):
        parts += lamp_pod("pod", y, arch_z(y) - 18.0)
    return parts


def cable_drape():
    sb_kit.reset_scene()
    parts = []
    for y, sag, r in ((-16.0, 60.0, 3.5), (0.0, 95.0, 4.5), (17.0, 125.0, 3.0)):
        path = []
        for i in range(17):
            x = -500.0 + 1000.0 * i / 16
            u = x / 500.0
            path.append(Vector((x, y, -sag * (1.0 - u * u))))
        rings = []
        for i, p in enumerate(path):
            a, b = path[max(i - 1, 0)], path[min(i + 1, len(path) - 1)]
            t = (b - a).normalized()
            n1 = t.cross(Vector((0, 1, 0))).normalized()
            n2 = t.cross(n1).normalized()
            rings.append([p + (n1 * math.cos(k * math.pi / 3) + n2 * math.sin(k * math.pi / 3)) * r for k in range(6)])
        parts.append(kit.loft("cable", rings, "ShellGrate"))
    # Clamps at both ends.
    for x in (-495.0, 495.0):
        parts.append(kit.soft(kit.box("clamp", (x, 0.0, -2.0), (14.0, 56.0, 16.0), "ShellSteel", bevel=2.0), levels=1))
    return parts


def catwalk_truss():
    sb_kit.reset_scene()
    parts = []
    for s in (-1, 1):
        parts.append(kit.soft(kit.box("girder", (0.0, s * 200.0, -38.0), (400.0, 30.0, 76.0), "ShellSteel", bevel=2.5), levels=1))
        parts.append(kit.box("glow", (0.0, s * 200.0, -77.0), (360.0, 6.0, 2.0), "ShellGlowBlue", bevel=0.0))
        for x0, x1 in ((-190.0, -10.0), (10.0, 190.0)):
            parts.append(strut("brace", (x0, s * 200.0, -70.0), (x1, s * 200.0, -8.0), 12.0, 10.0, "ShellHull"))
    parts.append(kit.soft(kit.box("cross", (0.0, 0.0, -30.0), (46.0, 430.0, 56.0), "ShellHull", bevel=3.0), levels=1))
    parts.append(kit.soft(kit.box("crossplate", (0.0, 0.0, -60.0), (30.0, 300.0, 6.0), "ShellPlate", bevel=1.0), levels=1))
    parts.append(sb_kit.cyl("lens", (0.0, 0.0, -64.0), 7.5, 3.0, "ShellGlowAmber", axis="Z", verts=12, bevel=0.0))   # amber lens under the crossbeam
    return parts


PIECES = [("VaultTruss", vault_truss), ("CableDrape", cable_drape), ("CatwalkTruss", catwalk_truss)]


def main():
    kit.OUT.mkdir(parents=True, exist_ok=True)
    lines = []
    for short, fn in PIECES:
        parts = fn()
        obj = sb_kit.join(kit.PREFIX + short, parts)
        kit.box_uvs(obj)
        line = f"{obj.name}: {sb_kit.triangle_count(obj)} tris, {sb_kit.bounds(obj)}, slots " + ", ".join(m.name for m in obj.data.materials)
        sb_kit.export_fbx(str(kit.OUT / (obj.name + ".fbx")), [obj])
        lines.append(line)
        print(line)
    (kit.OUT / "keel_depth_report.txt").write_text("\n".join(lines) + "\n", encoding="utf-8")


if __name__ == "__main__":
    main()
