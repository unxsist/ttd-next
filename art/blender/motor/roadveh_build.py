"""Builds and exports the road vehicles of one era (or all) to %TTD_EXPORT%/roadveh, sidecars to art/export/roadveh.

    tools/buildpc/bl.sh motor art/blender/motor/roadveh_build.py [-- --era=1965] [--only=car_1965_a,bus_1965_dd_a] [--noexport]
"""
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
for p in (os.path.join(HERE, ".."), HERE):
    if p not in sys.path:
        sys.path.insert(0, p)
_ROLLING = os.path.join(HERE, "..", "rolling")     # the rolling stock kit (rs, kit, fit, story, standards, surf): appended, never first
if _ROLLING not in sys.path:
    sys.path.append(_ROLLING)

import bpy  # noqa: E402
from lib import shapes  # noqa: E402
import kit  # noqa: E402
import rs  # noqa: E402
import roadveh as R  # noqa: E402
import roadveh_cars as C  # noqa: E402
try:
    import rv_rigid  # noqa: E402,F401  (registers its sets)
except Exception:  # noqa: BLE001  a broken new builder must not stop the others
    import traceback
    traceback.print_exc()
try:
    import rv_bus  # noqa: E402,F401  (registers its sets)
except Exception:  # noqa: BLE001  a broken new builder must not stop the others
    import traceback
    traceback.print_exc()
try:
    import rv_future  # noqa: E402,F401  (registers its sets)
except Exception:  # noqa: BLE001
    import traceback
    traceback.print_exc()
try:
    import rv_horse  # noqa: E402,F401  (registers its sets)
except Exception:  # noqa: BLE001
    import traceback
    traceback.print_exc()
try:
    import rv_car  # noqa: E402,F401  (registers its sets)
except Exception:  # noqa: BLE001  a broken new builder must not stop the others
    import traceback
    traceback.print_exc()
try:
    import rv_sets  # noqa: E402,F401  (combined sets: after every builder module)
except Exception:  # noqa: BLE001
    import traceback
    traceback.print_exc()
import rv_numbers  # noqa: E402
import rv_lorry as RL  # noqa: E402

NOTES = ("Road vehicle for the ambient traffic (docs/art/asset-contract.md, 'Road vehicles'). Nose at -Y, origin at the middle of the body on the centre line, z = 0 where the tyres touch. "
         "Driving on the LEFT: the driver sits at -X, the kerb side (bus doors) is +X. Wheels are parts of kind 'wheel' (one mesh per family, outer face +X; a left wheel is turned 180 degrees "
         "about Z; front wheels steer). The body colour is the slot named in 'paint_slot' (near-white, tint it per vehicle). emit_head / emit_tail / emit_indicator are dark unless the engine "
         "lights them. COLOR_0 = occlusion times road film, spray behind the wheels and (older cars) rust at the arches; it must multiply base colour. ")


T0 = __import__("time").time() - 2.0
_PV = {}


def _preview(v, body, cargos, args):
    """Renders the exported vehicle (body, posed wheels, its first load) from a few views into TTD_OUT/local (rv_local's rig)."""
    import rv_local
    if "scene" not in _PV:
        _PV["scene"] = rv_local.scene(int(args.get("samples", 16)), tuple(int(x) for x in args.get("res", "900x520").split("x")))
        rv_local.game_glass()
        for o in _PV["scene"][0].objects:
            if o.name.startswith(("_asphalt", "Plane")):
                _PV.setdefault("ground", []).append(o)
    sc, cam = _PV["scene"]
    hidden = [o for o in sc.objects if not o.hide_render and o.type == "MESH"]
    for o in hidden:                     # everything else of the set (unjoined parts of vehicles not yet exported) out of the shot
        o.hide_render = True
    for o in _PV.get("ground", []):
        o.hide_render = False
    wheels = R.pose_wheels(v.wheels, v.entries)
    objs = [body] + wheels + ([cargos[-1][1]] if cargos else [])
    for o in objs:
        o.hide_render = False
    rv_local.tint(objs, abs(hash(v.id)) % 6)
    out = os.path.abspath(os.path.join(os.environ.get("TTD_OUT", "/tmp"), "local"))
    os.makedirs(out, exist_ok=True)
    from lib import gpulock
    with gpulock.turn(label=f"preview {v.id}"):
        rv_local.shoot(sc, cam, v.id, objs, args["views"].split(","), out)
    for o in objs:
        o.hide_render = True
    for w in wheels:
        shapes.remove(w)
    for o in _PV.get("ground", []):
        o.hide_render = True
    for o in hidden:
        if o.name in bpy.data.objects:
            o.hide_render = False


