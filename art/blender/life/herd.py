"""The animated animals (docs/art/asset-contract.md, "Animated life"): sculpted and rigged by quad.py and birds.py,
baked and exported by actors.animate.

    tools/buildpc/bl.sh life art/blender/life/herd.py --noreview [--only=animal_cow_a,...] [--strips] [--notex]

No two animals move in step: every one has its own seed and its own loop lengths.
"""
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import common as C  # noqa: E402
import actors  # noqa: E402
from actors import clip  # noqa: E402
import birds  # noqa: E402
import horse  # noqa: E402
import quad  # noqa: E402

FEET = tuple(l + "_foot" for l in quad.LEGS)
TALL = {}          # asset id -> (height for the strip's frame, spacing, profile?)


def quadruped(aid, sculpt, clips, about, tris=2950, tall=1.6, spacing=3.0, sole_h=0.05, k=None, weather=1.0, wash=0.8, tex=512, notes="", slide=(0.34, 0.30), poles=None,
              **extra):
    def make():
        high, info = sculpt()
        Q = quad.Quad(info["joints"], slide=slide, poles=poles)
        if k is not None:
            Q.k = k
        return actors.animate(aid, high, info["field"], Q, quad.QUAD_BONES, clips(Q), FEET, tris=tris, k=Q.k, extra={"about": about, **extra}, weather=weather, wash=wash,
                              sole_h=sole_h / max(Q.k, 1e-6) if k is None else sole_h, tex=tex, notes=notes)
    TALL[aid] = (tall, spacing, True)
    return aid, make


def cow(aid, seed, dark, about, first="graze", graze_n=250, walk_n=44, idle_n=210):
    def clips(Q):
        c = {"graze": clip("graze", graze_n, lambda Q, st: quad.graze(Q, graze_n, seed=seed)),
             "walk": clip("walk", walk_n, lambda Q, st: quad.gait(Q, walk_n, st, "walk", seed=seed), stride=1.36),
             "idle": clip("idle", idle_n, lambda Q, st: quad.stand(Q, idle_n, seed=seed))}
        return [c[first]] + [v for k_, v in c.items() if k_ != first]
    return quadruped(aid, lambda: quad.sculpt_cow(seed, dark), clips, about, sole_h=0.05, k=1.0)


def cow_lying(aid, seed, dark, about, n=280):
    return quadruped(aid, lambda: quad.sculpt_cow_lying(seed, dark), lambda Q: [clip("lie", n, lambda Q, st: quad.lie(Q, n, seed=seed))], about, k=1.0, tall=1.2,
                     notes="Animated (vertex animation): a cow lying down, chewing the cud. One mesh, faces -Y, origin on the ground under her. The .glb is frame 0; "
                           "the clip is in <id>_vat_pos.exr / <id>_vat_nrm.png as the sidecar's vat block says.")


def sheep(aid, seed, about, first="graze", graze_n=200, walk_n=27, trot_n=14, idle_n=190):
    def clips(Q):
        c = {"graze": clip("graze", graze_n, lambda Q, st: quad.graze(Q, graze_n, seed=seed, reach=0.50, steps=3, tail=10.0)),
             "walk": clip("walk", walk_n, lambda Q, st: quad.gait(Q, walk_n, st, "walk", seed=seed, tail=6.0, lift=0.075), stride=1.30),
             "trot": clip("trot", trot_n, lambda Q, st: quad.gait(Q, trot_n, st, "trot", seed=seed, tail=8.0, bob=0.016), stride=1.75),
             "idle": clip("idle", idle_n, lambda Q, st: quad.stand(Q, idle_n, seed=seed, tail=8.0, head_up=0.06))}
        return [c[first]] + [v for k_, v in c.items() if k_ != first]
    return quadruped(aid, lambda: quad.sculpt_sheep(seed), clips, about, tris=2300, tall=1.0, spacing=1.7, sole_h=0.03, wash=0.7)


def sheep_lying(aid, seed, about, n=260):
    return quadruped(aid, lambda: quad.sculpt_sheep(seed, lying=True), lambda Q: [clip("lie", n, lambda Q, st: quad.lie(Q, n, seed=seed, tail=8.0))], about, k=0.6, tris=2000,
                     tall=0.8, spacing=1.7, wash=0.7,
                     notes="Animated (vertex animation): a sheep lying down, chewing the cud. One mesh, faces -Y, origin on the ground under her. The .glb is frame 0; "
                           "the clip is in <id>_vat_pos.exr / <id>_vat_nrm.png as the sidecar's vat block says.")


