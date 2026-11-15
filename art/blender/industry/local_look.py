"""A quick look at a generator on the small machine (Blender 4.5, Cycles CPU): builds the asset's mesh with its materials as the
export would, puts it on a plain ground in the low evening sun and renders the game camera and a near view at a few
samples. No export, no weathering, no plants. For shape and layout checks before spending the build PC time.

    blender -b --factory-startup --python art/blender/industry/local_look.py -- <asset_id> [--out=DIR] [--samples=8] [--res=960]
"""
import math
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.append(os.path.join(HERE, ".."))
sys.path.append(HERE)

import bpy  # noqa: E402
from mathutils import Vector  # noqa: E402

ARGS = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else []
aid = ARGS[0]
opt = dict(a[2:].split("=", 1) for a in ARGS[1:] if a.startswith("--") and "=" in a)
out = opt.get("out", "/tmp")
samples = int(opt.get("samples", 8))
resx = int(opt.get("res", 960))

import registry  # noqa: E402

for ob in list(bpy.data.objects):
    bpy.data.objects.remove(ob, do_unlink=True)
spec = registry.ASSETS[aid]
b = spec["build"]()
ob = b["main"].to_object(aid, bevel_width=0.0)
parts = []
for p in b.get("parts", []):
    pass
lo = Vector((min(v.co.x for v in ob.data.vertices), min(v.co.y for v in ob.data.vertices), min(v.co.z for v in ob.data.vertices)))
hi = Vector((max(v.co.x for v in ob.data.vertices), max(v.co.y for v in ob.data.vertices), max(v.co.z for v in ob.data.vertices)))
# ground
bpy.ops.mesh.primitive_plane_add(size=600.0, location=(0, 0, -0.03))
g = bpy.context.active_object
gm = bpy.data.materials.new("ground")
gm.use_nodes = True
gm.node_tree.nodes["Principled BSDF"].inputs["Base Color"].default_value = (0.11, 0.13, 0.06, 1)
gm.node_tree.nodes["Principled BSDF"].inputs["Roughness"].default_value = 0.95
g.data.materials.append(gm)
# sun from the west-north-west, low
sd = bpy.data.lights.new("sun", "SUN")
sd.energy = 4.2
sd.color = (1.0, 0.93, 0.8)
sd.angle = math.radians(1.6)
sun = bpy.data.objects.new("sun", sd)
bpy.context.scene.collection.objects.link(sun)
a, e = math.radians(292), math.radians(21)
to_sun = Vector((math.sin(a) * math.cos(e), math.cos(a) * math.cos(e), math.sin(e)))
sun.rotation_euler = (-to_sun).to_track_quat("-Z", "Y").to_euler()
w = bpy.data.worlds.new("w")
w.use_nodes = True
w.node_tree.nodes["Background"].inputs[0].default_value = (0.55, 0.65, 0.8, 1)
w.node_tree.nodes["Background"].inputs[1].default_value = 0.9
bpy.context.scene.world = w
sc = bpy.context.scene
sc.render.engine = "CYCLES"
sc.cycles.device = "CPU"
sc.cycles.samples = samples
sc.cycles.use_denoising = True
sc.render.resolution_x = resx
sc.render.resolution_y = int(resx * 9 / 16)
try:
    sc.view_settings.view_transform = "AgX"
except Exception:  # noqa: BLE001
    pass
cd = bpy.data.cameras.new("cam")
cam = bpy.data.objects.new("cam", cd)
sc.collection.objects.link(cam)
sc.camera = cam
size = max(hi.x - lo.x, hi.y - lo.y, hi.z - lo.z)
for name, az, el, dist, lens, tgt in (("game", 225.0, 40.0, size * 2.6 + 30, 135.0, ((lo + hi) / 2) * Vector((1, 1, 0)) + Vector((0, 0, (hi.z - lo.z) * 0.3))),
                                       ("near", 205.0, 24.0, size * 1.2 + 12, 85.0, Vector(((lo.x + hi.x) / 2, lo.y + 4.0, min(6.0, (hi.z - lo.z) * 0.35))))):
    if name == "near" and "dist" in opt:          # --dist=<m>: a small thing seen close, aimed at its middle
        dist, tgt = float(opt["dist"]), (lo + hi) / 2
    cd.lens = lens
    cd.clip_end = 5000
    az_r, el_r = math.radians(az), math.radians(el)
    off = Vector((math.sin(az_r) * math.cos(el_r), math.cos(az_r) * math.cos(el_r), math.sin(el_r))) * dist
    cam.location = tgt + off
    cam.rotation_euler = (-off).to_track_quat("-Z", "Y").to_euler()
    sc.render.filepath = os.path.join(out, f"local_{aid}_{name}.jpg")
    sc.render.image_settings.file_format = "JPEG"
    bpy.ops.render.render(write_still=True)
    print("local_look:", sc.render.filepath)
