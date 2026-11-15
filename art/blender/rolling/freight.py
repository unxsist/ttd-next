"""The night 3 freight wagons for the new cargo chains (docs/core/api.md 15.7, content/vehicles.wbveh), our own designs on
the two existing kits: the early four-wheel wagons on wagons.py's underframe and wheelset (6.0 m over couplers, axles at
+-1.45, wagon_wheelset_a), the 1970 bogie wagons on eras_wagons.py's ends, brake gear and bogie (wagon_1970_bogie with
wagon_1970_wheelset, pivots at +-4.9 on 15 m and +-6.25 on 20 m).

    wagon_timber_a        bolster wagon: low sides, two bolsters with stanchions; load: chained conifer logs
    wagon_plank_a         stake wagon: low sides, iron stakes in pockets; load: four strapped packs of sawn planks
    wagon_ore_a           small steel ore hopper with a bottom pocket; load: a low heap of red-brown iron ore
    wagon_steel_a         plate wagon: low sides; load: three stacks of steel plate on dunnage, chained
    wagon_tank_a          four-wheel tank wagon: black barrel on saddles, dome, ladder, end stays (no load part)
    wagon_timber_1970_a   20 m bogie log wagon: steel deck, end bulkheads, tall stanchions; load: three chained log bundles
    wagon_ore_1970_a      15 m bogie ore hopper, low body (ore is heavy); load: an ore heap
    wagon_steel_1970_a    20 m coil and plate carrier: timber-lined coil cradles; load: four coils and two plate stacks
    wagon_tank_1970_a     15 m bogie tank wagon: grey barrel, top platform, end ladder, discharge pipe (no load part)

The load of a wagon is its own mesh `<id>_load`, a part of kind `cargo` at the body's origin (asset-contract: shown when
the wagon carries cargo, hidden when empty). Its slots are m_load_* (left unweathered by the recipe: a load is fresh).
Textures: the load and tank slots name surfaces built from the 2D GPT image scans (surf.py, surfaces_build.py).

    tools/buildpc/bl.sh rolling art/blender/rolling/freight.py [-- --only=wagon_timber_a,wagon_tank_a] [--noexport]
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
from mathutils import Matrix  # noqa: E402

import rs  # noqa: E402
import standards as S  # noqa: E402
import kit  # noqa: E402
import fit  # noqa: E402
import story  # noqa: E402
import wagons as W  # noqa: E402
import eras_wagons as EW  # noqa: E402
import eras_kit as E  # noqa: E402
import livery as LV  # noqa: E402

NB, ST = "nosnow_black", "nosnow_steel"
GR, WD, IR = W.GR, W.WD, W.IR
STEEL, BAUX, TGREY, TBLACK = "m_paint_wagon_steel", "m_paint_bauxite", "m_paint_tank_grey", "m_paint_black_tank"
BARK, LOGEND, PLANK, PLANK_END, STICK = "m_load_bark", "m_load_logend", "m_load_plank", "m_load_plank_end", "m_load_sticker"
ORE, ORE_B, PLATE, COIL, STRAP = "m_load_ore", "m_load_ore_bright", "m_load_plate", "m_load_coil", "m_load_strap"

EARLY = ("wagon_timber_a", "wagon_plank_a", "wagon_ore_a", "wagon_steel_a", "wagon_tank_a")
LATE = ("wagon_timber_1970_a", "wagon_ore_1970_a", "wagon_steel_1970_a", "wagon_tank_1970_a")
LEN = {"wagon_timber_1970_a": 20.0, "wagon_ore_1970_a": 15.0, "wagon_steel_1970_a": 20.0, "wagon_tank_1970_a": 15.0}
BOGIE = {"wagon_timber_1970_a": 6.25, "wagon_ore_1970_a": 4.9, "wagon_steel_1970_a": 6.25, "wagon_tank_1970_a": 4.9}
AGE = {"wagon_timber_a": 0.8, "wagon_plank_a": 0.75, "wagon_ore_a": 0.85, "wagon_steel_a": 0.8, "wagon_tank_a": 0.75,
       "wagon_timber_1970_a": 0.7, "wagon_ore_1970_a": 0.8, "wagon_steel_1970_a": 0.65, "wagon_tank_1970_a": 0.65}
YEARS = {"wagon_timber_1970_a": (1965, 2050), "wagon_ore_1970_a": (1965, 2050), "wagon_steel_1970_a": (1965, 2050), "wagon_tank_1970_a": (1965, 2050)}
DECK = S.FLOOR_Z                    # top of the early wagons' floor


# ---------------------------------------------------------------- small helpers

def second_slot(ob, slot, test):
    """Faces whose normal passes test(n) take `slot` (log and plank ends, coil ends)."""
    m = rs.material(slot) or bpy.data.materials[slot]
    me = ob.data
    names = [x.name for x in me.materials]
    if slot not in names:
        me.materials.append(m)
        names.append(slot)
    i = names.index(slot)
    for p in me.polygons:
        if test(p.normal):
            p.material_index = i
    return ob


def recolour(ob, mapping):
    """Swap a mesh's slots (a coal load re-cut as an ore load)."""
    for i, m in enumerate(ob.data.materials):
        if m and m.name in mapping:
            ob.data.materials[i] = rs.material(mapping[m.name]) or bpy.data.materials[mapping[m.name]]
    return ob


def log(x, yc, length, z, r, rng, name="log"):
    """One log lying along Y: bark on the side, a cut end at each end inside a rim of bark; a little taper and crook."""
    taper = rng.uniform(0.80, 0.94)
    r0, r1 = (r, r * taper) if rng.rand() < 0.5 else (r * taper, r)
    y0, y1 = yc - length / 2, yc + length / 2
    w = lambda: 1.0 + rng.uniform(-0.035, 0.035)     # noqa: E731
    prof = [(0.0, y0), (r0 * 0.9, y0), (r0, y0 + 0.035), (r0 * w(), y0 + length * 0.3), ((r0 + r1) / 2 * w(), yc), (r1 * w(), y1 - length * 0.3),
            (r1, y1 - 0.035), (r1 * 0.9, y1), (0.0, y1)]
    ob = rs.revolve(prof, "Y", (x, 0.0, z), seg=12, slot=BARK, name=name, part="load", angle=35.0)
    second_slot(ob, LOGEND, lambda n: abs(n.y) > 0.9)
    M = (Matrix.Translation((x, yc, z)) @ Matrix.Rotation(rng.uniform(-0.012, 0.012), 4, "X") @ Matrix.Rotation(rng.uniform(-0.02, 0.02), 4, "Z")
         @ Matrix.Rotation(rng.uniform(0, 6.28), 4, "Y") @ Matrix.Translation((-x, -yc, -z)))
    ob.data.transform(M)
    return ob


