"""Builds the ships' surface textures from their GPT image sources (art/2d/night3/ships/<name>/albedo.png, made by the 2D work)
into C:\\ttd\\textures\\ships\\<name>\\ (albedo.png sRGB, normal.png OpenGL, orm.png, height.png) with an index.json like the
world library's, using the shared recipe of art/tools/asset_textures.py (seam healing, flattening, height from brightness):
nothing is painted here.

    tools/buildpc/bl.sh ships art/blender/ships/surfaces_build.py
"""
import json
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.abspath(os.path.join(HERE, "..", "..", ".."))
for p in (os.path.join(HERE, ".."), HERE, os.path.join(ROOT, "art", "tools")):
    if p not in sys.path:
        sys.path.append(p)

import numpy as np  # noqa: E402

from lib import bake, img  # noqa: E402
from ttd import wb  # noqa: E402
import asset_textures as at  # noqa: E402

SRC = "art/2d/night3/ships/{}/albedo.png"
# name: (metres one tile covers, normal strength, (roughness base, change with brightness, fine noise), rotate 90, use)
SPECS = {
    "hull_steel_painted": (2.0, 0.30, (0.42, 0.10, 0.05), False, "painted steel hull plating: m_hull_*, as a gain on the livery"),
    "hull_steel_rusty": (2.0, 0.40, (0.55, 0.10, 0.06), False, "neglected hull plating (old working boats)"),
    "hull_steel_red": (2.0, 0.30, (0.55, 0.08, 0.05), False, "red-oxide antifouling and boot-topping: nosnow_hull_under"),
    "paint_white_superstructure": (2.0, 0.22, (0.40, 0.08, 0.05), False, "painted steel superstructure: m_ship_*"),
    "timber_tarred": (1.5, 0.9, (0.55, 0.12, 0.06), False, "tarred hull planking: m_timber_tar"),
    "deck_planks": (2.0, 0.8, (0.78, 0.10, 0.06), False, "scrubbed pine deck: m_timber_deck (planks run along V = along the ship)"),
    "lock_gate_timber": (2.0, 0.9, (0.70, 0.10, 0.06), False, "lock gates and oak timber: m_timber_oak"),
    "container_side": (2.0, 0.6, (0.55, 0.08, 0.05), False, "corrugated container steel: m_box_*"),
    "stone_wet_algae": (2.0, 0.9, (0.55, 0.20, 0.06), False, "lock and quay masonry at the water line: m_ashlar_wet"),
    "canal_stone_waterline": (2.0, 0.9, (0.60, 0.18, 0.06), False, "canal wall sandstone with its waterline band"),
    "brick_engineering_blue": (1.0, 0.9, (0.62, 0.10, 0.06), False, "canal and lock blue brick: m_brick_blue"),
    "concrete_quay": (2.0, 0.6, (0.80, 0.08, 0.05), False, "board-marked concrete quay walls: m_stone_concrete_quay"),
    "towpath_gravel": (2.0, 0.9, (0.88, 0.06, 0.05), False, "towpath surface: m_gravel_towpath"),
    "quay_timber": (2.0, 0.9, (0.70, 0.10, 0.06), False, "greenheart piles and waling: m_timber_pile"),
}


def main():
    lib = os.path.join(os.environ.get("TTD_TEXTURES", r"C:\ttd\textures"), "ships")
    old = {}
    try:
        with open(os.path.join(lib, "index.json"), encoding="utf-8") as f:
            old = {e["name"]: e for e in json.load(f)["textures"]}
    except Exception:  # noqa: BLE001
        pass
    entries = dict(old)
    only = [a.split("=", 1)[1] for a in sys.argv if a.startswith("--only=")]
    for name, (tile_m, nstr, rough, rot, use) in SPECS.items():
        if only and name not in only[0].split(","):
            continue
        p = os.path.join(ROOT, SRC.format(name))
        if not os.path.exists(p):
            print("surfaces: no source for", name)
            continue
        rgb = img.load(p)[..., :3]
        if rot:
            rgb = np.ascontiguousarray(np.rot90(rgb))
        a, n, r, h, info = at.process_swatch(rgb, tile_m, 1024, nstr, rough, 0.125, "fine")
        d = os.path.join(lib, name)
        os.makedirs(d, exist_ok=True)
        img.save(os.path.join(d, "albedo.png"), a)
        img.save(os.path.join(d, "normal.png"), n)
        img.save(os.path.join(d, "height.png"), h)
        bake.pack_orm(1.0, r, 0.0, os.path.join(d, "orm.png"))
        mean = img.to_srgb(img.to_lin(a).reshape(-1, 3).mean(0))
        entries[name] = {"name": name, "covers_m": [tile_m, tile_m], "px": 1024, "texels_per_m": 1024 / tile_m,
                         "files": {k: f"{name}/{k}.png" for k in ("albedo", "normal", "orm", "height")},
                         "mean_colour": "#%02X%02X%02X" % tuple(int(round(float(c) * 255)) for c in mean), "roughness_mean": info["roughness_mean"], "use": use,
                         "seam": info["seam_after"], "look": "photo", "source": SRC.format(name)}
        t = np.tile(img.resize(a, 512, 512, "box"), (2, 2, 1))
        img.save_jpg(wb.out("surfaces", f"{name}_tile2x2.jpg"), t, 85)
        print("surfaces:", name, json.dumps(info["seam_after"]), "rough", info["roughness_mean"])
    out = {"textures": list(entries.values())}
    os.makedirs(lib, exist_ok=True)
    with open(os.path.join(lib, "index.json"), "w", encoding="utf-8", newline="\n") as f:
        json.dump(out, f, indent=1)
    with open(wb.out("surfaces", "index.json"), "w", encoding="utf-8", newline="\n") as f:
        json.dump(out, f, indent=1)


main()
