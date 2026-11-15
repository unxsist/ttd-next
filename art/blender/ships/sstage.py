"""The ships' review stage: vessels and waterway pieces from their EXPORTED files (.glb, sidecar, weathering mask), tinted
and weathered as the engine will, on a water plane at z = 0 between photographed banks, from the game camera.

    tools/buildpc/bl.sh ships art/blender/ships/sstage.py -- --only=ship_narrowboat_1850_a [--cams=far,near,close] [--samples=40]

Water and terrain are review props (the engine owns both). Nothing is exported from here.
"""
import json
import math
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.append(HERE)
import sk  # noqa: E402
import bpy  # noqa: E402
import numpy as np  # noqa: E402
from mathutils import Matrix  # noqa: E402

from lib import shapes  # noqa: E402
from ttd import wb  # noqa: E402
import rs  # noqa: E402
import standards as S  # noqa: E402

LOOK = "AgX - Base Contrast"
_cache = {}
PLACED = []


def _lin(h):
    h = h.lstrip("#")
    c = [int(h[i:i + 2], 16) / 255.0 for i in (0, 2, 4)]
    return tuple(x / 12.92 if x <= 0.04045 else ((x + 0.055) / 1.055) ** 2.4 for x in c)


def sidecar(cat, mid):
    with open(os.path.join(wb.export_dir(), cat, mid + ".json"), encoding="utf-8") as f:
        return json.load(f)


def load(cat, mid):
    if (cat, mid) in _cache:
        return _cache[(cat, mid)]
    path = os.path.join(wb.export_dir(), cat, mid + ".glb")
    before = set(bpy.data.objects)
    bpy.ops.import_scene.gltf(filepath=path, merge_vertices=False)
    new = [o for o in bpy.data.objects if o not in before]
    ob = next(o for o in new if o.type == "MESH")
    shapes.apply_transform(ob)
    for o in new:
        if o is not ob:
            bpy.data.objects.remove(o, do_unlink=True)
    for i, m in enumerate(ob.data.materials):
        base = m.name.split(".")[0]
        if base in S.MATERIALS:
            ob.data.materials[i] = rs.material(base)
    me = ob.data
    if len(me.color_attributes) and "Color" not in me.color_attributes:
        me.color_attributes[0].name = "Color"
    rs.white_vertex_colour(ob)
    side = sidecar(cat, mid)
    wm = side.get("wmask")
    if wm and len(me.uv_layers) > 1:
        me.uv_layers[min(wm.get("texcoord", len(me.uv_layers) - 1), len(me.uv_layers) - 1)].name = "wmask"
        me.uv_layers[0].active_render = True
        me.uv_layers.active_index = 0
    ob.hide_render = True
    ob.location = (0, 0, -500)
    _cache[(cat, mid)] = (ob, side)
    return _cache[(cat, mid)]


def tint_paint(slots=("m_hull_paint", "m_paint_boat_livery", "m_car_paint")):
    """The livery slots take the object's colour (ob.color), as the engine's per-instance tint does."""
    from weather.nodes import B
    for slot in slots:
        m = bpy.data.materials.get(slot)
        if m is None or m.get("tinted"):
            continue
        m["tinted"] = 1
        nt = m.node_tree
        bsdf = nt.nodes.get("Principled BSDF")
        s = bsdf.inputs["Base Color"]
        src = s.links[0].from_socket if s.is_linked else None
        b = B(nt)
        oi = b.node("ShaderNodeObjectInfo")
        out = b.mixc(src if src is not None else tuple(s.default_value), oi.outputs["Color"], 1.0, "MULTIPLY")
        for ln in list(s.links):
            nt.links.remove(ln)
        nt.links.new(out, s)


def secondary(hexcol="#e6dcc4"):
    """The company's secondary colour on the paint_slot2 slots (review: company pair 1's cream unless told)."""
    for slot in ("m_hull_paint2", "m_paint_boat_livery2"):
        m = bpy.data.materials.get(slot)
        if m is None:
            continue
        b = m.node_tree.nodes.get("Principled BSDF")
        s_ = b.inputs["Base Color"]
        if not s_.is_linked:
            s_.default_value = (*_lin(hexcol), 1.0)


