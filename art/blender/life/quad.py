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
QUAD_BONES = (["hips", "spine", "chest", "neck0", "neck1", "head", "ear_l", "ear_r", "tail0", "tail1"] + [f"{l}_{s}" for l in LEGS for s in ("up", "low", "foot")]
              + ["fl_sh", "fr_sh", "hl_th", "hr_th"])       # shoulder (blade and upper arm) and thigh: the masses a leg moves under the hide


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


def limb_skin(bone, body, z_top, z_low, share):
    """The masses a limb moves under the hide (shoulder and upper arm, the quarter): the body's bones above, more and more `bone` further down."""
    def fn(P):
        t = _sm((z_top - P[:, 2]) / (z_top - z_low)) * share
        out = {b: w * (1.0 - t) for b, w in body(P).items()}
        out[bone] = t
        return out
    return fn


def below(z_top, z_low, most=1.0):
    """Softness that grows downwards: 0 at z_top, `most` at z_low (a tail, the feather on a leg)."""
    def fn(P):
        return np.clip((z_top - P[:, 2]) / (z_top - z_low), 0.0, 1.0) * most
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

def pied(seed, dark, zc=0.95):
    """A pied coat laid round the body, not through it: patches in (along the back, round the girth), so they wrap the sides as hide does. More
    colour along the back, white under the belly (which is also where the wrap closes). Returns the paint fn."""
    nz = sdf.Noise(seed * 13 + 5)
    off = np.array([seed * 1.7, seed * 0.9, seed * 2.3], np.float32)

    def fn(P):
        th = np.arctan2(P[:, 0], P[:, 2] - zc)
        q = np.stack([P[:, 1] * 1.25, th * 0.62, np.zeros(len(P))], 1).astype(np.float32) + off
        v = nz.fbm(q, 3) + 0.28 * nz.fbm(q * 3.1 + 7.0, 2)
        v = v + 0.14 * np.cos(th) - 0.45 * np.clip((np.abs(th) - 2.25) / 0.5, 0.0, 1.0)
        return np.where(v > -0.02, INDEX[dark], INDEX["cow_white"]).astype(np.int32)
    return fn


def cow_trunk(F, paint, frame=None, thighs=True):
    """The trunk of a dairy cow as it is seen from above and behind: the spine a ridge above the ribs, a paunch wider than anything over it,
    hook bones wide and angular, the rump a flat table from hooks to pins."""
    fr = {} if frame is None else {"frame": frame}
    F.ell((0, 0.06, 0.93), (0.35, 0.62, 0.345), paint, **fr)                                # the barrel
    F.ell((0, -0.44, 0.95), (0.255, 0.35, 0.37), paint, k=0.08, **fr)                       # chest
    F.ell((0, 0.66, 1.00), (0.27, 0.33, 0.30), paint, k=0.08, **fr)                         # hindquarters
    F.cap((0, -0.56, 1.305), (0, 0.52, 1.322), 0.05, 0.048, paint, k=0.05, **fr)            # the chine
    F.box((0, 0.74, 1.262), (0.195, 0.25, 0.068), 0.06, paint, k=0.05, **fr)                # the rump
    F.cap((0, 0.86, 1.325), (0, 1.0, 1.30), 0.045, 0.04, paint, k=0.04, **fr)               # tail head
    F.ell((0, -0.74, 0.80), (0.10, 0.17, 0.15), paint, k=0.07, **fr)                        # brisket
    for s in (-1, 1):
        F.ell((0.235 * s, 0.50, 1.288), (0.06, 0.095, 0.042), paint, k=0.07, **fr)          # hook bones: corners of the rump, not knobs
        F.ell((0.125 * s, 0.985, 1.245), (0.05, 0.055, 0.06), paint, k=0.06, **fr)          # pin bones
        F.ell((0.215 * s, -0.50, 1.05), (0.085, 0.19, 0.27), paint, k=0.05, **fr)           # shoulder blades
        if thighs:
            F.ell((0.22 * s, 0.64, 0.98), (0.12, 0.21, 0.27), paint, k=0.06, **fr)          # the thigh under the hide
    F.ell((0, 0.50, 0.63), (0.15, 0.20, 0.125), "cow_pink", k=0.025, **fr)                  # udder


