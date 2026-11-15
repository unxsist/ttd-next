"""Liveries of the quality pass: the colour slots of every era's owners, and their lettering, crests and numbers traced from
2d's GPT-image masks (art/2d/pass5/trains/<job>/<job>.png: white letters, red drop shading, blue/yellow crest fields, on
black) into thin painted geometry lying on the vehicle's sides (the aircraft's method, ac_kit.load_mask; no textures).

    import livery as LV                      # adds the slots to standards.MATERIALS (import before rs.init())
    m = LV.mask("po_ashcombe")               # {"white": bool[rows, cols], "red": ...}, one crop for every key
    objs = LV.side_decal(m, ["white", "red"], x_face=1.175, y0=-2.3, y1=2.3, z0=1.2, z1=1.9,
                         slots={"white": "m_paint_po_letter", "red": "m_paint_po_shade_black"})

Colours are sRGB as painted, clean (docs/art/colour.md, rule 6: the weathering recipe ages them). Every m_paint_* slot is
weathered as loco_paint by the shared layer.
"""
import os

import bpy
import numpy as np

import rs
import standards as S

_s = S._srgb
TRAINS_2D = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..", "2d", "pass5", "trains")

LIVERY_MATERIALS = {
    # private owners' wagons, 1860-1940 (docs/art/colour.md 4, Brick and Steam: Venetian red, black, ochre, Brunswick green)
    "m_paint_po_red":        (_s(128, 44, 32), 0.48, 0.0),     # Ashcombe Colliery: red oxide
    "m_paint_po_black":      (_s(34, 33, 31), 0.50, 0.0),      # T. Pellow & Sons: black
    "m_paint_po_ochre":      (_s(196, 150, 66), 0.50, 0.0),    # Brennock Lime & Stone: ochre yellow
    "m_paint_po_green":      (_s(36, 66, 46), 0.45, 0.0),      # Hollins Brewery: Brunswick green
    "m_paint_goods_grey":    (_s(112, 110, 102), 0.52, 0.0),   # the railway's own goods stock: lead grey
    "m_paint_po_letter":     (_s(232, 226, 208), 0.45, 0.0),   # white lead lettering (cream when weathered)
    "m_paint_po_letter_dark": (_s(30, 29, 27), 0.45, 0.0),     # black lettering on the ochre wagons
    "m_paint_po_shade_black": (_s(26, 26, 25), 0.45, 0.0),     # drop shading behind white letters
    "m_paint_po_shade_red":  (_s(160, 36, 30), 0.45, 0.0),     # drop shading behind black letters, and on the brewery's van
    # the Hollowbrook & Marlvale Railway's crest (coach lower panels) and initials
    "m_paint_crest_gilt":    (_s(196, 160, 72), 0.32, 0.0),
    "m_paint_crest_red":     (_s(178, 40, 32), 0.34, 0.0),
    "m_paint_crest_blue":    (_s(38, 66, 132), 0.34, 0.0),
    "m_paint_crest_yellow":  (_s(214, 178, 52), 0.34, 0.0),
    "m_paint_crest_black":   (_s(28, 28, 28), 0.34, 0.0),
    # Deco and Wire: the streamliner's deep blue with dark red wheels (colour.md 4: "a deep blue streamliner")
    "m_paint_deco_blue":     (_s(30, 54, 102), 0.28, 0.0),
    "nosnow_wheel_red":      (_s(104, 28, 26), 0.36, 0.0),
    # Concrete and Sodium: the first diesels' two-tone green (colour.md 4: #2F5A3F / #6E9A6C)
    "m_paint_green_dark":    (_s(47, 90, 63), 0.40, 0.0),
    "m_paint_green_light":   (_s(110, 154, 108), 0.40, 0.0),
    # Glass and Current: Vale Connect's teal, purple and yellow; the Quiet's one clear accent is the same teal
    "m_paint_vc_teal":       (_s(26, 108, 114), 0.32, 0.0),
    "m_paint_vc_purple":     (_s(94, 46, 128), 0.32, 0.0),
    "m_paint_vc_yellow":     (_s(226, 190, 52), 0.32, 0.0),
    "m_paint_mail_red":      (_s(168, 30, 30), 0.36, 0.0),        # the mail vans' letter-box red
    "m_paint_malachite":     (_s(36, 104, 68), 0.34, 0.0),        # the 1930s electric units' bright green
    "m_paint_teak":          (_s(132, 76, 38), 0.30, 0.0),        # varnished teak (the saloon car)
    "m_paint_tank_white":    (_s(218, 214, 202), 0.36, 0.0),      # a dairy's milk tank: white enamel paint
}
S.MATERIALS.update(LIVERY_MATERIALS)
try:
    import surf
    for _k in LIVERY_MATERIALS:
        if _k.startswith("m_paint"):
            surf.SURFACES.setdefault(_k, (surf.PAINT, 0.70, 0.14, 1.0, False))
    surf.SURFACES.setdefault("nosnow_wheel_red", surf.SURFACES.get("nosnow_wheel_green", (surf.PAINT, 0.70, 0.18, 1.0, False)))
