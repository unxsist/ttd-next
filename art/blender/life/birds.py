"""Birds: the ones that fly over the fields (a rook and a starling) and the ones that walk and swim (a duck, a hen).

Same method as the rest of the life area: SDF sculpts whose parts know their bones, a small numpy rig, clips as poses.
A flying bird's origin is the middle of its body; a duck's is the waterline when it swims and the ground when it
walks (one mesh: each clip sets the body at its own height); a hen's is the ground.

Front is -Y, up +Z, +X the bird's left.
"""
import math

import numpy as np

from common import Field, INDEX, sdf
from rig import align, bump, ik2, rot, rx, ry, rz, smooth, sway, wave

I3 = np.eye(3)
BIRD_BONES = ["body", "head", "tail", "wing_l_in", "wing_l_out", "wing_r_in", "wing_r_out"]
FOWL_BONES = ["body", "neck", "head", "tail", "l_up", "l_low", "l_foot", "r_up", "r_low", "r_foot"]


def _sm(x):
    x = np.clip(x, 0.0, 1.0)
    return x * x * (3 - 2 * x)


# ---------------------------------------------------------------- flying birds

def sculpt_bird(kind="rook", voxel=None):
    """A bird with its wings spread flat, as the rig binds it. kind: "rook" (0.9 m across) or "starling" (0.38 m)."""
    rook = kind == "rook"
    k = 1.0 if rook else 0.42
    body_p, wing_p = ("bird_dark", "bird_dark") if rook else ("hair_dark", "bird_dark")
    F = Field(3)
    F.skin = "body"
    F.ell((0, 0.0, 0.0), (0.062, 0.165, 0.060), body_p)
    F.ell((0, -0.06, 0.005), (0.058, 0.10, 0.062), body_p, k=0.02)
    for s in (-1, 1):                                   # feet, tucked back in flight, under it on a perch
        F.cap((0.022 * s, 0.03, -0.045), (0.022 * s, 0.035, -0.085), 0.008, 0.007, "hoof")
        F.cap((0.022 * s, 0.05, -0.088), (0.022 * s, -0.01, -0.088), 0.007, 0.006, "hoof")
    F.skin = "head"
    F.ell((0, -0.185, 0.03), (0.040, 0.050, 0.040), body_p, k=0.015)
    F.cap((0, -0.225, 0.025), (0, -0.285 if rook else -0.265, 0.012), 0.016, 0.006, "horn" if rook else "beak", k=0.004)
    F.skin = "tail"
    for i, a in enumerate((-18, -6, 6, 18)):
        d = np.array([math.sin(math.radians(a)), math.cos(math.radians(a)), 0.0])
        F.box(np.array([0, 0.13, 0.005]) + d * 0.11, (0.026, 0.12 if rook else 0.085, 0.007), 0.006, wing_p, R=rz(-a), k=0.0)
    J = {"body": (0, 0, 0), "head": (0, -0.15, 0.02), "tail": (0, 0.13, 0.005)}
    for s, e in ((1, "l"), (-1, "r")):
        sh, wr, tip = np.array([0.05 * s, -0.045, 0.03]), np.array([0.25 * s, -0.035, 0.03]), np.array([0.46 * s, 0.03, 0.03])
        F.skin = "wing_%s_in" % e
        F.box((sh + wr) / 2 + np.array([0, 0.035, 0]), (0.115, 0.085, 0.008), 0.007, wing_p, k=0.012)
        F.skin = "wing_%s_out" % e
        n = 5 if rook else 3
        for i in range(n):                              # primaries, spread like fingers on a rook
            t = i / (n - 1)
            root = wr + np.array([0.0, 0.02 + 0.075 * t, 0.0])
            ang = (8.0 + 30.0 * t) * s
            d = np.array([math.cos(math.radians(ang)) * s, abs(math.sin(math.radians(ang))), 0.0])
            ln = 0.23 - 0.045 * t
            F.box(root + d * ln / 2, (ln / 2, 0.026, 0.0065), 0.006, wing_p, R=rz(math.degrees(math.atan2(d[1], d[0]))), k=0.0)
        J["wing_%s_in" % e], J["wing_%s_out" % e], J["tip_" + e] = sh, wr, tip
    high = F.mesh(voxel or 0.0036, name="bird_high", scale=k)
    return high, {"field": F, "joints": {kk: F.to_mesh(np.asarray(v, float)) for kk, v in J.items()}, "k": k}


