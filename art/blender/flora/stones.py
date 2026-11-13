"""River-worn and field stones: rock_a, rock_b, rock_c and their variants.

One local stone, a grey-buff gritstone, as water and frost leave it: rounded, irregular, never bedded or stacked, mostly
buried and widest at the ground. Each asset is a few stones of different sizes lying together.

  shape     every stone is a rounded irregular polytope (a dozen random planes round an ellipsoid, blended so the edges
            are worn), warped, dented with hollows, some with a frost crack; its centre lies below the ground, so the
            widest section is at the ground line. A signed distance field, meshed with OpenVDB.
  surface   photographs (art/2d/flora/stone_grit, stone_lichen; the shared moss) laid on by box projection and mixed by
            where things happen on a real stone: lichen on the dry tops, moss and soil in the hollows and creases, a dark
            damp foot. Baked once into the asset's own albedo, normal and ORM.
  in water  the engine stands an object placed on water with its origin AT THE WATER SURFACE (WbObjects.cpp), so local
            z = 0 is the water line there and the ground line on land. The mesh therefore goes on down below z = 0 (it is
            under water or under ground), is dark and green down there, and carries no painted water line: the wet band
            is the engine's, from local z.
  on land   <id>_collar: the longer grass that stands round a stone nobody mows. A separate, land-only mesh.

    tools/buildpc/bl.sh flora art/blender/flora/stones.py [--only=rock_a,rock_c2] [--noexport=1] [--render=1]
"""
import json
import math
import os
import sys
import time

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import bpy  # noqa: E402
import numpy as np  # noqa: E402

import fl  # noqa: E402
import lib  # noqa: E402
from lib import bake, export, img, sdf, shapes, uv  # noqa: E402
from ttd import wb  # noqa: E402

ARGS = dict(a[2:].split("=", 1) if "=" in a else (a[2:], "1") for a in (sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else []))
UP = fl.UP
WORK = fl.WORK
LIB = os.path.join(os.environ.get("TTD_TEXTURES", r"C:\ttd\textures"), "world")


# ================================================================ one stone, a cluster of stones

class Stone:
    """A rounded irregular polytope in its own frame: axes (a, b, c) half-sizes, centre, yaw and tilt."""

    def __init__(self, rng, centre, axes, yaw=0.0, tilt=0.0, planes=13, worn=0.15, flat_top=0.0, hollows=2, crack=0.0, split=0.0, fresh=0.0):
        self.c = np.asarray(centre, np.float64)
        self.ax = np.asarray(axes, np.float64)
        s = float(self.ax.min())
        self.s = s
        cy, sy, ct, st = math.cos(yaw), math.sin(yaw), math.cos(tilt), math.sin(tilt)
        self.R = np.array([[cy, -sy, 0], [sy, cy, 0], [0, 0, 1.0]]) @ np.array([[1.0, 0, 0], [0, ct, -st], [0, st, ct]])
        # The planes. The first is the top: a real boulder has a worn upper face, not a point (without it the random planes
        # meet in an apex and every stone is a cone). The rest are spread over the sphere, each pushed in by its own amount
        # from a fuller-than-ellipsoid body, so the shoulders stay broad.
        tl = 0.07 if flat_top else 0.24
        n = [fl.nrm(np.array([rng.normal(0, tl), rng.normal(0, tl), 1.0]))]
        for _ in range(600):
            if len(n) >= planes + 1:
                break
            d = fl.nrm(rng.normal(size=3))
            if all(float(d @ e) < 0.74 for e in n):
                n.append(d)
        self.n = np.array(n)
        sup = ((np.abs(self.n) * self.ax[None, :]) ** 1.5).sum(1) ** (1.0 / 1.5)
        self.h = sup * rng.uniform(0.74, 1.0, len(n))
        self.h[0] = sup[0] * (flat_top if flat_top else rng.uniform(0.80, 0.93))
        side = [i for i in range(1, len(n)) if self.n[i, 2] > -0.1]
        if side:
            self.h[side[int(rng.integers(0, len(side)))]] *= 0.80   # one face broken further back: an old fracture, long since worn
        self.k = worn * s                                     # how far the water has rounded the edges
        self.nz = sdf.Noise(int(rng.integers(1, 10 ** 6)))
        self.off = rng.uniform(0, 50, 3)
        self.hol = []
        for _ in range(hollows):                              # hollows: where rain stands and soil gathers
            u = fl.nrm(np.array([rng.normal(), rng.normal(), abs(rng.normal()) * 0.8 + 0.25]))
            rad = 1.0 / math.sqrt(((u / self.ax) ** 2).sum())
            r = rng.uniform(0.34, 0.62) * s                   # wide and shallow: a basin a few centimetres deep, not a scoop
            self.hol.append((u * (rad + rng.uniform(0.72, 0.84) * r), r))
        self.crack = None
        if crack or split:                                    # a joint the frost has found: a groove, or the stone in two
            cn = fl.nrm(np.array([rng.normal(), rng.normal(), rng.normal() * 0.35]))
            self.crack = (cn, rng.uniform(-0.25, 0.25) * s, crack, split)
        self.fresh = None
        if fresh:                                             # a face the frost broke off not long ago: flat, sharp-edged, clean
            a_ = rng.uniform(0, 6.28)
            fn = fl.nrm(np.array([math.cos(a_), math.sin(a_), rng.uniform(0.15, 0.45)]))
            fsup = ((np.abs(fn) * self.ax) ** 1.5).sum() ** (1.0 / 1.5)
            self.fresh = (fn, fsup * fresh)
        e = self.ax * 1.12 + 0.12 * s
        corners = np.array([[x, y, z] for x in (-1, 1) for y in (-1, 1) for z in (-1, 1)]) * e
        w = corners @ self.R.T + self.c
        self.lo, self.hi = w.min(0), w.max(0)

    def move(self, delta):
        delta = np.asarray(delta, np.float64)
        self.c = self.c + delta
        self.lo = self.lo + delta
        self.hi = self.hi + delta

    def fresh_dist(self, P):
        """Signed distance to the broken face's plane (negative inside the stone), with the unevenness of a real fracture."""
        q = (P - self.c) @ self.R
        fn, fh = self.fresh
        s = self.s
        return q @ fn - fh + 0.030 * s * self.nz.perlin((q * (2.1 / s) + 71.0).astype(np.float32)) + 0.008 * s * self.nz.perlin((q * (9.0 / s) + 5.0).astype(np.float32))

    def fresh_world(self):
        """The broken face's outward direction in world space."""
        return self.R @ self.fresh[0]

    def field(self, P, voxel):
        q = (P - self.c) @ self.R
        s = self.s
        f = 0.9 / s
        qq = (q * f + self.off).astype(np.float32)
        q = q + 0.075 * s * np.stack([self.nz.perlin(qq), self.nz.perlin(qq + 17.3), self.nz.perlin(qq + 41.9)], 1)
        v = (q @ self.n.T - self.h[None, :]) / self.k
        m = v.max(1)
        d = self.k * (m + np.log(np.exp(v - m[:, None]).sum(1)))
        d = d + 0.034 * s * self.nz.fbm((q * (2.4 / s) + self.off[::-1]).astype(np.float32), 3)
        for c, r in self.hol:
            rr = r * (1.0 + 0.16 * self.nz.perlin((q * (2.2 / s) + 13.1).astype(np.float32)))
            d = sdf.smax(d, rr - np.linalg.norm(q - c, axis=1), 0.5 * r)
        if self.crack is not None:
            cn, co, groove, split = self.crack
            pd = q @ cn - co + 0.035 * s * self.nz.perlin((q * (3.0 / s) + 7.7).astype(np.float32))
            if split:
                d = np.maximum(d, split * s - np.abs(pd))     # a gap right through
            else:
                d = d + groove * voxel * 2.6 * np.exp(-(pd / (1.3 * voxel)) ** 2)
        if self.fresh is not None:
            d = np.maximum(d, self.fresh_dist(P))             # a hard cut: the arris of a fresh break is sharp
        return d


