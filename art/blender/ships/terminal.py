"""The container terminal of about 1975: quay_container_1975_a (the mooring edge), container_apron_1975_a (the tile behind
it, under the cranes), container_stack_1975_a and _b (yard tiles of stacked containers), and the props
prop_straddle_carrier_1975_a, prop_light_mast_1975_a, prop_fence_palisade_a. Category building (tiles) and prop.

    tools/buildpc/bl.sh ships art/blender/ships/terminal.py [-- --only=container_stack_1975_a] [--noexport]
    blender -b --factory-startup --python art/blender/ships/terminal.py -- --local --only=quay_container_1975_a

Tiles: one tile each (8 x 8 m), origin at the tile's centre on the yard surface (z = 0), the water toward -Y. A terminal is
a row of quay tiles at the water, a row of apron tiles behind them (the cranes' landside rail is on the apron, at local
y = +3.4, so a crane's rails are 14 m apart: quay y -2.6 and apron +3.4 one tile further back), then stack tiles, then the
fence. The quay's wall reaches 9 m down for the deeper sea berth (water_z default -2.5, 1 to 3 m below the top).
"""
import math
import os
import sys

sys.path.append(os.path.dirname(os.path.abspath(__file__)))
import ww  # noqa: E402
import sk  # noqa: E402
import numpy as np  # noqa: E402
import rs  # noqa: E402
import standards as S  # noqa: E402

YEL, WHITE, DARK, GREY, CON = "m_ship_yellow", "m_ship_white", "m_ship_dark", "m_ship_grey", "m_stone_concrete_quay"
PAVE, LINE, LINE_Y = "m_paving_quay", "m_road_marking", "m_road_marking_yellow"
BOXES = ["m_box_red", "m_box_blue", "m_box_green", "m_box_grey", "m_box_orange", "m_box_white", "m_box_brown"]
BOX_W = [3, 3, 2, 3, 2, 2, 2]          # colour weights (red, blue, green, grey, orange, white, brown)
FACE_Y = -3.92
C20 = (6.06, 2.44, 2.59)                # a twenty-foot container: length, width, height

S.MATERIALS.setdefault("m_road_marking", (S._srgb(196, 192, 180), 0.75, 0.0))
S.MATERIALS.setdefault("m_road_marking_yellow", (S._srgb(196, 160, 50), 0.75, 0.0))
S.MATERIALS.setdefault("m_paving_quay", (S._srgb(140, 138, 130), 0.85, 0.0))


def mats():
    ww.init()
    for k in ("m_road_marking", "m_road_marking_yellow", "m_paving_quay"):
        rs.material(k)


def apron_slab(y0=-4.0, y1=4.0, seed=1):
    """Concrete slabs in 4 x 4 m bays with sunken joints, a little settled each; tone varies slab to slab."""
    rng = np.random.default_rng(seed)
    o = []
    for xa in (-4.0, 0.0):
        for ya in np.arange(y0, y1 - 0.01, 4.0):
            yb = min(ya + 4.0, y1)
            dz = float(rng.uniform(-0.012, 0.004))
            s = sk.box(xa + 0.012, xa + 3.988, ya + 0.012, yb - 0.012, -0.3, dz, PAVE, 0.006, "slab", "ground", grid=1.0)
            rs.set_tone(s, float(rng.uniform(0.0, 0.18)))
            o.append(s)
    o.append(sk.box(-4.0, 4.0, y0, y1, -0.32, -0.02, DARK, 0.0, "joint_fill", "ground", grid=0))
    return o


def marking(x0, y0, x1, y1, slot=LINE, name="marking"):
    return sk.box(min(x0, x1), max(x0, x1), min(y0, y1), max(y0, y1), -0.01, 0.008, slot, 0.002, name, "markings", grid=1.0)


def dashed(x0, y, x1, slot=LINE, dash=1.5, gap=1.0, w=0.12, name="dash"):
    o = []
    x = x0
    while x < x1:
        o.append(marking(x, y - w / 2, min(x + dash, x1), y + w / 2, slot, name))
        x += dash + gap
    return o


