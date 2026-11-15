"""The freight wagons of Concrete and Sodium (docs/art/eras.md 7.3), our own designs on one underframe kit:

    wagon_hopper_1970_a      15 m bogie coal hopper: open top with coal, sloping ends, two discharge pockets, outside
                             stanchions; dark grey steel gone brown with coal dust and rust
    wagon_grain_1970_a       15 m covered grain hopper: a rounded roof with a long loading hatch, ribbed sides, three pockets;
                             buff paint, grain dust, rain streaks
    wagon_container_1970_a   20 m container flat with two 20 ft containers (flour), corrugated, one blue and one maroon

    tools/buildpc/bl.sh <label> art/blender/rolling/eras_wagons.py [-- --only=wagon_hopper_1970_a] [--noexport] [--noreport] [--local]
"""
import math
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
for p in (os.path.join(HERE, ".."), HERE):
    if p not in sys.path:
        sys.path.insert(0, p)

import numpy as np  # noqa: E402

import rs  # noqa: E402
import standards as S  # noqa: E402
import kit  # noqa: E402
import fit  # noqa: E402
import story  # noqa: E402
import surf  # noqa: E402
import eras_kit as E  # noqa: E402

NB, ST, RB = "nosnow_black", "nosnow_steel", "nosnow_black_rubber"
for _k, _v, _r in (("m_paint_wagon_grey", S._srgb(72, 74, 74), 0.6), ("m_paint_grain_buff", S._srgb(188, 172, 136), 0.55), ("m_paint_container_blue", S._srgb(40, 70, 112), 0.5),
                   ("m_paint_container_maroon", S._srgb(104, 34, 34), 0.5)):
    S.MATERIALS.setdefault(_k, (_v, _r, 0.0))
    surf.SURFACES.setdefault(_k, (surf.PAINT, 0.75, 0.18, 1.0, False))
GREY, BUFF, BLUE, MAROON = "m_paint_wagon_grey", "m_paint_grain_buff", "m_paint_container_blue", "m_paint_container_maroon"
import livery as LV  # noqa: E402
for _k, _v, _r in (("m_paint_container_orange", S._srgb(206, 98, 40), 0.5), ("m_paint_container_teal", S._srgb(28, 104, 100), 0.5),
                   ("m_paint_container_grey", S._srgb(150, 152, 150), 0.5)):
    S.MATERIALS.setdefault(_k, (_v, _r, 0.0))
    surf.SURFACES.setdefault(_k, (surf.PAINT, 0.70, 0.14, 1.0, False))
# the container flat's body variants: which two boxes it carries (owner's colour, 2d's logo mask or None, logo slot)
BOXES = {"orvane": (BLUE, "box_orvane", "m_paint_po_letter"), "castellan": (MAROON, "box_castellan", "m_paint_po_letter"),
         "brightsea": ("m_paint_container_orange", "box_brightsea", "m_paint_po_letter"), "teal": ("m_paint_container_teal", "box_orvane", "m_paint_po_letter"),
         "union": ("m_paint_container_grey", "union_mark", "m_paint_charcoal")}
FLAT_VARIANTS = {"wagon_container_1970_a": ("orvane", "castellan"), "wagon_container_1970_a_v2": ("brightsea", "orvane"),
                 "wagon_container_1970_a_v3": ("castellan", "union"), "wagon_container_1970_a_v4": ("teal", "brightsea")}
R_W, WB = 0.46, 1.83
YEARS = {"wagon_hopper_1970_a": (1968, 2010), "wagon_grain_1970_a": (1968, 2010), "wagon_container_1970_a": (1966, 2015)}
LEN = {"wagon_hopper_1970_a": 15.0, "wagon_grain_1970_a": 15.0, "wagon_container_1970_a": 20.0}
BOGIE = {"wagon_hopper_1970_a": 4.9, "wagon_grain_1970_a": 4.9, "wagon_container_1970_a": 6.25}