class Cluster:
    def __init__(self, stones, sink, bedding=None):
        self.stones = stones
        self.sink = sink
        self.bedding = bedding                                 # (normal, [offsets along it], noise): the beds of an outcrop
        self.lo = np.min([s.lo for s in stones], 0)
        self.hi = np.max([s.hi for s in stones], 0)
        self.lo[2] = -sink - 0.05

    def field(self, P, voxel=0.02, index=False):
        P = np.asarray(P, np.float64)
        d = np.full(len(P), 1e3)
        idx = np.zeros(len(P), np.int32)
        for i, s in enumerate(self.stones):
            m = np.all((P > s.lo) & (P < s.hi), axis=1)
            if not m.any():
                continue
            dd = s.field(P[m], voxel)
            cur = d[m]
            if index:
                ii = idx[m]
                ii[dd < cur] = i
                idx[m] = ii
            d[m] = np.minimum(cur, dd)
        if self.bedding is not None:
            # Bedding planes: where a softer bed has weathered back there is a narrow groove, and the bed above stands a
            # centimetre or two proud. All the humps of an outcrop share the dip. The grooves come and go along their length,
            # so this never reads as courses of masonry.
            bn, offs, nz = self.bedding
            t = P @ bn
            along = nz.perlin((P * 1.3 + 9.0).astype(np.float32))
            g = np.zeros(len(P))
            ledge = np.zeros(len(P))
            for k, o in enumerate(offs):
                on = np.clip(0.55 + 1.6 * nz.perlin((P * 0.9 + 17.0 * (k + 1)).astype(np.float32)), 0.0, 1.0)
                g = np.maximum(g, on * np.exp(-((t - o) / (1.25 * voxel)) ** 2))
                ledge = ledge + (0.5 + 0.5 * np.tanh((t - o) / (1.5 * voxel))) * (1.0 if k % 2 else -1.0)
            d = d + 2.0 * voxel * g + 0.7 * voxel * ledge * (0.6 + 0.4 * along)
        d = np.maximum(d, -(P[:, 2] + self.sink))             # cut level below: nobody sees under the ground
        return (d, idx) if index else d


def _stone(rng, x, y, a, b, top, bury, **kw):
    """A stone at (x, y) whose ground section is about 2a x 2b and whose top stands `top` above the ground, `bury` of its
    half-height below the ground line (so it is widest at the ground or just under it). Built twice: the planes that shape
    a stone also lower it, so the first build is measured and the second is scaled to stand as asked."""
    seed = int(rng.integers(1, 10 ** 9))
    yaw = rng.uniform(0, 6.28)
    g = max(1.0 - bury ** 3, 0.05) ** (1.0 / 3.0) * 0.86

    def make(c):
        return Stone(np.random.default_rng(seed), (x, y, -bury * c), (a / g, b / g, c), yaw=yaw, **kw)
    c = top / (1.0 - bury)
    for _ in range(2):
        st = make(c)
        gx, gy = np.meshgrid(np.linspace(-0.6, 0.6, 9) * a, np.linspace(-0.6, 0.6, 9) * b, indexing="ij")
        zs = np.linspace(0.0, 2.2 * top + 0.2, 60)
        P = np.stack([np.repeat(x + gx.ravel(), len(zs)), np.repeat(y + gy.ravel(), len(zs)), np.tile(zs, gx.size)], 1)
        inside = st.field(P, 0.02) < 0.0
        got = float(P[inside, 2].max()) if inside.any() else 0.02
        c = c * float(np.clip(top / max(got, 0.02), 0.5, 3.0)) ** 0.9
    return make(c)


