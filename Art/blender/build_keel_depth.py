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

# Own palette keys (written to Art/Export/palette.json; the importer makes MI_SB_<key> from it).
DEPTH_PALETTE = {
    "ShellScreen": ((0.10, 0.32, 0.95), 0.0, 0.2, 0.06),   # dim holo screens: read as displays, not lamps
    # Keel light language (2026-12-07, Vincent: lights must flow from the architecture, cohesive and uniform): every lamp
    # is a warm-white linear strip set into a structural member; blue is only for edge lines; amber only for machinery.
    "ShellLamp": ((1.00, 0.86, 0.68), 0.0, 0.3, 3.0),
}
sb_kit.PALETTE.update(DEPTH_PALETTE)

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
    # The truss's light: a warm lamp strip set in a steel channel under the arched chord, wall to wall (it replaced
    # the hanging lamp pods and the blue vein; the scene's lights sit along this strip).
    for s in (-1, 1):
        lip = [Vector((s * 13.0, y, arch_z(y) - 22.0)) for y in ys[1:-1]]
        parts.append(sweep("lamplip", lip, 6.0, 6.0, "ShellSteel"))
    lamp = [Vector((0.0, y, arch_z(y) - 21.0)) for y in ys[1:-1]]
    parts.append(sweep("lamp", lamp, 18.0, 2.5, "ShellLamp"))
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
        parts.append(kit.box("glow", (0.0, s * 200.0, -77.0), (400.0, 8.0, 2.0), "ShellLamp", bevel=0.0))   # continuous with the next segment
        for x0, x1 in ((-190.0, -10.0), (10.0, 190.0)):
            parts.append(strut("brace", (x0, s * 200.0, -70.0), (x1, s * 200.0, -8.0), 12.0, 10.0, "ShellHull"))
    parts.append(kit.soft(kit.box("cross", (0.0, 0.0, -30.0), (46.0, 430.0, 56.0), "ShellHull", bevel=3.0), levels=1))
    parts.append(kit.soft(kit.box("crossplate", (0.0, 0.0, -60.0), (30.0, 300.0, 6.0), "ShellPlate", bevel=1.0), levels=1))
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
    parts.append(kit.box(prefix + "_headlight", ((xb + xh) / 2, 0.0, z1 - 0.8), (xh - xb - 16.0, 2 * w - 30.0, 1.5), "ShellLamp", bevel=0.0))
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


