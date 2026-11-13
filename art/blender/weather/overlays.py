"""Builds the weathering overlay library: tiling masks (and colour) from the accepted GPT image overlays.

    tools/buildpc/bl.sh weather art/blender/weather/overlays.py [name ...] [--force] [--size=1024]

Runs under Blender's Python on the build PC (numpy only). For every art/2d/weather/<name>/ with an overlay.png and a meta.json:

    C:\\ttd\\weather\\overlays\\<name>\\mask.png     how much of the effect is there, 0..1 (1 = present), linear, tiling
    C:\\ttd\\weather\\overlays\\<name>\\color.png    colour overlays only (moss_lichen, rust): the effect's own colour, sRGB,
                                                   bled into the empty areas so mipmaps never pick up the card
    C:\\ttd\\weather\\overlays\\packed\\wx_*.png      the same masks packed by the size they cover, for the engine (see index)
    C:\\ttd\\weather\\overlays\\index.json           sizes, tiling, files, statistics, the packed layout
    art/out/weather/overlays/<name>_tile.jpg       the mask tiled (look at it), index.json (copied into art/2d/weather/)

Nothing here paints: it reads the dirt off its card, heals the seams (minimum-error cut, the method of
art/tools/world_textures.py), resizes and packs.
"""
import hashlib
import json
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(os.path.dirname(os.path.dirname(HERE)))
sys.path.insert(0, os.path.join(ROOT, "art", "blender"))
sys.path.insert(0, os.path.join(ROOT, "art", "tools"))

import numpy as np  # noqa: E402

import asset_textures as AT  # noqa: E402
from lib import img  # noqa: E402

VERSION = 4
SRC = os.path.join(ROOT, "art", "2d", "weather")
READY = ("accepted", "weak", "candidate")

PACKS = {   # file: (real size covered, channels r g b a)
    "wx_macro": (4.0, ("grunge_blotch", "puddle", None, None)),
    "wx_mid": (2.0, ("soot", "algae_damp", "water_stain", "cracks")),
    "wx_fine": (1.0, ("dust_speckle", "paint_chips", "oil_grease", "bird_droppings")),
    "wx_strip": (2.0, ("streaks_rain", "streaks_leak", "mud_splash", None)),
}
FADE = ("grunge_blotch", "soot", "algae_damp", "water_stain")   # soft, cloudy overlays: healed by a wide cross-fade (a cut shows in them)
PLATEAU = {"grunge_blotch": 93.0}        # percentile above which the mask is simply 1: no single dark core left to repeat
TOP = {"streaks_rain": 98.6, "cracks": 99.0, "water_stain": 99.0}    # the percentile that counts as fully present (default 99.7)
ANCHOR = {"mud_splash": "bottom"}       # which edge a strip is anchored to (the others hang from the top)
COLOUR_PACKS = {"wx_moss": "moss_lichen", "wx_rust": "rust"}     # rgb = colour (sRGB), a = mask


def read_mask(rgb, polarity, top_pct=99.7):
    """How much of the effect lies on the card at each pixel, 0..1, and (for colour overlays) its colour."""
    lin = img.to_lin(rgb)
    y = img.luma(lin)
    if polarity == "dark":
        card = float(np.percentile(y, 97.0))
        a = np.clip(1.0 - y / max(card, 1e-4), 0.0, 1.0)
        top = max(float(np.percentile(a, top_pct)), 0.12)
        return np.clip((a - 0.035) / (top - 0.035), 0.0, 1.0), None
    if polarity == "light":
        card = float(np.percentile(y, 3.0))
        white = max(float(np.percentile(y, 99.7)), card + 0.1)
        a = np.clip((y - card) / (white - card), 0.0, 1.0)
        return np.clip((a - 0.03) / 0.97, 0.0, 1.0), None
    # colour on a neutral grey card: whatever is not the card's grey
    card = np.median(rgb.reshape(-1, 3), 0)
    chroma = rgb.max(-1) - rgb.min(-1)
    dv = np.abs(img.luma(rgb) - float(img.luma(card[None, None, :])[0, 0]))
    d = np.sqrt((chroma * 1.6) ** 2 + dv ** 2)
    t = np.clip((d - 0.07) / (0.22 - 0.07), 0.0, 1.0)
    a = t * t * (3 - 2 * t)
    col = img.bleed(rgb, (a > 0.85).astype(np.float32))
    col = np.where(a[..., None] > 0.85, rgb, col)
    return a, col


