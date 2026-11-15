"""boatyard_a: the shipyard (ship depot) of docs/mechanics/15-water.md 4.5, category building, one tile.

    tools/buildpc/bl.sh ships art/blender/ships/boatyard.py [-- --noexport]
    blender -b --factory-startup --python art/blender/ships/boatyard.py -- --local

Origin on the yard's ground (z = 0) at the tile's centre, the water at -Y (the water stands 1.5 m below the yard by default,
sidecar `water_z`). The slipway runs down the -X half of the tile into the water (its lower end reaches 2.5 m beyond the tile's
front edge, under the water of the tile in front: the depot's entry). On it a wooden barge half built: its keel on the blocks,
stem and sternpost up, the frames standing, the lower strakes planked, shores holding it. Beside it the open-fronted timber
shed under a corrugated iron roof (its stove chimney: anchor `smoke`), the crab winch at the head of the slip with its hawser,
the steam box for bending planks, stacks of oak and elm boards, a sawhorse, ladders.
"""
import math
import os
import sys

sys.path.append(os.path.dirname(os.path.abspath(__file__)))
import ww  # noqa: E402
import sk  # noqa: E402
import numpy as np  # noqa: E402
import rs  # noqa: E402
from mathutils import Matrix  # noqa: E402

SLIP_X = -1.9
PAL_1850 = dict(ramp="m_ashlar", ways="m_timber_dark", frame="m_timber_oak", strake_a="m_timber_oak", strake_b="m_timber_dark", ribband="m_timber_dark",
                block="m_timber_dark", shore="m_timber_dark", post="m_timber_dark", board="m_timber_dark", roof="m_iron", ground="m_earth_bank", front="m_timber_pile",
                bench="m_timber_oak")
PAL_1960 = dict(ramp="m_stone_concrete_quay", ways="m_rail_trim", frame="m_ship_oxide", strake_a="m_ship_grey", strake_b="m_ship_oxide", ribband="m_ship_grey",
                block="m_timber_dark", shore="m_ship_yellow", post="m_ship_blue", board="m_ship_grey", roof="m_ship_grey", ground="m_paving_quay", front="m_iron",
                bench="m_ship_grey")
PAL = dict(PAL_1850)
MODERN = [False]
WATER_Z = -1.5


def slip_z(y):
    """The slip's top surface: level at the head, falling 1 in 6.5 to the water and beyond."""
    return 0.0 if y > 2.6 else -(2.6 - y) / 6.5


def slipway():
    o = []
    ys = [4.0, 2.6] + list(np.linspace(2.4, -6.5, 12))
    pts = [(SLIP_X, y) for y in ys]
    # the stone ramp under it (wet where the water covers it), then the two greased timber ground-ways on it
    V, F, FS = [], [], []
    for k, y in enumerate(ys):
        z = slip_z(y)
        V += [(SLIP_X - 2.0, y, z - 0.25), (SLIP_X + 2.0, y, z - 0.25), (SLIP_X + 2.0, y, z - 1.2), (SLIP_X - 2.0, y, z - 1.2)]
    for k in range(len(ys) - 1):
        a, b = 4 * k, 4 * (k + 1)
        zm = slip_z((ys[k] + ys[k + 1]) / 2)
        for j in range(4):
            j1 = (j + 1) % 4
            F.append((a + j, b + j, b + j1, a + j1))
            FS.append("m_ashlar_wet" if zm < WATER_Z + 0.1 else PAL["ramp"])
    F.append((0, 1, 2, 3))
    FS.append(PAL["ramp"])
    n = len(ys) - 1
    F.append((4 * n + 3, 4 * n + 2, 4 * n + 1, 4 * n))
    FS.append("m_ashlar_wet")
    ramp = rs.mesh("ramp", V, F, PAL["ramp"], "slip", True, FS)
    rs.recalc(ramp)
    o.append(ramp)
    for dx in (-0.9, 0.9):
        o.append(rs.bar([(SLIP_X + dx, y, slip_z(y) - 0.12) for y in ys], 0.3, 0.25, PAL["ways"], 0.01, "groundway", "slip", up=(0, 0, 1)))
    return o


