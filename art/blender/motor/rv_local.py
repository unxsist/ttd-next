"""Shape checks for the road vehicles on the build PC (GPU through the shared lock; no export, no weathering): builds the vehicles of a
set, poses the wheels from their entries, tints the paint slots, and renders a few views on a dark asphalt ground in a low
west-north-west sun. Shapes only: the real reviews are rv_stage on the build PC.

    tools/buildpc/bl.sh motor art/blender/motor/rv_local.py -- --set=1995 [--only=car_1995_a] [--views=game,q,side,front,rear] [--samples=10] [--res=900x520]
"""
import math
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
for p in (os.path.join(HERE, ".."), HERE):
    if p not in sys.path:
        sys.path.insert(0, p)
_ROLLING = os.path.join(HERE, "..", "rolling")
if _ROLLING not in sys.path:
    sys.path.append(_ROLLING)

import bpy  # noqa: E402
from mathutils import Vector  # noqa: E402

from lib import shapes  # noqa: E402
import kit  # noqa: E402
import rs  # noqa: E402
import roadveh as R  # noqa: E402

# camera views: (azimuth from +Y toward +X, elevation, distance factor, lens)
VIEWS = {"game": (225.0, 40.0, 7.0, 135), "q": (222.0, 16.0, 1.0, 70), "side": (270.0, 3.0, 1.15, 70), "front": (195.0, 10.0, 0.75, 70),
         "rear": (35.0, 14.0, 0.8, 70), "top": (200.0, 62.0, 1.1, 70)}

SECOND = [(0.75, 0.70, 0.58), (0.02, 0.02, 0.02), (0.30, 0.03, 0.03), (0.75, 0.70, 0.58), (0.03, 0.06, 0.15), (0.60, 0.45, 0.10)]
TINTS = [(0.42, 0.05, 0.04), (0.05, 0.16, 0.34), (0.55, 0.40, 0.08), (0.07, 0.20, 0.10), (0.70, 0.70, 0.68), (0.30, 0.03, 0.06)]


def scene(samples, res):
    sc = bpy.context.scene
    sc.render.engine = "CYCLES"
    from lib import compat
    compat.setup_hip(sc, True)
    sc.cycles.samples = samples
    sc.cycles.use_denoising = True
    sc.render.resolution_x, sc.render.resolution_y = res
    sc.view_settings.view_transform = "AgX"
    bpy.ops.mesh.primitive_plane_add(size=300, location=(0, 0, 0))
    g = bpy.context.active_object
    m = bpy.data.materials.new("_asphalt")
    m.use_nodes = True
    b = m.node_tree.nodes["Principled BSDF"]
    b.inputs["Base Color"].default_value = (0.055, 0.055, 0.052, 1)
    b.inputs["Roughness"].default_value = 0.85
    g.data.materials.append(m)
    sd = bpy.data.lights.new("_sun", "SUN")
    sd.energy = 4.5
    sd.angle = math.radians(1.5)
    sd.color = (1.0, 0.92, 0.80)
    sun = bpy.data.objects.new("_sun", sd)
    sc.collection.objects.link(sun)
    # sun 33 degrees up from the west-north-west of the game's view (the camera looks north-east along the grid's diagonal)
    sun.rotation_euler = (math.radians(90 - 33), 0, math.radians(-90 - 22 + 225 - 180))
    w = bpy.data.worlds.new("_w")
    w.use_nodes = True
    w.node_tree.nodes["Background"].inputs[0].default_value = (0.42, 0.55, 0.75, 1)
    w.node_tree.nodes["Background"].inputs[1].default_value = 0.55
    sc.world = w
    cd = bpy.data.cameras.new("_cam")
    cam = bpy.data.objects.new("_cam", cd)
    sc.collection.objects.link(cam)
    sc.camera = cam
    return sc, cam


def game_glass():
    """The game's glass is an opaque dark room with a sky reflection: draw it so here (the export keeps the shared slot)."""
    for m in bpy.data.materials:
        if m.name.startswith("glass_"):
            b = m.node_tree.nodes["Principled BSDF"]
            b.inputs["Alpha"].default_value = 1.0
            b.inputs["Base Color"].default_value = (0.012, 0.014, 0.016, 1)
            b.inputs["Roughness"].default_value = 0.04
            try:
                m.surface_render_method = "DITHERED"
            except Exception:  # noqa: BLE001
                pass