def crane_rail(y):
    """A crane rail set flush in a steel channel, with its cable trench cover beside it."""
    return [sk.box(-4.0, 4.0, y - 0.045, y + 0.045, -0.12, 0.012, "m_rail_trim", 0.004, "crane_rail", "rails", grid=2.0),
            sk.box(-4.0, 4.0, y - 0.22, y + 0.22, -0.12, -0.004, "m_iron", 0.004, "rail_channel", "rails", grid=2.0),
            sk.box(-4.0, 4.0, y + 0.9, y + 1.5, -0.1, 0.004, "m_iron", 0.004, "cable_trench", "rails", grid=2.0)]


def quay_container():
    """The mooring edge: a deep concrete wall, a heavy cope beam with a yellow kerb, cone fenders on their panels, big
    bollards, the waterside crane rail, the apron behind."""
    o = []
    o.append(ww.sweep([(4.0, FACE_Y), (-4.0, FACE_Y)], [(1.4, -9.0), (0.0, -9.0), (0.0, -0.6), (1.4, -0.6)], CON, name="wall", part="walls", slots=[CON] * 4))
    o.append(sk.box(-4.0, 4.0, FACE_Y - 0.15, FACE_Y + 1.6, -0.6, 0.0, CON, 0.04, "cope", "walls", grid=1.0))
    o.append(sk.box(-4.0, 4.0, FACE_Y - 0.15, FACE_Y + 0.35, 0.0, 0.2, YEL, 0.03, "kerb", "walls", grid=1.0))
    for k, x in enumerate((-3.95, 3.95)):
        pass
    o += apron_slab(FACE_Y + 1.6, 4.0, seed=3)
    o += crane_rail(-2.6)
    # one cone fender at the tile's middle: a steel panel faced with UHMW pads on a rubber cone, hung on chains
    zf = -1.6
    o.append(rs.revolve([(0, 0.0), (0.9, 0.0), (0.9, 0.12), (0.65, 0.95), (0.7, 1.05), (0, 1.05)], "Y", (0.0, FACE_Y - 0.0, zf), 24, "nosnow_rubber", "cone", "fenders"))
    from mathutils import Matrix
    o[-1].data.transform(Matrix.Translation((0, 0, 0)))
    for ob_ in o[-1:]:
        ob_.data.transform(Matrix.Translation((0.0, 0.0, 0.0)))
    cone = o.pop()
    cone.data.transform(Matrix.Translation((0.0, -FACE_Y, -zf)))
    cone.data.transform(Matrix.Scale(-1, 4, (0, 1, 0)))
    cone.data.flip_normals()
    cone.data.transform(Matrix.Translation((0.0, FACE_Y, zf)))
    o.append(cone)
    o.append(sk.box(-1.4, 1.4, FACE_Y - 1.35, FACE_Y - 1.05, zf - 1.3, zf + 1.3, YEL, 0.04, "fender_panel", "fenders", grid=0))
    for k in range(4):
        z = zf - 1.05 + k * 0.7
        o.append(sk.box(-1.3, 1.3, FACE_Y - 1.4, FACE_Y - 1.35, z, z + 0.5, DARK, 0.01, "fender_pad", "fenders", grid=0))
    for dx in (-1.1, 1.1):
        o.append(rs.tube([(dx, FACE_Y + 0.1, -0.05), (dx, FACE_Y - 1.2, zf + 1.25)], 0.03, "m_iron", 4, name="fender_chain", part="fenders"))
    # a big bollard (tee head) near each end of the tile, the mooring rope eye in the cope
    for x in (-2.8, 2.8):
        o.append(rs.revolve([(0, 0), (0.45, 0), (0.45, 0.08), (0.3, 0.14), (0.26, 0.55), (0.32, 0.62), (0.0, 0.66)], "Z", (x, FACE_Y + 0.9, 0.2), 18, "m_iron_paint", "bollard",
                            "fittings"))
        o.append(sk.box(x - 0.55, x + 0.55, FACE_Y + 0.8, FACE_Y + 1.0, 0.62, 0.78, "m_iron_paint", 0.03, "bollard_horns", "fittings", grid=0))
    # a ladder recess and a lifebuoy post
    for z in np.arange(-3.6, 0.0, 0.3):
        o.append(rs.tube([(-1.9, FACE_Y + 0.02, z), (-1.9, FACE_Y - 0.12, z), (-1.5, FACE_Y - 0.12, z), (-1.5, FACE_Y + 0.02, z)], 0.016, "m_iron", 5, name="rung", part="ladder"))
    o.append(sk.box(3.3, 3.42, FACE_Y + 1.25, FACE_Y + 1.37, 0.0, 1.3, YEL, 0.01, "buoy_post", "fittings", grid=0))
    o += sk.lifebuoy(3.36, FACE_Y + 1.42, 0.95, side=1) if False else []
    o.append(rs.revolve([(0.24, -0.05), (0.33, -0.05), (0.35, 0.0), (0.33, 0.05), (0.24, 0.05), (0.22, 0.0), (0.24, -0.05)], "Y", (3.36, FACE_Y + 1.42, 0.95), 18, "m_ship_red",
                        "lifebuoy", "fittings"))
    o += dashed(-4.0, FACE_Y + 2.2, 4.0, LINE_Y, dash=8.0, gap=0.0, w=0.15, name="safety_line")
    anchors = {"berth_centre": [0.0, FACE_Y, -2.5], "crane_0": [0.0, 0.0, 0.0], "pile_0": [-2.0, 1.5, 0.0]}
    info = dict(water=dict(water_z=-2.5, water_z_range=[-3.0, -1.0], water_edge_y=FACE_Y, wall_bottom_z=-9.0, wet_slots=[]), water_edge_y=FACE_Y, water_z=-2.5,
                module="quay", era=1970, crane_rails_y=[-2.6], behind="container_apron_1975_a")
    return o, anchors, info, "Container quay of about 1975: the mooring edge of a container berth"


