"""Life at the works (night of 2026-11-23, helper life-works): working men of about 1900 for the camps, the sawmill,
the pits, the ironworks and a town's building sites, and a draught horse that drags a log. For show only
(game/Source/Waybill/Private/WbWorksLife.cpp).

Two kinds of model, each one static mesh as the people of life.py:

1. Men who work on the spot (an axe, a two-man saw, lifting, a shovel, a hammer, a pike pole). Their parts are turned
   in the material M_TileWork (art/unreal/life_assets.py): the part of every vertex is in UV0.x (floor of it):
   0 rigid (legs), 1 the body and head (leans about the hip), 2 the arms and the tool (raised about the shoulder,
   carried by the body), 3 slides along X (the saw). Per instance: custom data 0 the stroke's phase (cycles), 1 how
   much it works (0 standing at rest, 1 working), 3 the fade. The stroke's numbers are per rig (WORK_RIGS below, in
   lf_rigs.json for the import as the walking rigs are).
2. Men and a horse who walk (a man with a plank on his shoulder, a man with a wheelbarrow, the draught horse): the
   walking rigs of life.py (M_TileLife), the carrying arm rigid.

Clothes: shirt sleeves and waistcoats, flat caps: light against the earth of a yard, so they read at the game camera.
Pivot at the ground under the model's middle (its feet), its front to +X (Blender metres; +Y is its left).

Usage: tools/buildpc/bl.sh life-works art/blender/tiles/life_works.py [review]     (BL_EXPORT=C:/ttd/export-life-works)
  -> <export>\\tiles\\lf_wk_*.glb (+ sidecars) and lf_rigs.json (the walking rigs and these); review:
     art/out/life-works/works_poses.jpg
"""
import json
import math
import os
import sys

sys.path.append(os.path.dirname(os.path.abspath(__file__)))
import numpy as np  # noqa: E402
import common as C  # noqa: E402
import life as L  # noqa: E402
from life import LGeo, lin, SKIN  # noqa: E402

if os.name == "nt":
    # a helper's own export folder until the merge (the notes of step night-2026-11-23), whatever bl.sh's default is
    C.EXPORT = os.path.join(os.environ.get("LIFE_WORKS_EXPORT", r"C:\ttd\export-life-works"), "tiles")

RIGID, TORSO, ARMS, SLIDE = 0, 1, 2, 3

# The strokes, per rig. Centimetres and degrees in the model's frame. The body leans forward about the hip by
# TorsoBase + TorsoSwing * w, the arms rise forward about the shoulder (in the body's frame) by ArmBase + ArmSwing * w,
# where w (0..1) is the stroke's wave: Shape 0 a sine (a saw, a shovel), 1 a chop (raised slowly, struck fast, a
# pause), 2 a dwell (down, wait, up, wait: lifting). At rest (custom data 1 = 0) the body and arms stand at TorsoRest
# and ArmRest. Slide: how far part 3 goes either way along X with the wave (the saw between two sawyers).
WORK_RIGS = {
    "lf_wk_chop": dict(TorsoBase=28, TorsoSwing=-36, TorsoRest=4, ArmBase=48, ArmSwing=112, ArmRest=22, Shape=1, Slide=0),
    "lf_wk_saw": dict(TorsoBase=35, TorsoSwing=20, TorsoRest=5, ArmBase=63, ArmSwing=48, ArmRest=15, Shape=0, Slide=17),
    "lf_wk_lift": dict(TorsoBase=8, TorsoSwing=62, TorsoRest=4, ArmBase=20, ArmSwing=70, ArmRest=10, Shape=2, Slide=0),
    "lf_wk_shovel": dict(TorsoBase=22, TorsoSwing=24, TorsoRest=6, ArmBase=45, ArmSwing=40, ArmRest=30, Shape=0, Slide=0),
    "lf_wk_hammer": dict(TorsoBase=30, TorsoSwing=-10, TorsoRest=4, ArmBase=60, ArmSwing=65, ArmRest=22, Shape=1, Slide=0),
    "lf_wk_pole": dict(TorsoBase=12, TorsoSwing=14, TorsoRest=5, ArmBase=50, ArmSwing=22, ArmRest=42, Shape=0, Slide=0),
}
for _r in WORK_RIGS.values():
    _r.update(HipX=0, HipZ=92, ShoulderX=0, ShoulderZ=141, Master="work")
