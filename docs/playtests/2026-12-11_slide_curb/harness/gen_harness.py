"""Builds a portable g++ regression for the 40 cm curb step's early exit (t_43e0283f).

usage: python3 -I gen_harness.py <old ShieldbreakSelfTest.cpp (f48c304)> <new ShieldbreakSelfTest.cpp> <out.cpp>

It cuts, verbatim and by text anchors (not line numbers):
  - the step runner from AShieldbreakSelfTest::Tick (old and new), and
  - the curb step's phase gate, from its first line up to "const int32 SincePress" (old and new).
Then it compiles them against small stubs (harness_main.inc). Everything after the gate (the measuring, the four
Check() calls) is stubbed as "measure N frames, then run 4 checks". The stub is a model of that part, not the engine.
"""
import sys

def load(p):
    with open(p, 'r', encoding='utf-8', newline='') as f:
        return f.read().replace('\r\n', '\n')

def runner(text):
    tick = text.find('void AShieldbreakSelfTest::Tick(float DeltaSeconds)')
    i = text.find('\tif (StepIndex >= 0 && Steps.IsValidIndex(StepIndex))', tick)
    j = text.find('\n}\n\nvoid AShieldbreakSelfTest::Finish()', i)
    if tick < 0 or i < 0 or j < 0:
        sys.exit('runner anchors not found')
    return text[i:j]

def gate(text):
    step = text.find('TEXT("One crouch is one slide over a 40 cm curb")')
    i = text.find('\t\t\t\tif (Elapsed > 0.4f) { A->AddMovementInput(FVector::ForwardVector, 1.f); }', step)
    j = text.find('\t\t\t\tconst int32 SincePress', i)
    if step < 0 or i < 0 or j < 0:
        sys.exit('gate anchors not found')
    return text[i:j]

old, new, out = sys.argv[1:4]
O, N = load(old), load(new)
here = __file__.rsplit('/', 1)[0]
main = load(here + '/harness_main.inc')
src = main.replace('/*@OLD_RUNNER@*/', runner(O)).replace('/*@NEW_RUNNER@*/', runner(N))
src = src.replace('/*@OLD_GATE@*/', gate(O)).replace('/*@NEW_GATE@*/', gate(N))
with open(out, 'w', encoding='utf-8', newline='\n') as f:
    f.write(src)
print('wrote', out)
