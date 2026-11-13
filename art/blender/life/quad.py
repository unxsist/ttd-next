"""Four-legged animals: sculpts in a bind pose with bone tags, the quadruped rig and its movement.

Like the people: an SDF sculpt whose parts know their bones (common.Field.skin), a numpy skeleton, clips as lists of
poses. The body is three bones along the back (hips, spine, chest), the neck two and the head (the poll is placed, the
neck follows by IK, so a head can go down to the grass or up to look), two for the tail, one per ear, and three per leg:
upper, lower and foot. A leg's top joint may slide a little under the hide and gives way when the leg is at full
stretch, which stands in for the shoulder blade and the thigh a real animal swings.

Hooves are placed and the legs follow, so planted hooves are planted exactly (rig.foot_slide measures it).

Front is -Y, up +Z, +X the animal's left. Legs: fl, fr, hl, hr.
"""
import math
import random

import numpy as np

from common import Field, Frame, INDEX, sdf
from rig import align, bump, ik2, rot, rx, ry, rz, smooth, sway, wave

I3 = np.eye(3)
LEGS = ("fl", "fr", "hl", "hr")
QUAD_BONES = ["hips", "spine", "chest", "neck0", "neck1", "head", "ear_l", "ear_r", "tail0", "tail1"] + [f"{l}_{s}" for l in LEGS for s in ("up", "low", "foot")]


def _sm(x):
    x = np.clip(x, 0.0, 1.0)
    return x * x * (3 - 2 * x)


def body_skin(y_hips, y_chest):
    """Hips, spine and chest by position along the back."""
    mid = (y_hips + y_chest) / 2

    def fn(P):
        y = P[:, 1]
        h = _sm((y - mid) / (y_hips - mid) * 0.9 - 0.05)
        c = _sm((mid - y) / (mid - y_chest) * 0.9 - 0.05)
        return {"hips": h, "chest": c, "spine": np.clip(1.0 - h - c, 0.0, 1.0)}
    return fn


def chain_skin(pts, names, soft=0.22):
    """Bones along a polyline (neck, tail). names[i] owns the stretch from pts[i] to pts[i + 1], so len(pts) = len(names) + 1; the first is
    usually the body bone the chain grows from, with a first point inside the body. Neighbours blend over `soft` of a segment."""
    pts = np.array([np.asarray(p, np.float32) for p in pts])
    seg = np.diff(pts, axis=0)
    ln = np.linalg.norm(seg, axis=1)
    cum = np.concatenate([[0.0], np.cumsum(ln)])

    def fn(P):
        best = np.full(len(P), 1e9, np.float32)
        s = np.zeros(len(P), np.float32)
        for i in range(len(seg)):
            t = np.clip(((P - pts[i]) @ seg[i]) / (ln[i] ** 2), 0.0, 1.0)
            d = np.linalg.norm(P - (pts[i] + t[:, None] * seg[i]), axis=1)
            better = d < best
            best = np.where(better, d, best)
            s = np.where(better, cum[i] + t * ln[i], s)
        out = {}
        for i, nm in enumerate(names):
            w = np.ones(len(P), np.float32)
            if i > 0:
                w = w * _sm((s - cum[i]) / (2 * soft * ln[i]) + 0.5)
            if i < len(names) - 1:
                w = w * (1.0 - _sm((s - cum[i + 1]) / (2 * soft * ln[i + 1]) + 0.5))
            out[nm] = out.get(nm, 0.0) + w
        return out
    return fn


def head_frame(poll, muzzle, roll=0.0):
    """A frame whose origin is the poll and whose -Y axis runs to the muzzle."""
    poll, muzzle = np.asarray(poll, float), np.asarray(muzzle, float)
    d = muzzle - poll
    y = -d / np.linalg.norm(d)
    x = np.cross(y, np.array([0.0, 0.0, 1.0]))
    x = x / np.linalg.norm(x)
    z = np.cross(x, y)
    return Frame((0, 0, 0), poll, np.stack([x, y, z], 1) @ ry(roll))