def daylight():
    for slot in [k for k in sk.MATS if k.startswith("emit_")]:
        m = bpy.data.materials.get(slot)
        if m:
            m.node_tree.nodes.get("Principled BSDF").inputs["Emission Strength"].default_value = 0.0
    m = bpy.data.materials.get("glass_ship")
    if m:
        b = m.node_tree.nodes.get("Principled BSDF")
        b.inputs["Alpha"].default_value = 1.0
        b.inputs["Roughness"].default_value = 0.03


def place(cat, vid, x=0.0, y=0.0, z=0.0, yaw=0.0, tint=None, seed=1, age=None, loaded=True, damp=0.35, soot=0.4, weathered=True, spin=0.0, gate_deg=None, cargo=None, moving=None):
    """One exported asset with its parts at (x, y, z), heading yaw degrees (0 = nose to -Y). Returns its objects."""
    from weather import preview
    import time as _t
    _t0 = _t.time()
    src, side = load(cat, vid)
    M = Matrix.Translation((x, y, z)) @ Matrix.Rotation(math.radians(yaw), 4, "Z")
    objs = []
    body = shapes.duplicate(src, f"{vid}_{len(PLACED)}")
    body.hide_render = False
    body.matrix_world = M
    objs.append((body, side))
    for e in side.get("parts") or []:
        if e["kind"] == "cargo" and not loaded:
            continue
        if e["kind"] == "sail":      # set under way, furled at rest (review: the loaded one sails, the empty one lies still)
            mv = loaded if moving is None else moving
            if (e.get("show") == "moving") != bool(mv):
                continue
        if e["kind"] == "cargo":     # the engine's rule: the part for this cargo, else the "*" parts (a part without a list is "*")
            want = cargo or str(sk.ARGS.get("cargo", "")) or None
            ids = e.get("cargo") or ["*"]
            match = [p for p in side.get("parts") or [] if p["kind"] == "cargo" and want in (p.get("cargo") or [])]
            if want and (want not in ids if match else "*" not in ids):
                continue
        psrc, pside = load(cat, e["mesh"])
        d = shapes.duplicate(psrc, f"{e['mesh']}_{len(PLACED)}")
        d.hide_render = False
        R = Matrix.Identity(4)
        if e["kind"] == "rotor":
            ax = e.get("axis", [0, 0, 1])
            R = Matrix.Rotation(math.radians(spin), 4, "X" if ax[0] else ("Y" if ax[1] else "Z"))
        if e["kind"] == "gate":
            c_, o_ = e.get("closed_deg", 0.0), e.get("open_deg", 0.0)
            f_ = 1.0 if gate_deg == "open" else 0.0 if gate_deg in (None, "closed") else float(gate_deg)
            R = Matrix.Rotation(math.radians(c_ + (o_ - c_) * f_), 4, "Z")
        if e.get("mirror"):
            R = R @ Matrix.Scale(-1, 4, (1, 0, 0))
        if e["kind"] == "wheel" and e.get("side") == "left":
            R = R @ Matrix.Rotation(math.pi, 4, "Z")
        d.matrix_world = M @ Matrix.Translation(e["at"]) @ R
        objs.append((d, pside))
    if not loaded and side.get("draught_empty") is not None:
        lift = float(side.get("draught", 0)) - float(side["draught_empty"])
        for o, _ in objs:
            o.matrix_world = Matrix.Translation((0, 0, lift)) @ o.matrix_world
    col = (*_lin(tint or side.get("paint_default") or "#d0d0d0"), 1.0)
    a = age if age is not None else side.get("age", 0.55)
    for k, (o, sd) in enumerate(objs):
        o.color = col
        for sl in o.material_slots:
            m = sl.material
            sl.link = "OBJECT"
            sl.material = m
        if weathered:
            wm = sd.get("wmask")
            mp = os.path.join(wb.export_dir(), cat, wm["file"]) if wm else None
            if mp and (not os.path.exists(mp) or "wmask" not in o.data.uv_layers):
                mp = None
            preview.apply(o, age=a, damp=damp, soot=soot, seed=seed * 7 + k, category=cat, mask=mp, anchors=sd.get("anchors"),
                          ground=0.0 if cat == "ship" else sd.get("ground_z", 0.0))
    PLACED.extend(o for o, _ in objs)
    print(f"PLACE {vid} {_t.time() - _t0:.1f}s", flush=True)
    return [o for o, _ in objs]


