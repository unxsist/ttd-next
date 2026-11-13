"""Iteration script: builds one tree and renders it on the review ground.

    tools/buildpc/bl.sh flora art/blender/flora/dev.py --what=oak --seed=1 --tag=v1 [--shots=far,near] [--bare=1] [--macro=1]
"""
import os
import sys
import time

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import fl  # noqa: E402
import lib  # noqa: E402
import scene  # noqa: E402
import species  # noqa: E402

ARGS = dict(a[2:].split("=", 1) if "=" in a else (a[2:], "1") for a in (sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else []))


def main():
    seed = int(ARGS.get("seed", "1"))
    fl.STANDIN = ARGS.get("standin")
    tag = ARGS.get("tag", "v0")
    for what in ARGS.get("what", "oak").split(","):
        lib.reset()
        t0 = time.time()
        tid = ARGS.get("tid", f"tree_{what}_x")
        if what in species.TABLES:
            tree = species.build(what, seed, tid)
        else:
            import small
            tree = dict((a[0], a) for a in small.ASSETS)[what][1](seed, what)
            if "mesh" in tree:
                tree = dict(tree, wood=tree["mesh"], height=1.0)
        print(f"built in {time.time() - t0:.1f} s")
        if "norender" in ARGS:
            continue
        h = tree["height"]
        scene.ground(bare=[(0.0, 0.0, h * 0.42)])
        objs = [o for o in (tree["wood"], tree.get("foliage"), tree.get("blossom")) if o]
        shots = tuple(x for x in ARGS.get("shots", "far,near").split(",") if x)
        name = f"{what}{seed}_{tag}"
        for s_ in shots:
            scene.shoot(objs, name, (s_,), tiny="tiny" in ARGS and s_ == "far", target=scene.aim(objs, s_))
        if "bare" in ARGS:
            for k in ("foliage", "blossom"):
                if tree.get(k):
                    tree[k].hide_render = True
            scene.shoot(objs, name + "_bare", ("far",) + (("near",) if "barenear" in ARGS else ()))
        print(f"done in {time.time() - t0:.1f} s")


main()
