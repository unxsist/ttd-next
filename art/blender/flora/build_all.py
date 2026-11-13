"""Rebuilds everything the flora area owns: every asset, its export and (with --render) its review renders.

    tools/buildpc/bl.sh flora art/blender/flora/build_all.py [--only=tree_oak,hedge] [--render=1] [--noexport=1]

Exports go to %TTD_EXPORT%\\nature under the asset ids of the first vegetation set, so the map and the engine pick them up
unchanged. Review renders go to art/out/flora/review/. The stones (rock_*) are not built here: they bake their own textures and
have their own entry point, stones.py. An asset whose photograph (art/2d/flora) is not generated yet is
skipped with a message; run art/2d/flora/run_jobs.sh and build again.
"""
import os
import sys
import time

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import fl  # noqa: E402
import lib  # noqa: E402
import scene  # noqa: E402
import small  # noqa: E402
import species  # noqa: E402

ARGS = dict(a[2:].split("=", 1) if "=" in a else (a[2:], "1") for a in (sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else []))


def registry():
    reg = []
    for name, seeds in species.SPECIES:
        for letter, seed in zip("abcdef", seeds):
            tid = f"tree_{name}_{letter}"
            reg.append((tid, (lambda s, t, n=name: species.build(n, s, t)), seed, "tree"))
    return reg + list(small.ASSETS)


def main():
    only = [x for x in ARGS.get("only", "").split(",") if x]
    done, failed, skipped = [], [], []
    t00 = time.time()
    for aid, fn, seed, kind in registry():
        if only and not any(aid.startswith(o) for o in only):
            continue
        need = small.NEEDS.get(aid)
        if need and not fl.have(need):
            print(f"== {aid}: SKIPPED, art/2d/flora/{need} is not generated yet")
            skipped.append(aid)
            continue
        lib.reset()
        t0 = time.time()
        try:
            asset = fn(seed, aid)
            if "noexport" not in ARGS:
                if kind == "tree":
                    fl.export_tree(asset)
                else:
                    fl.export_simple(asset)
            if "render" in ARGS:
                review(aid, asset, kind)
            done.append(aid)
        except Exception as e:  # noqa: BLE001  (one bad asset must not stop the rest)
            import traceback
            traceback.print_exc()
            failed.append(aid)
            print(f"== {aid}: FAILED {e!r}")
            continue
        print(f"== {aid}: {time.time() - t0:.1f} s")
    print(f"build_all: {len(done)} assets in {time.time() - t00:.0f} s: {done}")
    if skipped:
        print(f"build_all: skipped (photograph missing) {skipped}")
    if failed:
        print(f"build_all: FAILED {failed}")
        sys.exit(1)


def review(aid, asset, kind):
    objs = [o for o in (asset.get("wood"), asset.get("foliage"), asset.get("blossom"), asset.get("mesh")) if o]
    h = asset.get("height", 1.0)
    scene.ground(bare=[(0.0, 0.0, max(1.0, h * 0.4))] if kind == "tree" else [])
    small_thing = kind != "tree" or h < 4.5
    shots = ("near", "macro") if small_thing else ("far", "near", "macro") if aid == "tree_oak_a" else ("far", "near")
    for i, s in enumerate(shots):
        from ttd import wb
        wb.gamecam(objs, wb.out("review", f"{aid}_{i + 1:02d}_{s}.jpg"), shot=s, ground=False, look="None", samples=64, target=scene.aim(objs, s), res=(1280, 720))
    if kind == "tree" and not asset.get("evergreen") and asset.get("foliage") and (aid.endswith("_a") or not aid.startswith("tree_")):
        for k in ("foliage", "blossom"):
            if asset.get(k):
                asset[k].hide_render = True
        from ttd import wb
        wb.gamecam(objs, wb.out("review", f"{aid}_09_bare.jpg"), shot=shots[0], ground=False, look="None", samples=64, res=(1280, 720))


main()
