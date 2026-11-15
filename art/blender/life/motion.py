"""Movement for the people of the life area: a pose solver for the human rig and the clips built on it.

A clip is a list of poses, one per frame at 30 frames a second, periodic over the loop. A pose says where the pelvis
is, how spine, chest and head turn, where the feet stand (the legs follow by IK, so a planted foot is planted exactly)
and what the arms do (angles, or a reach toward a point). Human.solve turns it into bone transforms for rig.skin.

Locomotion plays on the spot: during stance a foot travels backward with the ground at exactly stride / loop, rolling
from the heel over the flat sole onto the toe, so that when the engine moves the instance by `stride_m` per loop the
planted point does not move (rig.foot_slide measures it).

Front is -Y, up +Z, +X the figure's left. Angles in degrees.
"""
import math

import numpy as np

from rig import align, bump, ik2, rot, rx, ry, rz, smooth, sway, wave

I3 = np.eye(3)
BIND_ABDUCT = 16.0


class Human:
    """The human rig: rest joints in mesh coordinates (figure.build_person's info["joints"]) and the solver."""

    def __init__(self, joints, extra_bones=()):
        self.J = {k: np.asarray(v, float) for k, v in joints.items()}
        J = self.J
        self.leg = {e: (np.linalg.norm(J["knee_" + e] - J["hip_" + e]), np.linalg.norm(J["ankle_" + e] - J["knee_" + e])) for e in "lr"}
        self.arm = {e: (np.linalg.norm(J["elbow_" + e] - J["shoulder_" + e]), np.linalg.norm(J["wrist_" + e] - J["elbow_" + e])) for e in "lr"}
        self.k = (self.leg["l"][0] + self.leg["l"][1]) / 0.825          # the figure's scale against the standard adult
        self.extra = list(extra_bones)
        self.reach_err = 0.0
        self.last = {}
        self.pole0 = {}
        for sd, e in ((1, "l"), (-1, "r")):          # which way the knee points at rest (a seated figure's goes up and forward)
            a, c = J["ankle_" + e] - J["hip_" + e], J["knee_" + e] - J["hip_" + e]
            perp = c - (c @ a) / (a @ a) * a
            self.pole0[e] = perp / np.linalg.norm(perp) if np.linalg.norm(perp) > 0.03 else np.array([sd * 0.10, -1.0, 0.0])

    def solve(self, p):
        """One pose -> {bone: (R, t)} with p' = R @ p + t for rest-space points."""
        J = self.J
        T = {}

        def put(b, R, rest_head, new_head):
            T[b] = (R, np.asarray(new_head) - R @ rest_head)

        Rp = p.get("pelvis_R", I3)
        pel = J["pelvis"] + np.asarray(p.get("pelvis_off", (0, 0, 0)), float)
        put("pelvis", Rp, J["pelvis"], pel)
        Rs = Rp @ p.get("spine", I3)
        sp = pel + Rp @ (J["spine"] - J["pelvis"])
        put("spine", Rs, J["spine"], sp)
        Rc = Rs @ p.get("chest", I3)
        ch = sp + Rs @ (J["chest"] - J["spine"])
        put("chest", Rc, J["chest"], ch)
        Rh = Rc @ p.get("head", I3)
        nk = ch + Rc @ (J["neck"] - J["chest"])
        put("head", Rh, J["neck"], nk)
        self.last = {"pelvis": pel, "chest": ch, "neck": nk, "Rc": Rc, "Rh": Rh, "Rp": Rp}
        for sd, e in ((1, "l"), (-1, "r")):
            sh = ch + Rc @ (J["shoulder_" + e] - J["chest"])
            a = p.get("arm_" + e, {})
            ue, ew = J["elbow_" + e] - J["shoulder_" + e], J["wrist_" + e] - J["elbow_" + e]
            Ru = Rc @ a.get("up", I3)
            el = sh + Ru @ ue
            Rf = Ru @ a.get("fore", I3)
            wr = el + Rf @ ew
            if a.get("reach") is not None and a["reach"][1] > 1e-4:
                target, g = np.asarray(a["reach"][0], float), float(a["reach"][1])
                pole = np.asarray(a["reach"][2], float) if len(a["reach"]) > 2 else np.array([sd * 0.6, 0.8, -0.4])
                el_ik, wr_ik = ik2(sh, wr + (target - wr) * g, self.arm[e][0], self.arm[e][1], pole)
                Ru = align(Rc @ ue, el + (el_ik - el) * g - sh) @ Rc
                el = sh + Ru @ ue
                Rf = align(Ru @ ew, wr + (wr_ik - wr) * g - el) @ Ru
                wr = el + Rf @ ew
            Rhd = Rf @ a.get("hand", I3)
            put("upper_arm_" + e, Ru, J["shoulder_" + e], sh)
            put("forearm_" + e, Rf, J["elbow_" + e], el)
            put("hand_" + e, Rhd, J["wrist_" + e], wr)
            self.last["wrist_" + e], self.last["Rhand_" + e], self.last["shoulder_" + e] = wr, Rhd, sh
            # the leg: the foot is placed, the knee follows
            hip = pel + Rp @ (J["hip_" + e] - J["pelvis"])
            lg = p.get("leg_" + e, {})
            ank = np.asarray(lg.get("ankle", J["ankle_" + e]), float)
            pole = np.asarray(lg.get("pole", Rp @ self.pole0[e]), float)
            knee, ank2 = ik2(hip, ank, self.leg[e][0], self.leg[e][1], pole)
            self.reach_err = max(self.reach_err, float(np.linalg.norm(ank2 - ank)))
            Rt = align(Rp @ (J["knee_" + e] - J["hip_" + e]), knee - hip) @ Rp
            Rk = align(Rt @ (J["ankle_" + e] - J["knee_" + e]), ank2 - knee) @ Rt
            put("thigh_" + e, Rt, J["hip_" + e], hip)
            put("shin_" + e, Rk, J["knee_" + e], knee)
            put("foot_" + e, lg.get("R", I3), J["ankle_" + e], ank2)
            self.last["hip_" + e] = hip
        for b in self.extra:
            T[b] = p.get(b, (I3, np.zeros(3)))
        return T

    # ---- helpers the clips share
    def arm_down(self, sd, flex=0.0, abduct=5.0, bend=8.0, twist=0.0):
        """An arm hanging by the side: flex swings it forward, abduct holds it off the body, bend is the elbow."""
        return {"up": rx(-flex) @ ry(sd * (BIND_ABDUCT - abduct)) @ rz(sd * twist), "fore": rx(-bend)}

    def foot_axis(self, e):
        d = self.J["toe_" + e] - self.J["heel_" + e]
        d[2] = 0.0
        d /= np.linalg.norm(d)
        return d, np.cross(d, (0.0, 0.0, 1.0))        # forward along the foot, and the axis that lifts the toe

    def hip_reach(self, poses, margin=0.004):
        """How far (m) the pelvis must come down so both legs reach their feet in every pose: the largest overshoot, 0 if none."""
        J = self.J
        worst = 0.0
        for p in poses:
            Rp = p.get("pelvis_R", I3)
            pel = J["pelvis"] + np.asarray(p.get("pelvis_off", (0, 0, 0)), float)
            for e in "lr":
                hip = pel + Rp @ (J["hip_" + e] - J["pelvis"])
                ank = np.asarray(p.get("leg_" + e, {}).get("ankle", J["ankle_" + e]), float)
                L = self.leg[e][0] + self.leg[e][1] - margin
                d = np.linalg.norm(ank - hip)
                if d > L:
                    dz = hip[2] - ank[2]
                    h2 = (ank[0] - hip[0]) ** 2 + (ank[1] - hip[1]) ** 2
                    worst = max(worst, dz - math.sqrt(max(L * L - h2, 1e-6)))
        return worst


