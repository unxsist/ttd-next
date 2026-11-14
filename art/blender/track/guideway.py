"""The 2050 maglev guideway (docs/art/asset-contract.md: "The 2050 proof kit" and "The guideway's section").

A precast concrete T beam on concrete pylons, fifteen years in a valley. Pieces (category track, era 2050):
  guideway_beam_16m, guideway_beam_8m   the beam with guidance rails, stator packs, cable trays and the walkway on +X
  guideway_beam_16m_bare                the beam without trays, walkway and handrail (stations, tight places)
  guideway_pylon                        head, flare and shaft down to z = -20, four bearings, a downpipe
  guideway_pylon_foot, _foot_tag        pile cap and collar on the ground; the second carries a graffiti tag
  guideway_pylon_ivy                    ivy for one pylon in four (leaves and stems only)
Frame of the beams and the pylon: x across, y along, z = 0 the running surface. Feet and ivy: origin on the ground on the
pylon's axis.

Textures: the concrete is the structures artist's photograph (art/2d/railstruct/swatch_concrete_2050), so line and station
match; galvanised steel, grating and the tag are GPT images in art/2d/track. Rain runs, damp, rust weeps, algae and the tag
are vertex colour (COLOR_0 = tint x baked AO), on vertices cut where each story is.

  tools/buildpc/bl.sh track art/blender/track/guideway.py --only=export
  tools/buildpc/bl.sh track art/blender/track/guideway.py --only=review
"""
import glob
import json
import math
import os
import random
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
sys.path.insert(0, os.path.join(HERE, ".."))

import bpy  # noqa: E402
import numpy as np  # noqa: E402
from mathutils import Matrix, Vector  # noqa: E402

import kit  # noqa: E402
import lib  # noqa: E402
from lib import bake, compat, img, shapes  # noqa: E402
from ttd import wb  # noqa: E402

tex = kit.tex
ARGS = kit.ARGS
SAMPLES = int(ARGS.get("samples", 48))

CONCRETE = "m_stone_concrete_guideway"      # weathers as ashlar (there is no concrete class)
DECK = "m_concrete_deck_guideway"           # the running surface: the same concrete, weathered as a matte surface (dust, no moss)
IRON = "m_iron_guideway"                    # brackets, bearings, pipes: weathers as iron, with rust
TRIM = "m_guideway_trim"                    # galvanised steel, grating, stator packs, cables: weathers as a matte surface
LEAF = "foliage_weeds"
STEM = "m_bark_ivy"
CT = 2.4                                    # the concrete photograph covers 2.4 m
JOINT = 0.030                               # the expansion joint at every pylon
HEAD_TOP = -1.95
AGE = 0.55
TEXSETS = ["guideway_concrete", "guideway_trim"]


def log(msg):
    print("GW:", msg)
    sys.stdout.flush()


# ---------------------------------------------------------------- textures and materials

SRC = {"concrete": "art/2d/railstruct/swatch_concrete_2050/concrete_2050.png", "galv": "art/2d/track/steel_galv/steel_galv.png",
       "grating": "art/2d/track/grating_steel/grating_steel.png", "tag": "art/2d/track/graffiti_tag/graffiti_tag.png"}
GW_M, GW_PX, GW_GUTTER = 2.0, 1024, 12


def _load(key):
    a = img.load(os.path.join(lib.ROOT, SRC[key]))[..., :3].astype(np.float32)
    return a


