"""A ground patch from the game camera with the two scales of a ground texture laid together, the way the engine is meant to.

    tools/buildpc/bl.sh world art/tools/world_ground.py NAME [--shots=macro,near,far] [--near=20] [--far=80]
    tools/buildpc/bl.sh world art/tools/world_ground.py NAME --break [--shots=mid,far]

NAME is a ground texture of the library that has a close-up tile (index.json: "detail"). The patch is 160 x 160 m, split along the
view: the LEFT half shows the large tile alone, the RIGHT half the large tile with the close-up tile laid over it near the camera.
Nothing hides the repetition (no macro variation, no stochastic tiling): what you see is what the two tiles do on their own.

The material is the recipe of art/2d/world/README.md, "Two scales":
    w        = 1 nearer than --near metres from the camera, falling to 0 at --far metres
    albedo   = large * lerp(1, detail / mean_colour(detail), w)        (in linear light)
    normal   = normalize(large.xy + detail.xy * w, large.z)
    rough    = lerp(large, detail, w)

With --break both halves have the two scales, and the RIGHT half also breaks the repeat of the large tile the way the README asks
the engine to ("Hiding the repeat"): the large tile is sampled a second time, turned 32 degrees and 2.6 times larger, and the two
samples are mixed by a soft noise mask about 12 m across (the mask is the engine's job; here it is a Blender noise node):
    large'   = lerp(large(uv), large(turn(uv, 32 deg) / 2.6), mask)
The files are then called ground_NAME_SHOT_break.jpg.

Writes art/out/world/ground_NAME_SHOT.jpg for every shot (Cycles on the build PC's GPU through wb.gamecam). Diagnostics, not game assets.
"""
import json
import os
import sys

import bpy
import bmesh

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(os.path.dirname(HERE))
sys.path.insert(0, HERE)
sys.path.insert(0, os.path.join(ROOT, "art", "blender"))

from ttd import wb  # noqa: E402

LIB = os.path.join(os.environ.get("TTD_TEXTURES", r"C:\ttd\textures"), "world")
HALF = 80.0


def lin(c):
    return c / 12.92 if c <= 0.04045 else ((c + 0.055) / 1.055) ** 2.4


def hex_lin(s):
    s = s.lstrip("#")
    return tuple(lin(int(s[i:i + 2], 16) / 255.0) for i in (0, 2, 4))


def material(name, large, detail, near, far, broken=False):
    """detail None: the large tile alone. broken: the large tile is sampled twice (the second turned and larger) and mixed by a noise mask."""
    m = bpy.data.materials.new(name)
    m.use_nodes = True
    nt = m.node_tree
    N, L = nt.nodes, nt.links
    bsdf = N["Principled BSDF"]
    pos = N.new("ShaderNodeNewGeometry")

    def vmath(op, a=None, b=None, scale=None):
        n = N.new("ShaderNodeVectorMath")
        n.operation = op
        for i, v in ((0, a), (1, b)):
            if v is None:
                continue
            if isinstance(v, (tuple, list)):
                n.inputs[i].default_value = v
            else:
                L.new(v, n.inputs[i])
        if scale is not None:
            if isinstance(scale, float):
                n.inputs["Scale"].default_value = scale
            else:
                L.new(scale, n.inputs["Scale"])
        return n.outputs["Vector"]

    def image(e, kind, data, turned=False):
        if turned:
            mp = N.new("ShaderNodeMapping")
            mp.inputs["Rotation"].default_value = (0.0, 0.0, 0.5585)
            mp.inputs["Location"].default_value = (0.37, 0.61, 0.0)
            mp.inputs["Scale"].default_value = (1.0 / (2.6 * e["covers_m"][0]), 1.0 / (2.6 * e["covers_m"][1]), 0.0)
            L.new(pos.outputs["Position"], mp.inputs["Vector"])
            uv = mp.outputs["Vector"]
        else:
            uv = vmath("MULTIPLY", pos.outputs["Position"], (1.0 / e["covers_m"][0], 1.0 / e["covers_m"][1], 0.0))
        n = N.new("ShaderNodeTexImage")
        n.image = bpy.data.images.load(os.path.join(LIB, e["files"][kind]), check_existing=True)
        if data:
            n.image.colorspace_settings.name = "Non-Color"
        L.new(uv, n.inputs["Vector"])
        return n.outputs["Color"]

    def green(col):
        s = N.new("ShaderNodeSeparateColor")
        L.new(col, s.inputs["Color"])
        return s.outputs["Green"]

    alb, nrm, rough = image(large, "albedo", False), image(large, "normal", True), green(image(large, "orm", True))
    if broken:
        noise = N.new("ShaderNodeTexNoise")
        noise.inputs["Scale"].default_value = 0.085
        noise.inputs["Detail"].default_value = 2.0
        L.new(pos.outputs["Position"], noise.inputs["Vector"])
        sharp = N.new("ShaderNodeMapRange")
        sharp.clamp = True
        L.new(noise.outputs["Fac"] if "Fac" in noise.outputs else noise.outputs[0], sharp.inputs["Value"])
        sharp.inputs["From Min"].default_value, sharp.inputs["From Max"].default_value = 0.42, 0.58
        mask = sharp.outputs["Result"]

        def lerp(a, b):
            return vmath("ADD", a, vmath("SCALE", vmath("SUBTRACT", b, a), scale=mask))

        alb = lerp(alb, image(large, "albedo", False, True))
        nrm = lerp(nrm, image(large, "normal", True, True))  # the turned sample's normal is not turned back: at this strength (0.2) it does not show
    if detail is not None:
        cam = N.new("ShaderNodeCameraData")
        mr = N.new("ShaderNodeMapRange")
        mr.clamp = True
        L.new(cam.outputs["View Distance"], mr.inputs["Value"])
        mr.inputs["From Min"].default_value, mr.inputs["From Max"].default_value = near, far
        mr.inputs["To Min"].default_value, mr.inputs["To Max"].default_value = 1.0, 0.0
        w = mr.outputs["Result"]
        ratio = vmath("DIVIDE", image(detail, "albedo", False), hex_lin(detail["mean_colour"]))  # the nodes work in linear light
        gain = vmath("ADD", vmath("SCALE", vmath("SUBTRACT", ratio, (1.0, 1.0, 1.0)), scale=w), (1.0, 1.0, 1.0))
        alb = vmath("MULTIPLY", alb, gain)
        nl = vmath("MULTIPLY_ADD", nrm, (2.0, 2.0, 2.0))
        N[-1].inputs[2].default_value = (-1.0, -1.0, -1.0)
        nd = vmath("MULTIPLY_ADD", image(detail, "normal", True), (2.0, 2.0, 0.0))
        N[-1].inputs[2].default_value = (-1.0, -1.0, 0.0)
        both = vmath("ADD", nl, vmath("SCALE", nd, scale=w))
        nrm = vmath("MULTIPLY_ADD", vmath("NORMALIZE", both), (0.5, 0.5, 0.5))
        N[-1].inputs[2].default_value = (0.5, 0.5, 0.5)
        mix = N.new("ShaderNodeMapRange")  # lerp(rough_large, rough_detail, w)
        L.new(w, mix.inputs["Value"])
        L.new(rough, mix.inputs["To Min"])
        L.new(green(image(detail, "orm", True)), mix.inputs["To Max"])
        rough = mix.outputs["Result"]
    L.new(alb, bsdf.inputs["Base Color"])
    L.new(rough, bsdf.inputs["Roughness"])
    nm = N.new("ShaderNodeNormalMap")
    L.new(nrm, nm.inputs["Color"])
    L.new(nm.outputs["Normal"], bsdf.inputs["Normal"])
    return m


