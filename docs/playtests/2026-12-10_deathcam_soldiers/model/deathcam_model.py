"""Offline model of AShieldbreakCharacter::UpdateDeathCamera (main 73a39b0) vs the sb.DeathCamClearSoldiers fix.

A model, not the engine: world = flat floor, no walls; the ECC_Camera sphere sweep (r 20) is approximated as the first
point along Pivot->Wanted whose distance to a live soldier's capsule axis is <= 20 + capsule radius. Soldiers are the
default ACharacter capsule (r 34, half height 88) standing on the floor. The body's pelvis lies on the floor (z 20).
"Inside" uses the self-test's every-frame rule: eye within capsule + 10 cm.
"""
import math, sys

R, HH = 34.0, 88.0
PIVOT = (0.0, 0.0, 20.0 + 40.0)
BACK, UP = 280.0, 140.0
SIDE_YAWS = [180.0, 135.0, -135.0, 90.0, -90.0, 0.0]
MARGIN, LOOKAHEAD = 25.0, 0.06


def sub(a, b): return (a[0] - b[0], a[1] - b[1], a[2] - b[2])
def add(a, b): return (a[0] + b[0], a[1] + b[1], a[2] + b[2])
def mul(a, s): return (a[0] * s, a[1] * s, a[2] * s)
def dist(a, b): return math.sqrt(sum((x - y) ** 2 for x, y in zip(a, b)))


def inside_capsule(p, centre, radius, half):
    o = sub(p, centre)
    z = max(0.0, abs(o[2]) - (half - radius))
    return o[0] ** 2 + o[1] ** 2 + z * z < radius * radius


def axis_dist(p, centre):
    o = sub(p, centre)
    z = max(0.0, abs(o[2]) - (HH - R))
    return math.sqrt(o[0] ** 2 + o[1] ** 2 + z * z)  # distance to the capsule's axis segment


def candidate(side):
    if side >= len(SIDE_YAWS):
        return add(PIVOT, (0.0, 0.0, BACK))
    yaw = math.radians(SIDE_YAWS[side])
    return add(PIVOT, (math.cos(yaw) * BACK, math.sin(yaw) * BACK, UP - 40.0))


def sweep(start, end, soldiers):
    n = 400
    for i in range(n + 1):
        p = add(start, mul(sub(end, start), i / n))
        if any(axis_dist(p, c) <= R + 20.0 for c, _ in soldiers):
            return add(start, mul(sub(end, start), max(0, i - 1) / n))
    return end


def inside_soldier(p, soldiers, fixed):
    if not fixed:
        return None
    for c, v in soldiers:
        for ahead in (0.0, 0.5, 1.0):
            cc = add(c, mul(v, LOOKAHEAD * ahead))
            if inside_capsule(p, cc, R + MARGIN, HH + MARGIN):
                return cc[2] + HH + MARGIN + 1.0
    return None


def update(cam, side, dt, soldiers, fixed):
    full = dist(PIVOT, candidate(0))

    # Fixed: soldiers standing over the body (pivot inside capsule + sweep radius) are ignored by the sweep.
    swept = [(c, v) for c, v in soldiers if not (fixed and inside_capsule(PIVOT, c, R + 20.0, HH + 20.0))]

    def clearance(s):
        loc = sweep(PIVOT, candidate(s), swept)
        if inside_soldier(loc, soldiers, fixed) is not None:
            return 0.0, loc
        return dist(PIVOT, loc), loc

    desired = candidate(0)
    best = -1.0
    if side >= 0:
        best, desired = clearance(side)
    if best < full * 0.8:
        best = -1.0
        for s in range(len(SIDE_YAWS) + 1):
            c, loc = clearance(s)
            if c > best + 1.0:
                best, desired, side = c, loc, s
            if c >= full * 0.95:
                break
    snap = dt <= 0 or dist(cam, PIVOT) < 90.0
    if snap:
        loc = desired
    else:
        a = min(max(dt * 5.0, 0.0), 1.0)
        loc = add(cam, mul(sub(desired, cam), a))
    top = inside_soldier(loc, soldiers, fixed)
    if top is not None:
        loc = desired
        top = inside_soldier(loc, soldiers, fixed)
        if top is not None:
            loc = (loc[0], loc[1], top)
    return loc, side


def run(scenario, fps, fixed, camera_first, stop_at=None):
    dt = 1.0 / fps
    cam, side = update(PIVOT, -1, 0.0, [], fixed)
    for _ in range(int(1.2 * fps)):  # settle with nobody around
        cam, side = update(cam, side, dt, [], fixed)
    start, vel = scenario(cam)
    pos = start
    inside = 0
    closest = 1e9
    for frame in range(int(2.0 * fps)):
        if stop_at is not None and math.hypot(pos[0] - PIVOT[0], pos[1] - PIVOT[1]) <= stop_at:
            vel = (0.0, 0.0, 0.0)  # stands over the body
        if camera_first:  # the body ticks, then the soldier moves, then the frame renders
            cam, side = update(cam, side, dt, [(pos, vel)], fixed)
            pos = add(pos, mul(vel, dt))
        else:             # the soldier moves first, then the body ticks
            pos = add(pos, mul(vel, dt))
            cam, side = update(cam, side, dt, [(pos, vel)], fixed)
        if inside_capsule(cam, pos, R + 10.0, HH + 10.0):
            inside += 1
    return inside, dist(cam, PIVOT), cam[2] - PIVOT[2]


SCENARIOS = {
    # The self-test step: a soldier walks across the settled camera spot at walk speed (660).
    "walk across the camera spot (660)": lambda cam: ((cam[0], cam[1] - 260.0, 88.0), (0.0, 660.0, 0.0)),
    # The killer runs up to the body from behind the camera, along the camera's line (sprint 1020).
    "run at the body through the camera (1020)": lambda cam: ((cam[0] - 300.0, cam[1], 88.0), (1020.0, 0.0, 0.0)),
    # A soldier crosses diagonally at a sprint.
    "sprint across diagonally (1020)": lambda cam: ((cam[0] - 200.0, cam[1] - 200.0, 88.0), (721.0, 721.0, 0.0)),
    # The killer walks through the camera onto the body and stands over it (every side's sweep starts inside them).
    "walks onto the body and stands over it (660)": lambda cam: ((cam[0] - 150.0, cam[1], 88.0), (660.0, 0.0, 0.0)),
}

if __name__ == "__main__":
    print("frames with the eye inside a living soldier (capsule + 10 cm) over 2 s")
    print(f"{'scenario':44s} {'fps':>4s} {'order':>13s} {'old':>4s} {'fixed':>5s}")
    print("(old 'stands over it' counts are not capped here; the self-test stops recording at 20 reports)")
    for name, sc in SCENARIOS.items():
        for fps in (30, 60, 130):
            for camera_first in (False, True):
                stop = 15.0 if "stands" in name else None
                old, _, _ = run(sc, fps, False, camera_first, stop)
                new, d, h = run(sc, fps, True, camera_first, stop)
                order = "camera first" if camera_first else "soldier first"
                print(f"{name:44s} {fps:4d} {order:>13s} {old:4d} {new:5d}   fixed cam ends {d:5.0f} cm from pivot, {h:4.0f} up")