# ------------------------------------------------------------------ the water and its banks (review props)

def water(x0=-600, x1=600, y0=-600, y1=600, z=0.0, colour=(0.016, 0.026, 0.020), name="water"):
    from railstruct import family as F
    m = F.water_mat()
    b = m.node_tree.nodes["Principled BSDF"]
    b.inputs["Base Color"].default_value = (*colour, 1.0)
    return F._grid(name, lambda X, Y: np.full_like(X, z), x0, x1, y0, y1, 10.0, m)


def river_banks(half_w=22.0, bank_h=1.4, length=600.0, z_water=0.0, seed=3, sea=False):
    """Terrain with a river along Y between banks at x = +-half_w, rising to bank_h above the water; reeds-free review ground."""
    from railstruct import family as F

    def terrain(X, Y):
        t = np.abs(X) - half_w
        lumps = 0.12 * np.sin(X * 0.21 + Y * 0.13) + 0.08 * np.sin(X * 0.53 - Y * 0.37) + 0.04 * np.sin(X * 1.3 + Y * 0.9)
        bank = np.clip(t / 3.0, -1.0, 1.0)
        z = np.where(t < 0, z_water - 1.5 - 0.6 * np.clip(-t / 6.0, 0, 1), z_water - 0.4 + (bank_h + 0.4) * np.clip(t / 3.5, 0, 1) ** 0.8)
        return z + lumps * np.clip((t + 2.0) / 6.0, 0, 1)
    gm = F.ground_mat("review_banks", ("grass_rough", "pasture"), layers=[("river_bank", ("below", z_water + 0.55, 0.4, 0.5)), ("meadow_flowers", ("noise", 0.03, 0.55, 0.7))],
                      vary=0.28)
    return F._grid("banks", terrain, -260, 260, -length / 2, length / 2, 0.7, gm)


def shoot(tag, objs, cams, **common):
    samples = int(sk.ARGS.get("samples", 40))
    want = sk.ARGS.get("cams")
    out = []
    for cname, kw in cams:
        if want and cname not in str(want).split(","):
            continue
        k = dict(ground=False, figure=False, look=LOOK, samples=samples, sun_az=292.0, sun_el=35.0)
        k.update(common)
        k.update(kw)
        p = wb.gamecam(objs, wb.out(f"{tag}_{cname}.jpg"), **k)
        print("SHOT", p)
        out.append(p)
    return out


def init():
    import ww
    ww.init()
    import surf
    surf.dress(True, True)
    tint_paint()
    secondary(str(sk.ARGS.get("secondary", "#e6dcc4")))
    daylight()


# ------------------------------------------------------------------ the scenes

CAMS_SHIP = lambda L: [  # noqa: E731
    ("wide", dict(shot=(320.0, 70.0, 2.0, 40.0), az=225.0)),
    ("far", dict(shot=(150.0, 100.0, 2.2, 40.0), az=225.0)),
    ("mid", dict(shot=(max(60.0, L * 2.2), 85.0, 2.6, 35.0), az=232.0)),
    ("near", dict(shot=(max(28.0, L * 1.1), 70.0, 2.8, 26.0), az=238.0)),
    ("aft", dict(shot=(max(34.0, L * 1.1), 65.0, 2.8, 28.0), az=232.0, target=(-0.05 * L - 3.0, L * 0.33, 2.5))),     # the stern: wheelhouse, funnel, cabin
]


