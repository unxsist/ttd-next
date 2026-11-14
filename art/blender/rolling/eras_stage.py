"""Review stage of the era trains: each train from its EXPORTED files (weathered by the shared preview at its sidecar's age)
on its era's track, at a platform of its era, on the photographic ground, with trees behind, in the game's sun and in low
evening sun. Era track, platforms and catenary are stand-ins built here until the track and station artists' exist.

    tools/buildpc/bl.sh <label> art/blender/rolling/eras_stage.py -- --scene=1937 [--shots=far,near,hero,front] [--samples=48] [--res=1920x1080]

Scenes: 1937 (Hobby and three coach_1935_a, timber track, brick platform with canopies), 1966 (Raven or Heron and coach_1970_a
under catenary portals, concrete sleepers, concrete platform with butterfly canopy), 1970 (emu_1970_a), 1995 (Peregrine on
slab track under tubular masts).
"""
import math
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
for p in (os.path.join(HERE, ".."), HERE):
    if p not in sys.path:
        sys.path.insert(0, p)

import bpy  # noqa: E402
import numpy as np  # noqa: E402
from mathutils import Matrix, Vector  # noqa: E402

from lib import shapes  # noqa: E402
from ttd import wb  # noqa: E402
import kit  # noqa: E402
import rs  # noqa: E402
import standards as S  # noqa: E402
import eras_kit as E  # noqa: E402
import stage  # noqa: E402

GZ = stage.GROUND_Z
WIRE_Z = 5.10                  # contact wire above the rail top on the stand-in catenary
SOOT = {"loco_diesel_2005_a": 0.25, "loco_electric_2000_a": 0.10, "loco_auto_2040_a": 0.05, "hst_2040_a_power": 0.05, "hst_2040_a_trailer": 0.05, "emu_2040_a_cab": 0.05,
        "emu_2040_a_mid": 0.05, "emu_2005_a_cab": 0.10, "emu_2005_a_mid": 0.10, "loco_stream_1937_a": 0.35, "tender_stream_1937_a": 0.35, "coach_1935_a": 0.30, "loco_diesel_1960_a": 0.30, "loco_electric_1966_a": 0.12, "coach_1970_a": 0.22,
        "emu_1970_a_cab": 0.12, "emu_1970_a_mid": 0.12, "hst_1995_a_power": 0.10, "hst_1995_a_power_rear": 0.10, "hst_1995_a_trailer": 0.08}
_made = []


def _mat(name, col, rough=0.8, metal=0.0):
    return kit._mat(name, col, rough, metal)


def keep(objs):
    _made.extend(objs)
    return objs


# ---------------------------------------------------------------- stand-ins: modern track, catenary, platforms