def _cobbles(rng, n, r0, r1, size, around=(0.0, 0.0), side=None):
    out = []
    for _ in range(n):
        th = rng.uniform(0, 6.28) if side is None else side + rng.normal(0, 0.7)
        r = rng.uniform(r0, r1)
        s = rng.uniform(*size)
        out.append(_stone(rng, around[0] + r * math.cos(th), around[1] + r * math.sin(th), s, s * rng.uniform(0.6, 0.9), s * rng.uniform(0.45, 0.8),
                          rng.uniform(0.3, 0.55), planes=8, worn=0.2, hollows=0, tilt=rng.normal(0, 0.15)))
    return out


def _against(big, small_stones, rng, overlap=0.25):
    """Moves each small stone out from the big ones until it lies against them and not in them: at most `overlap` of its own
    size inside. A cobble sunk halfway into a boulder's flank reads as a growth with a hole beside it."""
    for st in small_stones:
        for _ in range(8):
            p = np.array([[st.c[0], st.c[1], 0.02]])
            d = min(float(b.field(p, 0.02)[0]) for b in big)
            want = st.s * (1.0 - overlap)
            if d >= want:
                break
            c0 = np.mean([b.c[:2] for b in big], 0)
            out = st.c[:2] - c0
            n = float(np.linalg.norm(out))
            out = out / n if n > 1e-6 else np.array([1.0, 0.0])
            st.move((out[0] * (want - d + 0.01), out[1] * (want - d + 0.01), 0.0))
    return small_stones


# what each id is. Footprints follow the first set's (about 1.0 x 0.7, 2.5 x 1.8 and 3.6 x 2.8 m), so the map's placements hold.
def layout(aid, rng):
    if aid.startswith("rock_a"):                              # one stone you could step on, and what lies against it
        v = aid[6:]
        top = {"": 0.30, "2": 0.24, "3": 0.36}[v]
        st = [_stone(rng, 0.0, 0.0, 0.45, 0.32, top, 0.4, flat_top=0.72 if v != "3" else 0.0, hollows=1, worn=0.14, tilt=rng.normal(0, 0.06))]
        st += _against(st[:1], _cobbles(rng, {"": 2, "2": 2, "3": 1}[v], 0.42, 0.6, (0.09, 0.15), side=rng.uniform(0, 6.28)), rng, overlap=0.1)
        return Cluster(st, 0.32), 0.012, 12000, 1024
    if aid.startswith("rock_b"):                              # a boulder with a smaller one against it
        v = aid[6:]
        ang = rng.uniform(0, 6.28)
        main = _stone(rng, -0.25, 0.0, 0.82, 0.62, {"": 0.82, "2": 0.66, "3": 0.95}[v], 0.34, hollows=3 if v != "3" else 2, crack=1.0 if v == "2" else 0.0,
                      tilt=rng.normal(0, 0.1), fresh=0.56 if v == "3" else 0.0)
        st = [main]
        if v == "3":
            # the tall one lost a slab to the frost: a flat clean face, and the piece that came off lying at its foot, still angular
            fw = main.fresh_world()
            fx, fy = fl.nrm(np.array([fw[0], fw[1]]))
            st.append(_stone(rng, main.c[0] + fx * 0.95, main.c[1] + fy * 0.95, 0.36, 0.24, 0.22, 0.3, hollows=0, planes=7, worn=0.045, tilt=rng.normal(0, 0.2)))
            st.append(_stone(rng, main.c[0] - fx * 0.75 + fy * 0.3, main.c[1] - fy * 0.75 - fx * 0.3, 0.34, 0.28, 0.28, 0.4, hollows=1, tilt=rng.normal(0, 0.15)))
        else:
            st.append(_stone(rng, 0.78, 0.25 * math.sin(ang), 0.42, 0.34, {"": 0.40, "2": 0.48}[v], 0.38, hollows=1, tilt=rng.normal(0, 0.15)))
            st.append(_stone(rng, 0.25, -0.62, 0.28, 0.22, 0.2, 0.4, hollows=0, planes=9, worn=0.16))
        st += _against(st[:1], _cobbles(rng, 3, 0.95, 1.2, (0.1, 0.2), side=ang), rng)
        return Cluster(st, 0.5), 0.016, 26000, 2048
    v = aid[6:]
    if v == "3":                                              # a low outcrop: the country rock showing through the turf in three humps
        # (few hollows here: where a hollow's rim crossed a bed it left a thin overhanging lip that the bake could not reach)
        st = [_stone(rng, -0.95, 0.1, 0.85, 0.7, 0.62, 0.55, hollows=1, tilt=0.12),
              _stone(rng, 0.45, -0.15, 0.95, 0.72, 0.85, 0.5, hollows=0, tilt=-0.1),
              _stone(rng, 1.35, 0.55, 0.5, 0.42, 0.4, 0.55, hollows=0)]
        st += _against(st[:3], _cobbles(rng, 3, 0.9, 1.7, (0.1, 0.22)), rng)
        # it is bedded: the same beds run through all three humps, dipping gently
        dip, az = math.radians(rng.uniform(13, 20)), rng.uniform(0, 6.28)
        bn = np.array([math.sin(dip) * math.cos(az), math.sin(dip) * math.sin(az), math.cos(dip)])
        offs = np.cumsum(rng.uniform(0.11, 0.24, 6)) - 0.12
        return Cluster(st, 0.6, bedding=(bn, offs, sdf.Noise(int(rng.integers(1, 10 ** 6))))), 0.018, 40000, 2048
    # a great boulder, half buried, with a companion and the small stones the floods have left in its lee
    st = [_stone(rng, -0.2, 0.0, 1.42, 1.06, {"": 1.08, "2": 1.24}[v], 0.4, hollows=4, planes=15, split=0.035 if v == "2" else 0.0,
                 crack=0.0 if v == "2" else 1.0, tilt=rng.normal(0, 0.08))]
    ang = rng.uniform(0, 6.28)
    st.append(_stone(rng, 1.28 * math.cos(ang) - 0.2, 0.95 * math.sin(ang), 0.5, 0.4, 0.42, 0.4, hollows=1, tilt=rng.normal(0, 0.15)))
    st += _against(st[:1], _cobbles(rng, 4, 1.35, 1.7, (0.12, 0.26), around=(-0.2, 0.0), side=ang + 0.8), rng)
    return Cluster(st, 0.6), 0.02, 40000, 2048