def ship_scene(vid, loaded=True, empty_too=True, river=True):
    lib_reset()
    init()
    src, side = load("ship", vid)
    L = float(side.get("length", 20.0))
    half = max(14.0, float(side.get("beam", 3.0)) * 4.0)
    if river:
        river_banks(half_w=half, length=max(600.0, L * 6))
    water()
    wx = "noweather" not in sk.ARGS
    objs = place("ship", vid, x=-half * 0.25, y=0.0, yaw=8.0, loaded=loaded, seed=3, weathered=wx)
    if empty_too and any(e["kind"] == "cargo" for e in side.get("parts") or []):
        objs += place("ship", vid, x=half * 0.45, y=-L * 0.35, yaw=180.0 - 4.0, loaded=False, seed=11, age=min(0.9, side.get("age", 0.55) + 0.15), weathered=wx)
    car = side.get("anchors", {}).get("car")
    if car:
        try:
            yaw0 = 8.0
            M_ = Matrix.Translation((-half * 0.25, 0.0, 0.0)) @ Matrix.Rotation(math.radians(yaw0), 4, "Z")
            p_ = M_ @ __import__("mathutils").Vector(car)
            objs += place("roadveh", "car_1965_a", x=p_.x, y=p_.y, z=p_.z, yaw=yaw0 + 90.0, tint="#9a2b2b", seed=5)
        except Exception as e:  # noqa: BLE001
            print("ship_scene: no car", e)
    tgt = (0.0, -L * 0.1, 0.6)
    shoot(vid + str(sk.ARGS.get("tag", "")), objs, CAMS_SHIP(L), target=tgt)


def lock_scene(rise=2):
    """A three-tile lock of the given rise between two canal pounds: the lower gates shut, the chamber full, the upper gates
    open, a narrowboat leaving it for the upper pound and the motor barge waiting below."""
    from railstruct import family as F
    lib_reset()
    init()
    tint_paint(("m_hull_paint", "m_paint_boat_livery"))
    objs = []
    objs += place("building", f"lock_head_lower_a_r{rise}", y=-8.0, gate_deg="closed", seed=5, weathered=True)
    objs += place("building", f"lock_chamber_a_r{rise}", y=0.0, seed=6)
    objs += place("building", f"lock_head_upper_a_r{rise}", y=8.0, yaw=180.0, gate_deg="open", seed=7)
    for k, y in enumerate((-16.0, -24.0, -32.0, -40.0)):
        objs += place("building", "canal_straight_a", y=y, seed=10 + k)
    for k, y in enumerate((16.0, 24.0, 32.0, 40.0)):
        objs += place("building", "canal_straight_a", y=y, z=float(rise), seed=20 + k)

    def terrain(X, Y):
        g = 0.97 + rise * np.clip((Y + 12.2) / 4.0, 0.0, 1.0) * np.clip((np.abs(X) - 3.5) / 1.5, 0.0, 1.0) + rise * (Y > -12.2) * (np.abs(X) < 5.0) * 0.0
        g = np.where((Y > -12.2) & (np.abs(X) < 5.0), np.maximum(g, rise + 0.97), g)
        lumps = 0.08 * np.sin(X * 0.4 + Y * 0.23) + 0.05 * np.sin(X * 1.1 - Y * 0.7)
        far = np.clip((np.abs(X) - 6.5) / 30.0, 0.0, 1.0)
        z = g + lumps * far + 0.6 * far * np.sin(Y * 0.05)
        return np.where(np.abs(X) < 3.1, -2.6, z)
    gm = F.ground_mat("review_lockside", ("grass_rough", "pasture"), layers=[("meadow_flowers", ("noise", 0.03, 0.55, 0.7))], vary=0.28)
    F._grid("terrain", terrain, -90, 90, -90, 90, 0.5, gm)
    wm = F.water_mat()
    wm.node_tree.nodes["Principled BSDF"].inputs["Base Color"].default_value = (0.02, 0.028, 0.02, 1.0)
    F._grid("water_low", lambda X, Y: np.zeros_like(X), -3.0, 3.0, -90.0, -11.0, 1.0, wm)
    F._grid("water_chamber", lambda X, Y: np.full_like(X, float(rise)), -3.0, 3.0, -11.0, 11.0, 1.0, wm)
    F._grid("water_high", lambda X, Y: np.full_like(X, float(rise)), -3.0, 3.0, 11.0, 90.0, 1.0, wm)
    try:
        objs += place("ship", "ship_narrowboat_1850_a", x=-0.4, y=1.0, z=float(rise), loaded=True, seed=31)
    except Exception as e:  # noqa: BLE001
        print("lock_scene: no narrowboat", e)
    try:
        objs += place("ship", "ship_motorbarge_1905_a", x=0.0, y=-34.0, loaded=False, seed=33)
    except Exception as e:  # noqa: BLE001
        print("lock_scene: no motor barge", e)
    tgt = (0.0, -4.0, rise * 0.6)
    shoot(f"lock_r{rise}", objs, [("wide", dict(shot=(320.0, 70.0, 2.0, 40.0), az=225.0)), ("far", dict(shot=(150.0, 100.0, 2.2, 40.0), az=225.0)), ("mid", dict(shot=(70.0, 85.0, 2.6, 36.0), az=232.0)),
                                 ("near", dict(shot=(30.0, 70.0, 2.8, 30.0), az=240.0, target=(0.0, -9.5, rise * 0.7)))], target=tgt)


