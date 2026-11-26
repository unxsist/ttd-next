"""The colour-light signals of the third age (step 4a, the notes of step 4a-third-age sections 6 and 15; contract in
the notes of step 4a): every signal kind drawn as a colour light of about 1950, our own designs.

Post frame as the semaphores' (signals.py): the origin on the track's centre line at the formation, +X the direction of
travel governed, the post on the right at y = -2.60. A slim steel post on a concrete foot, a black lamp head on a
bracket towards the track with three lenses under hoods (red over yellow over green) on a backboard; the lenses face -X
(towards the oncoming driver) with their faces at x = -0.24, y = -2.15 (the game's lamp point), red at z 4.95, yellow
4.70, green 4.45. The kind marks are the semaphores': block a plain backboard; entry a yellow disc and band; exit a
blue board and band; combo both; path a wide round-topped white backboard; path one-way that and a red arrow vane.
The lit lamp is a separate glow mesh in place (as sg_lamp_*): sig_light_lamp_red, _yellow, _green.
Usage: bl.sh <label> art/blender/tiles/signals3.py [export] [review]
"""
import math
import os
import sys

import numpy as np

sys.path.append(os.path.dirname(os.path.abspath(__file__)))
import common as C  # noqa: E402
import signals as S  # noqa: E402

C.PALETTE.update({
    "sg3_post": ((0.62, 0.64, 0.64), 0.55, 0.05),       # the post: pale grey steel
    "sg_lamp_yellow": ((1.0, 0.72, 0.12), 0.4, 0.0),
})
PY = S.PY
HX, HY = -0.24, PY + 0.45          # the lenses' faces
LAMPS = {"red": 4.95, "yellow": 4.70, "green": 4.45}
FOOT = S.FOOT


def head(g, path=False):
    """The lamp head on its bracket: a backboard, the black case, three lenses with hoods."""
    hy = HY
    if path:                                    # a wide round-topped white backboard with a black rim
        r = 0.62
        pts = [(hy - r, 4.0), (hy + r, 4.0)] + [(hy + r * math.cos(a), 5.05 + r * math.sin(a)) for a in np.linspace(0, math.pi, 12)]
        for dx, slot, sc in ((0.02, "sg_black", 1.0), (0.0, "sg_white", 0.9)):
            q = [(HX + 0.12 - dx, hy + (y - hy) * sc, 4.0 + (z - 4.0) * sc + (0.04 if sc < 1 else 0.0)) for y, z in pts]
            S.face_out(g, q, slot, (-1, 0, 0))
            S.face_out(g, q, "sg_black", (1, 0, 0))
    else:                                       # a black backboard with a thin white border
        g.box((HX + 0.13, hy, 4.7), (0.03, 0.96, 1.4), "sg_white")              # second pass: larger, reads from afar
        g.box((HX + 0.115, hy, 4.7), (0.03, 0.86, 1.3), "sg_black")
    g.box((HX + 0.24, hy, 4.7), (0.2, 0.34, 0.9), "sg_black")                      # the case
    g.box((HX + 0.24, hy, 5.17), (0.24, 0.38, 0.04), "sg_black")
    for name, z in LAMPS.items():
        g.cylinder((HX - 0.0, hy, z), (HX + 0.14, hy, z), 0.1, "sg_lens", n=16)       # the dark glass (unlit)
        hood = [(HX - 0.2, hy - 0.12, z + 0.11), (HX - 0.2, hy + 0.12, z + 0.11), (HX + 0.14, hy + 0.13, z + 0.13), (HX + 0.14, hy - 0.13, z + 0.13)]
        S.face_out(g, hood, "sg_black", (0, 0, 1))
        S.face_out(g, hood, "sg_black", (0, 0, -1))
        for s in (-1, 1):
            q = [(HX - 0.2, hy + s * 0.12, z + 0.11), (HX + 0.14, hy + s * 0.13, z + 0.13), (HX + 0.14, hy + s * 0.13, z - 0.02), (HX - 0.05, hy + s * 0.12, z + 0.02)]
            S.face_out(g, q, "sg_black", (0, s, 0))
    g.box((HX + 0.32, (hy + PY) / 2, 4.7), (0.08, abs(hy - PY) + 0.12, 0.1), "sg_iron")          # the bracket to the post