def sculpt_cow(seed=1, dark="cow_black", voxel=0.0075, udder=True, horns=True, k_size=1.0):
    """A dairy cow standing square, head carried a little above the back. Returns (high poly, info)."""
    F = Field(seed)
    patches = pied(seed, dark)

    def leg_paint(P):
        o = patches(P)
        o[P[:, 2] < 0.46] = INDEX["cow_white"]
        o[P[:, 2] < 0.085] = INDEX["hoof"]
        return o

    F.skin = body_skin(0.62, -0.46)
    cow_trunk(F, patches)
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
    def __init__(self, joints, slide=(0.34, 0.30), extra_bones=(), poles=None):
        self.J = {k: np.asarray(v, float) for k, v in joints.items()}
        J = self.J
        self.len = {l: (np.linalg.norm(J[l + "_mid"] - J[l + "_root"]), np.linalg.norm(J[l + "_fet"] - J[l + "_mid"])) for l in LEGS}
        self.neck = (np.linalg.norm(J["neck1"] - J["neck0"]), np.linalg.norm(J["poll"] - J["neck1"]))
        self.k = (J["hips"][2]) / 1.10 if "k" not in joints else joints["k"]
        self.slide = {"f": slide[0], "h": slide[1]}
        # which way a leg's middle joint points: a hoofed animal's knee forward and its hock back; a dog's foreleg bends at the elbow, back
        self.poles = {"f": np.array([0.0, -1.0, 0.25]), "h": np.array([0.0, 1.0, 0.15])}
        for k_, v_ in (poles or {}).items():
            self.poles[k_] = np.asarray(v_, float)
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
            pole = Rb @ self.poles[l[0]] if lg.get("pole") is None else np.asarray(lg["pole"], float)       # a folded leg may point its joint elsewhere
            mid, fet2 = ik2(root, fet, self.len[l][0], self.len[l][1], pole)
            self.reach_err = max(self.reach_err, float(np.linalg.norm(fet2 - fet)))
            Ru = align(Rb @ (J[l + "_mid"] - J[l + "_root"]), mid - root) @ Rb
            Rl = align(Ru @ (J[l + "_fet"] - J[l + "_mid"]), fet2 - mid) @ Ru
            put(l + "_up", Ru, J[l + "_root"], root)
            put(l + "_low", Rl, J[l + "_mid"], mid)
            put(l + "_foot", lg.get("R", I3), J[l + "_fet"], fet2)
            # shoulder or thigh: turns about its top (the blade's top, the hip joint) so that its lower end goes with the leg's top joint
            up = l + ("_sh" if l[0] == "f" else "_th")
            if l + "_top" in J:
                top = origin + Rb @ (J[l + "_top"] - pivot)
                Rs_ = align(Rb @ (J[l + "_root"] - J[l + "_top"]), root - top) @ Rb
                put(up, Rs_, J[l + "_top"], top)
            else:
                T[up] = T["chest" if l[0] == "f" else "hips"]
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


def gait(Q, n, stride, kind="walk", lift=0.085, breakover=32.0, bob=0.012, nod=0.030, head=None, sway_deg=1.6, tail=14.0, seed=0, head_low=0.0,
         lean=0.0, into=0.0, head_fwd=0.0, nose=None):
    """A walking or trotting loop of n frames covering `stride` metres. head: None (carried, nodding with the forelegs) or a fn(u) -> poll offset.
    lean (degrees) and into (metres, for a standard animal): a horse in draught leans into its collar: the body tips forward and stands ahead of
    its feet, so the legs slope back and push. head_low, head_fwd: where the poll is carried against its rest place; nose: the way the head points
    (poll to muzzle), for a neck stretched into the work instead of arched."""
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
        off = np.array([0.008 * k * math.sin(2 * math.pi * u + 0.6), -into * k, -bob * k * (1.0 + math.cos(beats - (0.4 if not trot else 0.0))) - 0.35 * into * k])
        p = {"body_off": off, "body_R": rz(sway_deg * 0.5 * math.sin(2 * math.pi * u)) @ ry(1.2 * math.sin(2 * math.pi * u + 0.5)) @ rx(0.5 * math.sin(beats) + lean),
             "spine": rz(-sway_deg * math.sin(2 * math.pi * u)), "chest": rz(-sway_deg * math.sin(2 * math.pi * u)),
             "tail0": ry(tail * math.sin(2 * math.pi * u + 1.0)) @ rx(3.0 * math.sin(beats)), "tail1": ry(tail * 1.2 * math.sin(2 * math.pi * u + 0.4))}
        for l in LEGS:
            p[l] = hoof(l, (u - G["phase"][l]) % 1.0)
        Q.solve(p)
        base = Q.last["chest"] + Q.last["Rc"] @ (J["poll"] - J["chest"])
        dn = nod * k * math.cos(beats - 1.9) if not trot else 0.012 * k * math.cos(beats)
        p["poll"] = base + np.array([0.012 * k * math.sin(2 * math.pi * u), -head_fwd * k, dn - head_low * k]) + (head(u) if head else 0.0)
        p["head"] = rx(-2.5 * math.cos(beats - 1.6))
        if nose is not None:
            d = np.asarray(nose, float)
            p["head_dir"] = d / np.linalg.norm(d)
        p["ear_l"] = ry(10.0 * bump(u, 0.31, 0.02, 0.01, 0.04))
        p["ear_r"] = ry(-12.0 * bump(u, 0.74, 0.02, 0.01, 0.05))
        return p

    return [frame(f) for f in range(n)]


