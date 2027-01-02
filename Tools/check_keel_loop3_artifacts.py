"""Checks Keel's loop 3 set pieces without Unreal or Blender: python Tools/check_keel_loop3_artifacts.py

Reads the table in ShieldbreakKeelLoop3Artifacts.cpp, the exported FBX files themselves, and the map data through
check_keel_artifacts.py (both layouts: B1-B5 on, and off). Fails if:
  - an FBX is missing, differs from the build report, has an unknown material slot or leaves its declared volumes;
  - everything placed is over 16,000 triangles;
  - a piece is in a solid block, outside the hull, or in the way of dressing that is already there;
  - a piece hangs lower than a head can reach: a Power Jump off any floor, a jump off low cover, a lift rider;
  - a piece is within 2 m above a door's opening, or beside or in front of it;
  - the two halves of the map differ, or the C++ lost one of its no-cost settings.
The art build imports this file for the same table.
"""
import math
import re
import struct
import sys
import zlib
from collections import namedtuple
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))   # Blender does not add a script's own folder
import check_keel_artifacts as base  # noqa: E402

ROOT = Path(__file__).resolve().parents[1]
CODE = ROOT / 'Source/Shieldbreak/Game/ShieldbreakKeelLoop3Artifacts.cpp'
KIT = ROOT / 'Art/Export/MapKit'
REPORT = KIT / 'keel_loop3_artifacts_report.txt'
PREFIX = 'SM_SB_Kit_KeelLoop3_'
BUDGET = 16000
SLOTS = {'M_HullPlate', 'M_HullFrame', 'M_HullAmber', 'M_ShellLamp', 'M_Ivory'}
OVER_DOOR = 200.0       # clear wall between a door's opening and anything over it
RIDER = 160.0           # a lift rider drifts at most this far off the line before the top of the arc
SETTINGS = ('SetCollisionEnabled(ECollisionEnabled::NoCollision)', 'SetGenerateOverlapEvents(false)', 'SetCanEverAffectNavigation(false)',
            'SetCastShadow(false)', 'bAffectDistanceFieldLighting = false', 'bAffectDynamicIndirectLighting = false', 'SBNoKeelLoop3Artifacts')
Piece = namedtuple('Piece', 'team volumes places')


def pieces():
    """name -> Piece(team, [(low, high)], [(x, y, z, yaw)]) from the C++ table."""
    table = CODE.read_text().split('::Pieces()', 1)[1].split('return List;', 1)[0]
    out = {}
    for name, team, body in re.findall(r'\{ TEXT\("(\w+)"\), (true|false),(.*?)\n\t\t\t\} \},', table, re.S):
        volumes = [base.numbers(m) for m in re.findall(r'\bBox\(([^)]*)\)', body)]
        places = [base.numbers(m) for m in re.findall(r'\bAt\(([^)]*)\)', body)]
        out[name] = Piece(team == 'true', [(v[:3], v[3:]) for v in volumes], [tuple((p + [0.0])[:4]) for p in places])
    if len(out) != table.count('{ TEXT(') or not out or not all(p.volumes and p.places for p in out.values()):
        raise RuntimeError('Could not read the table in ' + CODE.name)
    return out


def placed(volume, place):
    """World box of a mesh-space box, for the quarter turns the table uses."""
    x, y, z, yaw = place
    if yaw % 90:
        raise RuntimeError('Only quarter turns are handled')
    c, s = round(math.cos(math.radians(yaw))), round(math.sin(math.radians(yaw)))
    low, high = volume
    corners = [(x + px * c - py * s, y + px * s + py * c) for px in (low[0], high[0]) for py in (low[1], high[1])]
    return ((min(p[0] for p in corners), min(p[1] for p in corners), z + low[2]),
            (max(p[0] for p in corners), max(p[1] for p in corners), z + high[2]))


def meets(a, b, slack=1.0):
    return all(a[0][i] < b[1][i] - slack and a[1][i] > b[0][i] + slack for i in range(3))