def command_canopy():
    """Batch 3 (bridges): a faceted command canopy hung over each bridge's flag. 800 x 1600 cm frame 1.2 m under the
    ceiling, a lowered lens panel 2.6 m under it with four amber downlights and a blue edge line, six ribs from the lens
    to the frame, four hanger struts. Pivot: centre at the ceiling's underside; +X faces the window."""
    sb_kit.reset_scene()
    parts = []
    hx, hy = 400.0, 800.0
    # Frame: a chamfered rectangular ring, 30 cm deep.
    def rect(ax, ay, c, z):
        return [Vector(p + (z,)) for p in ((ax, -ay + c), (ax, ay - c), (ax - c, ay), (-ax + c, ay), (-ax, ay - c), (-ax, -ay + c), (-ax + c, -ay), (ax - c, -ay))]
    outer = [rect(hx, hy, 90.0, -105.0), rect(hx, hy, 90.0, -135.0)]
    inner = [rect(hx - 50.0, hy - 50.0, 70.0, -105.0), rect(hx - 50.0, hy - 50.0, 70.0, -135.0)]
    bm = bmesh.new()
    o = [[bm.verts.new(v) for v in r] for r in outer]
    i = [[bm.verts.new(v) for v in r] for r in inner]
    n = 8
    for k in range(n):
        j = (k + 1) % n
        bm.faces.new((o[0][k], o[0][j], i[0][j], i[0][k]))
        bm.faces.new((o[1][k], i[1][k], i[1][j], o[1][j]))
        bm.faces.new((o[0][k], o[1][k], o[1][j], o[0][j]))
        bm.faces.new((i[0][k], i[0][j], i[1][j], i[1][k]))
    parts.append(kit.soft(kit._obj("frame", bm, "ShellHull"), levels=1, bevel=3.0))
    # Blue line under the frame's inner edge.
    for r in (rect(hx - 52.0, hy - 52.0, 70.0, -137.0),):
        parts.append(sweep("frameline", r + [r[0]], 5.0, 2.0, "ShellGlowBlue"))
    # Lens: a lowered faceted panel, sloping down from its rim (-200) to a flat centre (-260).
    lens = [rect(150.0, 420.0, 60.0, -200.0), rect(110.0, 360.0, 50.0, -250.0), rect(110.0, 360.0, 50.0, -262.0)]
    # Dark hull, not the glossy lilac plate: under its own downlights the plate blew out pink (batch 3 shots).
    parts.append(kit.soft(kit.loft("lens", lens, "ShellHull"), levels=1, bevel=2.0))
    parts.append(sweep("lensline", rect(152.0, 422.0, 60.0, -203.0) + [rect(152.0, 422.0, 60.0, -203.0)[0]], 5.0, 2.5, "ShellGlowBlue"))
    for y in (-240.0, -80.0, 80.0, 240.0):
        parts.append(sb_kit.cyl("down", (0.0, y, -263.5), 10.0, 2.0, "ShellLamp", axis="Z", verts=16, bevel=0.0))
        parts.append(sb_kit.cyl("downrim", (0.0, y, -262.5), 21.0, 3.0, "ShellSteel", axis="Z", verts=16, bevel=0.0))
    # Ribs from the lens rim out to the frame, and hangers to the ceiling.
    for (x0, y0), (x1, y1) in (((150, 0), (hx - 25, 0)), ((-150, 0), (-hx + 25, 0)), ((120, 380), (hx - 60, hy - 60)),
                               ((-120, 380), (-hx + 60, hy - 60)), ((120, -380), (hx - 60, -hy + 60)), ((-120, -380), (-hx + 60, -hy + 60))):
        parts.append(kit.soft(strut("rib", (x0, y0, -205.0), (x1, y1, -128.0), 24.0, 16.0, "ShellSteel"), levels=1))
    for sx in (-1, 1):
        for sy in (-1, 1):
            parts.append(strut("hanger", (sx * (hx - 40), sy * (hy - 40), -105.0), (sx * (hx - 80), sy * (hy - 120), 0.0), 10.0, 10.0, "ShellSteel"))
    return parts


def bridge_console():
    """Batch 3 (bridges): a sculpted helm console over each bridge console block (200 x 300 x 110). It encloses the block
    (6 cm out at the foot, 12 cm at the lip): a fluted pedestal, a flared body, a top sloping up toward -X with an inset
    blue screen and amber glyph strips, and a thin holo fin at the back. Pivot: block bottom centre; +X faces the window."""
    sb_kit.reset_scene()
    parts = []
    def rect(ax, ay, c, z):
        return [Vector(p + (z,)) for p in ((ax, -ay + c), (ax, ay - c), (ax - c, ay), (-ax + c, ay), (-ax, ay - c), (-ax, -ay + c), (-ax + c, -ay), (ax - c, -ay))]
    parts.append(kit.soft(kit.loft("pedestal", [rect(106, 156, 22, 0.0), rect(106, 156, 22, 12.0), rect(103, 153, 20, 16.0), rect(103, 153, 20, 62.0)],
                                   "ShellSteel"), levels=1, bevel=1.5))
    # Body: flares out to the lip; the top slopes from 96 (front, +X) to 118 (back).
    bm = bmesh.new()
    lo = [bm.verts.new(v) for v in rect(104, 154, 20, 62.0)]
    hi = [bm.verts.new((v.x, v.y, 96.0 + (112.0 - v.x) / 224.0 * 22.0)) for v in rect(112, 162, 26, 0.0)]
    bm.faces.new(list(reversed(lo)))
    bm.faces.new(hi)
    for k in range(8):
        j = (k + 1) % 8
        bm.faces.new((lo[k], lo[j], hi[j], hi[k]))
    parts.append(kit.soft(kit._obj("body", bm, "ShellHull"), levels=2, bevel=3.0, segments=2))
    # Flutes on the pedestal's long faces.
    for sy in (-1, 1):
        for x in (-60.0, -20.0, 20.0, 60.0):
            parts.append(kit.box("flute", (x, sy * 155.0, 38.0), (10.0, 4.0, 42.0), "ShellHull", bevel=1.0))
    # Screen: an inset blue panel in the sloped top, and amber glyph strips beside it.
    def top_z(x):
        return 96.0 + (112.0 - x) / 224.0 * 22.0
    slope = math.atan2(22.0, 224.0)
    scr = kit.box("screen", (0.0, 0.0, top_z(0.0) + 0.6), (110.0, 180.0, 1.0), "ShellScreen", bevel=0.0)
    scr.rotation_euler = (0.0, slope, 0.0)
    parts.append(scr)
    frame = kit.box("screenframe", (0.0, 0.0, top_z(0.0) + 0.2), (134.0, 204.0, 1.2), "ShellSteel", bevel=0.4)
    frame.rotation_euler = (0.0, slope, 0.0)
    parts.append(frame)
    # Holo fin at the back, and its emitter bar.
    parts.append(kit.soft(kit.box("emitter", (-100.0, 0.0, 121.0), (14.0, 150.0, 8.0), "ShellSteel", bevel=2.0), levels=1))
    # Holo fin: a dim screen, not a light (the 12-07 shots blew the full-strength cyan fin out to white).
    parts.append(kit.box("fin", (-100.0, 0.0, 142.0), (1.0, 110.0, 34.0), "ShellScreen", bevel=0.0))
    parts.append(kit.box("finline", (-99.0, 0.0, 126.0), (1.5, 110.0, 1.5), "ShellGlowCyan", bevel=0.0))
    return parts