for _s in list(WORK_RIGS):
    C.PALETTE[_s] = ((1.0, 1.0, 1.0), 0.85, 0.0)

WOOD = (0.50, 0.36, 0.20)
STEEL = (0.62, 0.64, 0.66)
IRON = (0.16, 0.16, 0.17)

# shirt sleeves and a waistcoat, or a short working coat; flat caps
CLOTHES = {
    "shirt_brown": dict(coat=(0.40, 0.31, 0.22), trousers=(0.45, 0.40, 0.33), hat=(0.36, 0.33, 0.29), sleeves=(0.88, 0.86, 0.80), hair=(0.30, 0.20, 0.12)),
    "shirt_blue": dict(coat=(0.26, 0.31, 0.40), trousers=(0.36, 0.33, 0.30), hat=(0.30, 0.30, 0.32), sleeves=(0.86, 0.85, 0.82), hair=(0.20, 0.14, 0.10)),
    "shirt_green": dict(coat=(0.30, 0.36, 0.27), trousers=(0.48, 0.42, 0.32), hat=(0.40, 0.36, 0.28), sleeves=(0.90, 0.87, 0.78), hair=(0.42, 0.30, 0.18)),
    "coat_brown": dict(coat=(0.46, 0.36, 0.25), trousers=(0.52, 0.47, 0.38), hat=(0.33, 0.30, 0.27), hair=(0.35, 0.25, 0.15)),
    # the clothes of life.py's lf_man_b and lf_man_d, to the number: a man who stops work and walks off is drawn as that
    # walker, cross-faded in place, so the two must match
    "man_b": dict(coat=(0.42, 0.33, 0.24), trousers=(0.52, 0.47, 0.38), hat=(0.33, 0.30, 0.27), hair=(0.35, 0.25, 0.15)),
    "man_d": dict(coat=(0.36, 0.30, 0.26), trousers=(0.30, 0.26, 0.22), hat=(0.36, 0.34, 0.31), sleeves=(0.86, 0.84, 0.78)),
    "shirt_red": dict(coat=(0.47, 0.24, 0.19), trousers=(0.30, 0.28, 0.27), hat=(0.26, 0.24, 0.22), sleeves=(0.87, 0.84, 0.78), hair=(0.16, 0.11, 0.08)),
}


def _rod(g, p0, d, a, b, r, slot, col, n=5):
    """A rod along the unit direction d through p0, from a to b metres along it."""
    p0 = np.asarray(p0, float); d = np.asarray(d, float)
    g.tube(tuple(p0 + d * a), tuple(p0 + d * b), r, r, slot, col, n=n)