def apron():
    o = apron_slab(-4.0, 4.0, seed=5)
    o += crane_rail(3.4)
    # lanes: the trucking lanes between the crane legs, a hatch-cover parking box, the yellow walkway
    o += dashed(-4.0, -2.0, 4.0, LINE, name="lane")
    o += dashed(-4.0, 1.3, 4.0, LINE, name="lane")
    o.append(marking(-4.0, -3.8, 4.0, -3.68, LINE_Y, "edge_line"))
    o.append(marking(-4.0, 2.55, 4.0, 2.67, LINE_Y, "rail_line"))
    for x in (-3.5, 3.5):
        o.append(marking(x - 0.06, -0.4, x + 0.06, 0.9, LINE, "bay_tick"))
    # lashing cages and a stack of hatch-cover pontoon's lashing bars: small things that make it a working place
    o.append(sk.box(-3.6, -2.6, 2.75, 3.25, 0.0, 1.0, "m_iron", 0.01, "lashing_cage", "clutter", grid=0))
    for k in range(6):
        o.append(rs.tube([(-3.55 + 0.17 * k, 2.8, 0.05), (-3.55 + 0.17 * k, 3.2, 0.95)], 0.012, "m_iron", 4, name="lashing_bar", part="clutter"))
    anchors = {"crane_rail": [0.0, 3.4, 0.0], "lane_0": [0.0, -2.0, 0.0], "lane_1": [0.0, 1.3, 0.0]}
    info = dict(module="terminal", era=1970, crane_rails_y=[3.4], note="the tile behind a container quay tile: the cranes' landside legs run on its rail")
    return o, anchors, info, "Container terminal apron of about 1975 (under the cranes)"


