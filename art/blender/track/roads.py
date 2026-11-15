"""The era road kit (docs/art/asset-contract.md, "Roads"): street and lane modules on the 8 m tile grid.

Every module is one fine height grid (a vertex every 0.10 m) over its tile. Its shape comes from the distance d of each
point to the module's centre lines (the "skeleton": the arms from the tile's middle to the connected edges, or the quarter
circle of a curve); the surface's cross-section turns d into height and material (carriageway, gutter, kerb, footway,
verge, markings). Grid rows are snapped onto every line of the cross-section, so kerbs stand up nearly vertical and the
material edges are straight. Wear (patches, potholes, oil, damp gutters, ruts, puddles) is in the mesh and the vertex
colour, faded to nothing near the tile edges so any two modules meet without a seam.

  tools/buildpc/bl.sh track art/blender/track/roads.py --only=export [--ids=road_cobble_x,...]
  tools/buildpc/bl.sh track art/blender/track/roads.py --only=review
"""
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
from lib import compat, img, shapes  # noqa: E402
from ttd import wb  # noqa: E402

tex = kit.tex
ARGS = kit.ARGS
if "cpumask" in ARGS:
    # --cpumask: bake the weathering masks on the CPU at below-normal priority (the mask baker's switch for a long GPU queue)
    os.environ["TTD_WMASK_DEVICE"] = "CPU"
    try:
        import ctypes
        ctypes.windll.kernel32.SetPriorityClass(ctypes.windll.kernel32.GetCurrentProcess(), 0x00004000)
    except Exception:  # noqa: BLE001
        pass
SAMPLES = int(ARGS.get("samples", 48))
STEP = 0.10                     # grid spacing, metres
EDGE_FADE = 0.7                 # wear fades out over this distance from a tile edge


def log(msg):
    print("RD:", msg)
    sys.stdout.flush()


# ---------------------------------------------------------------- texture sets

LIB = {  # name: (library surface, period in metres on the road)
    "road_setts": ("cobblestone", 2.0),
    "road_earth": ("lane_rutted", 2.4),
    "road_verge": ("grass_worn", 4.0),
    "road_flags": ("paving_flagstone", 8.0 / 3.0),
    "road_beds": ("meadow_flowers", 4.0),
}
GPT = {  # name: (image, period, options)
    "road_asphalt": ("art/2d/track/asphalt_worn/asphalt_worn.png", 2.0, dict(normal=0.6, rough=(0.82, -0.06, 0.03))),
    "road_slabs": ("art/2d/track/footway_slabs/footway_slabs.png", 8.0 / 3.0, dict(normal=0.6, rough=(0.84, -0.06, 0.03))),
    "road_kerb_granite": ("art/2d/track/kerb_granite/kerb_granite.png", 1.0, dict(normal=0.5, rough=(0.62, -0.08, 0.04))),
    "road_kerb_concrete": ("art/2d/track/kerb_concrete/kerb_concrete.png", 1.0, dict(normal=0.5, rough=(0.84, -0.06, 0.03))),
    "road_grate": ("art/2d/track/grating_steel/grating_steel.png", 0.5, dict(normal=1.2, rough=(0.6, -0.06, 0.03))),
    "road_pale": ("art/2d/railstruct/swatch_floor_2050/floor_2050.png", 8.0 / 3.0, dict(normal=0.5, rough=(0.78, -0.06, 0.03))),
}
PERIOD = {k: v[1] for k, v in LIB.items()}
PERIOD.update({k: v[1] for k, v in GPT.items()})
PERIOD["road_paint"] = 2.0
PERIOD["road_paint_yellow"] = 2.0


# Street surfaces levelled to real tones (art-town with roads-engine and colour, 15 Nov: from the game camera setts and flags
# read near black; real ones are warm grey and buff). The mean of the albedo is pulled to these sRGB colours, detail kept.
LEVEL = {"road_setts": "#8C8374", "road_flags": "#A39A88", "road_slabs": "#A29C90"}


def _level(a, hexc):
    c = np.array([int(hexc[i:i + 2], 16) / 255.0 for i in (1, 3, 5)], np.float32)
    lin = lambda x: np.where(x > 0.04045, ((x + 0.055) / 1.055) ** 2.4, x / 12.92)          # noqa: E731
    srgb = lambda x: np.where(x > 0.0031308, 1.055 * np.power(np.maximum(x, 0), 1 / 2.4) - 0.055, x * 12.92)  # noqa: E731
    la = lin(np.clip(a[..., :3], 0, 1))
    la = la * (lin(c) / np.maximum(la.reshape(-1, 3).mean(0), 1e-4))
    out = a.copy()
    out[..., :3] = np.clip(srgb(la), 0, 1)
    return out


def _save_set(name, a, n, orm):
    if name in LEVEL:
        a = _level(np.asarray(a, np.float32), LEVEL[name])
    for suffix, arr in (("bc", a), ("n", n), ("orm", orm)):
        img.save(os.path.join(kit.WORK, f"{name}_{suffix}.png"), arr)


def road_textures():
    os.makedirs(kit.WORK, exist_ok=True)
    meta = os.path.join(kit.WORK, "road_sets.json")
    stamp = {k: round(os.path.getmtime(os.path.join(lib.ROOT, v[0])), 1) for k, v in GPT.items() if os.path.exists(os.path.join(lib.ROOT, v[0]))}
    stamp["_v"] = 3       # 3: street surfaces levelled (LEVEL)
    if "retex" not in ARGS and os.path.exists(meta):
        with open(meta) as f:
            if json.load(f) == stamp:
                return
    log("textures: building the road sets")
    for name, (src, _) in LIB.items():
        m = kit.lib_maps(src)
        if m is None:
            raise RuntimeError("shared library surface missing: " + src)
        fit = lambda a: tex.resize_periodic(a, 1024, 1024)  # noqa: E731
        orm = m["orm"] if m["orm"] is not None else np.stack([np.ones_like(m["albedo"][..., 0]), np.full_like(m["albedo"][..., 0], 0.85), np.zeros_like(m["albedo"][..., 0])], -1)
        _save_set(name, fit(m["albedo"]), fit(m["normal"]), fit(orm))
    asphalt = None
    for name, (src, period, opt) in GPT.items():
        p = os.path.join(lib.ROOT, src)
        if not os.path.exists(p):
            log(f"WARNING: {src} missing; {name} is a flat placeholder")
            base = {"road_asphalt": (0.30, 0.30, 0.29), "road_slabs": (0.55, 0.54, 0.51), "road_kerb_granite": (0.55, 0.55, 0.54),
                    "road_kerb_concrete": (0.57, 0.56, 0.53), "road_grate": (0.2, 0.2, 0.2)}[name]
            a = np.ones((1024, 1024, 3), np.float32) * np.array(base, np.float32)
            _save_set(name, a, np.ones_like(a) * np.array((0.5, 0.5, 1.0), np.float32), np.stack([np.ones_like(a[..., 0]), np.full_like(a[..., 0], 0.85), np.zeros_like(a[..., 0])], -1))
            if name == "road_asphalt":
                asphalt = (a, np.full_like(a[..., 0], 0.5))
            continue
        rgb = img.load(p)[..., :3].astype(np.float32)
        a, nrm, r, h, info = tex.process_swatch(rgb, period, 1024, normal=opt["normal"], rough=opt["rough"], delight_radius=0.25)
        metal = np.full_like(r, 0.6 if name == "road_grate" else 0.0)
        if name == "road_grate":                    # the bars are iron, the gaps a black void
            mt = np.clip((img.luma(a) - 0.10) / 0.15, 0.0, 1.0)
            metal = mt * 0.5
        _save_set(name, a, nrm, np.stack([kit._cavity_ao(h, 0.6, 0.7), r, metal], -1))
        log(f"  {name}: seam {info['seam_before']['score']} -> {info['seam_after']['score']}, gates {info['gates']}")
        if name == "road_asphalt":
            asphalt = (a, h)
    # road paint: white thermoplastic laid on that asphalt, worn through where tyres run (a map derived from the asphalt photograph)
    a, h = asphalt
    lum = img.luma(a)
    wear = img.blur(lum, 9.0) - img.blur(lum, 40.0)
    wear = (wear - wear.mean()) / (wear.std() + 1e-6)
    keep = np.clip((wear + 1.25) / 0.6, 0.0, 1.0) * np.clip((h - 0.12) / 0.2, 0.0, 1.0)
    paint = np.array((0.82, 0.81, 0.77), np.float32) * (0.9 + 0.1 * (lum / max(float(lum.mean()), 1e-4)))[..., None]
    bc = a * (1.0 - keep[..., None]) + np.clip(paint, 0, 1) * keep[..., None]
    nrm = tex.normal_from_height(h, 0.3)
    rough = 0.55 + 0.25 * (1.0 - keep)
    _save_set("road_paint", bc, nrm, np.stack([np.ones_like(rough), rough, np.zeros_like(rough)], -1))
    yel = np.array((0.80, 0.58, 0.10), np.float32) * (0.9 + 0.1 * (lum / max(float(lum.mean()), 1e-4)))[..., None]
    bcy = a * (1.0 - keep[..., None]) + np.clip(yel, 0, 1) * keep[..., None]
    _save_set("road_paint_yellow", bcy, nrm, np.stack([np.ones_like(rough), rough, np.zeros_like(rough)], -1))
    with open(meta, "w") as f:
        json.dump(stamp, f)


