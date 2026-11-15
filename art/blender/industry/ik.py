"""The industry kit: the village kit (vg.Geo, mats, parts, roof) plus what a working yard of 1905 is made of.

Every industry is built on the village kit so it shares its materials, its brick, slate and tile, and its finish with the
1905 houses it stands among. What is added here: the yard's own ground (cinder, mud, setts) with real puddles, heaps of
coal, spoil and muck, a standard-gauge siding with chairs and a buffer stop, open wagons, narrow-gauge tub ways and tubs,
round and square factory chimneys, iron-framed arched windows, corrugated iron, timber trestles and ropes.

Slots added to the village table (mats.SLOTS) and why their names are what they are (docs/art/weathering.md: the slot
name chooses the weathering class):
  m_coal, m_coal_spoil      coal and colliery spoil: no weathering class (they are the dirt)
  m_paving_cinder/_mud      the yard's ground: weathers as paving
  m_corrugated              corrugated iron: the photograph carries its rust, so it weathers as plain grime (an
                            m_iron_* name would rust it a second time and turn it to brown planks)
  m_hay_rick, m_hay_thatch, m_hay_straw   ricks, rick thatch, loose straw: no weathering class
  m_flour                   flour dust lying on things: matte
  glass_water_pond, glass_water_puddle    still water: reflective, not weathered
  nosnow_steel_track        the polished head of a rail: never weathered, never snowed on
"""
import math
import os
import random
import sys

import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.abspath(os.path.join(HERE, "..", "..", ".."))
for _p in (os.path.join(HERE, ".."), HERE):
    _p = os.path.abspath(_p)
    if _p not in sys.path:
        sys.path.insert(0, _p)
_VILLAGE = os.path.abspath(os.path.join(HERE, "..", "village"))
if _VILLAGE not in sys.path:
    sys.path.append(_VILLAGE)       # after this folder: the village has a registry.py and a build_all.py of its own

import mats  # noqa: E402
import vg  # noqa: E402
import parts as pt  # noqa: E402
import roof as rf  # noqa: E402
from lib.sdf import Noise  # noqa: E402

Z = np.array([0.0, 0.0, 1.0])
NZ = Noise(29)
srgb = mats.srgb

# ---------------------------------------------------------------- slots

EXTRA = {
    "m_coal": dict(tex="coal", world="coal", tile=1.35, rough=(0.62, -0.1, 0.05), flat=srgb("#2B2A2A"), normal=1.3),
    "m_coal_spoil": dict(tex="spoil_shale", tile=2.0, rough=(0.9, -0.05, 0.03), flat=srgb("#625E57"), normal=1.3, mean="#68635B", sat=0.85),
    "m_paving_cinder": dict(tex="cinder_ash", world="cinder_ash", tile=1.08, rough=(0.92, -0.04, 0.03), flat=srgb("#55524D"), normal=1.0),
    "m_paving_mud": dict(tex="mud_farmyard", world="mud_farmyard", tile=5.4, rough=(0.85, -0.08, 0.04), flat=srgb("#6A5A44"), normal=1.0),
    "m_paving_setts": dict(tex="cobble", world="cobblestone", tile=2.0, rough=(0.88, -0.06, 0.03), flat=srgb("#736B60"), normal=1.4),
    "m_corrugated": dict(tex="corrugated_iron", tile=1.5, rough=(0.62, -0.08, 0.05), flat=srgb("#6E6D69"), normal=1.6),
    "m_hay_rick": dict(tex="rick_sheaves", tile=1.5, rough=(0.92, -0.04, 0.02), flat=srgb("#A8915E"), normal=1.2, mean="#9E8A60", sat=0.75),
    "m_hay_thatch": dict(tex="thatch", world="thatch", tile=1.8, rough=(0.92, -0.04, 0.02), flat=srgb("#8C7E60"), normal=1.0),
    "m_hay_straw": dict(tex="field_stubble", world="field_stubble", tile=4.0, rough=(0.92, -0.04, 0.02), flat=srgb("#A08E62"), normal=0.8),
    "m_flour": dict(tex=None, tile=1.0, rough=0.95, flat=srgb("#D6D0C2")),
    "glass_water_pond": dict(tex=None, tile=1.0, rough=0.035, flat=(0.018, 0.024, 0.02), alpha=1.0),
    "glass_water_puddle": dict(tex=None, tile=1.0, rough=0.06, flat=(0.075, 0.062, 0.045), alpha=1.0),   # muddy; each yard tints it (coal-black, grey, brown)
    "nosnow_steel_track": dict(tex=None, tile=1.0, rough=0.28, flat=srgb("#8A8780"), metal=1.0),
}
for _k, _v in EXTRA.items():
    mats.SLOTS.setdefault(_k, _v)

_village_source = mats._source


def _own_texture(name):
    """This area's GPT-image textures: art/2d/industry/<name>/albedo.png, then night 3's art/2d/night3/<name>/
    (albedo.png, or the one PNG in the folder)."""
    p = os.path.join(ROOT, "art", "2d", "industry", name, "albedo.png")
    if os.path.exists(p):
        return p
    d = os.path.join(ROOT, "art", "2d", "night3", name)
    if os.path.isdir(d):
        if os.path.exists(os.path.join(d, "albedo.png")):
            return os.path.join(d, "albedo.png")
        pngs = sorted(f for f in os.listdir(d) if f.endswith(".png") and not f.startswith("ref_"))
        if pngs:
            return os.path.join(d, pngs[0])
    return None


def _source(name):
    """The village lookup, plus this area's GPT-image textures."""
    return _own_texture(name) or _village_source(name)


def slot(name, tex=None, **kw):
    """Registers a material slot whose texture may not exist yet (night 3's textures land during the night): with the
    texture when its PNG is there, else as a flat colour (kw 'flat'). kw as mats.SLOTS: tile, rough, flat, normal, mean,
    sat, metal, emit, alpha."""
    d = dict(kw)
    d["tex"] = tex if (tex and _own_texture(tex)) else None
    if d["tex"] is None:
        r = d.get("rough", 0.8)
        d["rough"] = r[0] if isinstance(r, tuple) else r
    mats.SLOTS[name] = d


mats._source = _source
_village_material = mats.material



def _material(slot):
    """The village material, with still water made what it is: dark, a mirror only at a glance (F0 of water, not of glass)."""
    m = _village_material(slot)
    if slot.startswith("glass_water") and not m.get("ik_water"):
        b = m.node_tree.nodes.get("Principled BSDF")
        b.inputs["Specular IOR Level"].default_value = 0.5
        b.inputs["Roughness"].default_value = EXTRA[slot]["rough"]
        b.inputs["Alpha"].default_value = 1.0
        try:
            m.surface_render_method = "DITHERED"
        except Exception:  # noqa: BLE001
            pass
        m["ik_water"] = 1
    return m


mats.material = _material

# ---------------------------------------------------------------- palette

BRICK = (1.0, 1.0, 1.0)
SOOT = srgb("#2E2B28")
IRON = mats.IRON
RUST = srgb("#6A4632")
TIMBER = (0.78, 0.74, 0.7)          # tint of m_timber_bare: old pitch pine gone grey, sooted
TAR = (0.7, 0.66, 0.62)             # tint of m_timber: tarred boards
OXIDE = srgb("#6B3A2C")             # red-oxide paint on wagons and ironwork, faded
GREYPAINT = srgb("#5C5B57")
LEAD = mats.LEAD
STONE = mats.STONE
STONE_GREY = mats.STONE_GREY
DARK = mats.DARK


