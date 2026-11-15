"""The parametric model-railway figure: one generator for every person in the game, so they are clearly a family.

A figure is sculpted as a signed distance field in the coordinates of a standard 1.72 m adult (z up, facing -Y, +X is the
figure's left), posed by a small skeleton (legs and optionally arms by two-bone IK), dressed in parts that each carry a
paint, meshed at 4.5 mm, scaled to the person's height, decimated to the game mesh and painted by bakes (common.finish).

Proportions: the head is 1/7.5 of the height; no facial features beyond the planes of the head (brow, nose, jaw).
"""
import math

import numpy as np

from common import Field, Frame, WORLD, INDEX, paint_where, rx, ry, rz, sdf, shapes

STD_H = 1.72
BIND_ABDUCT = 16.0      # degrees the arms stand out from the body in the bind pose: far enough that sleeve and coat sculpt apart


def dims(sex):
    m = sex != "f"
    return {
        "ankle": 0.085, "thigh": 0.415, "shin": 0.41, "hip_w": 0.09 if m else 0.085, "pelvis_z": 0.935,
        "waist_z": 1.08 if m else 1.10, "chest_z": 1.27, "sh_z": 1.415, "sh_w": 0.182 if m else 0.158, "sh_r": 0.058 if m else 0.049,
        "neck_z": 1.465, "uarm": 0.29, "farm": 0.255,
        "hip_r": (0.165, 0.118, 0.13) if m else (0.170, 0.122, 0.13),
        "waist_r": (0.150, 0.116, 0.12) if m else (0.116, 0.094, 0.11),
        "chest_r": (0.172, 0.124, 0.20) if m else (0.144, 0.106, 0.19),
        "bust": not m, "neck_r": (0.050, 0.046) if m else (0.040, 0.037),
    }


def ik2(a, c, l1, l2, pole):
    """Two-bone IK: the middle joint between a and c, bent toward pole."""
    a, c, pole = np.asarray(a, float), np.asarray(c, float), np.asarray(pole, float)
    v = c - a
    d = np.linalg.norm(v)
    d = min(max(d, 1e-4), l1 + l2 - 1e-4)
    along = v / np.linalg.norm(v)
    x = (l1 * l1 - l2 * l2 + d * d) / (2 * d)
    h = math.sqrt(max(l1 * l1 - x * x, 0.0))
    perp = pole - (pole @ along) * along
    n = np.linalg.norm(perp)
    perp = perp / n if n > 1e-6 else np.array([0.0, -1.0, 0.0])
    return a + along * x + perp * h, a + along * d


def ldir(flex, abd, side):
    """A limb direction: hanging down, swung forward (-Y) by flex degrees and out to the side by abd degrees."""
    f, a = math.radians(flex), math.radians(abd)
    return np.array([side * math.sin(a), -math.sin(f) * math.cos(a), -math.cos(f) * math.cos(a)])


# ---------------------------------------------------------------- torso and garments (torso-local standard coordinates)

def torso_fn(B, grow=0.0):
    def fn(P):
        d = sdf.ellipsoid(P, (0, 0.005, B["pelvis_z"]), B["hip_r"])
        d = sdf.smin(d, sdf.ellipsoid(P, (0, 0.0, B["waist_z"]), B["waist_r"]), 0.07)
        d = sdf.smin(d, sdf.ellipsoid(P, (0, 0.0, B["chest_z"]), B["chest_r"]), 0.06)
        for sd in (-1, 1):    # sloping shoulders, from the root of the neck out to the joint
            d = sdf.smin(d, sdf.capsule(P, (0, 0.008, B["sh_z"] + 0.012), (sd * (B["sh_w"] - 0.022), 0.008, B["sh_z"] - 0.026), B["sh_r"] + 0.012, B["sh_r"]), 0.05)
        if B["bust"]:
            d = sdf.smin(d, sdf.ellipsoid(P, (0, -0.048, 1.285), (0.122, 0.085, 0.08)), 0.05)
        return d - grow
    return fn


def jacket_fn(B, hem=0.83, flare=0.02, vee=(1.43, 1.17, 0.07), grow=0.014, overlap=True, top_cut=None):
    """A coat over the torso: grown skin, a skirt from the waist to a flat hem, a V opening at the front, one front lapped over
    the other. vee = (top z, bottom z, half width at the top) or None for a coat buttoned to the neck."""
    base = torso_fn(B)
    wz = B["waist_z"]

    def fn(P):
        d = base(P) - grow
        if hem < wz - 0.06:
            Q = P * np.array([1.0, 1.32, 1.0], np.float32)
            sk = sdf.capsule(Q, (0, 0.007, wz), (0, 0.007, hem + 0.02), B["waist_r"][0] + grow, B["hip_r"][0] + 0.012 + flare)
            d = sdf.smin(d, sk, 0.04)
        d = np.maximum(d, hem - P[:, 2])
        if top_cut is not None:
            d = np.maximum(d, P[:, 2] - top_cut)
        if overlap:
            lim = vee[1] + 0.01 if vee else 1.44
            d = d - 0.005 * ((P[:, 0] > 0.0) & (P[:, 1] < -0.02) & (P[:, 2] < lim))
        if vee:
            top, bot, w = vee
            t = np.clip((P[:, 2] - bot) / (top - bot), 0.0, 1.0)
            wedge = np.maximum(np.abs(P[:, 0]) - w * t, np.maximum(P[:, 1] + 0.02, bot - P[:, 2]))
            d = np.maximum(d, -wedge)
        return d
    return fn


def inner_paint(shirt="white", waistcoat=None, tie=None, belt=None, belt_z=1.06, vz=1.37, vslope=2.2):
    """What shows inside a coat's V: a shirt, optionally a waistcoat with its own V neck, a tie, a belt."""
    rules = []
    if tie:
        rules.append((lambda P: (np.abs(P[:, 0]) < 0.017) & (P[:, 1] < 0.0) & (P[:, 2] < 1.44) & (P[:, 2] > (vz - 0.02 if waistcoat else 1.05)), tie))
    if belt:
        rules.append((lambda P: np.abs(P[:, 2] - belt_z) < 0.017, belt))
    if waistcoat:
        rules.append((lambda P: P[:, 2] < vz - vslope * np.abs(P[:, 0]), waistcoat))
    return paint_where(*rules, default=shirt)


def skirt_fn(top=1.08, hem=0.035, r_top=(0.120, 0.100), r_hip=(0.197, 0.163), r_hem=(0.285, 0.30), folds=9, fold_amp=0.027, back=0.05, sway=(0.0, 0.0),
             phase=0.0, grow=0.0):
    """A long bell skirt of 1905: fitted over the hips, flaring like a trumpet to the hem, with uneven folds that deepen downward."""
    def fn(P):
        z = P[:, 2]
        t = np.clip((top - z) / (top - hem), 0.0, 1.0)
        a = np.clip(t / 0.2, 0.0, 1.0)
        a = a * a * (3 - 2 * a)
        b = np.clip((t - 0.2) / 0.8, 0.0, 1.0)
        b2 = b ** 1.6
        rxx = r_top[0] + (r_hip[0] - r_top[0]) * a + (r_hem[0] - r_hip[0]) * b2 + grow
        ryy = r_top[1] + (r_hip[1] - r_top[1]) * a + (r_hem[1] - r_hip[1]) * b2 + grow
        x = P[:, 0] - sway[0] * b2
        y = P[:, 1] - (back + sway[1]) * b2
        ang = np.arctan2(y, x)
        rr = np.sqrt((x / rxx) ** 2 + (y / ryy) ** 2)
        fold = fold_amp * b * np.sin(folds * ang + phase + 1.7 * np.sin(ang * 2.0 + phase))
        d = (rr - 1.0) * np.minimum(rxx, ryy) - fold
        d = np.maximum(d, np.maximum(z - top, hem - z))
        return d * 0.8
    return fn


# ---------------------------------------------------------------- head, hair and hats (head-local standard coordinates)

def head_fn(P):
    d = sdf.ellipsoid(P, (0, 0.008, 1.622), (0.075, 0.093, 0.096))
    d = sdf.smin(d, sdf.capsule(P, (0, -0.030, 1.598), (0, -0.050, 1.524), 0.065, 0.036), 0.035)
    d = sdf.smin(d, sdf.capsule(P, (0, -0.093, 1.600), (0, -0.104, 1.570), 0.009, 0.013), 0.016)   # the plane of the nose
    # (a nose tip, lips and cheekbones were tried here at the nearest zoom, 2026-11-13: at this voxel size and triangle count they came out as
    # lumps and made every face a caricature. A face needs its own, finer mesh; until then it stays the planes of a head.)
    d = sdf.smin(d, sdf.ellipsoid(P, (0, -0.072, 1.517), (0.023, 0.018, 0.016)), 0.014)            # chin
    for s in (-1, 1):
        d = sdf.smax(d, -sdf.ellipsoid(P, (0.031 * s, -0.096, 1.612), (0.021, 0.014, 0.011)), 0.012)   # the shadow under the brow
        d = sdf.smin(d, sdf.ellipsoid(P, (0.078 * s, 0.012, 1.602), (0.008, 0.016, 0.026)), 0.008)     # ears
    return d


def hand_parts(F, wr, fd, paint, sd, curl=36.0):
    """A hand, not a mitten: a flat palm, four fingers a little curled as a hanging hand's are, and a thumb. wr: the wrist; fd: the way the
    forearm runs; sd: +1 the left hand. The palm faces the body and the thumb points forward, as a hand hangs."""
    fd = np.asarray(fd, float) / np.linalg.norm(fd)
    fwd = np.array([0.0, -1.0, 0.0])
    side = fwd - (fwd @ fd) * fd                         # across the hand, towards the thumb
    if np.linalg.norm(side) < 0.2:                       # an arm pointing straight forward: the thumb is up
        side = np.array([0.0, 0.0, 1.0]) - fd[2] * fd
    side /= np.linalg.norm(side)
    pn = np.cross(fd, side) * sd                         # out of the palm
    Rm = np.stack([side, fd, pn], 1)
    F.box(wr + fd * 0.050, (0.040, 0.050, 0.0135), 0.011, paint, k=0.012, R=Rm)                        # the palm and the back of the hand
    c1, s1 = math.cos(math.radians(curl * 0.5)), math.sin(math.radians(curl * 0.5))
    c2, s2 = math.cos(math.radians(curl * 1.5)), math.sin(math.radians(curl * 1.5))
    for off, ln in ((-0.0285, 0.060), (-0.0095, 0.074), (0.0095, 0.080), (0.0285, 0.070)):             # little finger to forefinger
        a = wr + fd * 0.096 + side * off
        b = a + (fd * c1 + pn * s1) * ln * 0.52
        c = b + (fd * c2 + pn * s2) * ln * 0.48
        F.cap(a, b, 0.0098, 0.0090, paint, k=0.003)
        F.cap(b, c, 0.0090, 0.0078, paint, k=0.003)
    t0 = wr + fd * 0.028 + side * 0.034 + pn * 0.004
    F.cap(t0, wr + fd * 0.062 + side * 0.056 + pn * 0.010, 0.0135, 0.0115, paint, k=0.006)             # the thumb
    F.cap(wr + fd * 0.062 + side * 0.056 + pn * 0.010, wr + fd * 0.090 + side * 0.060 + pn * 0.016, 0.0115, 0.0098, paint, k=0.003)