SLOT_SET = {
    "m_road_setts": "road_setts", "m_road_earth": "road_earth", "m_verge_grass": "road_verge", "m_paving_footway": "road_flags",
    "m_tarmac_road": "road_asphalt", "m_tarmac_paint": "road_paint", "m_paving_footway_slabs": "road_slabs",
    "m_paving_kerb": "road_kerb_granite", "m_paving_kerb_concrete": "road_kerb_concrete", "m_paving_hardstrip": "road_kerb_concrete",
    "m_iron_road_gully": "road_grate", "m_tarmac_paint_yellow": "road_paint_yellow", "m_paving_pale": "road_pale", "m_verge_beds": "road_beds",
}


def road_materials():
    road_textures()
    for slot, name in SLOT_SET.items():
        kit._material(slot, name, 0.85)
    if "foliage_weeds" not in bpy.data.materials:
        m = bpy.data.materials.new("foliage_weeds")
        m.use_nodes = True
        m.use_backface_culling = False
        nt = m.node_tree
        b = nt.nodes.get("Principled BSDF")
        b.inputs["Roughness"].default_value = 0.6
        vc = nt.nodes.new("ShaderNodeVertexColor")
        vc.layer_name = "Color"
        nt.links.new(vc.outputs["Color"], b.inputs["Base Color"])


# ---------------------------------------------------------------- the surfaces' cross-sections
#
# A section turns d (distance from the module's centre lines) into height and material. `kerb` = (front, width) of the
# kerb for its UVs, `family` picks the wear, `lines` are where grid rows are snapped.

class Section:
    family = "tarmac"
    kerb = None
    paint = None                # markings style

    def __init__(self, name, cw, lines, era):
        self.name, self.cw, self.lines, self.era = name, cw, sorted(lines), era

    def z(self, d):
        raise NotImplementedError

    def mat(self, d):
        raise NotImplementedError


class Lane(Section):
    """A cart lane: the library's rutted-track photograph, 2.4 m across (U across the lane, V along it), worn grass beyond."""
    family = "lane"

    def __init__(self):
        super().__init__("lane", 2.4, [0.45, 0.75, 1.2, 1.6], (1850, 1930))

    def z(self, d):
        crown = 0.03 + 0.02 * np.clip(1.0 - (d / 1.2) ** 2, 0.0, 1.0)
        rut = 0.04 * np.exp(-((d - 0.6) / 0.16) ** 2)
        verge = np.interp(d, [1.2, 1.6, 9.0], [0.03, 0.0, 0.0])
        return np.where(d < 1.2, crown - rut, verge)

    def mat(self, d):
        return np.where(d > 1.2, "m_verge_grass", "m_road_earth")


def kerbed_z(d, cw2, front_w, kerb_end, crown=0.045):
    cw = 0.02 + crown * np.clip(1.0 - (d / cw2) ** 2, 0.0, 1.0)
    kerb = np.interp(d, [cw2, cw2 + 0.02, cw2 + 0.05, kerb_end], [0.02, 0.125, 0.14, 0.14])
    foot = 0.14 + 0.012 * np.clip((d - kerb_end) / 1.0, 0.0, 1.0)
    return np.where(d < cw2, cw, np.where(d < kerb_end, kerb, foot))


class Cobble(Section):
    family = "cobble"
    kerb = (2.55, 0.25)

    def __init__(self):
        super().__init__("cobble", 4.5, [2.25, 2.55, 2.57, 2.62, 2.80], (1880, 1939))

    def z(self, d):
        cw = 0.02 + 0.04 * np.clip(1.0 - (d / 2.25) ** 2, 0.0, 1.0)
        gut = 0.02 - 0.012 * np.sin(np.clip((d - 2.25) / 0.30, 0.0, 1.0) * math.pi)
        kerb = np.interp(d, [2.55, 2.57, 2.62, 2.80], [0.012, 0.12, 0.14, 0.142])
        foot = 0.142 + 0.012 * np.clip((d - 2.8) / 1.2, 0.0, 1.0)
        return np.where(d < 2.25, cw, np.where(d < 2.55, gut, np.where(d < 2.80, kerb, foot)))

    def mat(self, d):
        return np.where(d < 2.55, "m_road_setts", np.where(d < 2.80, "m_paving_kerb", "m_paving_footway"))


class Tarred(Section):
    """The 1920s: dark tarmac between granite kerbs, flagstone footways, almost no lines (a stop line at junctions)."""
    kerb = (2.75, 0.25)
    paint = "stop"

    def __init__(self):
        super().__init__("tarred", 5.5, [2.75, 2.77, 2.80, 3.0], (1920, 1959))

    def z(self, d):
        return kerbed_z(d, 2.75, 0.25, 3.0, 0.05)

    def mat(self, d):
        return np.where(d < 2.75, "m_tarmac_road", np.where(d < 3.0, "m_paving_kerb", "m_paving_footway"))


class Tarmac(Section):
    """1950s on: grey asphalt, concrete kerbs with gullies, concrete slab footways, centre line, double yellow lines."""
    kerb = (3.0, 0.15)
    paint = "town"

    def __init__(self, name="tarmac", era=(1950, 2050), extra_lines=()):
        super().__init__(name, 6.0, [0.05, 2.6, 2.7, 2.75, 2.85, 3.0, 3.02, 3.05, 3.15] + list(extra_lines), era)

    def z(self, d):
        return kerbed_z(d, 3.0, 0.15, 3.15)

    def mat(self, d):
        return np.where(d < 3.0, "m_tarmac_road", np.where(d < 3.15, "m_paving_kerb_concrete", "m_paving_footway_slabs"))


class Cycle(Tarmac):
    """1990 on: the same street with a cycle lane 1.2 m wide along each kerb, red surfaced, behind a solid white line."""
    paint = "cycle"

    def __init__(self):
        super().__init__("cycle", (1990, 2050), extra_lines=(1.75, 1.85))
        self.lines = sorted(set(self.lines) - {2.6, 2.7, 2.75, 2.85})