def post(entry=False, exit_=False, path=False, oneway=False):
    g = C.Geo()
    S.foot(g, 0.7)
    g.cylinder((0, PY, 0.12), (0, PY, 5.6), 0.09, "sg3_post", n=12)
    for k, z in enumerate(np.arange(0.12, 1.2, 0.27)):                          # black and white bands at the foot
        g.cylinder((0, PY, z), (0, PY, z + 0.27), 0.095, "sg_black" if k % 2 == 0 else "sg_white", n=12, caps=False)
    g.cylinder((0, PY, 5.6), (0, PY, 5.66), 0.13, "sg_black", n=12)
    head(g, path=path)
    S.ladder(g, 0.12, 4.2, x=0.2, half=0.15)
    g.box((0.15, PY + 0.25, 4.0), (0.5, 0.5, 0.04), "sg_iron")                   # the lamp man's platform with a rail
    for dx in (-0.08, 0.38):
        S.rod(g, (dx, PY + 0.48, 4.02), (dx, PY + 0.48, 4.9), 0.012, "sg_iron")
    S.rod(g, (-0.08, PY + 0.48, 4.9), (0.38, PY + 0.48, 4.9), 0.012, "sg_iron")
    if exit_:
        g.cylinder((0, PY, 1.6), (0, PY, 2.0), 0.097, "sg_blue", n=12, caps=False)
        S.marker_board(g, 2.6)
    if entry:
        g.cylinder((0, PY, 3.0), (0, PY, 3.35), 0.097, "sg_yellow", n=12, caps=False)
        S.marker_disc(g, 3.7 if not exit_ else 3.75)
    if path:
        g.cylinder((0, PY, 1.2), (0, PY, 5.6), 0.1, "sg_cream", n=12, caps=False)
    if oneway:
        S.arrow_vane(g, 5.95)
    return g


def lamp(colour):
    g = C.Geo()
    z = LAMPS[colour]
    prof = [(0.0, HX - 0.08), (0.06, HX - 0.07), (0.09, HX - 0.04), (0.105, HX - 0.01), (0.105, HX + 0.01)]
    g.lathe(prof, f"sg_lamp_{colour}", axis="x", center=(0, HY, z), n=16, smooth=True)
    # second pass: a small lit pip on the case's top in the aspect's colour, so the aspect reads from above and behind
    g.lathe([(0.0, 5.32), (0.07, 5.3), (0.11, 5.25), (0.12, 5.19)], f"sg_lamp_{colour}", axis="z", center=(HX + 0.24, HY, 0), n=14, smooth=True)
    return g


ASSETS = {
    "sig_light_block": lambda: post(),
    "sig_light_entry": lambda: post(entry=True),
    "sig_light_exit": lambda: post(exit_=True),
    "sig_light_combo": lambda: post(entry=True, exit_=True),
    "sig_light_path": lambda: post(path=True),
    "sig_light_path_oneway": lambda: post(path=True, oneway=True),
    "sig_light_lamp_red": lambda: lamp("red"),
    "sig_light_lamp_yellow": lambda: lamp("yellow"),
    "sig_light_lamp_green": lambda: lamp("green"),
}


def export_all():
    for name, fn in ASSETS.items():
        meta = {"origin": "post frame (as sg_*_post): track centre line on the formation, +X the direction of travel governed; post at y = %.2f" % PY,
                "lamps": {k: [HX, HY, z] for k, z in LAMPS.items()}}
        if "_lamp_" in name:
            meta["note"] = "in place in the post frame: draw at the post's transform while that aspect shows (emissive slot sg_lamp_<colour>)"
        C.export_asset(fn().to_object(name), name, meta)


def review():
    import bpy
    import review as R
    C.clear_scene()
    R.ground(-2, -2, 6, 3, lambda px, py: 0)
    R.place(R.layout([[(x, 0.5) for x in range(-2, 4)]], lambda px, py: 0))
    names = ["sig_light_block", "sig_light_entry", "sig_light_exit", "sig_light_combo", "sig_light_path", "sig_light_path_oneway"]
    lit = ["sig_light_lamp_red", "sig_light_lamp_green", "sig_light_lamp_yellow", "sig_light_lamp_red", "sig_light_lamp_green", "sig_light_lamp_red"]
    for i, (n, l) in enumerate(zip(names, lit)):
        for nm in (n, l):
            ob = ASSETS[nm]().to_object(nm + str(i))
            ob.location = (-8.0 + i * 8.0, 8.0, 0.0)
    C.review_world()
    out = os.path.join(C.OUT, "age3")
    for name, tgt, w, yaw in (("signals3_close", (12.0, 5.5, 3.0), 50.0, -150.0), ("signals3_12", (12.0, 6.0, 2.0), 12 * 16.0, -150.0)):
        C.game_camera(tgt, w, yaw=yaw)
        C.render_still(os.path.join(out, name + ".jpg"), samples=40, label="s3-art")


if __name__ == "__main__":
    argv = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else []
    C.clear_scene()
    if not argv or "export" in argv:
        export_all()
    if "review" in argv:
        review()