def _leg(F, name, pts, radii, paint, bulge=True):
    """A bind-pose leg: pts = root, mid joint, fetlock, hoof point on the ground; radii at the four. Tags upper, lower and foot."""
    root, mid, fet, hoof = [np.asarray(p, float) for p in pts]
    F.skin = name + "_up"
    F.cap(root, mid, radii[0], radii[1], paint, k=0.07)
    F.skin = name + "_low"
    if bulge:
        F.ell(mid, (radii[1] * 1.22, radii[1] * 1.3, radii[1] * 1.25), paint, k=0.02)
    F.cap(mid, fet, radii[1], radii[2], paint, k=0.035)
    F.skin = name + "_foot"
    F.cap(fet, hoof + np.array([0.0, 0.0, radii[3] * 0.72]), radii[2], radii[3], paint, k=0.03)


# ---------------------------------------------------------------- cattle

def sculpt_cow(seed=1, dark="cow_black", voxel=0.0075, udder=True, horns=True, k_size=1.0):
    """A dairy cow standing square, head carried a little above the back. Returns (high poly, info)."""
    F = Field(seed)
    nz = sdf.Noise(seed * 13 + 5)
    off = np.array([seed * 1.7, seed * 0.9, seed * 2.3], np.float32)

    def patches(P):
        v = nz.fbm(P * 1.15 + off, 3) + 0.22 * nz.fbm(P * 3.6 + off, 2)
        return np.where(v > -0.03, INDEX[dark], INDEX["cow_white"]).astype(np.int32)

    def leg_paint(P):
        o = patches(P)
        o[P[:, 2] < 0.46] = INDEX["cow_white"]
        o[P[:, 2] < 0.085] = INDEX["hoof"]
        return o

    F.skin = body_skin(0.62, -0.46)
    F.ell((0, 0.08, 0.98), (0.335, 0.64, 0.37), patches)
    F.ell((0, -0.44, 0.97), (0.27, 0.36, 0.40), patches, k=0.08)
    F.ell((0, 0.66, 1.04), (0.295, 0.33, 0.35), patches, k=0.08)
    F.cap((0, -0.56, 1.335), (0, 0.92, 1.36), 0.065, 0.06, patches, k=0.07)                 # the topline
    F.ell((0, -0.74, 0.80), (0.10, 0.17, 0.15), patches, k=0.07)                             # brisket
    for s in (-1, 1):
        F.ell((0.200 * s, 0.50, 1.30), (0.050, 0.085, 0.045), patches, k=0.09)               # hook bones
        F.ell((0.105 * s, 0.955, 1.215), (0.045, 0.05, 0.06), patches, k=0.07)               # pin bones
        F.ell((0.225 * s, -0.50, 1.04), (0.10, 0.20, 0.27), patches, k=0.05)                 # shoulder blades
        F.ell((0.215 * s, 0.62, 1.00), (0.13, 0.22, 0.26), patches, k=0.06)                  # the thigh under the hide
    if udder:
        F.ell((0, 0.50, 0.63), (0.15, 0.20, 0.125), "cow_pink", k=0.025)
    base, poll = np.array([0.0, -0.62, 1.04]), np.array([0.0, -1.20, 1.30])
    muz = poll + np.array([0.0, -0.33, -0.375])
    mid = (base + poll) / 2 + np.array([0.0, 0.0, 0.03])
    F.skin = chain_skin([base + (base - mid) * 0.7, base, mid, poll], ["chest", "neck0", "neck1"])
    F.cap(base + np.array([0, 0.06, 0.06]), poll + np.array([0, 0.06, -0.04]), 0.215, 0.135, patches, k=0.09)
    F.cap(base + np.array([0, -0.02, -0.14]), poll + np.array([0, 0.02, -0.13]), 0.13, 0.08, patches, k=0.07)      # dewlap
    Hf = head_frame(poll, muz)
    L = 0.50

    def head(Q):
        d = sdf.capsule(Q, (0, 0.0, -0.02), (0, -L + 0.08, -0.035), 0.118, 0.080)
        d = sdf.smin(d, sdf.ellipsoid(Q, (0, -0.07, 0.035), (0.115, 0.13, 0.06)), 0.04)
        d = sdf.smin(d, sdf.capsule(Q, (0, -0.06, -0.10), (0, -L + 0.14, -0.09), 0.075, 0.05), 0.04)
        d = sdf.smin(d, sdf.ellipsoid(Q, (0, -L + 0.055, -0.04), (0.088, 0.07, 0.072)), 0.03)
        for s in (-1, 1):
            d = sdf.smax(d, -sdf.ellipsoid(Q, (0.105 * s, -0.17, 0.02), (0.03, 0.045, 0.03)), 0.02)
        return d

    def head_paint(Q):
        o = np.full(len(Q), INDEX[dark], np.int32)
        o[(np.abs(Q[:, 0]) < 0.045 + 0.02 * np.sin(Q[:, 1] * 14.0)) & (Q[:, 2] > -0.05)] = INDEX["cow_white"]
        o[Q[:, 1] < -L + 0.115] = INDEX["cow_pink"]
        return o
    F.skin = "head"
    F.local(head, (-0.2, -L - 0.05, -0.22), (0.2, 0.14, 0.16), head_paint, k=0.05, frame=Hf)
    ears = {}
    for s, e in ((1, "l"), (-1, "r")):
        if horns:
            F.skin = "head"
            F.cap((0.085 * s, 0.045, 0.075), (0.175 * s, 0.015, 0.175), 0.024, 0.010, "horn", k=0.01, frame=Hf)
        F.skin = "ear_" + e
        F.ell((0.185 * s, 0.035, 0.02), (0.085, 0.03, 0.05), dark, k=0.015, frame=Hf, R=ry(-18 * s))
        ears[e] = Hf.w((0.11 * s, 0.035, 0.02))
    J = {"hips": (0, 0.62, 1.10), "spine": (0, 0.06, 1.10), "chest": (0, -0.46, 1.08), "neck0": base, "neck1": mid, "poll": poll, "muzzle": muz,
         "ear_l": ears["l"], "ear_r": ears["r"]}
    for s, e in ((1, "l"), (-1, "r")):
        f = [(0.21 * s, -0.50, 0.92), (0.195 * s, -0.50, 0.50), (0.195 * s, -0.495, 0.13), (0.195 * s, -0.51, 0.0)]
        h = [(0.215 * s, 0.60, 0.98), (0.205 * s, 0.82, 0.53), (0.205 * s, 0.765, 0.13), (0.205 * s, 0.75, 0.0)]
        _leg(F, "f" + e, f, (0.115, 0.066, 0.047, 0.064), leg_paint)
        _leg(F, "h" + e, h, (0.16, 0.068, 0.048, 0.064), leg_paint)
        for nm, pts in (("f" + e, f), ("h" + e, h)):
            J[nm + "_root"], J[nm + "_mid"], J[nm + "_fet"], J[nm + "_hoof"] = pts
            J[nm + "_toe"] = (pts[3][0], pts[3][1] - 0.075, 0.0)
    t0, t1, t2 = np.array([0, 0.97, 1.30]), np.array([0.0, 1.07, 0.92]), np.array([0.0, 1.07, 0.50])
    F.skin = chain_skin([t0 + np.array([0, -0.15, 0.05]), t0, t1, t2], ["hips", "tail0", "tail1"], soft=0.3)
    F.cap(t0, t1, 0.032, 0.022, patches, k=0.03)
    F.cap(t1, t2, 0.022, 0.016, patches, k=0.0)
    F.ell(t2 + np.array([0, 0, -0.07]), (0.04, 0.04, 0.10), "cow_white", k=0.01)
    J.update(tail0=t0, tail1=t1, tail2=t2 + np.array([0, 0, -0.15]))
    F.add(lambda P: P[:, 2], (-3, -3, -1), (3, 3, 0.0), "hoof", cut=True)
    high = F.mesh(voxel, name="cow_high", scale=k_size, drop=0.02, shift=(0.0, -0.22))
    return high, {"field": F, "joints": {k: F.to_mesh(np.asarray(v, float)) for k, v in J.items()}, "neck_up": 1.0}


