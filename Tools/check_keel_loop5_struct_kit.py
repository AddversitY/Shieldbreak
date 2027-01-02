"""Checks Keel's loop 5 structural kit without Unreal or Blender: python Tools/check_keel_loop5_struct_kit.py

Reads the exported FBX files themselves, the build report, the map data (both layouts: B1-B5 on, and off) and the C++, and plans
the same placements the game does, under loop 5's trusses and loop 4's. Fails if:
  - an FBX is missing, empty, differs from the build report, or has a slot the game does not bind;
  - a piece or the whole kit is outside its triangle budget, or a mesh is outside its declared size;
  - a mesh path the C++ loads has no FBX, or an FBX has no C++ name;
  - the two halves of the map differ;
  - a piece is stretched past its limits, reaches into a door, leaves the hull, or meets a hanging set piece;
  - a piece stands on the walking surface of a ramp or a deck by more than the 2.5 cm rim;
  - the C++ lost a flag, one of the kit's no-cost settings, or its one-line hook in the arena.
The art build imports this file for the same limits.
"""
import math
import re
import sys
from collections import Counter, namedtuple
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))   # Blender does not add a script's own folder
import check_keel_artifacts as base  # noqa: E402
import check_keel_loop3_artifacts as loop3  # noqa: E402

ROOT = Path(__file__).resolve().parents[1]
GAME = ROOT / 'Source/Shieldbreak/Game'
CODE = GAME / 'ShieldbreakKeelLoop5StructKit.cpp'
ARENA = GAME / 'ShieldbreakArena.cpp'
KIT = ROOT / 'Art/Export/MapKit'
REPORT = KIT / 'keel_loop5_struct_kit_report.txt'
PREFIX = 'SM_SB_Kit_KeelLoop5_'
IMPORT = ROOT / 'Tools/ImportKeelLoop5StructKit.bat'
PIECE_TRIS, KIT_TRIS = (250, 900), 4000
SLOTS = {'M_HullPlate', 'M_HullFrame', 'M_AlienDark', 'M_HullAmber', 'M_Ivory', 'M_ShellPlate'}
# What each mesh has to fill, in its own space: low and high corner. stretch: how far the game may scale X and Z.
Limit = namedtuple('Limit', 'low high stretch_x stretch_z')
LIMITS = {
    'RampStringer': Limit((-100, -9, -46), (100, 17.3, 2.4), (0.8, 1.25), (1.0, 1.0)),
    'CoverArmor': Limit((-75, -10, 0), (75, 20.3, 162.2), (0.6, 1.4), (0.6, 1.63)),
    'PlatformFascia': Limit((-100, -9, -58), (100, 20.9, 2.4), (0.45, 1.45), (0.7, 1.0)),
    'WallButtress': Limit((-80, 0, 0), (80, 23, 380), (0.6, 1.25), (0.7, 1.25)),
    'CornerCap': Limit((-19, -19, 0), (22, 22, 162.4), (1.0, 1.0), (0.6, 1.6)),
}
HULL_SKIN = 14.0   # the thickest hull plating already on a face (WallDark, 2 cm off the block)
SETTINGS = ('SetNetAddressable()', 'SetCollisionEnabled(ECollisionEnabled::NoCollision)', 'SetGenerateOverlapEvents(false)',
            'SetCanEverAffectNavigation(false)', 'SetCastShadow(false)', 'bAffectDistanceFieldLighting = false',
            'bAffectDynamicIndirectLighting = false', 'RF_Transient', 'SBNoKeelLoop5StructKit', 'SBNoMapArt', 'SBNoKeelShell', 'NM_DedicatedServer',
            'KeelPackKit', '/Game/Shieldbreak/Art/MapKit/%s.%s', 'SM_SB_Kit_KeelLoop5_%s')
Place = namedtuple('Place', 'kind x y z yaw pitch sx sz')   # pitch: a stringer's tilt, in degrees