def face_paint(skin, hair):
    """Skin with what a face shows from a few metres: the dark of the eyes, the brows in the hair's colour, the line of the mouth.
    Head-local standard coordinates, like head_fn."""
    sk, eye, brow, lip = INDEX[skin], INDEX["eye"], INDEX[hair], INDEX["lip"]

    def fn(Q):
        o = np.full(len(Q), sk, np.int32)
        front = Q[:, 1] < -0.045
        ax = np.abs(Q[:, 0])
        o[front & (np.abs(ax - 0.031) < 0.018) & (np.abs(Q[:, 2] - 1.6275 + 0.12 * (ax - 0.031)) < 0.0045)] = brow
        o[front & (((ax - 0.031) / 0.0105) ** 2 + ((Q[:, 2] - 1.6115) / 0.0050) ** 2 < 1.0)] = eye
        o[front & (ax < 0.019) & (np.abs(Q[:, 2] - 1.5475 - 0.05 * ax) < 0.0034)] = lip
        return o
    return fn


def _face_cut(P, d, brow=1.650, front=-0.030):
    """Keeps hair off the face: removes what lies in front of the face below the brow."""
    if HAIR_DETAIL > 0.0:       # a fringe that is not ruled
        brow = brow + HAIR_DETAIL * (0.006 * np.sin(P[:, 0] * 120.0 + 0.7) + 0.003 * np.sin(P[:, 0] * 260.0)).astype(np.float32)
    return np.maximum(d, -np.maximum(P[:, 1] - front, P[:, 2] - brow))


BAG_BOX = False     # bags with flat sides (wardrobe.py sets it)
HAIR_DETAIL = 0.0   # strands and a broken hairline (wardrobe.py sets it; the 1905 cast was built without)


def _strands(P, d, kind):
    """Combed strands (grooves front to back, about 2 cm apart) and a broken edge, so hair is not a helmet."""
    if HAIR_DETAIL <= 0.0 or kind in ("bald",):
        return d
    a = HAIR_DETAIL
    if kind == "curly":
        return d
    g = 0.0016 * np.sin(P[:, 0] * 310.0 + 2.0 * np.sin(P[:, 1] * 40.0)) + 0.0012 * np.sin(P[:, 0] * 170.0 + P[:, 2] * 60.0)
    return d - a * g.astype(np.float32)


def _ragged(P, line):
    """A hairline that is not a cut: a few millimetres in and out along it."""
    if HAIR_DETAIL <= 0.0:
        return line
    return line + HAIR_DETAIL * (0.0045 * np.sin(P[:, 0] * 95.0 + 1.3) + 0.0025 * np.sin(P[:, 0] * 230.0)).astype(np.float32)


def hair_fn(kind, hatted=False):
    """short (men), full (a 1905 pompadour), bun (full with a knot on top), nape (full with a knot low at the back), plaits (a girl).
    The decades (2026-11-15): bob (to the jaw, a fringe), long (loose to the shoulders), ponytail, bald (a fringe of hair round the
    back and sides), curly (full, close curls), shoulder (a man's 1970s hair over the collar)."""
    def fn0(P):
        if kind in ("bob", "long", "shoulder"):
            d = sdf.ellipsoid(P, (0, 0.016, 1.638), (0.098, 0.111, 0.110))
            if kind == "long":
                d = sdf.smin(d, sdf.capsule(P, (0, 0.050, 1.60), (0, 0.072, 1.37), 0.090, 0.072), 0.03)
                d = np.maximum(d, -np.maximum(np.abs(P[:, 0]) - 0.060, P[:, 1] + 0.005))     # it parts behind the neck's front
                low = 1.34
            elif kind == "shoulder":
                d = sdf.smin(d, sdf.capsule(P, (0, 0.055, 1.60), (0, 0.065, 1.46), 0.080, 0.070), 0.03)
                low = 1.44
            else:
                low = 1.505
            d = _face_cut(P, d, brow=1.648 if kind != "shoulder" else 1.655)
            return np.maximum(d, low - P[:, 2])
        if kind == "ponytail":
            d = sdf.ellipsoid(P, (0, 0.016, 1.648), (0.093, 0.106, 0.088))
            line = (P[:, 2] - 1.590) * 0.67 + (P[:, 1] + 0.042) * 0.74
            d = np.maximum(d, -line)
            return sdf.smin(d, sdf.capsule(P, (0, 0.105, 1.655), (0, 0.140, 1.47), 0.026, 0.014), 0.012)
        if kind == "bald":
            d = sdf.ellipsoid(P, (0, 0.016, 1.622), (0.081, 0.098, 0.094))
            d = np.maximum(d, P[:, 2] - (1.615 + 0.10 * np.clip(-P[:, 1], 0, 1)))
            return np.maximum(d, -(P[:, 1] + 0.010))
        if kind == "curly":
            d = sdf.ellipsoid(P, (0, 0.014, 1.645), (0.104, 0.114, 0.100))
            d = d - 0.0045 * np.sin(P[:, 0] * 160.0) * np.sin(P[:, 1] * 150.0 + 1.0) * np.sin(P[:, 2] * 170.0 + 2.0)
            return np.maximum(_face_cut(P, d, brow=1.652), 1.56 - P[:, 2])
        if kind == "short":
            d = sdf.ellipsoid(P, (0, 0.013, 1.630), (0.082, 0.099, 0.096))
            line = _ragged(P, (P[:, 2] - (1.625 if hatted else 1.598)) * 0.67 + (P[:, 1] + 0.036) * 0.74)
        else:
            d = sdf.ellipsoid(P, (0, 0.018, 1.650), (0.096, 0.108, 0.086))
            line = _ragged(P, (P[:, 2] - 1.588) * 0.67 + (P[:, 1] + 0.042) * 0.74)
            if kind == "bun":
                d = sdf.smin(d, sdf.sphere(P, (0, 0.050, 1.735), 0.045), 0.02)
            elif kind == "nape":
                d = sdf.smin(d, sdf.ellipsoid(P, (0, 0.100, 1.585), (0.050, 0.045, 0.050)), 0.02)
            elif kind == "plaits":
                for s in (-1, 1):
                    d = sdf.smin(d, sdf.capsule(P, (0.07 * s, 0.03, 1.58), (0.085 * s, -0.01, 1.36), 0.022, 0.017), 0.015)
        return np.maximum(d, -line)

    def fn(P):
        return _strands(P, fn0(P), kind)
    return fn


def beard_fn(kind):
    """full (cheeks, jaw and chin), moustache, goatee. Head-local standard coordinates, like head_fn."""
    def fn(P):
        tache = sdf.ellipsoid(P, (0, -0.088, 1.563), (0.028, 0.016, 0.009))
        if kind == "moustache":
            return tache
        if kind == "goatee":
            return sdf.smin(tache, sdf.ellipsoid(P, (0, -0.080, 1.520), (0.022, 0.022, 0.026)), 0.01)
        d = sdf.ellipsoid(P, (0, -0.030, 1.548), (0.076, 0.072, 0.060))
        d = np.maximum(d, P[:, 2] - (1.590 - 0.25 * np.clip(-P[:, 1] - 0.06, 0, 1)))     # up to the cheekbones at the sides, under the mouth in front
        d = np.maximum(d, P[:, 1] - 0.025)
        d = np.maximum(d, -np.maximum(np.abs(P[:, 0]) - 0.020, np.maximum(-P[:, 1] - 0.115, np.abs(P[:, 2] - 1.552) - 0.006)))   # the mouth stays open
        return sdf.smin(d, tache, 0.006)
    return fn


HEAD_FIT = (0.089, 0.103)   # the ellipse of a hat's sweatband


def _ellr(P, a, b):
    return np.sqrt((P[:, 0] / a) ** 2 + (P[:, 1] / b) ** 2)