except Exception as _e:  # noqa: BLE001
    print("livery: surfaces not registered:", _e)

KEYS = {   # how a key colour of 2d's sources is told apart (linear-ish 0..1 RGB of the PNG as Blender loads it)
    "white": lambda r, g, b: (r > 0.55) & (g > 0.55) & (b > 0.55),
    "red": lambda r, g, b: (r > 0.45) & (g < 0.28) & (b < 0.28),
    "blue": lambda r, g, b: (b > 0.40) & (r < 0.30) & (g < 0.45),
    "yellow": lambda r, g, b: (r > 0.55) & (g > 0.45) & (b < 0.30),
    "ink": lambda r, g, b: (r + g + b) > 0.25,                   # anything not black: the whole mark's footprint
}
_cache = {}


def mask(job, cols=260, crop=None, path=None):
    """2d's source image for `job` as boolean masks per key colour, all cropped to the mark's own bounds (so they stay
    registered to each other). Row 0 is the TOP. crop: (x0, y0, x1, y1) fractions of the image, to take one item of a sheet."""
    key = (job, cols, crop, path)
    if key in _cache:
        return _cache[key]
    p = path or os.path.join(TRAINS_2D, job, job + ".png")
    im = bpy.data.images.load(p, check_existing=True)
    w, h = im.size
    px = np.empty(w * h * 4, np.float32)
    im.pixels.foreach_get(px)
    a = px.reshape(h, w, 4)[::-1, :, :3]         # top row first
    if crop:
        x0, y0, x1, y1 = crop
        a = a[int(y0 * h):int(y1 * h), int(x0 * w):int(x1 * w)]
    ink = KEYS["ink"](a[..., 0], a[..., 1], a[..., 2])
    rr, cc = np.where(ink.any(1))[0], np.where(ink.any(0))[0]
    a = a[rr[0]:rr[-1] + 1, cc[0]:cc[-1] + 1]
    hh, ww = a.shape[:2]
    rows = max(1, int(round(cols * hh / ww)))
    ys = ((np.arange(rows) + 0.5) / rows * hh).astype(int)
    xs = ((np.arange(cols) + 0.5) / cols * ww).astype(int)
    s = a[ys[:, None], xs[None, :]]
    out = {k: f(s[..., 0], s[..., 1], s[..., 2]) for k, f in KEYS.items()}
    _cache[key] = out
    return out


def _rects(m):
    """Rectangles (c0, c1, r0, r1) covering a mask: runs per row merged downwards while identical."""
    out, open_ = [], {}
    for r in range(m.shape[0] + 1):
        runs = set()
        if r < m.shape[0]:
            row = m[r]
            d = np.diff(np.concatenate(([0], row.astype(np.int8), [0])))
            starts, ends = np.where(d == 1)[0], np.where(d == -1)[0]
            runs = set(zip(starts.tolist(), ends.tolist()))
        nxt = {}
        for run, r0 in open_.items():
            if run in runs:
                nxt[run] = r0
            else:
                out.append((run[0], run[1], r0, r))
        for run in runs:
            if run not in nxt:
                nxt[run] = r
        open_ = nxt
    return out