def canal_scene():
    """The five canal pieces laid out as a short network: a straight run, a bend, a tee with its branch, a cross and an end."""
    from railstruct import family as F
    lib_reset()
    init()
    objs = []
    lay = [("canal_straight_a", 0, -16, 0), ("canal_straight_a", 0, -8, 0), ("canal_tee_a", 0, 0, 0), ("canal_straight_a", 8, 0, 90), ("canal_end_a", 16, 0, -90),
           ("canal_straight_a", 0, 8, 0), ("canal_corner_a", 0, 16, -90), ("canal_straight_a", -8, 16, 90), ("canal_cross_a", -16, 16, 0)]
    for k, (aid, x, y, rot) in enumerate(lay):
        objs += place("building", aid, x=float(x), y=float(y), yaw=float(rot), seed=40 + k)

    def seg_d(X, Y, x0, y0, x1, y1):
        dx, dy = x1 - x0, y1 - y0
        t = np.clip(((X - x0) * dx + (Y - y0) * dy) / (dx * dx + dy * dy), 0.0, 1.0)
        return np.hypot(X - (x0 + t * dx), Y - (y0 + t * dy))

    def terrain(X, Y):
        d = np.minimum.reduce([seg_d(X, Y, 0, -20, 0, 12), seg_d(X, Y, 0, 0, 19, 0), seg_d(X, Y, -20, 16, -4, 16), seg_d(X, Y, -16, 12, -16, 20),
                               np.where((X <= -4) & (Y >= 12), np.abs(np.hypot(X + 4, Y - 12) - 4.0), 99.0)])
        return np.where(d < 3.05, -2.6, 0.97 + 0.05 * np.sin(X * 0.4 + Y * 0.23))
    gm = F.ground_mat("review_canalside", ("grass_rough", "pasture"), vary=0.28)
    t = F._grid("terrain", terrain, -80, 80, -80, 80, 0.25, gm)
    t.location.z = -0.0
    wm = F.water_mat()
    F._grid("water", lambda X, Y: np.zeros_like(X), -40.0, 40.0, -40.0, 40.0, 1.0, wm)
    shoot("canal_pieces", objs, [("far", dict(shot=(150.0, 100.0, 2.2, 40.0), az=225.0)), ("mid", dict(shot=(70.0, 85.0, 2.6, 36.0), az=232.0))], target=(0.0, 4.0, 0.5))


def harbour_ground(water_z, x0=-60.0, x1=60.0, y_edge=-3.92, land_z=0.0, hole=None):
    """Land behind the quay line at land_z, a sea-bed in front falling away, the water at water_z."""
    from railstruct import family as F

    def terrain(X, Y):
        land = land_z - 0.02 + 0.04 * np.sin(X * 0.3 + Y * 0.2) * np.clip((Y - 6.0) / 10.0, 0, 1)
        z = np.where(Y > y_edge + 0.05, land, water_z - 4.0)
        if hole is not None:
            hx0, hx1, hy0, hy1 = hole
            z = np.where((X > hx0) & (X < hx1) & (Y > hy0) & (Y < hy1), water_z - 4.0, z)
        return z
    gm = F.ground_mat("review_harbour", ("grass_rough", "pasture"), layers=[("meadow_flowers", ("noise", 0.03, 0.55, 0.7))], vary=0.28)
    F._grid("terrain", terrain, -320.0, 320.0, -60.0, 260.0, 1.0, gm)
    wm = F.water_mat()
    F._grid("water", lambda X, Y: np.full_like(X, water_z), -400.0, 400.0, -400.0, y_edge + 0.3, 5.0, wm)


