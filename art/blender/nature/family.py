"""Review scenes with several assets together, from the game camera.

    tools/buildpc/bl.sh nature art/blender/nature/family.py --scene=copse
"""
import math
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import veg  # noqa: E402
import lib  # noqa: E402
from ttd import wb  # noqa: E402

ARGS = dict(a[2:].split("=", 1) if "=" in a else (a[2:], "1") for a in (sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else []))


def put(tree, x, y, yaw=0.0, scale=1.0, bare=False):
    out = []
    for k in ("wood", "foliage", "blossom"):
        ob = tree.get(k)
        if ob is None or (bare and k != "wood" and not tree.get("evergreen")):
            continue
        out.append(veg.place(ob, x, y, math.radians(yaw), scale))
    return out


def hide(tree):
    for k in ("wood", "foliage", "blossom", "mesh"):
        if tree.get(k):
            tree[k].hide_render = True


def copse():
    import trees
    lib.reset()
    oaks = [trees.build_oak(s, f"tree_oak_{c}") for s, c in ((1, "a"), (2, "b"), (3, "c"))]
    spots = [(0, -7, 14, 0, 1.0), (1, 9, 6, 80, 0.95), (2, -9, -5, 200, 1.02), (0, 8, -10, 140, 0.9), (1, -22, 9, 300, 1.05)]
    for bare in (False, True):
        objs = []
        for i, x, y, yaw, sc in spots:
            objs += put(oaks[i], x, y, yaw, sc, bare)
        for t in oaks:
            hide(t)
        tag = "_bare" if bare else ""
        wb.gamecam(objs, wb.out(f"copse{tag}_wide.jpg"), shot=(330.0, 135.0, 4.0, 40.0), samples=96)
        if not bare:
            wb.gamecam(objs, wb.out("copse_tiny.jpg"), shot=(330.0, 50.0, 8.0, 40.0), samples=96)
        for o in objs:
            import bpy
            bpy.data.objects.remove(o, do_unlink=True)


globals()[ARGS.get("scene", "copse")]()
