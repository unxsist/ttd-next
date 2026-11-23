"""The goods engine of the first age (step 2b, the notes of step 2b-assets section 5): an eight-coupled engine with inside
cylinders and its tender, one rigid vehicle of 8 m over buffers like every other, as wide and high as the rules allow.
In the family of the tank and the tender engine (vehicles.py): the same painted slot (eng_paint, so the liveries apply),
lining, brass and copper; told apart by its bulk: a fat boiler pitched high, a square-shouldered firebox, two domes, a
short chimney, a wide cab, eight small wheels in a row under a straight high footplate.

Origin as every vehicle: the middle of the vehicle on the rail top, +X front. Wheelsets and rods are their own meshes.
Usage: bl.sh <label> art/blender/tiles/goods_engine.py [export] [review]
"""
import math
import os
import sys

import numpy as np

sys.path.append(os.path.dirname(os.path.abspath(__file__)))
import common as C  # noqa: E402
import vehicles as VH  # noqa: E402

GOODS_AXLES = [2.66, 1.44, 0.22, -1.00]        # the coupled wheels (veh_wheelset_goods); the rod's origin on the third
GOODS_WHEEL_R = 0.56
GOODS_TENDER_AXLES = [-2.30, -3.30]            # veh_wheelset_small
ROD_AXLE = GOODS_AXLES[2]
CHIMNEY = (3.05, 0.0, 3.98)


def firebox(g, x0, x1, half, z0, z1, cham, slot):
    """A square-shouldered (Belpaire) firebox: an eight-sided section along X."""
    sec = [(half, z0), (half, z1 - cham), (half - cham, z1), (-half + cham, z1), (-half, z1 - cham), (-half, z0)]
    ring = lambda x: [np.array([x, y, z]) for y, z in sec]
    g.prism(ring(x0), ring(x1), slot)