def graze(Q, n, seed=0, reach=0.46, steps=2, tail=22.0, nose=(0.25, -0.42, -1.0), pitch=1.5, drop=0.012):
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
        p = {"body_off": np.array([0.012 * k * sway(u, seed + 2), 0.008 * k * sway(u, seed + 3) - 0.02 * k, -drop * k]),
             "body_R": rx(pitch) @ rz(1.0 * sway(u, seed + 4)), "spine": rz(2.0 * arc), "chest": rz(3.0 * arc) @ rx(pitch)}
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


# ---------------------------------------------------------------- more animals, all standing square for the rig

def _finish(F, J, voxel, name, scale=1.0, drop=0.02, shift=(0.0, 0.0)):
    F.add(lambda P: P[:, 2], (-3, -3, -1), (3, 3, 0.0), "hoof", cut=True)
    high = F.mesh(voxel, name=name, scale=scale, drop=drop, shift=shift)
    return high, {"field": F, "joints": {k: F.to_mesh(np.asarray(v, float)) for k, v in J.items()}}


def _legs(F, J, fore, hind, radii_f, radii_h, paint, toe=0.06, bulge=True):
    for s, e in ((1, "l"), (-1, "r")):
        f = [(p[0] * s, p[1], p[2]) for p in fore]
        h = [(p[0] * s, p[1], p[2]) for p in hind]
        _leg(F, "f" + e, f, radii_f, paint, bulge)
        _leg(F, "h" + e, h, radii_h, paint, bulge)
        for nm, pts in (("f" + e, f), ("h" + e, h)):
            J[nm + "_root"], J[nm + "_mid"], J[nm + "_fet"], J[nm + "_hoof"] = pts
            J[nm + "_toe"] = (pts[3][0], pts[3][1] - toe, 0.0)


