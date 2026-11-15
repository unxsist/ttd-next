"""Road vehicles, part 2: the builders. car() makes any car from a dozen numbers (a 1960s saloon, an estate, a 1990s
hatchback, a 2010s SUV, a small 1960s car); box() makes the tall square-ended bodies (vans, bus decks, lorry cabs);
the lorry, trailer and bus builders put those together with chassis, wings and fittings.

Every builder returns a Vehicle: the pieces of the body, the wheel meshes it uses, the wheel entries, anchors and the
sidecar numbers. roadveh_build.py exports them; roadveh_stage.py reviews them in a street.

Driving is on the LEFT (an English county): the driver sits on the right, which is -X with the nose at -Y; the kerb
side, where bus doors are, is +X.
"""
import math
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
for p in (os.path.join(HERE, ".."), HERE):
    if p not in sys.path:
        sys.path.insert(0, p)
_ROLLING = os.path.join(HERE, "..", "rolling")     # the rolling stock kit (rs, kit, fit, story, standards, surf): appended, never first
if _ROLLING not in sys.path:
    sys.path.append(_ROLLING)

import numpy as np  # noqa: E402
from mathutils import Matrix  # noqa: E402

from lib import shapes  # noqa: E402
import rs  # noqa: E402
import fit  # noqa: E402
import story  # noqa: E402
import roadveh as R  # noqa: E402

CH, RB, TR, GLC, NB = R.CH, R.RB, R.TR, R.GLC, R.NB
_wheels = {}


_WHEEL_PARAMS = {}


def wheel(wid, r, tw, style, rim_r=None, dual=False):
    """A wheel mesh, built once per run and shared by every vehicle that names it. Asking for an id with other numbers is an
    error: two vehicles would share a wheel of the wrong size (it happened twice)."""
    key = (round(r, 4), round(tw, 4), style, round(rim_r or 0, 4), dual)
    if _WHEEL_PARAMS.setdefault(wid, key) != key:
        raise ValueError(f"wheel {wid} asked for with {key}, built with {_WHEEL_PARAMS[wid]}: give it its own id")
    if wid not in _wheels or _wheels[wid].name not in __import__("bpy").data.objects:
        _wheels[wid] = R.wheel_mesh(wid, r, tw, style, rim_r, dual)
        _wheels[wid].hide_render = True
    return _wheels[wid]


class Vehicle:
    def __init__(self, vid, era, kind):
        self.id, self.era, self.kind = vid, era, kind
        self.objs, self.wheels, self.entries, self.anchors, self.info = [], {}, [], {}, {}
        self.notes = ""
        self.age = 0.55
        self.trailer = None
        self.loads = {}          # {key: [objects]}: one cargo part each (rv_lorry.LOADS gives the cargo ids)
        self.liveries = []       # [{name, png, places, size, group}]: signwriting parts (livery.py)


def _cargo_body(kind, hw, y0, y1, zf, gen, seed=1, **kw):
    """One of rv_lorry's cargo bodies on a bed from y0 to y1 (floor top zf)."""
    import rv_lorry as RL
    return RL.BUILD[kind](hw, y0, y1, zf, gen, seed=seed, **kw)


def _apply_body(v, cb):
    """A cargo body's loads (one part per cargo key), its bed and height onto the vehicle."""
    if cb is None:
        return
    v.loads = dict(cb.loads)
    v.bed = cb.bed
    if getattr(cb, "sign", None):
        v.sign = cb.sign
    v.sign_specs = list(getattr(v, "sign_specs", [])) + list(getattr(cb, "signs", []))
    v.info["height"] = round(max(v.info.get("height") or 0.0, cb.top), 3)
    for q in cb.objs:
        q["part"] = q.get("part") or "body"


def both(objs):
    out = []
    for o in objs:
        out += rs.both(o)
    return out


def mark_dirt(obs, fns):
    for ob in obs:
        if ob.data.materials and ob.data.materials[0] and ob.data.materials[0].name.startswith(("glass", "emit")):
            continue
        for fn, tint in fns:
            story.mark(ob, fn, tint)


# ================================================================ cars

def car(vid, era, d):
    """A car from its numbers (all metres):
      L, W, H        length (body), width (body), roof height
      wb, fo, r, tw  wheelbase, front overhang (nose to front axle), wheel radius, tyre width
      zb             ground clearance under the sills; zb_f, zb_r at the nose and tail
      hood0, hood1   bonnet height at the nose and at the windscreen's foot
      belt0, belt1   belt line at the windscreen's foot and at the tail
      sc0, sc1       windscreen foot and top, from the nose
      rf1            where the roof ends (from the nose)
      rw1            where the rear window ends (from the nose); for an estate or hatch = the tail
      tail           height of the boot / tail at the very back
      roof_w, rail   half width of the roof, height of the side glass's top
      kind           saloon | estate | hatch | suv | small
      doors          [(y0, y1)] from the nose; windows [(y0, y1)]
      style          '1965' (chrome, round lamps, bar bumpers) or 'modern' (plastic, integrated bumpers, clusters)
    """
    v = Vehicle(vid, era, "car")
    L, W, H = d["L"], d["W"], d["H"]
    hw = W / 2 - d.get("bulge", 0.012)
    y0 = -L / 2

    def Y(s):
        return y0 + s
    r, tw = d["r"], d["tw"]
    ya_f, ya_r = Y(d["fo"]), Y(d["fo"] + d["wb"])
    ar = r + d.get("arch_gap", 0.05)
    track = d.get("track") or 2 * (hw + d.get("bulge", 0.012) - tw * 0.45 - d.get("tuck", 0.025))   # 1930s: wheels wider than the body, under wings
    kind = d.get("kind", "saloon")
    sc0, sc1, rf1, rw1 = d["sc0"], d["sc1"], d["rf1"], d["rw1"]
    tail_top = d["tail"]
    rail_h = d["rail"]
    belt0, belt1 = d["belt0"], d["belt1"]
    top = [(Y(0), d["hood0"] - 0.02), (Y(0.12), d["hood0"]), (Y(sc0), d["hood1"]), (Y(sc1), H - d.get("crown", 0.05) * 0.2), (Y(sc1 + 0.15), H), (Y(rf1 - 0.12), H),
           (Y(rf1), H - 0.03)]
    rail = [(Y(0), d["hood0"] - 0.03), (Y(sc0), d["hood1"] - 0.025), (Y(sc1), rail_h), (Y(rf1), rail_h - 0.01)]
    if kind in ("estate", "hatch", "suv", "small_hatch"):
        drop = d.get("tail_drop", 0.0)
        top += [(Y(L - 0.08), H - 0.03 - drop), (Y(L), H - 0.10 - drop)]
        rail += [(Y(L - 0.08), rail_h - 0.02 - drop), (Y(L), rail_h - 0.07 - drop)]
    else:
        top += [(Y(rw1), tail_top + 0.03), (Y(L - 0.06), tail_top), (Y(L), tail_top - 0.05)]
        rail += [(Y(rw1), tail_top), (Y(L), tail_top - 0.06)]
    belt = [(Y(0), d["hood0"] - 0.04), (Y(sc0), belt0), (Y(L - 0.25), belt1), (Y(L), belt1 - 0.05)]
    bot = [(Y(0), d.get("zb_f", d["zb"] + 0.12)), (Y(0.35), d["zb"] + 0.03), (Y(d["fo"]), d["zb"]), (Y(d["fo"] + d["wb"]), d["zb"]), (Y(L - 0.35), d["zb"] + 0.04),
           (Y(L), d.get("zb_r", d["zb"] + 0.14))]
    pr = d.get("plan_r", 0.16)
    wb_ = [(Y(0), hw - pr * 0.75), (Y(pr * 0.4), hw - pr * 0.25), (Y(pr), hw - 0.005), (Y(L / 2), hw), (Y(L - pr), hw - 0.005), (Y(L - pr * 0.4), hw - pr * 0.25),
           (Y(L), hw - pr * 0.75)]
    roof_w = d["roof_w"]
    wt = [(Y(0), hw - pr * 0.75 - 0.03), (Y(sc0), hw - 0.03), (Y(sc1), roof_w), (Y(rf1), roof_w), (Y(L), (roof_w if kind in ("estate", "hatch", "suv") else hw - 0.05) - 0.02)]
    if kind not in ("estate", "hatch", "suv"):
        wt.insert(-1, (Y(rw1), hw - 0.04))
    glass_front = (Y(sc0) + 0.02, Y(sc1) - 0.015)
    glass_rear = None if kind in ("estate", "hatch", "suv") else (Y(rf1) + 0.03, Y(rw1) - 0.02)
    spec = dict(L=L, top=top, rail=rail, belt=belt, bot=bot, wb=wb_, wt=wt, sig=d.get("sig", {"top": 0.05, "rail": 0.04, "belt": 0.06, "bot": 0.05, "wb": 0.03, "wt": 0.05}),
                bulge=d.get("bulge", 0.012), rs=d.get("rs", 0.05), arches=[(ya_f, r, ar), (ya_r, r, ar)], x_in=track / 2 - tw / 2 - 0.035,
                up_f=d.get("up_f", [0.07, 0.5, 0.93]), low_f=d.get("low_f", [0.3, 0.62]), roof_n=d.get("roof_n", 5), roof_ex=d.get("roof_ex", 3.2), step=d.get("step", 0.135),
                arch_step=d.get("arch_step", 0.07),
                glass_side=[(Y(a), Y(b)) for a, b in d["windows"]], glass_front=glass_front, glass_rear=glass_rear,
                breaks=[Y(a) for a, b in d["doors"]] + [Y(b) for a, b in d["doors"]], crease=d.get("crease", 34.0))
    B = R.Body(spec)
    paint = d.get("paint", "m_car_paint")
    skin = B.build(R.glass_rules(B, spec, paint, roof_slot=d.get("roof_slot")), name="skin", cap_front=paint, cap_rear=paint)
    o = [skin]
    side = []
    zsill = d["zb"] + 0.10
    # panel gaps: every door's edges, the bonnet's and boot's
    for a, b in d["doors"]:
        for yy in (Y(a), Y(b)):
            zt = float(B.belt(yy)) - 0.01
            side.append(R.seam(B, yy, max(zsill, float(B.zw(yy)) + 0.06), zt))
        side.append(R.handle(B, Y(b) - 0.12, float(B.belt(Y(b))) - 0.07, CH if d.get("style") == "1965" else d.get("handle_slot", paint)))
    # bonnet shut line across the top, and a boot line
    for (yy, nm) in ((Y(sc0) - 0.05, "bonnet_seam"), (Y(d.get("boot_y", L - 0.9)), "boot_seam")):
        if kind in ("estate", "hatch", "suv") and nm == "boot_seam":
            continue
        xs = np.linspace(-float(B.wb(yy)) + 0.05, float(B.wb(yy)) - 0.05, 9)
        o.append(rs.tube([(x, yy, B.top_z(yy, x) + 0.0005) for x in xs], 0.0035, NB, 5, name=nm, part="seams"))
    style = d.get("style", "1965")
    yf, yr = Y(0), Y(L)
    nose_w = float(B.wb(yf + 0.01))
    if style == "1930":
        drip = [(float(B.wt(yy)) + 0.004, yy, float(B.rail(yy)) + 0.012) for yy in np.linspace(Y(sc1) + 0.04, Y(rf1) - 0.03, 10)]
        side.append(rs.tube(drip, 0.007, paint, 6, name="drip_rail", part="trim"))
        side += R.strip(B, Y(sc0) + 0.05, Y(rf1), float(B.belt(Y(L / 2))) + 0.004, CH, 0.010, 0.005, "belt_chrome", skip_arches=False)
        for k, sx in enumerate((-0.30, 0.20)):
            yy = Y(sc0) + 0.04
            z0 = B.top_z(yy, sx)
            o.append(rs.tube([(sx, yy, z0 + 0.012), (sx + 0.26, yy + 0.02, z0 + 0.10)], 0.006, CH, 5, name="wiper", part="wipers"))
    elif style == "1965":
        # chrome: a strip along the flank, the window frames' foot, drip rails over the doors, bar bumpers
        if d.get("flank_strip", True):
            side += R.strip(B, Y(0.25), Y(L - 0.3), d.get("strip_z", (belt0 + d["zb"]) * 0.5 + 0.12), CH, 0.014, 0.006, "flank_strip")
        side += R.strip(B, Y(sc1) + 0.05, Y(rf1 if kind == "saloon" else L - 0.15), float(B.belt(Y(L / 2))) + 0.004, CH, 0.012, 0.006, "belt_chrome", skip_arches=False)
        drip = [(float(B.wt(yy)) + 0.004, yy, float(B.rail(yy)) + 0.012) for yy in np.linspace(Y(sc1) + 0.04, Y(rf1 if kind == "saloon" else L - 0.12) - 0.03, 12)]
        side.append(rs.tube(drip, 0.007, CH, 6, name="drip_rail", part="trim"))
        o.append(R.bumper_bar(B, yf, d["zb"] + 0.20, 0.075, 0.05, -1, CH, 0.32, "bumper_front"))
        o.append(R.bumper_bar(B, yr, d["zb"] + 0.22, 0.075, 0.05, 1, CH, 0.30, "bumper_rear"))
        for sx in (-1, 1):
            o.append(rs.box(sx * 0.42 - 0.025, sx * 0.42 + 0.025, yf - 0.02, yf + 0.06, d["zb"] + 0.14, d["zb"] + 0.20, NB, 0.006, "bumper_iron", "bumpers"))
            o.append(rs.box(sx * 0.42 - 0.025, sx * 0.42 + 0.025, yr - 0.06, yr + 0.02, d["zb"] + 0.16, d["zb"] + 0.22, NB, 0.006, "bumper_iron", "bumpers"))
        # the face: a grille, round head lamps (twin on the saloon), indicators; at the back tall tail lamps
        zl = d.get("lamp_z", d["hood0"] - 0.14)
        gx = d.get("grille_w", nose_w - 0.32)
        o += R.grille(-gx, gx, zl - 0.09, zl + 0.07, yf, -1, d.get("grille_bars", 6), CH, NB, "grille")
        lamps = d.get("lamps", [(nose_w - 0.16, zl, 0.085)])
        for (lx, lz, lr) in lamps:
            for sx in (-1, 1):
                o += R.lamp_round(sx * lx, yf - 0.01, lz, lr, -1, "emit_head", CH, "head_lamp")
        for sx in (-1, 1):
            o += R.lamp_rect(sx * (nose_w - 0.20), sx * (nose_w - 0.10), zl - 0.165, zl - 0.115, yf, -1, "emit_indicator", 0.02, "indicator_f", bezel=CH)
            tz = d.get("tail_lamp_z", (d["zb"] + 0.30, d["zb"] + 0.48))
            tw_ = float(B.wb(yr - 0.01))
            o += R.lamp_rect(sx * (tw_ - 0.17), sx * (tw_ - 0.05), tz[0] + 0.10, tz[1], yr, 1, "emit_tail", 0.025, "tail_lamp", bezel=CH)
            o += R.lamp_rect(sx * (tw_ - 0.17), sx * (tw_ - 0.05), tz[0], tz[0] + 0.085, yr, 1, "emit_indicator", 0.025, "indicator_r")
        # wing mirrors, wipers
        for sx in (-1, 1):
            o += R.mirror(B, Y(sc0) - 0.35, float(B.belt(Y(sc0) - 0.35)) + 0.01, sx, 0.035, 0.045, CH, None, "wing_mirror")
        for k, sx in enumerate((-0.32, 0.18)):
            yy = Y(sc0) + 0.05
            z0 = B.top_z(yy, sx)
            o.append(rs.tube([(sx, yy, z0 + 0.012), (sx + 0.34, yy + 0.07, z0 + 0.06)], 0.006, NB, 5, name="wiper", part="wipers"))
    else:
        # modern: plastic bumpers in the body, black lower grille and sills, lamp clusters following the corners
        zl = d.get("lamp_z", d["hood0"] - 0.10)
        o += R.grille(-nose_w + 0.38, nose_w - 0.38, d["zb"] + 0.12, d["zb"] + 0.30, yf, -1, 4, TR, NB, "lower_grille", r=0.04)
        o += R.grille(-0.30, 0.30, zl - 0.05, zl + 0.05, yf, -1, 2, TR, NB, "upper_grille", r=0.03)
        for sx in (-1, 1):
            x0, x1 = (sx * 0.34, sx * (nose_w - 0.06)) if sx > 0 else (sx * (nose_w - 0.06), sx * 0.34)
            o += R.lamp_rect(min(x0, x1), max(x0, x1), zl - 0.05, zl + 0.055, yf, -1, "emit_head", 0.028, "head_lamp", bezel=TR, r=0.02)
            tw_ = float(B.wb(yr - 0.01))
            x0, x1 = sorted((sx * (tw_ - 0.04), sx * (tw_ - 0.32)))
            tz = d.get("tail_lamp_z", (float(B.belt(yr)) - 0.16, float(B.belt(yr)) + 0.02))
            o += R.lamp_rect(x0, x1, tz[0], tz[1], yr, 1, "emit_tail", 0.03, "tail_lamp", bezel=TR, r=0.02)
            o += R.lamp_rect(x0, x1, tz[0] - 0.06, tz[0] - 0.015, yr, 1, "emit_indicator", 0.022, "indicator_r")
            if d.get("mirrors", True):
                o += R.mirror(B, Y(sc0) + 0.12, float(B.belt(Y(sc0) + 0.12)) + 0.06, sx, 0.10, 0.07, TR, d.get("mirror_slot", "m_car_paint"), "door_mirror")
        side += R.strip(B, Y(0.5), Y(L - 0.5), d["zb"] + 0.14, TR, 0.10, 0.012, "sill_trim")
        o.append(rs.box(-nose_w + 0.15, nose_w - 0.15, yr - 0.02, yr + 0.035, d["zb"] + 0.10, d["zb"] + 0.22, TR, 0.01, "rear_diffuser", "bumpers"))
        if kind == "suv":
            for sx in (-1, 1):
                rail_ = [(sx * (roof_w - 0.12), yy, B.top_z(yy, roof_w - 0.12) + 0.035) for yy in np.linspace(Y(sc1) + 0.25, Y(L) - 0.2, 8)]
                o.append(rs.bar(rail_, 0.03, 0.025, TR, 0.006, "roof_rail", "trim", up=(0, 0, 1)))
        if kind in ("hatch", "suv", "estate"):        # the tailgate's window, on the end face
            tz0 = float(B.belt(yr)) + 0.06
            o += R.lamp_rect(-roof_w + 0.08, roof_w - 0.08, tz0, float(B.rail(yr)) - 0.02, yr, 1, GLC, 0.012, "tailgate_glass", r=0.04)
            o.append(rs.box(-0.2, 0.2, yr - 0.005, yr + 0.025, float(B.rail(yr)) + 0.015, float(B.rail(yr)) + 0.05, TR, 0.006, "spoiler", "trim"))
    if kind == "estate" and style == "1965":
        tz0 = float(B.belt(yr)) + 0.05
        o += R.lamp_rect(-roof_w + 0.10, roof_w - 0.10, tz0, float(B.rail(yr)) - 0.03, yr, 1, GLC, 0.012, "tailgate_glass", bezel=CH, r=0.03)
    # exhaust
    o.append(rs.tube([(0.35, yr - 0.6, d["zb"] - 0.02), (0.38, yr + 0.06, d["zb"] - 0.01)], 0.022, "nosnow_steel", 8, name="exhaust", part="exhaust"))
    o += both(side)
    # a dent or two, the same on every instance, where a car gets them: a door edge, a rear wing
    rr = np.random.RandomState(abs(hash(vid)) % 1000)
    for k in range(2):
        yy = Y(rr.uniform(0.25, 0.85) * L)
        zz = rr.uniform(d["zb"] + 0.2, float(B.belt(yy)) - 0.08)
        sx = 1 if k == 0 else -1
        fit.dent(skin, (sx * B.side_x(yy, zz), yy, zz), rr.uniform(0.10, 0.16), rr.uniform(0.006, 0.011), (-sx, 0, 0))
    v.objs = o
    v.B = B
    wid = d["wheel_id"]
    v.wheels[wid] = wheel(wid, r, tw, d.get("wheel_style", "disc"), d.get("rim_r"))
    v.entries = R.wheel_entries(wid, [(ya_f, True), (ya_r, False)], track, r)
    zl_ = d.get("lamp_z", d["hood0"] - 0.14)
    a = {"light_head_l": (-(nose_w - 0.16), yf - 0.03, zl_), "light_head_r": (nose_w - 0.16, yf - 0.03, zl_),
         "light_tail_l": (-(nose_w - 0.11), yr + 0.03, d["zb"] + 0.42), "light_tail_r": (nose_w - 0.11, yr + 0.03, d["zb"] + 0.42),
         "light_brake_l": (-(nose_w - 0.11), yr + 0.03, d["zb"] + 0.36), "light_brake_r": (nose_w - 0.11, yr + 0.03, d["zb"] + 0.36),
         "indicator_fl": (-(nose_w - 0.15), yf - 0.03, zl_ - 0.14), "indicator_fr": (nose_w - 0.15, yf - 0.03, zl_ - 0.14),
         "indicator_rl": (-(nose_w - 0.11), yr + 0.03, d["zb"] + 0.33), "indicator_rr": (nose_w - 0.11, yr + 0.03, d["zb"] + 0.33),
         "exhaust": (0.38, yr + 0.08, d["zb"] - 0.01), "driver": (-0.36, Y((sc1 + rf1) / 2 - 0.25), H - 0.32)}
    for k, (a_, b_) in enumerate(d["doors"]):
        a[f"door_l_{k + 1}"] = (-hw, Y((a_ + b_) / 2), d["zb"] + 0.05)
        a[f"door_r_{k + 1}"] = (hw, Y((a_ + b_) / 2), d["zb"] + 0.05)
    v.anchors = a
    v.info = {"length": round(L + 0.10, 3), "width": None, "height": round(H, 3), "wheelbase": round(d["wb"], 3), "front_axle_y": round(ya_f, 3), "track": round(track, 3),
              "era": era, "max_speed_kmh": d.get("vmax", 120)}
    v.age = d.get("age", 0.55)
    # the road's film low on the body, and (older cars) rust at the arches
    fns = [R.road_dirt(B, d.get("dirt", 1.0))]
    if d.get("rust", 0) > 0:
        fns.append(R.rust_at_arches(B, d["rust"]))
    mark_dirt([skin] + [q for q in o if q.get("part") in ("bumpers",)], fns)
    return v