def barge_frames():
    """The half-built barge: a Hull for its shape; keel, stem, sternpost, frames from its sections, the lower strakes planked."""
    L = 9.0
    H = sk.Hull(L, sheer=[(-4.5, 1.25), (0, 1.0), (4.5, 1.15)], keel=[(-4.5, 0.9), (-4.2, 0.1), (-3.6, 0.0), (3.6, 0.0), (4.3, 0.15), (4.5, 0.7)],
                bw=[(-4.5, 0.05), (-3.6, 0.8), (-2.2, 1.25), (2.2, 1.25), (3.6, 0.9), (4.5, 0.4)], bd=[(-4.5, 0.08), (-3.6, 0.95), (-2.2, 1.35), (2.2, 1.35), (3.6, 1.05), (4.5, 0.55)],
                full=[(-4.5, 1.6), (-2.5, 4.0), (2.5, 4.0), (4.5, 2.5)], flare=1.3, camber=0.0, boot=0.0, strakes=0.0, dish=0.0, step=0.2, bot_n=9, deck_n=3, top_dz=0.2)
    o = []
    G = PAL["frame"]
    # the keel, stem and sternpost
    o.append(sk.box(-0.08, 0.08, -4.2, 4.2, -0.18, 0.04, G, 0.01, "keel", "boat", grid=0))
    o.append(rs.bar([(0.0, -3.9, 0.0), (0.0, -4.4, 0.4), (0.0, -4.55, 1.3)], 0.14, 0.18, G, 0.01, "stem", "boat", up=(1, 0, 0)))
    o.append(rs.bar([(0.0, 4.1, 0.0), (0.0, 4.5, 0.7), (0.0, 4.55, 1.2)], 0.14, 0.18, G, 0.01, "sternpost", "boat", up=(1, 0, 0)))
    # frames: each a pair of sawn ribs following the section from the keel to the sheer, floors across
    for y in np.arange(-3.4, 3.6, 0.55):
        X, Z = H.section(y)
        pts = [(float(x), y, float(z)) for x, z in zip(X[:H.R_DECK + 1], Z[:H.R_DECK + 1])]
        for sgn in (1, -1):
            o.append(rs.bar([(sgn * (p[0] - 0.04), p[1], p[2]) for p in pts], 0.09, 0.11, G, 0.006, "frame", "boat", up=(0, 1, 0)))
        o.append(sk.box(-float(X[3]) + 0.05, float(X[3]) - 0.05, y - 0.05, y + 0.05, 0.03, 0.2, G, 0.006, "floor", "boat", grid=0))
    if MODERN[0]:
        # steel: the lower hull already plated, an open shell up to about half the depth, the frames standing above it
        Hs = sk.Hull(8.7, sheer=[(-4.35, 0.62), (0, 0.5), (4.35, 0.55)], keel=[(-4.35, 0.45), (-4.2, 0.1), (-3.6, 0.0), (3.6, 0.0), (4.3, 0.15), (4.35, 0.4)],
                     bw=[(-4.35, 0.05), (-3.6, 0.8), (-2.2, 1.25), (2.2, 1.25), (3.6, 0.9), (4.35, 0.45)], bd=[(-4.35, 0.07), (-3.6, 0.88), (-2.2, 1.3), (2.2, 1.3), (3.6, 0.98), (4.35, 0.5)],
                     full=[(-4.35, 1.6), (-2.5, 4.0), (2.5, 4.0), (4.35, 2.5)], flare=1.3, camber=0.0, boot=0.0, strakes=0.45, lap=0.006, dish=0.0, step=0.15, bot_n=9, deck_n=6,
                     top_dz=0.15, holds=[(-3.9, 4.0, 0.12, 0.02)])
        o.append(Hs.build(top="m_ship_oxide", deck="m_ship_grey", under="m_ship_oxide", boot="m_ship_oxide", name="shell"))
    for k, f in enumerate(() if MODERN[0] else (0.18, 0.3, 0.42, 0.54, 0.66)):
        for sgn in (1, -1):
            pts = []
            for y in np.linspace(-3.9 + 0.3 * k * 0.0, 4.0, 22):
                X, Z = H.section(y)
                i = f * H.R_WL + (1 - f) * 0
                idx = int(round(f * (H.R_WL + 2)))
                idx = min(max(idx, 1), H.R_DECK - 1)
                pts.append((sgn * float(X[idx]), float(y), float(Z[idx])))
            pl = rs.bar(pts, 0.035 if not MODERN[0] else 0.02, 0.2 if not MODERN[0] else 0.42, PAL["strake_a"] if k % 2 else PAL["strake_b"], 0.004, "strake", "boat", up=(sgn, 0, 1))
            if k == 4:
                rs.set_tone(pl, 0.1)
            o.append(pl)
    # the ribbands: two light battens round the frames where the planking will go, holding them fair
    for f in (0.85, 0.97):
        for sgn in (1, -1):
            pts = []
            for y in np.linspace(-4.0, 4.0, 18):
                X, Z = H.section(y)
                idx = min(H.R_DECK, int(round(f * H.R_DECK)))
                pts.append((sgn * (float(X[idx]) + 0.06), float(y), float(Z[idx])))
            o.append(rs.bar(pts, 0.04, 0.07, PAL["ribband"], 0.004, "ribband", "boat", up=(sgn, 0, 1)))
    return o