def torn_rib():
    """Batch 3 (Breach): a broken structural rib hanging from the ceiling over the Breach floor, torn off 3.4 m down:
    a curved tapering member in the YZ plane with a jagged end, an exposed amber core, a lilac armour plate, two loose
    cables. Pivot: root at the ceiling's underside."""
    sb_kit.reset_scene()
    parts = []
    path = [Vector((0.0, 60.0 * math.sin(t * 1.2), -t * 330.0)) for t in (k / 10.0 for k in range(11))]
    sections = []
    for k, p in enumerate(path):
        w, h = 60.0 - 22.0 * k / 10.0, 46.0 - 14.0 * k / 10.0
        jag = (0.0 if k < 10 else 1.0)
        sec = [p + Vector((-w / 2, -h / 2, -jag * 18.0)), p + Vector((w / 2, -h / 2, jag * 10.0)), p + Vector((w / 2, h / 2, -jag * 6.0)),
               p + Vector((-w / 2, h / 2, jag * 14.0))]
        sections.append(sec)
    parts.append(kit.soft(kit.loft("rib", sections, "ShellHull"), levels=1, bevel=2.0))
    # Batch 5b: from the floor the rib read as a dark mass, so it gets an edge you can see: a steel flange down each
    # side with a blue line on its outer edge (the same edge line as the walls and ledges), and an exposed amber core
    # at the break with ribbed collars. No loose lamps: its light comes from those lines and the core.
    for side in (-1, 1):
        fl = [p + Vector((side * (32.0 - 11.0 * k / 10.0), 0.0, 0.0)) for k, p in enumerate(path[:10])]
        parts.append(kit.soft(sweep("flange", fl, 8.0, 58.0 - 14.0 * 0.5, "ShellSteel", side=Vector((1, 0, 0))), levels=1))
        line = [q + Vector((side * 4.5, 0.0, 0.0)) for q in fl]
        parts.append(sweep("edgeline", line, 3.0, 10.0, "ShellGlowBlue", side=Vector((1, 0, 0))))
    # A warm lamp strip set into the rib's underside, root to break, so it reads from the floor as a lit member (the
    # same fixture as the trusses' chord strips).
    under = [p + Vector((0.0, -27.5, 0.0)) for p in path[:9]]
    parts.append(sweep("lamp", under, 10.0, 2.0, "ShellLamp", side=Vector((1, 0, 0))))
    core = [p for p in path[5:]] + [path[-1] + Vector((0.0, 4.0, -40.0))]
    parts.append(sweep("core", core, 16.0, 16.0, "ShellGlowAmber"))
    for p in path[5:10]:
        parts.append(kit.loft("collar", [[p + Vector((x, y, -3.0)) for x, y in ((-14, -14), (14, -14), (14, 14), (-14, 14))],
                                         [p + Vector((x, y, 3.0)) for x, y in ((-14, -14), (14, -14), (14, 14), (-14, 14))]], "ShellSteel"))
    plate = [p + Vector((0.0, -24.0, 0.0)) for p in path[1:6]]
    parts.append(kit.soft(sweep("plate", plate, 50.0, 4.0, "ShellPlate", side=Vector((1, 0, 0))), levels=1))
    for dx, drop in ((14.0, 140.0), (-12.0, 90.0), (4.0, 200.0)):
        end = path[-2]
        cable = [end + Vector((dx, 0.0, 0.0)), end + Vector((dx * 1.6, 8.0, -drop * 0.5)), end + Vector((dx * 1.2, 4.0, -drop))]
        parts.append(sweep("cable", cable, 5.0, 5.0, "ShellGrate"))
    # Root plate at the ceiling.
    parts.append(kit.soft(kit.box("root", (0.0, 0.0, -8.0), (90.0, 120.0, 16.0), "ShellSteel", bevel=3.0), levels=1))
    return parts


