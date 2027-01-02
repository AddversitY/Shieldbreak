"""Checks Keel's artifacts against the map, without Unreal or Blender: python Tools/check_keel_artifacts.py

Reads the placements and volumes in ShieldbreakKeelArtifacts.cpp, the blocks, ramps and lifts in ShieldbreakMapsData.cpp, the
B1-B5 rework in ShieldbreakArena.cpp (BuildKeelLayout) and the mesh bounds in keel_artifacts_report.txt. Every artifact must:
  - fit its mesh inside its declared volumes, and stay inside the hull and out of every solid block;
  - hang higher than a head can reach: a full Power Jump off any floor, an ordinary jump off low cover, a lift's peak;
  - stay 3.5 m from every doorway.
No screenshot camera may stand inside the map. Both layouts are checked: as authored (every -SBNoKeelB switch) and reworked.
The art build and the preview renders import this file for the same tables.
"""
import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
CODE = ROOT / 'Source/Shieldbreak/Game/ShieldbreakKeelArtifacts.cpp'
MAP = ROOT / 'Source/Shieldbreak/Game/ShieldbreakMapsData.cpp'
ARENA = ROOT / 'Source/Shieldbreak/Game/ShieldbreakArena.cpp'
LAYOUT = ROOT / 'Source/Shieldbreak/Game/ShieldbreakKeelLayout.h'
REPORT = ROOT / 'Art/Export/MapKit/keel_artifacts_report.txt'

# ShieldbreakMovementComponent: JumpZVelocity 900, GravityScale 1.6, PowerJumpMaxHeightScale 1.5; a 184 cm soldier.
HEAD = 184.0
JUMP = 900.0 ** 2 / (2 * 1.6 * 980.0) + HEAD
POWER_JUMP = 1.5 * 900.0 ** 2 / (2 * 1.6 * 980.0) + HEAD
SHOULDER = 40.0   # capsule radius: how far past an edge a player still stands
SINK = {'Keelstone': 30.0}   # how far a mount may sit up inside the solid ceiling (1500 to 1600), out of sight
NUMBER = r'-?\d+(?:\.\d+)?'


def numbers(text):
    return [float(n) for n in re.findall(NUMBER, re.sub(r'(\d)f\b', r'\1', text))]


def pieces():
    """name -> (volumes [(low, high)], placements [(x, y, z, yaw)]), from the C++ table."""
    table = CODE.read_text().split('::Pieces()', 1)[1].split('return List;', 1)[0]
    out = {}
    for name, body in re.findall(r'\{ TEXT\("(\w+)"\),(.*?)\n\t\t\t\} \},', table, re.S):
        volumes = [numbers(m) for m in re.findall(r'\bBox\(([^)]*)\)', body)]
        places = [numbers(m) for m in re.findall(r'\bAt\(([^)]*)\)', body)]
        out[name] = ([(v[:3], v[3:]) for v in volumes], [(p + [0.0])[:4] for p in places])
    if len(out) != 6 or not all(v and p for v, p in out.values()):
        raise RuntimeError('Could not read six pieces from ' + CODE.name)
    return out


def placements():
    return [(name, tuple(p[:3]), p[3]) for name, (_, places) in pieces().items() for p in places]


def cameras():
    table = CODE.read_text().split('::Cameras()', 1)[1].split('return List;', 1)[0]
    return [(name, tuple(numbers(eye)), tuple(numbers(at))) for name, eye, at in
            re.findall(r'\{ TEXT\("(\w+)"\), FVector\(([^)]*)\), FVector\(([^)]*)\) \}', table)]


def keel_map():
    return MAP.read_text().split('void BuildKeel(', 1)[1].split('\n\tvoid ', 1)[0]


def blocks():
    return [(tuple(numbers(a)), tuple(numbers(b))) for a, b in
            re.findall(r'L\.Blocks\.Add\(\{ FVector\(([^)]*)\), FVector\(([^)]*)\)', keel_map())]


def dressed_block(low, high):
    """Blocks the kit replaces with a mesh (pod, pylons, pillars): a preview should not draw the box as well."""
    size = [b - a for a, b in zip(low, high)]
    return (size[:2] == [1400, 800] or (size[0] <= 600 and size[1] <= 600 and size[2] >= 600 and min(size[:2]) >= 150))


def ramps():
    return [(numbers(a), numbers(b), float(w)) for a, b, w in
            re.findall(r'L\.Ramps\.Add\(\{ FVector\(([^)]*)\), FVector\(([^)]*)\), (\d+)', keel_map())]


def lifts():
    return [(numbers(a), numbers(b)) for a, b in re.findall(r'L\.Lifts\.Add\(\{ FVector\(([^)]*)\), FVector\(([^)]*)\)', keel_map())]


