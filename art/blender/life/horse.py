"""Horses of 1905, sculpted for the quadruped rig (quad.py): a heavy cart horse in harness and a lighter horse at grass.

Real proportions, taken from the animal and not rounded off: the withers stand 1.68 m (16.2 hands) on the cart horse, the body
is as long as it is high, the chest is half the height deep, the forearm is long and the cannon short, the hind leg angles at
stifle and hock, the head is two fifths of a metre deep at the jaw and tapers to the muzzle. What can be seen under the hide
is there: the shoulder blade and the point of the shoulder, the elbow, the knee flat in front, tendons behind the cannon,
fetlock, sloping pastern and a broad hoof; the point of the hip, the two rounded quarters with the spine's groove between
them, the stifle, the gaskin, the point of the hock and the hamstring above it; the crest of the neck, the jowl, the flat
cheeks, the orbit, the nostrils.

The cart horse wears what a horse in shafts wears: a padded collar with brass hames, trace chains hooked back to the shaft
tugs, a cart saddle with terrets, girth, back strap, crupper and breeching, a bridle with blinkers. Its legs are white and
feathered from knee and hock. Mane, forelock, tail and feather are tagged soft (cloth.py), so they follow the movement late.

Front is -Y, up +Z, +X the horse's left. Metres. The mesh origin is the one the first pass used: on the ground, 0.28 m behind
the fore hooves, so a horse stands between the shafts of a cart where it stood before.
"""
import math

import numpy as np

from common import Field, INDEX, sdf
from quad import _sm, below, body_skin, chain_skin, head_frame, limb_skin
from rig import rx, ry, rz


def from_line(pts, reach, power=1.0):
    """Softness that grows with distance from a polyline (the crest a mane grows from): 0 on it, 1 at `reach` metres."""
    pts = [np.asarray(p, np.float32) for p in pts]

    def fn(P):
        d = np.full(len(P), 1e9, np.float32)
        for a, b in zip(pts[:-1], pts[1:]):
            d = np.minimum(d, sdf.capsule(P, a, b, 0.0, 0.0))
        return np.clip(d / reach, 0.0, 1.0) ** power
    return fn


