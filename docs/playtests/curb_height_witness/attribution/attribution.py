"""Curb SUPPORT attribution check for the 40 cm curb self-test (t_f7e010f9). Offline MODEL, NOT an Unreal run.

usage: python3 -I -B attribution.py <out dir> <label>=<ShieldbreakSelfTest.cpp> [<label>=<file> ...] [--cand LABEL]

Reuses ../harness/verify.py unchanged: the runner and the whole "One crouch is one slide over a 40 cm curb" block are
cut VERBATIM from each source; its 60 scenarios (six recorded b951fbe reports at 30/60/120 Hz on/off, valid and must-fail
copies, six world-clock origins each) still run with their old expectations. The stub world of ../harness/harness_main.inc
is extended by exact text replacement (never the source cuts) with:
  * a pawn Y, a TWeakObjectPtr stub and per-actor liveness;
  * FHitResult / FFindFloorResult and UShieldbreakMovementComponent::FindFloor / CurrentFloor;
  * a rectangle floor oracle: active boxes whose footprint touches the capsule circle (radius 40) and whose top is at or
    below the capsule bottom within MaxStepHeight 45 + 2.4; the highest wins, the ground (actor "Ground", Z 0) is always
    there. A walking CMC keeps CurrentFloor equal to a fresh query; the 'stale' world freezes it on the curb's pre-press
    hit instead.
Support worlds added on top of each 'on' report (frames, positions, speeds, slide/scrape counts unchanged; only who
supports the pawn changes), every rate and origin; all must FAIL (alternate support / no valid curb hit):
  shelf        separate 40 cm shelf, pawn at Y=300 (QA t_3f7b8ec3): curb never touched
  swap         same-lane substitute actor, identical box; the spawned curb has no collision (Lead t_dc63ec5f)
  stale        swap world, but CurrentFloor still holds the curb hit from before the press
  preonly      curb supports the approach before the press; swap world after it
  nocollide    spawned curb has no collision: only the ground is hit (no curb hit)
  unwalkable   the curb top hit is not walkable
  invalid      the fresh query on the curb is not a blocking hit (actor still filled in)
  nullactor    the curb hit carries no actor
  destroyed    the curb actor dies at the press; a substitute holds the pawn up
  destroyed_null  the curb dies at the press and the supporting hit has no actor (null == null must not count)
  lowcurb      the curb's top is at 20 cm while the pawn is reported 40 cm up (a walkable curb hit at the wrong height)
  hover        the pawn is reported 46.09 cm up over the real 40 cm curb (walkable curb hit 6 cm below: not standing on it)
Mutants of the candidate remove one part of the attribution each. The report lists per variant every scenario that does
not behave as a correct fixture should, plus a per-rate MODEL count of post-press, pre-clear fresh curb-top supports.
"""
import os, re, subprocess, sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE.parent / 'harness'))
import verify as V  # noqa: E402  (unchanged t_3f5978c8 harness: cuts, scenarios, judge)

ATTR_FAIL = 'FAIL  Curb slide test crossed the 40 cm curb top before clearing its edge'
WORLDS = ['shelf', 'swap', 'stale', 'preonly', 'nocollide', 'unwalkable', 'invalid', 'nullactor', 'destroyed',
          'destroyed_null', 'lowcurb', 'hover']
WORLD_ID = {w: i + 1 for i, w in enumerate(WORLDS)}  # 0 = the spawned curb supports (the default)

MUTANTS = [
    ('a1_no_actor_attribution', ' && Support.HitResult.GetActor() == CurbActor\n', '\n'),
    ('a2_cached_current_floor', 'Move->FindFloor(Loc, Support, false);', 'Support = Move->CurrentFloor;'),
    ('a3_no_walkable_blocking', 'CurbActor && Support.IsWalkableFloor() && ', 'CurbActor && '),
    ('a4_no_top_hit_height', '\n\t\t\t\t\t\t&& FMath::Abs(static_cast<float>(Support.HitResult.ImpactPoint.Z) - Floor - 40.f) <= 3.f)', ')'),
    ('a5_no_null_curb_check', 'if (CurbActor && Support.IsWalkableFloor()', 'if (Support.IsWalkableFloor()'),
] + [(n, o, r) for n, o, r in V.MUTANTS]

