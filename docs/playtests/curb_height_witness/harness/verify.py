"""Curb-height witness check for the 40 cm curb self-test (t_3f5978c8). Offline model, NOT an Unreal run.

usage: python3 -I -B verify.py <base ShieldbreakSelfTest.cpp> <candidate .cpp or -> <recorded logs dir> <out dir>

1. Cuts two blocks VERBATIM (text anchors) from each source: the step runner in AShieldbreakSelfTest::Tick and the whole
   "One crouch is one slide over a 40 cm curb" block from BuildFeelSteps (struct, Begin, Update, four checks, 8 s, 4).
2. Pastes them into harness_main.inc (UE stubs; the pawn's per-frame state comes from scenario files) and compiles
   each variant serially: nice -n 19 timeout 180 g++ -std=c++17 -O0. Variants: base, candidate, and mutants of the
   candidate that remove or weaken the new guards.
3. Builds scenarios from the six recorded b951fbe reports (t.MaxFPS 30/60/120, sb.SlideKeepsStepDown on/off): the
   recorded post-press INFO frames are replayed as-is; frames before the first INFO row (x > edge - 20 cm) are not in
   the report and are synthesised on the 40 cm top at the recorded edge speed (gap 40.09 cm, as recorded at the edge).
   Faults are modified copies of those traces.
4. Judges: replays must reproduce the recorded check lines exactly; must-fail scenarios must record a FAIL.

Exit 0 only when the candidate is GREEN, the base reproduces RED and every guard mutant is caught (or the candidate is
"-" and the base reproduces RED: exit 1 then means RED reproduced, as intended for the base-only run).
"""
import math, os, re, subprocess, sys
from pathlib import Path

HERE = Path(__file__).resolve().parent

def load(p):
    return Path(p).read_text(encoding='utf-8-sig').replace('\r\n', '\n')

def runner(text):
    tick = text.find('void AShieldbreakSelfTest::Tick(float DeltaSeconds)')
    i = text.find('\tif (StepIndex >= 0 && Steps.IsValidIndex(StepIndex))', tick)
    j = text.find('\n}\n\nvoid AShieldbreakSelfTest::Finish()', i)
    assert tick >= 0 and i > tick and j > i, 'runner anchors'
    return text[i:j]

def curb_step(text):
    s = text.find('\t{\n\t\tstruct FCurbSlide\n')
    name = text.find('TEXT("One crouch is one slide over a 40 cm curb")', s)
    e = text.find('}, 8.f, 4 });\n\t}\n', name)
    assert s >= 0 and name > s and e > name, 'curb step anchors'
    assert text.count('struct FCurbSlide\n') == 1
    return text[s:e + len('}, 8.f, 4 });\n\t}\n')]

MUTANTS = [
    ('m1_no_witness_check', 'if (S->TopFrames <= 0)', 'if (false)'),
    ('m2_no_null_guard', 'if (!S->bCurb) {', 'if (false) {'),
    ('m3_no_height_band', 'FMath::Abs(Gap - 40.f) <= 3.f && ', ''),
    ('m4_counts_falling_frames', ' && !Move->IsFalling())\n', ')\n'),
    ('m5_counts_after_clearing', 'S->ClearAt < 0.f && X > RunwayStart.X + 300.f + Radius && X < Edge && ', 'X > RunwayStart.X + 300.f + Radius && '),
]

# ---------------------------------------------------------------- recorded reports -> scenarios
ROW = re.compile(r'INFO  curb slide: frame (\d+), dt ([\d.]+) ms, x ([-\d.]+) past the edge, gap ([-\d.]+) cm, ([\d.]+) uu/s, sliding (\d), falling (\d)')
SUM = re.compile(r'curb slide summary: [\d.]+ FPS over (\d+) frames, reach ([\d.]+) cm, entry after (-?\d+) frames, scrape after (-?\d+), (\d+) starts, (\d+) scrapes')
EDGE = re.compile(r'\(at the edge ([\d.]+)\)')

