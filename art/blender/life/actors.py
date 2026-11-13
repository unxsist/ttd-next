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
import motion  # noqa: E402
import rig  # noqa: E402

if "notex" in C.ARGS:      # a movement test must not land in the export folder the importer reads
    os.environ["TTD_EXPORT"] = os.path.join(os.getcwd(), "work", "notex_export")
KEEP = {}          # asset id -> (object, [(clip name, frames array, facing)]) for the strips


def clip(name, n, make, loop=True, stride=None, face=False, **more):
    """One clip of a spec: make(H, stride) -> poses. stride: metres per loop for a standard adult (scaled to the figure), None for clips that stay put.
    face: shown facing the camera in the strip."""
    return dict(name=name, n=n, make=make, loop=loop, stride=stride, face=face, more=more)


def animate(aid, high, F, R, bones, clips, feet, *, tris=2900, k=1.0, notes="", extra=None, pinned=(), smooth=4, category="life", tex=512,
            wash=0.75, weather=0.6, foot="none", sole_h=0.045):
    """Finishes one animated asset: game mesh, textures, skin weights, every clip baked to the vertex textures, the export with its vat block.
      F       the field the figure was sculpted from (parts tagged with bones)
      R       the rig: R.solve(pose) -> bone transforms, R.reach_err
      clips   [clip(...)]
      feet    skin names of the parts that stand on the ground (their lowest vertices are checked for sliding and kept rigid)
      pinned  further skin names whose vertices are never smoothed (rigid things: a trolley, a wheel)"""
    low = C.game_mesh(high, tris, aid)

    def ready(ob):
        def pin(V, owner):
            sk = [F.parts[o]["skin"] for o in owner]
            sole = np.array([isinstance(s_, str) and s_ in feet for s_ in sk]) & (V[:, 2] < sole_h * k)
            rigid = np.array([isinstance(s_, str) and s_ in pinned for s_ in sk])
            return sole | rigid
        W, owner = rig.weights(F, ob, bones, smooth_passes=smooth, pin=pin)
        V = shapes.verts_of(ob)
        soles_ = {f_: soles(F, V, owner, f_) for f_ in feet}
        out, kept = [], []
        for c in clips:
            R.reach_err = 0.0
            st = c["stride"] * k if c["stride"] is not None else None        # strides are written for a standard animal
            poses = c["make"](R, st)
            P = rig.skin(V, W, [R.solve(p) for p in poses], bones)
            entry = {"name": c["name"], "frames": P, "loop": c["loop"]}
            if st is not None:
                entry["stride_m"] = round(float(st), 4)
                entry["speed_mps"] = round(float(st) * rig.FPS / len(P), 3)
            if c["loop"]:
                sl = [rig.foot_slide(P, v, st or 0.0) for v in soles_.values() if len(v)]
                if sl:
                    entry["foot_slide_cm_per_frame"] = {"max": round(max(s_[0] for s_ in sl), 3), "mean": round(max(s_[1] for s_ in sl), 3)}
            if R.reach_err > 2e-3:
                entry["leg_overreach_m"] = round(R.reach_err, 4)
            entry.update(c["more"])
            out.append(entry)
            kept.append((c["name"], P, c["face"]))
            print(f"LIFE clip {aid} {c['name']}: {len(P)} frames, stride {st}, slide {entry.get('foot_slide_cm_per_frame')}, overreach {R.reach_err:.4f}")
        block = rig.write_vat(ob, out, os.path.join(wb.export_dir(), category), aid)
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
                    on_ready=ready)


def soles(F, V, owner, skin_name, tol=0.014):
    m = np.array([F.parts[o]["skin"] == skin_name for o in owner])
    if not m.any():
        return np.zeros(0, np.int64)
    z = V[:, 2]
    return np.flatnonzero(m & (z < z[m].min() + tol))


def build(spec):
    aid = spec["id"]
    sp = dict(spec)
    sp["pose"] = {"stance": "bind"}
    high, info = figure.build_person(sp)
    extra_bones = list(spec.get("bones", ()))
    H = motion.Human(info["joints"], extra_bones)
    H.info = info
    extra = {"about": spec.get("about", ""), "height": round(info["height"], 3)}
    extra.update(spec.get("extra", {}))
    return animate(aid, high, info["field"], H, figure.HUMAN_BONES + extra_bones, spec["clips"], ("foot_l", "foot_r"), tris=spec.get("tris", 2900), k=H.k,
                   extra=extra, pinned=extra_bones, smooth=spec.get("smooth", 4), wash=spec.get("wash", 0.75), weather=spec.get("weather", 0.6))


def strips(ids, per_row=10, spacing=0.95, rows=5.0, side=False):
    """One frame per figure: a row of posed copies per clip, seen from the side through a long lens. Walks in profile; clips marked `face` are turned
    to the camera. side=True shows every row in profile (animals)."""
    for aid in ids:
        if aid not in KEEP:
            continue
        ob, kept = KEEP[aid]
        made = []
        for r, (name, P, face) in enumerate(kept):
            n = len(P)
            picks = [int(round(i * n / per_row)) % n for i in range(per_row)]
            made += rig.strip_objects(ob, P, picks, spacing, origin=(r * rows, 0.0, 0.0), along=(0, -1, 0), yaw=(-90.0 if (face and not side) else 0.0))
        C.hide(ob)
        bpy.context.view_layer.update()
        nr = len(kept)
        span = spacing * (per_row - 1)
        try:
            wb.gamecam(made, wb.out("strips", aid + ".jpg"), shot=(42.0 * max(span / 8.5, 1.0), 135.0, 8.0, 20.0), az=270.0,
                       target=((nr - 1) * rows / 2, -span / 2, 0.85), figure=False, res=(2560, int(2560 * (0.10 + 0.115 * nr * rows / max(span, 1.0)))), samples=40)
        except Exception:  # noqa: BLE001
            import traceback
            traceback.print_exc()
        for o in made:
            shapes.remove(o)
        C.hide(ob, False)


# ---------------------------------------------------------------- the cast

SUIT = dict(top="jacket", top_paint="charcoal", waistcoat="charcoal", tie="claret", lower_paint="charcoal", hat="bowler", hat_paints=("black", "black", "red"),
            hair_paint="hair_dark", shoes="black")

CAST = [
    dict(id="person_man_a", sex="m", height=1.76, seed=11, about="a man in a charcoal three-piece suit and a bowler",
         outfit=SUIT,
         clips=[clip("idle", 240, lambda H, st: motion.idle(H, 240, seed=11, gesture="watch", shifts=2), face=True),
                clip("walk", 34, lambda H, st: motion.walk(H, 34, st, "man", seed=11), stride=1.44)]),
]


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
        strips(done)


if __name__ == "__main__":
    main()
