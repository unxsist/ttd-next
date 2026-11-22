"""The small life of the world (day run 2026-11-22, helper life-2): people of about 1900 who walk the town streets and
the platforms, horse carts and a rider on the roads, cows and sheep on the pastures. For show only
(game/Source/Waybill/Private/WbPeople.cpp).

How they move: each model is one static mesh whose parts swing about fixed joints in the material (M_TileLife, made
by art/unreal/life_assets.py), driven per instance by the game: custom data 0 the gait's phase (cycles), 1 how much
it walks (0 standing, 1 walking), 2 the wheels' angle (radians) or how far a grazing head is down (0..1), 3 the fade
(0..1, dithered). So hundreds of them cost a few instanced draws, no bones and no animation on the CPU.

The part of every vertex is in UV0.x (floor of it): 0 rigid, 1 left leg (horse: front left), 2 right leg (front right),
3 left arm (hind left), 4 right arm (hind right), 5 a skirt (sways with the stride), 6 the head and neck (nods,
grazes), 7 a wheel (turns about the axle). The joints are per rig (one material slot per rig, its numbers in
RIGS below, written to lf_rigs.json for the import). Colours are vertex colours (linear).

Pivot at the ground under the model's middle, its front to +X (Blender metres; +Y is its left).

Usage: tools/buildpc/bl.sh life-2 art/blender/tiles/life.py [review]
  -> C:\\ttd\\export-life-2\\tiles\\lf_*.glb (+ sidecars, lf_rigs.json); review: art/out/life-2/life_*.jpg
"""
import json
import math
import os
import sys

sys.path.append(os.path.dirname(os.path.abspath(__file__)))
import numpy as np  # noqa: E402
import common as C  # noqa: E402

# a helper's own export folder until the merge (the notes of step day-2026-11-22, "Rules for everyone")
if os.name == "nt":
    C.EXPORT = os.path.join(r"C:\ttd\export-life-2", "tiles")
for s in ("lf_human", "lf_cart", "lf_rider", "lf_cow", "lf_sheep"):
    C.PALETTE[s] = ((1.0, 1.0, 1.0), 0.85, 0.0)

# Joints per rig, centimetres in the model's frame (Unreal: X forward, Z up). FrontX/BackX: where the front and hind
# legs hang (a person: both 0); TopZ: the hip or shoulder of the legs; KneeZ; ShoulderZ/ElbowZ: a person's arms;
# NeckX/NeckZ: the head's pivot; WheelX/WheelZ: the axle; swings in degrees; Bob in cm; Kind 0 a person, 1 four legs.
RIGS = {
    "lf_human": dict(FrontX=0, BackX=0, TopZ=88, KneeZ=48, ShoulderZ=141, ElbowZ=112, NeckX=0, NeckZ=150, WheelX=0, WheelZ=0,
                     LegSwing=26, ArmSwing=20, KneeBend=38, Bob=1.6, Kind=0, HeadNod=0, Graze=0),
    "lf_cart": dict(FrontX=138, BackX=28, TopZ=112, KneeZ=55, ShoulderZ=0, ElbowZ=0, NeckX=153, NeckZ=135, WheelX=-122, WheelZ=62,
                    LegSwing=20, ArmSwing=0, KneeBend=40, Bob=1.2, Kind=1, HeadNod=4, Graze=0),
    "lf_rider": dict(FrontX=55, BackX=-55, TopZ=112, KneeZ=55, ShoulderZ=0, ElbowZ=0, NeckX=70, NeckZ=135, WheelX=0, WheelZ=0,
                     LegSwing=20, ArmSwing=0, KneeBend=40, Bob=1.4, Kind=1, HeadNod=4, Graze=0),
    "lf_cow": dict(FrontX=58, BackX=-60, TopZ=92, KneeZ=45, ShoulderZ=0, ElbowZ=0, NeckX=72, NeckZ=112, WheelX=0, WheelZ=0,
                   LegSwing=16, ArmSwing=0, KneeBend=30, Bob=0.8, Kind=1, HeadNod=3, Graze=-52),
    "lf_sheep": dict(FrontX=30, BackX=-32, TopZ=52, KneeZ=26, ShoulderZ=0, ElbowZ=0, NeckX=40, NeckZ=68, WheelX=0, WheelZ=0,
                     LegSwing=18, ArmSwing=0, KneeBend=30, Bob=0.6, Kind=1, HeadNod=3, Graze=-55),
}

RIGID, LEG_L, LEG_R, ARM_L, ARM_R, SKIRT, HEAD, WHEEL = range(8)


def lin(c):
    return tuple(float(x) for x in C.srgb(c))


