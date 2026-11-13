"""Rebuilds everything the track area owns: track parts (category track) and lineside furniture (prop_rail_*, category prop).

    tools/buildpc/bl.sh track art/blender/track/build_all.py [-- --only=plain,junction,variants,props,review,family] [--retex] [--noexport] [--fast]
                                                           [--resume] [--skipreview] [--norender] [--propsonly]

  Renders and bakes queue on the shared GPU lock (lib.gpulock) through wb.gamecam and lib.bake: never render on the CPU.
  --resume      skip prop review frames that already exist (a crashed run carries on)
  --propsonly   with --only=props: the lineside furniture alone, without rebuilding the track parts

  plain     the plain line: track_panel_a/b/c, track_panel_8m, track_bed_2m, track_rails_2m, track_sleeper, track_sleeper_long, track_chair
  junction  track_point_blades, track_frog, track_check_rail_2m, prop_rail_point_lever (+ its arm)
  variants  track_panel_deck_2m, track_panel_platform_2m
  props     the lineside furniture
  review    game-camera renders of the plain line (24 m run, curve, macro) into art/out/track/
  family    everything together on grass
Exports go to %TTD_EXPORT% (C:\\ttd\\export on the build PC), previews to art/out/track/.
"""
import math
import os
import sys
import time

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)

import bpy  # noqa: E402
import numpy as np  # noqa: E402
from mathutils import Matrix, Vector  # noqa: E402

import kit  # noqa: E402
import plain  # noqa: E402
import lib  # noqa: E402
from lib import report, rig, shapes  # noqa: E402
from ttd import wb  # noqa: E402

ONLY = kit.ARGS.get("only", "all").split(",")
EXPORT = "noexport" not in kit.ARGS
FAST = "fast" in kit.ARGS
SAMPLES = 40 if FAST else 56
T0 = time.time()
MADE = {}       # asset id -> (object, sidecar)
SKIP_EXPORT = [False]


def want(stage):
    return "all" in ONLY or stage in ONLY


def log(msg):
    print(f"[{time.time() - T0:6.1f}s] {msg}", flush=True)


def export(ob, asset_id, category, **kw):
    if not EXPORT or SKIP_EXPORT[0]:
        MADE[asset_id] = (ob, {"tris": shapes.tri_count(ob)})
        log(f"{asset_id}: {shapes.tri_count(ob)} tris (not exported)")
        return None
    side = kit.export_part(ob, asset_id, category, **kw)
    MADE[asset_id] = (ob, side)
    return side


def hide(ob, yes=True):
    ob.hide_render = yes
    ob.hide_viewport = yes


# ---------------------------------------------------------------- the plain line

PANEL_PLAN = {
    "asset": "track_panel_a", "budget_tris": [15000, 60000], "ground": {"sink_min": 0.05, "sink_max": 0.15},
    "thresholds": {"gap_m": 0.012, "mirror_min": 0.0006},   # a track panel is mirror-symmetric by nature; its variation is in the sleepers and chairs
    "parts": [{"name": "bed", "center": [0, 1.0, 0.05], "size": [5.3, 2.0, 0.37], "attach": "ground", "open": True, "tol": 0.15, "islands": [1, 400], "flat_ok": True}]
    + [{"name": f"sleeper_{i}", "center": [0, plain.SPACING * (i + 0.5), 0.195], "size": [2.6, 0.27, 0.14], "attach": "bed", "repeat": "sleepers", "tol": 0.2} for i in range(3)]
    + [{"name": f"chair_{i}_{s}", "center": [x, plain.SPACING * (i + 0.5), 0.34], "size": [0.37, 0.2, 0.18], "attach": f"sleeper_{i}", "repeat": "chairs", "islands": [10, 10], "tol": 0.3}
       for i in range(3) for s, x in (("l", -kit.RAIL_FOOT_X), ("r", kit.RAIL_FOOT_X))]
    + [{"name": f"rail_{s}", "center": [x, 1.0, 0.375], "size": [0.085, 2.0, 0.155], "attach": f"chair_0_{s}", "open": True, "tol": 0.25} for s, x in (("l", -0.757), ("r", 0.757))],
}


