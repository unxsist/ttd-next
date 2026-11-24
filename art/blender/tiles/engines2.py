"""The second age's engines (step 3, the notes of step 3-second-age section 13; contract in the notes of step 3):
the Lapwing express engine (a 4-4-0: a four-wheeled leading bogie, two large coupled drivers, a slim boiler pitched
high, a tall chimney, a brass dome, a roomy cab) and the Heron heavy goods engine (a 2-8-0: a pony axle, eight small
coupled wheels, outside cylinders, a fat boiler, a square firebox, a wide cab), each with its own tender as a second
vehicle. Every vehicle stays 8 m over buffers (front buffers at +4, rear at -4), 2.8 m wide and 4.0 m high at most.

In the family of the first age's three (vehicles.py, goods_engine.py): the painted slot eng_paint (the liveries apply;
the express is meant to run in crimson lake, the livery `maroon`, the heavy engine in `black`), brass, copper, polished
rods. Our own designs: no real company's engine, livery or emblem.

Origin as every vehicle: the middle of the vehicle on the rail top, +X front. Wheelsets and rods are their own meshes.
Usage: bl.sh <label> art/blender/tiles/engines2.py [export] [review]
"""
import math
import os
import sys

import numpy as np

sys.path.append(os.path.dirname(os.path.abspath(__file__)))
import common as C  # noqa: E402
import vehicles as VH  # noqa: E402
import goods_engine as GE  # noqa: E402

C.PALETTE.update({"vh_lining_red": ((0.66, 0.14, 0.10), 0.4, 0.0),
                  "vh_crimson": ((0.36, 0.11, 0.10), 0.4, 0.0),   # the express's wheel centres: the livery maroon's own colour
                  "wk_coal": ((0.075, 0.075, 0.082), 0.68, 0.0)})        # coal heaped on the big tenders: the matte heap slot (vh_coal flashed white facets)


def coal(g, *a, **kw):
    n0 = len(g.f)
    VH.coal_heap(g, *a, **kw)
    g.f[n0:] = [(f[0], "wk_coal" if f[1] == "vh_coal" else f[1]) + tuple(f[2:]) for f in g.f[n0:]]     # the heavy engine's lining: red on black

P = "eng_paint"
TOP = 3.98

# the express: two drivers of 1.9 m, a leading bogie
EX_DRIVERS = [0.15, -1.95]
EX_R = 0.95
EX_BOGIE = [3.02, 2.02]
EX_ROD_AXLE = EX_DRIVERS[0]
EX_CHIMNEY = (2.98, 0.0, TOP)
EX_TENDER_AXLES = [2.45, 0.0, -2.45]
# the heavy engine: a pony axle, four coupled axles of 1.16 m, outside cylinders driving the second
HV_COUPLED = [2.1, 0.88, -0.34, -1.56]
HV_R = 0.58
HV_PONY = [3.25]
HV_ROD_AXLE = HV_COUPLED[1]
HV_CHIMNEY = (3.05, 0.0, TOP)
HV_CYL_Y = 1.08
HV_TENDER_AXLES = [2.95, 1.95, -1.95, -2.95]


def express_wheelset():
    """The express's driving wheels: crimson right through (disc and spokes), so the two big wheels read in the body's
    colour under their splashers; iron tyres, the crank bosses and counterweights as every engine's."""
    g = VH.wheelset(EX_R, 18, "vh_crimson", counterweight=True)
    g.f = [(f[0], "vh_crimson" if f[1] == "vh_black" else f[1]) + tuple(f[2:]) for f in g.f]
    return g


def check_size(g, name):
    v = np.array(g.v)
    lo, hi = v.min(0), v.max(0)
    size = hi - lo
    print(f"SIZE {name}: length {size[0]:.3f} width {size[1]:.3f} height {hi[2]:.3f}")
    assert size[0] <= 8.001 and size[1] <= 2.801 and hi[2] <= 4.001, f"{name} breaks the size rule"


def splasher(g, x, r, zc, zf, y, w, slot, bead="vh_brass", n=14):
    """A splasher over a big wheel (its axle at height zc): an arc of radius r round the axle where it stands above the
    footplate zf, a side plate each side, a curved top, brass beading along the outer edge."""
    a0 = math.asin(max(-1.0, min(1.0, (zf - zc) / r)))
    angs = np.linspace(a0, math.pi - a0, n + 1)
    arc = [(x + r * math.cos(a), zc + r * math.sin(a)) for a in angs]
    for s in (-1, 1):
        yy = y + s * w / 2
        pts = [(px, yy, pz) for px, pz in arc]
        g.poly(pts, slot)
        g.poly(pts[::-1], slot)
    for (p0, p1) in zip(arc[:-1], arc[1:]):
        q = [(p0[0], y - w / 2, p0[1]), (p1[0], y - w / 2, p1[1]), (p1[0], y + w / 2, p1[1]), (p0[0], y + w / 2, p0[1])]
        nz = np.cross(np.subtract(q[1], q[0]), np.subtract(q[3], q[0]))
        mid = np.array([(p0[0] + p1[0]) / 2 - x, 0.0, (p0[1] + p1[1]) / 2 - zc])
        g.poly(q if np.dot(nz, mid) > 0 else q[::-1], slot)
        ys = y + w / 2 if y > 0 else y - w / 2
        bar_from, bar_to = (p0[0], ys, p0[1]), (p1[0], ys, p1[1])
        import town as TW
        TW.bar(g, bar_from, bar_to, 0.045, 0.07, bead)