# ---------------------------------------------------------------- stub world extension (exact replacements)
WORLD_CPP = r'''
struct FHitResult
{
	bool bBlockingHit = false; FVector ImpactPoint, ImpactNormal; AActor* ActorPtr = nullptr;
	AActor* GetActor() const { return ActorPtr; }
};
struct FFindFloorResult
{
	bool bBlockingHit = false, bWalkableFloor = false, bLineTrace = false; float FloorDist = 0.f; FHitResult HitResult;
	bool IsWalkableFloor() const { return bBlockingHit && bWalkableFloor; }
};
// Floor oracle state for one scenario (set by RunScenario).
struct FBox2 { AActor* Actor = nullptr; double X0 = 0, X1 = 0, Y0 = 0, Y1 = 0, Top = 0; bool Walkable = true; bool On = true; };
static std::vector<FBox2> GBoxes;
static AActor* GCurbPtr = nullptr;   // the actor SpawnTestBlock returned (null when the spawn failed)
static int32 GWorld = 0, GCurbHitMode = 0; // 1 = not blocking, 2 = no actor
static int32 GFreshQueries = 0;
static double GApproach = 40.09; // the scenario's top height; the curb top is modelled 0.09 cm under it (recorded gap)
static void OracleFloor(const FVector& L, FFindFloorResult& Out)
{
	Out = FFindFloorResult();
	const double Bottom = L.Z - GHalf;
	const FBox2* Best = nullptr;
	for (const FBox2& B : GBoxes)
	{
		if (!B.On) { continue; }
		const double Cx = L.X < B.X0 ? B.X0 : (L.X > B.X1 ? B.X1 : L.X), Cy = L.Y < B.Y0 ? B.Y0 : (L.Y > B.Y1 ? B.Y1 : L.Y);
		if ((Cx - L.X) * (Cx - L.X) + (Cy - L.Y) * (Cy - L.Y) > GRadius * GRadius) { continue; }
		if (!(B.Top <= Bottom + 0.5 && Bottom - B.Top <= 45.0 + 2.4)) { continue; }
		if (!Best || B.Top > Best->Top) { Best = &B; }
	}
	if (!Best) { return; }
	Out.bBlockingHit = true; Out.bWalkableFloor = Best->Walkable; Out.FloorDist = static_cast<float>(Bottom - Best->Top);
	Out.HitResult.bBlockingHit = true; Out.HitResult.ActorPtr = Best->Actor;
	Out.HitResult.ImpactPoint = FVector(L.X < Best->X0 ? Best->X0 : (L.X > Best->X1 ? Best->X1 : L.X), L.Y < Best->Y0 ? Best->Y0 : (L.Y > Best->Y1 ? Best->Y1 : L.Y), Best->Top);
	Out.HitResult.ImpactNormal = FVector(0, 0, Best->Walkable ? 1.0 : 0.3);
	if (Best->Actor && Best->Actor == GCurbPtr)
	{
		if (GCurbHitMode == 1) { Out.bBlockingHit = Out.bWalkableFloor = false; Out.HitResult.bBlockingHit = false; }
		if (GCurbHitMode == 2) { Out.HitResult.ActorPtr = nullptr; }
	}
}
'''