IDS = ["rock_a", "rock_a2", "rock_a3", "rock_b", "rock_b2", "rock_b3", "rock_c", "rock_c2", "rock_c3"]
SEEDS = {"rock_a": 11, "rock_a2": 23, "rock_a3": 37, "rock_b": 5, "rock_b2": 19, "rock_b3": 31, "rock_c": 7, "rock_c2": 13, "rock_c3": 29}
WHAT = {
    "rock_a": "a river-worn stone about 0.9 m long, low and flat enough to step on, with two cobbles against it",
    "rock_a2": "a low flat stone about 0.9 m long with three cobbles",
    "rock_a3": "a rounder stone about 0.9 m long standing 0.36 m, with one cobble",
    "rock_b": "a boulder about 1.7 m long and 0.8 m high with a smaller one against it and cobbles in its lee",
    "rock_b2": "a lower boulder with a frost crack, a second stone and cobbles",
    "rock_b3": "a taller boulder, nearly a metre, that the frost has split a slab off: one flat, clean, sharp-edged face, the angular piece lying at its foot",
    "rock_c": "a great half-buried boulder, 2.9 m long and about 1.2 m high, with a companion stone and cobbles",
    "rock_c2": "a great boulder split in two by frost, about 1.4 m high, with a companion stone and cobbles",
    "rock_c3": "a low outcrop: three humps of the country rock showing through the ground, the highest 0.85 m, with its bedding weathered out in broken lines that dip gently",
}


# ================================================================ the surface

def stone_tex(name, tile_m, normal=1.0):
    """A photographic swatch -> tiling albedo and height PNGs in the work folder. Returns paths and the tile size."""
    import asset_textures as at
    os.makedirs(WORK, exist_ok=True)
    src = os.path.join(fl.SRC, name, name + ".png")
    base = os.path.join(WORK, name)
    key = json.dumps([name, os.path.getsize(src), tile_m, normal, "v2"])
    out = {"albedo": base + ".png", "height": base + "_h.png", "tile_m": tile_m}
    if os.path.exists(base + ".skey") and open(base + ".skey").read() == key and all(os.path.exists(out[k]) for k in ("albedo", "height")):
        return out
    a, _n, _r, h, info = at.process_swatch(img.load(src)[..., :3], tile_m, 1024, normal, (0.85, -0.06, 0.04), 0.125, "default", True)
    img.save(out["albedo"], a)
    img.save(out["height"], h)
    with open(base + ".skey", "w") as fh:
        fh.write(key)
    print(f"stone texture {name}: seam {info['seam_after']['score']}, albedo mean {info['albedo']['mean']}")
    return out


def _box_image(nt, coord, path, tile_m, data=False, blend=0.3):
    mp = nt.nodes.new("ShaderNodeMapping")
    mp.inputs["Scale"].default_value = (1.0 / tile_m,) * 3
    nt.links.new(coord, mp.inputs["Vector"])
    t = nt.nodes.new("ShaderNodeTexImage")
    t.image = bpy.data.images.load(path, check_existing=True)
    t.image.colorspace_settings.name = "Non-Color" if data else "sRGB"
    t.projection = "BOX"
    t.projection_blend = blend
    nt.links.new(mp.outputs["Vector"], t.inputs["Vector"])
    return t.outputs["Color"]


