"""Devbox shape checks for the era trains (no GPU, no export): a few quick Cycles CPU renders of a built vehicle on a grey
ground, written to $ERAS_LOCAL_OUT (default /tmp). Never review material: the real reviews are eras_stage.py on the build PC.

    blender -b --factory-startup --python art/blender/rolling/eras_steam.py -- --local --noreport --only=loco_stream_1937_a
"""
import math
import os

import bpy
from mathutils import Vector

from lib import shapes

VIEWS = {"q": (228.0, 22.0, 1.0), "side": (270.0, 4.0, 1.0), "front": (200.0, 12.0, 0.55), "top": (228.0, 40.0, 1.6), "rear": (40.0, 18.0, 0.6)}


def shot(asset_id, objs, args, views=None):
    out = os.environ.get("ERAS_LOCAL_OUT", "/tmp")
    os.makedirs(out, exist_ok=True)
    sc = bpy.context.scene
    sc.render.engine = "CYCLES"
    sc.cycles.device = "CPU"
    sc.cycles.samples = int(args.get("samples", 12))
    sc.cycles.use_denoising = True
    res = tuple(int(v) for v in args.get("res", "1000x560").split("x"))
    sc.render.resolution_x, sc.render.resolution_y = res
    sc.view_settings.view_transform = "AgX"
    lo, hi = shapes.bounds(objs)
    c = Vector(((lo.x + hi.x) / 2, (lo.y + hi.y) / 2, (lo.z + hi.z) / 2))
    size = max(hi.y - lo.y, hi.x - lo.x, 4.0)
    made = []
    bpy.ops.mesh.primitive_plane_add(size=400, location=(0, 0, -0.45))
    g = bpy.context.active_object
    m = bpy.data.materials.new("_lg")
    m.use_nodes = True
    m.node_tree.nodes["Principled BSDF"].inputs["Base Color"].default_value = (0.16, 0.16, 0.14, 1)
    g.data.materials.append(m)
    made.append(g)
    sd = bpy.data.lights.new("_ls", "SUN")
    sd.energy = 4.0
    sun = bpy.data.objects.new("_ls", sd)
    sc.collection.objects.link(sun)
    sun.rotation_euler = (math.radians(55), 0, math.radians(-110))
    made.append(sun)
    w = bpy.data.worlds.new("_lw")
    w.use_nodes = True
    w.node_tree.nodes["Background"].inputs[0].default_value = (0.5, 0.6, 0.75, 1)
    w.node_tree.nodes["Background"].inputs[1].default_value = 0.6
    sc.world = w
    cd = bpy.data.cameras.new("_lc")
    cd.lens = 85
    cam = bpy.data.objects.new("_lc", cd)
    sc.collection.objects.link(cam)
    sc.camera = cam
    made.append(cam)
    want = args.get("views", "q,side,front,top").split(",") if not views else views
    for v in want:
        az, el, k = VIEWS[v]
        tgt = Vector(c)
        if v == "front":
            tgt = Vector((c.x, lo.y + 3.0, c.z))
        if v == "rear":
            tgt = Vector((c.x, hi.y - 3.0, c.z))
        dist = size * 2.9 * k
        a, e = math.radians(az), math.radians(el)
        cam.location = tgt + Vector((math.sin(a) * math.cos(e), math.cos(a) * math.cos(e), math.sin(e))) * dist
        cam.rotation_euler = (tgt - cam.location).to_track_quat("-Z", "Y").to_euler()
        sc.render.filepath = os.path.join(out, f"{asset_id}_{v}.png")
        bpy.ops.render.render(write_still=True)
        print("LOCAL", sc.render.filepath)
    for o in made:
        bpy.data.objects.remove(o, do_unlink=True)
