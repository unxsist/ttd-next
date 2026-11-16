"""Sign atlases: the 2D GPT-image sheets (art/2d/pass5/town/<job>/<job>.png: fascias, enamel signs, ghost signs,
posters, items on flat #808080 with gaps) cut out and packed into one 2048 texture per era, plus a JSON of UV rectangles.

The atlas is derived from the sheets, so it is generated (art/work/town/, not committed) the first time mats asks for it
(mats._source("signs_1890"), any area: the town folder is on sys.path through mats). Builders then call rect(name, kind, i) or board(...) for the UVs of item i of a kind.
"""
import json
import os

import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.abspath(os.path.join(HERE, "..", "..", ".."))
SRC = os.path.join(ROOT, "art", "2d", "pass5", "town")
WORK = os.path.join(ROOT, "art", "work", "town")
SIZE = 2048
GUTTER = 6

# atlas -> [(kind, job, item count, target box in atlas pixels (w, h): each item is fitted inside, keeping its aspect)]
ATLASES = {
    "signs_1890": [("fascia", "fascias_1890a", 5, (1010, 126)), ("fascia", "fascias_1890b", 5, (1010, 126)),
                   ("ghost", "ghost_signs_1900", 4, (498, 332)), ("poster", "posters_1900", 6, (498, 249)),
                   ("enamel", "enamel_1900", 14, (180, 180))],
    "signs_1930": [("fascia", "fascias_1930", 5, (1010, 126)), ("poster", "posters_1930", 6, (400, 200)), ("enamel", "enamel_1930", 14, (180, 180))],
    "signs_1965": [("fascia", "fascias_1965", 5, (1010, 126)), ("mural", "murals", 4, (300, 450)), ("poster", "posters_1965", 6, (400, 200))],
    "signs_1995": [("fascia", "fascias_1995", 5, (1010, 126)), ("poster", "posters_1995", 6, (400, 200))],
    # the modern city (night 4): crown signs, high-street brands, the mall's name, tower-block names
    "signs_city": [("tower", "tower_tops", 8, (496, 99)), ("fascia", "fascias_modern_a", 5, (1010, 126)), ("fascia", "fascias_modern_b", 5, (1010, 126)),
                   ("mall", "mall_signs", 4, (1010, 144)), ("block", "block_names_60s", 8, (496, 83))],
    "signs_2045": [("fascia", "fascias_2045", 5, (1010, 126)), ("poster", "posters_2045", 6, (400, 200))],
    # what is seen behind and in front of shops: window displays (lit, no glass), market crates from above, painted works names
    "display_1890": [("window", "windows_1890", 8, (498, 332)), ("crate", "market_crates", 16, (248, 165)),
                     ("lettering", "industrial_lettering", 4, (1010, 126)), ("lettering", "industrial_lettering_b", 4, (1010, 126)),
                     ("pubsign", "pub_signs", 8, (180, 240))],
}
VERSION = 7

_META = {}


def _items(job, count):
    """The items of a sheet, in reading order: [rgb array] cropped tight to each item."""
    from lib import img
    path = os.path.join(SRC, job, job + ".png")
    a = np.clip(img.load(path)[..., :3], 0, 1)      # sRGB values as stored: the atlas is written back as they are
    d = np.abs(a - np.array([0.502, 0.502, 0.502], np.float32)).max(-1)
    mask = d > 0.07
    mask = img.fill_holes(img.dilate(mask, 2))
    comps, _ = img.components(mask, min_area=int(0.002 * mask.size))
    comps = comps[:count]
    if len(comps) < count:
        print(f"signs: {job}: found {len(comps)} items, expected {count}")
    H = a.shape[0]
    rows = sorted(comps, key=lambda c: (c["rect"][1] + c["rect"][3]) / 2)
    # group into rows by vertical centre, then left to right
    out, cur, cy = [], [], None
    for c in rows:
        y = (c["rect"][1] + c["rect"][3]) / 2
        if cy is not None and abs(y - cy) > 0.06 * H:
            out += sorted(cur, key=lambda q: q["rect"][0])
            cur = []
        cur.append(c)
        cy = y if cy is None else (cy * (len(cur) - 1) + y) / len(cur)
    out += sorted(cur, key=lambda q: q["rect"][0])
    crops = []
    for c in out:
        x0, y0, x1, y1 = c["rect"]
        k = 3          # trim the dilation and the anti-aliased rim against the grey
        crops.append(a[y0 + k:y1 - k, x0 + k:x1 - k])
    return crops