class Main(Section):
    family = "main"
    paint = "main"

    def __init__(self):
        super().__init__("main", 7.3, [0.05, 3.35, 3.45, 3.65], (1950, 2050))

    def z(self, d):
        return np.where(d < 3.65, 0.02 + 0.06 * np.clip(1.0 - (d / 3.65) ** 2, 0.0, 1.0), 0.02 - 0.01 * np.clip((d - 3.65) / 0.35, 0.0, 1.0))

    def mat(self, d):
        return np.where(d < 3.65, "m_tarmac_road", "m_paving_hardstrip")


class Shared(Section):
    """2030 on: a shared street of pale paving wall to wall, no kerbs, a shallow stone rill each side, room for trees."""
    family = "shared"

    def __init__(self):
        super().__init__("shared", 5.0, [2.5, 2.8], (2030, 2050))

    def z(self, d):
        fall = 0.07 - 0.03 * np.clip(d / 2.5, 0.0, 1.0)
        rill = 0.04 - 0.035 * np.sin(np.clip((d - 2.5) / 0.3, 0.0, 1.0) * math.pi)
        foot = 0.04 + 0.03 * np.clip((d - 2.8) / 1.2, 0.0, 1.0)
        return np.where(d < 2.5, fall, np.where(d < 2.8, rill, foot))

    def mat(self, d):
        return np.where((d >= 2.5) & (d < 2.8), "m_road_setts", "m_paving_pale")


SECTIONS = {"lane": Lane(), "cobble": Cobble(), "tarred": Tarred(), "tarmac": Tarmac(), "cycle": Cycle(), "main": Main(), "shared": Shared()}
KINDS = {"straight": "SN", "curve": "SE", "t": "WES", "x": "SNEW", "end": "S"}
EDGE_VEC = {"S": (0.0, -4.0), "N": (0.0, 4.0), "E": (4.0, 0.0), "W": (-4.0, 0.0)}


# ---------------------------------------------------------------- distance fields

def smin_fields(ds, al, X, Y, hx, hy, kmax=0.7):
    D = np.stack(ds)
    elem = np.argmin(D, 0)
    d = np.take_along_axis(D, elem[None], 0)[0]
    along = np.take_along_axis(np.stack(al), elem[None], 0)[0]
    if len(ds) > 1:
        # round the inside corners of a junction (the kerb's radius), never near a tile edge where modules meet
        Ds = np.sort(D, 0)
        a, b = Ds[0], Ds[1]
        k = kmax * np.clip(np.minimum(hx - np.abs(X), hy - np.abs(Y)) / 0.6 - 0.67, 0.0, 1.0)
        h = np.clip(0.5 + 0.5 * (b - a) / np.maximum(k, 1e-6), 0.0, 1.0)
        d = np.where(k > 1e-6, a * h + b * (1 - h) - k * h * (1 - h), a)
    return d, along, elem


def seg_dist(X, Y, ax, ay, bx, by):
    vx, vy = bx - ax, by - ay
    t = np.clip(((X - ax) * vx + (Y - ay) * vy) / (vx * vx + vy * vy), 0.0, 1.0)
    return np.hypot(X - ax - t * vx, Y - ay - t * vy)


def skeleton_fields(kind, X, Y):
    """(d, along, elem) per point: distance to the module's centre lines, a coordinate along the nearest one, and which one."""
    if kind == "curve":
        r = np.hypot(X - 4.0, Y + 4.0)
        ang = np.arctan2(Y + 4.0, X - 4.0)                 # pi at (0, -4) .. pi/2 at (4, 0)
        return np.abs(r - 4.0), (math.pi - ang) * 4.0, np.zeros(X.shape, int)
    conn = set(KINDS[kind])
    segs = []                                              # collinear arms are one line
    if {"S", "N"} <= conn:
        segs.append(((0.0, -4.0), (0.0, 4.0), "y"))
        conn -= {"S", "N"}
    if {"W", "E"} <= conn:
        segs.append(((-4.0, 0.0), (4.0, 0.0), "x"))
        conn -= {"W", "E"}
    for e in sorted(conn):
        ex, ey = EDGE_VEC[e]
        segs.append(((0.0, 0.0), (ex, ey), "y" if e in "SN" else "x"))
    ds = [seg_dist(X, Y, a[0], a[1], b[0], b[1]) for a, b, _ in segs]
    al = [Y if axis == "y" else X for _, _, axis in segs]
    return smin_fields(ds, al, X, Y, 4.0, 4.0)


def roundabout_fields(X, Y, sec_cw2=3.0):
    """The roundabout's 24 m square: a ring of 7 m carriageway round a planted island of 4 m radius, four arms to the edges.
    The ring's distance is scaled so its kerbs fall at the section's kerb line."""
    r = np.hypot(X, Y)
    ring = np.abs(r - 7.5) * (sec_cw2 / 3.5)
    ang = np.arctan2(Y, X) * 7.5
    ds, al = [ring], [ang]
    for (ex, ey) in ((0, -12), (0, 12), (12, 0), (-12, 0)):
        ds.append(seg_dist(X, Y, ex * 0.85, ey * 0.85, ex, ey))
        al.append(Y if ex == 0 else X)
    return smin_fields(ds, al, X, Y, 12.0, 12.0, kmax=2.0)


def build_grid(sec, field, hx, hy, step):
    """The snapped grid over [-hx, hx] x [-hy, hy]: its vertices, their fields, the quads."""
    nx, ny = int(round(2 * hx / step)), int(round(2 * hy / step))
    xs, ys = np.linspace(-hx, hx, nx + 1), np.linspace(-hy, hy, ny + 1)
    X, Y = np.meshgrid(xs, ys, indexing="ij")
    X, Y = X.ravel().copy(), Y.ravel().copy()
    on_x = (np.abs(np.abs(X) - hx) < 1e-6)
    on_y = (np.abs(np.abs(Y) - hy) < 1e-6)
    lines = np.array(sec.lines)
    for _ in range(3):
        d, _, _ = field(X, Y)
        h = 0.004
        gx = (field(X + h, Y)[0] - field(X - h, Y)[0]) / (2 * h)
        gy = (field(X, Y + h)[0] - field(X, Y - h)[0]) / (2 * h)
        gx = np.where(on_x, 0.0, gx)
        gy = np.where(on_y, 0.0, gy)
        g2 = gx * gx + gy * gy
        k = np.argmin(np.abs(d[:, None] - lines[None, :]), 1)
        off = d - lines[k]
        move = (np.abs(off) < step * 0.5) & (g2 > 0.25)
        X = np.clip(np.where(move, X - off * gx / np.maximum(g2, 1e-9), X), -hx, hx)
        Y = np.clip(np.where(move, Y - off * gy / np.maximum(g2, 1e-9), Y), -hy, hy)
    d, along, elem = field(X, Y)
    i, j = np.meshgrid(np.arange(nx), np.arange(ny), indexing="ij")
    i, j = i.ravel(), j.ravel()
    F = np.stack([i * (ny + 1) + j, (i + 1) * (ny + 1) + j, (i + 1) * (ny + 1) + j + 1, i * (ny + 1) + j + 1], 1)
    ring = [a * (ny + 1) for a in range(nx + 1)] + [nx * (ny + 1) + b for b in range(1, ny + 1)] + \
           [a * (ny + 1) + ny for a in range(nx - 1, -1, -1)] + [b for b in range(ny - 1, 0, -1)]
    return X, Y, d, along, F, ring


# ---------------------------------------------------------------- noise and wear helpers

def vnoise2(x, y, period, seed):
    tbl = np.random.RandomState(abs(seed * 53 + 11) % (2 ** 31)).rand(256, 256)
    qx, qy = np.asarray(x, np.float64) / period + 500.0, np.asarray(y, np.float64) / period + 500.0
    i, j = np.floor(qx).astype(int), np.floor(qy).astype(int)
    fx, fy = qx - i, qy - j
    fx, fy = fx * fx * (3 - 2 * fx), fy * fy * (3 - 2 * fy)
    a, b = tbl[i % 256, j % 256], tbl[(i + 1) % 256, j % 256]
    c, d = tbl[i % 256, (j + 1) % 256], tbl[(i + 1) % 256, (j + 1) % 256]
    return (a * (1 - fx) + b * fx) * (1 - fy) + (c * (1 - fx) + d * fx) * fy


