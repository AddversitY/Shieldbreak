"""WSL only. Source cuts are verbatim; the world is deliberately modeled, not Unreal."""
import collections
import math
from pathlib import Path
import re
import runpy
import shlex
import subprocess
import sys

source, harness, out = map(Path, sys.argv[1:])
engine = runpy.run_path(str(harness / 'verify.py'))
out.mkdir()
main = (harness / 'harness_main.inc').read_text()
# Extend the world stub, not either Git source cut. The candidate can read Y if it chooses.
# A compact independent rectangle oracle labels the support in the simulated world.
for old, new in [
    ('double X = 0, Z = 0;', 'double X = 0, Y = 0, Z = 0;'),
    ('GPawn.X, 0, GPawn.Z', 'GPawn.X, GPawn.Y, GPawn.Z'),
    ('double T0 = 10.0;', 'double T0 = 10.0, Y = 0.0;'),
    ('FFrame Fr;', 'if (std::sscanf(Buf, "y %lf", &DV) == 1) { Sc.Y = DV; continue; }\n\tFFrame Fr;'),
    ('GPawn = FPawnState();', 'GPawn = FPawnState();\n\tGPawn.Y = Sc.Y;\n\tint32 CurbContacts = 0, OtherTopContacts = 0;'),
    # Put the modeled over-budget hitch before phase 0 advances, to exercise zero actual calls.
    ('H.Now() - H.StepStartTime > 0.5f', 'H.Now() - H.StepStartTime > (Sc.StallHitch ? 0.3f : 0.5f)'),
    ('GPawn.Speed = Fr.Speed;', '''// Model floors: the curb occupies X=[300,1000], abs(Y)<=200; a matching-height shelf is centered at Y=300.
            if (GPawn.X > 300 && GPawn.X < 1000 && std::abs(Fr.Gap - 40.0f) <= 3 && !Fr.Falling)
            {
                if (!Sc.NullBlock && std::abs(GPawn.Y) <= 200) ++CurbContacts;
                if (std::abs(GPawn.Y - 300) <= 40) ++OtherTopContacts;
            }
            GPawn.Speed = Fr.Speed;'''),
    ('for (FString& L : H.Lines.V)', 'std::printf("   MODEL curb_contacts=%d other_top_contacts=%d\\n", CurbContacts, OtherTopContacts);\n\tfor (FString& L : H.Lines.V)'),
]:
    assert main.count(old) == 1, old
    main = main.replace(old, new)
text = engine['load'](source)
runner = engine['runner'](text)
curb = engine['curb_step'](text)

expect = {}
scenarios = []
for hz in (30, 60, 120):
    dt = 1 / hz
    speed = 1500
    clean = []
    for k in range(1, hz):
        x = -639 + k * speed * dt
        # Intentionally do not need a height sample in the last 20 cm before edge.
        gap = 40.14 if x < -20 else 0.14
        clean.append(dict(dt=dt, x=x, gap=gap, v=speed, sl=1, fa=0, en=1, sc=1))
    def add(kind, rows=clean, *, y=0, outcome='fail', **flags):
        name = f'{kind}_{hz}'
        scenarios.append(engine['emit'](name, rows, 47.4, y=y, **flags))
        expect[name] = outcome
    def height(h):
        return [dict(f, gap=h) if f['x'] < -20 else f.copy() for f in clean]
    add('valid', outcome='pass')
    add('flat_curb_and_floor', height(.14), approachgap=.14)
    add('no_curb', nullblock=1)
    add('wrong_height_36', height(36.0), approachgap=36.0)
    add('wrong_height_44', height(44.0), approachgap=44.0)
    add('invalid_gap_nan', height(math.nan))
    add('missing_top_samples', [dict(f, gap=.14) for f in clean if f['x'] >= 0])
    add('fallback_ends_before_edge', [f for f in clean if f['x'] < -200])
    add('press_no_slide', [dict(f, sl=0, en=0, sc=0) for f in clean])
    add('no_press_timeout', stallhitch=1)
    add('parallel_shelf_never_contacts_spawned_curb', y=300, outcome='must_reject_other_support')

sc = out / 'scenarios.txt'
sc.write_text(''.join(scenarios))
all_ok = True
for label, step in [('candidate', curb), ('mutant', curb.replace('if (S->TopFrames <= 0)', 'if (false)'))]:
    assert step != curb or label == 'candidate'
    cpp = out / f'{label}.cpp'
    exe = out / f'{label}.bin'
    cpp.write_text(main.replace('/*@RUNNER@*/', runner).replace('/*@CURB_STEP@*/', step))
    build = ['timeout', '10s', 'nice', '-n', '19', 'g++', '-std=c++17', '-O0', '-Wall', '-Wextra', str(cpp), '-o', str(exe)]
    run = ['timeout', '3s', 'nice', '-n', '19', str(exe), str(sc)]
    raw = ''
    for cmd, suffix in [(build, 'build'), (run, 'run')]:
        result = subprocess.run(cmd, capture_output=True, text=True)
        (out / f'{label}.{suffix}.txt').write_text(shlex.join(cmd) + f'\nexit={result.returncode}\n' + result.stdout + result.stderr)
        print(shlex.join(cmd), f'exit={result.returncode}', flush=True)
        result.check_returncode()
        raw = result.stdout
    parsed = engine['parse_out'](raw)
    assert parsed.keys() == expect.keys()
    counts = collections.Counter()
    for name, r in parsed.items():
        assert r['finished'] and r['presses'] == (0 if name.startswith(('no_press_', 'no_curb_')) else 1), (name, r)
        contact, other = map(int, re.fullmatch(r'MODEL curb_contacts=(\d+) other_top_contacts=(\d+)', r['lines'][0]).groups())
        expected = expect[name]
        if name.startswith('valid_'):
            assert contact > 0 and other == 0
        if expected == 'must_reject_other_support':
            assert contact == 0 and other > 0
        passed = r['passed'] == 4 and r['failed'] == 0
        if expected == 'pass':
            ok = passed
        elif label == 'mutant' and name.startswith('flat_'):
            ok = passed  # Without the guard, an explicit negative becomes a false green.
        else:
            ok = r['failed'] > 0
        counts['as expected' if ok else 'unexpected'] += 1
        first_fail = next((l for l in r['lines'] if l.startswith('FAIL ')), '-')
        print(f'{label} {name}: passed={r["passed"]} failed={r["failed"]} modeled curb={contact} other={other} {"OK" if ok else "UNEXPECTED"} {first_fail}')
        if label == 'candidate':
            all_ok &= ok
        if label == 'mutant' and name.startswith('flat_'):
            all_ok &= ok
    print(label, dict(counts))
sys.exit(0 if all_ok else 1)