class Bird:
    def __init__(self, joints, k=1.0):
        self.J = {kk: np.asarray(v, float) for kk, v in joints.items()}
        self.k = k
        self.reach_err = 0.0

    def solve(self, p):
        """Keys: body_R, body_off, head, tail (relative rotations), wing_l / wing_r = (inner rotation, outer rotation relative to the inner)."""
        J = self.J
        T = {}
        Rb = p.get("body_R", I3)
        b = J["body"] + np.asarray(p.get("body_off", (0, 0, 0)), float)
        T["body"] = (Rb, b - Rb @ J["body"])
        for nm in ("head", "tail"):
            R = Rb @ p.get(nm, I3)
            h = b + Rb @ (J[nm] - J["body"])
            T[nm] = (R, h - R @ J[nm])
        for e in "lr":
            Ri, Ro = p.get("wing_" + e, (I3, I3))
            R1 = Rb @ Ri
            sh = b + Rb @ (J["wing_%s_in" % e] - J["body"])
            T["wing_%s_in" % e] = (R1, sh - R1 @ J["wing_%s_in" % e])
            R2 = R1 @ Ro
            wr = sh + R1 @ (J["wing_%s_out" % e] - J["wing_%s_in" % e])
            T["wing_%s_out" % e] = (R2, wr - R2 @ J["wing_%s_out" % e])
        return T


def _wings(up_in, up_out, sweep=0.0, fold=0.0):
    """Wing rotations for both sides: degrees the inner wing is raised, the outer raised on top of that, both swept back, the outer folded back."""
    out = {}
    for s, e in ((1, "l"), (-1, "r")):
        out["wing_" + e] = (rz(s * sweep) @ ry(-s * up_in), rz(s * fold) @ ry(-s * up_out))
    return out


def fly(B, n, flaps=3, seed=0, amp=1.0):
    """Flapping flight: the inner wing leads, the hand follows a little late and bends on the way up; the body rises on the downstroke."""
    k = B.k
    out = []
    for f in range(n):
        u = f / n
        a = 2 * math.pi * flaps * u
        var = 1.0 + 0.12 * math.sin(2 * math.pi * u + seed)
        up_in = (6.0 + 36.0 * math.sin(a)) * amp * var
        lag = a - 0.9
        up_out = (20.0 * math.sin(lag) - 16.0 * max(0.0, math.cos(lag))) * amp
        p = {"body_off": np.array([0.0, 0.0, -0.016 * k * math.sin(a - 0.6) * amp]), "body_R": rx(-4.0 + 2.5 * math.sin(a - 0.4)) @ ry(1.5 * math.sin(2 * math.pi * u)),
             "head": rx(-2.0 * math.sin(a - 0.4)), "tail": rx(4.0 * math.sin(a))}
        p.update(_wings(up_in, up_out, sweep=6.0 + 5.0 * max(0.0, math.sin(a + 0.5))))
        out.append(p)
    return out


def whirr(B, n=30, beat=3, rest=6, seed=0):
    """A small bird's flight: wings beating as fast as thirty frames a second can show (a beat every `beat` frames: ten a second, a starling's
    own rate is eleven or twelve), in bursts with the wings shut to the body for `rest` frames between them, the bird rising on the burst and
    sinking through the pause. From any distance it is a flicker and a dip, which is what a starling is."""
    k = B.k
    out = []
    burst = n - rest
    for f in range(n):
        u = f / n
        if f < burst:
            a = 2 * math.pi * (f % beat) / beat + math.pi / 2
            lag = a - 0.9
            up_in = 4.0 + 44.0 * math.sin(a)
            up_out = 22.0 * math.sin(lag) - 16.0 * max(0.0, math.cos(lag))
            w = _wings(up_in, up_out, sweep=8.0 + 6.0 * max(0.0, math.sin(a + 0.5)))
            shut = 0.0
        else:
            g = (f - burst + 0.5) / rest
            shut = math.sin(math.pi * g) ** 0.6
            w = _wings(-6.0 * shut, -4.0 * shut, sweep=8.0 + 62.0 * shut, fold=12.0 * shut)
        rise = 0.035 * k * math.sin(2 * math.pi * (u - 0.5 * burst / n + 0.25))            # up through the burst, down through the pause
        p = {"body_off": np.array([0.0, 0.0, rise]), "body_R": rx(-5.0 + 6.0 * math.cos(2 * math.pi * (u - 0.5 * burst / n))) @ ry(1.5 * math.sin(2 * math.pi * u + seed)),
             "head": rx(2.0 * math.sin(2 * math.pi * u)), "tail": rx(6.0 * shut)}
        p.update(w)
        out.append(p)
    return out


