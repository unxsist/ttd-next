"""The 2050 review stage: the maglev from its EXPORTED files, weathered by the shared preview at its sidecar's age, on its
guideway nine metres above a photographic ground, with the nature area's trees for scale and the 1905 line passing beneath.

    import mstage
    mstage.review(args)            # places whatever of the set (maglev_car_a, _b, _a_rear) is exported, and renders the views

The guideway is the track area's exported beam, pylon and foot when they exist (guideway_beam_16m, guideway_pylon,
guideway_pylon_foot); until then a plain stand-in with the section agreed in docs/art/asset-contract.md.
"""
import math
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
for p in (os.path.join(HERE, ".."), HERE):
    if p not in sys.path:
        sys.path.insert(0, p)

import bpy  # noqa: E402
from mathutils import Matrix  # noqa: E402

from ttd import wb  # noqa: E402
import rs  # noqa: E402
import stage  # noqa: E402
import surf  # noqa: E402

RUN_H = 9.0                      # the running surface above the ground
SET = ["maglev_car_a", "maglev_car_b", "maglev_car_a_rear"]
_scene = []
_cars = []


def _exists(aid, cat):
    return os.path.exists(os.path.join(wb.export_dir(), cat, aid + ".glb"))


def _place(aid, at, rot=0.0, age=0.5, seed=1):
    """One exported asset of another area, weathered from its own mask where it has one."""
    from weather import assets, preview
    cat = assets.find(aid, assets.EXPORT)
    ob, side = assets.load(aid, category=cat, weathered=False, at=at, rot_z=rot)
    wm = side.get("wmask") or {}
    mask = os.path.join(assets.EXPORT, cat, wm["file"]) if wm.get("file") else None
    if mask and os.path.exists(mask) and len(ob.data.uv_layers) > 1:
        i = wm.get("texcoord", wm.get("uv_index", len(ob.data.uv_layers) - 1))
        ob.data.uv_layers[min(i, len(ob.data.uv_layers) - 1)].name = "wmask"
        ob.data.uv_layers[0].active_render = True
    else:
        mask = None
    if cat not in ("life", "nature"):
        try:
            preview.apply(ob, age=age, damp=0.35, soot=0.3, seed=seed, category=cat, mask=mask, anchors=side.get("anchors"), world=True)
        except Exception as e:  # noqa: BLE001
            print("mstage: could not weather", aid, e)
    return ob


def _concrete():
    m = bpy.data.materials.get("_standin_concrete")
    if m:
        return m
    m = bpy.data.materials.new("_standin_concrete")
    m.use_nodes = True
    b = m.node_tree.nodes["Principled BSDF"]
    b.inputs["Base Color"].default_value = (0.36, 0.35, 0.33, 1)
    b.inputs["Roughness"].default_value = 0.88
    return m


