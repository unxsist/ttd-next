"""Stages after the plain line: bridge and platform panels, junction dressing, lineside furniture, review renders, the family shot.
Called by build_all.py (which passes itself as `main` for its export and render helpers)."""
import math
import random

import bpy
import numpy as np
from mathutils import Matrix, Vector

import kit
import plain
from kit import BED_CROWN, BED_NARROW_HALF, GAUGE, RAIL_FOOT_X, RAIL_H, RAIL_TOP, SLEEPER_TOP
from lib import shapes

TRIM = "m_track_trim"
G2 = GAUGE / 2
FOOT_Z = RAIL_TOP - RAIL_H          # underside of a rail's foot: 0.30


def _floor(z=BED_CROWN):
    return shapes.from_arrays("_floor", [(-6, -6, z), (6, -6, z), (6, 8, z), (-6, 8, z)], [(0, 1, 2, 3)], smooth=False)


def _iron(ob, seed=0, shade=0.9, grain="Y"):
    kit.box_map(ob, "iron", grain, seed)
    kit.tint(ob, (shade, shade * 0.95, shade * 0.9))
    shapes.set_material(ob, TRIM)
    return ob


# ---------------------------------------------------------------- bridge deck and platform panels

def do_variants(main, made):
    main.log("variants: deck, platform and siding panels")
    for key, left, right, asset_id, age, traffic, note in (
            ("deck", "deck", "deck", "track_panel_deck_2m", 0.5, 1.3,
             "For the stone viaduct: no shoulders. A ballast trough 4.39 m wide that fills the deck between the parapets (inner faces at x = +-2.20); it stops in a clean vertical "
             "face at x = +-2.199. z = 0 is the deck surface. Tiles with itself; meets the plain panels over the middle 3.5 m."),
            ("platform", "plain", "narrow", "track_panel_platform_2m", 0.5, 1.6,
             "For a platform track: the +X side has no shoulder (the ballast stops at x = +1.504, inside a platform face 1.55 m from the centre line); the -X side is the plain shoulder. "
             "Mirror in X for a platform on the other side; between two platforms use track_panel_platforms_2m. Oil blots in the four-foot are in the mesh's vertex colour."),
            ("platforms", "narrow", "narrow", "track_panel_platforms_2m", 0.5, 1.6,
             "For a track between two platforms: no shoulder on either side (the ballast stops at x = +-1.504). Oil blots in the four-foot are in the mesh's vertex colour."),
            ("siding", "plain", "plain", "track_panel_siding_2m", 0.85, 0.3,
             "A yard or siding road: the plain line's geometry (it tiles with every other panel) on the weedy ballast photograph, with old split silver sleepers and rails whose "
             "running band is as rusty as the rest of the head. No plants as geometry: scatter grass between its sleepers.")):
        if key == "siding" and not kit.ATLAS.get("weedy"):
            main.log("no ballast_weedy in the library here: track_panel_siding_2m skipped")
            continue
        parts = plain.build_panel_parts(key, 2.0, left=left, right=right, blots=key in ("platform", "platforms"))
        walls = []
        for side, kind in ((-1, left), (1, right)):
            if kind in plain.EDGE:
                x = side * (plain.EDGE[kind] + 0.006)
                walls.append(shapes.from_arrays("_kerb", [(x, -2, -0.2), (x, 4, -0.2), (x, 4, 0.9), (x, -2, 0.9)], [(0, 1, 2, 3)], smooth=False))
        ob = plain.finish_panel(plain.flat(parts), asset_id, 2.0, occluders=[])
        for w in walls:
            shapes.remove(w)
        kw = {"wmask_ground_z": None} if key == "deck" else {}
        main.export(ob, asset_id, "track", ground=False, length=2.0, extra=plain.panel_extra(2.0, left, right, age=age, traffic=traffic),
                    notes=note + " Vertex colour = tint x baked AO.", **kw)
        made[key] = (ob, 2.0)
        main.hide(ob)


# ---------------------------------------------------------------- junction dressing