class LGeo(C.Geo):
    """A Geo whose faces carry the current part in UV0 (x = part + 0.5)."""

    def __init__(self):
        super().__init__()
        self.part = RIGID

    def face(self, idx, slot, uvs=None, col=(1, 1, 1), smooth=False):
        self.f.append((tuple(idx), slot, [(self.part + 0.5, 0.5)] * len(idx), col, smooth))

    def on(self, part):
        self.part = part
        return self

    def ell(self, c, r, slot, col, n=8, rings=5, rot_y=0.0):
        """An ellipsoid (radii r) at c, tilted about Y by rot_y (radians)."""
        c = np.asarray(c, float)
        cy, sy = math.cos(rot_y), math.sin(rot_y)
        idx = []
        for i in range(1, rings):
            t = math.pi * i / rings
            row = []
            for k in range(n):
                a = 2 * math.pi * k / n
                p = np.array([r[0] * math.sin(t) * math.cos(a), r[1] * math.sin(t) * math.sin(a), r[2] * math.cos(t)])
                p = np.array([p[0] * cy + p[2] * sy, p[1], -p[0] * sy + p[2] * cy])
                row.append(self.vert(c + p))
            idx.append(row)
        top = np.array([0, 0, r[2]]); bot = np.array([0, 0, -r[2]])
        top = c + np.array([top[0] * cy + top[2] * sy, 0, -top[0] * sy + top[2] * cy])
        bot = c + np.array([bot[0] * cy + bot[2] * sy, 0, -bot[0] * sy + bot[2] * cy])
        t0, b0 = self.vert(top), self.vert(bot)
        for k in range(n):
            k2 = (k + 1) % n
            self.face([t0, idx[0][k], idx[0][k2]], slot, col=col, smooth=True)
            self.face([b0, idx[-1][k2], idx[-1][k]], slot, col=col, smooth=True)
        for i in range(len(idx) - 1):
            for k in range(n):
                k2 = (k + 1) % n
                self.face([idx[i][k], idx[i + 1][k], idx[i + 1][k2], idx[i][k2]], slot, col=col, smooth=True)

    def loft(self, rings, slot, col, n=8, cap0=True, cap1=True):
        """Elliptic rings [(x, y, z, rx, ry)] stacked along z (any order), joined."""
        rr = []
        for x, y, z, rx, ry in rings:
            rr.append([self.vert((x + rx * math.cos(2 * math.pi * k / n), y + ry * math.sin(2 * math.pi * k / n), z)) for k in range(n)])
        for a, b in zip(rr, rr[1:]):
            up = rings[1][2] > rings[0][2]
            for k in range(n):
                k2 = (k + 1) % n
                q = [a[k], a[k2], b[k2], b[k]]
                self.face(q if up else q[::-1], slot, col=col, smooth=True)
        if cap0:
            self.face(rr[0][::-1] if rings[1][2] > rings[0][2] else rr[0], slot, col=col)
        if cap1:
            self.face(rr[-1] if rings[1][2] > rings[0][2] else rr[-1][::-1], slot, col=col)

    def tube(self, p0, p1, r0, r1, slot, col, n=6):
        self.cylinder(p0, p1, r0, slot, n=n, col=col, r1=r1)


# ------------------------------------------------------------------ people (about 1900)

SKIN = [(0.86, 0.68, 0.56), (0.80, 0.60, 0.47), (0.88, 0.72, 0.62)]