# ---- FBX ------------------------------------------------------------------------------------------------------------
def read_fbx(path):
    """(triangles, low, high, slots) of a binary FBX in cm, with the node transform applied. Read this way, the loop 2
    files that are already in the game match their report, so a file that matches its own report imports the same way round."""
    data = path.read_bytes()
    if data[:20] != b'Kaydara FBX Binary  ':
        raise RuntimeError(path.name + ' is not a binary FBX (a Git LFS pointer?)')
    wide = struct.unpack_from('<I', data, 23)[0] >= 7500
    head, size = ('<QQQB', 25) if wide else ('<IIIB', 13)
    found = {'Vertices': [], 'PolygonVertexIndex': [], 'Material': [], 'Geometry': [], 'Lcl Rotation': [0.0] * 3, 'Lcl Scaling': [1.0] * 3}

    def value(at):
        kind, at = chr(data[at]), at + 1
        if kind in 'SR':
            n = struct.unpack_from('<I', data, at)[0]
            return data[at + 4:at + 4 + n], at + 4 + n
        if kind in 'fdlib':
            n, packed, length = struct.unpack_from('<III', data, at)
            raw = data[at + 12:at + 12 + length]
            return struct.unpack(f'<{n}{"?" if kind == "b" else "q" if kind == "l" else kind}', zlib.decompress(raw) if packed else raw), at + 12 + length
        code = {'Y': '<h', 'C': '<?', 'I': '<i', 'F': '<f', 'D': '<d', 'L': '<q'}[kind]
        return struct.unpack_from(code, data, at)[0], at + struct.calcsize(code)

    def walk(at, end, inside):
        while at < end:
            stop, count, _, n = struct.unpack_from(head, data, at)
            if not stop:
                return
            name = data[at + size:at + size + n].decode()
            at += size + n
            values = []
            for _ in range(count):
                item, at = value(at)
                values.append(item)
            if name in ('Vertices', 'PolygonVertexIndex'):
                found[name].append(values[0])
            elif name in ('Material', 'Geometry') and inside == 'Objects':
                found[name].append(values[1].split(b'\0')[0].decode())
            elif name == 'P' and inside == 'Model' and values[0].decode() in found:
                found[values[0].decode()] = values[4:7]
            if name in ('Objects', 'Geometry', 'Model', 'Properties70'):
                walk(at, stop, inside if name == 'Properties70' else name)
            at = stop

    walk(27, len(data), '')
    if len(found['Geometry']) != 1 or len(found['Vertices']) != 1:
        raise RuntimeError(path.name + ' does not hold exactly one mesh')
    points, corners = found['Vertices'][0], found['PolygonVertexIndex'][0]
    # The node carries the exporter's Y mirror as a scale and a half turn. 100 there is its metre scale, not a size.
    scale = [c / 100.0 if abs(c) > 50.0 else c for c in found['Lcl Scaling']]
    axes = [[c * scale[i] for c in points[i::3]] for i in range(3)]
    for axis, angle in enumerate(found['Lcl Rotation']):
        c, s = math.cos(math.radians(angle)), math.sin(math.radians(angle))
        u, v = axes[(axis + 1) % 3], axes[(axis + 2) % 3]
        axes[(axis + 1) % 3], axes[(axis + 2) % 3] = [a * c - b * s for a, b in zip(u, v)], [a * s + b * c for a, b in zip(u, v)]
    axes[0] = [-c for c in axes[0]]   # Unreal turns the scene half way round and flips Y: together, X
    polygons = sum(1 for c in corners if c < 0)
    return len(corners) - 2 * polygons, [min(a) for a in axes], [max(a) for a in axes], found['Material']


def report():
    """name -> (triangles, low, high, slots) from the build report."""
    out = {}
    for line in REPORT.read_text().splitlines():
        name, tris, rest, slots = re.match(PREFIX + r'(\w+): (\d+) tris, \d+ verts, (.*), slots (.+)$', line).groups()
        v = [float(n) for pair in re.findall(r'[XYZ] (%s)\.\.(%s)' % (base.NUMBER, base.NUMBER), rest) for n in pair]
        out[name] = (int(tris), v[0::2], v[1::2], slots.split(', '))
    return out