def pile(xmin, xmax, z0, n, rmin, rmax, zmax, rng):
    """Logs dropped one by one into a cradle between xmin and xmax: each rests where it first touches (x, z, r)."""
    placed = []
    for _ in range(n * 5):
        if len(placed) >= n:
            break
        r = rng.uniform(rmin, rmax)
        best = None
        for x in np.linspace(xmin + r, xmax - r, 28) + rng.uniform(-0.012, 0.012):
            z = z0 + r
            for (px, pz, pr) in placed:
                dx = abs(x - px)
                if dx < r + pr:
                    z = max(z, pz + math.sqrt((r + pr) ** 2 - dx * dx))
            if best is None or z < best[1] - 1e-6:
                best = (x, z)
        if best[1] + r <= zmax:
            placed.append((best[0], best[1], r))
    return placed


def envelope(placed, x, z0):
    z = z0
    for (px, pz, pr) in placed:
        dx = abs(x - px)
        if dx < pr:
            z = max(z, pz + math.sqrt(pr * pr - dx * dx))
    return z


def chain_over(placed, y, xw, z_low, z0, name="chain"):
    """A chain thrown over a load: up one side, over the top of the logs (or the stack), down the other."""
    xs = np.linspace(-xw, xw, 15)
    top = [envelope(placed, x, z0) + 0.02 for x in xs] if placed else [z0 + 0.02] * len(xs)
    pts = [(-xw, y, z_low)] + [(float(x), y, float(z)) for x, z in zip(xs, top)] + [(xw, y, z_low)]
    return rs.tube(pts, 0.011, STRAP, 5, name=name, part="load")


def log_bundle(yc, length, xmin, xmax, z0, n, rmin, rmax, zmax, seed, chains=(), xw=None):
    rng = np.random.RandomState(seed)
    placed = pile(xmin, xmax, z0, n, rmin, rmax, zmax, rng)
    o = [log(x, yc + rng.uniform(-0.12, 0.12), length + rng.uniform(-0.25, 0.1), z, r, rng) for (x, z, r) in placed]
    for cy in chains:
        o.append(chain_over(placed, yc + cy, xw or (xmax + 0.02), z0 + 0.05, z0))
    top = max(z + r for (x, z, r) in placed) if placed else z0
    return o, top


def block(x0, x1, y0, y1, z0, z1, slot, name="block"):
    """A plain six-sided block (load pieces: boards, stickers, plates, dunnage), no chamfer, no grid."""
    return rs.plate(rs.rect(min(x0, x1), min(y0, y1), max(x0, x1), max(y0, y1)), abs(z1 - z0), slot, "+Z", max(z0, z1), chamfer=0.0, name=name, part="load", grid=0.0)


def board(x0, x1, y0, y1, z0, z1, slot=PLANK, end=PLANK_END, name="board"):
    ob = block(x0, x1, y0, y1, z0, z1, slot, name)
    return second_slot(ob, end, lambda n: abs(n.y) > 0.9)


def plank_pack(xc, width, y0, y1, z0, layers, seed, straps=(-1.6, 0.0, 1.6)):
    """A pack of sawn planks on three bearers: layers of boards of mixed widths, stickers between the layers, steel bands."""
    rng = np.random.RandomState(seed)
    o = []
    for yb in (y0 + 0.4, (y0 + y1) / 2, y1 - 0.4):
        o.append(block(xc - width / 2, xc + width / 2, yb - 0.05, yb + 0.05, z0, z0 + 0.08, STICK, "bearer"))
    z = z0 + 0.08
    for k in range(layers):
        x = xc - width / 2
        t = rng.uniform(0.045, 0.052)
        while x < xc + width / 2 - 0.08:
            w = min(rng.uniform(0.14, 0.23), xc + width / 2 - x)
            dy0, dy1 = rng.uniform(-0.04, 0.03), rng.uniform(-0.03, 0.04)
            o.append(board(x + 0.002, x + w - 0.002, y0 + dy0, y1 + dy1, z, z + t))
            x += w
        z += t
        if k < layers - 1 and k % 2 == 1:      # stickers every second layer
            for ys in np.linspace(y0 + 0.3, y1 - 0.3, 5):
                o.append(block(xc - width / 2 + 0.01, xc + width / 2 - 0.01, ys - 0.012, ys + 0.012, z, z + 0.024, STICK, "sticker"))
            z += 0.024
    for ys in straps:                           # steel bands round the pack
        yy = (y0 + y1) / 2 + ys
        pts = [(xc - width / 2 - 0.006, yy, z0 + 0.08), (xc - width / 2 - 0.006, yy, z + 0.006), (xc + width / 2 + 0.006, yy, z + 0.006), (xc + width / 2 + 0.006, yy, z0 + 0.08)]
        o.append(rs.bar(pts, 0.032, 0.002, STRAP, 0.0, "band", "load", up=(0, 1, 0)))
    return o, z


def plate_stack(xc, wx, yc, ly, z0, n, seed, dunnage=3):
    """A stack of steel plates on timber dunnage, each plate a little off square on the one below."""
    rng = np.random.RandomState(seed)
    o = []
    for k in range(dunnage):
        yy = yc - ly / 2 + 0.2 + (ly - 0.4) * k / max(1, dunnage - 1)
        o.append(block(xc - wx / 2 - 0.05, xc + wx / 2 + 0.05, yy - 0.05, yy + 0.05, z0, z0 + 0.09, STICK, "dunnage"))
    z = z0 + 0.09
    for k in range(n):
        t = rng.choice([0.020, 0.025, 0.030, 0.040])
        dx, dy = rng.uniform(-0.03, 0.03), rng.uniform(-0.04, 0.04)
        sx, sy = wx * rng.uniform(0.93, 1.0), ly * rng.uniform(0.9, 1.0)
        o.append(block(xc + dx - sx / 2, xc + dx + sx / 2, yc + dy - sy / 2, yc + dy + sy / 2, z, z + t, PLATE, "plate"))
        z += t + 0.0008
    return o, z