def yard():
    o = slipway()
    # the boat on its keel blocks, tilted down the slip
    ang = math.atan(1 / 6.5)
    yb = 0.6
    zb = slip_z(yb) + 0.55
    boat = barge_frames()
    M = Matrix.Translation((SLIP_X, yb, zb)) @ Matrix.Rotation(ang, 4, "X")
    for b in boat:
        b.data.transform(M)
    o += boat
    for y in np.arange(-3.0, 4.2, 1.2):
        yy = yb + y * math.cos(ang)
        o.append(sk.box(SLIP_X - 0.35, SLIP_X + 0.35, yy - 0.18, yy + 0.18, slip_z(yy) - 0.05, slip_z(yy) + 0.4 - y * math.sin(ang) * 0.0, PAL["block"], 0.01, "keel_block",
                        "slip", grid=0))
    for y in (-2.0, 0.5, 3.0):
        yy = yb + y
        for sgn in (1, -1):
            o.append(rs.tube([(SLIP_X + sgn * 2.1, yy, slip_z(yy) - 0.1), (SLIP_X + sgn * 1.3, yy, slip_z(yy) + 1.1)], 0.06, PAL["shore"], 6, name="shore", part="slip"))
    # the shed: posts, weatherboarded back and sides, an open front toward the slip and the water; a corrugated roof
    x0, x1, y0, y1 = 0.6, 3.9, -1.2, 4.6
    eave, ridge = 3.0, 4.3
    for (x, y) in ((x0, y0), (x1, y0), (x0, y1), (x1, y1), (x0, (y0 + y1) / 2), (x1, (y0 + y1) / 2)):
        o.append(sk.box(x - 0.1, x + 0.1, y - 0.1, y + 0.1, -0.05, eave, PAL["post"], 0.01, "post", "shed", grid=0))
    for (a, b, side) in (((x0, y1), (x1, y1), "back"), ((x1, y0), (x1, y1), "side")):
        for z in np.arange(0.1, eave, 0.22):
            if side == "back":
                o.append(sk.box(a[0], b[0], y1 - 0.02 - 0.012 * ((z * 10) % 2), y1 + 0.02, z, z + 0.24, PAL["board"], 0.004, "board", "shed", grid=0))
            else:
                o.append(sk.box(x1 - 0.02 - 0.012 * ((z * 10) % 2), x1 + 0.02, y0, y1, z, z + 0.24, PAL["board"], 0.004, "board", "shed", grid=0))
    # corrugated roof sheets: a slab per side with a sine profile across
    for sgn in (1, -1):
        V, F = [], []
        xs = np.linspace(0, 1, 34)
        for yy in (y0 - 0.3, y1 + 0.3):
            for t in xs:
                xa = (x0 + x1) / 2 + sgn * ((x1 - x0) / 2 + 0.3) * t
                z = ridge + (eave - 0.15 - ridge) * t + 0.025 * math.sin(t * 34 * math.pi)
                V.append((xa, yy, z))
        n = len(xs)
        for i in range(n - 1):
            F.append((i, i + 1, n + i + 1, n + i) if sgn > 0 else (i, n + i, n + i + 1, i + 1))
        sh = rs.mesh("roof_sheet", V, F, PAL["roof"], "shed", True)
        o.append(sh)
        V2 = [(v[0], v[1], v[2] - 0.02) for v in V]
        F2 = [tuple(reversed(f)) for f in F]
        o.append(rs.mesh("roof_under", V2, F2, PAL["roof"], "shed", True))
    if not MODERN[0]:
        o.append(rs.revolve([(0, 0), (0.12, 0), (0.12, 1.3), (0.18, 1.32), (0, 1.45)], "Z", (3.2, 3.8, ridge - 0.4), 12, "m_iron_paint", "stove_pipe", "shed"))
    else:
        o.append(rs.revolve([(0, 0), (0.25, 0), (0.25, 0.4), (0.35, 0.45), (0, 0.6)], "Z", (2.25, 2.0, ridge - 0.05), 14, "m_ship_grey", "roof_vent", "shed"))
    # inside the shed: the bench, the steam box on trestles, its boiler; outside: the timber stacks, a sawhorse, the crab winch
    o.append(sk.box(2.9, 3.7, 0.0, 3.6, 0.85, 0.95, PAL["bench"], 0.01, "bench", "shed", grid=0))
    for y in (0.2, 3.3):
        o.append(sk.box(3.0, 3.6, y - 0.05, y + 0.05, 0.0, 0.85, "m_timber_dark", 0.005, "bench_leg", "shed", grid=0))
    if not MODERN[0]:
        o.append(sk.box(1.0, 1.5, -1.0, 3.0, 0.9, 1.3, "m_timber_dark", 0.01, "steam_box", "shed", grid=0))
        for y in (-0.6, 2.6):
            o.append(sk.box(0.95, 1.55, y - 0.05, y + 0.05, 0.0, 0.9, "m_timber_dark", 0.005, "trestle", "shed", grid=0))
        o.append(rs.revolve([(0, 0), (0.3, 0), (0.3, 0.9), (0.2, 1.0), (0, 1.0)], "Z", (1.25, 3.7, 0.0), 14, "m_iron_paint", "boiler", "shed"))
        o.append(rs.tube([(1.25, 3.7, 1.0), (1.25, 3.0, 1.15)], 0.03, sk.IRON, 6, name="steam_pipe", part="shed"))
        for k in range(7):                                  # a stack of boards with spacers
            z = 0.12 + k * 0.08
            for xx in np.arange(-3.7, -0.9, 0.24):
                if xx > -1.0:
                    continue
                pass
        stack = []
        for k in range(6):
            z = 0.1 + k * 0.075
            for j in range(5):
                x = 1.0 + j * 0.27
                stack.append(sk.box(x, x + 0.25, -3.6, -1.7, z, z + 0.055, "m_timber_oak" if (j + k) % 3 else "m_timber_dark", 0.004, "board", "stack", grid=0))
            stack.append(sk.box(0.95, 2.4, -3.4, -3.3, z - 0.025, z, "m_timber_dark", 0.004, "sticker", "stack", grid=0))
            stack.append(sk.box(0.95, 2.4, -2.0, -1.9, z - 0.025, z, "m_timber_dark", 0.004, "sticker", "stack", grid=0))
        o += stack
        o.append(sk.box(2.8, 3.6, -3.2, -2.9, 0.55, 0.65, "m_timber_oak", 0.005, "sawhorse_top", "stack", grid=0))
        for (dx, dy) in ((2.9, -3.15), (3.5, -3.15), (2.9, -2.95), (3.5, -2.95)):
            o.append(rs.tube([(dx, dy, 0.6), (dx + (0.1 if dx > 3.2 else -0.1), dy, 0.0)], 0.025, "m_timber_dark", 5, name="sawhorse_leg", part="stack"))
    else:
        # a welding set and gas bottles in the shed, a stack of steel plate outside on bearers, a skip of offcuts
        o.append(sk.box(1.0, 1.8, 0.2, 1.0, 0.0, 0.8, "m_ship_yellow", 0.02, "welder", "shed", grid=0))
        for k, (bx, by) in enumerate(((1.15, 2.9), (1.45, 2.95), (1.3, 3.25))):
            o.append(rs.revolve([(0, 0), (0.12, 0), (0.12, 1.25), (0.08, 1.35), (0.04, 1.42), (0, 1.42)], "Z", (bx, by, 0.0), 12, "m_ship_blue" if k == 1 else "m_ship_black",
                                "gas_bottle", "shed"))
        for k in range(7):
            z = 0.12 + k * 0.035
            o.append(sk.box(0.9, 3.4 - 0.05 * (k % 3), -3.7, -1.8 + 0.04 * (k % 2), z, z + 0.025, "m_iron", 0.003, "plate", "stack", grid=0))
        for y in (-3.4, -2.1):
            o.append(sk.box(0.85, 3.45, y - 0.08, y + 0.08, 0.0, 0.12, "m_timber_dark", 0.005, "bearer", "stack", grid=0))
        o.append(sk.box(2.6, 3.8, 3.9, 4.9, 0.0, 0.9, "m_ship_yellow", 0.03, "skip", "shed", grid=0))
    # the crab winch at the slip's head and the hawser down to the boat's stem
    wy = 3.6
    for sgn in (1, -1):
        o.append(sk.box(SLIP_X + sgn * 0.5 - 0.05, SLIP_X + sgn * 0.5 + 0.05, wy - 0.3, wy + 0.3, 0.0, 1.0, "m_iron_paint", 0.008, "winch_cheek", "winch", grid=0))
    o.append(rs.revolve([(0, -0.45), (0.18, -0.45), (0.18, 0.45), (0, 0.45)], "X", (SLIP_X, wy, 0.6), 14, "m_iron_paint", "winch_drum", "winch"))
    o.append(rs.tube([(SLIP_X + 0.6, wy, 0.75), (SLIP_X + 0.95, wy - 0.3, 0.95)], 0.025, sk.IRON, 5, name="winch_handle", part="winch"))
    o.append(rs.tube([(SLIP_X, wy - 0.15, 0.55), (SLIP_X, 4.0 + 0.6 - 4.4 + 4.0 - 4.0, 0.8)], 0.02, "m_rope", 5, name="hawser", part="winch"))
    # the yard's ground: trodden earth and chips, under everything not on the slip
    o.append(rs.plate([(-4.0, -4.0), (SLIP_X - 2.1, -4.0), (SLIP_X - 2.1, 4.0), (-4.0, 4.0)], 0.3, PAL["ground"], "+Z", 0.0, name="ground", part="ground", chamfer=0.0, grid=1.0))
    o.append(rs.plate([(SLIP_X + 2.1, -4.0), (4.0, -4.0), (4.0, 4.0), (SLIP_X + 2.1, 4.0)], 0.3, PAL["ground"], "+Z", 0.0, name="ground", part="ground", chamfer=0.0, grid=1.0))
    o.append(rs.plate([(SLIP_X - 2.1, 2.6), (SLIP_X + 2.1, 2.6), (SLIP_X + 2.1, 4.0), (SLIP_X - 2.1, 4.0)], 0.3, PAL["ground"], "+Z", 0.0, name="ground", part="ground", chamfer=0.0,
                      grid=1.0))
    # a timber quay edge along the front either side of the slip
    for (a, b) in ((-4.0, SLIP_X - 2.0), (SLIP_X + 2.0, 4.0)):
        o.append(sk.box(a, b, -4.15, -3.85, -2.6, 0.08, PAL["front"], 0.02, "front_sheeting", "front", grid=1.0))
    o += sk.ladder(-3.6, -3.95, -1.8, 0.9, w=0.4, slot="m_timber_dark") if False else []
    return o


