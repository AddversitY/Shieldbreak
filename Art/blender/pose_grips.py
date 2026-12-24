"""Poses the soldier's hands on every gun and writes the poses the game uses (Visuals/ShieldbreakGripPoses.inl).

Works on the real skinned hand and the real gun triangles, in gun space (Unreal cm: barrel +Y, up +Z, the shooter's
right is -X). For each hand it searches the wrist placement and the finger joints for the hold whose palm and finger
pads rest on the gun without sinking in, with the trigger finger's pad on the trigger. A new or changed gun only needs
Tools/DumpGripData.bat and then this script again:

  "C:/Program Files/Blender Foundation/Blender 5.3/blender.exe" -b -P Art/blender/pose_grips.py -- Saved/GripData [Gun ...]

Poses are kept in Art/blender/grip_poses.json; renders go to <data>/renders.
"""
import json
import math
import os
import sys

import bpy
import numpy as np
from mathutils import Vector
from mathutils.bvhtree import BVHTree
from mathutils.kdtree import KDTree

ARGS = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else ["Saved/GripData"]
DATA = os.path.abspath(ARGS[0])
ROOT = os.path.abspath(os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", ".."))
POSES = os.path.join(ROOT, "Art", "blender", "grip_poses.json")
INL = os.path.join(ROOT, "Source", "Shieldbreak", "Visuals", "ShieldbreakGripPoses.inl")
ALL = ["BattleRifle", "Sniper", "Sidearm", "RailLance", "RocketLauncher"]
FINGERS = ["index", "middle", "ring", "pinky", "thumb"]


def load(name):
    with open(os.path.join(DATA, name + ".json")) as f:
        return json.load(f)


# ---- maths (column vectors; quaternions x, y, z, w) ----
def qmat(q):
    x, y, z, w = q
    return np.array([[1 - 2 * (y * y + z * z), 2 * (x * y - z * w), 2 * (x * z + y * w)],
                     [2 * (x * y + z * w), 1 - 2 * (x * x + z * z), 2 * (y * z - x * w)],
                     [2 * (x * z - y * w), 2 * (y * z + x * w), 1 - 2 * (x * x + y * y)]])


def matq(m):
    w = math.sqrt(max(0, 1 + m[0, 0] + m[1, 1] + m[2, 2])) / 2
    if w > 0.05:
        q = np.array([(m[2, 1] - m[1, 2]) / (4 * w), (m[0, 2] - m[2, 0]) / (4 * w), (m[1, 0] - m[0, 1]) / (4 * w), w])
    else:
        vals, vecs = np.linalg.eigh((m + m.T) / 2)
        a = vecs[:, 2]
        ang = math.acos(max(-1, min(1, (np.trace(m) - 1) / 2)))
        q = np.append(a * math.sin(ang / 2), math.cos(ang / 2))
        if np.abs(qmat(q) - m).sum() > np.abs(qmat(q * [-1, -1, -1, 1]) - m).sum():
            q[:3] *= -1
    return q / np.linalg.norm(q)


def rot(axis, deg):
    a = axis / np.linalg.norm(axis)
    s = math.sin(math.radians(deg) / 2)
    return qmat([a[0] * s, a[1] * s, a[2] * s, math.cos(math.radians(deg) / 2)])


def aff(r, p):
    m = np.eye(4)
    m[:3, :3] = r
    m[:3, 3] = p
    return m


def inv(m):
    r = m[:3, :3].T
    return aff(r, -r @ m[:3, 3])


def unit(v):
    return v / np.linalg.norm(v)


def frame(f, n):
    """Columns: fingers, palm normal, across."""
    f = unit(np.array(f, float))
    n = np.array(n, float)
    n = unit(n - f * (n @ f))
    return np.stack([f, n, np.cross(f, n)], 1)


# ---- the hand ----
class Hand:
    def __init__(self, manny, side):
        bones = manny["bones"]
        self.names = [b["name"] for b in bones]
        idx = {n: i for i, n in enumerate(self.names)}
        local = [aff(qmat(b["local"][3:7]), b["local"][:3]) for b in bones]
        world = []
        for i, b in enumerate(bones):
            world.append(world[b["parent"]] @ local[i] if b["parent"] >= 0 else local[i])
        self.side = side
        root = "hand_" + side
        ih = idx[root]
        under = {ih}
        for i, b in enumerate(bones):
            if b["parent"] in under:
                under.add(i)
        self.chain = sorted(under)
        self.pos = {b: k for k, b in enumerate(self.chain)}
        to_hand = inv(world[ih])
        self.rest = [to_hand @ world[b] for b in self.chain]
        self.local = [local[b] for b in self.chain]
        self.parent = [self.pos.get(bones[b]["parent"], -1) for b in self.chain]
        v = np.array(manny["v"])
        t = np.array(manny["t"])
        w = np.zeros((len(v), len(self.chain)))
        for i, ws in enumerate(manny["w"]):
            for b, x in ws:
                if b in self.pos:
                    w[i, self.pos[b]] += x
        keep = w.sum(1) > 0.5
        ids = np.flatnonzero(keep)
        remap = -np.ones(len(v), int)
        remap[ids] = np.arange(len(ids))
        self.t = remap[t[keep[t].all(1)]]
        self.v = (np.c_[v[ids], np.ones(len(ids))] @ to_hand.T)
        self.w = w[ids] / w[ids].sum(1, keepdims=True)
        self.bind = np.stack([inv(m) for m in self.rest])
        self.joint = {f: [self.pos[idx["%s_0%d_%s" % (f, k, side)]] for k in (1, 2, 3)] for f in FINGERS}
        J = lambda f, k: self.rest[self.joint[f][k]][:3, 3]
        self.F = unit((J("middle", 0) + J("ring", 0)) / 2)
        up = J("index", 0) - J("pinky", 0)
        up = unit(up - self.F * (up @ self.F))
        n = np.cross(self.F, up)
        curl = (J("middle", 2) - J("middle", 0))
        self.N = n if n @ curl > 0 else -n        # out of the palm, from the knuckle line (never the thumb)
        self.palm = (J("index", 0) + J("pinky", 0)) * 0.27
        tri = self.v[self.t][:, :, :3]
        fn = np.cross(tri[:, 1] - tri[:, 0], tri[:, 2] - tri[:, 0])
        c = self.v[:, :3].mean(0)
        vn = np.zeros((len(ids), 3))
        for k in range(3):
            np.add.at(vn, self.t[:, k], fn)
        vn /= np.linalg.norm(vn, axis=1, keepdims=True) + 1e-9
        tips = self.v[:, :3] @ self.F
        if (vn[tips > np.quantile(tips, 0.99)] @ self.F).mean() < 0:
            vn = -vn
            self.t = self.t[:, ::-1]
        self.vn = vn
        dom = self.w.argmax(1)
        # Flexion hinge of every finger joint, in the bone's own rest frame.
        self.hinge, self.spread = {}, {}
        for f in FINGERS:
            a, b, c3 = (J(f, k) for k in range(3))
            if f == "thumb":
                ax = np.cross(b - a, c3 - b)
                ax = unit(ax) if np.linalg.norm(ax) > 0.05 else unit(np.cross(b - a, self.N))
                self.hinge[f] = [self.rest[j][:3, :3].T @ ax for j in self.joint[f]]
                d = unit(b - a)
                self.spread[f] = [self.rest[self.joint[f][0]][:3, :3].T @ x for x in (self.N, d)]
            else:
                ax = unit(np.cross(unit(b - a), self.N))
                self.hinge[f] = [self.rest[j][:3, :3].T @ ax for j in self.joint[f]]
                self.spread[f] = [self.rest[self.joint[f][0]][:3, :3].T @ self.N]
        # Contact patches: palm-side skin of the palm and of every finger segment.
        self.patch = {}
        side_n = vn @ self.N
        hand_like = [k for k, b in enumerate(self.chain) if self.names[b] == root or "metacarpal" in self.names[b]]
        along = self.v[:, :3] @ self.F
        lk = J("middle", 0) @ self.F
        self.patch["palm"] = np.flatnonzero(np.isin(dom, hand_like) & (side_n > 0.6) & (along > lk * 0.2) & (along < lk * 1.05))
        for f in FINGERS:
            for k in range(3):
                j = self.joint[f][k]
                h = self.rest[j][:3, :3] @ self.hinge[f][k]
                nxt = J(f, k + 1) - J(f, k) if k < 2 else J(f, 2) - J(f, 1)
                pad = unit(np.cross(h, unit(nxt)))
                self.patch["%s%d" % (f, k)] = np.flatnonzero((dom == j) & (vn @ pad > 0.75))
        self.dom = dom

    def finger_locals(self, ang):
        """ang: finger -> (flex1, flex2, flex3, spread[, twist]). Local matrices per chain bone."""
        loc = list(self.local)
        for f in FINGERS:
            a = ang[f]
            for k in range(3):
                j = self.joint[f][k]
                r = rot(self.hinge[f][k], a[k])
                if k == 0:
                    r = rot(self.spread[f][0], a[3]) @ r
                    if f == "thumb":
                        r = r @ rot(self.spread[f][1], a[4])
                m = loc[j].copy()
                m[:3, :3] = m[:3, :3] @ r
                loc[j] = m
        return loc

    def pose(self, ang):
        loc = self.finger_locals(ang)
        w = [np.eye(4)]
        for k in range(1, len(self.chain)):
            w.append(w[self.parent[k]] @ loc[k])
        w = np.stack(w)
        skin = w @ self.bind
        return np.einsum("vb,bij,vj->vi", self.w, skin[:, :3, :], self.v, optimize=True), w


# ---- the gun ----
class Gun:
    def __init__(self, name):
        g = load("gun_" + name)
        self.name = name
        self.v = np.array(g["v"])
        self.t = np.array(g["t"])
        self.sockets = {k: np.array(p) for k, p in g["sockets"].items()}
        self.bvh = BVHTree.FromPolygons([tuple(p) for p in self.v], [tuple(x) for x in self.t.tolist()])
        tri = self.v[self.t]
        vol = np.einsum("ij,ij->i", tri[:, 0], np.cross(tri[:, 1], tri[:, 2])).sum()
        self.sign = 1.0 if vol > 0 else -1.0

    def inside(self, p):
        """How many of the gun's overlapping parts p is inside: signed crossings along a ray, the median of five."""
        counts = []
        for d in ((0.93, 0.31, 0.2), (-0.88, 0.2, 0.43), (0.21, 0.27, -0.94), (-0.17, -0.3, 0.94), (0.3, -0.93, 0.2)):
            d = Vector(d).normalized()
            q, n = Vector(p), 0
            for _ in range(60):
                hit = self.bvh.ray_cast(q, d)
                if hit[0] is None:
                    break
                n += 1 if hit[1].dot(d) * self.sign > 0 else -1
                q = hit[0] + d * 2e-4
            counts.append(n)
        return sorted(counts)[2]

    def outer(self, lo, hi, step=0.12):
        """Points on the gun's outside skin in a box. The guns are built of overlapping parts; measuring to the faces
        buried in other parts called a finger deep in the gun a shallow touch (the first poses had that)."""
        a, b, c = (self.v[self.t[:, k]] for k in range(3))
        n = np.cross(b - a, c - a)
        size = np.linalg.norm(n, axis=1)
        near = (np.minimum(np.minimum(a, b), c) < hi).all(1) & (np.maximum(np.maximum(a, b), c) > lo).all(1) & (size > 1e-9)
        pts, nrm = [], []
        for k in np.flatnonzero(near):
            m = max(1, int(math.ceil(max(np.linalg.norm(b[k] - a[k]), np.linalg.norm(c[k] - a[k]), np.linalg.norm(c[k] - b[k])) / step)))
            i, j = np.meshgrid(np.arange(m + 1), np.arange(m + 1), indexing="ij")
            u, w = i[i + j <= m] / m, j[i + j <= m] / m
            u, w = u * 0.998 + 0.0006, w * 0.998 + 0.0006
            q = a[k] + u[:, None] * (b[k] - a[k]) + w[:, None] * (c[k] - a[k])
            q = q[(q > lo).all(1) & (q < hi).all(1)]
            pts.append(q)
            nrm.append(np.repeat((n[k] / size[k] * self.sign)[None], len(q), 0))
        pts, nrm = np.concatenate(pts), np.concatenate(nrm)
        _, one = np.unique(np.floor(pts / (step * 0.7)).astype(int) * 1.0 + 0.001 * np.round(nrm), axis=0, return_index=True)
        pts, nrm = pts[one], nrm[one]
        keep = [self.inside(Vector(q + 0.01 * m)) <= 0 for q, m in zip(pts, nrm)]
        return pts[np.array(keep)]

    def field(self, lo, hi, h=0.3):
        """Signed distance grid (negative inside)."""
        lo, hi = np.array(lo, float), np.array(hi, float)
        skin = self.outer(lo - 4, hi + 4)
        tree = KDTree(len(skin))
        for i, q in enumerate(skin):
            tree.insert(q, i)
        tree.balance()
        n = np.ceil((hi - lo) / h).astype(int) + 1
        grid = np.zeros(n)
        for i in range(n[0]):
            for j in range(n[1]):
                for k in range(n[2]):
                    p = Vector((lo[0] + i * h, lo[1] + j * h, lo[2] + k * h))
                    d = tree.find(p)[2]
                    grid[i, j, k] = -d if d < 5 and self.inside(p) > 0 else d
        return lo, h, grid


def sample(field, p):
    lo, h, g = field
    u = (p - lo) / h
    m = np.array(g.shape) - 1.001
    c = np.clip(u, 0, m)
    out = np.linalg.norm((u - c) * h, axis=1)
    i = c.astype(int)
    f = c - i
    r = 0
    for dx in (0, 1):
        for dy in (0, 1):
            for dz in (0, 1):
                r = r + g[i[:, 0] + dx, i[:, 1] + dy, i[:, 2] + dz] * (f[:, 0] if dx else 1 - f[:, 0]) \
                    * (f[:, 1] if dy else 1 - f[:, 1]) * (f[:, 2] if dz else 1 - f[:, 2])
    return r + out


# ---- the search ----
LO = {"f": (-12, 0, 0, -9), "t": (-30, -10, -10, -35, -35)}
HI = {"f": (85, 95, 60, 9), "t": (45, 60, 70, 35, 35)}


def unpack(x):
    ang = {f: x[6 + 4 * i:10 + 4 * i] for i, f in enumerate(FINGERS[:4])}
    ang["thumb"] = x[22:27]
    return ang


def bounds():
    lo, hi = list(LO["f"]) * 4 + list(LO["t"]), list(HI["f"]) * 4 + list(HI["t"])
    return np.array(lo, float), np.array(hi, float)


BLO, BHI = bounds()


class Fit:
    """x: 3 cm offsets, 3 degrees of wrist turn (about gun X, Y, Z), then the finger angles."""

    def __init__(self, hand, gun, spec):
        self.hand, self.gun, self.spec = hand, gun, spec
        self.R0 = frame(*spec["frame"]) @ frame(hand.F, hand.N).T
        self.field = gun.field(*spec["box"])
        self.hard = 0.0
        s = np.random.default_rng(3)
        n = len(hand.v)
        self.sub = np.sort(s.choice(n, min(n, 2600), replace=False))

    def wrist(self, x):
        r = rot(np.array([1., 0, 0]), x[3]) @ rot(np.array([0, 1., 0]), x[4]) @ rot(np.array([0, 0, 1.]), x[5]) @ self.R0
        return aff(r, np.array(self.spec["palm"]) + x[:3] - r @ self.hand.palm)

    def loss(self, x, detail=False):
        x = np.array(x, float)
        over = np.maximum(0, x[6:] - BHI) + np.maximum(0, BLO - x[6:])
        x[6:] = np.clip(x[6:], BLO, BHI)
        ang = unpack(x)
        v, bones = self.hand.pose(ang)
        W = self.wrist(x)
        g = v @ W[:3, :3].T + W[:3, 3]
        d = sample(self.field, g)
        pen = np.maximum(0, -d - 0.05)
        # Soft while the hold is being found, strict once it is (self.hard 0 to 1).
        total = (250 + 2200 * self.hard) * np.mean(np.minimum(pen, 2) ** 2) + (0.8 + 9 * self.hard) * min(pen.max(), 3) ** 2
        for f, side, x0 in self.spec.get("sides", ()):
            tip = g[self.hand.patch[f + "2"]].mean(0)[0]
            total += 2 * max(0, x0 - side * tip) ** 2      # that fingertip belongs on this side of the gun
        parts = {"deepest": float(-d.min())}
        for patch, weight in self.spec["contact"].items():
            c = np.maximum(d[self.hand.patch[patch]], 0)
            c = np.sort(c)[:max(4, int(len(c) * (0.6 if patch == "palm" else 0.5)))]
            parts[patch] = float(c.mean())
            total += weight * min(c.mean(), 3) ** 2 + 0.15 * weight * c.mean()
        if "trigger" in self.spec:
            pad = g[self.hand.patch["index2"]].mean(0)
            miss = np.linalg.norm(pad - self.spec["trigger"])
            parts["trigger"] = float(miss)
            total += 2.5 * miss ** 2
        # Natural fingers: the tip joint follows the middle one, neighbours move together, small spread.
        a = np.array([ang[f] for f in FINGERS[:4]])
        total += 0.0006 * np.sum((a[:, 2] - 0.62 * a[:, 1]) ** 2) + 0.004 * np.sum(a[:, 3] ** 2)
        s = 0 if "trigger" not in self.spec else 1
        total += 0.0004 * np.sum(np.diff(a[s:, :3], axis=0) ** 2) + 0.0006 * np.sum(np.maximum(0, -a[:, 0]) ** 2)
        total += 0.0008 * np.sum(ang["thumb"][3:] ** 2) + 0.0003 * np.sum(ang["thumb"][:3] ** 2)
        total += self.spec.get("turn", 0.004) * np.sum(x[3:6] ** 2) + self.spec.get("move", 0.02) * np.sum(x[:3] ** 2)
        total += 0.05 * np.sum(over ** 2)
        # Fingers must not run through each other.
        for f, h in (("index", "middle"), ("middle", "ring"), ("ring", "pinky")):
            for k in range(3):
                gap = np.linalg.norm(bones[self.hand.joint[f][k]][:3, 3] - bones[self.hand.joint[h][k]][:3, 3])
                total += 4 * max(0, 1.75 - gap) ** 2
        return (total, parts, g, W) if detail else total

    def search(self, m, sigma, gens, seed, pop=24):
        """CMA-ES from m."""
        rng = np.random.default_rng(seed)
        m = np.array(m, float)
        scale = np.concatenate([[1.2] * 3, [7] * 3, [16, 16, 12, 3] * 4, [12, 12, 14, 12, 12]])
        n = len(m)
        C, best, bx = np.eye(n), 1e9, m
        mu = pop // 2
        w = np.log(mu + 0.5) - np.log(np.arange(1, mu + 1))
        w /= w.sum()
        mue = 1 / (w ** 2).sum()
        cs, cc = (mue + 2) / (n + mue + 5), (4 + mue / n) / (n + 4 + 2 * mue / n)
        c1 = 2 / ((n + 1.3) ** 2 + mue)
        cm = min(1 - c1, 2 * (mue - 2 + 1 / mue) / ((n + 2) ** 2 + mue))
        ps = pc = np.zeros(n)
        chi = math.sqrt(n) * (1 - 1 / (4 * n))
        for gen in range(gens):
            if gen % 6 == 0:
                ev, B = np.linalg.eigh((C + C.T) / 2)
                Dg = np.sqrt(np.maximum(ev, 1e-12))
            y = (rng.standard_normal((pop, n)) * Dg) @ B.T
            xs = m + sigma * y * scale
            fs = np.array([self.loss(x) for x in xs])
            o = np.argsort(fs)
            if fs[o[0]] < best:
                best, bx = fs[o[0]], xs[o[0]].copy()
            yw = w @ y[o[:mu]]
            m = m + sigma * yw * scale
            ps = (1 - cs) * ps + math.sqrt(cs * (2 - cs) * mue) * (B @ ((B.T @ yw) / Dg))
            hs = np.linalg.norm(ps) < (1.4 + 2 / (n + 1)) * chi * math.sqrt(1 - (1 - cs) ** (2 * gen + 2))
            pc = (1 - cc) * pc + hs * math.sqrt(cc * (2 - cc) * mue) * yw
            C = (1 - c1 - cm) * C + c1 * np.outer(pc, pc) + cm * (y[o[:mu]].T * w) @ y[o[:mu]]
            sigma *= math.exp((cs / (1 + cs)) * (np.linalg.norm(ps) / chi - 1))
        bx[6:] = np.clip(bx[6:], BLO, BHI)
        return best, bx

    def run(self):
        start = np.concatenate([np.zeros(6), np.array(self.spec["start"], float)])
        self.hard = 0.0
        found = sorted((self.search(start, 0.5, 170, seed) for seed in (1, 2, 3, 4)), key=lambda r: r[0])[:2]
        done = []
        for score, x in found:
            for self.hard, sigma, gens in ((0.3, 0.25, 110), (1.0, 0.15, 160)):
                score, x = self.search(x, sigma, gens, 9)
            done.append((score, x))
        return min(done, key=lambda r: r[0])


def specs(gun, idle):
    """Where each hand starts on this gun and what it must touch. idle: the hand's (fingers, palm normal) in the body's
    idle, the barrel along the body's facing, so the wrist keeps the animation's own angle."""
    tr = gun.sockets["Trigger"]
    out = {}
    hit = gun.bvh.ray_cast(Vector((0, tr[1] + 2.0, tr[2])), Vector((0, -1, 0)))
    blade = np.array(hit[0]) if hit[0] is not None and (np.array(hit[0])[1] > tr[1] - 1) else tr
    grip = np.array([0, tr[1] - 4.6, tr[2] - 2.8])
    out["r"] = {"frame": idle, "palm": grip + np.array([-2.6, -1.6, 0.4]), "trigger": blade + np.array([0, 0.25, 0]),
                "box": (grip - [8, 9, 9], grip + [8, 13, 8]), "turn": 0.03,
                "sides": (("thumb", 1, 1.6), ("middle", 1, 1.2), ("ring", 1, 1.2), ("pinky", 1, 1.2)),
                "contact": {"palm": 5, "middle0": 1, "middle1": 2, "middle2": 3, "ring0": 1, "ring1": 2, "ring2": 3,
                            "pinky0": 0.6, "pinky1": 1.5, "pinky2": 2.5, "thumb1": 1.2, "thumb2": 3},
                "start": [25, 30, 15, 0, 45, 60, 35, 0, 48, 60, 35, 0, 50, 58, 35, 0, 5, 15, 15, 0, 0]}
    if "SupportHand" in gun.sockets:
        s = gun.sockets["SupportHand"]
        contact = {"palm": 5, "index0": .7, "index1": 1.5, "index2": 3, "middle0": .7, "middle1": 1.5, "middle2": 3, "ring0": .7,
                   "ring1": 1.5, "ring2": 3, "pinky0": .5, "pinky1": 1.2, "pinky2": 2.2, "thumb1": 1.2, "thumb2": 3}
        start = [58, 28, 16, 0, 60, 28, 16, 0, 62, 28, 16, 0, 64, 28, 16, 0, 0, 5, 5, 0, 0]
        if gun.name == "RocketLauncher":
            # A vertical fore-grip under the tube: a fist round it, the mirror of the trigger hand's hold.
            low = gun.v[(np.abs(gun.v[:, 0]) < 4) & (gun.v[:, 1] > 14) & (gun.v[:, 1] < 30) & (gun.v[:, 2] < -4)]
            c = np.array([0, (low[:, 1].min() + low[:, 1].max()) / 2, (low[:, 2].min() + 0.0) / 2 - 0.3])
            print("fore-grip", low.min(0), low.max(0))
            out["l"] = {"frame": ((0.12, 0.98, 0.1), (-0.98, 0.12, 0.0)), "palm": c + [low[:, 0].max() + 1.6, -1.6, 0], "contact": contact,
                        "sides": (("index", -1, 1.2), ("middle", -1, 1.2), ("ring", -1, 1.2), ("pinky", -1, 1.2)), "turn": 0.01,
                        "box": (c - [9, 10, 9], c + [11, 11, 8]), "start": [45, 60, 35, 0] * 4 + [5, 15, 15, 0, 0]}
        else:
            y = {"BattleRifle": 26.0, "Sniper": 30.0, "RailLance": 15.0}.get(gun.name, s[1] + 2.0)
            under = gun.bvh.ray_cast(Vector((0.4, y, -40)), Vector((0, 0, 1)))[0]
            p = np.array([0.6, y, under[2] - 1.7])
            half = 0.8 * np.abs(gun.v[(np.abs(gun.v[:, 1] - y) < 8) & (gun.v[:, 2] < 2) & (gun.v[:, 2] > under[2])][:, 0]).max()
            # The palm lies flat under the forend with the fingers across it and up the far side, the thumb up the near
            # side, and the wrist behind and to the left, where the arm comes from.
            out["l"] = {"frame": ((-0.8, 0.6, 0.06), (-0.1, 0.0, 0.995)), "palm": p, "contact": contact, "start": start, "turn": 0.012,
                        "move": 0.06, "sides": (("thumb", 1, half), ("index", -1, half), ("middle", -1, half), ("ring", -1, half), ("pinky", -1, half)),
                        "box": (p - [13, 13, 8], p + [11, 14, 14])}
    return out


# ---- output ----
def compile_poses(hands, store, idle_weapon):
    rows = []
    names = [("%s_0%d" % (f, k)) for f in FINGERS for k in (1, 2, 3)]
    for gun, sides in store.items():
        for side, rec in sides.items():
            h = hands[side]
            loc = h.finger_locals(unpack(np.array(rec["x"])))
            quats = [matq(loc[h.joint[f][k]][:3, :3]) for f in FINGERS for k in range(3)]
            W = np.array(rec["wrist"])
            T = inv(W) if side == "r" else W   # right: the gun in hand_r; left: hand_l in the gun
            q = matq(T[:3, :3])
            rows.append((gun, side, T[:3, 3], q, quats))
    f4 = lambda q: "{ %s }" % ", ".join("%.5ff" % x for x in q)
    with open(INL, "w", newline="\r\n") as f:
        f.write("// Generated by Art/blender/pose_grips.py from the real gloves and guns. Do not edit by hand; run it again instead.\n")
        f.write("// Per gun mesh and hand: right = the gun in hand_r, left = hand_l in the gun (cm; quaternions x, y, z, w), then the\n")
        f.write("// 15 finger joints' local rotations: " + ", ".join(names) + ".\n")
        for gun, side, p, q, quats in rows:
            f.write("{ TEXT(\"SM_SB_%s\"), %s, { %s }, %s, {\n" % (gun, "true" if side == "l" else "false", ", ".join("%.4ff" % x for x in p), f4(q)))
            for i in range(0, 15, 3):
                f.write("\t" + ", ".join(f4(x) for x in quats[i:i + 3]) + ",\n")
            f.write("} },\n")


def build(name, v, t, color, smooth=True):
    me = bpy.data.meshes.new(name)
    me.from_pydata([(-p[0], p[1], p[2]) for p in v], [], [tuple(x[::-1]) for x in np.asarray(t).tolist()])
    if smooth:
        me.shade_smooth()
    ob = bpy.data.objects.new(name, me)
    mat = bpy.data.materials.new(name)
    mat.diffuse_color = (*color, 1)
    me.materials.append(mat)
    bpy.context.scene.collection.objects.link(ob)
    return ob


def render(gun, posed, path):
    bpy.ops.wm.read_factory_settings(use_empty=True)
    sc = bpy.context.scene
    sc.render.engine = "BLENDER_WORKBENCH"
    sh = sc.display.shading
    sh.light = "STUDIO"
    sh.color_type = "MATERIAL"
    sh.show_cavity = True
    sh.show_shadows = True
    sc.render.resolution_x, sc.render.resolution_y = 900, 640
    build("gun", gun.v, gun.t, (0.75, 0.77, 0.8), False)
    for side, (v, t) in posed.items():
        build("hand_" + side, v, t, (0.85, 0.45, 0.2) if side == "r" else (0.2, 0.55, 0.8))
    cam = bpy.data.objects.new("cam", bpy.data.cameras.new("cam"))
    sc.collection.objects.link(cam)
    sc.camera = cam
    tr = gun.sockets["Trigger"]
    s = gun.sockets.get("SupportHand", tr)
    # In the picture: +X is the shooter's right.
    views = [("left", (-60, tr[1] + 8, 2), (0, tr[1] + 8, -4), 42), ("right", (60, tr[1] + 8, 2), (0, tr[1] + 8, -4), 42),
             ("below", (-28, s[1] - 26, -42), (0, (s[1] + tr[1]) / 2, -5), 36), ("grip", (30, -34, 8), (0, 0, -8), 40),
             ("fore", (34, s[1] + 34, -14), (0, s[1] + 2, -4), 40), ("eye", (-13, -28, 14), (-13, 40, 14), 66)]
    for n, at, to, fov in views:
        cam.location = at
        cam.rotation_euler = (Vector(to) - Vector(at)).to_track_quat("-Z", "Y").to_euler()
        cam.data.angle = math.radians(fov)
        cam.data.clip_start = 0.5
        sc.render.filepath = os.path.join(path, "%s_%s.png" % (gun.name, n))
        bpy.ops.render.render(write_still=True)


def main():
    manny = load("manny")
    hands = {s: Hand(manny, s) for s in "rl"}
    path = os.path.join(DATA, "renders")
    os.makedirs(path, exist_ok=True)
    store = json.load(open(POSES)) if os.path.exists(POSES) else {}
    idles = {}
    bones = manny["bones"]
    idx = {b["name"]: i for i, b in enumerate(bones)}
    for pose in ("rifle", "pistol"):
        P = load("pose_" + pose)
        m = np.eye(4)
        i = idx["hand_r"]
        while i >= 0:
            l = P.get(bones[i]["name"], bones[i]["local"])
            m = aff(qmat(l[3:7]), l[:3]) @ m
            i = bones[i]["parent"]
        idles[pose] = (m[:3, :3] @ hands["r"].F, m[:3, :3] @ hands["r"].N)
        print("idle", pose, [np.round(x, 2) for x in idles[pose]])
    for name in [a for a in ARGS[1:] if a in ALL] or ([] if "--render" in ARGS else ALL):
        gun = Gun(name)
        store.setdefault(name, {})
        posed = {}
        for side, spec in specs(gun, idles["pistol" if name == "Sidearm" else "rifle"]).items():
            fit = Fit(hands[side], gun, spec)
            score, x = fit.run()
            _, parts, g, W = fit.loss(x, True)
            store[name][side] = {"x": [round(float(q), 4) for q in x], "wrist": W.tolist(), "score": round(float(score), 3)}
            posed[side] = (g, hands[side].t)
            print("FIT", name, side, "score %.2f" % score, {k: round(q, 2) for k, q in parts.items()}, "wrist", np.round(x[:6], 1).tolist(), flush=True)
        render(gun, posed, path)
        if os.path.exists(POSES):
            store = {**json.load(open(POSES)), name: store[name]}
        with open(POSES, "w") as f:
            json.dump(store, f, indent=1)
    compile_poses(hands, store, None)


main()
