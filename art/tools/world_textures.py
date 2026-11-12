"""Builds the world texture library: every texture's game-ready maps from its accepted GPT image swatch.

    tools/buildpc/bl.sh world art/tools/world_textures.py                   everything (unchanged textures are skipped)
    tools/buildpc/bl.sh world art/tools/world_textures.py NAME ... [--force] [--sheet=LABEL[:a,b,c]] [--size=1024]

Runs under Blender's Python on the build PC (numpy only). For every art/2d/world/<name>/ that has an albedo.png and a meta.json
it writes into %TTD_TEXTURES%\\world\\<name>\\ (default C:\\ttd\\textures\\world\\<name>\\):

    albedo.png   base colour, sRGB: the swatch with its lighting flattened and its seams healed, 1024 x 1024, tiling
    normal.png   tangent-space normal, OpenGL convention (+Y up), linear
    orm.png      occlusion R, roughness G, metallic B, linear
    height.png   height, white is high, linear

and C:\\ttd\\textures\\world\\index.json (the accepted textures: real size covered per axis, files, scores), and into
art/out/world/ (pulled back to the small machine): index_all.json, <name>_tile3.jpg (the albedo tiled 3 x 3: look at it),
<name>_lit.jpg (2 x 2 under a raking light through the derived normal map), and with --sheet a labelled contact sheet.
`python3 art/tools/world_lib.py sync` then copies the index into art/2d/world/index.json and the scores into meta.json.

Nothing here paints: it flattens light, heals seams, resizes and derives maps from the generated image. The per-material
tuning (roughness range, normal strength, how the height is read, how the seams are healed) is the "derive" block of each
meta.json, which comes from the classes in art/tools/world_specs.py.
"""
import hashlib
import json
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(os.path.dirname(HERE))
sys.path.insert(0, HERE)
sys.path.insert(0, os.path.join(ROOT, "art", "blender"))

import numpy as np  # noqa: E402

import asset_textures as AT  # noqa: E402
from lib import img  # noqa: E402

VERSION = 5
WORLD = os.path.join(ROOT, "art", "2d", "world")
READY = ("accepted", "weak")


# ---------------------------------------------------------------- seams

def best_overlap(a, lo=0.05, hi=0.30, default=0.10, force=False):
    """The overlap (pixels, along x) at which the right edge of `a` best continues its left edge. For courses, rows and boards that is the
    overlap that leaves a whole number of periods, so the bond carries on across the seam; for an even random surface every overlap is as good
    as another and the default is returned. Returns (overlap, found a period)."""
    y = img.blur(img.luma(a), 1.5, wrap=False)
    w = y.shape[1]
    cands = np.arange(max(8, int(w * lo)), int(w * hi))
    errs = np.array([float(((y[:, w - ov:] - y[:, :ov]) ** 2).mean()) for ov in cands])
    best = float(errs.min())
    if force or best < 0.6 * float(np.median(errs)):
        good = cands[errs <= best * 1.15]
        return int(good.min()), True
    return int(w * default), False