def worker(rig, clothes, tool=None, gait=False, arms="grip", stance=0.16, skin=1, load=None):
    """A working man, upright with his arms down in front (the material or the walk poses him).
    gait False: parts for M_TileWork (legs rigid, body, arms with the tool). gait True: the walking rig (legs swing,
    the body rigid, arms rigid with what they hold except a free left arm)."""
    g = LGeo()
    S = rig
    cl = CLOTHES[clothes]
    sk = lin(SKIN[skin])
    coat = lin(cl["coat"])
    p_legs = (L.LEG_L, L.LEG_R) if gait else (RIGID, RIGID)
    p_body = RIGID if gait else TORSO
    p_arm = RIGID if gait else ARMS
    if gait:
        stance = 0.0
    # legs and boots: a stride apart when he stands to work
    for s, part, fx in ((1, p_legs[0], stance), (-1, p_legs[1], -stance)):
        g.on(part)
        g.box((fx + 0.05, s * 0.10, 0.04), (0.26, 0.11, 0.08), S, col=lin((0.10, 0.08, 0.07)))
        g.tube((0.0, s * 0.088, 0.94), (fx, s * 0.10, 0.07), 0.08, 0.055, S, lin(cl["trousers"]), n=7)
    # the body: a waistcoat over a shirt, or a short coat
    g.on(p_body)
    g.loft([(0.0, 0, 0.80, 0.125, 0.185), (0.0, 0, 0.98, 0.115, 0.165), (0.0, 0, 1.18, 0.118, 0.175), (0.0, 0, 1.38, 0.115, 0.205), (0.0, 0, 1.47, 0.07, 0.12)],
           S, coat, n=8)
    if cl.get("sleeves"):
        g.box((0.108, 0, 1.33), (0.035, 0.09, 0.16), S, col=lin(cl["sleeves"]))        # the shirt front above the waistcoat
    g.tube((0, 0, 1.45), (0, 0, 1.56), 0.048, 0.045, S, sk, n=6)
    g.ell((0.01, 0, 1.635), (0.098, 0.088, 0.112), S, sk, n=8, rings=5)
    g.ell((-0.025, 0, 1.66), (0.09, 0.092, 0.1), S, lin(cl.get("hair", (0.25, 0.17, 0.10))), n=8, rings=4)
    hc = lin(cl["hat"])
    g.ell((0.01, 0, 1.725), (0.12, 0.105, 0.05), S, hc, n=8, rings=4)
    g.box((0.115, 0, 1.71), (0.09, 0.15, 0.02), S, col=hc)
    # the arms
    sl = lin(cl["sleeves"]) if cl.get("sleeves") else coat
    g.on(p_arm)
    if arms == "grip":
        # both hands together in front and below, on a handle: the left a hand's width lower
        for s, hand in ((1, (0.15, 0.035, 0.84)), (-1, (0.11, -0.035, 0.93))):
            el = (0.07, s * 0.19, 1.14)
            g.tube((0.0, s * 0.195, 1.42), el, 0.055, 0.05, S, sl, n=6)
            g.tube(el, hand, 0.05, 0.042, S, sl, n=6)
            g.ell(hand, (0.04, 0.035, 0.045), S, sk, n=6, rings=3)
        grip = np.array([0.13, 0.0, 0.885])
        d = lambda deg: np.array([math.sin(math.radians(deg)), 0.0, -math.cos(math.radians(deg))])   # forward of straight down
        wood = lin(WOOD); steel = lin(STEEL)
        if tool == "axe":
            dd = d(25.0)
            _rod(g, grip, dd, -0.16, 0.74, 0.02, S, wood)
            head = grip + dd * 0.74
            fw = np.array([dd[2], 0.0, -dd[0]]) * -1.0            # across the handle, to the front
            g.box(tuple(head + fw * 0.07), (0.20, 0.045, 0.11), S, col=steel)
        elif tool == "sledge":
            dd = d(25.0)
            _rod(g, grip, dd, -0.14, 0.62, 0.02, S, wood)
            g.box(tuple(grip + dd * 0.62), (0.20, 0.09, 0.09), S, col=lin(IRON))
        elif tool == "shovel":
            dd = d(48.0)
            _rod(g, grip, dd, -0.42, 0.72, 0.02, S, wood)
            tip = grip + dd * 0.86
            g.box(tuple(tip), (0.30, 0.24, 0.03), S, col=lin((0.30, 0.31, 0.33)), xf=None)
            g.ell(tuple(tip + np.array([0.0, 0.0, 0.05])), (0.14, 0.11, 0.06), S, lin((0.32, 0.26, 0.2)), n=6, rings=3)   # a shovelful
        elif tool == "pole":
            dd = d(62.0)
            _rod(g, grip, dd, -0.9, 2.5, 0.02, S, wood, n=5)
            g.box(tuple(grip + dd * 2.5), (0.12, 0.03, 0.03), S, col=steel)
    elif arms == "carry":
        # the right arm up to a plank on the shoulder; the left swings free
        el = (0.16, -0.27, 1.36)
        g.tube((0.0, -0.195, 1.42), el, 0.055, 0.05, S, sl, n=6)
        g.tube(el, (0.2, -0.2, 1.55), 0.05, 0.042, S, sl, n=6)
        g.ell((0.2, -0.2, 1.57), (0.04, 0.035, 0.045), S, sk, n=6, rings=3)
        g.on(L.ARM_L)
        g.tube((0.0, 0.195, 1.42), (0.0, 0.215, 1.12), 0.055, 0.05, S, sl, n=6)
        g.tube((0.0, 0.215, 1.12), (0.03, 0.225, 0.84), 0.05, 0.042, S, sl, n=6)
        g.ell((0.035, 0.228, 0.79), (0.035, 0.03, 0.05), S, sk, n=6, rings=3)
        g.on(RIGID)
        if load == "plank":
            pl = lin((0.80, 0.66, 0.44))
            for k in range(2):
                g.box((0.25, -0.2, 1.535 + k * 0.05), (3.6, 0.22, 0.045), S, col=tuple(c * (1.0 - 0.08 * k) for c in pl))
        elif load == "sack":
            g.ell((0.02, -0.16, 1.60), (0.34, 0.2, 0.17), S, lin((0.70, 0.62, 0.46)), n=8, rings=4)
    elif arms == "barrow":
        for s in (1, -1):
            el = (-0.02, s * 0.24, 1.13)
            hand = (0.12, s * 0.29, 0.86)
            g.tube((0.0, s * 0.195, 1.42), el, 0.055, 0.05, S, sl, n=6)
            g.tube(el, hand, 0.05, 0.042, S, sl, n=6)
            g.ell(hand, (0.04, 0.035, 0.045), S, sk, n=6, rings=3)
            g.tube((0.08, s * 0.29, 0.86), (1.42, s * 0.10, 0.30), 0.022, 0.022, S, lin(WOOD), n=4)      # the shafts
            g.tube((0.62, s * 0.24, 0.62), (0.56, s * 0.25, 0.06), 0.02, 0.02, S, lin(WOOD), n=4)       # the legs
        g.box((0.95, 0, 0.62), (0.72, 0.52, 0.06), S, col=lin(WOOD))
        for s in (1, -1):
            g.box((0.95, s * 0.27, 0.76), (0.72, 0.03, 0.26), S, col=lin((0.46, 0.33, 0.19)))
        g.box((1.31, 0, 0.78), (0.03, 0.52, 0.30), S, col=lin((0.46, 0.33, 0.19)))
        g.ell((0.95, 0, 0.84), (0.34, 0.24, 0.16), S, lin(load or (0.34, 0.27, 0.2)), n=8, rings=4)   # the load
        L.wheel(g, S, 1.42, 0.0, 0.27, 0.27, lin((0.2, 0.15, 0.1)))
    g.on(RIGID)
    return g