# ================================================================ boxes: vans, bus decks, lorry cabs

def box(L, W, H, zb, belt, rail, *, plan_r=0.12, roof_r=0.18, tumble=0.05, arches=(), x_in=0.6, bands=None, windows=(), openings=(), up_f=None, paint="m_car_paint",
        front_rake=0.0, nose_round=0.10, roof_ex=2.4, step=0.12, trim_rows=None, sig=0.03, bot_ends=0.06):
    """A tall square-ended body (y from -L/2 to +L/2): straight sides with a little tumblehome above the belt, a rounded
    roof edge, plan corners of radius plan_r. bands: [(z0, z1, spans)] glass by height (spans in y)."""
    hw = W / 2 - 0.006
    y0, y1 = -L / 2, L / 2
    top = [(y0, H - nose_round), (y0 + nose_round * 0.6, H - 0.01), (y0 + nose_round * 1.2, H), (y1 - nose_round * 1.2, H), (y1, H - nose_round * 0.8)]
    rail_p = [(y0, rail - 0.04 - front_rake), (y0 + 0.12, rail), (y1, rail)]
    belt_p = [(y0, belt), (y1, belt)]
    bot = [(y0, zb + bot_ends), (y0 + 0.2, zb), (y1 - 0.2, zb), (y1, zb + bot_ends)]
    wb_ = [(y0, hw - plan_r * 0.7), (y0 + plan_r * 0.5, hw - plan_r * 0.13), (y0 + plan_r, hw), (y1 - plan_r, hw), (y1 - plan_r * 0.5, hw - plan_r * 0.13), (y1, hw - plan_r * 0.7)]
    wt = [(y0, hw - plan_r * 0.7 - tumble), (y0 + plan_r, hw - tumble), (y1 - plan_r, hw - tumble), (y1, hw - plan_r * 0.7 - tumble)]
    zs = sorted(set([z for b in (bands or []) for z in b[:2]]))
    if up_f is None:
        up_f = sorted(set([0.02] + [round((z - belt) / (rail - belt), 4) for z in zs if belt < z < rail] + [0.98]))
    spec = dict(L=L, top=top, rail=rail_p, belt=belt_p, bot=bot, wb=wb_, wt=wt, sig=sig, bulge=0.004, rs=0.04, arches=list(arches), x_in=x_in, up_f=up_f, low_f=[0.33, 0.66],
                roof_n=5, roof_ex=roof_ex, step=step, breaks=[a for b in (bands or []) for sp in b[2] for a in sp], openings=list(openings), trim_rows=trim_rows or {})
    B = R.Body(spec)
    if bands:
        rb = []
        for (z0, z1, spans) in bands:
            f0, f1 = round((z0 - belt) / (rail - belt), 4), round((z1 - belt) / (rail - belt), 4)
            rb.append((B.row_up(f0), B.row_up(f1), spans))
        spec["bands"] = rb
    return B, spec


def bus_1958_dd(vid="bus_1958_dd_a", era=1956):
    """A half-cab double-deck bus with a rear open platform: front engine, the driver in a cab on the offside beside the
    bonnet, 64 seats. 8.40 m long, 2.44 m wide, 4.38 m high."""
    v = Vehicle(vid, era, "bus")
    L, W = 8.40, 2.44
    hw = W / 2
    r, tw = 0.50, 0.24
    yfa, yra = -3.05, 1.95                          # axles (wheelbase 5.0)
    track_f, track_r = 1.90, 1.78
    bays_low = [(-2.30 + 1.10 * k + 0.07, -2.30 + 1.10 * (k + 1) - 0.07) for k in range(5)]
    bays_up = [(-4.05 + 1.18 * k + 0.07, -4.05 + 1.18 * (k + 1) - 0.07) for k in range(7)]
    # the lower saloon: from behind the front wheels to the tail, with the open platform at the nearside rear corner
    L1 = 4.20 + 2.45
    c1 = (4.20 - 2.45) / 2
    shift = lambda spans: [(a - c1, b - c1) for a, b in spans]   # noqa: E731
    Bl, sl = box(L1, W, 2.42, 0.44, 1.30, 2.06, plan_r=0.22, tumble=0.02, arches=[(yra - c1, r, r + 0.10)], x_in=0.52,
                 bands=[(1.36, 2.00, shift(bays_low))], paint="m_bus_paint", roof_ex=2.0, nose_round=0.02, step=0.17)
    sl["openings"] = [(4.20 - 1.05 - c1, 4.20 - 0.08 - c1, Bl.R_SILL, Bl.R_RAIL - 1, 1, "nosnow_interior")]
    sl["trim_rows"] = {r_: "m_bus_relief" for r_ in range(Bl.row_up(0.98), Bl.NR)}
    lower = Bl.build(R.glass_rules(Bl, sl, "m_bus_paint"), name="lower_deck", cap_front="m_bus_paint", cap_rear="m_bus_paint")
    mark_dirt([lower], [R.road_dirt(Bl, 1.0, height=1.0, spray=0.5)])
    rs.move(lower, 0, c1, 0)
    # the upper deck: the whole length, over the cab
    Bu, su = box(L - 0.10, W, 4.38, 2.30, 2.62, 3.66, plan_r=0.30, tumble=0.07, bands=[(2.68, 3.60, [(a, b) for a, b in bays_up])], paint="m_bus_paint", roof_ex=1.9,
                 nose_round=0.30, bot_ends=0.0, step=0.17)
    su["trim_rows"] = {r_: "m_bus_relief" for r_ in range(Bu.R_WELL + 1, Bu.R_BELT)}
    upper = Bu.build(R.glass_rules(Bu, su, "m_bus_paint"), name="upper_deck", cap_front="m_bus_paint", cap_rear="m_bus_paint")
    rs.move(upper, 0, 0.05, 0)
    o = [lower, upper]
    yb0 = -L / 2 + 0.05                              # the upper deck's front face
    # front windows of the upper deck and its rear emergency window, on the end faces
    for sx in (-1, 1):
        x0, x1 = sorted((sx * 0.06, sx * 0.98))
        o += R.lamp_rect(x0, x1, 2.78, 3.56, yb0 + 0.05, -1, GLC, 0.014, "upper_front_window", bezel="nosnow_black_rubber", r=0.05)
    o += R.lamp_rect(-0.75, 0.75, 2.85, 3.55, 4.20, 1, GLC, 0.014, "upper_rear_window", bezel="nosnow_black_rubber", r=0.05)
    # the half cab (offside, -X): a box with its windscreen, side window and door; the bonnet with the radiator in the middle
    ycab0, ycab1 = -4.12, -2.46
    cab = rs.plate([(ycab0, 1.02, 0.08), (ycab1, 1.02, 0.0), (ycab1, 2.30, 0.0), (ycab0 + 0.10, 2.30, 0.06)], 0.88, "m_bus_paint", "-X", -hw + 0.02, name="cab", part="cab", chamfer=0.02,
                   grid=0.2)
    o.append(cab)
    o += R.lamp_rect(-hw + 0.08, -0.40, 1.62, 2.20, ycab0 - 0.002, -1, GLC, 0.012, "cab_windscreen", bezel="nosnow_black_rubber", r=0.03)
    o.append(rs.plate(rs.rect(ycab0 + 0.30, 1.62, ycab1 - 0.12, 2.20, 0.04), 0.012, GLC, "-X", -hw + 0.015, name="cab_side_window", part="cab", chamfer=0.003, grid=0.0))
    o.append(R.seam if False else rs.tube([(-hw + 0.012, ycab1 - 0.10, 1.05), (-hw + 0.012, ycab1 - 0.10, 2.25)], 0.004, NB, 5, name="cab_door_seam", part="seams"))
    bon = rs.plate([(-0.42, 0.62, 0.02), (0.52, 0.62, 0.02), (0.52, 1.42, 0.06), (-0.42, 1.42, 0.06)], ycab1 - (ycab0 - 0.10), "m_bus_paint", "-Y", ycab0 - 0.10, name="bonnet", part="bonnet",
                   chamfer=0.02, grid=0.2)
    o.append(bon)
    o += R.grille(-0.34, 0.44, 0.75, 1.34, ycab0 - 0.10, -1, 9, CH, NB, "radiator")
    # front wings over both front wheels: a notch for the wheel, up to the cab's floor on the offside, higher on the nearside
    Ra = r + 0.10
    dy = math.sqrt(Ra * Ra - (0.62 - r) ** 2)
    a0 = math.degrees(math.atan2(0.62 - r, -dy))
    a1 = math.degrees(math.atan2(0.62 - r, dy))
    arc = [(yfa + Ra * math.cos(math.radians(t)), r + Ra * math.sin(math.radians(t))) for t in np.linspace(a0, a1, 16)]
    for sx in (-1, 1):
        x0, x1 = (0.52, hw) if sx > 0 else (-hw + 0.02, -0.42)
        zt = 1.30 if sx > 0 else 1.02
        outline = [(ycab0 - 0.06, 0.62, 0.06)] + arc + [(-2.40, 0.62, 0.0), (-2.40, zt, 0.0), (ycab0 - 0.06, zt, 0.08)]
        wing = rs.plate(outline, x1 - x0, "m_bus_paint", "+X", x1, name="front_wing", part="wings", chamfer=0.015, grid=0.2)
        o.append(wing)
        o += R.lamp_round(sx * 0.95, ycab0 - 0.06, 1.18 if sx > 0 else 1.18, 0.10, -1, "emit_head", CH, "head_lamp")
        o += R.lamp_rect(sx * 0.80 - 0.04, sx * 0.80 + 0.04, 0.80, 0.86, ycab0 - 0.06, -1, "emit_indicator", 0.02, "indicator_f")
    o.append(rs.box(-hw + 0.02, hw - 0.02, ycab0 - 0.22, ycab0 - 0.12, 0.52, 0.64, NB, 0.02, "front_bumper", "bumpers"))
    # the platform: its pole, the step and a lamp; the destination box over the front windows
    o.append(rs.tube([(hw - 0.06, 3.62, 0.48), (hw - 0.06, 3.62, 2.36)], 0.022, CH, 8, name="platform_pole", part="platform"))
    o.append(rs.box(hw - 1.05, hw - 0.02, 3.10, 4.18, 0.40, 0.46, "nosnow_steel", 0.01, "platform_step", "platform"))
    o.append(rs.plate(rs.rect(-0.70, 3.66, 0.70, 3.84, 0.02), 0.03, "nosnow_lens_dark", "-Y", yb0 - 0.002, name="destination_blind", part="destination", chamfer=0.004, grid=0.0))
    for sx in (-1, 1):
        o += R.lamp_rect(sx * (hw - 0.14) - 0.06, sx * (hw - 0.14) + 0.06, 0.70, 0.86, 4.21, 1, "emit_tail", 0.03, "tail_lamp", bezel=CH)
        o += R.lamp_rect(sx * (hw - 0.14) - 0.05, sx * (hw - 0.14) + 0.05, 0.92, 1.0, 4.21, 1, "emit_indicator", 0.03, "indicator_r")
    # rear wings (mudguards) and the gutter strips between the decks
    for sx in (-1, 1):
        o.append(rs.tube([(sx * (hw + 0.005), yy, z) for yy, z in ((-2.42, 2.08), (4.15, 2.08))], 0.012, "m_bus_paint", 6, name="rain_strip", part="trim"))
        o.append(rs.tube([(sx * (hw - 0.01), yy, 3.70) for yy in (-4.05, 4.15)], 0.012, "m_bus_paint", 6, name="rain_strip_up", part="trim"))
    # dirt: road film, soot round the exhaust under the cab, rain streaks are the shared layer's
    mark_dirt([cab] + [q for q in o if q.get("part") in ("wings", "bonnet")], [(lambda P, N: 0.7 * (1 - story.ss(0.5, 1.2, P[:, 2])), (0.58, 0.52, 0.45))])
    soot = lambda P, N: np.exp(-np.hypot(P[:, 1] + 3.4, P[:, 2] - 0.6) / 0.6) * 0.6   # noqa: E731
    for q in (cab,) + tuple(q for q in o if q.get("part") == "wings"):
        story.mark(q, soot, (0.35, 0.34, 0.33))
    v.objs = o
    wf = wheel("wheel_heavy_1960_a", r, tw, "truck", 0.30)
    wr = wheel("wheel_heavy_1960_dual_a", r, tw, "truck", 0.30, dual=True)
    v.wheels = {wf.name: wf, wr.name: wr}
    v.entries = R.wheel_entries(wf.name, [(yfa, True)], track_f, r) + R.wheel_entries(wr.name, [(yra, False)], track_r, r)
    v.anchors = {"light_head_l": (-0.95, ycab0 - 0.12, 1.18), "light_head_r": (0.95, ycab0 - 0.12, 1.18), "light_tail_l": (-(hw - 0.14), 4.24, 0.78), "light_tail_r": (hw - 0.14, 4.24, 0.78),
                 "light_brake_l": (-(hw - 0.14), 4.24, 0.74), "light_brake_r": (hw - 0.14, 4.24, 0.74), "indicator_fl": (-0.8, ycab0 - 0.08, 1.39), "indicator_fr": (0.8, ycab0 - 0.08, 1.39),
                 "indicator_rl": (-(hw - 0.14), 4.24, 0.96), "indicator_rr": (hw - 0.14, 4.24, 0.96), "exhaust": (-0.9, ycab0 + 0.6, 0.5), "door_platform": (hw - 0.4, 3.65, 0.46),
                 "driver": (-0.80, ycab0 + 0.7, 2.0)}
    v.info = {"length": L, "width": None, "height": 4.38, "wheelbase": yra - yfa, "front_axle_y": yfa, "track": track_f, "track_rear": track_r, "era": era, "seats": 64, "max_speed_kmh": 64}
    v.age = 0.6
    return v