def jit(c, rng, v=0.08, h=0.03):
    return vg.tint(c, rng, v, h)


def smooth(t):
    t = np.clip(t, 0.0, 1.0)
    return t * t * (3 - 2 * t)


# ---------------------------------------------------------------- ground

class Pad:
    """The yard's own ground: a grid over a rectangle a few centimetres proud of the levelled terrain, its rim sunk below
    z = 0 so no edge shows. Dips hold puddles (a flat water sheet set into the hollow: the shore is where the two meet, so it
    is as ragged as the ground). height(x, y) gives the surface for placing things on it."""

    def __init__(self, x0, x1, y0, y1, z=0.035, step=0.5, seed=0, relief=0.03, water=(1.0, 1.0, 1.0)):
        self.water = water
        self.x0, self.x1, self.y0, self.y1 = x0, x1, y0, y1
        self.z, self.step, self.seed, self.relief = z, step, seed, relief
        self.dips = []      # (cx, cy, rx, ry, depth, water)
        self.ruts = []      # (a, b, half_width, depth)
        self.bumps = []     # fn(X, Y) -> dz
        self.holes = []     # rectangles not covered (inside closed buildings)
        self.tints = []     # fn(X, Y) -> (N, 3) multiplier
        self.off = np.random.RandomState(seed).uniform(0, 60, 3)

    def dip(self, cx, cy, rx, ry, depth=0.1, water=True):
        self.dips.append((cx, cy, rx, ry, depth, water))

    def rut(self, a, b, hw=0.18, depth=0.05):
        self.ruts.append((np.asarray(a, float), np.asarray(b, float), hw, depth))

    def hole(self, x0, y0, x1, y1):
        self.holes.append((x0, y0, x1, y1))

    def _n(self, X, Y, f, k=0.0):
        P = np.stack([X.ravel() * f + self.off[0] + k, Y.ravel() * f + self.off[1], np.full(X.size, self.off[2] + k * 0.3)], 1).astype(np.float32)
        return NZ.fbm(P, 3).reshape(X.shape)

    def _dipfield(self, X, Y):
        out = np.zeros_like(X)
        for (cx, cy, rx, ry, depth, _w) in self.dips:
            ang = np.arctan2(Y - cy, X - cx)
            wob = 1.0 + 0.22 * np.sin(ang * 3 + cx) + 0.12 * np.sin(ang * 5 + cy * 1.7)
            d = np.hypot((X - cx) / rx, (Y - cy) / ry) / wob
            out = np.maximum(out, depth * smooth(1.25 - d * 1.05))
        return out

    def height(self, x, y):
        X, Y = np.atleast_1d(np.asarray(x, float)), np.atleast_1d(np.asarray(y, float))
        h = self._heights(X, Y)
        return float(h[0]) if h.size == 1 else h

    def _heights(self, X, Y):
        Zs = self.z + self.relief * self._n(X, Y, 0.35) + self.relief * 0.4 * self._n(X, Y, 1.3, 7.0)
        for fn in self.bumps:
            Zs = Zs + fn(X, Y)
        for (a, b, hw, depth) in self.ruts:
            d = b - a
            L2 = float(d @ d)
            t = np.clip(((X - a[0]) * d[0] + (Y - a[1]) * d[1]) / L2, 0, 1)
            dist = np.hypot(X - (a[0] + t * d[0]), Y - (a[1] + t * d[1]))
            Zs = Zs - depth * smooth(1.0 - dist / hw)
        Zs = Zs - self._dipfield(X, Y)
        e = np.minimum.reduce([X - self.x0, self.x1 - X, Y - self.y0, self.y1 - Y])
        rim = smooth(e / 0.7)
        return Zs * rim - 0.07 * (1 - rim)

    def build(self, g, slot, col, var=0.16, wet=0.42):
        nx = max(2, int(round((self.x1 - self.x0) / self.step)))
        ny = max(2, int(round((self.y1 - self.y0) / self.step)))
        xs, ys = np.linspace(self.x0, self.x1, nx + 1), np.linspace(self.y0, self.y1, ny + 1)
        # jitter the inner grid so no row of vertices lines up with a wall
        X, Y = np.meshgrid(xs, ys, indexing="ij")
        rs = np.random.RandomState(self.seed + 3)
        jx = rs.uniform(-0.18, 0.18, X.shape) * self.step
        jy = rs.uniform(-0.18, 0.18, X.shape) * self.step
        jx[0, :] = jx[-1, :] = 0
        jy[:, 0] = jy[:, -1] = 0
        X, Y = X + jx, Y + jy
        H = self._heights(X, Y)
        V = np.stack([X.ravel(), Y.ravel(), H.ravel()], 1)
        n = self._n(X, Y, 0.22, 3.0).ravel()
        n2 = self._n(X, Y, 0.9, 11.0).ravel()
        k = 1.0 + var * n + var * 0.5 * n2
        dipf = self._dipfield(X, Y).ravel()
        wetk = 1.0 - wet * smooth(dipf / 0.025)
        C = np.asarray(col, float)[None, :] * (k * wetk)[:, None]
        for fn in self.tints:
            C = C * fn(X.ravel(), Y.ravel())
        faces = []
        for i in range(nx):
            for j in range(ny):
                cx, cy = (xs[i] + xs[i + 1]) / 2, (ys[j] + ys[j + 1]) / 2
                if any(h[0] < cx < h[2] and h[1] < cy < h[3] for h in self.holes):
                    continue
                a = i * (ny + 1) + j
                faces.append((a, a + ny + 1, a + ny + 2, a + 1))
        g.add(V, faces, slot, C)
        # the water: one flat sheet per dip, a little below where its hollow meets the yard
        for (cx, cy, rx, ry, depth, water) in self.dips:
            if not water:
                continue
            zw = self.z - depth * 0.42
            m = 18
            pts = [(cx + 1.05 * rx * math.cos(2 * math.pi * i / m), cy + 1.05 * ry * math.sin(2 * math.pi * i / m), zw) for i in range(m)]
            g.add(pts, [tuple(range(m))], "glass_water_puddle", self.water)