def person(cl, sex="m", hat="bowler", coat_len=0.78, carry=None, skin=0, apron=None, sleeves=None, waistcoat=None):
    g = LGeo()
    S = "lf_human"
    sk = lin(SKIN[skin])
    coat = lin(cl["coat"])
    shoes = lin(cl.get("shoes", (0.10, 0.08, 0.07)))
    # feet and legs swing from the hip (0, 0.88)
    for s, part in ((1, LEG_L), (-1, LEG_R)):
        g.on(part)
        g.box((0.05, s * 0.09, 0.035), (0.25, 0.10, 0.07), S, col=shoes)
        if sex == "m":
            g.tube((0.0, s * 0.088, 0.92), (0.0, s * 0.095, 0.06), 0.078, 0.052, S, lin(cl["trousers"]), n=7)
        else:
            g.tube((0.0, s * 0.085, 0.40), (0.0, s * 0.09, 0.06), 0.05, 0.045, S, lin(cl.get("stockings", (0.12, 0.10, 0.10))), n=6)
    g.on(RIGID)
    # the body: a coat or a bodice from the hem to the shoulders
    if sex == "m":
        hem = 1.47 - coat_len
        rings = [(0.0, 0, hem, 0.125, 0.185), (0.0, 0, 0.98, 0.115, 0.165), (0.0, 0, 1.18, 0.118, 0.175), (0.0, 0, 1.38, 0.115, 0.205), (0.0, 0, 1.47, 0.07, 0.12)]
        if hem < 0.85:
            g.on(SKIRT)      # a long coat's skirts sway with the stride
            g.loft([(0.0, 0, hem, 0.15, 0.2), (0.0, 0, 0.96, 0.12, 0.168)], S, coat, n=8, cap1=False)
            g.on(RIGID)
            rings = rings[1:]
        g.loft(rings, S, coat, n=8)
        if waistcoat:
            g.box((0.105, 0, 1.22), (0.04, 0.13, 0.32), S, col=lin(waistcoat))
        g.box((0.11, 0, 1.36), (0.03, 0.07, 0.1), S, col=lin(cl.get("shirt", (0.9, 0.88, 0.82))))
    else:
        g.on(SKIRT)
        sc = lin(cl["skirt"])
        g.loft([(0.02, 0, 0.03, 0.27, 0.27), (0.01, 0, 0.35, 0.22, 0.23), (0.0, 0, 0.72, 0.16, 0.19), (0.0, 0, 0.98, 0.115, 0.16)], S, sc, n=10, cap1=False)
        if apron:
            g.box((0.17, 0, 0.6), (0.04, 0.24, 0.7), S, col=lin(apron))
        g.on(RIGID)
        g.loft([(0.0, 0, 0.96, 0.115, 0.155), (0.0, 0, 1.18, 0.12, 0.165), (0.0, 0, 1.37, 0.11, 0.195), (0.0, 0, 1.46, 0.07, 0.115)], S, coat, n=8)
    # neck, head, hair
    g.tube((0, 0, 1.45), (0, 0, 1.56), 0.048, 0.045, S, sk, n=6)
    g.ell((0.01, 0, 1.635), (0.098, 0.088, 0.112), S, sk, n=8, rings=5)
    hair = lin(cl.get("hair", (0.25, 0.17, 0.10)))
    g.ell((-0.025, 0, 1.66), (0.09, 0.092, 0.1), S, hair, n=8, rings=4)
    if sex == "f" and hat not in ("bonnet",):
        g.ell((-0.085, 0, 1.64), (0.05, 0.06, 0.05), S, hair, n=6, rings=3)     # a bun
    hc = lin(cl.get("hat", (0.08, 0.08, 0.08)))
    if hat == "bowler":
        g.ell((0.0, 0, 1.735), (0.105, 0.095, 0.075), S, hc, n=8, rings=4)
        g.tube((0, 0, 1.70), (0, 0, 1.715), 0.15, 0.15, S, hc, n=10)
    elif hat == "top":
        g.tube((0, 0, 1.70), (0, 0, 1.90), 0.085, 0.092, S, hc, n=8)
        g.tube((0, 0, 1.70), (0, 0, 1.715), 0.145, 0.145, S, hc, n=10)
    elif hat == "cap":
        g.ell((0.01, 0, 1.725), (0.12, 0.105, 0.05), S, hc, n=8, rings=4)
        g.box((0.115, 0, 1.71), (0.09, 0.15, 0.02), S, col=hc)
    elif hat == "boater":
        g.tube((0, 0, 1.71), (0, 0, 1.79), 0.095, 0.095, S, hc, n=8)
        g.tube((0, 0, 1.71), (0, 0, 1.722), 0.17, 0.17, S, hc, n=12)
        g.tube((0, 0, 1.735), (0, 0, 1.765), 0.097, 0.097, S, lin(cl.get("band", (0.15, 0.18, 0.3))), n=8)
    elif hat == "wide":
        g.tube((0.01, 0, 1.70), (0.01, 0, 1.712), 0.22, 0.22, S, hc, n=12)
        g.ell((0.0, 0, 1.75), (0.1, 0.095, 0.065), S, hc, n=8, rings=4)
        g.ell((0.0, 0.06, 1.76), (0.05, 0.05, 0.04), S, lin(cl.get("band", (0.7, 0.3, 0.3))), n=6, rings=3)
    elif hat == "bonnet":
        g.ell((-0.02, 0, 1.67), (0.11, 0.105, 0.12), S, hc, n=8, rings=4)
    # arms swing from the shoulder (z 1.41); hands at the end
    sl = lin(sleeves) if sleeves else coat
    for s, part in ((1, ARM_L), (-1, ARM_R)):
        g.on(part)
        g.tube((0.0, s * 0.195, 1.42), (0.0, s * 0.215, 1.12), 0.055, 0.05, S, sl, n=6)
        g.tube((0.0, s * 0.215, 1.12), (0.03, s * 0.225, 0.84), 0.05, 0.042, S, sl, n=6)
        g.ell((0.035, s * 0.228, 0.79), (0.035, 0.03, 0.05), S, sk, n=6, rings=3)
        if carry and carry[0] == s:
            kind, col = carry[1], lin(carry[2])
            if kind == "case":
                g.box((0.04, s * 0.25, 0.62), (0.40, 0.11, 0.28), S, col=col)
            elif kind == "basket":
                g.box((0.05, s * 0.26, 0.68), (0.30, 0.2, 0.14), S, col=col)
                g.tube((-0.08, s * 0.26, 0.75), (0.17, s * 0.26, 0.75), 0.01, 0.01, S, col, n=4)
            elif kind == "parcel":
                g.box((0.04, s * 0.24, 0.72), (0.22, 0.12, 0.16), S, col=col)
    g.on(RIGID)
    return g