def do_plain():
    lib.reset()
    kit.materials()
    log("plain line")
    made = {}
    ref_parts = None
    for key, length in (("a", 2.0), ("b", 2.0), ("c", 2.0), ("8m", 8.0)):
        parts = plain.build_panel_parts(key, length)
        if key == "a":
            rep = report.check(plain.flat(parts), PANEL_PLAN, out=wb.out("report", "track_panel_a_report.json"))
            log(f"report track_panel_a: {'PASS' if rep['pass'] else 'FAIL ' + str(rep['failed'])}")
        asset_id = "track_panel_" + key
        ob = plain.finish_panel(plain.flat(parts), asset_id, length)
        cfg = plain.VARIANTS[key]
        export(ob, asset_id, "track", ground=False, length=length, extra=plain.panel_extra(length, joint=cfg["joint"]),
               notes="Plain line panel. Runs along +Y from y = 0 to y = length; tiles with every other panel in any order. "
                     + ("Carries a fishplated rail joint: use it for about one panel in five. " if cfg["joint"] and key == "c" else "")
                     + "Vertex colour = tint x baked AO.")
        made[key] = (ob, length)
        hide(ob)
        log(f"{asset_id} done")
    # the separable parts, baked with what will stand on them
    p = plain.build_panel_parts("a", 2.0)
    bed = plain.finish_panel([p["bed"]], "track_bed_2m", 2.0, occluders=p["sleepers"] + p["chairs"] + p["rails"])
    for o in p["sleepers"] + p["chairs"] + p["rails"]:
        shapes.remove(o)
    export(bed, "track_bed_2m", "track", ground=False, length=2.0, extra=plain.panel_extra(2.0, sleepers=False) | {"sleeper_ys": [round(y, 4) for y in plain.sleeper_ys(2.0)]},
           notes="Ballast only: the bed of the 2 m panels. The ballast banks up against sleepers at sleeper_ys and its baked AO has their contact shadow there, so put timbers at those positions.")
    made["bed"] = (bed, 2.0)
    hide(bed)
    p = plain.build_panel_parts("a", 2.0, bed=True, sleepers=True, rails=False)
    r = plain.build_rails(2.0, None, 101, chairs_at=plain.sleeper_ys(2.0))
    rails = plain.finish_panel(r, "track_rails_2m", 2.0, occluders=[p["bed"]] + p["sleepers"])
    for o in [p["bed"]] + p["sleepers"]:
        shapes.remove(o)
    export(rails, "track_rails_2m", "track", ground=False, length=2.0, extra=plain.panel_extra(2.0, sleepers=False) | {"chair_ys": [round(y, 4) for y in plain.sleeper_ys(2.0)], "bed_width_top": None, "bed_width_base": None},
           notes="Rails and chairs only (chairs at chair_ys, their bases at z = sleeper_top). For junctions and bridges: lay over track_bed_2m and timbers.")
    made["rails"] = (rails, 2.0)
    hide(rails)
    # one sleeper with chairs, origin at its centre
    import random
    rng = random.Random(5)
    cfg = dict(plain.VARIANTS["a"], skew=0.0)
    sset = plain.build_sleeper_set(501, 0.0, cfg, rng)
    floor_ = shapes.from_arrays("_floor", [(-4, -2, kit.BED_CROWN), (4, -2, kit.BED_CROWN), (4, 2, kit.BED_CROWN), (-4, 2, kit.BED_CROWN)], [(0, 1, 2, 3)], smooth=False)
    sl = kit.finish(sset, "track_sleeper", samples=48, floor=0.42, ground=False)
    export(sl, "track_sleeper", "track", ground=False, extra={"sleeper_length": kit.SLEEPER_L, "sleeper_width": kit.SLEEPER_W, "sleeper_top": round(kit.SLEEPER_TOP, 3), "rail_top": kit.RAIL_TOP,
                                                              "chair_x": round(kit.RAIL_FOOT_X, 4)},
           notes="One sleeper with its two chairs and keys. Origin at the sleeper's centre in plan, z = 0 at the terrain surface (sleeper top at z = sleeper_top). Lies across the track: its length along X.")
    made["sleeper"] = (sl, 0.0)
    hide(sl)
    long_ = plain.build_sleeper(777, length=4.2, width=0.30, name="timber")
    kit.place(long_, (0, 0, kit.SLEEPER_TOP))
    lg = kit.finish([long_], "track_sleeper_long", samples=48, floor=0.42, ground=False)
    export(lg, "track_sleeper_long", "track", ground=False, extra={"sleeper_length": 4.2, "sleeper_width": 0.30, "sleeper_top": round(kit.SLEEPER_TOP, 3)},
           notes="A junction timber, 4.2 m x 0.30 m, no chairs (place track_chair under each rail). Origin at its centre in plan, z = 0 at the terrain surface. May be scaled 0.75 to 1.15 along X.")
    made["sleeper_long"] = (lg, 0.0)
    hide(lg)
    ch = plain.build_chair(909, 1, name="chair")
    kit.place(ch, (0, 0, kit.SLEEPER_TOP - 0.001))
    cho = kit.finish([ch], "track_chair", samples=48, floor=0.42, ground=False)
    export(cho, "track_chair", "track", ground=False, extra={"sleeper_top": round(kit.SLEEPER_TOP, 3), "rail_foot_x_from_centre": round(kit.RAIL_FOOT_X, 4), "key_side": "+X"},
           notes="One chair with key and bolts, for junction timbers. Origin under the centre of the rail foot in plan, z = 0 at the terrain surface; the rail runs along Y; the key is on +X "
                 "(the outside of a right-hand rail): mirror in X for a left-hand rail.")
    made["chair"] = (cho, 0.0)
    hide(cho)
    shapes.remove(floor_)
    return made