def heap(g, cx, cy, rx, ry, h, slot, col, seed=0, top=0.0, segs=40, rings=12, rough=0.1, sink=0.1, rot=0.0, var=0.14, skirt=1.1, base=0.0, power=1.0,
         tint_fn=None):
    """A loose heap (coal, spoil, muck, sand): a polar grid, a cone at the angle of repose with a rounded crown and a toe that
    runs out under the ground, pushed about by noise. top: the flat-topped fraction of the radius (a tip's plateau).
    power > 1 makes the flanks concave (a tip that has spread). Returns height(x, y) above the heap's base."""
    rs = np.random.RandomState(seed)
    off = rs.uniform(0, 50, 3)
    ca, sa = math.cos(math.radians(rot)), math.sin(math.radians(rot))
    ts = np.concatenate([[0.0], np.linspace(0.07, 1.0, rings), [1.0 + (skirt - 1.0) * 0.5, skirt]])
    angs = np.linspace(0, 2 * math.pi, segs, endpoint=False)

    def prof(t):
        u = np.clip((np.asarray(t, float) - top) / max(1.0 - top, 1e-3), 0.0, 1.0)
        u0 = 0.16
        cone = (1.0 - u) ** power
        crown = 1.0 - power * (u0 / 2 + u * u / (2 * u0))       # the apex rounded off: loose stuff never stands in a point
        return np.where(u < u0, crown, cone)

    verts, cols = [], []
    for t in ts:
        for a in (angs if t > 0 else [0.0]):
            wob = 1.0 + 0.10 * NZ.fbm(np.array([[math.cos(a) * 1.3 + off[0], math.sin(a) * 1.3 + off[1], off[2]]], np.float32), 2)[0]
            r = t * wob
            lx, ly = r * rx * math.cos(a), r * ry * math.sin(a)
            x, y = cx + lx * ca - ly * sa, cy + lx * sa + ly * ca
            if t <= 1.0:
                z = h * prof(t)
            else:
                z = -sink * (t - 1.0) / (skirt - 1.0)
            q = np.array([[x * 0.55 + off[0], y * 0.55 + off[1], off[2] + 3.0]], np.float32)
            nz = float(NZ.fbm(q, 3)[0])
            nz2 = float(NZ.fbm(q * 3.1, 2)[0])
            if t <= 1.0:
                z += h * rough * (nz + 0.35 * nz2) * (0.25 + min(t, 1.0) ** 0.5)
            verts.append((x, y, base + z))
            kk = 1.0 + var * (nz * 0.8 + nz2 * 0.6)
            cols.append(np.asarray(col, float) * kk)
    V = np.array(verts)
    C = np.array(cols)
    if tint_fn is not None:
        C = C * tint_fn(V)
    faces = []
    nA = len(angs)
    for i in range(nA):
        faces.append((0, 1 + i, 1 + (i + 1) % nA))
    for r_ in range(len(ts) - 2):
        b0 = 1 + r_ * nA
        b1 = b0 + nA
        for i in range(nA):
            faces.append((b0 + i, b1 + i, b1 + (i + 1) % nA, b0 + (i + 1) % nA))
    g.add(V, faces, slot, C)

    def height(x, y):
        lx = (x - cx) * ca + (y - cy) * sa
        ly = -(x - cx) * sa + (y - cy) * ca
        t = math.hypot(lx / rx, ly / ry)
        return base + (h * float(prof(np.array(t))) if t <= 1.0 else 0.0)
    return height


def load(g, x0, x1, y0, y1, z, h, slot, col, seed=0, n=10, rough=0.25, p=1.6):
    """A load tipped into a box (a wagon, a tub, a cart): it fills the corners at z and heaps to z + h in the middle,
    lumpy, never a disc."""
    rs = np.random.RandomState(seed)
    off = rs.uniform(0, 50, 3)
    nx = max(3, int(n * (x1 - x0) / max(y1 - y0, 1e-6)))
    ny = n
    xs, ys = np.linspace(x0, x1, nx + 1), np.linspace(y0, y1, ny + 1)
    X, Y = np.meshgrid(xs, ys, indexing="ij")
    u = np.abs((X - (x0 + x1) / 2) / ((x1 - x0) / 2))
    v = np.abs((Y - (y0 + y1) / 2) / ((y1 - y0) / 2))
    d = np.maximum(u, v * 0.85 + u * 0.15)
    P = np.stack([X.ravel() * 2.3 + off[0], Y.ravel() * 2.3 + off[1], np.full(X.size, off[2])], 1).astype(np.float32)
    nz = NZ.fbm(P, 3).reshape(X.shape)
    H = z + h * (1.0 - np.clip(d, 0, 1) ** p) + h * rough * nz * (1.0 - 0.6 * d)
    V = np.stack([X.ravel(), Y.ravel(), H.ravel()], 1)
    C = np.asarray(col, float)[None, :] * (1.0 + 0.2 * nz.ravel())[:, None]
    faces = [(i * (ny + 1) + j, (i + 1) * (ny + 1) + j, (i + 1) * (ny + 1) + j + 1, i * (ny + 1) + j + 1) for i in range(nx) for j in range(ny)]
    g.add(V, faces, slot, C)


def lumps(g, pts, size, slot, col, rng, var=0.25):
    """Loose lumps (coal, stone): small irregular solids at the given points, each its own size and shade."""
    for p in pts:
        s = size * rng.uniform(0.55, 1.35)
        g.blob(p, (s, s * rng.uniform(0.7, 1.1), s * rng.uniform(0.45, 0.8)), slot, jit(col, rng, var, 0.02), seed=rng.randrange(99999), detail=0, lump=0.35)


def scatter_pts(rng, n, cx, cy, rx, ry, zfn=None, z=0.0):
    out = []
    for _ in range(n):
        a = rng.uniform(0, 2 * math.pi)
        r = math.sqrt(rng.uniform(0, 1))
        x, y = cx + r * rx * math.cos(a), cy + r * ry * math.sin(a)
        out.append((x, y, (zfn(x, y) if zfn else z) + 0.01))
    return out


# ---------------------------------------------------------------- rails

GAUGE_C = 0.7525      # rail centre lines either side of the track centre (1.435 m between the inner faces)


def siding(g, x0, x1, y, z, rng, stop=None, sleeper_col=(0.62, 0.58, 0.55), rust=1.0, chairs=True, gap=0.71):
    """A standard-gauge yard siding along X from x0 to x1 at y: sleepers half sunk in the ash at z, bullhead rails in
    chairs with their tops at z + 0.26, a dull rusty rail side and a bright head. stop: "x0"/"x1" for a buffer stop at that end.
    Returns the rail-top height."""
    rt = z + 0.26
    n = int((x1 - x0) / gap)
    for i in range(n):
        sx = x0 + (i + 0.5) * (x1 - x0) / n + rng.uniform(-0.04, 0.04)
        sk = rng.uniform(-2.5, 2.5)
        g.push(vg.translate(sx, y, 0) @ vg.rot_z(sk))
        tz = z + 0.07 + rng.uniform(-0.02, 0.015)
        g.box((-0.125, -1.3, z - 0.1), (0.125, 1.3, tz), "m_timber", jit(sleeper_col, rng, 0.14, 0.03), uvrot=True, uvoff=(rng.uniform(0, 3), rng.uniform(0, 3)))
        if chairs:
            for s in (-1, 1):
                g.box((-0.1, s * GAUGE_C - 0.11, tz - 0.01), (0.1, s * GAUGE_C + 0.11, tz + 0.045), "m_iron", jit(RUST, rng, 0.1, 0.02))
        g.pop()
    for s in (-1, 1):
        yc = y + s * GAUGE_C
        g.box((x0, yc - 0.032, z + 0.1), (x1, yc + 0.032, rt - 0.022), "m_iron", tuple(c * rust for c in jit(RUST, rng, 0.05)))
        g.box((x0, yc - 0.034, rt - 0.022), (x1, yc + 0.034, rt), "nosnow_steel_track", (0.9, 0.88, 0.86))
    if stop:
        xs = x0 + 0.4 if stop == "x0" else x1 - 0.4
        d = -1 if stop == "x0" else 1
        # a timber stop block on two posts, the rails turned up behind it
        for s in (-1, 1):
            g.beam((xs + d * 0.5, y + s * GAUGE_C, z - 0.1), (xs + d * 0.05, y + s * GAUGE_C, rt + 0.82), 0.07, 0.14, "m_iron", jit(RUST, rng, 0.06), up=(0, 1, 0))
            g.box((xs + d * 0.02 - 0.12, y + s * 0.55 - 0.15, z - 0.1), (xs + d * 0.02 + 0.12, y + s * 0.55 + 0.15, rt + 0.55), "m_timber", jit(TAR, rng, 0.06))
        g.box((xs - 0.17, y - 1.0, rt + 0.62), (xs + 0.17, y + 1.0, rt + 0.98), "m_paint", jit(srgb("#7A3A2E"), rng, 0.05))
        g.box((xs - d * 0.175 - 0.006, y - 0.55, rt + 0.66), (xs - d * 0.175 + 0.006, y + 0.55, rt + 0.94), "m_paint", jit(srgb("#B9B2A2"), rng, 0.05))
    return rt


