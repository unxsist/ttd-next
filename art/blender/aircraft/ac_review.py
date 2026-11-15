"""Quality-pass review: every aircraft (or the ones named) built fresh, on an apron in low sun and in the air, from the game camera.

    tools/buildpc/bl.sh aircraft art/blender/aircraft/ac_review.py [--only=id,id] [--shots=line,near,top,air] [--samples=48] [--tag=before]
        [--tint=r,g,b]  (the company colour, sRGB 0..255; default the game's teal 18,84,88)

Writes art/out/aircraft/rv_<tag>_<shot>[_<id>].jpg. Nothing is exported.
"""
import math
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
if HERE not in sys.path:
    sys.path.insert(0, HERE)

import bpy  # noqa: E402
from mathutils import Matrix, Vector  # noqa: E402

import ac_kit as K  # noqa: E402
import ac_types as T  # noqa: E402
from lib import shapes  # noqa: E402


def args():
    a = {}
    argv = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else []
    for s in argv:
        if s.startswith("--"):
            k, _, v = s[2:].partition("=")
            a[k] = v if v else True
    return a


def build(aid):
    import ac_build
    import ac_export
    B = T.TYPES[aid](aid)
    body, parts = ac_build.assemble(B)
    ac_export.finish(B, body, parts, {"noexport": True, "ao": 16})
    objs = [body] + [o for o, _, e in parts.values() if o and e["kind"] != "rotor_disc"]
    for o, _, e in parts.values():
        if "_review_copy" in e and e["kind"] != "rotor_disc":
            objs.append(bpy.data.objects[e["_review_copy"]])
    for o, _, e in parts.values():
        if o and e["kind"] == "rotor_disc":
            o.hide_render = True
    gear = {o.name for o, _, e in parts.values() if o and e["kind"] == "gear"}
    gear |= {e["_review_copy"] for o, _, e in parts.values() if "_review_copy" in e and e["kind"] == "gear"}
    return B, objs, gear


def place(objs, M):
    out = []
    for src in objs:
        d = src.copy()
        bpy.context.scene.collection.objects.link(d)
        d.matrix_world = M @ src.matrix_world
        d.hide_render = False
        out.append(d)
    return out


def main():
    from ttd import wb
    import surf
    import standards as S
    import ac_export
    a = args()
    ids = a["only"].split(",") if a.get("only") else list(T.TYPES)
    tag = a.get("tag", "rv")
    shots = a.get("shots", "line,near,top,air").split(",")
    samples = int(a.get("samples", 48))
    tint = [float(v) / 255.0 for v in a.get("tint", "18,84,88").split(",")]
    K.init()
    ac_export.install_surfaces()
    built = {}
    for aid in ids:
        B, objs, gear = build(aid)
        for o in objs:
            o.hide_render = True
        built[aid] = (B, objs, gear)
    S.MATERIALS["m_air_livery"] = (tuple(S._srgb(*(v * 255 for v in tint))), 0.36, 0.0)
    S.MATERIALS["m_air_livery_fabric"] = (tuple(S._srgb(*(v * 255 for v in tint))), 0.58, 0.0)
    surf.dress(True, True)
    ac_export.glass_opaque()
    bpy.context.scene.cycles.texture_limit_render = "1024"
    apron = ac_export.review_ground(False, size=900.0)
    meadow = ac_export.meadow_ground(3000.0)
    meadow.location = (0.0, 4000.0, -0.005)
    # the line-up on the apron: noses to -Y, side by side along X
    x = 0.0
    line = {}
    for aid in ids:
        B = built[aid][0]
        span = B.info.get("span", 30.0)
        x += span / 2
        line[aid] = (place(built[aid][1], Matrix.Translation((x, 0.0, 0.0))), Vector((x, 0.0, 0.0)), B)
        x += span / 2 + 6.0
    mid = Vector((x / 2, 0.0, 0.0))
    for o, _ in ((apron, 0), (meadow, 0)):
        pass
    apron.location = (mid.x, 0.0, -0.005)
    all_line = [o for v in line.values() for o in v[0]]
    sun_el = float(a.get("sun_el", 24.0))
    if "line" in shots:
        width = x + 20.0
        d = width / (36.0 / 135.0) * 0.95
        wb.gamecam(all_line, wb.out(f"rv_{tag}_line.jpg"), shot=(d, 135.0, 8.0, 40.0), target=(mid.x, 0.0, 2.0), samples=samples, ground=False,
                   figure=False, sun_el=sun_el, res=(2400, 1000))
    if "game" in shots:                 # the game's default zoom: about 400 m across the frame
        wb.gamecam(all_line, wb.out(f"rv_{tag}_game.jpg"), shot=(1500.0, 135.0, 16.0, 40.0), target=(mid.x, 0.0, 2.0), samples=samples, ground=False,
                   figure=False, sun_el=sun_el, res=(2400, 1000))
    for aid in ids:
        objs, c, B = line[aid]
        L = B.info["length"]
        if "near" in shots:
            wb.gamecam(objs, wb.out(f"rv_{tag}_near_{aid}.jpg"), shot=(L * 1.9, 85.0, 4.0, 28.0), target=(c.x, c.y - L * 0.05, B.info.get("height", 5) * 0.35),
                       samples=samples, ground=False, figure=False, sun_el=sun_el, res=(1600, 900))
        if "top" in shots:             # how the game sees it: from above at 40 degrees, the aircraft about a third of the frame
            wb.gamecam(objs, wb.out(f"rv_{tag}_top_{aid}.jpg"), shot=(max(L, B.info.get("span", 30)) * 3.0 / 0.267 / 2.2, 135.0, 8.0, 40.0),
                       target=(c.x, c.y, 1.5), samples=samples, ground=False, figure=False, sun_el=sun_el, res=(1600, 900))
        if "air" in shots:
            for o in all_line:
                o.hide_render = True
            apron.hide_render = True
            fl = [o for o in built[aid][1] if o.name not in built[aid][2]]
            M = Matrix.Translation((0.0, 4000.0, 140.0)) @ Matrix.Rotation(math.radians(30.0), 4, "Z") @ Matrix.Rotation(math.radians(12.0), 4, "Y")
            if B.pitch:
                pv = Vector(B.pitch_pivot)
                M = M @ Matrix.Translation(pv) @ Matrix.Rotation(math.radians(-B.pitch), 4, "X") @ Matrix.Translation(-pv)
            fo = place(fl, M)
            wb.gamecam(fo, wb.out(f"rv_{tag}_air_{aid}.jpg"), shot=(max(L, B.info.get("span", 30)) * 2.6 / 0.267, 135.0, 6.0, 40.0),
                       target=(0.0, 4000.0, 140.0), samples=samples, ground=False, figure=False, sun_el=sun_el, res=(1600, 900))
            for o in fo:
                bpy.data.objects.remove(o, do_unlink=True)
            for o in all_line:
                o.hide_render = False
            apron.hide_render = False


if __name__ == "__main__":
    main()