def concrete_track(y0, y1, x=0.0, slab=False):
    """Flat-bottom welded rail on concrete sleepers in clean grey ballast (1965), or on a concrete slab (1995)."""
    o = []
    bal = _mat("_er_ballast", (0.115, 0.11, 0.10), 0.95)
    con = _mat("_er_concrete", (0.20, 0.195, 0.18), 0.85)
    rail = _mat("_er_rail", (0.30, 0.27, 0.25), 0.40, 1.0)
    head = _mat("_er_railhead", (0.62, 0.62, 0.64), 0.22, 1.0)
    pts = [(x, y0, 0.0), (x, y1, 0.0)]
    if slab:
        sec = [(-1.6, GZ - 0.02), (1.6, GZ - 0.02), (1.45, -0.24), (-1.45, -0.24)]
    else:
        sec = [(-2.15, GZ - 0.02), (2.15, GZ - 0.02), (1.55, -0.20), (-1.55, -0.20)]
    b = shapes.sweep(sec, pts, name="_er_bed", up=(0, 0, 1))
    b.data.materials.clear()
    b.data.materials.append(con if slab else bal)
    o.append(b)
    zs = -0.172
    for sx in (-1, 1):
        xr = x + sx * S.TREAD_X
        rsec = [(xr - 0.075, zs), (xr + 0.075, zs), (xr + 0.075, zs + 0.012), (xr + 0.009, zs + 0.03), (xr + 0.009, -0.045), (xr + 0.036, -0.036), (xr + 0.036, -0.012), (xr - 0.036, -0.012),
                (xr - 0.036, -0.036), (xr - 0.009, -0.045), (xr - 0.009, zs + 0.03), (xr - 0.075, zs + 0.012)]
        r = shapes.sweep(rsec, pts, name="_er_rail", up=(0, 0, 1))
        r.data.materials.clear()
        r.data.materials.append(rail)
        o.append(r)
        hsec = [(xr - 0.036, -0.0125), (xr + 0.036, -0.0125), (xr + 0.034, 0.0), (xr - 0.034, 0.0)]
        h = shapes.sweep(hsec, pts, name="_er_head", up=(0, 0, 1))
        h.data.materials.clear()
        h.data.materials.append(head)
        o.append(h)
    if not slab:
        verts, faces = [], []
        for y in np.arange(y0 + 0.3, y1, 0.60):
            base = len(verts)
            for zz in (zs - 0.20, zs):
                for a, bb in ((-1, -1), (1, -1), (1, 1), (-1, 1)):
                    w = 1.26 if zz == zs else 1.30
                    verts.append((x + a * w, y + bb * (0.12 if zz == zs else 0.15), zz))
            faces += [tuple(base + j for j in f) for f in ((4, 5, 6, 7), (0, 3, 2, 1), (0, 1, 5, 4), (1, 2, 6, 5), (2, 3, 7, 6), (3, 0, 4, 7))]
        s = shapes.from_arrays("_er_sleepers", verts, faces, smooth=False)
        s.data.materials.append(con)
        o.append(s)
    return keep(o)


def catenary(y0, y1, xs=(0.0,), portal=True, spacing=48.0):
    """Stand-in overhead line: steel portals (1965) or tubular cantilever masts (1995), a messenger and a contact wire with
    droppers over every track in xs."""
    o = []
    steel = _mat("_er_steel", (0.16, 0.17, 0.17), 0.6, 0.3)
    galv = _mat("_er_galv", (0.42, 0.43, 0.42), 0.5, 0.6)
    wire = _mat("_er_wire", (0.30, 0.20, 0.14), 0.35, 1.0)
    xl, xr = min(xs) - 3.2, max(xs) + 3.2
    for y in np.arange(y0 + 6.0, y1, spacing):
        if portal:
            for xx in (xl, xr):
                c = rs.box(xx - 0.16, xx + 0.16, y - 0.16, y + 0.16, GZ - 0.1, WIRE_Z + 1.6, "nosnow_black", 0.01, "_mast")
                c.data.materials[0] = steel
                o.append(c)
            for zz in (WIRE_Z + 1.25, WIRE_Z + 1.55):
                bm = rs.box(xl, xr, y - 0.10, y + 0.10, zz - 0.06, zz + 0.06, "nosnow_black", 0.005, "_boom")
                bm.data.materials[0] = steel
                o.append(bm)
            for k, xx in enumerate(np.linspace(xl, xr, 10)[:-1]):
                xx2 = xl + (xr - xl) * (k + 1) / 9
                d = rs.tube([(xx, y, WIRE_Z + 1.25), (xx2, y, WIRE_Z + 1.55)], 0.025, "nosnow_black", 6, name="_lattice")
                d.data.materials[0] = steel
                o.append(d)
            for xx in xs:
                hd = rs.tube([(xx, y, WIRE_Z + 1.2), (xx, y, WIRE_Z + 0.05)], 0.02, "nosnow_black", 6, name="_drop")
                hd.data.materials[0] = galv
                o.append(hd)
        else:
            for xx in xs:
                xm = xx - 3.0
                m = rs.revolve([(0, GZ - 0.1), (0.16, GZ - 0.1), (0.13, WIRE_Z + 1.6), (0, WIRE_Z + 1.6)], "Z", (xm, y, 0), 20, "nosnow_black", "_tmast")
                m.data.materials[0] = galv
                o.append(m)
                for zz, x2 in ((WIRE_Z + 1.4, xx + 0.4), (WIRE_Z + 0.25, xx + 0.15)):
                    t = rs.tube([(xm, y, zz), (x2, y, zz + (0.0 if zz > WIRE_Z + 1 else 0.05))], 0.035, "nosnow_black", 10, name="_arm")
                    t.data.materials[0] = galv
                    o.append(t)
                t = rs.tube([(xm, y, WIRE_Z + 1.4), (xx + 0.15, y, WIRE_Z + 0.3)], 0.025, "nosnow_black", 8, name="_brace")
                t.data.materials[0] = galv
                o.append(t)
    for xx in xs:
        for zz, r in ((WIRE_Z, 0.007), (WIRE_Z + 1.15, 0.006)):
            pts = []
            for y in np.arange(y0, y1 + 0.01, 2.0):
                ph = ((y - y0 - 6.0) % spacing) / spacing
                sag = 0.0 if zz == WIRE_Z else -0.35 * math.sin(math.pi * ph)
                stagger = 0.2 * math.sin(2 * math.pi * (y - y0) / (2 * spacing))
                pts.append((xx + stagger, y, zz + sag))
            w = rs.tube(pts, r, "nosnow_black", 6, name="_wire")
            w.data.materials[0] = wire
            o.append(w)
        for y in np.arange(y0 + 2.0, y1, 6.0):
            ph = ((y - y0 - 6.0) % spacing) / spacing
            d = rs.tube([(xx, y, WIRE_Z), (xx, y, WIRE_Z + 1.15 - 0.35 * math.sin(math.pi * ph))], 0.003, "nosnow_black", 4, name="_dropper")
            d.data.materials[0] = wire
            o.append(d)
    return keep(o)


