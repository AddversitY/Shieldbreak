"""Why one radius-20 sight probe cannot tell #42's low pillar (sp123) from its tall twin (sp400). Card t_3d9fb033.

Usage: python3 -I -B docs/playtests/death-sight-late/fan_margin.py

Pure geometry, no Unreal and no harness. Takes the turn-time pivot, Current and Desired of the 30 Hz sp123/sp400 turn
(tick 2: pivot (0,16,60), Current = the side-0 spot as logged by the #42 witness, Desired = side 1 from that pivot) and,
for each chord fraction f in 0..1 (step 0.01), prints the exact distance from the sight segment Pivot -> chord(f) to
the box x[-195,-185] y[34,44] with top 123 and with top 400 (closed boxes: 0 exactly when the slab test meets the box,
otherwise ternary search on the convex segment-to-box distance). A probe with margin r cuts sp123 at fraction f whenever d123(f) < r, and
detects sp400's real occlusion only where d400(f) == 0.
"""
import math

P = (0.0, 16.0, 60.0)
C = (-279.99999999999892, 1.333308894691362, 160.0)
D = (-197.98991171385339, 213.98988575061236, 160.0)


def dist(p, top):
    lo, hi = (-195.0, 34.0, 0.0), (-185.0, 44.0, top)
    return math.dist(p, [min(max(p[k], lo[k]), hi[k]) for k in range(3)])


def slab(a, e, top):
    lo, hi, t0, t1 = (-195.0, 34.0, 0.0), (-185.0, 44.0, top), 0.0, 1.0
    for k in range(3):
        d = e[k] - a[k]
        if d == 0:
            if a[k] < lo[k] or a[k] > hi[k]:
                return False
            continue
        u, v = sorted(((lo[k] - a[k]) / d, (hi[k] - a[k]) / d))
        t0, t1 = max(t0, u), min(t1, v)
        if t0 > t1:
            return False
    return True


def seg(a, e, top):
    if slab(a, e, top):
        return 0.0
    f = lambda t: dist([a[k] + (e[k] - a[k]) * t for k in range(3)], top)
    lo, hi = 0.0, 1.0
    for _ in range(200):  # distance from a segment to a convex set is convex in t
        m1, m2 = lo + (hi - lo) / 3, hi - (hi - lo) / 3
        if f(m1) <= f(m2):
            hi = m2
        else:
            lo = m1
    return min(f(lo), f(0.0), f(1.0))


rows = []
for i in range(101):
    fr = i / 100
    E = [C[k] + (D[k] - C[k]) * fr for k in range(3)]
    rows.append((fr, seg(P, E, 123.0), seg(P, E, 400.0)))
print("f d123 d400")
for fr, a, b in rows:
    print("%.2f %.4f %.4f" % (fr, a, b))
blocked400 = [fr for fr, _, b in rows if b == 0.0]
print("sp400 exactly blocked fractions: %s..%s (%d of 101)" % (blocked400[0], blocked400[-1], len(blocked400)))
print("min d123 over all f: %.4f at f=%.2f" % min((a, fr) for fr, a, _ in rows))
print("max d123 where d400 == 0: %.4f" % max(a for _, a, b in rows if b == 0.0))
for r in (20.0, 10.0, 5.0):
    cut = [fr for fr, a, _ in rows if a < r]
    print("margin %4.1f cm: sp123 false cut at %d fractions (%s..%s)" % (r, len(cut), cut[0] if cut else "-", cut[-1] if cut else "-"))