REPL = [
    ('struct FPawnState { double X = 0, Z = 0;', 'struct FPawnState { double X = 0, Y = 0, Z = 0;'),
    ('FVector(GPawn.X, 0, GPawn.Z)', 'FVector(GPawn.X, GPawn.Y, GPawn.Z)'),
    ('struct AActor { std::string N = "Curb"; FString GetName() const { return FString(N.c_str()); } };',
     'struct AActor { std::string N = "Curb"; bool Alive = true; FString GetName() const { return FString(N.c_str()); } };\n'
     'template <typename T> struct TWeakObjectPtr\n{\n\tT* P = nullptr;\n\tTWeakObjectPtr() {}\n\tTWeakObjectPtr(T* In) : P(In) {}\n'
     '\tT* Get() const { return P && P->Alive ? P : nullptr; }\n\tbool IsValid() const { return Get() != nullptr; }\n};' + WORLD_CPP),
    ('\tfloat GetSlideFloorReach() const { return GReach; }\n',
     '\tfloat GetSlideFloorReach() const { return GReach; }\n\tFFindFloorResult CurrentFloor;\n'
     '\tvoid FindFloor(const FVector& CapsuleLocation, FFindFloorResult& OutFloorResult, bool, const FHitResult* = nullptr) const\n'
     '\t{ ++GFreshQueries; OracleFloor(CapsuleLocation, OutFloorResult); }\n'),
    ('UShieldbreakMovementComponent* GetShieldbreakMovement() { MoveObj.SlideEntryCount = GPawn.Entries; return &MoveObj; }',
     'UShieldbreakMovementComponent* GetShieldbreakMovement() { MoveObj.SlideEntryCount = GPawn.Entries; return &MoveObj; }'),
    ('\tAActor BlockObj;', '\tAActor BlockObj, OtherObj, GroundObj;'),
    ('AActor* SpawnTestBlock(const FVector&, const FVector&) { ++BlocksSpawned; return NullBlock ? nullptr : &BlockObj; }',
     'FVector BlockCenter, BlockSize;\n\tAActor* SpawnTestBlock(const FVector& C, const FVector& Sz) { BlockCenter = C; BlockSize = Sz; ++BlocksSpawned; return NullBlock ? nullptr : &BlockObj; }'),
    ('\tint32 NullBlock = 0, NullPawn = 0, StallHitch = 0;', '\tint32 NullBlock = 0, NullPawn = 0, StallHitch = 0, PreHitch = 0, World = 0; double Y = 0.0;'),
    # True zero-press timeout (as QA v2): the over-budget hitch lands while phase 0 still waits, so no press ever happens.
    ('H.Now() - H.StepStartTime > 0.5f', 'H.Now() - H.StepStartTime > (Sc.PreHitch ? 0.3f : 0.5f)'),
    ('\t\tif (std::sscanf(Buf, "stallhitch %d", &IV) == 1) { Sc.StallHitch = IV; continue; }',
     '\t\tif (std::sscanf(Buf, "stallhitch %d", &IV) == 1) { Sc.StallHitch = IV; continue; }\n'
     '\t\tif (std::sscanf(Buf, "prehitch %d", &IV) == 1) { Sc.StallHitch = Sc.PreHitch = IV; continue; }'),
    ('\t\tif (std::sscanf(Buf, "nullpawn %d", &IV) == 1) { Sc.NullPawn = IV; continue; }',
     '\t\tif (std::sscanf(Buf, "nullpawn %d", &IV) == 1) { Sc.NullPawn = IV; continue; }\n'
     '\t\tif (std::sscanf(Buf, "world %d", &IV) == 1) { Sc.World = IV; continue; }\n'
     '\t\tif (std::sscanf(Buf, "y %d", &IV) == 1) { Sc.Y = IV; continue; }'),
    ('\tGPawn = FPawnState();\n', '\tGPawn = FPawnState();\n\tGPawn.Y = Sc.Y;\n\tGWorld = Sc.World;\n\tGApproach = Sc.ApproachGap;\n'),
    # Boxes are laid out from what the step actually asked SpawnTestBlock for, after Begin ran (first tick).
    ('\t\t++GFrameCounter;\n\t\tH.Tick();\n',
     '\t\t++GFrameCounter;\n\t\tUpdateWorld(H, bPressed);\n\t\tH.Tick();\n\t\tif (H.BlocksSpawned && !Laid) { Laid = 1; LayOut(H); UpdateWorld(H, bPressed); }\n'
     '\t\tif (bPressed && H.ClearX < 0 && GPawn.X >= H.RunwayStart.X + 1000.0 + 42.0) { H.ClearX = GPawn.X; }\n'
     '\t\tif (bPressed && H.ClearX < 0 && H.PawnObj.Presses > 0 && GPawn.X > H.RunwayStart.X + 340.0 && GPawn.X < H.RunwayStart.X + 1000.0 && std::fabs(GPawn.Z - GHalf - 40.0) <= 3.0 && !GPawn.Falling)\n'
     '\t\t{ FFindFloorResult T; OracleFloor(H.A ? H.A->GetActorLocation() : FVector(), T);\n'
     '\t\t  if (T.IsWalkableFloor() && T.HitResult.ActorPtr && T.HitResult.ActorPtr == GCurbPtr && GCurbPtr->Alive && std::fabs(T.HitResult.ImpactPoint.Z - 40.0) <= 3.0) ++H.CurbTop; else ++H.OtherTop; }\n'),
    ('\tsize_t Next = 0; bool bPressed = false; int32 Hitched = 0;', '\tsize_t Next = 0; bool bPressed = false; int32 Hitched = 0, Laid = 0;\n\tGBoxes.clear(); GCurbPtr = nullptr; GCurbHitMode = 0; GFreshQueries = 0;'),
    ('\tint32 Passed = 0, Failed = 0, Phase = 0;', '\tint32 Passed = 0, Failed = 0, Phase = 0, CurbTop = 0, OtherTop = 0; double ClearX = -1.0;'),
    ('\tfor (FString& L : H.Lines.V) { std::printf("   %s\\n", *L); }',
     '\tstd::printf("   MODEL curb_top=%d other_top=%d fresh_queries=%d\\n", H.CurbTop, H.OtherTop, GFreshQueries);\n\tfor (FString& L : H.Lines.V) { std::printf("   %s\\n", *L); }'),
    ('static void RunScenario(const FScenario& Sc)\n', r'''// World id: 0 curb, then the WORLDS list of attribution.py in order.
static void LayOut(FHarness& H)
{
	const FVector C = H.BlockCenter, Sz = H.BlockSize;
	GCurbPtr = H.NullBlock ? nullptr : &H.BlockObj;
	H.OtherObj.N = "Other"; H.GroundObj.N = "Ground";
	FBox2 Ground; Ground.Actor = &H.GroundObj; Ground.X0 = -1e6; Ground.X1 = 1e6; Ground.Y0 = -1e6; Ground.Y1 = 1e6; Ground.Top = 0.0;
	FBox2 Curb; Curb.Actor = GCurbPtr; Curb.X0 = C.X - Sz.X / 2; Curb.X1 = C.X + Sz.X / 2; Curb.Y0 = C.Y - Sz.Y / 2; Curb.Y1 = C.Y + Sz.Y / 2;
	Curb.Top = GApproach > 1.0 ? C.Z + GApproach - 0.09 : C.Z + Sz.Z;  // valid 37.5/42.5 cm tops; flat runs keep the 40 cm box
	Curb.On = GCurbPtr != nullptr;
	FBox2 Other = Curb; Other.Actor = &H.OtherObj; Other.On = false;
	if (GWorld == 1) { Other.Y0 = 250.0; Other.Y1 = 450.0; Other.On = true; }      // shelf beside the lane
	if (GWorld == 6) { Curb.Walkable = false; }                                      // unwalkable
	if (GWorld == 7) { GCurbHitMode = 1; }                                           // invalid
	if (GWorld == 8) { GCurbHitMode = 2; }                                           // nullactor
	if (GWorld == 10) { Other.Actor = nullptr; }                                     // destroyed_null
	if (GWorld == 11) { Curb.Top = C.Z + 20.0; }                                     // lowcurb
	GBoxes.clear(); GBoxes.push_back(Ground); GBoxes.push_back(Curb); GBoxes.push_back(Other);
}
static void UpdateWorld(FHarness& H, bool bPressed)
{
	if (GBoxes.size() < 3) { return; }
	FBox2& Curb = GBoxes[1]; FBox2& Other = GBoxes[2];
	const bool Swap = GWorld == 2 || GWorld == 3 || (GWorld == 4 && bPressed);      // swap, stale, preonly (after press)
	const bool Dead = (GWorld == 9 || GWorld == 10) && bPressed;                     // destroyed at the press
	if (Swap || Dead) { Curb.On = false; Other.On = true; }
	if (GWorld == 5) { Curb.On = false; }                                            // nocollide
	if (Dead) { H.BlockObj.Alive = false; }
	UShieldbreakMovementComponent& M = H.PawnObj.MoveObj;
	FFindFloorResult Fresh; OracleFloor(FVector(GPawn.X, GPawn.Y, GPawn.Z), Fresh);
	if (GWorld == 3)
	{
		// stale: the cached floor keeps the last pre-press (curb) hit; the pawn is then held up by the substitute.
		if (!bPressed) { Curb.On = true; Other.On = false; OracleFloor(FVector(GPawn.X, GPawn.Y, GPawn.Z), M.CurrentFloor); Curb.On = false; Other.On = true; }
		return;
	}
	M.CurrentFloor = Fresh;
}

static void RunScenario(const FScenario& Sc)
'''),
]


