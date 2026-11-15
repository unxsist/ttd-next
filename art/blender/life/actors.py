"""The animated people of Hollowbrook (docs/art/asset-contract.md, "Animated life"): each is sculpted in a bind pose by
figure.py, skinned by rig.py, moved by motion.py and exported with its vertex-animation textures.

    tools/buildpc/bl.sh life art/blender/life/actors.py --noreview [--only=person_man_a,...] [--strips] [--notex]

--strips  also renders, per figure, one frame with posed copies of every clip side by side (art/out/life/strips/<id>.jpg):
          the walk in profile, the standing clips facing the camera. That is how a movement is judged here.
--notex   skips the texture bakes (a grey figure): for working on movement without queueing for the GPU.
"""
import math
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import numpy as np  # noqa: E402
import bpy  # noqa: E402
import common as C  # noqa: E402
from common import shapes, wb  # noqa: E402
import figure  # noqa: E402
import cloth  # noqa: E402
import motion  # noqa: E402
import rig  # noqa: E402
import stage  # noqa: E402

if "notex" in C.ARGS:      # a movement test must not land in the export folder the importer reads
    os.environ["TTD_EXPORT"] = os.path.join(os.getcwd(), "work", "notex_export")
KEEP = {}          # asset id -> (object, [(clip name, frames array, facing)]) for the strips


def clip(name, n, make, loop=True, stride=None, face=False, slide=True, before=None, dense=False, **more):
    """One clip of a spec: make(H, stride) -> poses. stride: metres per loop for a standard adult (scaled to the figure), None for clips that stay put.
    face: shown facing the camera in the strip. slide: False for clips whose feet are not on the ground (swimming), so they are not measured.
    dense: the strip shows the clip's first ten frames one after the other instead of ten moments spread over it (a wingbeat of three frames)."""
    return dict(name=name, n=n, make=make, loop=loop, stride=stride, face=face, slide=slide, before=before, dense=dense, more=more)


def vat_lods(ob, aid, out_dir, lods):
    """Smaller meshes of an animated figure for the distance (perf-gpu, 2026-11-15: a person is about 11 px tall at the default camera).
    Each is the finished game mesh decimated, its `vat` layer pointing at the columns of the full mesh (the nearest vertex of the rest pose),
    so it plays the same textures; its first UV layer is the full mesh's, so it uses the same material and texture.
    Writes <id>_lod<n>.glb (no images: the importer gives it LOD0's material). Returns the sidecar entries."""
    from lib import export as lexport
    from lib import sdf as lsdf
    me = ob.data
    full = shapes.verts_of(ob).astype(np.float64)
    nv = len(full)
    entries = []
    made = []
    for n_, (tris, screen) in enumerate(lods, 1):
        d = shapes.duplicate(ob, f"{aid}_lod{n_}")
        if "vat" in d.data.uv_layers:
            d.data.uv_layers.remove(d.data.uv_layers["vat"])
        lsdf.decimate(d, tris)
        V = shapes.verts_of(d).astype(np.float64)
        near = np.empty(len(V), np.int64)
        for i0 in range(0, len(V), 256):
            dd = ((V[i0:i0 + 256, None, :] - full[None, :, :]) ** 2).sum(-1)
            near[i0:i0 + 256] = dd.argmin(1)
        dm = d.data
        li = np.empty(len(dm.loops), np.int32)
        dm.loops.foreach_get("vertex_index", li)
        first = dm.uv_layers.active
        layer = dm.uv_layers.new(name="vat", do_init=False)
        uvd = np.stack([(near[li] + 0.5) / nv, np.full(len(li), 0.5)], 1).astype(np.float32)
        layer.data.foreach_set("uv", uvd.ravel()) if not hasattr(layer, "uv") else layer.uv.foreach_set("vector", uvd.ravel())
        if first is not None:
            dm.uv_layers.active = first
            first.active_render = True
        dm.update()
        name = f"{aid}_lod{n_}.glb"
        lexport.export_glb([d], os.path.join(out_dir, name), images="NONE")
        t = shapes.tri_count(d)
        entries.append({"mesh": name, "tris": int(t), "screen_size": screen})
        print(f"LIFE lod {aid} lod{n_}: {t} tris, {len(V)} verts", flush=True)
        made.append(d)
    if "lodset" in C.ARGS:      # all three in one file, named <id>_LOD0/1/2, for an importer that combines LODs by name (integrator, 15 November)
        base = shapes.duplicate(ob, f"{aid}_LOD0")
        for i_, d in enumerate(made, 1):
            d.name = f"{aid}_LOD{i_}"
        lexport.export_glb([base] + made, os.path.join(out_dir, f"{aid}_lodset.glb"))
        shapes.remove(base)
    for d in made:
        shapes.remove(d)
    return entries


