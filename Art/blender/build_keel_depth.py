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


def bevel_hard(obj, width=2.0, segments=3, angle=35.0):
    """Multi-segment hard-surface bevel with weighted/hardened smooth normals (crisp grazing speculars, no subsurf shrink)."""
    for p in obj.data.polygons:
        p.use_smooth = True
    mod = obj.modifiers.get("Bevel")
    if mod is None:
        mod = obj.modifiers.new("Bevel", "BEVEL")
    mod.width = width
    mod.segments = segments
    mod.limit_method = "ANGLE"
    mod.angle_limit = math.radians(angle)
    mod.harden_normals = True
    mod.miter_outer = "MITER_ARC"
    return obj


def tube_sweep(name, path, r0, r1, mat, verts=10):
    """Smooth circular tube swept along a 3D polyline with linear radius taper from r0 to r1."""
    rings = []
    n_pts = len(path)
    for i, p in enumerate(path):
        a = path[max(i - 1, 0)]
        b = path[min(i + 1, n_pts - 1)]
        t = (b - a).normalized()
        ref = Vector((1, 0, 0)) if abs(t.x) < 0.85 else Vector((0, 1, 0))
        n1 = t.cross(ref).normalized()
        n2 = t.cross(n1).normalized()
        r = r0 + (r1 - r0) * (i / max(n_pts - 1, 1))
        rings.append([p + (n1 * math.cos(2 * math.pi * k / verts) + n2 * math.sin(2 * math.pi * k / verts)) * r
                      for k in range(verts)])
    return kit.loft(name, rings, mat, bevel=0.0, cap=True, smooth=True)


def chamfer_box_section(c, side, up, w, h, ch):
    """8-point chamfered rectangle centred on c, w along `side`, h along `up`, corner bevel `ch`."""
    hw, hh = w * 0.5, h * 0.5
    ch = max(0.5, min(ch, hw * 0.45, hh * 0.45))
    pts = [
        (hw, -hh + ch), (hw, hh - ch), (hw - ch, hh), (-hw + ch, hh),
        (-hw, hh - ch), (-hw, -hh + ch), (-hw + ch, -hh), (hw - ch, -hh),
    ]
    return [c + side * sx + up * sy for sx, sy in pts]