def concrete_platform(y0, y1, side=1, edge=1.55, top=0.95, canopy=True, era=1970):
    """A concrete platform on one side: slab edge with a yellow line (1970: white), a butterfly canopy on V-columns (1970) or a
    flat glazed canopy (1995)."""
    o = []
    con = _mat("_er_pconcrete", (0.20, 0.195, 0.18), 0.9)
    edge_m = _mat("_er_pedge", (0.30, 0.29, 0.27), 0.8)
    line = _mat("_er_pline", (0.55, 0.45, 0.08) if era >= 1990 else (0.55, 0.55, 0.52), 0.7)
    w = 6.0
    x0 = side * edge
    x1 = side * (edge + w)
    lo, hi = sorted((x0, x1))
    p = rs.box(lo, hi, y0, y1, GZ - 0.1, top, "nosnow_black", 0.02, "_platform")
    p.data.materials[0] = con
    o.append(p)
    a, b = sorted((x0, x0 + side * 0.5))
    e = rs.box(a - 0.02 * side, b, y0, y1, top - 0.08, top + 0.01, "nosnow_black", 0.01, "_pedge")
    e.data.materials[0] = edge_m
    o.append(e)
    a, b = sorted((x0 + side * 0.62, x0 + side * 0.72))
    l_ = rs.box(a, b, y0, y1, top + 0.005, top + 0.013, "nosnow_black", 0.0, "_pline")
    l_.data.materials[0] = line
    o.append(l_)
    if canopy:
        xc = side * (edge + 3.4)
        roof = _mat("_er_croof", (0.14, 0.14, 0.135), 0.85)
        for y in np.arange(y0 + 4.0, y1 - 2.0, 8.0):
            for d in (-0.9, 0.9):
                c = rs.tube([(xc, y, top), (xc + d, y, top + 3.4)], 0.13, "nosnow_black", 10, name="_vcol")
                c.data.materials[0] = con
                o.append(c)
        if era < 1990:
            for sg in (-1, 1):
                xa, xb = sorted((xc, xc + sg * 2.9))
                pl = rs.box(xa, xb, y0 + 1.0, y1 - 1.0, top + 3.30, top + 3.45, "nosnow_black", 0.01, "_canopy")
                rs.rot(pl, "Y", -sg * 8.0, (xc, 0, top + 3.38))
                pl.data.materials[0] = roof
                o.append(pl)
        else:
            pl = rs.box(xc - 2.9, xc + 2.9, y0 + 1.0, y1 - 1.0, top + 3.40, top + 3.55, "nosnow_black", 0.01, "_canopy")
            pl.data.materials[0] = roof
            o.append(pl)
        lamp = _mat("_er_lamp", (0.6, 0.6, 0.58), 0.4)
        for y in np.arange(y0 + 8.0, y1 - 2.0, 16.0):
            lp = rs.revolve([(0, top), (0.06, top), (0.05, top + 4.2), (0, top + 4.2)], "Z", (side * (edge + 1.6), y, 0), 10, "nosnow_black", "_lamppost")
            lp.data.materials[0] = lamp
            o.append(lp)
    return keep(o)