def hat_parts(kind, c1="black", c2="black", c3="red"):
    """Hats in head-local coordinates relative to the hat line (origin on the crown of the head at the sweatband height).
    Returns [(fn, lo, hi, paint)] with paints as names or functions of the same local points."""
    a, b = HEAD_FIT
    out = []
    if kind == "bowler":
        def fn(Q):
            crown = np.maximum(sdf.ellipsoid(Q, (0, 0, 0.020), (a + 0.001, b + 0.001, 0.118)), -Q[:, 2])
            rr = _ellr(Q, 0.132, 0.152)
            brim = np.maximum((rr - 1.0) * 0.132, np.abs(Q[:, 2] - 0.004 - 0.030 * np.clip(rr, 0, 1.2) ** 5) - 0.009)
            return sdf.smin(crown, brim, 0.014) - 0.003
        out.append((fn, (-0.14, -0.16, -0.02), (0.14, 0.16, 0.11), paint_where((lambda Q: (Q[:, 2] > 0.010) & (Q[:, 2] < 0.030) & (_ellr(Q, a, b) < 1.12), c2), default=c1)))
    elif kind == "flatcap":
        R = rx(9).astype(np.float32)

        def fn(Q):
            Q = Q @ R
            body = np.maximum(sdf.ellipsoid(Q, (0, -0.014, 0.020), (0.103, 0.124, 0.040)), -(Q[:, 2] + 0.004))
            peak = sdf.ellipsoid(Q, (0, -0.120, 0.002), (0.066, 0.046, 0.011))
            return sdf.smin(body, peak, 0.014) - 0.002
        out.append((fn, (-0.12, -0.19, -0.04), (0.12, 0.13, 0.08), c1))
    elif kind in ("boater", "strawhat"):
        ht = 0.078 if kind == "boater" else 0.062
        bw = (0.150, 0.166) if kind == "boater" else (0.165, 0.178)

        def fn(Q):
            rr = _ellr(Q, a - 0.002, b - 0.002)
            crown = np.maximum((rr - 1.0) * a, np.abs(Q[:, 2] - ht / 2) - ht / 2)
            if kind == "strawhat":
                crown = np.maximum(sdf.ellipsoid(Q, (0, 0, 0.0), (a, b, ht + 0.01)), -Q[:, 2])
            br = _ellr(Q, *bw)
            brim = np.maximum((br - 1.0) * bw[0], np.abs(Q[:, 2] - 0.006) - 0.007)
            return np.minimum(crown, brim) - 0.004
        out.append((fn, (-0.18, -0.19, -0.02), (0.18, 0.19, 0.10), paint_where((lambda Q: (Q[:, 2] > 0.014) & (Q[:, 2] < 0.044) & (_ellr(Q, a, b) < 1.15), c2), default=c1)))
    elif kind == "peaked":
        Rv = rx(-16).astype(np.float32)

        def fn(Q):
            t = np.clip(Q[:, 2] / 0.072, 0.0, 1.0)
            R = a + 0.020 * t
            rr = np.sqrt((Q[:, 0] / R) ** 2 + (Q[:, 1] / (R * 1.13)) ** 2)
            crown = np.maximum((rr - 1.0) * R, np.abs(Q[:, 2] - 0.036) - 0.036) - 0.004
            crown = sdf.smin(crown, sdf.ellipsoid(Q, (0, 0, 0.070), (0.108, 0.122, 0.020)), 0.01)
            V = (Q - np.array([0, -0.098, 0.004], np.float32)) @ Rv
            visor = sdf.ellipsoid(V, (0, 0, 0), (0.078, 0.060, 0.008))
            return np.minimum(crown, visor)
        out.append((fn, (-0.13, -0.18, -0.04), (0.13, 0.14, 0.10),
                    paint_where((lambda Q: (Q[:, 1] < -0.095) & (Q[:, 2] < 0.012), "black"), (lambda Q: (Q[:, 2] < 0.032), c2), default=c1)))
        out.append((lambda Q: sdf.sphere(Q, (0, -0.108, 0.047), 0.013), (-0.02, -0.13, 0.03), (0.02, -0.09, 0.065), "brass"))
    elif kind == "wide":
        R = (ry(7) @ rx(-5)).astype(np.float32)

        def fn(Q):
            Q = Q @ R
            br = _ellr(Q, 0.200, 0.215)
            th = np.arctan2(Q[:, 1], Q[:, 0])
            zb = 0.010 + (0.016 * np.sin(2 * th + 0.6) - 0.014) * br * br
            brim = np.maximum((br - 1.0) * 0.200, np.abs(Q[:, 2] - zb) - 0.007) - 0.003
            crown = np.maximum(sdf.ellipsoid(Q, (0, 0, 0.0), (a + 0.004, b + 0.004, 0.062)), -Q[:, 2])
            return sdf.smin(crown, brim, 0.014)
        out.append((fn, (-0.23, -0.24, -0.05), (0.23, 0.24, 0.09), paint_where((lambda Q: (Q[:, 2] > 0.012) & (Q[:, 2] < 0.040) & (_ellr(Q, a, b) < 1.2), c2), default=c1)))
        for i, (x, y, z, r, c) in enumerate(((0.070, -0.090, 0.040, 0.034, c3), (0.108, -0.050, 0.034, 0.028, "cream"), (0.030, -0.112, 0.034, 0.026, c2))):
            out.append((lambda Q, x=x, y=y, z=z, r=r: sdf.ellipsoid(Q, (x, y, z), (r, r, r * 0.8)), (x - r, y - r, z - r), (x + r, y + r, z + r), c))
    elif kind == "toque":
        R = ry(-6).astype(np.float32)

        def fn(Q):
            Q = Q @ R
            br = _ellr(Q, 0.118, 0.130)
            brim = np.maximum((br - 1.0) * 0.118, np.abs(Q[:, 2] - 0.006 - 0.012 * br ** 3) - 0.007) - 0.003
            crown = np.maximum(sdf.ellipsoid(Q, (0, 0, 0.0), (a + 0.002, b + 0.002, 0.070)), -Q[:, 2])
            return sdf.smin(crown, brim, 0.012)
        out.append((fn, (-0.14, -0.15, -0.03), (0.14, 0.15, 0.09), paint_where((lambda Q: (Q[:, 2] > 0.010) & (Q[:, 2] < 0.034) & (_ellr(Q, a, b) < 1.18), c2), default=c1)))
        out.append((lambda Q: sdf.ellipsoid(Q, (-0.075, -0.045, 0.040), (0.030, 0.030, 0.026)), (-0.11, -0.08, 0.01), (-0.04, -0.01, 0.07), c3))
    elif kind == "trilby":           # a soft felt hat with a pinched crown and a brim turned down in front (1920s to 1960s)
        def fn(Q):
            crown = np.maximum(sdf.ellipsoid(Q, (0, 0.004, 0.012), (a + 0.006, b + 0.008, 0.100)), Q[:, 2] - 0.098)
            crown = np.maximum(crown, -Q[:, 2])
            crown = np.maximum(crown, -sdf.ellipsoid(Q, (0, 0.010, 0.112), (0.020, 0.075, 0.030)))          # the crease along the top
            rr = _ellr(Q, 0.150, 0.168)
            zb = 0.004 + 0.016 * np.clip(-Q[:, 1] / 0.168, 0, 1) ** 2 * -1.0 + 0.010 * np.clip(Q[:, 1] / 0.168, 0, 1) ** 2
            brim = np.maximum((rr - 1.0) * 0.150, np.abs(Q[:, 2] - zb) - 0.006)
            return sdf.smin(crown, brim, 0.010) - 0.002
        out.append((fn, (-0.17, -0.19, -0.03), (0.17, 0.19, 0.12), paint_where((lambda Q: (Q[:, 2] > 0.010) & (Q[:, 2] < 0.032) & (_ellr(Q, a, b) < 1.16), c2), default=c1)))
    elif kind == "cloche":           # a close bell of felt pulled down to the brows (1920s and early 1930s)
        def fn(Q):
            d = sdf.ellipsoid(Q, (0, 0.006, 0.0), (a + 0.014, b + 0.014, 0.096))
            edge = Q[:, 2] + 0.030 - 0.22 * np.clip(Q[:, 1], -1, 1)                    # lower behind than in front
            d = np.maximum(d, -edge)
            lip = np.maximum(sdf.ellipsoid(Q, (0, 0.006, -0.0), (a + 0.030, b + 0.030, 0.10)), np.abs(edge - 0.010) - 0.009)
            return sdf.smin(d, lip, 0.008) - 0.002
        out.append((fn, (-0.14, -0.15, -0.09), (0.14, 0.15, 0.11), paint_where((lambda Q: (Q[:, 2] + 0.030 - 0.22 * Q[:, 1] < 0.034) & (Q[:, 2] + 0.030 - 0.22 * Q[:, 1] > 0.020), c2), default=c1)))
    elif kind == "headscarf":        # a square scarf over the hair, knotted under the chin (1940s to 1960s)
        def fn(Q):
            d = sdf.ellipsoid(Q, (0, 0.012, -0.030), (a + 0.012, b + 0.012, 0.118))
            d = np.maximum(d, -np.maximum(Q[:, 1] + 0.028, Q[:, 2] + 0.005))                # the face shows
            d = np.maximum(d, -(Q[:, 2] + 0.150))
            knot = sdf.ellipsoid(Q, (0, -0.050, -0.152), (0.020, 0.018, 0.016))
            return sdf.smin(d, knot, 0.012)
        out.append((fn, (-0.12, -0.13, -0.18), (0.12, 0.14, 0.10), c1))
    elif kind == "beanie":           # a knitted hat with a turned-up band
        def fn(Q):
            d = np.maximum(sdf.ellipsoid(Q, (0, 0.006, -0.004), (a + 0.010, b + 0.010, 0.098)), -(Q[:, 2] + 0.022))
            band = np.maximum(sdf.ellipsoid(Q, (0, 0.006, -0.004), (a + 0.017, b + 0.017, 0.10)), np.abs(Q[:, 2] + 0.004) - 0.018)
            return np.minimum(d, band) - 0.0015 * np.sin(np.arctan2(Q[:, 1], Q[:, 0]) * 40.0)
        out.append((fn, (-0.12, -0.13, -0.04), (0.12, 0.14, 0.11), c1))
    elif kind == "baseball":         # a peaked cotton cap (1980s on)
        Rv = rx(-10).astype(np.float32)

        def fn(Q):
            crown = np.maximum(sdf.ellipsoid(Q, (0, 0.006, -0.004), (a + 0.006, b + 0.006, 0.084)), -(Q[:, 2] + 0.008))
            V = (Q - np.array([0, -0.120, -0.002], np.float32)) @ Rv
            peak = np.maximum(sdf.ellipsoid(V, (0, 0, 0), (0.078, 0.072, 0.006)), V[:, 1] - 0.018)
            return np.minimum(crown, peak) - 0.001
        out.append((fn, (-0.12, -0.21, -0.04), (0.12, 0.13, 0.10), paint_where((lambda Q: Q[:, 1] < -0.10, c2), default=c1)))
    elif kind == "tophat":           # a tall silk hat (the Victorian gentleman)
        def fn(Q):
            t = np.clip(Q[:, 2] / 0.165, 0.0, 1.0)
            rr = _ellr(Q, a + 0.004 + 0.008 * t, b + 0.004 + 0.008 * t)
            crown = np.maximum((rr - 1.0) * a, np.abs(Q[:, 2] - 0.083) - 0.083)
            br = _ellr(Q, 0.136, 0.152)
            zb = 0.004 + 0.022 * np.clip(np.abs(Q[:, 0]) / 0.136, 0, 1.2) ** 4
            brim = np.maximum((br - 1.0) * 0.136, np.abs(Q[:, 2] - zb) - 0.006)
            return sdf.smin(crown, brim, 0.008) - 0.002
        out.append((fn, (-0.15, -0.17, -0.03), (0.15, 0.17, 0.19), paint_where((lambda Q: (Q[:, 2] > 0.010) & (Q[:, 2] < 0.036) & (_ellr(Q, a, b) < 1.2), c2), default=c1)))
    elif kind == "hardhat":          # a safety helmet with a short peak (1980s on, on site and on the track)
        def fn(Q):
            shell = np.maximum(sdf.ellipsoid(Q, (0, 0.004, -0.006), (a + 0.022, b + 0.022, 0.112)), -(Q[:, 2] + 0.014))
            rib = np.maximum(sdf.ellipsoid(Q, (0, 0.004, -0.004), (0.012, b + 0.030, 0.120)), -(Q[:, 2] - 0.02))
            peak = np.maximum(sdf.ellipsoid(Q, (0, -0.105, -0.012), (0.085, 0.060, 0.008)), Q[:, 1] + 0.07)
            return np.minimum(np.minimum(shell, rib), peak) - 0.001
        out.append((fn, (-0.14, -0.18, -0.04), (0.14, 0.15, 0.13), c1))
    elif kind == "headphones":       # over-ear headphones on bare hair (2000s on)
        def fn(Q):
            band = np.maximum(sdf.torus(Q, (0, 0.012, -0.040), 0.112, 0.009, axis=(0, 1, 0)), -(Q[:, 2] + 0.020))
            cups = np.minimum(sdf.ellipsoid(Q, (0.094, 0.012, -0.060), (0.020, 0.036, 0.040)), sdf.ellipsoid(Q, (-0.094, 0.012, -0.060), (0.020, 0.036, 0.040)))
            return np.minimum(band, cups)
        out.append((fn, (-0.13, -0.05, -0.11), (0.13, 0.07, 0.09), c1))
    elif kind == "bonnet":
        def fn(Q):
            d = sdf.ellipsoid(Q, (0, 0.030, -0.035), (0.097, 0.110, 0.100))
            line = (Q[:, 2] + 0.075) * 0.5 + (Q[:, 1] + 0.035) * 0.87
            d = np.maximum(d, -line)
            th = np.arctan2(Q[:, 2] + 0.05, Q[:, 0])
            frill = sdf.torus(Q, (0, -0.036, -0.050), 0.092, 0.016, axis=(0, 1, 0.25)) - 0.004 * np.sin(th * 11.0)
            frill = np.maximum(frill, -(Q[:, 2] + 0.11))
            return sdf.smin(d, frill, 0.012)
        out.append((fn, (-0.13, -0.10, -0.17), (0.13, 0.16, 0.08), c1))
    return out