def catwalk_truss():
    """Breach catwalk under-truss (400 cm X tile, Y -228..228, Z -88..0, pivot at catwalk underside).

    Multi-tiered chamfered box-girder fascia rails with recessed Warren truss pockets, beveled armor shrouds,
    recessed baffled warm-white luminaire coves (ShellLamp shielded behind steel lips and 50 cm louvers),
    thin structural blue accent veins, sculpted transverse yoke ribs, and slatted sub-deck service conduits.
    """
    sb_kit.reset_scene()
    parts = []

    # Dark slatted sub-deck soffit baffle tucked right beneath the catwalk deck (gives deep dark contrast behind pipes/yokes).
    parts.append(kit.box("soffit_deck", (0.0, 0.0, -7.0), (400.0, 360.0, 10.0), "ShellGrate", bevel=0.0))
    for y_slat in (-130.0, -85.0, -40.0, 40.0, 85.0, 130.0):
        parts.append(bevel_hard(kit.box("soffit_rib", (0.0, y_slat, -15.0), (400.0, 10.0, 9.0), "ShellHull", bevel=0.0), width=1.4, segments=2))

    # Twin longitudinal service conduits + steel clamp brackets inside the sub-deck cavity.
    for sy in (-1, 1):
        for dy, rad, zc in ((58.0, 7.0, -34.0), (84.0, 5.2, -30.0)):
            p0 = Vector((-200.0, sy * dy, zc))
            p1 = Vector((200.0, sy * dy, zc))
            parts.append(tube_sweep("conduit", [p0, p1], rad, rad, "ShellGrate", verts=10))
            for xc in (-140.0, -60.0, 60.0, 140.0):
                parts.append(bevel_hard(kit.box("pipe_clamp", (xc, sy * dy, zc + 4.0), (10.0, rad * 2.5, rad * 2.6), "ShellSteel", bevel=0.0), width=1.2, segments=2))

    # Longitudinal box-girder fascia rails on both sides (Y = +-196), recessed Warren pockets, armor shrouds & baffled luminaire coves.
    for sy in (-1, 1):
        gy = sy * 196.0
        # Top & bottom steel chords (seamless X -200..200).
        parts.append(bevel_hard(kit.box("chord_top", (0.0, gy, -14.0), (400.0, 42.0, 26.0), "ShellSteel", bevel=0.0), width=2.4, segments=3))
        parts.append(bevel_hard(kit.box("chord_bot", (0.0, gy, -66.0), (400.0, 38.0, 20.0), "ShellSteel", bevel=0.0), width=2.2, segments=3))
        # Dark recessed web backing behind the truss diagonals.
        parts.append(kit.box("web_back", (0.0, gy - sy * 4.0, -40.0), (400.0, 18.0, 36.0), "ShellGrate", bevel=0.0))

        # Diagonal Warren gusset braces + vertical web posts along the fascia pocket.
        for x0, x1, z0, z1 in (
            (-192.0, -104.0, -60.0, -22.0),
            (-104.0, -16.0, -22.0, -60.0),
            (16.0, 104.0, -60.0, -22.0),
            (104.0, 192.0, -22.0, -60.0),
        ):
            parts.append(bevel_hard(strut("warren", (x0, gy + sy * 8.0, z0), (x1, gy + sy * 8.0, z1), 13.0, 11.0, "ShellHull"), width=1.4, segments=2))
        for xv in (-104.0, 104.0):
            parts.append(bevel_hard(kit.box("web_post", (xv, gy + sy * 10.0, -40.0), (14.0, 18.0, 38.0), "ShellSteel", bevel=0.0), width=1.5, segments=2))

        # Two stepped beveled armor shroud plates on the outer fascia (catches grazing highlights from Breach lights).
        for xs in (-102.0, 102.0):
            parts.append(kit.soft(kit.box("fascia_plate", (xs, gy + sy * 22.0, -26.0), (164.0, 10.0, 24.0), "ShellPlate", bevel=2.4), levels=1, segments=2))
            parts.append(bevel_hard(kit.box("fascia_trim", (xs, gy + sy * 20.0, -58.0), (150.0, 8.0, 10.0), "ShellHull", bevel=0.0), width=1.4, segments=2))

        # Thin recessed structural blue edge vein seated inside an upper steel channel (Keel light language: edge vein only).
        parts.append(bevel_hard(kit.box("vein_lip_top", (0.0, gy + sy * 22.5, -5.0), (400.0, 6.0, 4.0), "ShellSteel", bevel=0.0), width=0.8, segments=2))
        parts.append(kit.box("vein_blue", (0.0, gy + sy * 22.0, -9.5), (396.0, 2.5, 3.0), "ShellGlowBlue", bevel=0.0))

        # Recessed baffled warm-white luminaire cove under the girder (Z = -75..-87): steel glare lips + dark backing + louvers + ShellLamp.
        ly = sy * 188.0
        parts.append(kit.box("cove_back", (0.0, ly, -75.0), (400.0, 22.0, 3.0), "ShellGrate", bevel=0.0))
        parts.append(kit.box("cove_lamp", (0.0, ly, -78.0), (400.0, 12.0, 2.5), "ShellLamp", bevel=0.0))
        for lip_s in (-1, 1):
            parts.append(bevel_hard(kit.box("cove_lip", (0.0, ly + lip_s * 10.5, -81.0), (400.0, 6.0, 12.0), "ShellSteel", bevel=0.0), width=1.2, segments=2))
        # Transverse anti-glare louver baffles every 50 cm across the luminaire cove.
        for k in range(-3, 4):
            parts.append(bevel_hard(kit.box("cove_baffle", (k * 50.0, ly, -82.0), (4.5, 17.0, 9.0), "ShellSteel", bevel=0.0), width=0.8, segments=2))

    # Sculpted transverse yoke ribs at X = -194 (seam half-yoke), X = 0 (hero center yoke), X = +194 (seam half-yoke).
    yoke_profile = [
        (-218.0, -4.0), (-218.0, -56.0), (-170.0, -76.0), (-100.0, -58.0),
        (100.0, -58.0), (170.0, -76.0), (218.0, -56.0), (218.0, -4.0),
    ]
    # Center full yoke (X -24..+24) with beveled lower keel spine and armor plate collar.
    parts.append(bevel_hard(plate_yz("yoke_center", yoke_profile, -24.0, 24.0, "ShellHull"), width=3.2, segments=3))
    parts.append(kit.soft(kit.box("yoke_cap", (0.0, 0.0, -63.0), (34.0, 210.0, 10.0), "ShellPlate", bevel=2.2), levels=1, segments=2))
    for sy in (-1, 1):
        parts.append(bevel_hard(kit.box("yoke_knee", (0.0, sy * 160.0, -68.0), (36.0, 44.0, 18.0), "ShellSteel", bevel=0.0), width=2.0, segments=2))
        parts.append(bevel_hard(kit.box("yoke_clamp", (0.0, sy * 218.0, -34.0), (42.0, 18.0, 56.0), "ShellSteel", bevel=0.0), width=2.4, segments=3))

    # End seam half-yokes at X = -200..-186 and +186..+200 (tile cleanly into adjacent segments).
    for x0, x1, xc in ((-200.0, -186.0, -193.0), (186.0, 200.0, 193.0)):
        parts.append(bevel_hard(plate_yz("yoke_end", yoke_profile, x0, x1, "ShellHull"), width=1.8, segments=2))
        parts.append(bevel_hard(kit.box("yoke_end_cap", (xc, 0.0, -61.0), (12.0, 200.0, 7.0), "ShellSteel", bevel=0.0), width=1.2, segments=2))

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
    """Breach overhead broken structural rib (pivot at ceiling underside Z=0, hangs to Z~-486; placed at 1.6x in game).

    Engineered to read cleanly from floor-level View 22, the catwalk bridge, and overhead cutaway:
      - Stepped octagonal ceiling anchor collar + 4 diagonal tension gusset knees (grounded load path into ceiling)
      - Swept chamfered-octagonal hull spine with stepped diagonal shear fracture, twin steel flange rails,
        recessed ShellGlowBlue side veins, 5 transverse stiffening yoke collars, and overlapping ShellPlate armor cheeks
      - Deeply recessed baffled warm-white luminaire trough (ShellLamp behind steel lips & 7 transverse louvers) along
        the floor-facing -Y inner belly so the rib lights its own silhouette cleanly without floating emitters
      - Asymmetric sheared armor shards, dark internal bulkhead, 3 containment rings around a multi-tube ShellGlowAmber
        core, and 4 organically sagging tubular cables with steel crimp ferrules.
    """
    sb_kit.reset_scene()
    parts = []

    # Rib spine centerline in YZ: graceful forward curve toward the Breach panoramic window (+Y), hanging down (-Z).
    n_seg = 12
    ts = [k / float(n_seg) for k in range(n_seg + 1)]

    def spine_pt(t):
        return Vector((0.0, 74.0 * math.sin(t * 1.25) - 10.0 * t, -352.0 * t))

    def spine_frame(t):
        dt = 0.015
        p0 = spine_pt(max(0.0, t - dt))
        p1 = spine_pt(min(1.0, t + dt))
        tang = (p1 - p0).normalized()                 # runs downward along rib (-Z, +Y)
        side = Vector((1.0, 0.0, 0.0))                # +X
        fwd = side.cross(tang).normalized()           # points toward +Y/+Z (dorsal face)
        if fwd.y < 0:
            fwd = -fwd
        return spine_pt(t), tang, side, fwd

    path = [spine_pt(t) for t in ts]

    # 1. Ceiling anchor collar & 4 diagonal tension gusset knees (grounded into ceiling Z = 0).
    parts.append(bevel_hard(kit.loft("anchor_base", [
        _ring(70.0, 90.0, 22.0, 0.0),
        _ring(70.0, 90.0, 22.0, -14.0),
        _ring(56.0, 74.0, 18.0, -28.0),
        _ring(46.0, 58.0, 14.0, -44.0),
    ], "ShellSteel"), width=2.2, segments=3))
    parts.append(kit.loft("anchor_recess", [_ring(50.0, 64.0, 16.0, -13.0), _ring(50.0, 64.0, 16.0, -24.0)], "ShellGrate"))
    # Four diagonal tension gusset knees bracing root into ceiling (+-X and +-Y).
    for sx in (-1, 1):
        gus = [Vector((sx * 64.0, 0.0, -8.0)), Vector((sx * 48.0, 14.0, -48.0)), Vector((sx * 32.0, 20.0, -84.0))]
        parts.append(bevel_hard(sweep("gusset_x", gus, 14.0, 22.0, "ShellSteel", side=Vector((0, 1, 0))), width=1.8, segments=2))
        parts.append(kit.soft(kit.box("gusset_fin_x", (sx * 52.0, 8.0, -34.0), (14.0, 34.0, 24.0), "ShellPlate", bevel=2.0), levels=1, segments=2))
    for sy in (-1, 1):
        gy_root = Vector((0.0, sy * 82.0, -10.0))
        gy_mid = Vector((0.0, sy * 54.0 + (10.0 if sy > 0 else 4.0), -46.0))
        gy_low = Vector((0.0, sy * 28.0 + 18.0, -82.0))
        parts.append(bevel_hard(sweep("gusset_y", [gy_root, gy_mid, gy_low], 28.0, 14.0, "ShellSteel", side=Vector((1, 0, 0))), width=1.8, segments=2))

    # 2. Main swept chamfered-octagonal hull spine with asymmetric diagonal shear at fracture tip.
    spine_sections = []
    for k, t in enumerate(ts):
        p, tang, side, fwd = spine_frame(t)
        w = 66.0 - 22.0 * t
        h = 52.0 - 16.0 * t
        ch = 11.0 - 3.5 * t
        ring_pts = chamfer_box_section(p, side, fwd, w, h, ch)
        if k == len(ts) - 1:
            # Stepped diagonal shear fracture along the tip rather than a blunt flat cap.
            shear_z = (-24.0, -10.0, 6.0, 14.0, 8.0, -16.0, -28.0, -20.0)
            ring_pts = [pt + tang * dz for pt, dz in zip(ring_pts, shear_z)]
        spine_sections.append(ring_pts)
    parts.append(kit.soft(kit.loft("rib_spine", spine_sections, "ShellHull"), levels=1, bevel=2.4, segments=2))

    # 3. Twin deep-profile side steel flange rails (+-X) with recessed ShellGlowBlue edge veins inside protective lips.
    for sx in (-1, 1):
        fl_upper, fl_lower, fl_back, vein_path = [], [], [], []
        for t in ts[:-1]:
            p, tang, side, fwd = spine_frame(t)
            w = 66.0 - 22.0 * t
            h = 52.0 - 16.0 * t
            xc = sx * (w * 0.5 + 5.5)
            fl_back.append(p + side * (xc - sx * 2.5))
            fl_upper.append(p + side * (xc + sx * 2.0) + fwd * (h * 0.24))
            fl_lower.append(p + side * (xc + sx * 2.0) - fwd * (h * 0.24))
            vein_path.append(p + side * (xc + sx * 3.0))
        parts.append(bevel_hard(sweep("flange_back", fl_back, 10.0, 40.0, "ShellSteel", side=Vector((1, 0, 0))), width=1.6, segments=2))
        parts.append(bevel_hard(sweep("flange_lip_hi", fl_upper, 9.0, 10.0, "ShellSteel", side=Vector((1, 0, 0))), width=1.4, segments=2))
        parts.append(bevel_hard(sweep("flange_lip_lo", fl_lower, 9.0, 10.0, "ShellSteel", side=Vector((1, 0, 0))), width=1.4, segments=2))
        parts.append(sweep("flange_vein", vein_path[1:], 2.6, 5.5, "ShellGlowBlue", side=Vector((1, 0, 0))))

    # 4. Five transverse structural stiffening yoke collars along the rib curve (strong grazing silhouette rhythm).
    for t_col in (0.16, 0.34, 0.52, 0.70, 0.86):
        p, tang, side, fwd = spine_frame(t_col)
        w = (66.0 - 22.0 * t_col) + 18.0
        h = (52.0 - 16.0 * t_col) + 14.0
        ch = 13.0 - 3.0 * t_col
        c_sections = [
            chamfer_box_section(p - tang * 9.5, side, fwd, w - 4.0, h - 4.0, ch),
            chamfer_box_section(p - tang * 5.5, side, fwd, w, h, ch),
            chamfer_box_section(p + tang * 5.5, side, fwd, w, h, ch),
            chamfer_box_section(p + tang * 9.5, side, fwd, w - 4.0, h - 4.0, ch),
        ]
        parts.append(bevel_hard(kit.loft("stiffener_collar", c_sections, "ShellSteel"), width=1.8, segments=2))
        # Side bolt clamp bosses on each collar.
        for sx in (-1, 1):
            b0 = p + side * (sx * (w * 0.5 + 3.0)) - tang * 4.0
            b1 = p + side * (sx * (w * 0.5 + 3.0)) + tang * 4.0
            parts.append(bevel_hard(sweep("collar_boss", [b0, b1], 6.0, 14.0, "ShellPlate", side=Vector((1, 0, 0))), width=1.0, segments=2))

    # 5. Layered stepped beveled armor cheek plates (ShellPlate) on dorsal (+Y) ridge and -Y shoulder panels.
    for t0, t1 in ((0.18, 0.32), (0.36, 0.50), (0.54, 0.68), (0.72, 0.84)):
        sub_ts = [t0 + (t1 - t0) * i / 3.0 for i in range(4)]
        dorsal_secs = []
        for t in sub_ts:
            p, tang, side, fwd = spine_frame(t)
            w = (66.0 - 22.0 * t) * 0.78
            h = 52.0 - 16.0 * t
            c = p + fwd * (h * 0.5 + 4.5)
            dorsal_secs.append(chamfer_box_section(c, side, fwd, w, 7.5, 2.5))
        parts.append(kit.soft(kit.loft("dorsal_plate", dorsal_secs, "ShellPlate"), levels=1, bevel=1.6, segments=2))
        # Twin beveled shoulder cheek plates flanking the recessed -Y luminaire trough.
        for sx in (-1, 1):
            cheek_secs = []
            for t in sub_ts:
                p, tang, side, fwd = spine_frame(t)
                w = 66.0 - 22.0 * t
                h = 52.0 - 16.0 * t
                c = p + side * (sx * (w * 0.34)) - fwd * (h * 0.5 + 3.5)
                cheek_secs.append(chamfer_box_section(c, side, fwd, w * 0.24, 6.5, 1.8))
            parts.append(kit.soft(kit.loft("belly_cheek", cheek_secs, "ShellPlate"), levels=1, bevel=1.4, segments=2))

    # 6. Recessed floor-facing (-Y) baffled warm-white luminaire trough (ShellLamp seated behind steel lips + 7 louvers).
    lum_ts = [0.14 + (0.80 - 0.14) * i / 10.0 for i in range(11)]
    lum_back, lum_lamp, lum_lip_l, lum_lip_r = [], [], [], []
    for t in lum_ts:
        p, tang, side, fwd = spine_frame(t)
        h = 52.0 - 16.0 * t
        base = p - fwd * (h * 0.5)
        lum_back.append(base - fwd * 1.5)
        lum_lamp.append(base - fwd * 4.5)
        lum_lip_l.append(base - side * 10.5 - fwd * 6.5)
        lum_lip_r.append(base + side * 10.5 - fwd * 6.5)
    parts.append(sweep("lum_reflector", lum_back, 19.0, 3.0, "ShellGrate", side=Vector((1, 0, 0))))
    parts.append(sweep("lum_strip", lum_lamp, 13.0, 2.6, "ShellLamp", side=Vector((1, 0, 0))))
    parts.append(bevel_hard(sweep("lum_lip_l", lum_lip_l, 4.8, 10.5, "ShellSteel", side=Vector((1, 0, 0))), width=1.0, segments=2))
    parts.append(bevel_hard(sweep("lum_lip_r", lum_lip_r, 4.8, 10.5, "ShellSteel", side=Vector((1, 0, 0))), width=1.0, segments=2))
    # Seven transverse anti-glare louver baffles inside the luminaire housing.
    for k in range(7):
        t_b = 0.19 + k * 0.095
        p, tang, side, fwd = spine_frame(t_b)
        h = 52.0 - 16.0 * t_b
        bc = p - fwd * (h * 0.5 + 6.5)
        b_secs = [
            chamfer_box_section(bc - tang * 2.2, side, fwd, 17.0, 8.5, 1.0),
            chamfer_box_section(bc + tang * 2.2, side, fwd, 17.0, 8.5, 1.0),
        ]
        parts.append(bevel_hard(kit.loft("lum_baffle", b_secs, "ShellSteel"), width=0.6, segments=2))

    # 7. Asymmetric sheared fracture shards, internal dark bulkhead, containment collars, and multi-tube amber core.
    p_end, t_end, s_end, f_end = spine_frame(0.96)
    # Peeled hull armor shards around the tear mouth.
    for sx, sy_off, drop, twist in ((-1.0, -14.0, 44.0, 10.0), (1.0, 12.0, 56.0, -12.0), (-0.4, 18.0, 36.0, 6.0)):
        sh0 = p_end + s_end * (sx * 18.0) + f_end * sy_off - t_end * 20.0
        sh1 = p_end + s_end * (sx * 24.0) + f_end * (sy_off * 1.25) + t_end * (drop * 0.55)
        sh2 = p_end + s_end * (sx * (27.0 + abs(twist) * 0.4)) + f_end * (sy_off * 1.45) + t_end * drop
        parts.append(bevel_hard(sweep("tear_shard", [sh0, sh1, sh2], 14.0, 5.0, "ShellHull", side=Vector((1, 0, 0))), width=1.0, segments=2))

    # Internal dark cylindrical bulkhead core emerging from fracture mouth.
    core_p0 = spine_pt(0.68)
    core_p1 = spine_pt(0.86)
    core_p2 = spine_pt(1.0) + Vector((0.0, 2.0, -26.0))
    core_p3 = spine_pt(1.0) + Vector((0.0, 4.0, -68.0))
    parts.append(tube_sweep("core_bulkhead", [core_p0, core_p1, core_p2], 14.5, 13.0, "ShellGrate", verts=12))
    # Bundled multi-tube glowing amber core (central main conduit + 2 offset plasma tubes).
    parts.append(tube_sweep("core_amber_main", [core_p1, core_p2, core_p3], 9.2, 7.8, "ShellGlowAmber", verts=12))
    for ox, oy, ext in ((-9.5, -5.0, -52.0), (9.5, 4.5, -44.0)):
        c_sub = [
            core_p1 + Vector((ox * 0.7, oy * 0.7, 0.0)),
            core_p2 + Vector((ox, oy, 6.0)),
            spine_pt(1.0) + Vector((ox * 1.05, oy * 1.05 + 3.0, ext)),
        ]
        parts.append(tube_sweep("core_amber_sub", c_sub, 4.4, 3.8, "ShellGlowAmber", verts=10))

    # Three machined containment collars around the exposed amber core + end cap ring.
    for z_frac, rad_c in ((0.88, 17.5), (0.98, 16.5)):
        pc, tc, sc, fc = spine_frame(z_frac)
        ring_lo = chamfer_box_section(pc - tc * 4.5, sc, fc, rad_c * 2.0, rad_c * 1.8, 5.0)
        ring_hi = chamfer_box_section(pc + tc * 4.5, sc, fc, rad_c * 2.0, rad_c * 1.8, 5.0)
        parts.append(bevel_hard(kit.loft("core_collar", [ring_lo, ring_hi], "ShellSteel"), width=1.4, segments=2))
    end_ring_c = spine_pt(1.0) + Vector((0.0, 3.0, -34.0))
    parts.append(bevel_hard(sb_kit.cyl("core_ring_low", end_ring_c, 15.5, 11.0, "ShellSteel", axis="Z", verts=12, bevel=0.0), width=1.4, segments=2))
    parts.append(bevel_hard(sb_kit.cyl("core_cap_tip", core_p3 + Vector((0.0, 0.0, 2.0)), 9.5, 6.0, "ShellSteel", axis="Z", verts=12, bevel=0.0), width=1.0, segments=2))

    # 8. Four organically curved sagging conduit cables with steel crimp ferrules.
    cable_specs = (
        ((-15.0, -8.0), (-24.0, -16.0), (-18.0, -6.0), 118.0, 3.6),
        ((16.0, -4.0), (26.0, 6.0), (20.0, 12.0), 148.0, 4.0),
        ((6.0, 11.0), (10.0, 20.0), (4.0, 14.0), 174.0, 3.2),
        ((-7.0, 10.0), (-14.0, 18.0), (-10.0, 12.0), 92.0, 3.0),
    )
    anchor_cable = spine_pt(0.90)
    for (x0, y0), (xm, ym), (x1, y1), drop, rad in cable_specs:
        p0 = anchor_cable + Vector((x0, y0, 0.0))
        pm = anchor_cable + Vector((xm, ym, -drop * 0.52))
        p1 = anchor_cable + Vector((x1, y1, -drop))
        cpath = []
        for i in range(9):
            u = i / 8.0
            pt = (1 - u) ** 2 * p0 + 2 * (1 - u) * u * pm + u ** 2 * p1
            cpath.append(pt)
        parts.append(tube_sweep("cable", cpath, rad, rad * 0.88, "ShellGrate", verts=8))
        # Steel crimp ferrules at root and severed tip.
        parts.append(sb_kit.cyl("cable_ferrule_top", p0 + Vector((0.0, 0.0, -3.0)), rad * 1.45, 7.0, "ShellSteel", axis="Z", verts=8, bevel=0.0))
        parts.append(sb_kit.cyl("cable_ferrule_tip", p1 + Vector((0.0, 0.0, 3.0)), rad * 1.30, 5.5, "ShellSteel", axis="Z", verts=8, bevel=0.0))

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