def quay_scene(era=1850):
    lib_reset()
    init()
    objs = []
    wz = -2.0
    if era == 1850:
        for k, x in enumerate(np.arange(-36.0, 37.0, 8.0)):
            objs += place("building", "quay_stone_1850_a", x=float(x), seed=50 + k)
        objs += place("building", "crane_dock_1880_a", x=-6.0, y=-1.4, seed=55, spin=-20.0)
        ships = [("ship_packet_1850_a", 0.0, -3.92 - 11.6 / 2 - 0.3, True), ("ship_barge_1850_a", -44.0, -3.92 - 2.3 - 0.3, True)]
        rng = np.random.default_rng(7)
        for k in range(9):
            pid = "prop_quay_barrels_a" if k % 2 else "prop_quay_crates_a"
            try:
                objs += place("prop", pid, x=float(rng.uniform(-34, 34)), y=float(rng.uniform(0.5, 3.2)), yaw=float(rng.uniform(0, 360)), seed=90 + k)
            except Exception as e:  # noqa: BLE001
                print("quay_scene: no", pid, e)
    else:
        wz = -2.5
        rng = np.random.default_rng(1975)
        xs = np.arange(-40.0, 57.0, 8.0)
        for k, x in enumerate(xs):
            objs += place("building", "quay_container_1975_a", x=float(x), seed=60 + k)
            objs += place("building", "container_apron_1975_a", x=float(x), y=8.0, seed=80 + k, weathered=False)
            for j, y in enumerate((16.0, 24.0)):
                objs += place("building", "container_stack_1975_a" if rng.random() < 0.5 else "container_stack_1975_b", x=float(x), y=y, yaw=float(rng.choice([0.0, 180.0])),
                              seed=100 + 3 * k + j, weathered=False)
            objs += place("prop", "prop_fence_palisade_a", x=float(x), y=30.6, seed=200 + k, weathered=False)
        for x in (-36.0, 4.0, 36.0):
            objs += place("building", "prop_light_mast_1975_a", x=x, y=12.3, seed=300 + int(x), weathered=False)
        for (x, y, yaw) in ((-30.0, 6.0, 90.0), (44.0, 9.3, -90.0)):
            objs += place("building", "prop_straddle_carrier_1975_a", x=x, y=y, yaw=yaw, seed=310 + int(x), weathered=False)
        objs += place("building", "crane_container_1975_a", x=-12.0, seed=66)
        objs += place("building", "crane_container_1975_a", x=20.0, seed=67)
        ships = [("ship_container_1975_a", 4.0, -3.92 - 10.0 - 0.3, True)]
    harbour_ground(wz, x0=-90.0, x1=90.0, land_z=-0.03)
    for (vid, x, y, loaded) in ships:
        try:
            objs += place("ship", vid, x=x, y=y, z=wz, yaw=90.0, loaded=loaded, seed=70)
        except Exception as e:  # noqa: BLE001
            print("quay_scene:", vid, e)
    tgt = (0.0, -6.0, 0.0)
    shoot(f"quay_{era}", objs, [("wide", dict(shot=(320.0, 70.0, 2.0, 40.0), az=225.0)), ("far", dict(shot=(150.0, 100.0, 2.2, 40.0), az=225.0)), ("mid", dict(shot=(75.0, 85.0, 2.6, 36.0), az=215.0)),
                               ("near", dict(shot=(32.0, 70.0, 2.8, 30.0), az=210.0, target=(-6.0, -3.0, 0.5) if era == 1850 else (-19.0, 9.0, 4.0)))], target=tgt)


# the company pairs of docs/art/colour.md section 5 (primaries), for review scenes with several owners
COMPANY = ["#9E2A2B", "#1F2F55", "#2E5A3F", "#1F6E72", "#2A4FA0", "#D2662A", "#6B1F28", "#6F9FC7", "#C99A2E", "#4E8A3A", "#5C2D7E", "#E8E6E0"]