def fbm(x, y, period, seed, octaves=3):
    out, amp, tot = 0.0, 1.0, 0.0
    for o in range(octaves):
        out = out + amp * vnoise2(x, y, period / 2 ** o, seed + o * 17)
        tot += amp
        amp *= 0.5
    return out / tot


def edge_fade(X, Y, hx, hy):
    return np.clip((np.minimum(hx - np.abs(X), hy - np.abs(Y))) / EDGE_FADE, 0.0, 1.0)


def mul(t, m, c, w):
    t[m] *= 1.0 + (np.asarray(c, np.float64) - 1.0) * np.asarray(w, np.float64)[..., None]


# ---------------------------------------------------------------- markings

def paint_faces(sec, kind, cx, cy, cd, cal, extra):
    """Material overrides for markings by face centroid: returns (white mask, yellow mask)."""
    white = np.zeros(cx.shape, bool)
    yellow = np.zeros(cx.shape, bool)
    style = sec.paint
    if style is None or kind in ("roundabout_ring",):
        return white, yellow
    cwh = sec.cw / 2
    period, on = (8.0, 4.0) if style == "main" else (4.0, 2.0)
    if style in ("town", "cycle", "main"):
        if kind == "curve":
            white |= (cd < 0.05) & (((cal > 1.0) & (cal < 2.6)) | ((cal > 3.68) & (cal < 5.28)))
        elif kind in ("straight", "end"):
            ph = (cy + 4.0) % period
            white |= (np.abs(cx) < 0.05) & (ph > (period - on) / 2) & (ph < (period + on) / 2) & ((kind != "end") | (cy < -1.0))
        elif kind in ("t", "x"):
            ph = (cx + 4.0) % period
            white |= (np.abs(cy) < 0.05) & (ph > (period - on) / 2) & (ph < (period + on) / 2) & ((style == "main") | (np.abs(cx) > cwh))
    if kind in ("t", "x") and style in ("town", "cycle", "main", "stop"):
        for sgn in ((-1,) if kind == "t" else (-1, 1)):
            q, lat = sgn * cy, sgn * cx                     # depth along the minor arm, and the approaching vehicle's side (> 0)
            if style == "stop":                             # the 1920s: one solid stop line
                white |= (q > cwh + 0.1) & (q < cwh + 0.3) & (lat > 0.05) & (lat < cwh - 0.1)
                continue
            gw = ((q > cwh + 0.05) & (q < cwh + 0.25)) | ((q > cwh + 0.35) & (q < cwh + 0.55))
            white |= gw & (lat > 0.05) & (lat < cwh - 0.15) & (((lat + 8.0) % 0.9) < 0.6)
            white |= (np.abs(cx) < 0.05) & (q > cwh + 0.75)
    if style == "main":
        if kind in ("t", "x"):
            mouth = (np.abs(cx) < cwh + 0.3) & ((cy < 0) | (kind == "x"))
            minor = (cy < -cwh - 0.2) | ((kind == "x") & (cy > cwh + 0.2))
            white |= (np.abs(np.abs(cy) - 3.40) < 0.05) & ~mouth
            white |= (np.abs(np.abs(cx) - 3.40) < 0.05) & minor
        else:
            white |= (cd > 3.35) & (cd < 3.45)
    if style == "town" and kind in ("straight", "curve", "end"):
        yellow |= ((cd > 2.6) & (cd < 2.7)) | ((cd > 2.75) & (cd < 2.85))      # double yellow lines along the kerbs
    if style == "cycle":
        white |= (cd > 1.75) & (cd < 1.85) & ((kind in ("straight", "curve", "end")) | (np.maximum(np.abs(cx), np.abs(cy)) > cwh + 0.2))
    if extra == "zebra":
        white |= (np.abs(cy) < 1.25) & (np.abs(cx) < cwh - 0.1) & (((cx + 8.0) % 1.0) < 0.5)
        yellow &= np.abs(cy) > 1.6
    return white, yellow


# ---------------------------------------------------------------- one module

def build_module(sec, kind, seed=1, extra=None, field=None, hx=4.0, hy=4.0, step=STEP, name=None):
    rs = np.random.RandomState(seed)
    field = field or (lambda x, y: skeleton_fields(kind, x, y))
    X, Y, d, along, F, ring = build_grid(sec, field, hx, hy, step)
    Z = sec.z(d)
    fade = edge_fade(X, Y, hx, hy)
    T = np.ones((len(X), 3))
    cw2 = sec.cw / 2
    n1 = fbm(X, Y, 1.6, seed)
    n2 = fbm(X, Y, 0.5, seed + 3)
    road = d < cw2
    fam = sec.family
    if fam == "lane":
        mul(T, d < 1.25, (0.80, 0.68, 0.52), np.ones(int((d < 1.25).sum())))
        rut = np.exp(-((d - 0.6) / 0.2) ** 2)
        mul(T, road, (0.62, 0.58, 0.52), rut[road] * (0.6 + 0.4 * n2[road]))
        for _ in range(rs.randint(1, 4)):                    # puddles in the ruts
            k = rs.randint(len(X))
            if not (0.45 < d[k] < 0.75) or fade[k] < 0.5:
                continue
            w = np.clip(1.0 - np.hypot(X - X[k], Y - Y[k]) / rs.uniform(0.3, 0.6), 0.0, 1.0) * fade
            Z = Z - 0.02 * w
            mul(T, w > 0, (0.35, 0.34, 0.32), w[w > 0] ** 0.5)
        mul(T, d > 1.2, (0.85, 0.88, 0.8), np.clip((2.0 - d[d > 1.2]) / 0.8, 0.0, 1.0) * 0.5)
    if fam == "cobble":
        mul(T, road, (0.86, 0.85, 0.82), (n1[road] - 0.3).clip(0, 1) * 1.2)
        g = (d > 2.15) & (d < 2.55)
        mul(T, g, (0.55, 0.58, 0.48), np.clip(n2[g] * 1.4 - 0.3, 0.2, 1.0))
        mul(T, road, (1.06, 1.05, 1.04), np.exp(-((d[road] - 1.2) / 0.35) ** 2) * 0.6)
        mul(T, road, (0.72, 0.7, 0.62), np.exp(-(d[road] / 0.5) ** 2) * (0.4 + 0.6 * n2[road]))
    if fam in ("tarmac", "main"):
        if sec.name == "tarred":
            mul(T, road, (0.72, 0.71, 0.70), np.ones(int(road.sum())))        # the dark tarred surface of the 1920s
        lanes = {"main": 1.85, "cycle": 0.9}.get(sec.name, 1.5)
        oil = np.exp(-((d - lanes) / 0.35) ** 2) * np.clip(fbm(X, Y, 0.9, seed + 7) * 1.6 - 0.4, 0.0, 1.0)
        mul(T, road, (0.6, 0.6, 0.62), oil[road] * fade[road])
        mul(T, road, (1.08, 1.08, 1.07), np.exp(-((np.abs(d[road] - lanes) - 0.75) / 0.25) ** 2) * 0.7)
        g = (d > cw2 - 0.35) & road
        mul(T, g, (0.62, 0.62, 0.55), np.clip((d[g] - cw2 + 0.35) / 0.35, 0.0, 1.0) * (0.5 + 0.5 * n2[g]))
        if sec.name == "cycle":
            c = (d > 1.85) & road
            mul(T, c, (0.78, 0.36, 0.30), np.ones(int(c.sum())))             # red surfaced cycle lanes
        lim = min(hx, hy) - 2.0
        for _ in range(rs.randint(1, 4) if sec.name != "tarred" else 1):     # patches of newer asphalt with sealed edges
            w, h = rs.choice([1.2, 1.6, 2.0, 2.4]), rs.choice([0.8, 1.2, 1.6, 2.0, 2.8])
            if rs.rand() < 0.5:
                w, h = h, w
            cx, cy = round(rs.uniform(-lim, lim), 1), round(rs.uniform(-lim, lim), 1)
            m = (np.abs(X - cx) <= w / 2 + 1e-6) & (np.abs(Y - cy) <= h / 2 + 1e-6) & road
            tone = rs.choice([0.72, 0.8, 1.12])
            mul(T, m, (tone, tone, tone * 1.01), np.ones(int(m.sum())))
            edge = m & ((np.abs(np.abs(X - cx) - w / 2) < 1e-3) | (np.abs(np.abs(Y - cy) - h / 2) < 1e-3))
            mul(T, edge, (0.55, 0.55, 0.55), np.ones(int(edge.sum())))
        for _ in range(rs.randint(0, 3) if sec.name in ("tarmac", "tarred", "main") else 0):
            k = rs.randint(len(X))
            if d[k] > cw2 - 0.4 or fade[k] < 0.8:
                continue
            w = np.clip(1.0 - np.hypot(X - X[k], (Y - Y[k]) * rs.uniform(0.7, 1.3)) / rs.uniform(0.2, 0.42), 0.0, 1.0)
            Z = Z - rs.uniform(0.03, 0.05) * np.sqrt(w)
            mul(T, w > 0, (0.5, 0.48, 0.45), np.minimum(w[w > 0] * 2.5, 1.0))
    if fam == "shared":
        mul(T, d < 2.5, (0.9, 0.9, 0.88), np.exp(-((d[d < 2.5] - 0.9) / 0.4) ** 2) * 0.5)   # where the pods run
        r_ = (d >= 2.5) & (d < 2.8)
        mul(T, r_, (0.55, 0.6, 0.55), np.ones(int(r_.sum())))                                 # the wet rill
    foot = d > cw2 + 0.3
    if fam in ("cobble", "tarmac", "shared"):
        mul(T, foot, (0.82, 0.82, 0.78), (n1[foot] * 1.3 - 0.4).clip(0, 1) * (0.8 if fam != "shared" else 0.4))
    if fam != "lane":
        T = 1.0 + (T - 1.0) * fade[:, None]
    # gully grates at the kerb on tarmac streets
    grates = []
    if sec.name in ("tarred", "tarmac", "cycle") and kind in ("straight", "end"):
        grates = [(cw2 - 0.4, cw2, 1.6, 2.2), (-cw2, -cw2 + 0.4, -2.2, -1.6)]
    for (x0, x1, y0, y1) in grates:
        inner = (X > x0 + 1e-6) & (X < x1 - 1e-6) & (Y > y0 + 1e-6) & (Y < y1 - 1e-6)
        Z = np.where(inner, Z - 0.015, Z)
    # faces: material by the centroid
    cX, cY = X[F].mean(1), Y[F].mean(1)
    cd, cal, _ = field(cX, cY)
    mats = sec.mat(cd)
    white, yellow = paint_faces(sec, kind, cX, cY, cd, cal, extra)
    mats = np.where(white & (cd < cw2), "m_tarmac_paint", mats)
    mats = np.where(yellow & (cd < cw2), "m_tarmac_paint_yellow", mats)
    for (x0, x1, y0, y1) in grates:
        mats = np.where((cX > x0) & (cX < x1) & (cY > y0) & (cY < y1), "m_iron_road_gully", mats)
    return finish_module(sec, kind, seed, X, Y, Z, T, d, along, F, ring, mats, fade, name or f"road_{sec.name}_{kind}")


