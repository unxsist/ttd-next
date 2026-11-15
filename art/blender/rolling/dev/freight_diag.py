"""Diagnostic: render the ore hopper's close-up camera, then ray-cast pixels to name what they hit."""
import os, sys
HERE = os.path.dirname(os.path.abspath(__file__))
for p in (os.path.join(HERE, "..", ".."), os.path.join(HERE, "..")):
    if p not in sys.path:
        sys.path.insert(0, p)
import bpy
from mathutils import Vector
from ttd import wb
import rs, standards as S, stage, eras_stage as ES
for slot in S.MATERIALS:
    rs.material(slot)
stage.init()
ids = ["loco_tank_a", "wagon_timber_a", "wagon_plank_a", "wagon_ore_a"]
vs = ES.train(ids, -24.0, seed=11)
ys, y = [], -24.0
for v in vs:
    ys.append(y + v["side"]["length"] / 2); y += v["side"]["length"]
v = vs[3]; yc = ys[3]; Lv = v["side"]["length"]
import math
y0, y1 = -42.0, 8.0 * math.ceil((y + 14.0) / 8.0)
objs = []
for i in range(int((y1 - y0) / 8.0)):
    objs += stage._wx("track_panel_8m", (0.0, y0 + 8.0 * i, stage.GROUND_Z), 0.0, age=0.5, seed=5)
ES.keep(objs)
ES.keep([stage.ground((0.0, (y0 + y1) / 2))])
print("TRACK", [(o.name, round(o.matrix_world.translation.y, 1)) for o in objs][:40])
wb.gamecam(v["objects"], wb.out("freight_n3", "diag.jpg"), shot=(7.0 + 0.95 * Lv, 50.0, 5.6, 22.0), az=214.0, target=(0.3, yc, 1.9), ground=False, figure=False, samples=4,
           res=(1200, 675), look=stage.LOOK, ground_z=stage.GROUND_Z, **stage.SUN)
sc = bpy.context.scene
cam = sc.camera
dg = bpy.context.evaluated_depsgraph_get()
fr = [cam.matrix_world @ c for c in cam.data.view_frame(scene=sc)]   # top-right, bottom-right, bottom-left, top-left
o = cam.matrix_world.translation
for fx, fy in ((0.40, 0.80), (0.42, 0.85), (0.38, 0.90), (0.36, 0.78), (0.44, 0.95), (0.20, 0.80), (0.60, 0.95)):
    top = fr[3].lerp(fr[0], fx); bot = fr[2].lerp(fr[1], fx)
    pt = top.lerp(bot, fy)
    hit, loc, nrm, idx, ob, M = sc.ray_cast(dg, o, (pt - o).normalized())
    mat = None
    if hit and ob.type == "MESH":
        me = ob.data
        if idx < len(me.polygons):
            mi = me.polygons[idx].material_index
            mat = ob.material_slots[mi].material.name if mi < len(ob.material_slots) and ob.material_slots[mi].material else None
    print("RAY", fx, fy, hit, ob.name if hit else None, mat, [round(c, 2) for c in loc] if hit else None)
print("DIAG done")