def harbour_scene():
    """A working stone quay of about 1930 with several owners' vessels: berthed, rafted outside, and under way."""
    lib_reset()
    init()
    objs = []
    wz = -2.0
    for k, x in enumerate(np.arange(-52.0, 53.0, 8.0)):
        objs += place("building", "quay_stone_1850_a", x=float(x), seed=50 + k)
    objs += place("building", "crane_dock_1880_a", x=-28.0, y=-1.4, seed=55, spin=-30.0)
    rng = np.random.default_rng(11)
    for k in range(14):
        pid = "prop_quay_barrels_a" if k % 2 else "prop_quay_crates_a"
        try:
            objs += place("prop", pid, x=float(rng.uniform(-50, 50)), y=float(rng.uniform(0.5, 3.2)), yaw=float(rng.uniform(0, 360)), seed=90 + k)
        except Exception as e:  # noqa: BLE001
            print("harbour: no", pid, e)
    harbour_ground(wz, x0=-110.0, x1=110.0, land_z=-0.03)
    e = -3.92
    fleet = [  # (id, x, y, yaw, loaded, cargo, company)
        ("ship_coaster_1935_a", -20.0, e - 4.75 - 0.3, 90.0, True, "planks", 0),
        ("ship_collier_1860_a", -22.0, e - 9.5 - 0.6 - 3.6, 90.0, False, None, 2),
        ("ship_motorbarge_1905_a", 30.0, e - 2.53 - 0.3, 270.0, True, "coal", 4),
        ("ship_motorbarge_1965_tank_a", 30.0, e - 5.05 - 0.5 - 2.53, 270.0, True, None, 1),
        ("ship_steamer_1895_a", 10.0, -40.0, 96.0, True, None, 3),
        ("ship_narrowboat_1850_a", -55.0, -27.0, 268.0, True, None, 5),
        ("ship_coaster_1935_tank_a", 70.0, -48.0, 80.0, True, None, 6),
    ]
    for (vid, x, y, yaw, loaded, cargo, co) in fleet:
        try:
            objs += place("ship", vid, x=x, y=y, z=wz, yaw=yaw, loaded=loaded, seed=70 + co, tint=COMPANY[co], cargo=cargo)
        except Exception as ex:  # noqa: BLE001
            print("harbour:", vid, ex)
    shoot("harbour_1930" + str(sk.ARGS.get("tag", "")), objs, [("wide", dict(shot=(320.0, 70.0, 2.0, 40.0), az=225.0)), ("far", dict(shot=(170.0, 100.0, 2.2, 40.0), az=225.0)),
                                                             ("mid", dict(shot=(85.0, 85.0, 2.6, 36.0), az=215.0))], target=(0.0, -14.0, 0.0))


def boatyard_scene(aid="boatyard_a"):
    lib_reset()
    init()
    objs = []
    objs += place("building", aid, seed=80)
    q = "quay_concrete_1950_a" if "1960" in aid else "quay_stone_1850_a"
    for k, x in enumerate((-8.0, 8.0)):
        objs += place("building", q, x=x, seed=81 + k)
    harbour_ground(-1.5, x0=-60.0, x1=60.0, y_edge=-4.0, hole=(-4.0, 0.2, -4.5, 2.6))
    try:
        objs += place("ship", "ship_motorbarge_1905_a" if "1960" in aid else "ship_narrowboat_1850_a", x=10.0 if "1960" in aid else 4.0, y=-4.0 - 2.6 - 0.3 if "1960" in aid else -7.5,
                      z=-1.5, yaw=90.0, loaded=False, seed=84)
    except Exception as e:  # noqa: BLE001
        print("boatyard_scene:", e)
    shoot(aid, objs, [("far", dict(shot=(150.0, 100.0, 2.2, 40.0), az=225.0)), ("near", dict(shot=(26.0, 65.0, 2.8, 32.0), az=215.0, target=(-1.0, -0.5, 0.6)))],
          target=(0.0, -1.0, 0.0))