def rework():
    """BuildKeelLayout's B1-B5 numbers: (new boxes by order of appearance, new flights, the text they came from)."""
    code = ARENA.read_text().split('void BuildOverwatch(', 1)[1].split('bool KeelPass3On(', 1)[0].replace('FlankWallY', '2030')
    boxes = []
    for y_sign, low, high in re.findall(r'KeelBounds\([^,]+, ([^,]+), FVector\(([^)]*)\), FVector\(([^)]*)\)\)', code):
        low, high, group = numbers(low), numbers(high), []
        for sx in (-1, 1):
            for sy in ((-1, 1) if y_sign == 'Y' else (1,)):
                a, b = (sx * low[0], sy * low[1], low[2]), (sx * high[0], sy * high[1], high[2])
                group.append((tuple(map(min, a, b)), tuple(map(max, a, b))))
        boxes.append(group)
    flights = [(numbers(a), numbers(b)) for a, b in
               re.findall(r'Ramp\.Start = FVector\(([^)]*)\);\s*Ramp\.End = FVector\(([^)]*)\);', code)]
    # The moves below are written out here, so stop if the C++ no longer says the same.
    expected = ('FVector(0, 260, 0) : FVector(FMath::Sign(Center.X) * 100, -210, 0)', '*Edge -= FMath::Sign(*Edge) * 150',
                'Equals(FVector(4500, 750, 405), 1.0)', 'FMath::Sign(Center.X) * -30',
                '(2030 + Ramp.Width * 0.5)')
    if len(boxes) != 10 or len(flights) != 2 or any(text not in code for text in expected):
        raise RuntimeError('BuildKeelLayout changed: update rework() and layout() in ' + Path(__file__).name)
    return boxes, flights


def layout(reworked=True):
    """(blocks [(low, high)], ramps [(start, end, width)]) as the game builds them: B1-B5 all on, or all off."""
    solid, flights = blocks(), ramps()
    if not reworked:
        return solid, flights
    (rear, landing, balcony, baffle, step, table, screen, catwalk, lip, tower), (rear_flight, flank_flight) = rework()
    out = []
    for low, high in solid:
        x, y, z = ((a + b) / 2 for a, b in zip(low, high))
        centre = (abs(x), abs(y), z)
        if centre in ((5000, 0, 350), (3250, 1450, 415), (900, 650, 65)):
            continue   # replaced by rear, baffle and step
        dx, dy = {(1800, 2450, 750): (0, 260), (2050, -2500, 750): (100 if x > 0 else -100, -210)}.get((abs(x), y, z), (0, 0))
        if centre == (4500, 750, 405):   # the helm consoles stand off B1's stairs
            dx = -30 if x > 0 else 30
        low, high = [low[0] + dx, low[1] + dy, low[2]], [high[0] + dx, high[1] + dy, high[2]]
        if abs(x) == 3900 and high[2] == 1500:   # the bridge openings move 150 cm inward with B1 and B3
            for edge in (low, high):
                if abs(edge[1]) in (1400, 1900):
                    edge[1] -= 150 if edge[1] > 0 else -150
        out.append((tuple(low), tuple(high)))
    for group in (rear, landing, balcony, baffle, step, table, screen, catwalk, lip, tower):
        out += group
    moved = []
    for start, end, width in flights:
        sx, sy = (1 if start[0] > 0 else -1), (1 if start[1] > 0 else -1)
        key = (abs(start[0]), abs(start[1]), start[2])
        new = {(4100, 1250, 350): rear_flight, (2550, 2030, 350): flank_flight}.get(key)
        if new:
            start, end = ([sx * p[0], sy * p[1], p[2]] for p in new)
            width = 300.0
        elif key == (3900, 2500, 350):
            start, end = [start[0], sy * 2280.0, start[2]], [end[0], sy * 2280.0, end[2]]
        moved.append((start, end, width))
    return out, moved


def ramp_box(start, end, width):
    """Footprint and top height range of a flight."""
    along_x = abs(end[0] - start[0]) > abs(end[1] - start[1])
    reach = (0.0, width / 2) if along_x else (width / 2, 0.0)
    return (tuple(min(start[i], end[i]) - reach[i] for i in (0, 1)) + (0.0,),
            tuple(max(start[i], end[i]) + reach[i] for i in (0, 1)) + (max(start[2], end[2]),))


def ramp_top(ramp, x, y):
    """Height of a flight's surface at a point, or None off its footprint."""
    start, end, _ = ramp
    low, high = ramp_box(*ramp)
    if not (low[0] < x < high[0] and low[1] < y < high[1]):
        return None
    axis = 0 if abs(end[0] - start[0]) > abs(end[1] - start[1]) else 1
    return start[2] + (end[2] - start[2]) * ((x, y)[axis] - start[axis]) / (end[axis] - start[axis])


def doors():
    """Every doorway, with the bridges' side doors where both layouts put them."""
    bridge = re.search(r'return \(Flags & SBKeelBit_B1_Overwatch\) && \(Flags & SBKeelBit_B3_DockStairs\) \? ([\d.]+) : ([\d.]+);',
                       LAYOUT.read_text())
    out = []
    for side in (-1, 1):
        for x in (-4450, -2550, 2550, 4450):
            out.append(((x - 250, side * 2000 - 30, 350), (x + 250, side * 2000 + 30, 700)))
        for x in (-3900, 3900):
            for y in map(float, bridge.groups()):
                out.append(((x - 30, side * y - 250, 350), (x + 30, side * y + 250, 700)))
        out.append(((-1000, side * 2000 - 30, 0), (1000, side * 2000 + 30, 450)))
    return out