def coil(yc, z, ro=0.85, ri=0.30, width=1.25, seed=1):
    """A hot-rolled coil lying eye fore and aft, with two steel bands round it."""
    rng = np.random.RandomState(seed)
    y0, y1 = yc - width / 2, yc + width / 2
    ob = rs.revolve([(ri, y0), (ro - 0.02, y0), (ro, y0 + 0.02), (ro, y1 - 0.02), (ro - 0.02, y1), (ri, y1), (ri, y0)], "Y", (0.0, 0.0, z), seg=36, slot=COIL, name="coil",
                    part="load", angle=30.0)
    o = [ob]
    for yy in (yc - width * 0.25, yc + width * 0.25):
        o.append(rs.revolve([(ro + 0.004, yy - 0.016), (ro + 0.004, yy + 0.016), (ro - 0.003, yy + 0.016), (ro - 0.003, yy - 0.016), (ro + 0.004, yy - 0.016)], "Y", (0.0, 0.0, z), seg=36,
                            slot=STRAP, name="coil_band", part="load"))
    return o, ro


def ore_heap(x0, x1, y0, y1, z_base, height, seed, density=16.0):
    ob = fit.coal_load(x0, x1, y0, y1, z_base, height, seed=seed, name="ore", tilt=0.0, lump=(0.04, 0.12), density=density, edge_drop=0.12)
    return recolour(ob, {"m_coal": ORE, "m_coal_bright": ORE_B})


def ore_dust(objs, strength=1.0):
    """Red ore dust over a wagon that carries it: heavier low down and on top edges."""
    for o in objs:
        if o.data.materials and o.data.materials[0] and not o.data.materials[0].name.startswith(("m_load_", "glass", "emit")):
            story.mark(o, lambda P, N: np.clip(strength * (0.25 + 0.75 * story.sample("grunge_blotch", P[:, 1] / 2.2, P[:, 2] / 2.2)), 0, 1), (0.72, 0.48, 0.38))


def oil_stain(objs, z_top, seed=3):
    """Spilt oil and product down a tank barrel from the dome and round the outlet."""
    for o in objs:
        if o.data.materials and o.data.materials[0] and o.data.materials[0].name in (TBLACK, TGREY):
            story.mark(o, lambda P, N: np.clip((0.2 + 0.9 * story.sample("grunge_blotch", P[:, 1] / 1.4 + seed, P[:, 2] / 1.4)) * (0.35 + 0.65 * (P[:, 2] > z_top - 0.6)), 0, 1),
                       (0.42, 0.40, 0.37))


# ---------------------------------------------------------------- the early wagons (wagons.py kit)

def deck_boards(seed=5):
    return [W.boards("+Z", DECK, -W.X_BODY + 0.03, W.X_BODY - 0.03, W.YA + 0.03, W.YB - 0.03, 0.19, "b", WD, 0.03, name="deck", seed=seed)]


def low_sides(h=0.30, planks=2, seed=7, slot=GR):
    o = []
    z1 = W.Z0 + h
    o += rs.both(W.boards("+X", W.X_BODY, W.YA, W.YB, W.Z0, z1, h / planks, "a", slot, 0.06, name="side_planks", seed=seed))
    for sy, fr in ((-1, "-Y"), (1, "+Y")):
        o.append(W.boards(fr, sy * W.BODY / 2, -W.X_BODY + 0.05, W.X_BODY - 0.05, W.Z0, z1, h / planks, "a", slot, 0.06, name="end_planks", seed=seed + 3 + sy))
    iron = []
    for y0 in (W.YA, W.YB - 0.11):
        iron += W.strap("+X", W.X_BODY, y0, W.Z0, y0 + 0.11, z1, name="corner_plate", bolts=3)
    iron += W.strap("+X", W.X_BODY, W.YA, z1 - 0.012, W.YB, z1 + 0.012, proud=0.014, name="side_capping", bolts=0)
    for q in iron:
        o += rs.both(q)
    return o, z1


def body_timber():
    o = deck_boards(11)
    s, z1 = low_sides(0.24, 2, 13)
    o += s
    zb = DECK + 0.03 + 0.24
    for yb in (-1.25, 1.25):                           # bolsters: an oak beam with an iron top plate and a stanchion each side
        o.append(rs.box(-1.14, 1.14, yb - 0.13, yb + 0.13, DECK + 0.03, zb - 0.012, WD, 0.008, "bolster", "bolsters"))
        o.append(rs.box(-1.14, 1.14, yb - 0.14, yb + 0.14, zb - 0.012, zb, IR, 0.003, "bolster_plate", "bolsters"))
        for q in [rs.box(1.06, 1.14, yb - 0.04, yb + 0.04, zb, zb + 1.05, IR, 0.008, "stanchion", "bolsters", frame="+X"),
                  rs.box(1.04, 1.16, yb - 0.07, yb + 0.07, DECK + 0.03, zb + 0.05, IR, 0.006, "stanchion_shoe", "bolsters", frame="+X")]:
            o += rs.both(q)
    load, top = log_bundle(0.0, 5.5, -1.04, 1.04, zb, 18, 0.11, 0.21, zb + 1.35, seed=21, chains=(-1.6, 1.6), xw=1.08)
    return o, load, {"load": (0.0, 0.0, top + 0.05)}


def body_plank():
    o = deck_boards(17)
    s, z1 = low_sides(0.30, 2, 19)
    o += s
    for yy in (-1.85, -0.62, 0.62, 1.85):             # iron stakes in pockets on the solebars
        for q in [rs.box(W.X_BODY + 0.01, W.X_BODY + 0.08, yy - 0.04, yy + 0.04, W.Z0 - 0.12, W.Z0 + 1.30, IR, 0.008, "stake", "stakes", frame="+X"),
                  rs.box(W.X_BODY + 0.005, W.X_BODY + 0.10, yy - 0.07, yy + 0.07, W.Z0 - 0.16, W.Z0 + 0.06, IR, 0.006, "stake_pocket", "stakes", frame="+X")]:
            o += rs.both(q)
    load, top = [], DECK + 0.03
    for k, xc in enumerate((-0.54, 0.54)):
        lo, z = plank_pack(xc, 1.02, -2.32, 2.32, DECK + 0.03, 10, seed=31 + k)
        load += lo
        lo, z2 = plank_pack(xc, 1.0, -2.28, 2.28, z, 9, seed=41 + k)
        load += lo
        top = max(top, z2)
    return o, load, {"load": (0.0, 0.0, top + 0.05)}