BLADE_L = 3.0
FLANGEWAY = 0.045
FROG_HALF = math.radians(8.0)        # the first crossing: 16 degrees
# what build_frog() builds: half the crossing angle, how far the wing rails reach back and the vee forward, where the wings end and flare, the base plates
FROG_16 = {"half": math.radians(8.0), "behind": 1.30, "ahead": 1.60, "wing_end": 0.95, "flare": 0.50, "plates": (-1.0, -1 / 3, 1 / 3, 1.0), "blocks": (0.22, 0.62)}
FROG_26 = {"half": math.radians(13.0), "behind": 1.00, "ahead": 1.20, "wing_end": 0.70, "flare": 0.36, "plates": (-2 / 3, 0.0, 2 / 3), "blocks": (0.15, 0.40)}
FROG = dict(FROG_16)


def _blade_x(which, y):
    """x of the outer head face of a switch blade: the closed one (left) lies against its stock rail at the toe; the open one (right) stands 0.11 m off."""
    if which == "closed":
        return -G2 + 0.050 * (y / BLADE_L)
    return G2 - (0.110 - 0.060 * (y / BLADE_L))


def _plane(t):
    return 0.22 + 0.78 * min(1.0, t / 0.55)


def build_blades():
    """A pair of switch blades thrown to the left (the left blade closed), with two stretcher bars, the drive rod and four slide chairs a side
    that also carry the stock rails. Origin at the toe, the heel at y = 3."""
    dz = lambda y: -0.012 * max(0.0, 1.0 - y / 0.9)          # noqa: E731  the tips sit a little below the stock rail
    parts = []
    closed = plain.build_rail(-1, 0.0, BLADE_L, cap0=True, cap1=True, seed=3, name="blade_closed", cant=False, shade=0.95,
                              xfit=lambda y: ("min", _blade_x("closed", y)), xscale=_plane, dzf=dz)
    opened = plain.build_rail(1, 0.0, BLADE_L, cap0=True, cap1=True, seed=4, name="blade_open", cant=False, shade=0.92,
                              xfit=lambda y: ("max", _blade_x("open", y)), xscale=_plane, dzf=dz)
    parts += [closed, opened]

    def centre(which, y):
        w = 0.0375 * _plane(y / BLADE_L)
        return _blade_x(which, y) + (w if which == "closed" else -w)

    zc = FOOT_Z + 0.072
    for i, y in enumerate((0.03, 0.70)):
        xa, xb = centre("closed", y), centre("open", y)
        bar = kit.block((xb - xa + 0.02, 0.016, 0.052), ((xa + xb) / 2, y, zc), 0.004, name=f"stretcher_{i}")
        parts.append(_iron(bar, 40 + i, 0.8, "X"))
        for x in (xa, xb):
            lug = kit.block((0.05, 0.05, 0.075), (x + (0.03 if x < 0 else -0.03), y, zc), 0.006, name=f"stretcher_lug_{i}")
            parts.append(_iron(lug, 50 + i, 0.72))
            parts.append(_iron(kit.dome_bolt((x + (0.03 if x < 0 else -0.03), y - 0.024, zc), 0.012, 0.01, "lug_bolt", up=(0, -1, 0)), 60, 0.6))
    # the drive rod: from the first stretcher, under the right stock rail, out to the lever at x = 1.62
    rod = shapes.sweep(shapes.circle_section(0.016, 8), [(0.10, 0.03, 0.272), (0.6, 0.03, 0.272), (1.2, 0.03, 0.272), (1.62, 0.03, 0.272)], name="drive_rod")
    kit.metre_map(rod, "iron", "v", 7)
    kit.tint(rod, (0.7, 0.66, 0.62))
    shapes.set_material(rod, TRIM)
    parts.append(rod)
    parts.append(_iron(kit.block((0.035, 0.035, 0.125), (0.10, 0.03, 0.325), 0.005, name="rod_drop"), 71, 0.72))
    parts.append(_iron(kit.block((0.07, 0.05, 0.045), (1.62, 0.03, 0.272), 0.008, name="rod_eye"), 72, 0.72))
    # slide chairs: a plate under stock rail and blade, a bracket against the stock rail's outside
    rng = random.Random(8)
    for i, y in enumerate((plain.SPACING * 0.5 + plain.SPACING * k for k in range(4))):
        for which, side in (("closed", -1), ("open", 1)):
            xin = centre(which, y) - side * 0.085                # inner end: a little beyond the blade
            xout = side * (RAIL_FOOT_X + 0.185)
            plate = kit.block((abs(xout - xin), 0.17, 0.045), ((xout + xin) / 2, y, SLEEPER_TOP + 0.0195), 0.007, name=f"slide_plate_{i}")
            parts.append(_iron(plate, 80 + i, rng.uniform(0.30, 0.42), "X"))          # slide chairs are black with oil
            br = kit.prism([(0.008, 0.035), (0.150, 0.035), (0.150, 0.052), (0.082, 0.070), (0.052, 0.114), (0.034, 0.128), (0.008, 0.125)], -0.046, 0.046, "Y", f"slide_jaw_{i}", chamfer=0.007)
            kit.place(br, (RAIL_FOOT_X, y, SLEEPER_TOP))
            if side < 0:
                kit.mirror_x(br)
            parts.append(_iron(br, 90 + i, rng.uniform(0.78, 0.9)))
            for bx in (xout - side * 0.03, xin + side * 0.03):
                parts.append(_iron(kit.dome_bolt((bx, y + rng.choice((-0.05, 0.05)), SLEEPER_TOP + 0.04), 0.017, 0.016, "slide_bolt"), 95, 0.62))
    return parts