LODS = ((520, 0.04), (150, 0.012))     # (triangles, the screen size below which it is drawn)


def animate(aid, high, F, R, bones, clips, feet, *, tris=2900, k=1.0, notes="", extra=None, pinned=(), smooth=4, category="life", tex=512,
            wash=0.28, weather=0.6, foot="none", sole_h=0.045, soft_floor=0.008, after=None, shape=None, keep=(), cage=None, lods=None):
    """Finishes one animated asset: game mesh, textures, skin weights, every clip baked to the vertex textures, the export with its vat block.
      F       the field the figure was sculpted from (parts tagged with bones)
      R       the rig: R.solve(pose) -> bone transforms, R.reach_err
      clips   [clip(...)]
      feet    skin names of the parts that stand on the ground (their lowest vertices are checked for sliding and kept rigid)
      pinned  further skin names whose vertices are never smoothed (rigid things: a trolley, a wheel)
      wash    how much of the first pass's painter's wash is left (it darkened every flat and left convex forms bright: a bust or an apron over a
              hip came out as a pale patch on a grey garment). 0.28: only real creases keep a little shade
      keep    bone names whose parts get about twice the mesh density of the rest, out of the same triangle count
      shape   fn(P, clip, ctx) -> P, called on the skinned frames before anything follows through (cloth.skirt for a figure in a skirt)
      after   fn(P, clip, ctx) -> P: the last word on a clip's frames (cloth that is pushed by the legs, a fishing line); ctx has V, owner, F, R,
              the solved bone transforms of every frame ("T") and the soft tags
    Parts tagged soft (hair, cloth) follow through: cloth.follow."""
    if keep:            # the bones whose parts keep more of the mesh (a head, the hands): the same triangle count, spent where the eye goes

        def kept(Vh):
            own = F.owner_at(F.to_field(Vh))
            names = np.array([p_["skin"] if isinstance(p_["skin"], str) else "" for p_ in F.parts], dtype=object)
            return np.isin(names[own], list(keep)).astype(np.float32)
        low = C.game_mesh(high, tris, aid, keep=kept)
    else:
        low = C.game_mesh(high, tris, aid)

    def ready(ob):
        def pin(V, owner):
            sk = [F.parts[o]["skin"] for o in owner]
            sole = np.array([isinstance(s_, str) and s_ in feet for s_ in sk]) & (V[:, 2] < sole_h * k)
            rigid = np.array([isinstance(s_, str) and s_ in pinned for s_ in sk])
            return sole | rigid
        W, owner = rig.weights(F, ob, bones, smooth_passes=smooth, pin=pin)
        V = shapes.verts_of(ob)
        S, G, LAY = cloth.softness(F, V, owner)
        soles_ = {f_: soles(F, V, owner, f_) for f_ in feet}
        out, kept = [], []
        for c in clips:
            R.reach_err = 0.0
            st = c["stride"] * k if c["stride"] is not None else None        # strides are written for a standard animal
            poses = c["make"](R, st)
            T = [R.solve(p) for p in poses]
            P = rig.skin(V, W, T, bones)
            ctx = {"V": V, "W": W, "owner": owner, "F": F, "R": R, "T": T, "poses": poses, "soft": S, "group": G, "layer": LAY, "k": k, "stride": st, "bones": bones}
            for hook in (shape, c.get("before")):
                if hook:
                    P = hook(P, c, ctx)
            if (S > 1e-3).any():
                P = cloth.follow(P, S, G, loop=c["loop"], travel=None if st is None else np.array([0.0, -st * rig.FPS / len(P), 0.0]), floor=soft_floor * k)
            if after is not None:
                P = after(P, c, ctx)
            entry = {"name": c["name"], "frames": P, "loop": c["loop"]}
            if st is not None:
                entry["stride_m"] = round(float(st), 4)
                entry["speed_mps"] = round(float(st) * rig.FPS / len(P), 3)
            if c["loop"] and c.get("slide", True):
                sl = [rig.foot_slide(P, v, st or 0.0) for v in soles_.values() if len(v)]
                if sl:
                    entry["foot_slide_cm_per_frame"] = {"max": round(max(s_[0] for s_ in sl), 3), "mean": round(max(s_[1] for s_ in sl), 3)}
            if R.reach_err > 2e-3:
                entry["leg_overreach_m"] = round(R.reach_err, 4)
            entry.update(c["more"])
            out.append(entry)
            kept.append((c["name"], P, c["face"], c.get("dense", False)))
            print(f"LIFE clip {aid} {c['name']}: {len(P)} frames, stride {st}, slide {entry.get('foot_slide_cm_per_frame')}, overreach {R.reach_err:.4f}")
        block = rig.write_vat(ob, out, os.path.join(wb.export_dir(), category), aid)
        if lods and category == "life":
            block["lods"] = vat_lods(ob, aid, os.path.join(wb.export_dir(), category), lods)
        if "turn" in C.ARGS:            # the rest mesh turned round in ten steps: for judging a sculpt from every side
            rest = np.asarray(kept[0][1][0], np.float64)
            kept.append(("turn", np.stack([rest @ rig.rz(36.0 * i).T for i in range(10)]).astype(np.float32), False, False))
        KEEP[aid] = (ob, kept)
        return {"vat": block}

    notes = notes or ("Animated (vertex animation): one mesh, faces -Y, origin on the ground. The .glb is frame 0 of the first clip; the clips are in "
                      "<id>_vat_pos.exr / <id>_vat_nrm.png, laid out as the sidecar's vat block says. Locomotion plays on the spot: move the instance by stride_m per loop.")
    if "notex" in C.ARGS:
        low.data.materials.clear()
        low.data.materials.append(C.simple_material("m_" + aid, (0.5, 0.5, 0.5), 0.8))
        more = ready(low)
        side = wb.export_asset(low, aid, category, notes=notes, ground=False, strict=False, extra={**(extra or {}), **more})
        C.SUMMARY[aid] = {"id": aid, "tris": side["tris"], "problems": side["problems"]}
        shapes.remove(high)
        return low
    return C.finish(aid, category, low, [high], sculpt=True, tex=tex, notes=notes, extra=extra, ground=False, wash=wash, edge=0.0, weather=weather, foot=foot,
                    on_ready=ready, cage=cage)