PEOPLE = {
    # men: a dark suit and a bowler; a working man with a flat cap; a long coat and a top hat; shirt sleeves and a waistcoat
    "lf_man_a": dict(cl=dict(coat=(0.17, 0.17, 0.18), trousers=(0.2, 0.2, 0.21), hat=(0.07, 0.07, 0.07)), hat="bowler", coat_len=0.72),
    "lf_man_b": dict(cl=dict(coat=(0.42, 0.33, 0.24), trousers=(0.52, 0.47, 0.38), hat=(0.33, 0.30, 0.27), hair=(0.35, 0.25, 0.15)), hat="cap", coat_len=0.68, skin=1),
    "lf_man_c": dict(cl=dict(coat=(0.15, 0.19, 0.29), trousers=(0.18, 0.18, 0.2), hat=(0.06, 0.06, 0.07)), hat="top", coat_len=0.95, carry=(-1, "case", (0.36, 0.22, 0.13))),
    "lf_man_d": dict(cl=dict(coat=(0.36, 0.30, 0.26), trousers=(0.30, 0.26, 0.22), hat=(0.36, 0.34, 0.31)), hat="cap", coat_len=0.68,
                     sleeves=(0.86, 0.84, 0.78), waistcoat=(0.36, 0.30, 0.26), skin=1),
    "lf_man_e": dict(cl=dict(coat=(0.62, 0.58, 0.48), trousers=(0.42, 0.40, 0.36), hat=(0.85, 0.76, 0.52), band=(0.2, 0.22, 0.4)), hat="boater", coat_len=0.7,
                     carry=(1, "parcel", (0.7, 0.6, 0.45)), skin=2),
    # women: a long dark-blue skirt and a white blouse under a wide hat; a claret coat-dress; a countrywoman with an apron and a basket
    "lf_woman_a": dict(sex="f", cl=dict(coat=(0.88, 0.86, 0.8), skirt=(0.17, 0.21, 0.33), hat=(0.82, 0.72, 0.5), band=(0.55, 0.22, 0.25), hair=(0.38, 0.22, 0.12)), hat="wide", skin=2),
    "lf_woman_b": dict(sex="f", cl=dict(coat=(0.42, 0.14, 0.15), skirt=(0.40, 0.14, 0.15), hat=(0.18, 0.12, 0.12), band=(0.2, 0.2, 0.2), hair=(0.15, 0.1, 0.08)), hat="wide",
                       carry=(-1, "parcel", (0.15, 0.12, 0.1))),
    "lf_woman_c": dict(sex="f", cl=dict(coat=(0.40, 0.44, 0.38), skirt=(0.36, 0.40, 0.34), hat=(0.88, 0.86, 0.8)), hat="bonnet", apron=(0.9, 0.88, 0.82),
                       carry=(1, "basket", (0.55, 0.42, 0.25)), skin=1),
    "lf_woman_d": dict(sex="f", cl=dict(coat=(0.55, 0.50, 0.40), skirt=(0.30, 0.25, 0.20), hat=(0.3, 0.32, 0.25), band=(0.75, 0.7, 0.6), hair=(0.3, 0.2, 0.12)), hat="wide"),
    # a child (drawn at 0.68 by the game)
    "lf_child_a": dict(cl=dict(coat=(0.28, 0.32, 0.42), trousers=(0.26, 0.24, 0.22), hat=(0.3, 0.3, 0.32), hair=(0.55, 0.4, 0.22)), hat="cap", coat_len=0.62, skin=2),
    "lf_child_b": dict(sex="f", cl=dict(coat=(0.62, 0.40, 0.38), skirt=(0.62, 0.40, 0.38), hat=(0.85, 0.78, 0.55), band=(0.3, 0.4, 0.6), hair=(0.6, 0.45, 0.25)), hat="wide",
                       apron=(0.92, 0.9, 0.86), skin=2),
}


# ------------------------------------------------------------------ horses, carts, animals

def horse(g, slot, ox=0.0, coat=(0.36, 0.22, 0.13), mane=(0.12, 0.08, 0.06), legs=None):
    """A draught horse, about 2.4 m long and 1.6 m at the withers, centred at ox, head to +X."""
    c = lin(coat); d = lin(mane)
    lg = lin(legs) if legs else c
    g.on(RIGID)
    g.ell((ox, 0, 1.25), (0.82, 0.30, 0.33), slot, c, n=10, rings=6)
    g.ell((ox - 0.55, 0, 1.24), (0.32, 0.28, 0.3), slot, c, n=8, rings=4)
    g.ell((ox + 0.52, 0, 1.28), (0.32, 0.27, 0.32), slot, c, n=8, rings=4)
    g.tube((ox - 0.82, 0, 1.38), (ox - 0.92, 0, 0.78), 0.06, 0.09, slot, d, n=6)      # the tail
    # the collar and the harness band (a draught horse)
    for part, x, s in ((LEG_L, 0.55, 1), (LEG_R, 0.55, -1), (ARM_L, -0.55, 1), (ARM_R, -0.55, -1)):
        g.on(part)
        g.tube((ox + x, s * 0.17, 1.2), (ox + x + (0.02 if x > 0 else -0.04), s * 0.17, 0.6), 0.10, 0.065, slot, c, n=6)
        g.tube((ox + x + (0.02 if x > 0 else -0.04), s * 0.17, 0.6), (ox + x, s * 0.17, 0.1), 0.06, 0.05, slot, lg, n=6)
        g.tube((ox + x, s * 0.17, 0.12), (ox + x + 0.02, s * 0.17, 0.0), 0.075, 0.08, slot, lin((0.85, 0.82, 0.75)) if legs else d, n=6)   # feathered hoof
    g.on(HEAD)
    g.tube((ox + 0.65, 0, 1.38), (ox + 1.0, 0, 1.72), 0.2, 0.13, slot, c, n=8)
    g.tube((ox + 0.98, 0, 1.76), (ox + 1.38, 0, 1.5), 0.115, 0.075, slot, c, n=8)
    g.tube((ox + 0.66, 0, 1.52), (ox + 0.98, 0, 1.86), 0.04, 0.03, slot, d, n=4)       # the mane
    g.tube((ox + 1.0, 0.05, 1.83), (ox + 0.98, 0.06, 1.93), 0.025, 0.01, slot, c, n=4)
    g.tube((ox + 1.0, -0.05, 1.83), (ox + 0.98, -0.06, 1.93), 0.025, 0.01, slot, c, n=4)
    g.tube((ox + 0.7, 0, 1.3), (ox + 0.82, 0, 1.62), 0.22, 0.2, slot, lin((0.18, 0.12, 0.08)), n=8)    # the collar
    g.on(RIGID)


