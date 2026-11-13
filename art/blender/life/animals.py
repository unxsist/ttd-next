"""Farm animals as painted miniatures: cows (three poses, two colourings), sheep, a draught horse in harness (standing and a
walking pose set), a swimming duck and a tiny two-pose bird for flocks.

    tools/buildpc/bl.sh life art/blender/life/animals.py [--only=animal_cow,...] [--debug] [--noreview]

Same method as the people (common.py): an SDF sculpt with painted parts, decimated, finished by bakes. Animals face -Y.
Anatomy first, so nothing reads as a blob: a bony topline, hook and pin bones, shoulder blades, knees and hocks, a jaw.
"""
import math
import os
import random
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import numpy as np  # noqa: E402
from common import *  # noqa: E402,F401,F403
import common as C  # noqa: E402
from common import Field, Frame, WORLD, INDEX, paint_where, rx, ry, rz, sdf, shapes  # noqa: E402


def head_frame(poll, muzzle, roll=0.0):
    """A frame whose origin is the poll and whose -Y axis runs to the muzzle."""
    poll, muzzle = np.asarray(poll, float), np.asarray(muzzle, float)
    d = muzzle - poll
    L = np.linalg.norm(d)
    y = -d / L
    x = np.cross(y, np.array([0.0, 0.0, 1.0]))
    x = x / np.linalg.norm(x)
    z = np.cross(x, y)
    R = np.stack([x, y, z], 1) @ ry(roll)
    return Frame((0, 0, 0), poll, R), L


def leg(F, pts, paint, k=0.035, joint=None):
    """A chain of tapered capsules [(point, radius), ...]; joint = indices that get a bony bulge."""
    for i, ((a, ra), (b, rb)) in enumerate(zip(pts[:-1], pts[1:])):
        F.cap(a, b, ra, rb, paint, k=k if i else 0.07)
    for j in (joint or ()):
        p, r = pts[j]
        F.ell(p, (r * 1.22, r * 1.3, r * 1.25), paint, k=0.02)


# ---------------------------------------------------------------- cattle

