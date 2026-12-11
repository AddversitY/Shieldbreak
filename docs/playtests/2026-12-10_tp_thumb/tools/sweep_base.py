"""Can turning thumb_01_r alone (about its own joint) clear the thumb_01->thumb_02 bone from SM_SB_BattleRifle?
Uses the default-config TP pose logged on 2026-12-09 (AB_hands1 / Hands_w100 / Hands_fore)."""
import sys, os
sys.path.insert(0, os.path.dirname(__file__))
from geom import *

verts, tris = load_tris(sys.argv[1])
mesh = Mesh(verts, tris, MAPPINGS['id'])
A = (-1.26, -4.85, -8.15); B = (1.86, -2.27, -6.49)
d = sub(B, A)
print('bone length %.2f; baseline hits' % length(d), [(round(t, 2), tuple(round(c, 2) for c in p)) for t, p in mesh.segment_hits(A, B)])

def clear_range(axis, label, rng=range(-90, 91, 2)):
    ok = []
    for deg in rng:
        b2 = add(A, rotate(d, axis, deg))
        if not mesh.segment_hits(A, b2):
            ok.append(deg)
    print('%-38s clear at %s' % (label, summarize(ok)))
    return ok

def summarize(vals):
    if not vals: return 'NONE'
    runs, s, p = [], vals[0], vals[0]
    for v in vals[1:]:
        if v != p + 2: runs.append((s, p)); s = v
        p = v
    runs.append((s, p))
    return ', '.join('%d..%d' % r for r in runs)

# The servo's curl axis is Along x PalmNormal; the palm normal is about +X in this space (palm on the -X side).
for tilt_y in (-20, -10, 0, 10, 20):
    for tilt_z in (-20, 0, 20):
        N = norm(rotate(rotate((1, 0, 0), (0, 0, 1), tilt_z), (0, 1, 0), tilt_y))
        clear_range(cross(norm(d), N), 'curl axis, N tilt y%+d z%+d' % (tilt_y, tilt_z))
clear_range((1, 0, 0), 'about palm normal +X (abduction)')
clear_range((0, 0, 1), 'about gun Z (grip axis)')
clear_range((0, 1, 0), 'about gun Y (barrel)')