def wheel(g, at, r, rng, axis="y", col=None, spokes=False):
    """A wagon wheel: a dished disc, tread and flange, its axle along `axis`."""
    col = col or jit(srgb("#2A2826"), rng, 0.08)
    if axis == "y":
        fr = vg.frame(at, (1, 0, 0), (0, 0, 1), (0, 1, 0))
    else:
        fr = vg.frame(at, (0, 1, 0), (0, 0, 1), (1, 0, 0))
    g.push(fr)
    g.lathe([(0.0, -0.04), (0.09, -0.06), (0.11, -0.03), (r * 0.82, -0.02), (r * 0.86, -0.05), (r, -0.06), (r, 0.04), (r + 0.03, 0.05), (r + 0.03, 0.07), (r * 0.86, 0.07),
             (r * 0.82, 0.02), (0.1, 0.03), (0.0, 0.05)], 18, "m_iron", col, cap_ends=False)
    g.pop()


def wagon(g, x, y, rt, rng, load="coal", body_col=None, axis="x", coal_h=0.35, doors_open=False):
    """A 1905 private-owner five-plank open wagon standing at (x, y) on rails whose tops are at rt, its length along `axis`.
    No lettering; the paint is faded and the planks each a little different. load: "coal", "empty" or "sacks"."""
    body_col = body_col or rng.choice([OXIDE, srgb("#5B5752"), srgb("#4A3A30"), srgb("#6E4A36")])
    rotm = vg.translate(x, y, rt) @ (vg.rot_z(0) if axis == "x" else vg.rot_z(90))
    g.push(rotm)
    L, W = 4.88, 2.24          # over headstocks, over the body
    zf = 1.02                  # floor above rail top
    H = 0.93                   # body height
    wr = 0.47
    for sx in (-1.38, 1.38):
        for sy in (-1, 1):
            wheel(g, (sx, sy * 0.7175, wr), wr, rng, axis="y")
        g.beam((sx, -0.8, wr), (sx, 0.8, wr), 0.11, 0.11, "m_iron", IRON, up=Z)
    under = jit(srgb("#2C2A28"), rng, 0.05)
    for sy in (-1, 1):
        g.box((-L / 2, sy * 0.97 - 0.06, zf - 0.32), (L / 2, sy * 0.97 + 0.06, zf - 0.02), "m_iron", under)   # solebars
        for sx in (-1.38, 1.38):
            g.box((sx - 0.2, sy * 0.97 - 0.05, 0.46), (sx + 0.2, sy * 0.97 + 0.05, zf - 0.3), "m_iron", under)          # W-irons
            g.box((sx - 0.13, sy * 1.0 - 0.09, 0.38), (sx + 0.13, sy * 1.0 + 0.09, 0.62), "m_iron", jit(srgb("#3A3530"), rng, 0.1))   # axleboxes
            g.beam((sx - 0.55, sy * 1.0, 0.70), (sx + 0.55, sy * 1.0, 0.70), 0.08, 0.05, "m_iron", under, up=Z)        # springs
    for sxe in (-1, 1):
        g.box((sxe * L / 2 - 0.09 * (sxe > 0), -1.12, zf - 0.34), (sxe * L / 2 + 0.09 * (sxe < 0), 1.12, zf - 0.02), "m_timber", jit(srgb("#5A2E26"), rng, 0.08))   # headstocks
        for sy in (-1, 1):
            g.push(vg.frame((sxe * L / 2, sy * 0.87, 1.07), (0, 1, 0), (0, 0, 1), (sxe, 0, 0)))
            g.lathe([(0.0, 0.0), (0.09, 0.0), (0.09, 0.22), (0.06, 0.24), (0.06, 0.38), (0.19, 0.4), (0.19, 0.44), (0.0, 0.45)], 10, "m_iron", under)
            g.pop()
    g.box((-L / 2 + 0.02, -W / 2 + 0.06, zf - 0.04), (L / 2 - 0.02, W / 2 - 0.06, zf + 0.02), "m_timber", jit(TAR, rng, 0.06))   # floor
    planks = 5
    ph = H / planks
    for sy in (-1, 1):
        for k in range(planks):
            c = jit(body_col, rng, 0.1, 0.03)
            g.box((-L / 2, sy * W / 2 - 0.025, zf + k * ph + 0.004), (L / 2, sy * W / 2 + 0.025, zf + (k + 1) * ph - 0.004), "m_paint", c, uvoff=(rng.uniform(0, 2), 0))
    for sxe in (-1, 1):
        for k in range(planks):
            c = jit(body_col, rng, 0.1, 0.03)
            xa = sxe * L / 2
            g.box((min(xa, xa - sxe * 0.06), -W / 2 + 0.03, zf + k * ph + 0.004), (max(xa, xa - sxe * 0.06), W / 2 - 0.03, zf + (k + 1) * ph - 0.004), "m_paint", c)
    # ironwork: corner plates, door straps, capping
    for sy in (-1, 1):
        yo = sy * (W / 2 + 0.037)
        for xa in (-L / 2, L / 2 - 0.1):
            g.box((xa, yo - 0.012, zf), (xa + 0.1, yo + 0.012, zf + H), "m_iron", IRON)
        for xa in (-0.66, 0.66):
            g.box((xa - 0.035, yo - 0.012, zf - 0.05), (xa + 0.035, yo + 0.012, zf + H), "m_iron", IRON)
        g.box((-L / 2, yo - 0.015, zf + H - 0.012), (L / 2, yo + 0.015, zf + H + 0.012), "m_iron", IRON)
    # dirt: coal dust darkening the lower planks is in the tints; the load
    if load == "coal":
        globals()["load"](g, -L / 2 + 0.07, L / 2 - 0.07, -W / 2 + 0.05, W / 2 - 0.05, zf + H - 0.12, coal_h, "m_coal", (0.9, 0.9, 0.9), seed=rng.randrange(9999), n=8)
    elif load == "sacks":
        for i in range(5):
            for j in range(2):
                pt.sack(g, -1.6 + i * 0.8, -0.45 + j * 0.9, 0, rng, L=0.78, r=0.2, col=jit(srgb("#B49F7C"), rng, 0.08), z=zf + 0.02)
    elif load == "empty":
        g.box((-L / 2 + 0.06, -W / 2 + 0.06, zf + 0.021), (L / 2 - 0.06, W / 2 - 0.06, zf + 0.04), "m_coal", (0.7, 0.7, 0.7))
    g.pop()