def sculpt_horse(kind="cart", seed=1, voxel=0.0072):
    """kind: "cart" (a bay heavy horse in cart harness, white feathered legs, a blaze) or "field" (a lighter dapple grey, unharnessed).
    Returns (high poly, info) with the field, the joints of the quad rig and the two extra pivots per side it uses for shoulder and quarter."""
    cart = kind == "cart"
    W = 1.0 if cart else 0.86            # how broad the trunk is
    L = 1.0 if cart else 0.80            # how thick the bone of the legs
    LM = 1.0 if cart else 0.92           # and the muscle above knee and hock
    HF = 1.0 if cart else 0.80           # hoof size
    NK = 1.0 if cart else 0.84           # depth and breadth of the neck
    size = 1.0 if cart else 0.93         # 16.2 hands against 15.1
    F = Field(seed)
    nz = sdf.Noise(seed * 7 + 3)
    off = np.array([seed * 1.3, seed * 2.1, seed * 0.7], np.float32)
    body = body_skin(0.62, -0.42)

    def v(x, y, z):
        return np.array([x * W, y, z], np.float64)

    # ---- paint
    if cart:
        def coat(P):
            o = np.full(len(P), INDEX["horse_bay"], np.int32)
            x, y, z = np.abs(P[:, 0]), P[:, 1], P[:, 2]
            strap = (np.abs(y + 0.22) < 0.032) & (z > 0.80) & (z < 1.56)                                   # girth and belly band
            strap |= (x < 0.026) & (y > -0.10) & (y < 1.03) & (z > 1.52)                                     # back strap to the crupper
            strap |= (np.abs(z - 1.13 - 0.10 * (y - 0.7)) < 0.034) & (y > 0.34) & (z < 1.3)                   # breeching round the quarters
            strap |= (np.abs(y - 0.50 - 0.42 * (1.66 - z)) < 0.024) & (z > 1.14) & (y > 0.3)                  # hip strap down to it
            strap |= (np.abs(y - 0.84 - 0.30 * (1.60 - z)) < 0.022) & (z > 1.14) & (y > 0.3)                  # and the second one
            o[strap] = INDEX["leather_dark"]
            return o

        def legp(P):
            o = np.full(len(P), INDEX["cow_white"], np.int32)
            edge = 0.50 + 0.05 * nz.fbm(P * 9.0 + off, 2) + (0.13 if P[:, 1].mean() > 0.3 else 0.0)        # white to the knee, to the hock behind
            o[P[:, 2] > edge] = INDEX["horse_bay"]
            return o
        hoofp, mane_p, tail_p = "horn", "horse_black", "horse_black"
    else:
        def coat(P):
            d = nz.fbm(P * np.array([7.0, 7.0, 7.0], np.float32) + off, 2)
            lowside = np.clip((1.45 - P[:, 2]) / 0.5, 0.0, 1.0)                                              # dapples on barrel and quarters, not along the back
            o = np.where(d * lowside > 0.10, INDEX["grey_light"], INDEX["horse_grey"]).astype(np.int32)
            return o

        def legp(P):
            o = coat(P)
            o[P[:, 2] < 0.46 + 0.05 * nz.fbm(P * 8.0 + off, 2)] = INDEX["grey"]                               # darker below knee and hock
            return o
        hoofp, mane_p, tail_p = "hoof", "charcoal", "grey"

    # ---- the trunk
    F.skin = body
    F.ell(v(0, -0.10, 1.215), (0.335 * W, 0.56, 0.36), coat, R=rx(-5.0))                 # the barrel: ribs, widest low down, the underline rising to the flank
    F.ell(v(0, -0.44, 1.21), (0.275 * W, 0.30, 0.39), coat, k=0.08)                      # the chest between the shoulders, deep to the girth
    F.ell(v(0, 0.38, 1.30), (0.262 * W, 0.32, 0.275), coat, k=0.07)                      # loin and flank: narrower than ribs and quarters, tucked up to the stifle
    F.cap(v(0, -0.50, 1.605), v(0, -0.22, 1.59), 0.072, 0.062, coat, k=0.07)             # the withers: a ridge above the shoulder blades
    F.cap(v(0, -0.22, 1.50), v(0, 0.42, 1.52), 0.075, 0.085, coat, k=0.08)               # back and loin
    F.ell(v(0, -0.20, 0.955), (0.24 * W, 0.34, 0.12), coat, k=0.10)                      # the girth and the fore part of the belly
    for s in (-1, 1):
        F.ell(v(0.13 * s, 0.72, 1.395), (0.205 * W, 0.33, 0.265), coat, k=0.06)          # the croup: two rounded quarters, the spine's groove between
        F.ell(v(0.262 * s, 0.46, 1.485), (0.045, 0.095, 0.05), coat, k=0.10)             # point of the hip: felt under the hide, not a knob
        F.ell(v(0.135 * s, 0.99, 1.22), (0.125 * W, 0.115, 0.22), coat, k=0.06)          # buttock
        F.ell(v(0.25 * s, 0.02, 1.12), (0.09 * W, 0.30, 0.21), coat, k=0.09)             # the spring of the ribs low on the side
        F.ell(v(0.09 * s, -0.765, 1.10), (0.105 * W, 0.095, 0.15), coat, k=0.06)         # breast

    J = {"hips": (0, 0.62, 1.40), "spine": (0, 0.10, 1.38), "chest": (0, -0.42, 1.36)}

    # ---- forehand and hindquarters
    for s, e in ((1, "l"), (-1, "r")):
        # shoulder and upper arm swing about the top of the blade, under the hide
        F.skin = limb_skin("f" + e + "_sh", body, 1.60, 0.95, 0.75)
        F.ell(v(0.235 * s, -0.56, 1.42), (0.07 * W, 0.165, 0.29), coat, k=0.06, R=rx(-40))                 # the shoulder blade and its muscle
        F.ell(v(0.228 * s, -0.725, 1.215), (0.06 * W, 0.085, 0.10), coat, k=0.09)                          # point of the shoulder, under the muscle
        F.ell(v(0.24 * s, -0.50, 1.07), (0.085 * W, 0.165, 0.175), coat, k=0.06, R=rx(48))                 # upper arm and triceps, down and back to the elbow
        F.ell(v(0.215 * s, -0.405, 0.935), (0.05, 0.06, 0.06), coat, k=0.04)                               # point of the elbow
        F.skin = "f" + e + "_up"
        F.cap(v(0.215 * s, -0.43, 0.92), v(0.20 * s, -0.49, 0.515), 0.098 * LM, 0.060 * L, coat, k=0.06)   # the forearm
        F.ell(v(0.215 * s, -0.487, 0.80), (0.058 * LM, 0.068 * LM, 0.125), coat, k=0.04)                   # its muscle in front
        F.skin = "f" + e + "_low"
        F.ell(v(0.20 * s, -0.495, 0.50), (0.052 * L, 0.060 * L, 0.068), legp, k=0.02)                      # the knee, broad
        F.box(v(0.20 * s, -0.517, 0.50), (0.040 * L, 0.020 * L, 0.050), 0.022, legp, k=0.02)               # and flat in front
        F.cap(v(0.20 * s, -0.500, 0.46), v(0.20 * s, -0.497, 0.215), 0.037 * L, 0.036 * L, legp, k=0.02)   # the cannon bone
        F.cap(v(0.20 * s, -0.462, 0.45), v(0.20 * s, -0.458, 0.20), 0.028 * L, 0.027 * L, legp, k=0.012)   # the tendons behind it
        F.skin = "f" + e + "_foot"
        F.ell(v(0.20 * s, -0.485, 0.185), (0.048 * L, 0.058 * L, 0.055), legp, k=0.02)                     # fetlock
        F.cap(v(0.20 * s, -0.49, 0.175), v(0.20 * s, -0.535, 0.10), 0.042 * L, 0.050 * L, legp, k=0.02)    # pastern, sloping
        F.cap(v(0.20 * s, -0.540, 0.092), v(0.20 * s, -0.574, 0.012), 0.062 * HF, 0.087 * HF, hoofp, k=0.012)        # the hoof: a broad cone
        F.ell(v(0.20 * s, -0.495, 0.045), (0.062 * HF, 0.05, 0.045), hoofp, k=0.02)                        # its heels
        J["f" + e + "_top"], J["f" + e + "_root"], J["f" + e + "_mid"] = v(0.12 * s, -0.42, 1.58), v(0.215 * s, -0.42, 0.93), v(0.20 * s, -0.495, 0.50)
        J["f" + e + "_fet"], J["f" + e + "_hoof"], J["f" + e + "_toe"] = v(0.20 * s, -0.487, 0.185), v(0.20 * s, -0.555, 0.0), v(0.20 * s, -0.655, 0.0)

        F.skin = limb_skin("h" + e + "_th", body, 1.42, 1.00, 0.70)
        F.ell(v(0.215 * s, 0.70, 1.13), (0.15 * W, 0.30, 0.31), coat, k=0.07, R=rx(-18))                   # the quarter, from hip to stifle
        F.ell(v(0.25 * s, 0.50, 1.00), (0.075, 0.09, 0.10), coat, k=0.05)                                  # stifle
        F.skin = "h" + e + "_up"
        F.cap(v(0.24 * s, 0.53, 0.97), v(0.20 * s, 0.935, 0.66), 0.118 * LM, 0.060 * L, coat, k=0.06)      # the gaskin
        F.cap(v(0.20 * s, 1.005, 0.715), v(0.215 * s, 0.80, 0.93), 0.026 * L, 0.045 * L, coat, k=0.03)     # the hamstring, up from the point of the hock
        F.skin = "h" + e + "_low"
        F.ell(v(0.20 * s, 0.945, 0.635), (0.052 * L, 0.072 * L, 0.082), legp, k=0.02)                      # the hock
        F.cap(v(0.20 * s, 0.985, 0.69), v(0.20 * s, 1.012, 0.722), 0.036 * L, 0.030 * L, legp, k=0.015)    # and its point
        F.cap(v(0.20 * s, 0.925, 0.59), v(0.20 * s, 0.905, 0.215), 0.040 * L, 0.038 * L, legp, k=0.02)     # the hind cannon
        F.cap(v(0.20 * s, 0.968, 0.60), v(0.20 * s, 0.948, 0.20), 0.029 * L, 0.028 * L, legp, k=0.012)     # tendons
        F.skin = "h" + e + "_foot"
        F.ell(v(0.20 * s, 0.915, 0.185), (0.048 * L, 0.058 * L, 0.055), legp, k=0.02)
        F.cap(v(0.20 * s, 0.912, 0.175), v(0.20 * s, 0.872, 0.10), 0.042 * L, 0.050 * L, legp, k=0.02)
        F.cap(v(0.20 * s, 0.868, 0.092), v(0.20 * s, 0.838, 0.012), 0.060 * HF, 0.084 * HF, hoofp, k=0.012)
        F.ell(v(0.20 * s, 0.912, 0.045), (0.060 * HF, 0.05, 0.045), hoofp, k=0.02)
        J["h" + e + "_top"], J["h" + e + "_root"], J["h" + e + "_mid"] = v(0.21 * s, 0.72, 1.32), v(0.24 * s, 0.52, 0.98), v(0.20 * s, 0.945, 0.635)
        J["h" + e + "_fet"], J["h" + e + "_hoof"], J["h" + e + "_toe"] = v(0.20 * s, 0.915, 0.185), v(0.20 * s, 0.855, 0.0), v(0.20 * s, 0.765, 0.0)

        if cart:            # feather: long white hair from knee and hock down over the heels
            for nm, y0, y1, zt in (("f" + e, -0.468, -0.445, 0.38), ("h" + e, 0.945, 0.958, 0.42)):
                def fskin(P, nm=nm):
                    t = _sm((P[:, 2] - 0.15) / 0.12)
                    return {nm + "_low": t, nm + "_foot": 1.0 - t}
                F.skin = fskin
                F.soft = ("feather", below(zt, 0.03, 0.9))
                F.cap(v(0.20 * s, y0, zt), v(0.20 * s, y1, 0.04), 0.046, 0.102, "cow_white", k=0.02, cloth=0.012, cloth_f=(34.0, 34.0, 4.0))
                F.soft = None

    # ---- the neck: deep where it leaves the chest and shoulders, a crest above, fining to the throat
    A, B, C_ = np.array([0, -0.44, 1.64]), np.array([0, -0.82, 1.96]), np.array([0.0, -1.12, 2.06])        # the crest: withers to poll
    U0, U1, U2 = np.array([0, -0.77, 1.22]), np.array([0, -0.99, 1.57]), np.array([0, -1.075, 1.80])       # the underline: breast to throat
    if not cart:                           # a lighter neck, carried a little lower
        B, C_ = np.array([0, -0.84, 1.90]), np.array([0.0, -1.15, 1.98])
        U1, U2 = np.array([0, -1.00, 1.52]), np.array([0, -1.10, 1.73])
    poll = C_
    n0, n1 = np.array([0.0, -0.56, 1.32]), (B + U1) / 2 + np.array([0.0, 0.03, 0.0])
    F.skin = chain_skin([n0 + (n0 - n1) * 0.8, n0, n1, poll], ["chest", "neck0", "neck1"], soft=0.30)
    M = [(A + U0) / 2, (B + U1) / 2, (C_ + U2) / 2]
    D = [np.linalg.norm(A - U0) / 2 * NK, np.linalg.norm(B - U1) / 2 * NK, np.linalg.norm(C_ - U2) / 2]
    r0 = 0.05

    def neck(P):
        d = sdf.capsule(P, M[0].astype(np.float32), M[1].astype(np.float32), D[0] - r0, D[1] - r0)
        d = sdf.smin(d, sdf.capsule(P, M[1].astype(np.float32), M[2].astype(np.float32), D[1] - r0, D[2] - r0), 0.04)
        hw = (0.128 - 0.055 * np.clip((P[:, 2] - 1.35) / 0.6, 0.0, 1.0)) * W * NK                           # flat sides: a neck is a slab, not a tube
        return np.maximum(d, np.abs(P[:, 0]) - (hw - r0)) - r0
    F.add(neck, np.min(M, 0) - 0.36, np.max(M, 0) + 0.36, coat, k=0.07)
    F.cap(A + np.array([0, -0.02, -0.07]), B + np.array([0, 0.02, -0.065]), 0.075 * NK, 0.066 * NK, coat, k=0.05)      # the crest
    F.cap(B + np.array([0, 0.02, -0.065]), C_ + np.array([0, 0.03, -0.06]), 0.066 * NK, 0.055, coat, k=0.04)
    J.update(neck0=n0, neck1=n1, poll=poll)

    # ---- the head: long, flat-cheeked, deep at the jowl
    muz = poll + (np.array([0.0, -0.38, -0.56]) if cart else np.array([0.0, -0.36, -0.50]))
    Hf = head_frame(poll, muz)
    HL = float(np.linalg.norm(muz - poll))                    # 0.68 m on the cart horse
    hk = HL / 0.677

    def head(Q):
        Q = Q / hk
        d = sdf.ellipsoid(Q, (0, -0.06, -0.03), (0.105, 0.12, 0.10))                                  # cranium
        d = sdf.smin(d, sdf.capsule(Q, (0, -0.10, -0.015), (0, -0.56, -0.035), 0.085, 0.055), 0.04)   # forehead and nasal bone
        d = sdf.smin(d, sdf.ellipsoid(Q, (0, -0.17, -0.14), (0.088, 0.13, 0.115)), 0.04)              # the jowl
        d = sdf.smin(d, sdf.capsule(Q, (0, -0.22, -0.185), (0, -0.52, -0.115), 0.045, 0.036), 0.04)   # the bars of the jaw
        d = sdf.smin(d, sdf.ellipsoid(Q, (0, -0.60, -0.055), (0.064, 0.085, 0.074)), 0.03)            # muzzle
        d = sdf.smin(d, sdf.ellipsoid(Q, (0, -0.655, -0.035), (0.056, 0.04, 0.052)), 0.02)            # nose and upper lip
        d = sdf.smin(d, sdf.ellipsoid(Q, (0, -0.605, -0.122), (0.04, 0.05, 0.034)), 0.02)             # chin
        t = np.clip(-Q[:, 1] / 0.62, 0.0, 1.0)
        d = sdf.smax(d, np.abs(Q[:, 0]) - (0.112 - 0.046 * t), 0.03)                                  # the flat of the cheeks, narrowing to the nose
        for s in (-1, 1):
            d = sdf.smin(d, sdf.ellipsoid(Q, (0.098 * s, -0.19, 0.0), (0.028, 0.045, 0.04)), 0.02)    # the orbit
            d = sdf.smax(d, -sdf.ellipsoid(Q, (0.112 * s, -0.195, -0.008), (0.016, 0.026, 0.02)), 0.008)        # the eye in it
            d = sdf.smax(d, -sdf.ellipsoid(Q, (0.046 * s, -0.672, -0.03), (0.014, 0.022, 0.017)), 0.008)        # nostril
        return d * hk

    def head_paint(Q):
        Q = Q / hk
        x, y, z = np.abs(Q[:, 0]), Q[:, 1], Q[:, 2]
        o = np.full(len(Q), INDEX["horse_bay" if cart else "horse_grey"], np.int32)
        if cart:
            o[(x < 0.030 + 0.012 * np.sin(y * 9.0)) & (z > -0.07) & (y < -0.05)] = INDEX["cow_white"]      # a blaze
            o[(y < -0.585) & (z < -0.01)] = INDEX["cow_pink"]
        else:
            o[y < -0.50] = INDEX["grey"]                                                                    # a dark muzzle
        o[(x > 0.085) & (((y + 0.195) / 0.030) ** 2 + ((z + 0.008) / 0.022) ** 2 < 1.0)] = INDEX["eye"]
        o[(x > 0.03) & (x < 0.062) & (((y + 0.672) / 0.022) ** 2 + ((z + 0.03) / 0.018) ** 2 < 1.0)] = INDEX["eye"]
        if cart:            # the bridle: headpiece, browband, cheekpieces, noseband
            br = (np.abs(y - 0.015) < 0.018) & (z < 0.09)
            br |= (np.abs(y + 0.075) < 0.016) & (z > 0.0) & (x < 0.11)
            br |= (np.abs(z + 0.045 + 0.10 * (y + 0.25)) < 0.014) & (y < 0.0) & (y > -0.545) & (x > 0.07)
            br |= (np.abs(y + 0.44) < 0.018)
            o[br] = INDEX["leather_dark"]
        return o
    F.skin = "head"
    F.local(head, (-0.2, -(HL + 0.06), -0.30), (0.2, 0.16, 0.14), head_paint, k=0.045, frame=Hf)
    ears = {}
    for s, e in ((1, "l"), (-1, "r")):
        F.skin = "ear_" + e
        F.cap((0.062 * s * hk, 0.02, 0.055 * hk), (0.088 * s * hk, -0.01, 0.215 * hk), 0.036 * hk, 0.010, "horse_bay" if cart else "horse_grey", k=0.012, frame=Hf)
        ears[e] = Hf.w((0.062 * s * hk, 0.02, 0.055 * hk))
        if cart:
            F.skin = "head"
            F.box((0.128 * s, -0.20, 0.0), (0.008, 0.062, 0.058), 0.006, "leather_dark", frame=Hf)                  # blinkers
            F.ell((0.078 * s, -0.555, -0.085), (0.012, 0.026, 0.026), "brass", frame=Hf)                            # the bit's ring
    J.update(muzzle=muz, ear_l=ears["l"], ear_r=ears["r"])

    # ---- mane and forelock: hair that lies on the near side of the neck and moves after it
    crest = [A + np.array([0, 0.0, 0.01]), B + np.array([0, 0.02, 0.0]), C_ + np.array([0, 0.05, -0.01])]
    F.skin = chain_skin([n0 + (n0 - n1) * 0.8, n0, n1, poll], ["chest", "neck0", "neck1"], soft=0.30)
    F.soft = ("mane", from_line(crest, 0.30))
    hang = 0.30 if cart else 0.22
    yc = np.array([c[1] for c in crest][::-1], np.float32)          # the crest as a height over y
    zc = np.array([c[2] for c in crest][::-1], np.float32)

    def mane(P):
        zt = np.interp(P[:, 1], yc, zc).astype(np.float32)
        t = np.clip((P[:, 1] - yc[0]) / (yc[-1] - yc[0]), 0.0, 1.0)
        fall = hang * (0.55 + 0.45 * np.sin(np.pi * t))                                              # shorter at the poll and at the withers
        side = (0.128 - 0.055 * np.clip((P[:, 2] - 1.35) / 0.6, 0.0, 1.0)) * W * NK + 0.016            # the flat of the neck it lies on
        xm = np.minimum(side, 0.025 + (zt + 0.035 - P[:, 2]) * 0.9)                                   # over the crest, then down the near side
        dx = np.abs(P[:, 0] - xm) - 0.011
        dz = np.maximum(P[:, 2] - (zt + 0.035), (zt - fall) - P[:, 2])
        dy = np.maximum(yc[0] - P[:, 1], P[:, 1] - yc[-1])
        return (np.maximum(np.maximum(dx, dz), dy) - 0.014) * 0.7
    F.add(mane, (-0.05, float(yc[0]) - 0.03, float(zc.min()) - hang - 0.05), (0.26, float(yc[-1]) + 0.03, float(zc.max()) + 0.08), mane_p, k=0.012,
          cloth=0.006, cloth_f=(8.0, 24.0, 4.0))
    F.skin = "head"
    F.soft = ("mane", lambda P: np.clip((poll[2] + 0.04 - P[:, 2]) / 0.16, 0.0, 1.0) * 0.7)
    F.cap((0, 0.03, 0.07 * hk), (0.012, -0.17, 0.085 * hk), 0.040, 0.022, mane_p, k=0.015, frame=Hf, cloth=0.008, cloth_f=(40.0, 8.0, 40.0))          # forelock
    F.soft = None

    # ---- the tail: a short dock and the hair that hangs from it to the hocks
    t0, t1, t2 = np.array([0, 1.035, 1.50]), np.array([0.0, 1.13, 1.20]), np.array([0.0, 1.11, 0.52 if cart else 0.60])
    F.skin = chain_skin([t0 + np.array([0, -0.15, 0.0]), t0, t1, t2], ["hips", "tail0", "tail1"], soft=0.3)
    F.soft = ("tail", below(1.42, float(t2[2]), 1.0))
    F.cap(t0, t1, 0.072, 0.105, tail_p, k=0.03, cloth=0.012, cloth_f=(28.0, 28.0, 3.5))
    F.cap(t1, (t1 + t2) / 2, 0.105, 0.095, tail_p, k=0.03, cloth=0.014, cloth_f=(28.0, 28.0, 3.5))
    F.cap((t1 + t2) / 2, t2, 0.095, 0.045, tail_p, k=0.03, cloth=0.014, cloth_f=(28.0, 28.0, 3.5))
    F.soft = None
    J.update(tail0=t0, tail1=t1, tail2=t2)

    # ---- the cart harness
    if cart:
        cc = np.array([0.0, -0.66, 1.42])                       # the collar lies on the shoulders, its top against the withers
        e1, e2, ax = np.array([1.0, 0, 0]), np.array([0.0, 0.78, 0.626]), np.array([0.0, -0.626, 0.78])
        a_c, b_c, tube = 0.205, 0.345, 0.058

        def collar(P, cc=cc.astype(np.float32), ax=ax.astype(np.float32), e2=e2.astype(np.float32)):
            Q = P - cc
            u, w_, h = Q[:, 0], Q @ e2, Q @ ax
            rr = np.sqrt((u / a_c) ** 2 + (w_ / b_c) ** 2)
            return (np.sqrt(((rr - 1.0) * a_c) ** 2 + h * h) - tube) * 0.85
        F.skin = "chest"
        F.add(collar, cc - 0.5, cc + 0.5, "leather")

        def on(phi, lift=0.0, out=0.0):
            p = math.radians(phi)
            return cc + e1 * (a_c + out) * math.sin(p) + e2 * (b_c + out) * math.cos(p) + ax * (0.042 + lift)
        for s in (-1, 1):                   # the hames: brass bars in the collar's groove, their horns standing above it
            pts = [on(s * ph) for ph in (150, 125, 100, 75, 50, 28, 12)]
            pts.append(pts[-1] + e2 * 0.10 + e1 * s * 0.035 + ax * 0.02)
            for p_, q_ in zip(pts[:-1], pts[1:]):
                F.cap(p_, q_, 0.017, 0.017, "brass", k=0.004)
            F.ell(pts[-1], (0.026, 0.026, 0.026), "brass")
            hook = on(s * 112, out=0.02)
            trace = [hook, v(0.345 * s, -0.56, 1.30), v(0.368 * s, -0.20, 1.235), v(0.372 * s, 0.14, 1.19)]
            F.skin = body
            for p_, q_ in zip(trace[:-1], trace[1:]):                                   # the trace, back to the shaft tug
                F.cap(p_, q_, 0.016, 0.016, "iron", k=0.0)
            F.ell(trace[-1], (0.016, 0.028, 0.028), "iron")
            F.box(v(0.27 * s, -0.22, 1.40), (0.016, 0.075, 0.16), 0.012, "leather", R=ry(-14.0 * s))        # the saddle's flap
            F.ell(v(0.075 * s, -0.22, 1.675), (0.012, 0.03, 0.03), "brass")                                 # terrets for the reins
            F.skin = "chest"
        F.skin = body
        F.ell(v(0, -0.22, 1.615), (0.17, 0.105, 0.05), "leather", k=0.0)                # the cart saddle
        F.cap(v(0, 1.01, 1.535), v(0, 1.05, 1.46), 0.032, 0.032, "leather_dark")        # the crupper's dock

    F.add(lambda P: P[:, 2], (-3, -3, -1), (3, 3, 0.0), "hoof", cut=True)
    high = F.mesh(voxel, name="horse_high", scale=size, drop=0.018, shift=(0.0, -0.20))
    return high, {"field": F, "joints": {k: F.to_mesh(np.asarray(p, float)) for k, p in J.items()}, "size": size}