def smokebox(g, x0, x1, bz, r, slot="vh_black"):
    g.lathe([(r, x0), (r, x1)], slot, axis="x", center=(0, 0, bz), n=32, cap0=True, cap1=False)
    g.lathe([(r, x1), (r - 0.05, x1 + 0.04), (r - 0.15, x1 + 0.09), (0.5, x1 + 0.13), (0.0, x1 + 0.15)], slot, axis="x", center=(0, 0, bz), n=32, cap0=False,
            cap1=False)
    g.lathe([(r - 0.13, x1 + 0.02), (r - 0.13, x1 + 0.05)], "vh_brass", axis="x", center=(0, 0, bz), n=32, cap0=False, cap1=False)
    for dz in (-0.3, 0.3):
        g.box((x1 + 0.1, 0.2, bz + dz), (0.04, 0.6, 0.05), "vh_iron")
    g.cylinder((x1 + 0.12, 0, bz), (x1 + 0.2, 0, bz), 0.05, "vh_iron", n=8)


def front_end(g, zf, beam_slot="vh_red", lamp_z=None):
    VH.buffers(g, 3.78, 1, beam_slot=beam_slot, beam=(0.14, 2.6, 0.52))
    lz = lamp_z or zf + 0.13
    for y in (-0.7, 0.7):
        g.box((3.66, y, lz), (0.16, 0.22, 0.26), "vh_black")
        g.box((3.75, y, lz), (0.01, 0.13, 0.13), "vh_lamp")


def cab(g, cx0, cx1, zf, zt, width, P, line_fn, spectacles=((-0.62, 3.05), (0.62, 3.05)), cut=2.45, closed=False):
    """A cab: front plate with round windows, side sheets with a cut-out, a roof reaching back, a backhead inside."""
    hw = width / 2
    g.box((cx1 - 0.03, 0, (zf + zt) / 2), (0.06, width, zt - zf), P)
    for (y, z) in spectacles:
        for rr, d, slot in ((0.22, 0.025, "vh_brass"), (0.18, 0.026, "vh_window")):
            g.lathe([(rr, 0.0), (rr, d)], slot, axis="x", center=(cx1, y, z), n=16, cap0=False, cap1=True)
    for s in (-1, 1):
        y = s * hw
        g.box(((cx0 + cx1) / 2, y, (zf + cut) / 2), (cx1 - cx0, 0.05, cut - zf), P)
        g.box((cx1 - 0.2, y, (cut + zt) / 2), (0.4, 0.05, zt - cut), P)
        g.box((cx0 + 0.07, y, (cut + zt) / 2), (0.14, 0.05, zt - cut), P)
        if closed:                                                   # a closed cab: the side sheet carried up, a window in it
            g.box(((cx0 + cx1) / 2 - 0.1, y, (cut + zt) / 2), (cx1 - cx0 - 0.6, 0.05, zt - cut), P)
            g.box(((cx0 + cx1) / 2 - 0.1, y + s * 0.03, cut + 0.62), (0.6, 0.012, 0.56), "vh_brass")
            g.box(((cx0 + cx1) / 2 - 0.1, y + s * 0.036, cut + 0.62), (0.52, 0.006, 0.48), "vh_window")
        g.box(((cx0 + cx1) / 2, y, zt - 0.06), (cx1 - cx0, 0.05, 0.12), P)
        g.box(((cx0 + cx1) / 2, y + s * 0.03, cut + 0.01), (cx1 - cx0, 0.03, 0.05), "vh_wood")
        g.box((cx1 - 0.2, y + s * 0.028, cut + 0.55), (0.3, 0.012, 0.52), "vh_brass")
        g.box((cx1 - 0.2, y + s * 0.034, cut + 0.55), (0.24, 0.006, 0.46), "vh_window")
        line_fn(g, cx0 + 0.06, cx1 - 0.06, zf + 0.1, cut - 0.1, y, side=s)
        g.cylinder((cx0 + 0.2, y + s * 0.025, zf + 0.1), (cx0 + 0.2, y + s * 0.025, cut + 0.3), 0.017, "vh_brass", n=6)
        g.box(((cx0 + cx1) / 2 + 0.05, y + s * 0.03, (zf + cut) / 2 + 0.05), (0.5, 0.012, 0.24), "vh_brass")       # the number plate
        g.box(((cx0 + cx1) / 2 + 0.05, y + s * 0.037, (zf + cut) / 2 + 0.05), (0.42, 0.004, 0.16), "vh_red")
        g.box((cx0 + 0.22, s * (hw - 0.06), zf - 0.45), (0.34, 0.2, 0.03), "vh_black")                               # steps
        g.box((cx0 + 0.22, s * (hw - 0.06), zf - 0.8), (0.34, 0.2, 0.03), "vh_black")
        g.box((cx0 + 0.22, s * (hw + 0.03), zf - 0.47), (0.03, 0.03, 0.78), "vh_black")
    VH.roof(g, cx0 - 0.3, cx1 + 0.08, width + 0.1, 0.34, 0.05, zt, "vh_black")
    g.box((cx1 - 0.3, 0, (zf + zt) / 2 - 0.1), (0.4, width - 0.8, zt - zf - 0.5), "vh_black")                       # the backhead
    g.box(((cx0 + cx1) / 2, 0, zf + 0.02), (cx1 - cx0, width - 0.1, 0.04), "vh_wood")