# ---------------------------------------------------------------- review renders

def figure(at, rot_deg=0.0):
    fig = rig.human_proxy(1.7)
    fig.name = "_figure"
    m = bpy.data.materials.new("_figure")
    m.use_nodes = True
    m.node_tree.nodes["Principled BSDF"].inputs["Base Color"].default_value = (0.75, 0.2, 0.15, 1)
    fig.data.materials.clear()
    fig.data.materials.append(m)
    fig.matrix_world = Matrix.Translation(Vector(at)) @ Matrix.Rotation(math.radians(rot_deg), 4, "Z")
    return fig


def rotate_all(obs, deg, pivot=(0, 0, 0)):
    m = Matrix.Translation(Vector(pivot)) @ Matrix.Rotation(math.radians(deg), 4, "Z") @ Matrix.Translation(-Vector(pivot))
    for o in obs:
        o.matrix_world = m @ o.matrix_world
    bpy.context.view_layer.update()
    return m


def shoot(objs, name, shot, target, az=225.0, **kw):
    path = wb.out(name)
    wb.gamecam(objs, path, shot=shot, az=az, target=target, figure=False, samples=SAMPLES, **kw)
    return path


def review_plain(made):
    log("review: plain line")
    panels = {k: made[k] for k in ("a", "b", "c", "8m")}
    for o, _ in made.values():
        hide(o)
    order = ["a", "b", "a", "c", "b", "a", "b", "b", "c", "a", "b", "a"]
    run = plain.assemble(panels, order, name="run")
    turn = 65.0          # the run lies across the frame from lower right to upper left, the sun square across it
    m = rotate_all(run, turn, (0, 12, 0))
    mid = m @ Vector((0, 12, 0.3))
    fig = figure(m @ Vector((2.9, 11.2, 0)), turn + 200)
    objs = run + [fig]
    shoot(objs, "plain_01_far.jpg", "far", mid)
    shoot(objs, "plain_02_mid.jpg", "mid", mid)
    shoot(objs, "plain_03_near.jpg", "near", m @ Vector((0.6, 11.6, 0.3)))
    shoot(objs, "plain_04_macro.jpg", "macro", m @ Vector((0.9, 11.4, 0.3)))
    # low and side-on, the way the departure shot sees it
    shoot(objs, "plain_05_low.jpg", (9.0, 85.0, 4.0, 9.0), m @ Vector((0.4, 11.6, 0.35)), az=180.0)
    # the rail joint in the fourth panel (y = 6 + 1.333), close enough to judge chairs, keys, bolts and fishplates
    shoot(objs, "plain_09_detail.jpg", (5.0, 85.0, 5.6, 24.0), m @ Vector((0.55, 7.33, 0.35)), az=245.0)
    for o in objs:
        shapes.remove(o)
    # a curve: 8 m straight, then a 14 m radius
    cl = plain.centre_line(6.0, 14.0)
    order = ["a", "b", "c", "a", "b", "a", "c", "b", "a", "b", "8m"]
    run = plain.assemble(panels, order, centre=cl, name="curve")
    lo, hi = shapes.bounds(run)
    mid = Vector(((lo.x + hi.x) / 2, (lo.y + hi.y) / 2, 0.3))
    fig = figure((cl(12.0)[0][0] - 3.0, cl(12.0)[0][1] - 0.5, 0), 120)
    objs = run + [fig]
    shoot(objs, "plain_06_curve_far.jpg", "far", mid)
    shoot(objs, "plain_07_curve_mid.jpg", "mid", mid)
    (cx, cy), hd, _ = cl(13.0)
    shoot(objs, "plain_08_curve_near.jpg", "near", Vector((cx, cy, 0.3)))
    for o in objs:
        shapes.remove(o)
    for o, _ in made.values():
        hide(o, False)