def _fade_x(a, ov):
    """Makes `a` tile along x by cross-fading its right ov columns into its left ov columns, keeping the contrast (the sum is
    divided by the root of the squared weights, as in histogram-preserving blending). The method of world_textures.heal_fade."""
    w = a.shape[1]
    t = (np.arange(ov, dtype=np.float32) + 0.5) / ov
    t = (t * t * (3 - 2 * t))[None, :, None]
    mean = a.reshape(-1, a.shape[2]).mean(0)
    mix = mean + ((a[:, :ov] - mean) * t + (a[:, w - ov:] - mean) * (1 - t)) / np.sqrt(t * t + (1 - t) * (1 - t))
    return np.concatenate([mix, a[:, ov:w - ov]], 1)


def heal(a, tile, fade=False):
    """Makes it tile: both ways, or along x only for a strip. Any number of channels."""
    h, w = a.shape[:2]
    if fade:
        out = _fade_x(a, int(w * 0.2))
        out = _fade_x(out.transpose(1, 0, 2), int(h * 0.2)).transpose(1, 0, 2)
        return np.clip(AT.resize_periodic(out, w, h), 0.0, 1.0)
    if tile == "x":
        ov = int(w * 0.10)
        out = AT._seam_x(a, ov, cyclic=False)
        big = np.concatenate([out, out, out], 1)
        return img.resize(big, w * 3, h, "lanczos")[:, w:2 * w]
    return AT.heal(a, 0.10, "xy", keep_size=True)


def resize(a, size, tile):
    if a.shape[0] == size and a.shape[1] == size:
        return a
    if tile == "x":
        big = np.concatenate([a, a, a], 1)
        return img.resize(big, size * 3, size, "lanczos")[:, size:2 * size]
    return AT.resize_periodic(a, size, size)