def red_lining(g, x0, x1, z0, z1, y, side=1):
    VH.frame_rect(g, x0, x1, z0, z1, y, "vh_lining_red", w=0.035, proud=0.010, side=side)


# ================================================================== the express engine (4-4-0)

def express_engine():
    g = C.Geo()
    zf = 1.22                                  # the footplate: low, so the drivers rise through it under splashers
    bz, br = 2.56, 0.66                        # slim boiler, pitched high
    # frames, footplate with its valance, the front end
    for y in (-0.6, 0.6):
        g.box((0.4, y, 0.9), (6.6, 0.05, 0.8), "vh_black")
    for (x0, x1, w) in ((-3.62, 3.72, 2.5),):
        g.box(((x0 + x1) / 2, 0, zf - 0.03), (x1 - x0, w, 0.06), "vh_black")
        for y in (-w / 2 + 0.015, w / 2 - 0.015):
            g.box(((x0 + x1) / 2, y, zf - 0.13), (x1 - x0, 0.03, 0.22), P)
            g.box(((x0 + x1) / 2, y + math.copysign(0.017, y), zf - 0.2), (x1 - x0, 0.012, 0.035), "vh_lining")
    front_end(g, zf)
    # the leading bogie's frame, its springs; brake hangers and sand boxes at the drivers
    for y in (-0.72, 0.72):
        g.box(((EX_BOGIE[0] + EX_BOGIE[1]) / 2, y, 0.62), (1.6, 0.06, 0.3), "vh_black")
        for x in EX_BOGIE:
            g.box((x, y, 0.7), (0.5, 0.07, 0.05), "vh_iron")
    for x in EX_DRIVERS:
        for y in (-0.74, 0.74):
            g.box((x + 1.0, y * 1.05, 0.55), (0.08, 0.1, 0.4), "vh_wood")
    # the splashers over the drivers, brass-beaded: the express's signature from the side
    for x in EX_DRIVERS:
        for s in (-1, 1):
            splasher(g, x, EX_R + 0.08, EX_R, zf, s * 1.0, 0.44, P)
    # smokebox on its saddle, boiler with brass bands, a slender round-topped firebox
    g.box((2.9, 0, (zf + bz) / 2), (0.7, 0.9, bz - zf), "vh_black")
    smokebox(g, 2.55, 3.32, bz, br + 0.05)
    g.lathe([(br, -1.0), (br, 2.55)], P, axis="x", center=(0, 0, bz), n=32, cap0=False, cap1=False)
    for x in (-0.95, -0.05, 0.85, 1.7, 2.5):
        g.lathe([(br + 0.014, x - 0.035), (br + 0.014, x + 0.035)], "vh_brass", axis="x", center=(0, 0, bz), n=32, cap0=False, cap1=False)
    g.lathe([(0.0, -2.05), (br + 0.06, -2.05), (br + 0.06, -0.95)], P, axis="x", center=(0, 0, bz), n=32, cap0=True, cap1=False)    # the firebox's round top
    for s in (-1, 1):                                                                         # its sides down to the footplate
        g.box((-1.5, s * (br + 0.03), (zf + bz) / 2), (1.1, 0.06, bz - zf), P)
        VH.lining(g, -2.0, -1.0, zf + 0.1, bz - 0.05, s * (br + 0.06), side=s)
    for y in (-0.66, 0.66):                                                                   # handrails
        g.cylinder((-1.6, y, bz + 0.38), (3.3, y, bz + 0.38), 0.017, "vh_brass", n=6)
    # the tall chimney with a copper cap, the big brass dome, brass safety valves, a whistle
    cx = EX_CHIMNEY[0]
    g.lathe([(0.34, bz + br - 0.02), (0.24, bz + br + 0.12), (0.2, bz + br + 0.5), (0.21, TOP - 0.16)], "vh_black", axis="z", center=(cx, 0, 0), n=24,
            cap0=False, cap1=False)
    g.lathe([(0.21, TOP - 0.16), (0.28, TOP - 0.08), (0.28, TOP - 0.01), (0.17, TOP), (0.0, TOP)], "vh_copper", axis="z", center=(cx, 0, 0), n=24, cap0=False,
            cap1=False)
    g.lathe([(0.48, bz + 0.5), (0.47, bz + 0.78), (0.42, bz + 0.98), (0.32, bz + 1.12), (0.16, bz + 1.2), (0.0, bz + 1.22)], "vh_brass", axis="z",
            center=(0.95, 0, 0), n=24, cap0=False, cap1=False)
    g.lathe([(0.2, bz + br - 0.04), (0.18, bz + br + 0.22), (0.24, bz + br + 0.3), (0.12, bz + br + 0.38), (0.0, bz + br + 0.42)], "vh_brass", axis="z",
            center=(-1.45, 0, 0), n=16, cap0=False, cap1=False)
    g.cylinder((-1.75, -0.2, bz + br), (-1.75, -0.2, bz + br + 0.45), 0.04, "vh_brass", n=8)
    # the cab: roomy, its front over the rear driver
    cab(g, -3.6, -2.05, zf, 3.62, 2.66, P, VH.lining, spectacles=((-0.62, 3.1), (0.62, 3.1)), closed=True)
    # rear: drag beam (the tender is its own vehicle), a fall plate
    g.box((-3.85, 0, 1.0), (0.1, 2.2, 0.36), "vh_red")
    g.box((-3.86, 0, 0.92), (0.16, 0.08, 0.12), "vh_iron")
    g.box((-3.88, 0, zf - 0.02), (0.16, 1.4, 0.03), "vh_iron")
    return g