def _frog_wing_x(y):
    ta = math.tan(FROG["half"])
    yk = -FLANGEWAY / (2 * ta)
    if y <= yk:
        return -ta * y
    x = ta * y + FLANGEWAY / math.cos(FROG["half"])
    return x + (0.55 * (y - FROG["flare"]) ** 2 if y > FROG["flare"] else 0.0)


def build_frog():
    """A common crossing: the vee (two point rails planed to a blunt nose) and two wing rails with their knuckle, on four base plates.
    Origin at the nose (where the two gauge lines cross); the vee opens toward +Y; the crossing angle is 16 degrees."""
    ta = math.tan(FROG["half"])
    parts = []
    y0, y1 = 0.055, FROG["ahead"]
    back, wend = -FROG["behind"], FROG["wing_end"]

    def planed(t):
        y = y0 + t * (y1 - y0)
        return max(0.2, min(1.0, 2 * y * ta / kit.HEAD_W))

    va = plain.build_rail(1, y0, y1, cap0=True, cap1=True, seed=21, seg=0.2, name="vee_a", cant=False, xfit=lambda y: ("min", -ta * y), xscale=planed, shade=0.95)
    vb = plain.build_rail(-1, y0, y1, cap0=True, cap1=True, seed=22, seg=0.2, name="vee_b", cant=False, xfit=lambda y: ("max", ta * y), xscale=planed, shade=0.93,
                          dzf=lambda y: -0.0007)
    wa = plain.build_rail(1, back, wend, cap0=True, cap1=True, seed=23, seg=0.125, name="wing_a", cant=False, xfit=lambda y: ("min", _frog_wing_x(y)), shade=0.92)
    wb_ = plain.build_rail(-1, back, wend, cap0=True, cap1=True, seed=24, seg=0.125, name="wing_b", cant=False, xfit=lambda y: ("max", -_frog_wing_x(y)), shade=0.94)
    parts += [va, vb, wa, wb_]
    rng = random.Random(5)
    for i, y in enumerate(FROG["plates"]):
        half = max(_frog_wing_x(y) if y < wend else 0.0, ta * abs(y)) + kit.HEAD_W + 0.11
        plate = kit.block((2 * half, 0.18, 0.045), (0, y, SLEEPER_TOP + 0.0195), 0.007, name=f"frog_plate_{i}")
        parts.append(_iron(plate, 30 + i, rng.uniform(0.78, 0.9), "X"))
        for sx in (-1, 1):
            for sy in (-1, 1):
                parts.append(_iron(kit.dome_bolt((sx * (half - 0.035), y + sy * 0.055, SLEEPER_TOP + 0.04), 0.017, 0.016, "frog_bolt"), 36, 0.62))
    # distance blocks between the wing rails and the vee, bolted through
    for y in FROG["blocks"]:
        for s in (-1, 1):
            xg = s * (ta * y + FLANGEWAY * 0.5)
            parts.append(_iron(kit.block((FLANGEWAY + 0.06, 0.12, 0.05), (xg, y, FOOT_Z + 0.072), 0.006, name="frog_block"), 38, 0.78, "X"))
    return parts