def gw_textures():
    """Builds (or reuses) guideway_concrete and guideway_trim under art/work/track and points the kit's UV mappers at the trim sheet."""
    os.makedirs(kit.WORK, exist_ok=True)
    meta_path = os.path.join(kit.WORK, "guideway_atlas.json")
    stamp = {k: round(os.path.getmtime(os.path.join(lib.ROOT, p)), 1) for k, p in SRC.items()}
    stamp["_v"] = 4
    files = [os.path.join(kit.WORK, f"guideway_{n}_{s}.png") for n in ("concrete", "trim") for s in ("bc", "n", "orm")]
    atlas = None
    if "retex" not in ARGS and os.path.exists(meta_path) and all(os.path.exists(f) for f in files):
        with open(meta_path) as f:
            meta = json.load(f)
        if meta.get("stamp") == stamp:
            atlas = meta
    if atlas is None:
        log("textures: building guideway_concrete and guideway_trim")
        a, nrm, r, h, info = tex.process_swatch(_load("concrete"), CT, 1024, normal=0.3, rough=(0.80, -0.05, 0.03), delight_radius=0.3)   # the station has 0.5: these are smoother, precast in steel forms
        img.save(files[0], a)
        img.save(files[1], nrm)
        img.save(files[2], np.stack([kit._cavity_ao(h, 0.6, 0.7), r, np.zeros_like(r)], -1))
        log(f"  concrete: seam {info['seam_before']['score']} -> {info['seam_after']['score']}, gates {info['gates']}")
        ppm = GW_PX / GW_M
        tile = int(round(ppm))
        galv = tex.process_swatch(_load("galv"), 1.0, tile, delight_radius=0.3)[0]
        lin = img.to_lin(galv)
        y = img.luma(lin)[..., None]
        galv = img.to_srgb(np.clip(lin * 1.55, 0.0, 1.0))                     # zinc gone dull grey, not dark steel
        dark = img.to_srgb(np.clip(lin * 0.22, 0.0, 1.0))                     # stator laminations, plates
        rubber = img.to_srgb(np.clip((y / max(float(y.mean()), 1e-4)) ** 0.6 * 0.03 * np.ones(3, np.float32), 0.0, 1.0))
        g = _load("grating")
        n = min(g.shape[:2])
        g = g[(g.shape[0] - n) // 2:(g.shape[0] + n) // 2, (g.shape[1] - n) // 2:(g.shape[1] + n) // 2]
        grat = tex.resize_periodic(g, tile, tile)
        specs = [("galv", 0.4375, galv, dict(normal=0.35, rough=0.52, metal=0.65)),
                 ("grating", 1.0, grat, dict(normal=1.2, rough=0.55, metal="luma", within=True)),
                 ("dark", 0.25, dark, dict(normal=0.4, rough=0.62, metal=0.5)),
                 ("rubber", 0.125, rubber, dict(normal=0.25, rough=0.72, metal=0.0))]
        S = GW_PX
        albedo = np.zeros((S, S, 3), np.float32)
        normal = np.zeros((S, S, 3), np.float32)
        normal[...] = (0.5, 0.5, 1.0)
        orm = np.zeros((S, S, 3), np.float32)
        orm[...] = (1.0, 0.85, 0.0)
        strips = {}
        ypx = GW_GUTTER
        for name, h_m, a, opt in specs:
            h_px = int(round(h_m * ppm))
            block = np.tile(a, (int(math.ceil(h_px / a.shape[0])), int(math.ceil(S / a.shape[1])), 1))[:h_px, :S]
            hh = tex.height_from_luma(block, tex.BANDS["fine"])
            rr = tex.roughness_rules(block, hh, opt["rough"], -0.06, 0.03)
            if opt["metal"] == "luma":                                          # the bars are metal, the gaps between them are a black void
                mt = np.clip((img.luma(block) - 0.10) / 0.15, 0.0, 1.0)
                rr = rr * mt + 0.95 * (1.0 - mt)
                mt = mt * 0.65
            else:
                mt = opt["metal"]
            albedo[ypx:ypx + h_px] = block
            normal[ypx:ypx + h_px] = tex.normal_from_height(hh, opt["normal"])
            orm[ypx:ypx + h_px, :, 0] = kit._cavity_ao(hh, 0.6, 0.7)
            orm[ypx:ypx + h_px, :, 1] = rr
            orm[ypx:ypx + h_px, :, 2] = mt
            for q in range(1, GW_GUTTER // 2 + 1):
                for arr in (albedo, normal, orm):
                    arr[ypx - q] = arr[ypx]
                    arr[ypx + h_px + q - 1] = arr[ypx + h_px - 1]
            strips[name] = {"y0": ypx, "y1": ypx + h_px, "v0": 1.0 - (ypx + h_px) / S, "v1": 1.0 - ypx / S, "h_m": h_m, "tile_m": 1.0,
                            "within": bool(opt.get("within"))}
            ypx += h_px + GW_GUTTER
            if ypx > S:
                raise ValueError("guideway trim sheet overflow")
        img.save(files[3], albedo)
        img.save(files[4], normal)
        img.save(files[5], orm)
        img.save_jpg(wb.out("guideway_trim_preview.jpg"), albedo)
        atlas = {"stamp": stamp, "strips": strips, "placeholders": [], "size": S, "metres": GW_M}
        with open(meta_path, "w") as f:
            json.dump(atlas, f, indent=1)
    kit.ATLAS.clear()
    kit.ATLAS.update(atlas)
    kit.ATLAS_M = GW_M
    return atlas


def vcol_material(name, rough):
    """A material whose colour is the vertex colour alone (ivy leaves and stems)."""
    if name in bpy.data.materials:
        return bpy.data.materials[name]
    m = bpy.data.materials.new(name)
    m.use_nodes = True
    m.use_backface_culling = False
    nt = m.node_tree
    b = nt.nodes.get("Principled BSDF")
    b.inputs["Roughness"].default_value = rough
    vc = nt.nodes.new("ShaderNodeVertexColor")
    vc.layer_name = "Color"
    nt.links.new(vc.outputs["Color"], b.inputs["Base Color"])
    return m


def gw_materials():
    gw_textures()
    kit._material(CONCRETE, "guideway_concrete", 0.85)
    kit._material(DECK, "guideway_concrete", 0.85)
    kit._material(IRON, "guideway_trim")
    kit._material(TRIM, "guideway_trim")
    vcol_material(LEAF, 0.45)
    vcol_material(STEM, 0.9)


# ---------------------------------------------------------------- small builders

def _outward(V, F):
    P = V[F] - V.mean(0)
    vol = np.einsum("ij,ij->", P[:, 0], np.cross(P[:, 1], P[:, 2])) + np.einsum("ij,ij->", P[:, 0], np.cross(P[:, 2], P[:, 3]))
    return vol >= 0.0


def skin(rings, name, u=None, v=None, scale=1.0, off=(0.0, 0.0), swap=False, smooth=30.0, mat=None):
    """A skin through closed rings [R][M][3], no caps. UV = (u around, v along) x scale + off; u may be one row (M + 1) or one per ring.
    swap puts the along coordinate on U."""
    R = np.asarray(rings, np.float64)
    nr, m = R.shape[0], R.shape[1]
    if u is None:
        u = np.concatenate([[0.0], np.cumsum(np.linalg.norm(np.roll(R[0], -1, 0) - R[0], axis=1))])
    u = np.asarray(u, np.float64)
    if u.ndim == 1:
        u = np.tile(u, (nr, 1))
    if v is None:
        v = np.concatenate([[0.0], np.cumsum(np.linalg.norm(R[1:] - R[:-1], axis=2).mean(1))])
    v = np.asarray(v, np.float64)
    V = R.reshape(-1, 3)
    i, j = np.meshgrid(np.arange(nr - 1), np.arange(m), indexing="ij")
    i, j = i.ravel(), j.ravel()
    j1 = (j + 1) % m
    F = np.stack([i * m + j, i * m + j1, (i + 1) * m + j1, (i + 1) * m + j], 1)
    uu = np.stack([u[i, j], u[i, j + 1], u[i + 1, j + 1], u[i + 1, j]], 1)
    vv = np.stack([v[i], v[i], v[i + 1], v[i + 1]], 1)
    if not _outward(V, F):
        F, uu, vv = F[:, ::-1], uu[:, ::-1], vv[:, ::-1]
    uv = np.stack([uu.ravel(), vv.ravel()], 1)
    if swap:
        uv = uv[:, ::-1]
    uv = uv * scale + np.asarray(off, np.float64)
    ob = shapes.from_arrays(name, V, F.tolist(), uv)
    if smooth is not None:
        shapes.smooth_shade(ob, smooth)
    if mat:
        shapes.set_material(ob, mat)
    return ob


def cap(points, name, toward, uv_axes=(0, 2), scale=1.0, mat=None):
    """One flat polygon through the points, facing `toward`."""
    P = np.asarray(points, np.float64)
    n = np.zeros(3)
    for k in range(len(P)):
        n += np.cross(P[k], P[(k + 1) % len(P)])
    idx = list(range(len(P)))
    if float(np.dot(n, np.asarray(toward, np.float64))) < 0.0:
        idx.reverse()
    uv = [(P[k][uv_axes[0]] * scale, P[k][uv_axes[1]] * scale) for k in idx]
    ob = shapes.from_arrays(name, P, [tuple(idx)], uv, smooth=False)
    if mat:
        shapes.set_material(ob, mat)
    return ob


def planar_map(ob, seed=0, mat=CONCRETE):
    """The concrete photograph laid flat on every face at true scale."""
    P, N, _ = kit._loop_data(ob)
    dom = np.argmax(np.abs(N), axis=1)
    uv = np.zeros((len(P), 2), np.float64)
    for d in range(3):
        m = dom == d
        a1, a2 = [i for i in range(3) if i != d]
        uv[m, 0] = P[m, a1] / CT + 0.137 * (d + seed)
        uv[m, 1] = P[m, a2] / CT + 0.291 * (d + seed)
    compat.set_uv_data(ob, uv)
    shapes.set_material(ob, mat)
    return ob


def vnoise(x, period, seed, octaves=2):
    """Smooth value noise along one coordinate, 0..1."""
    x = np.asarray(x, np.float64)
    out = np.zeros_like(x)
    amp, tot = 1.0, 0.0
    for o in range(octaves):
        tbl = np.random.RandomState(abs(seed * 31 + o * 7 + 5) % (2 ** 31)).rand(4096)
        q = x / (period / (2 ** o)) + 1000.0
        i = np.floor(q).astype(int)
        f = q - i
        f = f * f * (3 - 2 * f)
        out += amp * (tbl[i % 4096] * (1 - f) + tbl[(i + 1) % 4096] * f)
        tot += amp
        amp *= 0.5
    return out / tot


def vnoise2(x, y, period, seed):
    tbl = np.random.RandomState(abs(seed * 53 + 11) % (2 ** 31)).rand(256, 256)
    qx, qy = np.asarray(x, np.float64) / period + 500.0, np.asarray(y, np.float64) / period + 500.0
    i, j = np.floor(qx).astype(int), np.floor(qy).astype(int)
    fx, fy = qx - i, qy - j
    fx, fy = fx * fx * (3 - 2 * fx), fy * fy * (3 - 2 * fy)
    a, b = tbl[i % 256, j % 256], tbl[(i + 1) % 256, j % 256]
    c, d = tbl[i % 256, (j + 1) % 256], tbl[(i + 1) % 256, (j + 1) % 256]
    return (a * (1 - fx) + b * fx) * (1 - fy) + (c * (1 - fx) + d * fx) * fy


def stain(t, mask, colour, w):
    """t[mask] *= lerp(1, colour, w): w is a number or one weight per masked vertex."""
    c = np.asarray(colour, np.float64)
    w = np.asarray(w, np.float64)
    t[mask] *= 1.0 + (c - 1.0) * (w[..., None] if w.ndim else w)


class Parts:
    """Collects the pieces of one asset; every piece gets its UVs, material and tint as it is made."""

    def __init__(self, seed):
        self.parts = []
        self.n = seed * 1000

    def seed(self):
        self.n += 1
        return self.n

    def add(self, ob, tint=None):
        if tint is not None:
            kit.tint(ob, tint)
        self.parts.append(ob)
        return ob

    def box(self, lo, hi, strip, mat=TRIM, tint=(1, 1, 1), grain="Y", ch=0.004, rot=None):
        lo, hi = np.minimum(lo, hi), np.maximum(lo, hi)
        ob = kit.block(tuple(hi - lo), tuple((hi + lo) / 2), chamfer=ch, rot=rot)
        if strip == "concrete":
            planar_map(ob, self.seed() % 17)
        else:
            kit.box_map(ob, strip, grain, self.seed(), mat=mat)
        return self.add(ob, tint)

    def bar(self, section, ys, strip, mat=TRIM, tint=(1, 1, 1), caps=True):
        """A section [(x, z)] run along Y with a ring at every y of ys (so it bends with the beam)."""
        ob = skin([[(x, y, z) for (x, z) in section] for y in ys], "bar", smooth=30.0)
        kit.metre_map(ob, strip, "v", self.seed(), mat=mat)
        self.add(ob, tint)
        if caps:
            for y, toward in ((ys[0], (0, -1, 0)), (ys[-1], (0, 1, 0))):
                c = cap([(x, y, z) for (x, z) in section], "bar_end", toward)
                kit.box_map(c, strip, "X", self.seed(), mat=mat)
                self.add(c, tint)
        return ob

    def tube(self, path, r, strip, mat=TRIM, tint=(1, 1, 1), sides=6, caps=True):
        ob = shapes.sweep(shapes.circle_section(r, sides), [tuple(p) for p in path], cap_start=caps, cap_end=caps, name="tube")
        shapes.smooth_shade(ob, 50.0)
        kit.metre_map(ob, strip, "v", self.seed(), mat=mat)
        return self.add(ob, tint)

    def bolt(self, at, up, r=0.016, h=0.012):
        b = kit.dome_bolt(at, r, h, segs=5, up=up)
        kit.box_map(b, "dark", "Y", self.seed(), mat=IRON)
        return self.add(b, (0.8, 0.78, 0.75))


def finish(K, name, ground, occluders=()):
    ob = kit.finish(K.parts, name, ao=True, samples=32, strength=0.9, floor=0.42, ground=ground)
    for o in occluders:
        shapes.remove(o)
    return ob


# ---------------------------------------------------------------- the beam

# the right half of the section, from the top centre round to the soffit centre: (x, z)
H = [(0.0, 0.0), (0.45, 0.0), (0.85, 0.0), (1.00, 0.0), (1.20, 0.0), (1.375, 0.0), (1.40, -0.025), (1.40, -0.20), (1.40, -0.375), (1.375, -0.40),
     (1.15, -0.40), (0.95, -0.40), (0.775, -0.58), (0.7436, -0.80), (0.715, -1.00), (0.6864, -1.20), (0.6579, -1.40), (0.6293, -1.60), (0.615, -1.70),
     (0.545, -1.80), (0.27, -1.80), (0.0, -1.80)]
# the ring starts at the soffit centre, so the texture's seam is where nobody looks
RING = [H[21]] + [(-x, z) for (x, z) in H[20:0:-1]] + [H[0]] + H[1:21]


def web_x(z):
    return 0.775 - (-0.58 - z) * (0.16 / 1.12)


def beam_tint(P, L, seed, drains, weeps):
    """What fifteen years have done to the concrete of one beam, per vertex."""
    x, y, z = P[:, 0], P[:, 1], P[:, 2]
    ax = np.abs(x)
    half = L / 2 - JOINT / 2
    t = np.ones((len(P), 3)) * np.array((1.0, 0.99, 0.965))
    top = z > -0.012
    fascia = ax > 1.39
    lip = (np.abs(z + 0.40) < 0.015) & (ax > 0.9)
    web = (z < -0.5) & (z > -1.75)
    sof = z <= -1.75
    # the deck: dust, darker along the middle where nothing sweeps it; the gliding strips stay paler
    k = np.where((ax > 0.95) & (ax < 1.25), 1.0, 0.86) * (0.92 + 0.08 * vnoise(y + ax * 3.1, 1.7, seed + 1))
    k = np.where(ax < 0.5, k * 0.92, k)
    t[top] *= k[top, None]
    # rain: every ring has its own tone, and a few carry a real run down the edge
    run = 1.0 - 0.10 * vnoise(y, 0.45, seed + 2, 3) - 0.24 * np.clip(vnoise(y, 0.9, seed + 3, 1) - 0.70, 0.0, 1.0) / 0.30
    m = fascia | lip
    t[m] *= (run[m] * np.where(z[m] < -0.3, 0.86, 1.0))[:, None]
    t[web] *= (0.97 * (1.0 - (1.0 - run[web]) * 0.6))[:, None]
    t[sof] *= 0.92
    # below every deck drain: a dark run down the haunch and the web
    for yd, sx in drains:
        m = (np.sign(x) == sx) & (z < -0.39) & (ax < 1.0)
        w = np.clip(1.0 - np.abs(y[m] - yd) / 0.20, 0.0, 1.0) ** 1.3
        g = np.interp(z[m], [-1.80, -1.70, -0.58, -0.40], [0.35, 0.55, 1.0, 0.9])
        stain(t, m, (0.38, 0.43, 0.35), w * g)
    # the ends: water through the expansion joint keeps the last half metre damp
    w = np.clip(1.0 - (half - np.abs(y)) / 0.55, 0.0, 1.0) ** 1.4
    m = z < -0.39
    stain(t, m, (0.50, 0.54, 0.47), w[m] * (0.75 + 0.25 * vnoise(x[m] * 7.0 + z[m] * 3.0, 1.0, seed + 4)))
    stain(t, top, (0.72, 0.71, 0.68), w[top])
    stain(t, fascia, (0.60, 0.62, 0.56), w[fascia])
    # rust from the cable tray's fixings
    for yb in weeps:
        for sx in (-1, 1):
            m = (np.sign(x) == sx) & (z < -1.15) & (z > -1.65) & (ax > 0.6)
            w = np.clip(1.0 - np.abs(y[m] - yb) / 0.15, 0.0, 1.0) * np.interp(z[m], [-1.60, -1.40, -1.20], [0.18, 0.42, 0.72])
            stain(t, m, (0.74, 0.50, 0.33), w)
    return np.clip(t, 0.0, 1.0)


def build_beam(L, name, bare=False, seed=1):
    half = L / 2 - JOINT / 2
    K = Parts(seed)
    nseg = int(round(L))
    drains = [(s * L / 4, sx) for s in (-1, 1) for sx in (-1, 1)]
    tray_y = [] if bare else [float(v) for v in np.arange(-L / 2 + 1.0, L / 2, 2.0)]
    # the concrete: a ring every 12.5 cm, so it bends cleanly and the stains have vertices to sit on
    n = int(round(L / 0.125)) + 1
    ys = np.linspace(-half, half, n)
    sec = np.asarray(RING)
    R = np.zeros((n, len(sec), 3))
    R[:, :, 0] = sec[:, 0]
    R[:, :, 2] = sec[:, 1]
    R[:, :, 1] = ys[:, None]
    body = skin(R, "body", v=ys - ys[0], swap=True, scale=1.0 / CT, off=(0.13, 0.37), smooth=30.0, mat=CONCRETE)
    kit.tint_array(body, beam_tint(R.reshape(-1, 3), L, seed, drains, tray_y))
    me = body.data
    me.materials.append(bpy.data.materials[DECK])
    Z = shapes.verts_of(body)[:, 2]
    idx = np.array([1 if min(Z[v] for v in p.vertices) > -0.001 else 0 for p in me.polygons], np.int32)
    me.polygons.foreach_set("material_index", idx)
    K.add(body)
    deck = [(-x, z) for (x, z) in H[11:0:-1]] + H[0:12]
    haunch = [(-0.95, -0.40), (0.95, -0.40), (0.775, -0.58), (-0.775, -0.58)]
    webp = [(-x, z) for (x, z) in H[12:21]] + [H[21]] + H[20:11:-1]
    for yy, toward in ((-half, (0, -1, 0)), (half, (0, 1, 0))):
        for poly in (deck, haunch, webp):
            K.add(cap([(x, yy, z) for (x, z) in poly], "end", toward, scale=1.0 / CT, mat=CONCRETE), (0.5, 0.52, 0.48))
    ysm = np.linspace(-half + 0.005, half - 0.005, nseg + 1)                 # about every metre: what a long steel part bends on
    npl = max(1, int(round(L / 4)))
    edges = np.linspace(-half + 0.004, half - 0.004, npl + 1)
    se = np.linspace(-half + 0.02, half - 0.02, nseg + 1)
    for sx in (-1, 1):
        # the guidance rail: steel reaction plates on the deck's side face, in 4 m lengths
        sec = [(sx * 1.396, -0.34), (sx * 1.415, -0.34), (sx * 1.42, -0.335), (sx * 1.42, -0.045), (sx * 1.415, -0.04), (sx * 1.396, -0.04)]
        for a, b in zip(edges[:-1], edges[1:]):
            K.bar(sec, np.linspace(a + 0.006, b - 0.006, 5), "galv", TRIM, tint=(0.97, 0.97, 0.98))
            for yb in (a + 1.0, b - 1.0):
                for zb in (-0.09, -0.29):
                    K.bolt((sx * 1.42, yb, zb), (sx, 0, 0))
        # the long stator: laminated packs under the deck's edge, their winding below
        for a, b in zip(se[:-1], se[1:]):
            K.box((sx * 1.06, a + 0.012, -0.515), (sx * 1.36, b - 0.012, -0.395), "dark", TRIM, tint=(0.9, 0.9, 0.92), ch=0.008)
        c = sx * 1.21
        K.bar([(c - 0.11, -0.542), (c - 0.104, -0.548), (c + 0.104, -0.548), (c + 0.11, -0.542), (c + 0.11, -0.524), (c + 0.104, -0.518),
               (c - 0.104, -0.518), (c - 0.11, -0.524)], ysm, "rubber", TRIM)
    for sy in (-1, 1):
        K.box((-1.37, sy * half, -0.39), (1.37, sy * (L / 2 - 0.0005), -0.012), "rubber", TRIM, ch=0.002)      # half the joint's seal
        K.box((-0.58, sy * half, -1.66), (0.58, sy * (L / 2 - 0.0005), -0.41), "rubber", TRIM, ch=0.002)       # and the filler down the web
        K.box((-0.52, sy * half, -1.79), (0.52, sy * (L / 2 - 0.0005), -1.66), "rubber", TRIM, ch=0.002)
        # a steel nosing at the joint, and the sole plates the bearings carry
        K.box((-1.38, sy * (half - 0.051), -0.03), (1.38, sy * (half - 0.001), 0.003), "galv", TRIM, tint=(0.78, 0.78, 0.78), grain="X")
        for sx in (-1, 1):
            cx, cy = sx * 0.30, sy * (L / 2 - 0.36)
            K.box((cx - 0.22, cy - 0.22, -1.812), (cx + 0.22, cy + 0.22, -1.79), "dark", IRON, tint=(0.75, 0.72, 0.70))
    for yd, sx in drains:
        K.tube([(sx * 0.76, yd, -0.47), (sx * 0.868, yd, -0.535), (sx * 0.868, yd, -0.592)], 0.03, "galv", IRON, tint=(0.6, 0.58, 0.55))
        K.box((sx * 0.70 - 0.11, yd - 0.11, -0.008), (sx * 0.70 + 0.11, yd + 0.11, 0.004), "grating", TRIM, tint=(0.6, 0.6, 0.6), ch=0.002)
    if not bare:
        rs = np.random.RandomState(seed + 77)
        for sx in (-1, 1):
            # cable trays against the web, below the car's envelope
            xw = web_x(-1.10)
            sec = [(xw + 0.05, -1.10), (xw + 0.33, -1.10), (xw + 0.33, -1.03), (xw + 0.326, -1.03), (xw + 0.326, -1.096), (xw + 0.054, -1.096),
                   (xw + 0.054, -1.03), (xw + 0.05, -1.03)]
            K.bar([(sx * a, b) for a, b in sec], ysm, "galv", TRIM, tint=(0.85, 0.86, 0.86))
            cables = [(0.05, 0.028, "rubber"), (0.115, 0.020, "rubber"), (0.18, 0.030, "rubber"), (0.24, 0.016, "dark")] if sx < 0 else \
                     [(0.06, 0.034, "rubber"), (0.15, 0.022, "dark"), (0.22, 0.024, "rubber")]
            for dx, r, strip in cables:
                K.tube([(sx * (xw + 0.054 + r + dx), float(yy), -1.096 + r) for yy in ysm], r, strip, TRIM)
            for yb in tray_y:
                K.box((sx * (xw - 0.01), yb - 0.025, -1.14), (sx * (xw + 0.33), yb + 0.025, -1.10), "galv", IRON, tint=(0.62, 0.60, 0.58), grain="X")
                K.box((sx * (web_x(-1.08) + 0.012) - 0.012, yb - 0.045, -1.21), (sx * (web_x(-1.08) + 0.012) + 0.012, yb + 0.045, -0.95), "galv", IRON,
                      tint=(0.62, 0.60, 0.58), grain="Z", rot=(0, sx * 8.13, 0))
        # the maintenance walkway on +X: arms bolted under the soffit, stringers, grating, toe board, posts and two rails
        for yb in np.linspace(-(L / 2 - 1.25), L / 2 - 1.25, nseg // 2):
            yb = float(yb)
            K.box((0.12, yb - 0.04, -1.94), (2.06, yb + 0.04, -1.84), "galv", IRON, tint=(0.66, 0.64, 0.62), grain="X")
            K.box((0.05, yb - 0.09, -1.84), (0.55, yb + 0.09, -1.795), "dark", IRON, tint=(0.8, 0.78, 0.75), grain="X")
            K.box((2.008, yb - 0.0225, -1.81), (2.053, yb + 0.0225, -0.735), "galv", TRIM, tint=(0.9, 0.9, 0.9), grain="Z")
        for xs in (0.97, 2.03):
            K.bar([(xs - 0.025, -1.935), (xs + 0.025, -1.935), (xs + 0.025, -1.835), (xs - 0.025, -1.835)], ysm, "galv", TRIM, tint=(0.8, 0.8, 0.8))
        pitch = 2 * half / nseg
        for i in range(nseg):
            yc = -half + pitch * (i + 0.5)
            g = float(rs.uniform(0.80, 1.0))
            K.box((0.95, yc - pitch / 2 + 0.004, -1.835), (2.05, yc + pitch / 2 - 0.004, -1.80), "grating", TRIM, tint=(g, g, g), ch=0.003)
        K.bar([(2.044, -1.80), (2.05, -1.80), (2.05, -1.67), (2.044, -1.67)], ysm, "galv", TRIM, tint=(0.82, 0.82, 0.82))
        K.tube([(2.03, float(yy), -0.722) for yy in ysm], 0.022, "galv", TRIM)
        K.tube([(2.03, float(yy), -1.26) for yy in ysm], 0.017, "galv", TRIM)
    ob = finish(K, name, ground=False)
    check_envelope(ob, name)
    return ob


def check_envelope(ob, name):
    """Nothing of a beam may stand where the contract lets the car be."""
    P = shapes.verts_of(ob)
    x, z = np.abs(P[:, 0]), P[:, 2]
    bad = int((z > 0.02).sum()) + int(((x >= 1.46) & (x < 1.85) & (z >= -1.00)).sum()) + int(((x >= 0.90) & (x <= 1.46) & (z >= -1.00) & (z <= -0.60)).sum())
    yedge = np.abs(np.diff(np.sort(np.unique(np.round(P[:, 1], 4)))))
    log(f"{name}: bounds x {P[:, 0].min():.3f}..{P[:, 0].max():.3f}, y {P[:, 1].min():.3f}..{P[:, 1].max():.3f}, z {P[:, 2].min():.3f}..{P[:, 2].max():.3f}; "
        f"vertices inside the car's envelope: {bad}; tris {shapes.tri_count(ob)}")
    return bad


# ---------------------------------------------------------------- the pylon

FY = (0.58, 0.2256, 0.0, -0.2256, -0.58)        # where the long faces have vertices: under the bearings (x = +-0.30 on the head) and between
FX = (0.33, 0.0, -0.33)                         # the short faces: below the expansion joint
GROOVES = (-6.0, -9.0, -12.0, -15.0, -18.0)     # the joints between the pours of the shaft


def rr_ring(a, b, r, z, fyn=None):
    """28 points round a rectangle of half sizes a (x), b (y) with eased corners, from the (+x, +y) corner, anticlockwise seen from above."""
    c = r * (1.0 - math.sqrt(0.5))
    p = [(a - c, b - c)]
    p += [(a - r, b)] + [(f * (a - r), b) for f in FY] + [(-(a - r), b)]
    p += [(-(a - c), b - c)]
    p += [(-a, b - r)] + [(-a, f * (b - r)) for f in FX] + [(-a, -(b - r))]
    p += [(-(a - c), -(b - c))]
    p += [(-(a - r), -b)] + [(-f * (a - r), -b) for f in (FY if fyn is None else fyn)] + [(a - r, -b)]
    p += [(a - c, -(b - c))]
    p += [(a, -(b - r))] + [(a, -f * (b - r)) for f in FX] + [(a, b - r)]
    return [(x, y, z) for x, y in p]


def pylon_levels():
    """(z, half x, half y, corner, in a groove) from the head's top down to z = -20."""
    lv = [(-1.95, 1.42, 0.92, 0.10, False), (-1.98, 1.45, 0.95, 0.12, False), (-2.27, 1.45, 0.95, 0.12, False), (-2.55, 1.45, 0.95, 0.12, False)]
    for k in range(1, 7):
        t = k / 6.0
        s = t * t * (3 - 2 * t)
        lv.append((-2.55 - 1.45 * t, 1.45 - 0.65 * s, 0.95 - 0.35 * s, 0.12 - 0.02 * s, False))
    z = -4.5
    while z > -20.01:
        if any(abs(z - g) < 1e-6 for g in GROOVES):
            lv += [(z + 0.03, 0.80, 0.60, 0.10, False), (z + 0.012, 0.788, 0.588, 0.10, True), (z - 0.012, 0.788, 0.588, 0.10, True), (z - 0.03, 0.80, 0.60, 0.10, False)]
        else:
            lv.append((z, 0.80, 0.60, 0.10, False))
        z -= 0.5
    return lv


def pylon_tint(lv, seed):
    nr = len(lv)
    rs = np.random.RandomState(seed)
    z = np.array([l[0] for l in lv])
    t = np.ones((nr, 28, 3)) * np.array((1.0, 0.99, 0.965))
    col = 1.0 - 0.12 * rs.rand(28) ** 1.5                                   # streaks: every column its own tone
    pours = np.array((1.0, 0.94, 0.99, 0.92, 0.97, 0.95))[[sum(1 for g in GROOVES if zz < g) for zz in z]]
    t *= (pours[:, None] * col[None, :] * (1.0 - 0.05 * rs.rand(nr, 28)))[..., None]
    # the runs below the expansion joint: dark down both short faces, from the head to the ground
    s = np.interp(z, [-20.0, -9.0, -2.6, -1.95], [0.22, 0.38, 1.0, 1.0])
    for c, w in ((11, 0.66), (25, 0.50), (10, 0.34), (12, 0.30), (24, 0.22), (26, 0.26)):
        t[:, c] *= 1.0 + (np.array((0.40, 0.45, 0.36)) - 1.0) * (w * s)[:, None]
    # rust from the bearings: down the long faces of the head and into the flare
    s = np.interp(z, [-20.0, -6.5, -4.0, -2.55, -1.95], [0.0, 0.0, 0.2, 0.55, 0.85])
    for c, w in ((3, 1.0), (5, 0.8), (17, 0.9), (19, 1.0), (2, 0.25), (4, 0.3), (6, 0.2), (16, 0.25), (18, 0.3), (20, 0.2)):
        t[:, c] *= 1.0 + (np.array((0.76, 0.50, 0.32)) - 1.0) * (w * s)[:, None]
    for i, l in enumerate(lv):
        if l[4]:
            t[i] *= 0.6                                                      # dirt in the pour joints
    t[0] *= 0.7
    return np.clip(t.reshape(-1, 3), 0.0, 1.0)


def build_pylon(name="guideway_pylon", seed=3):
    K = Parts(seed)
    lv = pylon_levels()
    R = np.array([rr_ring(a, b, r, z) for (z, a, b, r, _) in lv])
    U = np.concatenate([np.zeros((len(lv), 1)), np.cumsum(np.linalg.norm(np.roll(R, -1, 1) - R, axis=2), 1)], 1)
    shaft = skin(R, "shaft", u=U, v=[-l[0] for l in lv], scale=1.0 / CT, off=(0.31, 0.07), smooth=50.0, mat=CONCRETE)
    kit.tint_array(shaft, pylon_tint(lv, seed))
    K.add(shaft)
    K.add(cap(R[0], "head_top", (0, 0, 1), uv_axes=(0, 1), scale=1.0 / CT, mat=CONCRETE), (0.55, 0.57, 0.52))
    # four bearings: a concrete plinth, a steel plate, the elastomer, the top plate that meets the beam's sole plate at z = -1.812
    for sx in (-1, 1):
        for sy in (-1, 1):
            cx, cy = sx * 0.30, sy * 0.36
            K.box((cx - 0.26, cy - 0.26, -1.96), (cx + 0.26, cy + 0.26, -1.866), "concrete", tint=(0.72, 0.72, 0.68), ch=0.012)
            K.box((cx - 0.22, cy - 0.22, -1.868), (cx + 0.22, cy + 0.22, -1.854), "dark", IRON, tint=(0.75, 0.70, 0.66))
            K.box((cx - 0.19, cy - 0.19, -1.856), (cx + 0.19, cy + 0.19, -1.822), "rubber", TRIM, ch=0.006)
            K.box((cx - 0.22, cy - 0.22, -1.824), (cx + 0.22, cy + 0.22, -1.812), "dark", IRON, tint=(0.75, 0.70, 0.66))
    # the downpipe from the joint: a hopper beside the head, down the flare and the shaft on the -X face
    path = [(-1.53, 0.42, -2.0), (-1.53, 0.42, -2.50)]
    for (z, a, b, r, _) in lv[4:10]:
        f = (1.45 - a) / 0.65
        path.append((-(a + 0.075), 0.42 - 0.22 * f, z - 0.03))
    path.append((-0.875, 0.20, -20.0))
    K.tube(path, 0.05, "galv", IRON, tint=(0.70, 0.68, 0.66), sides=8, caps=False)
    K.box((-1.62, 0.27, -2.10), (-1.44, 0.57, -1.96), "galv", IRON, tint=(0.70, 0.68, 0.66))
    for zb in (-5.0, -8.0, -11.0, -14.0, -17.0):
        K.box((-0.94, 0.11, zb - 0.02), (-0.80, 0.29, zb + 0.02), "galv", IRON, tint=(0.6, 0.57, 0.54))
    # the two beams that lie on the head shade it while the light is baked
    occ = [kit.block((2.8, 15.9, 0.4), (0, sy * 8.0, -0.2), chamfer=0.02) for sy in (-1, 1)] + [kit.block((1.3, 15.9, 1.4), (0, sy * 8.0, -1.1), chamfer=0.02) for sy in (-1, 1)]
    ob = finish(K, name, ground=False, occluders=occ)
    P = shapes.verts_of(ob)
    log(f"{name}: top of the bearings z = {P[:, 2].max():.4f} (the beam's sole plates start at -1.812); head top {HEAD_TOP}; tris {shapes.tri_count(ob)}")
    return ob


# ---------------------------------------------------------------- the foot

COLLAR = (0.95, 0.75, 0.13)
TAG = (-0.60, 0.65, 0.86)            # the tag's patch on the collar's -Y face: x from, x to, z from (its height follows the picture)


def cap_tint(P, seed):
    x, y, z = P[:, 0], P[:, 1], P[:, 2]
    t = np.ones((len(P), 3)) * np.array((0.97, 0.96, 0.93))
    n1, n2 = vnoise2(x, y, 1.3, seed), vnoise2(x, y, 0.45, seed + 1)
    t *= (0.80 + 0.20 * n1)[:, None]
    allv = np.ones(len(P), bool)
    e = np.minimum(2.2 - np.abs(x), 1.8 - np.abs(y))                         # moss and algae along the edges, in patches
    stain(t, allv, (0.48, 0.60, 0.34), np.clip(1.0 - e / 0.5, 0.0, 1.0) * np.clip((n2 - 0.30) / 0.4, 0.0, 1.0) * 0.8)
    stain(t, allv, (0.55, 0.66, 0.42), np.clip((y - 0.3) / 1.5, 0.0, 1.0) * np.clip((n1 - 0.4) / 0.4, 0.0, 1.0) * 0.55)       # the north side stays green
    d = np.maximum(np.abs(x) - COLLAR[0], np.abs(y) - COLLAR[1])               # damp round the collar
    stain(t, allv, (0.60, 0.62, 0.55), np.clip(1.0 - d / 0.35, 0.0, 1.0) * 0.7)
    w = np.clip(1.0 - np.abs(y - 0.20) / (0.10 + 0.30 * np.clip(-0.95 - x, 0.0, None)), 0.0, 1.0) * (x < -0.9)                # the wet fan below the outlet
    stain(t, allv, (0.36, 0.41, 0.31), w * 0.85)
    stain(t, allv, (0.55, 0.47, 0.36), np.clip((0.30 - z) / 0.3, 0.0, 1.0) * 0.7)                                             # soil splashed up the side
    return np.clip(t, 0.0, 1.0)


def collar_tint(z, col):
    """The collar's tint at height z for a column tone `col`: rising damp and algae in the bottom half metre, dirt on the top slope."""
    z = np.asarray(z, np.float64)
    t = np.ones((len(z), 3)) * np.array((0.98, 0.97, 0.94)) * np.asarray(col, np.float64)[:, None]
    t *= 1.0 + (np.array((0.44, 0.54, 0.36)) - 1.0) * (np.clip((0.9 - z) / 0.6, 0.0, 1.0) * 0.85)[:, None]
    t *= (1.0 - 0.2 * np.clip((z - 2.2) / 0.3, 0.0, 1.0))[:, None]
    return t


def tag_paint(x, z, wall, alpha_im):
    """The tag's paint (the GPT picture, sampled per vertex) over the wall's tint, inside the tag's rectangle."""
    x0, x1, z0 = TAG
    z1 = z0 + (x1 - x0) * alpha_im.shape[0] / alpha_im.shape[1]
    inside = (x >= x0 - 1e-6) & (x <= x1 + 1e-6) & (z >= z0 - 1e-6) & (z <= z1 + 1e-6)
    a = kit.sample_periodic(alpha_im, 0.004 + 0.992 * (x - x0) / (x1 - x0), 0.004 + 0.992 * (z - z0) / (z1 - z0))
    a = np.clip((a - 0.06) / 0.75, 0.0, 1.0) * 0.95 * (0.85 + 0.15 * vnoise2(x, z, 0.12, 9)) * inside
    return wall * (1.0 - a[:, None]) + np.array((0.05, 0.05, 0.058)) * a[:, None]


def build_foot(name, tag=False, seed=5):
    K = Parts(seed)
    rs = np.random.RandomState(seed)
    # the pile cap: a slab showing 0.35 m, its top a grid so the damp and the moss have somewhere to be
    nx, ny = 22, 18
    gx, gy = np.linspace(-2.17, 2.17, nx + 1), np.linspace(-1.77, 1.77, ny + 1)
    X, Y = np.meshgrid(gx, gy, indexing="ij")
    V = np.stack([X.ravel(), Y.ravel(), np.full(X.size, 0.35)], 1)
    i, j = np.meshgrid(np.arange(nx), np.arange(ny), indexing="ij")
    i, j = i.ravel(), j.ravel()
    F = np.stack([i * (ny + 1) + j, (i + 1) * (ny + 1) + j, (i + 1) * (ny + 1) + j + 1, i * (ny + 1) + j + 1], 1)
    top = shapes.from_arrays("cap_top", V, F.tolist(), V[F.ravel()][:, :2] / CT, smooth=False)
    shapes.set_material(top, CONCRETE)
    kit.tint_array(top, cap_tint(V, seed))
    K.add(top)
    per = [(gx[a], gy[0]) for a in range(nx + 1)] + [(gx[nx], gy[b]) for b in range(1, ny + 1)] + [(gx[a], gy[ny]) for a in range(nx - 1, -1, -1)] + \
          [(gx[0], gy[b]) for b in range(ny - 1, 0, -1)]
    rings = [[(x, y, 0.35) for x, y in per]] + [[(x * 2.20 / 2.17, y * 1.80 / 1.77, z) for x, y in per] for z in (0.32, 0.12, -0.10, -0.45)]
    skirt = skin(rings, "cap_side", v=[0.0, 0.042, 0.242, 0.462, 0.812], scale=1.0 / CT, off=(0.2, 0.6), smooth=50.0, mat=CONCRETE)
    kit.tint_array(skirt, cap_tint(np.asarray(rings).reshape(-1, 3), seed))
    K.add(skirt)
    # the collar round the shaft, up to 2.4 m, its top sloped in to the shaft. With a tag, its -Y face has a vertex every 1.6 cm
    # where the tag is, and the tag is painted into those vertices: one surface, nothing proud of the wall
    a, b, r = COLLAR
    zs = [0.30] + [0.5 + 0.2 * k for k in range(10)] + [2.40]
    fyn = list(FY)
    alpha_im = None
    if tag:
        alpha_im = 1.0 - img.luma(_load("tag"))
        x0, x1, z0 = TAG
        z1 = z0 + (x1 - x0) * alpha_im.shape[0] / alpha_im.shape[1]
        cell = 0.016
        xs = np.linspace(x0, x1, int(round((x1 - x0) / cell)) + 1)
        fyn = sorted([f for f in FY if not (x0 - 0.01 <= -f * (a - r) <= x1 + 0.01)] + [float(-x / (a - r)) for x in xs], reverse=True)
        zs = sorted([z for z in zs if not (z0 - 0.01 <= z <= z1 + 0.01)] + [float(z) for z in np.linspace(z0, z1, int(round((z1 - z0) / cell)) + 1)])
    R = np.array([rr_ring(a, b, r, z, fyn) for z in zs] + [rr_ring(0.806, 0.606, 0.10, 2.52, fyn)])
    U = np.concatenate([np.zeros((len(R), 1)), np.cumsum(np.linalg.norm(np.roll(R, -1, 1) - R, axis=2), 1)], 1)
    off = (0.57, 0.19)
    collar = skin(R, "collar", u=U, v=[z - 0.30 for z in zs] + [2.22], scale=1.0 / CT, off=off, smooth=50.0, mat=CONCRETE)
    base = np.array(rr_ring(a, b, r, 0.0))
    u_def = np.concatenate([[0.0], np.cumsum(np.linalg.norm(np.roll(base, -1, 0) - base, axis=1))])
    col_base = 1.0 - 0.10 * rs.rand(28) ** 1.5                          # every column its own tone: the rain's streaks

    def wall(x, z):
        """The collar's tint on its -Y face at (x, z)."""
        u = u_def[15] + (x + (a - r))
        return collar_tint(z, np.interp(u, u_def[:-1], col_base))

    T = []
    for k, ring in enumerate(R):
        t = collar_tint(np.full(len(ring), ring[0][2]), np.interp(U[k][:-1] * (u_def[-1] / U[k][-1]), u_def[:-1], col_base))
        if tag:
            m = np.abs(ring[:, 1] + b) < 1e-6
            t[m] = tag_paint(ring[m, 0], ring[m, 2], t[m], alpha_im)
        T.append(t)
    kit.tint_array(collar, np.concatenate(T))
    K.add(collar)
    K.tube([(-0.90, 0.20, 0.50), (-1.03, 0.20, 0.50), (-1.07, 0.20, 0.43)], 0.05, "galv", IRON, tint=(0.6, 0.57, 0.54), sides=8)
    occ = [kit.block((1.6, 1.2, 6.0), (0, 0, 5.4), chamfer=0.02)]
    ob = finish(K, name, ground=True, occluders=occ)
    if tag:
        # one even light per row over the tag's face: baked per vertex at 1.6 cm it would speckle
        P = shapes.verts_of(ob)
        m = (np.abs(P[:, 1] + b) < 1e-5) & (np.abs(P[:, 0]) <= a - r + 1e-5) & (P[:, 2] > 0.299) & (P[:, 2] < 2.401)
        C = kit.get_colour(ob)
        want = tag_paint(P[m, 0], P[m, 2], wall(P[m, 0], P[m, 2]), alpha_im)
        ao = C[m, :3].sum(1) / np.maximum(want.sum(1), 1e-6)
        zr = np.round(P[m, 2], 4)
        for zz in np.unique(zr):
            q = zr == zz
            ao[q] = float(np.median(ao[q]))
        C[np.where(m)[0], :3] = np.clip(want * ao[:, None], 0.0, 1.0)
        kit.set_colour(ob, C)
        log(f"{name}: tag face vertices {int(m.sum())}, painted dark {int((C[m, :3].max(1) < 0.1).sum())}; light on the face {ao.min():.3f}..{ao.max():.3f}")
    log(f"{name}: tris {shapes.tri_count(ob)}")
    return ob


# ---------------------------------------------------------------- the ivy

def surf(phi, z):
    """The point of the collar or the shaft at angle phi (from +X toward +Y) and height z above the ground, and the wall's normal there."""
    if z < 2.40:
        a, b = 0.95, 0.75
    elif z < 2.52:
        f = (z - 2.40) / 0.12
        a, b = 0.95 - 0.15 * f, 0.75 - 0.15 * f
    else:
        a, b = 0.80, 0.60
    c, s = math.cos(phi), math.sin(phi)
    ta, tb = a / max(abs(c), 1e-6), b / max(abs(s), 1e-6)
    if ta < tb:
        return np.array((c * ta, s * ta, z)), np.array((math.copysign(1.0, c), 0.0, 0.0))
    return np.array((c * tb, s * tb, z)), np.array((0.0, math.copysign(1.0, s), 0.0))


GREENS = [(0.022, 0.058, 0.020), (0.030, 0.075, 0.024), (0.040, 0.090, 0.028), (0.060, 0.115, 0.032)]
LEAF_RIM = [(0.0, -0.30), (0.50, -0.05), (0.34, 0.42), (0.0, 0.90), (-0.34, 0.42), (-0.50, -0.05)]


def build_ivy(name="guideway_pylon_ivy", seed=11):
    """Ivy that rooted beside the pile cap on the pylon's +Y side, crossed the cap and went up the collar and the shaft: real leaves
    (opaque, six triangles each) on runners, thick low down, ragged above, the highest runners near 5 m."""
    rng = random.Random(seed)
    up = np.array((0.0, 0.0, 1.0))
    runners, spots = [], []                      # spots: (point on the surface, normal there)
    for i in range(28):
        phi = math.radians(rng.gauss(95.0, 30.0))
        z = 0.36 + rng.uniform(0.0, 0.3)
        top = rng.uniform(3.9, 5.0) if i < 6 else min(0.9 + 4.3 * rng.random() ** 1.7, 4.9)
        drift = rng.gauss(0.0, 0.006)
        pts = []
        while z < top:
            pts.append(surf(phi, z))
            phi += drift + rng.gauss(0.0, 0.045)
            z += rng.uniform(0.07, 0.15)
        runners.append(pts)
        spots += pts
    for _ in range(260):                         # the mat low on the collar
        spots.append(surf(math.radians(rng.gauss(95.0, 36.0)), 0.36 + 1.5 * rng.random() ** 2))
    ground_runs = []
    for i in range(7):                           # across the cap from its +Y edge, and down that edge to the soil
        x = rng.uniform(-0.9, 0.9)
        pts = []
        y = 1.86
        for z in (0.0, 0.12, 0.26):
            pts.append((np.array((x + rng.gauss(0, 0.03), 1.80, z)), np.array((0.0, 1.0, 0.0))))
        while y > 0.78:
            pts.append((np.array((x, min(y, 1.78), 0.35)), up.copy()))
            x += rng.gauss(0.0, 0.05)
            y -= rng.uniform(0.07, 0.14)
        ground_runs.append(pts)
        spots += pts
    for _ in range(90):
        spots.append((np.array((rng.gauss(0.0, 0.6), rng.uniform(0.78, 1.5), 0.35)), up.copy()))
    V, F, C, S = [], [], [], []
    for p, n in spots:
        for _ in range(rng.randrange(3, 6)):
            t1 = np.cross(up, n) if abs(n[2]) < 0.5 else np.array((1.0, 0.0, 0.0))
            t2 = np.cross(n, t1)
            c = p + t1 * rng.gauss(0.0, 0.11) + t2 * rng.gauss(0.0, 0.09) + n * rng.uniform(0.018, 0.07)
            if abs(n[2]) < 0.5 and p[2] >= 0.36 and c[2] < 0.37:
                c[2] = 0.37 + rng.uniform(0.0, 0.05)
            ang = rng.gauss(math.pi, 0.85) if abs(n[2]) < 0.5 else rng.uniform(0.0, 2 * math.pi)       # on a wall the tips hang
            d = t1 * math.sin(ang) + t2 * math.cos(ang)
            nn = n + d * rng.uniform(-0.1, 0.5) + np.cross(n, d) * rng.uniform(-0.3, 0.3)
            nn /= np.linalg.norm(nn)
            ey = d - nn * float(np.dot(d, nn))
            ey /= np.linalg.norm(ey)
            ex = np.cross(ey, nn)
            sz = rng.uniform(0.06, 0.115) * (1.0 if p[2] < 3.0 else 0.85)
            r = rng.random()
            g = np.array((0.09, 0.16, 0.04) if r < 0.06 else (0.10, 0.07, 0.03) if r < 0.09 else GREENS[rng.randrange(4)]) * rng.uniform(0.8, 1.25)
            i0 = len(V)
            V.append(c + ey * 0.22 * sz + nn * 0.07 * sz)
            C.append(g * 0.72)
            S.append(0.15)
            for k, (lx, ly) in enumerate(LEAF_RIM):
                V.append(c + (ex * lx + ey * ly) * sz)
                C.append(g * (1.12 if k == 3 else 1.0))
                S.append(0.45 if k == 3 else 0.3)
            F += [(i0, i0 + 1 + k, i0 + 1 + (k + 1) % 6) for k in range(6)]
    V = np.array(V)
    leaves = shapes.from_arrays("ivy_leaves", V, F, np.zeros((len(F) * 3, 2)), smooth=True)
    shapes.set_material(leaves, LEAF)
    kit.tint_array(leaves, np.array(C))
    _sway(leaves, np.array(S))
    parts = [leaves]
    for pts in runners[:14] + ground_runs:
        if len(pts) < 3:
            continue
        path = [tuple(p + n * 0.012) for p, n in pts]
        st = shapes.sweep(shapes.circle_section(rng.uniform(0.006, 0.014), 3), path, cap_start=False, cap_end=False, name="stem")
        shapes.set_material(st, STEM)
        kit.tint(st, (0.075, 0.055, 0.04))
        _sway(st, np.zeros(len(st.data.vertices)))
        parts.append(st)
    # what the ivy grows on shades it while the light is baked
    occ = [kit.block((1.9, 1.5, 2.1), (0, 0, 1.35), chamfer=0.02), kit.block((1.6, 1.2, 6.0), (0, 0, 5.4), chamfer=0.02), kit.block((4.4, 3.6, 0.8), (0, 0, -0.05), chamfer=0.02)]
    ob = kit.finish(parts, name, ao=True, samples=32, strength=0.9, floor=0.35, ground=True)
    for o in occ:
        shapes.remove(o)
    me = ob.data
    s = np.empty(len(me.vertices) * 4, np.float32)
    me.color_attributes["sway"].data.foreach_get("color", s)
    col = kit.get_colour(ob)
    col[:, 3] = s.reshape(-1, 4)[:, 0]
    me.color_attributes.remove(me.color_attributes["sway"])
    me.color_attributes.active_color = me.color_attributes["Color"]
    kit.set_colour(ob, col)
    P = shapes.verts_of(ob)
    log(f"{name}: {len(F) // 6} leaves, {len(parts) - 1} stems, tris {shapes.tri_count(ob)}, up to z = {P[:, 2].max():.2f}, x {P[:, 0].min():.2f}..{P[:, 0].max():.2f}, y {P[:, 1].min():.2f}..{P[:, 1].max():.2f}")
    return ob


def _sway(ob, values):
    ca = ob.data.color_attributes.new("sway", "FLOAT_COLOR", "POINT")
    d = np.ones((len(ob.data.vertices), 4), np.float32)
    d[:, 0] = values
    ca.data.foreach_set("color", d.ravel())


# ---------------------------------------------------------------- export

SECTION = {"deck_width": 2.80, "deck_edge_depth": 0.40, "depth": 1.80, "guidance_rail": {"x": 1.42, "z": [-0.34, -0.04]},
           "stator": {"x": [1.06, 1.36], "z": [-0.56, -0.40]}, "walkway": {"side": "+x", "x": [0.95, 2.05], "z": -1.80, "handrail_top_z": -0.70},
           "joint": JOINT, "ring_every_m": 0.125, "longest_rigid_part_m": 1.0}


def export_all():
    lib.reset()
    gw_materials()
    which = ARGS.get("ids", "")
    want = (lambda i: not which or i in which.split(","))
    made = []

    def out(ob, asset_id, ground, notes, extra, **kw):
        e = {"era": 2050, "age": AGE, "texture_sets": TEXSETS}
        e.update(extra)
        side = wb.export_asset(ob, asset_id, "track", vertex_color="ACTIVE", ground=ground, notes=notes, extra=e, **kw)
        made.append((asset_id, side["tris"], side.get("wmask") is not None))
        shapes.remove(ob)
        log(f"exported {asset_id}")

    beam_note = ("Maglev guideway beam, precast concrete T section, along Y, origin at mid length on the running surface (z = 0). Ends at +-(length/2 - 0.015): "
                 "a 30 mm expansion joint at every pylon. A ring of vertices every 12.5 cm and no rigid part longer than 1 m: bends along a spline of 400 m radius and more. ")
    for asset_id, L, bare in (("guideway_beam_16m", 16.0, False), ("guideway_beam_8m", 8.0, False), ("guideway_beam_16m_bare", 16.0, True)):
        if want(asset_id):
            ob = build_beam(L, asset_id, bare=bare, seed=1 if L > 10 else 2)
            out(ob, asset_id, False, beam_note + ("No walkway, cable trays or handrail: for stations and tight places." if bare else
                                                   "Walkway, handrail and the larger cable tray are on +X; turn the beam half round to put them on the other side."),
                {"beam_length": L, "section": SECTION, "bare": bare}, wmask_ground_z=None)
    if want("guideway_pylon"):
        out(build_pylon(), "guideway_pylon", False,
            "Maglev guideway pylon. Origin at the running surface on its axis; head top at z = -1.95 (2.9 m across the line, 1.9 m along it), four bearings up to "
            "z = -1.812 where they meet the beams' sole plates; shaft 1.6 x 1.2 m down to z = -20, to be buried at the ground. Downpipe on the -X face. "
            "Pylon and foot may be turned half round together for variety.",
            {"head": {"top_z": HEAD_TOP, "x": 2.9, "y": 1.9}, "shaft": {"x": 1.6, "y": 1.2, "bottom_z": -20.0}, "bearing_top_z": -1.812, "spacing": 16.0},
            wmask_ground_z=None)
    for asset_id, tag in (("guideway_pylon_foot", False), ("guideway_pylon_foot_tag", True)):
        if want(asset_id):
            out(build_foot(asset_id, tag=tag), asset_id, True,
                "Foot of a guideway pylon. Origin on the ground on the pylon's axis: pile cap 4.4 x 3.6 m showing 0.35 m, collar 1.9 x 1.5 m round the shaft up to 2.4 m, "
                "the downpipe's outlet on -X. Algae, damp and soil splash are in the vertex colour." + (" This one carries a graffiti tag on its -Y face; use it on about one pylon in eight." if tag else ""),
                {"cap": {"x": 4.4, "y": 3.6, "top_z": 0.35}, "collar": {"x": 1.9, "y": 1.5, "top_z": 2.4}, "tag": tag})
    if want("guideway_pylon_ivy"):
        out(build_ivy(), "guideway_pylon_ivy", False,
            "Ivy for one guideway pylon in four: leaves (foliage_weeds, opaque, colour in COLOR_0, sway in its alpha) and stems only. Origin on the ground on the pylon's "
            "axis, same orientation as the foot; it climbs the +Y side of the cap, the collar and the shaft to about 5 m. For running heights of 7.5 m and more.",
            {"needs": "guideway_pylon_foot", "top_z": 5.0}, wmask=False)
    log("EXPORT DONE: " + ", ".join(f"{a} {t} tris{'' if w else ' (no mask)'}" for a, t, w in made))


# ---------------------------------------------------------------- review

RUN_H = 9.0
TURN = 200.0          # the line runs north-north-west to south-south-east, its walkway side toward the afternoon sun and the camera


def relief(X, Y):
    """The lie of the review ground: a valley floor that is not a table."""
    return 0.55 * np.sin(X / 31.0 + 0.7) * np.cos(Y / 47.0) + 0.35 * np.sin((X + Y) / 19.0)


def standin_train(nose_y, cars=2):
    """A plain stand-in for the maglev, to the rolling stock artist's numbers (body 3.44 m wide, roof at 3.86 m, skirts |x| 1.46..1.78 down to z = -0.92,
    lead car 26.0 m, middle car 24.8 m). Not an asset: only there so the guideway is seen carrying something."""
    body = kit._plain("standin_body", (0.74, 0.76, 0.78), 0.28)
    glass = kit._plain("standin_glass", (0.02, 0.025, 0.03), 0.08)
    obs = []

    def ring(y, e):
        zr, hw = 1.25 + 2.61 * e, 1.30 + 0.42 * e
        hs = [(0.0, zr), (0.70 * hw, zr - 0.06 * e - 0.02), (0.93 * hw, 0.55 + (zr - 0.55) * 0.88), (hw, 0.55 + (zr - 0.55) * 0.70), (hw, 0.55), (1.78, 0.30), (1.78, -0.92),
              (1.46, -0.92), (1.46, 0.08), (0.0, 0.08)]
        return [(x, y, z) for x, z in hs] + [(-x, y, z) for x, z in hs[-2:0:-1]]

    y = nose_y
    for k in range(cars):
        L = 26.0 if k == 0 else 24.8
        ys = [y + 0.15 + (L - 0.3) * i / 26.0 for i in range(27)]
        rings = [ring(yy, math.sin(min(1.0, (yy - ys[0]) / 8.5) * math.pi / 2) ** 0.8 if k == 0 else 1.0) for yy in ys]
        ob = skin(rings, f"standin_car_{k}", smooth=40.0)
        ob.data.materials.clear()
        ob.data.materials.append(body)
        obs.append(ob)
        for yy, toward in ((ys[0], (0, -1, 0)), (ys[-1], (0, 1, 0))):
            c = cap(rings[0] if toward[1] < 0 else rings[-1], "standin_end", toward)
            c.data.materials.clear()
            c.data.materials.append(body)
            obs.append(c)
        y0w = ys[0] + (9.5 if k == 0 else 1.2)
        for sx in (-1, 1):
            w = kit.block((0.02, ys[-1] - 1.2 - y0w, 0.85), (sx * 1.722, (ys[-1] - 1.2 + y0w) / 2, 2.35), chamfer=0.004)
            w.data.materials.clear()
            w.data.materials.append(glass)
            obs.append(w)
        y += L
    return obs


def review():
    """The review frames, from the EXPORTED build: seven spans on eight pylons at running height 9 m on the photographic meadow, low sun,
    neutral colour. One frame clean, the rest under the weathering preview at each sidecar's age."""
    from weather import assets, preview
    lib.reset()
    root = wb.export_dir()
    loaded, placed = {}, []
    M = Matrix.Rotation(math.radians(TURN), 4, "Z")

    def load(asset_id):
        if asset_id not in loaded:
            with open(os.path.join(root, "track", asset_id + ".json")) as f:
                side = json.load(f)
            ob = assets.import_glb(os.path.join(root, "track", asset_id + ".glb"), asset_id)
            if "wmask" in side:
                side["wmask"]["path"] = os.path.join(root, "track", side["wmask"]["file"])
                i = side["wmask"].get("texcoord", len(ob.data.uv_layers) - 1)
                if 0 <= i < len(ob.data.uv_layers):
                    ob.data.uv_layers[i].name = "wmask"
            ob.hide_render = ob.hide_viewport = True
            loaded[asset_id] = (ob, side)
        return loaded[asset_id]

    def put(asset_id, at, rz=0.0, ground=None, base=None):
        ob, side = load(asset_id)
        d = shapes.duplicate(ob, f"x_{asset_id}_{len(placed)}")
        d.hide_render = d.hide_viewport = False
        d.matrix_world = (base if base is not None else M) @ Matrix.Translation(Vector(at)) @ Matrix.Rotation(math.radians(rz), 4, "Z")
        placed.append((d, side, ground))
        return d

    def gz(x, y):
        w = M @ Vector((x, y, 0.0))
        return float(relief(np.array(w.x), np.array(w.y)))

    pyl = [-56.0 + 16.0 * i for i in range(8)]
    for i in range(6):
        put("guideway_beam_16m", (0, -48.0 + 16.0 * i, RUN_H), ground=-RUN_H)
    for yc in (44.0, 52.0):                                  # the last span as two short beams on an extra pylon
        put("guideway_beam_8m", (0, yc, RUN_H), ground=-RUN_H)
    pyl.append(48.0)
    bare = []
    for yp in pyl:
        turn = 180.0 if yp == -8.0 else 0.0
        z = gz(0, yp) - 0.03
        put("guideway_pylon", (0, yp, RUN_H), turn, ground=-RUN_H)
        put("guideway_pylon_foot_tag" if yp == -8.0 else "guideway_pylon_foot", (0, yp, z), turn)
        if yp in (8.0, -40.0):
            put("guideway_pylon_ivy", (0, yp, z))
        w = M @ Vector((0, yp, 0))
        bare.append((w.x, w.y, 3.4))
    # the train: the real one when it has landed, a plain stand-in otherwise
    train = []
    real = sorted(glob.glob(os.path.join(root, "rolling", "maglev_car_*.glb")))
    if real and "standin" not in ARGS:
        try:
            y = -2.0
            have = lambda a: os.path.exists(os.path.join(root, "rolling", a + ".glb"))  # noqa: E731
            consist = [("maglev_car_a", 0.0)] + ([("maglev_car_b", 0.0)] if have("maglev_car_b") else []) + \
                      [("maglev_car_a_rear", 0.0) if have("maglev_car_a_rear") else ("maglev_car_a", 180.0)]
            for aid, rz in consist:
                with open(os.path.join(root, "rolling", aid + ".json")) as f:
                    L = float(json.load(f).get("length") or 25.0)
                w = M @ Vector((0, y + L / 2, RUN_H))
                for ob, side, kind in assets.assemble(aid, at=tuple(w), rot_z=TURN + rz, weathered=False):
                    train.append(ob)
                y += L + 0.4
            log("train: the exported " + ", ".join(f"{a}{' turned' if rz else ''}" for a, rz in consist))
        except Exception as e:  # noqa: BLE001
            log(f"train: the exported cars failed to load ({e!r}); using the stand-in")
            for ob in train:
                shapes.remove(ob)
            train = []
    if not train:
        train = standin_train(-2.0)
        for ob in train:
            ob.matrix_world = M @ Matrix.Translation(Vector((0, 0, RUN_H)))
        log("train: the stand-in")
    sys.path.append(os.path.join(HERE, "..", "flora"))
    import scene as flora_scene
    ground = flora_scene.ground(size=320.0, step=1.0, seed=5, bare=bare, height=relief)
    ground.name = "_gw_ground"
    bpy.context.view_layer.update()
    everything = [d for d, _, _ in placed] + train + [ground]

    def P(x, y, z):
        return M @ Vector((x, y, z))

    GAME = dict(sun_az=292.0, sun_el=19.0)
    FOOT = dict(sun_az=205.0, sun_el=24.0)

    def shoot(name, shot, target, az, sun):
        try:
            wb.gamecam(everything, wb.out(name + ".jpg"), shot=shot, az=az, target=target, figure=False, ground=False, look="None", samples=SAMPLES, **sun)
            log("rendered " + name)
        except Exception as e:  # noqa: BLE001
            log(f"FAILED {name}: {e!r}")

    joint = ((26.0, 85.0, 2.8, 14.0), P(0.5, -8.0, 7.7), 250.0, GAME)
    only = ARGS.get("frames", "")
    want = (lambda n: not only or any(k in n for k in only.split(",")))
    if want("joint_clean"):
        shoot("gw_3_joint_clean", *joint)
    for d, side, g in placed:
        try:
            preview.apply(d, age=float(side.get("age", AGE)), damp=0.4, soot=0.15, category="track", mask=(side.get("wmask") or {}).get("path"), world=True, ground=g)
        except Exception as e:  # noqa: BLE001
            log(f"weathering preview failed on {d.name}: {e!r}")
    frames = [("gw_1_far", "far", P(0, -4.0, 5.0), 225.0, GAME),
              ("gw_2_mid", "mid", P(0, -6.0, 7.0), 225.0, GAME),
              ("gw_3_joint_weathered", *joint),
              ("gw_4_tag", (13.0, 85.0, 2.8, 9.0), P(0, -8.0, gz(0, -8.0) + 1.45), 172.0, FOOT),
              ("gw_5_ivy", (17.0, 85.0, 2.8, 11.0), P(0, 8.0, gz(0, 8.0) + 2.5), 185.0, FOOT),
              ("gw_6_under", (24.0, 50.0, 4.0, -12.0), P(0, -8.0, 7.2), 240.0, GAME),
              ("gw_7_otherside", "mid", P(0, -24.0, 7.0), 45.0, dict(sun_az=70.0, sun_el=24.0))]
    for name, shot, target, az, sun in frames:
        if want(name):
            shoot(name, shot, target, az, sun)
    if want("bend"):
        bend_check(load, everything, ground, shoot)
    log("REVIEW DONE")


def bend_check(load, everything, ground, shoot, radius=400.0):
    """Five beams bent to the tightest curve the contract allows (400 m), on pylons along the arc: a frame from above, and the numbers."""
    for o in everything:
        if o is not ground:
            o.hide_render = o.hide_viewport = True
    src, _ = load("guideway_beam_16m")
    P0 = shapes.verts_of(src)
    ye = np.sort(np.unique(np.round(P0[:, 1], 3)))
    me = src.data
    ev = np.empty(len(me.edges) * 2, np.int32)
    me.edges.foreach_get("vertices", ev)
    ev = ev.reshape(-1, 2)
    span = np.abs(P0[ev[:, 0], 1] - P0[ev[:, 1], 1])
    longest = float(span.max())
    log(f"bend check at R = {radius:.0f} m: longest edge along the beam {longest:.3f} m, so a straight part strays at most {longest ** 2 / (8 * radius) * 1000:.2f} mm from the curve; "
        f"{len(ye)} distinct stations along 16 m")
    bent = shapes.duplicate(src, "bent_beam")
    Pb = P0.copy()
    th = P0[:, 1] / radius
    Pb[:, 0] = radius - (radius - P0[:, 0]) * np.cos(th)
    Pb[:, 1] = (radius - P0[:, 0]) * np.sin(th)
    shapes.set_verts(bent, Pb)
    bent.hide_render = bent.hide_viewport = True
    base = Matrix.Rotation(math.radians(TURN), 4, "Z") @ Matrix.Translation(Vector((60.0, 0.0, 0.0)))
    objs = []

    def frame(theta):
        return base @ Matrix.Translation(Vector((radius * (1 - math.cos(theta)), radius * math.sin(theta), RUN_H))) @ Matrix.Rotation(-theta, 4, "Z")

    for k in range(-2, 3):
        d = shapes.duplicate(bent, f"bent_{k}")
        d.hide_render = d.hide_viewport = False
        d.matrix_world = frame(k * 16.0 / radius)
        objs.append(d)
    psrc, _ = load("guideway_pylon")
    for k in range(-3, 3):
        d = shapes.duplicate(psrc, f"bent_pylon_{k}")
        d.hide_render = d.hide_viewport = False
        d.matrix_world = frame((k + 0.5) * 16.0 / radius)
        objs.append(d)
    bpy.context.view_layer.update()
    # the joint between two bent neighbours, measured on the mesh
    a, b = objs[2], objs[3]
    Pa = np.array([a.matrix_world @ Vector(p) for p in Pb[P0[:, 1] > P0[:, 1].max() - 1e-3]])
    Pc = np.array([b.matrix_world @ Vector(p) for p in Pb[P0[:, 1] < P0[:, 1].min() + 1e-3]])
    dmin = min(float(np.min(np.linalg.norm(Pc - p, axis=1))) for p in Pa)
    dmax = max(float(np.min(np.linalg.norm(Pc - p, axis=1))) for p in Pa)
    log(f"bend check: the joint between two bent beams is {dmin * 1000:.1f} to {dmax * 1000:.1f} mm wide (30 mm straight)")
    everything2 = objs + [ground]
    c = base @ Vector((0.0, 0.0, RUN_H))
    try:
        wb.gamecam(everything2, wb.out("gw_8_bend_r400.jpg"), shot=(110.0, 135.0, 1.4, 52.0), az=225.0, target=c, figure=False, ground=False, look="None", samples=SAMPLES,
                   sun_az=292.0, sun_el=24.0)
        log("rendered gw_8_bend_r400")
    except Exception as e:  # noqa: BLE001
        log(f"FAILED gw_8_bend_r400: {e!r}")


def main():
    only = ARGS.get("only", "export").split(",")
    if "export" in only:
        export_all()
    if "review" in only:
        review()


if __name__ == "__main__":
    main()