def container(x0, y0, z0, sl, rng, ribs=(True, True), doors=None, length=C20[0]):
    """A twenty-foot container along X: a box with its corner posts and castings, the roof's dents, corrugations on its
    long sides (as ribs, where they can be seen), the door end's locking bars (doors = -1 / +1: which end)."""
    L, W, H = length, C20[1], C20[2]
    o = [sk.box(x0, x0 + L, y0, y0 + W, z0, z0 + H, sl, 0.015, "box", "boxes", grid=0)]
    tone = float(rng.uniform(0.0, 0.25))
    for sy, show in ((-1, ribs[0]), (1, ribs[1])):
        if not show:
            continue
        yf = y0 if sy < 0 else y0 + W
        for x in np.arange(x0 + 0.25, x0 + L - 0.2, 0.28):
            o.append(sk.box(x - 0.06, x + 0.06, yf - 0.03 * (sy < 0), yf + 0.03 * (sy > 0), z0 + 0.15, z0 + H - 0.15, sl, 0.006, "rib", "boxes", grid=0))
    for (cx, cy) in ((x0, y0), (x0 + L, y0), (x0, y0 + W), (x0 + L, y0 + W)):
        o.append(sk.box(cx - 0.1, cx + 0.1, cy - 0.1, cy + 0.1, z0, z0 + H + 0.01, sl, 0.004, "post", "boxes", grid=0))
    if doors:
        xd = x0 + L if doors > 0 else x0
        for yb in np.linspace(y0 + 0.35, y0 + W - 0.35, 4):
            o.append(rs.tube([(xd + 0.03 * doors, yb, z0 + 0.12), (xd + 0.03 * doors, yb, z0 + H - 0.12)], 0.018, sl, 5, name="lock_bar", part="boxes"))
        o.append(sk.box(xd - 0.01 * (doors < 0), xd + 0.01 * (doors > 0) + 0.0, y0 + W / 2 - 0.01, y0 + W / 2 + 0.01, z0 + 0.1, z0 + H - 0.1, DARK, 0.002, "door_seam", "boxes",
                        grid=0))
    for p in o:
        rs.set_tone(p, tone)
    return o


def stack(seed):
    """Three rows of twenty-foot containers along X, one bay per tile, one to four high (some ground slots empty), the
    rows' outer faces ribbed, the bay's door ends alternating."""
    rng = np.random.default_rng(seed)
    o = apron_slab(-4.0, 4.0, seed=seed)
    rows = [-3.86, -1.22, 1.42]
    x0 = -C20[0] / 2
    for i, y0 in enumerate(rows):
        n = int(rng.choice([0, 1, 2, 2, 3, 3, 3, 4], p=[0.06, 0.1, 0.14, 0.14, 0.16, 0.16, 0.12, 0.12]))
        for t in range(n):
            sl = str(rng.choice(BOXES, p=np.array(BOX_W) / sum(BOX_W)))
            o += container(x0 + float(rng.uniform(-0.06, 0.06)), y0 + float(rng.uniform(-0.03, 0.03)), t * (C20[2] + 0.01), sl, rng, ribs=(i == 0 or True, i == 2 or True),
                           doors=1 if (seed + i + t) % 2 else -1)
        # ground slot markings and corner blocks
        o.append(marking(x0 - 0.2, y0 - 0.08, x0 + C20[0] + 0.2, y0 - 0.0, LINE, "slot_line"))
    o.append(marking(-4.0, -3.98, 4.0, -3.9, LINE_Y, "block_line"))
    anchors = {"stack_rows_y": [r + C20[1] / 2 for r in rows]}
    info = dict(module="terminal", era=1970, note="yard tile of stacked twenty-foot containers; variants _a and _b differ in heights and colours: mix them")
    return o, anchors, info, "Container yard tile of about 1975: stacked twenty-foot containers"