def parse_log(path):
    s = load(path)
    rows = [(int(k), float(x), float(g), float(v), int(sl), int(fa)) for k, _, x, g, v, sl, fa in ROW.findall(s)]
    m = SUM.search(s)
    n, reach, entry, scrape, starts, scrapes = int(m[1]), float(m[2]), int(m[3]), int(m[4]), int(m[5]), int(m[6])
    assert starts == 1 and scrapes == 1, path
    vedge = float(EDGE.search(s)[1])
    ks = [r[0] for r in rows]
    assert ks == list(range(ks[0], n + 1)), ('INFO rows must run contiguously to the last frame', path)
    lines = s.splitlines()
    i = next(i for i, l in enumerate(lines) if l.startswith('-- One crouch'))
    j = next(i for i, l in enumerate(lines) if l.startswith('PASS  The camera'))
    step_lines = [l for l in lines[i + 1:j] if not l.startswith('INFO  curb slide:')]
    return dict(rows=rows, n=n, reach=reach, entry=entry, scrape=scrape, vedge=vedge, step_lines=step_lines)

def frames_from(log, cap):
    dt = 1.0 / cap
    k0, x0 = log['rows'][0][0], log['rows'][0][1]
    out = []
    for k in range(1, k0):  # synthesised: on the top, at the recorded edge speed
        out.append(dict(x=x0 - (k0 - k) * log['vedge'] * dt, gap=40.09, v=log['vedge'], sl=int(k >= log['entry']), fa=0))
    for k, x, g, v, sl, fa in log['rows']:
        out.append(dict(x=x, gap=g, v=v, sl=sl, fa=fa))
    for k, f in enumerate(out, 1):
        f['dt'] = dt
        f['en'] = int(k >= log['entry'])
        f['sc'] = int(k >= log['scrape'])
    return out

def emit(name, frames, reach, **flags):
    t = ['scenario ' + name, 'reach %.2f' % reach]
    for key, val in flags.items():
        t.append('%s %s' % (key, val))
    for f in frames:
        gap = 'nan' if isinstance(f['gap'], float) and math.isnan(f['gap']) else '%.4f' % f['gap']
        t.append('f %.10f %.4f %s %.4f %d %d %d %d' % (f['dt'], f['x'], gap, f['v'], f['sl'], f['fa'], f['en'], f['sc']))
    return '\n'.join(t) + '\n'

CLEAR = 42.0  # edge-relative: capsule radius 40 + 2
T0S = (10.0, 1.0, 3.7, 25.3, 100.9, 517.2)  # world-clock origins, seconds

def build_scenarios(logs_dir):
    sc, kinds, logs = [], {}, {}
    def add(name, kind, frames, reach, **flags):
        # every scenario runs at each world-clock origin (float rounding of Now() - ClearAt >= 0.1f)
        for i, t0 in enumerate(T0S):
            sc.append(emit('%s@t%d' % (name, i), frames, reach, t0=t0, **flags))
        kinds[name] = kind
    for cap in (30, 60, 120):
        for arm in ('on', 'off'):
            lg = parse_log(Path(logs_dir) / f'b951fbe-curb40-fps{cap}-{arm}.txt')
            logs[(cap, arm)] = lg
            add(f'replay_fps{cap}_{arm}', 'replay_' + arm, frames_from(lg, cap), lg['reach'])
        lg = logs[(cap, 'on')]; base = frames_from(lg, cap); r = lg['reach']
        cp = lambda: [dict(f) for f in base]
        # valid: no sample at all in the 20 cm before the edge (low FPS must not need one)
        fr = [f for f in cp() if not (-20.0 <= f['x'] < 0.0)]
        add(f'valid_no_edge_window_sample_fps{cap}', 'valid', fr, r)
        # valid: top at the band's inner limits
        for h in (37.5, 42.5):
            fr = cp()
            for f in fr:
                if f['x'] < 0 and f['gap'] > 30: f['gap'] = h
            add(f'valid_top_{h}cm_fps{cap}', 'valid', fr, r, approachgap=h)
        # faults
        fr = cp()
        for f in fr: f['gap'] = 0.14
        add(f'flat_no_top_contact_fps{cap}', 'mustfail', fr, r, approachgap=0.14)
        add(f'null_spawn_recorded_path_fps{cap}', 'mustfail', cp(), r, nullblock=1)
        add(f'null_spawn_flat_fps{cap}', 'mustfail', fr, r, nullblock=1, approachgap=0.14)
        for h in (20.09, 30.09, 36.5, 43.6, 60.09):
            fr = cp()
            for f in fr:
                if f['x'] < 0 and f['gap'] > 30: f['gap'] = h
                elif f['x'] < CLEAR and f['gap'] > 3: f['gap'] = f['gap'] * h / 40.09
            add(f'wrong_height_{h}cm_fps{cap}', 'mustfail', fr, r, approachgap=h)
        fr = cp()
        for f in fr:
            if f['x'] < 0 and f['gap'] > 30: f['gap'] = float('nan')
        add(f'invalid_nan_top_samples_fps{cap}', 'mustfail', fr, r, approachgap=40.09)
        fr = cp()
        for f in fr:
            if f['x'] < 0 and f['gap'] > 30: f['fa'] = 1
        add(f'invalid_falling_top_samples_fps{cap}', 'mustfail', fr, r)
        fr = cp(); first = True
        for f in fr:
            if f['x'] < CLEAR: f['gap'] = 0.14
            elif first: f['gap'] = 40.09; first = False
        add(f'elevated_only_after_clearing_fps{cap}', 'mustfail', fr, r, approachgap=0.14)
        fr = [dict(f) for f in base if f['x'] < -20.0]  # stops on the top: the 2.5 s fallback ends the step
        fr[-1]['v'] = 0.0
        add(f'early_end_on_top_fps{cap}', 'mustfail', fr, r)
        fr = cp()
        for f in fr: f['sl'] = f['en'] = f['sc'] = 0
        add(f'unpressed_no_slide_fps{cap}', 'mustfail', fr, r)
        add(f'null_pawn_fps{cap}', 'mustfail', cp(), r, nullpawn=1)
        add(f'timeout_hitch_fps{cap}', 'mustfail', cp(), r, stallhitch=1)
    return ''.join(sc), kinds, logs