def shape_problems(name, points, tris):
    """What is wrong with a piece's triangle count and vertices."""
    limit, out = LIMITS[name], []
    if not PIECE_TRIS[0] <= tris <= PIECE_TRIS[1]:
        out.append(f'{name}: {tris} triangles, wanted {PIECE_TRIS[0]}..{PIECE_TRIS[1]}')
    low, high = ([pick(p[i] for p in points) for i in range(3)] for pick in (min, max))
    if any(abs(a - b) > 0.15 for a, b in zip(low + high, limit.low + limit.high)):
        out.append(f'{name}: spans {[round(v, 2) for v in low]}..{[round(v, 2) for v in high]}, wanted {limit.low}..{limit.high}')
    return out


# ---- The plan, as in the C++ between PLAN BEGIN and PLAN END ------------------------------------------------------------
def constants():
    code = CODE.read_text().split('PLAN BEGIN', 1)[1].split('PLAN END', 1)[0]
    values = {k: float(v) for k, v in re.findall(r'(\w+) = (\d+\.\d+)[,;]', code)}
    corbel = re.search(r'DeckEdge = ([\d.]+), WallY = ([\d.]+), DeckZ = ([\d.]+), CorbelZ = ([\d.]+);', code)
    posts = [tuple(base.numbers(m)) for m in re.findall(r'\{ ([-\d., ]+) \},', code.split('WallPosts[]', 1)[1].split('};', 1)[0])]
    if len(posts) != 2 or not corbel or any(k not in values for k in ('StringerLength', 'ArmorWidth', 'FasciaHeight', 'ButtressHeight', 'CapHeight', 'RampMargin', 'PodSkin')):
        raise RuntimeError('Could not read the plan in ' + CODE.name)
    return values, posts, [float(n) for n in corbel.groups()]


def trusses(decluttered):
    """Where the vault trusses hang, from ShieldbreakKeelLoop5Declutter.cpp."""
    row = re.search(r'double %s\[\] = \{(.*?)\};' % ('Bays' if decluttered else 'Loop4'), (GAME / 'ShieldbreakKeelLoop5Declutter.cpp').read_text())
    return base.numbers(row.group(1))


Side = namedtuple('Side', 'along_x out plane start end')


def half_up(value):
    return int(math.floor(value + 0.5))


