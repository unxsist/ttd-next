"""Builds this area's own surface textures from their GPT image sources into C:\\ttd\\textures\\rolling\\<name>\\
(albedo.png sRGB, normal.png OpenGL, orm.png, height.png) with an index.json like the world library's.

    tools/buildpc/bl.sh rolling art/blender/rolling/surfaces_build.py

It only cleans up and derives (seam healing, flattening the light, height from brightness, normal, roughness) with the shared
recipe of art/tools/asset_textures.py: nothing is painted here.
"""
import json
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.abspath(os.path.join(HERE, "..", "..", ".."))
for p in (os.path.join(HERE, ".."), HERE, os.path.join(ROOT, "art", "tools")):
    if p not in sys.path:
        sys.path.insert(0, p)

import numpy as np  # noqa: E402

from lib import bake, img  # noqa: E402
from ttd import wb  # noqa: E402
import asset_textures as at  # noqa: E402

# name: (source, metres one tile covers, normal strength, (roughness base, change with brightness, fine noise), use)
SPECS = {
    "paint_enamel_worn": ("art/2d/rolling/paint_enamel_worn/albedo.png", 1.0, 0.22, (0.34, 0.10, 0.05),
                          "Worn engine enamel: every painted slot of the rolling stock (used as a gain on the slot's livery colour)"),
    "film_aged": ("art/2d/rolling/film_aged/albedo.png", 1.0, 0.14, (0.36, 0.08, 0.05),
                  "Fifteen-year-old livery film on aluminium (washing-plant scratches, traffic film, stone chips): the 2050 maglev's body slots, as a gain on the slot's colour"),
    # night 3 freight loads and tanks: the 2D GPT image scans (art/2d/night3/industry_*/)
    "log_ends": ("art/2d/night3/industry_log_ends/albedo.png", 1.6, 0.30, (0.70, 0.08, 0.05), "Cut log ends of the log loads on timber wagons (rings, cracks, bark rims)"),
    "timber_stack": ("art/2d/night3/industry_timber_stack/albedo.png", 1.4, 0.30, (0.72, 0.08, 0.05), "Sawn plank packs with stickers on the stake wagon (ends and sides)"),
    "ore_heap": ("art/2d/night3/industry_ore_heap/albedo.png", 2.0, 0.45, (0.82, 0.08, 0.06), "Iron ore heaped in the ore hoppers"),
    "steel_plate_stack": ("art/2d/night3/industry_steel_plate_stack/albedo.png", 1.4, 0.30, (0.55, 0.10, 0.05), "Steel plate stacks on the plate wagons (mill scale, flash rust)"),
    "steel_coil_ends": ("art/2d/night3/industry_steel_coil_ends/albedo.png", 2.4, 0.28, (0.52, 0.10, 0.05), "Hot-rolled steel coils on the coil carrier"),
    "tank_paint": ("art/2d/night3/industry_tank_paint/albedo.png", 3.0, 0.16, (0.45, 0.08, 0.05), "Weathered painted steel of the tank wagons' barrels (streaks, weld seams), as a gain on the slot colour"),
}


ROTATE = {"film_aged"}      # its washing-plant scratches are horizontal in the photograph


def main():
    lib = os.path.join(os.environ.get("TTD_TEXTURES", r"C:\ttd\textures"), "rolling")
    entries = []
    for name, (src, tile_m, nstr, rough, use) in SPECS.items():
        p = os.path.join(ROOT, src) if not os.path.isabs(src) else src
        if not os.path.exists(p):
            p = src
        if not os.path.exists(p):
            print("surfaces: no source for", name)
            continue
        rgb = img.load(p)[..., :3]
        if name in ROTATE:      # so its direction runs along V, which is along the vehicle on side and top faces
            rgb = np.ascontiguousarray(np.rot90(rgb))
        a, n, r, h, info = at.process_swatch(rgb, tile_m, 1024, nstr, rough, 0.125, "fine")
        d = os.path.join(lib, name)
        os.makedirs(d, exist_ok=True)
        img.save(os.path.join(d, "albedo.png"), a)
        img.save(os.path.join(d, "normal.png"), n)
        img.save(os.path.join(d, "height.png"), h)
        bake.pack_orm(1.0, r, 0.0, os.path.join(d, "orm.png"))
        mean = img.to_srgb(img.to_lin(a).reshape(-1, 3).mean(0))
        e = {"name": name, "covers_m": [tile_m, tile_m], "px": 1024, "texels_per_m": 1024 / tile_m,
             "files": {k: f"{name}/{k}.png" for k in ("albedo", "normal", "orm", "height")},
             "mean_colour": "#%02X%02X%02X" % tuple(int(round(float(c) * 255)) for c in mean), "roughness_mean": info["roughness_mean"], "use": use,
             "seam": info["seam_after"], "look": "photo", "source": src}
        entries.append(e)
        t = np.tile(img.resize(a, 512, 512, "box"), (2, 2, 1))
        img.save_jpg(wb.out("surfaces", f"{name}_tile2x2.jpg"), t, 85)
        print("surfaces:", name, json.dumps(info["seam_after"]), "rough", info["roughness_mean"])
    with open(os.path.join(lib, "index.json"), "w", encoding="utf-8", newline="\n") as f:
        json.dump({"textures": entries}, f, indent=1)
    with open(wb.out("surfaces", "index.json"), "w", encoding="utf-8", newline="\n") as f:
        json.dump({"textures": entries}, f, indent=1)


main()