# ---------------------------------------------------------------- compile, run, judge
def parse_out(text):
    res, cur = {}, None
    for line in text.splitlines():
        m = re.match(r'== (\S+) presses=(\d+) blocks=(\d+) replayed=(\d+) of (\d+) finished=(\d) passed=(\d+) failed=(\d+)', line)
        if m:
            cur = m[1]; res[cur] = dict(presses=int(m[2]), replayed=int(m[4]), total=int(m[5]), finished=int(m[6]),
                                        passed=int(m[7]), failed=int(m[8]), lines=[])
        elif cur and line.startswith('   '):
            res[cur]['lines'].append(line[3:])
    return res

OFF_FAILS = ['FAIL  One crouch over a 40 cm curb is one slide: one start, one scrape, never airborne',
             'FAIL  ...down on the lower floor within a frame of clearing the edge, still sliding, keeping its speed']

def judge(res, kinds, logs):
    """Replays: at EVERY world-clock origin the verdict set (PASS/FAIL per check name) must equal the expected one,
    and at >= 1 origin the step's lines must equal the recorded report byte for byte. Valid/must-fail: every origin."""
    verdict = {}
    for name, kind in kinds.items():
        runs = [res.get('%s@t%d' % (name, i)) for i in range(len(T0S))]
        if any(r is None for r in runs): verdict[name] = 'missing output'; continue
        if not all(r['finished'] for r in runs): verdict[name] = 'never finished at some origin'; continue
        fails = [[l for l in r['lines'] if l.startswith('FAIL')] for r in runs]
        if kind.startswith('replay'):
            cap, arm = int(re.search(r'fps(\d+)', name)[1]), kind.split('_')[1]
            rec = logs[(cap, arm)]['step_lines']
            want = [] if arm == 'on' else OFF_FAILS
            sets = [[l.split('  -- ')[0] for l in r['lines'] if l.startswith(('PASS', 'FAIL'))] for r in runs]
            rec_set = [l.split('  -- ')[0] for l in rec if l.startswith(('PASS', 'FAIL'))]
            exact = 0
            for r in runs:
                # the harness echoes the step header and per-frame INFO rows; the recorded step_lines exclude both
                got = [l for l in r['lines'] if not l.startswith('-- ') and not l.startswith('INFO  curb slide:')]
                exact += got == rec and r['replayed'] in (r['total'], r['total'] + 1)
            if any(s != rec_set for s in sets): verdict[name] = 'PASS/FAIL set differs from the report at some origin: %s' % sets; continue
            if not exact: verdict[name] = 'no world-clock origin reproduces the recorded report exactly'; continue
            verdict[name] = 'ok' if all([f.split('  -- ')[0] for f in fs] == want for fs in fails) else 'unexpected FAIL set %s' % fails
        elif kind == 'valid':
            verdict[name] = 'ok' if all(not fs and r['passed'] == 4 for fs, r in zip(fails, runs)) else 'valid run failed: %s' % fails
        else:
            verdict[name] = 'ok' if all(fails) else 'PASSED although it must fail'
    return verdict