def guideway(y0, y1):
    """Beams and pylons from y0 to y1 (multiples of 16 m). Returns (objects, True if the track area's exports were used)."""
    out = []
    n = int(round((y1 - y0) / 16.0))
    real = _exists("guideway_beam_16m", "track") and _exists("guideway_pylon", "track")
    if real:
        try:
            for k in range(n):
                out.append(_place("guideway_beam_16m", (0.0, y0 + 8.0 + 16.0 * k, 0.0), 0.0, 0.5, 3 + k))
            for k in range(n + 1):
                out.append(_place("guideway_pylon", (0.0, y0 + 16.0 * k, 0.0), 0.0, 0.5, 30 + k))
                if _exists("guideway_pylon_foot", "track"):
                    out.append(_place("guideway_pylon_foot", (0.0, y0 + 16.0 * k, -RUN_H), 0.0, 0.55, 60 + k))
            return out, True
        except Exception as e:  # noqa: BLE001
            print("mstage: the exported guideway could not be used (", e, "); stand-in instead")
            for o in out:
                bpy.data.objects.remove(o, do_unlink=True)
            out = []
    con = _concrete()
    sec = [(-1.40, 0.0), (1.40, 0.0), (1.40, -0.40), (0.80, -0.40), (0.60, -1.80), (-0.60, -1.80), (-0.80, -0.40), (-1.40, -0.40)]
    for k in range(n):
        b = rs.plate(sec, 15.97, "nosnow_black", "-Y", y0 + 16.0 * k + 0.015, name="_standin_beam", chamfer=0.01, grid=0.0)
        b.data.materials.clear()
        b.data.materials.append(con)
        out.append(b)
        for sx in (-1, 1):
            r = rs.box(sx * 1.40 - 0.02 * (sx < 0), sx * 1.40 + 0.02 * (sx > 0), y0 + 16.0 * k + 0.02, y0 + 16.0 * k + 15.98, -0.34, -0.04, "nosnow_steel", 0.003, "_standin_rail")
            s = rs.box(sx * 1.21 - 0.15, sx * 1.21 + 0.15, y0 + 16.0 * k + 0.02, y0 + 16.0 * k + 15.98, -0.56, -0.40, "nosnow_black", 0.004, "_standin_stator")
            out += [r, s]
    for k in range(n + 1):
        yp = y0 + 16.0 * k
        for q in (rs.box(-1.45, 1.45, yp - 0.95, yp + 0.95, -2.75, -1.95, "nosnow_black", 0.05, "_standin_head"), rs.box(-0.80, 0.80, yp - 0.60, yp + 0.60, -RUN_H - 0.3, -2.70, "nosnow_black", 0.06, "_standin_shaft"),
                  rs.box(-2.2, 2.2, yp - 1.8, yp + 1.8, -RUN_H - 0.4, -RUN_H + 0.35, "nosnow_black", 0.05, "_standin_cap")):
            q.data.materials.clear()
            q.data.materials.append(con)
            out.append(q)
    return out, False


def scenery(y0, y1, seed=7, old_line=True):
    objs, real = guideway(y0, y1)
    _scene.extend(objs)
    g = stage.ground((0.0, (y0 + y1) / 2), cess_x=None, z=-RUN_H)
    # a few trees where the cameras look past the train (instanced, lighter species): scale, and something for the glass to mirror
    near = [(-13.0, y0 + 18.0), (-19.0, -6.0), (-11.5, y1 - 22.0), (15.0, -20.0), (12.0, 14.0), (17.0, -48.0), (21.0, 30.0), (14.0, 58.0), (-24.0, 40.0), (-16.0, -60.0)]
    stage._made.extend(stage.backdrop(y0, y1, seed, z=-RUN_H, near=near, far_side=False, cam_side=False))
    if old_line:          # the 1905 line, passing under the guideway
        for i in range(-4, 5):
            stage._made.extend(stage._wx("track_panel_8m", (8.0 * i + 8.0, y0 + 40.0, -RUN_H), 90.0, age=0.6, seed=seed + 3))
    return real


def place_set(ids=None, seed=41, soot=0.3):
    ids = ids or [i for i in SET if _exists(i, "rolling")]
    total = sum(stage.sidecar(i)["length"] for i in ids)
    vs = stage.train(ids, -total / 2, angle=0.0, seed=seed, soot=soot)
    for v in vs:
        _cars.extend(v["objects"])
    return vs, total


def clear_cars():
    for o in _cars:
        try:
            bpy.data.objects.remove(o, do_unlink=True)
        except ReferenceError:
            pass
    _cars.clear()
    for m in list(bpy.data.materials):
        if "wx_original" in m and m.users == 0:
            bpy.data.materials.remove(m)


