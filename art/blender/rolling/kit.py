"""What every vehicle script in this folder does after building: pose the moving parts, run the geometry report, export
through wb.export_asset with a complete sidecar, and render the review shots on a piece of plain track.

Nothing here is exported except through export_vehicle(); the track bed and the posed copies are review scaffolding.
"""
import math
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
for p in (os.path.join(HERE, ".."), HERE):
    if p not in sys.path:
        sys.path.insert(0, p)

import bpy  # noqa: E402
import numpy as np  # noqa: E402
from mathutils import Matrix, Vector  # noqa: E402

from lib import report as lib_report, shapes  # noqa: E402
from ttd import wb  # noqa: E402
import rs  # noqa: E402
import standards as S  # noqa: E402
import story  # noqa: E402

CATEGORY = "rolling"
GROUND_Z = -S.RAIL_TOP_ABOVE_GROUND


def args():
    a = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else []
    out = {}
    for x in a:
        x = x.lstrip("-")
        k, _, v = x.partition("=")
        out[k] = v or "1"
    return out


# ---------------------------------------------------------------- kinematics (the same formulas the sidecar notes give)

def pin_offset(r, a_deg):
    a = math.radians(a_deg)
    return r * math.sin(a), -r * math.cos(a)


def pose(meshes, entries, angle_deg=0.0, origin=(0, 0, 0), yaw_deg=0.0, bogie_yaw=None):
    """Copies of the moving parts, placed for wheel angle `angle_deg` on a vehicle standing at `origin` with heading yaw.
    bogie_yaw: {bogie mesh id or index: degrees} extra yaw of each bogie relative to the body."""
    out = []
    base = Matrix.Translation(Vector(origin)) @ Matrix.Rotation(math.radians(yaw_deg), 4, "Z")
    nb = 0
    ref = next((e["radius"] for e in entries if e["kind"] == "wheelset" and "crank_radius" in e), None)

    def put(mid, M, tag):
        d = shapes.duplicate(meshes[mid], f"{mid}_{tag}_{len(out)}")
        d["part"] = mid
        d.hide_render = False
        d.data.transform(base @ M)
        d.data.update()
        out.append(d)

    for e in entries:
        at = Vector(e["at"])
        k = e["kind"]
        if k == "wheelset":
            a = angle_deg if ("crank_radius" in e or not ref) else angle_deg * ref / e["radius"]
            put(e["mesh"], Matrix.Translation(at) @ Matrix.Rotation(math.radians(a), 4, "X"), "ws")
        elif k == "bogie":
            by = 0.0
            if bogie_yaw:
                by = bogie_yaw.get(nb, bogie_yaw.get(e["mesh"], 0.0))
            nb += 1
            B = Matrix.Translation(at) @ Matrix.Rotation(math.radians(by), 4, "Z")
            put(e["mesh"], B, "bogie")
            for w in e.get("parts", []):
                r = w.get("radius", 0.5)
                a = angle_deg * (ref / r) if ref else angle_deg   # smaller wheels turn faster: angle = distance / radius
                put(w["mesh"], B @ Matrix.Translation(Vector(w["at"])) @ Matrix.Rotation(math.radians(a), 4, "X"), "bws")
        elif k == "cargo":          # a visible load: same origin as the body, shown when the vehicle carries something
            put(e["mesh"], Matrix.Translation(at), "cargo")
        elif k == "coupling_rod":
            dy, dz = pin_offset(e["crank_radius"], angle_deg + e["phase_deg"])
            put(e["mesh"], Matrix.Translation(at + Vector((0, dy, e["crank_radius"] + dz))), "cr")
        elif k in ("crosshead", "connecting_rod"):
            r = e["crank_radius"]
            Lr = e.get("rod_length", e.get("length"))
            a = math.radians(angle_deg + e["phase_deg"])
            slide = r * math.sin(a) + Lr - math.sqrt(Lr * Lr - (r * math.cos(a)) ** 2)
            M = Matrix.Translation(at + Vector((0, slide, 0)))
            if k == "connecting_rod":
                M = M @ Matrix.Rotation(math.asin(-r * math.cos(a) / Lr), 4, "X")
            put(e["mesh"], M, k)
    return out