def fit_box(m, y0, y1, z0, z1, align="center", valign="center"):
    """Scale (metres per cell) and the lower-left corner that fit the mask into the box without distortion."""
    rows, cols = m["ink"].shape
    sc = min((y1 - y0) / cols, (z1 - z0) / rows)
    w, h = cols * sc, rows * sc
    ya = {"left": y0, "right": y1 - w}.get(align, (y0 + y1 - w) / 2)
    za = {"bottom": z0, "top": z1 - h}.get(valign, (z0 + z1 - h) / 2)
    return sc, ya, za


def side_decal(m, keys, x_face, y0, y1, z0, z1, slots, sides=(1, -1), off=0.0015, step=0.0015, name="lettering", part="lettering",
               align="center", valign="center", grow=0.15, x_of=None, max_h=None):
    """The mask's key layers as thin painted quads on a vehicle side facing +X (and -X), fitted into y0..y1 x z0..z1 and read
    the right way round from each side. Later keys lie further out (by `step`), so letters cover their own shading.
    x_of(y, z) -> the face's x when the side is not flat (tumblehome); default the plane x = x_face.
    max_h: on a curved side, cut every rectangle into strips no taller than this (metres) so it follows the curve."""
    sc, ya, za = fit_box(m, y0, y1, z0, z1, align, valign)
    rows, cols = m["ink"].shape
    objs = []
    for side in sides:
        for k, key in enumerate(keys):
            rects = _rects(m[key])
            if not rects:
                continue
            V, F = [], []
            for (c0, c1, r0, r1) in rects:
                c0, c1, r0, r1 = c0 - grow, c1 + grow, r0 - grow, r1 + grow
                u0, u1 = c0 * sc, c1 * sc
                a0, a1 = (ya + u0, ya + u1) if side > 0 else (ya + cols * sc - u1, ya + cols * sc - u0)
                b0, b1 = za + (rows - r1) * sc, za + (rows - r0) * sc
                cuts = max(1, int(np.ceil((b1 - b0) / max_h))) if max_h else 1
                for j in range(cuts):
                    s0, s1 = b0 + (b1 - b0) * j / cuts, b0 + (b1 - b0) * (j + 1) / cuts
                    n = len(V)
                    for (yy, zz) in ((a0, s0), (a1, s0), (a1, s1), (a0, s1)):
                        xb = x_of(yy, zz) if x_of else x_face
                        V.append((side * (xb + off + k * step), yy, zz))
                    F.append((n, n + 1, n + 2, n + 3) if side > 0 else (n + 3, n + 2, n + 1, n))
            ob = rs.mesh(f"{name}_{key}_{'r' if side > 0 else 'l'}", V, F, slots[key], part=part, smooth=False)
            objs.append(ob)
    return objs


def end_decal(m, keys, y_face, x0, x1, z0, z1, slots, facing=-1, off=0.0015, step=0.0015, name="end_mark", part="lettering", grow=0.15):
    """The same on an end facing -Y (facing=-1) or +Y, read the right way round from outside."""
    sc, xa, za = fit_box(m, x0, x1, z0, z1)
    rows, cols = m["ink"].shape
    objs = []
    for k, key in enumerate(keys):
        V, F = [], []
        for (c0, c1, r0, r1) in _rects(m[key]):
            c0, c1, r0, r1 = c0 - grow, c1 + grow, r0 - grow, r1 + grow
            u0, u1 = c0 * sc, c1 * sc
            # seen from -Y the viewer's right is -X; from +Y it is +X
            a0, a1 = (xa + cols * sc - u1, xa + cols * sc - u0) if facing < 0 else (xa + u0, xa + u1)
            b0, b1 = za + (rows - r1) * sc, za + (rows - r0) * sc
            n = len(V)
            yy = y_face + facing * (off + k * step)
            for (xx, zz) in ((a0, b0), (a1, b0), (a1, b1), (a0, b1)):
                V.append((xx, yy, zz))
            F.append((n, n + 1, n + 2, n + 3) if facing < 0 else (n, n + 3, n + 2, n + 1))
        if V:
            objs.append(rs.mesh(f"{name}_{key}", V, F, slots[key], part=part, smooth=False))
    return objs


