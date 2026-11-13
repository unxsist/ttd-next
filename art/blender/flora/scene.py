"""The review ground and the review renders of the flora area: real grass textures on uneven ground, so a tree is judged
the way the game will show it (the shared review camera's plain green plane makes anything look like a toy)."""
import json
import math
import os

import bpy
import numpy as np

import fl
from ttd import wb

LIB = os.path.join(os.environ.get("TTD_TEXTURES", r"C:\ttd\textures"), "world")


def _index():
    return {e["name"]: e for e in json.load(open(os.path.join(LIB, "index.json")))["textures"]}


def ground(size=240.0, step=0.8, seed=3, bare=(), meadow=None, bed=None, height=None):
    """A piece of rough pasture: grass_rough and pasture mixed in drifts, worn turf and bare earth in patches and under the
    trees (bare = [(x, y, radius)]), gently uneven. Vertex colour R = how bare the ground is there."""
    idx = _index()
    n = int(size / step) + 1
    ax = np.linspace(-size / 2, size / 2, n)
    X, Y = np.meshgrid(ax, ax, indexing="ij")
    rng = np.random.default_rng(seed)
    Z = np.zeros_like(X)
    for _ in range(14):
        k = rng.uniform(0.03, 0.5, 2) * rng.choice([-1, 1], 2)
        Z += np.sin(X * k[0] + Y * k[1] + rng.uniform(0, 6.28)) * 0.035 / (0.25 + abs(k).mean() * 2.5)
    Z -= Z.mean()
    Z = np.clip(Z, -0.11, 0.11)
    b = np.zeros_like(X)
    for (bx, by, br) in bare:
        d = np.hypot(X - bx, Y - by) / br
        b = np.maximum(b, np.clip(1.15 - d, 0.0, 1.0) ** 1.5)
    V = np.stack([X.ravel(), Y.ravel(), Z.ravel()], 1)
    i, j = np.meshgrid(np.arange(n - 1), np.arange(n - 1), indexing="ij")
    a, bq, c, d = (i * n + j).ravel(), ((i + 1) * n + j).ravel(), ((i + 1) * n + j + 1).ravel(), (i * n + j + 1).ravel()
    T = np.concatenate([np.stack([a, bq, c], 1), np.stack([a, c, d], 1)])
    UV = V[:, :2][T.ravel()]
    mdw = np.zeros_like(X) if meadow is None else np.clip(meadow(X, Y), 0.0, 1.0)     # G = a hay meadow: longer, paler, yellower grass
    bd = np.zeros_like(X) if bed is None else np.clip(bed(X, Y), 0.0, 1.0)            # B = a river bed or shore: pebbles in earth
    if height is not None:                                                            # the lie of the land: banks and a river bed
        Z = Z + height(X, Y)
        V = np.stack([X.ravel(), Y.ravel(), Z.ravel()], 1)
    C = np.stack([b.ravel(), mdw.ravel(), bd.ravel(), np.ones(n * n)], 1)
    m = bpy.data.materials.new("_review_ground")
    m.use_nodes = True
    nt = m.node_tree
    bsdf = nt.nodes["Principled BSDF"]
    uvn = nt.nodes.new("ShaderNodeUVMap")

    def tex(name, kind="albedo", scale=1.0, rot=0.0):
        e = idx[name]
        mp = nt.nodes.new("ShaderNodeMapping")
        mp.inputs["Scale"].default_value = (scale / e["covers_m"][0], scale / e["covers_m"][1], 1.0)
        mp.inputs["Rotation"].default_value = (0.0, 0.0, rot)
        nt.links.new(uvn.outputs["UV"], mp.inputs["Vector"])
        t = nt.nodes.new("ShaderNodeTexImage")
        t.image = bpy.data.images.load(os.path.join(LIB, e["files"][kind]), check_existing=True)
        if kind != "albedo":
            t.image.colorspace_settings.name = "Non-Color"
        nt.links.new(mp.outputs["Vector"], t.inputs["Vector"])
        return t.outputs["Color"]

    def noise(scale, lo, hi, detail=4.0, off=0.0):
        co = nt.nodes.new("ShaderNodeTexCoord")
        mp = nt.nodes.new("ShaderNodeMapping")
        mp.inputs["Location"].default_value = (off, off * 0.7, 0.0)
        nt.links.new(co.outputs["Object"], mp.inputs["Vector"])
        nz = nt.nodes.new("ShaderNodeTexNoise")
        nz.inputs["Scale"].default_value = scale
        nz.inputs["Detail"].default_value = detail
        nt.links.new(mp.outputs["Vector"], nz.inputs["Vector"])
        r = nt.nodes.new("ShaderNodeMapRange")
        r.inputs["From Min"].default_value = lo
        r.inputs["From Max"].default_value = hi
        nt.links.new(nz.outputs["Fac"], r.inputs["Value"])
        return r.outputs["Result"]

    def mix(a_, b_, f, kind="MIX"):
        mx = nt.nodes.new("ShaderNodeMix")
        mx.data_type = "RGBA"
        mx.blend_type = kind
        if isinstance(f, float):
            mx.inputs[0].default_value = f
        else:
            nt.links.new(f, mx.inputs[0])
        for sock, s in ((6, a_), (7, b_)):
            if isinstance(s, tuple):
                mx.inputs[sock].default_value = s
            else:
                nt.links.new(s, mx.inputs[sock])
        return mx.outputs[2]

    # the shared grass textures were retaken as photographs during the night: pasture is the base, rough grass comes in drifts
    col = mix(tex("pasture", scale=1.0, rot=0.6), tex("grass_rough"), noise(0.045, 0.50, 0.72, off=3.0))
    col = mix(col, tex("grass_flock_b", rot=1.1), noise(0.11, 0.55, 0.75, off=11.0))
    col = mix(col, tex("grass_worn", rot=0.3), noise(0.07, 0.60, 0.72, off=23.0))
    vc = nt.nodes.new("ShaderNodeVertexColor")
    vc.layer_name = "Color"
    worn = mix(tex("grass_worn", rot=0.3), tex("earth_path", rot=0.9), noise(0.9, 0.35, 0.7, off=5.0))
    sepc = nt.nodes.new("ShaderNodeSeparateColor")
    nt.links.new(vc.outputs["Color"], sepc.inputs["Color"])
    hay = mix(tex("meadow_flowers", rot=0.4), tex("grass_rough", rot=1.3), noise(0.5, 0.35, 0.65, off=91.0))
    col = mix(col, mix(hay, (1.32, 1.24, 0.72, 1.0), 1.0, "MULTIPLY"), sepc.outputs["Green"])
    col = mix(col, worn, sepc.outputs["Red"])
    if bed is not None:
        col = mix(col, mix(tex("river_bank", rot=0.5), (0.80, 0.78, 0.70, 1.0), 1.0, "MULTIPLY"), sepc.outputs["Blue"])
    col = mix(col, (0.72, 0.72, 0.72, 1.0), noise(0.018, 0.3, 0.75, detail=2.0, off=41.0), "MULTIPLY")      # cloud-like drifts of tone
    col = mix(col, (0.80, 0.86, 0.70, 1.0), noise(0.33, 0.48, 0.74, detail=8.0, off=57.0), "MULTIPLY")      # rank, darker tussocky patches
    col = mix(col, (1.18, 1.14, 0.82, 1.0), noise(0.21, 0.60, 0.72, detail=5.0, off=71.0), "MULTIPLY")      # paler, drier, grazed places
    col = mix(col, (0.80, 0.84, 0.74, 1.0), noise(3.1, 0.45, 0.75, detail=2.0, off=83.0), "MULTIPLY")       # tufts
    hsv = nt.nodes.new("ShaderNodeHueSaturation")
    hsv.inputs["Hue"].default_value = 0.5
    hsv.inputs["Saturation"].default_value = 1.0
    hsv.inputs["Value"].default_value = 0.95
    nt.links.new(col, hsv.inputs["Color"])
    nt.links.new(hsv.outputs["Color"], bsdf.inputs["Base Color"])
    bsdf.inputs["Roughness"].default_value = 0.92
    nm = nt.nodes.new("ShaderNodeNormalMap")
    nm.inputs["Strength"].default_value = 1.3
    nt.links.new(tex("grass_rough", "normal"), nm.inputs["Color"])
    nt.links.new(nm.outputs["Normal"], bsdf.inputs["Normal"])
    g = fl.tri_mesh("_review_ground", V, T, UV, C, None, mat=m)
    return g


def aim(objects, shot):
    """Where a review shot looks: the far shot at the whole thing, the closer ones at the heart of the crown."""
    from lib import shapes
    lo, hi = shapes.bounds(objects)
    fol = [o for o in objects if o.name.endswith(("_foliage", "_blossom"))]
    if shot in ("near", "macro") and fol and hi.z > 4.5:
        flo, fhi = shapes.bounds(fol)
        return ((flo.x + fhi.x) / 2, (flo.y + fhi.y) / 2, flo.z + (fhi.z - flo.z) * 0.42)
    return None


def shoot(objects, name, shots=("far", "near"), samples=96, figure=True, target=None, az=225.0, tiny=False, res=(1920, 1080)):
    """Game-camera renders on the scene's own ground, neutral colour look."""
    out = []
    for s in shots:
        p = wb.out(f"{name}_{s}.jpg")
        wb.gamecam(objects, p, shot=s, ground=False, look="None", samples=samples, figure=figure, target=target, az=az, res=res)
        out.append(p)
    if tiny:
        wb.gamecam(objects, wb.out(f"{name}_tiny.jpg"), shot="far", ground=False, look="None", samples=64, figure=False, target=target, az=az, res=(480, 270))
    return out