def make_main():
    m = V.load(HERE.parent / 'harness' / 'harness_main.inc')
    for old, new in REPL:
        assert m.count(old) == 1, ('stub anchor', old[:60], m.count(old))
        m = m.replace(old, new)
    return m


def scenarios(logs_dir):
    text, kinds, logs = V.build_scenarios(logs_dir)
    extra = []
    for cap in (30, 60, 120):
        lg = logs[(cap, 'on')]
        base = V.frames_from(lg, cap)
        for w in WORLDS:
            name = 'support_%s_fps%d' % (w, cap)
            flags = dict(world=WORLD_ID[w])
            if w == 'shelf':
                flags['y'] = 300
            frames = [dict(f) for f in base]
            if w == 'hover':
                for f in frames:
                    if f['x'] < 0 and f['gap'] > 30:
                        f['gap'] = 46.09
            for i, t0 in enumerate(V.T0S):
                extra.append(V.emit('%s@t%d' % (name, i), frames, lg['reach'], t0=t0, **flags))
            kinds[name] = 'attr'
        name = 'zero_press_timeout_fps%d' % cap
        for i, t0 in enumerate(V.T0S):
            extra.append(V.emit('%s@t%d' % (name, i), [dict(f) for f in base], lg['reach'], t0=t0, prehitch=1))
        kinds[name] = 'zeropress'
    return text + ''.join(extra), kinds, logs