def glide(B, n, seed=0):
    """Soaring: wings held a little above level, tips up, small corrections of bank and tail."""
    out = []
    for f in range(n):
        u = f / n
        bank = 4.0 * sway(u, seed + 1)
        p = {"body_R": ry(bank) @ rx(-3.0 + 1.5 * sway(u, seed + 2)), "body_off": np.array([0.0, 0.0, 0.01 * B.k * sway(u, seed + 3)]),
             "head": rz(8.0 * sway(u, seed + 4)) @ rx(4.0), "tail": rz(-bank * 1.5) @ rx(3.0 * sway(u, seed + 5))}
        p.update(_wings(7.0 + 2.0 * sway(u, seed + 6), 9.0 + 3.0 * sway(u, seed + 7), sweep=4.0))
        out.append(p)
    return out


def perch(B, n, seed=0):
    """On a ridge, a wire, a post: wings folded along the back, body up, the head never still; now and then the wings shuffle or the tail flicks.
    The feet are at z = 0."""
    r = np.random.RandomState(seed + 2)
    k = B.k
    looks = [(r.uniform(0, 1), 0.012, r.uniform(0.05, 0.15), r.uniform(-60, 60), r.uniform(-12, 12)) for _ in range(5)]
    shuffle = r.uniform(0.2, 0.8)
    out = []
    for f in range(n):
        u = f / n
        yaw = sum(bump(u, t, ri, ho, ri) * a for t, ri, ho, a, _ in looks)
        nod = sum(bump(u, t, ri, ho, ri) * b for t, ri, ho, _, b in looks)
        sh = bump(u, shuffle, 0.02, 0.02, 0.04)
        fl = bump(u, (shuffle + 0.4) % 1.0, 0.015, 0.01, 0.03)
        Rb = rx(-34.0 - 6.0 * sh)
        feet = Rb @ (np.array([0.0, 0.02, -0.095]) * k)          # the feet stay on the perch whatever the body does
        p = {"body_R": Rb, "body_off": np.array([0.0, -feet[1] + 0.02 * k, -feet[2]]), "head": rx(28.0 + nod) @ rz(yaw),
             "tail": rx(24.0 - 22.0 * fl)}
        p.update(_wings(-10.0 + 16.0 * sh, -4.0 * (1 - sh), sweep=80.0 - 26.0 * sh, fold=6.0 + 14.0 * sh))
        out.append(p)
    return out


# ---------------------------------------------------------------- ducks and hens

def _fowl_skin(base, head):
    base, head = np.asarray(base, np.float32), np.asarray(head, np.float32)
    ax = head - base
    ln = float(np.linalg.norm(ax))

    def fn(P):
        t = ((P - base) @ ax) / (ln * ln)
        a = _sm(t / 0.5 + 0.2)
        b = _sm((t - 0.78) / 0.3)
        return {"body": 1 - a, "neck": a * (1 - b), "head": a * b}
    return fn