def sheet(parts_fn, name, title, rep=None, rubric="prop"):
    """The rig's critique sheet for one asset (built fresh by parts_fn)."""
    parts = parts_fn()
    rig.critique_sheet(parts, wb.out("sheet", name + "_sheet.png"), title, report=rep, rubric=rig.RUBRICS[rubric], fast=FAST)
    for o in parts:
        shapes.remove(o)


def restore_and_preview():
    """--only=restore: re-exports track_panel_a without the stains (so the exported set is one consistent build again after an interrupted
    weathered rebuild), then renders a preview of the weathered line without exporting it and without baked AO (two GPU turns)."""
    lib.reset()
    kit.materials()
    kit.WEATHER = False
    parts = plain.build_panel_parts("a", 2.0)
    ob = plain.finish_panel(plain.flat(parts), "track_panel_a", 2.0)
    export(ob, "track_panel_a", "track", ground=False, length=2.0, extra=plain.panel_extra(2.0),
           notes="Plain line panel. Runs along +Y from y = 0 to y = length; tiles with every other panel in any order. Vertex colour = tint x baked AO.")
    hide(ob)
    log("track_panel_a restored (clean build)")
    kit.WEATHER = True
    made = {}
    for key in ("a", "b", "c"):
        p = plain.build_panel_parts(key, 2.0)
        o = kit.finish(plain.flat(p), "preview_" + key, ao=False)
        made[key] = (o, 2.0)
        hide(o)
    run = plain.assemble(made, ["a", "b", "c", "a", "b", "a"], name="run")
    m = rotate_all(run, 65.0, (0, 6, 0))
    fig = figure(m @ Vector((2.9, 5.2, 0)), 265)
    objs = run + [fig]
    shoot(objs, "weather_preview_macro.jpg", "macro", m @ Vector((0.9, 5.4, 0.3)))
    shoot(objs, "weather_preview_near.jpg", "near", m @ Vector((0.6, 5.6, 0.3)))
    log("weathering preview rendered (not exported)")


