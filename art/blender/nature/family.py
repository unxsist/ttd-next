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
    for k in ("wood", "foliage", "blossom", "mesh"):
        ob = tree.get(k)
        if ob is None or (bare and k in ("foliage", "blossom") and not tree.get("evergreen")):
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


def smalls():
    """Every small asset in a row, for a first look."""
    import small
    lib.reset()
    only = [x for x in ARGS.get("only", "").split(",") if x]
    objs = []
    x = 0.0
    for aid, fn, seed, kind in small.ASSETS:
        if only and not any(aid.startswith(o) for o in only):
            continue
        a = fn(seed, aid)
        mine = [o for o in (a.get("wood"), a.get("foliage"), a.get("blossom"), a.get("mesh")) if o]
        lo, hi = veg.shapes.bounds(mine)
        w = max(hi.x - lo.x, 1.0)
        from mathutils import Matrix
        for o in mine:
            o.matrix_world = Matrix.Translation((x + w / 2, 0, 0))
        x += w + 0.8
        objs += mine
    import bpy
    bpy.context.view_layer.update()
    d = max(60.0, x * 3.3)
    wb.gamecam(objs, wb.out(f"smalls{ARGS.get('tag', '')}.jpg"), shot=(d, 135.0, 5.6, 30.0), samples=64, figure=True)


def family():
    """The family shot: a small landscape with everything the nature area makes, in leaf and bare."""
    import bpy
    import numpy as np
    import small
    import trees
    lib.reset()
    A = {}
    for name, fn, seeds in trees.SPECIES:
        for letter, seed in zip("abcdef", seeds):
            A[f"{name}_{letter}"] = fn(seed, f"tree_{name}_{letter}")
    for aid, fn, seed, kind in small.ASSETS:
        A[aid] = fn(seed, aid)
    rng = np.random.default_rng(5)
    L = [("oak_a", 0, 30, 20, 1.0), ("oak_b", 17, 23, 110, 0.97), ("oak_c", -15, 21, 200, 1.0), ("oak_a", 3, 11, 250, 0.9), ("lime_a", -5, 44, 0, 1.0),
         ("birch_a", 14, 7, 40, 1.0), ("birch_b", -22, 34, 0, 0.95), ("lime_b", 24, 40, 90, 0.95), ("beech_a", -30, 50, 0, 1.0),
         ("willow_a", -34, 0, 30, 1.0), ("willow_b", -44, -14, 200, 0.92),
         ("poplar_a", 46, -12, 0, 1.0), ("poplar_b", 46, -1, 90, 1.0), ("poplar_a", 46, 10, 200, 0.96), ("poplar_b", 46, 21, 300, 1.02),
         ("spruce_a", -50, 30, 0, 1.0), ("spruce_b", -42, 38, 90, 1.0), ("spruce_c", -55, 42, 180, 1.0), ("spruce_b", -60, 28, 250, 0.85), ("pine_a", -44, 24, 30, 1.0),
         ("apple_a", 20, -3, 0, 1.0), ("apple_b", 28, 1, 120, 1.0),
         ("bush_a", -18, -4, 0, 1.0), ("bush_b", -12, -5, 60, 1.0), ("bush_c", 33, -5, 20, 1.0), ("bush_a", 9, 2, 140, 0.8), ("bush_c", -24, 12, 200, 1.05),
         ("rock_b", -26, -16, 20, 1.0), ("rock_a", -23, -18, 100, 1.0), ("rock_c", -52, 18, 40, 1.0), ("rock_a", 38, -20, 200, 1.2),
         ("haystack_a", 33, 14, 0, 1.0), ("log_pile_a", 38, 5, 75, 1.0), ("reeds_clump_a", -38, -6, 0, 1.0), ("reeds_clump_a", -40, -8, 130, 0.9)]
    for k, x in enumerate(range(-36, 37, 8)):                    # the hedge line with its gate, running east-west
        L.append((("hedge_gap_8m" if x == 4 else ("hedge_8m_a", "hedge_8m_b")[k % 2]), x, -9, 90 + 180 * (k % 2 if x != 4 else 0), 1.0))
    for _ in range(46):
        x, y = rng.uniform(-48, 48), rng.uniform(-34, -11)
        L.append((("grass_tuft_a", "grass_tuft_b")[int(rng.integers(0, 2))], x, y, rng.uniform(0, 360), rng.uniform(0.8, 1.3)))
    for cx, cy in ((-6, -18), (12, -22), (26, -15), (-30, -24), (2, -4), (22, 6)):
        for _ in range(7):
            L.append((("flowers_patch_a", "flowers_patch_b")[int(rng.integers(0, 2))], cx + rng.normal(0, 2.2), cy + rng.normal(0, 1.6), rng.uniform(0, 360), rng.uniform(0.9, 1.4)))
    look = "AgX - Punchy"
    passes = {"leaf": (False,), "bare": (True,)}.get(ARGS.get("pass", "both"), (False, True))
    for bare in passes:
        objs = []
        for key, x, y, yaw, sc in L:
            if bare and key.startswith("flowers"):
                continue
            objs += put(A[key], x, y, yaw, sc, bare)
        for a in A.values():
            hide(a)
        tag = "_bare" if bare else ""
        wb.gamecam(objs, wb.out(f"family{tag}_far.jpg"), shot=(430.0, 135.0, 5.6, 40.0), target=(-2, 6, 4), samples=128, look=look)
        wb.gamecam(objs, wb.out(f"family{tag}_near.jpg"), shot=(120.0, 85.0, 4.0, 32.0), target=(12, -5, 2.5), samples=128, look=look)
        for o in objs:
            bpy.data.objects.remove(o, do_unlink=True)


globals()[ARGS.get("scene", "copse")]()