def bus_1970_dd(vid="bus_1970_dd_a", era=1968):
    """A rear-engine double-deck bus of a municipal fleet: a flat front with a big two-piece windscreen, the entrance
    ahead of the front axle and an exit in the middle (glazed folding doors, kerb side +X), the engine across the back in
    a louvred bustle. 9.50 m long, 2.50 m wide, 4.38 m high, 74 seats."""
    v = Vehicle(vid, era, "bus")
    L, W, H = 9.50, 2.50, 4.38
    hw = W / 2
    r, tw = 0.50, 0.24
    yfa, yra = -2.45, 2.60
    track_f, track_r = 2.02, 1.86
    lw = [(-1.90, -0.82), (-0.74, 0.30), (0.38, 1.40), (1.48, 2.10), (2.95, 4.40)]          # lower deck windows (kerb side has doors in between)
    lw_r = [(-4.30, -3.40), (-1.90, -0.82), (-0.74, -0.30), (1.10, 2.10), (2.95, 4.40)]
    uw = [(-4.40 + 1.25 * k + 0.06, -4.40 + 1.25 * (k + 1) - 0.06) for k in range(7)]
    B, spec = box(L, W, H, 0.38, 1.22, 3.62, plan_r=0.16, tumble=0.05, arches=[(yfa, r, r + 0.08), (yra, r, r + 0.08)], x_in=0.62,
                  bands=[(1.27, 2.08, lw), (2.58, 3.56, uw)], paint="m_bus_paint", roof_ex=2.2, nose_round=0.12, step=0.17)
    # the kerb side has its own lower windows and the two doors: give the -X side the full row of windows, +X the doors
    r_lo0, r_lo1 = B.row_up(round((1.27 - 1.22) / (3.62 - 1.22), 4)), B.row_up(round((2.08 - 1.22) / (3.62 - 1.22), 4))
    spec["openings"] = [(-4.62, -3.52, B.R_SILL, r_lo1, 1, GLC), (0.42, 1.02, B.R_SILL, r_lo1, 1, GLC)] + \
        [(a, b, r_lo0, r_lo1, -1, GLC) for a, b in lw_r] + [(a, b, r_lo0, r_lo1, 1, "m_bus_paint") for a, b in ((-4.3, -3.52), (0.38, 0.42))]
    r_mid0, r_mid1 = r_lo1 + 1, B.row_up(round((2.58 - 1.22) / (3.62 - 1.22), 4))
    spec["trim_rows"] = {rr: "m_bus_relief" for rr in range(r_mid0 - 1, r_mid1)}
    skin = B.build(R.glass_rules(B, spec, "m_bus_paint"), name="body", cap_front="m_bus_paint", cap_rear="m_bus_paint")
    mark_dirt([skin], [R.road_dirt(B, 1.0, height=1.0, spray=0.5)])
    o = [skin]
    yf, yr = -L / 2, L / 2
    o += R.lamp_rect(-hw + 0.10, -0.02, 0.98, 2.10, yf + 0.004, -1, GLC, 0.014, "windscreen_l", bezel="nosnow_black_rubber", r=0.05)
    o += R.lamp_rect(0.02, hw - 0.10, 0.98, 2.10, yf + 0.004, -1, GLC, 0.014, "windscreen_r", bezel="nosnow_black_rubber", r=0.05)
    o += R.lamp_rect(-hw + 0.12, hw - 0.12, 2.62, 3.52, yf + 0.004, -1, GLC, 0.014, "upper_front", bezel="nosnow_black_rubber", r=0.06)
    o.append(rs.plate(rs.rect(-0.85, 2.20, 0.85, 2.46, 0.02), 0.03, "nosnow_lens_dark", "-Y", yf - 0.002, name="destination_blind", part="destination", chamfer=0.004, grid=0.0))
    o.append(rs.box(-hw + 0.04, hw - 0.04, yf - 0.10, yf + 0.02, 0.36, 0.55, "m_car_trim", 0.02, "front_bumper", "bumpers"))
    o += R.grille(-0.55, 0.55, 0.60, 0.85, yf + 0.002, -1, 4, "m_car_trim", NB, "front_grille")
    for sx in (-1, 1):
        o += R.lamp_round(sx * (hw - 0.30), yf + 0.004, 0.72, 0.085, -1, "emit_head", CH, "head_lamp")
        o += R.lamp_rect(sx * (hw - 0.14) - 0.05, sx * (hw - 0.14) + 0.05, 0.86, 0.94, yf + 0.004, -1, "emit_indicator", 0.02, "indicator_f")
        o += R.mirror(B, -4.55, 2.05, sx, 0.22, 0.08, NB, NB, "mirror")
        o.append(rs.tube([(sx * 0.55, yf - 0.014, 1.02), (sx * 0.55 - 0.42, yf - 0.014, 1.40)], 0.008, NB, 5, name="wiper", part="wipers"))
        o += R.lamp_rect(sx * (hw - 0.16) - 0.07, sx * (hw - 0.16) + 0.07, 0.95, 1.20, yr - 0.004, 1, "emit_tail", 0.03, "tail_lamp", bezel="m_car_trim")
        o += R.lamp_rect(sx * (hw - 0.16) - 0.06, sx * (hw - 0.16) + 0.06, 1.24, 1.32, yr - 0.004, 1, "emit_indicator", 0.03, "indicator_r")
    # the engine bustle across the back, louvred; the exhaust out of its offside corner
    o.append(rs.box(-hw + 0.04, hw - 0.04, yr - 0.02, yr + 0.08, 0.36, 0.90, "m_bus_paint", 0.02, "engine_bustle", "engine"))
    o += R.grille(-0.95, 0.95, 0.45, 0.82, yr + 0.08, 1, 7, "m_car_trim", NB, "engine_louvres")
    o.append(rs.tube([(-0.95, yr - 0.4, 0.32), (-1.0, yr + 0.12, 0.30)], 0.04, "nosnow_steel", 8, name="exhaust", part="exhaust"))
    o += R.lamp_rect(-0.75, 0.75, 2.66, 3.48, yr - 0.004, 1, GLC, 0.014, "upper_rear", bezel="nosnow_black_rubber", r=0.05)
    # door leaves: a centre seam on each glazed door, rubber edges; rain strips over the decks' windows
    for (a, b) in ((-4.62, -3.52), (0.42, 1.02)):
        o.append(rs.tube([(hw + 0.004, (a + b) / 2, 0.46), (hw + 0.004, (a + b) / 2, 2.06)], 0.012, "nosnow_black_rubber", 6, name="door_seam", part="doors"))
        o.append(rs.box(hw - 0.06, hw + 0.01, a, b, 0.36, 0.44, "nosnow_steel", 0.006, "door_step", "doors"))
    for sx in (-1, 1):
        for z in (2.14, 3.66):
            o.append(rs.tube([(sx * (hw + 0.004 - (0.03 if z > 3 else 0.0)), yy, z) for yy in (-4.6, 4.6)], 0.012, "m_bus_paint", 6, name="rain_strip", part="trim"))
    soot = lambda P, N: np.exp(-np.hypot(P[:, 0] + 0.95, P[:, 1] - yr) / 0.5) * 0.7 * (P[:, 2] < 1.6)   # noqa: E731
    story.mark(skin, soot, (0.30, 0.29, 0.28))
    v.objs = o
    wf = wheel("wheel_heavy_1960_a", r, tw, "truck", 0.30)
    wr = wheel("wheel_heavy_1960_dual_a", r, tw, "truck", 0.30, dual=True)
    v.wheels = {wf.name: wf, wr.name: wr}
    v.entries = R.wheel_entries(wf.name, [(yfa, True)], track_f, r) + R.wheel_entries(wr.name, [(yra, False)], track_r, r)
    v.anchors = {"light_head_l": (-(hw - 0.30), yf - 0.03, 0.72), "light_head_r": (hw - 0.30, yf - 0.03, 0.72), "light_tail_l": (-(hw - 0.16), yr + 0.03, 1.10),
                 "light_tail_r": (hw - 0.16, yr + 0.03, 1.10), "light_brake_l": (-(hw - 0.16), yr + 0.03, 1.02), "light_brake_r": (hw - 0.16, yr + 0.03, 1.02),
                 "indicator_fl": (-(hw - 0.14), yf - 0.03, 0.90), "indicator_fr": (hw - 0.14, yf - 0.03, 0.90), "indicator_rl": (-(hw - 0.16), yr + 0.03, 1.28),
                 "indicator_rr": (hw - 0.16, yr + 0.03, 1.28), "exhaust": (-1.0, yr + 0.14, 0.30), "door_front": (hw, -4.07, 0.40), "door_centre": (hw, 0.72, 0.40),
                 "driver": (-0.70, -4.20, 2.00)}
    v.info = {"length": L, "width": None, "height": H, "wheelbase": yra - yfa, "front_axle_y": yfa, "track": track_f, "track_rear": track_r, "era": era, "seats": 74, "max_speed_kmh": 75}
    v.age = 0.6
    return v


def van_1968(vid="van_1968_a", era=1963):
    """A forward-control panel van: the driver over the front wheels, a flat front, a sliding side door, two rear doors."""
    v = Vehicle(vid, era, "van")
    L, W, H = 4.30, 1.76, 2.02
    r, tw = 0.33, 0.17
    yfa, yra = -1.52, 0.88
    track = 1.48
    B, spec = box(L, W, H, 0.38, 1.10, 1.82, plan_r=0.14, tumble=0.06, arches=[(yfa, r, r + 0.06), (yra, r, r + 0.06)], x_in=track / 2 - tw / 2 - 0.04,
                  bands=[(1.15, 1.77, [(-1.10, -0.48)])], paint="m_car_paint", roof_ex=2.6, nose_round=0.10, step=0.10)
    skin = B.build(R.glass_rules(B, spec, "m_car_paint"), name="skin")
    o = [skin]
    yf, yr = -L / 2, L / 2
    o += R.lamp_rect(-0.80, -0.03, 1.16, 1.70, yf + 0.012, -1, GLC, 0.012, "windscreen_l", bezel="nosnow_black_rubber", r=0.04)
    o += R.lamp_rect(0.03, 0.80, 1.16, 1.70, yf + 0.012, -1, GLC, 0.012, "windscreen_r", bezel="nosnow_black_rubber", r=0.04)
    o += R.grille(-0.42, 0.42, 0.66, 0.92, yf + 0.004, -1, 5, CH, NB, "grille")
    for sx in (-1, 1):
        o += R.lamp_round(sx * 0.66, yf, 0.80, 0.085, -1, "emit_head", CH, "head_lamp")
        o += R.lamp_rect(sx * 0.66 - 0.04, sx * 0.66 + 0.04, 0.96, 1.02, yf, -1, "emit_indicator", 0.02, "indicator_f", bezel=CH)
        o += R.lamp_rect(sx * 0.80 - 0.05, sx * 0.80 + 0.05, 0.62, 0.82, yr, 1, "emit_tail", 0.025, "tail_lamp", bezel=CH)
        o += R.mirror(B, -1.65, 1.40, sx, 0.13, 0.06, CH, NB, "mirror")
        # wipers
        o.append(rs.tube([(sx * 0.42, yf - 0.012, 1.18), (sx * 0.42 - 0.3, yf - 0.012, 1.45)], 0.006, NB, 5, name="wiper", part="wipers"))
    o.append(R.bumper_bar(B, yf, 0.50, 0.09, 0.05, -1, "m_wheel_paint", 0.2, "bumper_front"))
    o.append(R.bumper_bar(B, yr, 0.50, 0.09, 0.05, 1, "m_wheel_paint", 0.2, "bumper_rear"))
    side = []
    for yy in (-1.15, -0.42, 0.05, 0.98):            # cab door, sliding door
        side.append(R.seam(B, yy, 0.50, 1.80, n=10))
    side.append(rs.bar([(B.side_x(0.5, 1.84) + 0.01, yy, 1.84) for yy in np.linspace(-0.4, 1.9, 8)], 0.02, 0.03, NB, 0.004, "slide_rail", "doors", up=(0, 0, 1)))
    side.append(R.handle(B, -0.55, 1.05, CH))
    side.append(R.handle(B, 0.15, 1.05, CH))
    o += both(side)
    # the rear doors: a centre seam and handles, small windows
    o.append(rs.tube([(0, yr + 0.004, 0.45), (0, yr + 0.004, 1.85)], 0.004, NB, 5, name="rear_seam", part="seams"))
    for sx in (-1, 1):
        x0, x1 = sorted((sx * 0.12, sx * 0.62))
        o += R.lamp_rect(x0, x1, 1.40, 1.75, yr, 1, GLC, 0.01, "rear_window", bezel="nosnow_black_rubber", r=0.03)
    o.append(rs.tube([(0.06, yr + 0.03, 1.10), (0.20, yr + 0.03, 1.10)], 0.011, CH, 6, name="rear_handle", part="handles"))
    o.append(rs.tube([(-0.35, 1.65, 0.36), (-0.37, yr + 0.05, 0.37)], 0.022, "nosnow_steel", 8, name="exhaust", part="exhaust"))
    rr = np.random.RandomState(7)
    for k in range(3):
        yy, zz = rr.uniform(-0.3, 1.9), rr.uniform(0.5, 1.4)
        sx = 1 if k % 2 == 0 else -1
        fit.dent(skin, (sx * B.side_x(yy, zz), yy, zz), rr.uniform(0.12, 0.2), rr.uniform(0.006, 0.012), (-sx, 0, 0))
    mark_dirt([skin], [R.road_dirt(B, 1.1, height=0.9), R.rust_at_arches(B, 0.8)])
    v.objs = o
    wid = "wheel_car_1960_b"
    v.wheels = {wid: wheel(wid, r, tw, "disc", 0.20)}
    v.entries = R.wheel_entries(wid, [(yfa, True), (yra, False)], track, r)
    v.anchors = {"light_head_l": (-0.66, yf - 0.03, 0.80), "light_head_r": (0.66, yf - 0.03, 0.80), "light_tail_l": (-0.80, yr + 0.03, 0.76), "light_tail_r": (0.80, yr + 0.03, 0.76),
                 "light_brake_l": (-0.80, yr + 0.03, 0.68), "light_brake_r": (0.80, yr + 0.03, 0.68), "indicator_fl": (-0.66, yf - 0.03, 0.99), "indicator_fr": (0.66, yf - 0.03, 0.99),
                 "indicator_rl": (-0.80, yr + 0.03, 0.64), "indicator_rr": (0.80, yr + 0.03, 0.64), "exhaust": (-0.37, yr + 0.07, 0.37), "door_l_1": (-0.88, -0.78, 0.4), "door_r_1": (0.88, -0.78, 0.4),
                 "door_r_2": (0.88, 0.5, 0.4), "driver": (-0.42, -1.55, 1.62)}
    v.info = {"length": L + 0.1, "width": None, "height": H, "wheelbase": yra - yfa, "front_axle_y": yfa, "track": track, "era": era, "max_speed_kmh": 105}
    v.age = 0.65
    return v


def lorry_1972_artic(vid="lorry_1972_artic_a", era=1966):
    """An articulated lorry's tractor: a flat-fronted cab over the engine, a ladder chassis, the fifth wheel. Its trailer
    is lorry_1972_artic_a_trailer."""
    v = Vehicle(vid, era, "lorry")
    r, tw = 0.50, 0.24
    yfa, yra = -1.70, 1.50
    track = 1.98
    hw = 1.20
    # the cab
    Lc = 1.75
    cyc = -2.70 + Lc / 2
    B, spec = box(Lc, 2.40, 2.92, 0.80, 1.62, 2.52, plan_r=0.14, tumble=0.07, arches=[(yfa - cyc, r, r + 0.10)], x_in=0.70, bands=[(1.70, 2.45, [(0.10, 0.62)])],
                  paint="m_lorry_paint", roof_ex=2.4, nose_round=0.12, step=0.09)
    cab = B.build(R.glass_rules(B, spec, "m_lorry_paint"), name="cab")
    mark_dirt([cab], [R.road_dirt(B, 1.1, height=1.1)])
    rs.move(cab, 0, cyc, 0)
    o = [cab]
    yf = -2.70
    for sx in (-1, 1):
        x0, x1 = sorted((sx * 0.03, sx * 1.08))
        o += R.lamp_rect(x0, x1, 1.70, 2.42, yf + 0.012, -1, GLC, 0.012, "windscreen", bezel="nosnow_black_rubber", r=0.05)
        o += R.lamp_round(sx * 0.88, yf, 1.02, 0.09, -1, "emit_head", CH, "head_lamp")
        o += R.lamp_rect(sx * 1.05 - 0.05, sx * 1.05 + 0.05, 1.22, 1.30, yf, -1, "emit_indicator", 0.02, "indicator_f", bezel=CH)
        o += R.mirror(B, -0.4 + 0.0, 2.05, sx, 0.20, 0.07, NB, NB, "mirror")
        for q in o[-2:]:
            rs.move(q, 0, cyc, 0)
        o.append(rs.tube([(sx * 0.45, yf - 0.012, 1.72), (sx * 0.45 - 0.35, yf - 0.012, 2.05)], 0.007, NB, 5, name="wiper", part="wipers"))
    o += R.grille(-0.62, 0.62, 0.92, 1.42, yf + 0.004, -1, 8, CH, NB, "grille")
    o.append(rs.box(-hw + 0.02, hw - 0.02, yf - 0.20, yf - 0.06, 0.62, 0.80, NB, 0.02, "bumper", "bumpers"))
    side = [R.seam(B, -0.34 + 0.0, 0.85, 2.48), R.seam(B, 0.72, 0.85, 2.48), R.handle(B, 0.52, 1.55, CH)]
    for q in side:
        rs.move(q, 0, cyc, 0)
    o += both(side)
    # steps under the doors
    for sx in (-1, 1):
        for z in (0.55, 0.92):
            o.append(rs.box(sx * hw - (0.06 if sx > 0 else -0.06), sx * (hw - 0.36), cyc + 0.0, cyc + 0.42, z, z + 0.04, "nosnow_steel", 0.006, "cab_step", "steps"))
    # chassis: two rails, cross members, the fifth wheel, fuel tank, battery box, air tanks, exhaust stack, rear wings
    for sx in (-1, 1):
        o.append(rs.box(sx * 0.42 - 0.05, sx * 0.42 + 0.05, -2.45, 2.15, 0.78, 1.04, NB, 0.006, "chassis_rail", "chassis"))
    for yy in (-0.8, 0.4, 1.4, 2.1):
        o.append(rs.box(-0.42, 0.42, yy - 0.04, yy + 0.04, 0.82, 1.0, NB, 0.006, "cross_member", "chassis"))
    o.append(rs.box(-0.60, 0.60, 0.80, 1.85, 1.04, 1.12, NB, 0.01, "fifth_wheel_mount", "chassis"))
    fw = rs.revolve([(0, 1.12), (0.48, 1.12), (0.48, 1.18), (0.44, 1.21), (0, 1.21)], "Z", (0, 1.30, 0), 28, "nosnow_steel", "fifth_wheel", "chassis")
    o.append(fw)
    o.append(rs.box(-0.08, 0.08, 1.30, 1.80, 1.205, 1.215, NB, 0.0, "fifth_wheel_slot", "chassis"))
    tank = rs.revolve([(0, -0.55), (0.24, -0.55), (0.26, -0.52), (0.26, 0.52), (0.24, 0.55), (0, 0.55)], "Y", (-0.86, -0.15, 0.80), 18, "m_wheel_paint", "fuel_tank", "chassis")
    o.append(tank)
    o.append(rs.box(0.55, 1.05, -0.65, -0.10, 0.58, 1.00, NB, 0.02, "battery_box", "chassis"))
    for sx in (-1, 1):
        o.append(rs.revolve([(0, -0.30), (0.13, -0.30), (0.13, 0.30), (0, 0.30)], "Y", (sx * 0.62, 0.45, 0.80), 14, NB, "air_tank", "chassis"))
    o.append(rs.tube([(0.62, -0.55, 0.85), (0.62, -0.75, 1.05), (0.95, -0.80, 1.20), (0.95, -0.80, 3.05)], 0.055, "nosnow_steel", 10, fillet=0.12, name="exhaust_stack", part="exhaust"))
    o.append(rs.revolve([(0.07, 2.95), (0.075, 2.95), (0.075, 3.12), (0.07, 3.12)], "Z", (0.95, -0.80, 0), 10, NB, "exhaust_cap", "exhaust"))
    for sx in (-1, 1):
        arc = [(yra + (r + 0.10) * math.cos(math.radians(t)), r + (r + 0.10) * math.sin(math.radians(t))) for t in np.linspace(180, 20, 12)]
        guard = rs.bar([(sx * (track / 2 + 0.05), y_, z_) for y_, z_ in arc] + [(sx * (track / 2 + 0.05), yra + 0.75, 0.66)], 0.008, 0.62, NB, 0.002, "rear_wing", "wings", up=(1, 0, 0))
        o.append(guard)
        o.append(rs.box(sx * (track / 2 + 0.05) - 0.3, sx * (track / 2 + 0.05) + 0.3, yra + 0.74, yra + 0.76, 0.20, 0.66, RB, 0.0, "mud_flap", "wings"))
        o.append(rs.box(sx * 0.45 - 0.05, sx * 0.45 + 0.05, 2.12, 2.18, 0.55, 0.95, NB, 0.006, "lamp_bracket", "lamps"))
        o += R.lamp_rect(sx * 0.9 - 0.08, sx * 0.9 + 0.08, 0.66, 0.80, 2.18, 1, "emit_tail", 0.03, "tail_lamp", bezel=NB)
    o.append(rs.box(-1.0, 1.0, 2.14, 2.20, 0.60, 0.85, NB, 0.01, "rear_crossbar", "lamps"))
    mark_dirt([q for q in o if q.get("part") in ("chassis", "wings", "steps")], [(lambda P, N: np.full(len(P), 0.55), (0.55, 0.50, 0.44))])
    v.objs = o
    wf = wheel("wheel_heavy_1960_a", r, tw, "truck", 0.30)
    wr = wheel("wheel_heavy_1960_dual_a", r, tw, "truck", 0.30, dual=True)
    v.wheels = {wf.name: wf, wr.name: wr}
    v.entries = R.wheel_entries(wf.name, [(yfa, True)], track, r) + R.wheel_entries(wr.name, [(yra, False)], 1.80, r)
    v.anchors = {"light_head_l": (-0.88, yf - 0.03, 1.02), "light_head_r": (0.88, yf - 0.03, 1.02), "light_tail_l": (-0.9, 2.22, 0.73), "light_tail_r": (0.9, 2.22, 0.73),
                 "light_brake_l": (-0.9, 2.22, 0.70), "light_brake_r": (0.9, 2.22, 0.70), "indicator_fl": (-1.05, yf - 0.03, 1.26), "indicator_fr": (1.05, yf - 0.03, 1.26),
                 "indicator_rl": (-0.9, 2.22, 0.78), "indicator_rr": (0.9, 2.22, 0.78), "exhaust": (0.95, -0.80, 3.12), "door_l_1": (-hw, cyc + 0.2, 0.55), "door_r_1": (hw, cyc + 0.2, 0.55),
                 "driver": (-0.55, cyc + 0.15, 2.15), "hitch": (0, 1.30, 1.21)}
    v.info = {"length": 4.92, "width": None, "height": 3.12, "wheelbase": yra - yfa, "front_axle_y": yfa, "track": track, "track_rear": 1.80, "era": era, "max_speed_kmh": 80,
              "trailer": vid + "_trailer", "hitch": [0.0, 1.30, 1.21]}
    v.age = 0.65
    return v