# ---------------------------------------------------------------- the rig

class Quad:
    def __init__(self, joints, slide=(0.34, 0.30), extra_bones=()):
        self.J = {k: np.asarray(v, float) for k, v in joints.items()}
        J = self.J
        self.len = {l: (np.linalg.norm(J[l + "_mid"] - J[l + "_root"]), np.linalg.norm(J[l + "_fet"] - J[l + "_mid"])) for l in LEGS}
        self.neck = (np.linalg.norm(J["neck1"] - J["neck0"]), np.linalg.norm(J["poll"] - J["neck1"]))
        self.k = (J["hips"][2]) / 1.10 if "k" not in joints else joints["k"]
        self.slide = {"f": slide[0], "h": slide[1]}
        self.extra = list(extra_bones)
        self.reach_err = 0.0
        self.last = {}

    def solve(self, p):
        """pose -> {bone: (R, t)}. Keys: body_R, body_off, spine, chest (relative), poll (world point), head (extra rotation), head_dir (unit vector
        poll -> muzzle, world), ear_l / ear_r, tail0 / tail1 (relative), and per leg {"fet": point, "R": hoof rotation}."""
        J = self.J
        T = {}

        def put(b, R, rest_head, new_head):
            T[b] = (R, np.asarray(new_head) - R @ rest_head)

        Rh = p.get("body_R", I3)
        hips = J["hips"] + np.asarray(p.get("body_off", (0, 0, 0)), float)
        put("hips", Rh, J["hips"], hips)
        Rs = Rh @ p.get("spine", I3)
        sp = hips + Rh @ (J["spine"] - J["hips"])
        put("spine", Rs, J["spine"], sp)
        Rc = Rs @ p.get("chest", I3)
        ch = sp + Rs @ (J["chest"] - J["spine"])
        put("chest", Rc, J["chest"], ch)
        # neck and head: the poll is placed
        n0 = ch + Rc @ (J["neck0"] - J["chest"])
        poll_rest = ch + Rc @ (J["poll"] - J["chest"])
        poll = np.asarray(p.get("poll", poll_rest), float)
        n1, poll = ik2(n0, poll, self.neck[0], self.neck[1], np.asarray(p.get("neck_pole", (0.0, 0.3, 1.0)), float))
        R0 = align(Rc @ (J["neck1"] - J["neck0"]), n1 - n0) @ Rc
        R1 = align(R0 @ (J["poll"] - J["neck1"]), poll - n1) @ R0
        hd = p.get("head_dir")
        Rhd = (align(R1 @ (J["muzzle"] - J["poll"]), hd) @ R1 if hd is not None else R1) @ p.get("head", I3)
        put("neck0", R0, J["neck0"], n0)
        put("neck1", R1, J["neck1"], n1)
        put("head", Rhd, J["poll"], poll)
        for e in "lr":
            put("ear_" + e, Rhd @ p.get("ear_" + e, I3), J["ear_" + e], poll + Rhd @ (J["ear_" + e] - J["poll"]))
        Rt0 = Rh @ p.get("tail0", I3)
        t0 = hips + Rh @ (J["tail0"] - J["hips"])
        put("tail0", Rt0, J["tail0"], t0)
        put("tail1", Rt0 @ p.get("tail1", I3), J["tail1"], t0 + Rt0 @ (J["tail1"] - J["tail0"]))
        self.last = {"hips": hips, "chest": ch, "poll": poll, "Rc": Rc, "Rh": Rh}
        for l in LEGS:
            Rb, origin, pivot = (Rc, ch, J["chest"]) if l[0] == "f" else (Rh, hips, J["hips"])
            lg = p.get(l, {})
            fet = np.asarray(lg.get("fet", J[l + "_fet"]), float)
            root = origin + Rb @ (J[l + "_root"] - pivot)
            # the top joint goes a little way with the leg, and gives when the leg is at full stretch
            root = root + np.array([0.0, ((fet[1] - root[1]) - (J[l + "_fet"][1] - J[l + "_root"][1])) * self.slide[l[0]], 0.0])
            L = self.len[l][0] + self.len[l][1]
            v = root - fet
            d = np.linalg.norm(v)
            if d > L * 0.992:
                root = fet + v / d * L * 0.992
            pole = np.array([0.0, -1.0, 0.25]) if l[0] == "f" else np.array([0.0, 1.0, 0.15])
            mid, fet2 = ik2(root, fet, self.len[l][0], self.len[l][1], Rb @ pole)
            self.reach_err = max(self.reach_err, float(np.linalg.norm(fet2 - fet)))
            Ru = align(Rb @ (J[l + "_mid"] - J[l + "_root"]), mid - root) @ Rb
            Rl = align(Ru @ (J[l + "_fet"] - J[l + "_mid"]), fet2 - mid) @ Ru
            put(l + "_up", Ru, J[l + "_root"], root)
            put(l + "_low", Rl, J[l + "_mid"], mid)
            put(l + "_foot", lg.get("R", I3), J[l + "_fet"], fet2)
        for b in self.extra:
            T[b] = p.get(b, (I3, np.zeros(3)))
        return T

    def planted(self, l, dy=0.0, dx=0.0, pitch=0.0, lift=0.0):
        """A leg entry: the hoof moved by (dx, dy) on the ground from where it stands at rest, raised by lift, pitched about its toe (degrees, heel up)."""
        J = self.J
        fet = J[l + "_fet"] + np.array([dx, dy, lift])
        if abs(pitch) < 1e-6:
            return {"fet": fet, "R": I3}
        R = rx(pitch)                       # +pitch about X lifts the heel of a hoof that points to -Y
        kt = J[l + "_toe"] - J[l + "_fet"]
        return {"fet": fet + kt - R @ kt, "R": R}