def sculpt_fowl(kind="duck", voxel=None):
    """A mallard drake or a brown hen, standing on the ground as the rig binds it."""
    duck = kind == "duck"
    F = Field(5)
    if duck:
        def body_paint(P):
            o = np.full(len(P), INDEX["grey_light"], np.int32)
            o[P[:, 1] < -0.075] = INDEX["feather_brown"]
            o[P[:, 1] > 0.15] = INDEX["black"]
            o[(P[:, 1] > 0.21) & (P[:, 2] > 0.19)] = INDEX["feather_white"]
            return o
        zc = 0.150
        F.skin = "body"
        F.ell((0, 0.02, zc), (0.088, 0.195, 0.078), body_paint)
        F.ell((0, -0.115, zc + 0.015), (0.072, 0.085, 0.072), body_paint, k=0.03)
        for s in (-1, 1):
            F.ell((0.058 * s, 0.045, zc + 0.042), (0.034, 0.145, 0.045), "feather_brown", k=0.012)
        F.skin = "tail"
        F.cap((0, 0.16, zc + 0.025), (0, 0.275, zc + 0.085), 0.042, 0.012, body_paint, k=0.03)
        base, head = np.array([0, -0.145, zc + 0.055]), np.array([0, -0.20, zc + 0.19])
        F.skin = _fowl_skin(base, head)
        F.cap(base, np.array([0, -0.185, zc + 0.165]), 0.040, 0.030,
              lambda P: np.where(P[:, 2] > zc + 0.12, INDEX["duck_green"], np.where(P[:, 2] > zc + 0.098, INDEX["feather_white"], INDEX["feather_brown"])).astype(np.int32), k=0.02)
        F.skin = "head"
        F.ell((0, -0.205, zc + 0.192), (0.037, 0.047, 0.039), "duck_green", k=0.015)
        F.ell((0, -0.268, zc + 0.178), (0.019, 0.040, 0.011), "beak", k=0.006)
        hip, knee, ank, foot_len, leg_r, leg_p = (0.045, 0.03, 0.105), (0.047, 0.055, 0.062), (0.050, 0.03, 0.018), 0.060, 0.011, "beak"
        J = {"body": (0, 0.02, zc), "neck": base, "head": head, "tail": (0, 0.16, zc + 0.025)}
        k = 1.0
    else:
        def body_paint(P):
            return np.where((np.sin(P[:, 1] * 55.0 + P[:, 2] * 40.0) > 0.55), INDEX["brown"], INDEX["feather_brown"]).astype(np.int32)
        zc = 0.235
        F.skin = "body"
        F.ell((0, 0.0, zc), (0.085, 0.155, 0.095), body_paint, cloth=0.006, cloth_f=(30.0, 30.0, 30.0))
        F.ell((0, -0.07, zc + 0.02), (0.075, 0.09, 0.09), body_paint, k=0.03)
        for s in (-1, 1):
            F.ell((0.07 * s, 0.01, zc + 0.01), (0.03, 0.12, 0.065), "brown", k=0.012)
        F.skin = "tail"
        for i, a in enumerate((-22, 0, 22)):
            F.cap((0, 0.12, zc + 0.05), (0.06 * math.sin(math.radians(a)), 0.21, zc + 0.19), 0.045, 0.014, "brown", k=0.02)
        base, head = np.array([0, -0.10, zc + 0.07]), np.array([0, -0.15, zc + 0.20])
        F.skin = _fowl_skin(base, head)
        F.cap(base, np.array([0, -0.14, zc + 0.175]), 0.052, 0.032, body_paint, k=0.02)
        F.skin = "head"
        F.ell((0, -0.155, zc + 0.205), (0.030, 0.038, 0.032), "feather_brown", k=0.012)
        F.cap((0, -0.185, zc + 0.20), (0, -0.215, zc + 0.19), 0.011, 0.004, "beak", k=0.004)
        F.box((0, -0.15, zc + 0.243), (0.006, 0.030, 0.014), 0.005, "paint_red")            # the comb
        F.ell((0, -0.178, zc + 0.172), (0.007, 0.011, 0.018), "paint_red")                   # the wattles
        hip, knee, ank, foot_len, leg_r, leg_p = (0.045, 0.02, 0.165), (0.047, 0.045, 0.095), (0.050, 0.015, 0.018), 0.065, 0.008, "paint_yellow"
        J = {"body": (0, 0.0, zc), "neck": base, "head": head, "tail": (0, 0.12, zc + 0.05)}
        k = 1.0
    for s, e in ((1, "l"), (-1, "r")):
        h, kn, an = [np.array([p[0] * s, p[1], p[2]]) for p in (hip, knee, ank)]
        F.skin = e + "_up"
        F.cap(h, kn, leg_r * 2.2, leg_r * 1.2, body_paint if not duck else "grey_light", k=0.01)
        F.skin = e + "_low"
        F.cap(kn, an, leg_r, leg_r * 0.9, leg_p)
        F.skin = e + "_foot"
        toe = an + np.array([0.0, -foot_len, -0.010])
        for a in (-28, 0, 28):
            F.cap(an + np.array([0, 0, -0.008]), an + np.array([math.sin(math.radians(a)) * foot_len, -math.cos(math.radians(a)) * foot_len, -0.010]), leg_r * 0.8, leg_r * 0.6, leg_p)
        if duck:
            F.ell(an + np.array([0.0, -foot_len * 0.55, -0.011]), (foot_len * 0.42, foot_len * 0.5, 0.004), leg_p)
        J[e + "_hip"], J[e + "_knee"], J[e + "_ankle"], J[e + "_toe"] = h, kn, an, np.array([an[0], an[1] - foot_len, 0.0])
    F.add(lambda P: P[:, 2], (-1, -1, -1), (1, 1, 0.0), leg_p, cut=True)
    high = F.mesh(voxel or 0.0028, name=kind + "_high", drop=0.003)
    return high, {"field": F, "joints": {kk: F.to_mesh(np.asarray(v, float)) for kk, v in J.items()}, "k": k}