def source_material(grit, lichen):
    """The material of the high-resolution stone: three photographs mixed by the masks in its colour attributes
    m1 (R lichen, G moss, B soil, A damp and under-water) and m2 (R tone of the stone, G bleached top)."""
    m = bpy.data.materials.new("_stone_source")
    m.use_nodes = True
    nt = m.node_tree
    bsdf = nt.nodes["Principled BSDF"]
    co = nt.nodes.new("ShaderNodeTexCoord").outputs["Object"]

    def mix(a, b, f, kind="MIX"):
        x = nt.nodes.new("ShaderNodeMix")
        x.data_type = "RGBA"
        x.blend_type = kind
        for sock, v in ((0, f), (6, a), (7, b)):
            if isinstance(v, (float, int)):
                x.inputs[sock].default_value = float(v)
            elif isinstance(v, tuple):
                x.inputs[sock].default_value = v
            else:
                nt.links.new(v, x.inputs[sock])
        return x.outputs[2]

    def attr(name):
        a = nt.nodes.new("ShaderNodeAttribute")
        a.attribute_name = name
        sep = nt.nodes.new("ShaderNodeSeparateColor")
        nt.links.new(a.outputs["Color"], sep.inputs["Color"])
        return sep.outputs["Red"], sep.outputs["Green"], sep.outputs["Blue"], a.outputs["Alpha"]

    def maths(op, a, b):
        x = nt.nodes.new("ShaderNodeMath")
        x.operation = op
        for sock, v in ((0, a), (1, b)):
            if isinstance(v, (float, int)):
                x.inputs[sock].default_value = float(v)
            else:
                nt.links.new(v, x.inputs[sock])
        return x.outputs[0]

    lich, moss, soil, damp = attr("m1")
    tone, bleach, fresh, _a = attr("m2")
    stone = _box_image(nt, co, grit["albedo"], grit["tile_m"])
    stone_h = _box_image(nt, co, grit["height"], grit["tile_m"], True)
    lic = _box_image(nt, co, lichen["albedo"], lichen["tile_m"])
    lic_h = _box_image(nt, co, lichen["height"], lichen["tile_m"], True)
    e = json.load(open(os.path.join(LIB, "index.json")))["textures"]
    mo = [x for x in e if x["name"] == "moss"][0]
    mos = _box_image(nt, co, os.path.join(LIB, mo["files"]["albedo"]), mo["covers_m"][0])
    mos_h = _box_image(nt, co, os.path.join(LIB, mo["files"]["height"]), mo["covers_m"][0], True)

    big_h = _box_image(nt, co, grit["height"], grit["tile_m"] * 3.1, True)
    rot = nt.nodes.new("ShaderNodeMapping")                    # and once more, larger still and turned, so the relief has no one grain size
    rot.inputs["Rotation"].default_value = (0.5, 0.9, 0.35)
    rot.inputs["Location"].default_value = (0.37, 0.11, 0.53)
    nt.links.new(co, rot.inputs["Vector"])
    huge_h = _box_image(nt, rot.outputs["Vector"], grit["height"], grit["tile_m"] * 7.3, True, blend=0.4)
    tn = nt.nodes.new("ShaderNodeCombineColor")
    for s_ in ("Red", "Green", "Blue"):
        nt.links.new(tone, tn.inputs[s_])
    col = mix(stone, tn.outputs["Color"], 1.0, "MULTIPLY")                  # each stone its own tone, darker low down
    col = mix(col, (1.10, 1.0, 0.86, 1.0), 1.0, "MULTIPLY")                 # the bridges' grey-buff: the photograph is a little cold
    bt = nt.nodes.new("ShaderNodeCombineColor")                             # broad blotches of tone from the photograph's relief at 3x
    blot = maths("ADD", 0.70, maths("ADD", maths("MULTIPLY", big_h, 0.26), maths("MULTIPLY", huge_h, 0.34)))
    for s_ in ("Red", "Green", "Blue"):
        nt.links.new(blot, bt.inputs[s_])
    col = mix(col, bt.outputs["Color"], 1.0, "MULTIPLY")
    col = mix(col, (0.62, 0.60, 0.55, 1.0), maths("MULTIPLY", bleach, 0.32))   # bleached and dry on top
    # lichen comes in through its own relief, so its edge is ragged like the photograph's and not a soft blend
    lf = maths("MULTIPLY", lich, 1.0)
    lsel = nt.nodes.new("ShaderNodeMapRange")
    lsel.inputs["From Min"].default_value = 0.42
    lsel.inputs["From Max"].default_value = 0.58
    nt.links.new(maths("ADD", lf, maths("MULTIPLY", maths("SUBTRACT", lic_h, 0.5), 0.35)), lsel.inputs["Value"])
    col = mix(col, lic, lsel.outputs["Result"])
    msel = nt.nodes.new("ShaderNodeMapRange")
    msel.inputs["From Min"].default_value = 0.40
    msel.inputs["From Max"].default_value = 0.60
    nt.links.new(maths("ADD", moss, maths("MULTIPLY", maths("SUBTRACT", mos_h, 0.5), 0.5)), msel.inputs["Value"])
    col = mix(col, mix(mos, (0.50, 0.56, 0.40, 1.0), 1.0, "MULTIPLY"), msel.outputs["Result"])
    col = mix(col, (0.17, 0.135, 0.095, 1.0), maths("MULTIPLY", soil, 0.8))                   # soil in the hollows (earth, not a black hole)
    # a freshly broken face: the stone as it is inside, paler and warmer, with nothing growing on it yet
    col = mix(col, mix(stone, (1.30, 1.17, 0.98, 1.0), 1.0, "MULTIPLY"), fresh)
    col = mix(col, mix(col, (0.36, 0.40, 0.25, 1.0), 1.0, "MULTIPLY"), damp)                 # the damp foot; below the line, dark and green
    nt.links.new(col, bsdf.inputs["Base Color"])
    rough = maths("ADD", 0.86, maths("MULTIPLY", msel.outputs["Result"], 0.08))
    nt.links.new(maths("SUBTRACT", rough, maths("MULTIPLY", damp, 0.12)), bsdf.inputs["Roughness"])
    # relief: the stone's grain and pits, the lichen's crust, the moss cushions
    hgt = maths("ADD", maths("MULTIPLY", stone_h, 1.0), maths("MULTIPLY", lsel.outputs["Result"], maths("MULTIPLY", lic_h, 0.5)))
    hgt = maths("ADD", hgt, maths("ADD", maths("MULTIPLY", big_h, 1.5), maths("MULTIPLY", huge_h, 2.4)))
    hgt = maths("ADD", hgt, maths("MULTIPLY", msel.outputs["Result"], maths("ADD", maths("MULTIPLY", mos_h, 1.6), 0.6)))
    bump = nt.nodes.new("ShaderNodeBump")
    bump.inputs["Strength"].default_value = 1.0
    bump.inputs["Distance"].default_value = 0.006
    nt.links.new(hgt, bump.inputs["Height"])
    nt.links.new(bump.outputs["Normal"], bsdf.inputs["Normal"])
    return m


