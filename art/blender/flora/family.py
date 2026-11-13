"""The family shot: a piece of real countryside on the review ground, from the far and near game cameras, in leaf and bare.

    tools/buildpc/bl.sh flora art/blender/flora/family.py [--tag=v1] [--only=far] [--nobare=1]

An old oak with two more behind, a hawthorn hedge with a field gate and a hedgerow thorn, a weeping willow, four Lombardy
poplars in a row, a stand of spruce with a Scots pine at its edge, a lime and a beech behind, a birch, two apple trees in
blossom, bushes, and long grass and flowers at the hedge foot. u runs across the frame, v away from the camera.
"""
import math
import os
import sys
import time

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import bpy  # noqa: E402
import numpy as np  # noqa: E402

import fl  # noqa: E402
import lib  # noqa: E402
import scene  # noqa: E402
import small  # noqa: E402
import species  # noqa: E402
from ttd import wb  # noqa: E402

ARGS = dict(a[2:].split("=", 1) if "=" in a else (a[2:], "1") for a in (sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else []))
R2 = math.sqrt(0.5)


def xy(u, v):
    return ((u + v) * R2, (-u + v) * R2)


TREES = [  # id, species, seed, [(u, v, yaw, scale)]
    ("tree_oak_a", "oak", 1, [(-4, -4, 0.0, 1.0)]),
    ("tree_oak_b", "oak", 2, [(-11, 22, 1.0, 1.0)]),
    ("tree_oak_c", "oak", 3, [(15, 20, 2.0, 1.0)]),
    ("tree_willow_a", "willow", 1, [(29, -6, 0.5, 1.0)]),
    ("tree_poplar_a", "poplar", 1, [(45, -14, 0.0, 1.0), (45.5, 0, 2.0, 0.96)]),
    ("tree_poplar_b", "poplar", 2, [(44.6, -7, 1.0, 1.03), (45.2, 7, 3.0, 0.92)]),
    ("tree_spruce_a", "spruce", 1, [(-44, 6, 0.0, 1.0), (-36, 3, 2.0, 0.88)]),
    ("tree_spruce_b", "spruce", 2, [(-38.5, 11, 1.0, 1.0), (-42, 20, 3.0, 1.05)]),
    ("tree_spruce_c", "spruce", 3, [(-46, 14, 2.0, 0.95), (-33.5, 15, 4.0, 0.85)]),
    ("tree_pine_a", "pine", 1, [(-28, 5, 0.0, 1.0)]),
    ("tree_lime_a", "lime", 1, [(-22, 23, 0.0, 0.92)]),
    ("tree_beech_a", "beech", 1, [(34, 13, 0.0, 0.9)]),
    ("tree_birch_a", "birch", 1, [(13, -9, 0.0, 1.0)]),
    ("tree_apple_a", "apple", 1, [(-31, -30, 0.0, 1.0)]),
    ("tree_apple_b", "apple", 2, [(-21, -35, 2.0, 1.0)]),
]
HEDGE_V = -20.0
HEDGES = [("hedge_8m_a", -44), ("hedge_8m_b", -36), ("hedge_8m_a", -28), ("hedge_8m_a", -20), ("hedge_8m_b", -12), ("hedge_8m_a", -4), ("hedge_gap_8m", 4),
          ("hedge_8m_a", 12), ("hedge_8m_a", 20), ("hedge_8m_b", 28), ("hedge_8m_a", 36), ("hedge_8m_a", 44)]
BUSHES = [("bush_a", -41, -24.5), ("bush_c", 19, -29), ("bush_b", -7, -33), ("bush_b", 36, -17), ("bush_a", 2, 9)]