def sculpt_sheep(seed=1, voxel=0.005, face="sheep_face", wool_paint="wool", lying=False):
    """A sheep in its fleece, dark face and legs. In full wool a sheep is a box with the corners off: a level back, straight sides, a square
    rump; the fleece is locks a few centimetres across, not lumps. lying: down on its brisket, legs folded under the wool, head up (bound so:
    only neck, head, ears and tail move, and the flanks breathe)."""
    F = Field(seed)
    wool = dict(cloth=0.013, cloth_f=(24.0, 24.0, 24.0))
    dz = -0.36 if lying else 0.0
    Bf = Frame((0, 0, 0), (0.0, 0.0, dz), ry(7.0 if lying else 0.0))
    F.skin = body_skin(0.30, -0.26)
    F.box((0, 0.03, 0.615), (0.205, 0.40, 0.205), 0.13, wool_paint, frame=Bf, **wool)
    F.ell((0, 0.31, 0.63), (0.222, 0.20, 0.232), wool_paint, k=0.05, frame=Bf, **wool)
    F.ell((0, -0.29, 0.65), (0.198, 0.20, 0.225), wool_paint, k=0.05, frame=Bf, **wool)
    base, poll = np.array([0.0, -0.34, 0.68 + dz]), np.array([0.0, -0.56, 0.86 + dz * 0.86])
    muz = poll + np.array([0.0, -0.21, -0.17])
    mid = (base + poll) / 2 + np.array([0.0, 0.0, 0.02])
    F.skin = chain_skin([base + (base - mid) * 0.8, base, mid, poll], ["chest", "neck0", "neck1"])
    F.cap(base, poll + np.array([0, 0.05, -0.03]), 0.15, 0.10, wool_paint, k=0.06, **wool)
    Hf = head_frame(poll, muz)
    L = 0.27

    def head(Q):
        d = sdf.capsule(Q, (0, 0.0, -0.01), (0, -L + 0.045, -0.02), 0.072, 0.046)
        return sdf.smin(d, sdf.ellipsoid(Q, (0, -0.05, 0.02), (0.066, 0.08, 0.04)), 0.025)
    F.skin = "head"
    F.local(head, (-0.12, -L - 0.03, -0.1), (0.12, 0.09, 0.1), face, k=0.02, frame=Hf)
    F.ell((0, 0.02, 0.045), (0.07, 0.065, 0.04), wool_paint, k=0.02, frame=Hf, cloth=0.012, cloth_f=(14.0, 14.0, 14.0))
    ears = {}
    for s, e in ((1, "l"), (-1, "r")):
        F.skin = "ear_" + e
        F.ell((0.095 * s, 0.01, 0.0), (0.05, 0.02, 0.028), face, k=0.01, frame=Hf, R=ry(-22 * s))
        ears[e] = Hf.w((0.06 * s, 0.01, 0.0))
    J = {"hips": Bf.w((0, 0.30, 0.66)), "spine": Bf.w((0, 0.02, 0.66)), "chest": Bf.w((0, -0.26, 0.66)), "neck0": base, "neck1": mid, "poll": poll, "muzzle": muz,
         "ear_l": ears["l"], "ear_r": ears["r"]}
    if lying:
        F.skin = "chest"
        for s in (-1, 1):               # the knees of the folded forelegs show under the wool in front
            F.cap((0.10 * s, -0.36, 0.085), (0.11 * s, -0.50, 0.05), 0.045, 0.032, face, k=0.02)
            F.cap((0.11 * s, -0.50, 0.05), (0.10 * s, -0.40, 0.035), 0.032, 0.028, face, k=0.015)
        F.skin = "hips"
        F.cap((0.20, 0.30, 0.07), (0.25, 0.10, 0.045), 0.045, 0.03, face, k=0.02)                       # a hind foot out to the side she lies on
        for s, e in ((1, "l"), (-1, "r")):          # the legs are not moved: joints only, so the rig is whole
            for nm, y in (("f" + e, -0.26), ("h" + e, 0.30)):
                J[nm + "_root"], J[nm + "_mid"], J[nm + "_fet"], J[nm + "_hoof"], J[nm + "_toe"] = (0.12 * s, y, 0.22), (0.12 * s, y - 0.01, 0.14), (0.12 * s, y, 0.06), (0.12 * s, y, 0.0), (0.12 * s, y - 0.04, 0.0)
    else:
        _legs(F, J, [(0.125, -0.26, 0.46), (0.125, -0.26, 0.25), (0.125, -0.255, 0.075), (0.125, -0.265, 0.0)],
              [(0.135, 0.30, 0.47), (0.135, 0.37, 0.27), (0.135, 0.335, 0.075), (0.135, 0.325, 0.0)], (0.07, 0.040, 0.031, 0.040), (0.08, 0.042, 0.031, 0.040), face, toe=0.04, bulge=False)
    t0, t1, t2 = Bf.w((0, 0.44, 0.66)), Bf.w((0, 0.49, 0.56)), Bf.w((0, 0.50, 0.47))
    F.skin = chain_skin([t0 + np.array([0, -0.1, 0.0]), t0, t1, t2], ["hips", "tail0", "tail1"], soft=0.3)
    F.cap(t0, t2, 0.05, 0.035, wool_paint, k=0.03, **wool)
    J.update(tail0=t0, tail1=t1, tail2=t2)
    return _finish(F, J, voxel, "sheep_high", drop=0.012, shift=(0.0, -0.10))


DOG_POLES = {"f": (0.0, 1.0, 0.2)}          # a dog's foreleg bends at the elbow, which points back


