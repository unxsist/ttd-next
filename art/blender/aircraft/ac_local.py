"""Devbox shape checks: quick Cycles CPU renders on a grey ground (never review material)."""
import math
import os

import bpy
from mathutils import Vector

from lib import shapes


def local_shot(aid, objs, out, views=("q", "side", "top", "front"), samples=10, res=(1100, 620)):
    sc = bpy.context.scene
    sc.render.engine = "CYCLES"
    sc.cycles.device = "CPU"
    sc.cycles.samples = samples
    sc.cycles.use_denoising = True
    sc.render.resolution_x, sc.render.resolution_y = res
    sc.view_settings.view_transform = "AgX"
    lo, hi = shapes.bounds(objs)
    c = Vector(((lo.x + hi.x) / 2, (lo.y + hi.y) / 2, (lo.z + hi.z) / 3))
    size = max(hi.y - lo.y, hi.x - lo.x, hi.z - lo.z)
    bpy.ops.mesh.primitive_plane_add(size=600, location=(0, 0, 0))
    g = bpy.context.active_object
    m = bpy.data.materials.new("_lg")
    m.use_nodes = True
    m.node_tree.nodes["Principled BSDF"].inputs["Base Color"].default_value = (0.16, 0.16, 0.14, 1)
    g.data.materials.append(m)
    sd = bpy.data.lights.new("_ls", "SUN")
    sd.energy = 4.0
    sun = bpy.data.objects.new("_ls", sd)
    sc.collection.objects.link(sun)
    sun.rotation_euler = (math.radians(55), 0, math.radians(-110))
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
    V = {"q": (228.0, 22.0, 1.0), "side": (270.0, 3.0, 1.0), "front": (195.0, 10.0, 0.5), "top": (228.0, 50.0, 1.25), "rear": (40.0, 18.0, 0.7),
         "nose": (215.0, 14.0, 0.28), "under": (300.0, -8.0, 0.8), "plan": (180.0, 85.0, 0.7)}
    for v in views:
        az, el, k = V[v]
        tgt = Vector(c)
        if v in ("front", "nose"):
            tgt = Vector((c.x, lo.y + size * 0.12, c.z + 0.5))
        dist = size * 2.6 * k
        a, e = math.radians(az), math.radians(el)
        cam.location = tgt + Vector((math.sin(a) * math.cos(e), math.cos(a) * math.cos(e), math.sin(e))) * dist
        cam.rotation_euler = (tgt - cam.location).to_track_quat("-Z", "Y").to_euler()
        sc.render.filepath = os.path.join(out, f"{aid}_{v}.png")
        bpy.ops.render.render(write_still=True)
        print("LOCAL", sc.render.filepath)