def views(total):
    yn = -total / 2          # the tip of the nose
    return {
        "wide": (dict(shot=(270.0, 135.0, 2.8, 38.0), az=228.0), (0.0, 0.0, 1.0)),
        "far": (dict(shot="far", az=228.0), (0.0, yn + 21.0, 1.2)),
        "near": (dict(shot="near", az=228.0), (-0.5, yn + 11.0, 1.7)),
        "nose": (dict(shot=(21.0, 70.0, 4.0, 7.0), az=203.0, **stage.GOLDEN), (-0.2, yn + 4.6, 1.9)),
        "side": (dict(shot=(15.0, 70.0, 4.0, 9.0), az=268.0), (-1.7, yn + 9.2, 1.5)),
        "joint": (dict(shot=(13.0, 85.0, 4.0, 16.0), az=250.0), (-1.7, yn + 26.0, 1.5)),
        "roof": (dict(shot=(19.0, 70.0, 4.0, 56.0), az=236.0), (0.0, yn + 20.0, 3.9)),
        "under": (dict(shot=(15.0, 50.0, 4.0, -11.0), az=236.0), (-1.5, yn + 17.0, -0.2)),
        "dusk": (dict(shot=(34.0, 85.0, 2.8, 20.0), az=232.0, sun_az=300.0, sun_el=3.0), (-0.5, yn + 16.0, 1.7)),
    }


def _dusk(scene, *_):
    """Half an hour after sunset: the sun's last warm light low across the land, a deep blue sky that lights very little."""
    for ob in scene.objects:
        if ob.type == "LIGHT" and ob.name.startswith("_review_sun"):
            ob.data.energy = 0.45
            ob.data.color = (1.0, 0.52, 0.28)
    w = scene.world
    if w is not None and w.node_tree is not None and w.node_tree.nodes.get("Background"):
        bg = w.node_tree.nodes["Background"]
        bg.inputs["Color"].default_value = (0.09, 0.14, 0.30, 1.0)
        bg.inputs["Strength"].default_value = 0.16


def _shoot(view, focus, target, args, name, tag):
    """One frame; when the shared GPU is full (HIP errors while the Unreal captures run) wait and try again, twice."""
    import time
    for attempt in range(3):
        try:
            p = stage.shoot("maglev", view, focus, target=target, args=args, name=name, tag=tag)
            if os.path.exists(p) and os.path.getsize(p) > 20000:
                return p
            print(f"mstage: {name}: no image (attempt {attempt + 1})")
        except Exception as e:  # noqa: BLE001
            print(f"mstage: {name}: {type(e).__name__}: {e} (attempt {attempt + 1})")
        time.sleep(45)
    return None


def use_set(ids):
    """Which train the stage shows (default the 2050 proof kit's three cars)."""
    SET[:] = list(ids)


def review(args, shots=("wide", "far", "near", "nose", "side", "joint", "roof", "under", "dusk"), tag=""):
    want = args.get("shots")
    if want:
        shots = tuple(s for s in want.split(",") if s)
    if "norender" in args or not shots:
        return []
    stage.reset()
    surf.GLOW = 0.0
    stage.init()
    vs, total = place_set()
    if not vs:
        return []
    span = 16.0 * math.ceil((total / 2 + 30.0) / 16.0)
    real = scenery(-span, span)
    print("mstage: guideway from the", "track area's exports" if real else "stand-in")
    V = views(total)
    out = []
    focus = vs[0]["objects"]
    for name in shots:
        if name not in V or name == "dusk":
            continue
        view, target = V[name]
        out.append(_shoot(view, focus, target, args, name, tag))
    if "dusk" in shots:      # the same train with its saloon lit: the glass slot takes the colour of the light inside
        clear_cars()
        surf.GLOW = float(args.get("glow", 1.4))
        stage.init()
        vs, total = place_set()
        view, target = V["dusk"]
        bpy.app.handlers.render_pre.append(_dusk)          # wb.gamecam makes its sun and sky afresh: turn them down to dusk
        try:
            out.append(_shoot(view, vs[0]["objects"], target, args, "dusk", tag))
        finally:
            bpy.app.handlers.render_pre.remove(_dusk)
        surf.GLOW = 0.0
    return out