def main():
    args = kit.args()
    eras = [args["era"]] if args.get("era") else list(C.SETS)
    only = set(args["only"].split(",")) if args.get("only") else None
    for era in eras:
        rs.init()
        C._wheels.clear()
        built = C.SETS[era]()
        for v in built:
            if only and v.id not in only:
                for o in v.objs:
                    o.hide_render = True
                continue
            load_objs = [o for o in v.objs if o.get("part") == "load"]     # a visible load: its own part (kind cargo) the engine hides when empty
            body_objs = [o for o in v.objs if o.get("part") != "load"]
            cargo = (v.id + "_load", rs.finish(load_objs, v.id + "_load")) if load_objs else None
            cargos = [cargo] if cargo else []
            for key, objs in getattr(v, "loads", {}).items():               # cargo bodies: one load per cargo kind (coal or ore in a tipper)
                cargos.append((f"{v.id}_load_{key}", rs.finish(objs, f"{v.id}_load_{key}"), RL.LOADS[key]))
            body = rs.finish(body_objs, v.id)
            lo, hi = shapes.bounds([body])
            info = dict(v.info)
            info["width"] = round(hi.x - lo.x, 3)
            info["length"] = round(hi.y - lo.y, 3)
            info["paint_slot"] = next((m.name for m in body.data.materials if m and m.name in ("m_car_paint", "m_bus_paint", "m_lorry_paint")), None)
            tris = shapes.tri_count(body) + sum(shapes.tri_count(v.wheels[e["mesh"]]) for e in v.entries)
            info["tris_all_parts_drawn"] = int(tris)
            print(f"ROADVEH {v.id}: body {shapes.tri_count(body)} tris, {tris} with wheels, {info['length']} x {info['width']} x {info['height']} m")
            notes = NOTES + getattr(v, "notes_extra", "")
            entries, anchors = list(v.entries), dict(v.anchors)
            bed = getattr(v, "bed", None)
            if bed:                         # the load floor: centre anchor and its size, for loads the engine places
                x0, x1, y0, y1, zb = bed
                anchors["bed"] = (round((x0 + x1) / 2, 4), round((y0 + y1) / 2, 4), round(zb, 4))
                info["bed_length"], info["bed_width"] = round(y1 - y0, 3), round(x1 - x0, 3)
            for c in cargos:
                e = {"mesh": c[0], "kind": "cargo", "at": [0.0, 0.0, 0.0]}
                if len(c) > 2:
                    e["cargo"] = list(c[2])           # the cargo ids this load is shown for (none: any)
                entries.append(e)
                print(f"ROADVEH {v.id}: load part {c[0]} {shapes.tri_count(c[1])} tris")
            if args.get("views"):                          # the shape check in the same run, before the bakes touch anything
                _preview(v, body, cargos, args)
            from lib import gpulock
            with gpulock.turn(label=f"roadveh {v.id}"):      # one wait at the GPU for the vehicle's bakes and masks, not one per bake
                R.export(v.id, body, v.wheels, entries, anchors, info, notes, dry="noexport" in args, age=v.age, cargo=cargos)
            import rv_livery as livery
            livery.attach(v)
            for lv in getattr(v, "liveries", []):          # signwriting and fleet names (2d's art) as parts of kind livery
                from ttd import wb
                sid = f"{v.id}_sign_{lv['name']}"
                ob = livery.plate(sid, lv["png"], lv["places"], lv["size"], slot="m_sign_" + lv["name"], ellipse=lv.get("ellipse"))
                if "noexport" not in args:
                    wb.export_asset(ob, sid, "roadveh", ground=False, notes=f"signwriting of {v.id} (kind livery, group {lv['group']}): same origin as the body",
                                    extra={"part_of": v.id, "group": lv["group"]}, vertex_color="NONE", part_kind="livery", wmask=False)
                e = {"mesh": sid, "kind": "livery", "group": lv["group"], "at": [0.0, 0.0, 0.0], "weight": lv.get("weight", 1.0)}
                if lv.get("optional"):
                    e["optional"] = True
                entries.append(e)
                ob.hide_render = True
            if getattr(v, "liveries", []) and "noexport" not in args:     # the body's sidecar again, now listing its signs
                import json
                from ttd import wb
                f = os.path.join(wb.export_dir(), "roadveh", v.id + ".json")
                d = json.load(open(f))
                d["parts"] = d.get("parts", []) + [e for e in entries if e.get("kind") == "livery"]
                with open(f, "w", encoding="utf-8", newline="\n") as fh:
                    json.dump(d, fh, indent=1)
            body.hide_render = True
    # the movement numbers and the palettes (rv_numbers.py) on every sidecar this run wrote
    import glob
    import json
    from ttd import wb
    for f in glob.glob(os.path.join(wb.export_dir(), "roadveh", "*.json")):
        if os.path.getmtime(f) < T0:              # only the sidecars this run wrote (others are someone else's or older)
            continue
        d = json.load(open(f))
        rv_numbers.extend(d)
        with open(f, "w", encoding="utf-8", newline="\n") as fh:
            json.dump(d, fh, indent=1)
    print("ROADVEH_BUILD OK")


main()