def body_ore():
    """Small steel hopper: vertical sides with outside stanchions, ends sloping to a bottom pocket with a door."""
    o = []
    zt, xs = 2.62, 1.15
    yt, yf = 2.42, 1.55            # where the end sheets meet the top and the floor
    zf = W.Z0 + 0.04
    o += rs.both(rs.plate([(-yt, zt, 0.0), (-yf, zf, 0.0), (yf, zf, 0.0), (yt, zt, 0.0)][::-1], 0.010, STEEL, "+X", xs, name="side_sheet", part="body", chamfer=0.003))
    for sg in (-1, 1):
        pts = [(-xs, sg * yt, zt), (xs, sg * yt, zt), (xs, sg * yf, zf), (-xs, sg * yf, zf)]
        o.append(EW.sheet(pts if sg > 0 else pts[::-1], STEEL, "end_sheet", "body"))
    # the pocket below the floor between the axles, its door and the door gear
    for sx in (-1, 1):
        pts = [(sx * 0.92, -0.85, zf - 0.02), (sx * 0.92, 0.85, zf - 0.02), (sx * 0.26, 0.55, 0.66), (sx * 0.26, -0.55, 0.66)]
        o.append(EW.sheet(pts if sx < 0 else pts[::-1], STEEL, "pocket", "pocket"))
    for sg in (-1, 1):
        pts = [(-0.92, sg * 0.85, zf - 0.02), (0.92, sg * 0.85, zf - 0.02), (0.26, sg * 0.55, 0.66), (-0.26, sg * 0.55, 0.66)]
        o.append(EW.sheet(pts if sg > 0 else pts[::-1], STEEL, "pocket_end", "pocket"))
    o.append(rs.box(-0.30, 0.30, -0.58, 0.58, 0.58, 0.67, NB, 0.008, "door", "pocket"))
    o.append(rs.tube([(-1.10, 0.0, 0.70), (1.10, 0.0, 0.70)], 0.025, NB, 8, name="door_shaft", part="pocket"))
    o += rs.both(rs.box(1.08, 1.13, -0.04, 0.04, 0.52, 0.86, NB, 0.004, "door_lever", "pocket", frame="+X"))
    # outside stanchions, top rail, end stays
    st = []
    for yy in (-1.45, -0.5, 0.5, 1.45):
        st.append(rs.box(xs, xs + 0.07, yy - 0.04, yy + 0.04, W.Z0 - 0.06, zt - 0.01, STEEL, 0.005, "stanchion", "stanchions", frame="+X"))
    st.append(rs.box(xs - 0.01, xs + 0.09, -yt - 0.04, yt + 0.04, zt - 0.08, zt + 0.015, STEEL, 0.006, "top_rail", "stanchions", frame="+Z"))
    for q in st:
        o += rs.both(q)
    for sg in (-1, 1):
        o.append(rs.box(-xs - 0.06, xs + 0.06, sg * yt - 0.05, sg * yt + 0.05, zt - 0.08, zt + 0.015, STEEL, 0.006, "end_rail", "stanchions"))
    zb = zt - 0.38
    yh = yf + (zb - zf) / (zt - zf) * (yt - yf) - 0.10        # where the sloping end is at the heap's foot
    load = [ore_heap(-xs + 0.05, xs - 0.05, -yh, yh, zb, 0.30, 51, density=18.0)]
    ore_dust(o, 0.9)
    return o, load, {"load": (0.0, 0.0, zt + 0.1)}


def body_steel():
    o = deck_boards(23)
    s, z1 = low_sides(0.36, 2, 25)
    o += s
    load, top = [], DECK + 0.03
    for k, yc in enumerate((-1.62, 0.0, 1.62)):
        lo, z = plate_stack(0.0, 1.85, yc, 1.42, DECK + 0.03, int(np.random.RandomState(61 + k).randint(9, 13)), 61 + k)
        load += lo
        top = max(top, z)
        load.append(chain_over([], yc, 0.98, DECK + 0.05, z))
    return o, load, {"load": (0.0, 0.0, top + 0.05)}


def tank_barrel(yl, R, zc, slot, seg=40, dish=0.18, name="barrel"):
    h = yl / 2
    prof = [(0.0, -h - dish), (0.45 * R, -h - dish * 0.82), (0.78 * R, -h - dish * 0.45), (0.95 * R, -h - dish * 0.12), (R, -h), (R, h), (0.95 * R, h + dish * 0.12), (0.78 * R, h + dish * 0.45),
            (0.45 * R, h + dish * 0.82), (0.0, h + dish)]
    return rs.revolve(prof, "Y", (0.0, 0.0, zc), seg=seg, slot=slot, name=name, part="tank", angle=25.0)


def band(y, R, zc, w=0.07, slot=NB, name="band"):
    return rs.revolve([(R + 0.012, y - w / 2), (R + 0.012, y + w / 2), (R - 0.004, y + w / 2), (R - 0.004, y - w / 2), (R + 0.012, y - w / 2)], "Y", (0.0, 0.0, zc), seg=40, slot=slot,
                      name=name, part="tank")


def ladder(x, y0, y1, z0, z1, slot=NB, step=0.30, name="ladder"):
    o = [rs.tube([(x, y0, z0), (x, y0, z1)], 0.016, slot, 6, name=name + "_rail", part="ladder"), rs.tube([(x, y1, z0), (x, y1, z1)], 0.016, slot, 6, name=name + "_rail", part="ladder")]
    for z in np.arange(z0 + 0.25, z1, step):
        o.append(rs.tube([(x, y0, z), (x, y1, z)], 0.012, slot, 6, name=name + "_rung", part="ladder"))
    return o