def main():
    tag = ARGS.get("tag", "v1")
    lib.reset()
    t0 = time.time()
    foliage, blossom, flowers, everything, evergreen = [], [], [], [], []
    bare = []
    for tid, name, seed, spots in TREES:
        if "skip" in ARGS and name in ARGS["skip"].split(","):
            continue
        t = species.build(name, seed, tid)
        for k, (u, v, yaw, sc) in enumerate(spots):
            x, y = xy(u, v)
            for key in ("wood", "foliage", "blossom"):
                ob = t.get(key)
                if ob is None:
                    continue
                inst = fl.place(ob, x, y, yaw, sc)
                everything.append(inst)
                if key == "foliage" and not t["evergreen"]:
                    foliage.append(inst)
                if key == "blossom":
                    blossom.append(inst)
            bare.append((x, y, {"oak": 6.0, "beech": 6.5, "lime": 5.0, "spruce": 3.6, "pine": 3.0, "willow": 4.5}.get(name, 2.2) * sc))
        for key in ("wood", "foliage", "blossom"):
            if t.get(key):
                t[key].hide_render = True
        print(f"{tid}: {time.time() - t0:.0f} s")
    built = {}
    reg = dict((a[0], a) for a in small.ASSETS)
    for aid, u in HEDGES:
        if aid not in built:
            built[aid] = reg[aid][1](reg[aid][2], aid)
            for key in ("wood", "foliage", "blossom"):
                if built[aid].get(key):
                    built[aid][key].hide_render = True
        x, y = xy(u, HEDGE_V)
        flip = math.pi if (int(u) // 8) % 2 and aid != "hedge_gap_8m" else 0.0
        for key in ("wood", "foliage"):
            inst = fl.place(built[aid][key], x, y, math.radians(225.0) + flip)
            everything.append(inst)
            if key == "foliage":
                foliage.append(inst)
    for aid, u, v in BUSHES:
        if aid not in built:
            built[aid] = reg[aid][1](reg[aid][2], aid)
            for key in ("wood", "foliage", "blossom"):
                if built[aid].get(key):
                    built[aid][key].hide_render = True
        x, y = xy(u, v)
        for key in ("wood", "foliage", "blossom"):
            if built[aid].get(key):
                inst = fl.place(built[aid][key], x, y, u * 0.7)
                everything.append(inst)
                (blossom if key == "blossom" else foliage if key == "foliage" else []).append(inst)
    # ground cover: thick at the hedge foot, scattered in the meadow in front of it, thin elsewhere
    rng = np.random.default_rng(11)
    cover = {}
    for aid in ("grass_tuft_a", "grass_tuft_b", "flowers_patch_a", "flowers_patch_b"):
        if fl.have(small.NEEDS[aid]):
            cover[aid] = reg[aid][1](reg[aid][2], aid)["mesh"]
            cover[aid].hide_render = True
    if cover:
        def put(aid, u, v, sc=1.0):
            if aid not in cover:
                return
            x, y = xy(u, v)
            inst = fl.place(cover[aid], x, y, rng.uniform(0, 6.28), sc * rng.uniform(0.8, 1.25))
            everything.append(inst)
            if aid.startswith("flowers"):
                flowers.append(inst)
        for u in np.arange(-48, 48, 0.55):
            if 1.6 < u < 6.4:
                continue                                      # the gateway is trodden bare
            for side in (-1, 1):
                if rng.random() < 0.8:
                    aid = rng.choice(["grass_tuft_b", "grass_tuft_b", "flowers_patch_a", "flowers_patch_b", "grass_tuft_a"], p=[0.38, 0.2, 0.2, 0.12, 0.1])
                    put(aid, u + rng.normal(0, 0.3), HEDGE_V + side * rng.uniform(0.75, 1.9))
        for _ in range(900):                                  # the meadow in front: drifts, not an even sprinkle
            u, v = rng.uniform(-49, 49), rng.uniform(-46, -22)
            if math.sin(u * 0.21 + 1.0) * math.cos(v * 0.33 + u * 0.08) + rng.normal(0, 0.35) < 0.15:
                continue
            put(rng.choice(["grass_tuft_a", "grass_tuft_b", "flowers_patch_a"], p=[0.5, 0.3, 0.2]), u, v)
        for (bx, by, br) in bare:                             # rank grass round the feet of the trees
            for _ in range(int(br * 2.5)):
                a_, r_ = rng.uniform(0, 6.28), br * rng.uniform(0.35, 1.2)
                inst = fl.place(cover.get("grass_tuft_b", cover.get("grass_tuft_a")), bx + math.cos(a_) * r_, by + math.sin(a_) * r_, rng.uniform(0, 6.28), rng.uniform(0.7, 1.1))
                everything.append(inst)
    # the gateway and the path through it
    gx, gy = xy(4, HEDGE_V)
    bare.append((gx, gy, 2.6))
    for v in np.arange(-44, 0, 1.6):
        px, py = xy(4 + 1.5 * math.sin(v * 0.15), v)
        bare.append((px, py, 0.9))
    scene.ground(size=300.0, step=0.75, bare=bare)
    from lib import rig
    fig = rig.human_proxy(1.7)
    fx, fy = xy(6.4, HEDGE_V - 1.6)
    fig.location = (fx, fy, 0.0)
    m = bpy.data.materials.new("_fig")
    m.use_nodes = True
    m.node_tree.nodes["Principled BSDF"].inputs["Base Color"].default_value = (0.16, 0.13, 0.11, 1)
    fig.data.materials.clear()
    fig.data.materials.append(m)
    print(f"scene built in {time.time() - t0:.0f} s")

    anchor = [everything[0]]
    far = (300.0, 110.0, 2.8, 40.0)
    tx, ty = xy(0, -2)
    nx_, ny_ = xy(1.0, HEDGE_V + 3.0)
    mx_, my_ = xy(-2.0, -10.0)
    only = ARGS.get("only", "far,near,mid").split(",")

    def shots(suffix):
        if "far" in only:
            wb.gamecam(anchor, wb.out(f"family_{tag}{suffix}_far.jpg"), shot=far, ground=False, look="None", samples=160, figure=False, target=(tx, ty, 4.0))
        if "near" in only:
            wb.gamecam(anchor, wb.out(f"family_{tag}{suffix}_near.jpg"), shot="near", ground=False, look="None", samples=128, figure=False, target=(nx_, ny_, 1.6))
        if "mid" in only:
            wb.gamecam(anchor, wb.out(f"family_{tag}{suffix}_mid.jpg"), shot=(110.0, 135.0, 2.0, 38.0), ground=False, look="None", samples=128, figure=False,
                       target=(mx_, my_, 4.5))
    shots("")
    if "nobare" not in ARGS:
        for o in foliage + blossom + flowers:
            o.hide_render = True
        shots("_bare")
    print(f"family done in {time.time() - t0:.0f} s")


main()