def soles(F, V, owner, skin_name, tol=0.014):
    m = np.array([F.parts[o]["skin"] == skin_name for o in owner])
    if not m.any():
        return np.zeros(0, np.int64)
    z = V[:, 2]
    return np.flatnonzero(m & (z < z[m].min() + tol))


def build(spec):
    aid = spec["id"]
    sp = dict(spec)
    sp["pose"] = spec.get("bind", {"stance": "bind"})          # seated figures are bound as they sit
    high, info = figure.build_person(sp)
    extra_bones = list(spec.get("bones", ()))
    H = motion.Human(info["joints"], extra_bones)
    H.info = info
    extra = {"about": spec.get("about", ""), "height": round(info["height"], 3)}
    if sp["pose"].get("stance") == "sit":
        extra["seat_height"] = sp["pose"].get("seat_h", 0.46)
    extra.update(spec.get("extra", {}))
    hooks = [cloth.skirt] + list(spec.get("shape", ()))            # cloth.skirt does nothing for a figure without a hanging skirt

    def shape(P, c, ctx):
        for h in hooks:
            P = h(P, c, ctx)
        return P
    return animate(aid, high, info["field"], H, figure.HUMAN_BONES + extra_bones, spec["clips"], ("foot_l", "foot_r"), tris=spec.get("tris", 2900), k=H.k,
                   extra=extra, pinned=extra_bones, smooth=spec.get("smooth", 4), wash=spec.get("wash", 0.28), weather=spec.get("weather", 0.6),
                   notes=spec.get("notes", ""), shape=shape, after=spec.get("after"), keep=spec.get("keep", ("head", "hand_l", "hand_r")), cage=0.03,
                   lods=spec.get("lods"))


