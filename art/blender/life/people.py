"""The people of Hollowbrook: specs for the parametric figure (figure.py) and the loop that builds, bakes, exports and
reviews them.   tools/buildpc/bl.sh life art/blender/life/people.py [--only=person_man_a,...] [--debug] [--noreview]"""
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from common import *  # noqa: E402,F401,F403
import common as C  # noqa: E402
import figure  # noqa: E402
import numpy as np  # noqa: E402

BACK = (0.6, 1.0, -0.2)

OUT_L, OUT_R = (1.0, 0.5, -0.2), (-1.0, 0.5, -0.2)


def lapbag(paint):
    def fn(F, J):
        c = (J["knees"][1] + J["knees"][-1]) / 2 + np.array([0.0, 0.17, 0.16])
        F.ell(c, (0.15, 0.10, 0.085), paint, cloth=0.004)
        F.cap(c + np.array([-0.07, 0, 0.07]), c + np.array([0.07, 0, 0.07]), 0.013, 0.013, "leather_dark")
    return fn


def reins(F, J):
    for sd in (1, -1):
        h = J["hands"][sd]
        F.cap(h, h + np.array([sd * 0.02, -0.55, -0.10]), 0.009, 0.009, "leather_dark")


WALK_M = dict(top="jacket", top_paint="tweed", waistcoat="tan", tie="bottle", lower_paint="brown", hat="flatcap", hat_paints=("tweed", "tweed", "red"),
              hair_paint="hair_brown", shoes="leather_dark")
WALK_F = dict(top="coat", top_paint="moss", shirt="cream", lower="skirt", lower_paint="mauve", waistband="leather_dark", hat="wide",
              hat_paints=("straw", "claret", "red"), hair="nape", hair_paint="hair_auburn", shoes="leather_dark", collar="cream", button_paint="brass",
              skirt_cfg=dict(r_hem=(0.27, 0.30), fold_amp=0.026), skin="skin_fair", show_shoes=True)


def walk_pose(i, carry_side):
    """Three poses of one stride: left foot forward, passing, right foot forward. The free arm swings against the legs."""
    lead = {1: 1, 2: 1, 3: -1}[i]
    ph = "passing" if i == 2 else "contact"
    sw = 0 if i == 2 else (24 if lead == carry_side else -20)     # the free arm (on the other side) goes forward with the leg on the carrying side
    free = ("fk", sw, 6, 14 + max(sw, 0) * 0.6, 3)
    held = ("fk", 2 - (4 if i == 1 else -3 if i == 3 else 0), 7, 8, 2)
    return dict(stance="walk", lead=lead, phase=ph, torso=(4.0, 0.0, (5.0 if i == 1 else -5.0 if i == 3 else 0.0)),
                **({"arm_l": held, "arm_r": free} if carry_side == 1 else {"arm_l": free, "arm_r": held}))