def finish_module(sec, kind, seed, X, Y, Z, T, d, along, F, ring, mats, fade, name, extra_parts=()):
    V = np.stack([X, Y, Z], 1)
    base = len(V)
    V = np.concatenate([V, np.stack([X[ring], Y[ring], np.full(len(ring), -0.10)], 1)])
    T = np.concatenate([T, T[ring] * 0.6])
    skirt = [(ring[k], ring[(k + 1) % len(ring)], base + (k + 1) % len(ring), base + k) for k in range(len(ring))]
    faces = [tuple(f) for f in F] + skirt
    edge_mat = mats[0] if len(mats) else "m_verge_grass"
    fmats = list(mats) + [str(sec.mat(np.array([9.0]))[0])] * len(skirt)
    al_v = np.concatenate([along, along[ring]])
    d_v = np.concatenate([d, d[ring]])
    kf, kw = sec.kerb or (0.0, 1.0)
    uv = []
    for f, m in zip(faces, fmats):
        per = PERIOD[SLOT_SET[m]] if m in SLOT_SET else 1.0
        for vi in f:
            x, y, z = V[vi]
            if m == "m_road_earth":                     # the cart track photograph: U across (mirrored about the middle), V along
                uv.append((0.5 - min(d_v[vi], 1.2) / 2.4, al_v[vi] / per))
            elif m == "m_paving_kerb":                  # one stone's width of the granite photograph (its stones stand side by side)
                uv.append((0.215 + np.clip((d_v[vi] - kf) / kw, 0.0, 1.0) * 0.17, al_v[vi] / per))
            elif m == "m_paving_kerb_concrete":
                uv.append((0.30 + np.clip((d_v[vi] - kf) / kw, 0.0, 1.0) * 0.15, al_v[vi] / per))
            elif vi >= base:
                uv.append(((x + y) / per, z / per))
            else:
                uv.append((x / per, y / per))
    ob = shapes.from_arrays(name, V, faces, np.array(uv), smooth=True)
    slots = sorted(set(fmats), key=fmats.index)
    me = ob.data
    me.materials.clear()
    for s in slots:
        me.materials.append(bpy.data.materials[s])
    me.polygons.foreach_set("material_index", np.array([slots.index(m) for m in fmats], np.int32))
    shapes.smooth_shade(ob, 35.0)
    kit.tint_array(ob, np.clip(T, 0.0, 1.0))
    parts = [ob] + list(extra_parts)
    if sec.family in ("tarmac", "cobble"):
        parts.append(tufts(sec, seed, X, Y, d, fade, Z))
    out = kit.finish([p for p in parts if p], name, ao=True, samples=24, strength=0.8, floor=0.5, ground=False)
    log(f"{name}: tris {shapes.tri_count(out)}, slots {slots}")
    return out


def tufts(sec, seed, X, Y, d, fade, Z):
    """Weeds: grass tufts in the gutter against the kerb."""
    rng = random.Random(seed * 7 + 3)
    cand = np.where((d > sec.cw / 2 - 0.08) & (d < sec.cw / 2) & (fade > 0.4))[0]
    if len(cand) == 0:
        return None
    V, Fc, C = [], [], []
    for _ in range(9):
        k = int(cand[rng.randrange(len(cand))])
        cx, cy, cz = X[k], Y[k], Z[k]
        g = np.array(rng.choice([(0.10, 0.16, 0.05), (0.13, 0.18, 0.06), (0.16, 0.17, 0.07), (0.20, 0.17, 0.08)])) * rng.uniform(0.85, 1.2)
        for _b in range(rng.randrange(4, 8)):
            a = rng.uniform(0, 2 * math.pi)
            h = rng.uniform(0.06, 0.16)
            lean = rng.uniform(0.02, 0.07)
            w = 0.014
            dx, dy = math.cos(a), math.sin(a)
            i0 = len(V)
            V += [(cx - dy * w, cy + dx * w, cz - 0.005), (cx + dy * w, cy - dx * w, cz - 0.005), (cx + dx * lean, cy + dy * lean, cz + h)]
            Fc.append((i0, i0 + 1, i0 + 2))
            C += [tuple(g * 0.85), tuple(g * 0.85), tuple(g * 1.25)]
    ob = shapes.from_arrays("tufts", V, Fc, np.zeros((len(Fc) * 3, 2)), smooth=False)
    shapes.set_material(ob, "foliage_weeds")
    kit.tint_array(ob, np.array(C))
    return ob