def main():
    base_src, cand_src, logs_dir, out = sys.argv[1], sys.argv[2], sys.argv[3], Path(sys.argv[4])
    out.mkdir(parents=True, exist_ok=False)
    main_inc = load(HERE / 'harness_main.inc')
    variants = [('base', load(base_src))]
    if cand_src != '-':
        cand = load(cand_src)
        variants.append(('cand', cand))
        for name, old, new in MUTANTS:
            assert cand.count(old) == 1, ('mutant anchor', name, cand.count(old))
            variants.append((name, cand.replace(old, new)))
    scen, kinds, logs = build_scenarios(logs_dir)
    (out / 'scenarios.txt').write_text(scen, encoding='utf-8')
    verdicts, parsed = {}, {}
    for name, text in variants:
        src = main_inc.replace('/*@RUNNER@*/', runner(text)).replace('/*@CURB_STEP@*/', curb_step(text))
        (out / f'{name}.cpp').write_text(src, encoding='utf-8')
        cmd = ['nice', '-n', '19', 'timeout', '180', 'g++', '-std=c++17', '-O0', '-Wall', '-Wextra', '-o', str(out / f'{name}.bin'), str(out / f'{name}.cpp')]
        b = subprocess.run(cmd, capture_output=True, text=True)
        (out / f'{name}.build.log').write_text(' '.join(cmd) + '\nexit %d\n' % b.returncode + b.stdout + b.stderr, encoding='utf-8')
        print('build', name, 'exit', b.returncode, flush=True)
        if b.returncode: sys.exit('build failed: ' + name)
        t = subprocess.run(['nice', '-n', '19', 'timeout', '60', str(out / f'{name}.bin'), str(out / 'scenarios.txt')], capture_output=True, text=True)
        (out / f'{name}.out.txt').write_text(t.stdout + t.stderr, encoding='utf-8')
        if t.returncode: sys.exit('run failed: %s exit %d' % (name, t.returncode))
        parsed[name] = parse_out(t.stdout)
        verdicts[name] = judge(parsed[name], kinds, logs)
    rep = []
    bad = 0
    for name, _ in variants:
        v = verdicts[name]
        wrong = {k: x for k, x in v.items() if x != 'ok'}
        rep.append('%-26s %3d scenarios, %3d not as a correct fixture should: %s' % (name, len(v), len(wrong), 'GREEN' if not wrong else 'RED'))
        for k, x in sorted(wrong.items()):
            rep.append('    %-44s %s' % (k, x))
    base_wrong = [k for k, x in verdicts['base'].items() if x != 'ok']
    base_red = bool(base_wrong) and all(kinds[k] == 'mustfail' and verdicts['base'][k] == 'PASSED although it must fail' for k in base_wrong)
    rep.append('base RED reproduced (only must-fail scenarios pass, replays match): %s' % base_red)
    if cand_src != '-':
        cand_green = all(x == 'ok' for x in verdicts['cand'].values())
        rep.append('candidate GREEN: %s' % cand_green)
        for name, _, _ in MUTANTS:
            caught = any(x != 'ok' for x in verdicts[name].values())
            if not caught and name == 'm4_counts_falling_frames':
                # Expected equivalent at the step outcome: any falling frame already FAILs the unchanged
                # "never airborne" check (FallFrames == 0), so the witness's !IsFalling() is defence in depth.
                # Prove it: every falling-top scenario at every origin still records that FAIL under the mutant.
                fl = [r for k, r in parsed[name].items() if k.startswith('invalid_falling_top_samples_')]
                equiv = len(fl) == 3 * len(T0S) and all(any(l.startswith(OFF_FAILS[0]) for l in r['lines']) for r in fl)
                rep.append('mutant %-26s %s' % (name, 'EQUIVALENT (falling samples still FAIL never-airborne in %d runs)' % len(fl) if equiv else 'SURVIVED'))
                if not equiv: bad += 1
                continue
            rep.append('mutant %-26s %s' % (name, 'CAUGHT' if caught else 'SURVIVED'))
            if not caught: bad += 1
        bad += (not base_red) + (not cand_green)
    else:
        rep.append('base-only run: exit 1 = RED reproduced, exit 3 = not reproduced')
    (out / 'report.txt').write_text('\n'.join(rep) + '\n', encoding='utf-8')
    print('\n'.join(rep))
    if cand_src == '-':
        sys.exit(1 if base_red else 3)
    sys.exit(1 if bad else 0)

if __name__ == '__main__':
    main()