def goods_engine():
    g = C.Geo()
    P = "eng_paint"
    zf = 1.40                      # the top of the footplate: straight and high over the small wheels
    bz, br = 2.48, 0.84            # the boiler's centre and radius
    lining = VH.lining
    # frames (deep, since the wheels are small), footplate, valance, buffer beam, lamp and irons
    # red frames and red wheels under the green: what tells this engine from the other two at any distance
    for y in (-0.62, 0.62):
        g.box((1.0, y, 0.82), (5.7, 0.05, 0.98), "vh_red")
    # narrow along the boiler (2.34 m), so the game camera, looking down, still sees the eight wheels and their rod
    fw = 1.17
    g.box((1.5, 0, zf - 0.03), (4.6, 2 * fw, 0.06), "vh_black")
    g.box((-1.42, 0, zf - 0.03), (1.26, 2.7, 0.06), "vh_black")                 # under the cab: full width
    for y in (-fw + 0.015, fw - 0.015):
        g.box((1.5, y, zf - 0.13), (4.5, 0.03, 0.22), P)
        g.box((1.5, y + math.copysign(0.017, y), zf - 0.2), (4.5, 0.012, 0.035), "vh_lining")
    for y in (-1.335, 1.335):
        g.box((-1.42, y, zf - 0.13), (1.2, 0.03, 0.22), P)
    VH.buffers(g, 3.78, 1, beam_slot="vh_red", beam=(0.14, 2.6, 0.52))
    g.box((3.66, 0.0, zf + 0.13), (0.16, 0.22, 0.26), "vh_black")
    g.box((3.75, 0.0, zf + 0.13), (0.01, 0.13, 0.13), "vh_lamp")
    for y in (-0.85, 0.85):
        g.box((3.68, y, zf + 0.1), (0.05, 0.05, 0.2), "vh_iron")
    # under the footplate: springs and hangers over each coupled axle, brake blocks, sand pipes; steps at the front
    for x in GOODS_AXLES:
        for y in (-0.72, 0.72):
            g.box((x, y, 1.24), (0.9, 0.07, 0.05), "vh_iron")
            g.box((x, y, 1.19), (0.66, 0.07, 0.04), "vh_iron")
            g.box((x, y, 1.14), (0.4, 0.07, 0.04), "vh_iron")
            g.box((x + 0.62, y * 1.1, 0.62), (0.07, 0.1, 0.34), "vh_wood")
    for s in (-1, 1):
        g.box((3.4, s * 1.2, 0.95), (0.3, 0.2, 0.03), "vh_black")
        g.box((3.4, s * 1.2, 0.6), (0.3, 0.2, 0.03), "vh_black")
        g.box((3.4, s * 1.29, 0.95), (0.03, 0.03, 0.78), "vh_black")
    # the smokebox on its saddle, the door with hinges and a dart, a brass ring
    g.box((2.95, 0, 1.62), (0.86, 1.2, 0.5), "vh_black")
    g.lathe([(br + 0.05, 2.5), (br + 0.05, 3.33)], "vh_black", axis="x", center=(0, 0, bz), n=32, cap0=True, cap1=False)
    g.lathe([(br + 0.05, 3.33), (br, 3.36), (br - 0.1, 3.41), (0.55, 3.46), (0.0, 3.49)], "vh_black", axis="x", center=(0, 0, bz), n=32, cap0=False, cap1=False)
    g.lathe([(0.64, 3.345), (0.64, 3.375)], "vh_brass", axis="x", center=(0, 0, bz), n=32, cap0=False, cap1=False)
    for dz in (-0.32, 0.32):
        g.box((3.44, 0.2, bz + dz), (0.04, 0.62, 0.05), "vh_iron")
    g.cylinder((3.47, 0, bz), (3.55, 0, bz), 0.055, "vh_iron", n=8)
    g.box((3.56, 0, bz), (0.03, 0.04, 0.34), "vh_iron")
    # the boiler with brass bands, handrails on knobs
    g.lathe([(br, -0.2), (br, 2.5)], P, axis="x", center=(0, 0, bz), n=32, cap0=False, cap1=False)
    for x in (0.2, 0.85, 1.75, 2.46):
        g.lathe([(br + 0.014, x - 0.04), (br + 0.014, x + 0.04)], "vh_brass", axis="x", center=(0, 0, bz), n=32, cap0=False, cap1=False)
    for y in (-0.83, 0.83):
        g.cylinder((-0.9, y, bz + 0.42), (3.3, y, bz + 0.42), 0.017, "vh_brass", n=6)
        for x in (-0.4, 0.5, 1.5, 2.4, 3.2):
            g.box((x, y * 0.985, bz + 0.41), (0.02, 0.07, 0.06), "vh_iron")
    # under the boiler between the frames: the inside motion's cover, so no daylight shows where a heavy engine is solid
    g.box((1.2, 0, 1.56), (3.2, 1.1, 0.3), "vh_black")
    # the firebox: square-shouldered, a brass band where it meets the boiler, washout plugs, safety valves, a whistle
    firebox(g, -0.95, -0.2, 0.93, zf, bz + br + 0.07, 0.28, P)
    g.lathe([(br + 0.085, -0.22), (br + 0.085, -0.17)], "vh_brass", axis="x", center=(0, 0, bz), n=32, cap0=False, cap1=False)
    for x in (-0.75, -0.45):
        for y in (-0.94, 0.94):
            g.box((x, y, 2.2), (0.09, 0.02, 0.09), "vh_brass")
    for y in (-0.2, 0.2):
        g.lathe([(0.1, bz + br + 0.07), (0.085, bz + br + 0.3), (0.12, bz + br + 0.34), (0.0, bz + br + 0.38)], "vh_brass", axis="z", center=(-0.55, y, 0), n=12,
                cap0=False, cap1=False)
    g.cylinder((-0.82, -0.35, bz + br + 0.07), (-0.82, -0.35, bz + br + 0.42), 0.04, "vh_brass", n=8)
    # the short chimney with its copper cap, the big brass dome, the painted sand dome ahead of it
    cx = CHIMNEY[0]
    g.lathe([(0.36, bz + br - 0.02), (0.27, bz + br + 0.14), (0.25, bz + br + 0.42), (0.27, bz + br + 0.5)], "vh_black", axis="z", center=(cx, 0, 0), n=24,
            cap0=False, cap1=False)
    g.lathe([(0.27, bz + br + 0.5), (0.33, bz + br + 0.58), (0.33, CHIMNEY[2] - 0.01), (0.2, CHIMNEY[2]), (0.0, CHIMNEY[2])], "vh_copper", axis="z",
            center=(cx, 0, 0), n=24, cap0=False, cap1=False)
    g.lathe([(0.55, bz + 0.62), (0.53, bz + 0.86), (0.5, bz + 1.0), (0.44, bz + 1.16), (0.33, bz + 1.3), (0.18, bz + 1.4), (0.0, bz + 1.44)], "vh_brass", axis="z",
            center=(0.85, 0, 0), n=24, cap0=False, cap1=False)
    g.lathe([(0.42, bz + 0.7), (0.4, bz + 0.9), (0.36, bz + 1.06), (0.26, bz + 1.2), (0.0, bz + 1.26)], P, axis="z", center=(2.0, 0, 0), n=20, cap0=False,
            cap1=False)
    g.cylinder((2.0, 0, bz + 1.24), (2.0, 0, bz + 1.32), 0.1, "vh_brass", n=10)
    for s in (-1, 1):                                                  # sand pipes from the sand dome down to the rails
        g.cylinder((2.0, s * 0.4, bz + 0.72), (2.0, s * 0.86, bz + 0.1), 0.03, "vh_iron", n=6)
        g.cylinder((2.0, s * 0.86, bz + 0.1), (2.05, s * 0.86, zf), 0.03, "vh_iron", n=6)
    # tool boxes on the footplate beside the smokebox, a jack
    for s in (-1, 1):
        g.box((2.4, s * 0.97, zf + 0.17), (0.7, 0.34, 0.34), P)
        g.box((2.4, s * 0.97, zf + 0.355), (0.72, 0.36, 0.03), "vh_black")
        g.box((2.4, s * 0.97, zf + 0.375), (0.3, 0.14, 0.02), "vh_brass")
        # sandboxes on the footplate over the second and third wheels, brass lids
        for x in (1.44, 0.22):
            g.box((x, s * 0.99, zf + 0.15), (0.42, 0.3, 0.3), P)
            g.box((x, s * 0.99, zf + 0.31), (0.44, 0.32, 0.03), "vh_brass")
    # a feed pump on the left of the smokebox: a black barrel with a brass cap and its pipe
    g.cylinder((1.9, 1.0, zf), (1.9, 1.0, zf + 0.78), 0.1, "vh_black", n=10)
    g.cylinder((1.9, 1.0, zf + 0.78), (1.9, 1.0, zf + 0.9), 0.115, "vh_brass", n=10)
    g.cylinder((1.9, 1.0, zf + 0.5), (1.9, 0.72, bz - 0.3), 0.025, "vh_copper", n=6)
    # the reversing rod along the right side
    g.box((0.95, -0.9, zf + 0.62), (3.7, 0.03, 0.045), "vh_iron")
    # the cab: wide and tall, a spectacle plate with two round windows, side sheets with a cut-out and a side window,
    # a roof with rain strips reaching back over the tender's front
    cx0, cx1 = -1.95, -0.95
    zt = 3.52
    g.box((cx1 - 0.03, 0, (zf + zt) / 2), (0.06, 2.7, zt - zf), P)
    for y in (-0.98, 0.98):
        for rr, d, slot in ((0.21, 0.025, "vh_brass"), (0.17, 0.026, "vh_window")):
            g.lathe([(rr, 0.0), (rr, d)], slot, axis="x", center=(cx1, y, 3.12), n=16, cap0=False, cap1=True)
    for s in (-1, 1):
        y = s * 1.33
        g.box(((cx0 + cx1) / 2, y, (zf + 2.42) / 2), (cx1 - cx0, 0.05, 2.42 - zf), P)
        g.box((cx1 - 0.2, y, (2.42 + zt) / 2), (0.4, 0.05, zt - 2.42), P)
        g.box((cx0 + 0.07, y, (2.42 + zt) / 2), (0.14, 0.05, zt - 2.42), P)
        g.box(((cx0 + cx1) / 2, y, zt - 0.06), (cx1 - cx0, 0.05, 0.12), P)
        g.box(((cx0 + cx1) / 2, y + s * 0.03, 2.43), (cx1 - cx0, 0.03, 0.05), "vh_wood")
        g.box((cx1 - 0.2, y + s * 0.028, 3.0), (0.3, 0.012, 0.52), "vh_brass")                           # the side window in the front pillar
        g.box((cx1 - 0.2, y + s * 0.034, 3.0), (0.24, 0.006, 0.46), "vh_window")
        lining(g, cx0 + 0.06, cx1 - 0.06, zf + 0.08, 2.32, y, side=s)
        g.cylinder((cx0 + 0.2, y + s * 0.04, zf + 0.1), (cx0 + 0.2, y + s * 0.04, 2.7), 0.017, "vh_brass", n=6)
        g.box(((cx0 + cx1) / 2 + 0.05, y + s * 0.03, 1.95), (0.5, 0.012, 0.24), "vh_brass")              # the number plate
        g.box(((cx0 + cx1) / 2 + 0.05, y + s * 0.037, 1.95), (0.42, 0.004, 0.16), "vh_red")
        g.box((cx0 + 0.22, s * 1.26, 0.97), (0.34, 0.2, 0.03), "vh_black")                                 # steps
        g.box((cx0 + 0.22, s * 1.26, 0.6), (0.34, 0.2, 0.03), "vh_black")
        g.box((cx0 + 0.22, s * 1.35, 0.95), (0.03, 0.03, 0.78), "vh_black")
    VH.roof(g, cx0 - 0.45, cx1 + 0.08, 2.8, 0.34, 0.05, zt, "vh_black")
    for s in (-1, 1):
        g.box(((cx0 + cx1) / 2 - 0.2, s * 1.1, zt + 0.2), (cx1 - cx0 + 0.5, 0.03, 0.03), "vh_black")
    g.box((-1.22, 0, 2.3), (0.44, 1.6, 1.7), "vh_black")              # the backhead, seen through the cab's openings
    g.box(((cx0 + cx1) / 2, 0, zf + 0.02), (cx1 - cx0, 2.6, 0.04), "vh_wood")
    # the tender: frames, a tall tank with a flared top and lining, coal heaped high, tool boxes, the filler
    tx0, tx1 = -3.72, -2.05
    for y in (-0.95, 0.95):
        g.box(((tx0 + tx1) / 2, y, 0.8), (tx1 - tx0 + 0.1, 0.08, 0.5), "vh_red")
    g.box(((tx0 + tx1) / 2, 0, 1.14), (tx1 - tx0 + 0.1, 2.5, 0.08), "vh_black")
    VH.buffers(g, -3.75, -1, beam_slot="vh_red", beam=(0.14, 2.5, 0.44))
    VH.axle_guards(g, GOODS_TENDER_AXLES, z_top=1.05, half=0.98, wheel_r=VH.WAGON_WHEEL_R)
    zt0, zt1 = 1.18, 2.72
    g.box(((tx0 + tx1) / 2, 0, (zt0 + zt1) / 2), (tx1 - tx0, 2.46, zt1 - zt0), P)
    for s in (-1, 1):
        a = [(tx0, s * 1.23, zt1), (tx1, s * 1.23, zt1), (tx1, s * 1.37, zt1 + 0.26), (tx0, s * 1.37, zt1 + 0.26)]
        g.poly(a[::-1] if s > 0 else a, P)
        b = [(tx0, s * 1.21, zt1), (tx1, s * 1.21, zt1), (tx1, s * 1.35, zt1 + 0.26), (tx0, s * 1.35, zt1 + 0.26)]
        g.poly(b if s > 0 else b[::-1], "vh_black")
        g.cylinder((tx0, s * 1.37, zt1 + 0.26), (tx1, s * 1.37, zt1 + 0.26), 0.022, "vh_brass", n=6)
        lining(g, tx0 + 0.1, tx1 - 0.1, zt0 + 0.1, zt1 - 0.1, s * 1.23, side=s)
        g.cylinder((tx0 + 0.06, s * 1.27, zt0 + 0.1), (tx0 + 0.06, s * 1.27, zt1 + 0.1), 0.017, "vh_brass", n=6)
        g.cylinder((tx1 - 0.06, s * 1.27, zt0 + 0.1), (tx1 - 0.06, s * 1.27, zt1 + 0.1), 0.017, "vh_brass", n=6)
        g.box((tx0 + 0.2, s * 1.24, 0.95), (0.3, 0.16, 0.03), "vh_black")
    g.box((tx0 + 0.02, 0, zt1 + 0.14), (0.04, 2.46, 0.28), P)
    # coal rails above the flare: three rails on stanchions along both sides and the back, the top one brass
    for s in (-1, 1):
        for x in (tx0 + 0.05, tx0 + 0.6, tx0 + 1.15, tx1 - 0.05):
            g.box((x, s * 1.36, zt1 + 0.5), (0.035, 0.035, 0.5), "vh_black")
        for k, z in enumerate((zt1 + 0.42, zt1 + 0.58, zt1 + 0.74)):
            g.cylinder((tx0, s * 1.36, z), (tx1, s * 1.36, z), 0.018, "vh_brass" if k == 2 else "vh_black", n=6)
    for k, z in enumerate((zt1 + 0.42, zt1 + 0.58, zt1 + 0.74)):
        g.cylinder((tx0 + 0.02, -1.36, z), (tx0 + 0.02, 1.36, z), 0.018, "vh_brass" if k == 2 else "vh_black", n=6)
    VH.coal_heap(g, tx0 + 0.45, tx1, -1.2, 1.2, zt1, 0.5, seed=8, nx=12, ny=12)
    g.box((tx0 + 0.22, 0, zt1 + 0.05), (0.4, 2.36, 0.1), "vh_black")
    g.cylinder((tx0 + 0.22, 0.55, zt1 + 0.1), (tx0 + 0.22, 0.55, zt1 + 0.26), 0.17, "vh_black", n=14)
    for y in (-0.8, 0.8):
        g.box((tx1 - 0.05, y, zt1 + 0.13), (0.12, 0.55, 0.26), "vh_black")
    g.box((tx0 + 0.08, 0.0, zf + 0.12), (0.16, 0.2, 0.24), "vh_black")
    g.box((tx0 - 0.0, 0.0, zf + 0.12), (0.01, 0.12, 0.12), "vh_red")
    g.box((-2.0, 0, zf + 0.01), (0.22, 1.5, 0.03), "vh_iron")          # the fall plate
    return g