def photo_ground(z=0.0, size=400.0, name="grass_flock_a"):
    """A review ground from the shared library's meadow photograph (wb.gamecam's own ground is a procedural green)."""
    d = os.path.join(kit.WORLD, name)
    g = shapes.from_arrays("_photo_ground", [(-size / 2, -size / 2, z), (size / 2, -size / 2, z), (size / 2, size / 2, z), (-size / 2, size / 2, z)], [(0, 1, 2, 3)],
                           [(0, 0), (size / 7.2026, 0), (size / 7.2026, size / 7.2026), (0, size / 7.2026)], smooth=False)
    m = bpy.data.materials.new("_photo_ground")
    m.use_nodes = True
    nt = m.node_tree
    b = nt.nodes.get("Principled BSDF")
    b.inputs["Roughness"].default_value = 0.9
    if os.path.exists(os.path.join(d, "albedo.png")):
        t = nt.nodes.new("ShaderNodeTexImage")
        t.image = bpy.data.images.load(os.path.join(d, "albedo.png"), check_existing=True)
        nt.links.new(t.outputs["Color"], b.inputs["Base Color"])
        if os.path.exists(os.path.join(d, "normal.png")):
            n = nt.nodes.new("ShaderNodeTexImage")
            n.image = bpy.data.images.load(os.path.join(d, "normal.png"), check_existing=True)
            n.image.colorspace_settings.name = "Non-Color"
            nm = nt.nodes.new("ShaderNodeNormalMap")
            nt.links.new(n.outputs["Color"], nm.inputs["Color"])
            nt.links.new(nm.outputs["Normal"], b.inputs["Normal"])
    else:
        b.inputs["Base Color"].default_value = (0.16, 0.22, 0.07, 1)
    g.data.materials.clear()
    g.data.materials.append(m)
    return g