# ---------------------------------------------------------------- walking

WALKS = {
    # stance = share of the cycle a foot is on the ground; angles in degrees; lengths in metres for a standard adult (scaled by the figure)
    "man": dict(stance=0.62, width=0.062, bob=0.019, shift=0.020, yaw=5.5, roll=3.0, lean=3.5, arm=21.0, elbow=10.0, toe_off=62.0, heel=19.0, clear=0.030, counter=1.7),
    "woman": dict(stance=0.63, width=0.045, bob=0.014, shift=0.022, yaw=4.0, roll=4.2, lean=2.0, arm=11.0, elbow=14.0, toe_off=56.0, heel=14.0, clear=0.022, counter=1.3),
    "child": dict(stance=0.58, width=0.055, bob=0.026, shift=0.018, yaw=7.0, roll=3.5, lean=5.0, arm=30.0, elbow=22.0, toe_off=64.0, heel=22.0, clear=0.045, counter=1.8),
    "old": dict(stance=0.66, width=0.075, bob=0.012, shift=0.026, yaw=3.5, roll=2.5, lean=7.0, arm=10.0, elbow=16.0, toe_off=46.0, heel=10.0, clear=0.018, counter=1.2,
                rise=0.6),
    "run": dict(stance=0.38, width=0.040, bob=0.045, shift=0.010, yaw=9.0, roll=3.0, lean=11.0, arm=44.0, elbow=75.0, toe_off=62.0, heel=6.0, clear=0.16, counter=2.0,
                lead=0.125, rise=1.0, sink=0.02, kick=0.0),
}