def crosscut():
    """The two-man saw: a long blade with an upright handle at each end, across a log. Pivot under its middle; it
    slides along X with the sawyers' stroke (all of it part 3)."""
    g = LGeo()
    g.on(SLIDE)
    S = "lf_wk_saw"
    g.box((0.0, 0, 0.74), (1.72, 0.012, 0.15), S, col=lin(STEEL))
    for s in (1, -1):
        g.tube((s * 0.86, 0, 0.70), (s * 0.86, 0, 0.98), 0.022, 0.022, S, lin(WOOD), n=5)
    g.on(RIGID)
    return g


def horse():
    """The draught horse in its collar, with traces back to a swingletree (the log's chain hooks on there, at
    x -1.45, 0.45 m up). The rider's rig (four legs, a nodding head)."""
    g = LGeo()
    S = "lf_rider"
    L.horse(g, S, 0.0, coat=(0.47, 0.36, 0.27), mane=(0.16, 0.12, 0.10), legs=(0.40, 0.30, 0.22))
    g.on(RIGID)
    dark = lin((0.14, 0.10, 0.07))
    g.box((0.05, 0, 1.585), (0.34, 0.60, 0.035), S, col=dark)                              # the back band
    for s in (1, -1):
        g.tube((0.72, s * 0.24, 1.36), (-1.42, s * 0.40, 0.50), 0.014, 0.014, S, dark, n=4)   # the traces
        g.tube((0.05, s * 0.30, 1.58), (0.0, s * 0.31, 1.02), 0.012, 0.012, S, dark, n=4)
    g.tube((-1.42, -0.46, 0.50), (-1.42, 0.46, 0.50), 0.03, 0.03, S, lin(WOOD), n=5)        # the swingletree
    return g


