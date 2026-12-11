"""Thumb cases for the C++ harness: logged TP thumb_01/02 (2026-12-09 default run) plus thumb_03/tip reconstructed
from the logged MM_Rifle_Idle_Hipfire hand joints, for palm normals tilted around +X (not logged for TP)."""
import sys, os, math
sys.path.insert(0, os.path.dirname(__file__))
from geom import *

FP = dict(hand=(-7.9, 2.4, 0.6), t1=(-6.1, 0.8, 3.1), t2=(-2.9, -1.3, 5.2), t3=(-0.1, -2.7, 5.4), m1=(1.3, 4.1, 2.0))
A = (-1.26, -4.85, -8.15); B = (1.86, -2.27, -6.49)

def palm_normal(hand, m1, t1):
    F = norm(sub(m1, hand)); T = sub(t1, hand); T = norm(sub(T, mul(F, dot(T, F))))
    return norm(cross(F, T))

def reconstruct(target):
    d_fp, d_tp = sub(FP['t2'], FP['t1']), sub(B, A)
    ax = cross(norm(d_fp), norm(d_tp)); ang = math.degrees(math.atan2(length(ax), dot(norm(d_fp), norm(d_tp))))
    R1 = lambda v: rotate(v, ax, ang)
    k = norm(d_tp); n1 = R1(palm_normal(FP['hand'], FP['m1'], FP['t1']))
    roll = max(range(360), key=lambda r: dot(rotate(n1, k, r), target))
    R = lambda v: rotate(R1(v), k, roll)
    p2 = add(A, R(sub(FP['t3'], FP['t1'])))
    p3 = add(p2, mul(norm(sub(p2, B)), 2.2))
    return [A, B, p2, p3], norm(R(palm_normal(FP['hand'], FP['m1'], FP['t1'])))

with open(sys.argv[1], 'w') as f:
    for ty in (-20, -10, 0, 10, 20):
        for tz in (-20, -10, 0, 10, 20):
            target = norm(rotate(rotate((1, 0, 0), (0, 0, 1), tz), (0, 1, 0), ty))
            P, Nrec = reconstruct(target)
            for label, N in (('T', target), ('R', Nrec)):
                f.write('y%+d_z%+d_%s %s %s\n' % (ty, tz, label, ' '.join('%.5f' % c for c in N),
                                                 ' '.join('%.5f %.5f %.5f' % p for p in P)))
print('wrote', sys.argv[1])