def build(meta, src, size):
    rgb = img.load(src)[..., :3]
    n = min(rgb.shape[:2])
    rgb = rgb[(rgb.shape[0] - n) // 2:(rgb.shape[0] + n) // 2, (rgb.shape[1] - n) // 2:(rgb.shape[1] + n) // 2]
    a, col = read_mask(rgb, meta["polarity"], TOP.get(meta["name"], PLATEAU.get(meta["name"], 99.7)))
    stack = a[..., None] if col is None else np.concatenate([col, a[..., None]], -1)
    stack3 = np.repeat(stack, 3, -1) if stack.shape[-1] == 1 else stack
    before = AT.seam_score(stack3[..., :3] if col is None else np.repeat(a[..., None], 3, -1))
    healed = heal(stack3, meta["tile"], fade=meta["name"] in FADE)
    healed = np.clip(resize(healed, size, meta["tile"]), 0.0, 1.0)
    if col is None:
        mask, colour = healed[..., 0], None
    else:
        mask, colour = healed[..., 3], healed[..., :3]
    if meta["tile"] == "x":          # a strip must be empty at its far edge, or it would start again there
        v = np.linspace(0.0, 1.0, size, dtype=np.float32)[:, None]
        if meta.get("anchor", "top") == "bottom":
            mask = mask * np.clip(v / 0.08, 0.0, 1.0)
        else:
            mask = mask * np.clip((1.0 - v) / 0.08, 0.0, 1.0)
    after = AT.seam_score(np.repeat(mask[..., None], 3, -1))
    entry = {"name": meta["name"], "title": meta["title"], "use": meta["use"], "covers_m": [meta["covers_m"], meta["covers_m"]], "px": [size, size],
             "tile": meta["tile"], "anchor": meta.get("anchor") if meta["tile"] == "x" else None, "polarity": meta["polarity"],
             "files": {"mask": f"{meta['name']}/mask.png"},
             "mean": round(float(mask.mean()), 4), "p50": round(float(np.percentile(mask, 50)), 3), "p90": round(float(np.percentile(mask, 90)), 3),
             "covered": round(float((mask > 0.15).mean()), 3), "seam_before": before, "seam_after": after}
    if colour is not None:
        entry["files"]["color"] = f"{meta['name']}/color.png"
        w = mask[..., None]
        entry["mean_colour"] = [round(float(x), 3) for x in (img.to_lin(colour) * w).sum((0, 1)) / max(float(w.sum()), 1e-6)]
    return mask, colour, entry


def tile_view(mask, colour, tile, px=384):
    """The overlay as it lies over a mid-toned wall, tiled 3 x 2 (strips: 3 x 1 with a clean band below)."""
    base = np.array([0.62, 0.52, 0.42], np.float32)
    m = img.resize(mask, px, px, "box")
    if colour is not None:
        c = img.resize(colour, px, px, "box")
        one = base * (1 - m[..., None]) + c * m[..., None]
    else:
        one = base * (1 - 0.85 * m[..., None])
    row = np.tile(one, (1, 3, 1))
    if tile == "x":
        return row
    return np.tile(row, (2, 1, 1))


def main(argv):
    opt, names = AT._opts(argv)
    size = int(opt.get("size", "1024"))
    lib = os.path.join(os.environ.get("TTD_WEATHER", r"C:\ttd\weather"), "overlays")
    out = os.path.join(os.environ.get("TTD_OUT", os.path.join(ROOT, "art", "out", "weather")), "overlays")
    os.makedirs(lib, exist_ok=True)
    os.makedirs(out, exist_ok=True)
    every = sorted(n for n in os.listdir(SRC) if os.path.exists(os.path.join(SRC, n, "overlay.png")) and os.path.exists(os.path.join(SRC, n, "meta.json")))
    entries = {}
    masks = {}
    for nme in every:
        with open(os.path.join(SRC, nme, "meta.json")) as f:
            meta = json.load(f)
        if meta.get("status") == "todo":
            continue
        meta["anchor"] = ANCHOR.get(nme, "top")
        src = os.path.join(SRC, nme, "overlay.png")
        dst = os.path.join(lib, nme)
        hsh = hashlib.sha1(open(src, "rb").read())
        hsh.update(json.dumps([meta["polarity"], meta["tile"], meta["covers_m"], meta["anchor"], VERSION, size, meta["name"] in FADE, PLATEAU.get(meta["name"]), TOP.get(meta["name"])]).encode())
        dg = hsh.hexdigest()
        bj = os.path.join(dst, "build.json")
        old = None
        if os.path.exists(bj):
            with open(bj) as f:
                old = json.load(f)
        fresh = old is not None and old.get("digest") == dg and os.path.exists(os.path.join(dst, "mask.png"))
        if (not names or nme in names) and ("force" in opt or not fresh):
            mask, colour, entry = build(meta, src, size)
            os.makedirs(dst, exist_ok=True)
            img.save(os.path.join(dst, "mask.png"), mask)
            if colour is not None:
                img.save(os.path.join(dst, "color.png"), colour)
            with open(bj, "w", newline="\n") as f:
                json.dump({"digest": dg, "entry": entry}, f, indent=1)
            img.save_jpg(os.path.join(out, nme + "_tile.jpg"), tile_view(mask, colour, meta["tile"]), 86)
            print(f"built {nme}: mean {entry['mean']} covered {entry['covered']} seam {entry['seam_before']['score']} -> {entry['seam_after']['score']}")
        elif old is not None:
            entry = old["entry"]
        else:
            continue
        entry = dict(entry)
        entry["status"] = meta.get("status", "candidate")
        entry["notes"] = meta.get("notes", "")
        entries[nme] = entry
    # packed textures for the engine
    packed = {}
    pdir = os.path.join(lib, "packed")
    os.makedirs(pdir, exist_ok=True)

    def load_mask(n):
        if n not in masks:
            p = os.path.join(lib, n, "mask.png")
            masks[n] = img.load(p)[..., 0] if os.path.exists(p) else None
        return masks[n]

    for fname, (covers, chans) in PACKS.items():
        arrs = []
        for i, c in enumerate(chans):
            m = load_mask(c) if c else None
            arrs.append(m if m is not None else np.full((size, size), 1.0 if i == 3 else 0.0, np.float32))
        img.save(os.path.join(pdir, fname + ".png"), np.stack(arrs, -1))
        packed[fname] = {"file": f"packed/{fname}.png", "covers_m": covers, "srgb": False, "channels": dict(zip("rgba", chans))}
    for fname, c in COLOUR_PACKS.items():
        m = load_mask(c)
        cp = os.path.join(lib, c, "color.png")
        if m is None or not os.path.exists(cp):
            continue
        img.save(os.path.join(pdir, fname + ".png"), np.concatenate([img.load(cp)[..., :3], m[..., None]], -1))
        packed[fname] = {"file": f"packed/{fname}.png", "covers_m": entries[c]["covers_m"][0], "srgb": True, "channels": {"rgb": c + " colour", "a": c + " mask"}}
    head = {"library": "weather overlays", "version": VERSION, "root": lib,
            "note": "mask: 1 = the effect is present, linear. covers_m is the real size one tile covers. tile 'x': a strip that tiles sideways only; "
                    "anchor says which edge the effect hangs from (top) or stands on (bottom). packed: the same masks by channel, for the engine."}
    idx = dict(head, overlays=[entries[k] for k in sorted(entries)], packed=packed)
    for p in (os.path.join(lib, "index.json"), os.path.join(out, "index.json")):
        with open(p, "w", newline="\n") as f:
            json.dump(idx, f, indent=1)
    print(f"index: {len(entries)} overlays, {len(packed)} packed textures, in {lib}")


if __name__ == "__main__":
    main(sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else [])