def tramrails(g, a, b, rng, gauge=0.56, z_off=0.0, sleepers=True, col=None):
    """A narrow-gauge tub way from a to b (3D points on its centre line at sleeper top): light flat-bottom rails, sleepers."""
    a, b = np.asarray(a, float), np.asarray(b, float)
    d = b - a
    L = np.linalg.norm(d)
    t = d / L
    side = np.cross(t, Z)
    side /= np.linalg.norm(side)
    up = np.cross(side, t)
    col = col or jit(RUST, rng, 0.06)
    for s in (-1, 1):
        g.beam(a + side * s * gauge / 2 + up * 0.04, b + side * s * gauge / 2 + up * 0.04, 0.035, 0.07, "m_iron", col, up=up)
        g.beam(a + side * s * gauge / 2 + up * 0.08, b + side * s * gauge / 2 + up * 0.08, 0.036, 0.012, "nosnow_steel_track", (0.85, 0.83, 0.8), up=up)
    if sleepers:
        n = max(1, int(L / 0.75))
        for i in range(n):
            q = a + t * (L * (i + 0.5) / n)
            g.beam(q - side * 0.55, q + side * 0.55, 0.14, 0.08, "m_timber", jit(TAR, rng, 0.12), up=up, anchor="top")


def tub(g, at, heading, rng, load=True, gauge=0.56, tilt=0.0):
    """A pit tub: a small riveted steel box on four little wheels, at `at` (rail top), its length along heading (degrees)."""
    g.push(vg.translate(*at) @ vg.rot_z(heading))
    if tilt:
        g.push(vg.frame((0.5, 0, 0.15), (math.cos(math.radians(tilt)), 0, math.sin(math.radians(tilt))), (0, 1, 0)))
        g.push(vg.translate(-0.5, 0, -0.15))
    c = jit(srgb("#3B3733"), rng, 0.12, 0.03)
    L, W, H, z0 = 0.95, 0.72, 0.62, 0.22
    for sx in (-0.3, 0.3):
        for sy in (-1, 1):
            g.push(vg.frame((sx, sy * gauge / 2, 0.13), (1, 0, 0), (0, 0, 1), (0, 1, 0)))
            g.lathe([(0.0, -0.03), (0.13, -0.03), (0.13, 0.03), (0.15, 0.04), (0.0, 0.04)], 10, "m_iron", IRON)
            g.pop()
    t = 0.025
    g.box((-L / 2, -W / 2, z0), (L / 2, W / 2, z0 + t), "m_iron", c)
    g.box((-L / 2, -W / 2, z0), (L / 2, -W / 2 + t, z0 + H), "m_iron", c)
    g.box((-L / 2, W / 2 - t, z0), (L / 2, W / 2, z0 + H), "m_iron", c)
    g.box((-L / 2, -W / 2 + t, z0), (-L / 2 + t, W / 2 - t, z0 + H), "m_iron", c)
    g.box((L / 2 - t, -W / 2 + t, z0), (L / 2, W / 2 - t, z0 + H), "m_iron", c)
    for sx in (-1, 1):
        g.box((sx * L / 2 - 0.05, -0.1, z0 + 0.12), (sx * L / 2 + 0.05, 0.1, z0 + 0.2), "m_iron", IRON)
    if load:
        globals()["load"](g, -L / 2 + t, L / 2 - t, -W / 2 + t, W / 2 - t, z0 + H - 0.06, 0.2, "m_coal", (0.9, 0.9, 0.9), seed=rng.randrange(9999), n=5)
    else:
        g.box((-L / 2 + t, -W / 2 + t, z0 + t), (L / 2 - t, W / 2 - t, z0 + t + 0.01), "m_coal", (0.6, 0.6, 0.6))
    if tilt:
        g.pop()
        g.pop()
    g.pop()


# ---------------------------------------------------------------- structure

def trestle(g, x, y, z_top, w, rng, slot="m_timber_bare", col=TIMBER, post=0.22, along="x", brace=True, z0=-0.12):
    """A timber trestle bent: two raking posts, a cap beam, a sill, a cross brace. w: the spread at the cap."""
    col = jit(col, rng, 0.06)
    ax = np.array([1.0, 0, 0]) if along == "y" else np.array([0, 1.0, 0])
    c = np.array([x, y, 0.0])
    feet, heads = [], []
    for s in (-1, 1):
        f = c + ax * s * (w / 2 + 0.06 * z_top) + Z * z0
        hd = c + ax * s * (w / 2) + Z * (z_top - 0.2)
        g.beam(f, hd, post, post, slot, jit(col, rng, 0.06), up=np.cross(ax, Z))
        feet.append(f)
        heads.append(hd)
    g.beam(c + ax * -(w / 2 + 0.3) + Z * (z_top - 0.12), c + ax * (w / 2 + 0.3) + Z * (z_top - 0.12), 0.26, 0.24, slot, col, up=Z)
    if brace and z_top > 2.0:
        g.beam(feet[0] + Z * 0.4, heads[1] - Z * 0.3, 0.08, 0.18, slot, jit(col, rng, 0.06), up=np.cross(ax, Z))
        if z_top > 4.5:
            zm = z_top * 0.5
            g.beam(c + ax * -(w / 2 + 0.06 * z_top * 0.5 + 0.1) + Z * zm, c + ax * (w / 2 + 0.06 * z_top * 0.5 + 0.1) + Z * zm, 0.08, 0.2, slot, jit(col, rng, 0.06), up=Z)
    return heads


def rails_fence(g, pts, rng, h=1.05, z=0.0, post_every=2.4, col=TIMBER):
    """A post-and-rail fence along the polyline pts (x, y)."""
    for a, b in zip(pts[:-1], pts[1:]):
        a, b = np.array([*a, z]), np.array([*b, z])
        L = np.linalg.norm(b - a)
        n = max(1, int(round(L / post_every)))
        for i in range(n + 1):
            p = a + (b - a) * i / n
            lean = np.array([rng.uniform(-0.03, 0.03), rng.uniform(-0.03, 0.03), 0])
            g.beam(p - Z * 0.15, p + Z * h + lean, 0.11, 0.11, "m_timber_bare", jit(col, rng, 0.08), up=(1, 0, 0))
        for zz in (h * 0.45, h * 0.9):
            g.beam(a + Z * zz, b + Z * (zz + rng.uniform(-0.04, 0.04)), 0.06, 0.1, "m_timber_bare", jit(col, rng, 0.08), up=Z)


def corrugated(g, p0, p1, p2, col=(1, 1, 1), proud=0.0):
    """A sheet of corrugated iron over the parallelogram p0 -> p1 (across the corrugations) -> p2 (along them)."""
    p0, p1, p2 = (np.asarray(p, float) for p in (p0, p1, p2))
    p3 = p0 + (p2 - p1)
    u = np.linalg.norm(p1 - p0)
    v = np.linalg.norm(p2 - p1)
    g.add([p0, p1, p2, p3], [(0, 1, 2, 3)], "m_corrugated", col, uv=[(0, 0), (u, 0), (u, v), (0, v)])