def half(name, corners, mat):
    bm = bmesh.new()
    vs = [bm.verts.new((x, y, 0.0)) for x, y in corners]
    bm.faces.new(vs)
    uv = bm.loops.layers.uv.new("UVMap")
    for f in bm.faces:
        for lp in f.loops:
            lp[uv].uv = (lp.vert.co.x / (2 * HALF) + 0.5, lp.vert.co.y / (2 * HALF) + 0.5)  # u along +X, v along +Y: the tangent frame of the tiles
    me = bpy.data.meshes.new(name)
    bm.to_mesh(me)
    bm.free()
    ob = bpy.data.objects.new(name, me)
    bpy.context.scene.collection.objects.link(ob)
    me.materials.append(mat)
    return ob


def main(argv):
    opt = {a[2:].partition("=")[0]: a[2:].partition("=")[2] or "1" for a in argv if a.startswith("--")}
    names = [a for a in argv if not a.startswith("--")]
    with open(os.path.join(LIB, "index.json")) as f:
        index = {e["name"]: e for e in json.load(f)["textures"]}
    near, far = float(opt.get("near", "20")), float(opt.get("far", "80"))
    for name in names:
        e = index[name]
        d = index.get(e.get("detail") or "")
        if d is None:
            print("no close-up tile for", name)
            continue
        for ob in list(bpy.data.objects):
            bpy.data.objects.remove(ob, do_unlink=True)
        # the camera stands south-west and looks north-east: the diagonal x = y runs up the middle of the picture
        brk = "break" in opt
        left = half("left", [(-HALF, -HALF), (HALF, HALF), (-HALF, HALF)], material("m_left", e, d if brk else None, near, far))
        right = half("right", [(-HALF, -HALF), (HALF, -HALF), (HALF, HALF)], material("m_right", e, d, near, far, broken=brk))
        bm = bmesh.new()  # a marker only gamecam's framing and scale figure hang on, hidden just under the ground
        bmesh.ops.create_cube(bm, size=0.4)
        me = bpy.data.meshes.new("marker")
        bm.to_mesh(me)
        bm.free()
        marker = bpy.data.objects.new("marker", me)
        marker.location = (0.0, 0.0, -0.3)
        bpy.context.scene.collection.objects.link(marker)
        for shot in opt.get("shots", "mid,far" if brk else "macro,near,far").split(","):
            path = wb.out(f"ground_{name}_{shot}{'_break' if brk else ''}.jpg")
            wb.gamecam([marker], path, shot=shot, figure=True, ground=False, samples=int(opt.get("samples", "96")), res=(1920, 1080), target=(0.0, 0.0, 0.0))
            print("ground", path, e["covers_m"], d["covers_m"])
        del left, right


if __name__ == "__main__":
    main(sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else [])