def strips(ids, per_row=10, spacing=0.95, rows=5.0, side=False, tall=1.8, far=True, portrait=False):
    """One frame per figure: a row of posed copies per clip, seen from the side through a long lens, on the review stage (real grass, evening sun).
    Walks in profile; clips marked `face` are turned to the camera. side=True shows every row in profile (animals). tall: the subject's height,
    which sizes the frame. far: also the same rows from the game camera (<id>_far.jpg), which is where the game shows them. portrait: also
    one figure from three metres, hat to mid-thigh (<id>_face.jpg): the nearest a player's camera comes, for judging a face and the hands."""
    for aid in ids:
        if aid not in KEEP:
            continue
        ob, kept = KEEP[aid]
        C.hide([o for o, _ in KEEP.values()])
        made = []
        for r, (name, P, face, dense) in enumerate(kept):
            n = len(P)
            picks = [i % n for i in range(per_row)] if dense else [int(round(i * n / per_row)) % n for i in range(per_row)]
            made += rig.strip_objects(ob, P, picks, spacing, origin=(r * rows, 0.0, 0.0), along=(0, -1, 0), yaw=(-90.0 if (face and not side) else 0.0))
        C.hide(ob)
        bpy.context.view_layer.update()
        nr = len(kept)
        span = spacing * (per_row - 1)
        try:
            width = span + 1.55 * tall                           # metres across the frame
            height = 1.56 * tall + (nr - 1) * rows * 0.345       # and up it: the rows stand `rows` apart in depth, seen from 20 degrees up
            centre = ((nr - 1) * rows / 2, -span / 2, 0.44 * tall)
            stage.shoot(made, wb.out("strips", aid + ".jpg"), (width * 135.0 / 36.0, 135.0, 8.0, 20.0), centre, az=270.0, res=(2560, int(2560 * height / width)),
                        samples=40, sun=stage.CLOSE)
            if far:
                stage.shoot(made, wb.out("strips", aid + "_far.jpg"), "far", centre, az=225.0, res=(1920, 1080), samples=32)
        except Exception:  # noqa: BLE001
            import traceback
            traceback.print_exc()
        for o in made:
            shapes.remove(o)
        if portrait:
            name, P, face, dense = kept[0]
            one = rig.strip_objects(ob, P, [0], 1.0, origin=(0.0, 0.0, 0.0), along=(0, -1, 0), yaw=-90.0 + 28.0)        # a little turned, as a portrait is
            C.hide(ob)
            bpy.context.view_layer.update()
            try:
                stage.shoot(one, wb.out("strips", aid + "_face.jpg"), (3.3, 85.0, 5.6, 6.0), (0.0, 0.0, 0.615 * tall), az=270.0, res=(1300, 1300), samples=64,
                            sun=dict(sun_az=232.0, sun_el=24.0))
            except Exception:  # noqa: BLE001
                import traceback
                traceback.print_exc()
            for o in one:
                shapes.remove(o)


