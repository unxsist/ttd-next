"""Where the stones live: shallow moving water below a weir, and the grassy bank beside it. Review renders from the game
camera and close, of every rock asset in the water and on land.

    tools/buildpc/bl.sh flora art/blender/flora/stones_scene.py [--tag=v1] [--only=river_far,bank_near] [--ids=rock_a,rock_b]

u runs across the frame, v away from the camera. The river is the band v = 2 to 16 m and flows toward +u; the weir is
just out of frame upstream (-u), so foam drifts down from the left. In the water a stone stands with its origin at the
water surface, as the engine stands it, and gets the wet band the engine will give it (the review material darkens and
glosses it below local z = +0.10 m). On the bank a stone stands with its origin on the ground, in its grass collar.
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
import stones  # noqa: E402
from lib import sdf  # noqa: E402
from ttd import wb  # noqa: E402

ARGS = dict(a[2:].split("=", 1) if "=" in a else (a[2:], "1") for a in (sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else []))
R2 = math.sqrt(0.5)
V0, V1 = 2.0, 16.0                                             # the water's edges
BANK = 0.55                                                    # the bank stands this far above the water


def xy(u, v):
    return ((u + v) * R2, (-u + v) * R2)


def uv_of(X, Y):
    return (X - Y) * R2, (X + Y) * R2


def _sm(a, b, x):
    t = np.clip((x - a) / (b - a), 0.0, 1.0)
    return t * t * (3.0 - 2.0 * t)


def edge(X, Y):
    """Metres into the water (positive) or back from its edge (negative), the edge wandering a little."""
    u, v = uv_of(X, Y)
    w = 0.7 * np.sin(u * 0.21) + 0.35 * np.sin(u * 0.53 + 1.3)
    return np.minimum(v - V0 - w, V1 + 0.6 * np.sin(u * 0.17 + 2.0) - v)


def height(X, Y):
    e = edge(X, Y)
    u, v = uv_of(X, Y)
    bed = -0.10 - 0.62 * _sm(0.0, 4.5, e) + 0.06 * np.sin(u * 0.9 + v * 0.6) * _sm(0.5, 3.0, e)
    bank = BANK * _sm(0.0, 3.2, -e) + 0.06 * _sm(0.0, 1.2, -e)
    return np.where(e > 0.0, bed, bank)


def bed(X, Y):
    return _sm(-0.45, 0.25, edge(X, Y))


def water():
    """The river: murky green-brown, clearer in the shallows, rippled along the flow, with foam drifting from the weir."""
    us, vs = np.arange(-70.0, 70.01, 0.5), np.arange(V0 - 2.0, V1 + 2.01, 0.5)
    U, Vv = np.meshgrid(us, vs, indexing="ij")
    X, Y = xy(U, Vv)
    depth = np.clip(-height(X, Y), 0.0, 2.0)
    n0, n1 = U.shape
    Vt = np.stack([X.ravel(), Y.ravel(), np.zeros(X.size)], 1)
    i, j = np.meshgrid(np.arange(n0 - 1), np.arange(n1 - 1), indexing="ij")
    a, b, c, d = (i * n1 + j).ravel(), ((i + 1) * n1 + j).ravel(), ((i + 1) * n1 + j + 1).ravel(), (i * n1 + j + 1).ravel()
    T = np.concatenate([np.stack([a, b, c], 1), np.stack([a, c, d], 1)])
    UVc = np.stack([U.ravel(), Vv.ravel()], 1)[T.ravel()]               # u along the flow, v across: metres
    foam = np.clip(1.0 - (U + 16.0) / 26.0, 0.0, 1.0) ** 1.5 * _sm(0.05, 0.3, depth)
    C = np.stack([_sm(0.0, 0.55, depth).ravel(), foam.ravel(), np.zeros(X.size), np.ones(X.size)], 1)
    m = bpy.data.materials.new("_review_water")
    m.use_nodes = True
    nt = m.node_tree
    bsdf = nt.nodes["Principled BSDF"]
    uvn = nt.nodes.new("ShaderNodeUVMap")
    vc = nt.nodes.new("ShaderNodeVertexColor")
    vc.layer_name = "Color"
    sep = nt.nodes.new("ShaderNodeSeparateColor")
    nt.links.new(vc.outputs["Color"], sep.inputs["Color"])

    def noise(sx, sy, detail=3.0, off=0.0):
        mp = nt.nodes.new("ShaderNodeMapping")
        mp.inputs["Scale"].default_value = (sx, sy, 1.0)
        mp.inputs["Location"].default_value = (off, off * 0.37, 0.0)
        nt.links.new(uvn.outputs["UV"], mp.inputs["Vector"])
        nz = nt.nodes.new("ShaderNodeTexNoise")
        nz.inputs["Scale"].default_value = 1.0
        nz.inputs["Detail"].default_value = detail
        nt.links.new(mp.outputs["Vector"], nz.inputs["Vector"])
        return nz.outputs["Fac"]

    def maths(op, x, y):
        n = nt.nodes.new("ShaderNodeMath")
        n.operation = op
        for k, val in ((0, x), (1, y)):
            if isinstance(val, (int, float)):
                n.inputs[k].default_value = float(val)
            else:
                nt.links.new(val, n.inputs[k])
        return n.outputs[0]
    bsdf.inputs["Base Color"].default_value = (0.030, 0.040, 0.020, 1.0)
    bsdf.inputs["Roughness"].default_value = 0.05
    # clear over the shallows, opaque where it is deep
    nt.links.new(maths("ADD", 0.42, maths("MULTIPLY", sep.outputs["Red"], 0.54)), bsdf.inputs["Alpha"])
    rip = maths("ADD", maths("MULTIPLY", noise(0.35, 1.7, 3.0), 1.0), maths("MULTIPLY", noise(1.6, 6.0, 2.0, 9.0), 0.45))
    bump = nt.nodes.new("ShaderNodeBump")
    bump.inputs["Strength"].default_value = 0.5
    bump.inputs["Distance"].default_value = 0.05
    nt.links.new(rip, bump.inputs["Height"])
    nt.links.new(bump.outputs["Normal"], bsdf.inputs["Normal"])
    # foam: streaks drawn out along the flow, thick near the weir, breaking up downstream
    streak = maths("ADD", noise(0.10, 1.1, 4.0, 3.0), maths("MULTIPLY", noise(0.5, 3.5, 2.0, 5.0), 0.35))
    fm = nt.nodes.new("ShaderNodeMapRange")                   # the streak noise averages 0.68: foam only where it peaks
    fm.inputs["From Min"].default_value = 0.95
    fm.inputs["From Max"].default_value = 1.0
    nt.links.new(maths("ADD", streak, maths("MULTIPLY", sep.outputs["Green"], 0.25)), fm.inputs["Value"])
    white = nt.nodes.new("ShaderNodeBsdfDiffuse")
    white.inputs["Color"].default_value = (0.78, 0.80, 0.76, 1.0)
    mixs = nt.nodes.new("ShaderNodeMixShader")
    nt.links.new(maths("MULTIPLY", fm.outputs["Result"], maths("MINIMUM", maths("MULTIPLY", sep.outputs["Green"], 4.0), 1.0)), mixs.inputs[0])
    nt.links.new(bsdf.outputs[0], mixs.inputs[1])
    nt.links.new(white.outputs[0], mixs.inputs[2])
    out = [n for n in nt.nodes if n.type == "OUTPUT_MATERIAL"][0]
    nt.links.new(mixs.outputs[0], out.inputs["Surface"])
    return fl.tri_mesh("_review_water", Vt, T, UVc, C, None, mat=m)


def wettable(ob):
    """The review stand-in for the engine's wet band: an instance whose custom property `wet` is 1 goes dark and glossy
    below local z = +0.10 m (it stands in water with its origin at the surface)."""
    for m in ob.data.materials:
        nt = m.node_tree
        bsdf = nt.nodes["Principled BSDF"]
        at = nt.nodes.new("ShaderNodeAttribute")
        at.attribute_type = "OBJECT"
        at.attribute_name = "wet"
        co = nt.nodes.new("ShaderNodeTexCoord")
        sp = nt.nodes.new("ShaderNodeSeparateXYZ")
        nt.links.new(co.outputs["Object"], sp.inputs[0])
        nz = nt.nodes.new("ShaderNodeTexNoise")
        nz.inputs["Scale"].default_value = 9.0
        nt.links.new(co.outputs["Object"], nz.inputs["Vector"])
        zz = nt.nodes.new("ShaderNodeMath")
        zz.operation = "MULTIPLY_ADD"                           # the line wanders a few centimetres
        nt.links.new(nz.outputs["Fac"], zz.inputs[0])
        zz.inputs[1].default_value = -0.07
        nt.links.new(sp.outputs["Z"], zz.inputs[2])
        band = nt.nodes.new("ShaderNodeMapRange")
        band.inputs["From Min"].default_value = 0.085
        band.inputs["From Max"].default_value = 0.035
        nt.links.new(zz.outputs[0], band.inputs["Value"])
        f = nt.nodes.new("ShaderNodeMath")
        f.operation = "MULTIPLY"
        nt.links.new(band.outputs["Result"], f.inputs[0])
        nt.links.new(at.outputs["Fac"], f.inputs[1])
        for sock, wetv in (("Base Color", None), ("Roughness", 0.30)):
            link = bsdf.inputs[sock].links[0]
            src = link.from_socket
            mx = nt.nodes.new("ShaderNodeMix")
            if wetv is None:
                mx.data_type = "RGBA"
                dk = nt.nodes.new("ShaderNodeMix")
                dk.data_type = "RGBA"
                dk.blend_type = "MULTIPLY"
                dk.inputs[0].default_value = 1.0
                nt.links.new(src, dk.inputs[6])
                dk.inputs[7].default_value = (0.42, 0.44, 0.38, 1.0)
                nt.links.new(f.outputs[0], mx.inputs[0])
                nt.links.new(src, mx.inputs[6])
                nt.links.new(dk.outputs[2], mx.inputs[7])
                nt.links.new(mx.outputs[2], bsdf.inputs[sock])
            else:
                nt.links.new(f.outputs[0], mx.inputs[0])
                nt.links.new(src, mx.inputs[2])
                mx.inputs[3].default_value = wetv
                nt.links.new(mx.outputs[0], bsdf.inputs[sock])


# id, u, v, yaw: in the water (v between 2 and 16) and on the bank (v below 0)
IN_WATER = [("rock_c", -6.5, 9.0, 0.4), ("rock_b", -1.6, 6.8, 2.1), ("rock_a", 1.3, 5.6, 0.9), ("rock_a2", 2.9, 7.2, 3.3), ("rock_b2", 7.2, 10.4, 1.2),
            ("rock_c3", 13.5, 7.6, 5.2), ("rock_a3", -10.2, 5.0, 4.0), ("rock_c2", -15.5, 11.2, 2.8), ("rock_b3", 3.6, 13.0, 0.2), ("rock_a", 5.2, 4.2, 5.5),
            ("rock_b", 9.0, 2.5, 3.9), ("rock_a2", -4.0, 3.2, 1.7)]
ON_BANK = [("rock_c", -7.5, -6.0, 1.1), ("rock_b", -0.5, -4.2, 0.5), ("rock_a", 2.9, -5.4, 2.2), ("rock_a2", 4.3, -3.0, 4.4), ("rock_c3", 11.5, -6.2, 0.3),
           ("rock_b2", -14.0, -3.4, 3.0), ("rock_a3", 7.4, -8.6, 1.0), ("rock_b3", 6.6, -1.6, 5.0), ("rock_c2", -19.0, -8.0, 4.1)]
VIEWS = {  # name: (shot, target (u, v, z), samples)
    "river_far": ("far", (0.0, 6.0, 0.0), 128),
    "river_mid": ((70.0, 135.0, 2.0, 38.0), (-1.0, 7.5, 0.2), 128),
    "river_near": ("near", (0.6, 6.4, 0.2), 128),
    "river_macro": ("macro", (-0.6, 6.6, 0.3), 128),
    "bank_near": ("near", (1.2, -4.4, 0.8), 128),
    "bank_macro": ("macro", (-0.2, -4.3, 0.9), 128),
    "big_near": ("near", (-6.8, 6.0, 0.3), 128),
    "a2_macro": ("macro", (2.9, 7.2, 0.15), 128),              # rock_a2 in the water: its cobbles lie against it, not in it
    "fresh_macro": ("macro", (6.6, -1.6, 0.7), 128),           # rock_b3 on the bank: the broken face and the piece at its foot
    "outcrop_near": ("near", (11.5, -6.2, 0.6), 128),          # rock_c3 on the bank: the bedding
    "outcrop_macro": ("macro", (11.5, -6.2, 0.5), 128),
    "collar_close": ((6.0, 85.0, 4.0, 28.0), (-0.3, -4.9, 0.45), 128),   # the seed heads in rock_b's collar from 6 m
    "reeds_near": ("near", (-3.2, 2.6, 1.0), 128),
    "reeds_macro": ("macro", (-3.2, 2.6, 1.2), 128),
}
REEDS_FIXED = [(-3.2, 2.6), (-2.2, 2.9), (-4.1, 2.3)]          # a stand of reeds at the near edge, for the two reed views


def main():
    tag = ARGS.get("tag", "v1")
    only = [x for x in ARGS.get("only", "").split(",") if x]
    ids = [x for x in ARGS.get("ids", "").split(",") if x]
    lib.reset()
    t0 = time.time()
    rocks, collars = {}, {}
    for aid in stones.IDS:
        if ids and aid not in ids:
            continue
        r = stones.build(aid)
        c = stones.build_collar(r)
        wettable(r["mesh"])
        rocks[aid], collars[aid] = r["mesh"], c["mesh"]
        r["mesh"].hide_render = c["mesh"].hide_render = True
    print(f"stones built in {time.time() - t0:.0f} s")
    anchor = []
    for aid, u, v, yaw in IN_WATER:
        if aid not in rocks:
            continue
        x, y = xy(u, v)
        inst = fl.place(rocks[aid], x, y, yaw, 1.0, 0.0)        # origin at the water surface
        inst["wet"] = 1.0
        anchor.append(inst)
    for aid, u, v, yaw in ON_BANK:
        if aid not in rocks:
            continue
        x, y = xy(u, v)
        z = float(height(np.array([x]), np.array([y]))[0])
        inst = fl.place(rocks[aid], x, y, yaw, 1.0, z)
        inst["wet"] = 0.0
        fl.place(collars[aid], x, y, yaw, 1.0, z)
    # the bank is rough grass with flowers; reeds stand at the water's edge
    rng = np.random.default_rng(5)
    reg = dict((a[0], a) for a in small.ASSETS)
    cover = {}
    for aid in ("grass_tuft_a", "grass_tuft_b", "flowers_patch_a", "reeds_clump_a"):
        cover[aid] = reg[aid][1](reg[aid][2], aid)["mesh"]
        cover[aid].hide_render = True
    nz = sdf.Noise(4)
    for _ in range(1500):
        u, v = rng.uniform(-40, 40), rng.uniform(-22, 1.2)
        x, y = xy(u, v)
        if float(nz.perlin(np.array([[x * 0.18, y * 0.18, 0.5]], np.float32))[0]) + rng.normal(0, 0.25) < 0.05:
            continue
        aid = rng.choice(["grass_tuft_a", "grass_tuft_b", "flowers_patch_a"], p=[0.5, 0.36, 0.14])
        fl.place(cover[aid], x, y, rng.uniform(0, 6.28), rng.uniform(0.8, 1.2), float(height(np.array([x]), np.array([y]))[0]))
    for u in rng.uniform(-40, 40, 26):
        for v0 in (V0 + rng.uniform(-0.2, 0.9), V1 + rng.uniform(-0.6, 0.6)):
            if rng.random() < 0.5 or abs(u) < 3.0 and v0 < 8:
                continue
            x, y = xy(u, v0)
            fl.place(cover["reeds_clump_a"], x, y, rng.uniform(0, 6.28), rng.uniform(0.75, 1.1), min(0.0, float(height(np.array([x]), np.array([y]))[0])) + 0.0)
    for u, v0 in REEDS_FIXED:
        x, y = xy(u, v0)
        fl.place(cover["reeds_clump_a"], x, y, u * 1.3, 1.0, min(0.0, float(height(np.array([x]), np.array([y]))[0])))
    scene.ground(size=150.0, step=0.4, bed=bed, height=height)
    water()
    print(f"scene built in {time.time() - t0:.0f} s")
    for name, (shot, (u, v, z), smp) in VIEWS.items():
        if only and name not in only:
            continue
        x, y = xy(u, v)
        wb.gamecam(anchor[:1], wb.out("rocks", f"scene_{tag}_{name}.jpg"), shot=shot, ground=False, look="None", samples=smp, figure=False, target=(x, y, z))
    print(f"stones scene done in {time.time() - t0:.0f} s")


main()