TALL_COLUMNS = [(400, 300, 1500), (400, 200, 1500), (300, 300, 1500)]


def _ring(hw, hd, ch, z):
    ch = max(1.0, min(ch, hw - 1.0, hd - 1.0))
    return [Vector(p + (z,)) for p in ((hw, -hd + ch), (hw, hd - ch), (hw - ch, hd), (-hw + ch, hd), (-hw, hd - ch), (-hw, -hd + ch), (-hw + ch, -hd), (hw - ch, -hd))]


def tall_column(W, D, H):
    """Batch 4: the 15 m Breach / Galleries columns. The option B shroud (a chamfered shaft with two bands) read as a
    textured box at that height, so this one is built in layers: a flared plinth, three stacked shaft segments split by
    recessed lit seams, a swollen mid knuckle with amber vents, armour plates on every face, corner ribs running the full
    height, a deep lit slot down each long face, and a capital that fans into the ceiling on four brackets. It encloses
    the block (25 cm out at the shaft). Pivot: block bottom centre."""
    sb_kit.reset_scene()
    hw, hd = W / 2.0, D / 2.0
    o, ch = 25.0, 45.0
    parts = []
    def r(off, z, c=None):
        return _ring(hw + off, hd + off, (ch + off * 0.4) if c is None else c, z)
    parts.append(kit.soft(kit.loft("plinth", [r(48, 0), r(48, 16), r(38, 30), r(o + 4, 95)], "ShellSteel"), levels=1, bevel=2.0))
    seams = [(95.0, 470.0), (500.0, 900.0), (930.0, H - 260.0)]
    for k, (z0, z1) in enumerate(seams):
        bulge = 20.0 if k == 1 else 0.0
        zm = (z0 + z1) / 2
        parts.append(kit.soft(kit.loft("seg", [r(o, z0 + 2), r(o + 3 + bulge, z0 + 22), r(o + bulge, zm), r(o + 3 + bulge, z1 - 22), r(o, z1 - 2)],
                                       "ShellHull"), levels=1, bevel=2.5))
        # Recessed dark seam and its blue line above this segment.
        if k < 2:
            ztop = seams[k + 1][0]
            parts.append(kit.loft("gap", [r(o - 8, z1 - 2), r(o - 8, ztop + 2)], "ShellGrate"))
            parts.append(kit.loft("seam", [r(o - 6, (z1 + ztop) / 2 - 1.5), r(o - 6, (z1 + ztop) / 2 + 1.5)], "ShellGlowBlue"))
        # Armour plates on each face of the segment.
        for sx, sy in ((1, 0), (-1, 0), (0, 1), (0, -1)):
            face = hw + o + bulge if sx else hd + o + bulge
            span = (hd if sx else hw) * 2 + 2 * o - 2 * ch - 30
            t = 6.0
            if sx:
                c, size = (sx * (face + t / 2 - 1), 0.0, zm), (t, span * 0.42, (z1 - z0) - 90.0)
                for side in (-1, 1):
                    pc = (c[0], side * span * 0.28, c[2])
                    parts.append(kit.soft(kit.box("plate", pc, size, "ShellPlate", bevel=2.0), levels=1))
            else:
                c, size = (0.0, sy * (face + t / 2 - 1), zm), (span * 0.42, t, (z1 - z0) - 90.0)
                for side in (-1, 1):
                    pc = (side * span * 0.28, c[1], c[2])
                    parts.append(kit.soft(kit.box("plate", pc, size, "ShellPlate", bevel=2.0), levels=1))
        if k == 1:
            # Amber vents in the knuckle, on the long faces.
            for sx in ((1, -1) if W >= D else ()):
                for dy in (-0.5, 0.0, 0.5):
                    parts.append(kit.box("vent", (sx * (hw + o + bulge + 1.5), dy * hd, zm), (2.0, 14.0, 60.0), "ShellGlowAmber", bevel=0.0))
            for sy in ((1, -1) if D > W else ()):
                for dx in (-0.5, 0.0, 0.5):
                    parts.append(kit.box("vent", (dx * hw, sy * (hd + o + bulge + 1.5), zm), (14.0, 2.0, 60.0), "ShellGlowAmber", bevel=0.0))
    # Raised dark spine with a blue line down the middle of each face (between the plate pairs), the full shaft height.
    for sx, sy in ((1, 0), (-1, 0), (0, 1), (0, -1)):
        if sx:
            parts.append(kit.box("slot", (sx * (hw + o + 3.0), 0.0, (95 + H - 260) / 2), (12.0, 30.0, H - 380.0), "ShellGrate", bevel=1.0))
            parts.append(kit.box("slotline", (sx * (hw + o + 9.5), 0.0, (95 + H - 260) / 2), (1.5, 5.0, H - 420.0), "ShellGlowBlue", bevel=0.0))
        else:
            parts.append(kit.box("slot", (0.0, sy * (hd + o + 3.0), (95 + H - 260) / 2), (30.0, 12.0, H - 380.0), "ShellGrate", bevel=1.0))
            parts.append(kit.box("slotline", (0.0, sy * (hd + o + 9.5), (95 + H - 260) / 2), (5.0, 1.5, H - 420.0), "ShellGlowBlue", bevel=0.0))
    # Corner ribs, full height.
    for sx in (-1, 1):
        for sy in (-1, 1):
            cx, cy = sx * (hw + o - ch * 0.5 + 4), sy * (hd + o - ch * 0.5 + 4)
            rib = kit.box("cornerrib", (0.0, 0.0, 0.0), (16.0, 16.0, H - 325.0), "ShellSteel", bevel=3.0)
            rib.rotation_euler = (0.0, 0.0, math.radians(45.0 * sx * sy))
            rib.location = (cx, cy, (95 + H - 230) / 2)
            parts.append(kit.soft(rib, levels=1))
    # Capital: flares into the ceiling, with four fanned brackets.
    parts.append(kit.soft(kit.loft("capital", [r(o, H - 262), r(o + 6, H - 200), r(o + 40, H - 70), r(o + 75, H - 8), r(o + 75, H)], "ShellHull"),
                          levels=1, bevel=3.0))
    parts.append(kit.loft("capline", [r(o + 2, H - 236), r(o + 2, H - 232)], "ShellGlowBlue"))
    for sx, sy in ((1, 0), (-1, 0), (0, 1), (0, -1)):
        root = Vector((sx * (hw + o + 10), sy * (hd + o + 10), H - 230.0))
        tip = Vector((sx * (hw + o + 150), sy * (hd + o + 150), H - 6.0))
        side = Vector((0, 1, 0)) if sx else Vector((1, 0, 0))
        parts.append(kit.soft(sweep("bracket", [root, (root + tip) / 2 + Vector((0, 0, -30)), tip], 26.0, 18.0, "ShellSteel", side=side), levels=1))
    return parts