# ---- What is already there --------------------------------------------------------------------------------------------
def dressing(trusses=(1000, 1800, 3500), louvres=True):
    """(name, box) of the existing art near the set pieces, from ShieldbreakArena.cpp's placements and the kit reports.
    The defaults are loop 4's ceiling; check_keel_loop5_declutter.py passes loop 5's."""
    out = []

    def add(name, x, y, z):
        """Ranges of |x| or x, y and z; a pair of ranges is mirrored by the caller."""
        out.append((name, ((x[0], y[0], z[0]), (x[1], y[1], z[1]))))

    for sx in (-1, 1):
        def side(a, b):
            return tuple(sorted((sx * a, sx * b)))
        for x in trusses:
            add('vault truss', side(x - 42, x + 42), (-1970, 1970), (1100, 1500))
            for sy in (-1, 1):   # its corbel, down the band wall
                add('truss corbel', side(x - 42, x + 42), tuple(sorted((sy * 1970, sy * 1600))), (900, 1500))
        for x in (1400, 2060, 2460, 2860, 3240) if louvres else ():
            add('louvres', side(x - 196, x + 196), (-1771, 1771), (1392, 1500))
        add('command canopy', side(3900, 4700), (-800, 800), (1235, 1500))
        # The leaning vault plates on the band walls (both faces) and the two long hulls: 5 m tall, 1.76 m deep.
        for a, b in ((1000, 2300), (2800, 4200)):
            for low, high in ((1794, 1970), (2030, 2206)):
                for sy in (-1, 1):
                    add('vault plate', side(a, b), tuple(sorted((sy * low, sy * high))), (1000, 1500))
        add('south hull vault', side(0, 5200), (-3600, -3424), (1000, 1500))
        for x in (1000, 2600, 3400):
            add('vent fan', side(x - 150, x + 150), (-3600, -3500), (700, 1000))
        for y, half_y in ((700, 424), (-700, 424)):
            add('deck pillar', side(2100 - 374, 2100 + 374), (y - half_y, y + half_y), (350, 1500))
        add('Breach column', side(1800 - 370, 1800 + 370), (2710 - 320, 2710 + 320), (0, 1500))
        add('Breach column', side(800 - 370, 800 + 370), (2800 - 270, 2800 + 270), (0, 1500))
        add('Galleries column', side(2150 - 320, 2150 + 320), (-2710 - 320, -2710 + 320), (0, 1500))
        for x in (1300, 2800):
            add('torn rib', side(x - 175, x + 175), (2600 - 175, 2600 + 175), (714, 1500))
        # The shell's door cowls and the beacon on top of each.
        for sy in (-1, 1):
            for x in (2550, 4450):
                add('door cowl', side(x - 340, x + 340), tuple(sorted((sy * 1880, sy * 2120))), (350, 880))
            for y in (1500, 1650):
                add('door cowl', side(3780, 4020), tuple(sorted((sy * (y - 340), sy * (y + 340)))), (350, 880))
    for sy in (-1, 1):
        add('trench portal', (-1090, 1090), tuple(sorted((sy * 1909, sy * 2091))), (0, 540))
        for x in (-167, 833):   # row 1, third panel of each lintel block, on both faces
            for low, high in ((1864, 1970), (2030, 2136)):
                add('brain tank', (x - 131, x + 131), tuple(sorted((sy * low, sy * high))), (873, 1077))
    add('torn rib', (-175, 175), (2425, 2775), (714, 1500))
    add('reactor crown', (-525, 525), (-3267, -2333), (610, 1500))
    for name, (volumes, places) in base.pieces().items():
        for place in places:
            out += [('loop 2 ' + name, base.placed(v, place)) for v in volumes]
    return out