def ends(L, frame_slot=NB, deck_z=1.20):
    """Headstocks, buffers, screw couplings and brake hoses at both ends; the solebars and a centre sill."""
    o = []
    hb = L / 2 - S.BUFFER_CLEAR - S.BUFFER_LENGTH
    for sg in (-1, 1):
        yb = sg * hb
        o.append(rs.plate(rs.rect(-1.30, S.BEAM_Z0, 1.30, deck_z), S.BEAM_THICK, frame_slot, "+Y" if sg > 0 else "-Y", yb, name="headstock", part="ends", chamfer=0.006))
        for q in rs.buffer(sg * (L / 2 - S.BUFFER_CLEAR), sg, name="buffer"):
            o += rs.both(q)
        o += rs.draw_hook(sg * L / 2, sg, name="hook")
        o += fit.screw_coupling(sg * (L / 2 - S.HOOK_REACH), S.COUPLER_Z, sg, name="coupling")
        o += fit.hose((0.40, yb + sg * 0.02, 1.02), (0.36, sg * (L / 2 - 0.20), 0.68), 0.20, 0.03, sg, name="brake_hose")
    o += rs.both(rs.box(1.10, 1.30, -hb, hb, 0.86, deck_z, frame_slot, 0.008, "solebar", "underframe", frame="+X"))
    o.append(rs.box(-0.22, 0.22, -hb, hb, 0.80, deck_z - 0.02, frame_slot, 0.008, "centre_sill", "underframe"))
    return o


def brake_gear(L, bogie_y, slot=NB):
    """Air brake cylinder and distributor, a handbrake wheel on one side, steps at the corners."""
    o = []
    o.append(rs.revolve([(0, -0.28), (0.18, -0.27), (0.20, -0.22), (0.20, 0.22), (0.18, 0.27), (0, 0.28)], "Y", (0.6, 0.0, 0.80), 18, slot, "brake_cylinder", "brakes"))
    o.append(rs.box(-0.85, -0.45, -0.6, 0.0, 0.62, 0.95, slot, 0.02, "distributor", "brakes"))
    o += E.handrail([(1.32, bogie_y + 2.0, 1.15), (1.32, bogie_y + 2.0, 1.55)], 0.018, slot, "handbrake_column", "brakes")
    o.append(rs.revolve([(0.20, -0.012), (0.23, -0.012), (0.23, 0.012), (0.20, 0.012), (0.20, -0.012)], "X", (1.36, bogie_y + 2.0, 1.55), 20, "m_paint_warn_yellow", "handbrake_wheel", "brakes"))
    side = []
    for sg in (-1, 1):
        yy = sg * (L / 2 - 0.85)
        side += rs.steps(yy - 0.22, yy + 0.22, 1.30, 1.0, treads=(0.45,), slot=slot, name="step", out=0.06, inn=0.10)
        side += E.handrail([(1.34, yy + sg * 0.30, 1.05), (1.34, yy + sg * 0.30, 2.0)], 0.014, slot, "grab", "handrails")
    for q in side:
        o += rs.both(q)
    return o


def sheet(pts, slot, name, part, thick=0.012):
    """A steel sheet from a quad (outside face first, in order), closed into a thin slab so it shows from both sides."""
    P = np.array(pts, np.float64)
    n = np.cross(P[1] - P[0], P[2] - P[1])
    n /= np.linalg.norm(n)
    Q = P - n * thick
    V = [tuple(p) for p in P] + [tuple(q) for q in Q]
    F = [(0, 1, 2, 3), (7, 6, 5, 4), (0, 4, 5, 1), (1, 5, 6, 2), (2, 6, 7, 3), (3, 7, 4, 0)]
    ob = rs.mesh(name, V, F, slot, part, False)
    ob.data.shade_flat()
    return ob