# ---------------------------------------------------------------- the cast

import gear  # noqa: E402
import motion2 as m2  # noqa: E402
import people  # noqa: E402

OLD = {p["id"]: p for p in people.PEOPLE}


def fit(aid, **over):
    """The outfit of a first-pass figure, with changes."""
    o = dict(OLD[aid]["outfit"])
    o.update(over)
    return o


def steady(sd, **kw):
    """An arm that carries something: it hangs and barely swings."""
    return lambda H: (lambda u: H.arm_down(sd, flex=kw.get("flex", 2.0) + 3.0 * math.sin(2 * math.pi * u + sd), abduct=kw.get("abduct", 7.0), bend=kw.get("bend", 9.0)))


def idle_c(n, seed, gesture, face=True, carry=None, **kw):
    """clip("idle"): carry = side (1 left, -1 right) of a hand that holds something and so makes no gesture."""
    def make(H, st):
        arms = {("l" if carry > 0 else "r"): steady(carry)(H)} if carry else None
        return motion.idle(H, n, seed=seed, gesture=gesture, arms=arms, side=(-carry if carry else None), **kw)
    return clip("idle", n, make, face=face)


def walk_c(n, stride, style, seed, carry=None, name="walk", **kw):
    def make(H, st):
        arms = {("l" if carry > 0 else "r"): steady(carry, flex=4.0, bend=12.0)(H)} if carry else None
        return motion.walk(H, n, st, style, arms=arms, seed=seed, **kw)
    return clip(name, n, make, stride=stride)


def talk_c(n, seed):
    return clip("talk", n, lambda H, st: m2.talk(H, n, seed=seed), face=True)


def step_c(n=64, rise=0.30, advance=0.50, seed=0, lead="l"):
    """clip("step_up"): does not loop and really moves: its entry carries advance_m and rise_m, the same real step for every figure."""
    return clip("step_up", n, lambda H, st: m2.step_up(H, n, rise=rise, advance=advance, seed=seed, lead=lead), loop=False, advance_m=advance, rise_m=rise)


def lapbag(F, ctx):
    c = (ctx["knees"][1] + ctx["knees"][-1]) / 2 + np.array([0.0, 0.17, 0.16])
    F.skin = "pelvis"
    F.ell(c, (0.15, 0.10, 0.085), "leather", cloth=0.004)
    F.cap(c + np.array([-0.07, 0, 0.07]), c + np.array([0.07, 0, 0.07]), 0.013, 0.013, "leather_dark")


def reins(F, ctx):
    for sd in (1, -1):
        h = ctx["hands"][sd]
        F.skin = "hand_" + figure.SIDE[sd]
        F.cap(h, h + np.array([sd * 0.02, -0.55, -0.10]), 0.009, 0.009, "leather_dark")


SIT_A = dict(stance="sit", seat_h=0.46, torso=(-3.0, 0.0, 0.0), head=(0, 14, 0), feet_out=0.40, ankles=(0.0, 0.06),
             arm_l=("ik", (0.13, -0.27, 1.13), (1.0, 0.3, -0.6)), arm_r=("ik", (-0.13, -0.27, 1.13), (-1.0, 0.3, -0.6)))
SIT_B = dict(stance="sit", seat_h=0.46, torso=(-2.0, 0.0, 0.0), head=(0, 0, 0), feet_out=0.36,
             arm_l=("ik", (0.07, -0.20, 1.10), (1.0, 0.4, -0.5)), arm_r=("ik", (-0.07, -0.20, 1.10), (-1.0, 0.4, -0.5)))
SIT_D = dict(stance="sit", seat_h=0.46, torso=(6.0, 0.0, 0.0), head=(0, -4, 0), feet_out=0.36,
             arm_l=("ik", (0.11, -0.36, 1.10), (1.0, 0.2, -0.8)), arm_r=("ik", (-0.11, -0.36, 1.09), (-1.0, 0.2, -0.8)))