def old_platform(y0, y1, canopy=True):
    """The track area's and structures' exported 1905 platform (and canopy), for 1937."""
    o = []
    n = int(round((y1 - y0) / 8.0))
    for i in range(n):
        yc = y0 + 4.0 + 8.0 * i
        o += stage._wx("platform_side_8m", (0.0, yc, GZ), 0.0, age=0.6, seed=21 + i)
        if canopy and 1 <= i < n - 1:
            o += stage._wx("platform_canopy_8m", (2.8, yc, GZ), 0.0, age=0.6, seed=41 + i)
    return keep(o)


# ---------------------------------------------------------------- trains

def train(ids, y_front, angle=-35.0, wire=None, seed=3):
    """Vehicles coupled from y_front (nose to -Y), each from its export. Pantographs are raised to `wire` (None: folded).
    A vehicle id ending in '@r' is placed turned round (yaw 180)."""
    out = []
    y = y_front
    for k, vid in enumerate(ids):
        turned = vid.endswith("@r")
        vid = vid.split("@")[0]
        side = stage.sidecar(vid)
        Lv = side["length"]
        v = stage.vehicle(vid, y=y + Lv / 2, yaw=180.0 if turned else 0.0, angle=angle + 37.0 * k, seed=seed + k, soot=SOOT.get(vid, 0.3))
        # pantographs: kit.pose leaves them out
        M = Matrix.Translation((0.0, y + Lv / 2, 0.0)) @ Matrix.Rotation(math.radians(180.0 if turned else 0.0), 4, "Z")
        pans = [e for e in side.get("parts", []) if e.get("kind") == "pantograph"]
        trail = max(pans, key=lambda e: e["at"][1] * (-1 if turned else 1)) if pans else None   # only the trailing one is raised
        for e in pans:
            if e.get("kind") == "pantograph":
                ms = {e["mesh"]: stage.load(e["mesh"])[0]}
                for q in e["parts"]:
                    ms[q["mesh"]] = stage.load(q["mesh"])[0]
                posed = E.pose_pantograph(ms, e, wire if e is trail else None, flip=e.get("flip", False), base=M)
                from weather import preview
                for i, o in enumerate(posed):
                    o.matrix_world = Matrix.Identity(4)
                    try:
                        preview.apply(o, age=v["age"], damp=0.3, soot=0.2, seed=seed + 50 + i, category="rolling", mask=None, anchors=None, ground=0.0)
                    except Exception as ex:  # noqa: BLE001
                        print("panto weathering:", ex)
                v["objects"] += posed
                stage._made.extend(posed)
        out.append(v)
        y += Lv
    return out


VIEWS = {
    "far": dict(shot="far", az=228.0),
    "near": dict(shot="near", az=228.0),
    "hero": dict(shot=(19.0, 70.0, 4.0, 13.0), az=208.0, sun_az=262.0, sun_el=17.0),
    "front": dict(shot=(17.0, 70.0, 4.0, 15.0), az=192.0, sun_az=262.0, sun_el=19.0),
    "side": dict(shot=(34.0, 85.0, 5.6, 9.0), az=262.0, sun_az=250.0, sun_el=20.0),
    "evening": dict(shot=(70.0, 120.0, 4.0, 30.0), az=215.0, sun_az=262.0, sun_el=12.0),
}