def hopper(cid):
    """Open coal hopper. The body: two side sheets, sloping end sheets, two pockets below, stanchions, a top rail."""
    o = []
    L = LEN[cid]
    zt, zd = 3.70, 1.20                 # top of the body; the top of the underframe
    xs = 1.42
    y_top, y_bot = 6.55, 5.25           # where the end sheets meet the top and the floor
    # side sheets: a plate following the sloping ends
    side = rs.plate([(-y_top, zt, 0.0), (-y_bot, zd + 0.15, 0.0), (y_bot, zd + 0.15, 0.0), (y_top, zt, 0.0)][::-1], 0.012, GREY, "+X", xs, name="side_sheet", part="body", chamfer=0.003)
    o += rs.both(side)
    for sg in (-1, 1):                  # end sheets slope down and in
        pts = [(-xs, sg * y_top, zt), (xs, sg * y_top, zt), (xs, sg * y_bot, zd + 0.15), (-xs, sg * y_bot, zd + 0.15)]
        o.append(sheet(pts if sg > 0 else pts[::-1], GREY, "end_sheet", "body"))
    # the pockets: V bottoms between the bogies, discharge doors at their feet
    for yc in (-1.6, 1.6):
        for sx in (-1, 1):
            pts = [(sx * xs, yc - 1.25, zd + 0.15), (sx * xs, yc + 1.25, zd + 0.15), (sx * 0.30, yc + 0.95, 0.42), (sx * 0.30, yc - 0.95, 0.42)]
            o.append(sheet(pts if sx < 0 else pts[::-1], GREY, "pocket", "pockets"))
        o.append(rs.box(-0.36, 0.36, yc - 0.98, yc + 0.98, 0.34, 0.44, NB, 0.01, "discharge_door", "pockets"))
        o.append(rs.tube([(-1.30, yc, 0.55), (1.30, yc, 0.55)], 0.03, NB, 8, name="door_shaft", part="pockets"))
    o.append(rs.box(-xs + 0.02, xs - 0.02, -y_bot, y_bot, zd + 0.12, zd + 0.16, GREY, 0.0, "floor", "body"))
    # stanchions and the top rail
    st = []
    for yy in np.linspace(-y_bot + 0.2, y_bot - 0.2, 9):
        st.append(rs.box(xs, xs + 0.07, yy - 0.05, yy + 0.05, zd, zt - 0.02, GREY, 0.006, "stanchion", "stanchions", frame="+X"))
    st.append(rs.box(xs - 0.01, xs + 0.10, -y_top - 0.05, y_top + 0.05, zt - 0.10, zt + 0.02, GREY, 0.008, "top_rail", "stanchions", frame="+Z"))
    for q in st:
        o += rs.both(q)
    for sg in (-1, 1):
        o.append(rs.box(-xs - 0.08, xs + 0.08, sg * y_top - 0.06, sg * y_top + 0.06, zt - 0.10, zt + 0.02, GREY, 0.008, "end_rail", "stanchions"))
    # the load: coal heaped above the rim, sunk into a dark bed
    o.append(fit.coal_load(-1.30, 1.30, -y_top + 0.3, y_top - 0.3, zt - 0.25, 0.42, seed=71, name="coal", tilt=0.0, lump=(0.05, 0.15), density=22.0, edge_drop=0.18))
    # ladder on one end
    for sx in (-0.30, 0.30):
        o.append(rs.tube([(sx, y_top + 0.12, 1.20), (sx, y_top + 0.12, zt + 0.15)], 0.016, NB, 8, name="ladder_rail", part="ladder"))
    for zz in np.arange(1.45, zt, 0.32):
        o.append(rs.tube([(-0.30, y_top + 0.12, zz), (0.30, y_top + 0.12, zz)], 0.013, NB, 6, name="ladder_rung", part="ladder"))
    o += ends(L)
    o += brake_gear(L, BOGIE[cid])
    return o, {"coal": (0.0, 0.0, zt + 0.2)}