# the early tank wagon's owners (2d's masks, art/2d/pass5/trains/): barrel paint, mask, (key, slot) layers. The first is the
# id the simulation knows; the others are body variants of it, picked per wagon by the engine.
TANK_OWNERS = {
    "wagon_tank_a": (TBLACK, "tank_petrolea", (("red", "m_paint_po_shade_red"), ("white", "m_paint_po_letter"))),
    "wagon_tank_a_v2": (TBLACK, "tank_gaslight", (("red", "m_paint_po_shade_red"), ("white", "m_paint_po_letter"))),
    "wagon_tank_a_v3": ("m_paint_tank_white", "tank_dairies", (("red", "m_paint_po_shade_red"), ("white", "m_paint_crest_blue"))),
}
TANK_VARIANTS = list(TANK_OWNERS)


def body_tank(owner="wagon_tank_a"):
    o = []
    R, yl = 0.98, 4.30
    zc = DECK + 0.10 + R
    paint, job, layers = TANK_OWNERS[owner]
    o.append(tank_barrel(yl, R, zc, paint))
    # the name along the barrel's upper flank, between the bands (seen from the game camera above)
    m = LV.mask(job, cols=300)
    o += LV.side_decal(m, [k for k, _ in layers], R, -1.30, 1.30, zc - 0.02, zc + 0.50, dict(layers), off=0.004, name="tank_lettering",
                       x_of=lambda y, z: math.sqrt(max(R * R - (z - zc) ** 2, 0.0)), max_h=0.03)
    for yy in (-1.45, 1.45):
        o.append(band(yy, R, zc))
        o.append(rs.box(-0.90, 0.90, yy - 0.13, yy + 0.13, DECK - 0.02, DECK + 0.30, WD, 0.01, "saddle", "tank"))
    o.append(rs.box(-1.0, 1.0, W.YA + 0.05, W.YB - 0.05, DECK - 0.04, DECK, NB, 0.006, "underframe_top", "tank"))
    # dome with its cover, valve wheel and a filler
    zt = zc + R
    o.append(rs.revolve([(0, zt - 0.10), (0.34, zt - 0.10), (0.34, zt + 0.32), (0.36, zt + 0.33), (0.36, zt + 0.37), (0.26, zt + 0.42), (0, zt + 0.44)], "Z", (0, 0, 0), 24, paint, "dome", "tank"))
    o.append(rs.revolve(rs.disc_profile(0.035, zt + 0.43, zt + 0.58), "Z", (0.0, 0.0, 0.0), 10, NB, "valve_spindle", "tank"))
    o.append(rs.revolve([(0.12, -0.01), (0.15, -0.01), (0.15, 0.01), (0.12, 0.01), (0.12, -0.01)], "Z", (0.0, 0.0, zt + 0.58), 16, NB, "valve_wheel", "tank"))
    # bottom outlet with its valve and cap, at the middle under the barrel
    o.append(rs.revolve(rs.disc_profile(0.08, zc - R - 0.42, zc - R + 0.04), "Z", (0.0, 0.0, 0.0), 12, NB, "outlet", "tank"))
    o.append(rs.revolve(rs.disc_profile(0.12, zc - R - 0.46, zc - R - 0.40), "Z", (0.0, 0.0, 0.0), 12, NB, "outlet_cap", "tank"))
    # end stays from the barrel's ends to the headstock corners
    for sg in (-1, 1):
        for sx in (-1, 1):
            o.append(rs.tube([(sx * 0.55, sg * (yl / 2 + 0.05), zc - 0.2), (sx * 0.98, sg * (W.BODY / 2 - 0.05), DECK - 0.05)], 0.022, NB, 6, name="end_stay", part="stays"))
    o += ladder(1.12, -0.22, 0.22, DECK - 0.1, zt + 0.1, name="ladder")
    o.append(rs.tube([(1.12, -0.22, zt + 0.1), (0.60, -0.22, zt + 0.25)], 0.016, NB, 6, name="ladder_top", part="ladder"))
    o.append(rs.tube([(1.12, 0.22, zt + 0.1), (0.60, 0.22, zt + 0.25)], 0.016, NB, 6, name="ladder_top", part="ladder"))
    if paint == TBLACK:
        oil_stain(o, zt)
    return o, [], {"dome": (0.0, 0.0, zt + 0.44), "outlet": (0.0, 0.0, zc - R - 0.46)}


EARLY_BODIES = {"wagon_timber_a": body_timber, "wagon_plank_a": body_plank, "wagon_ore_a": body_ore, "wagon_steel_a": body_steel}
for _v in TANK_VARIANTS:
    EARLY_BODIES[_v] = (lambda v: lambda: body_tank(v))(_v)
    AGE.setdefault(_v, AGE["wagon_tank_a"] + {"wagon_tank_a_v2": 0.1, "wagon_tank_a_v3": -0.2}.get(_v, 0.0))
EARLY = EARLY + tuple(TANK_VARIANTS[1:])


# ---------------------------------------------------------------- the 1970 wagons (eras_wagons.py kit)

def steel_deck(cid, slot, zd=1.24):
    L = LEN[cid]
    hb = L / 2 - S.BUFFER_CLEAR - S.BUFFER_LENGTH
    o = [rs.box(-1.34, 1.34, -hb, hb, zd - 0.05, zd, NB, 0.006, "deck", "deck")]
    for yy in np.linspace(-hb + 0.5, hb - 0.5, int(L / 1.6)):
        o.append(rs.box(-1.25, 1.25, yy - 0.06, yy + 0.06, 0.92, zd - 0.05, NB, 0.006, "cross_bearer", "underframe"))
    o += rs.both(rs.box(1.30, 1.36, -hb, hb, 0.90, zd, slot, 0.006, "side_beam", "underframe", frame="+X"))
    return o, hb, zd


def bulkhead(y, sg, z0, z1, slot, w=1.32):
    """A steel end bulkhead: two posts, rails between them and a plate at the foot."""
    o = []
    for sx in (-1, 1):
        o.append(rs.box(sx * w - 0.08, sx * w + 0.08, y - 0.09, y + 0.09, z0, z1, slot, 0.008, "bulkhead_post", "bulkheads"))
    for z in np.linspace(z0 + 0.35, z1 - 0.06, 4):
        o.append(rs.box(-w, w, y - 0.05, y + 0.05, z - 0.06, z + 0.06, slot, 0.006, "bulkhead_rail", "bulkheads"))
    o.append(rs.box(-w, w, y - 0.012, y + 0.012, z0, z0 + 0.32, slot, 0.004, "bulkhead_plate", "bulkheads"))
    for sx in (-0.6, 0.6):          # raking stays back to the deck
        o.append(rs.tube([(sx, y - sg * 0.02, z1 - 0.2), (sx, y - sg * 1.1, z0 + 0.06)], 0.035, slot, 8, name="bulkhead_stay", part="bulkheads"))
    return o