# ---------------------------------------------------------------- gaits

GAITS = {
    # phase of each leg's footfall, share of the cycle on the ground
    "walk": dict(phase={"hl": 0.0, "fl": 0.25, "hr": 0.5, "fr": 0.75}, duty=0.64),
    "trot": dict(phase={"hl": 0.0, "fr": 0.02, "hr": 0.5, "fl": 0.52}, duty=0.42),
}


def gait(Q, n, stride, kind="walk", lift=0.085, breakover=32.0, bob=0.012, nod=0.030, head=None, sway_deg=1.6, tail=14.0, seed=0, head_low=0.0):
    """A walking or trotting loop of n frames covering `stride` metres. head: None (carried, nodding with the forelegs) or a fn(u) -> poll offset."""
    G = GAITS[kind]
    S = G["duty"]
    k = Q.k
    J = Q.J
    trot = kind == "trot"

    def hoof(l, psi):
        if psi < S:
            y = stride * (psi - S / 2)
            late = (psi - S * 0.80) / (S * 0.20)
            return Q.planted(l, dy=y, pitch=breakover * smooth(late) ** 1.3 if late > 0 else 0.0)
        u = (psi - S) / (1 - S)
        a = Q.planted(l, dy=stride * (S / 2 - 1e-6), pitch=breakover)
        y0, y1 = stride * S / 2, -stride * S / 2
        h = u * u * (3 - 2 * u)
        y = y0 + (y1 - y0) * h
        z = lift * k * math.sin(math.pi * u) ** 1.25 * (1.5 if trot else 1.0)
        pitch = breakover * (1 - smooth(u * 2.2)) + (48.0 if l[0] == "h" else 58.0) * math.sin(math.pi * min(u * 1.15, 1.0)) ** 1.5 * (1 - smooth((u - 0.7) / 0.3))
        b = Q.planted(l, dy=y, pitch=pitch, lift=z)
        w = smooth(u * 5.0)                                  # leave the ground where the stance ended
        return {"fet": a["fet"] * (1 - w) + b["fet"] * w, "R": b["R"]}

    def frame(f):
        u = f / n
        beats = 4 * math.pi * u
        off = np.array([0.008 * k * math.sin(2 * math.pi * u + 0.6), 0.0, -bob * k * (1.0 + math.cos(beats - (0.4 if not trot else 0.0)))])
        p = {"body_off": off, "body_R": rz(sway_deg * 0.5 * math.sin(2 * math.pi * u)) @ ry(1.2 * math.sin(2 * math.pi * u + 0.5)) @ rx(0.5 * math.sin(beats)),
             "spine": rz(-sway_deg * math.sin(2 * math.pi * u)), "chest": rz(-sway_deg * math.sin(2 * math.pi * u)),
             "tail0": ry(tail * math.sin(2 * math.pi * u + 1.0)) @ rx(3.0 * math.sin(beats)), "tail1": ry(tail * 1.2 * math.sin(2 * math.pi * u + 0.4))}
        for l in LEGS:
            p[l] = hoof(l, (u - G["phase"][l]) % 1.0)
        Q.solve(p)
        base = Q.last["chest"] + Q.last["Rc"] @ (J["poll"] - J["chest"])
        dn = nod * k * math.cos(beats - 1.9) if not trot else 0.012 * k * math.cos(beats)
        p["poll"] = base + np.array([0.012 * k * math.sin(2 * math.pi * u), 0.0, dn - head_low * k]) + (head(u) if head else 0.0)
        p["head"] = rx(-2.5 * math.cos(beats - 1.6))
        p["ear_l"] = ry(10.0 * bump(u, 0.31, 0.02, 0.01, 0.04))
        p["ear_r"] = ry(-12.0 * bump(u, 0.74, 0.02, 0.01, 0.05))
        return p

    return [frame(f) for f in range(n)]