def straddle():
    """A straddle carrier of about 1975: two side frames on four wheels each, the cab high at the front corner, the engine
    house on top, the spreader hanging between the frames. Origin on the ground at its middle, front to -Y."""
    o = []
    H, Lh, Wh = 9.6, 4.6, 2.3       # height, half length, half width (outer)
    for sx in (-1, 1):
        x = sx * Wh
        o.append(sk.box(x - 0.25, x + 0.25, -Lh, Lh, 0.9, 1.5, YEL, 0.03, "sill", "frame", grid=0))
        for sy in (-1, 1):
            o.append(sk.box(x - 0.22, x + 0.22, sy * (Lh - 0.6) - 0.22, sy * (Lh - 0.6) + 0.22, 1.5, H - 0.4, YEL, 0.03, "leg", "frame", grid=0))
            for k, yw in enumerate((sy * (Lh - 0.2), sy * (Lh - 1.25))):
                o.append(rs.revolve([(0, -0.22), (0.62, -0.22), (0.66, -0.15), (0.66, 0.15), (0.62, 0.22), (0, 0.22)], "X", (x, yw, 0.66), 18, "nosnow_rubber", "tyre", "wheels"))
                o.append(rs.revolve([(0, -0.23), (0.32, -0.23), (0.32, 0.23), (0, 0.23)], "X", (x, yw, 0.66), 12, YEL, "hub", "wheels"))
        o.append(sk.box(x - 0.3, x + 0.3, -Lh + 0.2, Lh - 0.2, H - 0.8, H - 0.1, YEL, 0.03, "top_beam", "frame", grid=0))
        o.append(rs.bar([(x, -Lh + 0.8, 1.6), (x, Lh - 0.8, H - 0.9)], 0.18, 0.18, YEL, 0.01, "brace", "frame", up=(1, 0, 0)))
    for sy in (-1, 1):
        o.append(sk.box(-Wh, Wh, sy * (Lh - 0.6) - 0.3, sy * (Lh - 0.6) + 0.3, H - 0.9, H - 0.2, YEL, 0.03, "cross_beam", "frame", grid=0))
    o.append(sk.box(-1.8, 1.8, -1.0, 2.6, H - 0.2, H + 1.0, GREY, 0.04, "engine_house", "frame", grid=0))
    o.append(rs.revolve([(0, 0), (0.09, 0), (0.09, 0.9), (0, 0.9)], "Z", (1.2, 2.2, H + 1.0), 10, DARK, "exhaust", "frame"))
    o.append(sk.box(Wh - 0.1, Wh + 1.3, -Lh - 0.2, -Lh + 1.5, H - 1.8, H + 0.6, WHITE, 0.04, "cab", "cab", grid=0))
    o += sk.window_row_y(-Lh - 0.2, Wh, Wh + 1.2, H - 1.0, H + 0.4, 1, toward=-1, frame=WHITE, gap=0.0, r=0.04, name="cab_win")
    o += sk.window_row(Wh + 1.3, -Lh, -Lh + 1.3, H - 1.0, H + 0.4, 1, side=1, frame=WHITE, gap=0.0, r=0.04, name="cab_win_s")
    o.append(sk.box(-1.9, 1.9, -3.1, 3.1, 3.4, 3.8, YEL, 0.02, "spreader", "spreader", grid=0))
    for (dx, dy) in ((-1.5, -2.6), (1.5, -2.6), (-1.5, 2.6), (1.5, 2.6)):
        o.append(rs.tube([(dx, dy, 3.8), (dx * 1.1, dy * 1.05, H - 0.9)], 0.02, "m_iron", 4, name="rope", part="spreader"))
    o.append(rs.revolve([(0, 0), (0.12, 0), (0.12, 0.18), (0, 0.22)], "Z", (Wh + 0.7, -Lh + 0.6, H + 0.6), 10, "emit_nav_white", "beacon", "cab"))
    return o, "Straddle carrier of about 1975 (stands; the engine may drive it along the terminal lanes)"


def light_mast():
    o = [rs.revolve([(0, -0.05), (0.65, -0.05), (0.6, 0.35), (0.3, 0.45), (0.28, 3.0), (0.16, 27.0), (0, 27.0)], "Z", (0, 0, 0), 14, GREY, "mast", "mast")]
    o.append(sk.box(-1.8, 1.8, -0.9, 0.9, 27.0, 27.25, DARK, 0.01, "headframe", "head"))
    for k in range(6):
        x = -1.5 + k * 0.6
        o.append(sk.box(x - 0.24, x + 0.24, -0.95, -0.5, 26.4, 26.95, GREY, 0.02, "flood", "head", grid=0))
        o.append(sk.box(x - 0.2, x + 0.2, -0.97, -0.94, 26.45, 26.9, "glass_ship", 0.005, "flood_lens", "head", grid=0))
    for z in np.arange(1.0, 26.5, 0.35):
        o.append(rs.tube([(0.2, 0.14, z), (0.32, 0.14, z), (0.32, -0.14, z), (0.2, -0.14, z)], 0.012, "m_iron", 4, name="rung", part="ladder"))
    o += sk.rail([(-1.8, 0.9, 27.25), (1.8, 0.9, 27.25), (1.8, -0.9, 27.25), (-1.8, -0.9, 27.25), (-1.8, 0.9, 27.25)], h=1.0, posts=1.2, r=0.02, slot=YEL, rows=2, name="head_rail")
    return o, "High-mast floodlight of a container terminal, 27 m"