def build_cow(pose="stand", seed=1, dark="cow_black", voxel=0.0075):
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

    lying = pose == "lie"
    Bf = Frame((0, 0, 0), (0.0, 0.0, -0.60 if lying else 0.0), ry(9) if lying else np.eye(3))

    def body(c, r, k=0.08, paint=patches):
        cw = Bf.w(c)
        F.ell(c, r, paint if isinstance(paint, str) else (lambda Q: patches(Q)), k=k, frame=Bf)

    body((0, 0.08, 0.98), (0.335, 0.64, 0.37), 0.0)
    body((0, -0.44, 0.97), (0.27, 0.36, 0.40))
    body((0, 0.66, 1.04), (0.295, 0.33, 0.35))
    F.cap((0, -0.56, 1.335), (0, 0.92, 1.36), 0.065, 0.06, patches, k=0.07, frame=Bf)          # the topline
    body((0, -0.74, 0.80), (0.10, 0.17, 0.15), 0.07)                                             # brisket
    for s in (-1, 1):
        body((0.205 * s, 0.50, 1.305), (0.055, 0.085, 0.045), 0.08)                              # hook bones
        body((0.105 * s, 0.955, 1.215), (0.045, 0.05, 0.06), 0.07)                               # pin bones
        body((0.225 * s, -0.50, 1.04), (0.10, 0.20, 0.27), 0.05)                                 # shoulder blades
    body((0, 0.50, 0.63), (0.15, 0.20, 0.125), 0.025, "cow_pink")                                # udder

    if pose == "graze":
        base, poll, muz = (0, -0.68, 1.00), (0.04, -1.13, 0.56), (0.07, -1.34, 0.085)
    elif lying:
        base, poll, muz = (0.02, -0.66, 0.52), (0.13, -1.04, 0.90), (0.27, -1.44, 0.66)
    else:
        base, poll, muz = (0, -0.66, 1.14), (0.07, -1.10, 1.38), (0.16, -1.53, 1.10)
    F.cap(base, np.asarray(poll) + np.array([0, 0.06, -0.04]), 0.215, 0.135, patches, k=0.09)
    F.cap(np.asarray(base) + np.array([0, -0.02, -0.12]), np.asarray(poll) + np.array([0, 0.02, -0.13]), 0.13, 0.08, patches, k=0.07)   # dewlap
    Hf, L = head_frame(poll, muz, roll=4.0)
    L = 0.50

    def head(Q):
        d = sdf.capsule(Q, (0, 0.0, -0.02), (0, -L + 0.08, -0.035), 0.118, 0.080)
        d = sdf.smin(d, sdf.ellipsoid(Q, (0, -0.07, 0.035), (0.115, 0.13, 0.06)), 0.04)
        d = sdf.smin(d, sdf.capsule(Q, (0, -0.06, -0.10), (0, -L + 0.14, -0.09), 0.075, 0.05), 0.04)
        d = sdf.smin(d, sdf.ellipsoid(Q, (0, -L + 0.055, -0.04), (0.088, 0.07, 0.072)), 0.03)
        for s in (-1, 1):
            d = sdf.smax(d, -sdf.ellipsoid(Q, (0.105 * s, -0.17, 0.02), (0.03, 0.045, 0.03)), 0.02)       # eye hollows
        return d

    def head_paint(Q):
        o = np.full(len(Q), INDEX[dark], np.int32)
        o[(np.abs(Q[:, 0]) < 0.045 + 0.02 * np.sin(Q[:, 1] * 14.0)) & (Q[:, 2] > -0.05)] = INDEX["cow_white"]      # the blaze
        o[Q[:, 1] < -L + 0.115] = INDEX["cow_pink"]
        return o
    F.local(head, (-0.2, -L - 0.05, -0.22), (0.2, 0.14, 0.16), head_paint, k=0.05, frame=Hf)
    for s in (-1, 1):
        F.ell((0.185 * s, 0.035, 0.02), (0.085, 0.03, 0.05), dark, k=0.015, frame=Hf, R=ry(-18 * s))
        F.cap((0.085 * s, 0.045, 0.075), (0.175 * s, 0.015, 0.175), 0.024, 0.010, "horn", k=0.01, frame=Hf)

    if lying:
        for s in (-1, 1):       # forelegs folded under the chest, knees forward
            leg(F, [((0.22 * s, -0.52, 0.36), 0.11), ((0.245 * s, -0.84, 0.10), 0.062), ((0.21 * s, -0.56, 0.055), 0.045), ((0.20 * s, -0.47, 0.05), 0.058)], leg_paint, joint=(1,))
        leg(F, [((0.33, 0.58, 0.30), 0.17), ((0.47, 0.22, 0.10), 0.07), ((0.44, -0.10, 0.06), 0.048), ((0.43, -0.20, 0.055), 0.06)], leg_paint, joint=(1,))   # the upper hind leg lies out to the side
        F.cap(Bf.w((0, 0.95, 1.26)), (0.10, 1.10, 0.07), 0.038, 0.028, patches, k=0.04)
        F.cap((0.10, 1.10, 0.07), (0.30, 1.00, 0.05), 0.028, 0.024, patches, k=0.02)
        F.ell((0.36, 0.96, 0.045), (0.07, 0.045, 0.035), "cow_white", k=0.02)
    else:
        rng = random.Random(seed)
        fy = {1: -0.50 + (-0.16 if pose == "graze" else 0.02), -1: -0.50 + (0.10 if pose == "graze" else -0.03)}
        hy = {1: 0.02 + rng.uniform(-0.03, 0.03), -1: -0.10 if pose == "stand" else 0.06}
        for s in (-1, 1):
            leg(F, [((0.21 * s, -0.50, 0.92), 0.115), ((0.195 * s, (fy[s] - 0.50) / 2 - 0.01, 0.50), 0.066), ((0.195 * s, fy[s], 0.13), 0.047),
                    ((0.195 * s, fy[s] - 0.015, 0.045), 0.064)], leg_paint, joint=(1,))
            leg(F, [((0.215 * s, 0.60, 0.98), 0.16), ((0.205 * s, 0.82 + hy[s] * 0.5, 0.53), 0.068), ((0.205 * s, 0.76 + hy[s], 0.13), 0.048),
                    ((0.205 * s, 0.745 + hy[s], 0.045), 0.064)], leg_paint, joint=(1,))
        sw = 0.10 * (1 if seed % 2 else -1)
        F.cap((0, 0.97, 1.30), (sw * 0.3, 1.06, 0.95), 0.032, 0.022, patches, k=0.03)
        F.cap((sw * 0.3, 1.06, 0.95), (sw, 1.05, 0.52), 0.022, 0.016, patches, k=0.0)
        F.ell((sw * 1.1, 1.05, 0.44), (0.04, 0.04, 0.10), "cow_white", k=0.01)
    F.add(lambda P: P[:, 2], (-3, -3, -1), (3, 3, 0.0), "hoof", cut=True)
    return F.mesh(voxel, name="cow_high", drop=0.02, shift=(0.0, -0.22))


