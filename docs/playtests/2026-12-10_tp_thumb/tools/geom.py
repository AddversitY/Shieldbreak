import sys, math, itertools
sys.path.insert(0, __import__('os').path.dirname(__file__))
from fbxmesh import read_fbx, find

def load_tris(path):
    nodes = read_fbx(path)
    objs = find(nodes, 'Objects')[0]['children']
    g = [o for o in objs if o['name'] == 'Geometry'][0]
    v = find(g['children'], 'Vertices')[0]['props'][0]
    pv = find(g['children'], 'PolygonVertexIndex')[0]['props'][0]
    verts = [(v[i], v[i + 1], v[i + 2]) for i in range(0, len(v), 3)]
    tris, poly = [], []
    for idx in pv:
        if idx < 0:
            poly.append(~idx)
            for k in range(1, len(poly) - 1):
                tris.append((poly[0], poly[k], poly[k + 1]))
            poly = []
        else:
            poly.append(idx)
    return verts, tris

def sub(a, b): return (a[0] - b[0], a[1] - b[1], a[2] - b[2])
def add(a, b): return (a[0] + b[0], a[1] + b[1], a[2] + b[2])
def mul(a, s): return (a[0] * s, a[1] * s, a[2] * s)
def dot(a, b): return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]
def cross(a, b): return (a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0])
def norm(a):
    l = math.sqrt(dot(a, a)); return mul(a, 1 / l) if l > 1e-12 else (0, 0, 0)
def length(a): return math.sqrt(dot(a, a))

def rotate(v, axis, deg):
    k = norm(axis); t = math.radians(deg)
    return add(add(mul(v, math.cos(t)), mul(cross(k, v), math.sin(t))), mul(k, dot(k, v) * (1 - math.cos(t))))

class Mesh:
    def __init__(self, verts, tris, mapping):
        self.v = [mapping(p) for p in verts]
        self.t = tris
    def segment_hits(self, a, b):
        """All crossings (t, point) of segment a->b with triangles (two-sided)."""
        d = sub(b, a); out = []
        lo = [min(a[i], b[i]) - 0.01 for i in range(3)]; hi = [max(a[i], b[i]) + 0.01 for i in range(3)]
        for (i0, i1, i2) in self.t:
            p0, p1, p2 = self.v[i0], self.v[i1], self.v[i2]
            if max(p0[0], p1[0], p2[0]) < lo[0] or min(p0[0], p1[0], p2[0]) > hi[0]: continue
            if max(p0[1], p1[1], p2[1]) < lo[1] or min(p0[1], p1[1], p2[1]) > hi[1]: continue
            if max(p0[2], p1[2], p2[2]) < lo[2] or min(p0[2], p1[2], p2[2]) > hi[2]: continue
            e1, e2 = sub(p1, p0), sub(p2, p0)
            h = cross(d, e2); det = dot(e1, h)
            if abs(det) < 1e-12: continue
            f = 1 / det; s = sub(a, p0); u = f * dot(s, h)
            if u < 0 or u > 1: continue
            q = cross(s, e1); w = f * dot(d, q)
            if w < 0 or u + w > 1: continue
            t = f * dot(e2, q)
            if 0 <= t <= 1: out.append((t, add(a, mul(d, t))))
        return sorted(out)
    def sphere_hits(self, a, b, r, samples=24):
        """Approximate a radius-r sweep: the centre line plus parallel lines offset by r."""
        if self.segment_hits(a, b): return True
        d = norm(sub(b, a)); u = norm(cross(d, (0, 0, 1) if abs(d[2]) < 0.9 else (1, 0, 0))); w = cross(d, u)
        for k in range(samples):
            ang = 2 * math.pi * k / samples
            off = add(mul(u, r * math.cos(ang)), mul(w, r * math.sin(ang)))
            if self.segment_hits(add(a, off), add(b, off)): return True
        return False

MAPPINGS = {
    'id': lambda p: p,
    '-x': lambda p: (-p[0], p[1], p[2]),
    '-y': lambda p: (p[0], -p[1], p[2]),
    '-x-y': lambda p: (-p[0], -p[1], p[2]),
}
