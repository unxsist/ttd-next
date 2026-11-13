#!/usr/bin/env python3
"""Writes docs/art/review/flora/README.md: the hand-written review (readme_review.md, readme_engine.md in this folder)
with the triangle table filled in from the export sidecars in art/export/nature.

    python3 art/blender/flora/write_readme.py
"""
import glob
import json
import os

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.abspath(os.path.join(HERE, "..", "..", ".."))
EXP = os.path.join(ROOT, "art", "export", "nature")
OUT = os.path.join(ROOT, "docs", "art", "review", "flora", "README.md")

ORDER = ["tree_oak", "tree_willow", "tree_poplar", "tree_spruce", "tree_pine", "tree_lime", "tree_birch", "tree_beech", "tree_apple", "hedge", "bush",
         "grass", "flowers", "reeds", "lily", "rock"]


def side(name):
    p = os.path.join(EXP, name + ".json")
    return json.load(open(p)) if os.path.exists(p) else None


def flora_made(d):
    """Only sidecars this area wrote (the first set's files for rocks and the like are still in the folder)."""
    n = d.get("notes", "")
    return "cut to" in n or "photographed" in n or "orders of branching" in n or "Hawthorn hedgerow" in n or "gritstone" in n


def table():
    rows = []
    total_bytes = 0
    for f in sorted(glob.glob(os.path.join(EXP, "*.json")), key=lambda p: (next((i for i, o in enumerate(ORDER) if os.path.basename(p).startswith(o)), 99), p)):
        d = json.load(open(f))
        name = d["id"]
        if name.endswith(("_foliage", "_blossom")):
            continue
        if name.endswith("_wood"):
            base = name[:-5]
            fo, bl = side(base + "_foliage"), side(base + "_blossom")
            if not flora_made(d) or fo is None or not flora_made(fo):
                continue
            if bl is not None and not flora_made(bl):
                bl = None
            tot = d["tris"] + fo["tris"] + (bl["tris"] if bl else 0)
            mb = (d["bytes"] + fo["bytes"] + (bl["bytes"] if bl else 0)) / 1e6
            total_bytes += mb
            rows.append(f"| `{base}` | {d['tris']:,} | {fo['tris']:,} | {bl['tris'] if bl else 0:,} | **{tot:,}** | {fo.get('leaves') or 0:,} | {d.get('height', 0):.1f} | "
                        f"{d.get('crown_width', 0):.1f} | {mb:.0f} |")
        elif name.endswith("_collar"):
            continue
        elif name.startswith("rock_") and flora_made(d):         # a stone: its own triangles, and its land-only grass collar as "foliage"
            col = side(name + "_collar")
            mb = (d["bytes"] + (col["bytes"] if col else 0)) / 1e6
            total_bytes += mb
            b = d["bounds"]
            rows.append(f"| `{name}` (stone, collar) | {d['tris']:,} | {col['tris'] if col else 0:,} | | **{d['tris'] + (col['tris'] if col else 0):,}** | | {b['max'][2]:.2f} | "
                        f"{max(b['max'][0] - b['min'][0], b['max'][1] - b['min'][1]):.1f} | {mb:.0f} |")
        elif flora_made(d):
            mb = d["bytes"] / 1e6
            total_bytes += mb
            b = d["bounds"]
            rows.append(f"| `{name}` | | {d['tris']:,} | | **{d['tris']:,}** | | {b['max'][2]:.1f} | {max(b['max'][0] - b['min'][0], b['max'][1] - b['min'][1]):.1f} | {mb:.1f} |")
    head = ("| Asset | Wood | Foliage | Blossom | Triangles | Leaves | Height m | Width m | .glb MB |\n|---|---|---|---|---|---|---|---|---|\n")
    return head + "\n".join(rows) + f"\n\nAll flora exports together: {total_bytes:.0f} MB of `.glb` on the build PC."


def main():
    review = open(os.path.join(HERE, "readme_review.md")).read()
    engine = open(os.path.join(HERE, "readme_engine.md")).read()
    text = review.replace("<<TRIANGLES>>", table()).replace("<<ENGINE>>", engine)
    os.makedirs(os.path.dirname(OUT), exist_ok=True)
    with open(OUT, "w") as f:
        f.write(text)
    print(f"wrote {OUT}: {len(text.splitlines())} lines")


main()