# ---------------------------------------------------------------- sheep

def build_sheep(pose="stand", seed=1, voxel=0.005):
    F = Field(seed)
    wool = dict(cloth=0.020, cloth_f=(11.0, 11.0, 11.0))
    F.ell((0, 0.02, 0.61), (0.245, 0.43, 0.265), "wool", **wool)
    F.ell((0, 0.30, 0.63), (0.235, 0.24, 0.26), "wool", k=0.05, **wool)
    F.ell((0, -0.30, 0.66), (0.20, 0.22, 0.23), "wool", k=0.05, **wool)
    if pose == "graze":
        poll, muz = (0.03, -0.56, 0.44), (0.06, -0.68, 0.10)
        F.cap((0, -0.38, 0.62), (0.03, -0.52, 0.46), 0.15, 0.10, "wool", k=0.06, **wool)
    else:
        poll, muz = (0.03, -0.50, 0.90), (0.09, -0.73, 0.74)
        F.cap((0, -0.36, 0.70), (0.03, -0.47, 0.86), 0.15, 0.105, "wool", k=0.06, **wool)
    Hf, L = head_frame(poll, muz, roll=5.0)
    L = 0.27

    def head(Q):
        d = sdf.capsule(Q, (0, 0.0, -0.01), (0, -L + 0.045, -0.02), 0.072, 0.046)
        d = sdf.smin(d, sdf.ellipsoid(Q, (0, -0.05, 0.02), (0.066, 0.08, 0.04)), 0.025)
        return d
    F.local(head, (-0.12, -L - 0.03, -0.1), (0.12, 0.09, 0.1), "sheep_face", k=0.02, frame=Hf)
    F.ell((0, 0.02, 0.045), (0.07, 0.065, 0.04), "wool", k=0.02, frame=Hf, cloth=0.012, cloth_f=(14.0, 14.0, 14.0))     # a woolly poll
    for s in (-1, 1):
        F.ell((0.095 * s, 0.01, 0.0), (0.05, 0.02, 0.028), "sheep_face", k=0.01, frame=Hf, R=ry(-22 * s))
    rng = random.Random(seed)
    for s in (-1, 1):
        fy = -0.27 + rng.uniform(-0.05, 0.05) - (0.07 * s if pose == "graze" else 0.0)
        hy = 0.32 + rng.uniform(-0.05, 0.05)
        leg(F, [((0.125 * s, -0.26, 0.46), 0.07), ((0.125 * s, (fy - 0.26) / 2, 0.25), 0.040), ((0.125 * s, fy, 0.07), 0.031), ((0.125 * s, fy - 0.012, 0.028), 0.040)], "sheep_face", k=0.02)
        leg(F, [((0.135 * s, 0.30, 0.47), 0.08), ((0.135 * s, hy + 0.05, 0.27), 0.042), ((0.135 * s, hy, 0.07), 0.031), ((0.135 * s, hy - 0.012, 0.028), 0.040)], "sheep_face", k=0.02)
    F.ell((0, 0.47, 0.60), (0.05, 0.05, 0.09), "wool", k=0.03, **wool)
    F.add(lambda P: P[:, 2], (-3, -3, -1), (3, 3, 0.0), "hoof", cut=True)
    return F.mesh(voxel, name="sheep_high", drop=0.05, shift=(0.0, -0.10))


# ---------------------------------------------------------------- the draught horse