def arched_window(g, w, h, rise, rng, nx=4, nz=6, col=None, broken=0.06, frame_slot="m_iron", sill=True, head="brick", brick_slot="m_brick_red", interior=0.35):
    """An iron-framed industrial window of many small panes with a segmental or round head, in a Shell opening (local frame
    of parts.window: x along the wall, y into it, z up, origin at the bottom centre). rise: the arch's rise over the
    springing at h. A few panes are gone or replaced by boards."""
    col = col or jit(srgb("#2A2C2B"), rng, 0.08)
    pts = pt.arch_points(w, "seg" if rise < w / 2 - 1e-3 else "round", rise, n=10) if rise > 0 else [(0, 0), (w, 0)]
    yg = 0.11

    def top_at(x):
        if rise <= 0:
            return h
        s = x + w / 2
        for (a, da), (b, db) in zip(pts[:-1], pts[1:]):
            if a - 1e-6 <= s <= b + 1e-6:
                t = (s - a) / max(b - a, 1e-6)
                return h + da + (db - da) * t
        return h
    outline = [(-w / 2, 0.0), (w / 2, 0.0)] + [(p[0] - w / 2, h + p[1]) for p in reversed(pts)]
    g.add([(x, yg + 0.012, z) for x, z in outline], [tuple(range(len(outline)))], "glass_window", (1, 1, 1))
    zt = h + (max(p[1] for p in pts) if rise > 0 else 0.0)
    # the dark inside: a back and four sides, so no oblique view sees past it
    a_, b_, y0_, y1_ = w / 2 + 0.03, zt + 0.03, yg + 0.05, yg + interior
    g.add([(-a_, y1_, -0.03), (a_, y1_, -0.03), (a_, y1_, b_), (-a_, y1_, b_), (-a_, y0_, -0.03), (a_, y0_, -0.03), (a_, y0_, b_), (-a_, y0_, b_)],
          [(0, 1, 2, 3), (4, 0, 3, 7), (1, 5, 6, 2), (4, 5, 1, 0), (3, 2, 6, 7)], "nosnow_interior", DARK)
    t = 0.035
    # outer frame
    g.box((-w / 2, yg - 0.02, 0.0), (-w / 2 + t, yg + 0.03, h), frame_slot, col)
    g.box((w / 2 - t, yg - 0.02, 0.0), (w / 2, yg + 0.03, h), frame_slot, col)
    g.box((-w / 2, yg - 0.02, 0.0), (w / 2, yg + 0.03, t), frame_slot, col)
    if rise > 0:
        for (a, da), (b, db) in zip(pts[:-1], pts[1:]):
            g.beam((a - w / 2, yg + 0.005, h + da - 0.015), (b - w / 2, yg + 0.005, h + db - 0.015), 0.05, 0.035, frame_slot, col, up=(0, 1, 0))
    else:
        g.box((-w / 2, yg - 0.02, h - t), (w / 2, yg + 0.03, h), frame_slot, col)
    bt = 0.016
    for i in range(1, nx):
        x = -w / 2 + w * i / nx
        g.box((x - bt / 2, yg - 0.01, 0.0), (x + bt / 2, yg + 0.025, top_at(x) - 0.01), frame_slot, col)
    dz = h / nz
    k = 1
    while k * dz < zt - 0.02:
        z = k * dz
        if z < h:
            g.box((-w / 2, yg - 0.01, z - bt / 2), (w / 2, yg + 0.025, z + bt / 2), frame_slot, col)
        else:
            # find the arch's width at this height
            xs = [x for x in np.linspace(-w / 2, w / 2, 41) if top_at(x) > z + 0.01]
            if len(xs) > 1:
                g.box((xs[0], yg - 0.01, z - bt / 2), (xs[-1], yg + 0.025, z + bt / 2), frame_slot, col)
        k += 1
    # the story: a broken pane or two, one boarded
    for i in range(nx):
        for j in range(nz):
            q = rng.random()
            if q < broken:
                xa, xb = -w / 2 + w * i / nx + bt, -w / 2 + w * (i + 1) / nx - bt
                za, zb = j * dz + bt, (j + 1) * dz - bt
                if zb > h:
                    continue
                if q < broken * 0.35:
                    g.box((xa - 0.02, yg - 0.03, za - 0.02), (xb + 0.02, yg - 0.012, zb + 0.02), "m_timber_bare", jit((0.9, 0.86, 0.8), rng, 0.08))
                else:
                    g.quad((xa, yg + 0.006, za), (xb, yg + 0.006, za), (xb, yg + 0.006, zb), (xa, yg + 0.006, zb), "nosnow_interior", (0.02, 0.018, 0.016))
    if sill:
        pt.sill(g, w, STONE, proj=0.07, h=0.1, depth=0.14, over=0.08)
    if head == "brick" and rise > 0:
        # a ring of gauged bricks on edge round the arch, a finger proud of the wall
        nb = max(9, int((w + rise) / 0.075))
        outer = []
        for i in range(len(pts)):
            a, da = pts[i]
            outer.append((a - w / 2, h + da))
        L = 0.0
        segl = [0.0]
        for (a, b) in zip(outer[:-1], outer[1:]):
            L += math.hypot(b[0] - a[0], b[1] - a[1])
            segl.append(L)

        def at(sv):
            for i in range(len(segl) - 1):
                if segl[i] - 1e-9 <= sv <= segl[i + 1] + 1e-9:
                    f = (sv - segl[i]) / max(segl[i + 1] - segl[i], 1e-9)
                    a, b = np.array(outer[i]), np.array(outer[i + 1])
                    tdir = (b - a) / max(np.linalg.norm(b - a), 1e-9)
                    return a + (b - a) * f, np.array([-tdir[1], tdir[0]])
            return np.array(outer[-1]), np.array([0.0, 1.0])
        for i in range(nb):
            s0, s1 = L * i / nb + 0.004, L * (i + 1) / nb - 0.004
            (pa, na), (pb, nb_) = at(s0), at(s1)
            dd = 0.23
            quad = [(pa[0], pa[1]), (pb[0], pb[1]), (pb[0] + nb_[0] * dd, pb[1] + nb_[1] * dd), (pa[0] + na[0] * dd, pa[1] + na[1] * dd)]
            c = jit((0.92, 0.88, 0.86), rng, 0.08, 0.02)
            g.extrude([(qx, -0.014, qz) for qx, qz in quad], (0, 0.074, 0), brick_slot, c, uvrot=True, uvoff=(rng.uniform(0, 2), rng.uniform(0, 2)))
    return zt