def _vertex_normals(ob):
    n = np.empty(len(ob.data.vertices) * 3, np.float32)
    ob.data.vertex_normals.foreach_get("vector", n)
    return n.reshape(-1, 3).astype(np.float64)


def paint_masks(high, cl, rng, voxel):
    """Where things happen on a stone, per vertex of the high mesh: the colour attributes m1 and m2 (see source_material)."""
    P = shapes.verts_of(high)
    N = _vertex_normals(high)
    _d, idx = cl.field(P, voxel, index=True)
    up = N[:, 2]
    z = P[:, 2]
    nz = sdf.Noise(int(rng.integers(1, 10 ** 6)))

    def hollow(r):                                            # how closed in a point is at range r: 0 on a brow, 1 in a crease
        q = P + N * r
        return np.clip(1.0 - np.minimum(cl.field(q, voxel), q[:, 2] + 0.02) / r, 0.0, 1.0)
    h_s, h_m, h_l = hollow(0.05), hollow(0.14), hollow(0.36)
    occ = np.clip(0.5 * h_s + 0.8 * h_m + 0.7 * h_l, 0.0, 1.0)
    top = np.array([st.c[2] + st.ax[2] for st in cl.stones])[idx]              # roughly how high this stone stands
    rel = np.clip(z / np.maximum(top, 0.12), 0.0, 1.2)
    big = np.clip((top - 0.12) / 0.5, 0.0, 1.0)                                # cobbles get rolled: little grows on them
    n1 = nz.fbm((P * 1.7 + 3.0).astype(np.float32), 3)
    n2 = nz.fbm((P * 5.5 + 11.0).astype(np.float32), 2)
    n3 = nz.perlin((P * 0.8 + 29.0).astype(np.float32))
    sm = lambda a, b, x: np.clip((x - a) / (b - a), 0.0, 1.0) ** 2 * (3 - 2 * np.clip((x - a) / (b - a), 0.0, 1.0))  # noqa: E731
    # lichen: on the dry, open tops and shoulders, in drifts; none in the wet foot or in the hollows
    lich = sm(-0.05, 0.55, up) * sm(0.25, 0.6, rel + 0.25 * n1) * (1.0 - sm(0.25, 0.6, occ)) * (0.35 + 0.65 * sm(-0.25, 0.2, n1)) * (0.25 + 0.75 * big)
    lich = np.clip(lich * 1.7 + 0.12 * n2, 0.0, 1.0)
    # moss: in the creases between stones and low on the damp, shaded side (one side per asset), not on open faces
    crease = np.clip(0.3 * h_m + 0.95 * h_l, 0.0, 1.0)
    sd = rng.uniform(0, 6.28)
    shade = N[:, 0] * math.cos(sd) + N[:, 1] * math.sin(sd)
    moss = sm(0.5, 0.85, crease) * sm(-0.3, 0.3, up) + 0.7 * sm(0.30, 0.06, z) * sm(-0.2, 0.5, shade + 0.6 * n3) * sm(-0.5, 0.2, up)
    moss = np.clip(moss * (1.0 + 0.7 * n2 + 0.5 * n1), 0.0, 1.0) * sm(-0.02, 0.03, z)
    soil = sm(0.5, 0.85, occ) * sm(0.45, 0.85, up) * sm(0.02, 0.06, z)
    damp = np.maximum(0.55 * sm(0.16, 0.0, z + 0.03 * n2), sm(0.02, -0.06, z))                 # a darker foot; below the line, dark
    fresh = np.zeros(len(P))
    for i, st in enumerate(cl.stones):                         # the broken face: where the surface lies on the fracture plane
        if st.fresh is not None:
            own = idx == i
            fresh[own] = sm(1.6 * voxel, 0.4 * voxel, np.abs(st.fresh_dist(P[own]))) * sm(-0.02, 0.05, z[own])
    lich, moss, soil = lich * (1.0 - fresh), moss * (1.0 - fresh), soil * (1.0 - fresh)
    m1 = np.stack([lich, moss, soil, damp], 1)
    stone_tone = np.random.default_rng(int(rng.integers(1, 10 ** 6))).uniform(0.74, 1.0, len(cl.stones))[idx]
    tone = stone_tone * (0.66 + 0.34 * sm(0.0, 0.55, rel)) * (1.0 - 0.30 * sm(0.3, 0.95, occ)) * (1.0 + 0.14 * n1 + 0.05 * n2)
    bleach = sm(0.3, 0.9, up) * sm(0.45, 0.95, rel) * (1.0 - occ) * (1.0 - fresh)
    m2 = np.stack([np.clip(tone, 0.0, 1.0), bleach, fresh, np.ones_like(tone)], 1)
    for name, a in (("m1", m1), ("m2", m2)):
        ca = high.data.color_attributes.new(name, "FLOAT_COLOR", "POINT")
        ca.data.foreach_set("color", np.ascontiguousarray(a, np.float32).ravel())
    return {"lichen": float(lich.mean()), "moss": float(moss.mean()), "fresh": float(fresh.mean())}


# ================================================================ build, bake, export

