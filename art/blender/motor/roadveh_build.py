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

from lib import shapes  # noqa: E402
import kit  # noqa: E402
import rs  # noqa: E402
import roadveh as R  # noqa: E402
import roadveh_cars as C  # noqa: E402
import rv_numbers  # noqa: E402

NOTES = ("Road vehicle for the ambient traffic (docs/art/asset-contract.md, 'Road vehicles'). Nose at -Y, origin at the middle of the body on the centre line, z = 0 where the tyres touch. "
         "Driving on the LEFT: the driver sits at -X, the kerb side (bus doors) is +X. Wheels are parts of kind 'wheel' (one mesh per family, outer face +X; a left wheel is turned 180 degrees "
         "about Z; front wheels steer). The body colour is the slot named in 'paint_slot' (near-white, tint it per vehicle). emit_head / emit_tail / emit_indicator are dark unless the engine "
         "lights them. COLOR_0 = occlusion times road film, spray behind the wheels and (older cars) rust at the arches; it must multiply base colour. ")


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
            if cargo:
                entries.append({"mesh": cargo[0], "kind": "cargo", "at": [0.0, 0.0, 0.0]})
                print(f"ROADVEH {v.id}: load part {cargo[0]} {shapes.tri_count(cargo[1])} tris")
            R.export(v.id, body, v.wheels, entries, anchors, info, notes, dry="noexport" in args, age=v.age, cargo=cargo)
            body.hide_render = True
    # the movement numbers and the palettes (rv_numbers.py) on every sidecar this run wrote
    import glob
    import json
    from ttd import wb
    for f in glob.glob(os.path.join(wb.export_dir(), "roadveh", "*.json")):
        d = json.load(open(f))
        if only and d.get("id") not in only:
            continue
        rv_numbers.extend(d)
        with open(f, "w", encoding="utf-8") as fh:
            json.dump(d, fh, indent=1)
    print("ROADVEH_BUILD OK")


main()