def wheel(g, slot, cx, y, cz, r, col):
    g.on(WHEEL)
    n = 14
    for k in range(n):
        a0, a1 = 2 * math.pi * k / n, 2 * math.pi * (k + 1) / n
        p0 = (cx + r * math.cos(a0), y, cz + r * math.sin(a0))
        p1 = (cx + r * math.cos(a1), y, cz + r * math.sin(a1))
        g.tube(p0, p1, 0.035, 0.035, slot, col, n=4)
    for k in range(6):
        a = 2 * math.pi * k / 6 + 0.2
        g.tube((cx, y, cz), (cx + r * math.cos(a), y, cz + r * math.sin(a)), 0.018, 0.018, slot, col, n=4)
    g.tube((cx, y - 0.08, cz), (cx, y + 0.08, cz), 0.07, 0.07, slot, col, n=6)
    g.on(RIGID)


def seated(g, slot, x, z, coat, hat=(0.1, 0.1, 0.1), skin=0, reins_to=None):
    """A seated driver: rigid, hands forward."""
    c = lin(coat)
    g.on(RIGID)
    for s in (1, -1):
        g.tube((x, s * 0.09, z), (x + 0.42, s * 0.1, z), 0.075, 0.065, slot, c, n=6)
        g.tube((x + 0.42, s * 0.1, z), (x + 0.45, s * 0.11, z - 0.42), 0.06, 0.05, slot, lin((0.2, 0.18, 0.16)), n=6)
        g.tube((x, s * 0.2, z + 0.52), (x + 0.2, s * 0.21, z + 0.3), 0.05, 0.045, slot, c, n=6)
        g.tube((x + 0.2, s * 0.21, z + 0.3), (x + 0.42, s * 0.17, z + 0.33), 0.045, 0.04, slot, c, n=6)
    g.loft([(x, 0, z - 0.02, 0.13, 0.18), (x - 0.02, 0, z + 0.3, 0.12, 0.17), (x - 0.02, 0, z + 0.52, 0.11, 0.2), (x - 0.02, 0, z + 0.6, 0.07, 0.12)], slot, c, n=8)
    g.ell((x, 0, z + 0.75), (0.095, 0.085, 0.11), slot, lin(SKIN[skin]), n=8, rings=5)
    g.ell((x - 0.01, 0, z + 0.84), (0.11, 0.1, 0.055), slot, lin(hat), n=8, rings=4)
    g.box((x + 0.1, 0, z + 0.82), (0.09, 0.15, 0.02), slot, col=lin(hat))
    if reins_to is not None:
        for s in (1, -1):
            g.tube((x + 0.42, s * 0.17, z + 0.33), (reins_to[0], s * 0.12, reins_to[1]), 0.008, 0.008, slot, lin((0.12, 0.08, 0.05)), n=3)