def build_check_rail():
    """A 2 m check rail inside the left running rail, its ends flared away from it, on three brackets at the sleeper positions."""
    def x(y):
        f = max(0.0, 0.34 - y, y - 1.66) / 0.34
        return -G2 + FLANGEWAY + 0.075 * f * f

    rail = plain.build_rail(-1, 0.0, 2.0, cap0=True, cap1=True, seed=31, seg=0.125, name="check_rail", cant=False, xfit=lambda y: ("min", x(y)), shade=0.9, polished=False)
    # a check rail is not run on: its top is as brown as its sides
    parts = [rail]
    rng = random.Random(3)
    for i, y in enumerate(plain.sleeper_ys(2.0)):
        xc = x(y) + kit.HEAD_W / 2
        parts.append(_iron(kit.block((0.20, 0.15, 0.045), (xc + 0.03, y, SLEEPER_TOP + 0.0195), 0.007, name=f"check_plate_{i}"), 40 + i, rng.uniform(0.78, 0.9), "X"))
        br = kit.prism([(0.008, 0.035), (0.120, 0.035), (0.120, 0.052), (0.070, 0.070), (0.048, 0.110), (0.030, 0.122), (0.008, 0.120)], -0.04, 0.04, "Y", f"check_jaw_{i}", chamfer=0.006)
        kit.place(br, (xc, y, SLEEPER_TOP))
        parts.append(_iron(br, 44 + i, rng.uniform(0.78, 0.9)))
        parts.append(_iron(kit.dome_bolt((xc + 0.10, y, SLEEPER_TOP + 0.04), 0.017, 0.016, "check_bolt"), 48, 0.62))
    return parts