class Plan:
    def __init__(self, solids, ramps, thickness, hung):
        """solids: [(low, high)]; ramps: [(start, end, width)]; thickness: one per ramp; hung: the trusses' x."""
        self.c, posts, (deck_edge, wall_y, deck_z, corbel_z) = constants()
        self.solids, self.ramps, self.out = solids, list(zip(ramps, thickness)), []
        for low, high in solids:
            size = [b - a for a, b in zip(low, high)]
            long, short = max(size[:2]), min(size[:2])
            if size == [1400, 800, 250] and abs(low[0] + high[0]) < 1:
                self.pod(low, high)
            elif short >= 90 and size[2] >= 90 and (size[2] <= 260 and long <= 900 or size[2] <= 450 and long <= 400):
                self.cover(low, high)
            elif high[2] >= 1499 and low[2] < 1100 and short >= 150 and long <= 600:
                self.pillar(low, high)
            elif 300 <= high[2] <= 720 and short >= 90 and long >= 700:
                self.deck(low, high)
        for (start, end, width), _ in self.ramps:
            self.ramp(start, end, width)
        for x, y, out, z0, z1 in posts:
            for sx in (-1, 1):
                for sy in (-1, 1):
                    self.pilaster(Side(True, sy * out, sy * y, 0, 0), sx * x, z0, z1, 1.0)
        half = self.c['ButtressWidth'] / 2
        for x in hung:
            for sy in (-1, 1) if abs(x) >= deck_edge else ():
                side = Side(True, -sy, sy * wall_y, x - half, x + half)
                if len(self.showing(side, deck_z, corbel_z, 2 * half)) == 1:
                    self.pilaster(side, x, deck_z, corbel_z, 1.0)

    @staticmethod
    def sides(low, high):
        return [Side(False, 1, high[0], low[1], high[1]), Side(False, -1, low[0], low[1], high[1]),
                Side(True, 1, high[1], low[0], high[0]), Side(True, -1, low[1], low[0], high[0])]

    @staticmethod
    def cut(spans, start, end):
        left = []
        for a, b in spans:
            if end <= a or start >= b:
                left.append((a, b))
                continue
            left += [(a, start)] if start > a else []
            left += [(end, b)] if end < b else []
        return left

    def against(self, side, z0, z1):
        probe, n, a = side.plane + side.out * 8, int(side.along_x), int(not side.along_x)
        return [(low[a], high[a], low[2], high[2]) for low, high in self.solids
                if low[n] < probe < high[n] and low[2] < z1 - 1 and high[2] > z0 + 1]

    def showing(self, side, z0, z1, shortest):
        spans = [(side.start, side.end)]
        for start, end, _, _ in self.against(side, z0, z1):
            spans = self.cut(spans, start, end)
        probe, n, a = side.plane + side.out * 8, int(side.along_x), int(not side.along_x)
        for ramp, thickness in self.ramps:
            low, high = base.ramp_box(*ramp)
            bottom = min(ramp[0][2], ramp[1][2]) - thickness
            if low[n] < probe < high[n] and bottom < z1 - 1 and high[2] > z0 + 1:
                spans = self.cut(spans, low[a] - self.c['RampMargin'], high[a] + self.c['RampMargin'])
        return [s for s in spans if s[1] - s[0] >= shortest]

    def foot(self, side, z0, z1):
        raised = True
        while raised:
            raised = False
            for start, end, bottom, top in self.against(side, z0, z1):
                if start <= side.start + 1 and end >= side.end - 1 and bottom <= z0 + 1 and top > z0 + 1:
                    z0, raised = top, True
        return z0

    def on_side(self, kind, side, along, z, sx, sz):
        yaw = (0 if side.out > 0 else 180) if side.along_x else (-90 if side.out > 0 else 90)
        x, y = (along, side.plane) if side.along_x else (side.plane, along)
        self.out.append(Place(kind, x, y, z, yaw, 0.0, sx, sz))

    def row(self, kind, side, span, length, z, sz):
        run = span[1] - span[0]
        count = max(1, half_up(run / length))
        if side.along_x and abs(span[0] + span[1]) < 2 and count % 2:
            count += 1
        for i in range(count):
            self.on_side(kind, side, span[0] + (i + 0.5) * run / count, z, run / count / length, sz)

    def pilaster(self, side, along, z0, z1, sx):
        height = self.c['ButtressHeight']
        courses = max(1, math.ceil((z1 - z0) / self.c['TallestCourse']))
        for i in range(courses):
            self.on_side('WallButtress', side, along, z0 + i * (z1 - z0) / courses, sx, (z1 - z0) / courses / height)

    def corner(self, low, high, sx, sy, z0, z1):
        yaw = (0 if sy > 0 else -90) if sx > 0 else (90 if sy > 0 else 180)
        self.out.append(Place('CornerCap', high[0] if sx > 0 else low[0], high[1] if sy > 0 else low[1], z0, yaw, 0.0, 1.0, (z1 - z0) / self.c['CapHeight']))

    @staticmethod
    def reaches(spans, at):
        return any(abs(a - at) < 1 or abs(b - at) < 1 for a, b in spans)

    def cover(self, low, high):
        sides, feet, shown = self.sides(low, high), [], []
        for side in sides:
            foot = self.foot(side, low[2], high[2])
            feet.append(foot)
            height = high[2] - foot
            if height < 60 or not side.along_x and abs(abs(side.plane) - 3930) <= 1:
                shown.append([])
                continue
            shown.append(self.showing(side, foot, high[2], 60))
            rows = 1 if height <= 260 else 2
            for span in shown[-1]:
                for r in range(rows):
                    self.row('CoverArmor', side, span, self.c['ArmorWidth'], foot + r * height / rows, height / rows / self.c['ArmorHeight'])
        for x in (0, 1):
            for y in (2, 3):
                if self.reaches(shown[x], sides[y].plane) and self.reaches(shown[y], sides[x].plane):
                    foot = max(feet[x], feet[y])
                    height = high[2] - foot
                    rows = 1 if height <= 260 else 2
                    for r in range(rows):
                        self.corner(low, high, sides[x].out, sides[y].out, foot + r * height / rows, foot + (r + 1) * height / rows)

    def pillar(self, low, high):
        top = min(high[2], self.c['CeilingZ'])
        for side in self.sides(low, high):
            width = side.end - side.start
            if len(self.showing(side, low[2], top, width - 1)) == 1:
                self.pilaster(side, (side.start + side.end) / 2, low[2], top, min(1.25, max(0.6, width * 0.42 / self.c['ButtressWidth'])))
        for sx in (1, -1):
            for sy in (1, -1):
                self.corner(low, high, sx, sy, low[2], low[2] + self.c['CapHeight'])
                self.corner(low, high, sx, sy, top - self.c['CapHeight'], top)

    def deck(self, low, high):
        sides, top, tall = self.sides(low, high), high[2], self.c['FasciaHeight']
        drop = min(tall, top - low[2] + 4)
        edges = [self.showing(side, top - min(drop, top - low[2]), top, 90) for side in sides]
        for x in (0, 1):
            for y in (2, 3):
                if self.reaches(edges[x], sides[y].plane):
                    at, depth = sides[x].plane, self.c['FasciaDepth']
                    edges[y] = [(a - depth, b) if abs(a - at) < 1 else (a, b + depth) if abs(b - at) < 1 else (a, b) for a, b in edges[y]]
        for side, spans in zip(sides, edges):
            for span in spans:
                self.row('PlatformFascia', side, span, self.c['FasciaLength'], top, drop / tall)
            under = top - tall
            foot = self.foot(side, low[2], under)
            if under - foot < 200:
                continue
            for a, b in self.showing(side, foot, under, 260):
                count = max(1, half_up((b - a) / 750))
                for i in range(count):
                    self.pilaster(side, a + (i + 0.5) * (b - a) / count, foot, under, 1.0)

    def pod(self, low, high):
        for side in self.sides(low, high)[:2]:
            for span in self.showing(side, low[2], high[2], 120):
                self.row('CoverArmor', side._replace(plane=side.plane + side.out * self.c['PodSkin']), span, self.c['ArmorWidth'],
                         low[2], (high[2] - low[2]) / self.c['ArmorHeight'])

    def ramp(self, start, end, width):
        run = [b - a for a, b in zip(start, end)]
        length = math.sqrt(sum(r * r for r in run))
        if length < 200:
            return
        flat = math.hypot(run[0], run[1])
        yaw, pitch = math.degrees(math.atan2(run[1], run[0])), math.degrees(math.atan2(run[2], flat))
        across = (-run[1] / flat, run[0] / flat)
        count = max(1, half_up(length / self.c['StringerLength']))
        for out in (1, -1):
            for i in range(count):
                x, y, z = (a + r * (i + 0.5) / count for a, r in zip(start, run))
                x, y = x + across[0] * out * width / 2, y + across[1] * out * width / 2
                probe = (x + across[0] * out * 8, y + across[1] * out * 8, z - 20)
                if not any(all(a < p < b for a, p, b in zip(low, probe, high)) for low, high in self.solids):
                    self.out.append(Place('RampStringer', x, y, z, yaw + (0 if out > 0 else 180), pitch if out > 0 else -pitch,
                                          length / count / self.c['StringerLength'], 1.0))