def cart(load="goods"):
    """A two-wheeled farm cart behind a horse, the carter on the front board. Built with the horse at +1.55 m, then
    moved so the whole is centred (pivot under its middle)."""
    g = LGeo()
    S = "lf_cart"
    wood = lin((0.45, 0.33, 0.2)); dark = lin((0.25, 0.18, 0.11))
    horse(g, S, 1.55, coat=(0.36, 0.22, 0.13) if load == "goods" else (0.55, 0.42, 0.3), legs=(0.36, 0.22, 0.13) if load == "goods" else None)
    g.on(RIGID)
    g.box((-0.5, 0, 0.98), (1.9, 1.25, 0.1), S, col=wood)
    for s in (1, -1):
        g.box((-0.5, s * 0.6, 1.2), (1.9, 0.06, 0.34), S, col=wood)
        g.tube((0.4, s * 0.52, 1.0), (1.95, s * 0.36, 1.15), 0.035, 0.03, S, dark, n=4)       # the shafts
    g.box((-1.42, 0, 1.18), (0.06, 1.2, 0.3), S, col=wood)
    g.box((0.42, 0, 1.18), (0.06, 1.2, 0.3), S, col=wood)
    if load == "hay":
        hay = lin((0.78, 0.68, 0.38))
        g.ell((-0.55, 0, 1.55), (1.15, 0.78, 0.55), S, hay, n=10, rings=6)
        g.ell((-0.3, 0.15, 1.95), (0.7, 0.5, 0.3), S, lin((0.72, 0.62, 0.34)), n=8, rings=4)
    else:
        for x, y, c in ((-0.9, 0.25, (0.55, 0.45, 0.3)), (-0.9, -0.25, (0.5, 0.4, 0.28)), (-0.35, 0.2, (0.42, 0.36, 0.3)), (-0.35, -0.22, (0.6, 0.52, 0.36))):
            g.ell((x, y, 1.2), (0.22, 0.2, 0.2), S, lin(c), n=8, rings=4)          # sacks
        g.tube((-0.9, 0, 1.03), (-0.9, 0, 1.55), 0.17, 0.17, S, lin((0.4, 0.28, 0.18)), n=8)   # a barrel
    seated(g, S, 0.18, 1.08 if load == "goods" else 1.12, (0.32, 0.27, 0.2), hat=(0.25, 0.22, 0.18), skin=1, reins_to=(2.0, 1.45))
    for s in (1, -1):
        wheel(g, S, -0.5, s * 0.74, 0.62, 0.62, dark)
    g.v = [(x - 0.72, y, z) for x, y, z in g.v]
    return g


def rider():
    g = LGeo()
    S = "lf_rider"
    horse(g, S, 0.0, coat=(0.22, 0.14, 0.09), mane=(0.06, 0.05, 0.05), legs=(0.1, 0.08, 0.07))
    g.on(RIGID)
    g.box((-0.05, 0, 1.6), (0.5, 0.62, 0.05), S, col=lin((0.25, 0.15, 0.08)))      # the saddle cloth
    c = lin((0.2, 0.24, 0.2))
    for s in (1, -1):
        g.tube((-0.05, s * 0.16, 1.66), (0.15, s * 0.32, 1.45), 0.07, 0.06, S, lin((0.55, 0.5, 0.4)), n=6)
        g.tube((0.15, s * 0.32, 1.45), (0.08, s * 0.33, 1.08), 0.055, 0.05, S, lin((0.1, 0.08, 0.07)), n=6)
        g.tube((-0.08, s * 0.19, 2.15), (0.08, s * 0.21, 1.9), 0.05, 0.045, S, c, n=6)
        g.tube((0.08, s * 0.21, 1.9), (0.32, s * 0.15, 1.85), 0.045, 0.04, S, c, n=6)
    g.loft([(-0.08, 0, 1.62, 0.13, 0.17), (-0.1, 0, 1.9, 0.12, 0.17), (-0.1, 0, 2.15, 0.11, 0.2), (-0.1, 0, 2.22, 0.07, 0.12)], S, c, n=8)
    g.ell((-0.07, 0, 2.37), (0.095, 0.085, 0.11), S, lin(SKIN[0]), n=8, rings=5)
    g.ell((-0.07, 0, 2.47), (0.105, 0.095, 0.075), S, lin((0.08, 0.08, 0.08)), n=8, rings=4)
    g.tube((-0.07, 0, 2.43), (-0.07, 0, 2.445), 0.15, 0.15, S, lin((0.08, 0.08, 0.08)), n=10)
    return g


def cow(brown=False):
    g = LGeo()
    S = "lf_cow"
    white = lin((0.9, 0.88, 0.82)); black = lin((0.1, 0.09, 0.09)); br = lin((0.5, 0.3, 0.17))
    patch = br if brown else black
    rng = np.random.default_rng(5 if brown else 3)
    g.on(RIGID)
    start = len(g.f)
    g.ell((0, 0, 1.02), (0.95, 0.36, 0.38), S, white, n=12, rings=7)
    # patches: recolour faces by a hash of where they are
    for i in range(start, len(g.f)):
        idx, s, uv, col, sm = g.f[i]
        p = np.mean([g.v[k] for k in idx], axis=0)
        v = math.sin(p[0] * 5.1 + 1.3) + math.sin(p[1] * 7.3 + p[2] * 4.1) + rng.uniform(-0.4, 0.4)
        g.f[i] = (idx, s, uv, patch if (v > 0.1 or brown and v > -0.9) else white, sm)
    g.ell((0.0, 0, 0.7), (0.14, 0.12, 0.08), S, lin((0.85, 0.6, 0.58)), n=6, rings=3) if not brown else None
    g.tube((-0.93, 0, 1.25), (-0.97, 0, 0.55), 0.03, 0.03, S, patch, n=4)
    for part, x, s in ((LEG_L, 0.58, 1), (LEG_R, 0.58, -1), (ARM_L, -0.6, 1), (ARM_R, -0.6, -1)):
        g.on(part)
        g.tube((x, s * 0.2, 0.95), (x, s * 0.2, 0.45), 0.1, 0.07, S, white if not brown else br, n=6)
        g.tube((x, s * 0.2, 0.45), (x, s * 0.2, 0.06), 0.06, 0.055, S, white if not brown else br, n=6)
        g.tube((x, s * 0.2, 0.07), (x, s * 0.2, 0.0), 0.06, 0.06, S, lin((0.15, 0.12, 0.1)), n=6)
    g.on(HEAD)
    g.tube((0.75, 0, 1.12), (1.05, 0, 1.22), 0.22, 0.16, S, patch, n=8)
    g.tube((1.05, 0, 1.22), (1.38, 0, 1.0), 0.15, 0.1, S, patch, n=8)
    g.ell((1.4, 0, 0.98), (0.08, 0.1, 0.07), S, lin((0.8, 0.6, 0.55)), n=6, rings=3)
    for s in (1, -1):
        g.tube((1.08, s * 0.1, 1.3), (1.05, s * 0.24, 1.36), 0.025, 0.012, S, lin((0.85, 0.82, 0.7)), n=4)
        g.tube((1.04, s * 0.12, 1.22), (1.0, s * 0.27, 1.18), 0.04, 0.02, S, patch, n=4)
    g.on(RIGID)
    return g