PEOPLE = [
    dict(id="person_man_a", sex="m", height=1.76, seed=11, about="a man in a charcoal three-piece suit and a bowler, one hand in his pocket",
         pose=dict(weight=1, head=(-14, 2, 0), arm_l=("ik", (0.185, -0.03, 0.90), BACK, "nohand"), arm_r=("fk", -4, 6, 14, 3)),
         outfit=dict(top="jacket", top_paint="charcoal", waistcoat="charcoal", tie="claret", lower_paint="charcoal", hat="bowler",
                     hat_paints=("black", "black", "red"), hair_paint="hair_dark", shoes="black")),
    dict(id="person_man_b", sex="m", height=1.71, seed=12, about="a working man in a brown tweed jacket, a tan waistcoat and a flat cap",
         pose=dict(weight=-1, head=(10, 0, 0), arm_l=("fk", 4, 7, 16, 3), arm_r=("fk", -6, 8, 10, 2), spread=0.02),
         outfit=dict(top="jacket", top_paint="tweed", waistcoat="tan", tie="red", lower_paint="khaki", hat="flatcap", hat_paints=("brown", "brown", "red"),
                     hair_paint="hair_brown", shoes="leather_dark", skin="skin_tan")),
    dict(id="person_man_c", sex="m", height=1.79, seed=13, about="a young man in a cream linen jacket and a straw boater, a parcel under his arm",
         pose=dict(weight=1, head=(16, -2, 0), arm_l=("fk", 8, 4, 78, 22), arm_r=("ik", (-0.20, -0.02, 0.90), (-0.6, 1.0, -0.2), "nohand"), step=0.10),
         outfit=dict(top="jacket", top_paint="cream", waistcoat="ochre", tie="deep_blue", lower_paint="tan", hat="boater", hat_paints=("straw", "navy", "red"),
                     hair_paint="hair_fair", shoes="leather", skin="skin_fair"),
         carry=[("parcel", 1, "sack")]),
    dict(id="person_woman_a", sex="f", height=1.64, seed=21, about="a woman in a long deep-blue skirt, a white blouse and a wide flowered hat, hands folded",
         pose=dict(weight=-1, head=(12, 3, 0), arm_l=("ik", (0.035, -0.150, 0.985), (1.0, 0.6, -0.4)), arm_r=("ik", (-0.025, -0.155, 0.975), (-1.0, 0.6, -0.4))),
         outfit=dict(top="blouse", top_paint="white", lower="skirt", lower_paint="deep_blue", waistband="navy", hat="wide", hat_paints=("straw", "navy", "rose"),
                     hair="nape", hair_paint="hair_auburn", collar="white", collar_h=0.04, skin="skin_fair")),
    dict(id="person_woman_b", sex="f", height=1.67, seed=22, about="a woman in a long claret coat and a small hat, a furled umbrella as a stick",
         pose=dict(weight=1, head=(-10, 0, 0), arm_l=("fk", 2, 6, 14, 3), arm_r=("fk", 16, 8, 26, 4)),
         outfit=dict(top="coat", top_paint="claret", shirt="white", lower="skirt", lower_paint="claret", underskirt="charcoal", hat="toque",
                     hat_paints=("claret", "black", "cream"), hair="nape", hair_paint="hair_dark", collar="white", button_paint="brass", gloves="cream",
                     top_cfg=dict(hem=0.99), skirt_cfg=dict(hem=0.20, r_hem=(0.265, 0.275), fold_amp=0.016, folds=8)),
         carry=[("umbrella", -1)]),
    dict(id="person_woman_c", sex="f", height=1.59, seed=23, about="a countrywoman in a grey-green dress, a white apron, a shawl and a bonnet, a basket on her arm",
         pose=dict(weight=-1, head=(-8, 4, 0), arm_l=("fk", 6, 5, 86, 10), arm_r=("fk", -2, 6, 12, 3)),
         outfit=dict(top="dress", top_paint="grey_green", lower="skirt", lower_paint="grey_green", apron="white", shawl="brick", hat="bonnet",
                     hat_paints=("cream", "cream", "cream"), hair="none", hat_z=1.70, skirt_cfg=dict(r_hem=(0.275, 0.285), fold_amp=0.022, folds=10)),
         carry=[("basket", 1, "red")]),
    dict(id="person_child_a", sex="f", height=1.26, head_k=1.19, seed=31, about="a girl of about eight in a blue dress with a white pinafore and a straw hat",
         pose=dict(weight=1, head=(8, -4, 0), arm_l=("ik", (0.03, -0.14, 0.95), (1.0, 0.6, -0.4)), arm_r=("ik", (-0.03, -0.145, 0.94), (-1.0, 0.6, -0.4)), step=0.04),
         outfit=dict(top="dress", top_paint="dusty_blue", bib="white", lower="dress_short", lower_paint="dusty_blue", legs_paint="charcoal", apron="white",
                     apron_hem=0.50, shoes="leather_dark", hat="strawhat", hat_paints=("straw", "red", "red"), hair="plaits", hair_paint="hair_fair",
                     skirt_cfg=dict(hem=0.46, r_hip=(0.19, 0.16), r_hem=(0.25, 0.25), fold_amp=0.014, folds=8, back=0.0), skin="skin_fair")),
    dict(id="person_porter_a", sex="m", height=1.73, seed=41, about="a railway porter in a waistcoat with rolled sleeves and a peaked cap, one hand on his sack truck",
         pose=dict(weight=1, head=(-6, 0, 0), arm_l=("ik", (0.215, 0.02, 1.0), (1.0, 0.7, 0.0), "nohand"), arm_r=("ik", (-0.40, -0.10, 1.06), (-0.6, 1.0, -0.4))),
         outfit=dict(top="waistcoat", top_paint="charcoal", shirt="cream", tie="red", sleeve="cream", rolled=True, lower_paint="charcoal", hat="peaked",
                     hat_paints=("charcoal", "black", "red"), hair_paint="hair_dark", shoes="black", button_paint="brass", skin="skin_tan"),
         carry=[("truck", -1)], tris=2950),
    dict(id="person_guard_a", sex="m", height=1.77, seed=42, about="a railway guard in a navy uniform with brass buttons, holding up a green flag",
         pose=dict(weight=-1, head=(6, -3, 0), arm_l=("fk", 2, 6, 10, 3), arm_r=("ik", (-0.33, -0.14, 1.63), (-1.0, 0.4, -0.6))),
         outfit=dict(top="uniform", top_paint="navy", lower_paint="navy", hat="peaked", hat_paints=("navy", "black", "red"), hair_paint="hair_brown",
                     shoes="black", button_paint="brass", collar="navy", cuff=None),
         carry=[("flag", -1)], tris=2950),
    dict(id="person_stationmaster_a", sex="m", height=1.75, seed=43, about="the stationmaster in a dark frock coat and a gold-banded cap, hands behind his back",
         pose=dict(weight=1, head=(-10, 0, 0), torso=(-1.0, 2.0, 0.0), arm_l=("ik", (0.05, 0.155, 0.97), (1.0, 0.5, 0.2), "nohand"),
                   arm_r=("ik", (-0.05, 0.16, 0.96), (-1.0, 0.5, 0.2), "nohand"), spread=0.02),
         outfit=dict(top="frock", top_paint="black", waistcoat="black", tie="black", lower_paint="charcoal", hat="peaked", hat_paints=("black", "ochre", "red"),
                     hair_paint="hair_grey", shoes="black", button_paint="brass")),
    dict(id="person_seated_a", sex="m", height=1.74, seed=51, about="a man in a flat cap sitting on a bench with a folded paper",
         pose=dict(stance="sit", seat_h=0.46, torso=(-3.0, 0.0, 0.0), head=(0, 14, 0), feet_out=0.40, ankles=(0.0, 0.06),
                   arm_l=("ik", (0.13, -0.27, 1.13), (1.0, 0.3, -0.6)), arm_r=("ik", (-0.13, -0.27, 1.13), (-1.0, 0.3, -0.6))),
         outfit=dict(top="jacket", top_paint="navy", waistcoat="grey", tie="ochre", lower_paint="khaki", hat="flatcap", hat_paints=("tweed", "tweed", "red"),
                     hair_paint="hair_brown", shoes="leather_dark"),
         carry=[("paper", 1)]),
    dict(id="person_seated_b", sex="f", height=1.62, seed=52, about="a woman in a mauve skirt sitting on a bench with a bag on her lap",
         pose=dict(stance="sit", seat_h=0.46, torso=(-2.0, 0.0, 0.0), head=(18, 0, 0), feet_out=0.36,
                   arm_l=("ik", (0.07, -0.20, 1.10), (1.0, 0.4, -0.5)), arm_r=("ik", (-0.07, -0.20, 1.10), (-1.0, 0.4, -0.5))),
         outfit=dict(top="blouse", top_paint="cream", yoke="white", lower="skirt", lower_paint="mauve", hat="toque", hat_paints=("mauve", "claret", "cream"),
                     hair="nape", hair_paint="hair_brown", collar="white", skirt_cfg=dict(hem=0.05)),
         extra_parts=[lapbag("leather")]),
    dict(id="person_driver_a", sex="m", height=1.72, seed=61, about="a carter in a waistcoat and flat cap, seated, hands forward on the reins",
         pose=dict(stance="sit", seat_h=0.46, torso=(6.0, 0.0, 0.0), head=(0, -4, 0), feet_out=0.36,
                   arm_l=("ik", (0.11, -0.36, 1.10), (1.0, 0.2, -0.8)), arm_r=("ik", (-0.11, -0.36, 1.09), (-1.0, 0.2, -0.8))),
         outfit=dict(top="waistcoat", top_paint="tan", shirt="white", tie="red", sleeve="white", rolled=True, lower_paint="brown", hat="flatcap",
                     hat_paints=("tweed", "tweed", "red"), hair_paint="hair_brown", shoes="leather_dark", skin="skin_tan"),
         extra_parts=[reins]),
]
for i in (1, 2, 3):
    PEOPLE.append(dict(id=f"person_walk_man_a_{i}", pose_set="person_walk_man_a", pose_index=i, sex="m", height=1.75, seed=71,
                       about="a man in tweed walking with a leather suitcase", pose=walk_pose(i, 1), outfit=WALK_M, carry=[("suitcase", 1, "leather")]))