def tint(objs, k):
    """Review copies of the paint materials with the instance colour (the engine tints the slot per vehicle)."""
    for o in objs:
        for i, sl in enumerate(o.material_slots):
            m = sl.material
            if m and m.name.startswith(("m_car_paint", "m_bus_paint", "m_lorry_paint")):
                c = m.copy()
                col = TINTS[k % len(TINTS)] if not m.name.endswith("2") else SECOND[k % len(SECOND)]
                c.node_tree.nodes["Principled BSDF"].inputs["Base Color"].default_value = (*col, 1)
                sl.link = "OBJECT"
                sl.material = c


def shoot(sc, cam, vid, objs, views, out):
    lo, hi = shapes.bounds(objs)
    c = Vector(((lo.x + hi.x) / 2, (lo.y + hi.y) / 2, (lo.z + hi.z) * 0.45))
    size = max(hi.y - lo.y, 3.5)
    files = []
    for v in views:
        az, el, k, lens = VIEWS[v]
        cam.data.lens = lens
        a, e = math.radians(az), math.radians(el)
        d = size * k * (70.0 / 35.0) * (lens / 70.0)
        cam.location = c + Vector((math.sin(a) * math.cos(e), math.cos(a) * math.cos(e), math.sin(e))) * d
        cam.rotation_euler = (c - cam.location).to_track_quat("-Z", "Y").to_euler()
        f = os.path.join(out, f"{vid}_{v}.png")
        sc.render.filepath = f
        from lib import gpulock
        gpulock.render(label=f"rv_local {vid} {v}")      # a short-lived child Blender renders it and frees the card
        files.append(f)
        print("RVLOCAL", f)
    return files


def main():
    a = kit.args()
    import roadveh_cars as C
    try:
        import rv_rigid  # noqa: F401  (registers its sets)
    except Exception:  # noqa: BLE001  a broken new builder must not stop the others
        import traceback
        traceback.print_exc()
    try:
        import rv_bus  # noqa: F401  (registers its sets)
    except Exception:  # noqa: BLE001  a broken new builder must not stop the others
        import traceback
        traceback.print_exc()
    try:
        import rv_future  # noqa: F401  (registers its sets)
    except Exception:  # noqa: BLE001
        import traceback
        traceback.print_exc()
    try:
        import rv_horse  # noqa: F401  (registers its sets)
    except Exception:  # noqa: BLE001
        import traceback
        traceback.print_exc()
    try:
        import rv_car  # noqa: F401  (registers its sets)
    except Exception:  # noqa: BLE001  a broken new builder must not stop the others
        import traceback
        traceback.print_exc()
    sets = getattr(C, "SETS")
    out = os.path.abspath(os.path.join(os.environ.get("TTD_OUT", "/tmp"), "local"))
    os.makedirs(out, exist_ok=True)
    views = a.get("views", "game,q,side,front,rear").split(",")
    res = tuple(int(x) for x in a.get("res", "900x520").split("x"))
    only = set(a["only"].split(",")) if a.get("only") else None
    rs.init()
    C._wheels.clear()
    built = sets[a.get("set", "1995")]()
    sc, cam = scene(int(a.get("samples", 10)), res)
    game_glass()
    placed = []
    for k, v in enumerate(built):
        objs = [o for o in v.objs] + [q for L in getattr(v, "loads", {}).values() for q in L]
        if a.get("empty"):
            for L in getattr(v, "loads", {}).values():
                for q in L:
                    q.hide_render = True
            objs = [o for o in v.objs]
        if only and v.id not in only:
            for o in objs:
                o.hide_render = True
            continue
        body = rs.finish(objs, v.id)
        wheels = R.pose_wheels(v.wheels, v.entries, steer=float(a.get("steer", 0)))
        placed.append((v, body, wheels))
        body.hide_render = True
        for w in wheels:
            w.hide_render = True
        print(f"RVLOCAL {v.id}: body {shapes.tri_count(body)} tris, wheels {sum(shapes.tri_count(m) for m in v.wheels.values())}")
    for k, (v, body, wheels) in enumerate(placed):
        objs = [body] + wheels
        for o in objs:
            o.hide_render = False
        tint(objs, k)
        from lib import gpulock
        with gpulock.turn(label=f"rv_local {v.id}"):         # one wait at the GPU for all of a vehicle's views
            shoot(sc, cam, v.id, objs, views, out)
        for o in objs:
            o.hide_render = True
    print("RVLOCAL DONE")


if __name__ == "__main__":
    main()