def build_horse(pose="stand", seed=1, coat="horse_bay", voxel=0.0085, harness=True):
    """A bay draught horse in harness. pose: 'stand', or 'walk1' / 'walk2' / 'walk3' (left fore forward, passing, right fore forward).
    Built on its landmarks: withers, a dipped back, a round croup, a slab-sided arched neck, sloping shoulders, flat knees, pointed hocks,
    sloping pasterns under white feather. Legs come from two-bone IK to placed hooves."""
    from figure import ik2
    F = Field(seed)

    def coat_paint(P):
        o = np.full(len(P), INDEX[coat], np.int32)
        if harness:
            strap = (np.abs(P[:, 1] + 0.22) < 0.030) & (P[:, 2] > 0.86)                                # girth and back band
            strap |= (np.abs(P[:, 0]) < 0.028) & (P[:, 2] > 1.52) & (P[:, 1] > -0.22)                   # the crupper strap along the spine
            strap |= (np.abs(P[:, 2] - 1.16 - 0.10 * (P[:, 1] - 0.7)) < 0.034) & (P[:, 1] > 0.46)       # breeching round the quarters
            strap |= (np.abs(P[:, 2] - 1.46 + 0.36 * (P[:, 1] - 0.3)) < 0.026) & (P[:, 1] > 0.28) & (P[:, 1] < 0.98) & (P[:, 2] > 1.22)   # hip strap
            strap |= (np.abs(P[:, 2] - 1.20) < 0.024) & (np.abs(P[:, 0]) > 0.20) & (P[:, 1] > -0.66) & (P[:, 1] < 0.50)   # traces along the flanks
            o[strap] = INDEX["leather_dark"]
        return o

    def leg_paint(P):
        o = np.full(len(P), INDEX[coat], np.int32)
        o[P[:, 2] < 0.34] = INDEX["cow_white"]
        return o

    # ---- trunk
    F.ell((0, 0.08, 1.25), (0.365, 0.66, 0.40), coat_paint)
    F.ell((0, -0.46, 1.25), (0.31, 0.35, 0.44), coat_paint, k=0.08)
    F.ell((0, 0.66, 1.36), (0.335, 0.37, 0.37), coat_paint, k=0.08)
    F.cap((0, -0.52, 1.66), (0, -0.16, 1.61), 0.085, 0.085, coat_paint, k=0.08)                        # withers
    for s in (-1, 1):
        F.ell((0.20 * s, 0.62, 1.27), (0.185, 0.30, 0.34), coat_paint, k=0.07)                          # quarters
        F.ell((0.245 * s, -0.56, 1.36), (0.095, 0.17, 0.29), coat_paint, k=0.05, R=rx(24))              # shoulder blade, sloping
        F.ell((0.25 * s, -0.71, 1.21), (0.10, 0.12, 0.15), coat_paint, k=0.05)                          # point of shoulder
        F.ell((0.23 * s, -0.50, 1.02), (0.085, 0.115, 0.15), coat, k=0.05)                              # elbow and forearm muscle
    F.ell((0, -0.78, 1.20), (0.20, 0.13, 0.20), coat_paint, k=0.07)                                     # breast

    # ---- neck and head
    nod = {"stand": 0.0, "walk1": -0.05, "walk2": 0.03, "walk3": -0.05}[pose]
    poll = np.array([0.03, -1.21, 1.99 + nod])
    muz = np.array([0.09, -1.56, 1.43 + nod * 1.3])
    crest = [np.array([0, -0.50, 1.67]), np.array([0, -0.84, 1.88 + nod * 0.5]), poll + np.array([0, 0.07, -0.03])]
    under = [np.array([0, -0.80, 1.26]), np.array([0.01, -1.02, 1.52 + nod * 0.5]), poll + np.array([0.01, -0.04, -0.24])]
    F.cap(crest[0], crest[1], 0.125, 0.105, coat_paint, k=0.08)
    F.cap(crest[1], crest[2], 0.105, 0.085, coat, k=0.06)
    F.cap(under[0], under[1], 0.150, 0.100, coat_paint, k=0.08)
    F.cap(under[1], under[2], 0.100, 0.075, coat, k=0.06)
    mid = [(crest[i] + under[i]) / 2 for i in range(3)]

    def slab(P):        # the flat sides of the neck, between crest and throat
        d = sdf.capsule(P, mid[0].astype(np.float32), mid[1].astype(np.float32), 0.26, 0.19)
        d = sdf.smin(d, sdf.capsule(P, mid[1].astype(np.float32), mid[2].astype(np.float32), 0.19, 0.12), 0.04)
        return np.maximum(d, np.abs(P[:, 0] - 0.01) - 0.105) - 0.03
    F.add(slab, np.min(mid, 0) - 0.33, np.max(mid, 0) + 0.33, coat_paint, k=0.07)
    for i in range(2):          # the mane, falling to the near side
        F.cap(crest[i] + np.array([0.035, 0, 0.085]), crest[i + 1] + np.array([0.035, 0, 0.075]), 0.050, 0.042, "horse_black", k=0.02, cloth=0.014, cloth_f=(6.0, 26.0, 26.0))
        F.cap(crest[i] + np.array([0.085, 0, 0.0]), crest[i + 1] + np.array([0.075, 0, -0.01]), 0.050, 0.040, "horse_black", k=0.03, cloth=0.014, cloth_f=(6.0, 26.0, 26.0))
    Hf, _ = head_frame(poll, muz, roll=4.0)
    L = 0.66

    def head(Q):
        d = sdf.capsule(Q, (0, 0.0, -0.015), (0, -L + 0.08, -0.02), 0.105, 0.064)
        d = sdf.smin(d, sdf.ellipsoid(Q, (0, -0.13, -0.105), (0.070, 0.155, 0.118)), 0.04)          # the round cheek and jaw
        d = sdf.smin(d, sdf.ellipsoid(Q, (0, -L + 0.055, -0.035), (0.068, 0.075, 0.070)), 0.025)     # muzzle
        d = sdf.smin(d, sdf.ellipsoid(Q, (0, -0.10, 0.040), (0.085, 0.13, 0.05)), 0.03)              # forehead
        for s in (-1, 1):
            d = sdf.smax(d, -sdf.ellipsoid(Q, (0.098 * s, -0.20, 0.03), (0.03, 0.05, 0.03)), 0.02)
            d = sdf.smax(d, -sdf.ellipsoid(Q, (0.050 * s, -L + 0.03, -0.02), (0.016, 0.02, 0.014)), 0.01)
        return d

    def head_paint(Q):
        o = np.full(len(Q), INDEX[coat], np.int32)
        o[(np.abs(Q[:, 0]) < 0.032 + 0.012 * np.sin(Q[:, 1] * 9.0)) & (Q[:, 2] > -0.03) & (Q[:, 1] < -0.10)] = INDEX["cow_white"]     # a blaze
        o[(Q[:, 1] < -L + 0.07) & (Q[:, 2] < -0.02)] = INDEX["cow_pink"]
        if harness:
            br = (np.abs(Q[:, 1] + 0.45) < 0.020) | (np.abs(Q[:, 1] + 0.05) < 0.020) | ((np.abs(Q[:, 2] + 0.035 + 0.05 * (Q[:, 1] + 0.25)) < 0.016) & (Q[:, 1] < -0.05) & (Q[:, 1] > -0.45))
            o[br] = INDEX["leather_dark"]
        return o
    F.local(head, (-0.18, -L - 0.04, -0.26), (0.18, 0.14, 0.16), head_paint, k=0.05, frame=Hf)
    for s in (-1, 1):
        F.cap((0.060 * s, 0.035, 0.06), (0.078 * s, 0.015, 0.19), 0.034, 0.011, coat, k=0.012, frame=Hf)
        if harness:
            F.box((0.116 * s, -0.20, 0.03), (0.010, 0.055, 0.05), 0.008, "leather_dark", frame=Hf)        # blinkers
    F.cap((0, 0.03, 0.065), (0.01, -0.15, 0.08), 0.042, 0.025, "horse_black", k=0.015, frame=Hf, cloth=0.01, cloth_f=(26.0, 6.0, 26.0))    # forelock
    if harness:
        ax = (mid[1] - mid[0]) / np.linalg.norm(mid[1] - mid[0])
        cc = mid[0] + ax * 0.03 + np.array([0.0, 0.0, -0.01])
        e1 = np.array([1.0, 0.0, 0.0])
        e2 = np.cross(ax, e1)

        def collar(P, cc=cc.astype(np.float32), ax=ax.astype(np.float32), e2=e2.astype(np.float32)):
            Q = P - cc
            u, v, w_ = Q[:, 0], Q @ e2, Q @ ax
            rr = np.sqrt((u / 0.185) ** 2 + (v / 0.335) ** 2)
            return (np.sqrt(((rr - 1.0) * 0.185) ** 2 + w_ * w_) - 0.056) * 0.85
        F.add(collar, cc - 0.48, cc + 0.48, "leather_dark")
        for s in (-1, 1):       # brass hames up the collar, with a ball on top
            p0 = cc + e1 * 0.175 * s - e2 * 0.14 - ax * 0.03
            p1 = cc + e1 * 0.06 * s + e2 * 0.37 - ax * 0.03
            F.cap(p0, p1, 0.022, 0.018, "brass")
            F.ell(p1 + e2 * 0.03, (0.03, 0.03, 0.03), "brass")
        F.ell((0, -0.22, 1.655), (0.11, 0.085, 0.035), "leather", k=0.0)                                   # the pad
        F.cap((0, 0.98, 1.53), (0, 1.03, 1.44), 0.03, 0.03, "leather_dark")

    # ---- legs: hooves are placed, joints solved
    fy, hy = -0.50, 0.82
    place = {"stand": ((fy, 0), (fy - 0.03, 0), (hy + 0.03, 0), (hy - 0.12, 0)),
             "walk1": ((fy - 0.30, 0), (fy + 0.24, 0), (hy + 0.26, 0), (hy - 0.26, 0)),
             "walk2": ((fy, 0), (fy - 0.06, 0.16), (hy - 0.04, 0.13), (hy, 0)),
             "walk3": ((fy + 0.24, 0), (fy - 0.30, 0), (hy - 0.26, 0), (hy + 0.26, 0))}[pose]          # (y, lift) for LF, RF, LH, RH
    for i, s in enumerate((1, -1)):
        y, lift = place[i]
        elbow = np.array([0.225 * s, -0.50, 1.00])
        hoof = np.array([0.205 * s, y, 0.05 + lift])
        fet = hoof + np.array([0.0, 0.065 + lift * 0.5, 0.165])
        knee, fet = ik2(elbow, fet, 0.412, 0.376, np.array([0.0, -1.0, 0.25]))
        F.cap(elbow, knee, 0.098, 0.066, coat, k=0.05)
        F.ell(knee + np.array([0, -0.012, 0.0]), (0.070, 0.074, 0.085), coat, k=0.02)                    # the flat knee
        F.cap(knee, fet, 0.056, 0.050, coat, k=0.02)
        F.ell(fet, (0.062, 0.066, 0.062), leg_paint, k=0.015)
        F.cap(fet + np.array([0, 0.01, 0.03]), hoof + np.array([0, 0.0, 0.035]), 0.070, 0.112, leg_paint, k=0.03, cloth=0.012, cloth_f=(22.0, 22.0, 5.0))      # feather
        F.cap(hoof + np.array([0, 0.01, 0.0]), hoof + np.array([0, -0.045, -0.008]), 0.090, 0.094, "hoof", k=0.0)
    for i, s in enumerate((1, -1)):
        y, lift = place[2 + i]
        hip = np.array([0.235 * s, 0.62, 1.30])
        stifle = np.array([0.245 * s, 0.50, 0.99])
        hoof = np.array([0.215 * s, y, 0.05 + lift])
        fet = hoof + np.array([0.0, 0.07 - lift * 0.3, 0.17])
        hock, fet = ik2(stifle, fet, 0.50, 0.47, np.array([0.0, 1.0, 0.1]))
        F.cap(hip, stifle, 0.21, 0.14, coat_paint, k=0.07)
        F.cap(stifle, hock, 0.125, 0.070, coat, k=0.05)                                                   # the gaskin
        F.ell(hock + np.array([0, 0.035, 0.03]), (0.058, 0.075, 0.09), coat, k=0.025)                    # the point of the hock
        F.cap(hock, fet, 0.060, 0.052, coat, k=0.02)
        F.ell(fet, (0.064, 0.068, 0.064), leg_paint, k=0.015)
        F.cap(fet + np.array([0, 0.01, 0.03]), hoof + np.array([0, 0.0, 0.035]), 0.072, 0.115, leg_paint, k=0.03, cloth=0.012, cloth_f=(22.0, 22.0, 5.0))
        F.cap(hoof + np.array([0, 0.01, 0.0]), hoof + np.array([0, -0.045, -0.008]), 0.092, 0.096, "hoof", k=0.0)
    sway = {"walk1": 0.05, "walk3": -0.05}.get(pose, 0.0)
    F.cap((0, 1.00, 1.50), (sway * 0.5, 1.10, 1.20), 0.065, 0.085, "horse_black", k=0.03, cloth=0.014, cloth_f=(26.0, 26.0, 4.0))       # a full tail
    F.cap((sway * 0.5, 1.10, 1.20), (sway, 1.10, 0.66), 0.085, 0.045, "horse_black", k=0.03, cloth=0.014, cloth_f=(26.0, 26.0, 4.0))
    F.add(lambda P: P[:, 2], (-3, -3, -1), (3, 3, 0.0), "hoof", cut=True)
    return F.mesh(voxel, name="horse_high", drop=0.02, shift=(0.0, -0.22))


