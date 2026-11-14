"""Every structure reviewed IN ITS SITE: the exported pieces assembled the way the engine will, over water at the real
clearance, on a bank, with track and a train on them, from the game camera and from the film's low side-on angle.

    tools/buildpc/bl.sh railstruct art/blender/railstruct/sites.py --only=pond[,river,valley,road,weir,station] [--cams=film,game] [--states=weathered]

  pond     the low arch kit as Hollowbrook's viaduct: ten tiles, the deck 6 m over the pond, six tiles over water
  river    the girder kit as the river bridge: five tiles, the deck 4 m over the river
  valley   the tall viaduct kit: eight tiles over a dry valley 22 m deep with a stream
The bridges are assembled by the rule of docs/art/asset-contract.md ("Bridge kits") from the sidecars' `bridge_kit`
blocks alone: if this script needs a number that is not in a sidecar, the contract is wrong.
Ground, water, track and train are review props or other areas' exports; nothing is exported from here.
"""
import math
import os
import sys

sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), ".."))
import bpy  # noqa: E402
import numpy as np  # noqa: E402
from mathutils import Matrix  # noqa: E402

import lib  # noqa: E402
from lib import shapes  # noqa: E402
from ttd import wb  # noqa: E402
from railstruct import rs  # noqa: E402
from railstruct import family as F  # noqa: E402
from railstruct.guideway import tube  # noqa: E402
from weather import assets, preview  # noqa: E402

EXTRA = []          # (object, sidecar, category): track and train, weathered with their own masks


def reset():
    lib.reset()
    F.SRC.clear()
    F.INST.clear()
    F._track_mats.clear()
    EXTRA.clear()


def kit_pieces(kit):
    """The kit's sidecars by role, read from the export folder."""
    out = {}
    root = os.path.join(assets.EXPORT, "building")
    for fn in sorted(os.listdir(root)):
        if not (fn.startswith("bridge_") and fn.endswith(".json")):
            continue
        side = assets.sidecar("building", fn[:-5], assets.EXPORT)
        bk = side.get("bridge_kit")
        if bk and bk["kit"] == kit:
            out.setdefault(bk["role"], []).append((fn[:-5], bk))
    return out


def choose_kit(clearance):
    root = os.path.join(assets.EXPORT, "building")
    for fn in sorted(os.listdir(root)):
        if fn.startswith("bridge_") and fn.endswith(".json"):
            bk = assets.sidecar("building", fn[:-5], assets.EXPORT).get("bridge_kit")
            if bk and bk["role"] == "span":
                lo, hi = bk["clearance_m"]
                if clearance >= lo and (hi is None or clearance < hi):
                    return bk["kit"]
    raise RuntimeError(f"no kit for a clearance of {clearance} m")


