"""The two family shots: everything assembled at the real spacings, from the game camera.

    tools/buildpc/bl.sh railstruct art/blender/railstruct/family.py [-- --only=station,viaduct]

  station   station_building_a with platform 1 (side) in front of it, two tracks 8 m apart, the footbridge over both, an
            island platform beyond the second track with the island canopy, the signal box, the water tower, the goods
            shed and the coal stage. The dark strips are stand-ins for the tracks (the track kit is another part's).
  viaduct   four arches and both abutments over a river valley. The terrain and water here are review props.
Nothing is exported from here.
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


def place(ob, x=0.0, y=0.0, z=0.0, rot=0.0, name=None):
    d = shapes.duplicate(ob, name or (ob.name + "_i"))
    d.matrix_world = Matrix.Translation((x, y, z)) @ Matrix.Rotation(math.radians(rot), 4, "Z")
    return d


def _mat(name, color, rough=0.9):
    m = bpy.data.materials.new(name)
    m.use_nodes = True
    b = m.node_tree.nodes["Principled BSDF"]
    b.inputs["Base Color"].default_value = (*color, 1.0)
    b.inputs["Roughness"].default_value = rough
    return m


def _grid(name, fn, x0, x1, y0, y1, step, mat):
    xs = np.arange(x0, x1 + 1e-6, step)
    ys = np.arange(y0, y1 + 1e-6, step)
    X, Y = np.meshgrid(xs, ys)
    Z = fn(X, Y)
    v = np.stack([X.ravel(), Y.ravel(), Z.ravel()], 1)
    nx, ny = len(xs), len(ys)
    faces = [(j * nx + i, j * nx + i + 1, (j + 1) * nx + i + 1, (j + 1) * nx + i) for j in range(ny - 1) for i in range(nx - 1)]
    me = bpy.data.meshes.new(name)
    me.from_pydata(v.tolist(), [], faces)
    me.shade_smooth()
    me.materials.append(mat)
    ob = bpy.data.objects.new(name, me)
    bpy.context.scene.collection.objects.link(ob)
    return ob


# ---------------------------------------------------------------- the viaduct over the river

def viaduct_scene():
    from railstruct import viaduct as V
    lib.reset()
    arch = rs.finish(V.build_arch(), "viaduct_arch_8m", shade=V.SHADE())
    abut = rs.finish(V.build_abutment(), "viaduct_abutment", shade=V.SHADE())
    obs = [place(arch, y=y) for y in (-12.0, -4.0, 4.0, 12.0)]
    obs += [place(abut, y=16.0), place(abut, y=-16.0, rot=180.0)]
    for o in (arch, abut):
        o.hide_render = True
    th = math.radians(38.0)

    def terrain(X, Y):
        t = np.abs(Y)
        bed = -14.0 - 1.0 * np.clip(1.0 - (t / 7.0) ** 2, 0.0, 1.0)
        k = np.clip((t - 9.0) / 16.0, 0.0, 1.0)
        valley = bed + 13.65 * k * k * (3 - 2 * k)
        fill = -0.38 - np.clip(np.abs(X) - 3.0, 0.0, None) / 1.5
        # the fill lies only behind the abutment and its wing walls
        ay = t - 16.0
        behind = (ay - 1.02) * (-math.sin(th)) + (np.abs(X) - V.HW) * math.cos(th) <= -0.95
        behind = np.where(np.abs(X) < V.HW, ay > 1.2, behind & (ay > 1.0))
        return np.where(behind, np.maximum(valley, fill), valley) + 0.10 * np.sin(X * 0.21 + Y * 0.13) * np.clip(t / 12.0, 0, 1)

    ground = _grid("terrain", terrain, -90, 90, -75, 75, 0.5, wb._grass_material())
    water_mat = _mat("review_water", (0.012, 0.085, 0.075), 0.03)
    bpy.ops.mesh.primitive_plane_add(size=1.0, location=(0, 0, -14.3))
    water = bpy.context.active_object
    water.scale = (400, 14.5, 1)
    water.data.materials.append(water_mat)
    rs.preview_tints(True)
    kw = dict(ground=False, figure=False)
    rs.gamecam(obs, wb.out("family_viaduct_01_far.jpg"), shot=(170.0, 105.0, 2.0, 30.0), az=247.0, target=(0, 0, -6.5), **kw)
    rs.gamecam(obs, wb.out("family_viaduct_02_side.jpg"), shot=(150.0, 100.0, 2.8, 12.0), az=262.0, target=(0, 0, -7.0), **kw)
    rs.gamecam(obs, wb.out("family_viaduct_03_near.jpg"), shot=(42.0, 70.0, 2.8, 20.0), az=232.0, target=(0, 2.0, -5.0), **kw)
    rs.gamecam(obs, wb.out("family_viaduct_04_gamecam.jpg"), shot="far", az=215.0, target=(0, 0, -6.0), **kw)


# ---------------------------------------------------------------- the station

def station_scene():
    from railstruct import platforms as PL
    from railstruct import station as ST
    lib.reset()
    built = {}

    def one(name, g, shade=None):
        built[name] = rs.finish(g, name, shade=shade or rs.weather(seed=5, along="y"))
        return built[name]

    gs = ST.build_station(1)
    stn = rs.finish(gs, "station_building_a", shade=ST.station_shade(gs))
    side = one("platform_side_8m", PL.build_platform(1, True))
    plain = one("platform_side_plain_8m", PL.build_platform(1, False))
    ramp = one("platform_ramp_8m", PL.build_ramp(2))
    ramp_m = one("platform_ramp_8m_m", PL.build_ramp(2, mirror=True))
    ramp_p = one("platform_ramp_plain_8m", PL.build_ramp(2, fence=False))
    ramp_pm = one("platform_ramp_plain_8m_m", PL.build_ramp(2, mirror=True, fence=False))
    can = one("platform_canopy_8m", PL.build_canopy(3))
    can_end = one("platform_canopy_end", PL.build_canopy_end(4))
    bridge = one("footbridge_a", PL.build_footbridge(5), PL.BRIDGE_SHADE())
    obs = [place(stn)]
    T1, T2, T3 = -8.0, -16.0, -24.0
    XB = -14.0                      # the footbridge
    # platform 1: on the station side of track 1 (module +X side -> world +Y: rotate +90)
    for x in (-20.0, -12.0, -4.0, 4.0, 12.0):
        fenced = abs(x) > 8.0 and abs(x - XB) > 6.0
        obs.append(place(side if fenced else plain, x=x, y=T1, rot=90.0))
    obs.append(place(ramp, x=-28.0, y=T1, rot=90.0))
    obs.append(place(ramp_m, x=20.0, y=T1, rot=90.0))
    # the island between track 2 and track 3: two plain modules back to back
    for x in (-20.0, -12.0, -4.0, 4.0, 12.0):
        obs.append(place(plain, x=x, y=T2, rot=-90.0))
        obs.append(place(plain, x=x, y=T3, rot=90.0))
    obs.append(place(ramp_pm, x=-28.0, y=T2, rot=-90.0))
    obs.append(place(ramp_p, x=-28.0, y=T3, rot=90.0))
    obs.append(place(ramp_p, x=20.0, y=T2, rot=-90.0))
    obs.append(place(ramp_pm, x=20.0, y=T3, rot=90.0))
    # the island canopy: two modules and their ends
    for x in (0.0, 8.0):
        obs.append(place(can, x=x, y=-20.0, rot=90.0))
    obs.append(place(can_end, x=-4.0, y=-20.0, rot=-90.0))
    obs.append(place(can_end, x=12.0, y=-20.0, rot=90.0))
    # the footbridge over tracks 1 and 2, its stairs coming down toward the building
    obs.append(place(bridge, x=XB, y=(T1 + T2) / 2, rot=90.0))
    try:
        from railstruct import yard as Y

        def yard_one(name, g):
            return one(name, g, Y.yard_shade(name, g))
        obs.append(place(yard_one("signal_box_a", Y.build_signal_box()), x=27.0, y=-2.5))
        obs.append(place(yard_one("water_tower_a", Y.build_water_tower()), x=-29.5, y=-3.0))
        obs.append(place(yard_one("goods_shed_a", Y.build_goods_shed()), x=20.0, y=-32.0, rot=90.0))
        obs.append(place(yard_one("coal_stage_a", Y.build_coal_stage()), x=-24.0, y=-29.5, rot=180.0))
    except Exception as e:  # noqa: BLE001
        print("family: yard buildings not placed:", repr(e))
    # stand-ins for the tracks
    g = rs.Geo(9)
    for ty in (T1, T2, T3):
        g.prism("m_matte", [(ty - 1.9, -0.05), (ty + 1.9, -0.05), (ty + 1.35, 0.30), (ty - 1.35, 0.30)], -60.0, 60.0, axis="x", tint=(0.20, 0.185, 0.165))
        for s in (-1, 1):
            g.box("m_iron", (-60.0, ty + s * 0.7175 - 0.035, 0.30), (60.0, ty + s * 0.7175 + 0.035, 0.45), tint=(0.25, 0.23, 0.22))
    obs.append(g.to_object("track_standins"))
    for o in [stn] + list(built.values()):
        o.hide_render = True
    rs.preview_tints(True)
    rs.gamecam(obs, wb.out("family_station_01_far.jpg"), shot=(170.0, 76.0, 1.8, 40.0), target=(-2.0, -14.0, 2.0), figure=False)
    rs.gamecam(obs, wb.out("family_station_02_near.jpg"), shot=(48.0, 70.0, 2.4, 30.0), az=200.0, target=(-5.0, -8.0, 3.0), figure=False)
    rs.gamecam(obs, wb.out("family_station_03_mid_east.jpg"), shot=(80.0, 100.0, 2.0, 34.0), az=150.0, target=(2.0, -11.0, 3.0), figure=False)


def main():
    if "norender" in rs.ARGS:
        return
    only = rs.ARGS.get("only", "station,viaduct").split(",")
    if "viaduct" in only:
        viaduct_scene()
    if "station" in only:
        station_scene()


if __name__ == "__main__":
    main()