# ---------------------------------------------------------------- which bones a part follows (read by rig.weights)

def _sm(x):
    x = np.clip(x, 0.0, 1.0)
    return x * x * (3 - 2 * x)


def torso_skin(T, coat_tail=False):
    """Pelvis, spine and chest by height up the trunk; a coat's skirt below the hips also gives way to the thighs."""
    def fn(P):
        Q = T.local(P)
        z, x = Q[:, 2], Q[:, 0]
        a = _sm((z - 0.99) / 0.12)
        b = _sm((z - 1.16) / 0.14)
        w = {"pelvis": 1 - a, "spine": a * (1 - b), "chest": a * b}
        if coat_tail:
            g = np.clip((0.90 - z) / 0.25, 0.0, 0.7)
            sl = _sm((x + 0.07) / 0.14)
            w["pelvis"] = w["pelvis"] * (1 - g)
            w["thigh_l"] = g * sl
            w["thigh_r"] = g * (1 - sl)
        return w
    return fn


def neck_skin(T):
    def fn(P):
        a = _sm((T.local(P)[:, 2] - 1.445) / 0.085)
        return {"chest": 1 - a, "head": a}
    return fn


def skirt_skin(V):
    """A long skirt hangs from the pelvis and is carried, more and more toward the hem, by the leg behind it."""
    def fn(P):
        Q = V.local(P)
        z, x = Q[:, 2], Q[:, 0]
        g = np.clip((0.95 - z) / 0.40, 0.0, 0.82)
        sl = _sm((x + 0.10) / 0.20)
        k = _sm((0.60 - z) / 0.24)
        return {"pelvis": 1 - g, "thigh_l": g * sl * (1 - k), "shin_l": g * sl * k, "thigh_r": g * (1 - sl) * (1 - k), "shin_r": g * (1 - sl) * k}
    return fn


SIDE = {1: "l", -1: "r"}
HUMAN_BONES = ["pelvis", "spine", "chest", "head", "upper_arm_l", "forearm_l", "hand_l", "upper_arm_r", "forearm_r", "hand_r",
               "thigh_l", "shin_l", "foot_l", "thigh_r", "shin_r", "foot_r"]


# ---------------------------------------------------------------- the figure