VARIANTS = {"boatyard_a": (False, "a timber boatyard of about 1870: a wooden barge in frame on the slip"),
            "boatyard_1960_a": (True, "a steel shipyard of about 1960: a steel tug hull in red-oxide primer on a concrete slip")}


def build(args):
    import standards as S
    S.MATERIALS.setdefault("m_paving_quay", (S._srgb(140, 138, 130), 0.85, 0.0))
    import surf
    if surf.find("concrete_quay")[0]:
        surf.SURFACES["m_paving_quay"] = ("concrete_quay", 0.8, 0.7, 0.8, False)
    only = str(args.get("only", "")).split(",") if args.get("only") else list(VARIANTS)
    for aid in only:
        modern, what = VARIANTS[aid]
        MODERN[0] = modern
        PAL.clear()
        PAL.update(PAL_1960 if modern else PAL_1850)
        build_one(aid, what, args)


def build_one(aid, what, args):
    ww.init()
    rs.material("m_paving_quay")
    ob = sk.finish([p for p in yard() if p is not None], aid)
    anchors = {"smoke": [3.2, 3.8, 4.3 - 0.4 + 1.45], "launch": [SLIP_X, -6.0, WATER_Z], "berth_centre": [SLIP_X, -6.0, WATER_Z], "work": [SLIP_X + 1.5, 0.5, 0.0]}
    info = dict(water=dict(water_z=WATER_Z, water_z_range=[-3.0, -1.0], water_edge_y=-4.0, wet_slots=["m_ashlar_wet"]), module="shipyard", entry="-Y",
                slip_reaches_y=-6.5)
    notes = f"Shipyard (ship depot): {what}. One tile, the water at -Y: the slip runs 2.5 m beyond the front edge under the water in front. Origin on the yard's ground."
    if args.get("local") or sk.LOCAL:
        sk.local_shot(aid, [ob], views=str(args.get("views", "q,front")).split(","))
        return None
    ww.export_building(aid, ob, info=info, notes=notes, anchors=anchors, footprint=(1, 1), age=0.75, ground_z=0.0, dry=bool(args.get("noexport")))


if __name__ == "__main__":
    build(sk.ARGS)