def fence():
    """Eight metres of steel palisade along X, its posts and rails, the pales with triple points, galvanised and dusty."""
    o = []
    for x in (-4.0, -1.33, 1.33, 4.0):
        o.append(sk.box(x - 0.05, x + 0.05, -0.05, 0.05, -0.3, 2.5, "m_iron", 0.005, "post", "fence", grid=0))
    for z in (0.35, 2.05):
        o.append(sk.box(-4.0, 4.0, 0.05, 0.11, z - 0.025, z + 0.025, "m_iron", 0.003, "rail", "fence", grid=0))
    for x in np.arange(-3.92, 3.95, 0.155):
        V = []
        h = 2.4 + 0.03 * math.sin(x * 7.0)
        pts = [(x - 0.035, 0.11, 0.05), (x + 0.035, 0.11, 0.05)]
        o.append(sk.box(x - 0.035, x + 0.035, 0.11, 0.13, 0.05, h, "m_iron", 0.002, "pale", "fence", grid=0))
        o.append(rs.plate([(x - 0.035, h), (x + 0.035, h), (x + 0.025, h + 0.06), (x + 0.012, h + 0.03), (x, h + 0.09), (x - 0.012, h + 0.03), (x - 0.025, h + 0.06)], 0.02,
                          "m_iron", "+Y", 0.13, name="pale_tip", part="fence", chamfer=0.0, grid=0.0))
    return o, "Steel palisade fence, an 8 m run along X"


TILES = {"quay_container_1975_a": quay_container, "container_apron_1975_a": apron, "container_stack_1975_a": lambda: stack(11), "container_stack_1975_b": lambda: stack(27)}
PROPS = {"prop_straddle_carrier_1975_a": (straddle, "building"), "prop_light_mast_1975_a": (light_mast, "building"), "prop_fence_palisade_a": (fence, "prop")}


def build(args):
    only = str(args.get("only", "")).split(",") if args.get("only") else list(TILES) + list(PROPS)
    import surf
    for k, tex in (("m_paving_quay", "concrete_quay"), ("m_road_marking", "concrete_quay"), ("m_road_marking_yellow", "concrete_quay")):
        if surf.find(tex)[0]:
            surf.SURFACES[k] = (tex, 0.4, 0.5, 0.6, False)
    for aid in only:
        mats()
        if aid in TILES:
            objs, anchors, info, what = TILES[aid]()
            ob = sk.finish([p for p in objs if p is not None], aid)
            if aid.startswith("quay"):
                ww.apply_story([ob], ww.tide_story(-2.5, -1.9, seed=7))
            if args.get("local") or sk.LOCAL:
                sk.local_shot(aid, [ob], views=str(args.get("views", "q")).split(","))
                continue
            ww.export_building(aid, ob, info=info, notes=what + ". One tile, origin at its centre on the yard surface, water toward -Y.", anchors=anchors, footprint=(1, 1),
                               age=0.55, ground_z=0.0, dry=bool(args.get("noexport")))
        else:
            fn, cat = PROPS[aid]
            objs, what = fn()
            ob = sk.finish([p for p in objs if p is not None], aid)
            if args.get("local") or sk.LOCAL:
                sk.local_shot(aid, [ob], views=["q"])
                continue
            import kit
            from ttd import wb
            kit.weather(ob, {}, [], None, strength=0.55, floor=0.5, samples=16)
            if not args.get("noexport"):
                wb.export_asset(ob, aid, cat, footprint_tiles=None, ground=False, notes=what + ". Origin on the ground at its middle.", extra={"age": 0.55, "module": "terminal"},
                                vertex_color="ACTIVE")


if __name__ == "__main__":
    build(sk.ARGS)