def trailer_1972_tilt(vid="lorry_1972_artic_a_trailer", era=1966):
    """A tilt trailer: a steel frame and floor, a proofed canvas over hoops, roped down; tandem axles; landing legs."""
    v = Vehicle(vid, era, "lorry")
    L, hw = 10.0, 1.24
    r, tw = 0.50, 0.24
    axles = (2.55, 3.85)
    kp = -4.0                      # the kingpin, 1 m behind the front
    o = []
    # floor and side rails
    o.append(rs.box(-hw, hw, -5.0, 5.0, 1.30, 1.45, "m_lorry_paint", 0.015, "floor_rails", "frame"))
    for sx in (-1, 1):
        o.append(rs.box(sx * 0.48 - 0.05, sx * 0.48 + 0.05, -4.9, 4.9, 1.0, 1.30, NB, 0.006, "main_beam", "frame"))
        for k in range(15):
            yy = -4.8 + 0.68 * k
            o.append(rs.box(sx * (hw - 0.01) - 0.012, sx * (hw - 0.01) + 0.012, yy - 0.012, yy + 0.012, 1.30, 1.45, NB, 0.0, "rope_hook", "frame"))
    o.append(rs.box(-0.48, 0.48, kp - 0.6, kp + 0.6, 1.21, 1.30, NB, 0.01, "kingpin_plate", "frame"))
    o.append(rs.revolve(rs.disc_profile(0.045, 1.08, 1.21), "Z", (0, kp, 0), 12, "nosnow_steel", "kingpin", "frame"))
    # the tilt: hoops and canvas, sagging a little between the hoops and bellying at the sides
    sec_w, z0, z1 = hw - 0.02, 1.45, 3.92
    n = 9
    hoops = np.linspace(-4.95, 4.95, n)
    canvas_sec = [(-sec_w, z0), (sec_w, z0), (sec_w, z1 - 0.08), (sec_w - 0.08, z1), (-sec_w + 0.08, z1), (-sec_w, z1 - 0.08)]
    tilt = rs.plate([(p[0], p[1], 0.0) for p in canvas_sec], 9.90, "m_canvas", "-Y", -4.95, name="tilt", part="tilt", chamfer=0.02, cuts=list(np.arange(0.1, 9.9, 0.2)), grid=0.22)
    vtx = shapes.verts_of(tilt).astype(np.float64)
    ph = (vtx[:, 1] + 4.95) / (9.90 / (n - 1))
    sag = np.sin(np.pi * (ph % 1.0)) ** 1.5
    top = vtx[:, 2] > z1 - 0.12
    vtx[top, 2] -= 0.06 * sag[top]
    sidep = (np.abs(vtx[:, 0]) > sec_w - 0.1) & (vtx[:, 2] < z1 - 0.1) & (vtx[:, 2] > z0 + 0.05)
    vtx[sidep, 0] += np.sign(vtx[sidep, 0]) * (0.03 * sag[sidep] + 0.014 * fit.field(vtx[sidep], 31, (0.4, 1.4)))
    shapes.set_verts(tilt, vtx.astype(np.float32))
    o.append(tilt)
    for k, yy in enumerate(hoops[1:-1]):                     # straps over the canvas at each hoop
        pts = [(-sec_w - 0.012, yy, z0 + 0.02), (-sec_w - 0.012, yy, z1 - 0.08), (-sec_w + 0.08, yy, z1 + 0.006), (sec_w - 0.08, yy, z1 + 0.006), (sec_w + 0.012, yy, z1 - 0.08),
               (sec_w + 0.012, yy, z0 + 0.02)]
        o.append(rs.bar(pts, 0.006, 0.05, "m_car_trim", 0.002, "tilt_strap", "tilt", up=(0, 1, 0)))
    for sx in (-1, 1):                                       # the tie-down cord along the bottom
        pts = []
        for k in range(14):
            yy = -4.8 + 0.68 * k
            pts += [(sx * (sec_w + 0.02), yy, z0 + 0.05), (sx * (sec_w + 0.02), yy + 0.34, z0 + 0.16)]
        o.append(rs.tube(pts, 0.006, "m_canvas", 5, name="tilt_cord", part="tilt"))
    # running gear: tandem axles on springs, wings, landing legs, lamps, a spare wheel carrier
    for ya in axles:
        for sx in (-1, 1):
            o += rs.leaf_spring(ya, 1.0, 1.1, 6, sx * 0.48, 0.09, "trailer_spring", NB, 0.07, 0.014)
    for sx in (-1, 1):
        arc_y0, arc_y1 = axles[0] - r - 0.15, axles[1] + r + 0.15
        xa, xb = sorted((sx * (hw - 0.62), sx * hw))
        o.append(rs.box(xa, xb, arc_y0, arc_y1, 1.10, 1.14, NB, 0.006, "wing_top", "wings"))
        o.append(rs.box(sx * 0.6 - 0.06, sx * 0.6 + 0.06, -2.7, -2.5, 0.25, 1.05, "m_wheel_paint", 0.01, "landing_leg", "legs"))
        o.append(rs.box(sx * 0.6 - 0.14, sx * 0.6 + 0.14, -2.75, -2.45, 0.22, 0.26, "m_wheel_paint", 0.01, "landing_foot", "legs"))
        o += R.lamp_rect(sx * 0.95 - 0.08, sx * 0.95 + 0.08, 1.12, 1.26, 5.0, 1, "emit_tail", 0.03, "tail_lamp", bezel=NB)
        o.append(rs.box(sx * 0.9 - 0.3, sx * 0.9 + 0.3, axles[1] + 0.68, axles[1] + 0.70, 0.30, 1.0, RB, 0.0, "mud_flap", "wings"))
    o.append(rs.box(-0.6, 0.6, -2.62, -2.58, 0.6, 0.66, "m_wheel_paint", 0.01, "leg_brace", "legs"))
    o.append(rs.box(-hw, hw, 4.92, 5.0, 1.05, 1.30, NB, 0.01, "rear_bar", "frame"))
    mark_dirt([o[0]] + [q for q in o if q.get("part") in ("wings", "legs", "frame")], [(lambda P, N: 0.3 + 0.5 * (1 - story.ss(0.3, 1.5, P[:, 2])), (0.58, 0.52, 0.45))])

    def canvas_dirt(P, N):
        z = P[:, 2]
        streak = story.sample("streaks_rain", P[:, 1] / 2.0, np.clip((3.9 - z) / 2.0, 0.002, 0.998), wrap_v=False)
        low = 1.0 - story.ss(1.5, 2.6, z)
        return np.clip(0.5 * low * (0.4 + story.sample("mud_splash", P[:, 1] / 2.0, np.clip((z - 1.4) / 2.0, 0.002, 0.998), wrap_v=False)) + 0.6 * streak * (np.abs(N[:, 0]) > 0.5), 0, 1)
    story.mark(tilt, canvas_dirt, (0.62, 0.60, 0.55))
    v.objs = o
    wr = wheel("wheel_heavy_1960_dual_a", r, tw, "truck", 0.30, dual=True)
    v.wheels = {wr.name: wr}
    v.entries = R.wheel_entries(wr.name, [(axles[0], False), (axles[1], False)], 1.80, r)
    v.anchors = {"light_tail_l": (-0.95, 5.03, 1.19), "light_tail_r": (0.95, 5.03, 1.19), "light_brake_l": (-0.95, 5.03, 1.15), "light_brake_r": (0.95, 5.03, 1.15),
                 "indicator_rl": (-0.95, 5.03, 1.24), "indicator_rr": (0.95, 5.03, 1.24), "hitch": (0.0, kp, 1.21)}
    v.info = {"length": L, "width": None, "height": 3.93, "wheelbase": axles[1] - axles[0], "front_axle_y": axles[0], "axles": list(axles), "track": 1.80, "era": era, "max_speed_kmh": 80,
              "hitch": [0.0, kp, 1.21]}
    v.notes_extra = "Trailer of lorry_1972_artic_a: its kingpin (hitch) sits on the tractor's fifth wheel (the tractor's hitch). No steering axles."
    v.age = 0.7
    v.bed = (-hw, hw, -5.0, 5.0, 1.45)
    return v


# ================================================================ the 1965 set

C65 = dict(style="1965", wheel_style="disc", tw=0.155, rust=0.6, dirt=1.0, age=0.6)


def set_1965():
    out = []
    # a small two-door car (3.55 m)
    out.append(car("car_1965_a", 1959, dict(C65, L=3.55, W=1.50, H=1.38, wb=2.20, fo=0.62, r=0.275, zb=0.20, hood0=0.74, hood1=0.86, belt0=0.84, belt1=0.86, sc0=0.98, sc1=1.48,
                                           rf1=2.55, rw1=2.98, tail=0.86, roof_w=0.62, rail=1.27, crown=0.09, kind="saloon", doors=[(0.95, 2.10)], windows=[(1.52, 2.08), (2.13, 2.52)],
                                           wheel_id="wheel_car_1960_a", rim_r=0.17, lamps=[(0.56, 0.62, 0.085)], grille_w=0.30, plan_r=0.22, roof_ex=3.0, vmax=115, boot_y=2.95,
                                           tail_lamp_z=(0.50, 0.70), strip_z=0.58)))
    # a family saloon, three boxes, twin head lamps (4.30 m)
    out.append(car("car_1972_a", 1966, dict(C65, L=4.30, W=1.66, H=1.42, wb=2.52, fo=0.78, r=0.30, zb=0.19, hood0=0.78, hood1=0.88, belt0=0.86, belt1=0.90, sc0=1.30, sc1=1.86,
                                           rf1=3.05, rw1=3.55, tail=0.89, roof_w=0.68, rail=1.31, crown=0.07, kind="saloon", doors=[(1.27, 2.32), (2.32, 3.18)], windows=[(1.90, 2.28), (2.36, 3.02)],
                                           wheel_id="wheel_car_1960_b", rim_r=0.20, lamps=[(0.66, 0.66, 0.072), (0.48, 0.66, 0.065)], grille_w=0.40, grille_bars=7, plan_r=0.14, roof_ex=3.6,
                                           vmax=135, boot_y=3.62, tail_lamp_z=(0.50, 0.72), strip_z=0.62, crease=30.0)))
    # the estate of the same family
    out.append(car("car_1972_b", 1967, dict(C65, L=4.38, W=1.66, H=1.44, wb=2.52, fo=0.78, r=0.30, zb=0.19, hood0=0.78, hood1=0.88, belt0=0.86, belt1=0.90, sc0=1.30, sc1=1.86,
                                           rf1=4.20, rw1=4.38, tail=0.92, roof_w=0.68, rail=1.32, crown=0.06, kind="estate", doors=[(1.27, 2.32), (2.32, 3.18)],
                                           windows=[(1.90, 2.28), (2.36, 3.02), (3.10, 4.18)], wheel_id="wheel_car_1960_b", rim_r=0.20, lamps=[(0.66, 0.66, 0.072), (0.48, 0.66, 0.065)],
                                           grille_w=0.40, grille_bars=7, plan_r=0.12, roof_ex=3.6, vmax=130, tail_lamp_z=(0.50, 0.74), strip_z=0.62, crease=30.0, tail_drop=0.02)))
    out.append(van_1968())
    out.append(lorry_1972_artic())
    out.append(trailer_1972_tilt())
    out.append(bus_1970_dd())
    out.append(bus_1958_dd())
    return out


# ================================================================ 1990 to 2050

M95 = dict(style="modern", wheel_style="alloy", tw=0.19, rust=0.0, dirt=0.8, age=0.45, roof_ex=3.0, step=0.075, arch_step=0.05, roof_n=8,
           low_f=[0.12, 0.28, 0.45, 0.62, 0.8, 0.92], up_f=[0.05, 0.35, 0.7, 0.95], crease=55.0)


def box_trailer(vid, era, L=13.6, kp=None, curtain=True, axles=(3.95, 5.25, 6.55 - 0.0)):
    """A modern semi-trailer: a box or curtain-side body on a low chassis, three axles at the back, side guards."""
    v = Vehicle(vid, era, "lorry")
    hw = 1.27
    r, tw = 0.48, 0.30
    kp = kp if kp is not None else -L / 2 + 1.6
    o = []
    z0, z1 = 1.12, 4.0
    body = rs.plate([(-hw, z0, 0.0), (hw, z0, 0.0), (hw, z1, 0.03), (-hw, z1, 0.03)], L, "m_lorry_paint", "-Y", -L / 2, name="trailer_body", part="body", chamfer=0.02,
                    cuts=list(np.arange(0.12, L, 0.12 if curtain else 0.6)), grid=0.4)
    if curtain:              # curtains hang in shallow folds between the straps, and bag a little at the bottom
        vtx = shapes.verts_of(body).astype(np.float64)
        side = (np.abs(vtx[:, 0]) > hw - 0.05) & (vtx[:, 2] > z0 + 0.08) & (vtx[:, 2] < z1 - 0.12)
        ph = (vtx[:, 1] + L / 2) / 0.5
        fold = np.sin(2 * np.pi * ph) * 0.010 + 0.012 * fit.field(vtx, 77, (0.6, 2.2))
        bag = ((z1 - vtx[:, 2]) / (z1 - z0)) ** 2 * 0.02
        vtx[side, 0] += np.sign(vtx[side, 0]) * (fold[side] + bag[side])
        shapes.set_verts(body, vtx.astype(np.float32))
    o.append(body)
    o.append(rs.box(-hw - 0.01, hw + 0.01, -L / 2 - 0.01, L / 2 + 0.01, z1 - 0.10, z1 + 0.02, "nosnow_steel", 0.01, "roof_rail", "body"))
    o.append(rs.box(-hw - 0.01, hw + 0.01, -L / 2 - 0.01, L / 2 + 0.01, z0 - 0.08, z0 + 0.05, "nosnow_steel", 0.01, "floor_rail", "body"))
    if curtain:
        for yy in np.arange(-L / 2 + 0.5, L / 2, 0.75):
            for sx in (-1, 1):
                o.append(rs.box(sx * (hw + 0.012) - 0.008, sx * (hw + 0.012) + 0.008, yy - 0.025, yy + 0.025, z0 - 0.05, z1 - 0.12, "m_car_trim", 0.003, "curtain_strap", "body"))
    for sx in (-1, 1):
        o.append(rs.box(sx * 0.50 - 0.06, sx * 0.50 + 0.06, -L / 2 + 0.3, L / 2 - 0.3, 0.75, z0 - 0.05, NB, 0.006, "main_beam", "chassis"))
        o.append(rs.box(sx * (hw - 0.10) - 0.02, sx * (hw - 0.10) + 0.02, -1.5, axles[0] - r - 0.25, 0.40, 0.75, "m_wheel_paint", 0.006, "side_guard", "guards"))
        o.append(rs.box(sx * 0.62 - 0.06, sx * 0.62 + 0.06, -L / 2 + 2.6, -L / 2 + 2.8, 0.20, 1.05, "m_wheel_paint", 0.01, "landing_leg", "legs"))
        o += R.lamp_rect(sx * 1.05 - 0.10, sx * 1.05 + 0.10, 0.65, 0.85, L / 2 + 0.06, 1, "emit_tail", 0.03, "tail_lamp", bezel=NB)
        for ya in axles:
            o.append(rs.box(sx * (hw - 0.62) if sx > 0 else -hw, sx * hw if sx > 0 else -(hw - 0.62), ya - r - 0.14, ya + r + 0.14, 1.0, 1.04, NB, 0.006, "wing", "wings"))
    o.append(rs.box(-hw + 0.1, hw - 0.1, L / 2 - 0.02, L / 2 + 0.06, 0.42, 0.62, "m_wheel_paint", 0.01, "underrun_bar", "guards"))
    o.append(rs.box(-0.5, 0.5, kp - 0.6, kp + 0.6, 1.08, 1.12, NB, 0.01, "kingpin_plate", "chassis"))
    o.append(rs.revolve(rs.disc_profile(0.045, 0.98, 1.08), "Z", (0, kp, 0), 12, "nosnow_steel", "kingpin", "chassis"))
    if not curtain:
        o.append(rs.tube([(0, L / 2 + 0.004, z0 + 0.1), (0, L / 2 + 0.004, z1 - 0.15)], 0.006, NB, 5, name="door_seam", part="body"))

    def dirt(P, N):
        z = P[:, 2]
        streak = story.sample("streaks_rain", P[:, 1] / 2.0, np.clip((z1 - z) / 2.0, 0.002, 0.998), wrap_v=False)
        low = 1.0 - story.ss(1.0, 2.0, z)
        return np.clip(0.55 * low * (0.4 + story.sample("mud_splash", P[:, 1] / 2.0, np.clip((z - 1.0) / 2.0, 0.002, 0.998), wrap_v=False)) + 0.45 * streak * (np.abs(N[:, 0]) > 0.5), 0, 1)
    story.mark(body, dirt, (0.66, 0.64, 0.60))
    mark_dirt([q for q in o if q.get("part") in ("chassis", "wings", "guards", "legs")], [(lambda P, N: 0.3 + 0.5 * (1 - story.ss(0.3, 1.2, P[:, 2])), (0.58, 0.52, 0.45))])
    v.objs = o
    wr = wheel("wheel_trailer_2000_a", r, tw, "truck", 0.33)          # its own id: the tractor's wheel_heavy_2000_a is larger
    v.wheels = {wr.name: wr}
    v.entries = R.wheel_entries(wr.name, [(a, False) for a in axles], 2.04, r)
    v.anchors = {"light_tail_l": (-1.05, L / 2 + 0.1, 0.75), "light_tail_r": (1.05, L / 2 + 0.1, 0.75), "light_brake_l": (-1.05, L / 2 + 0.1, 0.70), "light_brake_r": (1.05, L / 2 + 0.1, 0.70),
                 "indicator_rl": (-1.05, L / 2 + 0.1, 0.80), "indicator_rr": (1.05, L / 2 + 0.1, 0.80), "hitch": (0.0, kp, 1.08)}
    v.info = {"length": L, "width": None, "height": z1 + 0.02, "wheelbase": axles[-1] - axles[0], "front_axle_y": axles[0], "axles": list(axles), "track": 2.04, "era": era,
              "max_speed_kmh": 90, "hitch": [0.0, kp, 1.08]}
    v.notes_extra = "Semi-trailer: its kingpin (hitch) sits on the tractor's fifth wheel (the tractor's hitch). Single wide tyres, three fixed axles."
    v.age = 0.5
    v.bed = (-hw + 0.03, hw - 0.03, -L / 2 + 0.05, L / 2 - 0.05, z0)
    return v


