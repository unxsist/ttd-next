"""coach_4w_1850_a and coach_brake_4w_1850_a: the four-wheel carriages of the 1850s, from the compartment coach's bay kit
(coaches.py) on a short body with W-irons instead of bogies: three compartments, or one compartment and the guard's van.
Oil pot lamps on the roof, no gas, no continuous brake, no truss. Chocolate and cream, the company's crest.

    tools/buildpc/bl.sh <label> art/blender/rolling/coach_4w.py [-- --only=coach_4w_1850_a] [--noexport] [--noreport]
"""
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
for p in (os.path.join(HERE, ".."), HERE):
    if p not in sys.path:
        sys.path.insert(0, p)

import rs  # noqa: E402
import standards as S  # noqa: E402
import kit  # noqa: E402
import story  # noqa: E402
import steam_kit  # noqa: E402,F401  (its slots: m_paint_chocolate)
import coaches as CO  # noqa: E402

CO.L = 7.10
CO.BODY = 6.08
CO.YA, CO.YB = -CO.BODY / 2, CO.BODY / 2
CO.FOUR = 1.75                       # 3.50 m wheelbase
CO.D_W, CO.R_W = 1.0, 0.5
CO.EARLY = True
CO.C, CO.CR = "m_paint_chocolate", "m_paint_cream"
CO.LAYOUTS = {"coach_4w_1850_a": ["C", "C", "C"], "coach_brake_4w_1850_a": ["C", "G"]}
CO.AGE.update({"coach_4w_1850_a": 0.5, "coach_brake_4w_1850_a": 0.55})
WHEEL_ID = "coach_4w_1850_a_wheelset"
YEARS = (1850, 1895)


def main():
    args = kit.args()
    only = args.get("only")
    for variant in CO.LAYOUTS:
        if only and variant not in only.split(","):
            continue
        rs.init()
        body_objs, anchors = CO.body(variant)
        meshes = {WHEEL_ID: rs.finish([rs.wheelset(1.0, 10, WHEEL_ID, CO.NB)], WHEEL_ID)}
        entries = [{"mesh": WHEEL_ID, "kind": "wheelset", "at": [0, sy * CO.FOUR, 0.5], "radius": 0.5} for sy in (-1, 1)]
        if "noreport" not in args:
            kit.report(variant, body_objs, meshes, entries, budget=120000)
        CO.tell_story(body_objs, variant)
        story.oil_running_gear(meshes, 0.5)
        ob = rs.finish(body_objs, variant)
        note = ("Four-wheel compartment carriage of the 1850s (three compartments), from coaches.py's bay kit. Both carriages share ONE wheelset mesh (" + WHEEL_ID + "). "
                "Oil roof lamps, no gas, no continuous brake. Flat PBR factors per slot (material_params). left = -X, right = +X.")
        if "brake" in variant:
            note = note.replace("three compartments", "one compartment and the guard's van, the tail lamp at +Y (emit_tail)")
        exp = meshes if (variant == "coach_4w_1850_a" or only) else {}
        kit.export_vehicle(variant, ob, exp, entries, anchors, CO.L, note, axles=kit.axle_table(entries), dry="noexport" in args,
                           extra={"shared_part_meshes": [WHEEL_ID], "era": 1850, "years_on_sale": list(YEARS), "class_name": "Four-wheel carriage" + (", brake" if "brake" in variant else "")},
                           all_meshes=meshes, soot=kit.soot_roof(CO.Z_CANT), age=CO.AGE[variant], mask_size=1024)
        print(f"COACH {variant}: {len(ob.data.polygons)} tris", flush=True)
        for o_ in [ob] + list(meshes.values()):
            o_.hide_render = True


if __name__ == "__main__":
    main()
