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


def louvre_panel():
    """A 400 x 400 suspended louvre panel (the hall's second ceiling layer), hung 95 cm under the ceiling on four rods:
    a steel frame, seven tilted lilac slats with gaps that show the ceiling above, and a blue line down the middle.
    Pivot: panel centre at the ceiling's underside."""
    sb_kit.reset_scene()
    parts = []
    z = -95.0
    for s in (-1, 1):
        parts.append(kit.box("frx", (s * 190.0, 0.0, z), (12.0, 392.0, 14.0), "ShellSteel", bevel=1.5))
        parts.append(kit.box("fry", (0.0, s * 190.0, z), (368.0, 12.0, 14.0), "ShellSteel", bevel=1.5))
    for k in range(7):
        y = -150.0 + k * 50.0
        slat = kit.box("slat", (0.0, 0.0, 0.0), (368.0, 30.0, 3.0), "ShellPlate", bevel=0.8)
        slat.rotation_euler = (math.radians(32.0), 0.0, 0.0)
        slat.location = (0.0, y, z)
        parts.append(slat)
    parts.append(kit.box("spine", (0.0, 0.0, z - 8.0), (368.0, 8.0, 6.0), "ShellSteel", bevel=1.0))
    parts.append(kit.box("line", (0.0, 0.0, z - 11.5), (340.0, 3.0, 1.5), "ShellGlowBlue", bevel=0.0))
    for sx in (-1, 1):
        for sy in (-1, 1):
            parts.append(sb_kit.cyl("rod", (sx * 180.0, sy * 180.0, z / 2.0), 2.0, -z, "ShellSteel", axis="Z", verts=6, bevel=0.0))
    return parts


def _wall_x(z):
    """x of the shell's leaning wall surface at authored height z (build_keel_shell_kit profile)."""
    (x0, z0), (x1, z1) = kit.CREASE, kit.WALL_TOP
    return x0 + (z - z0) * (x1 - x0) / (z1 - z0)