def _circle(r, z, n=24, phase=0.0):
    return [Vector((r * math.cos(phase + 2 * math.pi * i / n), r * math.sin(phase + 2 * math.pi * i / n), z)) for i in range(n)]


def reactor_cell():
    """Batch 5: the six Galleries pylons (200 x 200 x 600 blocks round the Camo). The option B pylon was a lilac
    octagonal box with glow strips, the biggest flat purple mass left in the Galleries. This is an open cage instead:
    four armoured corner struts on a stepped plinth, hoop bands, and a dark core column you see through the cage with
    stacked amber cell rings (warm, so the room isn't one purple wash) and a cyan emitter on top. Stays inside the
    block (100 cm) apart from the plinth lip. Pivot: block bottom centre."""
    sb_kit.reset_scene()
    parts = []
    parts.append(kit.soft(kit.loft("plinth", [_ring(112, 112, 34, 0), _ring(112, 112, 34, 14), _ring(104, 104, 30, 26),
                                              _ring(96, 96, 28, 62)], "ShellSteel"), levels=1, bevel=2.0))
    # Core: dark column with amber cell rings, a cyan line up each side.
    parts.append(kit.soft(kit.loft("core", [_circle(58, 60, 16), _circle(52, 90, 16), _circle(52, 500, 16), _circle(60, 530, 16)],
                                   "ShellGrate"), levels=1, bevel=1.5))
    for k in range(7):
        z = 130 + k * 55
        parts.append(kit.loft("cell", [_circle(55, z - 5, 16), _circle(57, z, 16), _circle(55, z + 5, 16)], "ShellGlowAmber"))
    for a in range(4):
        ang = math.pi / 4 + a * math.pi / 2
        parts.append(kit.box("coreline", (53 * math.cos(ang), 53 * math.sin(ang), 300), (3.0, 3.0, 380.0), "ShellGlowCyan", bevel=0.0))
    # Corner struts: armoured, inset faces, chamfered tops.
    for sx in (-1, 1):
        for sy in (-1, 1):
            cx, cy = sx * 78, sy * 78
            parts.append(kit.soft(kit.loft("strut", [_ring(18, 18, 6, 60), _ring(20, 20, 7, 100), _ring(16, 16, 5, 520), _ring(22, 22, 8, 560),
                                                     _ring(10, 10, 3, 590)], "ShellHull"), levels=1, bevel=1.5))
            parts[-1].location = (cx, cy, 0.0)
            for z0 in (120, 330):
                plate = kit.box("strutplate", (0.0, 0.0, 0.0), (6.0, 26.0, 150.0), "ShellPlate", bevel=1.5)
                plate.location = (cx + sx * 18, cy, z0 + 75)
                parts.append(plate)
                plate = kit.box("strutplate", (0.0, 0.0, 0.0), (26.0, 6.0, 150.0), "ShellPlate", bevel=1.5)
                plate.location = (cx, cy + sy * 18, z0 + 75)
                parts.append(plate)
    # Hoops tying the struts, a blue seam on the middle one.
    for z, h in ((100, 14), (310, 10), (540, 16)):
        parts.append(kit.soft(kit.loft("hoop", [_ring(97, 97, 30, z - h / 2), _ring(100, 100, 31, z - h / 2 + 3), _ring(100, 100, 31, z + h / 2 - 3),
                                                _ring(97, 97, 30, z + h / 2)], "ShellSteel"), levels=1, bevel=1.0))
        inner = kit.loft("hoopin", [_ring(84, 84, 26, z - h / 2), _ring(84, 84, 26, z + h / 2)], "ShellSteel")
        parts.append(inner)
    parts.append(kit.loft("hoopline", [_ring(101, 101, 31, 309), _ring(101, 101, 31, 311)], "ShellGlowBlue"))
    # Cap: dark crown, cyan emitter dish on top.
    parts.append(kit.soft(kit.loft("cap", [_circle(62, 530, 16), _circle(74, 560, 16), _circle(66, 590, 16), _circle(40, 600, 16)], "ShellHull"),
                          levels=1, bevel=1.5))
    parts.append(sb_kit.cyl("emitter", (0.0, 0.0, 601.0), 28.0, 2.0, "ShellGlowCyan", axis="Z", verts=16, bevel=0.0))
    return parts


