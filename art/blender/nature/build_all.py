"""Rebuilds everything the nature area owns: every asset, its export and (with --render) its review renders.

    tools/buildpc/bl.sh nature art/blender/nature/build_all.py [--only=tree_oak,bush] [--render=1] [--noexport=1]

Exports go to %TTD_EXPORT%\\nature (through wb.export_asset); review renders to art/out/nature/review/.
"""
import os
import sys
import time

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import veg  # noqa: E402
import lib  # noqa: E402
from ttd import wb  # noqa: E402

ARGS = dict(a[2:].split("=", 1) if "=" in a else (a[2:], "1") for a in (sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else []))


def registry():
    import trees
    reg = []
    for name, fn, seeds in trees.SPECIES:
        for letter, seed in zip("abcdef", seeds):
            reg.append((f"tree_{name}_{letter}", fn, seed, "tree"))
    try:
        import small
        reg += small.ASSETS
    except ImportError:
        pass
    return reg


def main():
    only = [x for x in ARGS.get("only", "").split(",") if x]
    render = "render" in ARGS
    t00 = time.time()
    done, failed = [], []
    for aid, fn, seed, kind in registry():
        if only and not any(aid.startswith(o) for o in only):
            continue
        lib.reset()
        t0 = time.time()
        try:
            build_one(aid, fn, seed, kind, render)
            done.append(aid)
        except Exception as e:  # noqa: BLE001  (one bad asset must not stop the rest)
            import traceback
            traceback.print_exc()
            failed.append(aid)
            print(f"== {aid}: FAILED {e!r}")
            continue
        print(f"== {aid}: {time.time() - t0:.1f} s")
    print(f"build_all: {len(done)} assets in {time.time() - t00:.0f} s: {done}")
    if failed:
        print(f"build_all: FAILED {failed}")
        sys.exit(1)


def build_one(aid, fn, seed, kind, render):
    if True:
        asset = fn(seed, aid)
        if "noexport" not in ARGS:
            if kind == "tree":
                veg.export_tree(asset)
            else:
                veg.export_simple(asset)
        if render:
            objs = [o for o in (asset.get("wood"), asset.get("foliage"), asset.get("blossom"), asset.get("mesh")) if o]
            shots = asset.get("shots", ("far", "near"))
            for i, shot in enumerate(shots):
                wb.gamecam(objs, wb.out("review", f"{aid}_{i + 1:02d}_{shot}.jpg"), shot=shot, samples=96)
            if kind == "tree" and not asset.get("evergreen") and asset.get("foliage"):
                for k in ("foliage", "blossom"):
                    if asset.get(k):
                        asset[k].hide_render = True
                wb.gamecam([asset["wood"]], wb.out("review", f"{aid}_{len(shots) + 1:02d}_bare.jpg"), shot="far", samples=96)


main()