def plan(reworked=True, decluttered=True):
    solids, ramps = base.layout(reworked)
    # Every Keel ramp is a 40 cm slab, except B1's overwatch flights, which are filled down to the deck.
    thickness = [320.0 if reworked and abs(r[0][0]) == 4750 else 40.0 for r in ramps]
    return Plan(solids, ramps, thickness, trusses(decluttered)).out


def box_of(place, skin=0.0):
    """World box of a placed piece. skin leaves out that much of its back, which is meant to sink into the block."""
    limit = LIMITS[place.kind]
    c, s = math.cos(math.radians(place.yaw)), math.sin(math.radians(place.yaw))
    cp, sp = math.cos(math.radians(place.pitch)), math.sin(math.radians(place.pitch))
    points = []
    for px in (limit.low[0] * place.sx, limit.high[0] * place.sx):
        for py in (max(limit.low[1], skin), limit.high[1]):
            for pz in (limit.low[2] * place.sz, limit.high[2] * place.sz):
                fx, fz = px * cp - pz * sp, px * sp + pz * cp
                points.append((place.x + fx * c - py * s, place.y + fx * s + py * c, place.z + fz))
    return tuple(min(p[i] for p in points) for i in range(3)), tuple(max(p[i] for p in points) for i in range(3))


def report():
    """name -> (triangles, low, high, slots) from the build report."""
    out = {}
    for line in REPORT.read_text().splitlines():
        name, tris, rest, slots = re.match(PREFIX + r'(\w+): (\d+) tris, \d+ verts, (.*), slots (.+)$', line).groups()
        v = [float(n) for pair in re.findall(r'[XYZ] (%s)\.\.(%s)' % (base.NUMBER, base.NUMBER), rest) for n in pair]
        out[name] = (int(tris), v[0::2], v[1::2], slots.split(', '))
    return out