def graze(Q, n, seed=0, reach=0.46, steps=2, tail=22.0, nose=(0.25, -0.42, -1.0)):
    """Head down in the grass: the muzzle works across an arc, tears with small jerks, a foreleg and a hind leg take a step and come back,
    ears flick, the tail swishes at flies."""
    r = np.random.RandomState(seed * 5 + 1)
    k = Q.k
    J = Q.J
    tears = sorted(r.uniform(0, 1, max(4, n // 38)))
    st = [(r.uniform(0.05, 0.45), r.uniform(0.55, 0.92), LEGS[i % 2] if i % 2 == 0 else LEGS[2 + (i // 2) % 2], r.uniform(0.16, 0.26)) for i in range(steps)]
    st[0] = (st[0][0], st[0][1], "fl" if r.rand() < 0.5 else "fr", st[0][3])
    ph = r.uniform(0, 1, 6)
    flick = [(r.uniform(0, 1), "l" if r.rand() < 0.5 else "r") for _ in range(max(3, n // 60))]
    swish = [r.uniform(0, 1) for _ in range(max(2, n // 80))]

    def frame(f):
        u = f / n
        jerk = sum(bump(u, t, 0.012, 0.004, 0.03) for t in tears)
        arc = math.sin(2 * math.pi * (u + ph[0]))
        p = {"body_off": np.array([0.012 * k * sway(u, seed + 2), 0.008 * k * sway(u, seed + 3) - 0.02 * k, -0.012 * k]),
             "body_R": rx(1.5) @ rz(1.0 * sway(u, seed + 4)), "spine": rz(2.0 * arc), "chest": rz(3.0 * arc) @ rx(1.5)}
        for t0, t1, l, d in st:
            g = bump(u, t0, 0.035, t1 - t0, 0.035)
            a = (u - t0) % 1.0
            b = (u - t1 - 0.035) % 1.0
            air = math.sin(math.pi * a / 0.035) if a < 0.035 else (math.sin(math.pi * b / 0.035) if b < 0.035 else 0.0)
            p[l] = Q.planted(l, dy=-d * k * g, lift=0.05 * k * air, pitch=18.0 * air)
        for l in LEGS:
            p.setdefault(l, Q.planted(l))
        Q.solve(p)
        ch = Q.last["chest"]
        x = (0.22 * arc + 0.04 * sway(u, seed + 5)) * k
        fwd = (J["chest"][1] - J["poll"][1]) * (0.78 + 0.07 * math.cos(2 * math.pi * (u + ph[1])))          # how far ahead of the chest the poll works
        poll = np.array([x, ch[1] - fwd, J["hips"][2] * (reach + 0.03 * jerk + 0.018 * sway(u, seed + 6))])
        p["poll"] = poll + np.array([0.0, 0.02 * k * jerk, 0.0])
        d = np.array([nose[0] * arc, nose[1] - 0.10 * jerk, nose[2]])
        p["head_dir"] = d / np.linalg.norm(d)
        p["head"] = rz(8.0 * arc) @ rx(6.0 * jerk)
        p["neck_pole"] = (0.0, 0.6, 1.0)
        for t, e in flick:
            g = bump(u, t, 0.012, 0.006, 0.03)
            p["ear_" + e] = p.get("ear_" + e, I3) @ ry((1 if e == "l" else -1) * 26.0 * g) @ rx(-14.0 * g)
        sw = sum(bump(u, t, 0.03, 0.01, 0.05) * (1 if i % 2 else -1) for i, t in enumerate(swish))
        p["tail0"] = ry(tail * sw + 5.0 * sway(u, seed + 7)) @ rx(-6.0 * abs(sw))
        p["tail1"] = ry(tail * 1.6 * sw + 8.0 * sway(u + 0.06, seed + 7))
        return p

    return [frame(f) for f in range(n)]


def stand(Q, n, seed=0, head_up=0.10, looks=2, tail=18.0, chew=True):
    """Standing with the head up: looks round, chews, shifts its weight, flicks ears and tail."""
    r = np.random.RandomState(seed * 3 + 2)
    k = Q.k
    J = Q.J
    lk = [(r.uniform(0, 1), r.uniform(0.04, 0.07), r.uniform(0.08, 0.2), r.uniform(-0.30, 0.30), r.uniform(-0.03, 0.06)) for _ in range(looks)]
    flick = [(r.uniform(0, 1), "l" if r.rand() < 0.5 else "r") for _ in range(max(3, n // 50))]
    swish = [r.uniform(0, 1) for _ in range(max(2, n // 70))]
    shift_at = r.uniform(0.1, 0.5)
    rest_leg = "hl" if r.rand() < 0.5 else "hr"
    chews = max(2, round(n / 30 * 1.25))

    def frame(f):
        u = f / n
        s = bump(u, shift_at, 0.06, 0.4, 0.06)
        br = wave(u, max(1, round(n / 30 / 3.5)))
        sx = sum(bump(u, t, ri, ho, ri) * a for t, ri, ho, a, _ in lk)
        sz = sum(bump(u, t, ri, ho, ri) * b for t, ri, ho, _, b in lk)
        side = 1 if rest_leg == "hl" else -1
        p = {"body_off": np.array([-0.022 * k * s * side + 0.006 * k * sway(u, seed + 1), 0.006 * k * sway(u, seed + 2), -0.006 * k + 0.003 * k * br]),
             "body_R": ry(-1.6 * s * side) @ rz(0.8 * sway(u, seed + 3)), "spine": rz(3.0 * sx), "chest": rz(5.0 * sx) @ rx(-0.4 * br)}
        p[rest_leg] = Q.planted(rest_leg, pitch=20.0 * s, dy=-0.03 * k * s)             # a hind leg rested on its toe
        for l in LEGS:
            p.setdefault(l, Q.planted(l))
        Q.solve(p)
        base = Q.last["chest"] + Q.last["Rc"] @ (J["poll"] - J["chest"])
        cw = wave(u, chews) if chew else 0.0
        p["poll"] = base + np.array([sx * 0.9 * k, 0.05 * k * abs(sx), (head_up + sz) * k + 0.004 * k * cw])
        p["head"] = rz(38.0 * sx) @ rx(2.0 * cw - 20.0 * sz) @ ry(3.0 * cw)
        for t, e in flick:
            g = bump(u, t, 0.012, 0.006, 0.03)
            p["ear_" + e] = p.get("ear_" + e, I3) @ ry((1 if e == "l" else -1) * 28.0 * g) @ rx(-12.0 * g)
        sw = sum(bump(u, t, 0.03, 0.01, 0.05) * (1 if i % 2 else -1) for i, t in enumerate(swish))
        p["tail0"] = ry(tail * sw + 4.0 * sway(u, seed + 7)) @ rx(-5.0 * abs(sw))
        p["tail1"] = ry(tail * 1.5 * sw + 7.0 * sway(u + 0.06, seed + 7))
        return p

    return [frame(f) for f in range(n)]