def wall_bay_machine():
    """The plain shell bay with a machinery alcove cut into the lower wall: the leaning wall is opened between authored
    heights 105 and 300 (the game stretches bays 1.5-2x up, so it lands at about head height), a dark back plate just in
    front of the gameplay face, angled cheeks, a lit head, vertical coolant pipes, a caged blue cell, amber indicators and
    a rounded plate frame round the opening. All of it sits between the shell's wall and the block face: collision is
    unchanged. Pivot and size as WallBay (build_keel_shell_kit.py)."""
    sb_kit.reset_scene()
    prefix = kit.PREFIX + "WallBayMachine"
    a, u, v, n, length = kit.wall_frame()
    z0, z1, w = 105.0, 300.0, 150.0
    parts = kit.hull_backing(prefix, include_wall=False) + kit.haunch_ribbing(prefix) + kit.skirt_details(prefix)
    # The leaning wall with the alcove cut out of it.
    wall = kit.sweep_profile(prefix + "_wall", kit._lerp(kit.CREASE, kit.WALL_TOP, 6), -kit.HALF, kit.HALF, 22.0, "ShellHull", bevel=0.0)
    cutter = kit.box("cut", (40.0, 0.0, (z0 + z1) / 2), (120.0, 2 * w, z1 - z0), "ShellHull", bevel=0.0)
    mod = wall.modifiers.new("Cut", "BOOLEAN")
    mod.operation, mod.solver, mod.object = "DIFFERENCE", "EXACT", cutter
    bpy.context.view_layer.objects.active = wall
    bpy.ops.object.modifier_apply(modifier=mod.name)
    bpy.data.objects.remove(cutter, do_unlink=True)
    parts.append(wall)
    # Upper plate as on the plain bay.
    s_top = (z1 + 12.0 - kit.CREASE[1]) / (kit.WALL_TOP[1] - kit.CREASE[1]) * length
    parts.append(kit.soft(kit.planar_plate(prefix + "_up", a, u, v, kit.chamfer_rect(s_top + 14.0, length - 12, -186, 186, 46), 9.0,
                                           "ShellPlate", normal=n), bevel=2.5))
    # Alcove: back plate, sill, head and cheeks.
    xb, xs, xh = 1.5, _wall_x(z0), _wall_x(z1)
    parts.append(kit.box(prefix + "_back", (xb + 1.5, 0.0, (z0 + z1) / 2), (3.0, 2 * w, z1 - z0), "ShellGrate", bevel=0.0))
    parts.append(kit.soft(kit.box(prefix + "_sill", ((xb + xs) / 2 + 2.0, 0.0, z0 - 3.0), (xs - xb + 10.0, 2 * w, 6.0), "ShellSteel", bevel=1.0), levels=1))
    parts.append(kit.soft(kit.box(prefix + "_head", ((xb + xh) / 2 + 2.0, 0.0, z1 + 4.0), (xh - xb + 10.0, 2 * w, 8.0), "ShellSteel", bevel=1.0), levels=1))
    parts.append(kit.box(prefix + "_headlight", ((xb + xh) / 2, 0.0, z1 - 0.8), (xh - xb - 16.0, 2 * w - 30.0, 1.5), "ShellGlowAmber", bevel=0.0))
    for sy in (-1, 1):
        cheek = [(xb, z0), (xs + 2.0, z0), (xh + 2.0, z1), (xb, z1)]
        bm = bmesh.new()
        f = [bm.verts.new((x, sy * w, z)) for x, z in cheek]
        b = [bm.verts.new((x, sy * (w + 8.0), z)) for x, z in cheek]
        bm.faces.new(f)
        bm.faces.new(list(reversed(b)))
        for i in range(4):
            j = (i + 1) % 4
            bm.faces.new((f[i], b[i], b[j], f[j]))
        parts.append(kit._obj(prefix + "_cheek", bm, "ShellHull"))
    # Contents: three coolant pipes with collars, a caged blue cell, amber indicators.
    for y, r in ((-118.0, 7.0), (-98.0, 5.0), (-80.0, 7.0)):
        parts.append(sb_kit.cyl(prefix + "_pipe", (xb + 9.0, y, (z0 + z1) / 2), r, z1 - z0, "ShellSteel", axis="Z", verts=10, bevel=0.0))
        for zc in (z0 + 30.0, z1 - 30.0):
            parts.append(sb_kit.cyl(prefix + "_collar", (xb + 9.0, y, zc), r + 2.5, 6.0, "ShellHull", axis="Z", verts=10, bevel=0.0))
    cx, cy = xb + 13.0, 20.0
    parts.append(sb_kit.cyl(prefix + "_cell", (cx, cy, (z0 + z1) / 2 + 10.0), 10.0, 110.0, "ShellGlowBlue", axis="Z", verts=12, bevel=0.0))
    for zc in ((z0 + z1) / 2 - 52.0, (z0 + z1) / 2 + 72.0):
        parts.append(kit.soft(sb_kit.cyl(prefix + "_cellcap", (cx, cy, zc), 15.0, 12.0, "ShellSteel", axis="Z", verts=12, bevel=0.0), levels=1))
    for k in range(4):
        ang = math.pi / 4 + k * math.pi / 2
        parts.append(kit.box(prefix + "_cage", (cx + 13.0 * math.cos(ang), cy + 13.0 * math.sin(ang), (z0 + z1) / 2 + 10.0), (2.5, 2.5, 120.0),
                             "ShellSteel", bevel=0.0))
    parts.append(kit.soft(kit.box(prefix + "_pump", (xb + 10.0, 100.0, z0 + 40.0), (18.0, 60.0, 70.0), "ShellHull", bevel=3.0), levels=1))
    for k in range(3):
        parts.append(kit.box(prefix + "_led", (xb + 19.5, 85.0 + k * 15.0, z0 + 60.0), (1.0, 6.0, 3.0), "ShellGlowAmber", bevel=0.0))
    # Rounded plate frame round the opening, on the wall plane.
    s0 = (z0 - kit.CREASE[1]) / (kit.WALL_TOP[1] - kit.CREASE[1]) * length
    s1 = (z1 - kit.CREASE[1]) / (kit.WALL_TOP[1] - kit.CREASE[1]) * length
    outer, inner = kit.chamfer_rect(s0 - 8.0, s1 + 12.0, -w - 26.0, w + 26.0, 26), kit.chamfer_rect(s0, s1, -w, w, 12)
    bm = bmesh.new()
    def ring(outline, off):
        return [bm.verts.new(a + u * s_ + v * t_ + n * off) for s_, t_ in outline]
    o0, o1, i0, i1 = ring(outer, 0), ring(outer, 11), ring(inner, -2), ring(inner, 9)
    for k in range(len(o0)):
        j = (k + 1) % len(o0)
        bm.faces.new((o1[k], o1[j], i1[j], i1[k]))
        bm.faces.new((o0[k], o0[j], o1[j], o1[k]))
        bm.faces.new((i1[k], i1[j], i0[j], i0[k]))
    parts.append(kit.soft(kit._obj(prefix + "_frame", bm, "ShellPlate"), bevel=2.0))
    return parts


PIECES = [("VaultTruss", vault_truss), ("CableDrape", cable_drape), ("CatwalkTruss", catwalk_truss),
          ("LouvrePanel", louvre_panel), ("WallBayMachine", wall_bay_machine)]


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