def walk(H, n, stride, style="man", arms=None, seed=0, phase0=0.0, head_yaw=0.0, **over):
    """A walking loop of n frames covering `stride` metres. arms: per side None (swings) or a dict passed to the solver (a hand that carries).
    Returns the poses."""
    W = dict(WALKS[style])
    W.update(over)
    k = H.k
    S = W["stance"]
    J = H.J
    y0 = -W.get("lead", 0.205) * stride       # where the flat foot's ankle stands at heel strike, ahead of the hip
    heel_end, flat_end = 0.085, S * 0.50
    run = style == "run"

    def foot(e, sd, psi):
        d, lat = H.foot_axis(e)
        A0 = J["ankle_" + e]
        x = sd * W["width"] * k
        kh, kt = J["heel_" + e] - A0, J["toe_" + e] - A0

        def stance(q):
            yf = y0 + stride * q
            flat = np.array([x, yf, A0[2]])
            if q < heel_end:
                th = W["heel"] * (1 - smooth(q / heel_end))
                R = rot(lat, th)
                return flat + kh - R @ kh, R, th
            if q < flat_end:
                return flat, I3, 0.0
            th = -W["toe_off"] * smooth((q - flat_end) / (S - flat_end)) ** 1.25
            R = rot(lat, th)
            return flat + kt - R @ kt, R, th

        if psi < S:
            A, R, _ = stance(psi)
            return A, R
        u = (psi - S) / (1 - S)
        As, _, ths = stance(S - 1e-6)
        Ae, _, the = stance(0.0)
        h = u * u * (3 - 2 * u)
        m = stride * (1 - S)                     # the ground's speed, per unit of swing: the foot leaves the ground still moving with it
        y = As[1] + (Ae[1] - As[1]) * h + m * (u - 2 * u * u + u ** 3) + m * 0.55 * (u ** 3 - u ** 2)
        z = (As[2] + (Ae[2] - As[2]) * smooth(u * 1.15) + W["clear"] * k * math.sin(math.pi * u) ** 1.4 * (3.0 if run else 1.0)
             + 0.022 * k * smooth(u * 7.0) * (1 - smooth((u - 0.6) / 0.4))
             + W.get("kick", 0.045) * k * math.sin(math.pi * min(u / 0.55, 1.0)) ** 2)         # the heel comes up behind as the knee folds
        th = ths + (the - ths) * smooth(u ** 0.8)
        return np.array([x, y, z]), rot(lat, th)

    def frame(f, drop):
        u = (f / n + phase0) % 1.0
        c, s_ = math.cos(2 * math.pi * u), math.sin(2 * math.pi * u)
        yaw = -W["yaw"] * c
        roll = -W["roll"] * math.sin(2 * math.pi * (u + 0.02))
        Rp = rz(yaw) @ ry(roll) @ rx(W["lean"])
        off = np.array([W["shift"] * k * s_, 0.0, -drop])
        cy = W["counter"] * W["yaw"] * c
        p = {"pelvis_R": Rp, "pelvis_off": off,
             "spine": rz(cy * 0.45) @ ry(-roll * 0.55) @ rx(-W["lean"] * 0.25),
             "chest": rz(cy * 0.55) @ ry(-roll * 0.35) @ rx(0.6 * math.cos(4 * math.pi * u)),
             "head": rz(-(yaw + cy) * 0.85 + head_yaw) @ rx(-W["lean"] * 0.6) @ ry(roll * 0.1)}
        for sd, e, ph in ((1, "l", 0.0), (-1, "r", 0.5)):
            A, R = foot(e, sd, (u + ph) % 1.0)
            p["leg_" + e] = {"ankle": A, "R": R, "pole": rz(yaw * 0.5) @ np.array([sd * 0.06, -1.0, 0.0])}
            if arms and arms.get(e) is not None:
                p["arm_" + e] = arms[e](u) if callable(arms[e]) else arms[e]
            else:
                sw = -sd * W["arm"] * math.cos(2 * math.pi * (u - 0.03))        # the arm goes forward with the opposite leg
                p["arm_" + e] = H.arm_down(sd, flex=sw, abduct=6.0 if style != "run" else 9.0, bend=W["elbow"] + max(sw, 0.0) * 0.55)
        return p

    # The pelvis rides on the legs: as high as the more stretched leg allows in every frame (up over the standing leg, down when both
    # feet are on the ground, as a walking body does), eased so its path has no corners. `rise` is how much of that travel is used:
    # the rest is taken up by knees that stay bent.
    need = np.array([H.hip_reach([frame(f, 0.0)], margin=W.get("slack", 0.004) * k) for f in range(n)])
    sm = need.copy()
    for _ in range(max(1, round(n / 12))):
        sm = 0.25 * np.roll(sm, 1) + 0.5 * sm + 0.25 * np.roll(sm, -1)
    D = np.maximum(need, sm)
    D = 0.25 * np.roll(D, 1) + 0.5 * D + 0.25 * np.roll(D, -1)
    D = D + max(0.0, float((need - D).max()))
    rise = W.get("rise", 1.0)
    D = rise * D + (1 - rise) * D.max() + W.get("sink", 0.0) * k
    poses = [frame(f, D[f]) for f in range(n)]
    more = H.hip_reach(poses)
    if more > 1e-5:
        poses = [frame(f, D[f] + more * 1.05) for f in range(n)]
    return poses


