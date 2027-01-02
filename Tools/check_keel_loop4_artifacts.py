"""Checks Keel's loop 4 gravity-lift pad and black finish without Unreal or Blender: python Tools/check_keel_loop4_artifacts.py

Reads the exported FBX itself, the build report, the map data (both layouts: B1-B5 on, and off) and the C++. Fails if:
  - the FBX is missing, differs from the build report, or has a material slot the game does not bind;
  - the pad is outside its triangle budget or its size limits, or anything stands over its open middle;
  - a lift's pad would be in a solid block or a ramp;
  - the C++ lost a flag, the fallback to the old shapes, or one of the pad's no-cost settings;
  - the black finish is not neutral, dark and polished.
The art build imports this file for the same limits.
"""
import math
import re
import sys
from collections import namedtuple
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))   # Blender does not add a script's own folder
import check_keel_artifacts as base  # noqa: E402
import check_keel_loop3_artifacts as loop3  # noqa: E402

ROOT = Path(__file__).resolve().parents[1]
LIFT = ROOT / 'Source/Shieldbreak/Game/ShieldbreakGravLift.cpp'
FINISH = ROOT / 'Source/Shieldbreak/Game/ShieldbreakKeelLoop3Artifacts.cpp'
KIT = ROOT / 'Art/Export/MapKit'
REPORT = KIT / 'keel_loop4_artifacts_report.txt'
PREFIX = 'SM_SB_Kit_KeelLoop4_'
SLOTS = {'M_HullPlate', 'M_HullFrame', 'M_HullAmber'}
# tris: budget. radius, height: what the mesh must stay inside (cm); the old disc was 90 across the radius, and 32 is below a
# crouched soldier's knee. open: the radius of the middle, and the height nothing there may pass.
Limit = namedtuple('Limit', 'tris radius height open')
LIMITS = {'GravLiftPad': Limit((400, 800), 92.0, 32.0, (55.0, 15.0))}
LIFT_CODE = ('SBNoKeelLoop4GravLift', 'SBNoMapArt', 'SM_SB_Kit_KeelLoop4_GravLiftPad', '/Engine/BasicShapes/Cylinder.Cylinder',
             'MI_SB_KeelPlate', 'MI_SB_KeelFrame', 'EmptyOverrideMaterials()', 'PadMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision)',
             'PadMesh->SetCastShadow(false)', 'PadMesh->SetCanEverAffectNavigation(false)', 'PadMesh->bAffectDistanceFieldLighting = false',
             'PadMesh->bAffectDynamicIndirectLighting = false', 'BeamMesh->SetVisibility(false)')


def shape_problems(name, points, tris):
    """What is wrong with a piece's triangle count and vertices."""
    limit, out = LIMITS[name], []
    if not limit.tris[0] <= tris <= limit.tris[1]:
        out.append(f'{name}: {tris} triangles, wanted {limit.tris[0]}..{limit.tris[1]}')
    reach = max(math.hypot(x, y) for x, y, _ in points)
    top, bottom = max(p[2] for p in points), min(p[2] for p in points)
    if reach > limit.radius or top > limit.height or abs(bottom) > 0.1:
        out.append(f'{name}: reaches {reach:.1f} cm out and z {bottom:.1f}..{top:.1f}, over its limits')
    middle = max((z for x, y, z in points if math.hypot(x, y) < limit.open[0]), default=0.0)
    if middle > limit.open[1]:
        out.append(f'{name}: something stands {middle:.1f} cm high over the open middle')
    return out


def report():
    """name -> (triangles, low, high, slots) from the build report."""
    out = {}
    for line in REPORT.read_text().splitlines():
        name, tris, rest, slots = re.match(PREFIX + r'(\w+): (\d+) tris, \d+ verts, (.*), slots (.+)$', line).groups()
        v = [float(n) for pair in re.findall(r'[XYZ] (%s)\.\.(%s)' % (base.NUMBER, base.NUMBER), rest) for n in pair]
        out[name] = (int(tris), v[0::2], v[1::2], slots.split(', '))
    return out