def draglog():
    """A felled log on its chain. Pivot at the hook (the horse's swingletree), the log trailing to -X on the ground."""
    g = LGeo()
    S = "lf_cart"
    bark = lin((0.30, 0.22, 0.15)); end = lin((0.72, 0.56, 0.36))
    g.on(RIGID)
    g.tube((0.0, 0, 0.50), (-0.85, 0, 0.30), 0.016, 0.016, S, lin(IRON), n=4)
    g.cylinder((-0.80, 0, 0.30), (-5.6, 0, 0.24), 0.30, S, n=9, col=bark, caps=False, r1=0.22)
    for x, r, sgn in ((-0.80, 0.30, 1), (-5.6, 0.22, -1)):
        z = 0.30 if sgn > 0 else 0.24
        ring = [g.vert((x, r * math.cos(2 * math.pi * k / 9), z + r * math.sin(2 * math.pi * k / 9))) for k in range(9)]
        g.face(ring if sgn < 0 else ring[::-1], S, col=end)
    return g


# id: (builder, rig)
FIGURES = {
    "lf_wk_axeman": (lambda: worker("lf_wk_chop", "shirt_brown", tool="axe"), "lf_wk_chop"),
    "lf_wk_sawyer_a": (lambda: worker("lf_wk_saw", "man_b"), "lf_wk_saw"),
    "lf_wk_sawyer_b": (lambda: worker("lf_wk_saw", "man_d"), "lf_wk_saw"),
    "lf_wk_crosscut": (crosscut, "lf_wk_saw"),
    "lf_wk_lifter": (lambda: worker("lf_wk_lift", "shirt_green", skin=2), "lf_wk_lift"),
    "lf_wk_shoveler": (lambda: worker("lf_wk_shovel", "shirt_red", tool="shovel"), "lf_wk_shovel"),
    "lf_wk_hammerer": (lambda: worker("lf_wk_hammer", "shirt_blue", tool="sledge", skin=2), "lf_wk_hammer"),
    "lf_wk_poler": (lambda: worker("lf_wk_pole", "shirt_brown", tool="pole", skin=0), "lf_wk_pole"),
    "lf_wk_carrier": (lambda: worker("lf_human", "man_d", gait=True, arms="carry", load="plank"), "lf_human"),
    "lf_wk_porter": (lambda: worker("lf_human", "man_b", gait=True, arms="carry", load="sack"), "lf_human"),
    "lf_wk_barrow": (lambda: worker("lf_human", "man_d", gait=True, arms="barrow"), "lf_human"),
    "lf_wk_horse": (horse, "lf_rider"),
    "lf_wk_draglog": (draglog, "lf_cart"),
}


# ------------------------------------------------------------------ the stroke, as M_TileWork does it (review)

def wave(shape, u):
    u = u % 1.0
    sm = lambda a, b, x: (lambda t: t * t * (3 - 2 * t))(min(1.0, max(0.0, (x - a) / (b - a))))
    if shape < 0.5:
        return 0.5 + 0.5 * math.sin(2 * math.pi * u)
    if shape < 1.5:
        return sm(0.0, 0.55, u) if u < 0.55 else (1.0 - ((u - 0.55) / 0.15) ** 2 if u < 0.70 else 0.0)
    return sm(0.08, 0.38, u) - sm(0.58, 0.88, u)


def pose_work(g, rig, ph, amt):
    R = WORK_RIGS[rig]
    w = wave(R["Shape"], ph)
    lean = math.radians(R["TorsoRest"] + (R["TorsoBase"] + R["TorsoSwing"] * w - R["TorsoRest"]) * amt)
    rise = math.radians(R["ArmRest"] + (R["ArmBase"] + R["ArmSwing"] * w - R["ArmRest"]) * amt)
    v = np.array(g.v, float) * 100.0
    part = np.zeros(len(v), int)
    for idx, s, uv, col, sm in g.f:
        for k in idx:
            part[k] = int(uv[0][0])
    out = v.copy()
    for i, p in enumerate(v):
        q = p.copy()
        if part[i] == ARMS:
            c, s = math.cos(rise), math.sin(rise)
            dx, dz = q[0] - R["ShoulderX"], q[2] - R["ShoulderZ"]
            q[0], q[2] = R["ShoulderX"] + dx * c - dz * s, R["ShoulderZ"] + dx * s + dz * c
        if part[i] in (TORSO, ARMS):
            c, s = math.cos(lean), math.sin(lean)
            dx, dz = q[0] - R["HipX"], q[2] - R["HipZ"]
            q[0], q[2] = R["HipX"] + dx * c + dz * s, R["HipZ"] - dx * s + dz * c
        if part[i] == SLIDE:
            q[0] += amt * R["Slide"] * (2 * w - 1)
        out[i] = q
    h = LGeo()
    h.v = [tuple(p / 100.0) for p in out]
    h.f = g.f
    return h


