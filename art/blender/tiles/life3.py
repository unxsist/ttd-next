"""People of the 1950s (step 4a, the notes of step 4a-third-age section 9: "people in the clothes of the 1950s"; contract in
the notes of step 4a). The same walking rig and material as the people of about 1900 (life.py: one static mesh
each, parts in UV0.x, rig `lf_human`, vertex colours), dressed fifty years on: short jackets and trilbies or bare
heads, a raincoat, a boiler suit, a knitted pullover; knee-length full skirts with cardigans, a swing coat with a
headscarf, a summer dress; a boy in shorts, a girl in a short dress. Plain, muted colours; one signature piece a figure
at most (no costume party).

Ids `lf_1955_<pool>_<letter>` (the plan's `person_1955_<pool>_<letter>`; the life importer takes `lf_*` only):
lf_1955_man_a..e, lf_1955_woman_a..d, lf_1955_child_a, _b (a child drawn at 0.68 by the game, as lf_child_*).
Pivot at the ground under the middle, front to +X.

Usage: tools/buildpc/bl.sh <label> art/blender/tiles/life3.py [review]
  -> C:\\ttd\\export-life\\tiles\\lf_1955_*.glb (+ sidecars; lf_rigs.json there already holds lf_human)
"""
import math
import os
import sys

sys.path.append(os.path.dirname(os.path.abspath(__file__)))
import common as C  # noqa: E402
import life as LF  # noqa: E402

if os.name == "nt":
    C.EXPORT = os.path.join(os.environ.get("LIFE3_EXPORT", r"C:\ttd\export-life"), "tiles")

lin = LF.lin
RIGID, LEG_L, LEG_R, ARM_L, ARM_R, SKIRT = LF.RIGID, LF.LEG_L, LF.LEG_R, LF.ARM_L, LF.ARM_R, LF.SKIRT
NYLON = (0.80, 0.64, 0.54)


