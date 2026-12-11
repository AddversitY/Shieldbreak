"""Which FBX->UE mapping reproduces every logged GripDebug thumb_01_r hit (2026-12-09 quirky-hypatia logs)?"""
import sys, os
sys.path.insert(0, os.path.dirname(__file__))
from geom import *

RUNS = {  # name: (A thumb_01_r, B thumb_02_r, logged first hit), all in SM_SB_BattleRifle space
    'base/gap(old)/d100': ((-1.26, -4.85, -7.40), (2.17, -2.37, -6.26), (-0.05, -3.97, -7.00)),
    'default(fore/w100/AB)': ((-1.26, -4.85, -8.15), (1.86, -2.27, -6.49), (-0.30, -4.06, -7.64)),
    'g20': ((-1.58, -4.90, -5.66), (1.85, -2.43, -4.52), (0.06, -3.72, -5.12)),
    'skin/wide-old': ((-1.26, -4.85, -7.40), (1.87, -2.27, -5.74), (-0.17, -3.95, -6.82)),
    'wide': ((-1.26, -4.85, -8.15), (2.17, -2.37, -7.01), (-0.20, -4.08, -7.80)),
    'wg20': ((-1.58, -4.90, -7.92), (1.85, -2.43, -6.77), (-0.39, -4.04, -7.52)),
}
verts, tris = load_tris(sys.argv[1])
print(len(verts), 'verts', len(tris), 'tris')
for mname, m in MAPPINGS.items():
    mesh = Mesh(verts, tris, m)
    err = []
    for rname, (a, b, h) in RUNS.items():
        hits = mesh.segment_hits(a, b)
        if not hits:
            err.append((rname, 'NO HIT')); continue
        # the log reports the first hit A->B (or B->A when A->B misses)
        e = length(sub(hits[0][1], h))
        err.append((rname, round(e, 3), [(round(t, 2), tuple(round(c, 2) for c in p)) for t, p in hits]))
    print('==', mname)
    for e in err: print('  ', e)