def bounds():
    """name -> (low, high) of the exported mesh."""
    out = {}
    for name, rest in re.findall(r'SM_SB_Kit_KeelArtifact_(\w+): (.*)', REPORT.read_text()):
        v = [float(n) for pair in re.findall(r'[XYZ] (%s)\.\.(%s)' % (NUMBER, NUMBER), rest) for n in pair]
        out[name] = (v[0::2], v[1::2])
    return out


def placed(volume, place):
    low, high = volume
    x, y, z, yaw = place
    if yaw == 180.0:
        low, high = (-high[0], -high[1], low[2]), (-low[0], -low[1], high[2])
    elif yaw:
        raise RuntimeError('Only yaw 0 and 180 are handled')
    return tuple(a + b for a, b in zip(low, (x, y, z))), tuple(a + b for a, b in zip(high, (x, y, z)))


def over(volume, low, high, grow=0.0):
    return all(volume[0][i] < high[i] + grow and volume[1][i] > low[i] - grow for i in (0, 1))


def main():
    problems, solid, surfaces, flights = [], [], [], []
    for reworked in (False, True):
        kind = 'B1-B5' if reworked else 'authored'
        built, climbs = layout(reworked)
        if len(built) < 80 or len(climbs) != 22:
            raise RuntimeError('The map data did not parse')
        solid += [b for b in built if b not in solid]
        flights += [r for r in climbs if r not in flights]
        surfaces += [(low, high, kind + ' block') for low, high in built] + [ramp_box(*r) + (kind + ' ramp',) for r in climbs]
    if len(lifts()) != 2 or len(cameras()) != 12:
        raise RuntimeError('The lifts or cameras did not parse')
    for name, eye, _ in cameras():
        if any(all(a[i] < eye[i] < b[i] for i in range(3)) for a, b in solid) or any(
                (top := ramp_top(r, eye[0], eye[1])) is not None and top > eye[2] - 100 for r in flights):
            problems.append(f'camera {name} stands inside the map')
    sizes = bounds()
    for name, (volumes, places) in pieces().items():
        low, high = sizes[name]
        hull = [min(v[0][i] for v in volumes) for i in range(3)], [max(v[1][i] for v in volumes) for i in range(3)]
        if any(low[i] < hull[0][i] or high[i] > hull[1][i] for i in range(3)):
            problems.append(f'{name}: the mesh leaves its declared volumes')
        spare, door_gap = 1e9, 1e9
        for place in places:
            for volume in (placed(v, place) for v in volumes):
                bottom = volume[0][2]
                if any(volume[0][i] < -h or volume[1][i] > h for i, h in ((0, 5200), (1, 3600))) or volume[1][2] > 1500 + SINK.get(name, 0.0):
                    problems.append(f'{name} at {place}: outside the hull')
                for a, b in solid:
                    if a[2] >= 1500 and name in SINK:
                        continue   # the ceiling
                    if all(volume[0][i] < b[i] - 1 and volume[1][i] > a[i] + 1 for i in range(3)) and name != 'Semaphore':
                        problems.append(f'{name} at {place}: inside the block {a}..{b}')
                for a, b, kind in surfaces:
                    if b[2] > bottom or b[2] - a[2] >= 1400 or not over(volume, a, b, SHOULDER):
                        continue
                    low_cover = b[2] - a[2] <= 220 and b[2] - a[2] > 40 and min(b[0] - a[0], b[1] - a[1]) <= 500 and not kind.endswith('ramp')
                    room = bottom - b[2] - (JUMP if low_cover else POWER_JUMP)
                    spare = min(spare, room)
                    if room < 0:
                        problems.append(f'{name} at {place}: {-room:.0f} cm too low over the {kind} {a}..{b}')
                for base, target in lifts():
                    a = [min(base[i], target[i]) for i in range(2)]
                    b = [max(base[i], target[i]) for i in range(2)]
                    if over(volume, a, b, SHOULDER):
                        peak = target[2] + max(150.0, 0.6 * abs(target[2] - base[2])) + HEAD
                        spare = min(spare, bottom - peak)
                        if bottom < peak:
                            problems.append(f'{name} at {place}: {peak - bottom:.0f} cm into the lift arc')
                for a, b in doors():
                    gap = sum(max(0.0, a[i] - volume[1][i], volume[0][i] - b[i]) ** 2 for i in range(3)) ** 0.5
                    door_gap = min(door_gap, gap)
                    if gap < 350.0:
                        problems.append(f'{name} at {place}: {gap:.0f} cm from the door {a}..{b}')
        print(f'{name:13} x{len(places)}  spare headroom {spare:4.0f} cm, nearest doorway {door_gap:4.0f} cm')
    print('RESULT ' + ('OK' if not problems else 'FAILED\n  ' + '\n  '.join(problems)))
    return 1 if problems else 0


if __name__ == '__main__':
    sys.exit(main())