def horse_harness(aid="animal_horse_a", seed=1, idle_n=230, walk_n=37):
    def clips(Q):
        return [clip("idle", idle_n, lambda Q, st: quad.stand(Q, idle_n, seed=seed, looks=2, tail=22.0, chew=False, head_up=-0.05)),
                # in the collar: the body tipped forward and ahead of its feet, the head low and nodding into each step, a shorter stride than a horse going free
                clip("walk", walk_n, lambda Q, st: quad.gait(Q, walk_n, st, "walk", seed=seed, head_low=0.15, head_fwd=0.13, nose=(0.0, -0.72, -0.69), nod=0.055, bob=0.012,
                                                             tail=9.0, lift=0.085, lean=3.5, into=0.085, breakover=38.0), stride=1.16, pulling=True)]
    return quadruped(aid, lambda: horse.sculpt_horse("cart", seed), clips, "a bay cart horse in harness: collar and hames, traces, saddle, breeching, blinkers; white feathered legs",
                     tris=2990, tall=2.2, spacing=3.4, sole_h=0.05, slide=(0.24, 0.22), weather=0.9, wash=0.7,
                     notes="Animated (vertex animation): a heavy cart horse in harness, 1.68 m at the withers, faces -Y, origin on the ground 0.28 m behind the fore hooves "
                           "(as the first pass's horse). `walk` is the horse in draught: put it between the shafts and move cart and horse by stride_m per loop. The .glb is "
                           "frame 0 of `idle`; the clips are in <id>_vat_pos.exr / <id>_vat_nrm.png as the sidecar's vat block says.")


def horse_field(aid, seed, about, graze_n=264, idle_n=216, walk_n=35):
    def clips(Q):
        return [clip("graze", graze_n, lambda Q, st: quad.graze(Q, graze_n, seed=seed, reach=0.43, pitch=2.5, drop=0.02, tail=24.0, nose=(0.2, -0.30, -1.0), steps=2)),
                clip("idle", idle_n, lambda Q, st: quad.stand(Q, idle_n, seed=seed, tail=24.0, chew=False, head_up=-0.04)),
                clip("walk", walk_n, lambda Q, st: quad.gait(Q, walk_n, st, "walk", seed=seed, nod=0.06, tail=11.0, lift=0.09, head_low=0.06), stride=1.36)]
    return quadruped(aid, lambda: horse.sculpt_horse("field", seed), clips, about, tris=2990, tall=2.0, spacing=3.4, sole_h=0.05, slide=(0.24, 0.22), weather=0.8, wash=0.7)


def dog(aid="animal_dog_a", seed=2, trot_n=11, walk_n=18, sit_n=200, idle_n=170):
    def clips(Q):
        return [clip("trot", trot_n, lambda Q, st: quad.gait(Q, trot_n, st, "trot", seed=seed, tail=20.0, bob=0.02, lift=0.07), stride=1.9),
                clip("walk", walk_n, lambda Q, st: quad.gait(Q, walk_n, st, "walk", seed=seed, tail=24.0, lift=0.06, nod=0.02), stride=1.5),
                clip("sit", sit_n, lambda Q, st: quad.sit_dog(Q, sit_n, seed=seed)),
                clip("idle", idle_n, lambda Q, st: quad.stand(Q, idle_n, seed=seed, looks=3, tail=34.0, chew=False, head_up=0.02))]
    return quadruped(aid, lambda: quad.sculpt_dog(seed), clips, "a black-and-white farm collie", tris=2200, tall=0.75, spacing=1.2, sole_h=0.02, weather=0.6, tex=512,
                     poles=quad.DOG_POLES, slide=(0.30, 0.28))


def bird(aid, kind, about, speed, flaps=3, fly_n=27, glide_n=110, perch_n=200, tris=900, seed=0):
    def make():
        high, info = birds.sculpt_bird(kind)
        B = birds.Bird(info["joints"], info["k"])
        k = B.k
        flight = (lambda B, st: birds.fly(B, fly_n, flaps=flaps, seed=seed)) if kind == "rook" else (lambda B, st: birds.whirr(B, fly_n, seed=seed))
        clips = [clip("fly", fly_n, flight, stride=speed * fly_n / 30.0 / k, face=True, dense=kind != "rook"),
                 clip("glide", glide_n, lambda B, st: birds.glide(B, glide_n, seed=seed), stride=speed * 0.9 * glide_n / 30.0 / k, face=True),
                 clip("perch", perch_n, lambda B, st: birds.perch(B, perch_n, seed=seed), face=True)]
        return actors.animate(aid, high, info["field"], B, birds.BIRD_BONES, clips, (), tris=tris, k=k, extra={"about": about, "wingspan": round(0.92 * k, 2)}, weather=0.0, wash=0.5,
                              tex=256, notes="Animated (vertex animation): a bird, faces -Y. In `fly` and `glide` the origin is the middle of the body: put it in the air and move it "
                              "by stride_m per loop. In `perch` the origin is under its feet: put it on a ridge, a wire or a post. The .glb is frame 0 of `fly`; the clips are in "
                              "<id>_vat_pos.exr / <id>_vat_nrm.png as the sidecar's vat block says.")
    TALL[aid] = (0.9 if kind == "rook" else 0.45, 1.25 if kind == "rook" else 0.6, False)
    return aid, make