def grain(cid):
    """Covered grain hopper: ribbed sides, a curved roof with a long hatch, three pockets."""
    o = []
    L = LEN[cid]
    zt, zd, xs, hl = 3.25, 1.20, 1.42, 6.55
    yb = hl - 1.25                      # the hopper's ends slope down and in, as on the coal hopper
    o += rs.both(rs.plate([(-hl, zt, 0.0), (-yb, zd + 0.10, 0.0), (yb, zd + 0.10, 0.0), (hl, zt, 0.0)][::-1], 0.012, BUFF, "+X", xs, name="side_sheet", part="body", chamfer=0.003))
    for sg in (-1, 1):
        pts = [(-xs, sg * hl, zt), (xs, sg * hl, zt), (xs, sg * yb, zd + 0.10), (-xs, sg * yb, zd + 0.10)]
        o.append(sheet(pts if sg > 0 else pts[::-1], BUFF, "end_sheet", "body"))
        o.append(rs.plate(rs.rect(-xs, zt - 0.02, xs, zt + 0.02), 0.012, BUFF, "+Y" if sg > 0 else "-Y", sg * hl, name="end_cap", part="body", chamfer=0.002))
    # the roof: a low arc, the trough hatch along its middle with its hinges and clamps
    roof = []
    for th in np.linspace(0.0, math.pi, 21):
        roof.append((xs * math.cos(th) * 1.004, zt + 0.42 * math.sin(th)))
    pts = [(p[0], p[1]) for p in roof]
    pts[0] = (pts[0][0], pts[0][1], 0.0)
    pts[-1] = (pts[-1][0], pts[-1][1], 0.0)
    o.append(rs.plate([(xs * 1.004, zt - 0.02, 0.0)] + roof[1:-1] + [(-xs * 1.004, zt - 0.02, 0.0)], 2 * hl + 0.04, BUFF, "-Y", -hl - 0.02, name="roof", part="roof", chamfer=0.006))
    o.append(rs.box(-0.32, 0.32, -hl + 0.6, hl - 0.6, zt + 0.40, zt + 0.50, BUFF, 0.02, "hatch", "roof"))
    for yy in np.arange(-hl + 1.0, hl - 0.6, 1.1):
        o += rs.both(rs.box(0.30, 0.36, yy - 0.04, yy + 0.04, zt + 0.36, zt + 0.47, NB, 0.006, "hatch_clamp", "roof"))
    for sx in (-0.9, 0.9):
        o.append(rs.tube([(sx, -hl + 0.3, zt + 0.40 * math.sin(math.acos(abs(sx) / xs)) + 0.06), (sx, hl - 0.3, zt + 0.40 * math.sin(math.acos(abs(sx) / xs)) + 0.06)], 0.014, NB, 6,
                         name="roof_rail", part="roof"))
    # ribs on the sides (pressed channels) and the pockets
    for yy in np.linspace(-hl + 0.35, hl - 0.35, 13):
        z0 = zd + 0.12 + max(0.0, (abs(yy) - yb) / (hl - yb)) * (zt - zd - 0.12)      # the ribs follow the sloping ends
        if zt - 0.03 - z0 > 0.15:
            o += rs.both(rs.box(xs, xs + 0.045, yy - 0.045, yy + 0.045, z0, zt - 0.03, BUFF, 0.005, "rib", "ribs", frame="+X"))
    for yc in (-2.4, 0.0, 2.4):
        for sx in (-1, 1):
            pts = [(sx * 1.25, yc - 1.05, zd + 0.10), (sx * 1.25, yc + 1.05, zd + 0.10), (sx * 0.28, yc + 0.6, 0.45), (sx * 0.28, yc - 0.6, 0.45)]
            o.append(sheet(pts if sx < 0 else pts[::-1], BUFF, "pocket", "pockets"))
        o.append(rs.box(-0.32, 0.32, yc - 0.62, yc + 0.62, 0.36, 0.46, NB, 0.01, "discharge_gate", "pockets"))
    for sx in (-0.30, 0.30):
        o.append(rs.tube([(sx, hl + 0.10, 1.20), (sx, hl + 0.10, zt + 0.35)], 0.016, NB, 8, name="ladder_rail", part="ladder"))
    for zz in np.arange(1.45, zt + 0.3, 0.32):
        o.append(rs.tube([(-0.30, hl + 0.10, zz), (0.30, hl + 0.10, zz)], 0.013, NB, 6, name="ladder_rung", part="ladder"))
    o += ends(L)
    o += brake_gear(L, BOGIE[cid])
    return o, {"hatch": (0.0, 0.0, zt + 0.5)}