def goods_rod():
    """The coupling rod of one side over the four crank pins, origin on the third axle's pin: polished steel with
    brass-capped bosses, a little deeper than the small engines' rod, so the motion reads from the game camera."""
    g = C.Geo()
    xs = [a - ROD_AXLE for a in GOODS_AXLES]
    x0, x1 = min(xs) - 0.13, max(xs) + 0.13
    g.box(((x0 + x1) / 2, 0.01, 0), (x1 - x0, 0.05, 0.11), "vh_rod")
    for x in xs:
        g.cylinder((x, -0.03, 0), (x, 0.06, 0), 0.1, "vh_rod", n=14)
        g.cylinder((x, 0.06, 0), (x, 0.1, 0), 0.06, "vh_brass", n=10)
    return g


def check_size(g, name):
    v = np.array(g.v)
    lo, hi = v.min(0), v.max(0)
    size = hi - lo
    print(f"SIZE {name}: length {size[0]:.3f} width {size[1]:.3f} height {hi[2]:.3f}")
    assert size[0] <= 8.001 and size[1] <= 2.8 and hi[2] <= 4.0, f"{name} breaks the size rule"


def export_all():
    g = goods_engine()
    check_size(g, "veh_goods_engine")
    meta = {"origin": "the middle of the vehicle on the rail top (0.535 m above the formation); +X front", "length_over_buffers_m": 8.0,
            "axles_x": GOODS_AXLES + GOODS_TENDER_AXLES,
            "wheelsets": [{"mesh": "veh_wheelset_goods", "x": x, "radius": GOODS_WHEEL_R} for x in GOODS_AXLES]
            + [{"mesh": "veh_wheelset_small", "x": x, "radius": VH.WAGON_WHEEL_R} for x in GOODS_TENDER_AXLES],
            "rods": {"mesh": "veh_goods_rod", "middle_axle_x": ROD_AXLE, "side_y": 1.0, "crank_radius": VH.CRANK_R, "crank_at_rest_deg": {"+Y": 90, "-Y": 0},
                     "place": "as the tank engine's rod: (middle_axle_x + R sin(a0 + t), +-1.0, radius + R cos(a0 + t)) for wheel turn t; "
                              "the -Y rod is the same mesh turned 180 degrees about Z; inside cylinders, so no connecting rod or crosshead"},
            "chimney": list(CHIMNEY), "liveries": "eng_paint (MI_eng_paint, __black, __maroon, __blue), as the other engines"}
    C.export_asset(g.to_object("veh_goods_engine"), "veh_goods_engine", meta)
    ws = VH.wheelset(GOODS_WHEEL_R, 10, "vh_red", counterweight=True)
    C.export_asset(ws.to_object("veh_wheelset_goods"), "veh_wheelset_goods", {"origin": "on the axle, the axle along Y; turn about Y", "wheel_radius": GOODS_WHEEL_R})
    rod = goods_rod()
    C.export_asset(rod.to_object("veh_goods_rod"), "veh_goods_rod",
                   {"origin": "on the third axle's crank pin; place at (0.22 + R sin(a), side y, 0.56 + R cos(a)) in the engine's frame, no rotation",
                    "pins_x": [round(a - ROD_AXLE, 3) for a in GOODS_AXLES]})


