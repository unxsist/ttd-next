"""Development renders: one asset, the game camera.

    tools/buildpc/bl.sh nature art/blender/nature/dev.py --what=oak --seed=1 --shots=far,near,bare --res=1280 [--tag=v2]
"""
import os
import sys
import time

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import veg  # noqa: E402
import lib  # noqa: E402
from ttd import wb  # noqa: E402

ARGS = dict(a[2:].split("=", 1) if "=" in a else (a[2:], "1") for a in (sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else []))


def main():
    import trees
    lib.reset()
    what = ARGS.get("what", "oak")
    seed = int(ARGS.get("seed", "1"))
    tag = ARGS.get("tag", "")
    w = int(ARGS.get("res", "1280"))
    res = (w, w * 9 // 16)
    samples = int(ARGS.get("samples", "48"))
    t0 = time.time()
    tree = getattr(trees, "build_" + what)(seed, f"tree_{what}_a")
    if "noblossom" in ARGS and tree.get("blossom"):
        tree["blossom"].hide_render = True
        tree.pop("blossom")
    az = float(ARGS.get("az", "195"))
    target = tuple(float(v) for v in ARGS["target"].split(",")) if "target" in ARGS else None
    print(f"built in {time.time() - t0:.1f} s")
    objs = [o for o in (tree["wood"], tree.get("foliage"), tree.get("blossom")) if o]
    base = f"{what}{seed}{('_' + tag) if tag else ''}"
    for shot in ARGS.get("shots", "far,near,bare").split(","):
        t1 = time.time()
        if shot in ("far", "mid", "near", "macro"):
            wb.gamecam(objs, wb.out(f"{base}_{shot}.jpg"), shot=shot, res=res, samples=samples, az=az, target=target, figure=target is None)
        elif shot == "bare":
            for o in objs[1:]:
                o.hide_render = True
            wb.gamecam([tree["wood"]], wb.out(f"{base}_bare.jpg"), shot="far", res=res, samples=samples)
            for o in objs[1:]:
                o.hide_render = False
        elif shot == "side":
            wb.gamecam(objs, wb.out(f"{base}_side.jpg"), shot=(150.0, 135.0, 8.0, 6.0), res=res, samples=samples)
        elif shot == "wide":
            wb.gamecam(objs, wb.out(f"{base}_wide.jpg"), shot=(150.0, 50.0, 8.0, 40.0), res=res, samples=samples)
        print(f"{shot}: {time.time() - t1:.1f} s")


main()