def axle_table(entries, extra=None):
    """Every axle and bogie pivot along the vehicle, for the simulation: y positions relative to the vehicle origin."""
    axles, pivots = [], []
    for e in entries:
        if e["kind"] == "wheelset":
            axles.append({"y": round(e["at"][1], 4), "radius": e["radius"], "on": "body", "mesh": e["mesh"], "driven": "crank_radius" in e})
        elif e["kind"] == "bogie":
            pivots.append({"y": round(e["at"][1], 4), "mesh": e["mesh"], "wheelbase": e.get("wheelbase")})
            for w in e.get("parts", []):
                axles.append({"y": round(e["at"][1] + w["at"][1], 4), "radius": w["radius"], "on": e["mesh"], "mesh": w["mesh"], "driven": False})
    axles.sort(key=lambda a: a["y"])
    out = {"axles": axles, "bogie_pivots": pivots}
    ys = [a["y"] for a in axles if a["on"] == "body"] + [p["y"] for p in pivots]
    if ys:
        out["rigid_span"] = round(max(ys) - min(ys), 4)   # between the outer axles carried by the body, or bogie pivots
    if extra:
        out.update(extra)
    return out


# ---------------------------------------------------------------- the geometry report

def report(asset_id, body_objs, meshes, entries, budget=80000, angle_deg=0.0, expect=None):
    """lib.report on the assembled vehicle. Every part is planned automatically from what was built (so the bbox check
    only covers the parts listed in `expect`: {part: (center, size)}); what matters here are the checks that need no
    plan: floating parts, loose pieces, open edges, coplanar faces, the triangle budget.
    Vehicles are turned and plated metal, so raw cylinders and prisms are allowed and flat shading is deliberate."""
    posed = pose(meshes, entries, angle_deg)
    parts = {}
    for o in list(body_objs) + posed:
        parts.setdefault(o.get("part") or o.name.split(".")[0], []).append(o)
    plan = {"asset": asset_id, "budget_tris": budget, "ground": {"sink_min": 0.0, "sink_max": 0.06}, "thresholds": {"primitive_share_max": 1.0, "faceted_share_max": 1.0, "mirror_min": 0.0}, "parts": []}
    for name in parts:
        p = {"name": name, "islands": [1, 99999], "allow_primitive": True, "flat_ok": True}
        if expect and name in expect:
            p["center"], p["size"] = [list(v) for v in expect[name]]
            p["tol"] = 0.08
        plan["parts"].append(p)
    rep = lib_report.check(parts, plan, out=wb.out(asset_id, f"{asset_id}_report.json"), verbose=True)
    print(f"REPORT {asset_id}: {'PASS' if rep['pass'] else 'FAIL ' + str(rep['failed'])}")
    for o in posed:
        shapes.remove(o)
    return rep


# ---------------------------------------------------------------- weathering: baked occlusion and an airbrush of soot

def _others_hidden(keep):
    state = []
    for o in bpy.data.objects:
        if o.type == "MESH" and o not in keep:
            state.append((o, o.hide_render))
            o.hide_render = True
    return state


def _restore(state):
    for o, h in state:
        try:
            o.hide_render = h
        except ReferenceError:
            pass


def soot_from(y_source, z_min=2.3, reach=2.6, amount=0.38, ahead=0.5):
    """Soot for an engine: it settles on upward faces above z_min, thickest behind the chimney at y_source, thinning aft."""
    def fn(P, N):
        up = np.clip(N[:, 2], 0.0, 1.0) ** 1.3
        dy = P[:, 1] - y_source
        fall = np.where(dy > -ahead, 0.30 + 0.70 * np.exp(-np.clip(dy, 0.0, None) / reach), 0.0)
        return amount * up * np.clip((P[:, 2] - z_min) / 0.4, 0.0, 1.0) * fall
    return fn


def soot_roof(z_min=3.2, amount=0.20, width=0.75):
    """Soot for a roof: a soft band along the centre line, where the smoke of the engine ahead rolls over."""
    def fn(P, N):
        return amount * np.clip(N[:, 2], 0.0, 1.0) ** 2 * np.clip((P[:, 2] - z_min) / 0.2, 0.0, 1.0) * np.exp(-(P[:, 0] / width) ** 2)
    return fn