for i in (1, 2, 3):
    PEOPLE.append(dict(id=f"person_walk_woman_a_{i}", pose_set="person_walk_woman_a", pose_index=i, sex="f", height=1.65, seed=72,
                       about="a woman in a green jacket and a long mauve skirt walking with a bag", pose=walk_pose(i, -1), outfit=WALK_F, carry=[("bag", -1, "leather")]))


def build(spec, review_it=True, debug=False):
    high, info = figure.build_person(spec)
    low = C.game_mesh(high, spec.get("tris", 2850), spec["id"])
    pose = spec.get("pose", {})
    seated = pose.get("stance") == "sit"
    extra = {"about": spec.get("about", ""), "height": round(info["height"], 3)}
    if spec.get("pose_set"):
        extra["pose_set"] = spec["pose_set"]
        extra["pose_index"] = spec["pose_index"]
    if seated:
        extra["seat_height"] = pose.get("seat_h", 0.46)
    notes = "Model-railway figure, one mesh, faces -Y, origin on the ground between the feet; soles sink 1.2 cm."
    if seated:
        notes = (f"Seated figure for a bench with its seat {extra['seat_height']} m above the ground: the origin is on the ground under the hips, "
                 "the feet reach forward (-Y). Place the origin seat_height below a seat anchor (a bench's seat_left, a vehicle's seat).")
    if spec.get("pose_set"):
        notes += f" Pose {spec['pose_index']} of the walking pose set '{spec['pose_set']}': the renderer swaps the meshes of a set in place."
    ob = C.finish(spec["id"], "life", low, [high], sculpt=True, tex=512, notes=notes, extra=extra, ground=False, plan_kind=None, wash=1.35, edge=0.65, weather=0.7, foot="none")
    if debug:
        C.rig.render_view([ob], C.wb.out("debug", spec["id"] + "_a.png"), az=205, el=12, res=900)
        C.rig.render_view([ob], C.wb.out("debug", spec["id"] + "_b.png"), az=100, el=12, res=900)
    if review_it:
        C.review([ob], spec["id"], figure=False)
    return ob


def main():
    C.guard_animated()          # the animated figures own these ids now (motion_all.py)
    C.reset()
    built = []
    for spec in PEOPLE:
        if not C.only(spec["id"]):
            continue
        ob = build(spec, review_it="noreview" not in C.ARGS, debug="debug" in C.ARGS)
        C.hide(ob)
        built.append(ob)
    C.write_summary()
    row = [o for o in built if "seated" not in o.name and "driver" not in o.name and not o.name.endswith(("_2", "_3"))]
    if len(row) > 3 and "noreview" not in C.ARGS:
        import random
        rng = random.Random(4)
        order = sorted(row, key=lambda o: rng.random())
        for i, o in enumerate(order):
            o.matrix_world = Matrix.Translation(((i - (len(order) - 1) / 2) * 0.95, rng.uniform(-0.25, 0.25), 0.0)) @ Matrix.Rotation(math.radians(rng.uniform(-30, 30)), 4, "Z")
            C.hide(o, False)
        bpy.context.view_layer.update()
        C.review(order, "people_lineup", figure=False, res=(1920, 1080), samples=96)


if __name__ == "__main__":
    main()