def build(name):
    """Packs the atlas. Returns the PNG path."""
    from lib import img
    os.makedirs(WORK, exist_ok=True)
    png, js = os.path.join(WORK, name + ".png"), os.path.join(WORK, name + ".json")
    srcs = [os.path.join(SRC, job, job + ".png") for (_k, job, _n, _b) in ATLASES[name]]
    key = f"v{VERSION}:" + ";".join(f"{os.path.basename(p)}:{os.path.getsize(p)}" for p in srcs if os.path.exists(p))
    if os.path.exists(png) and os.path.exists(js):
        with open(js) as f:
            if json.load(f).get("key") == key:
                return png
    atlas = np.zeros((SIZE, SIZE, 3), np.float32)
    atlas[...] = (0.3, 0.28, 0.26)
    meta = {"key": key, "items": {}}
    x = y = 0
    row_h = 0
    prev = None
    for (kind, job, n, (bw, bh)) in ATLASES[name]:
        if prev is not None and kind != prev:       # a new kind starts a new row; sheets of one kind share rows
            x, y, row_h = 0, y + row_h, 0
        prev = kind
        if not os.path.exists(os.path.join(SRC, job, job + ".png")):
            print(f"signs: {name}: {job} missing, skipped")
            continue
        for crop in _items(job, n):
            h, w = crop.shape[:2]
            s = min(bw / w, bh / h)
            tw, th = max(8, int(w * s)), max(8, int(h * s))
            if x + tw + 2 * GUTTER > SIZE:
                x, y, row_h = 0, y + row_h, 0
            if y + th + 2 * GUTTER > SIZE:
                print(f"signs: {name}: atlas full at {kind} {job}")
                break
            r = img.resize(crop, tw, th, "lanczos")
            pad = np.pad(r, ((GUTTER, GUTTER), (GUTTER, GUTTER), (0, 0)), mode="edge")
            atlas[y:y + th + 2 * GUTTER, x:x + tw + 2 * GUTTER] = pad
            px0, py0 = x + GUTTER, y + GUTTER
            # UVs: u left to right, v from the bottom (Blender), half-texel inside the item
            u0, u1 = (px0 + 0.5) / SIZE, (px0 + tw - 0.5) / SIZE
            v1, v0 = 1.0 - (py0 + 0.5) / SIZE, 1.0 - (py0 + th - 0.5) / SIZE
            meta["items"].setdefault(kind, []).append({"job": job, "uv": [u0, v0, u1, v1], "aspect": round(w / h, 4)})
            x += tw + 2 * GUTTER
            row_h = max(row_h, th + 2 * GUTTER)
    img.save(png, np.clip(atlas, 0, 1))
    with open(js, "w") as f:
        json.dump(meta, f, indent=1)
    print(f"signs: {name}: " + ", ".join(f"{k} {len(v)}" for k, v in meta["items"].items()))
    _META.pop(name, None)
    return png


def meta(name):
    if name not in _META:
        with open(os.path.join(WORK, name + ".json")) as f:
            _META[name] = json.load(f)
    return _META[name]


def items(name, kind):
    try:
        return meta(name)["items"].get(kind, [])
    except FileNotFoundError:
        return []


def board(g, name, kind, i, cx, y, z0, h, w=None, slot=None, fit="height"):
    """A flat sign facing -Y at depth y: item i (wrapped) of a kind, centred on cx, its foot at z0, h tall (and as wide as
    its aspect makes it, or w). Returns the width used, or 0 when the atlas has no such item (then nothing is added)."""
    its = items(name, kind)
    if not its:
        return 0.0
    it = its[i % len(its)]
    u0, v0, u1, v1 = it["uv"]
    w = w or h * it["aspect"]
    x0, x1 = cx - w / 2, cx + w / 2
    g.add([(x0, y, z0), (x1, y, z0), (x1, y, z0 + h), (x0, y, z0 + h)], [(0, 1, 2, 3)], slot or ("m_" + name), (1.0, 1.0, 1.0),
          uv=[(u0, v0), (u1, v0), (u1, v1), (u0, v1)])
    return w