def sculpt_dog(seed=1, voxel=0.0034, coat="cow_black", white="cow_white"):
    """A farm collie, 0.52 m at the withers: a deep chest and a tucked-up loin, a broad flat skull with a blunt muzzle half the head's length,
    ears pricked with their tips tipped forward, a rough coat with a ruff round the neck and breeches behind the thighs, a long low tail with an
    upward turn at its end. Black with the white collar, chest, blaze, socks and tail tip of the working sheepdog.
    The legs are a dog's: the foreleg runs shoulder joint, elbow, wrist; the hind leg stifle, hock, paw (rig it with poles=DOG_POLES)."""
    F = Field(seed)
    fur = dict(cloth=0.006, cloth_f=(34.0, 12.0, 34.0))             # the lie of a rough coat: along the body
    body = body_skin(0.26, -0.15)

    def coat_paint(P):
        o = np.full(len(P), INDEX[coat], np.int32)
        y, z = P[:, 1], P[:, 2]
        o[(y < -0.225 + 0.02 * np.sin(z * 40.0)) & (z < 0.46)] = INDEX[white]                         # chest
        o[np.abs(y + 0.215 - 0.45 * (z - 0.42)) < 0.036 + 0.01 * np.sin(z * 60.0)] = INDEX[white]     # the collar, up over the shoulders
        return o

    F.skin = body
    F.ell((0, -0.13, 0.405), (0.092, 0.17, 0.135), coat_paint, **fur)                                 # the chest, deep to the elbows
    F.ell((0, 0.06, 0.42), (0.085, 0.20, 0.108), coat_paint, k=0.04, **fur)                           # ribs
    F.ell((0, 0.21, 0.425), (0.072, 0.13, 0.088), coat_paint, k=0.04, **fur)                          # the loin, tucked up
    F.ell((0, 0.29, 0.42), (0.088, 0.105, 0.105), coat_paint, k=0.04, **fur)                          # croup
    F.cap((0, -0.20, 0.495), (0, 0.30, 0.48), 0.04, 0.04, coat_paint, k=0.04, **fur)                  # the back: withers to croup
    base, poll = np.array([0.0, -0.23, 0.47]), np.array([0.0, -0.37, 0.625])
    mid = (base + poll) / 2 + np.array([0, 0, 0.01])
    F.skin = chain_skin([base + (base - mid) * 0.8, base, mid, poll], ["chest", "neck0", "neck1"])
    F.cap(base + np.array([0, 0.02, 0.0]), poll + np.array([0, 0.035, -0.03]), 0.105, 0.070, coat_paint, k=0.04, cloth=0.009, cloth_f=(30.0, 30.0, 12.0))     # neck and ruff
    muz = poll + np.array([0.0, -0.205, -0.055])
    Hf = head_frame(poll, muz)

    def head(Q):
        d = sdf.ellipsoid(Q, (0, -0.045, -0.004), (0.058, 0.066, 0.050))                              # a broad, flat skull
        d = sdf.smin(d, sdf.capsule(Q, (0, -0.09, -0.02), (0, -0.185, -0.03), 0.034, 0.025), 0.02)    # the muzzle: half the head, blunt
        d = sdf.smin(d, sdf.ellipsoid(Q, (0, -0.105, -0.045), (0.03, 0.06, 0.022)), 0.015)            # the jaw under it
        d = sdf.smin(d, sdf.ellipsoid(Q, (0, -0.203, -0.022), (0.017, 0.014, 0.014)), 0.006)          # the nose
        for s in (-1, 1):
            d = sdf.smin(d, sdf.ellipsoid(Q, (0.040 * s, -0.035, -0.02), (0.022, 0.035, 0.032)), 0.02)          # cheeks
            d = sdf.smax(d, -sdf.ellipsoid(Q, (0.037 * s, -0.088, 0.016), (0.012, 0.016, 0.010)), 0.006)        # the eyes, under the stop
        return d

    def head_paint(Q):
        o = np.full(len(Q), INDEX[coat], np.int32)
        x, y, z = np.abs(Q[:, 0]), Q[:, 1], Q[:, 2]
        o[(x < 0.010 + 0.25 * np.clip(-y - 0.085, 0.0, 0.1)) & (z > -0.03)] = INDEX[white]              # a blaze, widening over the muzzle
        o[(y < -0.115) & (z < 0.0)] = INDEX[white]
        o[y < -0.192] = INDEX["black"]
        o[(np.abs(x - 0.037) < 0.011) & (np.abs(y + 0.088) < 0.013) & (z > 0.0)] = INDEX["eye"]
        return o
    F.skin = "head"
    F.local(head, (-0.09, -0.24, -0.09), (0.09, 0.05, 0.09), head_paint, k=0.02, frame=Hf)
    ears = {}
    for s, e in ((1, "l"), (-1, "r")):
        F.skin = "ear_" + e
        F.cap((0.045 * s, 0.0, 0.035), (0.062 * s, -0.012, 0.085), 0.022, 0.012, coat, k=0.008, frame=Hf)
        F.cap((0.062 * s, -0.012, 0.085), (0.058 * s, -0.046, 0.090), 0.012, 0.006, coat, k=0.004, frame=Hf)        # the tip, tipped forward
        ears[e] = Hf.w((0.045 * s, 0.0, 0.035))
    J = {"hips": (0, 0.26, 0.45), "spine": (0, 0.05, 0.45), "chest": (0, -0.15, 0.45), "neck0": base, "neck1": mid, "poll": poll, "muzzle": muz,
         "ear_l": ears["l"], "ear_r": ears["r"]}

    def sock(zw):
        def fn(P):
            o = np.full(len(P), INDEX[coat], np.int32)
            o[P[:, 2] < zw + 0.012 * np.sin(P[:, 0] * 90.0)] = INDEX[white]
            return o
        return fn
    for s, e in ((1, "l"), (-1, "r")):
        fs, el, wr = np.array([0.068 * s, -0.215, 0.385]), np.array([0.066 * s, -0.165, 0.275]), np.array([0.064 * s, -0.172, 0.085])
        F.skin = limb_skin("f" + e + "_sh", body, 0.50, 0.33, 0.6)
        F.ell((0.072 * s, -0.19, 0.40), (0.035, 0.07, 0.10), coat_paint, k=0.03, **fur)                       # shoulder
        F.skin = "f" + e + "_up"
        F.cap(fs, el, 0.044, 0.034, coat_paint, k=0.04, **fur)                                                  # upper arm, inside the chest's outline
        F.skin = "f" + e + "_low"
        F.cap(el, wr, 0.031, 0.021, sock(0.20), k=0.03)                                                         # forearm
        F.ell((0.064 * s, -0.146, 0.19), (0.011, 0.02, 0.075), sock(0.20), k=0.012, cloth=0.006, cloth_f=(40.0, 40.0, 8.0))     # the feathering behind it
        F.skin = "f" + e + "_foot"
        F.cap(wr, (0.064 * s, -0.182, 0.03), 0.021, 0.024, white, k=0.02)
        F.ell((0.064 * s, -0.20, 0.022), (0.026, 0.04, 0.022), white, k=0.015)                                  # paw
        J["f" + e + "_top"], J["f" + e + "_root"], J["f" + e + "_mid"], J["f" + e + "_fet"] = (0.05 * s, -0.17, 0.50), fs, el, wr
        J["f" + e + "_hoof"], J["f" + e + "_toe"] = (0.064 * s, -0.19, 0.0), (0.064 * s, -0.238, 0.0)
        hp, st, hk, pw = np.array([0.065 * s, 0.27, 0.40]), np.array([0.078 * s, 0.20, 0.275]), np.array([0.072 * s, 0.335, 0.13]), np.array([0.072 * s, 0.325, 0.045])
        F.skin = limb_skin("h" + e + "_th", body, 0.46, 0.27, 0.7)
        F.ell((0.075 * s, 0.245, 0.34), (0.05, 0.09, 0.11), coat_paint, k=0.03, R=rx(-25), **fur)             # the thigh
        F.ell((0.062 * s, 0.335, 0.31), (0.03, 0.035, 0.09), coat_paint, k=0.02, cloth=0.008, cloth_f=(40.0, 40.0, 8.0))        # breeches
        F.skin = "h" + e + "_up"
        F.cap(st, hk, 0.045, 0.021, coat_paint, k=0.035, **fur)
        F.skin = "h" + e + "_low"
        F.cap(hk, pw, 0.021, 0.02, sock(0.10), k=0.02)
        F.skin = "h" + e + "_foot"
        F.ell((0.072 * s, 0.305, 0.022), (0.025, 0.04, 0.022), white, k=0.015)
        J["h" + e + "_top"], J["h" + e + "_root"], J["h" + e + "_mid"], J["h" + e + "_fet"] = hp, st, hk, pw
        J["h" + e + "_hoof"], J["h" + e + "_toe"] = (0.072 * s, 0.305, 0.0), (0.072 * s, 0.258, 0.0)
    t0, t1, t2, t3 = np.array([0, 0.375, 0.455]), np.array([0, 0.455, 0.33]), np.array([0, 0.52, 0.225]), np.array([0, 0.57, 0.245])
    F.skin = chain_skin([t0 + np.array([0, -0.08, 0.0]), t0, t1, t3], ["hips", "tail0", "tail1"], soft=0.3)
    F.soft = ("tail", below(0.44, 0.22, 0.8))
    brush = dict(cloth=0.008, cloth_f=(34.0, 34.0, 10.0))

    def tail_paint(P):
        o = np.full(len(P), INDEX[coat], np.int32)
        o[P[:, 1] > 0.512] = INDEX[white]
        return o
    F.cap(t0, t1, 0.028, 0.042, coat, k=0.02, **brush)
    F.cap(t1, t2, 0.042, 0.038, tail_paint, k=0.02, **brush)
    F.cap(t2, t3, 0.036, 0.018, tail_paint, k=0.015, **brush)                                               # the upward turn at its end
    F.soft = None
    J.update(tail0=t0, tail1=t1, tail2=t3)
    return _finish(F, J, voxel, "dog_high", drop=0.006, shift=(0.0, 0.0))


