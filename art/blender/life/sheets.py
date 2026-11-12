"""The per-asset review renders, as contact frames: every exported asset of the life area stands on a grid on grass and is
rendered through wb.gamecam at the pixel density of the near camera (148 px per metre) and of the far camera (48 px per
metre); docs.py cuts one tile per asset out of each frame.

    tools/buildpc/bl.sh life art/blender/life/sheets.py [--only=people,animals,props_a,props_b,props_c]

Why frames and not two renders per asset: the build PC's one GPU is shared by every job and each render waits its turn, so
160 renders took over an hour; five frames take minutes. The lens, elevation, sun, grass and tilt-shift are wb.gamecam's;
only the distance differs (60 m instead of 30 m, at twice the pixels), which flattens perspective a little.

Writes sheet_<group>_near.jpg, sheet_<group>_far.jpg and sheets.json (where each asset stands in its frame) under TTD_OUT/review.
"""
import glob
import json
import math
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import bpy  # noqa: E402
from bpy_extras.object_utils import world_to_camera_view  # noqa: E402
from mathutils import Matrix, Vector  # noqa: E402
import common as C  # noqa: E402
from common import wb  # noqa: E402
import scenes as SC  # noqa: E402

COLS, DX, DY = 5, 4.9, 6.2
SHOT = (60.0, 85.0, 4.0, 32.0)        # the near camera's lens and elevation from twice as far, rendered at twice the pixels
AZ = 225.0


def assets():
    ids = {"people": [], "animals": [], "props": []}
    for cat in ("life", "prop"):
        for p in sorted(glob.glob(os.path.join(wb.export_dir(), cat, "*.json"))):
            aid = os.path.basename(p)[:-5]
            if cat == "prop" and not aid.startswith("prop_life_"):
                continue
            if "_wheels" in aid:
                continue
            ids["people" if aid.startswith("person_") else "animals" if aid.startswith("animal_") else "props"].append(aid)
    pr = ids.pop("props")
    big = [a for a in pr if a in ("prop_life_cart_hay", "prop_life_wagon_delivery", "prop_life_carriage", "prop_life_jetty", "prop_life_punt", "prop_life_rowboat",
                                  "prop_life_clothesline", "prop_life_luggage_trolley", "prop_life_handcart", "prop_life_plough", "prop_life_well", "prop_life_woodpile")]
    small = [a for a in pr if a not in big]
    ids["props_a"] = small[:len(small) // 2 + 1]
    ids["props_b"] = small[len(small) // 2 + 1:]
    ids["props_c"] = big
    return ids


def frame(group, ids, boxes):
    a = math.radians(AZ)
    right = Vector((-math.cos(a), math.sin(a), 0.0))             # screen right for a camera standing at AZ
    fwd = Vector((-math.sin(a), -math.cos(a), 0.0))              # away from the camera along the ground
    rows = math.ceil(len(ids) / COLS)
    spots = {}
    proxy = None
    for i, aid in enumerate(ids):
        c, r = i % COLS, i // COLS
        p = right * ((c - (COLS - 1) / 2) * DX) + fwd * ((r - (rows - 1) / 2) * DY)
        z = 0.0
        SC.put(aid, (p.x, p.y, z), 0.0)
        spots[aid] = p
        if not aid.startswith("person_") and "bird" not in aid:
            if proxy is None:
                proxy = C.rig.human_proxy(1.7)
                m = bpy.data.materials.new("_proxy")
                m.use_nodes = True
                m.node_tree.nodes["Principled BSDF"].inputs["Base Color"].default_value = (0.75, 0.2, 0.15, 1)
                proxy.data.materials.clear()
                proxy.data.materials.append(m)
                proxy.hide_render = True
            d = proxy.copy()
            bpy.context.scene.collection.objects.link(d)
            d.hide_render = False
            sz = max(SC.sidecar(aid)["bounds"]["max"][0] - SC.sidecar(aid)["bounds"]["min"][0], 0.6)
            q = p + right * min(sz / 2 + 0.7, 2.1) - fwd * 0.9
            d.matrix_world = Matrix.Translation((q.x, q.y, 0.0))
            SC.ALL.append(d)
    bpy.context.view_layer.update()
    scene = bpy.context.scene
    for kind, res, samples in (("near", (3840, 2160), 56), ("far", (1280, 720), 96)):
        wb.gamecam(SC.ALL, wb.out("review", f"sheet_{group}_{kind}.jpg"), shot=SHOT, az=AZ, target=(0, 0, 0.9), figure=False, res=res, samples=samples, keep=(kind == "near"))
        if kind == "near":
            cam = scene.camera
            for aid, p in spots.items():
                hi = SC.sidecar(aid)["bounds"]["max"][2]
                uvw = world_to_camera_view(scene, cam, Vector((p.x, p.y, min(max(hi * 0.5, 0.6), 1.5))))
                boxes[aid] = {"group": group, "u": round(uvw.x, 5), "v": round(1.0 - uvw.y, 5)}
            for o in [o for o in bpy.data.objects if o.name.startswith("_review_")]:
                bpy.data.objects.remove(o, do_unlink=True)
    SC.clear()


def main():
    C.reset()
    sel = C.ARGS.get("only")
    boxes = {}
    p = wb.out("review", "sheets.json")
    if os.path.exists(p):
        try:
            boxes = json.load(open(p))
        except Exception:  # noqa: BLE001
            boxes = {}
    for group, ids in assets().items():
        if sel and group not in sel.split(","):
            continue
        try:
            frame(group, ids, boxes)
        except Exception:  # noqa: BLE001
            import traceback
            traceback.print_exc()
            SC.clear()
        with open(p, "w") as f:
            json.dump(boxes, f, indent=1)


if __name__ == "__main__":
    main()