# ---------------------------------------------------------------- the big pieces: dual carriageway, boulevard, roundabout, precinct

class Strip(Section):
    """A cross-section given as bands across |x| (for the straight two-tile pieces)."""

    def __init__(self, name, bands, era, family="tarmac"):
        self.bands = bands                         # [(x_to, material, z_at_start, z_at_end)]
        self.family = family
        lines = [b[0] for b in bands[:-1]]
        super().__init__(name, 2 * bands[0][0], lines, era)

    def z(self, d):
        out = np.zeros_like(d)
        x0 = 0.0
        for x1, _, z0, z1 in self.bands:
            m = (d >= x0) & (d < x1 + 1e-9)
            out[m] = z0 + (z1 - z0) * (d[m] - x0) / max(x1 - x0, 1e-6)
            x0 = x1
        return out

    def mat(self, d):
        out = np.full(d.shape, self.bands[-1][1], dtype=object)
        for x1, m, _, _ in reversed(self.bands):
            out = np.where(d < x1, m, out)
        return out.astype(str)


def build_dual(seed=9):
    sec = Strip("dual", [(0.70, "m_paving_hardstrip", 0.10, 0.10), (8.0, "m_tarmac_road", 0.09, 0.02)], (1960, 2050))
    sec.lines = [0.70, 0.95, 1.05, 4.30, 4.40, 7.65, 7.75]
    fld = lambda x, y: (np.abs(x), y, np.zeros(x.shape, int))  # noqa: E731
    X, Y, d, along, F, ring = build_grid(sec, fld, 8.0, 4.0, STEP)
    Z = sec.z(d)
    fade = edge_fade(X, Y, 8.0, 4.0)
    T = np.ones((len(X), 3))
    for lane in (2.55, 6.0):
        oil = np.exp(-((d - lane) / 0.4) ** 2) * np.clip(fbm(X, Y, 1.1, seed + 7) * 1.6 - 0.4, 0.0, 1.0)
        mul(T, d > 0.7, (0.62, 0.62, 0.64), oil[d > 0.7] * fade[d > 0.7])
    cX, cY = X[F].mean(1), Y[F].mean(1)
    cd = np.abs(cX)
    lane_line = (np.abs(cd - 4.35) < 0.05) & (((cY + 4.0) % 8.0 > 2.0) & ((cY + 4.0) % 8.0 < 6.0))
    mats = np.where(cd < 0.7, "m_paving_hardstrip", np.where(((cd > 0.95) & (cd < 1.05)) | ((cd > 7.65) & (cd < 7.75)) | lane_line, "m_tarmac_paint", "m_tarmac_road"))
    K = []
    for yy in np.arange(-3.0, 4.0, 2.0):                 # the safety barrier: posts every 2 m, a steel beam each side at 0.6 m
        p = kit.block((0.1, 0.1, 0.75), (0.0, float(yy), 0.45), chamfer=0.01)
        shapes.set_material(p, "m_paving_kerb_concrete")
        compat.set_uv_data(p, np.zeros((len(p.data.loops), 2)))
        kit.tint(p, (0.55, 0.55, 0.56))
        K.append(p)
    for sx in (-1, 1):
        prof = [(sx * 0.08, 0.50), (sx * 0.14, 0.53), (sx * 0.10, 0.58), (sx * 0.14, 0.63), (sx * 0.08, 0.66), (sx * 0.06, 0.66), (sx * 0.06, 0.50)]
        rings = [[(x, float(y), z) for (x, z) in prof] for y in np.linspace(-4.0, 4.0, 9)]
        b = kit.loft(rings, "beam", cap_start=False, cap_end=False)
        shapes.set_material(b, "m_paving_kerb_concrete")
        kit.tint(b, (0.85, 0.86, 0.88))
        K.append(b)
    return finish_module(sec, "straight", seed, X, Y, Z, T, d, along, F, ring, mats, fade, "road_dual_straight", K)


def build_boulevard(seed=11):
    """2040: two tiles across. Pod lane 5 m in the middle, low granite kerbs, planted beds with the tree rows, red cycle tracks,
    pale footways to the edges."""
    sec = Strip("boulevard", [(2.5, "m_tarmac_road", 0.06, 0.03), (2.62, "m_paving_kerb", 0.03, 0.09), (4.2, "m_verge_beds", 0.11, 0.11),
                              (4.32, "m_paving_kerb", 0.09, 0.07), (6.0, "m_tarmac_road", 0.07, 0.07), (6.1, "m_paving_pale", 0.07, 0.08),
                              (8.0, "m_paving_pale", 0.08, 0.09)], (2030, 2050), family="shared")
    sec.kerb = (2.5, 0.12)
    sec.lines = [2.5, 2.52, 2.62, 4.2, 4.32, 6.0, 6.1]
    fld = lambda x, y: (np.abs(x), y, np.zeros(x.shape, int))  # noqa: E731
    X, Y, d, along, F, ring = build_grid(sec, fld, 8.0, 4.0, STEP)
    Z = sec.z(d)
    fade = edge_fade(X, Y, 8.0, 4.0)
    T = np.ones((len(X), 3))
    mul(T, d < 2.5, (1.25, 1.24, 1.2), np.ones(int((d < 2.5).sum())))           # pale asphalt of the pod lane
    c = (d > 4.32) & (d < 6.0)
    mul(T, c, (0.78, 0.40, 0.33), np.ones(int(c.sum())))                          # the cycle tracks
    b = (d > 2.62) & (d < 4.2)
    Z = np.where(b, Z + 0.04 * fbm(X, Y, 0.6, seed), Z)
    cX, cY = X[F].mean(1), Y[F].mean(1)
    mats = sec.mat(np.abs(cX))
    mats = np.where((np.abs(np.abs(cX) - 4.38) < 0.04) | ((np.abs(cX) < 0.05) & ((cY + 4.0) % 4.0 > 1.0) & ((cY + 4.0) % 4.0 < 3.0)), "m_tarmac_paint", mats)
    return finish_module(sec, "straight", seed, X, Y, Z, T, d, along, F, ring, mats, fade, "road_boulevard_straight")


def build_roundabout(seed=13):
    sec = Tarmac("roundabout", (1960, 2050))
    sec.paint = None
    sec.lines = [3.0, 3.15, 3.75 * 0 + (7.5 - 3.75) * 3.0 / 3.5]      # the kerb front and back, and the island's edge (r = 3.75) in ring units
    step = 0.2
    fld = roundabout_fields
    X, Y, d, along, F, ring = build_grid(sec, fld, 12.0, 12.0, step)
    Z = sec.z(d)
    r = np.hypot(X, Y)
    island = r < 3.75
    Z = np.where(island, 0.16 + 0.12 * np.clip(1.0 - r / 3.75, 0.0, 1.0) ** 0.5, Z)
    fade = edge_fade(X, Y, 12.0, 12.0)
    T = np.ones((len(X), 3))
    road = d < 3.0
    mul(T, road, (0.6, 0.6, 0.62), (np.exp(-((r - 7.5) / 1.2) ** 2) * np.clip(fbm(X, Y, 1.4, seed) * 1.6 - 0.5, 0, 1))[road])
    mul(T, road, (1.07, 1.07, 1.06), (np.exp(-((r - 6.0) / 0.5) ** 2) + np.exp(-((r - 9.0) / 0.5) ** 2))[road] * 0.5)
    T = 1.0 + (T - 1.0) * fade[:, None]
    cX, cY = X[F].mean(1), Y[F].mean(1)
    cd, _, _ = fld(cX, cY)
    cr = np.hypot(cX, cY)
    mats = sec.mat(cd)
    mats = np.where(cr < 3.75, "m_verge_beds", mats)
    # give way: broken double lines across the entry lane of each arm (traffic keeps left: the entry is on the arm's left)
    for (ux, uy) in ((0, -1), (0, 1), (1, 0), (-1, 0)):
        q = cX * ux + cY * uy                              # out along the arm
        lat = -(cX * uy - cY * ux) * 1.0                   # the entering vehicle's side
        gw = ((q > 11.0) & (q < 11.2)) | ((q > 11.3) & (q < 11.5))
        mats = np.where(gw & (lat > 0.05) & (lat < 2.85) & (((lat + 8.0) % 0.9) < 0.6), "m_tarmac_paint", mats)
        mats = np.where((np.abs(cX * uy - cY * ux) < 0.05) & (q > 11.7), "m_tarmac_paint", mats)
    # the ring's lane line, broken
    mats = np.where((np.abs(cr - 7.5) < 0.05) & (((np.arctan2(cY, cX) * 7.5) % 3.0) < 1.5) & (cd < 3.0), "m_tarmac_paint", mats)
    return finish_module(sec, "roundabout", seed, X, Y, Z, T, d, along, F, ring, mats, fade, "road_roundabout")


