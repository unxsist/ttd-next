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
<name>_lit.jpg (2 x 2 under a raking light through the derived normal map), <name>_seam.jpg (the seams at full size, as a cross through
the middle of the crop), and with --sheet a labelled contact sheet.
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

VERSION = 16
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


def heal_bands_x(a, cuts, lo, hi):
    """Heals every band of rows cuts[i]..cuts[i+1] along x with its own overlap (searched between lo and hi, as fractions of the width),
    then stretches the bands to their common width. The bands meet in bed joints, where nothing shows."""
    bands = []
    for y0, y1 in zip(cuts[:-1], cuts[1:]):
        band = a[y0:y1]
        ov, _ = best_overlap(band, lo, hi, force=True)
        bands.append(AT._seam_x(band, max(ov, 20), cyclic=False))
    wt = int(round(float(np.median([b.shape[1] for b in bands]))))
    return np.concatenate([_resize_x_periodic(b, wt) for b in bands], 0)


def band_joints(band):
    """The columns where the cross joints of one course lie: thin lines, darker or paler than the blocks, that run the height of the band."""
    core = band[3:-3] if band.shape[0] > 14 else band
    prof = img.blur(img.luma(core), 1.0, wrap=False).mean(0).astype(np.float64)
    w = len(prof)
    k = max(9, w // 16) | 1
    sig = prof - np.convolve(np.pad(prof, k // 2, mode="reflect"), np.ones(k) / k, mode="valid")
    sd = sig.std()
    if sd < 1e-6:
        return []
    if ((sig / sd) ** 3).mean() < 0:
        sig = -sig
    taken = []
    for i in np.argsort(-sig):
        if sig[i] < 2.0 * sd:
            break
        if all(abs(int(i) - t) > 12 for t in taken):
            taken.append(int(i))
    return sorted(taken)


def _transplant_joint(band, j, r=7):
    """Makes one course tile along x by setting one of its own cross joints (the strip around column j) on its wrap-around edge: the two
    blocks the image border cut through become two shorter blocks with a real joint between them."""
    w = band.shape[1]
    j = int(np.clip(j, r, w - r - 1))
    strip = band[:, j - r:j + r + 1]
    out = band.copy()
    fade = np.clip((r - np.arange(r + 1)) / 3.0, 0.0, 1.0)[None, :, None]  # 1 at the joint centre, 0 at the strip's outer edge
    out[:, :r + 1] = strip[:, r:] * fade + out[:, :r + 1] * (1 - fade)
    fl = fade[:, :0:-1]
    out[:, w - r:] = strip[:, :r] * fl + out[:, w - r:] * (1 - fl)
    return out


def _circ_gap(xs, ys, W):
    """The smallest distance, round the tile, between any joint in xs and any in ys."""
    if not xs or not ys:
        return W
    d = np.abs(np.asarray(xs, np.float64)[:, None] - np.asarray(ys, np.float64)[None, :])
    return float(np.minimum(d, W - d).min())


def heal_bands_joints(a, cuts):
    """Makes every course of a coursed surface tile along x without cutting a block and without leaving a sliver. A course is cropped so
    that its seam lies in one of its own cross joints: from joint to joint, or from a joint to the image border, where the block the border
    cut through simply becomes a shorter block (allowed when at least `least` of it is left). A course with no joint at all gets one set on
    its edge (_transplant_joint). All courses are then stretched to a common width W, chosen to keep as much of the image as possible at as
    little stretch as possible (blocks of random length hide a stretch of a fifth: it only changes how long they are), and each is shifted
    so that its joints stay clear of the joints of the course above. Returns (image, worst stretch) or (None, None)."""
    h, w = a.shape[:2]
    half = 4                                     # half the width of a joint, kept whole on the side where the crop ends in one
    bands = [a[y0:y1] for y0, y1 in zip(cuts[:-1], cuts[1:])]
    joints = [band_joints(b) for b in bands]
    gaps = [b - a_ for js in joints for a_, b in zip(js[:-1], js[1:])]
    least = max(20.0, 0.45 * float(np.median(gaps))) if gaps else 0.25 * w
    spans = []
    for js in joints:
        sp = [(ja, jb) for i, ja in enumerate(js) for jb in js[i + 1:]]
        sp += [(ja - half, w) for ja in js if ja >= half and w - js[-1] >= least]
        sp += [(0, jb + half) for jb in js if jb + half <= w and js[0] >= least]
        sp = [(x0, x1) for x0, x1 in sp if x1 - x0 >= 0.5 * w]
        spans.append(sp or [(0, w)])             # nothing usable: keep it whole and transplant a joint
    best = None
    for W in sorted({x1 - x0 for sp in spans for x0, x1 in sp}, reverse=True):
        cost = max(min(abs((x1 - x0) - W) / W for x0, x1 in sp) for sp in spans)
        if cost <= 0.28 and (best is None or W / w - 2.0 * cost > best[2]):
            best = (cost, W, W / w - 2.0 * cost)
    if best is None:
        return None, None
    cost, W = best[:2]
    made = []
    for b, js, sp in zip(bands, joints, spans):
        x0, x1 = min(sp, key=lambda q: (abs((q[1] - q[0]) - W), -(q[1] - q[0])))
        t = b[:, x0:x1]
        if (x0, x1) == (0, w) and not (js and (js[0] < 2 or js[-1] > w - 3)):
            if js:
                prof = np.abs(img.luma(b).mean(0) - img.luma(b).mean())
                t = _transplant_joint(b, max(js, key=lambda x: prof[x]))
            else:
                ov, _ = best_overlap(b, 0.04, 0.26, force=True)
                t = AT._seam_x(b, max(ov, 20), cyclic=False)
        k = W / t.shape[1]
        pos = [0.0] + [(x - x0) * k for x in js if x0 + 14 < x < x1 - 14]
        t = _resize_x_periodic(t, W) if t.shape[1] != W else t
        made.append((t, pos))
    out, prev, first = [], None, None
    for n, (t, pos) in enumerate(made):
        offs = [0] if prev is None else [int(round(i * W / 48.0)) for i in range(48)]
        last = n == len(made) - 1 and first is not None

        def clear(o):
            mine = [(x + o) % W for x in pos]
            g = _circ_gap(mine, prev, W) if prev is not None else W
            return min(g, _circ_gap(mine, first, W)) if last else g

        o = max(offs, key=clear)
        prev = [(x + o) % W for x in pos]
        if first is None:
            first = prev
        out.append(np.roll(t, o, axis=1))
    return np.concatenate(out, 0), round(float(cost), 3)


def heal_courses(a):
    """Makes a coursed surface of random-length blocks tile (setts, ashlar, flagstones). Along y it is cropped from one bed joint to another,
    so the seam lies inside a mortar line and no block is cut. Along x every course is a row of blocks with its own joint positions: each is
    cropped from joint to joint (heal_bands_joints), or, when the joints cannot be found, overlapped where its own joints line up.
    Returns (image, info) or (None, None) when no courses are found."""
    rows = course_bounds(a)
    if len(rows) < 3:
        return None, None
    h, w = a.shape[:2]
    a = a[rows[0]:rows[-1]]
    cuts = [r - rows[0] for r in rows]
    out, stretch = heal_bands_joints(a, cuts)
    how = "joints"
    if out is None:
        out, how = heal_bands_x(a, cuts, 0.04, 0.26), "overlap"
    return out, {"mode": "courses", "x": how, "stretch": stretch, "overlap_px": [w - out.shape[1], h - out.shape[0]], "periodic": [True, True], "courses": len(rows) - 1}


def seam_rank(a):
    """Where the wrap-around edges rank among all neighbouring columns and rows of the image, 0..1 (the larger of the two). A coursed surface
    is full of hard joint lines, so its seam may be as strong as a joint and still be invisible: it only shows when it is stronger than
    nearly every line already in the image."""
    y = img.luma(a)
    dx = np.abs(y[:, 1:] - y[:, :-1]).mean(0)
    dy = np.abs(y[1:] - y[:-1]).mean(1)
    wx = float(np.abs(y[:, 0] - y[:, -1]).mean())
    wy = float(np.abs(y[0] - y[-1]).mean())
    return round(max(float((dx < wx).mean()), float((dy < wy).mean())), 3)


def _fade_x(a, ov):
    """Makes `a` tile along x by cross-fading its right ov columns into its left ov columns, keeping the contrast (the plain average of two
    unrelated pieces is flatter than either; the sum is divided by the root of the squared weights, as in histogram-preserving blending)."""
    w = a.shape[1]
    t = (np.arange(ov, dtype=np.float32) + 0.5) / ov
    t = (t * t * (3 - 2 * t))[None, :, None]
    mean = a.reshape(-1, a.shape[2]).mean(0)
    mix = mean + ((a[:, :ov] - mean) * t + (a[:, w - ov:] - mean) * (1 - t)) / np.sqrt(t * t + (1 - t) * (1 - t))
    return np.concatenate([mix, a[:, ov:w - ov]], 1)


def heal_fade(a, frac=0.22):
    """For smooth surfaces with no edges to hide a cut in (a water height map): a wide cross-fade on both axes."""
    h, w = a.shape[:2]
    out = _fade_x(a, int(w * frac))
    out = _fade_x(out.transpose(1, 0, 2), int(h * frac)).transpose(1, 0, 2)
    return out, {"mode": "fade", "overlap_px": [int(w * frac), int(h * frac)], "periodic": [False, False]}


def heal(a, mode, feather_y=2.0, axes="xy"):
    """Makes `a` tile. Returns (healed, info). "quilt": a tenth of each side overlaps along a minimum-error cut. "period": the same, with the
    overlap searched per axis so that structure lines up. "courses" (setts, ashlar, flagstones) and "tiles" (roof tiles, slates): cropped from course edge to course
    edge, see heal_courses and below. "none": untouched."""
    h, w = a.shape[:2]
    if mode == "none":
        return a, {"mode": "none", "overlap_px": [0, 0], "periodic": [False, False]}
    if mode == "fade":
        return heal_fade(a)
    if axes == "y":  # a strip that only repeats along its length (a lane): the left and right edges stay as they are
        ov = int(h * 0.10)
        out = AT._seam_x(a.transpose(1, 0, 2), ov, cyclic=False, feather=feather_y).transpose(1, 0, 2)
        return out, {"mode": "quilt", "axes": "y", "overlap_px": [0, ov], "periodic": [False, False]}
    if mode == "courses":
        out, info = heal_courses(a)
        if out is not None:
            return out, info
        mode = "period"
    out = None
    if mode == "tiles":
        # roof tiles and slates: courses of equal pieces, each course offset by half a piece. Along y it is cropped from one course edge to
        # another, an even number of courses apart, so the half offset carries on and no piece is cut; along x the pieces share one period.
        rows = course_bounds(a)
        k = (len(rows) - 1) // 2 * 2
        if k >= 2:
            a2 = a[rows[0]:rows[k]]
            ovx, px = best_overlap(a2)
            if px:
                out = AT._seam_x(a2, ovx, cyclic=False)
            else:
                g, _ = best_overlap(a2, force=True)
                out = heal_bands_x(a2, [r - rows[0] for r in rows[:k + 1]], max(0.03, (g - 45) / w), (g + 45) / w)
            return out, {"mode": "tiles", "overlap_px": [w - out.shape[1], h - out.shape[0]], "periodic": [True, True], "courses": k}
        mode = "period"
    bricks = mode == "bricks"
    if bricks:
        mode = "period"
    if mode == "period":
        ovx, px = best_overlap(a)
        rows = [r for r in course_bounds(a) if 6 < r < h - 6] if bricks and not px else []
        if len(rows) >= 3:
            # courses of hand-made, unevenly long bricks have no single period: heal each course on its own, all near the overlap that suits
            # the whole image best, so no course is stretched by more than a few percent
            g, _ = best_overlap(a, force=True)
            out = heal_bands_x(a, [0] + rows + [h], max(0.03, (g - 45) / w), (g + 45) / w)
            ovx, px = w - out.shape[1], True
    else:
        ovx, px = int(w * 0.10), False
    if out is None:
        out = AT._seam_x(a, ovx, cyclic=False)
    t = out.transpose(1, 0, 2)
    if mode == "period":
        ovy, py = best_overlap(t)
    else:
        ovy, py = int(h * 0.10), False
    # feather_y: grain, reed and brush marks that run along V cannot line up across the top and bottom edge; a wide feather lets the
    # lines fade into one another there, as grain does, instead of stepping
    out = AT._seam_x(t, ovy, cyclic=True, feather=feather_y).transpose(1, 0, 2)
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
    """Colour levelling, all optional: exposure (a gain in linear light: brightness only); level_target (#hex) with level_amount (0..1) pulls the mean colour toward a target; level_sat scales
    the chroma; level_contrast scales the deviation from the mean; flatten = [radius, strength] is a second, smaller lighting flatten that
    calms blotches which would show as repetition."""
    if d.get("flatten"):
        r, s = d["flatten"]
        a = AT.delight(a, r, s, wrap=True)
    lin = img.to_lin(a)
    if d.get("exposure"):  # a plain gain in linear light, as a camera's exposure: brightness only, hue and saturation untouched
        lin = lin * float(d["exposure"])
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


# ---------------------------------------------------------------- generated depth maps

def _edges(y):
    """Where the lines and edges of a greyscale image are, whatever their sign (a joint may be pale in the photograph and dark in the depth
    map): the size of a band-pass, zero mean and unit spread. A thin line answers at its centre, so two images of the same joints agree at
    one shift only (plain gradient strength answers on both sides of a joint and matches one joint-width off as well)."""
    e = np.abs(img.blur(y, 1.2, wrap=False) - img.blur(y, 5.0, wrap=False))
    return (e - e.mean()) / (e.std() + 1e-9)


def depth_alignment(rgb, depth, reach=14):
    """Does a generated depth map lie on the photograph it was made from? The edges of the two are laid over each other: `match` is their
    correlation at the best shift within `reach` pixels (1 = the same edges, 0 = unrelated), `shift` that shift (dx, dy), `blocks` the lowest
    correlation of the nine parts of the frame (a map that fits in one corner and drifts in another fails there)."""
    ea, ed = _edges(img.luma(rgb)), _edges(depth)
    h, w = ea.shape
    xc = np.fft.irfft2(np.fft.rfft2(ea) * np.conj(np.fft.rfft2(ed)), s=(h, w)) / float(h * w)
    best = (-1.0, 0, 0)
    for dy in range(-reach, reach + 1):
        for dx in range(-reach, reach + 1):
            v = float(xc[dy % h, dx % w])
            if v > best[0]:
                best = (v, dx, dy)
    v, dx, dy = best
    moved = np.roll(ed, (dy, dx), (0, 1))
    blocks = []
    for by in range(3):
        for bx in range(3):
            a_ = ea[by * h // 3:(by + 1) * h // 3, bx * w // 3:(bx + 1) * w // 3]
            d_ = moved[by * h // 3:(by + 1) * h // 3, bx * w // 3:(bx + 1) * w // 3]
            blocks.append(float(((a_ - a_.mean()) * (d_ - d_.mean())).mean() / (a_.std() * d_.std() + 1e-9)))
    return {"match": round(v, 3), "shift": [int(dx), int(dy)], "blocks": round(min(blocks), 3), "unshifted": round(float(xc[0, 0]), 3)}


def load_depth(path, shape):
    """The generated depth map as one channel 0..1 at the photograph's size."""
    g = img.luma(img.load(path)[..., :3])
    n = min(g.shape[:2])
    g = g[(g.shape[0] - n) // 2:(g.shape[0] + n) // 2, (g.shape[1] - n) // 2:(g.shape[1] + n) // 2]
    if g.shape != tuple(shape):
        g = img.resize(g[..., None], shape[1], shape[0], "lanczos")[..., 0]
    return np.clip(g, 0.0, 1.0)


def depth_height(a, g, micro):
    """Height from the generated depth map (the big relief: joints, laps, ridges), with a little of the photograph's finest detail on top
    (the grit a depth map drawn by an image model leaves out)."""
    g = img.blur(g, 0.8)
    lo, hi = np.percentile(g, [0.5, 99.5])
    h = np.clip((g - lo) / max(hi - lo, 1e-6), 0.0, 1.0)
    if micro > 0:
        p = np.sqrt(np.maximum(img.luma(img.to_lin(a)), 0.0))
        fine = img.blur(p, 0.7) - img.blur(p, 3.0)
        h = np.clip(h + micro * fine / (fine.std() + 1e-6), 0.0, 1.0)
    return h


def overlay_check(rgb, depth, shift):
    """The photograph in grey with the depth map's edges in red over it: where the red lines sit in the joints, the map is aligned."""
    y = img.luma(rgb)
    e = np.clip(_edges(np.roll(depth, (shift[1], shift[0]), (0, 1))) * 0.5, 0.0, 1.0)
    return np.stack([np.clip(y * 0.75 + e, 0, 1), y * 0.75 * (1 - e), y * 0.75 * (1 - e)], -1)


def rows_across(a):
    """How many rows (drill rows, furrows) cross a tile whose rows run up the image: the strongest harmonic of its column-mean profile."""
    prof = img.luma(a).mean(0).astype(np.float64)
    spec = np.abs(np.fft.rfft(prof - prof.mean()))
    return int(3 + np.argmax(spec[3:160]))


def resize_periodic(a, w, h, block=96):
    """Lanczos resize of a tileable image that keeps it tiling: the same result as asset_textures.resize_periodic (a 3 x 3 repeat resized,
    the middle kept), but one channel, one axis and a block of rows or columns at a time, in a few tens of megabytes. The repeat in one go
    needs 2.5 GB, and the build PC is shared: on 2026-11-13 a build died for want of 300 MB."""
    out = []
    for c in range(a.shape[2]):
        x = a[..., c:c + 1]
        x = np.concatenate([img.resize(np.concatenate([b, b, b], 1), w * 3, b.shape[0], "lanczos")[:, w:2 * w]
                            for b in (x[r:r + block] for r in range(0, x.shape[0], block))], 0)
        x = np.concatenate([img.resize(np.concatenate([b, b, b], 0), b.shape[1], h * 3, "lanczos")[h:2 * h]
                            for b in (x[:, r:r + block] for r in range(0, x.shape[1], block))], 1)
        out.append(x[..., 0])
    return np.stack(out, -1)


# ---------------------------------------------------------------- one texture

def build(meta, src, size, out=None):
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
    # a generated depth map (height_src.png) rides through the seam healing as a fourth channel, so it is cut exactly where the photograph is
    hmode, depth_info = d.get("height", "luma"), None
    dsrc = os.path.join(os.path.dirname(src), "height_src.png")
    if hmode == "depth":
        hmode = d.get("height_fallback", "luma")
        if hmode == "depth":
            hmode = "luma"
        if os.path.exists(dsrc):
            g = load_depth(dsrc, a.shape[:2])
            depth_info = depth_alignment(a, g)
            # an unrelated map scores about 0.03. One that lines up scores from 0.15 (a lichened rubble wall: the photograph is full of
            # edges the map rightly has not) through 0.28 (speckled setts) and 0.4 to 0.5 (brick, tiles, slate) to 0.7 (plain flags), and
            # about as much in every ninth of the frame; a map that drifts fails in the ninths. The number is a guard: every map that
            # passed was also looked at as an overlay (<name>_depthfit.jpg) before its texture was accepted.
            ok = depth_info["match"] >= float(d.get("depth_min", 0.12)) and depth_info["blocks"] >= max(0.06, 0.5 * depth_info["match"])
            depth_info["used"] = bool(ok or d.get("depth_force"))
            if out:
                img.save_jpg(os.path.join(out, meta["name"] + "_depthfit.jpg"), img.resize(overlay_check(a, g, depth_info["shift"]), 1000, 1000, "box"), 86)
            if depth_info["used"]:
                g = np.roll(g, (depth_info["shift"][1], depth_info["shift"][0]), (0, 1))
                a = np.concatenate([a, g[..., None]], -1)
                hmode = "depth"
    h0, w0 = a.shape[:2]
    a, hinfo = heal(a, d.get("heal", "quilt"), float(d.get("feather_y", 2.0)), d.get("axes", "xy"))
    covers = [round(cov[0] * a.shape[1] / w0, 4), round(cov[1] * a.shape[0] / h0, 4)]
    g = None
    if a.shape[2] == 4:
        a, g = a[..., :3], a[..., 3]
    if d.get("delight"):
        a = AT.delight(a, d["delight"], 0.8, wrap=True)
    a = level(a, d)
    if a.shape[0] != size or a.shape[1] != size:
        a = resize_periodic(a, size, size)
        if g is not None:
            g = resize_periodic(g[..., None], size, size)[..., 0]
    a = np.clip(a, 0.0, 1.0)
    after = AT.seam_score(a)
    after["rank"] = seam_rank(a)
    if d.get("axes") == "y":
        after["score"] = after["y"]  # only the top and bottom edges have to meet
    if hinfo["mode"] in ("courses", "tiles"):
        after["note"] = "the seams lie in joint lines by construction, so the score reads high; checked by eye"
    if g is not None:
        h = depth_height(a, g, float(d.get("depth_micro", 0.05)))
    else:
        h = height_map(a, hmode, d.get("bands", "default"))
    nrm = normal_map(h, float(d.get("normal", 0.3)))
    if d["height"] == "direct":
        r = np.full_like(h, float(d["rough"][0]))
    else:
        r = AT.roughness_rules(a, h, *[float(x) for x in d["rough"]])
    orm = np.stack([occlusion(h, float(d.get("ao", 0.5))), r, np.full_like(h, float(d.get("metallic", 0.0)))], -1)
    rng = AT.albedo_range(a)
    nm = nrm.reshape(-1, 3).mean(0)
    rows = rows_across(a) if d.get("rows") else None
    entry = {"name": meta["name"], "title": meta["title"], "use": meta["use"], "class": meta["class"], "view": meta["view"], "batch": meta["batch"],
             "covers_m": covers, "tiles": "v" if d.get("axes") == "y" else "uv", "look": meta.get("look", "clean"), "px": [size, size], "texels_per_m": [round(size / covers[0], 1), round(size / covers[1], 1)],
             "files": {"albedo": f"{meta['name']}/albedo.png", "normal": f"{meta['name']}/normal.png", "orm": f"{meta['name']}/orm.png", "height": f"{meta['name']}/height.png"},
             "seam_before": before, "seam_after": after, "heal": hinfo, "mean_colour": to_hex(mean_colour(a)), "albedo_range": rng,
             "rows_across": rows, "height_from": {"depth": "depth map", "luma": "brightness", "inv": "brightness, inverted", "sat": "saturation", "direct": "the image is a height map"}[hmode], "depth_fit": depth_info,
             "nominal_colour": meta.get("nominal_colour"), "roughness_mean": round(float(r.mean()), 3), "normal_rms_slope": float(d.get("normal", 0.3)), "normal_mean": [round(float(x), 3) for x in nm],
             "gates": {"seam_ok": bool(after["score"] < 1.3 or after["rank"] < 0.95 or (hinfo["mode"] == "period" and after["rank"] < 0.985) or hinfo["mode"] in ("courses", "tiles")), "lowfreq_ok": bool(after["lowfreq"] < 0.02), "normal_ok": bool(np.abs(nm - [0.5, 0.5, 1.0]).max() < 0.15),
                       "albedo_ok": bool((rng["too_dark"] < 0.02 or meta["class"] in ("coal", "heightmap")) and (rng["too_bright"] < 0.02 or meta["class"] in ("snow", "heightmap")))}}
    return a, nrm, orm, h, entry


def digest(meta, src):
    hsh = hashlib.sha1()
    with open(src, "rb") as f:
        hsh.update(f.read())
    dsrc = os.path.join(os.path.dirname(src), "height_src.png")
    if os.path.exists(dsrc):
        with open(dsrc, "rb") as f:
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
        size_s = f"{c[0]:.2f} M" if abs(c[0] - c[1]) < 0.005 else f"{c[0]:.2f}X{c[1]:.2f} M"
        img.text(sheet, x + 2, y + cell + 6, nme.upper(), scale=2, shadow=False)
        img.text(sheet, x + cell - img.text_width(size_s, 2), y + cell + 6, size_s, color=(0.72, 0.72, 0.72), scale=2, shadow=False)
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
            a, nrm, orm, h, entry = build(meta, src, size, out)
            os.makedirs(dst, exist_ok=True)
            img.save(os.path.join(dst, "albedo.png"), a)
            img.save(os.path.join(dst, "normal.png"), nrm)
            img.save(os.path.join(dst, "orm.png"), orm)
            img.save(os.path.join(dst, "height.png"), h)
            with open(bj, "w", newline="\n") as f:
                json.dump({"digest": dg, "size": size, "entry": entry}, f, indent=1)
            img.save_jpg(os.path.join(out, nme + "_tile3.jpg"), tile(a, 3, 384), 86)
            img.save_jpg(os.path.join(out, nme + "_lit.jpg"), tile(relight(a, nrm), 2, 512), 86)
            # the seams at full size: the tile rolled by half, so its four edges meet in a cross through the middle of this crop
            c = size // 2
            img.save_jpg(os.path.join(out, nme + "_seam.jpg"), np.roll(a, (c, c), (0, 1))[c - 400:c + 400, c - 400:c + 400], 90)
            s0, s1 = entry["seam_before"], entry["seam_after"]
            print(f"built {nme}: seam {s0['score']} -> {s1['score']} lowfreq {s0['lowfreq']} -> {s1['lowfreq']} heal {entry['heal']} covers {entry['covers_m']} mean {entry['mean_colour']} (nominal {entry['nominal_colour']}) "
                  f"height from {entry['height_from']} {entry['depth_fit'] or ''} gates {entry['gates']}")
        elif old is not None:
            entry = old["entry"]
        else:
            continue
        entry = dict(entry)
        entry.update({k: meta[k] for k in ("title", "use", "class", "view", "batch")})  # labels may change without a rebuild
        entry["look"] = meta.get("look", "clean")
        for k in ("detail", "detail_of", "detail_shared"):  # the two scales of a ground surface: `detail` names the close-up tile, `detail_of` its large parent
            entry.pop(k, None)
            if meta.get(k):
                entry[k] = meta[k]
        entry.setdefault("height_from", "brightness")
        entry.setdefault("tiles", "uv")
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
    ready = {e["name"] for e in ordered if e["status"] in READY}
    for e in ordered:
        if e.get("detail") not in ready:
            e.pop("detail", None)
            e.pop("detail_shared", None)
        # a close-up tile with rows takes the row pitch of its large tile (its size is nudged by a few percent), so that the two scales
        # laid over each other show one set of rows, not two that beat against each other
        par = entries.get(e.get("detail_of") or "")
        if par and e.get("rows_across") and par.get("rows_across"):
            pitch = par["covers_m"][0] / par["rows_across"]
            f = e["rows_across"] * pitch / e["covers_m"][0]
            if 0.7 < f < 1.4:
                e["covers_as_built_m"] = e["covers_m"]
                e["covers_m"] = [round(c * f, 4) for c in e["covers_m"]]
                e["texels_per_m"] = [round(e["px"][i] / e["covers_m"][i], 1) for i in (0, 1)]
                e["row_pitch_m"] = round(pitch, 4)
                par["row_pitch_m"] = round(pitch, 4)
    head = {"library": "world", "version": VERSION, "note": "covers_m is the real size one tile covers, [along U, along V]. albedo is sRGB; normal (OpenGL, +Y up), orm (occlusion R, roughness G, metallic B) and height are linear. "
            "A ground surface with a `detail` key has a second, close-up tile of that name (about 1.5 m) to lay over it near the camera: see art/2d/world/README.md, 'Two scales'."}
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