def express_tender():
    """A six-wheeled tender: a long tank with a flared top and lining, coal at the front, the water filler at the back,
    tool boxes; the same paint."""
    g = C.Geo()
    tx0, tx1 = -3.7, 3.55
    for y in (-0.95, 0.95):
        g.box(((tx0 + tx1) / 2, y, 0.8), (tx1 - tx0, 0.08, 0.55), "vh_black")
    g.box(((tx0 + tx1) / 2, 0, 1.12), (tx1 - tx0, 2.5, 0.08), "vh_black")
    VH.buffers(g, -3.78, -1, beam_slot="vh_red", beam=(0.14, 2.5, 0.44))
    g.box((3.72, 0, 1.0), (0.1, 2.2, 0.36), "vh_red")
    g.box((3.86, 0, 0.92), (0.16, 0.08, 0.12), "vh_iron")
    VH.axle_guards(g, EX_TENDER_AXLES, z_top=1.05, half=0.98, wheel_r=VH.WAGON_WHEEL_R)
    zt0, zt1 = 1.16, 2.6
    g.box(((tx0 + tx1) / 2, 0, (zt0 + zt1) / 2), (tx1 - tx0, 2.46, zt1 - zt0), P)
    for s in (-1, 1):
        a = [(tx0, s * 1.23, zt1), (tx1, s * 1.23, zt1), (tx1, s * 1.36, zt1 + 0.22), (tx0, s * 1.36, zt1 + 0.22)]
        g.poly(a[::-1] if s > 0 else a, P)
        b = [(tx0, s * 1.21, zt1), (tx1, s * 1.21, zt1), (tx1, s * 1.34, zt1 + 0.22), (tx0, s * 1.34, zt1 + 0.22)]
        g.poly(b if s > 0 else b[::-1], "vh_black")
        g.cylinder((tx0, s * 1.36, zt1 + 0.22), (tx1, s * 1.36, zt1 + 0.22), 0.022, "vh_brass", n=6)
        VH.lining(g, tx0 + 0.12, tx1 - 0.12, zt0 + 0.1, zt1 - 0.1, s * 1.23, side=s)
        for x in (tx0 + 0.06, tx1 - 0.06):
            g.cylinder((x, s * 1.27, zt0 + 0.1), (x, s * 1.27, zt1 + 0.1), 0.017, "vh_brass", n=6)
        g.box((tx1 - 0.3, s * 1.24, 0.92), (0.3, 0.16, 0.03), "vh_black")
    g.box((tx0 + 0.02, 0, zt1 + 0.11), (0.04, 2.46, 0.22), P)
    g.box((tx1 - 0.02, 0, zt1 + 0.11), (0.04, 2.46, 0.22), P)
    coal(g, 0.6, tx1 - 0.2, -1.2, 1.2, zt1, 0.42, seed=21, nx=16, ny=12)
    g.box(((tx0 + 0.6) / 2, 0, zt1 + 0.04), (0.6 - tx0, 2.36, 0.08), "vh_black")                            # the tank top behind the coal
    g.cylinder((tx0 + 0.6, 0.0, zt1 + 0.08), (tx0 + 0.6, 0.0, zt1 + 0.3), 0.22, "vh_black", n=16)
    g.cylinder((tx0 + 0.6, 0.0, zt1 + 0.3), (tx0 + 0.6, 0.0, zt1 + 0.33), 0.25, "vh_brass", n=16)
    for y in (-0.8, 0.8):
        g.box((tx1 - 0.12, y, zt1 + 0.12), (0.16, 0.55, 0.26), "vh_black")
    g.box((tx0 + 0.08, 0.0, 1.35), (0.16, 0.2, 0.24), "vh_black")
    g.box((tx0 + 0.0, 0.0, 1.35), (0.01, 0.12, 0.12), "vh_red")
    return g


# ================================================================== the heavy goods engine (2-8-0)