def build_precinct(seed=15):
    """The 1960s precinct: one tile of concrete paving with a raised planter and a bench."""
    sec = Strip("precinct", [(9.0, "m_paving_footway_slabs", 0.14, 0.14)], (1960, 1999), family="shared")
    sec.lines = [9.0]
    fld = lambda x, y: (np.maximum(np.abs(x), np.abs(y)) * 0 + 5.0, y, np.zeros(x.shape, int))  # noqa: E731
    X, Y, d, along, F, ring = build_grid(sec, lambda x, y: (np.zeros_like(x), y, np.zeros(x.shape, int)), 4.0, 4.0, 0.2)
    Z = np.full(len(X), 0.14)
    fade = edge_fade(X, Y, 4.0, 4.0)
    T = np.ones((len(X), 3))
    mul(T, np.ones(len(X), bool), (0.85, 0.85, 0.82), (fbm(X, Y, 1.2, seed) * 1.4 - 0.4).clip(0, 1) * fade)
    mats = np.array(["m_paving_footway_slabs"] * len(F))
    K = []
    pl = kit.block((2.4, 1.2, 0.5), (0.8, 0.6, 0.38), chamfer=0.02)                 # the planter: a precast trough
    shapes.set_material(pl, "m_paving_kerb_concrete")
    box_uv(pl, 1.0)
    kit.tint(pl, (0.85, 0.85, 0.82))
    K.append(pl)
    soil = kit.block((2.2, 1.0, 0.04), (0.8, 0.6, 0.61), chamfer=0.01)
    shapes.set_material(soil, "m_verge_beds")
    box_uv(soil, 4.0)
    K.append(soil)
    for (bx, by, sx, sy, sz) in ((-1.6, -1.2, 1.8, 0.4, 0.06), (-2.3, -1.2, 0.12, 0.35, 0.42), (-0.9, -1.2, 0.12, 0.35, 0.42)):
        b = kit.block((sx, sy, sz), (bx, by, 0.14 + (0.42 if sz < 0.1 else sz / 2)), chamfer=0.01)
        shapes.set_material(b, "m_paving_kerb_concrete" if sz > 0.1 else "m_paving_footway_slabs")
        box_uv(b, 1.0)
        K.append(b)
    return finish_module(sec, "square", seed, X, Y, Z, T, d, along, F, ring, mats, fade, "road_precinct", K)


def box_uv(ob, period):
    P, N, _ = kit._loop_data(ob)
    dom = np.argmax(np.abs(N), 1)
    uv = np.zeros((len(P), 2))
    for dax in range(3):
        m = dom == dax
        a1, a2 = [i for i in range(3) if i != dax]
        uv[m, 0] = P[m, a1] / period
        uv[m, 1] = P[m, a2] / period
    compat.set_uv_data(ob, uv)


# ---------------------------------------------------------------- export

def sidecar_extra(sec, kind, extra):
    conn = list(KINDS.get(kind, "SN"))
    cw2 = sec.cw / 2
    lanes = {"lane": [0.0], "cobble": [-1.2, 1.2], "tarred": [-1.4, 1.4], "tarmac": [-1.5, 1.5], "cycle": [-0.9, 0.9], "main": [-1.85, 1.85], "shared": [-1.25, 1.25]}[sec.name]
    stops = []
    if kind in ("t", "x"):
        stops.append([-cw2 / 2, -cw2 - 0.7, 0.0])
        if kind == "x":
            stops.append([cw2 / 2, cw2 + 0.7, 180.0])
    off = {"lane": 2.6, "cobble": 3.2, "tarred": 3.4, "tarmac": 3.45, "cycle": 3.45, "main": 3.85, "shared": 3.3}[sec.name]
    # a prop's front (its -Y) faces the road: on the +X footway turned -90, on the -X footway +90, on the +Y footway not at all
    fur = {"straight": [[off, 0.0, -90.0], [-off, 0.0, 90.0]], "t": [[0.0, off, 0.0]], "end": [[off, -2.0, -90.0], [-off, -2.0, 90.0]]}.get(kind, [])
    if sec.name == "main":
        fur = fur[:1] if kind == "straight" else []
    trees = [[3.4, 0.0], [-3.4, 0.0]] if sec.name == "shared" and kind == "straight" else []
    return {"surface": sec.name, "kind": kind if not extra else f"{kind}_{extra}", "era_from": sec.era[0], "era_to": sec.era[1], "connects": conn,
            "section": {"carriageway": sec.cw, "lines": [float(v) for v in sec.lines]}, "lanes": lanes, "keep": "left", "stop_lines": stops,
            "furniture": fur, "trees": trees, "tiles": [1, 1], "age": 0.5}


def export_one(ob, aid, extra, notes):
    extra["texture_sets"] = sorted({SLOT_SET[m.name] for m in ob.data.materials if m and m.name in SLOT_SET})
    side = wb.export_asset(ob, aid, "road", vertex_color="ACTIVE", ground=True, extra=extra, notes=notes)
    shapes.remove(ob)
    return aid, side["tris"], "wmask" in side


def export_all():
    lib.reset()
    road_materials()
    which = ARGS.get("ids", "")
    want = (lambda i: not which or i in which.split(","))
    made = []
    jobs = [(s, k, None) for s in ("lane", "cobble", "tarred", "tarmac", "cycle", "main", "shared") for k in ("straight", "curve", "t", "x", "end")]
    jobs.append(("tarmac", "straight", "zebra"))
    for n, (surface, kind, extra) in enumerate(jobs):
        aid = f"road_{surface}_{kind}" + (f"_{extra}" if extra else "")
        if not want(aid):
            continue
        sec = SECTIONS[surface]
        ob = build_module(sec, kind, seed=n + 1, extra=extra, name=aid)
        made.append(export_one(ob, aid, sidecar_extra(sec, kind, extra),
                               f"Road module, surface {surface}, {kind}{' with a zebra crossing' if extra else ''}: origin at the tile's middle on the formation; turn in 90 degree steps."))
    specials = [("road_dual_straight", build_dual, {"surface": "dual", "kind": "straight", "era_from": 1960, "era_to": 2050, "connects": ["S", "N"], "tiles": [2, 1],
                                                    "lanes": [-6.0, -2.55, 2.55, 6.0], "keep": "left", "furniture": [], "age": 0.5},
                 "Dual carriageway, two tiles across (x -8 .. 8), one tile along; origin at the middle of the pair."),
                ("road_boulevard_straight", build_boulevard, {"surface": "boulevard", "kind": "straight", "era_from": 2030, "era_to": 2050, "connects": ["S", "N"], "tiles": [2, 1],
                                                             "lanes": [-1.25, 1.25], "cycle": [-5.15, 5.15], "keep": "left", "trees": [[-3.4, 0.0], [3.4, 0.0], [-3.4, -4.0], [3.4, -4.0]],
                                                             "furniture": [[7.2, 0.0, -90.0], [-7.2, 0.0, 90.0]], "age": 0.4},
                 "Boulevard of 2040, two tiles across: pod lane 5 m, planted beds with tree spots (`trees`), red cycle tracks, pale footways; origin at the middle of the pair."),
                ("road_roundabout", build_roundabout, {"surface": "tarmac", "kind": "roundabout", "era_from": 1960, "era_to": 2050, "connects": ["S", "N", "E", "W"], "tiles": [3, 3],
                                                      "ring_radius": 7.5, "island_radius": 4.0, "keep": "left", "furniture": [], "age": 0.5},
                 "Roundabout, three tiles by three (24 m), origin at its middle; its four arms meet `road_tarmac_*` modules at the middles of its edges. Traffic goes round clockwise (keep left)."),
                ("road_precinct", build_precinct, {"surface": "precinct", "kind": "square", "era_from": 1960, "era_to": 1999, "connects": [], "tiles": [1, 1], "age": 0.55},
                 "Precinct paving of the 1960s, one tile, with a concrete planter and a bench; lay it on every tile of a pedestrian precinct, turned at random.")]
    for aid, fn, e, notes in specials:
        if want(aid):
            made.append(export_one(fn(), aid, dict(e), notes))
    log("EXPORT DONE: " + ", ".join(f"{a} {t}{'' if w else ' (no mask)'}" for a, t, w in made))