def lorry_2000_artic(vid="lorry_2000_artic_a", era=1998):
    """A modern tractor unit: a tall cab-over cab with a roof deflector, side skirts, a big wraparound windscreen."""
    v = Vehicle(vid, era, "lorry")
    r, tw = 0.52, 0.32
    yfa, yra = -1.75, 1.95
    track = 2.04
    hw = 1.25
    Lc = 2.30
    cyc = -2.85 + Lc / 2
    B, spec = box(Lc, 2.50, 3.25, 0.95, 1.70, 2.75, plan_r=0.30, tumble=0.10, arches=[(yfa - cyc, r, r + 0.10)], x_in=0.72, bands=[(1.78, 2.65, [(-0.75 + 0.0, -0.05)])],
                  paint="m_lorry_paint", roof_ex=3.0, nose_round=0.18, step=0.10)
    cab = B.build(R.glass_rules(B, spec, "m_lorry_paint"), name="cab")
    mark_dirt([cab], [R.road_dirt(B, 0.9, height=1.2)])
    rs.move(cab, 0, cyc, 0)
    o = [cab]
    yf = -2.85
    o += R.lamp_rect(-hw + 0.16, hw - 0.16, 1.78, 2.62, yf + 0.004, -1, GLC, 0.014, "windscreen", bezel="nosnow_black_rubber", r=0.08)
    o += R.grille(-0.85, 0.85, 1.05, 1.62, yf + 0.004, -1, 6, "m_car_trim", NB, "grille", r=0.04)
    o.append(rs.box(-hw + 0.02, hw - 0.02, yf - 0.14, yf + 0.05, 0.42, 0.95, "m_lorry_paint", 0.04, "bumper", "bumpers"))
    o.append(rs.plate([(-hw + 0.1, 3.20, 0.0), (hw - 0.1, 3.20, 0.0), (hw - 0.25, 3.95, 0.25), (-hw + 0.25, 3.95, 0.25)], 1.5, "m_lorry_paint", "-Y", yf + 0.55, name="roof_deflector",
                      part="deflector", chamfer=0.03, grid=0.3))
    for sx in (-1, 1):
        x0, x1 = sorted((sx * (hw - 0.62), sx * (hw - 0.14)))
        o += R.lamp_rect(x0, x1, 0.62, 0.80, yf - 0.14, -1, "emit_head", 0.03, "head_lamp", bezel="m_car_trim", r=0.03)
        o += R.lamp_rect(sx * (hw - 0.12) - 0.05, sx * (hw - 0.12) + 0.05, 0.84, 0.92, yf - 0.14, -1, "emit_indicator", 0.02, "indicator_f")
        mp = R.mirror(B, -0.85, 2.35, sx, 0.28, 0.09, NB, NB, "mirror")
        for q in mp:
            rs.move(q, 0, cyc, 0)
        o += mp
        o.append(rs.box(sx * hw - (0.03 if sx > 0 else -0.03), sx * (hw - 0.02), -1.1, 1.2, 0.45, 1.05, "m_lorry_paint", 0.03, "side_skirt", "skirts"))
        for z in (0.55, 0.85):
            o.append(rs.box(sx * hw - (0.10 if sx > 0 else -0.10), sx * (hw - 0.45), cyc + 0.2, cyc + 0.62, z, z + 0.04, "nosnow_steel", 0.006, "cab_step", "steps"))
    side = [R.seam(B, 0.05, 1.0, 2.70), R.seam(B, 1.05, 1.0, 2.70), R.handle(B, 0.85, 1.65, "m_car_trim")]
    for q in side:
        rs.move(q, 0, cyc, 0)
    o += both(side)
    for sx in (-1, 1):
        o.append(rs.box(sx * 0.45 - 0.06, sx * 0.45 + 0.06, -2.6, 2.6, 0.70, 1.0, NB, 0.006, "chassis_rail", "chassis"))
        o.append(rs.box(sx * (track / 2 - 0.30), sx * (track / 2 + 0.32) if sx > 0 else -(track / 2 - 0.30), yra - r - 0.2, yra + r + 0.25, 1.06, 1.10, NB, 0.006, "rear_wing", "wings") if sx > 0 else
                 rs.box(-(track / 2 + 0.32), -(track / 2 - 0.30), yra - r - 0.2, yra + r + 0.25, 1.06, 1.10, NB, 0.006, "rear_wing", "wings"))
        o += R.lamp_rect(sx * 0.95 - 0.09, sx * 0.95 + 0.09, 0.66, 0.82, 2.66, 1, "emit_tail", 0.03, "tail_lamp", bezel=NB)
    o.append(rs.box(-0.62, 0.62, 1.20, 2.40, 1.00, 1.08, NB, 0.01, "fifth_wheel_mount", "chassis"))
    o.append(rs.revolve([(0, 1.08), (0.50, 1.08), (0.50, 1.13), (0.46, 1.16), (0, 1.16)], "Z", (0, 1.70, 0), 28, "nosnow_steel", "fifth_wheel", "chassis"))
    o.append(rs.revolve([(0, -0.62), (0.30, -0.62), (0.32, -0.58), (0.32, 0.58), (0.30, 0.62), (0, 0.62)], "Y", (-0.95, 0.10, 0.75), 20, "nosnow_steel", "fuel_tank", "chassis"))
    o.append(rs.box(0.62, 1.20, -0.40, 0.70, 0.55, 1.00, NB, 0.02, "battery_box", "chassis"))
    o.append(rs.tube([(0.70, 0.85, 0.80), (0.70, 0.85, 3.30)], 0.06, "nosnow_steel", 10, name="exhaust_stack", part="exhaust"))
    mark_dirt([q for q in o if q.get("part") in ("chassis", "wings", "steps", "skirts")], [(lambda P, N: 0.25 + 0.5 * (1 - story.ss(0.3, 1.2, P[:, 2])), (0.58, 0.52, 0.45))])
    v.objs = o
    wf = wheel("wheel_heavy_2000_a", r, tw, "truck", 0.33)
    wr = wheel("wheel_heavy_2000_dual_a", r, 0.28, "truck", 0.33, dual=True)
    v.wheels = {wf.name: wf, wr.name: wr}
    v.entries = R.wheel_entries(wf.name, [(yfa, True)], track, r) + R.wheel_entries(wr.name, [(yra, False)], 1.86, r)
    v.anchors = {"light_head_l": (-(hw - 0.38), yf - 0.18, 0.71), "light_head_r": (hw - 0.38, yf - 0.18, 0.71), "light_tail_l": (-0.95, 2.70, 0.74), "light_tail_r": (0.95, 2.70, 0.74),
                 "light_brake_l": (-0.95, 2.70, 0.70), "light_brake_r": (0.95, 2.70, 0.70), "indicator_fl": (-(hw - 0.12), yf - 0.17, 0.88), "indicator_fr": (hw - 0.12, yf - 0.17, 0.88),
                 "indicator_rl": (-0.95, 2.70, 0.80), "indicator_rr": (0.95, 2.70, 0.80), "exhaust": (0.70, 0.85, 3.30), "door_l_1": (-hw, cyc + 0.5, 0.5), "door_r_1": (hw, cyc + 0.5, 0.5),
                 "driver": (-0.6, cyc + 0.3, 2.35), "hitch": (0, 1.70, 1.16)}
    v.info = {"length": 5.6, "width": None, "height": 3.95, "wheelbase": yra - yfa, "front_axle_y": yfa, "track": track, "track_rear": 1.86, "era": era, "max_speed_kmh": 90,
              "trailer": vid + "_trailer", "hitch": [0.0, 1.70, 1.16]}
    v.age = 0.45
    return v


def bus_2000(vid="bus_2000_a", era=1998):
    """A low-floor single-deck bus: a big windscreen to the kerb, glazed doors front and middle (kerb side +X), deep side
    windows, the air-conditioning pod and the engine at the back. 12.0 x 2.55 x 3.05 m, 41 seats."""
    v = Vehicle(vid, era, "bus")
    L, W, H = 12.0, 2.55, 3.05
    hw = W / 2
    r, tw = 0.48, 0.30
    yfa, yra = -3.35, 2.60
    track_f, track_r = 2.10, 1.92
    wins = [(-3.85, -3.0), (-2.65, -1.30), (-1.22, 0.10), (1.45, 2.05), (3.20, 4.40), (4.48, 5.62)]
    wins_l = [(-5.6, -4.3), (-4.22, -2.85)] + [(-2.65, -1.30), (-1.22, 0.10), (0.18, 1.52), (1.60, 2.05), (3.20, 4.40), (4.48, 5.62)]
    B, spec = box(L, W, 2.88, 0.30, 1.00, 2.62, plan_r=0.18, tumble=0.04, arches=[(yfa, r, r + 0.08), (yra, r, r + 0.08)], x_in=0.70, bands=[(1.05, 2.56, wins)], paint="m_bus_paint",
                  roof_ex=3.2, nose_round=0.10, step=0.20)
    rb0, rb1 = B.row_up(round((1.05 - 1.0) / 1.62, 4)), B.row_up(round((2.56 - 1.0) / 1.62, 4))
    spec["openings"] = [(-5.70, -4.45, B.R_SILL, rb1, 1, GLC), (0.20, 1.40, B.R_SILL, rb1, 1, GLC)] + [(a, b, rb0, rb1, -1, GLC) for a, b in wins_l]
    skin = B.build(R.glass_rules(B, spec, "m_bus_paint"), name="body", cap_front="m_bus_paint", cap_rear="m_bus_paint")
    mark_dirt([skin], [R.road_dirt(B, 0.9, height=0.9, spray=0.45)])
    o = [skin]
    yf, yr = -L / 2, L / 2
    o += R.lamp_rect(-hw + 0.08, hw - 0.08, 0.80, 2.55, yf + 0.004, -1, GLC, 0.014, "windscreen", bezel="nosnow_black_rubber", r=0.08)
    o.append(rs.plate(rs.rect(-0.90, 2.60, 0.90, 2.80, 0.02), 0.03, "emit_display", "-Y", yf - 0.002, name="destination_display", part="destination", chamfer=0.004, grid=0.0))
    o.append(rs.box(-hw + 0.03, hw - 0.03, yf - 0.06, yf + 0.04, 0.28, 0.60, "m_car_trim", 0.03, "front_bumper", "bumpers"))
    o.append(rs.box(-hw + 0.03, hw - 0.03, yr - 0.04, yr + 0.06, 0.28, 0.55, "m_car_trim", 0.03, "rear_bumper", "bumpers"))
    o.append(rs.box(-hw + 0.20, hw - 0.20, 3.8, 5.8, 2.86, 3.05, "m_bus_paint", 0.06, "ac_pod", "roof"))
    o += R.grille(-0.95, 0.95, 0.75, 1.80, yr + 0.004, 1, 9, "m_car_trim", NB, "engine_grille", r=0.04)
    o += R.lamp_rect(-0.8, 0.8, 2.05, 2.55, yr + 0.004, 1, GLC, 0.012, "rear_window", bezel="nosnow_black_rubber", r=0.05)
    for sx in (-1, 1):
        x0, x1 = sorted((sx * (hw - 0.08), sx * (hw - 0.40)))
        o += R.lamp_rect(x0, x1, 0.62, 0.74, yf - 0.06, -1, "emit_head", 0.025, "head_lamp", bezel="m_car_trim", r=0.02)
        o += R.lamp_rect(sx * (hw - 0.14) - 0.06, sx * (hw - 0.14) + 0.06, 0.48, 0.56, yf - 0.06, -1, "emit_indicator", 0.02, "indicator_f")
        o += R.lamp_rect(sx * (hw - 0.12) - 0.06, sx * (hw - 0.12) + 0.06, 0.70, 1.40, yr + 0.004, 1, "emit_tail", 0.03, "tail_lamp", bezel="m_car_trim")
        mp = R.mirror(B, -5.75, 2.40, sx, 0.30, 0.10, NB, NB, "mirror")
        o += mp
        o.append(rs.tube([(sx * 0.62, yf - 0.014, 0.88), (sx * 0.62 - 0.48, yf - 0.014, 1.30)], 0.009, NB, 5, name="wiper", part="wipers"))
    for (a, b) in ((-5.70, -4.45), (0.20, 1.40)):
        o.append(rs.tube([(hw + 0.006, (a + b) / 2, 0.36), (hw + 0.006, (a + b) / 2, 2.55)], 0.013, "nosnow_black_rubber", 6, name="door_seam", part="doors"))
    v.objs = o
    wf = wheel("wheel_heavy_2000_b", r, tw, "truck", 0.32)
    wr = wheel("wheel_heavy_2000_dual_b", r, 0.27, "truck", 0.32, dual=True)
    v.wheels = {wf.name: wf, wr.name: wr}
    v.entries = R.wheel_entries(wf.name, [(yfa, True)], track_f, r) + R.wheel_entries(wr.name, [(yra, False)], track_r, r)
    v.anchors = {"light_head_l": (-(hw - 0.24), yf - 0.09, 0.68), "light_head_r": (hw - 0.24, yf - 0.09, 0.68), "light_tail_l": (-(hw - 0.12), yr + 0.04, 1.2), "light_tail_r": (hw - 0.12, yr + 0.04, 1.2),
                 "light_brake_l": (-(hw - 0.12), yr + 0.04, 1.0), "light_brake_r": (hw - 0.12, yr + 0.04, 1.0), "indicator_fl": (-(hw - 0.14), yf - 0.09, 0.52),
                 "indicator_fr": (hw - 0.14, yf - 0.09, 0.52), "indicator_rl": (-(hw - 0.12), yr + 0.04, 0.80), "indicator_rr": (hw - 0.12, yr + 0.04, 0.80), "exhaust": (-0.9, yr + 0.1, 0.25),
                 "door_front": (hw, -5.07, 0.30), "door_centre": (hw, 0.80, 0.30), "driver": (-0.70, -5.10, 1.70)}
    v.info = {"length": L, "width": None, "height": H, "wheelbase": yra - yfa, "front_axle_y": yfa, "track": track_f, "track_rear": track_r, "era": era, "seats": 41, "max_speed_kmh": 85}
    v.age = 0.45
    return v


def tram_2000(vid="tram_2000_a", era=1997):
    """Sparrow class: a low-floor articulated tram in two sections (the front one carries the pantograph, the rear one is
    tram_2000_a_rear, its hitch on the front's): sloping cab ends, deep windows to the floor, sliding plug doors on both
    sides, skirts over the bogies. z = 0 is the rail top."""
    out = []
    for half, sgn in (("", -1), ("_rear", 1)):
        v = Vehicle(vid + half, era, "tram")
        L, W, H = 15.0, 2.65, 3.40
        hw = W / 2
        r, tw = 0.33, 0.10
        wins = [(-5.2, -3.4), (-1.2, 0.6), (2.6, 4.6)] if sgn < 0 else [(-4.6, -2.6), (-0.6, 1.2), (3.4, 5.2)]
        doors = [(-3.2, -1.4), (0.8, 2.4)] if sgn < 0 else [(-2.4, -0.8), (1.4, 3.2)]
        B, spec = box(L, W, 3.38, 0.32, 0.92, 2.60, plan_r=0.30, tumble=0.10, bands=[(0.98, 2.52, wins)], paint="m_bus_paint", roof_ex=3.0, nose_round=0.40, step=0.25)
        rb1 = B.row_up(round((2.52 - 0.92) / 1.68, 4))
        spec["openings"] = [(a, b, B.R_SILL, rb1, 0, GLC) for a, b in doors]
        skin = B.build(R.glass_rules(B, spec, "m_bus_paint"), name="body", cap_front="m_bus_paint", cap_rear="m_bus_paint")
        o = [skin]
        ycab = -L / 2 if sgn < 0 else L / 2
        tw_ = -1 if sgn < 0 else 1
        o += R.lamp_rect(-hw + 0.20, hw - 0.20, 1.10, 2.55, ycab + tw_ * 0.002, tw_, GLC, 0.014, "windscreen", bezel="nosnow_black_rubber", r=0.18)
        o.append(rs.plate(rs.rect(-0.80, 2.62, 0.80, 2.82, 0.02), 0.03, "emit_display", "-Y" if tw_ < 0 else "+Y", ycab + tw_ * 0.004, name="destination_display", part="destination",
                          chamfer=0.004, grid=0.0))
        for sx in (-1, 1):
            x0, x1 = sorted((sx * (hw - 0.12), sx * (hw - 0.45)))
            o += R.lamp_rect(x0, x1, 0.62, 0.74, ycab, tw_, "emit_head", 0.025, "head_lamp", bezel="m_car_trim", r=0.02)
            o += R.lamp_rect(x0, x1, 0.80, 0.86, ycab, tw_, "emit_tail", 0.02, "tail_lamp")
            o.append(rs.box(sx * (hw + 0.002) - 0.01, sx * (hw + 0.002) + 0.01, -L / 2 + 0.3, L / 2 - 0.3, 0.30, 0.34, "m_car_trim", 0.004, "skirt_edge", "skirts"))
        o.append(rs.box(-hw + 0.05, hw - 0.05, ycab - tw_ * 0.05 - 0.03, ycab - tw_ * 0.05 + 0.03, 0.30, 0.55, "m_car_trim", 0.02, "coupler_cover", "bumpers"))
        if sgn < 0:     # roof: the pantograph's frame and the equipment pods
            o.append(rs.box(-0.75, 0.75, 1.0, 4.8, 3.38, 3.62, "m_bus_paint", 0.05, "roof_pod", "roof"))
            o.append(rs.box(-0.55, 0.55, -2.2, -0.5, 3.38, 3.50, "m_car_trim", 0.03, "pantograph_base", "roof"))
        else:
            o.append(rs.box(-0.75, 0.75, -4.8, -1.0, 3.38, 3.62, "m_bus_paint", 0.05, "roof_pod", "roof"))
        if sgn < 0:     # the bellows of the articulation, on the front section's rear end
            o.append(rs.box(-hw + 0.12, hw - 0.12, L / 2 - 0.02, L / 2 + 0.14, 0.40, 3.20, "nosnow_black_rubber", 0.06, "articulation", "articulation"))
        mark_dirt([skin], [R.road_dirt(B, 0.6, arches=False, height=0.7)])
        v.objs = o
        wid = "wheel_tram_2000_a"
        v.wheels = {wid: wheel(wid, r, tw, "tram", 0.20)}
        ys = (-4.6, -3.0, 3.0, 4.6) if sgn < 0 else (-4.6, -3.0, 3.0, 4.6)
        v.entries = R.wheel_entries(wid, [(y, False) for y in ys], 1.435 + 0.07, r)
        hy = L / 2 + 0.08 if sgn < 0 else -L / 2 - 0.08
        v.anchors = {"light_head_l": (-(hw - 0.28), ycab + tw_ * 0.03, 0.68), "light_head_r": (hw - 0.28, ycab + tw_ * 0.03, 0.68),
                     "light_tail_l": (-(hw - 0.28), ycab + tw_ * 0.03, 0.83), "light_tail_r": (hw - 0.28, ycab + tw_ * 0.03, 0.83), "hitch": (0.0, hy, 0.6),
                     "driver": (-0.4, ycab - tw_ * 0.9, 2.0)}
        for k, (a, b) in enumerate(doors):
            v.anchors[f"door_l_{k + 1}"] = (-hw, (a + b) / 2, 0.32)
            v.anchors[f"door_r_{k + 1}"] = (hw, (a + b) / 2, 0.32)
        v.info = {"length": L, "width": None, "height": 3.62, "wheelbase": 7.6, "front_axle_y": -4.6, "axles": list(ys), "track": 1.505, "era": era, "seats": 34, "max_speed_kmh": 70,
                  "hitch": [0.0, hy, 0.6]}
        if sgn < 0:
            v.info["trailer"] = vid + "_rear"
            v.notes_extra = ("Front section of the Sparrow tram: z = 0 is the rail top. Its rear section is tram_2000_a_rear, whose hitch meets this one's. Wheels are the bogies' wheels, "
                             "hidden behind the skirts (fixed, the engine need not steer them). The pantograph is drawn folded flat (P2: a rotor part).")
        else:
            v.notes_extra = "Rear section of the Sparrow tram (tram_2000_a): its hitch meets the front section's."
        v.age = 0.4
        out.append(v)
    return out


def wing(ya, r, xc, w, y_front, y_back, z_front, z_back, slot="m_car_paint", name="wing"):
    """A separate mudguard over a wheel at (y = ya, z = r): a crowned sheet sweeping from z_front ahead of the wheel over
    it and down to z_back behind (onto a running board), centred at x = xc, w wide."""
    R_ = r + 0.10
    pts = [(xc, y_front, z_front)]
    for t in np.linspace(168, 12, 10):
        a = math.radians(t)
        pts.append((xc, ya + R_ * math.cos(a), r + R_ * math.sin(a)))
    pts.append((xc, y_back, z_back))
    pts = rs.fillet_path(pts, 0.25, 3)
    sec = [(-0.012, -w / 2), (0.0, -w / 2), (0.05, -w * 0.32), (0.075, 0.0), (0.05, w * 0.32), (0.0, w / 2), (-0.012, w / 2), (0.035, w * 0.30), (0.055, 0.0), (0.035, -w * 0.30)]
    rs.material(slot)
    ob = shapes.sweep(sec, pts, name=name, mat=slot, part="wings", up=(1, 0, 0))
    rs.recalc(ob)
    rs.sharp(ob, 40.0)
    return ob