def sheep():
    g = LGeo()
    S = "lf_sheep"
    wool = lin((0.86, 0.83, 0.74)); dark = lin((0.14, 0.12, 0.11))
    g.on(RIGID)
    g.ell((0, 0, 0.62), (0.56, 0.32, 0.3), S, wool, n=10, rings=6)
    g.ell((0.25, 0, 0.66), (0.3, 0.3, 0.28), S, wool, n=8, rings=4)
    for part, x, s in ((LEG_L, 0.3, 1), (LEG_R, 0.3, -1), (ARM_L, -0.32, 1), (ARM_R, -0.32, -1)):
        g.on(part)
        g.tube((x, s * 0.15, 0.45), (x, s * 0.15, 0.0), 0.035, 0.03, S, dark, n=5)
    g.on(HEAD)
    g.tube((0.42, 0, 0.72), (0.62, 0, 0.78), 0.13, 0.1, S, wool, n=6)
    g.tube((0.6, 0, 0.82), (0.8, 0, 0.66), 0.09, 0.055, S, dark, n=6)
    for s in (1, -1):
        g.tube((0.63, s * 0.06, 0.82), (0.6, s * 0.18, 0.78), 0.03, 0.015, S, dark, n=4)
    g.on(RIGID)
    return g


ANIMALS = {"lf_cart_goods": lambda: cart("goods"), "lf_cart_hay": lambda: cart("hay"), "lf_rider": rider,
           "lf_cow_a": lambda: cow(False), "lf_cow_b": lambda: cow(True), "lf_sheep_a": sheep}


# ------------------------------------------------------------------ the motion, as the material does it (review)

def pose(g, slot, ph, amt, extra=0.0):
    """The vertices of g posed as M_TileLife poses them (metres): ph cycles, amt 0..1, extra wheel angle or graze."""
    R = RIGS[slot]
    v = np.array(g.v, float) * 100.0
    out = v.copy()
    part = np.zeros(len(v), int)
    for idx, s, uv, col, sm in g.f:
        for k in idx:
            part[k] = int(uv[0][0])
    a2 = 2 * math.pi * ph

    def rot(P, px, pz, a, w=1.0):
        a = a * w
        c, s = np.cos(a), np.sin(a)
        dx, dz = P[..., 0] - px, P[..., 2] - pz
        Q = P.copy()
        Q[..., 0] = px + dx * c - dz * s
        Q[..., 2] = pz + dx * s + dz * c
        return Q
    D = math.radians
    for i, p in enumerate(v):
        q = p.copy()
        pt = part[i]
        if R["Kind"] == 0:
            if pt in (LEG_L, LEG_R):
                off = 0.0 if pt == LEG_L else math.pi
                a = amt * D(R["LegSwing"]) * math.sin(a2 + off)
                bend = amt * D(R["KneeBend"]) * max(0.0, math.cos(a2 + off)) ** 1.5
                w = min(1.0, max(0.0, (R["KneeZ"] + 4 - q[2]) / 8.0))
                q = rot(q, 0.0, R["KneeZ"], -bend, w)
                q = rot(q, 0.0, R["TopZ"], a)
            elif pt in (ARM_L, ARM_R):
                off = math.pi if pt == ARM_L else 0.0
                a = amt * D(R["ArmSwing"]) * math.sin(a2 + off)
                w = min(1.0, max(0.0, (R["ElbowZ"] + 4 - q[2]) / 8.0))
                q = rot(q, 0.0, R["ElbowZ"], amt * D(8.0) + 0.5 * max(0.0, a), w)
                q = rot(q, 0.0, R["ShoulderZ"], a)
            elif pt == SKIRT:
                k = min(1.0, max(0.0, (R["TopZ"] + 10 - q[2]) / (R["TopZ"] + 10)))
                q[0] += amt * 3.0 * math.sin(2 * a2) * k
            q[2] += amt * R["Bob"] * math.cos(2 * a2)
        else:
            if pt in (LEG_L, LEG_R, ARM_L, ARM_R):
                off = {ARM_L: 0.0, LEG_L: 0.25, ARM_R: 0.5, LEG_R: 0.75}[pt] * 2 * math.pi
                px = R["FrontX"] if pt in (LEG_L, LEG_R) else R["BackX"]
                a = amt * D(R["LegSwing"]) * math.sin(a2 + off)
                bend = amt * D(R["KneeBend"]) * max(0.0, math.cos(a2 + off)) ** 1.5
                w = min(1.0, max(0.0, (R["KneeZ"] + 4 - q[2]) / 8.0))
                q = rot(q, px, R["KneeZ"], -bend, w)
                q = rot(q, px, R["TopZ"], a)
            elif pt == HEAD:
                q = rot(q, R["NeckX"], R["NeckZ"], D(R["HeadNod"]) * amt * math.sin(2 * a2) + D(R["Graze"]) * extra)
            elif pt == WHEEL:
                q = rot(q, R["WheelX"], R["WheelZ"], -extra)
            q[2] += amt * R["Bob"] * math.cos(4 * a2)
        out[i] = q
    h = LGeo()
    h.v = [tuple(p / 100.0) for p in out]
    h.f = g.f
    return h