def sit_dog(Q, n, seed=0):
    """A dog sitting: haunches down, forelegs straight, head up and watching, the tail sweeping the ground now and then."""
    r = np.random.RandomState(seed + 5)
    k = Q.k
    J = Q.J
    lk = [(r.uniform(0, 1), 0.04, r.uniform(0.06, 0.16), r.uniform(-0.12, 0.12)) for _ in range(3)]
    wag = r.uniform(0.1, 0.6)
    out = []
    for f in range(n):
        u = f / n
        pant = wave(u, max(2, round(n / 30 * 2.2)))
        sx = sum(bump(u, t, ri, ho, ri) * a for t, ri, ho, a in lk)
        g = bump(u, wag, 0.03, 0.22, 0.05)
        # the haunches on the ground: the hips come right down and the back slopes up to shoulders that stay at standing height
        p = {"body_R": rx(-42.0), "body_off": np.array([0.0, -0.24 * k, -0.72 * k + 0.004 * k * pant]), "spine": rx(-3.0), "chest": rx(10.0 - 0.8 * pant)}
        for l in LEGS:
            p[l] = Q.planted(l, dy=(-0.50 * k if l[0] == "h" else 0.0), dx=((0.05 * k if l[1] == "l" else -0.05 * k) if l[0] == "h" else 0.0))
            if l[0] == "h":
                p[l]["pole"] = (0.5 if l[1] == "l" else -0.5, 0.1, 1.0)          # folded: the hock up beside the haunch, the paw on the ground under it
        Q.solve(p)
        base = Q.last["chest"] + Q.last["Rc"] @ (J["poll"] - J["chest"])
        p["poll"] = base + np.array([sx * k, 0.03 * k, 0.004 * k * pant])
        d = np.array([sx * 4.0, -1.0, -0.22])
        p["head_dir"] = d / np.linalg.norm(d)
        p["tail0"] = rx(35.0) @ ry(30.0 * g * wave(u, 14))
        p["tail1"] = ry(24.0 * g * wave(u, 14, 0.2))
        p["ear_l"] = ry(14.0 * bump(u, lk[0][0], 0.02, 0.02, 0.05))
        out.append(p)
    return out