class Fowl:
    def __init__(self, joints, k=1.0):
        self.J = {kk: np.asarray(v, float) for kk, v in joints.items()}
        J = self.J
        self.k = k
        self.len = {e: (np.linalg.norm(J[e + "_knee"] - J[e + "_hip"]), np.linalg.norm(J[e + "_ankle"] - J[e + "_knee"])) for e in "lr"}
        self.reach_err = 0.0

    def solve(self, p):
        """Keys: body_R, body_off, neck, head, tail (relative), leg l / r = {"ankle": point, "R": foot rotation}."""
        J = self.J
        T = {}
        Rb = p.get("body_R", I3)
        b = J["body"] + np.asarray(p.get("body_off", (0, 0, 0)), float)
        T["body"] = (Rb, b - Rb @ J["body"])
        Rn = Rb @ p.get("neck", I3)
        nb = b + Rb @ (J["neck"] - J["body"])
        T["neck"] = (Rn, nb - Rn @ J["neck"])
        Rh = Rn @ p.get("head", I3)
        hd = nb + Rn @ (J["head"] - J["neck"])
        T["head"] = (Rh, hd - Rh @ J["head"])
        Rt = Rb @ p.get("tail", I3)
        T["tail"] = (Rt, b + Rb @ (J["tail"] - J["body"]) - Rt @ J["tail"])
        for e in "lr":
            hip = b + Rb @ (J[e + "_hip"] - J["body"])
            lg = p.get(e, {})
            ank = np.asarray(lg.get("ankle", J[e + "_ankle"]), float)
            knee, ank2 = ik2(hip, ank, self.len[e][0], self.len[e][1], Rb @ np.array([0.0, 1.0, 0.1]))
            self.reach_err = max(self.reach_err, float(np.linalg.norm(ank2 - ank)))
            Ru = align(Rb @ (J[e + "_knee"] - J[e + "_hip"]), knee - hip) @ Rb
            Rl = align(Ru @ (J[e + "_ankle"] - J[e + "_knee"]), ank2 - knee) @ Ru
            T[e + "_up"] = (Ru, hip - Ru @ J[e + "_hip"])
            T[e + "_low"] = (Rl, knee - Rl @ J[e + "_knee"])
            Rf = lg.get("R", I3)
            T[e + "_foot"] = (Rf, ank2 - Rf @ J[e + "_ankle"])
        return T

    def foot(self, e, dy=0.0, lift=0.0, pitch=0.0, dx=0.0):
        J = self.J
        a = J[e + "_ankle"] + np.array([dx, dy, lift])
        if abs(pitch) < 1e-6:
            return {"ankle": a, "R": I3}
        R = rx(pitch)
        kt = J[e + "_toe"] - J[e + "_ankle"]
        return {"ankle": a + kt - R @ kt, "R": R}