def check_files(problems):
    """The FBX files against the report, the limits and the C++. Returns name -> triangles."""
    listed, tris_of = report() if REPORT.exists() else {}, {}
    for name, limit in LIMITS.items():
        path = KIT / f'{PREFIX}{name}.fbx'
        if not path.exists() or not path.stat().st_size or name not in listed:
            problems.append(f'{name}: not built (run BuildKeelLoop5StructKit.ps1)')
            continue
        tris, low, high, slots = loop3.read_fbx(path)
        r_tris, r_low, r_high, r_slots = listed[name]
        if tris != r_tris or sorted(slots) != sorted(r_slots) or any(abs(a - b) > 0.2 for a, b in zip(low + high, r_low + r_high)):
            problems.append(f'{name}: the FBX ({tris} tris, {low}..{high}, {slots}) and the report differ')
        problems += shape_problems(name, [low, high], tris)
        if set(slots) - SLOTS or 'M_Ivory' not in slots:
            problems.append(f'{name}: slots {sorted(slots)}, the game binds {sorted(SLOTS)} and every piece needs the team slot')
        tris_of[name] = tris
        print(f'{name:15} {tris:4} tris  {high[0] - low[0]:3.0f} x {high[1] - low[1]:4.1f} x {high[2] - low[2]:5.1f} cm  {", ".join(s[2:] for s in slots)}')
    if sum(tris_of.values()) > KIT_TRIS:
        problems.append(f'{sum(tris_of.values())} triangles in the kit, over {KIT_TRIS}')
    print(f'kit: {sum(tris_of.values())} triangles (limit {KIT_TRIS})')
    code = CODE.read_text()
    names = re.findall(r'TEXT\("(\w+)"\)', code.split('Names[NumKinds]', 1)[1].split(';', 1)[0])
    on_disk = {p.stem[len(PREFIX):] for p in KIT.glob(PREFIX + '*.fbx')}
    if set(names) != on_disk or names != list(LIMITS):
        problems.append(f'the C++ loads {names}, but the FBX files are {sorted(on_disk)}')
    problems += [f'{CODE.name} no longer has {text}' for text in SETTINGS if text not in code]
    if 'LightComponent' in code:
        problems.append(CODE.name + ' adds a light')
    for path in re.findall(r'TEXT\("/Game/([^"%]+)\.\w+"\)', code):
        if not (ROOT / 'Content' / (path + '.uasset')).exists():
            problems.append(f'the C++ binds /Game/{path}, which is not in Content')
    for slot in SLOTS:
        if slot not in code:
            problems.append(f'the C++ no longer binds {slot}')
    arena = ARENA.read_text()
    if arena.count('ShieldbreakKeelLoop5StructKit::Spawn(*this);') != 1 or '#include "Game/ShieldbreakKeelLoop5StructKit.h"' not in arena:
        problems.append(ARENA.name + ' does not call the kit exactly once')
    if not IMPORT.exists() or IMPORT.read_text().count('=' + PREFIX + ' ') != 2:
        problems.append(f'{IMPORT.name} does not import and build Nanite for {PREFIX}*')
    return tris_of