def review():
    import bpy
    C.review_world(sun_el=42.0, sun_az=150.0)
    bpy.ops.mesh.primitive_plane_add(size=60, location=(0, 0, 0))
    pl = bpy.context.active_object
    m = bpy.data.materials.new("ground")
    m.use_nodes = True
    m.node_tree.nodes["Principled BSDF"].inputs["Base Color"].default_value = (0.16, 0.2, 0.09, 1)
    pl.data.materials.append(m)
    # the lineup: every person mid-stride, then the carts, rider and animals
    y = 4.0
    for i, (pid, spec) in enumerate(PEOPLE.items()):
        g = person(**spec)
        ob = pose(g, "lf_human", 0.25 + 0.13 * i, 1.0).to_object(pid)
        ob.location = (-6.0 + i * 1.1, y, 0)
        if pid.startswith("lf_child"):
            ob.scale = (0.68,) * 3
    for i, (aid, fn) in enumerate(ANIMALS.items()):
        slot = {"lf_cart_goods": "lf_cart", "lf_cart_hay": "lf_cart", "lf_rider": "lf_rider"}.get(aid, "lf_cow" if "cow" in aid else "lf_sheep")
        ob = pose(fn(), slot, 0.1 + 0.2 * i, 0.0 if "cow" in aid else 1.0, 0.8 if "cow" in aid else 0.6).to_object(aid)
        ob.location = (-6.0 + i * 3.4, -1.0 if i % 2 else 0.6, 0)
    C.game_camera((0.0, 1.8, 0.8), 15.0, tilt=32.0, yaw=-20.0, res=(1720, 720))
    out = os.environ.get("TTD_OUT", ".")
    os.makedirs(out, exist_ok=True)
    C.render_still(os.path.join(out, "life_lineup.jpg"), samples=32, label="life-2")
    # the walk: one man and one woman side on at eight phases, and the cart
    for ob in list(bpy.data.objects):
        if ob.name.startswith("lf_"):
            bpy.data.objects.remove(ob)
    for k in range(8):
        ph = k / 8.0
        pose(person(**PEOPLE["lf_man_b"]), "lf_human", ph, 1.0).to_object(f"lf_m{k}").location = (k * 0.9 - 3.2, 1.5, 0)
        pose(person(**PEOPLE["lf_woman_a"]), "lf_human", ph, 1.0).to_object(f"lf_w{k}").location = (k * 0.9 - 3.2, 0.0, 0)
    for k in range(4):
        pose(cart("goods"), "lf_cart", k / 4.0, 1.0, k * 0.8).to_object(f"lf_c{k}").location = (k * 5.4 - 8.0, -3.4, 0)
    C.game_camera((0.0, -0.8, 0.9), 22.0, tilt=12.0, yaw=0.0, res=(1720, 720))
    C.render_still(os.path.join(out, "life_walk.jpg"), samples=24, label="life-2")


def build_all():
    out = {}
    for pid, spec in PEOPLE.items():
        out[pid] = (person(**spec), "lf_human")
    for aid, fn in ANIMALS.items():
        slot = {"lf_cart_goods": "lf_cart", "lf_cart_hay": "lf_cart", "lf_rider": "lf_rider"}.get(aid, "lf_cow" if "cow" in aid else "lf_sheep")
        out[aid] = (fn(), slot)
    return out


if __name__ == "__main__":
    C.clear_scene()
    if "review" in sys.argv:
        review()
        sys.exit(0)
    for aid, (g, slot) in build_all().items():
        C.export_asset(g.to_object(aid), aid, {"origin": "the ground under the middle; front to +X", "rig": slot,
                                               "material": f"{slot}: vertex colour; part in UV0.x (art/blender/tiles/life.py)"})
    os.makedirs(C.EXPORT, exist_ok=True)
    with open(os.path.join(C.EXPORT, "lf_rigs.json"), "w", encoding="utf-8") as f:
        json.dump(RIGS, f, indent=1)
    print("LIFE_EXPORT_OK", len(PEOPLE) + len(ANIMALS))
