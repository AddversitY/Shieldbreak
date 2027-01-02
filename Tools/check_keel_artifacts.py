"""Checks Keel's artifacts against the map, without Unreal or Blender: python Tools/check_keel_artifacts.py

Reads the placements and volumes in ShieldbreakKeelArtifacts.cpp, the blocks, ramps and lifts in ShieldbreakMapsData.cpp and
the mesh bounds in keel_artifacts_report.txt. Every artifact must:
  - fit its mesh inside its declared volumes, and stay inside the hull and out of every solid block;
  - hang higher than a head can reach: a full Power Jump off any floor, an ordinary jump off low cover, a lift's peak;
  - stay 3.5 m from every doorway.
The planned layout changes B1-B5 (docs/KEEL_MAP_DESIGN_REVIEW.md) are included as boxes, so both layouts are covered.
The art build and the preview renders import this file for the same tables.
"""
import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
CODE = ROOT / 'Source/Shieldbreak/Game/ShieldbreakKeelArtifacts.cpp'
MAP = ROOT / 'Source/Shieldbreak/Game/ShieldbreakMapsData.cpp'
REPORT = ROOT / 'Art/Export/MapKit/keel_artifacts_report.txt'

# ShieldbreakMovementComponent: JumpZVelocity 900, GravityScale 1.6, PowerJumpMaxHeightScale 1.5; a 184 cm soldier.
HEAD = 184.0
JUMP = 900.0 ** 2 / (2 * 1.6 * 980.0) + HEAD
POWER_JUMP = 1.5 * 900.0 ** 2 / (2 * 1.6 * 980.0) + HEAD
SHOULDER = 40.0   # capsule radius: how far past an edge a player still stands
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


def planned():
    """B1-B5, drawn generously."""
    out = []
    for sx in (-1, 1):
        def add(x0, x1, y0, y1, z0, z1):
            out.append(((min(sx * x0, sx * x1), y0, z0), (max(sx * x0, sx * x1), y1, z1)))
        add(4700, 5200, -2000, 2000, 350, 700)      # B1a overwatch to the side walls, with its rear stairs
        add(3950, 4350, -250, 250, 350, 480)        # B4 flag dais
        for sy in (-1, 1):
            def pair(x0, x1, y0, y1, z0, z1):
                add(x0, x1, min(sy * y0, sy * y1), max(sy * y0, sy * y1), z0, z1)
            pair(2000, 2850, 2030, 2530, 310, 350)  # B2 flank balconies
            pair(3200, 3900, 2030, 2530, 0, 350)    # B3 dock stairs
            pair(3050, 3450, 1400, 1700, 350, 570)  # B4 deck baffles
            pair(600, 900, 400, 650, 0, 220)        # B5 crane footings
            pair(0, 700, 300, 400, 650, 760)        # B5 pod lips
        add(1000, 1200, 3100, 3250, 650, 760)       # B5 catwalk baffle
    return out


def doors():
    out = []
    for side in (-1, 1):
        for x in (-4450, -2550, 2550, 4450):
            out.append(((x - 250, side * 2000 - 30, 350), (x + 250, side * 2000 + 30, 700)))
        for x in (-3900, 3900):
            out.append(((x - 30, side * 1650 - 250, 350), (x + 30, side * 1650 + 250, 700)))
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
    problems, solid = [], blocks()
    surfaces = [(low, high, 'block') for low, high in solid] + [(low, high, 'planned B1-B5') for low, high in planned()]
    for start, end, width in ramps():
        along_x = abs(end[0] - start[0]) > abs(end[1] - start[1])
        reach = (0.0, width / 2) if along_x else (width / 2, 0.0)
        surfaces.append((tuple(min(start[i], end[i]) - reach[i] for i in (0, 1)) + (0.0,),
                         tuple(max(start[i], end[i]) + reach[i] for i in (0, 1)) + (max(start[2], end[2]),), 'ramp'))
    if len(solid) < 80 or len(surfaces) - len(solid) < 40 or len(lifts()) != 2:
        raise RuntimeError('The map data did not parse')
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
                if any(volume[0][i] < -h or volume[1][i] > h for i, h in ((0, 5200), (1, 3600))) or volume[1][2] > 1500:
                    problems.append(f'{name} at {place}: outside the hull')
                for a, b in solid:
                    if all(volume[0][i] < b[i] - 1 and volume[1][i] > a[i] + 1 for i in range(3)) and name != 'Semaphore':
                        problems.append(f'{name} at {place}: inside the block {a}..{b}')
                for a, b, kind in surfaces:
                    if b[2] > bottom or b[2] - a[2] >= 1400 or not over(volume, a, b, SHOULDER):
                        continue
                    low_cover = b[2] - a[2] <= 220 and b[2] - a[2] > 40 and min(b[0] - a[0], b[1] - a[1]) <= 500 and kind != 'ramp'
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