def car_1930s(vid, era, d):
    """A car of the 1930s: car() makes the body (high, narrow, upright), then separate wings over the wheels joined by
    running boards, a tall chrome radiator shell, free-standing head lamps on a bar, a blade bumper, a spare wheel."""
    v = car(vid, era, dict(d, style="1930", flank_strip=False, step=d.get("step", 0.18), arch_step=d.get("arch_step", 0.11)))
    B = v.B
    L = d["L"]
    y0 = -L / 2
    r = d["r"]
    ya_f, ya_r = y0 + d["fo"], y0 + d["fo"] + d["wb"]
    track = v.info["track"]
    xc = track / 2
    ww = d["tw"] + 0.16
    zrb = d.get("board_z", d["zb"] + 0.10)
    o = []
    for sx in (-1, 1):
        o.append(wing(ya_f, r, sx * xc, ww, y0 + 0.02, ya_f + r + 0.42, d.get("wing_front_z", r + 0.18), zrb + 0.03, "m_car_paint", "front_wing"))
        o.append(wing(ya_r, r, sx * xc, ww, ya_r - r - 0.30, y0 + L - 0.05, zrb + 0.03, r + 0.12, "m_car_paint", "rear_wing"))
        xa, xb = sorted((sx * (xc - ww / 2 + 0.02), sx * (xc + ww / 2 - 0.02)))
        o.append(rs.box(xa, xb, ya_f + r + 0.30, ya_r - r - 0.20, zrb, zrb + 0.03, "m_car_trim", 0.006, "running_board", "boards"))
        for k in range(5):           # the board's rubber treads
            yy = ya_f + r + 0.38 + (ya_r - ya_f - 2 * r - 0.6) * k / 4
            o.append(rs.box(xa + 0.02, xb - 0.02, yy - 0.01, yy + 0.01, zrb + 0.03, zrb + 0.036, NB, 0.0, "board_tread", "boards"))
        # head lamps on a cross bar between the wings
        o += R.lamp_round(sx * 0.42, y0 + 0.22, d["hood0"] - 0.02, 0.11, -1, "emit_head", CH, "head_lamp", depth=0.16)
        o.append(rs.revolve([(0, -0.12), (0.115, -0.10), (0.12, 0.0), (0, 0.02)], "Y", (sx * 0.42, y0 + 0.32, d["hood0"] - 0.02), 16, d.get("lamp_body", CH), "lamp_bowl", "lamps"))
        o += R.lamp_round(sx * (xc + 0.02), y0 + L - 0.02, zrb + 0.42, 0.04, 1, "emit_tail", CH, "tail_lamp")
    o.append(rs.tube([(-0.55, y0 + 0.30, d["hood0"] - 0.16), (0.55, y0 + 0.30, d["hood0"] - 0.16)], 0.018, CH, 8, name="lamp_bar", part="lamps"))
    # the radiator: a tall chrome shell with a dark core and vertical slats, a cap on top
    rw, rz0, rz1 = d.get("rad_w", 0.30), d["zb"] + 0.18, d["hood0"] + 0.04
    o.append(rs.plate([(-rw, rz0, 0.03), (rw, rz0, 0.03), (rw, rz1, 0.06), (-rw, rz1, 0.06)], 0.08, CH, "-Y", y0 - 0.03, name="radiator_shell", part="grille", chamfer=0.01, grid=0.0))
    o += R.grille(-rw + 0.04, rw - 0.04, rz0 + 0.04, rz1 - 0.04, y0 - 0.032, -1, 9, CH, NB, "radiator_core", vertical=True)
    o.append(rs.revolve(rs.disc_profile(0.025, rz1, rz1 + 0.05), "Z", (0, y0 + 0.02, 0), 10, CH, "radiator_cap", "grille"))
    o.append(R.bumper_bar(B, y0 - 0.10, d["zb"] + 0.12, 0.05, 0.03, -1, CH, 0.0, "bumper_front", out=-0.18))
    o.append(R.bumper_bar(B, y0 + L + 0.10, d["zb"] + 0.16, 0.05, 0.03, 1, CH, 0.0, "bumper_rear", out=-0.18))
    if d.get("spare", True):        # the spare wheel on the boot
        sp = R.wheel_mesh("_spare", r, d["tw"], d.get("wheel_style", "disc"), d.get("rim_r"))
        sp.data.transform(Matrix.Rotation(math.pi / 2, 4, "Z"))
        rs.move(sp, 0, y0 + L + 0.10, r + 0.30)
        o.append(sp)
    mark_dirt([q for q in o if q.get("part") in ("wings", "boards")], [R.road_dirt(B, 1.0, height=0.9)])
    v.objs += o
    v.anchors.update({"light_head_l": (-0.42, y0 + 0.08, d["hood0"] - 0.02), "light_head_r": (0.42, y0 + 0.08, d["hood0"] - 0.02),
                      "light_tail_l": (-(xc + 0.02), y0 + L + 0.03, zrb + 0.42), "light_tail_r": (xc + 0.02, y0 + L + 0.03, zrb + 0.42)})
    return v


def set_1995():
    out = []
    # a rounded five-door hatchback of the 1990s (4.0 m)
    out.append(car("car_1995_a", 1993, dict(M95, L=4.02, W=1.70, H=1.42, wb=2.47, fo=0.82, r=0.305, zb=0.15, zb_f=0.22, zb_r=0.26, hood0=0.74, hood1=0.96, belt0=0.97, belt1=1.04,
                                           sc0=1.02, sc1=1.86, rf1=3.62, rw1=4.02, tail=1.05, roof_w=0.60, rail=1.33, crown=0.05, kind="hatch", tail_drop=0.12,
                                           doors=[(1.02, 2.05), (2.05, 2.92)], windows=[(1.88, 2.03), (2.09, 2.88), (2.96, 3.50)], wheel_id="wheel_car_1995_a", rim_r=0.19,
                                           plan_r=0.13, lamp_z=0.66, vmax=170, sig={"top": 0.06, "rail": 0.05, "belt": 0.05, "bot": 0.05, "wb": 0.04, "wt": 0.06},
                                           tail_lamp_z=(0.80, 1.00), handle_slot="m_car_trim")))
    # a compact SUV of the 2010s (4.45 m)
    out.append(car("car_2012_a", 2010, dict(M95, L=4.45, W=1.82, H=1.65, wb=2.65, fo=0.90, r=0.36, tw=0.22, zb=0.22, zb_f=0.34, zb_r=0.36, hood0=0.86, hood1=1.06, belt0=1.06, belt1=1.13,
                                           sc0=1.12, sc1=1.95, rf1=4.25, rw1=4.45, tail=1.0, roof_w=0.70, rail=1.53, crown=0.05, kind="suv", tail_drop=0.10, doors=[(1.12, 2.30), (2.30, 3.25)],
                                           windows=[(1.97, 2.26), (2.34, 3.20), (3.28, 3.95)], wheel_id="wheel_car_2010_a", rim_r=0.25, plan_r=0.30, lamp_z=0.84, vmax=190,
                                           sig={"top": 0.08, "rail": 0.06, "belt": 0.06, "bot": 0.06, "wb": 0.06, "wt": 0.06}, tail_lamp_z=(0.98, 1.16), crease=40.0,
                                           handle_slot="m_car_trim")))
    # a high-roof panel van (5.9 m)
    out.append(car("van_2000_a", 1998, dict(M95, L=5.90, W=2.00, H=2.50, wb=3.65, fo=1.00, r=0.35, tw=0.22, zb=0.22, zb_f=0.34, zb_r=0.40, hood0=0.98, hood1=1.18, belt0=1.18, belt1=1.20,
                                           sc0=0.90, sc1=1.75, rf1=5.75, rw1=5.90, tail=1.0, roof_w=0.88, rail=2.32, crown=0.08, kind="suv", tail_drop=0.04,
                                           doors=[(0.90, 1.85), (2.05, 3.30)], windows=[(1.78, 1.86)], wheel_id="wheel_van_2000_a", rim_r=0.23, wheel_style="disc", plan_r=0.28, lamp_z=0.98,
                                           vmax=150, sig={"top": 0.08, "rail": 0.06, "belt": 0.05, "bot": 0.05, "wb": 0.06, "wt": 0.06}, tail_lamp_z=(0.70, 1.10), crease=40.0,
                                           handle_slot="m_car_trim", age=0.55, dirt=1.0)))
    out.append(lorry_2000_artic())
    out.append(box_trailer("lorry_2000_artic_a_trailer", 1998))
    out.append(bus_2000())
    out += tram_2000()
    # a driverless pod (3.4 m): glass over the whole top, the same both ways round, no driver
    out.append(car("pod_2045_a", 2040, dict(M95, L=3.40, W=1.70, H=1.70, wb=2.30, fo=0.55, r=0.30, tw=0.19, zb=0.20, zb_f=0.40, zb_r=0.40, hood0=0.90, hood1=1.00, belt0=0.98, belt1=0.98,
                                           sc0=0.42, sc1=1.05, rf1=3.0, rw1=3.40, tail=1.0, roof_w=0.70, rail=1.55, crown=0.10, kind="suv", tail_drop=0.30, doors=[(1.05, 2.35)],
                                           windows=[(1.08, 2.32)], wheel_id="wheel_pod_2045_a", rim_r=0.22, plan_r=0.42, lamp_z=0.82, vmax=60, roof_slot=GLC,
                                           sig={"top": 0.14, "rail": 0.12, "belt": 0.10, "bot": 0.08, "wb": 0.10, "wt": 0.10}, tail_lamp_z=(0.86, 0.96), crease=50.0,
                                           handle_slot="m_car_trim", age=0.3, dirt=0.6, mirrors=False)))
    return out


# ================================================================ 1935

C35 = dict(style="1930", wheel_style="disc", tw=0.13, rust=0.3, dirt=1.0, age=0.6, flank_strip=False, roof_ex=2.6, crease=40.0)


def lorry_1932(vid="lorry_1932_a", era=1930, body="flat"):
    """A bonneted flatbed lorry of the 1930s: a long bonnet with a tall radiator between separate wings, a square cab, a
    timber flatbed with drop sides and a sheeted load, single rear wheels."""
    v = Vehicle(vid, era, "lorry")
    L = 6.5
    r, tw = 0.45, 0.16
    yfa, yra = -2.45, 1.55
    track = 1.70
    y0 = -L / 2
    o = []
    # radiator, bonnet, cab, mudguards and lamps: built as a coachbuilder built them (rv_cab.py)
    import rv_cab
    front, fa, ycab1 = rv_cab.bonneted(dict(y0=y0 + 0.17, bon_len=1.15, bon_w0=0.33, bon_w1=0.37, bon_z0=0.92, bon_z1=1.58, rad_w=0.30, rad_z0=0.80, rad_z1=1.62,
                                            cab_len=0.90, cab_hw=0.98, cab_z0=0.95, waist=1.62, roof=2.42, rake=6.0, ya=yfa, r=r, track=track, wing_w=0.32,
                                            board_y1=y0 + 2.50, board_z=0.86, chassis_z0=0.62, chassis_z1=0.84, style=1932))
    o += front
    # the chassis and the flatbed with drop sides, a sheeted load
    for sx in (-1, 1):
        o.append(rs.box(sx * 0.42 - 0.04, sx * 0.42 + 0.04, y0 + 0.4, L / 2 - 0.1, 0.62, 0.84, NB, 0.006, "chassis_rail", "chassis"))
        o.append(rs.box(sx * (track / 2 - 0.16) if sx > 0 else -(track / 2 + 0.16), sx * (track / 2 + 0.16) if sx > 0 else -(track / 2 - 0.16), yra - r - 0.1, yra + r + 0.1, 1.00, 1.03, NB, 0.006,
                        "rear_wing", "wings"))
    yb0 = y0 + 2.62
    cb = None
    if body == "flat":
        o.append(rs.box(-1.05, 1.05, yb0, L / 2, 1.04, 1.14, "m_wood", 0.01, "bed", "bed"))
        for sx in (-1, 1):
            o.append(rs.box(sx * 1.05 - 0.03, sx * 1.05 + 0.03, yb0, L / 2, 1.14, 1.50, "m_lorry_paint", 0.008, "drop_side", "bed"))
        o.append(rs.box(-1.05, 1.05, L / 2 - 0.06, L / 2, 1.14, 1.50, "m_lorry_paint", 0.008, "tailboard", "bed"))
        o.append(rs.box(-1.02, 1.02, yb0 - 0.03, yb0 + 0.03, 1.14, 2.10, "m_lorry_paint", 0.008, "headboard", "bed"))
        load = rs.plate([(-0.98, 1.14, 0.0), (0.98, 1.14, 0.0), (0.92, 1.90, 0.25), (-0.92, 1.90, 0.25)], L / 2 - yb0 - 0.25, "m_canvas", "-Y", yb0 + 0.10, name="sheeted_load", part="load",
                        chamfer=0.04, cuts=list(np.arange(0.2, 3.5, 0.2)), grid=0.25)
        vt = shapes.verts_of(load).astype(np.float64)
        vt[:, 2] += 0.04 * fit.field(vt, 13, (0.3, 1.0)) * (vt[:, 2] > 1.3)
        shapes.set_verts(load, vt.astype(np.float32))
        o.append(load)
        for yy in np.linspace(yb0 + 0.4, L / 2 - 0.4, 4):
            o.append(rs.tube([(-1.08, yy, 1.30), (-0.93, yy, 1.92), (0.93, yy, 1.92), (1.08, yy, 1.30)], 0.008, "m_canvas", 5, name="rope", part="load"))
    else:
        zf = {"tipper": 1.05, "bulk": 1.05, "tanker": 0.84, "timber": 0.86, "box": 1.0}[body]
        kw = {"ram": (0.0, yb0 + 0.35)} if body in ("tipper", "bulk") else {}
        cb = _cargo_body(body, 1.05, yb0, L / 2 - 0.04, zf, 1932, seed=7, **kw)
        o += cb.objs
        if body in ("box", "timber"):           # bearers between the chassis and the floor
            for yy in np.arange(yb0 + 0.2, L / 2 - 0.1, 0.6):
                o.append(rs.box(-0.55, 0.55, yy - 0.04, yy + 0.04, 0.84, zf - 0.07 if body == "box" else zf - 0.02, NB, 0.004, "bearer", "chassis"))
    zl = 1.0 if body == "flat" else 0.80             # a cargo body has no tailboard: the lamps go on the rear cross member
    o.append(rs.box(-1.0, 1.0, L / 2 - 0.08, L / 2, 0.72, 0.86, NB, 0.008, "rear_cross_member", "chassis"))
    for sx in (-1, 1):
        o += R.lamp_round(sx * 0.92, L / 2 + 0.02, zl, 0.04, 1, "emit_tail", CH, "tail_lamp")
    mark_dirt([q for q in o if q.get("part") in ("chassis", "wings", "bed")], [(lambda P, N: 0.3 + 0.5 * (1 - story.ss(0.5, 1.5, P[:, 2])), (0.58, 0.52, 0.45))])
    v.objs = o
    wid = "wheel_lorry_1930_a"
    v.wheels = {wid: wheel(wid, r, tw, "truck", 0.26)}
    v.entries = R.wheel_entries(wid, [(yfa, True), (yra, False)], track, r)
    v.anchors = dict(fa)
    v.anchors.update({"light_tail_l": (-0.92, L / 2 + 0.05, zl), "light_tail_r": (0.92, L / 2 + 0.05, zl), "light_brake_l": (-0.92, L / 2 + 0.05, zl - 0.06),
                      "light_brake_r": (0.92, L / 2 + 0.05, zl - 0.06), "indicator_rl": (-0.92, L / 2 + 0.05, zl + 0.08), "indicator_rr": (0.92, L / 2 + 0.05, zl + 0.08),
                      "exhaust": (0.6, L / 2 - 1.5, 0.55)})
    v.info = {"length": L, "width": None, "height": 2.55, "wheelbase": yra - yfa, "front_axle_y": yfa, "track": track, "era": era, "max_speed_kmh": 50}
    v.age = 0.65
    v.bed = (-1.02, 1.02, yb0 + 0.03, L / 2 - 0.06, 1.14)       # inside the drop sides: the floor the load stands on
    _apply_body(v, cb)
    return v


def set_1935():
    out = []
    # a rounded saloon with running boards (4.1 m), and an upright square saloon (3.9 m)
    out.append(car_1930s("car_1936_a", 1934, dict(C35, L=4.10, W=1.30, track=1.42, H=1.62, wb=2.75, fo=0.62, r=0.34, zb=0.36, hood0=1.12, hood1=1.18, belt0=1.18, belt1=1.12, sc0=1.42, sc1=1.62,
                                                 rf1=3.05, rw1=3.85, tail=0.95, roof_w=0.56, rail=1.52, crown=0.08, kind="saloon", doors=[(1.62, 2.38), (2.38, 3.10)],
                                                 windows=[(1.66, 2.33), (2.43, 2.98)], wheel_id="wheel_car_1930_a", rim_r=0.22, plan_r=0.20, sig={"top": 0.10, "rail": 0.08, "belt": 0.06,
                                                 "bot": 0.05, "wb": 0.06, "wt": 0.08}, vmax=105, x_in=0.5, rad_w=0.26, board_z=0.42)))
    out.append(car_1930s("car_1932_a", 1930, dict(C35, L=3.90, W=1.28, track=1.40, H=1.72, wb=2.62, fo=0.55, r=0.34, zb=0.38, hood0=1.15, hood1=1.20, belt0=1.20, belt1=1.18, sc0=1.42, sc1=1.48,
                                                 rf1=3.60, rw1=3.85, tail=1.05, roof_w=0.57, rail=1.62, crown=0.06, kind="saloon", doors=[(1.48, 2.30), (2.30, 3.10)],
                                                 windows=[(1.52, 2.25), (2.35, 3.05), (3.12, 3.52)], wheel_id="wheel_car_1930_a", rim_r=0.22, wheel_style="artillery", plan_r=0.10,
                                                 sig={"top": 0.04, "rail": 0.03, "belt": 0.04, "bot": 0.04, "wb": 0.03, "wt": 0.03}, vmax=90, rad_w=0.24, board_z=0.44, roof_ex=4.0,
                                                 crease=30.0)))
    # a small delivery van on the saloon's front: a box body behind the cab
    out.append(car_1930s("van_1935_a", 1933, dict(C35, L=4.30, W=1.50, track=1.46, H=2.08, wb=2.80, fo=0.60, r=0.34, zb=0.38, hood0=1.15, hood1=1.22, belt0=1.22, belt1=1.22, sc0=1.40, sc1=1.52,
                                                 rf1=4.20, rw1=4.30, tail=1.2, roof_w=0.70, rail=1.62, crown=0.10, kind="estate", doors=[(1.52, 2.15), (2.30, 4.20)],
                                                 windows=[(1.56, 2.12)], wheel_id="wheel_car_1930_a", rim_r=0.22, plan_r=0.10, sig={"top": 0.05, "rail": 0.03, "belt": 0.04, "bot": 0.04,
                                                 "wb": 0.03, "wt": 0.03}, vmax=80, rad_w=0.26, board_z=0.44, roof_ex=3.2, spare=False, tail_drop=0.0)))
    out.append(lorry_1932())
    out.append(bus_1958_dd("bus_1932_dd_a", 1930))
    return out


# ================================================================ 1905

def seat(x0, x1, y, z, depth=0.45, back=0.55, slot="m_car_trim", facing=-1, name="seat"):
    """A buttoned bench: a cushion and a back behind it (facing -Y by default)."""
    o = [rs.box(x0, x1, y - depth / 2, y + depth / 2, z, z + 0.14, slot, 0.04, name + "_cushion", "seats")]
    yb = y - facing * depth / 2
    o.append(rs.box(x0, x1, min(yb, yb - facing * 0.12), max(yb, yb - facing * 0.12), z + 0.08, z + 0.08 + back, slot, 0.04, name + "_back", "seats"))
    return o