def strut(B, n, stride, seed=0, roll=7.0, yaw=6.0, duty=0.62, lift=0.022, bob=0.035, pitch0=0.0):
    """Walking on two legs: a duck's waddle (big roll) or a hen's strut (the head thrust forward and held with every step)."""
    out = []
    for f in range(n):
        u = f / n
        p = {"body_R": rz(yaw * math.sin(2 * math.pi * u)) @ ry(-roll * math.sin(2 * math.pi * u)) @ rx(pitch0), "body_off": np.array([0.012 * math.sin(2 * math.pi * u), 0.0, -0.004 - 0.004 * math.cos(4 * math.pi * u)]),
             "tail": rz(-yaw * 1.5 * math.sin(2 * math.pi * u + 0.6))}
        for e, ph in (("l", 0.0), ("r", 0.5)):
            psi = (u + ph) % 1.0
            if psi < duty:
                late = (psi - duty * 0.7) / (duty * 0.3)
                p[e] = B.foot(e, dy=stride * (psi - duty / 2), pitch=22.0 * smooth(late) if late > 0 else 0.0)
            else:
                v = (psi - duty) / (1 - duty)
                a_ = B.foot(e, dy=stride * duty / 2, pitch=22.0)
                b_ = B.foot(e, dy=stride * (duty / 2 - duty * smooth(v)), lift=lift * math.sin(math.pi * v), pitch=30.0 * math.sin(math.pi * v))
                w = smooth(v * 5)
                p[e] = {"ankle": a_["ankle"] * (1 - w) + b_["ankle"] * w, "R": b_["R"]}
        saw = ((2 * u) % 1.0)
        thrust = bob * (smooth(saw / 0.35) - saw)            # the head goes forward fast, then is held while the body catches up
        p["neck"] = rx(thrust / 0.14 * 30.0)
        p["head"] = rx(-thrust / 0.14 * 26.0) @ rz(-yaw * 0.8 * math.sin(2 * math.pi * u))
        out.append(p)
    return out


def swim(B, n, seed=0, sink=0.122):
    """Afloat: the hull a little under the waterline (z = 0), a slow rock, the head drawn back and pushed forward with the paddling, the feet working below."""
    out = []
    for f in range(n):
        u = f / n
        p = {"body_off": np.array([0.0, 0.0, -sink + 0.004 * math.sin(4 * math.pi * u)]), "body_R": ry(2.5 * math.sin(2 * math.pi * u)) @ rx(1.5 * math.sin(4 * math.pi * u + 0.5)),
             "neck": rx(5.0 * math.sin(4 * math.pi * u)), "head": rx(-5.0 * math.sin(4 * math.pi * u)) @ rz(10.0 * sway(u, seed + 1)),
             "tail": rz(14.0 * bump(u, 0.7, 0.03, 0.08, 0.03) * wave(u, 24))}
        for e, ph in (("l", 0.0), ("r", 0.5)):
            a = 2 * math.pi * (2 * u + ph)
            p[e] = B.foot(e, dy=0.03 + 0.035 * math.sin(a), lift=-sink + 0.035 + 0.012 * math.cos(a), pitch=35.0 + 30.0 * math.sin(a + 1.0))
        out.append(p)
    return out


def dabble(B, n, seed=0, sink=0.122):
    """Feeding: the duck tips up, tail in the air and head under water, holds it with a wobble and little kicks, and comes back up."""
    out = []
    for f in range(n):
        u = f / n
        t = bump(u, 0.16, 0.07, 0.50, 0.08)
        wob = t * math.sin(2 * math.pi * 9 * u)
        p = {"body_off": np.array([0.0, -0.035 * t, -sink + 0.004 * math.sin(4 * math.pi * u) - 0.03 * t]), "body_R": ry(2.0 * math.sin(2 * math.pi * u) + 3.0 * wob) @ rx(78.0 * t + 3.0 * wob),
             "neck": rx(22.0 * t), "head": rx(10.0 * t) @ rz(8.0 * sway(u, seed + 1) * (1 - t)), "tail": rx(-14.0 * t) @ rz(10.0 * wob)}
        for e, ph in (("l", 0.0), ("r", 0.5)):
            a = 2 * math.pi * (6 * u + ph)
            p[e] = B.foot(e, dy=0.03 + 0.03 * math.sin(a) + 0.05 * t, lift=-sink + 0.035 + 0.012 * math.cos(a) + 0.07 * t, pitch=35.0 + 30.0 * math.sin(a + 1.0))
        out.append(p)
    return out