def judge(res, kinds, logs):
    v = V.judge(res, {k: (('mustfail' if k2 in ('attr', 'zeropress') else k2)) for k, k2 in kinds.items()}, logs)
    for name, kind in kinds.items():
        if kind == 'zeropress' and v[name] == 'ok':
            runs = [res['%s@t%d' % (name, i)] for i in range(len(V.T0S))]
            if any(r['presses'] != 0 or r['passed'] != 0 for r in runs):
                v[name] = 'not a zero-press timeout failure: presses %s passed %s' % ([r['presses'] for r in runs], [r['passed'] for r in runs])
        if kind != 'attr' or v[name] != 'ok':
            continue
        runs = [res['%s@t%d' % (name, i)] for i in range(len(V.T0S))]
        fails = [[l.split('  -- ')[0] for l in r['lines'] if l.startswith('FAIL')] for r in runs]
        if any(f != [ATTR_FAIL] for f in fails) or any(r['passed'] != 4 for r in runs):
            v[name] = 'failed, but not (only) on the curb-top witness: %s' % fails[0]
    return v


def model_line(r):
    m = re.fullmatch(r'MODEL curb_top=(\d+) other_top=(\d+) fresh_queries=(\d+)', r['lines'][0])
    return tuple(map(int, m.groups()))