def railing(x0, x1, y0, y1, z, h, slot="m_car_trim", posts=0.5, name="railing"):
    """A railing round a rectangle at height z (top rail at z + h), with posts every `posts` metres."""
    o = []
    pts = [(x0, y0, z + h), (x1, y0, z + h), (x1, y1, z + h), (x0, y1, z + h)]
    o.append(rs.tube(pts, 0.018, slot, 6, name=name + "_rail", part="railing", closed=True))
    for (xa, ya), (xb, yb) in zip([(x0, y0), (x1, y0), (x1, y1), (x0, y1)], [(x1, y0), (x1, y1), (x0, y1), (x0, y0)]):
        n = max(1, int(math.hypot(xb - xa, yb - ya) / posts))
        for k in range(n):
            t = k / n
            o.append(rs.tube([(xa + (xb - xa) * t, ya + (yb - ya) * t, z), (xa + (xb - xa) * t, ya + (yb - ya) * t, z + h)], 0.012, slot, 5, name=name + "_post", part="railing"))
    return o


def car_1908(vid="car_1908_a", era=1906):
    """An open touring car: a brass radiator and a short bonnet, an open tub with two buttoned benches, a folded hood,
    an upright windscreen, cycle wings and running boards, artillery wheels."""
    v = Vehicle(vid, era, "car")
    L, hw = 3.85, 0.80
    r, tw = 0.42, 0.10
    yfa, yra = -1.35, 1.25
    track = 1.40
    y0 = -L / 2
    o = []
    for sx in (-1, 1):
        o.append(rs.box(sx * 0.40 - 0.035, sx * 0.40 + 0.035, y0 + 0.15, L / 2 - 0.15, 0.52, 0.66, NB, 0.006, "frame", "chassis"))
    # bonnet: louvred sides, a rounded top
    bon = rs.plate([(-0.42, 0.66, 0.0), (0.42, 0.66, 0.0), (0.42, 1.02, 0.06), (0.30, 1.12, 0.06), (-0.30, 1.12, 0.06), (-0.42, 1.02, 0.06)], 0.85, "m_car_paint", "-Y", y0 + 0.12, name="bonnet",
                   part="bonnet", chamfer=0.01, grid=0.15)
    o.append(bon)
    for sx in (-1, 1):
        for k in range(6):
            yy = y0 + 0.28 + 0.1 * k
            o.append(rs.box(sx * 0.425 - 0.006, sx * 0.425 + 0.006, yy - 0.02, yy + 0.02, 0.80, 0.98, NB, 0.002, "louvre", "bonnet"))
    o.append(rs.plate([(-0.40, 0.58, 0.04), (0.40, 0.58, 0.04), (0.40, 1.16, 0.08), (-0.40, 1.16, 0.08)], 0.10, "m_brass", "-Y", y0 + 0.02, name="radiator", part="grille", chamfer=0.012, grid=0.0))
    o += R.grille(-0.34, 0.34, 0.64, 1.10, y0 + 0.018, -1, 12, NB, NB, "radiator_core")
    # the tub: scuttle, sides with a rounded rear, floor, two benches, a door at the back seat
    yd = y0 + 0.97
    tub = rs.plate([(yd, 0.62, 0.0), (L / 2 - 0.35, 0.62, 0.0), (L / 2 - 0.10, 0.80, 0.25), (L / 2 - 0.10, 1.10, 0.10), (yd + 1.0, 1.10, 0.0), (yd + 0.95, 1.22, 0.06), (yd + 0.15, 1.22, 0.06),
                    (yd, 1.18, 0.0)], 2 * hw, "m_car_paint", "+X", hw, name="tub", part="tub", chamfer=0.015, grid=0.2)
    o.append(tub)
    o.append(rs.box(-hw + 0.06, hw - 0.06, yd + 0.12, L / 2 - 0.25, 1.05, 1.11, "m_car_trim", 0.0, "tub_well", "tub"))
    o += seat(-hw + 0.08, hw - 0.08, yd + 0.55, 1.06, 0.45, 0.42, "m_car_trim", -1, "front_seat")
    o += seat(-hw + 0.08, hw - 0.08, L / 2 - 0.55, 1.06, 0.50, 0.50, "m_car_trim", -1, "rear_seat")
    # windscreen: a brass frame and glass; the steering column and wheel
    o.append(rs.tube([(-0.62, yd + 0.02, 1.20), (-0.62, yd + 0.02, 1.70), (0.62, yd + 0.02, 1.70), (0.62, yd + 0.02, 1.20)], 0.012, "m_brass", 6, name="screen_frame", part="screen"))
    o.append(rs.box(-0.61, 0.61, yd + 0.015, yd + 0.025, 1.22, 1.69, GLC, 0.0, "screen_glass", "screen"))
    o.append(rs.tube([(-0.35, yd + 0.1, 0.9), (-0.35, yd + 0.42, 1.38)], 0.02, NB, 6, name="steering_column", part="steering"))
    o.append(rs.revolve([(0.17, -0.012), (0.19, -0.012), (0.19, 0.012), (0.17, 0.012), (0.17, -0.012)], "Z", (-0.35, yd + 0.44, 1.40), 18, "m_wood", "steering_wheel", "steering"))
    # the folded hood at the back, on its irons
    hood = rs.revolve([(0, -0.62), (0.14, -0.62), (0.16, -0.5), (0.16, 0.5), (0.14, 0.62), (0, 0.62)], "X", (0, L / 2 - 0.10, 1.42), 16, "m_canvas", "folded_hood", "hood")
    o.append(hood)
    for sx in (-1, 1):
        o.append(rs.tube([(sx * hw, L / 2 - 0.45, 1.20), (sx * 0.70, L / 2 - 0.12, 1.42)], 0.012, "m_brass", 5, name="hood_iron", part="hood"))
        # cycle wings and boards
        o.append(wing(yfa, r, sx * track / 2, tw + 0.14, yfa - r - 0.10, yfa + r + 0.40, r + 0.25, 0.62, "m_car_paint", "front_wing"))
        o.append(wing(yra, r, sx * track / 2, tw + 0.14, yra - r - 0.40, yra + r + 0.18, 0.62, r + 0.20, "m_car_paint", "rear_wing"))
        xa, xb = sorted((sx * (track / 2 - 0.08), sx * (track / 2 + 0.10)))
        o.append(rs.box(xa, xb, yfa + r + 0.35, yra - r - 0.35, 0.58, 0.61, "m_wood", 0.006, "running_board", "boards"))
        o += R.lamp_round(sx * 0.48, y0 + 0.12, 1.02, 0.09, -1, "emit_head", "m_brass", "head_lamp", depth=0.22)
        o.append(rs.revolve([(0, -0.20), (0.095, -0.16), (0.10, 0.0), (0, 0.02)], "Y", (sx * 0.48, y0 + 0.30, 1.02), 14, "m_brass", "lamp_body", "lamps"))
        o += R.lamp_round(sx * 0.70, L / 2 - 0.15, 0.92, 0.04, 1, "emit_tail", "m_brass", "tail_lamp")
    o.append(rs.tube([(-0.50, y0 + 0.30, 0.86), (0.50, y0 + 0.30, 0.86)], 0.015, "m_brass", 6, name="lamp_bar", part="lamps"))
    mark_dirt([q for q in o if q.get("part") in ("wings", "boards", "chassis", "tub", "bonnet")], [(lambda P, N: 0.2 + 0.7 * (1 - story.ss(0.4, 1.0, P[:, 2])), (0.62, 0.55, 0.45))])
    v.objs = o
    wid = "wheel_car_1905_a"
    v.wheels = {wid: wheel(wid, r, tw, "artillery", 0.32)}
    v.entries = R.wheel_entries(wid, [(yfa, True), (yra, False)], track, r)
    v.anchors = {"light_head_l": (-0.48, y0 - 0.1, 1.02), "light_head_r": (0.48, y0 - 0.1, 1.02), "light_tail_l": (-0.70, L / 2 - 0.1, 0.92), "light_tail_r": (0.70, L / 2 - 0.1, 0.92),
                 "exhaust": (0.3, L / 2 - 0.1, 0.45), "driver": (-0.35, yd + 0.6, 1.80), "door_l_1": (-hw, L / 2 - 0.6, 0.6), "door_r_1": (hw, L / 2 - 0.6, 0.6)}
    v.info = {"length": L, "width": None, "height": 1.72, "wheelbase": yra - yfa, "front_axle_y": yfa, "track": track, "era": era, "seats": 5, "max_speed_kmh": 45}
    v.age = 0.6
    return v


def steam_waggon(vid="lorry_1905_steam_a", era=1905, body="flat"):
    """An undertype steam waggon: a vertical boiler in the cab with its chimney through the roof, the engine under the
    floor driving the rear axle by chain, a timber dropside body with sacks. Smoke anchor `smoke`."""
    v = Vehicle(vid, era, "lorry")
    L, hw = 6.0, 1.05
    r_f, r_r, tw = 0.40, 0.50, 0.14
    yfa, yra = -2.20, 1.60
    track = 1.62
    y0 = -L / 2
    o = []
    for sx in (-1, 1):
        o.append(rs.box(sx * 0.45 - 0.05, sx * 0.45 + 0.05, y0 + 0.2, L / 2 - 0.1, 0.62, 0.84, NB, 0.006, "frame", "chassis"))
    # the cab: an open-sided box on corner posts, a curved roof
    yc0, yc1 = y0 + 0.10, y0 + 1.75
    o.append(rs.box(-hw, hw, yc0, yc1, 0.84, 0.92, "m_wood", 0.01, "cab_floor", "cab"))
    o.append(rs.plate([(-hw, 0.92, 0.0), (hw, 0.92, 0.0), (hw, 1.55, 0.0), (-hw, 1.55, 0.0)], 0.04, "m_lorry_paint", "-Y", yc0, name="cab_front", part="cab", chamfer=0.006, grid=0.0))
    o += R.lamp_rect(-0.90, -0.10, 1.62, 2.10, yc0 - 0.002, -1, GLC, 0.012, "cab_window_l", bezel="m_lorry_paint", r=0.02)
    o += R.lamp_rect(0.10, 0.90, 1.62, 2.10, yc0 - 0.002, -1, GLC, 0.012, "cab_window_r", bezel="m_lorry_paint", r=0.02)
    for (x, y) in ((-hw + 0.04, yc0 + 0.04), (hw - 0.04, yc0 + 0.04), (-hw + 0.04, yc1 - 0.04), (hw - 0.04, yc1 - 0.04)):
        o.append(rs.box(x - 0.04, x + 0.04, y - 0.04, y + 0.04, 0.92, 2.55, "m_lorry_paint", 0.008, "cab_post", "cab"))
    roof = rs.plate([(-hw - 0.06, 2.50, 0.0), (hw + 0.06, 2.50, 0.0), (hw + 0.06, 2.56, 0.0), (0.0, 2.68, 0.0), (-hw - 0.06, 2.56, 0.0)], yc1 - yc0 + 0.25, "m_lorry_paint", "-Y", yc0 - 0.15,
                    name="cab_roof", part="cab", chamfer=0.01, grid=0.2)
    o.append(roof)
    # the boiler, its firedoor, the chimney through the roof, the coal bunker
    yb = yc0 + 0.75
    o.append(rs.revolve([(0, 0.92), (0.36, 0.92), (0.38, 0.96), (0.38, 2.10), (0.34, 2.18), (0.16, 2.24), (0, 2.25)], "Z", (0.20, yb, 0), 24, "m_paint_black", "boiler", "boiler"))
    o.append(rs.revolve([(0.08, 2.20), (0.10, 2.20), (0.10, 3.10), (0.12, 3.12), (0.12, 3.25), (0.08, 3.25)], "Z", (0.20, yb, 0), 14, "m_paint_black_matt", "chimney", "boiler"))
    o.append(rs.revolve([(0.08, 3.25), (0.13, 3.25), (0.14, 3.30), (0.08, 3.32)], "Z", (0.20, yb, 0), 14, "m_brass", "chimney_top", "boiler"))
    o.append(rs.box(-0.85, -0.25, yc0 + 0.95, yc1 - 0.05, 0.92, 1.40, "m_lorry_paint", 0.01, "bunker", "cab"))
    o.append(fit.spill(-0.80, -0.30, yc0 + 1.0, yc1 - 0.1, 1.42, 30, seed=5, size=(0.02, 0.06), name="bunker_coal"))
    # the body: timber dropsides and sacks, or one of the cargo bodies (rv_lorry.py)
    yb0 = yc1 + 0.05
    cb = None
    if body == "flat":
        yb0 = yc1 + 0.05
        o.append(rs.box(-hw, hw, yb0, L / 2, 0.86, 0.96, "m_wood", 0.01, "bed", "bed"))
        for sx in (-1, 1):
            o.append(rs.box(sx * hw - 0.03, sx * hw + 0.03, yb0, L / 2, 0.96, 1.40, "m_wood", 0.008, "drop_side", "bed"))
        o.append(rs.box(-hw, hw, L / 2 - 0.06, L / 2, 0.96, 1.40, "m_wood", 0.008, "tailboard", "bed"))
        rr = np.random.RandomState(4)
        for k in range(10):
            yy = yb0 + 0.35 + (k % 5) * 0.62
            xx = -0.45 if k < 5 else 0.45
            sk = rs.revolve([(0, -0.38), (0.18, -0.36), (0.24, -0.2), (0.24, 0.2), (0.18, 0.36), (0, 0.38)], "X", (xx, yy, 1.18 + 0.02 * rr.rand()), 12, "m_canvas", "sack", "load")
            rs.rot(sk, "Z", rr.uniform(-12, 12), (xx, yy, 1.18))
            o.append(sk)
    else:
        cb = _cargo_body(body, 1.05, yb0, L / 2 - 0.02, {"tipper": 0.91, "bulk": 0.91, "tanker": 0.84, "timber": 0.86, "box": 0.91}[body], 1905, seed=5)
        o += cb.objs
    # the chain drive, the wings over the front wheels
    for sx in (-1, 1):
        o.append(rs.tube([(sx * 0.55, -0.2, 0.62), (sx * 0.55, yra, 0.62)], 0.025, "nosnow_steel", 6, name="drive_chain", part="chassis"))
        o.append(wing(yfa, r_f, sx * track / 2, tw + 0.16, yfa - r_f - 0.10, yfa + r_f + 0.15, 0.62, 0.84, "m_lorry_paint", "front_wing"))
        o += R.lamp_round(sx * 0.95, yc0 - 0.03, 1.30, 0.07, -1, "emit_head", "m_brass", "head_lamp", depth=0.16)
    mark_dirt([q for q in o if q.get("part") in ("cab", "chassis", "bed", "wings")], [(lambda P, N: 0.25 + 0.6 * (1 - story.ss(0.4, 1.3, P[:, 2])), (0.55, 0.50, 0.44))])
    story.mark(roof, lambda P, N: np.exp(-np.hypot(P[:, 0] - 0.2, P[:, 1] - yb) / 0.6), (0.3, 0.3, 0.3))
    v.objs = o
    wf = wheel("wheel_steam_1905_f", r_f, tw, "truck", 0.30)
    wr = wheel("wheel_steam_1905_r", r_r, tw + 0.04, "truck", 0.38)
    v.wheels = {wf.name: wf, wr.name: wr}
    v.entries = R.wheel_entries(wf.name, [(yfa, True)], track, r_f) + R.wheel_entries(wr.name, [(yra, False)], track, r_r)
    v.anchors = {"smoke": (0.20, yb, 3.32), "light_head_l": (-0.95, yc0 - 0.1, 1.30), "light_head_r": (0.95, yc0 - 0.1, 1.30), "driver": (0.55, yc0 + 0.8, 1.90),
                 "door_l_1": (-hw, yc0 + 0.9, 0.84), "door_r_1": (hw, yc0 + 0.9, 0.84)}
    v.info = {"length": L, "width": None, "height": 3.32, "wheelbase": yra - yfa, "front_axle_y": yfa, "track": track, "era": era, "max_speed_kmh": 20}
    v.notes_extra = "Steam waggon: the anchor `smoke` is the chimney top (the life system's steam and smoke); no exhaust."
    v.age = 0.6
    v.bed = (-hw + 0.03, hw - 0.03, yb0, L / 2 - 0.06, 0.96)
    _apply_body(v, cb)
    return v


def bus_1910(vid="bus_1910_a", era=1908):
    """An open-top double-deck motor bus: a bonnet with the driver behind it in the open, a lower saloon with windows,
    an open top deck with garden seats and a railing, stairs up the back. Solid tyres."""
    v = Vehicle(vid, era, "bus")
    L, hw = 6.6, 1.08
    r_f, r_r, tw = 0.45, 0.50, 0.12
    yfa, yra = -2.30, 1.60
    track = 1.70
    y0 = -L / 2
    o = []
    for sx in (-1, 1):
        o.append(rs.box(sx * 0.45 - 0.05, sx * 0.45 + 0.05, y0 + 0.2, L / 2 - 0.2, 0.60, 0.80, NB, 0.006, "frame", "chassis"))
    o.append(rs.plate([(-0.45, 0.80, 0.0), (0.45, 0.80, 0.0), (0.45, 1.25, 0.06), (-0.45, 1.25, 0.06)], 0.95, "m_bus_paint", "-Y", y0 + 0.12, name="bonnet", part="bonnet", chamfer=0.01, grid=0.2))
    o.append(rs.plate([(-0.42, 0.70, 0.04), (0.42, 0.70, 0.04), (0.42, 1.28, 0.06), (-0.42, 1.28, 0.06)], 0.10, "m_brass", "-Y", y0 + 0.02, name="radiator", part="grille", chamfer=0.01, grid=0.0))
    o += R.grille(-0.36, 0.36, 0.76, 1.22, y0 + 0.018, -1, 12, NB, NB, "radiator_core")
    # the lower saloon
    ys0 = y0 + 1.40
    B, spec = box(L / 2 - ys0 - 0.55, 2 * hw, 2.30, 0.85, 1.25, 2.05, plan_r=0.06, tumble=0.0, bands=[(1.30, 2.00, [(-1.5 + 0.62 * k + 0.05, -1.5 + 0.62 * (k + 1) - 0.05) for k in range(5)])],
                  paint="m_bus_paint", roof_ex=4.0, nose_round=0.02, step=0.2)
    sal = B.build(R.glass_rules(B, spec, "m_bus_paint"), name="saloon")
    rs.move(sal, 0, (ys0 + L / 2 - 0.55) / 2, 0)
    o.append(sal)
    # the driver's open seat on the front of the saloon, the dash
    o += seat(-0.95, 0.10, ys0 - 0.35, 1.25, 0.45, 0.40, "m_car_trim", -1, "driver_seat")
    o.append(rs.box(-hw, hw, y0 + 1.05, ys0, 0.80, 0.88, "m_wood", 0.01, "driver_floor", "cab"))
    o.append(rs.box(-hw, hw, y0 + 1.04, y0 + 1.10, 0.88, 1.40, "m_bus_paint", 0.01, "dash", "cab"))
    o.append(rs.tube([(-0.55, y0 + 1.15, 1.0), (-0.55, y0 + 1.40, 1.55)], 0.02, NB, 6, name="steering_column", part="steering"))
    # the top deck: a floor over the whole body from the driver forward, garden seats, a railing, a stair up the back
    zt = 2.32
    o.append(rs.box(-hw - 0.05, hw + 0.05, y0 + 1.0, L / 2 - 0.05, zt - 0.06, zt, "m_wood", 0.01, "top_floor", "top"))
    o.append(rs.box(-hw - 0.05, hw + 0.05, y0 + 1.0, L / 2 - 0.05, zt - 0.40, zt - 0.06, "m_bus_paint", 0.01, "top_panel", "top"))
    for k in range(8):
        yy = y0 + 1.35 + 0.58 * k
        o += seat(-0.95, -0.10, yy, zt + 0.30, 0.35, 0.35, "m_wood", -1, "garden_seat")
        o += seat(0.10, 0.95, yy, zt + 0.30, 0.35, 0.35, "m_wood", -1, "garden_seat")
        for sx in (-1, 1):
            o.append(rs.box(sx * 0.52 - 0.02, sx * 0.52 + 0.02, yy - 0.02, yy + 0.02, zt, zt + 0.30, "m_car_trim", 0.003, "seat_leg", "seats"))
    o += railing(-hw - 0.02, hw + 0.02, y0 + 1.02, L / 2 - 0.07, zt, 0.95, "m_car_trim", 0.45)
    for sx in (-1, 1):       # plain boards along the railing (no lettering)
        xa, xb = sorted((sx * (hw + 0.01), sx * (hw + 0.03)))
        o.append(rs.box(xa, xb, y0 + 1.2, L / 2 - 0.3, zt + 0.15, zt + 0.70, "m_bus_relief", 0.004, "board", "top"))
    stair = [rs.box(hw - 0.55 + 0.0, hw - 0.02, L / 2 - 0.55 + 0.0, L / 2 - 0.05, z, z + 0.04, "m_wood", 0.004, "stair_tread", "stair") for z in np.linspace(0.95, zt - 0.1, 7)]
    o += stair
    o.append(rs.box(-hw, hw, L / 2 - 0.55, L / 2 - 0.05, 0.85, 0.92, "m_wood", 0.01, "platform", "stair"))
    for sx in (-1, 1):
        o.append(wing(yfa, r_f, sx * track / 2, tw + 0.16, yfa - r_f - 0.1, yfa + r_f + 0.20, 0.80, 0.80, "m_bus_paint", "front_wing"))
        o += R.lamp_round(sx * 0.55, y0 + 0.12, 1.15, 0.08, -1, "emit_head", "m_brass", "head_lamp", depth=0.18)
    mark_dirt([sal] + [q for q in o if q.get("part") in ("chassis", "wings", "top")], [(lambda P, N: 0.2 + 0.6 * (1 - story.ss(0.5, 1.4, P[:, 2])), (0.58, 0.52, 0.44))])
    v.objs = o
    wf = wheel("wheel_bus_1905_f", r_f, tw, "artillery", 0.36)
    wr = wheel("wheel_bus_1905_r", r_r, tw + 0.08, "artillery", 0.40, dual=False)
    v.wheels = {wf.name: wf, wr.name: wr}
    v.entries = R.wheel_entries(wf.name, [(yfa, True)], track, r_f) + R.wheel_entries(wr.name, [(yra, False)], track, r_r)
    v.anchors = {"light_head_l": (-0.55, y0 - 0.1, 1.15), "light_head_r": (0.55, y0 - 0.1, 1.15), "exhaust": (0.3, L / 2 - 0.2, 0.5), "door_platform": (hw - 0.3, L / 2 - 0.3, 0.85),
                 "driver": (-0.45, ys0 - 0.35, 2.05)}
    v.info = {"length": L, "width": None, "height": zt + 0.95, "wheelbase": yra - yfa, "front_axle_y": yfa, "track": track, "era": era, "seats": 34, "max_speed_kmh": 20}
    v.age = 0.6
    return v