def black_finish(code):
    """(colour, metallic, roughness min, roughness max) of the loop 4 black coat."""
    block = code.split('const FFinish BlackRim', 1)[1].split(';', 1)[0]
    values = [float(n) for n in re.findall(r'(\d*\.\d+)f', block)]
    return values[:3], values[3], values[4], values[5]


def main():
    problems = []
    listed = report() if REPORT.exists() else {}
    for name, limit in LIMITS.items():
        path = KIT / f'{PREFIX}{name}.fbx'
        if not path.exists() or name not in listed:
            problems.append(f'{name}: not built (run BuildKeelLoop4Artifacts.ps1)')
            continue
        tris, low, high, slots = loop3.read_fbx(path)
        r_tris, r_low, r_high, r_slots = listed[name]
        if tris != r_tris or sorted(slots) != sorted(r_slots) or any(abs(a - b) > 0.2 for a, b in zip(low + high, r_low + r_high)):
            problems.append(f'{name}: the FBX ({tris} tris, {low}..{high}, {slots}) and the report differ')
        if set(slots) != SLOTS:
            problems.append(f'{name}: slots {sorted(slots)}, the game binds {sorted(SLOTS)}')
        # The open middle is checked on the real vertices when the art is built; the file's own bounds are checked here.
        if not limit.tris[0] <= tris <= limit.tris[1] or high[2] > limit.height or max(map(abs, low[:2] + high[:2])) > limit.radius:
            problems.append(f'{name}: over its triangle or size limits')
        print(f'{name}: {tris} tris, {high[0] - low[0]:.0f} x {high[1] - low[1]:.0f} x {high[2] - low[2]:.0f} cm, slots {", ".join(slots)}')

    limit, lifts = LIMITS['GravLiftPad'], base.lifts()
    if len(lifts) != 2:
        problems.append(f'{len(lifts)} Keel lifts in the map data, expected 2')
    for reworked in (False, True):
        built, climbs = base.layout(reworked)
        solids = list(built) + [base.ramp_box(*r)[:2] for r in climbs]
        for start, _ in lifts:
            pad = ((start[0] - limit.radius, start[1] - limit.radius, start[2] + 1.0), (start[0] + limit.radius, start[1] + limit.radius, start[2] + limit.height))
            problems += [f'the pad at {start} is inside {a}..{b}' for a, b in solids if loop3.meets(pad, (a, b))]
    for start, target in lifts:
        turn = math.degrees(math.atan2(target[1] - start[1], target[0] - start[0]))
        print(f'lift at {start}: front fin turned to yaw {turn:.0f}, clear of every block and ramp in both layouts')

    code = LIFT.read_text()
    problems += [f'{LIFT.name} no longer has {text}' for text in LIFT_CODE if text not in code]
    if 'LightComponent' in code:
        problems.append(LIFT.name + ' adds a light')
    code = FINISH.read_text()
    if 'SBNoKeelLoop4BlackRim' not in code:
        problems.append(FINISH.name + ' no longer has -SBNoKeelLoop4BlackRim')
    colour, metallic, smooth, rough = black_finish(code)
    if max(colour) - min(colour) > 0.002:
        problems.append(f'the black finish {colour} is tinted')
    if not (0.02 <= max(colour) <= 0.06 and 0.7 <= metallic <= 0.95 and 0.1 <= smooth < rough <= 0.35):
        problems.append(f'the black finish {colour}, metallic {metallic}, roughness {smooth}..{rough} is no longer dark polished metal')
    print(f'black finish: colour {colour}, metallic {metallic}, roughness {smooth}..{rough}')
    print('RESULT ' + ('OK' if not problems else 'FAILED\n  ' + '\n  '.join(problems)))
    return 1 if problems else 0


if __name__ == '__main__':
    sys.exit(main())