def do_junction(main, made):
    main.log("junction dressing")
    floor = _floor()
    stock = [plain.build_rail(s, -1.0, 4.0, seed=s, name=f"_stock_{s}") for s in (-1, 1)]
    ob = kit.finish(build_blades(), "track_point_blades", samples=48, floor=0.45, ground=False)
    main.export(ob, "track_point_blades", "track", ground=False, length=BLADE_L,
                extra={"blade_length": BLADE_L, "toe_at": [0, 0, 0], "heel_y": BLADE_L, "thrown": "left blade closed; mirror in X for the other position",
                       "slide_chair_ys": [round(plain.SPACING * (0.5 + k), 4) for k in range(4)], "drive_rod_end": [1.62, 0.03, 0.272], "rail_top": RAIL_TOP},
                notes="A pair of switch blades with two stretcher bars and the drive rod. Origin at the toe on the track centre line; the blades run along +Y to the heel at y = 3. "
                      "Modelled with the left blade closed against its stock rail: mirror in X to throw the points (the drive rod then points to -X: put the lever on that side or accept it). "
                      "Its slide chairs (at slide_chair_ys) also carry the stock rails: leave the standard chairs off the stock rails at those timbers. Put the toe midway between two timbers.")
    made["blades"] = (ob, BLADE_L)
    main.hide(ob)
    for o in stock:
        shapes.remove(o)
    ob = kit.finish(build_frog(), "track_frog", samples=48, floor=0.45, ground=False)
    main.export(ob, "track_frog", "track", ground=False,
                extra={"frog_angle_deg": 16.0, "nose_at": [0, 0, RAIL_TOP], "behind_nose": 1.30, "ahead_of_nose": 1.60, "flangeway": FLANGEWAY, "plate_ys": [-1.0, -0.3333, 0.3333, 1.0],
                       "rail_top": RAIL_TOP},
                notes="A common crossing with wing rails. Origin at the nose (the point where the two gauge lines cross) on the terrain surface; the vee opens toward +Y, its two gauge lines "
                      "at +-8 degrees from the Y axis. The closure rails arrive at y = -1.30 on those same lines; the vee rails leave at y = 1.60. Stands on its own base plates at plate_ys: "
                      "put timbers there. Other angles: build_frog() takes the half angle in stages.FROG_HALF.")
    made["frog"] = (ob, 0.0)
    main.hide(ob)
    FROG.update(FROG_26)
    ob = kit.finish(build_frog(), "track_frog_26", samples=48, floor=0.45, ground=False)
    FROG.update(FROG_16)
    main.export(ob, "track_frog_26", "track", ground=False,
                extra={"frog_angle_deg": 26.0, "nose_at": [0, 0, RAIL_TOP], "behind_nose": FROG_26["behind"], "ahead_of_nose": FROG_26["ahead"], "flangeway": FLANGEWAY,
                       "plate_ys": [round(v, 4) for v in FROG_26["plates"]], "rail_top": RAIL_TOP, "age": 0.5},
                notes="A common crossing of 26 degrees for the simulation's turnout: as track_frog, with its gauge lines at +-13 degrees from the Y axis. The closure rails arrive at "
                      "y = -1.00 on those lines; the vee rails leave at y = 1.20. Base plates at plate_ys (one under the nose).")
    made["frog26"] = (ob, 0.0)
    main.hide(ob)
    p = plain.build_panel_parts("a", 2.0)
    ob = kit.finish(build_check_rail(), "track_check_rail_2m", samples=48, floor=0.45, ground=False)
    for o in plain.flat(p):
        shapes.remove(o)
    main.export(ob, "track_check_rail_2m", "track", ground=False, length=2.0,
                extra={"flangeway": FLANGEWAY, "side": "-X (inside the left running rail); mirror in X for the right", "bracket_ys": [round(y, 4) for y in plain.sleeper_ys(2.0)], "rail_top": RAIL_TOP,
                       "bend_loop_spacing": 0.125},
                notes="One check rail, 2 m, both ends flared: it does not tile. Lay it like a panel (y = 0 to 2 along the track, same centre line) opposite a crossing or round a tight curve.")
    made["check"] = (ob, 2.0)
    main.hide(ob)
    # a single bare rail, for the stock and closure rails of a junction
    p = plain.build_panel_parts("a", 2.0, rails=False)
    ob = plain.finish_panel([plain.build_rail(1, 0.0, 2.0, seed=77, name="rail_r")], "track_rail_bare_2m", 2.0, occluders=plain.flat(p))
    for o in plain.flat(p):
        shapes.remove(o)
    main.export(ob, "track_rail_bare_2m", "track", ground=False, length=2.0,
                extra={"length": 2.0, "rail_top": RAIL_TOP, "gauge": GAUGE, "tiles_along_y": True, "bend_loop_spacing": 0.25, "side": "+X (the right-hand rail); mirror in X for the left"},
                notes="One bare rail in the right-hand position, no chairs: for stock rails beside the switch blades, closure rails and anywhere the renderer places track_chair itself. Tiles along Y.")
    made["rail_bare"] = (ob, 2.0)
    main.hide(ob)
    shapes.remove(floor)