# ---------------------------------------------------------------- running numbers from 2d's numerals sheet

_glyphs = {}


def _split(b, axis, min_gap):
    """Spans of True along an axis of a 2D bool array (rows: axis 0) separated by at least min_gap empty lines."""
    occ = b.any(axis=1 - axis) if axis == 0 else b.any(axis=0)
    spans, start, gap = [], None, 0
    for i, v in enumerate(occ.tolist()):
        if v:
            if start is None:
                start = i
            gap = 0
            end = i
        elif start is not None:
            gap += 1
            if gap >= min_gap:
                spans.append((start, end + 1))
                start = None
    if start is not None:
        spans.append((start, end + 1))
    return spans


def glyphs(job="union_numerals", cols=900):
    """The sheet's characters as masks: line 3 is 0-9, line 1 'D1742 E3019' gives D and E. Each glyph keeps the full line
    height (so they stand on one baseline)."""
    if job in _glyphs:
        return _glyphs[job]
    m = mask(job, cols=cols)["white"]
    lines = _split(m, 0, 4)
    out = {}
    if len(lines) >= 3:
        r0, r1 = lines[2]
        line = m[r0:r1]
        gl = _split(line, 1, 2)
        for ch, (c0, c1) in zip("0123456789", gl):
            out[ch] = line[:, c0:c1]
        r0, r1 = lines[0]
        line = m[r0:r1]
        gl = _split(line, 1, 2)
        if gl:
            out["D"] = line[:, gl[0][0]:gl[0][1]]
        if len(gl) > 5:
            out["E"] = line[:, gl[5][0]:gl[5][1]]
        # the line 1 glyphs are a little taller or shorter than line 3's: scale them to line 3's height
        h = out["0"].shape[0]
        for ch in ("D", "E"):
            if ch in out and out[ch].shape[0] != h:
                g = out[ch]
                ys = (np.arange(h) * g.shape[0] / h).astype(int)
                out[ch] = g[ys]
    _glyphs[job] = out
    return out


def number(text, job="union_numerals", space=0.55, track=0.16):
    """A running number as a mask dict ({"white", "ink"}), composed glyph by glyph; spaces are `space` of a digit's width,
    letters are spaced by `track` of a digit's width."""
    g = glyphs(job)
    w0 = g["0"].shape[1]
    h = g["0"].shape[0]
    parts = []
    for ch in text:
        if ch == " ":
            parts.append(np.zeros((h, int(w0 * space)), bool))
            continue
        if ch not in g:
            continue
        if parts:
            parts.append(np.zeros((h, max(1, int(w0 * track))), bool))
        parts.append(g[ch])
    m = np.concatenate(parts, axis=1) if parts else np.zeros((h, w0), bool)
    return {"white": m, "ink": m, "red": np.zeros_like(m), "blue": np.zeros_like(m), "yellow": np.zeros_like(m)}


def keyed(m, key):
    """One key of a mask dict as the mask's white/ink (to trace a single colour layer)."""
    b = m[key]
    return {"white": b, "ink": b, "red": np.zeros_like(b), "blue": np.zeros_like(b), "yellow": np.zeros_like(b)}


def crop_mask(m, x0, x1, y0=0.0, y1=1.0):
    """A part of a mask dict by fractions of its width and height, trimmed to its own ink."""
    rows, cols = m["ink"].shape
    sl = (slice(int(y0 * rows), int(y1 * rows)), slice(int(x0 * cols), int(x1 * cols)))
    sub = {k: v[sl] for k, v in m.items()}
    rr, cc = np.where(sub["ink"].any(1))[0], np.where(sub["ink"].any(0))[0]
    if len(rr) == 0:
        return sub
    return {k: v[rr[0]:rr[-1] + 1, cc[0]:cc[-1] + 1] for k, v in sub.items()}