# ---------------------------------------------------------------- standing

def idle(H, n, seed=0, gesture=None, look=1.0, shifts=2, arms=None, restless=1.0, lean=0.5, side=None):
    """A standing loop that is never still: weight goes from leg to leg, the chest breathes, the head looks round, and once a loop
    a hand does something (gesture: "hat", "watch", "hip", "coat", "scratch", None). arms: per side a dict or fn(u) for a hand that holds."""
    r = np.random.RandomState(seed * 7 + 3)
    k = H.k
    J = H.J
    w0 = 1.0 if r.rand() < 0.5 else -1.0
    t_shift = sorted(r.uniform(0.0, 1.0, shifts * 2))
    breaths = max(1, round(n / 30 / 4.2))
    looks = [(r.uniform(0, 1), r.uniform(0.05, 0.09), r.uniform(0.06, 0.16), r.uniform(-34, 34) * look, r.uniform(-7, 9)) for _ in range(3)]
    g_at, g_side = r.uniform(0.15, 0.7), (1 if r.rand() < 0.35 else -1)
    if side is not None:
        g_side = side
    hold = {e: (r.uniform(4.0, 7.0), r.uniform(6.0, 16.0)) for e in "lr"}

    def weight(u):
        s = w0
        for i in range(shifts):
            a, b = t_shift[2 * i], t_shift[2 * i + 1]
            s -= 2 * w0 * (bump(u, a, 0.07, max((b - a) - 0.07, 0.01), 0.07))
        return max(-1.0, min(1.0, s))

    def frame(f):
        u = f / n
        s = weight(u)
        br = wave(u, breaths)
        yawl = sum(bump(u, t0, rise, hold_, rise) * ang for t0, rise, hold_, ang, _ in looks)
        nod = sum(bump(u, t0, rise, hold_, rise) * nd for t0, rise, hold_, _, nd in looks)
        sw1, sw2, sw3 = sway(u, seed + 1), sway(u, seed + 2), sway(u, seed + 3)
        Rp = rz(1.6 * sw1 * restless) @ ry(-2.6 * s) @ rx(lean + 0.5 * sw2)
        off = np.array([0.030 * k * s + 0.004 * k * sw3, 0.006 * k * sw2 * restless, -0.007 * k - 0.004 * k * (1 - abs(s))])
        p = {"pelvis_R": Rp, "pelvis_off": off,
             "spine": ry(1.7 * s) @ rx(-0.4 * br) @ rz(yawl * 0.10),
             "chest": ry(1.3 * s) @ rx(-0.9 * br - 0.3 * sw1) @ rz(yawl * 0.18 + 1.2 * sw3 * restless),
             "head": rz(yawl * 0.72) @ rx(nod + 0.5 * br) @ ry(-1.5 * s + 1.0 * sw2)}
        for sd, e in ((1, "l"), (-1, "r")):
            free = max(0.0, -s * sd)                    # 1 when this leg carries no weight
            d, lat = H.foot_axis(e)
            kt = J["toe_" + e] - J["ankle_" + e]
            R = rot(lat, -7.0 * smooth(free))            # the free heel comes up a little; the toe stays where it is
            p["leg_" + e] = {"ankle": J["ankle_" + e] + kt - R @ kt, "R": R}
            if arms and arms.get(e) is not None:
                p["arm_" + e] = arms[e](u) if callable(arms[e]) else arms[e]
            else:
                p["arm_" + e] = H.arm_down(sd, flex=1.5 + 2.0 * sway(u, seed + 10 + sd) + 0.8 * br, abduct=hold[e][0], bend=hold[e][1] + 2.0 * sway(u, seed + 20 + sd))
        if gesture and not (arms and arms.get("l" if g_side > 0 else "r") is not None):
            e = "l" if g_side > 0 else "r"
            H.solve(p)                                   # where the head and chest are in this frame
            L = H.last
            if gesture == "hat":
                g = bump(u, g_at, 0.055, 0.045, 0.07)
                tgt = L["neck"] + L["Rh"] @ (J["hat"] - J["neck"]) + L["Rh"] @ np.array([g_side * 0.075 * k, 0.03 * k, -0.015 * k])
                pole = np.array([g_side * 1.0, -0.2, -0.3])
                p["head"] = p["head"] @ rx(5.0 * g)
            elif gesture == "watch":                     # a hand to the waistcoat pocket and up before the chest, head down to it
                g = bump(u, g_at, 0.06, 0.12, 0.07)
                tgt = L["chest"] + L["Rc"] @ np.array([g_side * 0.05 * k, -0.20 * k, 0.02 * k])
                pole = np.array([g_side * 1.0, 0.5, -0.5])
                p["head"] = p["head"] @ rx(16.0 * g) @ rz(-g_side * 6.0 * g)
            elif gesture == "hip":                       # a hand to the hip and a stretch of the back
                g = bump(u, g_at, 0.07, 0.22, 0.08)
                tgt = L["pelvis"] + L["Rp"] @ np.array([g_side * 0.185 * k, 0.03 * k, 0.07 * k])
                pole = np.array([g_side * 1.0, 0.9, 0.2])
                p["chest"] = p["chest"] @ rx(-3.0 * g)
            elif gesture == "phone":                     # the phone comes up before the chest and is read a long while, head bowed (2005 on)
                g = bump(u, g_at * 0.4, 0.05, 0.45, 0.06)
                tgt = L["chest"] + L["Rc"] @ np.array([g_side * 0.045 * k, -0.25 * k, 0.04 * k])
                pole = np.array([g_side * 1.0, 0.5, -0.6])
                p["head"] = p["head"] @ rx(22.0 * g) @ rz(-g_side * 4.0 * g)
            elif gesture == "coat":                      # straightens the coat front
                g = bump(u, g_at, 0.05, 0.05, 0.06)
                tgt = L["chest"] + L["Rc"] @ np.array([g_side * 0.03 * k, -0.17 * k, -0.10 * k])
                pole = np.array([g_side * 1.0, 0.6, -0.4])
            else:                                        # "scratch": the back of the neck
                g = bump(u, g_at, 0.06, 0.07, 0.07)
                tgt = L["neck"] + L["Rh"] @ np.array([g_side * 0.05 * k, 0.10 * k, 0.06 * k])
                pole = np.array([g_side * 1.0, 0.3, 0.6])
                p["head"] = p["head"] @ rx(8.0 * g)
            a = dict(p["arm_" + e])
            a["reach"] = (tgt, g, pole)
            a["hand"] = rx(-25.0 * g)
            p["arm_" + e] = a
        return p

    return [frame(f) for f in range(n)]