def review():
    import bpy
    C.review_world(sun_el=42.0, sun_az=150.0)
    bpy.ops.mesh.primitive_plane_add(size=80, location=(0, 0, 0))
    pl = bpy.context.active_object
    m = bpy.data.materials.new("ground")
    m.use_nodes = True
    m.node_tree.nodes["Principled BSDF"].inputs["Base Color"].default_value = (0.30, 0.24, 0.17, 1)
    pl.data.materials.append(m)
    rows = ["lf_wk_axeman", "lf_wk_sawyer_a", "lf_wk_lifter", "lf_wk_shoveler", "lf_wk_hammerer", "lf_wk_poler"]
    phases = [0.0, 0.2, 0.4, 0.55, 0.62, 0.7]
    # every working figure side on through its stroke, then at rest
    out = os.environ.get("TTD_OUT", ".")
    os.makedirs(out, exist_ok=True)
    x = -13.0
    for fid in rows:
        fn, rig = FIGURES[fid]
        for ph in phases:
            pose_work(fn(), rig, ph, 1.0).to_object(f"{fid}_{ph}").location = (x, 0, 0)
            x += 1.75 if fid != "lf_wk_poler" else 3.3
        pose_work(fn(), rig, 0.0, 0.0).to_object(f"{fid}_rest").location = (x, 0, 0)
        x += 2.6
    # the saw pair, the walkers, the horse and its log behind them
    x = -12.0
    for ph in (0.0, 0.25, 0.75):
        pose_work(FIGURES["lf_wk_sawyer_a"][0](), "lf_wk_saw", ph, 1.0).to_object("lf_pa").location = (x - 1.58, 4.0, 0)
        b = pose_work(FIGURES["lf_wk_sawyer_b"][0](), "lf_wk_saw", ph + 0.5, 1.0).to_object("lf_pb")
        b.location = (x + 1.58, 4.0, 0)
        b.rotation_euler = (0, 0, math.pi)
        pose_work(crosscut(), "lf_wk_saw", ph, 1.0).to_object("lf_ps").location = (x, 4.0, 0)
        x += 6.0
    for k, fid in enumerate(("lf_wk_carrier", "lf_wk_porter", "lf_wk_barrow")):
        L.pose(FIGURES[fid][0](), "lf_human", 0.2 + 0.25 * k, 1.0).to_object(f"{fid}_w").location = (x + k * 3.2, 4.0, 0)
    x += 12.5
    L.pose(horse(), "lf_rider", 0.3, 1.0).to_object("lf_h").location = (x, 4.0, 0)
    draglog().to_object("lf_dl").location = (x - 1.45, 4.0, 0)
    C.game_camera((6.5, 1.0, 0.9), 52.0, tilt=14.0, yaw=0.0, res=(3440, 720))
    C.render_still(os.path.join(out, "works_poses.jpg"), samples=24, label="life-works")
    # from the game camera's angle, close (12 tiles across is 192 m: this is about four times closer)
    C.game_camera((6.5, 2.0, 0.9), 52.0, tilt=38.0, yaw=-30.0, res=(3440, 900))
    C.render_still(os.path.join(out, "works_poses_cam.jpg"), samples=24, label="life-works")


if __name__ == "__main__":
    C.clear_scene()
    if "review" in sys.argv:
        review()
        sys.exit(0)
    rigs = dict(L.RIGS)
    rigs.update(WORK_RIGS)
    for fid, (fn, rig) in FIGURES.items():
        C.export_asset(fn().to_object(fid), fid, {"origin": "the ground under the feet; front to +X", "rig": rig,
                                                  "material": f"{rig}: vertex colour; part in UV0.x (art/blender/tiles/life_works.py)"})
    os.makedirs(C.EXPORT, exist_ok=True)
    with open(os.path.join(C.EXPORT, "lf_rigs.json"), "w", encoding="utf-8") as f:
        json.dump(rigs, f, indent=1)
    print("LIFE_WORKS_EXPORT_OK", len(FIGURES))