def build(aid, seed=None):
    """One rock asset: {"id", "mesh" (textured, unwrapped), "cluster", "tex", ...}."""
    t0 = time.time()
    rng = np.random.default_rng((seed or SEEDS[aid]) * 9973 + 5)
    cl, voxel, tris, size = layout(aid, rng)
    high = sdf.mesh(lambda P: cl.field(P, voxel), cl.lo - 4 * voxel, cl.hi + 4 * voxel, voxel, name="_" + aid + "_high")
    # the origin goes to the middle of the footprint
    P = shapes.verts_of(high)
    shift = np.array([(P[:, 0].min() + P[:, 0].max()) / 2, (P[:, 1].min() + P[:, 1].max()) / 2, 0.0])
    for st in cl.stones:
        st.c -= shift
        st.lo -= shift
        st.hi -= shift
    cl.lo -= shift
    cl.hi -= shift
    shapes.set_verts(high, P - shift)
    for p in high.data.polygons:
        p.use_smooth = True
    stats = paint_masks(high, cl, rng, voxel)
    high.data.materials.clear()
    high.data.materials.append(source_material(stone_tex("stone_grit", 1.2), stone_tex("stone_lichen", 1.0)))
    low = shapes.duplicate(high, aid)
    for name in ("m1", "m2"):
        low.data.color_attributes.remove(low.data.color_attributes[name])
    low.data.materials.clear()
    low.data.materials.append(bpy.data.materials.new("_bake_low"))
    sdf.decimate(low, tris=tris)
    for p in low.data.polygons:
        p.use_smooth = True
    uv.smart(low, angle=66.0, margin=0.004)
    st = uv.stats(low, size)
    bake._prepare_scene(True)
    out_dir = os.path.join(WORK, "rocks")
    os.makedirs(out_dir, exist_ok=True)
    ex, ray = 2.0 * voxel, 9.0 * voxel                         # a long ray: a short one leaves black texels under a ledge
    paths = {k: os.path.join(out_dir, f"{aid}_{k}.png") for k in ("albedo", "normal", "orm")}
    import hashlib
    key = hashlib.sha1(open(os.path.abspath(__file__), "rb").read()).hexdigest()[:16] + f":{aid}:{seed or SEEDS[aid]}:{tris}:{size}:{len(low.data.vertices)}"
    keyf = os.path.join(out_dir, aid + ".bkey")
    if "nocache" not in ARGS and os.path.exists(keyf) and open(keyf).read() == key and all(os.path.exists(p) for p in paths.values()):
        print(f"{aid}: baked textures taken from the cache (same script, same mesh)")
    else:
        alb = bake.bake_one(low, [high], "DIFFUSE", size, 4, ex, ray, pass_filter={"COLOR"})
        nrm = bake.bake_one(low, [high], "NORMAL", size, 4, ex, ray)
        rgh = bake.bake_one(low, [high], "ROUGHNESS", size, 4, ex, ray)
        ao = bake.bake_one(low, [high], "AO", size, 24, ex, ray)
        img.save(paths["albedo"], img.to_srgb(np.clip(alb[..., :3], 0.0, 1.0)))
        img.save(paths["normal"], nrm[..., :3])
        aoc = np.clip(0.35 + 0.65 * ao[..., 0], 0.0, 1.0)
        bake.pack_orm(aoc, np.clip(rgh[..., 0], 0.3, 1.0), 0.0, paths["orm"])
        with open(keyf, "w") as fh:
            fh.write(key)
    shapes.remove(high)
    low.data.materials.clear()
    low.data.materials.append(export.pbr_material("m_stone_rubble", paths["albedo"], paths["normal"], paths["orm"], 0.88))
    lo, hi = shapes.bounds([low])
    print(f"{aid}: {len(cl.stones)} stones, {hi.x - lo.x:.2f} x {hi.y - lo.y:.2f} m, {hi.z:.2f} m above the line, {-lo.z:.2f} m below; "
          f"{shapes.tri_count(low)} tris, {size} px at {st['px_per_m']:.0f} px/m, lichen {stats['lichen']:.2f}, moss {stats['moss']:.2f}, fresh {stats['fresh']:.3f}, {time.time() - t0:.0f} s")
    return {"id": aid, "mesh": low, "cluster": cl, "voxel": voxel, "height": float(hi.z), "size": (float(hi.x - lo.x), float(hi.y - lo.y))}