def review_junction(main, made):
    """The junction parts in place on a straight run: blades between the stock rails, the check rail in a panel, the crossing on timbers."""
    main.log("review: junction")
    for o, _ in made.values():
        main.hide(o)
    objs = []

    def put(key, y, x=0.0, mirror=False):
        d = shapes.duplicate(made[key][0], f"rv_{key}_{len(objs)}")
        d.hide_render = d.hide_viewport = False
        v = shapes.verts_of(d)
        if mirror:
            v[:, 0] *= -1
        v[:, 0] += x
        v[:, 1] += y
        shapes.set_verts(d, v)
        objs.append(d)
        return d

    # a 10 m bed; the toe midway between two timbers (y = 2/3), so the slide chairs land on the timbers
    for k in range(5):
        put("bed", k * 2.0)
    for k in range(3):                      # the diverging road's bed, so the long timbers lie on ballast
        put("bed", k * 2.0, 1.25)
    for k in range(15):
        y = plain.SPACING * (k + 0.5)
        if 0.9 < y < 3.8:
            put("sleeper_long", y, 0.35)
        else:
            put("sleeper", y)
    for k in range(5):
        put("rail_bare", k * 2.0)
        put("rail_bare", k * 2.0, mirror=True)
    put("blades", 2 / 3)
    put("check", 6.0)
    fig = main.figure((3.3, 2.0, 0), 160)
    all_ = objs + [fig]
    m = main.rotate_all(all_, 65.0, (0, 3, 0))
    main.shoot(all_, "junction_01_blades_near.jpg", "near", m @ Vector((0.3, 2.2, 0.3)))
    main.shoot(all_, "junction_02_blades_macro.jpg", "macro", m @ Vector((0.2, 1.6, 0.35)))
    main.shoot(all_, "junction_03_check_macro.jpg", "macro", m @ Vector((-0.3, 7.0, 0.35)))
    main.shoot(all_, "junction_00_far.jpg", "far", m @ Vector((0.3, 4.0, 0.3)))
    for o in all_:
        shapes.remove(o)
    # the crossing on four timbers
    objs = []
    for k in range(2):
        put("bed", k * 2.0 - 2.0)
    for y in (-1.0, -1 / 3, 1 / 3, 1.0, 5 / 3, -5 / 3):
        put("sleeper_long", y)
    put("frog", 0.0)
    fig = main.figure((3.2, -0.6, 0), 160)
    all_ = objs + [fig]
    m = main.rotate_all(all_, 65.0, (0, 0, 0))
    main.shoot(all_, "junction_04_frog_near.jpg", "near", m @ Vector((0.3, 0.2, 0.3)))
    main.shoot(all_, "junction_05_frog_macro.jpg", "macro", m @ Vector((0.0, 0.2, 0.35)))
    for o in all_:
        shapes.remove(o)
    for o, _ in made.values():
        main.hide(o, False)


def review_variants(main, made):
    main.log("review: deck and platform")
    for o, _ in made.values():
        main.hide(o)
    for key, name in (("deck", "variant_01_deck"), ("platform", "variant_02_platform")):
        run = plain.assemble({key: made[key]}, [key] * 5, name="rv")
        # stand-ins for the viaduct's parapets or the platform, so the edge is judged the way it will be seen
        walls = []
        for side in ((-1, 1) if key == "deck" else (1,)):
            h = 1.12 if key == "deck" else 0.95
            wdt = 0.45 if key == "deck" else 3.0
            edge = plain.EDGE["deck" if key == "deck" else "narrow"] + 0.005
            w = kit.block((wdt, 10.0, h + 0.2), (side * (edge + wdt / 2), 5.0, (h - 0.2) / 2), 0.02, name="_wall")
            mat = bpy.data.materials.get("_standin") or bpy.data.materials.new("_standin")
            mat.diffuse_color = (0.62, 0.58, 0.5, 1)
            mat.use_nodes = True
            mat.node_tree.nodes["Principled BSDF"].inputs["Base Color"].default_value = (0.62, 0.58, 0.5, 1)
            w.data.materials.clear()
            w.data.materials.append(mat)
            walls.append(w)
        fig = main.figure((2.4 if key == "platform" else 3.6, 4.2, 0.95 if key == "platform" else 0.0), 200)
        all_ = run + walls + [fig]
        m = main.rotate_all(all_, 65.0, (0, 5, 0))
        main.shoot(all_, name + "_near.jpg", "near", m @ Vector((0.3, 5.0, 0.3)))
        main.shoot(all_, name + "_far.jpg", "far", m @ Vector((0.3, 5.0, 0.3)))
        for o in all_:
            shapes.remove(o)
    for o, _ in made.values():
        main.hide(o, False)


def run(main, made):
    if main.want("variants") or main.want("family"):
        do_variants(main, made)
        if main.want("variants") and "norender" not in kit.ARGS and "skipreview" not in kit.ARGS:
            review_variants(main, made)
    if main.want("junction") or main.want("family"):
        do_junction(main, made)
        if main.want("junction") and "norender" not in kit.ARGS and "skipreview" not in kit.ARGS:
            review_junction(main, made)
    if main.want("props") or main.want("family") or "sheets" in main.ONLY:
        import props
        props.run(main, made)