def container(x0, y0, y1, z0, slot, name, doors_at, logo=None):
    """A 20 ft container: corrugated sides and roof, corner castings, cam-lock doors at one end; the logo on both
    sides (2d's box_* masks, traced in front of the corrugation)."""
    o = []
    w, h = 1.22, 2.59
    if logo:
        job, lslot = logo
        m = LV.mask(job, cols=220)
        o += LV.side_decal(m, ["white"], x0 + w + 0.026, y0 + 0.45, y1 - 0.45, z0 + 1.15, z0 + 2.05, {"white": lslot}, off=0.002, name=name + "_logo", part="containers")
    o.append(rs.box(x0 - w, x0 + w, y0, y1, z0, z0 + h, slot, 0.01, name, "containers"))
    n = int((y1 - y0) / 0.28)
    for k in range(n):                   # trapezoidal corrugation, as pressed ribs standing proud of the box
        yy = y0 + 0.16 + (y1 - y0 - 0.32) * (k + 0.5) / n
        for sx in (-1, 1):
            o.append(rs.box(sx * w - (0.025 if sx > 0 else -0.025), sx * (w + 0.025), yy - 0.06, yy + 0.06, z0 + 0.12, z0 + h - 0.12, slot, 0.008, name + "_rib", "containers",
                            frame="+X" if sx > 0 else "-X"))
        o.append(rs.box(x0 - w + 0.12, x0 + w - 0.12, yy - 0.05, yy + 0.05, z0 + h, z0 + h + 0.02, slot, 0.006, name + "_roof_rib", "containers"))
    for yy in (y0, y1):                  # corner posts and castings
        for sx in (-1, 1):
            for zz in (z0, z0 + h - 0.12):
                o.append(rs.box(x0 + sx * w - 0.09 * sx - 0.09, x0 + sx * w - 0.09 * sx + 0.09, yy - 0.09, yy + 0.09, zz, zz + 0.12, NB, 0.01, name + "_casting", "containers"))
    yd = y1 if doors_at > 0 else y0
    for xx in (-0.75, -0.35, 0.35, 0.75):    # door locking bars
        o.append(rs.tube([(x0 + xx, yd + doors_at * 0.02, z0 + 0.15), (x0 + xx, yd + doors_at * 0.02, z0 + h - 0.15)], 0.014, ST, 6, name=name + "_lockbar", part="containers"))
    o.append(rs.tube([(x0, yd + doors_at * 0.012, z0 + 0.10), (x0, yd + doors_at * 0.012, z0 + h - 0.10)], 0.006, RB, 4, name=name + "_door_gap", part="containers"))
    return o


def flat(cid, variant=None):
    o = []
    L = LEN[cid]
    hb = L / 2 - S.BUFFER_CLEAR - S.BUFFER_LENGTH
    zd = 1.18
    o.append(rs.box(-1.32, 1.32, -hb, hb, zd - 0.06, zd, NB, 0.006, "deck", "deck"))
    for yy in np.linspace(-hb + 0.6, hb - 0.6, 11):
        o.append(rs.box(-1.25, 1.25, yy - 0.06, yy + 0.06, 0.92, zd - 0.06, NB, 0.006, "cross_bearer", "underframe"))
    for yy in (-6.35, -0.05, 0.05, 6.35):              # spigots for the containers' corner castings
        for sx in (-1.13, 1.13):
            o.append(rs.box(sx - 0.06, sx + 0.06, yy - 0.08, yy + 0.08, zd, zd + 0.05, "m_paint_warn_yellow", 0.006, "spigot", "deck"))
    ba, bb = FLAT_VARIANTS[variant or cid]
    for (bx, y0_, y1_, nm, da) in ((ba, -6.25, -0.15, "container_a", -1), (bb, 0.15, 6.25, "container_b", 1)):
        col, job, lslot = BOXES[bx]
        o += container(0.0, y0_, y1_, zd, col, nm, da, logo=(job, lslot))
    o += ends(L, deck_z=zd)
    o += brake_gear(L, BOGIE[cid])
    return o, {"container_a": (0.0, -3.2, zd), "container_b": (0.0, 3.2, zd)}