# ---------------------------------------------------------------- duck and bird

def build_duck(seed=1, voxel=0.003):
    """A mallard drake afloat: z = 0 is the waterline, the hull goes 4 cm under it."""
    F = Field(seed)

    def body_paint(P):
        o = np.full(len(P), INDEX["grey_light"], np.int32)
        o[P[:, 1] < -0.075] = INDEX["feather_brown"]
        o[P[:, 1] > 0.15] = INDEX["black"]
        o[(P[:, 1] > 0.21) & (P[:, 2] > 0.07)] = INDEX["feather_white"]
        return o
    F.ell((0, 0.02, 0.030), (0.088, 0.195, 0.078), body_paint)
    F.ell((0, -0.115, 0.045), (0.072, 0.085, 0.072), body_paint, k=0.03)
    F.cap((0, 0.16, 0.055), (0, 0.275, 0.115), 0.042, 0.012, body_paint, k=0.03)
    for s in (-1, 1):
        F.ell((0.058 * s, 0.045, 0.072), (0.034, 0.145, 0.045), "feather_brown", k=0.012)
    F.cap((0, -0.145, 0.085), (0, -0.185, 0.195), 0.040, 0.030, paint_where((lambda P: P[:, 2] > 0.150, "duck_green"), (lambda P: P[:, 2] > 0.128, "feather_white"), default="feather_brown"), k=0.02)
    F.ell((0, -0.205, 0.222), (0.037, 0.047, 0.039), "duck_green", k=0.015)
    F.ell((0, -0.268, 0.208), (0.019, 0.040, 0.011), "beak", k=0.006)
    F.add(lambda P: P[:, 2] + 0.04, (-1, -1, -1), (1, 1, -0.04), "black", cut=True)
    return F.mesh(voxel, name="duck_high", drop=0.0, shift=(0.0, 0.0))