def round_chimney(g, x, y, z0, h, r0, r1, rng, name=None, plinth=3.0, plinth_w=None, soot_from=0.55, bands=4):
    """A tall round brick chimney: a square plinth with a stone cap, a tapering round shaft in courses (each section its own
    tone, sooted toward the top), iron bands, an oversailing cap with an iron crown, a lightning conductor down one side."""
    pw = plinth_w or (2 * r0 + 0.5)
    bc = jit(BRICK, rng, 0.04)
    sh = pt.Shell(x - pw / 2, y - pw / 2, x + pw / 2, y + pw / 2, z0 - 0.15, z0 + plinth)

    def shade(v):
        return 0.82 + 0.18 * min(max((v[2] - z0) / 1.4, 0.0), 1.0)
    sh.build(g, ("m_brick_red", bc), uvoff=(rng.uniform(0, 2), 0), shade=shade, cell=2.0)
    g.box((x - pw / 2 - 0.08, y - pw / 2 - 0.08, z0 + plinth - 0.02), (x + pw / 2 + 0.08, y + pw / 2 + 0.08, z0 + plinth + 0.22), "m_ashlar_trim", STONE_GREY, bevel=True)
    g.box((x - pw / 2 - 0.04, y - pw / 2 - 0.04, z0 - 0.15), (x + pw / 2 + 0.04, y + pw / 2 + 0.04, z0 + 0.45), "m_ashlar_trim", jit(STONE_GREY, rng, 0.04), bevel=True)
    zs = z0 + plinth + 0.2
    ze = z0 + h - 1.2
    nsec = 6
    for i in range(nsec):
        za, zb = zs + (ze - zs) * i / nsec, zs + (ze - zs) * (i + 1) / nsec
        ra, rb = r0 + (r1 - r0) * i / nsec, r0 + (r1 - r0) * (i + 1) / nsec
        f = (i + 0.5) / nsec
        dark = 1.0 - 0.55 * smooth((f - soot_from) / (1.0 - soot_from))
        c = tuple(cc * dark * rng.uniform(0.95, 1.04) for cc in bc)
        g.lathe([(ra, 0.0), (rb, zb - za)], 22, "m_brick_red", c, center=(x, y, za), cap_ends=False, uvoff=(rng.uniform(0, 2), rng.uniform(0, 2)))
    # the cap: three oversailing courses, a band of iron
    cs = tuple(c * 0.36 for c in bc)
    g.lathe([(r1, 0.0), (r1 + 0.1, 0.18), (r1 + 0.1, 0.36), (r1 + 0.2, 0.52), (r1 + 0.2, 0.8), (r1 + 0.12, 0.98), (r1 + 0.12, 1.12), (r1 - 0.12, 1.12), (r1 - 0.12, 0.6)],
            22, "m_brick_red", cs, center=(x, y, ze), cap_ends=False)
    g.lathe([(r1 + 0.13, 1.08), (r1 + 0.16, 1.1), (r1 + 0.16, 1.24), (r1 + 0.13, 1.26), (r1 - 0.1, 1.26), (r1 - 0.1, 1.08)], 22, "m_iron", SOOT, center=(x, y, ze), cap_ends=False)
    # the flue's dark mouth
    g.add([(x + (r1 - 0.12) * math.cos(a), y + (r1 - 0.12) * math.sin(a), ze + 0.7) for a in np.linspace(0, 2 * math.pi, 14, endpoint=False)], [tuple(range(14))], "nosnow_interior",
          (0.01, 0.01, 0.01))
    for i in range(bands):
        zb = zs + (ze - zs) * (i + 0.7) / (bands + 0.5)
        rb = r0 + (r1 - r0) * (zb - zs) / (ze - zs)
        g.lathe([(rb - 0.005, 0.0), (rb + 0.025, 0.01), (rb + 0.025, 0.09), (rb - 0.005, 0.1)], 22, "m_iron", SOOT, center=(x, y, zb), cap_ends=False)
    # lightning conductor on the side away from the street
    a = math.radians(rng.uniform(60, 120))
    path = []
    for i in range(9):
        zz = z0 + plinth + 0.2 + (ze + 1.4 - z0 - plinth - 0.2) * i / 8
        rr = r0 + (r1 - r0) * min(max((zz - zs) / (ze - zs), 0), 1) + 0.04
        if zz > ze:
            rr = r1 + 0.24
        path.append((x + rr * math.cos(a), y + rr * math.sin(a), zz))
    g.tube(path, 0.012, "m_iron", srgb("#3A4A3A"), segs=5)
    if name:
        g.anchor(name, (x, y, ze + 1.3))
    return ze + 1.26


def square_stack(g, x, y, z0, h, w0, w1, rng, name=None, slot="m_brick_red", soot_from=0.6, cap=True):
    """A tapering square brick stack with a corbelled cap (a mill's or a boiler house's chimney)."""
    bc = jit(BRICK, rng, 0.04)
    nsec = 5
    for i in range(nsec):
        za, zb = z0 + h * i / nsec, z0 + h * (i + 1) / nsec
        wa, wb = w0 + (w1 - w0) * i / nsec, w0 + (w1 - w0) * (i + 1) / nsec
        f = (i + 0.5) / nsec
        dark = 1.0 - 0.55 * smooth((f - soot_from) / (1.0 - soot_from))
        c = tuple(cc * dark * rng.uniform(0.95, 1.04) for cc in bc)
        v = [(x - wa / 2, y - wa / 2, za), (x + wa / 2, y - wa / 2, za), (x + wa / 2, y + wa / 2, za), (x - wa / 2, y + wa / 2, za),
             (x - wb / 2, y - wb / 2, zb), (x + wb / 2, y - wb / 2, zb), (x + wb / 2, y + wb / 2, zb), (x - wb / 2, y + wb / 2, zb)]
        per = [0, wa, 2 * wa, 3 * wa, 4 * wa]
        faces = [(0, 1, 5, 4), (1, 2, 6, 5), (2, 3, 7, 6), (3, 0, 4, 7)]
        uvs = []
        for k in range(4):
            uvs += [(per[k], za), (per[k + 1], za), (per[k + 1], zb), (per[k], zb)]
        g.add(v, faces, slot, c, uv=uvs, bevel=True)
    zt = z0 + h
    if cap:
        cs = tuple(c * 0.38 for c in bc)
        for (grow, hh, z_) in ((0.08, 0.16, 0.0), (0.16, 0.16, 0.16), (0.16, 0.3, 0.32), (0.08, 0.16, 0.62)):
            g.box((x - w1 / 2 - grow, y - w1 / 2 - grow, zt + z_), (x + w1 / 2 + grow, y + w1 / 2 + grow, zt + z_ + hh), slot, cs, bevel=True, uvoff=(rng.uniform(0, 2), 0))
        zt += 0.78
        g.box((x - w1 / 2 + 0.22, y - w1 / 2 + 0.22, zt - 0.3), (x + w1 / 2 - 0.22, y + w1 / 2 - 0.22, zt + 0.002), "nosnow_interior", (0.01, 0.01, 0.01))
    if name:
        g.anchor(name, (x, y, zt + 0.05))
    return zt


def rope(g, pts, r=0.022, col=None):
    g.tube([np.asarray(p, float) for p in pts], r, "m_iron", col or srgb("#24221F"), segs=5)


def pipe(g, pts, r, col=None, slot="m_iron", segs=8):
    g.tube([np.asarray(p, float) for p in pts], r, slot, col or IRON, segs=segs)


def board_wall(g, a, b, z0, z1, rng, slot="m_timber", col=TAR, lap=0.2, out=None, gaps=()):
    """Horizontal weatherboarding along the wall line a-b (x, y): each board its own plank, tilted so it laps the one below,
    every board a little different. out: the outward normal (x, y), default the right of a->b. gaps: [(s0, s1, z0, z1)]."""
    a, b = np.asarray(a, float), np.asarray(b, float)
    d = b - a
    L = np.linalg.norm(d)
    t = d / L
    n = np.array([t[1], -t[0]]) if out is None else np.asarray(out, float)
    k = int(math.ceil((z1 - z0) / lap))
    for i in range(k):
        za = z0 + i * lap
        zb = min(za + lap + 0.03, z1)
        spans = [(0.0, L)]
        for (s0, s1, g0, g1) in gaps:
            if zb > g0 and za < g1:
                nxt = []
                for (p0, p1) in spans:
                    if s0 > p0:
                        nxt.append((p0, min(s0, p1)))
                    if s1 < p1:
                        nxt.append((max(s1, p0), p1))
                spans = [q for q in nxt if q[1] - q[0] > 0.05]
        c = jit(col, rng, 0.07, 0.02)
        for (p0, p1) in spans:
            pa = a + t * p0
            sec = [(pa[0] - n[0] * 0.01, pa[1] - n[1] * 0.01, za), (pa[0] + n[0] * 0.032, pa[1] + n[1] * 0.032, za),
                   (pa[0] + n[0] * 0.012, pa[1] + n[1] * 0.012, zb), (pa[0] - n[0] * 0.01, pa[1] - n[1] * 0.01, zb)]
            g.extrude(sec, (t[0] * (p1 - p0), t[1] * (p1 - p0), 0.0), slot, c, uvrot=True, uvoff=(rng.uniform(0, 3), rng.uniform(0, 3)))