# ---------------------------------------------------------------- lying down

def sculpt_cow_lying(seed=7, dark="cow_black", voxel=0.0075):
    """A cow lying on her brisket, forelegs folded under, head up: bound as she lies. Only neck, head, ears and tail are moved; the body breathes."""
    F = Field(seed)
    patches = pied(seed, dark, zc=0.35)

    def leg_paint(P):
        o = patches(P)
        o[P[:, 2] < 0.12] = INDEX["cow_white"]
        return o

    Bf = Frame((0, 0, 0), (0.0, 0.0, -0.60), ry(9))
    F.skin = body_skin(0.62, -0.46)
    cow_trunk(F, patches, frame=Bf, thighs=False)
    F.skin = "chest"
    for s in (-1, 1):
        for a, b, ra, rb in (((0.22 * s, -0.52, 0.36), (0.245 * s, -0.84, 0.10), 0.11, 0.062), ((0.245 * s, -0.84, 0.10), (0.21 * s, -0.56, 0.055), 0.062, 0.045),
                             ((0.21 * s, -0.56, 0.055), (0.20 * s, -0.47, 0.05), 0.045, 0.058)):
            F.cap(a, b, ra, rb, leg_paint, k=0.035)
    F.skin = "hips"
    for a, b, ra, rb in (((0.33, 0.58, 0.30), (0.47, 0.22, 0.10), 0.17, 0.07), ((0.47, 0.22, 0.10), (0.44, -0.10, 0.06), 0.07, 0.048), ((0.44, -0.10, 0.06), (0.43, -0.20, 0.055), 0.048, 0.06)):
        F.cap(a, b, ra, rb, leg_paint, k=0.035)
    base, poll = np.array([0.02, -0.66, 0.50]), np.array([0.10, -1.10, 0.86])
    muz = poll + np.array([0.08, -0.36, -0.34])
    mid = (base + poll) / 2 + np.array([0.0, 0.0, 0.03])
    F.skin = chain_skin([base + (base - mid) * 0.7, base, mid, poll], ["chest", "neck0", "neck1"])
    F.cap(base + np.array([0, 0.06, 0.04]), poll + np.array([0, 0.06, -0.04]), 0.215, 0.135, patches, k=0.09)
    F.cap(base + np.array([0, -0.02, -0.12]), poll + np.array([0, 0.02, -0.13]), 0.13, 0.08, patches, k=0.07)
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
        F.skin = "head"
        F.cap((0.085 * s, 0.045, 0.075), (0.175 * s, 0.015, 0.175), 0.024, 0.010, "horn", k=0.01, frame=Hf)
        F.skin = "ear_" + e
        F.ell((0.185 * s, 0.035, 0.02), (0.085, 0.03, 0.05), dark, k=0.015, frame=Hf, R=ry(-18 * s))
        ears[e] = Hf.w((0.11 * s, 0.035, 0.02))
    t0, t1, t2 = Bf.w((0, 0.95, 1.26)), np.array([0.10, 1.10, 0.07]), np.array([0.34, 0.98, 0.05])
    F.skin = chain_skin([t0 + np.array([0, -0.12, 0.04]), t0, t1, t2], ["hips", "tail0", "tail1"], soft=0.3)
    F.cap(t0, t1, 0.038, 0.028, patches, k=0.04)
    F.cap(t1, np.array([0.30, 1.00, 0.05]), 0.028, 0.024, patches, k=0.02)
    F.ell((0.36, 0.96, 0.045), (0.07, 0.045, 0.035), "cow_white", k=0.02)
    J = {"hips": Bf.w((0, 0.62, 1.10)), "spine": Bf.w((0, 0.06, 1.10)), "chest": Bf.w((0, -0.46, 1.08)), "neck0": base, "neck1": mid, "poll": poll, "muzzle": muz,
         "ear_l": ears["l"], "ear_r": ears["r"], "tail0": t0, "tail1": t1, "tail2": t2}
    for s, e in ((1, "l"), (-1, "r")):          # the legs are not moved: joints only so the rig is whole
        for nm, y in (("f" + e, -0.5), ("h" + e, 0.6)):
            J[nm + "_root"], J[nm + "_mid"], J[nm + "_fet"], J[nm + "_hoof"], J[nm + "_toe"] = (0.2 * s, y, 0.45), (0.2 * s, y - 0.02, 0.28), (0.2 * s, y, 0.10), (0.2 * s, y, 0.0), (0.2 * s, y - 0.05, 0.0)
    return _finish(F, J, voxel, "cow_lying_high", drop=0.02, shift=(0.0, -0.22))


