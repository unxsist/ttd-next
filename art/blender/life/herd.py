"""The animated animals (docs/art/asset-contract.md, "Animated life"): sculpted and rigged by quad.py (and birds.py),
baked and exported by actors.animate.

    tools/buildpc/bl.sh life art/blender/life/herd.py --noreview [--only=animal_cow_a,...] [--strips] [--notex]
"""
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import common as C  # noqa: E402
import actors  # noqa: E402
from actors import clip  # noqa: E402
import quad  # noqa: E402

FEET = tuple(l + "_foot" for l in quad.LEGS)


def cow(aid, seed, dark, about, graze_n=250, walk_n=44, idle_n=210):
    def make():
        high, info = quad.sculpt_cow(seed, dark)
        Q = quad.Quad(info["joints"])
        clips = [clip("graze", graze_n, lambda Q, st: quad.graze(Q, graze_n, seed=seed)),
                 clip("walk", walk_n, lambda Q, st: quad.gait(Q, walk_n, st, "walk", seed=seed), stride=1.36),
                 clip("idle", idle_n, lambda Q, st: quad.stand(Q, idle_n, seed=seed))]
        return actors.animate(aid, high, info["field"], Q, quad.QUAD_BONES, clips, FEET, tris=2950, k=Q.k, extra={"about": about}, weather=1.0, wash=0.8, sole_h=0.05)
    return aid, make


HERD = [
    cow("animal_cow_a", 3, "cow_black", "a black-and-white dairy cow"),
]


def main():
    C.reset()
    done = []
    for aid, make in HERD:
        if not C.only(aid):
            continue
        try:
            make()
            done.append(aid)
        except Exception as e:  # noqa: BLE001
            import traceback
            traceback.print_exc()
            C.SUMMARY[aid] = {"id": aid, "error": repr(e)}
    C.write_summary("summary_herd.json")
    if "strips" in C.ARGS:
        actors.strips(done, spacing=3.0, rows=7.0, side=True)


if __name__ == "__main__":
    main()