def heavy_engine():
    g = C.Geo()
    zf = 1.42
    bz, br = 2.56, 0.88                        # fat boiler
    for y in (-0.62, 0.62):
        g.box((0.6, y, 0.82), (6.2, 0.05, 0.98), "vh_black")
    fw = 1.2
    g.box((0.9, 0, zf - 0.03), (5.7, 2 * fw, 0.06), "vh_black")
    g.box((-2.95, 0, zf - 0.03), (1.8, 2.76, 0.06), "vh_black")
    for y in (-fw + 0.015, fw - 0.015):
        g.box((0.9, y, zf - 0.13), (5.6, 0.03, 0.22), P)
        g.box((0.9, y + math.copysign(0.017, y), zf - 0.2), (5.6, 0.012, 0.035), "vh_lining_red")
    front_end(g, zf)
    # the pony truck's frame
    for y in (-0.62, 0.62):
        g.box((HV_PONY[0], y, 0.62), (0.9, 0.06, 0.28), "vh_black")
    # springs and brake blocks over the coupled wheels
    for x in HV_COUPLED:
        for y in (-0.72, 0.72):
            g.box((x, y, 1.26), (0.9, 0.07, 0.05), "vh_iron")
            g.box((x, y, 1.21), (0.6, 0.07, 0.04), "vh_iron")
            g.box((x - 0.62, y * 1.1, 0.62), (0.07, 0.1, 0.34), "vh_wood")
    # the outside cylinders over the pony axle, slide bars back towards the second axle, the steam pipes
    for s in (-1, 1):
        y = s * HV_CYL_Y
        g.cylinder((2.92, y, VH.CYL_Z), (3.72, y, VH.CYL_Z), 0.24, "vh_black", n=18)
        g.cylinder((2.88, y, VH.CYL_Z), (2.94, y, VH.CYL_Z), 0.27, "vh_iron", n=18)
        g.cylinder((3.7, y, VH.CYL_Z), (3.76, y, VH.CYL_Z), 0.27, "vh_iron", n=18)
        g.box((3.32, y + s * 0.245, VH.CYL_Z), (0.66, 0.01, 0.04), "vh_lining_red")
        for dz in (-0.12, 0.12):
            g.box((2.4, y, VH.CYL_Z + dz), (1.0, 0.05, 0.04), "vh_rod")
        g.box((2.9, y * 0.97, VH.CYL_Z), (0.12, 0.14, 0.5), "vh_black")
        g.cylinder((3.2, s * 0.55, bz - 0.3), (3.2, y * 0.95, VH.CYL_Z + 0.25), 0.1, "vh_black", n=10)       # the outside steam pipe
    # smokebox, boiler with bands, a square firebox over the rear wheels, two domes, a short chimney
    g.box((3.1, 0, (zf + bz) / 2), (0.8, 1.2, bz - zf), "vh_black")
    smokebox(g, 2.6, 3.4, bz, br + 0.05)
    g.lathe([(br, -1.2), (br, 2.6)], P, axis="x", center=(0, 0, bz), n=32, cap0=False, cap1=False)
    for x in (-1.15, -0.2, 0.75, 1.7, 2.55):
        g.lathe([(br + 0.014, x - 0.035), (br + 0.014, x + 0.035)], "vh_lining_red", axis="x", center=(0, 0, bz), n=32, cap0=False, cap1=False)
    GE.firebox(g, -2.05, -1.15, 1.0, zf, bz + br + 0.08, 0.3, P)
    for s in (-1, 1):
        red_lining(g, -2.0, -1.2, zf + 0.12, bz + br - 0.25, s * 1.0, side=s)
    for y in (-0.87, 0.87):
        g.cylinder((-1.9, y, bz + 0.45), (3.35, y, bz + 0.45), 0.017, "vh_brass", n=6)
    cx = HV_CHIMNEY[0]
    g.lathe([(0.38, bz + br - 0.02), (0.29, bz + br + 0.12), (0.27, TOP - 0.2), (0.3, TOP - 0.12)], "vh_black", axis="z", center=(cx, 0, 0), n=24, cap0=False,
            cap1=False)
    g.lathe([(0.3, TOP - 0.12), (0.34, TOP - 0.06), (0.34, TOP - 0.01), (0.22, TOP), (0.0, TOP)], "vh_black", axis="z", center=(cx, 0, 0), n=24, cap0=False,
            cap1=False)
    for (dx, h, slot) in ((1.15, 0.42, P), (-0.2, 0.36, P)):
        g.lathe([(0.44, bz + br - 0.1), (0.42, bz + br + h * 0.6), (0.32, bz + br + h * 0.9), (0.0, bz + br + h)], slot, axis="z", center=(dx, 0, 0), n=20,
                cap0=False, cap1=False)
    g.lathe([(0.12, bz + br + 0.32), (0.13, bz + br + 0.38), (0.0, bz + br + 0.4)], "vh_brass", axis="z", center=(1.15, 0, 0), n=12, cap0=False, cap1=False)
    for y in (-0.2, 0.2):
        g.lathe([(0.1, bz + br + 0.07), (0.085, bz + br + 0.28), (0.12, bz + br + 0.32), (0.0, bz + br + 0.36)], "vh_brass", axis="z", center=(-1.65, y, 0),
                n=12, cap0=False, cap1=False)
    # running boards' boxes, a feed pump, the reversing rod
    for s in (-1, 1):
        g.box((2.2, s * 1.02, zf + 0.17), (0.9, 0.32, 0.34), P)
        g.box((2.2, s * 1.02, zf + 0.35), (0.92, 0.34, 0.03), "vh_black")
    g.cylinder((1.4, 1.02, zf), (1.4, 1.02, zf + 0.7), 0.1, "vh_black", n=10)
    g.box((0.6, -0.95, zf + 0.6), (3.6, 0.03, 0.045), "vh_iron")
    g.box((1.0, 0, 1.6), (3.4, 1.1, 0.3), "vh_black")
    # the wide cab
    cab(g, -3.62, -2.1, zf, 3.6, 2.7, P, red_lining, spectacles=((-0.66, 3.12), (0.66, 3.12)))
    g.box((-3.85, 0, 1.0), (0.1, 2.3, 0.4), "vh_red")
    g.box((-3.86, 0, 0.92), (0.16, 0.08, 0.12), "vh_iron")
    g.box((-3.88, 0, zf - 0.02), (0.16, 1.4, 0.03), "vh_iron")
    return g