def weather(body, meshes, entries, soot=None, strength=0.55, floor=0.55, samples=32, angle_deg=0.0):
    """Writes the "Color" vertex attribute of the body and of every part mesh: RGB = baked ambient occlusion (the body's
    with the parts in place around it, each part's on its own, because parts turn) times the soot airbrush; A = 0 (rigid:
    the contract keeps A for foliage sway). Grey only: it carries no hue, so the livery colours stay exactly the slot's."""
    from lib import bake
    for ob in meshes.values():     # parts: self-occlusion only, milder
        st = _others_hidden([ob])
        ob.hide_render = False
        bake.vertex_ao(ob, samples=samples, name="Color", ground=False, strength=strength * 0.8, floor=0.6)
        _restore(st)
        story.bake_into_colour(ob)
    posed = pose(meshes, entries, angle_deg)
    st = _others_hidden([body] + posed)
    ao = bake.vertex_ao(body, samples=samples, name="Color", ground=False, strength=strength, floor=floor)
    _restore(st)
    for o in posed:
        shapes.remove(o)
    me = body.data
    n = len(me.vertices)
    tone = np.zeros(n, np.float32)
    if "tone" in me.attributes:          # per-piece shade (rs.set_tone): boards of different ages
        me.attributes["tone"].data.foreach_get("value", tone)
    if soot is not None or tone.any():
        P = shapes.verts_of(body)
        N = np.empty(n * 3, np.float32)
        me.vertex_normals.foreach_get("vector", N)
        k = (1.0 - np.clip(soot(P, N.reshape(-1, 3)), 0.0, 0.6) if soot is not None else np.ones(n)) * (1.0 - np.clip(tone, 0.0, 0.5))
        col = np.empty(n * 4, np.float32)
        ca = me.color_attributes["Color"]
        ca.data.foreach_get("color", col)
        col = col.reshape(-1, 4)
        col[:, :3] *= k[:, None].astype(np.float32)
        ca.data.foreach_set("color", col.ravel())
        me.update()
    story.bake_into_colour(body)
    return ao


# ---------------------------------------------------------------- export

def _material_params(objs):
    out = {}
    for o in objs:
        for m in o.data.materials:
            if m and m.name in S.MATERIALS:
                col, rough, metal = S.MATERIALS[m.name]
                out[m.name] = {"base_color_linear": list(col), "roughness": rough, "metallic": metal}
    return out


def part_kinds(entries, out=None):
    """{mesh id: kind} of every moving part, nested ones included."""
    out = {} if out is None else out
    for e in entries:
        out[e["mesh"]] = e["kind"]
        part_kinds(e.get("parts", []), out)
    return out


def export_vehicle(*args, **kw):
    """export_vehicle_() inside one GPU turn (lib.gpulock.turn, 15 November): every bake of the vehicle (occlusion, masks) in
    one child Blender under the lock taken once, instead of a wait at the shared lock for each of them."""
    try:
        from lib import gpulock
        turn = gpulock.turn
    except Exception:  # noqa: BLE001
        turn = None
    if turn is None or kw.get("dry"):
        return export_vehicle_(*args, **kw)
    with turn(label=f"(export {args[0] if args else ''})"):
        return export_vehicle_(*args, **kw)