# ---------------------------------------------------------------- review

ROT = {"S": "E", "E": "N", "N": "W", "W": "S"}


def pick(mask):
    for kind, canon in KINDS.items():
        c = set(canon)
        for k in range(4):
            if c == set(mask):
                return kind, k
            c = {ROT[e] for e in c}
    return None, 0


NET = [(x, 2) for x in range(0, 7)] + [(3, y) for y in range(-1, 6) if y != 2] + [(6, 3), (6, 4), (5, 4), (4, 4)]


def review():
    from weather import assets, preview
    sys.path.append(os.path.join(HERE, "..", "flora"))
    import scene as flora_scene
    lib.reset()
    root = os.path.join(wb.export_dir(), "road")
    cache = {}

    def load(aid):
        if aid not in cache:
            with open(os.path.join(root, aid + ".json")) as f:
                side = json.load(f)
            ob = assets.import_glb(os.path.join(root, aid + ".glb"), aid)
            if "wmask" in side:
                side["wmask"]["path"] = os.path.join(root, side["wmask"]["file"])
                i = side["wmask"].get("texcoord", len(ob.data.uv_layers) - 1)
                if 0 <= i < len(ob.data.uv_layers):
                    ob.data.uv_layers[i].name = "wmask"
            ob.hide_render = ob.hide_viewport = True
            cache[aid] = (ob, side)
        return cache[aid]

    placed = []

    def put(aid, x, y, quarter=0):
        ob, side = load(aid)
        c = shapes.duplicate(ob, f"x_{aid}_{len(placed)}")
        c.hide_render = c.hide_viewport = False
        c.matrix_world = Matrix.Translation((x, y, 0.0)) @ Matrix.Rotation(quarter * math.pi / 2, 4, "Z")
        placed.append((c, side))

    only_s = ARGS.get("surfaces", "lane,cobble,tarred,tarmac,cycle,main,shared").split(",")
    origins = {"lane": (-120.0, 24.0), "cobble": (-64.0, 24.0), "tarred": (-8.0, 24.0), "tarmac": (-120.0, -48.0), "cycle": (-64.0, -48.0),
               "main": (-8.0, -48.0), "shared": (40.0, 90.0)}
    cells = set(NET)
    for surface in only_s:
        ox, oy = origins[surface]
        for (i, j) in NET:
            mask = [e for e, (di, dj) in (("S", (0, -1)), ("N", (0, 1)), ("E", (1, 0)), ("W", (-1, 0))) if (i + di, j + dj) in cells]
            kind, q = pick(mask)
            aid = f"road_{surface}_{kind}"
            if surface == "tarmac" and (i, j) == (1, 2):
                aid = "road_tarmac_straight_zebra"
            put(aid, ox + 8.0 * i, oy + 8.0 * j, q)
    # the specials: a dual carriageway, a boulevard, and a roundabout with tarmac arms, and a precinct square
    for j in range(5):
        put("road_dual_straight", 60.0, -56.0 + 8.0 * j)
        put("road_boulevard_straight", 90.0, -56.0 + 8.0 * j)
    rx, ry = 60.0, 0.0
    rcy = ry + 44.0
    put("road_roundabout", rx, rcy)
    for k in range(1, 3):
        put("road_tarmac_straight", rx - 12.0 - 8.0 * k + 4.0, rcy, 1)
        put("road_tarmac_straight", rx + 12.0 + 8.0 * k - 4.0, rcy, 1)
        put("road_tarmac_straight", rx, rcy - 12.0 - 8.0 * k + 4.0, 0)
    for i in range(3):
        for j in range(2):
            put("road_precinct", 104.0 + 8.0 * i, 8.0 + 8.0 * j, (i + j) % 4)
    g = flora_scene.ground(size=320.0, step=1.0, seed=5)
    V = shapes.verts_of(g)
    V[:, 2] = V[:, 2] * 0.2 - 0.02
    shapes.set_verts(g, V)
    bpy.context.view_layer.update()
    for c, side in placed:
        try:
            preview.apply(c, age=float(side.get("age", 0.5)), damp=0.35, soot=0.2, category="road", mask=(side.get("wmask") or {}).get("path"), world=True)
        except Exception as e:  # noqa: BLE001
            log(f"weathering preview failed on {c.name}: {e!r}")
    everything = [c for c, _ in placed] + [g]
    GAME = dict(sun_az=292.0, sun_el=24.0)

    def at(surface, i, j, z=0.0):
        ox, oy = origins[surface]
        return (ox + 8.0 * i, oy + 8.0 * j, z)

    frames = [("rd_1_cobble_far", "far", at("cobble", 3, 2), 225.0), ("rd_2_cobble_near", "near", at("cobble", 3, 2), 225.0),
              ("rd_3_lane_near", "near", at("lane", 3, 2), 225.0), ("rd_4_tarmac_far", "far", at("tarmac", 3, 2), 225.0),
              ("rd_5_tarmac_near", "near", at("tarmac", 3, 2), 225.0), ("rd_6_main_near", "near", at("main", 3, 2), 225.0),
              ("rd_7_dual_mid", "mid", (75.0, -40.0, 0.0), 225.0), ("rd_8_tarred_far", "far", at("tarred", 3, 2), 225.0),
              ("rd_9_cycle_near", "near", at("cycle", 3, 2), 225.0), ("rd_10_shared_far", "far", at("shared", 3, 2), 225.0),
              ("rd_11_roundabout_far", "far", (rx, rcy, 0.0), 225.0), ("rd_12_boulevard_near", "near", (90.0, -40.0, 0.0), 225.0),
              ("rd_13_precinct_near", "near", (112.0, 12.0, 0.0), 225.0)]
    only = ARGS.get("frames", "")
    for name, shot, tgt, az in frames:
        if only and not any(name.endswith(k) or k in name for k in only.split(",")):
            continue
        try:
            wb.gamecam(everything, wb.out(name + ".jpg"), shot=shot, az=az, target=Vector(tgt), figure=True, ground=False, look="None", samples=SAMPLES, **GAME)
            log("rendered " + name)
        except Exception as e:  # noqa: BLE001
            log(f"FAILED {name}: {e!r}")
    log("REVIEW DONE")


def main():
    only = ARGS.get("only", "export").split(",")
    if "export" in only:
        export_all()
    if "review" in only:
        review()


if __name__ == "__main__":
    main()