SEAT_NOTE = ("Animated seated figure: the origin is on the ground under the hips, the feet reach forward (-Y); place the origin seat_height below a seat anchor. "
             "The .glb is frame 0 of the first clip; clips as the vat block says.")
WORK = dict(top="waistcoat", top_paint="tan", shirt="cream", sleeve="cream", rolled=True, lower_paint="brown", hat="flatcap", hat_paints=("tweed", "tweed", "red"),
            hair_paint="hair_brown", shoes="leather_dark", skin="skin_tan", tie=None, collar=None, buttons=3)

CAST = [
    dict(id="person_man_a", sex="m", height=1.76, seed=11, about="a man in a charcoal three-piece suit and a bowler", outfit=fit("person_man_a"),
         clips=[idle_c(240, 11, "watch"), walk_c(34, 1.44, "man", 11), talk_c(200, 11), step_c(64, seed=11)]),
    dict(id="person_man_b", sex="m", height=1.71, seed=12, about="a working man in a brown tweed jacket, a tan waistcoat and a flat cap", outfit=fit("person_man_b"),
         clips=[idle_c(270, 12, "scratch"), walk_c(36, 1.36, "man", 12, lean=5.0, arm=17.0), talk_c(230, 12)]),
    dict(id="person_man_c", sex="m", height=1.79, seed=13, about="a young man in a cream linen jacket and a straw boater, a parcel in his hand", outfit=fit("person_man_c"),
         carry=[("parcel", 1, "sack")],
         clips=[idle_c(210, 13, "hat", carry=1), walk_c(32, 1.52, "man", 13, carry=1, arm=24.0)]),
    dict(id="person_woman_a", sex="f", height=1.64, seed=21, about="a woman in a long blue skirt, a white blouse and a wide flowered hat", outfit=fit("person_woman_a"),
         clips=[idle_c(250, 21, "hat"), walk_c(32, 1.14, "woman", 21), talk_c(220, 21), step_c(72, seed=21, lead="r")]),
    dict(id="person_woman_b", sex="f", height=1.67, seed=22, about="a woman in a long claret coat and a small hat, a furled umbrella in her hand", outfit=fit("person_woman_b"),
         carry=[("umbrella", -1)],
         clips=[idle_c(280, 22, "coat", carry=-1), walk_c(34, 1.10, "woman", 22, carry=-1)]),
    dict(id="person_woman_c", sex="f", height=1.59, seed=23, about="a countrywoman in a grey-green dress, an apron, a shawl and a bonnet, a basket in her hand",
         outfit=fit("person_woman_c"), carry=[("basket", 1, "red")],
         clips=[idle_c(230, 23, "hip", carry=1), walk_c(34, 1.04, "woman", 23, carry=1), talk_c(240, 23)]),
    dict(id="person_child_a", sex="f", height=1.26, head_k=1.19, seed=31, about="a girl of about eight in a blue dress with a white pinafore and a straw hat",
         outfit=fit("person_child_a"),
         clips=[idle_c(190, 31, "hat", restless=2.2, shifts=3), walk_c(24, 1.25, "child", 31), walk_c(18, 2.25, "run", 31, name="run"), step_c(56, seed=31)]),
    dict(id="person_stationmaster_a", sex="m", height=1.75, seed=43, about="the stationmaster in a dark frock coat and a gold-banded cap", outfit=fit("person_stationmaster_a"),
         clips=[idle_c(300, 43, "watch", lean=-1.0), walk_c(38, 1.30, "man", 43, arm=13.0, lean=2.0, yaw=4.0)]),
    dict(id="person_guard_a", sex="m", height=1.77, seed=42, about="a railway guard in a navy uniform with his green flag", outfit=fit("person_guard_a"),
         bones=["tool"], extra_parts=[gear.flag], shape=[gear.flag_wind],
         clips=[clip("idle", 240, lambda H, st: m2.flag_idle(H, 240, seed=42), face=True),
                clip("wave", 150, lambda H, st: m2.flag_wave(H, 150, seed=42), face=True),
                clip("walk", 34, lambda H, st: m2.carry_tool(H, motion.walk(H, 34, st, "man", arms={"r": H.arm_down(-1, flex=3.0, bend=10.0)}, seed=42), (0.0, -0.30, -1.0)), stride=1.42)]),
    dict(id="person_porter_a", sex="m", height=1.73, seed=41, about="a railway porter in a waistcoat with rolled sleeves and a peaked cap, with his sack truck",
         outfit=fit("person_porter_a"), carry=[("truck", -1, 0.0, -0.66, 1.10)], bones=["truck", "truck_wheel"], tris=2980,
         clips=[clip("idle", 260, lambda H, st: m2.truck_idle(H, 260, seed=41), face=True),
                clip("push", 36, lambda H, st: m2.push(H, 36, st, seed=41), stride=4 * math.pi * 0.114)]),
    dict(id="person_seated_a", sex="m", height=1.74, seed=51, about="a man in a flat cap sitting with a folded paper", outfit=fit("person_seated_a"),
         bind=SIT_A, carry=[("paper", 1)], notes=SEAT_NOTE,
         clips=[clip("sit", 300, lambda H, st: m2.sit(H, 300, seed=51, read=True), face=True)]),
    dict(id="person_seated_b", sex="f", height=1.62, seed=52, about="a woman in a mauve skirt sitting with a bag on her lap", outfit=fit("person_seated_b"),
         bind=SIT_B, extra_parts=[lapbag], notes=SEAT_NOTE,
         clips=[clip("sit", 270, lambda H, st: m2.sit(H, 270, seed=52), face=True)]),
    dict(id="person_driver_a", sex="m", height=1.72, seed=61, about="a carter in a waistcoat and flat cap, seated, the reins in his hands", outfit=fit("person_driver_a"),
         bind=SIT_D, extra_parts=[reins], notes=SEAT_NOTE,
         clips=[clip("drive", 120, lambda H, st: m2.sit(H, 120, seed=61, drive=True), face=True), clip("sit", 240, lambda H, st: m2.sit(H, 240, seed=62), face=True)]),
    dict(id="person_traveller_a", sex="m", height=1.75, seed=71, about="a man in tweed with a leather suitcase", outfit=dict(people.WALK_M), carry=[("suitcase", 1, "leather")],
         clips=[idle_c(220, 71, "watch", carry=1), walk_c(35, 1.40, "man", 71, carry=1), step_c(66, seed=71, lead="l")]),      # the free hand takes the rail
    dict(id="person_traveller_b", sex="f", height=1.65, seed=72, about="a woman in a green jacket and a long mauve skirt with a bag", outfit=dict(people.WALK_F),
         carry=[("bag", -1, "leather")],
         clips=[idle_c(260, 72, "hat", carry=-1), walk_c(31, 1.16, "woman", 72, carry=-1), step_c(70, seed=72, lead="r")]),
    dict(id="person_child_b", sex="m", height=1.32, head_k=1.16, seed=32, about="a boy of about ten in a shirt, short trousers and a cap",
         outfit=dict(top="shirt", top_paint="cream", sleeve="cream", lower_paint="brown", hat="flatcap", hat_paints=("tweed", "tweed", "red"), hair_paint="hair_fair",
                     shoes="leather_dark", collar=None, skin="skin_fair"),
         clips=[idle_c(170, 32, "scratch", restless=2.5, shifts=3), walk_c(25, 1.28, "child", 32), walk_c(18, 2.35, "run", 32, name="run")]),
    dict(id="person_labourer_a", sex="m", height=1.74, seed=81, about="a yard labourer in shirt sleeves with a shovel", outfit=dict(WORK),
         bones=["tool"], extra_parts=[gear.shovel],
         clips=[clip("work_shovel", 96, lambda H, st: m2.shovel(H, 96, seed=81)), clip("idle", 240, lambda H, st: m2.lean_on(H, 240, seed=81), face=True)]),
    dict(id="person_smith_a", sex="m", height=1.76, seed=82, about="a blacksmith in a leather apron at his anvil",
         outfit=dict(WORK, top="shirt", top_paint="grey_light", sleeve="grey_light", work_apron="leather", lower_paint="charcoal", hat=None, hair_paint="hair_dark"),
         bones=["tool", "anvil"], extra_parts=[gear.hammer_and_anvil], tris=2980,
         clips=[clip("work_hammer", 120, lambda H, st: m2.hammer(H, 120, seed=82))]),
    dict(id="person_farmhand_a", sex="m", height=1.70, seed=83, about="a farm hand in shirt sleeves and a straw hat with a hoe",
         outfit=dict(WORK, top="shirt", top_paint="cream", sleeve="cream", lower_paint="khaki", hat="strawhat", hat_paints=("straw", "straw_dark", "red")),
         bones=["tool"], extra_parts=[gear.hoe],
         clips=[clip("work_hoe", 110, lambda H, st: m2.hoe(H, 110, seed=83)), clip("idle", 250, lambda H, st: m2.lean_on(H, 250, seed=83), face=True)]),
    dict(id="person_mower_a", sex="m", height=1.77, seed=84, about="a mower in shirt sleeves and a waistcoat with a scythe",
         outfit=dict(WORK, top_paint="charcoal", lower_paint="khaki", hat="flatcap", hat_paints=("brown", "brown", "red"), hair_paint="hair_grey"),
         bones=["tool"], extra_parts=[gear.scythe],
         clips=[clip("work_scythe", 64, lambda H, st: m2.scythe(H, 64, st, seed=84), stride=0.62)]),
    dict(id="person_angler_a", sex="m", height=1.73, seed=85, about="an angler in a tweed jacket and a flat cap with his rod",
         outfit=dict(top="jacket", top_paint="tweed", waistcoat="khaki", tie=None, lower_paint="khaki", hat="flatcap", hat_paints=("khaki", "khaki", "red"),
                     hair_paint="hair_grey", shoes="leather_dark"),
         bones=["tool", "line"], extra_parts=[gear.rod], tris=2980, after=gear.line_after, extra={"water_below_m": gear.WATER_BELOW},
         strip=dict(spacing=5.0, per_row=5),
         notes="Animated (vertex animation): an angler with his rod, line and float; one mesh, faces -Y, origin on the ground under him. Stand him on a bank "
               "whose water lies 0.30 m below his feet (water_below_m): the float rides at that level about 3 m out in front of him, and the line goes on a little "
               "under it. The .glb is frame 0 of `work_fish`; the clip is in <id>_vat_pos.exr / <id>_vat_nrm.png as the sidecar's vat block says.",
         clips=[clip("work_fish", 300, lambda H, st: m2.fish(H, 300, seed=85))]),
]


OLD_CAST = {spec["id"]: spec for spec in CAST}


def main():
    C.reset()
    done = []
    for spec in CAST:
        if not C.only(spec["id"]):
            continue
        try:
            build(spec)
            done.append(spec["id"])
        except Exception as e:  # noqa: BLE001
            import traceback
            traceback.print_exc()
            C.SUMMARY[spec["id"]] = {"id": spec["id"], "error": repr(e)}
    C.write_summary("summary_actors.json")
    if "strips" in C.ARGS:
        opts = {spec["id"]: spec.get("strip", {}) for spec in CAST}
        for aid in done:
            strips([aid], portrait="portrait" in C.ARGS, **opts.get(aid, {}))


if __name__ == "__main__":
    main()