def _parse_only():
    only = None
    for arg in sys.argv[1:]:
        if arg.startswith("--only="):
            only = {item.strip() for item in arg.split("=", 1)[1].split(",") if item.strip()}
    return only


def main():
    kit.OUT.mkdir(parents=True, exist_ok=True)
    only = _parse_only()
    report_path = kit.OUT / "keel_depth_report.txt"
    existing = {}
    if only and report_path.exists():
        for raw in report_path.read_text(encoding="utf-8").splitlines():
            if ": " in raw:
                existing[raw.split(": ", 1)[0].strip()] = raw.strip()
    lines = []
    for short, fn in PIECES:
        full_name = kit.PREFIX + short
        if only is not None and short not in only and full_name not in only:
            if full_name in existing:
                lines.append(existing[full_name])
            continue
        parts = fn()
        obj = sb_kit.join(full_name, parts)
        kit.box_uvs(obj)
        line = f"{obj.name}: {sb_kit.triangle_count(obj)} tris, {sb_kit.bounds(obj)}, slots " + ", ".join(m.name for m in obj.data.materials)
        sb_kit.export_fbx(str(kit.OUT / (obj.name + ".fbx")), [obj])
        lines.append(line)
        print(line)
    report_path.write_text("\n".join(lines) + "\n", encoding="utf-8")
    import json
    palette_file = kit.ROOT / "Art/Export/palette.json"
    palette = json.loads(palette_file.read_text())
    for key, (colour, metallic, roughness, emission) in DEPTH_PALETTE.items():
        palette[key] = [list(colour), metallic, roughness, emission]
    with open(palette_file, "w", newline="") as f:
        crlf = "\r" + "\n"
        f.write(json.dumps(palette, indent=1).replace("\n", crlf) + crlf)


if __name__ == "__main__":
    main()