def main():
    args = sys.argv[1:]
    cand = None
    if '--cand' in args:
        i = args.index('--cand'); cand = args[i + 1]; del args[i:i + 2]
    out = Path(args[0]); out.mkdir(parents=True, exist_ok=False)
    variants = []
    for a in args[1:]:
        label, path = a.split('=', 1)
        variants.append((label, V.load(path)))
    if cand:
        ctext = dict(variants)[cand]
        for name, old, new in MUTANTS:
            assert ctext.count(old) == 1, ('mutant anchor', name, ctext.count(old))
            variants.append((name, ctext.replace(old, new)))
    main_inc = make_main()
    logs_dir = HERE.parent / 'inputs'
    scen, kinds, logs = scenarios(logs_dir)
    (out / 'scenarios.txt').write_text(scen, encoding='utf-8')
    rep, verdicts, parsed = [], {}, {}
    for name, text in variants:
        src = main_inc.replace('/*@RUNNER@*/', V.runner(text)).replace('/*@CURB_STEP@*/', V.curb_step(text))
        (out / f'{name}.cpp').write_text(src, encoding='utf-8')
        cmd = ['nice', '-n', '19', 'timeout', '180', 'g++', '-std=c++17', '-O0', '-Wall', '-Wextra', '-o', str(out / f'{name}.bin'), str(out / f'{name}.cpp')]
        b = subprocess.run(cmd, capture_output=True, text=True)
        (out / f'{name}.build.log').write_text(' '.join(cmd) + '\nexit %d\n' % b.returncode + b.stdout + b.stderr, encoding='utf-8')
        print('build', name, 'exit', b.returncode, 'warnings', b.stderr.count('warning:'), flush=True)
        if b.returncode:
            sys.exit('build failed: ' + name)
        t = subprocess.run(['nice', '-n', '19', 'timeout', '60', str(out / f'{name}.bin'), str(out / 'scenarios.txt')], capture_output=True, text=True)
        (out / f'{name}.out.txt').write_text(t.stdout + t.stderr, encoding='utf-8')
        if t.returncode:
            sys.exit('run failed: %s exit %d' % (name, t.returncode))
        parsed[name] = V.parse_out(t.stdout)
        # the MODEL line is the harness's, not the step's: take it out before the unchanged judge compares lines
        for r in parsed[name].values():
            r['model'] = model_line(r); r['lines'] = r['lines'][1:]
        verdicts[name] = judge(parsed[name], kinds, logs)
    first = variants[0][0]
    rep.append('MODEL post-press pre-clear frames on a 40 cm top (fresh oracle: spawned curb / other), origin t0, from %s:' % first)
    for k in sorted(kinds):
        if k.startswith(('replay_fps', 'support_', 'valid_no_edge')):
            c, o, q = parsed[first][k + '@t0']['model']
            rep.append('    %-40s curb %3d  other %3d' % (k, c, o))
    for name, _ in variants:
        v = verdicts[name]
        wrong = {k: x for k, x in v.items() if x != 'ok'}
        rep.append('%-26s %3d scenarios, %3d not as a correct fixture should: %s' % (name, len(v), len(wrong), 'GREEN' if not wrong else 'RED'))
        for k, x in sorted(wrong.items()):
            rep.append('    %-44s %s' % (k, x))
    bad = 0
    if cand:
        green = all(x == 'ok' for x in verdicts[cand].values())
        bad += not green
        rep.append('candidate %s GREEN: %s' % (cand, green))
        for name, _, _ in MUTANTS:
            wrong = sorted(k for k, x in verdicts[name].items() if x != 'ok')
            if name == 'm4_counts_falling_frames' and not wrong:
                fl = [r for k, r in parsed[name].items() if k.startswith('invalid_falling_top_samples_')]
                equiv = len(fl) == 3 * len(V.T0S) and all(any(l.startswith(V.OFF_FAILS[0]) for l in r['lines']) for r in fl)
                rep.append('mutant %-26s %s' % (name, 'EQUIVALENT (falling samples still FAIL never-airborne in %d runs)' % len(fl) if equiv else 'SURVIVED'))
                bad += not equiv
                continue
            if name == 'm2_no_null_guard' and not wrong:
                # Expected equivalent now: a null spawn leaves Curb null, so no floor hit is ever attributed to it and
                # the witness FAILs instead of the early null guard. Prove it at every rate and origin.
                nl = [r for k, r in parsed[name].items() if k.startswith('null_spawn_')]
                equiv = len(nl) == 6 * len(V.T0S) and all(ATTR_FAIL in [l.split('  -- ')[0] for l in r['lines']] for r in nl)
                rep.append('mutant %-26s %s' % (name, 'EQUIVALENT (null spawns still FAIL the curb-top witness in %d runs)' % len(nl) if equiv else 'SURVIVED'))
                bad += not equiv
                continue
            rep.append('mutant %-26s %s %s' % (name, 'CAUGHT' if wrong else 'SURVIVED', ' '.join(wrong)))
            bad += not wrong
        # removing the actor attribution must turn the alternate-support worlds green at every rate (4/0, no FAIL)
        a1 = parsed['a1_no_actor_attribution']
        alt = [k for k in a1 if k.startswith(('support_shelf_', 'support_swap_'))]
        alt_green = len(alt) == 6 * len(V.T0S) and all(a1[k]['passed'] == 4 and a1[k]['failed'] == 0 for k in alt)
        rep.append('a1 turns shelf and same-lane swap 4/0 at 30/60/120, all origins (%d runs): %s' % (len(alt), alt_green))
        bad += not alt_green
    for name, _ in variants:
        if name == cand or name in [m[0] for m in MUTANTS]:
            continue
        attr_wrong = sorted(k for k, x in verdicts[name].items() if x != 'ok' and kinds[k] == 'attr')
        rep.append('%s: attribution worlds passed although they must fail: %d of %d' % (name, len(attr_wrong), sum(1 for k in kinds.values() if k == 'attr')))
    (out / 'report.txt').write_text('\n'.join(l.rstrip() for l in rep) + '\n', encoding='utf-8')
    print('\n'.join(rep))
    sys.exit(1 if bad or not cand else 0)


if __name__ == '__main__':
    main()