def person(cl, sex="m", hat="none", coat_len=0.6, carry=None, skin=0, hem=0.46, shorts=False, sleeves=None, collar=None,
           belt=None):
    g = LF.LGeo()
    S = "lf_human"
    sk = lin(LF.SKIN[skin])
    coat = lin(cl["coat"])
    shoes = lin(cl.get("shoes", (0.12, 0.09, 0.07)))
    for s, part in ((1, LEG_L), (-1, LEG_R)):
        g.on(part)
        g.box((0.05, s * 0.09, 0.035), (0.25, 0.10, 0.07), S, col=shoes)
        if sex == "m" and not shorts:
            g.tube((0.0, s * 0.088, 0.92), (0.0, s * 0.095, 0.06), 0.074, 0.05, S, lin(cl["trousers"]), n=7)
        elif sex == "m":                                        # shorts over bare knees and grey socks
            g.tube((0.0, s * 0.088, 0.92), (0.0, s * 0.092, 0.62), 0.085, 0.075, S, lin(cl["trousers"]), n=7)
            g.tube((0.0, s * 0.092, 0.62), (0.0, s * 0.094, 0.30), 0.045, 0.04, S, sk, n=6)
            g.tube((0.0, s * 0.094, 0.30), (0.0, s * 0.095, 0.06), 0.044, 0.042, S, lin(cl.get("socks", (0.55, 0.55, 0.53))), n=6)
        else:                                                   # nylons to under the hem
            g.tube((0.0, s * 0.082, hem + 0.12), (0.0, s * 0.088, 0.06), 0.055, 0.04, S, lin(cl.get("stockings", NYLON)), n=6)
    g.on(RIGID)
    if sex == "m":
        hemz = 1.47 - coat_len
        rings = [(0.0, 0, hemz, 0.122, 0.178), (0.0, 0, 1.0, 0.114, 0.163), (0.0, 0, 1.18, 0.116, 0.172), (0.0, 0, 1.38, 0.114, 0.2),
                 (0.0, 0, 1.47, 0.07, 0.12)]
        rings = [r for r in rings if r[2] >= hemz - 1e-6]
        if hemz < 0.85:                                         # a raincoat's skirts sway with the stride
            g.on(SKIRT)
            g.loft([(0.0, 0, hemz, 0.145, 0.195), (0.0, 0, 0.98, 0.12, 0.166)], S, coat, n=8, cap1=False)
            g.on(RIGID)
            rings = [r for r in rings if r[2] >= 0.98]
        g.loft(rings, S, coat, n=8)
        if collar:                                              # shirt and tie at the open jacket
            g.box((0.112, 0, 1.33), (0.03, 0.08, 0.2), S, col=lin(collar[0]))
            g.box((0.122, 0, 1.30), (0.02, 0.025, 0.16), S, col=lin(collar[1]))
        if belt:
            g.tube((0, 0, 1.0), (0, 0, 1.04), 0.118, 0.118, S, lin(belt), n=8)
    else:
        g.on(SKIRT)                                             # a full skirt to the knee
        sc = lin(cl["skirt"])
        g.loft([(0.02, 0, hem, 0.21, 0.24), (0.01, 0, hem + 0.2, 0.17, 0.2), (0.0, 0, 0.82, 0.135, 0.17), (0.0, 0, 0.98, 0.112, 0.155)], S, sc,
               n=10, cap1=False)
        g.on(RIGID)
        g.loft([(0.0, 0, 0.96, 0.112, 0.15), (0.0, 0, 1.18, 0.118, 0.162), (0.0, 0, 1.37, 0.108, 0.19), (0.0, 0, 1.46, 0.07, 0.112)], S, coat, n=8)
        if belt:
            g.tube((0, 0, 0.97), (0, 0, 1.01), 0.116, 0.116, S, lin(belt), n=8)
        if collar:
            g.box((0.1, 0, 1.4), (0.03, 0.12, 0.05), S, col=lin(collar[0]))
    g.tube((0, 0, 1.45), (0, 0, 1.56), 0.048, 0.045, S, sk, n=6)
    g.ell((0.01, 0, 1.635), (0.098, 0.088, 0.112), S, sk, n=8, rings=5)
    hair = lin(cl.get("hair", (0.25, 0.17, 0.10)))
    if sex == "m":                                              # short back and sides, a parting
        g.ell((-0.02, 0, 1.675), (0.088, 0.09, 0.082), S, hair, n=8, rings=4)
    else:                                                       # short set curls, fuller at the back and sides
        g.ell((-0.03, 0, 1.665), (0.097, 0.1, 0.098), S, hair, n=8, rings=4)
        for s in (-1, 1):
            g.ell((-0.035, s * 0.075, 1.6), (0.05, 0.04, 0.05), S, hair, n=6, rings=3)
    hc = lin(cl.get("hat", (0.2, 0.18, 0.16)))
    if hat == "trilby":                                         # a pinched crown, a band, a short brim turned down at the front
        g.ell((-0.005, 0, 1.745), (0.1, 0.09, 0.062), S, hc, n=8, rings=4)
        g.tube((0, 0, 1.715), (0, 0, 1.745), 0.097, 0.092, S, lin(cl.get("band", (0.08, 0.08, 0.08))), n=8)
        g.tube((0.0, 0, 1.706), (0.0, 0, 1.716), 0.145, 0.145, S, hc, n=10)
        g.box((0.13, 0, 1.70), (0.05, 0.16, 0.012), S, col=hc)
    elif hat == "cap":
        g.ell((0.01, 0, 1.72), (0.115, 0.1, 0.045), S, hc, n=8, rings=4)
        g.box((0.11, 0, 1.705), (0.08, 0.14, 0.018), S, col=hc)
    elif hat == "scarf":                                        # a headscarf tied under the chin
        g.ell((-0.02, 0, 1.675), (0.108, 0.108, 0.105), S, hc, n=8, rings=4)
        g.ell((0.05, 0, 1.54), (0.03, 0.035, 0.025), S, hc, n=6, rings=3)
        g.box((-0.1, 0, 1.55), (0.04, 0.12, 0.12), S, col=hc)
    elif hat == "pillbox":
        g.tube((-0.02, 0, 1.73), (-0.02, 0, 1.79), 0.07, 0.07, S, hc, n=10)
    sl = lin(sleeves) if sleeves else coat
    for s, part in ((1, ARM_L), (-1, ARM_R)):
        g.on(part)
        g.tube((0.0, s * 0.19, 1.42), (0.0, s * 0.21, 1.12), 0.052, 0.048, S, sl, n=6)
        g.tube((0.0, s * 0.21, 1.12), (0.03, s * 0.22, 0.86), 0.048, 0.04, S, sl, n=6)
        g.ell((0.035, s * 0.224, 0.8), (0.035, 0.03, 0.05), S, sk, n=6, rings=3)
        if carry and carry[0] == s:
            kind, col = carry[1], lin(carry[2])
            if kind == "briefcase":
                g.box((0.04, s * 0.245, 0.64), (0.36, 0.08, 0.26), S, col=col)
                g.box((0.04, s * 0.245, 0.785), (0.1, 0.02, 0.03), S, col=col)
            elif kind == "handbag":
                g.box((0.05, s * 0.25, 0.68), (0.2, 0.08, 0.15), S, col=col)
                g.tube((0.0, s * 0.25, 0.755), (0.03, s * 0.235, 0.80), 0.008, 0.008, S, col, n=4)
                g.tube((0.1, s * 0.25, 0.755), (0.05, s * 0.235, 0.80), 0.008, 0.008, S, col, n=4)
            elif kind == "basket":
                g.box((0.05, s * 0.26, 0.68), (0.30, 0.2, 0.14), S, col=col)
                g.tube((-0.08, s * 0.26, 0.75), (0.17, s * 0.26, 0.75), 0.01, 0.01, S, col, n=4)
                g.box((0.05, s * 0.26, 0.76), (0.2, 0.14, 0.04), S, col=lin((0.42, 0.55, 0.3)))     # greens on top
            elif kind == "paper":
                g.box((0.05, s * 0.235, 0.86), (0.26, 0.03, 0.08), S, col=col)
    g.on(RIGID)
    return g