def export_vehicle_(asset_id, body, meshes, entries, anchors, length, notes, axles=None, dry=False, extra=None, all_meshes=None, soot=None, weathered=True, age=None,
                    story=None, mask_size=None, mask_ground_z=-0.17):
    """Exports the body and every moving part, each as its own .glb with a sidecar; the body's sidecar lists the parts.
    meshes: the part meshes to export now; all_meshes: every mesh the entries refer to (when some were exported with a sibling).
    age: the suggested weathering age for the sidecar. story: fn(body, meshes) called after the occlusion bake, to write
    the authored stains into the vertex colours (story.py)."""
    import surf
    export_now = meshes
    meshes = all_meshes or meshes
    vc = "NONE"
    if weathered:
        weather(body, meshes, entries, soot)
        if story is not None:
            story(body, meshes)
        vc = "ACTIVE"
        notes = notes.replace("No textures, no vertex colours", "No textures").replace("no textures, no vertex colours", "no textures").replace(", no vertex colours", "") + (
            " COLOR_0 (linear, grey only) = baked ambient occlusion times a soot airbrush; multiply base colour by its RGB; its A is 0 and is not opacity.")
    mp = _material_params([body] + list(meshes.values()))
    used = {}

    def count(es):
        for e in es:
            used[e["mesh"]] = used.get(e["mesh"], 0) + 1
            count(e.get("parts", []))
    count(entries)
    drawn = shapes.tri_count(body) + sum(shapes.tri_count(meshes[m]) * n for m, n in used.items())
    info = {"length_over_couplers": length, "tris_all_parts_drawn": int(drawn), "material_params": mp, "standards": {"buffer_z": S.BUFFER_Z, "buffer_x": S.BUFFER_X, "coupler_z": S.COUPLER_Z, "gauge": S.GAUGE}}
    if axles:
        info.update(axles)
    if extra:
        info.update(extra)
    print(f"{asset_id}: body {shapes.tri_count(body)} tris, {len(meshes)} part meshes, {drawn} tris with every part drawn")
    if age is not None:
        info["age"] = age
    info["surfaces"] = surf.table([m.name for m in body.data.materials if m])
    if dry:
        surf.dress(True, weathered)
        return info
    kinds = part_kinds(entries)
    for mid, ob in export_now.items():
        px = {"part_of": asset_id, "surfaces": surf.table([m.name for m in ob.data.materials if m])}
        if age is not None:
            px["age"] = age
        wb.export_asset(ob, mid, CATEGORY, ground=False, notes=f"moving part of {asset_id}; its origin is its pivot", extra=px, vertex_color=vc, part_kind=kinds.get(mid))
    wmask = None
    if mask_size and os.environ.get("TTD_WMASK") != "0":
        # the shared export bakes a 1024 mask (about 45 px/m on an engine: the streaks are 2 cm blocks at the macro camera).
        # Hero bodies get the same bake at 2048, written the way wb.export_asset writes it.
        from weather import masks
        try:
            wm = masks.bake(body, asset_id, os.path.join(wb.export_dir(), CATEGORY), size=mask_size, ground_z=mask_ground_z)
        except Exception as e:  # noqa: BLE001  (the build PC short of memory: the shared export's own 1024 mask instead)
            print(f"WMASK {mask_size} FAILED for {asset_id}: {type(e).__name__}: {e}; falling back to the shared export's mask")
            wm = None
        if wm:
            wm.pop("path", None)
            info["wmask"] = wm
            wmask = False
    side = wb.export_asset(body, asset_id, CATEGORY, length=length, parts=entries, anchors=anchors, ground=False, notes=notes, extra=info, vertex_color=vc, wmask=wmask,
                           wmask_ground_z=("auto" if mask_ground_z == -0.17 else mask_ground_z))
    surf.dress(True, weathered)      # from here on (review renders) the materials show their surfaces and the vertex colour, as the game will
    return side


# ---------------------------------------------------------------- review scaffolding: a piece of plain track

def _mat(name, col, rough=0.9, metal=0.0):
    m = bpy.data.materials.get(name)
    if m:
        return m
    m = bpy.data.materials.new(name)
    m.use_nodes = True
    b = m.node_tree.nodes.get("Principled BSDF")
    b.inputs["Base Color"].default_value = (*col, 1)
    b.inputs["Roughness"].default_value = rough
    b.inputs["Metallic"].default_value = metal
    return m