def build_collar(rock, seed=1):
    """The longer grass round a stone on land: blades where the stone meets the ground, in tussocks with gaps, leaning away."""
    import small
    aid, cl, voxel = rock["id"], rock["cluster"], rock["voxel"]
    rng = np.random.default_rng(seed * 131 + len(aid) + sum(map(ord, aid)))
    nz = sdf.Noise(seed + 3)
    lo, hi = cl.lo - 0.5, cl.hi + 0.5
    n = int((hi[0] - lo[0]) * (hi[1] - lo[1]) * 520)
    xy = np.stack([rng.uniform(lo[0], hi[0], n), rng.uniform(lo[1], hi[1], n)], 1)
    P = np.concatenate([xy, np.full((n, 1), 0.04)], 1)
    d = cl.field(P, voxel)
    patch = nz.fbm((P * 1.6 + 5.0).astype(np.float32), 2)
    keep = (d > 0.015) & (d < 0.30) & (rng.random(n) < np.clip(1.25 - d / 0.24, 0.0, 1.0) * np.clip(0.55 + 1.6 * patch, 0.0, 1.0))
    P, d = P[keep], d[keep]
    e = 0.03
    g = np.stack([cl.field(P + (e, 0, 0), voxel) - cl.field(P - (e, 0, 0), voxel), cl.field(P + (0, e, 0), voxel) - cl.field(P - (0, e, 0), voxel)], 1)
    out = fl.nrm(np.concatenate([g, np.zeros((len(P), 1))], 1))
    tan = fl.nrm(UP[None, :] + out * rng.uniform(0.05, 0.45, len(P))[:, None] + rng.normal(0, 0.08, (len(P), 3)))
    P[:, 2] = 0.0
    sites = {"pos": P, "tan": tan, "sway": np.zeros(len(P)), "grp": np.zeros(len(P), np.int64), "i": np.arange(len(P))}
    F = dict(small.GRASS, size=0.46, weights=(1, 1, 0.8, 1, 0.5, 1), size_var=(0.45, 1.2))
    at = small._sheet_atlas("blades_grass", small.BLADES, F["stations"], F["blade"], "_blades")
    arr = fl.leaf_mesh(sites, at, F, rng, small._Centre(), None)
    parts = [(arr, fl.leaf_material("foliage_grass", at, rough=0.55, through=0.4))]
    import herbs
    nh = max(2, int(len(P) / 26))
    pick = rng.choice(len(P), nh, replace=False)
    heads, _at = herbs.seed_heads(rng, P[pick], heights=(0.5, 0.85))        # real stems with heads of separate spikelets, not cut-outs
    parts.append((heads, parts[0][1]))
    ob = fl.tri_mesh_multi(aid + "_collar", parts)
    print(f"{aid}_collar: {len(P)} blades, {nh} seed heads, {shapes.tri_count(ob)} tris")
    return {"id": aid + "_collar", "mesh": ob}


NOTE = ("{what}. One local stone, a grey-buff gritstone, river-worn: lichen on the dry tops, moss and soil in the hollows and creases, a darker "
        "damp foot (all in the textures; no vertex colour). THE WATER LINE IS LOCAL z = 0: the engine stands a water object with its origin at the "
        "water surface, so in water everything below z = 0 is under water (the mesh goes on down {sink:.2f} m and is dark and green there) and on "
        "land z = 0 is the ground. No water line is painted: when the instance stands in water, darken and gloss the stone below about local "
        "z = +0.10 m (the wet band) from the engine's water height. Any rotation. Weathering class rubble (slot m_stone_rubble), mask in "
        "<id>_wmask.png; suggested age 0.35, as lichen and moss are already in the albedo.")


def export_rock(rock, collar=None, variants=None):
    aid = rock["id"]
    base = aid.rstrip("23")
    extra = {"species": "gritstone", "age": 0.35, "water_line_z": 0.0, "wet_band_m": 0.10, "above_line_m": round(rock["height"], 2),
             "land_only_parts": [{"mesh": aid + "_collar", "kind": "foliage", "at": [0, 0, 0]}] if collar else [],
             "variant_of": base if base != aid else None, "variants": variants or []}
    if aid == "rock_c" or aid.startswith("rock_c"):
        extra["changed"] = ("The first rock_c was a monolith 3.1 m tall. This one is a great half-buried boulder (rock_c, rock_c2) or a low outcrop "
                            "(rock_c3), at most 1.4 m above the ground or water line, on the same footprint.")
    cl = rock["cluster"]
    wb.export_asset(rock["mesh"], aid, "nature", vertex_color="NONE", ground=True, strict=False, wmask=True,
                    notes=NOTE.format(what=WHAT[aid][0].upper() + WHAT[aid][1:], sink=cl.sink), extra=extra)
    if collar:
        fl.export_mode(True)
        wb.export_asset(collar["mesh"], collar["id"], "nature", vertex_color="ACTIVE", ground=False, strict=False,
                        notes=f"The longer grass that stands round {aid} where nobody mows: real grass blades and a few seed heads as opaque cut geometry, "
                              f"on the stone's own origin. LAND ONLY: show it when the stone stands on the ground, never when it stands in water. "
                              f"Not in the stone's parts list (the engine would spawn it in the river too): it is listed under land_only_parts in {aid}.json. "
                              f"Vertex colour RGB multiplies base colour, A = sway (0 at the root). Cast no shadow.",
                        extra={"part_of": aid, "kind": "foliage", "land_only": True})
        fl.export_mode(False)


def main():
    only = [x for x in ARGS.get("only", "").split(",") if x]
    t00 = time.time()
    done, failed = [], []
    for aid in IDS:
        if only and aid not in only:
            continue
        lib.reset()
        try:
            rock = build(aid)
            collar = build_collar(rock)
            if "noexport" not in ARGS:
                base = aid.rstrip("23")
                export_rock(rock, collar, variants=[i for i in IDS if i != base and i.rstrip("23") == base] if aid == base else None)
        except Exception as e:  # noqa: BLE001  (one bad stone must not stop the rest)
            import traceback
            traceback.print_exc()
            failed.append(aid)
            print(f"== {aid}: FAILED {e!r}")
            continue
        if "render" in ARGS:
            import scene
            objs = [rock["mesh"], collar["mesh"]]
            scene.ground(size=60.0, step=0.5)
            for i, s in enumerate(("near", "macro")):
                wb.gamecam(objs, wb.out("rocks", f"{aid}_{i + 1:02d}_{s}.jpg"), shot=s, ground=False, look="None", samples=64, res=(1280, 720))
        done.append(aid)
        print(f"== {aid}: done")
    print(f"stones: {len(done)} assets in {time.time() - t00:.0f} s: {done}")
    if failed:
        print(f"stones: FAILED {failed}")
        sys.exit(1)


if __name__ == "__main__":
    main()