def check_plan(reworked, decluttered, tris_of, problems):
    kind = ('B1-B5' if reworked else 'authored') + ('' if decluttered else ', loop 4 ceiling')
    places, (_, ramps) = plan(reworked, decluttered), base.layout(reworked)
    counts = Counter(p.kind for p in places)
    spots = [Counter((p.kind, round(abs(p.x)), round(p.y), round(p.z), round(p.sx, 2), round(p.sz, 2)) for p in places if (p.x > 0) == right) for right in (False, True)]
    if spots[0] != spots[1]:
        problems.append(f'{kind}: the two halves differ: {list((spots[0] - spots[1]) + (spots[1] - spots[0]))[:4]}')
    if any(abs(p.x) < 1 for p in places):
        problems.append(f'{kind}: a piece stands on the line between the halves')
    twice = [spot for spot, n in Counter((p.kind, round(p.x), round(p.y), round(p.z), round(p.yaw)) for p in places).items() if n > 1]
    problems += [f'{kind}: placed twice: {spot}' for spot in twice]
    # The pack kit's column and plinth dressing is not there when this kit is.
    overhead = [(what, box) for what, box in loop3.dressing({abs(x) for x in trusses(decluttered)}) if what in ('command canopy', 'torn rib', 'vent fan', 'truss corbel') or what.startswith('loop 2')]
    overhead += [('loop 3 ' + name, loop3.placed(v, place)) for name, piece in loop3.pieces().items() for place in piece.places for v in piece.volumes]
    for p in places:
        limit, low_high = LIMITS[p.kind], box_of(p, HULL_SKIN)
        spot = f'{kind}: {p.kind} at ({p.x:.0f}, {p.y:.0f}, {p.z:.0f})'
        if not (limit.stretch_x[0] - 1e-6 <= p.sx <= limit.stretch_x[1] + 1e-6 and limit.stretch_z[0] - 1e-6 <= p.sz <= limit.stretch_z[1] + 1e-6):
            problems.append(f'{spot}: stretched {p.sx:.2f} x {p.sz:.2f}')
        if any(low_high[0][i] < -h or low_high[1][i] > h for i, h in ((0, 5200), (1, 3600))):
            problems.append(f'{spot}: outside the hull')
        problems += [f'{spot}: in the door {a}..{b}' for a, b in base.doors() if loop3.meets(low_high, (a, b), 3.0)
                     and (reworked and abs(a[0]) < 4000 and abs(abs(a[1] + b[1]) / 2 - 1650) > 1 or not reworked and abs(abs(a[1] + b[1]) / 2 - 1500) > 1 or abs(b[1] - a[1]) < 100)]
        # The Semaphore's yard is bolted to the deck pillars, so its two end plates now sit on their pilasters.
        problems += [f'{spot}: meets the {what}' for what, box in overhead if loop3.meets(low_high, box)
                     and not (what == 'loop 2 Semaphore' and p.kind == 'WallButtress' and abs(p.x) == 2100)]
        # Nothing but the rim on a ramp's walking surface.
        for ramp in ramps if p.kind != 'RampStringer' else ():
            low, high = base.ramp_box(*ramp)
            x, y = (min(max((low_high[0][i] + low_high[1][i]) / 2, low[i] + 1), high[i] - 1) for i in (0, 1))
            top = base.ramp_top(ramp, x, y)
            if all(low_high[0][i] < high[i] - 12 and low_high[1][i] > low[i] + 12 for i in (0, 1)) and top is not None \
                    and low_high[0][2] < top + 200 and low_high[1][2] > top + 5:
                problems.append(f'{spot}: on the flight {ramp}')
    total = sum(tris_of.get(k, 0) * n for k, n in counts.items())
    print(f'{kind:24} ' + ', '.join(f'{counts[k]} {k}' for k in LIMITS) + f': {len(places)} instances, {total} triangles before Nanite')


def main():
    problems = []
    tris_of = check_files(problems)
    for reworked in (True, False):
        for decluttered in (True, False):
            check_plan(reworked, decluttered, tris_of, problems)
    print('RESULT ' + ('OK' if not problems else 'FAILED\n  ' + '\n  '.join(problems)))
    return 1 if problems else 0


if __name__ == '__main__':
    sys.exit(main())