def body_timber_1970(cid):
    o, hb, zd = steel_deck(cid, BAUX)
    o += bulkhead(-(hb - 0.15), -1, zd, 3.55, BAUX)
    o += bulkhead(hb - 0.15, 1, zd, 3.55, BAUX)
    for yy in np.linspace(-hb + 1.6, hb - 1.6, 7):     # stanchions in sockets on the side beams
        for q in [rs.box(1.27, 1.39, yy - 0.06, yy + 0.06, 0.95, 3.25, BAUX, 0.008, "stanchion", "stanchions", frame="+X"),
                  rs.box(1.25, 1.42, yy - 0.10, yy + 0.10, 0.90, 1.32, NB, 0.006, "stanchion_socket", "stanchions", frame="+X")]:
            o += rs.both(q)
    load, top = [], zd
    for k, yc in enumerate((-5.95, 0.0, 5.95)):
        lo, t = log_bundle(yc, 5.6, -1.20, 1.20, zd, 15, 0.15, 0.27, 3.45, seed=71 + k, chains=(-1.7, 1.7), xw=1.24)
        load += lo
        top = max(top, t)
    o += EW.ends(LEN[cid], deck_z=zd)
    o += EW.brake_gear(LEN[cid], BOGIE[cid])
    return o, load, {"load": (0.0, 0.0, top + 0.05)}


def body_ore_1970(cid):
    """A low bogie ore hopper: iron ore is heavy, 45 t fills little more than the bottom of a coal hopper's body."""
    o = []
    L = LEN[cid]
    zt, zd, xs = 3.05, 1.20, 1.42
    y_top, y_bot = 6.45, 4.85
    o += rs.both(rs.plate([(-y_top, zt, 0.0), (-y_bot, zd + 0.15, 0.0), (y_bot, zd + 0.15, 0.0), (y_top, zt, 0.0)][::-1], 0.012, EW.GREY, "+X", xs, name="side_sheet", part="body", chamfer=0.003))
    for sg in (-1, 1):
        pts = [(-xs, sg * y_top, zt), (xs, sg * y_top, zt), (xs, sg * y_bot, zd + 0.15), (-xs, sg * y_bot, zd + 0.15)]
        o.append(EW.sheet(pts if sg > 0 else pts[::-1], EW.GREY, "end_sheet", "body"))
    for yc in (-2.3, 0.0, 2.3):                      # three pockets
        for sx in (-1, 1):
            pts = [(sx * xs, yc - 1.0, zd + 0.15), (sx * xs, yc + 1.0, zd + 0.15), (sx * 0.30, yc + 0.7, 0.44), (sx * 0.30, yc - 0.7, 0.44)]
            o.append(EW.sheet(pts if sx < 0 else pts[::-1], EW.GREY, "pocket", "pockets"))
        o.append(rs.box(-0.36, 0.36, yc - 0.72, yc + 0.72, 0.36, 0.45, NB, 0.01, "discharge_door", "pockets"))
        o.append(rs.tube([(-1.30, yc, 0.56), (1.30, yc, 0.56)], 0.03, NB, 8, name="door_shaft", part="pockets"))
    o.append(rs.box(-xs + 0.02, xs - 0.02, -y_bot, y_bot, zd + 0.12, zd + 0.16, EW.GREY, 0.0, "floor", "body"))
    st = []
    for yy in np.linspace(-y_bot + 0.1, y_bot - 0.1, 9):      # ribs: pressed channels standing proud of the sides
        st.append(rs.box(xs, xs + 0.07, yy - 0.06, yy + 0.06, zd, zt - 0.02, EW.GREY, 0.006, "rib", "ribs", frame="+X"))
    st.append(rs.box(xs - 0.01, xs + 0.11, -y_top - 0.05, y_top + 0.05, zt - 0.12, zt + 0.02, EW.GREY, 0.008, "top_rail", "ribs", frame="+Z"))
    for q in st:
        o += rs.both(q)
    for sg in (-1, 1):
        o.append(rs.box(-xs - 0.08, xs + 0.08, sg * y_top - 0.07, sg * y_top + 0.07, zt - 0.12, zt + 0.02, EW.GREY, 0.008, "end_rail", "ribs"))
    for sx in (-0.30, 0.30):
        o.append(rs.tube([(sx, y_top + 0.12, 1.20), (sx, y_top + 0.12, zt + 0.12)], 0.016, NB, 8, name="ladder_rail", part="ladder"))
    for zz in np.arange(1.45, zt, 0.32):
        o.append(rs.tube([(-0.30, y_top + 0.12, zz), (0.30, y_top + 0.12, zz)], 0.013, NB, 6, name="ladder_rung", part="ladder"))
    zb = zt - 0.42
    yh = y_bot + (zb - zd - 0.15) / (zt - zd - 0.15) * (y_top - y_bot) - 0.12
    load = [ore_heap(-xs + 0.08, xs - 0.08, -yh, yh, zb, 0.34, 81, density=11.0)]
    ore_dust(o, 1.0)
    o += EW.ends(L)
    o += EW.brake_gear(L, BOGIE[cid])
    return o, load, {"load": (0.0, 0.0, zt + 0.1)}


