"""Crowds of each era read back from the exported files (as playback.py: glb, sidecar, vertex-animation texture) and filmed on the
review stage from the game camera: the same street of about forty people, walking both ways, standing, talking, children
running, once per era. For judging what the decades look like where the game shows them, side by side.

    tools/buildpc/bl.sh people art/blender/life/crowd.py --eras=1905,1972 [--shots=far,mid,near] [--t=12] [--n=40]

Writes art/out/people/crowd/<era>_<shot>.jpg and a sheet of every era per shot (crowd/sheet_<shot>.jpg). 1905 is the existing
cast (the map's own ids).
"""
import json
import math
import os
import random
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import numpy as np  # noqa: E402
import bpy  # noqa: E402
import common as C  # noqa: E402
from common import img, wb  # noqa: E402
import playback as PB  # noqa: E402
import stage  # noqa: E402

BASE = ["person_man_a", "person_man_b", "person_man_c", "person_woman_a", "person_woman_b", "person_woman_c", "person_child_a", "person_child_b",
        "person_traveller_a", "person_traveller_b"]
SHOTS = {"far": ("far", (1920, 1080), 24), "mid": ("mid", (1920, 1080), 28), "near": ((30.0, 85.0, 2.8, 32.0), (1920, 1080), 32)}


def era_ids(era):
    if era == "1905":
        return [i for i in BASE if os.path.exists(os.path.join(PB.EXPORT, i + ".json"))]
    out = []
    for f in sorted(os.listdir(PB.EXPORT)):
        pool = f[len(f"person_{era}_"):-5].rsplit("_", 1)[0] if f.startswith(f"person_{era}_") else ""
        if f.endswith(".json") and pool in ("man", "woman", "girl", "boy", "traveller_m", "traveller_f") and not f.endswith("_p.json"):
            out.append(f[:-5])
    return out


def clip_names(aid):
    side = json.load(open(os.path.join(PB.EXPORT, aid + ".json")))
    return [c["name"] for c in side["vat"]["clips"]]


def street(era, n, seed=5):
    """A street 30 m long running north-west to south-east across the view: two walking lanes, people standing and talking at the edges."""
    ids = era_ids(era)
    if not ids:
        return []
    rng = random.Random(seed)
    se, nw = 45.0, 225.0
    path = lambda s, off: (s * 0.7071 + off * 0.7071, -s * 0.7071 + off * 0.7071)       # noqa: E731
    actors = []
    order = ids * (n // len(ids) + 1)
    rng.shuffle(order)
    for i, aid in enumerate(order[:n]):
        clips = clip_names(aid)
        kid = "_child_" in aid or "_girl_" in aid or "_boy_" in aid
        r = rng.random()
        s = rng.uniform(-15.0, 15.0)
        if r < 0.58 and "walk" in clips:
            lane = rng.choice((-1, 1))
            clip = "run" if kid and "run" in clips and rng.random() < 0.5 else "walk"
            actors.append(PB.Actor(aid, clip, path(s, lane * 1.3 + rng.uniform(-0.4, 0.4)), se if lane > 0 else nw, rng.randrange(0, 200)))
        else:
            side = rng.choice((-1, 1))
            clip = "talk" if "talk" in clips and rng.random() < 0.5 else "idle"
            actors.append(PB.Actor(aid, clip, path(s, side * rng.uniform(3.2, 5.0)), rng.uniform(0, 360), rng.randrange(0, 300)))
    return actors


def lineup(ids, t, out_name):
    """The named figures side by side, facing the camera three-quarters on, close: the nearest a player's camera comes. Judging
    folds, hair and faces."""
    actors = [PB.Actor(aid, "idle", (i * 0.9, 0.0), 25.0 * ((i % 3) - 1), t * (i + 1)) for i, aid in enumerate(ids)]
    for a in actors:
        a.pose(0)
    bpy.context.view_layer.update()
    span = 0.9 * (len(ids) - 1)
    stage.shoot([a.ob for a in actors], wb.out("crowd", out_name), (span * 3.6 + 6.0, 85.0, 6.0, 14.0), (span / 2, 0.0, 1.05), az=180.0,
                res=(2560, 1100), samples=48, sun=stage.CLOSE)


def main():
    C.reset()
    if "lineup" in C.ARGS:
        lineup(C.ARGS["lineup"].split(","), int(C.ARGS.get("t", "12")), C.ARGS.get("name", "lineup.jpg"))
        return
    eras = C.ARGS.get("eras", "1905,1930,1955,1972,1992,2015,2045").split(",")
    shots = C.ARGS.get("shots", "far,near").split(",")
    t = int(C.ARGS.get("t", "12"))
    n = int(C.ARGS.get("n", "40"))
    made = {}
    for era in eras:
        actors = street(era, n)
        if not actors:
            print(f"CROWD {era}: nothing exported")
            continue
        for a in actors:
            a.pose(t)
        bpy.context.view_layer.update()
        objs = [a.ob for a in actors]
        for sh in shots:
            shot, res, samples = SHOTS[sh]
            p = wb.out("crowd", f"{era}_{sh}.jpg")
            stage.shoot(objs, p, shot, (0.0, 0.0, 0.9), az=225.0, res=res, samples=samples)
            made.setdefault(sh, []).append((era, p))
            print(f"CROWD {era} {sh}: {len(actors)} people -> {p}", flush=True)
        for a in actors:
            bpy.data.objects.remove(a.ob, do_unlink=True)
    for sh, items in made.items():          # one sheet per shot: the eras side by side, each cropped to its middle
        tiles = []
        for era, p in items:
            a = img.load(p)
            h, w = a.shape[:2]
            crop = a[int(h * 0.18):int(h * 0.82), int(w * 0.25):int(w * 0.75)]
            tiles.append(crop)
        cols = min(4, len(tiles))
        rows = (len(tiles) + cols - 1) // cols
        th, tw = tiles[0].shape[:2]
        sheet = np.ones((rows * th, cols * tw, tiles[0].shape[2]), np.float32)
        for i, tl in enumerate(tiles):
            r_, c_ = divmod(i, cols)
            sheet[r_ * th:(r_ + 1) * th, c_ * tw:(c_ + 1) * tw] = tl
            img.text(sheet, c_ * tw + 16, r_ * th + 14, items[i][0], scale=4)
        img.save_jpg(wb.out("crowd", f"sheet_{sh}.jpg"), sheet)
    print("CROWD done")


if __name__ == "__main__":
    main()
