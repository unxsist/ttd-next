"""Builds the aircraft area's surface textures from their GPT image sources into C:\\ttd\\textures\\rolling\\<name>\\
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
A = "art/2d/night3/aircraft/{}/albedo.png"
SPECS = {
    "alu_skin_weathered": (A.format("alu_skin_weathered"), 1.0, 0.10, (0.30, 0.10, 0.05), "Bare aluminium aircraft skin: gain under m_air_alu*"),
    "doped_fabric": (A.format("doped_fabric"), 0.5, 0.30, (0.60, 0.08, 0.05), "Doped linen of the 1920s aircraft"),
    "runway_concrete": (A.format("runway_concrete"), 8.0, 0.35, (0.80, 0.10, 0.05), "Runway concrete, 4 m slabs, joints at 2 and 6 m"),
    "apron_concrete_stained": (A.format("apron_concrete_stained"), 8.0, 0.35, (0.78, 0.10, 0.05), "Apron concrete with oil stains, 4 m slabs, joints at 2 and 6 m"),
    "paint_marking_worn": (A.format("paint_marking_worn"), 3.0, 0.25, (0.70, 0.10, 0.05), "Worn traffic paint on concrete: gain under marking slots"),
    "corrugated_steel_weathered": (A.format("corrugated_steel_weathered"), 2.0, 0.9, (0.45, 0.12, 0.05), "Corrugated galvanised hangar sheet, corrugations vertical"),
    "runway_asphalt": (A.format("runway_asphalt"), 4.0, 0.35, (0.82, 0.08, 0.05), "Grooved runway asphalt"),
    "taxiway_asphalt": (A.format("taxiway_asphalt"), 4.0, 0.35, (0.82, 0.08, 0.05), "Taxiway asphalt"),
    "grass_airfield": (A.format("grass_airfield"), 8.0, 0.40, (0.90, 0.05, 0.05), "Mown airfield grass with tyre tracks"),
    "concrete_board_1965": ("art/2d/railstruct/swatch_concrete_board_1965/concrete_board_1965.png", 2.4, 0.5, (0.82, 0.08, 0.05),
                            "Board-marked concrete of the 1960s (the railway structures' source image): terminals and towers"),
    "concrete_white_2045": ("art/2d/railstruct/swatch_concrete_white_2045/concrete_white_2045.png", 2.4, 0.4, (0.78, 0.08, 0.05),
                            "White concrete of the 2000s on (the railway structures' source image)"),
}


ROTATE = set()


def main():
    lib = os.path.join(os.environ.get("TTD_TEXTURES", r"C:\ttd\textures"), "aircraft")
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