def cradle(yc, zd, length=1.5, slot=STEEL):
    """A coil cradle: a V trough across the deck lined with timber, its ends closed by gussets."""
    o = []
    for sx in (-1, 1):
        o.append(EW.sheet([(sx * 0.95, yc - length / 2, zd + 0.42), (sx * 0.95, yc + length / 2, zd + 0.42), (sx * 0.12, yc + length / 2, zd + 0.02), (sx * 0.12, yc - length / 2, zd + 0.02)][::(-1 if sx > 0 else 1)],
                          slot, "cradle_side", "cradles", thick=0.02))
        for yy in np.linspace(yc - length / 2 + 0.15, yc + length / 2 - 0.15, 3):      # timber liners
            o.append(rs.bar([(sx * 0.90, yy, zd + 0.43), (sx * 0.16, yy, zd + 0.06)], 0.10, 0.05, STICK, 0.004, "cradle_liner", "cradles", up=(0, 1, 0)))
    for sg in (-1, 1):
        y = yc + sg * length / 2
        pts = [(-0.95, y, zd + 0.44), (0.95, y, zd + 0.44), (0.12, y, zd + 0.02), (-0.12, y, zd + 0.02)]
        o.append(EW.sheet(pts if sg > 0 else pts[::-1], slot, "cradle_gusset", "cradles", thick=0.016))
    return o


def body_steel_1970(cid):
    o, hb, zd = steel_deck(cid, EW.GREY)
    o += bulkhead(-(hb - 0.15), -1, zd, 2.35, EW.GREY)
    o += bulkhead(hb - 0.15, 1, zd, 2.35, EW.GREY)
    load, top = [], zd
    for k, yc in enumerate((-4.7, -1.6, 1.6, 4.7)):
        o += cradle(yc, zd)
        ro = 0.85 * np.random.RandomState(91 + k).uniform(0.94, 1.0)
        zc = zd - 0.038 + ro / math.cos(math.atan(0.40 / 0.83))     # resting on both sides of the V (apex just below the deck)
        c, ro = coil(yc, zc, ro=ro, seed=0)
        load += c
        top = max(top, zc + ro)
        load.append(rs.tube([(-0.98, yc, zd + 0.45)] + [(ro * 1.01 * math.cos(a), yc, zc + ro * 1.01 * math.sin(a)) for a in np.linspace(math.pi * 0.95, math.pi * 0.05, 13)]
                            + [(0.98, yc, zd + 0.45)], 0.011, STRAP, 5, name="coil_chain", part="load"))
    for k, sg in enumerate((-1, 1)):
        lo, z = plate_stack(0.0, 2.2, sg * 7.55, 2.6, zd, 8, 95 + k)
        load += lo
        load.append(chain_over([], sg * 7.55, 1.15, zd + 0.05, z))
    for yy in np.linspace(-hb + 1.0, hb - 1.0, 9):         # short side stanchions
        o += rs.both(rs.box(1.28, 1.38, yy - 0.05, yy + 0.05, 0.95, 1.85, EW.GREY, 0.006, "stanchion", "stanchions", frame="+X"))
    o += EW.ends(LEN[cid], deck_z=zd)
    o += EW.brake_gear(LEN[cid], BOGIE[cid])
    return o, load, {"load": (0.0, 0.0, top + 0.05)}


def body_tank_1970(cid):
    o = []
    L = LEN[cid]
    R, yl = 1.22, 12.0
    zc = 1.30 + R
    o.append(tank_barrel(yl, R, zc, TGREY, seg=48, dish=0.32))
    for yy in (-BOGIE[cid], BOGIE[cid]):
        o.append(band(yy, R, zc, 0.09, NB))
        o.append(rs.box(-1.05, 1.05, yy - 0.18, yy + 0.18, 1.18, 1.30 + 0.35, NB, 0.01, "saddle", "tank"))
    for yy in (-3.0, 0.0, 3.0):
        o.append(band(yy, R, zc, 0.04, TGREY, "seam"))
    zt = zc + R
    # manlid on a small platform with a railing, reached by a ladder up the +Y end
    o.append(rs.revolve([(0, zt - 0.08), (0.36, zt - 0.08), (0.36, zt + 0.10), (0.40, zt + 0.12), (0.40, zt + 0.16), (0.0, zt + 0.18)], "Z", (0, 1.05, 0), 24, TGREY, "manlid", "tank"))
    o.append(rs.box(-0.80, 0.80, 0.45, 1.65, zt - 0.02, zt + 0.02, NB, 0.004, "platform", "platform"))
    for sx in (-0.78, 0.78):
        o.append(rs.tube([(sx, 0.47, zt), (sx, 0.47, zt + 1.0), (sx, 1.63, zt + 1.0), (sx, 1.63, zt)], 0.018, "m_paint_warn_yellow", 6, fillet=0.08, name="railing", part="platform"))
    ye = yl / 2 + 0.55                                # the end ladder stands out from the barrel's end, facing +Y
    for sx in (-0.22, 0.22):
        o.append(rs.tube([(sx, ye, 1.25), (sx, ye, zt)], 0.016, "m_paint_warn_yellow", 6, name="end_ladder_rail", part="ladder"))
    for z in np.arange(1.50, zt, 0.30):
        o.append(rs.tube([(-0.22, ye, z), (0.22, ye, z)], 0.012, "m_paint_warn_yellow", 6, name="end_ladder_rung", part="ladder"))
    o.append(rs.tube([(0.0, yl / 2 + 0.55, zt), (0.0, yl / 2 + 0.25, zt + 0.15), (0.0, 1.6, zt + 0.15)], 0.02, NB, 6, name="walk_rail", part="platform"))
    # bottom outlet: a valve under the middle and a pipe across to flanged connections each side
    o.append(rs.revolve(rs.disc_profile(0.11, zc - R - 0.25, zc - R + 0.05), "Z", (0, 0, 0), 14, NB, "outlet", "outlet"))
    o.append(rs.tube([(-1.30, 0.0, zc - R - 0.18), (1.30, 0.0, zc - R - 0.18)], 0.065, NB, 12, name="discharge_pipe", part="outlet"))
    for sx in (-1, 1):
        o.append(rs.revolve(rs.disc_profile(0.11, -0.02, 0.02), "X", (sx * 1.31, 0.0, zc - R - 0.18), 14, "m_paint_warn_yellow", "pipe_flange", "outlet"))
    oil_stain(o, zt)
    o += EW.ends(L, deck_z=1.20)
    o += EW.brake_gear(L, BOGIE[cid])
    return o, [], {"manlid": (0.0, 1.05, zt + 0.18), "outlet_left": (-1.33, 0.0, zc - R - 0.18), "outlet_right": (1.33, 0.0, zc - R - 0.18)}