def lie(Q, n, seed=0, tail=20.0):
    """Lying and chewing the cud: the jaw works, the flanks rise and fall, an ear turns, the head comes round to look, the tail flicks."""
    r = np.random.RandomState(seed * 9 + 4)
    k = Q.k
    J = Q.J
    lk = [(r.uniform(0, 1), 0.05, r.uniform(0.08, 0.2), r.uniform(-0.22, 0.22), r.uniform(-0.04, 0.05)) for _ in range(2)]
    flick = [(r.uniform(0, 1), "l" if r.rand() < 0.5 else "r") for _ in range(max(3, n // 50))]
    swish = [r.uniform(0, 1) for _ in range(max(2, n // 90))]
    chews = max(3, round(n / 30 * 1.2))
    pause = (r.uniform(0.2, 0.7), 0.16)
    out = []
    for f in range(n):
        u = f / n
        br = wave(u, max(1, round(n / 30 / 3.2)))
        chewing = 1.0 - bump(u, pause[0], 0.02, pause[1], 0.02)
        cw = wave(u, chews) * chewing
        sx = sum(bump(u, t, ri, ho, ri) * a for t, ri, ho, a, _ in lk)
        sz = sum(bump(u, t, ri, ho, ri) * b for t, ri, ho, _, b in lk)
        p = {"body_R": ry(0.5 * br), "spine": ry(0.7 * br) @ rx(0.3 * br), "chest": rx(-0.4 * br)}
        Q.solve(p)
        base = Q.last["chest"] + Q.last["Rc"] @ (J["poll"] - J["chest"])
        p["poll"] = base + np.array([sx * k, 0.03 * k * abs(sx), sz * k + 0.004 * k * cw])
        p["head"] = rz(40.0 * sx) @ ry(3.5 * cw) @ rx(2.5 * abs(cw) - 18.0 * sz)
        for t, e in flick:
            g = bump(u, t, 0.012, 0.006, 0.03)
            p["ear_" + e] = p.get("ear_" + e, I3) @ ry((1 if e == "l" else -1) * 26.0 * g) @ rx(-12.0 * g)
        sw = sum(bump(u, t, 0.025, 0.01, 0.05) for t in swish)
        p["tail0"] = rz(-tail * sw)
        p["tail1"] = rz(-tail * 1.5 * sw) @ rx(-10.0 * sw)
        out.append(p)
    return out