def review_exported():
    """--only=shoot: the review frames from the EXPORTED build. Loads the .glb files and their weathering masks back from %TTD_EXPORT%, lays a 24 m
    run of mixed panels with a turnout's dressing and a siding stub, and renders it clean and under the weathering preview (the engine's shared
    layer as Blender shows it), on a photographic ground with the neutral colour look, from the macro, near and far cameras."""
    import json
    sys.path.insert(0, os.path.join(HERE, ".."))
    from weather import assets, preview
    lib.reset()
    root = wb.export_dir()
    loaded = {}

    def load(asset_id):
        if asset_id not in loaded:
            with open(os.path.join(root, "track", asset_id + ".json")) as f:
                side = json.load(f)
            ob = assets.import_glb(os.path.join(root, "track", asset_id + ".glb"), asset_id)
            if "wmask" in side:
                side["wmask"]["path"] = os.path.join(root, "track", side["wmask"]["file"])
                i = side["wmask"].get("texcoord", len(ob.data.uv_layers) - 1)
                if 0 <= i < len(ob.data.uv_layers):
                    ob.data.uv_layers[i].name = "wmask"
            ob.hide_render = ob.hide_viewport = True
            loaded[asset_id] = (ob, side)
        return loaded[asset_id]

    placed = []          # (object, sidecar)

    def put(asset_id, at=(0, 0, 0), rz=0.0, mirror=False):
        ob, side = load(asset_id)
        d = shapes.duplicate(ob, f"x_{asset_id}_{len(placed)}")
        d.hide_render = d.hide_viewport = False
        m = Matrix.Translation(Vector(at)) @ Matrix.Rotation(math.radians(rz), 4, "Z")
        if mirror:
            m = m @ Matrix.Scale(-1.0, 4, (1, 0, 0))
        d.matrix_world = m
        placed.append((d, side))
        return d

    order = ["a", "b", "a", "c", "b", "a", "b", "b", "c", "a", "b", "a"]
    for i, k in enumerate(order):
        put("track_panel_" + k, (0, 2.0 * i, 0))
    toe = 6.0 + 2.0 / 3.0                                   # midway between two timbers
    put("track_point_blades", (0, toe, 0))
    nose_y = toe + 4.6
    put("track_frog_26", (wb.GAUGE / 2, nose_y, 0), -13.0)
    put("track_check_rail_2m", (0, nose_y - 1.0, 0))
    have_siding = os.path.exists(os.path.join(root, "track", "track_panel_siding_2m.glb"))
    a26 = math.radians(26.0)
    for i in range(4):                                       # the diverging road: a siding leaving at 26 degrees, its left gauge line through the nose
        s0 = 1.3 + 2.0 * i
        put("track_panel_siding_2m" if have_siding else "track_panel_b",
            (wb.GAUGE / 2 + wb.GAUGE / 2 * math.cos(a26) + s0 * math.sin(a26), nose_y - wb.GAUGE / 2 * math.sin(a26) + s0 * math.cos(a26), -0.004), -26.0)
    bpy.context.view_layer.update()
    objs = [d for d, _ in placed]
    turn = 65.0
    m = rotate_all(objs, turn, (0, 12, 0))
    fig = figure(m @ Vector((-3.3, 5.6, 0)), turn + 150)
    ground = photo_ground()
    everything = objs + [fig, ground]
    shots = (("macro", "macro", m @ Vector((0.5, 8.6, 0.3))), ("near", "near", m @ Vector((0.7, 10.0, 0.3))), ("far", "far", m @ Vector((1.0, 12.0, 0.3))))
    clean_shots = shots[:2]          # the far frame only weathered: every GPU turn is shared with the other jobs
    kw = dict(figure=False, ground=False, samples=SAMPLES, look="None")
    for tag, shot, target in clean_shots:
        wb.gamecam(everything, wb.out(f"export_{tag}_1_clean.jpg"), shot=shot, target=target, **kw)
    for d, side in placed:
        try:
            preview.apply(d, age=float(side.get("age", 0.5)), damp=0.3, soot=0.5, category="track", mask=(side.get("wmask") or {}).get("path"), world=True)
        except Exception as e:  # noqa: BLE001
            log(f"weathering preview failed on {d.name}: {e!r}")
    for tag, shot, target in shots:
        wb.gamecam(everything, wb.out(f"export_{tag}_2_weathered.jpg"), shot=shot, target=target, **kw)
    log("review frames from the exported build rendered")


def main():
    if "shoot" in ONLY:
        review_exported()
        return
    if "restore" in ONLY:
        restore_and_preview()
        return
    if "propsonly" in kit.ARGS:
        # the lineside furniture does not need the track parts: build, export and render it alone (no family shot)
        lib.reset()
        kit.materials()
        import props
        props.run(sys.modules[__name__], {})
        log("build_all finished (props only)")
        return
    SKIP_EXPORT[0] = not want("plain")       # the later stages always need the plain parts (and their reference end colours), but not their export
    made = do_plain()
    SKIP_EXPORT[0] = False
    if want("review"):
        review_plain(made)
    if "sheets" in ONLY:
        log("critique sheet: track_panel_a")
        ob = made["a"][0]
        hide(ob, False)
        try:
            rig.critique_sheet([ob], wb.out("sheet", "track_panel_a_sheet.png"), "TRACK PANEL A", rubric=rig.RUBRICS["prop"], fast=FAST)
        except Exception as e:  # noqa: BLE001
            log(f"critique sheet failed: {e!r}")
        hide(ob)
    if want("junction") or want("variants") or want("props") or want("family") or "sheets" in ONLY:
        import stages
        stages.run(sys.modules[__name__], made)
    log("build_all finished; placeholders: " + (", ".join(kit.ATLAS.get("placeholders", [])) or "none"))


main()