LATE_BODIES = {"wagon_timber_1970_a": body_timber_1970, "wagon_ore_1970_a": body_ore_1970, "wagon_steel_1970_a": body_steel_1970, "wagon_tank_1970_a": body_tank_1970}

NOTES = {
    "wagon_timber_a": "Four-wheel bolster wagon with a load of chained conifer logs (load: part wagon_timber_a_load, kind cargo).",
    "wagon_plank_a": "Four-wheel stake wagon with four strapped packs of sawn planks (load: part wagon_plank_a_load, kind cargo).",
    "wagon_ore_a": "Four-wheel steel ore hopper with a bottom pocket; load: a heap of iron ore (part wagon_ore_a_load, kind cargo).",
    "wagon_steel_a": "Four-wheel plate wagon with three chained stacks of steel plate on dunnage (load: part wagon_steel_a_load, kind cargo).",
    "wagon_tank_a": "Four-wheel tank wagon for crude oil of the Petrolea Oil Co (white lettering shaded red): black barrel on timber saddles, dome with valve, ladder, end stays. No load part (a tank looks the same full).",
    "wagon_tank_a_v2": "Four-wheel tar tank wagon of the Marlvale Gas Light Co: black barrel lettered in white with red shading; body variant of wagon_tank_a.",
    "wagon_tank_a_v3": "Four-wheel milk tank wagon of Vale Dairies: white barrel lettered in blue with red shading; body variant of wagon_tank_a.",
    "wagon_timber_1970_a": "20 m bogie log wagon: steel deck, end bulkheads, tall stanchions; three chained log bundles (part wagon_timber_1970_a_load, kind cargo).",
    "wagon_ore_1970_a": "15 m bogie ore hopper with a low body; load: an ore heap (part wagon_ore_1970_a_load, kind cargo).",
    "wagon_steel_1970_a": "20 m bogie coil and plate carrier: timber-lined coil cradles; four coils and two plate stacks (part wagon_steel_1970_a_load, kind cargo).",
    "wagon_tank_1970_a": "15 m bogie tank wagon for crude oil: grey barrel, manlid platform with railing, end ladder, discharge pipe to both sides. No load part.",
}


def main():
    args = kit.args()
    only = [v for v in args.get("only", "").split(",") if v]
    for cid in EARLY + LATE:
        if only and cid not in only:
            continue
        rs.init()
        early = cid in EARLY
        if early:
            objs, load, anchors = EARLY_BODIES[cid]()
            objs += [q for q in W.underframe() if not (cid == "wagon_ore_a" and q.name.startswith("floor"))]   # a hopper has no floor
            L = W.L
            meshes = {W.WHEEL_ID: rs.finish([rs.wheelset(W.D_W, S.WHEEL_SPOKES["wagon"], W.WHEEL_ID, NB)], W.WHEEL_ID)}
            ents = [{"mesh": W.WHEEL_ID, "kind": "wheelset", "at": [0, sy * W.AXLE_Y, W.R_W], "radius": W.R_W} for sy in (-1, 1)]
            shared = [W.WHEEL_ID]
            soot = W.grime(3.0)
            extra = {"era": 1860, "years_on_sale": [1860, 1975]}
            if cid == "wagon_tank_a":
                extra["body_variants"] = TANK_VARIANTS
            elif cid in TANK_VARIANTS:
                extra["variant_of"] = "wagon_tank_a"
        else:
            objs, load, anchors = LATE_BODIES[cid](cid)
            L = LEN[cid]
            meshes, wid, bid = EW.parts()
            half = EW.WB / 2
            ents = [{"mesh": bid, "kind": "bogie", "at": [0, sy * BOGIE[cid], 0], "wheelbase": EW.WB,
                     "parts": [{"mesh": wid, "kind": "wheelset", "at": [0, -half, EW.R_W], "radius": EW.R_W}, {"mesh": wid, "kind": "wheelset", "at": [0, half, EW.R_W], "radius": EW.R_W}]}
                    for sy in (-1, 1)]
            shared = [bid, wid]
            soot = None
            extra = {"era": 1970, "years_on_sale": list(YEARS[cid])}
            for o in objs:
                nm = o.data.materials[0].name if o.data.materials else ""
                if nm in (EW.GREY, BAUX, TGREY):
                    story.mark(o, E.brake_dust([-BOGIE[cid], BOGIE[cid]], 2.2, 2.4, 0.35), (0.55, 0.47, 0.38))
                    story.mark(o, lambda P, N: 0.3 + 0.7 * story.sample("grunge_blotch", P[:, 1] / 2.5, P[:, 2] / 2.5), (0.82, 0.77, 0.70))
        anchors.update({"coupler_front": (0, -L / 2, S.COUPLER_Z), "coupler_rear": (0, L / 2, S.COUPLER_Z)})
        export_now = {}
        all_meshes = dict(meshes)
        if load:
            lid = cid + "_load"
            lo = rs.finish(load, lid)
            all_meshes[lid] = lo
            export_now[lid] = lo
            ents.append({"mesh": lid, "kind": "cargo", "at": [0.0, 0.0, 0.0]})
        body = rs.finish(objs, cid)
        extra["shared_part_meshes"] = shared
        if "local" in args:                  # small machine shape check: no export, no weathering, a few CPU frames
            import eras_local
            for o_ in all_meshes.values():
                o_.hide_render = True
            print(f"FREIGHT {cid}: body {len(body.data.polygons)} tris" + "".join(f", {k} {len(v.data.polygons)}" for k, v in all_meshes.items()))
            eras_local.shot(cid, [body] + kit.pose(all_meshes, ents, 0.0), args)
            for o_ in [body] + list(all_meshes.values()):
                o_.hide_render = True
            continue
        kit.export_vehicle(cid, body, export_now, ents, anchors, L, NOTES[cid] + " left = -X, right = +X.", axles=kit.axle_table(ents), dry="noexport" in args, extra=extra,
                           all_meshes=all_meshes, soot=soot, age=AGE[cid], mask_size=1024)
        print(f"FREIGHT {cid}: body {len(body.data.polygons)} faces" + (f", load {len(all_meshes[cid + '_load'].data.polygons)}" if load else ""))
        for o_ in [body] + list(all_meshes.values()):
            o_.hide_render = True
    print("FREIGHT done")


if __name__ == "__main__":
    main()