def main():
    problems, table, listed = [], pieces(), report()
    code = CODE.read_text()
    problems += [f'the C++ no longer has {text}' for text in SETTINGS if text not in code]
    if re.search(r'LightComponent', code):
        problems.append('the C++ adds a light')
    surfaces, walls, flights = [], [], []
    for reworked in (False, True):
        built, climbs = base.layout(reworked)
        if len(built) < 80 or len(climbs) != 22:
            raise RuntimeError('The map data did not parse')
        kind = 'B1-B5' if reworked else 'authored'
        walls += [b for b in built if b not in walls]
        flights += [r for r in climbs if r not in flights]
        surfaces += [(a, b, kind + ' block') for a, b in built] + [base.ramp_box(*r) + (kind + ' ramp',) for r in climbs]
    there, doors, total, every = dressing(), base.doors(), 0, []
    print(f'{"piece":13} placed  tris  total  spare headroom  over doors')
    for name, piece in table.items():
        path = KIT / f'{PREFIX}{name}.fbx'
        if not path.exists() or name not in listed:
            problems.append(f'{name}: not built (run BuildKeelLoop3Artifacts.ps1)')
            continue
        tris, low, high, slots = read_fbx(path)
        r_tris, r_low, r_high, r_slots = listed[name]
        if tris != r_tris or sorted(slots) != sorted(r_slots) or any(abs(a - b) > 0.2 for a, b in zip(low + high, r_low + r_high)):
            problems.append(f'{name}: the FBX ({tris} tris, {low}..{high}, {slots}) and the report differ')
        if set(slots) - SLOTS:
            problems.append(f'{name}: unknown slots {sorted(set(slots) - SLOTS)}')
        if piece.team != ('M_Ivory' in slots):
            problems.append(f'{name}: the M_Ivory slot belongs on the team pieces, and only there')
        if any(low[i] < min(v[0][i] for v in piece.volumes) - 0.1 or high[i] > max(v[1][i] for v in piece.volumes) + 0.1 for i in range(3)):
            problems.append(f'{name}: the mesh leaves its declared volumes')
        total += tris * len(piece.places)
        spare, door_gap = 1e9, 1e9
        mirror = {(-p[0] + 0.0, p[1]) for p in piece.places}
        if mirror != {(p[0], p[1]) for p in piece.places}:
            problems.append(f'{name}: the two halves differ')
        for place in piece.places:
            for volume in (placed(v, place) for v in piece.volumes):
                spot, bottom = f'{name} at {place}', volume[0][2]
                every.append((name, place, volume))
                if any(volume[0][i] < -h or volume[1][i] > h for i, h in ((0, 5200), (1, 3600))) or volume[1][2] > 1500:
                    problems.append(f'{spot}: outside the hull')
                problems += [f'{spot}: inside the block {a}..{b}' for a, b in walls if meets(volume, (a, b))]
                problems += [f'{spot}: in the way of the {what}' for what, other in there if meets(volume, other)]
                for a, b, kind in surfaces:
                    if b[2] > bottom or b[2] - a[2] >= 1400 or not base.over(volume, a, b, base.SHOULDER):
                        continue
                    low_cover = 40 < b[2] - a[2] <= 220 and min(b[0] - a[0], b[1] - a[1]) <= 500 and not kind.endswith('ramp')
                    room = bottom - b[2] - (base.JUMP if low_cover else base.POWER_JUMP)
                    spare = min(spare, room)
                    if room < 0:
                        problems.append(f'{spot}: {-room:.0f} cm too low over the {kind} {a}..{b}')
                for start, target in base.lifts():
                    a, b = ([pick(start[i], target[i]) for i in range(2)] for pick in (min, max))
                    if base.over(volume, a, b, RIDER):
                        peak = target[2] + max(150.0, 0.6 * abs(target[2] - start[2])) + base.HEAD
                        spare = min(spare, bottom - peak)
                        if bottom < peak:
                            problems.append(f'{spot}: {peak - bottom:.0f} cm into the lift arc')
                for a, b in doors:
                    # The passage: the opening and 3.5 m out on both sides of the wall.
                    axis = 0 if b[0] - a[0] < 100 else 1
                    near, far = list(a), list(b)
                    near[axis] -= 350.0
                    far[axis] += 350.0
                    if base.over(volume, near, far):
                        door_gap = min(door_gap, bottom - b[2])
                        if bottom - b[2] < OVER_DOOR:
                            problems.append(f'{spot}: only {bottom - b[2]:.0f} cm over the door {a}..{b}')
        over = f'{door_gap:.0f} cm' if door_gap < 1e9 else 'none near'
        print(f'{name:13} x{len(piece.places):<5} {tris:5} {tris * len(piece.places):6}  {spare:8.0f} cm     {over}')
    for i, (name, place, volume) in enumerate(every):
        problems += [f'{name} at {place} meets {other} at {spot}' for other, spot, box in every[i + 1:]
                     if (name, place) != (other, spot) and meets(volume, box)]
    print(f'All placed: {sum(len(p.places) for p in table.values())} pieces, {total} triangles (budget {BUDGET})')
    if total > BUDGET:
        problems.append(f'{total} triangles are over the {BUDGET} budget')
    print('RESULT ' + ('OK' if not problems else 'FAILED\n  ' + '\n  '.join(problems)))
    return 1 if problems else 0


if __name__ == '__main__':
    sys.exit(main())