def bogie(g, xc, half=0.95, wheel_r=0.46, base=1.0):
    """A tender bogie's frame: side frames with axleboxes and a bolster."""
    for y in (-half, half):
        g.box((xc, y, wheel_r + 0.06), (base + 0.7, 0.08, 0.22), "vh_black")
        for x in (xc - base / 2, xc + base / 2):
            g.box((x, y, wheel_r), (0.26, 0.14, 0.26), "vh_iron")
        g.box((xc, y, wheel_r + 0.22), (0.7, 0.09, 0.08), "vh_iron")
    g.box((xc, 0, wheel_r + 0.24), (0.3, 2 * half, 0.14), "vh_black")


def heavy_tender():
    """A large tender on two bogies: a tall tank with a flared top and red lining, coal piled high behind coal rails."""
    g = C.Geo()
    tx0, tx1 = -3.7, 3.55
    g.box(((tx0 + tx1) / 2, 0, 1.05), (tx1 - tx0, 2.4, 0.16), "vh_black")
    for y in (-1.1, 1.1):
        g.box(((tx0 + tx1) / 2, y, 0.95), (tx1 - tx0, 0.08, 0.3), "vh_black")
    VH.buffers(g, -3.78, -1, beam_slot="vh_red", beam=(0.14, 2.5, 0.44))
    g.box((3.72, 0, 1.0), (0.1, 2.2, 0.36), "vh_red")
    g.box((3.86, 0, 0.92), (0.16, 0.08, 0.12), "vh_iron")
    bogie(g, (HV_TENDER_AXLES[0] + HV_TENDER_AXLES[1]) / 2)
    bogie(g, (HV_TENDER_AXLES[2] + HV_TENDER_AXLES[3]) / 2)
    zt0, zt1 = 1.13, 2.78
    g.box(((tx0 + tx1) / 2, 0, (zt0 + zt1) / 2), (tx1 - tx0, 2.6, zt1 - zt0), P)
    for s in (-1, 1):
        a = [(tx0, s * 1.3, zt1), (tx1, s * 1.3, zt1), (tx1, s * 1.39, zt1 + 0.2), (tx0, s * 1.39, zt1 + 0.2)]
        g.poly(a[::-1] if s > 0 else a, P)
        b = [(tx0, s * 1.28, zt1), (tx1, s * 1.28, zt1), (tx1, s * 1.37, zt1 + 0.2), (tx0, s * 1.37, zt1 + 0.2)]
        g.poly(b if s > 0 else b[::-1], "vh_black")
        red_lining(g, tx0 + 0.12, tx1 - 0.12, zt0 + 0.1, zt1 - 0.1, s * 1.3, side=s)
        for x in (tx0 + 0.06, tx1 - 0.06):
            g.cylinder((x, s * 1.34, zt0 + 0.1), (x, s * 1.34, zt1 + 0.1), 0.017, "vh_iron", n=6)
        for x in np.arange(0.4, tx1 - 0.1, 0.75):                                 # coal rails
            g.box((x, s * 1.37, zt1 + 0.42), (0.035, 0.035, 0.44), "vh_black")
        for z in (zt1 + 0.38, zt1 + 0.6):
            g.cylinder((0.4, s * 1.37, z), (tx1 - 0.05, s * 1.37, z), 0.018, "vh_black", n=6)
    g.box((tx0 + 0.02, 0, zt1 + 0.1), (0.04, 2.6, 0.2), P)
    g.box((tx1 - 0.02, 0, zt1 + 0.1), (0.04, 2.6, 0.2), P)
    coal(g, 0.5, tx1 - 0.2, -1.25, 1.25, zt1, 0.55, seed=33, nx=16, ny=12)
    g.box(((tx0 + 0.5) / 2, 0, zt1 + 0.04), (0.5 - tx0, 2.5, 0.08), "vh_black")
    g.cylinder((tx0 + 0.7, 0.0, zt1 + 0.08), (tx0 + 0.7, 0.0, zt1 + 0.32), 0.24, "vh_black", n=16)
    for y in (-0.8, 0.8):
        g.box((tx1 - 0.12, y, zt1 + 0.12), (0.16, 0.55, 0.26), "vh_black")
    g.box((tx0 + 0.08, 0.0, 1.35), (0.16, 0.2, 0.24), "vh_black")
    g.box((tx0 + 0.0, 0.0, 1.35), (0.01, 0.12, 0.12), "vh_red")
    return g


def rod(axles, origin_axle, deep=False):
    """One side's coupling rod over the crank pins, origin on `origin_axle`'s pin: polished, brass-capped bosses."""
    g = C.Geo()
    xs = [a - origin_axle for a in axles]
    x0, x1 = min(xs) - 0.13, max(xs) + 0.13
    g.box(((x0 + x1) / 2, 0.01, 0), (x1 - x0, 0.05, 0.12 if deep else 0.1), "vh_rod")
    for x in xs:
        g.cylinder((x, -0.03, 0), (x, 0.06, 0), 0.1, "vh_rod", n=14)
        g.cylinder((x, 0.06, 0), (x, 0.1, 0), 0.06, "vh_brass", n=10)
    return g


ORIGIN = "the middle of the vehicle on the rail top (0.535 m above the formation); +X front"


