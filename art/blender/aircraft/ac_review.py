"""Quality-pass review: every aircraft (or the ones named) built fresh, on an apron in low sun and in the air, from the game camera.

    tools/buildpc/bl.sh aircraft art/blender/aircraft/ac_review.py [--only=id,id] [--shots=line,near,top,air] [--samples=48] [--tag=before]
        [--fast]  (no occlusion bake: no GPU turn per mesh; for livery and shape reviews)
        [--pairs=1,2,4]  (company colour pairs of docs/art/colour.md section 5, one per aircraft in turn; default 1,2,4,6,10,12)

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


def build(aid, nostory=False):
    import ac_build
    import ac_export
    B = T.TYPES[aid](aid)
    body, parts = ac_build.assemble(B)
    ac_export.finish(B, body, parts, {"noexport": True, "ao": 16, "nostory": nostory})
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


PAIRS = {1: ("9E2A2B", "E6DCC4"), 2: ("1F2F55", "C9A03A"), 3: ("2E5A3F", "E3D7B5"), 4: ("1F6E72", "E8E6E0"), 5: ("2A4FA0", "B8302C"),
         6: ("D2662A", "4A3022"), 7: ("6B1F28", "B8BCBE"), 8: ("6F9FC7", "22304E"), 9: ("C99A2E", "1E1E1E"), 10: ("4E8A3A", "E8E6E0"),
         11: ("5C2D7E", "E8C230"), 12: ("E8E6E0", "C4282C")}      # docs/art/colour.md section 5
REVIEW_PAIRS = [1, 2, 4, 6, 10, 12]
TINTED = {"m_air_livery": 0, "m_air_livery_fabric": 0, "m_air_livery2": 1}


def pair_slots(k):
    """Per-company copies of the tinted slots (m_air_livery__k ...), registered so surf.dress dresses them."""
    import standards as S
    import surf
    out = {}
    for slot, which in TINTED.items():
        if slot not in S.MATERIALS:
            continue
        hx = PAIRS[k][which]
        col = S._srgb(int(hx[0:2], 16), int(hx[2:4], 16), int(hx[4:6], 16))
        name = f"{slot}__{k}"
        _, r, mt = S.MATERIALS[slot]
        S.MATERIALS[name] = (col, r, mt)
        if slot in surf.SURFACES:
            surf.SURFACES[name] = surf.SURFACES[slot]
        import rs
        rs.material(name)
        out[slot] = name
    return out


def place(objs, M, remap=None):
    out = []
    for src in objs:
        d = src.copy()
        if remap and src.type == "MESH" and any(m and m.name in remap for m in src.data.materials):
            d.data = src.data.copy()
            for i, m in enumerate(d.data.materials):
                if m and m.name in remap:
                    d.data.materials[i] = bpy.data.materials[remap[m.name]]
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
    K.init()
    ac_export.install_surfaces()
    if a.get("fast"):                # no occlusion bake (Cycles shades occlusion itself in these renders): no GPU turn per mesh
        import numpy as _np
        from lib import bake as _bake

        def _no_ao(ob, samples=64, name="Color", tint=(1.0, 1.0, 1.0), sway=0.0, **kw):
            me = ob.data
            if name in me.color_attributes:
                me.color_attributes.remove(me.color_attributes[name])
            col = me.color_attributes.new(name, "FLOAT_COLOR", "POINT")
            n = len(me.vertices)
            col.data.foreach_set("color", _np.tile(_np.array([*tint, sway], _np.float32), n))
            me.color_attributes.active_color = col
            me.color_attributes.render_color_index = list(me.color_attributes).index(col)
            return _np.ones(n, _np.float32)
        _bake.vertex_ao = _no_ao
    built = {}
    for aid in ids:
        B, objs, gear = build(aid, bool(a.get("nostory")))
        for o in objs:
            o.hide_render = True
        built[aid] = (B, objs, gear)
    pairs = [int(v) for v in a["pairs"].split(",")] if a.get("pairs") else REVIEW_PAIRS
    remaps = {aid: pair_slots(pairs[i % len(pairs)]) for i, aid in enumerate(ids)}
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
        line[aid] = (place(built[aid][1], Matrix.Translation((x, 0.0, 0.0)), remaps[aid]), Vector((x, 0.0, 0.0)), B)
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
            fo = place(fl, M, remaps[aid])
            wb.gamecam(fo, wb.out(f"rv_{tag}_air_{aid}.jpg"), shot=(max(L, B.info.get("span", 30)) * 2.6 / 0.267, 135.0, 6.0, 40.0),
                       target=(0.0, 4000.0, 140.0), samples=samples, ground=False, figure=False, sun_el=sun_el, res=(1600, 900))
            for o in fo:
                bpy.data.objects.remove(o, do_unlink=True)
            for o in all_line:
                o.hide_render = False
            apron.hide_render = False


if __name__ == "__main__":
    main()