def build_person(spec, voxel=0.0045):
    """Sculpts one person from a spec dict (see people.py). Returns (high poly object, info dict with joints and anchors in metres)."""
    sex = spec.get("sex", "m")
    B = dims(sex)
    H = spec.get("height", 1.74 if sex == "m" else 1.62)
    k_head = spec.get("head_k", 1.04)
    s = (H - spec.get("hat_rise", 0.0)) / (1.495 + 0.227 * k_head)       # scale so the bare head top lands on H
    seed = spec.get("seed", 1)
    pose = spec.get("pose", {})
    out = spec.get("outfit", {})
    F = Field(seed)
    skin = out.get("skin", "skin")
    L = B["thigh"] + B["shin"]
    stance = pose.get("stance", "stand")
    w = pose.get("weight", 1)
    lean, roll, twist = pose.get("torso", (1.5, 2.5 * w if stance == "stand" else 0.0, 0.0))
    hy, hp, hr = pose.get("head", (0.0, 0.0, 0.0))
    info = {"spec": spec.get("id")}

    # ---- legs: feet are placed, the pelvis is set over them, knees come from IK
    feet = {}
    if stance == "stand":
        spread = pose.get("spread", 0.0)
        fwd = pose.get("step", 0.07)
        px = 0.032 * w
        feet[w] = (np.array([w * (0.082 + spread * 0.3), 0.012, B["ankle"]]), 9.0, 0.0)
        feet[-w] = (np.array([-w * (0.118 + spread), -fwd, B["ankle"] + pose.get("lift", 0.004)]), 24.0, 0.0)
        hipw = np.array([px + w * B["hip_w"], 0.0, 0.0])
        dxy = feet[w][0][:2] - hipw[:2]
        hz = B["ankle"] + math.sqrt((L - 0.005) ** 2 - dxy @ dxy)
        pelvis = np.array([px, 0.0, hz + 0.025])
        drop = {w: 0.004, -w: -0.007}
        pole = {1: np.array([0.25, -1.0, 0.0]), -1: np.array([-0.25, -1.0, 0.0])}
    elif stance == "walk":
        lead = pose.get("lead", 1)
        ph = pose.get("phase", "contact")
        if ph == "contact":
            st = pose.get("stride", 0.27)
            feet[lead] = (np.array([lead * 0.065, -st, B["ankle"] + 0.012]), 6.0, 14.0)
            feet[-lead] = (np.array([-lead * 0.065, st + 0.02, B["ankle"] + 0.075]), 6.0, -38.0)
            hz = B["ankle"] + 0.012 + math.sqrt((L - 0.01) ** 2 - st * st)
        else:   # passing: the lead leg carries, the other swings through with the knee bent
            feet[lead] = (np.array([lead * 0.06, 0.0, B["ankle"]]), 6.0, 0.0)
            feet[-lead] = (np.array([-lead * 0.07, 0.13, B["ankle"] + 0.13]), 6.0, -30.0)
            hz = B["ankle"] + L - 0.008
        pelvis = np.array([0.0, 0.0, hz + 0.025])
        drop = {1: 0.0, -1: 0.0}
        pole = {1: np.array([0.1, -1.0, 0.0]), -1: np.array([-0.1, -1.0, 0.0])}
    elif stance == "bind":   # the pose the rig is bound in: upright, feet under the hips, arms a little out from the body
        for sd in (1, -1):
            feet[sd] = (np.array([sd * 0.098, 0.0, B["ankle"]]), 8.0, 0.0)
        hz = B["ankle"] + math.sqrt((L - 0.004) ** 2 - 0.008 ** 2)
        pelvis = np.array([0.0, 0.0, hz + 0.025])
        drop = {1: 0.0, -1: 0.0}
        pole = {1: np.array([0.08, -1.0, 0.0]), -1: np.array([-0.08, -1.0, 0.0])}
        w = 0
        lean, roll, twist = 0.0, 0.0, 0.0
        hy, hp, hr = 0.0, 0.0, 0.0
    else:   # sit: the seat is at seat_h; thighs run forward, shins down
        seat = pose.get("seat_h", 0.46) / s
        fo = pose.get("feet_out", 0.40)
        cross = pose.get("ankles", (0.0, 0.0))
        feet[1] = (np.array([0.105, -fo - cross[0], B["ankle"]]), 12.0, 0.0)
        feet[-1] = (np.array([-0.105, -fo - cross[1], B["ankle"]]), 12.0, 0.0)
        pelvis = np.array([0.0, 0.0, seat + 0.12])
        drop = {1: -0.012, -1: -0.012}
        pole = {1: np.array([0.12, -0.6, 1.0]), -1: np.array([-0.12, -0.6, 1.0])}
        w = 0
    Rt = rz(twist) @ ry(roll) @ rx(lean)
    T = Frame((0, 0, B["pelvis_z"]), pelvis, Rt)                 # the torso
    V = Frame((0, 0, B["pelvis_z"]), pelvis, np.eye(3))          # hangs plumb from the pelvis (skirts)
    neck_w = T.w((0, 0.005, B["neck_z"]))
    Hd = Frame((0, 0.005, B["neck_z"]), neck_w, Rt @ rz(hy) @ ry(hr - roll * 0.8) @ rx(hp - lean * 0.7), k_head)
    hips, knees, ankles = {}, {}, {}
    for sd in (1, -1):
        hips[sd] = pelvis + np.array([sd * B["hip_w"], 0.0, -0.025 + drop[sd]])
        knees[sd], ankles[sd] = ik2(hips[sd], feet[sd][0], B["thigh"], B["shin"], pole[sd])

    lower = out.get("lower", "trousers")
    lp = out.get("lower_paint", "charcoal")
    shoe = out.get("shoes", "black")
    toes = {}
    for sd in (1, -1):
        yaw, pitch = math.radians(feet[sd][1]), math.radians(feet[sd][2])
        td = np.array([sd * math.sin(yaw) * math.cos(pitch), -math.cos(yaw) * math.cos(pitch), math.sin(pitch)])
        up = np.array([-td[0] * td[2], -td[1] * td[2], 1.0 - td[2] * td[2]])
        up = up / np.linalg.norm(up)
        an = ankles[sd]
        heel = an - td * 0.035 - up * 0.050
        toe = an + td * 0.172 - up * 0.056
        toes[sd] = toe
        F.skin = "foot_" + SIDE[sd]
        if out.get("soles"):          # trainers: a pale sole under a coloured upper (1980s on)
            shoe = paint_where((lambda P, an=an, up=up: P[:, 2] < an[2] - 0.062, out["soles"]), default=out.get("shoes", "black"))
        if lower in ("trousers", "dress_short", "shorts") or stance != "stand" or out.get("show_shoes", False):
            F.cap(heel, toe, 0.040, 0.031, shoe, k=0.0)
            F.cap(an - up * 0.02, an - up * 0.05 + td * 0.03, 0.040, 0.040, shoe, k=0.02)
            F.cap(heel - td * 0.004 - up * 0.02, heel + td * 0.02 - up * 0.02, 0.034, 0.034, shoe, k=0.0)
        else:
            F.cap(an + td * 0.09 - up * 0.052, toe + td * 0.035, 0.034, 0.028, shoe, k=0.0)   # a shoe tip under the hem
    if lower in ("trousers", "shorts"):
        # trouser_r: (thigh top, knee, knee, hem) radii; the default is the full trouser of 1905, slim (0.084, 0.062, 0.058, 0.046) is
        # a 1960s or 2010s cut, flared (0.090, 0.066, 0.064, 0.098) the 1970s bell-bottom, wide (0.096, 0.080, 0.080, 0.078) the 1940s or 2040s
        tr = out.get("trouser_r", (0.092, 0.071, 0.069, 0.061))
        F.skin = "pelvis"
        F.ell((0, 0.005, B["pelvis_z"] - 0.03), (B["hip_r"][0] + 0.004, B["hip_r"][1] + 0.002, 0.125), lp, k=0.0, frame=T, cloth=0.003)
        for sd in (1, -1):
            F.skin = "thigh_" + SIDE[sd]
            if lower == "shorts":     # to a hand above the knee, bare (or stockinged) legs below
                kp = hips[sd] + (knees[sd] - hips[sd]) * 0.86
                F.cap(hips[sd], kp, tr[0], tr[1] + 0.006, lp, k=0.045, cloth=0.008, cloth_f=(10.0, 10.0, 5.0))
                F.cap(hips[sd], knees[sd], 0.070, 0.050, out.get("legs_paint", skin), k=0.02)
                F.skin = "shin_" + SIDE[sd]
                F.cap(knees[sd], ankles[sd], 0.050, 0.038, out.get("legs_paint", skin), k=0.02)
                continue
            F.cap(hips[sd], knees[sd], tr[0], tr[1], lp, k=0.045, cloth=0.009, cloth_f=(10.0, 10.0, 5.0))
            F.skin = "shin_" + SIDE[sd]
            F.cap(knees[sd], ankles[sd] + np.array([0, 0, 0.012]), tr[2], tr[3], lp, k=0.03, cloth=0.009, cloth_f=(10.0, 10.0, 6.0))
    elif lower == "dress_short":      # legs under a short dress or skirt: a child's, or (leg_r) a woman's in stockings
        lgp = out.get("legs_paint", "charcoal")
        lr = out.get("leg_r", (0.072, 0.052, 0.050, 0.040))
        for sd in (1, -1):
            F.skin = "thigh_" + SIDE[sd]
            F.cap(hips[sd], knees[sd], lr[0], lr[1], lgp, k=0.03)
            F.skin = "shin_" + SIDE[sd]
            F.cap(knees[sd], ankles[sd], lr[2], lr[3], lgp, k=0.02)
            if len(lr) > 4:           # a calf
                F.cap(knees[sd] + (ankles[sd] - knees[sd]) * 0.18, knees[sd] + (ankles[sd] - knees[sd]) * 0.55, lr[4], lr[3], lgp, k=0.03)

    # ---- the torso and what is worn on it
    top = out.get("top", "jacket")
    tp = out.get("top_paint", "charcoal")
    F.skin = torso_skin(T, coat_tail=top in ("frock",))
    # what hangs below the hips (a jacket's skirt, a frock coat's tails, a working apron) follows the body late: cloth.follow
    F.soft = ("coat", lambda P: np.clip((0.95 - T.local(P)[:, 2]) / 0.26, 0.0, 1.0))
    tl, th = (-0.29, -0.22, 0.50), (0.29, 0.22, 1.52)
    inner = inner_paint(out.get("shirt", "white"), out.get("waistcoat"), out.get("tie"), out.get("belt"), B["waist_z"] - 0.01)
    if top in ("jacket", "waistcoat", "uniform", "frock", "coat"):
        F.local(torso_fn(B), tl, th, inner, frame=T)
        cfg = {"jacket": dict(hem=0.83, flare=0.018, vee=(1.43, 1.17, 0.070)),
               "waistcoat": dict(hem=1.0, flare=0.0, vee=(1.43, 1.24, 0.075), grow=0.010),
               "uniform": dict(hem=0.80, flare=0.016, vee=None),
               "frock": dict(hem=0.56, flare=0.040, vee=(1.43, 1.30, 0.050)),
               "coat": dict(hem=0.98, flare=0.0, vee=(1.43, 1.30, 0.045), grow=0.012)}[top]
        cfg.update(out.get("top_cfg", {}))
        jp = tp
        if out.get("quilt"):
            jp = paint_where((lambda P: np.sin(P[:, 2] * 2 * np.pi / 0.070) > 0.80, out["quilt"]), default=tp)
        if out.get("zip"):        # a zipped front: a thin line of another colour instead of buttons
            jp = paint_where((lambda P: (np.abs(P[:, 0]) < 0.006) & (P[:, 1] < 0.0), out["zip"]), default=jp) if not callable(jp) else paint_where(
                (lambda P: (np.abs(P[:, 0]) < 0.006) & (P[:, 1] < 0.0), out["zip"]), (lambda P: np.sin(P[:, 2] * 2 * np.pi / 0.070) > 0.80, out["quilt"]), default=tp)
        F.local(jacket_fn(B, **cfg), tl, th, jp, frame=T, cloth=0.008, cloth_f=(9.0, 9.0, 6.0))
        nb = out.get("buttons", {"jacket": 2, "waistcoat": 4, "uniform": 5, "frock": 4, "coat": 3}[top]) if not out.get("zip") else 0
        bp = out.get("button_paint", "black")
        ztop = (cfg["vee"][1] - 0.035) if cfg.get("vee") else 1.40
        zbot = max(cfg["hem"] + 0.08, 0.92)
        fsurf = torso_fn(B, cfg.get("grow", 0.014) + 0.004)
        rows = (-0.045, 0.045) if top == "frock" else (0.012,)
        for i in range(nb):
            z = ztop + (zbot - ztop) * (i / max(nb - 1, 1))
            for bx in rows:
                y = -0.02      # march forward to the coat's surface
                for _ in range(40):
                    if fsurf(np.array([[bx, y, z]], np.float32))[0] > 0.0:
                        break
                    y -= 0.006
                F.ell((bx, y + 0.004, z), (0.011, 0.008, 0.011), bp, frame=T)
    else:   # a blouse or the bodice of a dress: the torso itself, a little fuller
        rules = []
        if out.get("belt"):
            rules.append((lambda P: np.abs(P[:, 2] - (B["waist_z"] - 0.015)) < 0.018, out["belt"]))
        if out.get("bib"):     # the bib of a pinafore or apron
            rules.append((lambda P: (P[:, 1] < 0.0) & (np.abs(P[:, 0]) < 0.085) & (P[:, 2] < 1.36), out["bib"]))
        if out.get("yoke"):    # a contrasting collar and front
            rules.append((lambda P: (P[:, 2] > 1.36 - 0.5 * np.abs(P[:, 0])) & (P[:, 1] < 0.03), out["yoke"]))
        if out.get("quilt"):      # quilted bands of a padded jacket
            rules.append((lambda P: np.sin(P[:, 2] * 2 * np.pi / 0.070) > 0.80, out["quilt"]))
        F.local(torso_fn(B, out.get("top_grow", 0.007)), tl, th, paint_where(*rules, default=tp), frame=T, cloth=0.004)
    if out.get("work_apron"):      # a leather or sacking apron over trousers: bib to the chest, skirt to the knees
        def wapron(P, base=torso_fn(B, 0.016)):
            d = base(P)
            front = np.maximum(np.abs(P[:, 0]) - (0.105 + 0.07 * np.clip((1.20 - P[:, 2]) / 0.2, 0, 1)), P[:, 1] + 0.035)
            d = np.maximum(np.maximum(d, front), P[:, 2] - 1.34)
            skirt = sdf.box(P, (0, -0.142, 0.80), (0.175, 0.016, 0.26), 0.012)        # clear of the thighs: where they came through it the bake wrote trouser into the leather
            return np.minimum(d, skirt)
        F.skin = torso_skin(T, coat_tail=True)
        keep_soft = F.soft
        # the apron's skirt is cloth in front of the legs: it hangs and they push it (cloth.skirt), instead of the thighs coming through it
        F.soft = ("hem", lambda P: np.clip((1.0 - V.local(P)[:, 2]) / 0.5, 0.0, 1.0) ** 1.3, 0.016)
        F.local(wapron, tl, th, out["work_apron"], frame=T, cloth=0.004, bias=0.02)
        F.soft = keep_soft
        F.skin = torso_skin(T, coat_tail=top in ("frock",))
    if out.get("shawl"):
        def shawl(P, base=torso_fn(B, 0.030)):
            d = base(P)
            edge = 1.20 + 0.34 * np.abs(P[:, 0]) + 0.10 * np.sin(P[:, 0] * 40.0) * 0.1
            d = np.maximum(d, edge - P[:, 2])
            wedge = np.maximum(np.abs(P[:, 0]) - 0.20 * np.clip((P[:, 2] - 1.27) / 0.16, 0, 1), P[:, 1] + 0.02)
            return np.maximum(d, -wedge)
        F.local(shawl, tl, th, out["shawl"], frame=T, cloth=0.006)

    if out.get("vest"):            # a high-visibility vest over whatever is worn: two silver bands round the body (1985 on)
        vg = (cfg.get("grow", 0.014) if top in ("jacket", "waistcoat", "uniform", "frock", "coat") else out.get("top_grow", 0.007)) + 0.020
        F.skin = torso_skin(T)
        F.local(jacket_fn(B, hem=0.93, flare=0.0, vee=(1.44, 1.24, 0.060), grow=vg, overlap=False), tl, th,
                paint_where((lambda P: (np.abs(P[:, 2] - 1.02) < 0.016) | (np.abs(P[:, 2] - 1.19) < 0.016), "reflect"), default=out["vest"]),
                frame=T, cloth=0.003)
    if out.get("hood"):            # the hood of a parka, an anorak or a hooded top, lying on the back of the neck
        F.skin = neck_skin(T)
        F.local(lambda P: sdf.ellipsoid(P, (0, 0.085, 1.425), (0.105, 0.060, 0.065)), (-0.13, 0.0, 1.33), (0.13, 0.17, 1.52), out["hood"], frame=T, cloth=0.004)
        F.skin = torso_skin(T)

    # ---- a skirt hangs plumb from the pelvis
    F.soft = None
    F.skin = skirt_skin(V)

    def hang(layer=0.0):            # cloth.skirt: it hangs from the waist and the legs push it; `layer` keeps an apron outside the skirt it lies on
        return ("hem", lambda P: np.clip((1.0 - V.local(P)[:, 2]) / 0.9, 0.0, 1.0) ** 1.3, layer)
    if lower in ("skirt", "dress_short"):
        sk = dict(out.get("skirt_cfg", {}))
        if stance == "walk":
            lead = pose.get("lead", 1)
            sk.setdefault("sway", (0.0, -0.05))
            sk.setdefault("phase", 1.3 * lead)
        if stance == "sit":
            mk = (knees[1] + knees[-1]) / 2
            mh = (hips[1] + hips[-1]) / 2
            ma = (ankles[1] + ankles[-1]) / 2
            hem = sk.get("hem", 0.05)
            pts = [(hips[1], knees[1], 0.118, 0.108), (hips[-1], knees[-1], 0.118, 0.108), (mh, mk, 0.11, 0.10),
                   (knees[1], ankles[1] + np.array([0.02, -0.02, 0.0]), 0.105, 0.125), (knees[-1], ankles[-1] + np.array([-0.02, -0.02, 0.0]), 0.105, 0.125),
                   (mk, ma + np.array([0, -0.03, 0.0]), 0.10, 0.135)]

            def seated(P):
                d = np.full(len(P), 1.0, np.float32)
                for a_, b_, r0, r1 in pts:
                    d = sdf.smin(d, sdf.capsule(P, a_.astype(np.float32), b_.astype(np.float32), r0, r1), 0.09)
                return np.maximum(d, hem - P[:, 2])
            lo_ = np.min([np.minimum(p[0], p[1]) for p in pts], 0) - 0.16
            hi_ = np.max([np.maximum(p[0], p[1]) for p in pts], 0) + 0.16

            def seated_skin(P, hips=dict(hips), knees=dict(knees)):
                ky = (knees[1][1] + knees[-1][1]) / 2
                hy_ = (hips[1][1] + hips[-1][1]) / 2
                a = _sm((hy_ - 0.10 - P[:, 1]) / 0.16)                    # pelvis -> thighs, forward of the hips
                b = _sm((ky + 0.03 - P[:, 1]) / 0.10) * _sm((knees[1][2] - 0.02 - P[:, 2]) / 0.12)     # thighs -> shins, below the knees
                sl = _sm((P[:, 0] + 0.06) / 0.12)
                return {"pelvis": 1 - a, "thigh_l": a * (1 - b) * sl, "thigh_r": a * (1 - b) * (1 - sl), "shin_l": a * b * sl, "shin_r": a * b * (1 - sl)}
            F.skin = seated_skin
            F.add(seated, lo_, hi_, lp, cloth=0.006)
        else:
            fn = skirt_fn(top=B["waist_z"] - 0.01, **sk)
            lo_, hi_ = (-0.42, -0.42, sk.get("hem", 0.035) - 0.01), (0.42, 0.48, B["waist_z"])
            band = out.get("waistband")
            wz_ = B["waist_z"] - 0.01
            F.soft = hang()
            F.local(fn, lo_, hi_, paint_where((lambda P: P[:, 2] > wz_ - 0.032, band), default=lp) if band else lp, frame=V, cloth=0.003, bias=0.012)
            F.soft = None
            if stance == "walk":     # the leading leg pushes the cloth forward
                lead = pose.get("lead", 1)
                F.cap(knees[lead] + np.array([0, 0.02, 0.05]), ankles[lead] + np.array([0, 0.03, 0.09]), 0.11, 0.13, lp, k=0.10, cloth=0.004)
            if out.get("apron"):
                sk2 = dict(sk)
                sk2["grow"] = 0.010
                base = skirt_fn(top=B["waist_z"] - 0.01, **sk2)
                az = out.get("apron_hem", 0.26)

                def apron(P):
                    d = base(P) / 0.8
                    da = np.abs(np.arctan2(P[:, 0], -P[:, 1]))
                    return np.maximum(d, np.maximum((da - 0.95) * 0.15, az - P[:, 2]))
                F.soft = hang(0.012)
                F.local(apron, lo_, hi_, out["apron"], frame=V, cloth=0.003, bias=0.03)
                F.soft = None
            if out.get("underskirt"):    # a long coat's skirt stops short and the dress shows below it
                us = dict(sk)
                us.update(hem=0.035, r_hem=(sk.get("r_hem", (0.285, 0.30))[0] - 0.012, sk.get("r_hem", (0.285, 0.30))[1] - 0.012), phase=0.9)
                F.soft = hang(-0.006)
                F.local(skirt_fn(top=B["waist_z"] - 0.01, **us), lo_, hi_, out["underskirt"], frame=V, cloth=0.003)
                F.soft = None

    # ---- neck and head
    nr = B["neck_r"]
    F.skin = neck_skin(T)
    F.cap(T.w((0, 0.012, B["neck_z"] - 0.04)), Hd.w((0, -0.004, 1.535)), nr[0], nr[1] * k_head, skin, k=0.02)
    col = out.get("collar", "white" if sex == "m" else None)
    if col:
        ch = B["neck_z"] + out.get("collar_h", 0.034)
        cr = nr[0] + 0.007
        F.local(lambda P: np.maximum(sdf.capsule(P, (0, 0.012, B["neck_z"] - 0.03), (0, 0.004, ch + 0.03), cr, cr - 0.002), P[:, 2] - ch),
                (-0.08, -0.08, 1.40), (0.08, 0.09, ch + 0.005), col, frame=T)
    hb = ((-0.11, -0.13, 1.47), (0.11, 0.13, 1.74))
    F.skin = "head"
    hair = out.get("hair", "short" if sex == "m" else "nape")
    F.local(head_fn, *hb, face_paint(skin, out.get("hair_paint", "hair_brown")), k=0.02, frame=Hd)
    if hair != "none":
        F.local(hair_fn(hair, bool(out.get("hat"))), (-0.12, -0.13, 1.33), (0.12, 0.17, 1.80), out.get("hair_paint", "hair_brown"), frame=Hd)
    if out.get("beard"):
        F.local(beard_fn(out["beard"]), (-0.10, -0.13, 1.47), (0.10, 0.06, 1.62), out.get("beard_paint", out.get("hair_paint", "hair_brown")), frame=Hd)
    hat = out.get("hat")
    if hat:
        hz_ = out.get("hat_z", 1.656 if hair in ("short", "bald") else 1.682)
        Hh = Frame((0, 0, 0), Hd.w((0, 0.010, hz_)), Hd.R @ rz(out.get("hat_yaw", 0.0)), k_head * out.get("hat_k", 1.0))
        for fn, lo_, hi_, p in hat_parts(hat, *out.get("hat_paints", ("black", "black", "red"))):
            F.local(fn, lo_, hi_, p, frame=Hh)
        info["hat_top"] = float(Hh.w((0, 0, 0.1))[2])

    # ---- arms
    sleeve = out.get("sleeve", tp)
    rolled = out.get("rolled", False)
    wide = {"jacket": 0.0, "uniform": 0.0, "frock": 0.002, "coat": -0.004}.get(top, -0.008) + out.get("sleeve_grow", 0.0)
    if sex == "f":
        wide -= 0.006
    hands = {}
    arms = {1: pose.get("arm_l", ("fk", 2, 7, 12, 3)), -1: pose.get("arm_r", ("fk", -3, 7, 10, 3))}
    if stance == "bind":
        arms = {1: ("fk", 0, BIND_ABDUCT, 0, 0), -1: ("fk", 0, BIND_ABDUCT, 0, 0)}
    shoulders, elbows, wrists = {}, {}, {}
    for sd in (1, -1):
        sh = T.w((sd * B["sh_w"], 0.008, B["sh_z"] - 0.015))
        a = arms[sd]
        if a[0] == "fk":
            _, fu, au, bend, inward = a[:5]
            el = sh + ldir(fu, au, sd) * B["uarm"]
            fd = ldir(fu + bend, au - inward, sd)
            wr = el + fd * B["farm"]
        else:
            tgt = np.asarray(a[1], float) + (pelvis - np.array([0.0, 0.0, B["pelvis_z"]]))
            pl = np.asarray(a[2], float) if len(a) > 2 else np.array([sd * 0.6, 1.0, -0.3])
            el, wr = ik2(sh, tgt, B["uarm"], B["farm"], pl)
            fd = (wr - el) / np.linalg.norm(wr - el)
        r0, r1, r2 = 0.058 + wide, 0.049 + wide, 0.042 + wide
        shoulders[sd], elbows[sd], wrists[sd] = sh, el, wr
        F.skin = "upper_arm_" + SIDE[sd]
        sp_ = sleeve
        if out.get("quilt") and out.get("quilt_sleeves", True):
            sp_ = paint_where((lambda P: np.sin(P[:, 2] * 2 * np.pi / 0.070) > 0.80, out["quilt"]), default=sleeve)
        if out.get("sleeve_len") == "short":      # a T-shirt or a summer dress: the sleeve stops half way down the upper arm
            F.cap(sh, sh + (el - sh) * 0.48, r0 + 0.004, r1 + 0.006, sp_, k=0.03, cloth=0.006)
            F.cap(sh, el, 0.046, 0.040, skin, k=0.02)
            F.skin = "forearm_" + SIDE[sd]
            F.cap(el, wr, 0.040, 0.031, skin, k=0.01)
            hands[sd] = wr + fd * 0.055
            F.skin = "hand_" + SIDE[sd]
            if a[-1] != "nohand":
                F.cap(wr - fd * 0.01, wr + fd * 0.012, 0.030, 0.029, skin, k=0.01)
                hand_parts(F, wr, fd, skin, sd)
            shoulders[sd], elbows[sd], wrists[sd] = sh, el, wr
            continue
        F.cap(sh, el, r0, r1, sp_, k=0.03, cloth=0.008, cloth_f=(12.0, 12.0, 9.0))
        if out.get("shawl"):
            F.cap(sh, sh + (el - sh) * 0.72, r0 + 0.022, r1 + 0.026, out["shawl"], k=0.03, cloth=0.006)
        F.skin = "forearm_" + SIDE[sd]
        if rolled:
            F.cap(el, el + fd * 0.05, r1 + 0.006, r1 + 0.004, sleeve, k=0.0)
            F.cap(el, wr, 0.040, 0.031, skin, k=0.01)
        else:
            F.cap(el, wr - fd * 0.01, r1, r2, sp_, k=0.025, cloth=0.008, cloth_f=(12.0, 12.0, 9.0))
            cuff = out.get("cuff", "white" if (sex == "m" and top in ("jacket", "frock", "uniform")) else None)
            if cuff:
                F.cap(wr - fd * 0.02, wr + fd * 0.012, r2 - 0.005, r2 - 0.006, cuff, k=0.0)
        hands[sd] = wr + fd * 0.055
        F.skin = "hand_" + SIDE[sd]
        if a[-1] != "nohand":
            hp_ = out.get("gloves", skin)
            F.cap(wr - fd * 0.01, wr + fd * 0.012, 0.030, 0.029, hp_, k=0.01)                         # the wrist
            hand_parts(F, wr, fd, hp_, sd)
    info.update(hands={k_: (v * s).tolist() for k_, v in hands.items()}, pelvis=(pelvis * s).tolist())

    # ---- things carried (positions in the figure's standard coordinates, relative to a hand)
    for item in spec.get("carry", ()):
        kind, sd = item[0], item[1]
        h = hands[sd]
        F.skin = "hand_" + SIDE[sd]
        fr = WORLD
        if stance == "bind":      # sculpted for an arm hanging plumb, then swung out with the arm about the shoulder
            fr = Frame(shoulders[sd], shoulders[sd], ry(-BIND_ABDUCT * sd))
            h = shoulders[sd] + np.array([0.0, 0.0, -(B["uarm"] + B["farm"] + 0.055)])
        if kind == "suitcase":
            c = h + np.array([0.0, 0.0, -0.215])
            F.box(c, (0.062, 0.215, 0.145), 0.022, item[2] if len(item) > 2 else "leather", R=rz(4 * sd), frame=fr)
            F.box(c, (0.066, 0.219, 0.018), 0.006, "leather_dark", R=rz(4 * sd), frame=fr)
            for dy in (-0.12, 0.12):
                F.box(c + np.array([0, dy, 0]), (0.067, 0.014, 0.149), 0.005, "leather_dark", R=rz(4 * sd), frame=fr)
            F.cap(h + np.array([0, -0.05, -0.065]), h + np.array([0, 0.05, -0.065]), 0.012, 0.012, "leather_dark", frame=fr)
        elif kind == "bag":
            if BAG_BOX:          # a handbag or briefcase with flat sides, a top and a handle in the hand (the decades; 1905 kept its round bag)
                c = h + np.array([0.0, 0.0, -0.165])
                F.box(c, (0.040, 0.140, 0.105), 0.022, item[2] if len(item) > 2 else "leather", frame=fr)
                F.box(c + np.array([0, 0, 0.098]), (0.042, 0.142, 0.010), 0.006, "leather_dark", frame=fr)
                for dy in (-0.045, 0.045):
                    F.cap(h + np.array([0, dy * 0.6, -0.005]), c + np.array([0, dy, 0.105]), 0.007, 0.007, "leather_dark", frame=fr)
            else:
                c = h + np.array([0.0, 0.0, -0.17])
                F.ell(c, (0.060, 0.13, 0.10), item[2] if len(item) > 2 else "leather", k=0.0, frame=fr)
                F.cap(h + np.array([0, -0.06, -0.08]), h + np.array([0, 0.06, -0.08]), 0.012, 0.012, "leather_dark", frame=fr)
        elif kind == "umbrella":
            tip = np.array([h[0] + sd * 0.02, h[1] - 0.05, 0.0])
            F.cap(h + np.array([0, 0, 0.03]), tip + (h - tip) * 0.12, 0.024, 0.016, "black", cloth=0.003, frame=fr)
            F.cap(tip + (h - tip) * 0.12, tip, 0.008, 0.007, "wood_dark", frame=fr)
            F.cap(h + np.array([0, 0, 0.03]), h + np.array([0, 0.035, 0.065]), 0.011, 0.011, "wood_pale", frame=fr)
        elif kind == "cane":
            tip = np.array([h[0] + sd * 0.03, h[1] - 0.10, 0.0])
            F.cap(h + np.array([0, 0, 0.02]), tip, 0.011, 0.009, "wood_dark", frame=fr)
            F.ell(h + np.array([0, 0, 0.035]), (0.02, 0.02, 0.02), "brass", frame=fr)
        elif kind == "basket":
            c = h + np.array([sd * 0.015, -0.02, -0.19])

            def bfn(Q):
                rr = np.sqrt((Q[:, 0] / 0.115) ** 2 + (Q[:, 1] / 0.155) ** 2)
                t = np.clip((Q[:, 2] + 0.08) / 0.16, 0.0, 1.0)
                d = (rr - (0.80 + 0.2 * t)) * 0.115
                d = np.maximum(d, np.abs(Q[:, 2]) - 0.08)
                return d - 0.0025 * np.sin(Q[:, 2] * 260.0) - 0.004
            bf = Frame((0, 0, 0), fr.w(c), fr.R)
            F.local(bfn, (-0.19, -0.19, -0.19), (0.19, 0.19, 0.19), "wicker", frame=bf)
            F.local(lambda Q: sdf.torus(Q, np.array([0, 0, 0.07], np.float32), 0.118, 0.011, axis=(0, 1, 0)), (-0.2, -0.2, -0.2), (0.2, 0.2, 0.25), "wicker", frame=bf)
            F.ell(c + np.array([0, 0, 0.07]), (0.095, 0.13, 0.045), item[2] if len(item) > 2 else "white", cloth=0.006, frame=fr)
        elif kind == "paper":      # a folded paper held before the chest, no print
            c = (hands[1] + hands[-1]) / 2 + np.array([0, -0.02, 0.07])

            def newsprint(P, c=c):          # grey columns of print on greyish paper: what a newspaper is from across a platform. No letters.
                o = np.full(len(P), INDEX["newsprint"], np.int32)
                dx, dz = P[:, 0] - c[0], P[:, 2] - c[2]
                cols = (np.abs(((dx + 0.17) % 0.085) - 0.0425) < 0.033) & (np.abs(dx) < 0.155) & (np.abs(dz) < 0.095)
                o[cols & (np.sin(dz * 2 * np.pi / 0.017) > -0.25)] = INDEX["print"]
                return o
            F.box(c, (0.17, 0.012, 0.12), 0.006, newsprint, R=rx(-28), cloth=0.002)
        elif kind == "parcel":
            c = h + np.array([sd * -0.03, -0.03, 0.02])
            F.box(c, (0.10, 0.07, 0.13), 0.012, item[2] if len(item) > 2 else "sack", R=rz(15 * sd) @ rx(12), frame=fr)
        elif kind == "flag":
            top_ = h + np.array([sd * 0.02, -0.02, 0.36])
            F.cap(h + np.array([0, 0, -0.07]), top_, 0.012, 0.011, "wood_pale", frame=fr)
            c = top_ + np.array([-sd * 0.16, 0.0, -0.11])

            def ffn(Q):
                yy = Q[:, 1] - 0.022 * np.sin(Q[:, 0] * 22.0 + 1.0) - 0.012 * np.sin(Q[:, 2] * 18.0)
                d = np.maximum(np.maximum(np.abs(Q[:, 0]) - 0.16, np.abs(Q[:, 2]) - 0.11), np.abs(yy) - 0.009)
                return d * 0.8
            F.local(ffn, (-0.2, -0.2, -0.2), (0.2, 0.2, 0.2), "flag_green", frame=Frame((0, 0, 0), fr.w(c), fr.R))
        elif kind == "truck":     # a porter's sack truck standing on its toe plate; its own bones: "truck" and, for the wheels, "truck_wheel"
            base = np.array([item[2] if len(item) > 2 else h[0], item[3] if len(item) > 3 else h[1] - 0.02, 0.0])
            topz = item[4] if len(item) > 4 else h[2] - 0.035
            lean_y = 0.16
            F.skin = "truck"
            for sx in (-1, 1):
                F.cap(base + np.array([sx * 0.19, lean_y, 0.11]), np.array([base[0] + sx * 0.15, base[1], topz]), 0.021, 0.019, "wood")
                F.cap(base + np.array([sx * 0.19, lean_y, 0.11]), base + np.array([sx * 0.19, lean_y - 0.03, 0.03]), 0.021, 0.021, "wood")
            for t in (0.22, 0.50, 0.78):
                z = 0.11 + (topz - 0.11) * t
                y = lean_y * (1 - t)
                xw = 0.19 - 0.04 * t
                F.cap(base + np.array([-xw, y, z]), base + np.array([xw, y, z]), 0.016, 0.016, "wood")
            F.cap(np.array([base[0] - 0.17, base[1], topz]), np.array([base[0] + 0.17, base[1], topz]), 0.020, 0.020, "wood")
            F.box(base + np.array([0, lean_y - 0.13, 0.022]), (0.20, 0.11, 0.012), 0.004, "iron")
            F.cap(base + np.array([-0.24, lean_y + 0.03, 0.115]), base + np.array([0.24, lean_y + 0.03, 0.115]), 0.014, 0.014, "iron")
            F.skin = "truck_wheel"
            for sx in (-1, 1):
                cw = base + np.array([sx * 0.245, lean_y + 0.03, 0.115])
                F.add(lambda P, cw=cw.astype(np.float32): np.minimum(sdf.torus(P, cw, 0.092, 0.022, axis=(1, 0, 0)),
                                                                     sdf.cylinder(P, cw - np.array([0.012, 0, 0], np.float32), cw + np.array([0.012, 0, 0], np.float32), 0.09) - 0.004),
                      cw - 0.13, cw + 0.13, "iron")
            info["truck"] = {"axle": base + np.array([0.0, lean_y + 0.03, 0.115]), "handle": np.array([base[0], base[1], topz]), "wheel_r": 0.114}
        elif kind == "wheelie":    # a wheeled suitcase drawn behind on its wheels by the handle (1990s on)
            tilt = math.radians(40.0)
            ax = np.array([0.0, -math.sin(tilt), math.cos(tilt)])          # up the case, leaning toward the hand
            hand = h + np.array([0.0, 0.0, -0.02])
            top = hand - ax * 0.42                                          # where the handle goes in
            c = top - ax * 0.27              # (bound to the hand: the arm hangs and the case trails behind it on its wheels in every clip)
            Rc = rx(40.0)
            F.box(c, (0.17, 0.11, 0.26), 0.03, item[2] if len(item) > 2 else "black_tech", R=Rc, frame=fr)
            for sx in (-0.03, 0.03):
                F.cap(hand + np.array([sx, 0.0, 0.0]), top + np.array([sx, 0.0, 0.0]), 0.006, 0.006, "steel", frame=fr)
            F.cap(hand + np.array([-0.035, 0, 0]), hand + np.array([0.035, 0, 0]), 0.011, 0.011, "black_tech", frame=fr)
            bot = c - ax * 0.26
            for sx in (-0.13, 0.13):
                F.cap(bot + np.array([sx - 0.012, 0.06, 0.0]), bot + np.array([sx + 0.012, 0.06, 0.0]), 0.028, 0.028, "black_tech", frame=fr)
        elif kind == "phone":      # a phone in the hand, screen to the palm (2005 on)
            F.box(h + np.array([0.0, -0.016, -0.028]), (0.0045, 0.036, 0.074), 0.004, "phone_black", R=rx(-8), frame=fr)
        elif kind == "coffee":     # a takeaway cup (2000 on)
            c = h + np.array([0.0, -0.040, -0.004])
            F.cap(c - np.array([0, 0, 0.055]), c + np.array([0, 0, 0.050]), 0.030, 0.040, "cup_white", frame=fr)
            F.cap(c + np.array([0, 0, 0.050]), c + np.array([0, 0, 0.062]), 0.042, 0.040, item[2] if len(item) > 2 else "black_tech", frame=fr)
        elif kind == "carrier":    # a carrier bag of shopping (1970s on): plastic, or a cloth bag in The Quiet
            c = h + np.array([0.0, 0.0, -0.21])
            F.box(c, (0.045, 0.150, 0.150), 0.040, item[2] if len(item) > 2 else "plastic_white", cloth=0.008, frame=fr)
            for dy in (-0.05, 0.05):          # the handles, gathered in the hand
                F.cap(h + np.array([0.0, dy * 0.3, -0.01]), c + np.array([0.0, dy, 0.14]), 0.008, 0.008, item[2] if len(item) > 2 else "plastic_white", frame=fr)
        elif kind in ("backpack", "shoulderbag"):
            F.skin = torso_skin(T)
            col = item[2] if len(item) > 2 else "black_tech"
            if kind == "backpack":   # on both shoulders (1980s on)
                F.local(lambda P: sdf.box(P, (0, 0.205, 1.20), (0.135, 0.062, 0.185), 0.045), (-0.18, 0.12, 0.96), (0.18, 0.30, 1.44), col, frame=T)
                for sx in (-1, 1):
                    F.local(lambda P, sx=sx: sdf.capsule(P, (sx * 0.085, 0.150, 1.38), (sx * 0.105, -0.115, 1.27), 0.014, 0.012),
                            (-0.16, -0.16, 1.20), (0.16, 0.18, 1.45), col, frame=T)
            else:                    # across the body, the bag at the hip on the other side
                F.local(lambda P: sdf.capsule(P, (sd * 0.13, 0.0, 1.41), (-sd * 0.17, -0.03, 0.98), 0.024, 0.024),
                        (-0.24, -0.16, 0.90), (0.24, 0.16, 1.46), col, frame=T)
                F.local(lambda P: sdf.box(P, (-sd * 0.205, -0.02, 0.92), (0.035, 0.120, 0.095), 0.025), (-0.30, -0.20, 0.78), (0.30, 0.16, 1.05), col, frame=T)
        elif kind == "pram":       # a pram pushed in front (1920s on): body, hood, handle on the bone "truck", rear wheels "truck_wheel", front "pram_wheel_f"
            col = item[2] if len(item) > 2 else "navy"
            style = item[3] if len(item) > 3 else "coach"
            r_w = 0.17 if style == "coach" else 0.085
            ry_, fy = -0.56, (-1.14 if style == "coach" else -1.00)
            F.skin = "truck"
            if style == "coach":     # the high coach-built pram: a deep boat of a body on C-springs, a folding hood at the back
                def boat(P):         # a deep body, narrower at the foot, its top edge rolled
                    t = np.clip((-P[:, 1] - 0.47) / 0.76, 0.0, 1.0)
                    hw = 0.235 - 0.035 * t * t
                    d = sdf.box(P * np.array([1.0, 1.0, 1.0], np.float32), (0, -0.85, 0.60), (0.20, 0.38, 0.15), 0.07)
                    return np.maximum(d, np.abs(P[:, 0]) - hw)
                F.local(boat, (-0.3, -1.3, 0.4), (0.3, -0.4, 0.8), col)
                F.cap(np.array([-0.21, -0.48, 0.76]), np.array([-0.19, -1.22, 0.76]), 0.016, 0.016, "black_tech")
                F.cap(np.array([0.21, -0.48, 0.76]), np.array([0.19, -1.22, 0.76]), 0.016, 0.016, "black_tech")

                def hood(P):         # a folding hood: a shell over the head end, open toward the foot, its ribs showing
                    c = np.array([0, -0.60, 0.74], np.float32)
                    outer = sdf.ellipsoid(P, c, (0.235, 0.20, 0.24))
                    inner = sdf.ellipsoid(P, c, (0.215, 0.18, 0.22))
                    d = np.maximum(outer, -inner)
                    d = np.maximum(d, 0.745 - P[:, 2])
                    d = np.maximum(d, -(P[:, 1] + 0.62) - 0.0)          # nothing ahead of the hood's front edge
                    th = np.arctan2(P[:, 2] - 0.74, -(P[:, 1] + 0.60))
                    return d - 0.004 * np.cos(th * 9.0)
                F.local(hood, (-0.3, -0.85, 0.7), (0.3, -0.35, 1.0), "black_tech")
                for sx in (-0.2, 0.2):
                    for ay in (ry_, fy):
                        F.cap(np.array([sx, ay, r_w]), np.array([sx, ay * 0.55 + -0.85 * 0.45, 0.48]), 0.010, 0.010, "steel")
                bar_z, bar_y = 1.00, -0.30
                F.cap(np.array([-0.21, -0.50, 0.70]), np.array([-0.21, bar_y, bar_z]), 0.012, 0.012, "steel")
                F.cap(np.array([0.21, -0.50, 0.70]), np.array([0.21, bar_y, bar_z]), 0.012, 0.012, "steel")
            else:                    # a pushchair: a light frame, a slung seat and a hood
                F.box((0, -0.78, 0.50), (0.17, 0.15, 0.16), 0.05, col)
                F.local(lambda P: np.maximum(sdf.ellipsoid(P, (0, -0.70, 0.68), (0.19, 0.15, 0.16)), 0.66 - P[:, 2]), (-0.25, -0.9, 0.6), (0.25, -0.5, 0.86), col)
                bar_z, bar_y = 0.98, -0.32
                for sx in (-0.17, 0.17):
                    F.cap(np.array([sx, ry_, r_w]), np.array([sx, bar_y, bar_z]), 0.011, 0.011, "black_tech")
                    F.cap(np.array([sx, fy, r_w]), np.array([sx, -0.70, 0.55]), 0.010, 0.010, "black_tech")
            F.cap(np.array([-0.23, bar_y, bar_z]), np.array([0.23, bar_y, bar_z]), 0.016, 0.016, "black_tech")
            for bone, ay in (("truck_wheel", ry_), ("pram_wheel_f", fy)):
                F.skin = bone
                for sx in ((-0.25, 0.25) if style == "coach" else (-0.19, 0.19)):
                    cw = np.array([sx, ay, r_w], np.float32)
                    F.add(lambda P, cw=cw, rw=r_w: np.minimum(sdf.torus(P, cw, rw - 0.014, 0.014, axis=(1, 0, 0)),
                                                              sdf.cylinder(P, cw - np.array([0.008, 0, 0], np.float32), cw + np.array([0.008, 0, 0], np.float32), rw - 0.02) - 0.002),
                          cw - r_w - 0.03, cw + r_w + 0.03, "black_tech")
            info["truck"] = {"axle": np.array([0.0, ry_, r_w]), "handle": np.array([0.0, bar_y, bar_z]), "wheel_r": r_w}
            info.setdefault("extra_joints", {})["pram_front"] = np.array([0.0, fy, r_w])
        elif kind == "reins":
            pass
    # the ground: flat soles
    F.add(lambda P: P[:, 2], (-2, -2, -1), (2, 2, 0.0), "black", cut=True)
    org = pelvis[:2] if stance == "sit" else (ankles[1][:2] + ankles[-1][:2]) / 2
    for item in spec.get("extra_parts", ()):
        item(F, {"hands": hands, "pelvis": pelvis, "knees": knees, "ankles": ankles, "T": T, "shoulders": shoulders, "info": info})
    high = F.mesh(voxel, name=(spec.get("id", "person") + "_high"), scale=s, drop=0.012, shift=(float(org[0]), float(org[1])))
    info["scale"] = s
    info["height"] = H
    info["field"] = F
    J = {"pelvis": pelvis, "spine": T.w((0, 0.0, 1.06)), "chest": T.w((0, 0.0, 1.22)), "neck": T.w((0, 0.008, 1.475)), "head_top": Hd.w((0, 0.0, 1.73)),
         "hat": Hd.w((0, -0.11, 1.70))}
    for sd in (1, -1):
        e = SIDE[sd]
        yaw = math.radians(feet[sd][1])
        fd = np.array([sd * math.sin(yaw), -math.cos(yaw), 0.0])
        J.update({"hip_" + e: hips[sd], "knee_" + e: knees[sd], "ankle_" + e: ankles[sd], "toe_" + e: np.array([*(ankles[sd] + fd * 0.19)[:2], 0.0]),
                  "heel_" + e: np.array([*(ankles[sd] - fd * 0.065)[:2], 0.0]), "shoulder_" + e: shoulders[sd], "elbow_" + e: elbows[sd], "wrist_" + e: wrists[sd],
                  "palm_" + e: hands[sd]})
    J.update(info.pop("extra_joints", {}))          # grips of tools and the like, put there by extra_parts
    if "truck" in info:
        J["truck_axle"], J["truck_handle"] = info["truck"]["axle"], info["truck"]["handle"]
        info["truck_wheel_r"] = info["truck"]["wheel_r"] * s
        del info["truck"]
    info["joints"] = {k: F.to_mesh(v) for k, v in J.items()}
    info["dims"] = B
    return high, info