def assemble(x, y, yaw, phase=0.0, z=0.535):
    """The engine in a review scene, as the game draws it: body, wheelsets, rods."""
    import bpy
    cache = assemble.__dict__.setdefault("cache", {})
    if "body" not in cache:
        cache["body"] = goods_engine().to_object("_goods").data
        cache["ws"] = VH.wheelset(GOODS_WHEEL_R, 10, "vh_red", counterweight=True).to_object("_wsg").data
        cache["sm"] = VH.wheelset(*VH.WHEELSETS["veh_wheelset_small"]).to_object("_wss").data
        cache["rod"] = goods_rod().to_object("_rodg").data
        for n in ("_goods", "_wsg", "_wss", "_rodg"):
            bpy.data.objects[n].hide_render = True
    body = bpy.data.objects.new("veh_goods_engine", cache["body"])
    obs = [body]
    for ax in GOODS_AXLES:
        w = bpy.data.objects.new("ws", cache["ws"])
        w.parent, w.location, w.rotation_euler = body, (ax, 0, GOODS_WHEEL_R), (0, phase, 0)
        obs.append(w)
    for ax in GOODS_TENDER_AXLES:
        w = bpy.data.objects.new("ws", cache["sm"])
        w.parent, w.location, w.rotation_euler = body, (ax, 0, VH.WAGON_WHEEL_R), (0, phase * GOODS_WHEEL_R / VH.WAGON_WHEEL_R, 0)
        obs.append(w)
    for side in (1, -1):
        rd = bpy.data.objects.new("rod", cache["rod"])
        a = VH.CRANK_A0[side] + phase
        rd.parent, rd.location = body, (ROD_AXLE + VH.CRANK_R * math.sin(a), side * 1.0, GOODS_WHEEL_R + VH.CRANK_R * math.cos(a))
        rd.rotation_euler = (0, 0, 0 if side > 0 else math.pi)
        obs.append(rd)
    body.location = (x, y, z)
    body.rotation_euler = (0, 0, yaw)
    for o in obs:
        bpy.context.scene.collection.objects.link(o)
    return body


