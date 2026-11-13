"""Shows an asset's weathering mask on the asset itself: four game-camera views, one per channel (review).

    tools/buildpc/bl.sh weather art/blender/weather/maskview.py <id> [--shot=near] [--cpu] [--az=195]
Writes art/out/weather/masks/<id>_wmask_3d.jpg: grime, edge, run-off, sky.
"""
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, ".."))

import bpy  # noqa: E402

from ttd import wb  # noqa: E402
from weather import assets, common  # noqa: E402
from weather.nodes import B  # noqa: E402

opt, pos = common.options()
for aid in pos:
    assets.reset()
    ob, side = assets.load(aid)
    im = bpy.data.images.load(side["wmask"]["path"])
    im.colorspace_settings.name = "Non-Color"
    im.alpha_mode = "CHANNEL_PACKED"
    outs = []
    for ch, name in enumerate(("grime", "edge", "runoff", "sky")):
        m = bpy.data.materials.new("_view_" + name)
        m.use_nodes = True
        nt = m.node_tree
        nt.nodes.clear()
        b = B(nt)
        uv = b.node("ShaderNodeUVMap", uv_map="wmask")
        col, alpha = b.image(im, uv.outputs["UV"])
        r, g, bl = b.sepc(col)
        v = (r, g, bl, alpha)[ch]
        em = b.node("ShaderNodeEmission")
        b.put(em.inputs["Color"], b.rgb(v, v, v))
        out = b.node("ShaderNodeOutputMaterial")
        nt.links.new(em.outputs[0], out.inputs["Surface"])
        ob.data.materials.clear()
        ob.data.materials.append(m)
        ob.data.polygons.foreach_set("material_index", [0] * len(ob.data.polygons))
        p = wb.out("masks", f"{aid}_{name}.png")
        wb.gamecam(ob, p, shot=opt.get("shot", "near"), az=float(opt.get("az", "195")), res=(960, 540), samples=4, figure=False, ground=False,
                   tilt_shift=False, look="None")
        outs.append(p)
    common.side_by_side(outs, wb.out("masks", f"{aid}_wmask_3d.jpg"), labels=["grime", "edge", "run-off", "sky"], cols=2)
    for p in outs:
        os.remove(p)
    print("maskview:", aid)