def shoot(name, view, focus, target, args, folder):
    kw = dict(stage.SUN)
    kw.update(VIEWS[view])
    samples = int(args.get("samples", 48))
    res = tuple(int(v) for v in args.get("res", "1920x1080").split("x"))
    path = wb.out(folder, f"{name}_{view}.jpg")
    wb.gamecam(focus, path, target=target, ground=False, figure=False, samples=samples, res=res, look=stage.LOOK, ground_z=GZ, **kw)
    print("SHOT", path)
    return path


def scene(era, args):
    stage.init()
    shots = args.get("shots", "far,near,hero,front").split(",")
    if era == "1937":
        ids = ["loco_stream_1937_a", "tender_stream_1937_a", "coach_1935_a", "coach_1935_a", "coach_1935_a"]
        vs = train(ids, -30.0)
        y_end = -30.0 + sum(v["side"]["length"] for v in vs)
        y0, y1 = -48.0, 8.0 * math.ceil((y_end + 12.0) / 8.0)
        objs = []
        for i in range(int((y1 - y0) / 8.0)):
            objs += stage._wx("track_panel_8m", (0.0, y0 + 8.0 * i, GZ), 0.0, age=0.5, seed=5)
        keep(objs)
        old_platform(-16.0, 48.0)
        name = "hobby_1937"
        targets = {"far": (0.0, -14.0, 1.5), "near": (-0.3, -22.0, 2.0), "hero": (-0.6, -25.5, 1.9), "front": (-0.5, -26.5, 1.6), "side": (-1.0, -18.0, 2.0),
                   "evening": (0.0, -12.0, 1.8)}
    elif era in ("1966", "1960"):
        loco = "loco_electric_1966_a" if era == "1966" else "loco_diesel_1960_a"
        ids = [loco] + ["coach_1970_a"] * 3
        wire = WIRE_Z if era == "1966" else None
        vs = train(ids, -30.0, wire=wire)
        y_end = -30.0 + sum(v["side"]["length"] for v in vs)
        y0, y1 = -48.0, 8.0 * math.ceil((y_end + 12.0) / 8.0)
        concrete_track(y0, y1)
        concrete_track(y0, y1, x=-4.4)
        concrete_platform(-20.0, 52.0, 1, era=1970)
        if era == "1966":
            catenary(y0, y1, xs=(0.0, -4.4), portal=True)
        name = loco
        targets = {"far": (0.0, -14.0, 1.5), "near": (-0.3, -22.0, 2.0), "hero": (-0.6, -24.5, 2.0), "front": (-0.4, -27.5, 1.8), "side": (-1.0, -20.0, 2.0),
                   "evening": (0.0, -12.0, 1.8)}
    elif era == "1970":
        ids = ["emu_1970_a_cab", "emu_1970_a_mid", "emu_1970_a_mid", "emu_1970_a_cab_rear"]
        vs = train(ids, -30.0, wire=WIRE_Z)
        y_end = -30.0 + sum(v["side"]["length"] for v in vs)
        y0, y1 = -48.0, 8.0 * math.ceil((y_end + 12.0) / 8.0)
        concrete_track(y0, y1)
        concrete_track(y0, y1, x=-4.4)
        concrete_platform(-24.0, 56.0, 1, era=1970)
        catenary(y0, y1, xs=(0.0, -4.4), portal=True)
        name = "emu_1970_a"
        targets = {"far": (0.0, -10.0, 1.5), "near": (-0.3, -22.0, 2.0), "hero": (-0.6, -24.5, 2.0), "front": (-0.4, -27.5, 1.9), "side": (-1.0, -18.0, 2.0),
                   "evening": (0.0, -10.0, 1.8)}
    elif era in ("2000", "2005", "2005d", "2040", "2040r", "2040f", "1970f"):
        sets = {"2000": (["loco_electric_2000_a"] + ["coach_1970_a"] * 3, True, False, 1995),
                "1970f": (["loco_diesel_1960_a", "wagon_hopper_1970_a", "wagon_hopper_1970_a", "wagon_grain_1970_a", "wagon_container_1970_a"], False, False, 1970),
                "2005": (["emu_2005_a_cab", "emu_2005_a_mid", "emu_2005_a_mid", "emu_2005_a_cab_rear"], True, False, 1995),
                "2005d": (["loco_diesel_2005_a"] + ["coach_1970_a"] * 2, False, False, 1995),
                "2040": (["hst_2040_a_power"] + ["hst_2040_a_trailer"] * 3 + ["hst_2040_a_power_rear"], True, True, 1995),
                "2040r": (["emu_2040_a_cab", "emu_2040_a_mid", "emu_2040_a_mid", "emu_2040_a_cab_rear"], True, False, 1995),
                "2040f": (["loco_auto_2040_a"], True, False, 1995)}
        ids, wired, slab, pera = sets[era]
        vs = train(ids, -30.0, wire=WIRE_Z if wired else None)
        y_end = -30.0 + sum(v["side"]["length"] for v in vs)
        y0, y1 = -48.0, 8.0 * math.ceil((y_end + 12.0) / 8.0)
        concrete_track(y0, y1, slab=slab)
        concrete_track(y0, y1, x=-4.6, slab=slab)
        if wired:
            catenary(y0, y1, xs=(0.0, -4.6), portal=False, spacing=56.0)
        concrete_platform(-20.0, 56.0, 1, era=pera)
        name = ids[0].rsplit("_", 1)[0] if ids[0].endswith(("_cab", "_power")) else ids[0]
        targets = {"far": (0.0, -12.0, 1.5), "near": (-0.3, -22.0, 2.0), "hero": (-0.6, -24.5, 1.9), "front": (-0.4, -28.0, 1.7), "side": (-1.0, -18.0, 2.0),
                   "evening": (0.0, -10.0, 1.8)}
        if era == "1970f":
            name = "freight_1970"
            targets = {"far": (0.0, 22.0, 1.5), "near": (-0.3, 36.0, 2.0), "hero": (-0.6, 33.0, 2.0), "front": (-0.4, -28.0, 1.7)}
    else:
        ids = ["hst_1995_a_power"] + ["hst_1995_a_trailer"] * 4 + ["hst_1995_a_power_rear"]
        vs = train(ids, -30.0, wire=WIRE_Z)
        y_end = -30.0 + sum(v["side"]["length"] for v in vs)
        y0, y1 = -56.0, 8.0 * math.ceil((y_end + 12.0) / 8.0)
        concrete_track(y0, y1, slab=True)
        concrete_track(y0, y1, x=-4.6, slab=True)
        catenary(y0, y1, xs=(0.0, -4.6), portal=False, spacing=56.0)
        concrete_platform(-16.0, 72.0, 1, era=1995)
        name = "hst_1995_a"
        targets = {"far": (0.0, -6.0, 1.5), "near": (-0.3, -22.0, 2.0), "hero": (-0.6, -26.0, 1.8), "front": (-0.4, -28.5, 1.6), "side": (-1.0, -18.0, 2.0),
                   "evening": (0.0, 0.0, 1.8)}
    keep([stage.ground((0.0, (y0 + y1) / 2))])
    keep(stage.backdrop(y0, y1, seed=7, near=None))
    focus = [o for v in vs for o in v["objects"]]
    out = []
    for s_ in shots:
        if s_ in VIEWS:
            out.append(shoot(name, s_, focus, targets.get(s_), args, "review_" + era))
    return out


def main():
    args = kit.args()
    rs.init()
    stage.reset()
    for era in args.get("scene", "1937").split(","):
        scene(era, args)
        stage.clear()
        for o in _made:
            try:
                bpy.data.objects.remove(o, do_unlink=True)
            except ReferenceError:
                pass
        _made.clear()


if __name__ == "__main__":
    main()