def parts():
    wid, bid = "wagon_1970_wheelset", "wagon_1970_bogie"
    half = WB / 2
    meshes = {wid: rs.finish([E.disc_wheelset(2 * R_W, wid, NB)], wid),
              bid: rs.finish(E.bogie([-half, half], R_W, bid, "coach", 0.98, "tread", False, "coil", top=0.98), bid)}
    return meshes, wid, bid


def tell_story(cid, objs):
    for o in objs:
        nm = o.data.materials[0].name if o.data.materials else ""
        if nm in (GREY, BUFF, BLUE, MAROON) or nm.startswith("m_paint_container"):
            story.mark(o, E.brake_dust([-BOGIE[cid], BOGIE[cid]], 2.2, 2.4, 0.35), (0.55, 0.47, 0.38))
            story.mark(o, lambda P, N: 0.3 + 0.7 * story.sample("grunge_blotch", P[:, 1] / 2.5, P[:, 2] / 2.5), (0.82, 0.77, 0.70))
            if cid == "wagon_hopper_1970_a":
                story.mark(o, lambda P, N: (0.4 + 0.9 * story.sample("soot", P[:, 1] / 1.6, P[:, 2] / 1.6)) * (P[:, 2] > 2.0), (0.45, 0.42, 0.40))     # coal dust
            if cid == "wagon_grain_1970_a":
                story.mark(o, lambda P, N: np.clip(N[:, 2], 0, 1) * (0.5 + story.sample("dust_speckle", P[:, 0] * 2, P[:, 1] * 2)), (0.92, 0.88, 0.80))


def main():
    args = kit.args()
    only = args.get("only", "").split(",") if args.get("only") else None
    first = True
    jobs = [("wagon_hopper_1970_a", hopper, None), ("wagon_grain_1970_a", grain, None)] + [("wagon_container_1970_a", flat, v) for v in FLAT_VARIANTS]
    for cid, fn, variant in jobs:
        vid = variant or cid
        if only and vid not in only:
            continue
        rs.init()
        objs, anchors = fn(cid, variant) if variant else fn(cid)
        meshes, wid, bid = parts()
        half = WB / 2
        ents = [{"mesh": bid, "kind": "bogie", "at": [0, sy * BOGIE[cid], 0], "wheelbase": WB,
                 "parts": [{"mesh": wid, "kind": "wheelset", "at": [0, -half, R_W], "radius": R_W}, {"mesh": wid, "kind": "wheelset", "at": [0, half, R_W], "radius": R_W}]} for sy in (-1, 1)]
        if "noreport" not in args:
            kit.report(cid, objs, meshes, ents, budget=80000)
        tell_story(cid, objs)
        L = LEN[cid]
        anchors.update({"coupler_front": (0, -L / 2, S.COUPLER_Z), "coupler_rear": (0, L / 2, S.COUPLER_Z)})
        body = rs.finish(objs, vid)
        notes = ("1970s bogie freight wagon of the corporate railway. Both bogies are one mesh (wagon_1970_bogie, with wagon_1970_wheelset), shared by the three 1970 wagons: "
                 "each entry lists its wheelsets. left = -X, right = +X.")
        extra = {"era": 1970, "years_on_sale": list(YEARS[cid]), "shared_part_meshes": [bid, wid]}
        if vid == "wagon_container_1970_a":
            extra["body_variants"] = list(FLAT_VARIANTS)
            notes += " Body variants: " + ", ".join(list(FLAT_VARIANTS)[1:]) + " (other owners' containers; same dimensions and parts): pick one per wagon."
        elif variant:
            extra["variant_of"] = "wagon_container_1970_a"
        if "local" in args:
            import eras_local
            for o_ in meshes.values():
                o_.hide_render = True
            eras_local.shot(cid, [body] + kit.pose(meshes, ents, 0.0), args)
        else:
            kit.export_vehicle(vid, body, meshes if (first or (only and "wagon_hopper_1970_a" not in only and vid == only[0])) else {}, ents, anchors, L, notes, axles=kit.axle_table(ents), dry="noexport" in args, extra=extra,
                               all_meshes=meshes, soot=None, age=0.7, mask_size=1024)
        first = False
        for o_ in [body] + list(meshes.values()):
            o_.hide_render = True


if __name__ == "__main__":
    main()