def review():
    """The goods engine between the tender engine and the tank engine on a track, with a train behind it."""
    import review as R
    C.clear_scene()
    R.ground(-3, -2, 7, 5, lambda px, py: 0)
    R.place(R.layout([[(x, .5) for x in range(-3, 4)], [(x, 1.5) for x in range(-3, 4)]], lambda px, py: 0))
    assemble(12.0, 8.0, 0.0, phase=0.6)
    for i, k in enumerate(["veh_wagon_coal", "veh_wagon_coal", "veh_covered_van"]):
        VH.assemble(k, 4.0 - 8.0 * i, 8.0, 0.0, phase=0.6).location.z = 0.535
    VH.assemble("veh_tender_engine", 12.0, 24.0, 0.0, phase=0.6).location.z = 0.535
    VH.assemble("veh_tank_engine", 2.0, 24.0, 0.0, phase=0.6).location.z = 0.535
    VH.assemble("veh_coach", -6.0, 24.0, 0.0, phase=0.6).location.z = 0.535
    C.review_world()
    out = os.path.join(C.OUT, "age")
    for name, tgt, w, yaw in (("goods_close", (12.0, 8.0, 1.8), 13.0, -30.0), ("goods_front", (12.0, 8.0, 1.8), 13.0, -150.0), ("goods_family", (8.0, 16.0, 1.5), 30.0, -30.0), ("goods_side", (11.5, 8.0, 1.8), 11.5, 0.0),
                              ("goods_rear", (11.5, 8.0, 1.8), 11.5, 140.0), ("goods_train", (0.0, 12.0, 1.5), 64.0, -30.0)):
        C.game_camera(tgt, w, yaw=yaw)
        C.render_still(os.path.join(out, name + ".jpg"), samples=96, label="art-age")


if __name__ == "__main__":
    argv = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else []
    C.clear_scene()
    if not argv or "export" in argv:
        export_all()
    if "review" in argv:
        review()