PEOPLE = {
    # men: a grey suit and a trilby; a navy sports jacket, bare-headed; a fawn raincoat, a trilby, a briefcase; a blue boiler
    # suit and a flat cap; a sage pullover over a shirt, with a newspaper
    "lf_1955_man_a": dict(cl=dict(coat=(0.40, 0.41, 0.42), trousers=(0.36, 0.37, 0.38), hat=(0.30, 0.26, 0.22)), hat="trilby", coat_len=0.6,
                          collar=((0.92, 0.91, 0.88), (0.45, 0.16, 0.16))),
    "lf_1955_man_b": dict(cl=dict(coat=(0.18, 0.22, 0.32), trousers=(0.62, 0.58, 0.48), hair=(0.32, 0.22, 0.12)), coat_len=0.58,
                          collar=((0.9, 0.9, 0.88), (0.25, 0.3, 0.42)), skin=1),
    "lf_1955_man_c": dict(cl=dict(coat=(0.68, 0.60, 0.46), trousers=(0.30, 0.30, 0.31), hat=(0.24, 0.24, 0.25)), hat="trilby", coat_len=0.92,
                          belt=(0.58, 0.50, 0.38), carry=(-1, "briefcase", (0.36, 0.22, 0.13)), skin=2),
    "lf_1955_man_d": dict(cl=dict(coat=(0.26, 0.34, 0.46), trousers=(0.26, 0.34, 0.46), hat=(0.30, 0.30, 0.30), shoes=(0.08, 0.07, 0.06)), hat="cap",
                          coat_len=0.6, belt=(0.22, 0.28, 0.38), skin=1),
    "lf_1955_man_e": dict(cl=dict(coat=(0.50, 0.54, 0.44), trousers=(0.38, 0.36, 0.33), hair=(0.5, 0.36, 0.2)), coat_len=0.52,
                          collar=((0.88, 0.88, 0.86), (0.88, 0.88, 0.86)), carry=(1, "paper", (0.86, 0.85, 0.80)), skin=2),
    # women: a dusty red full skirt and a cream cardigan; a teal swing coat, a headscarf and a basket; a pale blue summer
    # dress with a white belt and a handbag; a grey coat and a pillbox hat (the older lady)
    "lf_1955_woman_a": dict(sex="f", cl=dict(coat=(0.88, 0.84, 0.72), skirt=(0.58, 0.26, 0.24), hair=(0.36, 0.22, 0.12)), hem=0.44, skin=2),
    "lf_1955_woman_b": dict(sex="f", cl=dict(coat=(0.32, 0.48, 0.48), skirt=(0.32, 0.48, 0.48), hat=(0.86, 0.72, 0.42), hair=(0.22, 0.14, 0.09)),
                            hat="scarf", hem=0.4, collar=((0.28, 0.42, 0.42),), carry=(1, "basket", (0.55, 0.42, 0.25))),
    "lf_1955_woman_c": dict(sex="f", cl=dict(coat=(0.62, 0.72, 0.82), skirt=(0.62, 0.72, 0.82), hair=(0.62, 0.48, 0.28)), hem=0.46,
                            belt=(0.92, 0.91, 0.88), carry=(-1, "handbag", (0.9, 0.88, 0.84)), skin=2),
    "lf_1955_woman_d": dict(sex="f", cl=dict(coat=(0.44, 0.44, 0.45), skirt=(0.44, 0.44, 0.45), hat=(0.35, 0.18, 0.22), hair=(0.72, 0.70, 0.68)),
                            hat="pillbox", hem=0.34, collar=((0.36, 0.36, 0.37),), carry=(-1, "handbag", (0.14, 0.12, 0.11)), skin=0),
    # a boy in grey shorts and a red pullover; a girl in a yellow cotton dress and a white cardigan
    "lf_1955_child_a": dict(cl=dict(coat=(0.60, 0.26, 0.22), trousers=(0.42, 0.42, 0.43), hair=(0.55, 0.4, 0.22)), shorts=True, coat_len=0.5,
                            skin=2),
    "lf_1955_child_b": dict(sex="f", cl=dict(coat=(0.92, 0.90, 0.86), skirt=(0.86, 0.74, 0.38), hair=(0.62, 0.46, 0.24), stockings=(0.92, 0.9, 0.86)),
                            hem=0.5, skin=2),
}