def rod_meta(mesh, axle, r):
    return {"mesh": mesh, "middle_axle_x": axle, "note": "middle_axle_x is the axle under the rod's origin", "side_y": 1.0, "crank_radius": VH.CRANK_R, "crank_at_rest_deg": {"+Y": 90, "-Y": 0},
            "place": f"as the goods engine's rod: ({axle} + R sin(a0 + t), +-1.0, {r} + R cos(a0 + t)) for wheel turn t; the -Y rod is the same mesh turned "
                     "180 degrees about Z"}


def export_all():
    ex = express_engine()
    check_size(ex, "veh_express_engine")
    C.export_asset(ex.to_object("veh_express_engine"), "veh_express_engine", {
        "origin": ORIGIN, "length_over_buffers_m": 8.0, "axles_x": EX_DRIVERS + EX_BOGIE,
        "wheelsets": [{"mesh": "veh_wheelset_express", "x": x, "radius": EX_R} for x in EX_DRIVERS]
        + [{"mesh": "veh_wheelset_small", "x": x, "radius": VH.WAGON_WHEEL_R} for x in EX_BOGIE],
        "rods": rod_meta("veh_express_rod", EX_ROD_AXLE, EX_R), "cylinders": "inside: no connecting rod or crosshead",
        "chimney": list(EX_CHIMNEY), "tender": "veh_express_tender, right behind", "liveries": "eng_paint; meant to run in `maroon` (crimson lake)"})
    tn = express_tender()
    check_size(tn, "veh_express_tender")
    C.export_asset(tn.to_object("veh_express_tender"), "veh_express_tender", {
        "origin": ORIGIN, "length_over_buffers_m": 8.0, "axles_x": EX_TENDER_AXLES,
        "wheelsets": [{"mesh": "veh_wheelset_small", "x": x, "radius": VH.WAGON_WHEEL_R} for x in EX_TENDER_AXLES], "liveries": "eng_paint, as its engine"})
    ws = express_wheelset()
    C.export_asset(ws.to_object("veh_wheelset_express"), "veh_wheelset_express", {"origin": "on the axle, the axle along Y; turn about Y", "wheel_radius": EX_R})
    rd = rod(EX_DRIVERS, EX_ROD_AXLE)
    C.export_asset(rd.to_object("veh_express_rod"), "veh_express_rod", {
        "origin": f"on the leading driver's crank pin; place at ({EX_ROD_AXLE} + R sin(a), side y, {EX_R} + R cos(a)) in the engine's frame, no rotation",
        "pins_x": [round(a - EX_ROD_AXLE, 3) for a in EX_DRIVERS]})
    hv = heavy_engine()
    check_size(hv, "veh_heavy_engine")
    C.export_asset(hv.to_object("veh_heavy_engine"), "veh_heavy_engine", {
        "origin": ORIGIN, "length_over_buffers_m": 8.0, "axles_x": HV_COUPLED + HV_PONY,
        "wheelsets": [{"mesh": "veh_wheelset_heavy", "x": x, "radius": HV_R} for x in HV_COUPLED]
        + [{"mesh": "veh_wheelset_small", "x": x, "radius": VH.WAGON_WHEEL_R} for x in HV_PONY],
        "rods": rod_meta("veh_heavy_rod", HV_ROD_AXLE, HV_R),
        "cylinders": {"outside": True, "con_rod": "veh_con_rod (1.70 m), veh_crosshead, as the tank engine's", "main_axle_x": HV_ROD_AXLE, "axis_z": VH.CYL_Z,
                      "side_y": HV_CYL_Y},
        "chimney": list(HV_CHIMNEY), "tender": "veh_heavy_tender, right behind", "liveries": "eng_paint; meant to run in `black` (red lining is its own slot)"})
    ht = heavy_tender()
    check_size(ht, "veh_heavy_tender")
    C.export_asset(ht.to_object("veh_heavy_tender"), "veh_heavy_tender", {
        "origin": ORIGIN, "length_over_buffers_m": 8.0, "axles_x": HV_TENDER_AXLES,
        "wheelsets": [{"mesh": "veh_wheelset_small", "x": x, "radius": VH.WAGON_WHEEL_R} for x in HV_TENDER_AXLES], "liveries": "eng_paint, as its engine"})
    ws = VH.wheelset(HV_R, 12, "vh_red", counterweight=True)
    C.export_asset(ws.to_object("veh_wheelset_heavy"), "veh_wheelset_heavy", {"origin": "on the axle, the axle along Y; turn about Y", "wheel_radius": HV_R})
    rd = rod(HV_COUPLED, HV_ROD_AXLE, deep=True)
    C.export_asset(rd.to_object("veh_heavy_rod"), "veh_heavy_rod", {
        "origin": f"on the second (main) axle's crank pin; place at ({HV_ROD_AXLE} + R sin(a), side y, {HV_R} + R cos(a)) in the engine's frame, no rotation",
        "pins_x": [round(a - HV_ROD_AXLE, 3) for a in HV_COUPLED]})


# ------------------------------------------------------------------ review