def duck(aid="animal_duck_a", seed=1, swim_n=120, dabble_n=180, waddle_n=16):
    def make():
        high, info = birds.sculpt_fowl("duck")
        B = birds.Fowl(info["joints"])
        clips = [clip("swim", swim_n, lambda B, st: birds.swim(B, swim_n, seed=seed), stride=0.35 * swim_n / 30.0, slide=False),
                 clip("dabble", dabble_n, lambda B, st: birds.dabble(B, dabble_n, seed=seed), slide=False),
                 clip("waddle", waddle_n, lambda B, st: birds.strut(B, waddle_n, st, seed=seed, roll=9.0, yaw=8.0, bob=0.012, lift=0.014), stride=0.13)]
        return actors.animate(aid, high, info["field"], B, birds.FOWL_BONES, clips, ("l_foot", "r_foot"), tris=800, k=1.0, extra={"about": "a mallard drake", "water": True}, weather=0.0,
                              wash=0.55, tex=256, sole_h=0.012, notes="Animated (vertex animation): a mallard drake, faces -Y. In `swim` and `dabble` the origin is at the "
                              "waterline (z = 0; the hull goes 5 cm below it): put it on the water and move it by stride_m per loop of `swim`. In `waddle` the origin is the ground. "
                              "The .glb is frame 0 of `swim`; the clips are in <id>_vat_pos.exr / <id>_vat_nrm.png as the sidecar's vat block says.")
    TALL[aid] = (0.42, 0.62, True)
    return aid, make


def hen(aid="animal_hen_a", seed=4, peck_n=210, walk_n=18, idle_n=190):
    def make():
        high, info = birds.sculpt_fowl("hen")
        B = birds.Fowl(info["joints"])
        clips = [clip("peck", peck_n, lambda B, st: birds.peck(B, peck_n, seed=seed), note="the right foot scratches the ground: its movement is meant, the left foot is planted"),
                 clip("walk", walk_n, lambda B, st: birds.strut(B, walk_n, st, seed=seed, roll=3.0, yaw=4.0, bob=0.04, lift=0.03), stride=0.17),
                 clip("idle", idle_n, lambda B, st: birds.fowl_idle(B, idle_n, seed=seed))]
        return actors.animate(aid, high, info["field"], B, birds.FOWL_BONES, clips, ("l_foot", "r_foot"), tris=800, k=1.0, extra={"about": "a brown hen"}, weather=0.3, wash=0.6,
                              tex=256, sole_h=0.012)
    TALL[aid] = (0.5, 0.62, True)
    return aid, make


HERD = [
    cow("animal_cow_a", 3, "cow_black", "a black-and-white dairy cow", first="idle"),
    cow("animal_cow_a_brown", 8, "cow_brown", "a brown-and-white cow", first="idle", graze_n=236, walk_n=46, idle_n=228),
    cow("animal_cow_b", 5, "cow_black", "a black-and-white dairy cow, a grazer", graze_n=268, walk_n=42, idle_n=196),
    cow("animal_cow_b_brown", 11, "cow_brown", "a brown-and-white cow, a grazer", graze_n=222, walk_n=45, idle_n=242),
    cow_lying("animal_cow_c", 7, "cow_black", "a black-and-white cow lying down, chewing the cud"),
    cow_lying("animal_cow_c_brown", 14, "cow_brown", "a brown-and-white cow lying down", n=250),
    sheep("animal_sheep_a", 2, "a sheep", first="idle"),
    sheep("animal_sheep_b", 5, "a sheep, a grazer", graze_n=224, walk_n=26, trot_n=13, idle_n=170),
    sheep_lying("animal_sheep_c", 9, "a sheep lying down, chewing the cud"),
    horse_harness(),
    horse_field("animal_horse_c", 4, "a dapple grey farm horse at grass, lighter than the cart horse"),
    dog(),
    duck(),
    hen(),
    bird("animal_rook_a", "rook", "a rook", speed=9.0),
    bird("animal_starling_a", "starling", "a starling", speed=10.0, fly_n=30, glide_n=45, perch_n=170, tris=600, seed=3),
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
        for aid in done:
            tall, spacing, side = TALL[aid]
            actors.strips([aid], spacing=spacing, rows=max(2.2, tall * 3.2), side=side, tall=tall)


if __name__ == "__main__":
    main()