def tram_1905(vid="tram_1905_a", era=1901):
    """An open-top double-deck electric tram: a lower saloon with tall windows, open platforms at both ends with
    reversed stairs, an open top deck with garden seats behind a decency board, the trolley mast in the middle.
    z = 0 is the rail top. One four-wheel truck."""
    v = Vehicle(vid, era, "tram")
    L, hw = 9.0, 1.05
    r, tw = 0.34, 0.09
    o = []
    B, spec = box(5.2, 2 * hw, 2.55, 0.62, 1.12, 2.22, plan_r=0.10, tumble=0.0, bands=[(1.18, 2.15, [(-2.5 + 0.86 * k + 0.05, -2.5 + 0.86 * (k + 1) - 0.05) for k in range(6)])],
                  paint="m_bus_paint", roof_ex=4.0, nose_round=0.02, step=0.2, trim_rows=None)
    sal = B.build(R.glass_rules(B, spec, "m_bus_paint"), name="saloon")
    o.append(sal)
    zt = 2.60
    o.append(rs.box(-hw, hw, -L / 2 + 0.1, L / 2 - 0.1, zt - 0.06, zt, "m_wood", 0.01, "top_floor", "top"))
    for sy in (-1, 1):           # platforms with their dash panel, headlamp, stair, controller
        yp0, yp1 = sorted((sy * 2.6, sy * (L / 2 - 0.05)))
        o.append(rs.box(-hw, hw, yp0, yp1, 0.60, 0.68, "m_wood", 0.01, "platform", "platform"))
        dash = rs.plate([(-hw + 0.1, 0.68, 0.0), (hw - 0.1, 0.68, 0.0), (hw - 0.1, 1.55, 0.0), (-hw + 0.1, 1.55, 0.0)], 0.04, "m_bus_paint", "-Y" if sy < 0 else "+Y", sy * (L / 2 - 0.05),
                        name="dash", part="platform", chamfer=0.008, grid=0.0)
        o.append(dash)
        o += R.lamp_round(0.0, sy * (L / 2 - 0.04), 1.30, 0.09, sy, "emit_head", "m_brass", "head_lamp")
        o.append(rs.box(-0.15, 0.15, sy * (L / 2 - 0.35) - 0.12, sy * (L / 2 - 0.35) + 0.12, 0.68, 1.30, "m_car_trim", 0.02, "controller", "platform"))
        for k, z in enumerate(np.linspace(0.78, zt - 0.1, 8)):
            yy = sy * (L / 2 - 0.20 - 0.20 * k)
            o.append(rs.box(-hw + 0.02, -hw + 0.55, yy - 0.10, yy + 0.10, z, z + 0.04, "m_wood", 0.004, "stair_tread", "stair"))
        o.append(rs.tube([(-hw + 0.56, sy * (L / 2 - 0.2), 1.2), (-hw + 0.56, sy * (L / 2 - 1.8), zt + 0.9)], 0.015, "m_brass", 6, name="stair_rail", part="stair"))
        for x in (-hw + 0.05, hw - 0.05):
            o.append(rs.tube([(x, sy * (L / 2 - 0.08), 0.68), (x, sy * (L / 2 - 0.08), zt)], 0.025, "m_brass", 8, name="platform_pole", part="platform"))
    for k in range(9):
        yy = -3.4 + 0.85 * k
        o += seat(-0.92, -0.08, yy, zt + 0.30, 0.35, 0.35, "m_wood", -1, "garden_seat")
        o += seat(0.08, 0.92, yy, zt + 0.30, 0.35, 0.35, "m_wood", -1, "garden_seat")
    for sx in (-1, 1):            # the decency board round the top deck (plain: no lettering)
        xa, xb = sorted((sx * (hw - 0.01), sx * (hw + 0.02)))
        o.append(rs.box(xa, xb, -L / 2 + 0.15, L / 2 - 0.15, zt, zt + 0.75, "m_bus_relief", 0.006, "decency_board", "top"))
    o += railing(-hw, hw, -L / 2 + 0.12, L / 2 - 0.12, zt, 1.0, "m_car_trim", 0.6)
    # the trolley mast and pole (pole folded down along the deck)
    o.append(rs.revolve([(0, zt), (0.10, zt), (0.06, zt + 0.10), (0.05, zt + 1.10), (0, zt + 1.12)], "Z", (0, 0, 0), 12, "m_car_trim", "trolley_mast", "trolley"))
    o.append(rs.tube([(0, 0, zt + 1.08), (0, 4.2, zt + 1.55)], 0.025, "m_car_trim", 6, name="trolley_pole", part="trolley"))
    o.append(rs.box(-0.85, 0.85, -2.2, 2.2, 0.20, 0.62, NB, 0.02, "truck_frame", "truck"))
    for sx in (-1, 1):
        o.append(rs.box(sx * 0.80 - 0.03, sx * 0.80 + 0.03, -1.4, 1.4, 0.25, 0.60, NB, 0.01, "truck_side", "truck"))
        o.append(rs.box(sx * 0.95 - 0.02, sx * 0.95 + 0.02, -L / 2 + 0.2, L / 2 - 0.2, 0.12, 0.20, "m_wood", 0.005, "lifeguard", "truck"))
    mark_dirt([sal] + [q for q in o if q.get("part") in ("platform", "truck")], [(lambda P, N: 0.2 + 0.6 * (1 - story.ss(0.4, 1.2, P[:, 2])), (0.55, 0.50, 0.44))])
    v.objs = o
    wid = "wheel_tram_1905_a"
    v.wheels = {wid: wheel(wid, r, tw, "tram", 0.22)}
    v.entries = R.wheel_entries(wid, [(-1.0, False), (1.0, False)], 1.435 + 0.07, r)
    v.anchors = {"light_head_l": (0.0, -L / 2 - 0.1, 1.30), "light_head_r": (0.0, -L / 2 - 0.1, 1.30), "light_tail_l": (0.0, L / 2 + 0.1, 1.30), "light_tail_r": (0.0, L / 2 + 0.1, 1.30),
                 "door_front": (hw, -L / 2 + 0.4, 0.62), "door_rear": (hw, L / 2 - 0.4, 0.62), "driver": (0.0, -L / 2 + 0.35, 1.85), "trolley_head": (0.0, 4.2, zt + 1.55)}
    v.info = {"length": L, "width": None, "height": zt + 1.12, "wheelbase": 2.0, "front_axle_y": -1.0, "track": 1.505, "era": era, "seats": 56, "max_speed_kmh": 25}
    v.notes_extra = ("Tram: z = 0 is the rail top; the trolley pole is drawn lowered along the deck (anchor trolley_head is its tip; P2: a rotor part that raises it to the wire at "
                     "5.5 m). The same both ways: either platform leads.")
    v.age = 0.55
    return v


def set_1905():
    return [car_1908(), steam_waggon(), bus_1910(), tram_1905()]



# ================================================================ cargo semi-trailers (rv_lorry bodies on a trailer's running gear)

TRAILER_GEN = {   # half width, wheel radius, tyre width, wheel id, dual, track, axle spacing, axles, beams (bottom, top), kingpin z, kingpin from front
    1972: dict(hw=1.24, r=0.50, tw=0.24, wid="wheel_heavy_1960_dual_a", dual=True, track=1.80, sp=1.30, n=2, beam=(1.00, 1.30), kz=1.21, kp=1.2, rim=0.30),
    2000: dict(hw=1.27, r=0.48, tw=0.30, wid="wheel_trailer_2000_a", dual=False, track=2.04, sp=1.31, n=3, beam=(0.92, 1.30), kz=1.16, kp=1.5, rim=0.33),
    2045: dict(hw=1.27, r=0.48, tw=0.30, wid="wheel_trailer_2000_a", dual=False, track=2.04, sp=1.31, n=3, beam=(0.92, 1.30), kz=1.16, kp=1.5, rim=0.33),
}
TRAILER_LEN = {"tipper": {1972: 8.6, 2000: 10.2}, "bulk": {1972: 9.2, 2000: 10.8}, "tanker": {1972: 10.0, 2000: 12.2}, "timber": {1972: 10.0, 2000: 13.0},
               "flat": {1972: 10.0, 2000: 13.6}}


def cargo_trailer(vid, era, gen, body):
    """A semi-trailer carrying one of rv_lorry's bodies: main beams (none under a frameless tank), the kingpin plate, landing
    legs, the axle group with wings and mud flaps, lamps and an under-run bar at the back."""
    import rv_lorry as RL
    t = TRAILER_GEN[gen]
    L = TRAILER_LEN[body][min(gen, 2000)]
    hw, r = t["hw"], t["r"]
    y0, y1 = -L / 2, L / 2
    kp = y0 + t["kp"]
    mid = y1 - (2.3 if L < 11 else 2.75)                      # the middle of the axle group
    axles = [mid + (k - (t["n"] - 1) / 2) * t["sp"] for k in range(t["n"])]
    v = Vehicle(vid, era, "lorry")
    o = []
    zb0, zb1 = t["beam"]
    frameless = body == "tanker"
    for sx in (-1, 1):
        if frameless:                                          # the front plate's stub beams and the running gear's subframe only
            o.append(rs.box(sx * 0.50 - 0.06, sx * 0.50 + 0.06, y0 + 0.2, kp + 1.0, zb0, zb1, NB, 0.006, "front_beam", "chassis"))
            o.append(rs.box(sx * 0.50 - 0.06, sx * 0.50 + 0.06, axles[0] - 1.0, y1 - 0.25, zb0 - 0.05, zb0 + 0.12, NB, 0.006, "rear_subframe", "chassis"))
        else:
            o.append(rs.box(sx * 0.50 - 0.06, sx * 0.50 + 0.06, y0 + 0.2, y1 - 0.2, zb0, zb1, NB, 0.006, "main_beam", "chassis"))
        o.append(rs.box(sx * 0.62 - 0.06, sx * 0.62 + 0.06, y0 + 2.3, y0 + 2.5, 0.22, zb0, "m_wheel_paint", 0.01, "landing_leg", "legs"))
        o.append(rs.box(sx * 0.62 - 0.14, sx * 0.62 + 0.14, y0 + 2.25, y0 + 2.55, 0.20, 0.25, "m_wheel_paint", 0.01, "landing_foot", "legs"))
        for ya in axles:
            o += rs.leaf_spring(ya, zb0 - 0.02, 1.0, 5, sx * 0.50, 0.09, "trailer_spring", NB, 0.06, 0.014) if gen < 2000 else \
                [rs.box(sx * 0.50 - 0.05, sx * 0.50 + 0.05, ya - 0.45, ya + 0.15, r + 0.05, zb0 - 0.02, NB, 0.006, "air_suspension", "chassis")]
        xa, xb = sorted((sx * (hw - 0.66), sx * (hw + 0.01)))
        o.append(rs.box(xa, xb, axles[0] - r - 0.16, axles[-1] + r + 0.16, 2 * r + 0.08, 2 * r + 0.12, "m_lorry_paint2", 0.006, "wing", "wings"))
        for k in range(len(axles) - 1):
            ym = (axles[k] + axles[k + 1]) / 2
            o.append(rs.box(xa, xb, ym - 0.02, ym + 0.02, r + 0.15, 2 * r + 0.1, NB, 0.003, "wing_stay", "wings"))
        o.append(rs.box(sx * 0.9 - 0.3, sx * 0.9 + 0.3, axles[-1] + r + 0.12, axles[-1] + r + 0.14, 0.28, 2 * r + 0.08, "nosnow_rubber", 0.0, "mud_flap", "wings"))
        o += R.lamp_rect(sx * 1.05 - 0.10, sx * 1.05 + 0.10, 0.62, 0.80, y1 + 0.04, 1, "emit_tail", 0.03, "tail_lamp", bezel=NB)
        if gen >= 1972:                                        # side guards between the legs and the wheels, side marker lamps
            o.append(rs.box(sx * (hw - 0.08) - 0.02, sx * (hw - 0.08) + 0.02, y0 + 2.8, axles[0] - r - 0.3, 0.42, 0.62, "m_wheel_paint", 0.006, "side_guard", "guards"))
    o.append(rs.box(-0.5, 0.5, kp - 0.6, kp + 0.6, t["kz"], t["kz"] + 0.06, NB, 0.01, "kingpin_plate", "chassis"))
    o.append(rs.revolve(rs.disc_profile(0.045, t["kz"] - 0.12, t["kz"]), "Z", (0, kp, 0), 12, "nosnow_steel", "kingpin", "chassis"))
    o.append(rs.box(-hw + 0.1, hw - 0.1, y1 - 0.06, y1 + 0.02, 0.42, 0.60, "m_wheel_paint", 0.01, "underrun_bar", "guards"))
    o.append(rs.box(-0.6, 0.6, y0 + 2.38, y0 + 2.42, 0.6, 0.66, "m_wheel_paint", 0.01, "leg_brace", "legs"))
    for ya in axles:
        o.append(rs.tube([(-t["track"] / 2 + 0.2, ya, r), (t["track"] / 2 - 0.2, ya, r)], 0.06, NB, 10, name="axle", part="chassis"))
    # the body
    if body == "tanker":
        cb = RL.tanker(hw, y0 + 0.15, y1 - 0.1, zb0 - 0.02, gen, frameless=True, seed=11)
    elif body in ("tipper", "bulk"):
        cb = RL.BUILD[body](hw, y0 + 0.25, y1 - 0.05, zb1 + 0.20, gen, ram=(0.0, y0 + 0.05), seed=13)
    elif body == "timber":
        cb = RL.timber(hw, y0 + 0.4, y1 - 0.15, zb1 + 0.02, gen, overhang=0.4, seed=17)
    else:
        cb = RL.flat(hw, y0 + 0.12, y1 - 0.02, zb1 + 0.08, gen, seed=19)
    o += cb.objs
    if body in ("tipper", "bulk"):                               # the front-mounted ram stands in front of the body on a trailer
        o.append(rs.revolve([(0, zb1 - 0.1), (0.10, zb1 - 0.1), (0.10, zb1 + 0.9), (0.08, zb1 + 0.95), (0.08, zb1 + 1.25), (0, zb1 + 1.27)], "Z", (0, y0 + 0.17, 0), 14,
                            "nosnow_steel", "front_ram", "chassis"))
    mark_dirt([q for q in o if q.get("part") in ("chassis", "wings", "guards", "legs")], [(lambda P, N: 0.3 + 0.5 * (1 - story.ss(0.3, 1.2, P[:, 2])), (0.58, 0.52, 0.45))])
    RL.dirt([q for q in cb.objs])
    v.objs = o
    wr = wheel(t["wid"], r, t["tw"], "truck", t["rim"], dual=t["dual"])
    v.wheels = {wr.name: wr}
    v.entries = R.wheel_entries(wr.name, [(a, False) for a in axles], t["track"], r)
    v.anchors = {"light_tail_l": (-1.05, y1 + 0.08, 0.72), "light_tail_r": (1.05, y1 + 0.08, 0.72), "light_brake_l": (-1.05, y1 + 0.08, 0.68), "light_brake_r": (1.05, y1 + 0.08, 0.68),
                 "indicator_rl": (-1.05, y1 + 0.08, 0.77), "indicator_rr": (1.05, y1 + 0.08, 0.77), "hitch": (0.0, kp, t["kz"])}
    v.info = {"length": L, "width": None, "height": round(cb.top, 3), "wheelbase": axles[-1] - axles[0], "front_axle_y": axles[0], "axles": axles, "track": t["track"], "era": era,
              "max_speed_kmh": 80 if gen < 2000 else 90, "hitch": [0.0, kp, t["kz"]]}
    v.notes_extra = f"Semi-trailer ({body}) of the {gen} tractor: its kingpin (hitch) sits on the tractor's fifth wheel. Fixed axles."
    v.age = 0.65 if gen < 2000 else 0.5
    _apply_body(v, cb)
    return v


def set_lorries(gens=(1932, 1972, 2000, 1905)):
    """The company's cargo bodies: rigid lorries of 1905 and 1932, trailers of 1972 and 2000."""
    out = []
    for gen in gens:
        if gen == 1905:
            for b in ("tipper", "bulk", "tanker", "timber", "box"):
                out.append(steam_waggon(f"lorry_1905_steam_{b}_a", 1905, body=b))
        elif gen == 1932:
            out.append(lorry_1932("lorry_1932_a", 1930, body="flat"))          # today's flatbed, on the rebuilt cab
            for b in ("tipper", "bulk", "tanker", "timber", "box"):
                out.append(lorry_1932(f"lorry_1932_{b}_a", 1930, body=b))
        else:
            for b in ("tipper", "bulk", "tanker", "timber", "flat"):
                out.append(cargo_trailer(f"lorry_{gen}_artic_{b}_trailer", gen - 4 if gen == 1972 else gen - 2, gen, b))
    return out

SETS = {"1965": set_1965, "1995": set_1995, "1935": set_1935, "1905": set_1905, "lorries": set_lorries,
        "lorries_1932": lambda: set_lorries((1932,)), "lorries_1972": lambda: set_lorries((1972,)), "lorries_2000": lambda: set_lorries((2000,)),
        "lorries_1905": lambda: set_lorries((1905,))}