def build_bird(wings_up=True):
    """A small dark bird for far-away flocks: a body of two pyramids and two wing triangles each side. 16 triangles."""
    a = 0.55 if wings_up else -0.42
    span, chord = 0.26, 0.11
    v = [(0, -0.14, 0.0), (0.028, -0.03, 0.0), (0, -0.03, 0.03), (-0.028, -0.03, 0.0), (0, -0.03, -0.028), (0, 0.15, 0.008)]
    f = [(0, 2, 1), (0, 3, 2), (0, 4, 3), (0, 1, 4), (5, 1, 2), (5, 2, 3), (5, 3, 4), (5, 4, 1)]
    for s in (-1, 1):
        k = len(v)
        tip = (s * span * math.cos(a), 0.02, span * math.sin(a))
        mid = (s * span * 0.5 * math.cos(a * 0.8), -0.07, span * 0.5 * math.sin(a * 0.8) + 0.004)
        v += [(s * 0.02, -0.075, 0.012), (s * 0.02, 0.045, 0.012), tip, mid]
        f += [(k, k + 3, k + 1), (k + 3, k + 2, k + 1)] if s > 0 else [(k, k + 1, k + 3), (k + 3, k + 1, k + 2)]
        f += [(k, k + 1, k + 3), (k + 3, k + 1, k + 2)] if s > 0 else [(k, k + 3, k + 1), (k + 3, k + 2, k + 1)]     # two-sided wings
    ob = shapes.from_arrays("bird", v, f, smooth=False)
    return ob