def course_bounds(a):
    """The rows of the image where the horizontal joints of a coursed surface lie (brick, setts, ashlar, roof tiles): the peaks of the
    row-mean profile, dark or pale joints alike. Returns a sorted list of rows, or [] when no regular courses are found."""
    prof = img.blur(img.luma(a), 1.2, wrap=False).mean(1).astype(np.float64)
    h = len(prof)
    k = max(9, h // 10) | 1
    trend = np.convolve(np.pad(prof, k // 2, mode="reflect"), np.ones(k) / k, mode="valid")
    sig = prof - trend
    sd = sig.std()
    if sd < 1e-5:
        return []
    if ((sig / sd) ** 3).mean() < 0:  # thin dark lines on a lighter surface
        sig = -sig
    ac = np.correlate(sig, sig, mode="full")[h - 1:]
    lo = 8
    while lo < h // 3 and ac[lo] > ac[lo + 1]:  # walk down from the zero-lag peak
        lo += 1
    if lo >= h // 3:
        return []
    period = lo + int(np.argmax(ac[lo:h // 3]))
    order = np.argsort(-sig)
    taken = []
    thresh = sig.mean() + 0.6 * sd
    for i in order:
        if sig[i] < thresh:
            break
        if all(abs(int(i) - t) > 0.6 * period for t in taken):
            taken.append(int(i))
    taken.sort()
    return taken if len(taken) >= 3 else []


def _resize_x_periodic(b, w):
    big = np.concatenate([b, b, b], 1)
    return img.resize(big, w * 3, b.shape[0], "lanczos")[:, w:2 * w]


def heal_courses_x(a):
    """Makes a coursed surface tile along x course by course: every course is a row of blocks with its own joint positions, so each gets
    the overlap at which its own joints line up, and is then stretched a few percent to the common width. The courses meet in their bed
    joints, where nothing shows. Returns (image, overlaps) or (None, None) when no courses are found."""
    rows = course_bounds(a)
    if not rows:
        return None, None
    h, w = a.shape[:2]
    cuts = [0] + [r for r in rows if 6 < r < h - 6] + [h]
    bands, ovs = [], []
    for y0, y1 in zip(cuts[:-1], cuts[1:]):
        band = a[y0:y1]
        ov, _ = best_overlap(band, 0.04, 0.26, force=True)
        ov = max(ov, 20)
        bands.append(AT._seam_x(band, ov, cyclic=False))
        ovs.append(ov)
    wt = int(round(float(np.median([b.shape[1] for b in bands]))))
    return np.concatenate([_resize_x_periodic(b, wt) for b in bands], 0), ovs


def heal(a, mode):
    """Makes `a` tile. Returns (healed, info). "quilt": a tenth of each side overlaps along a minimum-error cut. "period": the same, with the
    overlap searched per axis so that structure lines up. "courses": along x every course is healed on its own (brick, setts, ashlar, tiles).
    "none": untouched."""
    h, w = a.shape[:2]
    if mode == "none":
        return a, {"mode": "none", "overlap_px": [0, 0], "periodic": [False, False]}
    out = None
    if mode == "courses":
        out, ovs = heal_courses_x(a)
        if out is not None:
            ovx, px = w - out.shape[1], True
        else:
            mode = "period"
    if out is None:
        if mode == "period":
            ovx, px = best_overlap(a)
        else:
            ovx, px = int(w * 0.10), False
        out = AT._seam_x(a, ovx, cyclic=False)
    t = out.transpose(1, 0, 2)
    if mode in ("period", "courses"):
        ovy, py = best_overlap(t)
    else:
        ovy, py = int(h * 0.10), False
    out = AT._seam_x(t, ovy, cyclic=True).transpose(1, 0, 2)
    return out, {"mode": mode, "overlap_px": [ovx, ovy], "periodic": [bool(px), bool(py)]}


# ---------------------------------------------------------------- colour

def _hex(s):
    s = s.lstrip("#")
    return np.array([int(s[i:i + 2], 16) / 255.0 for i in (0, 2, 4)], np.float32)


def to_hex(rgb):
    return "#" + "".join(f"{int(round(float(c) * 255)):02X}" for c in rgb)


def mean_colour(a):
    """The colour the texture averages to (in linear light, given as sRGB)."""
    return img.to_srgb(img.to_lin(a).reshape(-1, 3).mean(0))


def level(a, d):
    """Colour levelling, all optional: level_target (#hex) with level_amount (0..1) pulls the mean colour toward a target; level_sat scales
    the chroma; level_contrast scales the deviation from the mean; flatten = [radius, strength] is a second, smaller lighting flatten that
    calms blotches which would show as repetition."""
    if d.get("flatten"):
        r, s = d["flatten"]
        a = AT.delight(a, r, s, wrap=True)
    lin = img.to_lin(a)
    if d.get("level_target"):
        tgt = img.to_lin(_hex(d["level_target"]))
        mean = lin.reshape(-1, 3).mean(0)
        lin = lin * ((tgt / np.maximum(mean, 1e-4)) ** float(d.get("level_amount", 1.0)))
    if d.get("level_contrast"):
        mean = lin.reshape(-1, 3).mean(0)
        lin = mean + (lin - mean) * float(d["level_contrast"])
    if d.get("level_sat"):
        y = img.luma(lin)[..., None]
        lin = y + (lin - y) * float(d["level_sat"])
    return img.to_srgb(np.clip(lin, 0.0, 1.0))


# ---------------------------------------------------------------- maps

def height_map(a, mode, bands):
    """Height 0..1, white high. "luma": bright is high. "inv": dark is high. "sat": saturated is high (coloured brick over pale mortar).
    "direct": the image is already a height map."""
    if mode == "direct":
        y = img.blur(img.luma(a), 1.0)
        lo, hi = np.percentile(y, [0.2, 99.8])
        return np.clip((y - lo) / max(hi - lo, 1e-6), 0.0, 1.0)
    if mode == "sat":
        p = a.max(-1) - a.min(-1) + 0.35 * np.sqrt(np.maximum(img.luma(img.to_lin(a)), 0.0))
    else:
        p = np.sqrt(np.maximum(img.luma(img.to_lin(a)), 0.0))
        if mode == "inv":
            p = -p
    out = np.zeros_like(p)
    for lo, hi, wgt in AT.BANDS[bands]:
        band = img.blur(p, lo) - img.blur(p, hi)
        out += wgt * (band - band.mean()) / (band.std() + 1e-6)
    lo, hi = np.percentile(out, [0.5, 99.5])
    return np.clip((out - lo) / max(hi - lo, 1e-6), 0.0, 1.0)


def normal_map(h, rms):
    """A tangent-space normal map, OpenGL (+Y up the image), RGB 0..1, tiling. `rms` is the root-mean-square slope the surface gets (0.1 is
    nearly flat paint, 0.3 brick, 0.5 bark), so one number means the same relief on every texture whatever the contrast of its image."""
    hs = img.blur(h, 0.6)
    gx = (np.roll(hs, -1, 1) - np.roll(hs, 1, 1)) * 0.5
    gy = (np.roll(hs, -1, 0) - np.roll(hs, 1, 0)) * 0.5
    k = rms / max(float(np.sqrt((gx * gx + gy * gy).mean())), 1e-6)
    n = np.stack([-gx * k, gy * k, np.ones_like(h)], -1)
    n /= np.linalg.norm(n, axis=-1, keepdims=True)
    return n * 0.5 + 0.5


def occlusion(h, strength):
    """A weak cavity term: only what lies below its surroundings darkens."""
    if strength <= 0:
        return np.ones_like(h)
    cav = np.minimum(h - img.blur(h, 8.0), 0.0)
    return np.clip(1.0 + strength * 2.5 * cav, 0.35, 1.0)


def relight(a, nrm, elev_deg=32.0):
    """The albedo under a raking light from the upper left through the normal map: what the derived normals will do in the engine."""
    n = nrm * 2.0 - 1.0
    e = np.radians(elev_deg)
    L = np.array([-np.cos(e) * 0.7071, np.cos(e) * 0.7071, np.sin(e)], np.float32)
    shade = np.clip((n @ L) / L[2], 0.0, 2.0)
    return img.to_srgb(np.clip(img.to_lin(a) * (0.25 + 0.75 * shade[..., None]), 0.0, 1.0))


# ---------------------------------------------------------------- one texture

def build(meta, src, size):
    d = meta["derive"]
    rgb = img.load(src)[..., :3]
    n = min(rgb.shape[:2])
    rgb = rgb[(rgb.shape[0] - n) // 2:(rgb.shape[0] + n) // 2, (rgb.shape[1] - n) // 2:(rgb.shape[1] + n) // 2]
    if d["height"] == "direct":
        g = img.luma(rgb)
        rgb = np.stack([g, g, g], -1)
    cov = meta.get("covers_measured_m") or [meta["covers_m"], meta["covers_m"]]
    before = AT.seam_score(rgb)
    a = AT.delight(rgb, d["delight"], wrap=False) if d.get("delight") else rgb
    h0, w0 = a.shape[:2]
    a, hinfo = heal(a, d.get("heal", "quilt"))
    covers = [round(cov[0] * a.shape[1] / w0, 4), round(cov[1] * a.shape[0] / h0, 4)]
    if d.get("delight"):
        a = AT.delight(a, d["delight"], 0.8, wrap=True)
    a = level(a, d)
    if a.shape[0] != size or a.shape[1] != size:
        a = AT.resize_periodic(a, size, size)
    a = np.clip(a, 0.0, 1.0)
    after = AT.seam_score(a)
    h = height_map(a, d.get("height", "luma"), d.get("bands", "default"))
    nrm = normal_map(h, float(d.get("normal", 0.3)))
    if d["height"] == "direct":
        r = np.full_like(h, float(d["rough"][0]))
    else:
        r = AT.roughness_rules(a, h, *[float(x) for x in d["rough"]])
    orm = np.stack([occlusion(h, float(d.get("ao", 0.5))), r, np.full_like(h, float(d.get("metallic", 0.0)))], -1)
    rng = AT.albedo_range(a)
    nm = nrm.reshape(-1, 3).mean(0)
    entry = {"name": meta["name"], "title": meta["title"], "use": meta["use"], "class": meta["class"], "view": meta["view"], "batch": meta["batch"],
             "covers_m": covers, "px": [size, size], "texels_per_m": [round(size / covers[0], 1), round(size / covers[1], 1)],
             "files": {"albedo": f"{meta['name']}/albedo.png", "normal": f"{meta['name']}/normal.png", "orm": f"{meta['name']}/orm.png", "height": f"{meta['name']}/height.png"},
             "seam_before": before, "seam_after": after, "heal": hinfo, "mean_colour": to_hex(mean_colour(a)), "albedo_range": rng,
             "nominal_colour": meta.get("nominal_colour"), "roughness_mean": round(float(r.mean()), 3), "normal_rms_slope": float(d.get("normal", 0.3)), "normal_mean": [round(float(x), 3) for x in nm],
             "gates": {"seam_ok": bool(after["score"] < 1.3), "lowfreq_ok": bool(after["lowfreq"] < 0.02), "normal_ok": bool(np.abs(nm - [0.5, 0.5, 1.0]).max() < 0.15),
                       "albedo_ok": bool(rng["too_dark"] < 0.02 and (rng["too_bright"] < 0.02 or meta["class"] in ("snow", "heightmap")))}}
    return a, nrm, orm, h, entry


def digest(meta, src):
    hsh = hashlib.sha1()
    with open(src, "rb") as f:
        hsh.update(f.read())
    hsh.update(json.dumps([meta["derive"], meta.get("covers_measured_m"), meta["covers_m"], VERSION], sort_keys=True).encode())
    return hsh.hexdigest()


def tile(a, n, px):
    return np.tile(img.resize(a, px, px, "box"), (n, n, 1))


def contact_sheet(path, names, lib, cols=None, cell=384):
    """Each texture tiled 2 x 2 in a cell, labelled with its name and the size one tile covers."""
    cols = cols or min(5, len(names))
    rows = (len(names) + cols - 1) // cols
    pad, lab = 10, 26
    W, H = cols * (cell + pad) + pad, rows * (cell + lab + pad) + pad
    sheet = np.full((H, W, 3), 0.11, np.float32)
    for i, nme in enumerate(names):
        p = os.path.join(lib, nme, "albedo.png")
        if not os.path.exists(p):
            continue
        a = img.load(p)[..., :3]
        x, y = pad + (i % cols) * (cell + pad), pad + (i // cols) * (cell + lab + pad)
        img.paste(sheet, tile(a, 2, cell // 2), x, y)
        with open(os.path.join(lib, nme, "build.json")) as f:
            e = json.load(f)["entry"]
        c = e["covers_m"]
        size_s = f"{c[0]:.2f} M" if abs(c[0] - c[1]) < 0.005 else f"{c[0]:.2f} X {c[1]:.2f} M"
        img.text(sheet, x + 2, y + cell + 6, f"{nme}  {size_s}".upper(), scale=2, shadow=False)
    img.save_jpg(path, sheet, 82)
    return path


def main(argv):
    opt, names = AT._opts(argv)
    size = int(opt.get("size", "1024"))
    lib = os.path.join(os.environ.get("TTD_TEXTURES", r"C:\ttd\textures"), "world")
    out = os.environ.get("TTD_OUT", os.path.join(ROOT, "art", "out", "world"))
    os.makedirs(lib, exist_ok=True)
    os.makedirs(out, exist_ok=True)
    every = sorted(n for n in os.listdir(WORLD) if os.path.exists(os.path.join(WORLD, n, "albedo.png")) and os.path.exists(os.path.join(WORLD, n, "meta.json")))
    todo = [n for n in every if not names or n in names]
    entries = {}
    for nme in every:
        with open(os.path.join(WORLD, nme, "meta.json")) as f:
            meta = json.load(f)
        if meta.get("status") == "todo":  # rejected on the small machine: the image still lying in this workspace is the old one
            continue
        src = os.path.join(WORLD, nme, "albedo.png")
        dst = os.path.join(lib, nme)
        bj = os.path.join(dst, "build.json")
        dg = digest(meta, src)
        old = None
        if os.path.exists(bj):
            with open(bj) as f:
                old = json.load(f)
        fresh = old is not None and old.get("digest") == dg and old.get("size") == size and all(os.path.exists(os.path.join(dst, k + ".png")) for k in ("albedo", "normal", "orm", "height"))
        if nme in todo and ("force" in opt or not fresh):
            a, nrm, orm, h, entry = build(meta, src, size)
            os.makedirs(dst, exist_ok=True)
            img.save(os.path.join(dst, "albedo.png"), a)
            img.save(os.path.join(dst, "normal.png"), nrm)
            img.save(os.path.join(dst, "orm.png"), orm)
            img.save(os.path.join(dst, "height.png"), h)
            with open(bj, "w", newline="\n") as f:
                json.dump({"digest": dg, "size": size, "entry": entry}, f, indent=1)
            img.save_jpg(os.path.join(out, nme + "_tile3.jpg"), tile(a, 3, 384), 86)
            img.save_jpg(os.path.join(out, nme + "_lit.jpg"), tile(relight(a, nrm), 2, 512), 86)
            s0, s1 = entry["seam_before"], entry["seam_after"]
            print(f"built {nme}: seam {s0['score']} -> {s1['score']} lowfreq {s0['lowfreq']} -> {s1['lowfreq']} heal {entry['heal']} covers {entry['covers_m']} mean {entry['mean_colour']} (nominal {entry['nominal_colour']}) "
                  f"gates {entry['gates']}")
        elif old is not None:
            entry = old["entry"]
        else:
            continue
        entry = dict(entry)
        entry["status"] = meta.get("status", "candidate")
        entry["notes"] = meta.get("notes", "")
        entries[nme] = entry
    order = {}
    try:
        import world_specs
        order = {t["name"]: i for i, t in enumerate(world_specs.TEXTURES)}
    except Exception:
        pass
    ordered = sorted(entries.values(), key=lambda e: order.get(e["name"], 999))
    head = {"library": "world", "version": VERSION, "note": "covers_m is the real size one tile covers, [along U, along V]. albedo is sRGB; normal (OpenGL, +Y up), orm (occlusion R, roughness G, metallic B) and height are linear."}
    with open(os.path.join(lib, "index.json"), "w", newline="\n") as f:
        json.dump(dict(head, root=lib, textures=[e for e in ordered if e["status"] in READY]), f, indent=1)
    with open(os.path.join(out, "index.json"), "w", newline="\n") as f:
        json.dump(dict(head, root=lib, textures=ordered), f, indent=1)
    print(f"index: {sum(e['status'] in READY for e in ordered)} ready of {len(ordered)} built, in {lib}")
    if "sheet" in opt:
        label, _, lst = opt["sheet"].partition(":")
        sel = lst.split(",") if lst else [e["name"] for e in ordered if e["batch"] == label and e["status"] in READY]
        if sel:
            print("sheet", contact_sheet(os.path.join(out, f"sheet_{label}.jpg"), sel, lib))


if __name__ == "__main__":
    main(sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else [])