def fleet_scene():
    """The whole fleet on one broad river, oldest at the left, moored in two lines: the family shot."""
    lib_reset()
    init()
    river_banks(half_w=70.0, length=900.0)
    water()
    objs = []
    lay = [("ship_narrowboat_1850_a", -46.0, -150.0), ("ship_barge_1850_a", -46.0, -115.0), ("ship_packet_1850_a", -44.0, -60.0), ("ship_motorbarge_1905_a", -46.0, 5.0),
           ("ship_coaster_1935_a", 2.0, -125.0), ("ship_ferry_1965_a", 6.0, -35.0), ("ship_container_1975_a", 30.0, 85.0), ("ship_cargo_2040_a", -18.0, 95.0)]
    for k, (vid, x, y) in enumerate(lay):
        objs += place("ship", vid, x=x, y=y, yaw=0.0, loaded=True, seed=100 + k)
    shoot("fleet", objs, [("wide", dict(shot=(470.0, 60.0, 2.0, 40.0), az=225.0, target=(-14.0, -62.0, 2.0))), ("far", dict(shot=(230.0, 80.0, 2.2, 38.0), az=225.0, target=(-20.0, -90.0, 2.0))),
                          ("modern", dict(shot=(230.0, 80.0, 2.2, 38.0), az=225.0, target=(10.0, 40.0, 4.0)))], target=(-10.0, -20.0, 2.0))


def motion_scene():
    """Moving parts at several poses, side by side: lower and upper lock heads with their leaves shut, half open and open;
    the packet with its wheels turned 0 and 18 degrees (a float's spacing is 36)."""
    from railstruct import family as F
    lib_reset()
    init()
    objs = []
    for k, f in enumerate((0.0, 0.5, 1.0)):
        objs += place("building", "lock_head_lower_a_r2", x=-16.0 + 16.0 * k, y=0.0, gate_deg=f, seed=200 + k, weathered=False)
        objs += place("building", "lock_head_upper_a_r2", x=-16.0 + 16.0 * k, y=-14.0, yaw=180.0, gate_deg=f, seed=210 + k, weathered=False)
    wm = F.water_mat()
    F._grid("water_low", lambda X, Y: np.zeros_like(X), -60.0, 60.0, -2.0, 30.0, 2.0, wm)
    F._grid("water_high", lambda X, Y: np.full_like(X, 2.0), -60.0, 60.0, -40.0, -9.0, 2.0, wm)
    shoot("motion_gates", objs, [("top", dict(shot=(70.0, 60.0, 4.0, 62.0), az=200.0))], target=(0.0, -7.0, 1.0))
    lib_reset()
    init()
    water()
    objs = place("ship", "ship_packet_1850_a", x=0.0, y=0.0, spin=0.0, seed=220, weathered=False)
    objs += place("ship", "ship_packet_1850_a", x=30.0, y=0.0, spin=18.0, seed=221, weathered=False)
    shoot("motion_paddles", objs, [("side", dict(shot=(26.0, 60.0, 4.0, 8.0), az=95.0, target=(4.6, -1.5, 1.6))),
                                    ("side2", dict(shot=(26.0, 60.0, 4.0, 8.0), az=95.0, target=(34.6, -1.5, 1.6)))], target=(4.6, -1.5, 1.6))


def lib_reset():
    import lib
    lib.reset()
    _cache.clear()
    PLACED.clear()
    for m in list(bpy.data.materials):
        if m.get("tinted"):
            m["tinted"] = 0


def main():
    only = str(sk.ARGS.get("only", "")).split(",")
    for vid in only:
        if vid.startswith("ship_"):
            ship_scene(vid)
        elif vid.startswith("lock_r"):
            lock_scene(int(vid[6:]))
        elif vid == "motion":
            motion_scene()
        elif vid == "harbour":
            harbour_scene()
        elif vid == "fleet":
            fleet_scene()
        elif vid == "canals":
            canal_scene()
        elif vid.startswith("quay_"):
            quay_scene(int(vid[5:]))
        elif vid.startswith("boatyard"):
            boatyard_scene("boatyard_a" if vid == "boatyard" else vid)


if __name__ == "__main__":
    main()