def reactor_crown():
    """Batch 5: hangs from the Galleries ceiling over the Camo (pivot on the ceiling, z down). A hex mount, six hangers,
    a heavy ring 3 m down with an amber underside line, and six conduits that arc from the ring down onto the reactor
    cells' emitters (radius 500, 9 m under the ceiling), so the ring and the six cells read as one machine."""
    sb_kit.reset_scene()
    parts = []
    parts.append(kit.soft(kit.loft("mount", [_circle(260, 0, 6, math.pi / 6), _circle(260, -30, 6, math.pi / 6), _circle(200, -70, 6, math.pi / 6),
                                             _circle(120, -90, 6, math.pi / 6)], "ShellSteel"), levels=1, bevel=2.0))
    ring_z, ring_r = -300.0, 430.0
    parts.append(kit.soft(kit.loft("ring", [_circle(ring_r - 30, ring_z + 25, 36), _circle(ring_r + 30, ring_z + 25, 36), _circle(ring_r + 40, ring_z,
                                            36), _circle(ring_r + 30, ring_z - 25, 36), _circle(ring_r - 30, ring_z - 25, 36), _circle(ring_r - 40, ring_z, 36), _circle(ring_r - 30, ring_z + 25, 36)],
                                   "ShellHull", cap=False), levels=1, bevel=2.0))
    parts.append(kit.loft("ringline", [_circle(ring_r - 12, ring_z - 26, 36), _circle(ring_r + 12, ring_z - 26, 36)], "ShellGlowAmber", cap=False))
    for k in range(6):
        a = k * math.pi / 3
        c, sn = math.cos(a), math.sin(a)
        side = Vector((-sn, c, 0.0))
        # Hanger from the mount to the ring.
        parts.append(sweep("hanger", [Vector((150 * c, 150 * sn, -60)), Vector((ring_r * c, ring_r * sn, ring_z + 25))], 22.0, 14.0, "ShellSteel", side=side))
        # Conduit from the ring's underside down onto the cell emitter (cell top at 600 above floor = 900 under the ceiling).
        p0 = Vector((ring_r * c, ring_r * sn, ring_z - 25))
        p3 = Vector((500 * c, 500 * sn, -895.0))
        path = [p0, p0 + Vector((60 * c, 60 * sn, -200)), p3 + Vector((0, 0, 260)), p3 + Vector((0, 0, 60)), p3]
        parts.append(kit.soft(sweep("conduit", path, 34.0, 30.0, "ShellSteel", side=side), levels=1))
        parts.append(sweep("conduitline", [q + Vector((0, 0, 0)) + Vector((-c, -sn, 0)) * 17.5 for q in path[:-1]], 3.0, 3.0, "ShellGlowCyan",
                           side=side))
        parts.append(kit.soft(kit.loft("clamp", [_circle(28, -820, 10), _circle(28, -840, 10)], "ShellPlate"), levels=1))
        parts[-1].location = (500 * c, 500 * sn, 0.0)
    return parts


PIECES = [("VaultTruss", vault_truss), ("CableDrape", cable_drape), ("CatwalkTruss", catwalk_truss),
          ("LouvrePanel", louvre_panel), ("WallBayMachine", wall_bay_machine),
          ("CommandCanopy", command_canopy), ("BridgeConsole", bridge_console), ("TornRib", torn_rib), ("ReactorCell", reactor_cell), ("ReactorCrown", reactor_crown)] + [
    ("TallColumn_%dx%dx%d" % size, (lambda size=size: tall_column(*size))) for size in TALL_COLUMNS]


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
    import json
    palette_file = kit.ROOT / "Art/Export/palette.json"
    palette = json.loads(palette_file.read_text())
    for key, (colour, metallic, roughness, emission) in DEPTH_PALETTE.items():
        palette[key] = [list(colour), metallic, roughness, emission]
    with open(palette_file, "w", newline="") as f:
        f.write(json.dumps(palette, indent=1).replace("\n", "\r\n") + "\r\n")


if __name__ == "__main__":
    main()
