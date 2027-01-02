"""Checks Keel's loop 5 ceiling declutter without Unreal: python Tools/check_keel_loop5_declutter.py

Reads the truss bays and the rules in ShieldbreakKeelLoop5Declutter.cpp, the map data (both layouts) and the set pieces' tables.
Fails if:
  - the bays are uneven, lopsided, or not centred on the Keelstone;
  - a truss, or its corbel down the band wall, meets a landmark that stays, a deck pillar, a door cowl, cover or a ramp;
  - loop 4's truss row changed, so -SBNoKeelLoop5Declutter would no longer bring the old ceiling back;
  - a place that builds the ceiling no longer asks the rules, or the desktop verifier lost a Loop 5 switch or camera.
"""
import re
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import check_keel_artifacts as base  # noqa: E402
import check_keel_loop3_artifacts as loop3  # noqa: E402
import check_keel_loop5_struct_kit as kit  # noqa: E402

LOOP4 = [-3500, -1800, -1000, 1000, 1800, 3500]
NS = 'ShieldbreakKeelLoop5Declutter::'
HOOKS = {
    'Game/ShieldbreakArena.cpp': {'IsOn(MapId)': 4, 'TrussX(bDeclutter)': 1, 'KeepsTornRib(': 2, 'HidesLampPanel(': 1},
    'Game/ShieldbreakMapArt.cpp': {'IsOn(MapId)': 1},
    'Game/ShieldbreakKeelArtifacts.cpp': {'IsOn(': 1, 'KeepsArtifact(': 1},
    'Game/ShieldbreakKeelLoop3Artifacts.cpp': {'IsOn(': 1, 'KeepsLoop3Piece(': 1},
    'Game/ShieldbreakKeelLoop5StructKit.cpp': {'TrussX(': 1},
    'Test/ShieldbreakKeelArtifactSteps.cpp': {'IsOn(': 1, 'KeepsArtifact(': 1, 'KeepsLoop3Piece(': 1},
}


def truss_boxes(x):
    """The arch over the hall, and the corbel down each band wall (build_keel_depth.py vault_truss)."""
    yield 'truss', ((x - 42, -1700, 1190), (x + 42, 1700, 1500))
    for sy in (-1, 1):
        y = sorted((sy * 1969, sy * 1600))
        yield 'corbel', ((x - 42, y[0], 900), (x + 42, y[1], 1500))


def main():
    problems = []
    bays, old = (kit.trusses(on) for on in (True, False))
    if old != LOOP4:
        problems.append(f'the loop 4 trusses are at {old}, they were at {LOOP4}')
    if bays != sorted(-x for x in bays):
        problems.append(f'the bays {bays} are not the same on both halves')
    # The Keelstone hangs where the middle truss would.
    steps = {b - a for a, b in zip(sorted(bays + [0]), sorted(bays + [0])[1:])}
    if len(steps) != 1:
        problems.append(f'the bays {bays} and the Keelstone are not evenly spaced: {sorted(steps)}')
    stays = [(what, box) for what, box in loop3.dressing((), louvres=False) if what != 'vault plate']
    for name, piece in loop3.pieces().items():
        if name not in ('SoundingLine', 'Loom'):
            stays += [('loop 3 ' + name, loop3.placed(v, place)) for place in piece.places for v in piece.volumes]
    for reworked in (True, False):
        blocks, ramps = base.layout(reworked)
        solid = [(f'block {a}..{b}', (a, b)) for a, b in blocks if a[2] < 1499]
        solid += [(f'ramp {r}', base.ramp_box(*r)) for r in ramps]
        for x in bays:
            for part, box in truss_boxes(x):
                problems += [f'the {part} at x {x:.0f} meets the {what}' for what, other in stays + solid if loop3.meets(box, other)]
    source = kit.GAME.parent
    for name, calls in HOOKS.items():
        code = (source / name).read_text(encoding='utf-8')
        problems += [f'{name}: {code.count(NS + call)} x {call}, wanted {count}' for call, count in calls.items() if code.count(NS + call) != count]
    verify = (kit.ROOT / 'Tools/VerifyKeelLoop5.ps1').read_text()
    steps_code = (source / 'Test/ShieldbreakKeelArtifactSteps.cpp').read_text(encoding='utf-8')
    for flag in ('SBNoKeelLoop5StructKit', 'SBNoKeelLoop5Materials', 'SBNoKeelLoop5Declutter', 'SBNoKeelLoop5Brightness'):
        if f"'-{flag}'" not in verify or not any(f'TEXT("{flag}")' in p.read_text(encoding='utf-8') for p in kit.GAME.glob('*.cpp')):
            problems.append(f'-{flag} is missing from the verifier or the game')
    for view in ('l5_vincent_view', 'l5_ceiling_overview'):
        if f"'{view}'" not in verify or f'TEXT("{view}")' not in steps_code:
            problems.append(f'{view} is missing from the verifier or the cameras')
    print(f'trusses at {[int(x) for x in bays]}, every {int(min(steps))} cm with the Keelstone in the middle')
    print('RESULT ' + ('OK' if not problems else 'FAILED\n  ' + '\n  '.join(dict.fromkeys(problems))))
    return 1 if problems else 0


if __name__ == '__main__':
    sys.exit(main())