def track_bed(path, name="_track"):
    """Plain ballasted track along a ground path [(x, y)] (rail top at z = 0): review scaffolding, never exported.
    Returns the list of objects."""
    P = [np.array(p, np.float64) for p in path]
    pts3 = [(p[0], p[1], 0.0) for p in P]
    objs = []
    ballast = _mat("_rv_ballast", (0.23, 0.20, 0.17), 0.95)
    sleeper = _mat("_rv_sleeper", (0.10, 0.065, 0.045), 0.85)
    rail = _mat("_rv_rail", (0.33, 0.30, 0.28), 0.38, 1.0)
    z_s = -0.165   # sleeper top
    sec = [(-2.05, GROUND_Z - 0.02), (2.05, GROUND_Z - 0.02), (1.45, z_s - 0.03), (-1.45, z_s - 0.03)]
    b = shapes.sweep(sec, pts3, name=name + "_ballast", up=(0, 0, 1))
    b.data.materials.clear()
    b.data.materials.append(ballast)
    b.data.shade_flat()
    objs.append(b)
    for sx in (-1, 1):
        x = sx * S.TREAD_X
        rsec = [(x - 0.06, z_s), (x + 0.06, z_s), (x + 0.06, z_s + 0.02), (x + 0.012, z_s + 0.04), (x + 0.012, -0.045), (x + 0.035, -0.035), (x + 0.035, -0.004), (x + 0.028, 0.0), (x - 0.028, 0.0),
                (x - 0.035, -0.004), (x - 0.035, -0.035), (x - 0.012, -0.045), (x - 0.012, z_s + 0.04), (x - 0.06, z_s + 0.02)]
        r = shapes.sweep(rsec, pts3, name=name + "_rail", up=(0, 0, 1))
        r.data.materials.clear()
        r.data.materials.append(rail)
        objs.append(r)
    # sleepers every 0.65 m
    seg = [np.linalg.norm(P[i + 1] - P[i]) for i in range(len(P) - 1)]
    total = sum(seg)
    n = int(total / 0.65)
    verts, faces = [], []
    hw, hl, th = 1.30, 0.125, 0.14
    d = 0.325
    i = 0
    acc = 0.0
    for k in range(n):
        while i < len(seg) - 1 and d > acc + seg[i]:
            acc += seg[i]
            i += 1
        t = (d - acc) / seg[i]
        c = P[i] * (1 - t) + P[i + 1] * t
        tan = (P[i + 1] - P[i]) / seg[i]
        nor = np.array([tan[1], -tan[0]])
        base = len(verts)
        for sz in (z_s - th, z_s):
            for a, b_ in ((-1, -1), (1, -1), (1, 1), (-1, 1)):
                q = c + nor * a * hw + tan * b_ * hl
                verts.append((q[0], q[1], sz))
        faces += [tuple(base + j for j in f) for f in ((4, 5, 6, 7), (0, 3, 2, 1), (0, 1, 5, 4), (1, 2, 6, 5), (2, 3, 7, 6), (3, 0, 4, 7))]
        d += 0.65
    s = shapes.from_arrays(name + "_sleepers", verts, faces, smooth=False)
    s.data.materials.append(sleeper)
    objs.append(s)
    return objs


def straight_track(length, margin=4.0):
    return track_bed([(0.0, -length / 2 - margin), (0.0, length / 2 + margin)])


def to_review_jpg(path):
    return path


VIEWS = {"front": {"az": 180.0, "el": 0.0, "index": 0}, "side": {"az": 90.0, "el": 0.0, "index": 1}, "three_quarter": {"az": 130.0, "el": 20.0, "index": 2}}
RUBRIC = ["BIG SHAPES: does the side silhouette alone say what it is (chimney, dome, cab / roof, windows / planks)?", "Do the wheels, buffers and couplings sit at the standard heights and on the rails?",
          "Is the livery read at 150 m: big colour areas, one accent?", "DETAIL: does every edge have a bevel that catches the sun; no faceted curves?",
          "Is the lining crisp and continuous, with rounded corners?", "Is there a story (soot, wear, a load, a lamp) or is it CG-clean?"]


def review(asset_id, scene_objs, args, shots=("far", "near"), length=10.0, az=228.0, macro_target=None, near_target=None, hide=None, track=None, tag="", sun_az=246.0, rep=None,
           concept=None):
    """Game-camera renders of an assembled vehicle on plain track. The camera stands south-west of it (the game's default
    camera looks north, so this is the -X side seen three-quarter from the front) under the game's west-south-west sun,
    which rakes across from the left and lights the side."""
    want = args.get("shots")
    if want:
        shots = tuple(s for s in want.split(",") if s in wb.SHOTS)
    if "norender" in args:
        return
    if args.get("render-only") and asset_id not in args["render-only"].split(","):
        return
    for o in (hide or []):
        o.hide_render = True
    if track is None:
        track = straight_track(length)
    samples = int(args.get("samples", 72))
    res = tuple(int(v) for v in args.get("res", "1920x1080").split("x"))
    for shot in shots:
        target = None
        if shot == "macro" and macro_target is not None:
            target = macro_target
        if shot == "near" and near_target is not None:
            target = near_target
        path = wb.out(asset_id, f"{asset_id}{tag}_{shot}.jpg")
        wb.gamecam(scene_objs, path, shot=shot, az=az, sun_az=sun_az, target=target, ground_z=GROUND_Z, samples=samples, res=res)
    # the critique sheet comes last: the rig swaps materials for its own previews
    if "sheet" in args and (not args.get("sheet-for") or asset_id in args["sheet-for"].split(",")):
        from lib import rig
        for o in track:
            o.hide_render = True
        rig.critique_sheet(scene_objs, wb.out(asset_id, f"{asset_id}_sheet.png"), asset_id.upper(), concept=concept if (concept and os.path.exists(concept)) else None, views=VIEWS, report=rep,
                           rubric=RUBRIC, fast=args.get("sheet") == "fast")