def assemble(body_geo_fn, name, drivers, r, wheel_mesh, small_axles, rod_axle, rod_geo, x, y, phase=0.0, livery=None):
    import bpy
    cache = assemble.__dict__.setdefault("cache", {})
    if name not in cache:
        cache[name] = body_geo_fn().to_object("_" + name).data
        bpy.data.objects["_" + name].hide_render = True
    if wheel_mesh and wheel_mesh[0] not in cache:
        cache[wheel_mesh[0]] = wheel_mesh[1]().to_object("_" + wheel_mesh[0]).data
        bpy.data.objects["_" + wheel_mesh[0]].hide_render = True
    if "sm" not in cache:
        cache["sm"] = VH.wheelset(*VH.WHEELSETS["veh_wheelset_small"]).to_object("_wss").data
        bpy.data.objects["_wss"].hide_render = True
    body = bpy.data.objects.new(name, cache[name])
    obs = [body]
    for ax in drivers:
        w = bpy.data.objects.new("ws", cache[wheel_mesh[0]])
        w.parent, w.location, w.rotation_euler = body, (ax, 0, r), (0, phase, 0)
        obs.append(w)
    for ax in small_axles:
        w = bpy.data.objects.new("ws", cache["sm"])
        w.parent, w.location, w.rotation_euler = body, (ax, 0, VH.WAGON_WHEEL_R), (0, phase * (r or 0.46) / VH.WAGON_WHEEL_R, 0)
        obs.append(w)
    if rod_geo:
        rk = name + "_rod"
        if rk not in cache:
            cache[rk] = rod_geo().to_object("_" + rk).data
            bpy.data.objects["_" + rk].hide_render = True
        for side in (1, -1):
            rdo = bpy.data.objects.new("rod", cache[rk])
            a = VH.CRANK_A0[side] + phase
            rdo.parent, rdo.location = body, (rod_axle + VH.CRANK_R * math.sin(a), side * 1.0, r + VH.CRANK_R * math.cos(a))
            rdo.rotation_euler = (0, 0, 0 if side > 0 else math.pi)
            obs.append(rdo)
    body.location = (x, y, 0.535)
    if livery:
        mat = bpy.data.materials.get("eng_paint__" + livery)
        if mat is None:
            mat = C.material("eng_paint").copy()
            mat.name = "eng_paint__" + livery
            col = C.srgb(livery_rgb(livery)) + (1.0,)
            for n in mat.node_tree.nodes:
                if n.type == "MIX" and n.data_type == "RGBA":
                    n.inputs[6].default_value = col
        for i, s in enumerate(body.data.materials):
            if s and s.name == "eng_paint":
                body.material_slots[i].link = "OBJECT"
                body.material_slots[i].material = mat
    for o in obs:
        bpy.context.scene.collection.objects.link(o)
    return body


def livery_rgb(name):
    return {"maroon": (0.33, 0.10, 0.09), "black": (0.07, 0.07, 0.075), "blue": (0.15, 0.21, 0.33)}[name]


def review():
    import review as R
    C.clear_scene()
    R.ground(-3, -2, 7, 5, lambda px, py: 0)
    R.place(R.layout([[(x, .5) for x in range(-3, 4)], [(x, 1.5) for x in range(-3, 4)], [(x, 2.5) for x in range(-3, 4)]], lambda px, py: 0))
    exw = ("veh_wheelset_express", express_wheelset)
    hvw = ("veh_wheelset_heavy", lambda: VH.wheelset(HV_R, 12, "vh_red", counterweight=True))
    assemble(express_engine, "veh_express_engine", EX_DRIVERS, EX_R, exw, EX_BOGIE, EX_ROD_AXLE, lambda: rod(EX_DRIVERS, EX_ROD_AXLE), 12.0, 24.0, 0.6, "maroon")
    assemble(express_tender, "veh_express_tender", [], 0.46, None, EX_TENDER_AXLES, 0, None, 4.0, 24.0, 0.6, "maroon")
    for i in range(2):
        VH.assemble("veh_coach", -4.0 - 8.0 * i, 24.0, 0.0, phase=0.6).location.z = 0.535
    assemble(heavy_engine, "veh_heavy_engine", HV_COUPLED, HV_R, hvw, HV_PONY, HV_ROD_AXLE, lambda: rod(HV_COUPLED, HV_ROD_AXLE, True), 12.0, 40.0, 0.6, "black")
    assemble(heavy_tender, "veh_heavy_tender", [], 0.46, None, HV_TENDER_AXLES, 0, None, 4.0, 40.0, 0.6, "black")
    GE.assemble(12.0, 8.0, 0.0, phase=0.6)
    VH.assemble("veh_tank_engine", 2.0, 8.0, 0.0, phase=0.6).location.z = 0.535
    C.review_world()
    out = os.path.join(C.OUT, "age2")
    for name, tgt, w, yaw in (("eng_family", (6.0, 24.0, 1.5), 40.0, -30.0), ("express_close", (8.0, 24.0, 1.8), 18.0, -30.0),
                              ("heavy_close", (8.0, 40.0, 1.8), 18.0, -30.0), ("express_side", (8.0, 24.0, 1.8), 18.0, 0.0),
                              ("heavy_side", (8.0, 40.0, 1.8), 18.0, 0.0), ("eng_front", (10.0, 32.0, 1.8), 26.0, -150.0)):
        C.game_camera(tgt, w, yaw=yaw)
        C.render_still(os.path.join(out, name + ".jpg"), samples=64, label="s3-art")


if __name__ == "__main__":
    argv = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else []
    C.clear_scene()
    if not argv or "export" in argv:
        export_all()
    if "review" in argv:
        review()