def board_gable(g, a, b, z0, z_eave, z_apex, rng, slot="m_timber", col=TAR, lap=0.2, out=None, gaps=(), half=None):
    """Weatherboarding on a gable end a-b: rectangular to z_eave, then each course narrows to the roof line up to z_apex at
    the middle (half: (s_lo, s_hi) of a half-hip's gablet base, where the boards stop at z_apex across that width)."""
    a, b = np.asarray(a, float), np.asarray(b, float)
    d = b - a
    L = np.linalg.norm(d)
    t = d / L
    n = np.array([t[1], -t[0]]) if out is None else np.asarray(out, float)
    k = int(math.ceil((z_apex - z0) / lap))
    for i in range(k):
        za = z0 + i * lap
        zb = min(za + lap + 0.03, z_apex)
        if za >= z_apex - 0.02:
            break
        if zb <= z_eave:
            lo, hi = 0.0, L
        else:
            f = (zb - z_eave) / max(z_apex - z_eave, 1e-6)
            lo, hi = f * L / 2 * 0.98, L - f * L / 2 * 0.98
            if half is not None:
                lo, hi = f * half[0], L - f * (L - half[1])
        spans = [(lo, hi)]
        for (s0, s1, g0, g1) in gaps:
            if zb > g0 and za < g1:
                nxt = []
                for (p0, p1) in spans:
                    if s0 > p0:
                        nxt.append((p0, min(s0, p1)))
                    if s1 < p1:
                        nxt.append((max(s1, p0), p1))
                spans = [q for q in nxt if q[1] - q[0] > 0.05]
        c = jit(col, rng, 0.07, 0.02)
        for (p0, p1) in spans:
            if p1 - p0 < 0.05:
                continue
            pa = a + t * p0
            sec = [(pa[0] - n[0] * 0.01, pa[1] - n[1] * 0.01, za), (pa[0] + n[0] * 0.032, pa[1] + n[1] * 0.032, za),
                   (pa[0] + n[0] * 0.012, pa[1] + n[1] * 0.012, zb), (pa[0] - n[0] * 0.01, pa[1] - n[1] * 0.01, zb)]
            g.extrude(sec, (t[0] * (p1 - p0), t[1] * (p1 - p0), 0.0), slot, c, uvrot=True, uvoff=(rng.uniform(0, 3), rng.uniform(0, 3)))


def staddle(g, x, y, rng, h=0.62, z=0.0):
    """A staddle stone: a tapering stone pillar under a mushroom cap, so rats cannot climb into the rick or the granary."""
    c = jit(srgb("#9C968A"), rng, 0.06, 0.02)
    g.lathe([(0.0, z - 0.1), (0.16, z - 0.1), (0.15, z + 0.05), (0.1, z + h - 0.16), (0.09, z + h - 0.13), (0.0, z + h - 0.13)], 7, "m_stone_rubble", c,
            center=(x, y, 0), cap_ends=False)
    g.lathe([(0.0, z + h - 0.15), (0.22, z + h - 0.14), (0.3, z + h - 0.06), (0.3, z + h - 0.02), (0.0, z + h)], 9, "m_stone_rubble", jit(c, rng, 0.05), center=(x, y, 0),
            cap_ends=False)


def straw(g, cx, cy, rx, ry, rng, n=40, zfn=None, col=None):
    """Loose straw lying about: thin flat wisps."""
    col = col or srgb("#B8A26E")
    for _ in range(n):
        a = rng.uniform(0, 2 * math.pi)
        r = math.sqrt(rng.uniform(0, 1))
        x, y = cx + r * rx * math.cos(a), cy + r * ry * math.sin(a)
        z = (zfn(x, y) if zfn else 0.0) + 0.012
        ang = rng.uniform(0, math.pi)
        L = rng.uniform(0.15, 0.45)
        w = rng.uniform(0.04, 0.12)
        dx, dy = math.cos(ang) * L / 2, math.sin(ang) * L / 2
        px, py = -math.sin(ang) * w / 2, math.cos(ang) * w / 2
        g.quad((x - dx - px, y - dy - py, z), (x + dx - px, y + dy - py, z + 0.01), (x + dx + px, y + dy + py, z + 0.01), (x - dx + px, y - dy + py, z), "m_hay_straw",
               jit(col, rng, 0.12, 0.03))


# ---------------------------------------------------------------- real plants (the flora area's exports, joined into the mesh)

def plant(P, kind, p, rng, scale=1.0):
    """Asks for one of the flora area's real plants (grass_tuft_a / _b, flowers_patch_a / _b) at model point p."""
    P.append((kind, (float(p[0]), float(p[1]), float(p[2])), rng.uniform(0.0, 360.0), scale * rng.uniform(0.8, 1.2)))


def weeds_along(P, a, b, rng, zfn, every=0.9, off=(0.1, 0.35), side=1.0, big=0.25, flowers=0.0, skip=0.3):
    """Grass and weeds along the foot of a wall or a fence from a to b (x, y), on the side `side` of a->b (1 = its right)."""
    a, b = np.asarray(a, float), np.asarray(b, float)
    L = np.linalg.norm(b - a)
    t = (b - a) / L
    n = np.array([t[1], -t[0]]) * side
    k = 0.0
    while k < L:
        if rng.random() > skip:
            q = a + t * k + n * rng.uniform(*off)
            r = rng.random()
            # the big clump costs 1,500 triangles and the flower patches 2,000+: mostly the small tuft (264), the others rarely
            kind = "flowers_patch_a" if r < flowers * 0.25 else "flowers_patch_b" if r < flowers * 0.5 else ("grass_tuft_b" if rng.random() < big * 0.18 else "grass_tuft_a")
            sc = 0.5 if kind.startswith("flowers") else (0.55 if kind == "grass_tuft_b" else 1.0)
            plant(P, kind, (q[0], q[1], zfn(q[0], q[1]) - 0.02), rng, sc)
        k += every * rng.uniform(0.6, 1.4)


def weeds_ring(P, cx, cy, r, rng, zfn, n=10, big=0.3):
    for i in range(n):
        a = 2 * math.pi * (i + rng.uniform(-0.3, 0.3)) / n
        rr = r * rng.uniform(0.92, 1.12)
        x, y = cx + rr * math.cos(a), cy + rr * math.sin(a)
        kind = "grass_tuft_b" if rng.random() < big * 0.18 else "grass_tuft_a"
        plant(P, kind, (x, y, zfn(x, y) - 0.02), rng, 0.55 if kind == "grass_tuft_b" else 1.0)