def export_all():
    for pid, spec in PEOPLE.items():
        C.export_asset(person(**spec).to_object(pid), pid, {"origin": "the ground under the middle; front to +X", "rig": "lf_human", "age": 3,
                                                            "material": "lf_human: vertex colour; part in UV0.x (art/blender/tiles/life.py)"})
    print("LIFE3_EXPORT_OK", len(PEOPLE))


def review():
    import bpy
    C.review_world(sun_el=42.0, sun_az=150.0)
    bpy.ops.mesh.primitive_plane_add(size=60, location=(0, 0, 0))
    pl = bpy.context.active_object
    m = bpy.data.materials.new("ground")
    m.use_nodes = True
    m.node_tree.nodes["Principled BSDF"].inputs["Base Color"].default_value = (0.16, 0.2, 0.09, 1)
    pl.data.materials.append(m)
    # the 1950s in front, the people of 1900 behind them
    for row, (people, fn, y) in enumerate(((PEOPLE, person, 3.0), (LF.PEOPLE, LF.person, 5.2))):
        for i, (pid, spec) in enumerate(people.items()):
            ob = LF.pose(fn(**spec), "lf_human", 0.25 + 0.13 * i, 1.0).to_object(pid)
            ob.location = (-6.0 + i * 1.1, y, 0)
            if "child" in pid:
                ob.scale = (0.68,) * 3
    out = os.path.join(C.OUT, "age3")
    C.game_camera((-0.5, 3.8, 0.8), 14.0, tilt=28.0, yaw=-20.0, res=(1720, 720))
    C.render_still(os.path.join(out, "people3_lineup.jpg"), samples=32, label="s3-art")
    C.game_camera((-0.5, 3.6, 0.0), 40.0, tilt=58.0, yaw=-30.0, res=(1720, 720))
    C.render_still(os.path.join(out, "people3_far.jpg"), samples=24, label="s3-art")


if __name__ == "__main__":
    argv = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else []
    C.clear_scene()
    if "review" in argv:
        review()
    else:
        export_all()