def bridge(n_tiles, level, ground, water=None, x=0.0, y0=0.0):
    """Assembles a run of n_tiles along +Y from y0, deck at `level`, by the contract's rule. ground(x, y) and the water
    height (or None) describe the site. Returns the kit's name."""
    length = n_tiles * 8.0
    line = lambda yy: max(ground(x, yy), water if water is not None else -1e9)    # noqa: E731
    clearance = level - min(line(y0 + 4.0 * k) for k in range(2 * n_tiles + 1))
    kit = choose_kit(clearance)
    P = kit_pieces(kit)
    spans = {bk["module_m"]: aid for aid, bk in P["span"]}
    bk0 = P["span"][0][1]
    for role in P:
        for aid, _ in P[role]:
            if aid not in F.SRC:
                F.source(aid, ground=None, chain=role in ("span", "abutment"))
    print(f"sites: {n_tiles} tiles, clearance {clearance:.1f} m -> kit {kit}; springing {bk0['springing_z']}")
    # spans: the longest module that fits, an odd tile as one 8 m span at the end with the higher ground
    mods = []
    big = max(spans)
    left = length
    while left >= big - 1e-6:
        mods.append(big)
        left -= big
    if left > 1e-6:
        if ground(x, y0 + 4.0) >= ground(x, y0 + length - 4.0):
            mods.insert(0, left)
        else:
            mods.append(left)
    yy = y0
    joints = []
    for m in mods:
        F.place(spans[m], x=x, y=yy + m / 2, z=level)
        yy += m
        joints.append(yy)
    joints = joints[:-1]
    for j in joints:
        if "pier" in P:
            F.place(P["pier"][0][0], x=x, y=j, z=level)
        else:
            wet = water is not None and ground(x, j) < water
            base = next(aid for aid, bk in P["base"] if bk["in"] == ("water" if wet else "land"))
            bkb = next(bk for aid, bk in P["base"] if aid == base)
            zb = line(j)
            F.place(base, x=x, y=j, z=zb)
            var = P["shaft"][0][1]["variants"]
            unit = bk0["shaft_unit_m"]
            z, k = level + bk0["springing_z"], 0
            while z > zb + bkb["base_top_m"] - 1e-6:
                F.place(var[k % len(var)], x=x, y=j, z=z, rot=180.0 if (k // len(var)) % 2 else 0.0)
                z -= unit
                k += 1
    ab = P["abutment"][0][0]
    F.place(ab, x=x, y=y0 + length, z=level)
    F.place(ab, x=x, y=y0, z=level, rot=180.0)
    return kit, clearance


def load(category, asset_id, name=None):
    side = assets.sidecar(category, asset_id, assets.EXPORT)
    ob = assets.import_glb(os.path.join(assets.EXPORT, category, asset_id + ".glb"), name or asset_id)
    w = side.get("wmask")
    if w:
        i = w.get("uv_index", w.get("texcoord", len(ob.data.uv_layers) - 1))
        if 0 <= i < len(ob.data.uv_layers):
            ob.data.uv_layers[i].name = "wmask"
    F.ensure_tint(ob)
    return ob, side


def track(y_a, y_b, level, deck=True, x=0.0):
    """The track kit's own panels: the deck trough on a bridge, the plain line on the banks."""
    aid, step = ("track_panel_deck_2m", 2.0) if deck else ("track_panel_8m", 8.0)
    try:
        src, side = load("track", aid, "_src_" + aid + str(len(EXTRA)))
    except Exception as e:  # noqa: BLE001
        print("sites: no", aid, repr(e))
        return
    yy = y_a
    while yy < y_b - 1e-6:
        d = shapes.duplicate(src, f"{aid}_{len(EXTRA)}")
        d.matrix_world = Matrix.Translation((x, yy, level))
        EXTRA.append((d, side, "track"))
        yy += step
    src.hide_render = True


def train(y_head, level, ids=("loco_express_a", "tender_a", "coach_a", "coach_a"), x=0.0):
    """A train on the rails (rail top 0.45 m over the deck), its nose toward -Y at y_head."""
    yy = y_head
    for aid in ids:
        try:
            side = assets.sidecar("rolling", aid, assets.EXPORT)
            b = side["bounds"]
            yc = yy - b["min"][1]
            for ob, sd, kind in assets.assemble(aid, at=(x, yc, level + 0.45), weathered=False):
                F.ensure_tint(ob)
                w = sd.get("wmask")
                if w:
                    i = w.get("uv_index", len(ob.data.uv_layers) - 1)
                    if 0 <= i < len(ob.data.uv_layers):
                        ob.data.uv_layers[i].name = "wmask"
                EXTRA.append((ob, sd, "rolling"))
            yy = yc + b["max"][1] + 0.05
        except Exception as e:  # noqa: BLE001
            print("sites: no", aid, repr(e))


def weather_extra():
    for k, (ob, side, cat) in enumerate(EXTRA):
        w = side.get("wmask")
        try:
            preview.apply(ob, age=float(side.get("age") or 0.5), damp=0.3, soot=0.5, seed=k * 5 + 3, category=cat,
                          mask=os.path.join(assets.EXPORT, side.get("category", cat), w["file"]) if w else None, anchors=side.get("anchors") or {},
                          world=cat == "track")
        except Exception as e:  # noqa: BLE001
            print("sites: could not weather", ob.name, repr(e))


def shoot(tag, cams, ground_z=None, **common):
    states = rs.ARGS.get("states", "clean,weathered").split(",")
    samples = int(rs.ARGS.get("samples", 40))
    obs = [d for d, _ in F.INST]
    for state in ("clean", "weathered"):
        if state == "weathered":
            if "noweather" in rs.ARGS:
                break
            F.weather_all(ground={aid: ground_z for aid in F.SRC} if ground_z is not None else None)
            weather_extra()
        if state not in states or "norender" in rs.ARGS:
            continue
        for cname, kw in cams:
            if "cams" in rs.ARGS and cname not in rs.ARGS["cams"].split(","):
                continue
            k = dict(ground=False, figure=False, look=F.LOOK, samples=samples)
            k.update(common)
            k.update(kw)
            wb.gamecam(obs, wb.out(f"site_{tag}_{cname}_{state}{rs.ARGS.get('suffix', '')}.jpg"), **k)


def valley(half, level, bed, bank=14.0, flat=None):
    """Ground for a run of 2 * half metres centred on y = 0: at deck level beyond both ends, falling in a smooth bank
    to the bed. Like the engine's land, it is the same right across (the bridge crosses it square)."""
    def fn(X, Y):
        t = np.clip((half - np.abs(Y)) / bank, 0.0, 1.0)
        z = level + (bed - level) * t * t * (3 - 2 * t)
        lumps = 0.10 * np.sin(X * 0.21 + Y * 0.13) + 0.07 * np.sin(X * 0.53 - Y * 0.37) + 0.04 * np.sin(X * 1.1 + Y * 0.9)
        return z + lumps * np.clip(t * 3, 0, 1) * (1.0 if flat is None else flat)
    return fn


def scalar(fn):
    return lambda x, y: float(fn(np.array([x], float), np.array([y], float))[0])


# ---------------------------------------------------------------- the sites

def pond_scene():
    """Hollowbrook's viaduct: ten tiles, deck at level 9, the pond at level 3 (six metres under the deck), six tiles
    over water, the bed three metres down. Runs north to south; the camera stands west, where the afternoon sun is."""
    reset()
    n, C, depth = 10, 6.0, 3.0
    half = n * 4.0
    # docs/core/hollowbrook.md, "Site fit": bed 2 m under the pond between the two middle piers, the outer piers on the bank a metre
    # over the water, the land 3.2 m under the deck in the middle of the end spans, at the deck where the abutments stand
    fn = profile([(0.0, -8.0), (16.0, -8.0), (21.5, -7.0), (24.0, -5.0), (32.0, -3.2), (40.0, 0.0), (400.0, 0.0)])
    kit, cl = bridge(n, 0.0, scalar(fn), water=-C, y0=-half)
    gm = F.ground_mat("site_pond_ground", ("grass_rough", "meadow_flowers"),
                      layers=[("pasture", ("noise", 0.02, 0.50, 0.66)), ("river_bank", ("below", -C + 0.9, 0.6, 0.8))], vary=0.3)
    F._grid("terrain", fn, -160, 160, -130, 130, 0.5, gm)
    F._grid("pond", lambda X, Y: np.full_like(X, -C), -400, 400, -half, half, 8.0, F.water_mat())
    track(-half, half, 0.0, deck=True)
    for a, b in ((-half - 64.0, -half), (half, half + 64.0)):
        track(a, b, 0.0, deck=False)
    train(-28.0, 0.0)
    kw = dict(sun_az=248.0, sun_el=30.0, ground_z=-C)
    shoot("pond", [("film", dict(shot=(92.0, 70.0, 5.6, 1.4), az=270.0, target=(0, -6.0, -3.6), tilt_shift=False)),
                   ("film_wide", dict(shot=(150.0, 50.0, 5.6, 2.2), az=262.0, target=(0, 0.0, -3.0), tilt_shift=False)),
                   ("game", dict(shot=(170.0, 76.0, 2.0, 36.0), az=236.0, target=(0, 0.0, -3.0))),
                   ("near", dict(shot=(46.0, 70.0, 4.0, 14.0), az=250.0, target=(0, 9.0, -4.0), tilt_shift=False)),
                   ("end", dict(shot=(46.0, 60.0, 4.0, 13.0), az=243.0, target=(0, -35.0, -0.8), tilt_shift=False))], **kw)


def river_scene():
    """Hollowbrook's river bridge: five tiles, the deck 4 m over the river, the bed two metres down."""
    reset()
    n, C, depth = 5, 4.0, 2.0
    half = n * 4.0
    # "Site fit": joints at +/-4 m over water (bed 1.5 m under it), at +/-12 m on the bank a metre over the river, abutments at the deck
    fn = profile([(0.0, -5.5), (8.0, -5.5), (10.5, -4.4), (12.0, -3.0), (20.0, 0.0), (400.0, 0.0)])
    bridge(n, 0.0, scalar(fn), water=-C, y0=-half)
    gm = F.ground_mat("site_river_ground", ("grass_rough", "pasture"),
                      layers=[("meadow_flowers", ("noise", 0.02, 0.52, 0.66)), ("river_bank", ("below", -C + 0.8, 0.5, 0.7))], vary=0.3)
    F._grid("terrain", fn, -160, 160, -120, 120, 0.5, gm)
    F._grid("river", lambda X, Y: np.full_like(X, -C), -400, 400, -half, half, 8.0, F.water_mat())
    track(-half, half, 0.0, deck=True)
    for a, b in ((-half - 64.0, -half), (half, half + 64.0)):
        track(a, b, 0.0, deck=False)
    train(-14.0, 0.0, ids=("loco_tank_a", "wagon_coal_a", "wagon_coal_a", "wagon_van_a", "wagon_brake_a"))
    kw = dict(sun_az=248.0, sun_el=30.0, ground_z=-C)
    shoot("river", [("film", dict(shot=(60.0, 70.0, 5.6, 2.0), az=270.0, target=(0, -2.0, -1.5), tilt_shift=False)),
                    ("game", dict(shot=(150.0, 76.0, 2.0, 36.0), az=236.0, target=(0, 0.0, -1.5))),
                    ("near", dict(shot=(30.0, 60.0, 4.0, 12.0), az=245.0, target=(0, 2.0, -1.0), tilt_shift=False)),
                    ("deck", dict(shot=(26.0, 50.0, 4.0, 24.0), az=200.0, target=(0, 4.0, 0.5), tilt_shift=False))], **kw)


def valley_scene():
    """The tall kit: eight tiles over a dry valley 22 m deep with a stream in its bottom."""
    reset()
    n, C = 8, 22.0
    half = n * 4.0
    fn = valley(half, 0.0, -C, bank=26.0)
    bridge(n, 0.0, scalar(fn), water=-C + 0.6, y0=-half)
    gm = F.ground_mat("site_valley_ground", ("grass_rough", "meadow_flowers"),
                      layers=[("pasture", ("noise", 0.02, 0.50, 0.66)), ("river_bank", ("below", -C + 1.2, 0.5, 0.7))], vary=0.3)
    F._grid("terrain", fn, -200, 200, -140, 140, 0.5, gm)
    F._grid("stream", lambda X, Y: np.full_like(X, -C + 0.6), -400, 400, -5.0, 5.0, 5.0, F.water_mat())
    track(-half, half, 0.0, deck=True)
    for a, b in ((-half - 64.0, -half), (half, half + 64.0)):
        track(a, b, 0.0, deck=False)
    train(-24.0, 0.0)
    kw = dict(sun_az=248.0, sun_el=30.0)
    shoot("valley", [("film", dict(shot=(150.0, 60.0, 5.6, 2.0), az=270.0, target=(0, 0.0, -9.0), tilt_shift=False)),
                     ("game", dict(shot=(220.0, 76.0, 2.0, 34.0), az=236.0, target=(0, 0.0, -9.0))),
                     ("near", dict(shot=(60.0, 60.0, 4.0, 4.0), az=250.0, target=(0, 4.0, -14.0), tilt_shift=False))], **kw)


def profile(knots, lump=0.08):
    """Ground that is the same right across: height by distance from the middle of the run, through the given knots."""
    ys, zs = [k[0] for k in knots], [k[1] for k in knots]

    def fn(X, Y):
        z = np.interp(np.abs(Y), ys, zs)
        return z + lump * (np.sin(X * 0.21 + Y * 0.13) + 0.6 * np.sin(X * 0.53 - Y * 0.37)) * np.clip(-z / 2.0, 0, 1) * np.clip((np.abs(Y) - 2.0) / 6.0, 0, 1)
    return fn


def road_scene():
    """Bridge Street's stone bridge at its site: the lane at level 5 on both banks, the river at level 2 (3.0 m under the
    road, 1.1 m under the springing), its bed at 1; the land falls from the lane's level at y = +/-8 to the bed at 0."""
    reset()
    fn = profile([(0.0, -4.0), (8.0, 0.0), (300.0, 0.0)], lump=0.0)
    F.source("bridge_road_stone_a", ground=-3.0)
    F.place("bridge_road_stone_a")
    gm = F.ground_mat("site_road_ground", ("grass_rough", "meadow_flowers"),
                      layers=[("river_bank", ("below", -2.2, 0.5, 0.6)), ("earth_path", ("rect", 0.0, 1.9, 0.0, 300.0, 0.25, 0.3))], vary=0.3)
    F._grid("terrain", fn, -120, 120, -120, 120, 0.5, gm)
    F._grid("river", lambda X, Y: np.full_like(X, -3.0), -300, 300, -8.0, 8.0, 4.0, F.water_mat())
    kw = dict(sun_az=238.0, sun_el=33.0, ground_z=-3.0)
    shoot("road", [("side", dict(shot=(38.0, 60.0, 5.6, 5.0), az=270.0, target=(0, 0.0, -1.0), tilt_shift=False)),
                   ("game", dict(shot=(110.0, 76.0, 2.0, 36.0), az=232.0, target=(0, 0.0, -1.0))),
                   ("near", dict(shot=(30.0, 50.0, 4.0, 20.0), az=222.0, target=(0, -1.0, -0.5), tilt_shift=False))], **kw)


def weir_scene():
    """The mill weir across the neck of the pond: four weir_a, weir_end_a against the +X bank and weir_end_a_m (with the
    sluice) against the -X bank. The pond stands at z = 0 above it, the river at -1.0 below; the banks are one metre
    above each water. The water planes and the white water on the glacis are review props: water is the engine's."""
    reset()
    from railstruct import weir as W
    for aid in ("weir_a", "weir_end_a", "weir_end_a_m"):
        F.source(aid, ground=None, chain=True)
    for xx in (-12.0, -4.0, 4.0, 12.0):
        F.place("weir_a", x=xx)
    F.place("weir_end_a", x=20.0)
    F.place("weir_end_a_m", x=-20.0)
    # As in the engine (docs/review/ue-rail/sitefit/19_weir_end_wall.jpg): the tile under each end slot is water, so the
    # bank only begins at the slot's outer edge (|x| = 24) and the bed slopes up to it over the last metre and a half.
    edge = 22.6

    def fn(X, Y):
        bank = np.where(Y > -0.4, 1.0, np.where(Y < -3.0, 0.0, (Y + 3.0) / 2.6))
        bed = np.where(Y > 0.0, -3.0, -2.6)
        t = np.clip((np.abs(X) - edge) / 1.6, 0.0, 1.0)
        return bed + (bank - bed) * t * t * (3 - 2 * t) + 0.05 * np.sin(X * 0.4 + Y * 0.23) * t
    gm = F.ground_mat("site_weir_ground", ("grass_rough", "meadow_flowers"),
                      layers=[("pasture", ("noise", 0.02, 0.50, 0.66)), ("river_bank", ("below", 0.35, 0.4, 0.5))], vary=0.3)
    F._grid("terrain", fn, -110, 110, -110, 110, 0.5, gm)
    wm = F.water_mat()
    F._grid("pond", lambda X, Y: np.full_like(X, 0.0), -60, 60, W.SILL_Y1 - 0.12, 110.0, 1.0, wm)
    F._grid("tail", lambda X, Y: np.full_like(X, -1.0), -60, 60, -110.0, W.SILL_Y0 - W.RUN * 0.80, 1.0, wm)
    # white water down the glacis: thin and streaky at the top, closing to foam at the toe
    xs = np.linspace(-19.4, 21.2, 200)
    ts = np.linspace(0.0, 0.86, 24)
    pts = [(W.SILL_Y1 - 0.02, 0.0), (W.SILL_Y0 + 0.02, 0.0)]
    vs = []
    for x in xs:
        xl = (x % 8.0) - 4.0                    # the slot's own x: the slots' centres are at 4 + 8 k
        vs += [(x, p[0], p[1]) for p in pts] + [(x, W.SILL_Y0 - W.RUN * t, W.glacis_z(xl, t) + 0.035 + 0.02 * (1 - t)) for t in ts]
    n = len(pts) + len(ts)
    fs = [(i * n + j, i * n + j + 1, (i + 1) * n + j + 1, (i + 1) * n + j) for i in range(len(xs) - 1) for j in range(n - 1)]
    me = bpy.data.meshes.new("sheet")
    me.from_pydata(vs, [], fs)
    me.shade_smooth()
    m = bpy.data.materials.new("review_sheet")
    m.use_nodes = True
    nt = m.node_tree
    b = nt.nodes["Principled BSDF"]
    b.inputs["Base Color"].default_value = (0.90, 0.93, 0.93, 1.0)
    b.inputs["Roughness"].default_value = 0.28
    tc = nt.nodes.new("ShaderNodeTexCoord")
    mp = nt.nodes.new("ShaderNodeMapping")
    mp.inputs["Scale"].default_value = (5.0, 0.45, 0.45)
    nz_ = nt.nodes.new("ShaderNodeTexNoise")
    nz_.inputs["Scale"].default_value = 1.0
    nz_.inputs["Detail"].default_value = 6.0
    nt.links.new(tc.outputs["Object"], mp.inputs["Vector"])
    nt.links.new(mp.outputs[0], nz_.inputs["Vector"])
    sep = nt.nodes.new("ShaderNodeSeparateXYZ")
    nt.links.new(tc.outputs["Object"], sep.inputs[0])
    tt = nt.nodes.new("ShaderNodeMapRange")                     # 0 at the lip .. 1 at the toe
    tt.inputs["From Min"].default_value = W.SILL_Y0
    tt.inputs["From Max"].default_value = W.TOE_Y
    nt.links.new(sep.outputs["Y"], tt.inputs["Value"])
    sq = nt.nodes.new("ShaderNodeMath")
    sq.operation = "POWER"
    sq.inputs[1].default_value = 1.6
    nt.links.new(tt.outputs["Result"], sq.inputs[0])
    st = nt.nodes.new("ShaderNodeMapRange")                     # the streaks
    st.inputs["From Min"].default_value = 0.42
    st.inputs["From Max"].default_value = 0.66
    st.inputs["To Min"].default_value = 0.10
    st.inputs["To Max"].default_value = 0.62
    nt.links.new(nz_.outputs["Fac"], st.inputs["Value"])
    add = nt.nodes.new("ShaderNodeMath")
    add.operation = "ADD"
    add.use_clamp = True
    nt.links.new(st.outputs["Result"], add.inputs[0])
    nt.links.new(sq.outputs[0], add.inputs[1])
    nt.links.new(add.outputs[0], b.inputs["Alpha"])
    me.materials.append(m)
    ob = bpy.data.objects.new("sheet", me)
    bpy.context.scene.collection.objects.link(ob)
    if "nosheet" in rs.ARGS:
        ob.hide_render = True
    kw = dict(sun_az=232.0, sun_el=34.0)
    shoot("weir", [("game", dict(shot=(120.0, 76.0, 2.0, 36.0), az=160.0, target=(0, -2.0, 0.0))),
                   ("low", dict(shot=(30.0, 50.0, 5.6, 13.0), az=166.0, target=(4.0, -2.4, -0.6), tilt_shift=False)),
                   ("bar", dict(shot=(24.0, 50.0, 4.0, 22.0), az=150.0, target=(19.0, -4.5, -0.3), tilt_shift=False)),
                   ("sluice", dict(shot=(17.0, 50.0, 4.0, 20.0), az=205.0, target=(-19.4, -1.0, 0.6), tilt_shift=False)),
                   # from the bank behind each end, both waters in view: is there water behind the wall?
                   ("behind", dict(shot=(24.0, 50.0, 4.0, 26.0), az=62.0, target=(22.6, -2.0, 0.0), tilt_shift=False)),
                   ("behind_dn", dict(shot=(20.0, 50.0, 4.0, 16.0), az=128.0, target=(22.4, -5.5, -0.3), tilt_shift=False)),
                   ("behind_m", dict(shot=(24.0, 50.0, 4.0, 26.0), az=298.0, target=(-22.6, -2.0, 0.0), tilt_shift=False)),
                   ("fern", dict(shot=(4.6, 50.0, 5.6, 12.0), az=255.0, target=(21.15, 2.0, 0.55), tilt_shift=False))], **kw)


def station_scene():
    """Platform ends inside the station's own tiles: a side platform and an island, seven tiles long; on each the first
    and the last tile carry the ramp, the five between are level. The canopy stands on level tiles only. Beyond the last
    tile the track runs on alone: nothing of the station is on it."""
    reset()
    ids = ("platform_side_8m", "platform_side_plain_8m", "platform_ramp_8m", "platform_ramp_8m_m", "platform_ramp_plain_8m", "platform_ramp_plain_8m_m",
           "platform_canopy_8m", "platform_canopy_end")
    for aid in ids:
        F.source(aid, ground=1.40 if "canopy_8m" in aid else (None if "canopy_end" in aid else 0.0), chain="ramp" not in aid)
    ys = [-24.0 + 8.0 * i for i in range(7)]

    def platform(x, rot, fenced):
        """A platform on the track at x; rot 0 puts it on the track's +X side, 180 on its -X side."""
        for i, y in enumerate(ys):
            first, last = i == 0, i == len(ys) - 1
            if first or last:
                hi_end = last if rot == 0 else first               # the end toward the platform frame's +Y
                aid = ("platform_ramp_8m" if fenced else "platform_ramp_plain_8m") + ("" if hi_end else "_m")
            else:
                aid = "platform_side_8m" if fenced else "platform_side_plain_8m"
            F.place(aid, x=x, y=y, rot=rot)

    platform(0.0, 0.0, True)
    platform(16.0, 0.0, False)
    platform(24.0, 180.0, False)
    for y in (-8.0, 0.0, 8.0):
        F.place("platform_canopy_8m", x=20.0, y=y)
    F.place("platform_canopy_end", x=20.0, y=-12.0)
    F.place("platform_canopy_end", x=20.0, y=12.0, rot=180.0)
    for x in (0.0, 16.0, 24.0):
        track(-80.0, 80.0, 0.0, deck=False, x=x)
    train(-44.0, 0.0, ids=("loco_express_a", "tender_a", "coach_a", "coach_a", "coach_a"))
    gm = F.ground_mat("site_station_ground", ("grass_rough", "pasture"),
                      layers=[("grass_worn", ("rect", 11.0, 22.0, 0.0, 300.0, 2.0, 2.0)), ("cinder_ash", ("rect", 12.0, 18.5, 0.0, 300.0, 1.0, 1.1)),
                              ("ballast_weedy", ("patches", 12.0, 18.5, 0.0, 300.0, 1.0, 1.1, 0.07, 0.50, 0.66))], vary=0.26)
    F._grid("ground", lambda X, Y: 0.02 * np.sin(X * 0.4) * np.sin(Y * 0.33), -300, 300, -300, 300, 6.0, gm)
    kw = dict(sun_az=250.0, sun_el=34.0)
    shoot("station", [("game", dict(shot=(150.0, 76.0, 2.0, 38.0), az=225.0, target=(11.0, 10.0, 1.0))),
                      ("end", dict(shot=(34.0, 50.0, 4.0, 22.0), az=160.0, target=(10.0, 23.0, 0.8), tilt_shift=False)),
                      ("end_low", dict(shot=(26.0, 50.0, 4.0, 9.0), az=195.0, target=(2.5, 24.0, 0.8), tilt_shift=False))], **kw)


def _find(aid):
    """The export category an id lives in, or None if it has not been exported yet."""
    for cat in ("track", "rolling", "building", "prop", "life"):
        if os.path.exists(os.path.join(assets.EXPORT, cat, aid + ".glb")) and os.path.exists(os.path.join(assets.EXPORT, cat, aid + ".json")):
            return cat
    return None


def maglev_scene():
    """guideway_station_a (2050) in its site: on level ground, the running surface 9 m up, a lane in front of the
    forecourt. The guideway and the train are the track and rolling stock artists' exports when they are there;
    until then plain STAND-INS built to their published numbers (deck 2.80 m wide and 1.80 m deep, pylons every 16 m;
    a three-car set of 26.0 + 24.8 + 26.0 m, 3.44 m wide, floor at +1.00)."""
    reset()
    H = 9.0
    F.source("guideway_station_a", ground=-H)
    F.place("guideway_station_a", z=H)
    from railstruct import guideway as GW
    real = []
    bare, std, pyl = _find("guideway_beam_16m_bare"), _find("guideway_beam_16m"), _find("guideway_pylon")
    g = rs.Geo(5)
    if bare and pyl:
        sb, sdb = load(bare, "guideway_beam_16m_bare", "_src_beam_bare")
        ss, sds = load(std, "guideway_beam_16m", "_src_beam") if std else (sb, sdb)
        sp, sdp = load(pyl, "guideway_pylon", "_src_pylon")
        for k in range(-10, 10):
            yc = 8.0 + 16.0 * k
            src, sd = (sb, sdb) if -48.0 < yc < 48.0 else (ss, sds)
            d = shapes.duplicate(src, f"beam_{k}")
            d.matrix_world = Matrix.Translation((0.0, yc, H))
            EXTRA.append((d, sd, "track"))
        for k in range(-10, 11):
            d = shapes.duplicate(sp, f"pylon_{k}")
            d.matrix_world = Matrix.Translation((0.0, 16.0 * k, H))
            EXTRA.append((d, sdp, "track"))
        for o in {sb, ss, sp}:
            o.hide_render = True
        real.append("guideway")
    else:
        g.box(GW.C, (-1.40, -168.0, H - 0.30), (1.40, 168.0, H), tint=GW.CONC)
        g.box(GW.C, (-0.70, -168.0, H - 1.80), (0.70, 168.0, H - 0.29), tint=GW.CONC)
        for k in range(-10, 11):
            g.box(GW.C, (-1.45, 16.0 * k - 0.95, H - 2.85), (1.45, 16.0 * k + 0.95, H - 1.80), ch=0.08, tint=GW.CONC)
            g.box(GW.C, (-0.80, 16.0 * k - 0.60, -0.3), (0.80, 16.0 * k + 0.60, H - 2.84), ch=0.05, tint=GW.CONC)
    car_a, car_b = _find("maglev_car_a"), _find("maglev_car_b")
    if car_a and car_b:
        for aid, yc, rot in (("maglev_car_a", -25.4, 0.0), ("maglev_car_b", 0.0, 0.0), ("maglev_car_a", 25.4, 180.0)):
            for ob, sd, kind in assets.assemble(aid, at=(0.0, yc, H), rot_z=rot, weathered=False):
                F.ensure_tint(ob)
                w = sd.get("wmask")
                if w:
                    i = w.get("uv_index", len(ob.data.uv_layers) - 1)
                    if 0 <= i < len(ob.data.uv_layers):
                        ob.data.uv_layers[i].name = "wmask"
                EXTRA.append((ob, sd, "rolling"))
        real.append("train")
    else:
        g._iron = True
        for (y0, y1) in ((-38.4, -12.45), (-12.35, 12.35), (12.45, 38.4)):
            g.box("m_paint", (-1.72, y0, H + 0.28), (1.72, y1, H + 3.86), ch=0.45, tint=(0.62, 0.63, 0.64))
            g.box("m_paint", (-1.78, y0 + 0.3, H - 0.82), (1.78, y1 - 0.3, H + 0.30), ch=0.05, tint=(0.05, 0.055, 0.06))
            for sx in (-1, 1):
                g.poly(GW.GL, [(sx * 1.726, y0 + 1.6, H + 1.95), (sx * 1.726, y1 - 1.6, H + 1.95), (sx * 1.726, y1 - 1.6, H + 2.95), (sx * 1.726, y0 + 1.6, H + 2.95)], (sx, 0, 0))
        g._iron = False
    print("sites: maglev scene uses the real", real or "nothing: both the guideway and the train are STAND-INS")
    if g.faces:
        so = g.to_object("standins")
        so.data.color_attributes[0].name = F.SRC["guideway_station_a"]["ob"].data.color_attributes[0].name       # the imported materials read this name
        F.ensure_tint(so)
    gm = F.ground_mat("site_maglev_ground", ("grass_rough", "pasture"),
                      layers=[("grass_worn", ("rect", 0.0, 16.0, 6.0, 44.0, 2.0, 2.0)), ("earth_path", ("patches", 0.0, 9.0, 12.0, 34.0, 1.5, 1.5, 0.09, 0.45, 0.62)),
                              ("soil_lane", ("rect", 0.0, 300.0, -53.2, 4.4, 0.6, 0.7))], vary=0.26)
    F._grid("ground", lambda X, Y: 0.02 * np.sin(X * 0.4) * np.sin(Y * 0.33), -420, 420, -420, 420, 6.0, gm)
    kw = dict(sun_az=236.0, sun_el=31.0, ground_z=-H)
    shoot("maglev", [("game", dict(shot=(215.0, 76.0, 2.0, 36.0), az=225.0, target=(0.0, -6.0, 6.0))),
                     ("front", dict(shot=(62.0, 50.0, 4.0, 12.0), az=204.0, target=(0.0, -40.0, 4.6), tilt_shift=False)),
                     ("platform", dict(shot=(22.0, 28.0, 4.0, 1.5), az=181.0, target=(-4.3, 4.0, 11.3), tilt_shift=False)),
                     ("roof", dict(shot=(72.0, 60.0, 4.0, 40.0), az=250.0, target=(-6.0, -27.0, 5.5), tilt_shift=False)),
                     ("side", dict(shot=(130.0, 76.0, 2.8, 18.0), az=272.0, target=(0.0, -8.0, 6.5), tilt_shift=False)),
                     ("cafe", dict(shot=(19.0, 40.0, 4.0, 9.0), az=215.0, target=(-6.0, -41.0, 1.6), tilt_shift=False))], **kw)


_srcs = {}


def put(category, aid, x=0.0, y=0.0, z=0.0, rot=0.0):
    """A copy of an exported asset (any category), weathered later with its own mask; moving parts in their rest pose."""
    if aid not in _srcs:
        ob, side = load(category, aid, "_src_" + aid)
        ob.hide_render = True
        _srcs[aid] = (ob, side)
    ob, side = _srcs[aid]
    d = shapes.duplicate(ob, f"{aid}_{len(EXTRA)}")
    M = Matrix.Translation((x, y, z)) @ Matrix.Rotation(math.radians(rot), 4, "Z")
    d.matrix_world = M
    d.hide_render = False
    EXTRA.append((d, side, category))
    for prt in side.get("parts") or []:
        put(category, prt["mesh"], *(M @ __import__("mathutils").Vector(prt["at"])), rot=rot)
    return d, side


def people(side, M_xy, rot, n=None):
    """Workers at an asset's worker_* anchors: the life artist's labourer, frame 0 of his clip (the engine plays it)."""
    pid = (side.get("people") or {}).get("id")
    if not pid or not _find(pid):
        return
    for k, (name, p) in enumerate(sorted((side.get("anchors") or {}).items())):
        if name.startswith("worker"):
            a = math.radians(rot)
            x = M_xy[0] + p[0] * math.cos(a) - p[1] * math.sin(a)
            y = M_xy[1] + p[0] * math.sin(a) + p[1] * math.cos(a)
            put("life", pid, x, y, M_xy[2] + p[2], rot=rot + 70.0 * k + 25.0)


def renewal_scene():
    """The renewal kits in their two looks, on real ground in low sun, as the engine will lay them: west (x < 0) a 1900
    street, east a 1960 one, each with a building in scaffolding, a demolition heap, a cleared plot, a frame going up, a
    crane and a machine; in front, a cottage on a slope on its foundations."""
    reset()
    _srcs.clear()
    for look, x0 in (("1900", -26.0), ("1960", 18.0)):
        # a house in scaffolding: three bays, three lifts and the top, on its street face (-Y)
        hid = "house_terrace_a" if look == "1900" else "shop_a"
        put("building", hid, x0, 0.0)
        for i in (-1, 0, 1):
            for lift in range(3):
                put("prop", f"prop_site_scaffold_{look}_a", x0 + 2.0 * i, -3.45, 2.0 * lift)
            put("prop", f"prop_site_scaffold_{look}_top_a", x0 + 2.0 * i, -3.45, 6.0)
        # the next plot: hoarding with its gate along the street, rubble, the machine digging
        xp = x0 + 9.0
        for k, xx in enumerate((xp - 3.0, xp + 3.0)):
            put("prop", f"prop_site_hoarding_{look}_a", xx, -4.0)
        put("prop", f"prop_site_hoarding_gate_{look}_a", xp, -4.0)
        _, sd = put("prop", "prop_site_rubble_a", xp - 0.5, 1.0)
        people(sd, (xp - 0.5, 1.0, 0.0), 0.0)
        _, sd = put("prop", f"prop_site_machine_{look}_a", xp + 2.6, 5.5, rot=200.0)
        people(sd, (xp + 2.6, 5.5, 0.0), 200.0)
        # behind: a cleared tile and a frame going up two storeys, the crane beside it
        xc = x0 + 4.0
        _, sd = put("prop", "prop_site_cleared_a", xc, 12.0)
        people(sd, (xc, 12.0, 0.0), 0.0)
        for st in range(2 if look == "1900" else 3):
            for bx in (-2.0, 2.0):
                _, sd = put("prop", f"prop_site_frame_{look}_a", xc + 10.0 + bx, 12.0, 3.2 * st)
                if st == (1 if look == "1900" else 2) and bx < 0:
                    people(sd, (xc + 10.0 + bx, 12.0, 3.2 * st), 0.0)
        put("prop", f"prop_site_crane_{look}_a", xc + 10.0, 19.0, rot=210.0 if look == "1960" else 160.0)
    # foundations: a cottage on ground falling 1.6 m to the street, its plinth wall, corners and steps
    from railstruct import renewal as RN
    slope = lambda yy: 1.6 * np.clip((yy + 6.0) / 9.0, 0.0, 1.0)                                        # noqa: E731
    put("building", "house_cottage_a", -3.0, -16.0, 1.6)
    for kind, x0 in (("stone", -3.0),):
        for k in range(7):
            put("prop", f"prop_foundation_{kind}_a", x0 - 3.0 + k, -16.0 - 3.46, 1.6)
        put("prop", f"prop_foundation_{kind}_corner_a", x0 - 3.48, -16.0 - 3.46, 1.6)
        put("prop", f"prop_foundation_{kind}_corner_a", x0 + 3.48, -16.0 - 3.46, 1.6, rot=90.0)
        for k in range(7):
            put("prop", f"prop_foundation_{kind}_a", x0 - 3.48, -16.0 - 3.0 + k, 1.6, rot=-90.0)
        put("prop", f"prop_foundation_steps_{kind}_a", x0 + 0.6, -16.0 - 3.46, 1.6)
    put("building", "house_terrace_a", 7.5, -16.0, 1.6)
    for k in range(8):
        put("prop", "prop_foundation_brick_a", 7.5 - 3.5 + k, -16.0 - 3.44, 1.6)
    put("prop", "prop_foundation_steps_brick_a", 7.5 - 1.6, -16.0 - 3.44, 1.6)
    put("building", "building_2050_terrace_a", 17.5, -16.0, 1.6) if _find("building_2050_terrace_a") else None
    if _find("building_2050_terrace_a"):
        for k in range(8):
            put("prop", "prop_foundation_concrete_a", 17.5 - 3.5 + k, -16.0 - 3.6, 1.6)
        put("prop", "prop_foundation_steps_concrete_a", 17.5, -16.0 - 3.6, 1.6)

    def ground(X, Y):
        """The building plots stand 1.6 m above the street, held by the foundation walls along y = -19.45; to the west of
        the cottage and behind the plots the ground falls back to the street's level."""
        sm = lambda t: np.clip(t, 0, 1) ** 2 * (3 - 2 * np.clip(t, 0, 1))                                   # noqa: E731
        inx = sm((X + 10.5) / 4.0) * sm((25.5 - X) / 3.0)
        iny = (Y > -19.40) * sm((-7.0 - Y) / 4.0)
        return 1.6 * inx * iny + 0.015 * np.sin(X * 0.7) * np.sin(Y * 0.5)
    gm = F.ground_mat("site_renewal_ground", ("grass_worn", "pasture"),
                      layers=[("cobblestone", ("rect", -22.0, 16.0, -6.5, 1.7, 0.1, 0.1)), ("soil_lane", ("rect", 22.0, 16.0, -6.5, 1.7, 0.1, 0.1)),
                              ("earth_path", ("rect", 0.0, 60.0, 8.0, 10.0, 1.0, 1.5)), ("cobblestone", ("rect", 0.0, 60.0, -24.5, 1.8, 0.1, 0.1))], vary=0.26)
    F._grid("ground", ground, -160, 160, -160, 160, 0.5, gm)
    kw = dict(sun_az=255.0, sun_el=17.0)
    shoot_extra("renewal", [("game", dict(shot=(150.0, 76.0, 2.0, 36.0), az=200.0, target=(-2.0, 2.0, 3.0))),
                            ("1900", dict(shot=(52.0, 50.0, 4.0, 20.0), az=210.0, target=(-18.0, 4.0, 4.0), tilt_shift=False)),
                            ("1960", dict(shot=(58.0, 50.0, 4.0, 26.0), az=95.0, target=(27.0, 8.0, 5.0), tilt_shift=False)),
                            ("foundations", dict(shot=(30.0, 40.0, 4.0, 10.0), az=200.0, target=(4.0, -18.5, 1.5), tilt_shift=False))], **kw)


def shoot_extra(tag, cams, **common):
    """Render scenes made only of EXTRA objects: as built, then with the shared weathering."""
    states = rs.ARGS.get("states", "clean,weathered").split(",")
    samples = int(rs.ARGS.get("samples", 40))
    obs = [d for d, _, _ in EXTRA]
    for state in ("clean", "weathered"):
        if state == "weathered":
            weather_extra()
        if state not in states or "norender" in rs.ARGS:
            continue
        for cname, kw in cams:
            if "cams" in rs.ARGS and cname not in rs.ARGS["cams"].split(","):
                continue
            k = dict(ground=False, figure=False, look=F.LOOK, samples=samples)
            k.update(common)
            k.update(kw)
            wb.gamecam(obs, wb.out(f"site_{tag}_{cname}_{state}.jpg"), **k)


def swift_standins(g, y0, y1, H, n_cars=6):
    """Stand-ins built to the era bible's Swift (7.6) and its guideway, until the railway artist's land: a slender white
    beam 2.8 x 1.8 m with a rounded underside on single tapering oval pylons every 32 m; a low white train with a dark
    glass band and a needle nose."""
    from railstruct import maglev2045 as M
    W = (0.86, 0.85, 0.82)
    n = 24
    for k in range(int((y1 - y0) / 4.0)):
        ya, yb = y0 + 4.0 * k, y0 + 4.0 * (k + 1)
        prof = [(1.4, 0.0), (1.4, -1.2), (1.0, -1.7), (0.5, -1.8), (-0.5, -1.8), (-1.0, -1.7), (-1.4, -1.2), (-1.4, 0.0)]
        g.prism(M.WC, [(x, H + z) for x, z in prof[::-1]], ya, yb, axis="y", tint=W)
    for k in range(int(y0 // 32) + 1, int(y1 // 32) + 1):
        y = 32.0 * k
        M.oval_shaft(g, 0.0, y, 0.0, H - 1.8, 1.0, 0.62, ry_k=0.7)
        for dx in (-1, 1):
            tube(g, M.WC, (0.0, y, H - 2.3), (dx * 1.25, y, H - 1.6), 0.35, W, 10)
    # the train, centred: 2 lead cars of 38 m and middle cars of 26 m, needle noses of 15 m
    L = 2 * 38.0 + (n_cars - 2) * 26.0
    ya, yb = -L / 2, L / 2
    sec = [(1.85, 0.25), (1.85, 2.2), (1.55, 3.3), (0.9, 3.6), (-0.9, 3.6), (-1.55, 3.3), (-1.85, 2.2), (-1.85, 0.25), (-1.45, -0.6), (1.45, -0.6)]
    g.prism("m_paint", [(x, H + z) for x, z in sec[::-1]], ya + 15.0, yb - 15.0, axis="y", tint=(0.88, 0.86, 0.82))
    for sy, ye in ((-1, ya), (1, yb)):
        nn = 12
        for i in range(nn):
            t0, t1 = i / nn, (i + 1) / nn
            s0, s1 = (1 - t0) ** 0.8, (1 - t1) ** 0.8
            y_a, y_b = ye - sy * 15.0 * (1 - t0) + sy * 0.0, ye - sy * 15.0 * (1 - t1)
            y_a, y_b = (ye + sy * (-15.0 + 15.0 * t0), ye + sy * (-15.0 + 15.0 * t1))
            for j in range(len(sec)):
                p, q = sec[j], sec[(j + 1) % len(sec)]
                zc = 1.5
                pa = (p[0] * s0, H + zc + (p[1] - zc) * (0.3 + 0.7 * s0)); qa = (q[0] * s0, H + zc + (q[1] - zc) * (0.3 + 0.7 * s0))
                pb = (p[0] * s1, H + zc + (p[1] - zc) * (0.3 + 0.7 * s1)); qb = (q[0] * s1, H + zc + (q[1] - zc) * (0.3 + 0.7 * s1))
                quad = [(pa[0], y_a, pa[1]), (qa[0], y_a, qa[1]), (qb[0], y_b, qb[1]), (pb[0], y_b, pb[1])]
                g.add("m_paint", quad, [(0, 1, 2, 3) if sy > 0 else (3, 2, 1, 0)], (0.88, 0.86, 0.82))
    for sx in (-1, 1):
        g.box(GLC_, (sx * 1.851 - 0.002, ya + 14.0, H + 2.2), (sx * 1.851 + 0.002, yb - 14.0, H + 2.85), tint=(0.02, 0.025, 0.03))
        g.box("emit_led", (sx * 1.853 - 0.002, ya + 14.0, H + 2.15), (sx * 1.853 + 0.002, yb - 14.0, H + 2.17), tint=(0.8, 0.9, 1.0))


GLC_ = "glass_window"


def maglev2045_scene():
    """station_2045_maglev_a in its site: end, two bays, the entry module, two bays, end (112 m) on a plaza at ground,
    the running surface 9 m up, a six-car Swift stand-in at the platforms, the slender guideway running on."""
    reset()
    H = 9.0
    for aid in ("station_2045_maglev_a", "station_2045_maglev_entry_a", "station_2045_maglev_end_a"):
        F.source(aid, ground=-H)
    layout = [("station_2045_maglev_end_a", -48.0, 180.0), ("station_2045_maglev_a", -40.0, 0.0), ("station_2045_maglev_a", -24.0, 0.0),
              ("station_2045_maglev_entry_a", 0.0, 0.0), ("station_2045_maglev_a", 24.0, 0.0), ("station_2045_maglev_a", 40.0, 0.0),
              ("station_2045_maglev_end_a", 48.0, 0.0)]
    for aid, y, rot in layout:
        F.place(aid, y=y, z=H, rot=rot)
    g = rs.Geo(7)
    swift_standins(g, -200.0, 200.0, H, n_cars=4)
    so = g.to_object("standins")
    so.data.color_attributes[0].name = F.SRC["station_2045_maglev_a"]["ob"].data.color_attributes[0].name
    F.ensure_tint(so)
    gm = F.ground_mat("site_maglev45_ground", ("grass_rough", "meadow_flowers"),
                      layers=[("paving_flagstone", ("rect", 0.0, 22.0, 0.0, 70.0, 0.4, 0.3)), ("earth_path", ("rect", -30.0, 2.0, -10.0, 60.0, 0.6, 0.8))], vary=0.24)
    F._grid("ground", lambda X, Y: 0.015 * np.sin(X * 0.4) * np.sin(Y * 0.33), -420, 420, -420, 420, 6.0, gm)
    kw = dict(sun_az=250.0, sun_el=20.0, ground_z=-H)
    shoot("maglev45", [("game", dict(shot=(230.0, 76.0, 2.0, 36.0), az=225.0, target=(0.0, 0.0, 6.0))),
                       ("side", dict(shot=(150.0, 60.0, 4.0, 6.0), az=270.0, target=(0.0, 0.0, 9.0), tilt_shift=False)),
                       ("plaza", dict(shot=(40.0, 28.0, 4.0, 3.0), az=235.0, target=(10.0, -6.0, 6.0), tilt_shift=False)),
                       ("platform", dict(shot=(30.0, 26.0, 4.0, 1.0), az=180.0, target=(-5.0, 10.0, 11.4), tilt_shift=False))], **kw)


def era_station_scene(era):
    """An era's station in its setting, laid as the engine lays a station: the building on its two tiles behind platform
    1 (track 1 at y = -12), an island between tracks 2 and 3 (y = -20, -28) under the era's canopy; for 1995 and 1890
    the roof bays over all three tracks and the 1905 building. Tracks are the track kit's panels; no train."""
    reset()
    _srcs.clear()
    T1, T2, T3 = -12.0, -20.0, -28.0
    xs = [-36.0 + 8.0 * k for k in range(10)]
    bld = {"1935": ("station_1935_deco_a", 0.0), "1965": ("station_1965_a", 0.0), "1995": ("station_building_a", 4.0), "1890": ("station_building_a", 4.0)}[era]
    put("building", bld[0], 0.0, bld[1] if era in ("1995", "1890") else 0.0)
    for i, x in enumerate(xs):
        last = i in (0, len(xs) - 1)
        rot1 = 90.0
        put("building", ("platform_ramp_plain_8m" + ("_m" if i == 0 else "")) if last else "platform_side_plain_8m", x, T1, rot=rot1)
        put("building", ("platform_ramp_plain_8m" + ("" if i == 0 else "_m")) if last else "platform_side_plain_8m", x, T2, rot=-90.0)
        put("building", ("platform_ramp_plain_8m" + ("_m" if i == 0 else "")) if last else "platform_side_plain_8m", x, T3, rot=90.0)
    if era in ("1935", "1965"):
        for x in xs[2:-2]:
            put("building", f"platform_canopy_{era}_8m", x, (T2 + T3) / 2, rot=90.0)
    else:
        aid = "station_1995_roof_a" if era == "1995" else "station_1890_shed_a"
        cy = -14.0 if era == "1995" else -20.0
        for x in xs[1:-1]:
            put("building", aid, x, cy, rot=90.0)
    src, side = load("track", "track_panel_8m", "_src_era_track")
    src.hide_render = True
    for ty in (T1, T2, T3):                                        # the tracks run along X here
        for k in range(30):
            d = shapes.duplicate(src, f"era_track_{len(EXTRA)}")
            d.matrix_world = Matrix.Translation((-120.0 + 8.0 * k, ty, 0.0)) @ Matrix.Rotation(math.radians(-90.0), 4, "Z")
            EXTRA.append((d, side, "track"))
    gm = F.ground_mat(f"site_era{era}_ground", ("grass_worn", "pasture"),
                      layers=[("ballast_weedy", ("rect", 0.0, 200.0, -20.0, 11.0, 1.0, 1.0)), ("paving_flagstone" if era in ("1890", "1935") else "soil_lane", ("rect", 0.0, 60.0, 12.0, 4.0, 0.3, 0.3))],
                      vary=0.26)
    F._grid("ground", lambda X_, Y_: 0.015 * np.sin(X_ * 0.4) * np.sin(Y_ * 0.33), -300, 300, -300, 300, 6.0, gm)
    kw = dict(sun_az=250.0, sun_el=22.0)
    shoot_extra(f"era{era}", [("game", dict(shot=(150.0, 76.0, 2.0, 36.0), az=200.0, target=(0.0, -12.0, 3.0))),
                              ("near", dict(shot=(52.0, 45.0, 4.0, 16.0), az=205.0, target=(0.0, -6.0, 4.0), tilt_shift=False)),
                              ("platform", dict(shot=(26.0, 30.0, 4.0, 2.0), az=245.0, target=(4.0, -24.0, 3.0), tilt_shift=False))], **kw)


SCENES = {"era1935": lambda: era_station_scene("1935"), "era1965": lambda: era_station_scene("1965"), "era1995": lambda: era_station_scene("1995"),
          "era1890": lambda: era_station_scene("1890"), "maglev45": maglev2045_scene, "renewal": renewal_scene, "pond": pond_scene, "river": river_scene, "valley": valley_scene, "road": road_scene, "weir": weir_scene, "station": station_scene, "maglev": maglev_scene}


def main():
    for name in rs.ARGS.get("only", "pond").split(","):
        if name in SCENES:
            SCENES[name]()
        else:
            print("sites: no scene", name)


if __name__ == "__main__":
    main()