# ---------------------------------------------------------------- the builds

def sculpt_asset(asset_id, high, tris, notes, extra=None, tex=512, ground=True, review_fig=True, debug=False, anchors=None, weather=1.0):
    low = C.game_mesh(high, tris, asset_id)
    ob = C.finish(asset_id, "life", low, [high], sculpt=True, tex=tex, notes=notes, extra=extra, ground=ground, anchors=anchors, weather=weather, foot="none")
    if debug:
        C.rig.render_view([ob], C.wb.out("debug", asset_id + "_a.png"), az=215, el=14, res=900)
        C.rig.render_view([ob], C.wb.out("debug", asset_id + "_b.png"), az=110, el=14, res=900)
    if "noreview" not in C.ARGS:
        C.review([ob], asset_id, figure=review_fig)
    C.hide(ob)
    return ob


def main():
    C.guard_animated()          # the animated figures own these ids now (motion_all.py)
    C.reset()
    dbg = "debug" in C.ARGS
    built = {}
    cows = [("animal_cow_a", "stand", 3, "cow_black", "a black-and-white dairy cow, standing"), ("animal_cow_a_brown", "stand", 8, "cow_brown", "a brown-and-white cow, standing"),
            ("animal_cow_b", "graze", 5, "cow_black", "a black-and-white cow grazing, head down"), ("animal_cow_b_brown", "graze", 11, "cow_brown", "a brown-and-white cow grazing"),
            ("animal_cow_c", "lie", 7, "cow_black", "a black-and-white cow lying down, chewing the cud"), ("animal_cow_c_brown", "lie", 14, "cow_brown", "a brown-and-white cow lying down")]
    for aid, pose, seed, dark, about in cows:
        if C.only(aid):
            built[aid] = sculpt_asset(aid, build_cow(pose, seed, dark), 2900, "Origin on the ground under the middle of the body; faces -Y. No moving parts.", {"about": about}, debug=dbg)
    for aid, pose, seed, about in (("animal_sheep_a", "stand", 2, "a sheep standing, head up"), ("animal_sheep_b", "graze", 5, "a sheep grazing")):
        if C.only(aid):
            built[aid] = sculpt_asset(aid, build_sheep(pose, seed), 2200, "Origin on the ground under the middle of the body; faces -Y.", {"about": about}, debug=dbg)
    if C.only("animal_horse_a"):
        built["animal_horse_a"] = sculpt_asset("animal_horse_a", build_horse("stand", 1), 2950,
                                               "A draught horse standing in harness (collar, hames, pad, breeching). Faces -Y; origin on the ground under the middle of the body: "
                                               "put it on a vehicle's `hitch` anchor.", {"about": "a bay draught horse standing in harness"}, debug=dbg)
    for i, pose in ((1, "walk1"), (2, "walk2"), (3, "walk3")):
        aid = f"animal_horse_b_{i}"
        if C.only(aid):
            built[aid] = sculpt_asset(aid, build_horse(pose, 1), 2950, f"Pose {i} of the walking pose set 'animal_horse_b' (1 left diagonal forward, 2 passing, 3 right diagonal forward; "
                                      "play 1-2-3-2). Same horse and harness as animal_horse_a; the renderer swaps the meshes in place.",
                                      {"about": "a bay draught horse walking in harness", "pose_set": "animal_horse_b", "pose_index": i}, debug=dbg and i == 1)
    if C.only("animal_duck_a"):
        built["animal_duck_a"] = sculpt_asset("animal_duck_a", build_duck(), 700, "A mallard drake afloat. The origin is at the waterline (z = 0); the hull goes 4 cm below it. Faces -Y.",
                                              {"about": "a swimming duck", "waterline": 0.0}, tex=256, ground=False, debug=dbg, weather=0.0)
    for i, up in ((1, True), (2, False)):
        aid = f"animal_bird_a_{i}"
        if C.only(aid):
            ob = build_bird(up)
            ob.name = aid
            ob.data.materials.append(C.simple_material("m_animal_bird_a", (0.012, 0.012, 0.016), 0.7))
            side = C.wb.export_asset(ob, aid, "life", ground=False, strict=False, notes="A small dark bird for flocks seen from far away: 16 triangles, wings "
                                     + ("up" if up else "down") + ". Origin at the body centre; flies toward -Y. Swap pose 1 and 2 a few times a second; no texture, one flat dark material.",
                                     extra={"about": "a small dark bird in flight", "pose_set": "animal_bird_a", "pose_index": i})
            C.SUMMARY[aid] = {"id": aid, "tris": side["tris"], "problems": side["problems"]}
            C.hide(ob)
            built[aid] = ob
    C.write_summary()
    if len(built) > 5 and "noreview" not in C.ARGS:
        rng = random.Random(7)
        spots = {"animal_cow_a": (-3.2, 1.0, 20), "animal_cow_b": (0.2, 2.4, -35), "animal_cow_c": (3.4, 0.6, 150), "animal_cow_a_brown": (5.6, 3.0, -70), "animal_cow_b_brown": (-5.6, 3.2, 60),
                 "animal_cow_c_brown": (-1.6, 5.0, -140), "animal_sheep_a": (-4.0, -2.4, 30), "animal_sheep_b": (-2.6, -2.9, -60), "animal_horse_a": (2.0, -2.6, 15),
                 "animal_horse_b_1": (5.0, -2.2, -20), "animal_duck_a": (0.0, -3.6, 40)}
        obs = []
        for k, (x, y, yaw) in spots.items():
            if k in built:
                o = built[k]
                o.matrix_world = C.Matrix.Translation((x, y, 0.0)) @ C.Matrix.Rotation(math.radians(yaw), 4, "Z")
                C.hide(o, False)
                obs.append(o)
        for i in range(7):
            for nm in ("animal_bird_a_1", "animal_bird_a_2"):
                if nm in built and (i % 2 == (0 if nm.endswith("1") else 1)):
                    d = built[nm].copy()
                    C.bpy.context.scene.collection.objects.link(d)
                    d.matrix_world = C.Matrix.Translation((rng.uniform(-5, 6), rng.uniform(-1, 5), rng.uniform(3.0, 4.5))) @ C.Matrix.Rotation(math.radians(rng.uniform(60, 110)), 4, "Z")
                    C.hide(d, False)
        C.bpy.context.view_layer.update()
        C.review(obs, "animals_lineup", figure=True, res=(1920, 1080), samples=96)


if __name__ == "__main__":
    main()