def fowl_idle(B, n, seed=0):
    """A hen standing: the head moves in jerks and holds (a bird looks with one eye, then the other), she shifts a foot, settles her feathers
    with a shake, flicks her tail."""
    r = np.random.RandomState(seed + 11)
    looks = sorted(r.uniform(0.0, 1.0, max(5, n // 30)))
    yaws = r.uniform(-65.0, 65.0, len(looks))
    nods = r.uniform(-10.0, 14.0, len(looks))
    shake_at, step_at = r.uniform(0.25, 0.45), r.uniform(0.6, 0.85)
    foot = "l" if r.rand() < 0.5 else "r"
    out = []
    for f in range(n):
        u = f / n
        i = int(np.searchsorted(looks, u, side="right")) - 1          # the look that holds now (the last one of the loop holds across its seam)
        j = (i + len(looks)) % len(looks)
        t = min(1.0, ((u - looks[j]) % 1.0) / 0.035)                  # a head turn takes a tenth of a second
        y = yaws[j - 1] + (yaws[j] - yaws[j - 1]) * smooth(t)
        nd = nods[j - 1] + (nods[j] - nods[j - 1]) * smooth(t)
        sh = bump(u, shake_at, 0.01, 0.05, 0.02)
        st = bump(u, step_at, 0.02, 0.0, 0.02)
        p = {"body_R": rx(4.0 + 2.0 * sway(u, seed + 1)) @ ry(5.0 * sh * math.sin(2 * math.pi * 16 * u)), "body_off": np.array([0.004 * sway(u, seed + 2), 0.0, -0.004 + 0.003 * sh]),
             "neck": rx(-8.0 + nd * 0.6), "head": rx(nd * 0.4) @ rz(y), "tail": rx(8.0 * sh) @ rz(8.0 * bump(u, 0.9, 0.015, 0.01, 0.03) * math.sin(2 * math.pi * 20 * u))}
        p["l"], p["r"] = B.foot("l"), B.foot("r")
        p[foot] = B.foot(foot, dy=-0.02 * smooth(st * 2), lift=0.02 * math.sin(math.pi * st) if st < 1.0 else 0.0)
        out.append(p)
    return out


def peck(B, n, seed=0):
    """A hen at work: a few steps on the spot, the head down to the ground and up, twice or three times, a scratch with one foot, a look round."""
    r = np.random.RandomState(seed + 3)
    pecks = sorted(r.uniform(0.05, 0.75, 5))
    scratch = 0.84
    out = []
    for f in range(n):
        u = f / n
        d = max(bump(u, t, 0.018, 0.012, 0.03) for t in pecks)
        look = bump(u, 0.90, 0.02, 0.05, 0.02)
        sc = bump(u, scratch - 0.08, 0.02, 0.07, 0.02)
        p = {"body_R": rx(26.0 * d + 6.0), "body_off": np.array([0.0, -0.02 * d, -0.012 * d]), "neck": rx(58.0 * d - 6.0 * look), "head": rx(22.0 * d) @ rz(50.0 * look * math.sin(2 * math.pi * 5 * u)),
             "tail": rx(-10.0 * d) @ rz(6.0 * sway(u, seed))}
        p["l"] = B.foot("l")
        a = 2 * math.pi * 14 * u
        p["r"] = B.foot("r", dy=0.035 * sc * math.sin(a), lift=0.018 * sc * max(0.0, math.cos(a)), pitch=20.0 * sc * max(0.0, math.cos(a)))
        out.append(p)
    return out
