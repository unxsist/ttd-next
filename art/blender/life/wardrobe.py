"""The people of every era (art-people, 2026-11-15): the 1905 cast of actors.py dressed for the decades that follow.

Each era is a set of outfits on the same animated people (docs/art/eras.md, 7.7), with ids
person_<year>_<pool>_<letter>:

    pool         the map's id it stands in for              clips
    man          person_man_a/_b/_c                         idle, walk, talk
    woman        person_woman_a/_b/_c                       idle, walk, talk
    girl, boy    person_child_a, person_child_b             idle, walk, run
    traveller_m  person_traveller_a                         idle, walk, step_up
    traveller_f  person_traveller_b                         idle, walk, step_up
    seated_m/_f  person_seated_a/_b                         sit

The game picks the era by its year and the person by its seed (game/Source/Waybill/Private/WbLifeWardrobe.cpp); letter d in
man and woman is an old person, dressed one era behind. Silhouette first (hems, hats or none, coat lengths, hair, trousers on
women), then colour, more of it as the decades go on (docs/art/eras.md, sections 2 to 5 and 7.7).

    tools/buildpc/bl.sh people art/blender/life/wardrobe.py --noreview [--only=person_1972_] [--strips] [--notex]
    tools/buildpc/bl.sh people art/blender/life/wardrobe.py --preview=1930,1955     (sculpts only, coloured by paint, lineups; no export)
"""
import math
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import common as C  # noqa: E402
import actors as A  # noqa: E402
from actors import clip, idle_c, walk_c, talk_c, step_c, SIT_A, SIT_B, SEAT_NOTE  # noqa: E402
import motion2 as m2  # noqa: E402
import figure  # noqa: E402

C.CREASE = 0.38             # creases in the cloth and combed, broken hair: the close camera (plan, 12:50: "smooth clay dolls with helmet hair")
figure.HAIR_DETAIL = 1.0
figure.BAG_BOX = True
C.EMIT_NUMPY = True         # five of the eight bakes off the GPU (each GPU bake is a child Blender)

# ---------------------------------------------------------------- cuts (standard 1.72 m coordinates; the knee is at z 0.50, the ankle 0.085)

SLIM = (0.084, 0.062, 0.058, 0.046)          # 1960s and 2010s trousers, jeans, leggings
FLARE = (0.088, 0.064, 0.060, 0.080)         # 1970s bell-bottoms
WIDE = (0.097, 0.081, 0.080, 0.078)          # 1930s and 1940s trousers; the loose cut of the 2040s
STRAIGHT = (0.090, 0.070, 0.068, 0.064)
LEGS = (0.084, 0.058, 0.054, 0.037, 0.060)   # a woman's legs below a skirt (thigh, knee, knee, ankle, calf)
OVERCOAT = dict(hem=0.40, flare=0.045, vee=(1.43, 1.22, 0.060))      # a man's overcoat or trench to below the knee
LONGCOAT = dict(hem=0.30, flare=0.050, vee=(1.43, 1.24, 0.050))      # a woman's coat to mid-calf
PARKA = dict(hem=0.76, flare=0.020, vee=None, grow=0.022)            # zipped, hip length
PUFFER = dict(hem=0.84, flare=0.004, vee=None, grow=0.034)           # padded
BLAZER = dict(hem=0.84, flare=0.016, vee=(1.43, 1.16, 0.072))


def skirt(hem, r_hem=(0.235, 0.225), **kw):
    """A skirt or the skirt of a dress, worn with legs below it: hem height in standard coordinates."""
    return dict(lower="dress_short", skirt_cfg=dict(hem=hem, r_hip=(0.186, 0.155), r_hem=r_hem, fold_amp=kw.pop("fold", 0.016), folds=kw.pop("folds", 9),
                                                    back=0.02, **kw), leg_r=LEGS)


def look(**o):
    """An outfit, with the figure's defaults where nothing is said."""
    base = dict(collar=None, tie=None, cuff=None, shoes="leather_dark")
    base.update(o)
    return base


# ---------------------------------------------------------------- the clips of each pool

HELD = ("suitcase", "wheelie", "bag", "umbrella", "cane", "basket", "paper", "parcel", "carrier", "coffee")


def held_side(carry):
    """The side of the hand that holds something and so hangs steady (a phone is held but read, so it does not count)."""
    for it in carry or ():
        if it[0] in HELD:
            return it[1]
    return None


def idle_clip(n, seed, gesture, carry):
    """clip("idle"); a phone is read with the hand that holds it."""
    ph = [it[1] for it in carry or () if it[0] == "phone"]
    if gesture == "phone" and ph:
        cs = held_side(carry)
        arms = {("l" if cs > 0 else "r"): A.steady(cs)} if cs else None

        def make(H, st):
            return A.motion.idle(H, n, seed=seed, gesture="phone", side=ph[0], arms={k_: v(H) for k_, v in arms.items()} if arms else None)
        return clip("idle", n, make, face=True)
    return idle_c(n, seed, gesture, carry=held_side(carry))

def walker(aid, sex, h, seed, about, outfit, gesture="watch", carry=None, style=None, stride=None, n=None, lean=None, arm=None, old=False, talk=True):
    style = style or ("man" if sex == "m" else "woman")
    if stride is None:
        long_skirt = outfit.get("lower") == "skirt"
        stride = (1.42 if sex == "m" else (1.10 if long_skirt else 1.26)) * (0.80 if old else 1.0)
    n = n or (36 if sex == "m" else 33) + (6 if old else 0)
    wk = {}
    if lean is not None or old:
        wk["lean"] = lean if lean is not None else 7.0
    if arm is not None or old:
        wk["arm"] = arm if arm is not None else 9.0
    cs = held_side(carry)
    idle = idle_clip(250 + seed % 60, seed, gesture, carry) if not old else idle_c(250 + seed % 60, seed, gesture, carry=cs, lean=2.5)
    clips = [idle, walk_c(n, stride, style, seed, carry=cs, **wk)]
    if talk:
        clips.append(talk_c(210 + seed % 40, seed))
    return dict(id=aid, sex=sex, height=h, seed=seed, about=about, outfit=outfit, carry=carry or [], clips=clips)


def traveller(aid, sex, h, seed, about, outfit, carry, gesture="watch", extra_carry=()):
    side = carry[1]
    stride = 1.40 if sex == "m" else 1.22
    return dict(id=aid, sex=sex, height=h, seed=seed, about=about, outfit=outfit, carry=[carry, *extra_carry],
                clips=[idle_clip(240 + seed % 50, seed, gesture, [carry, *extra_carry]), walk_c(35 if sex == "m" else 32, stride, "man" if sex == "m" else "woman", seed, carry=side),
                       step_c(66 if sex == "m" else 70, seed=seed, lead="l" if side > 0 else "r")])


def child(aid, sex, h, seed, about, outfit, gesture="scratch", carry=None):
    return dict(id=aid, sex=sex, height=h, head_k=1.17, seed=seed, about=about, outfit=outfit, carry=carry or [],
                clips=[idle_c(180, seed, gesture, restless=2.3, shifts=3, carry=held_side(carry)),
                       walk_c(24, 1.26, "child", seed, carry=held_side(carry)), walk_c(18, 2.3, "run", seed, name="run")])


def seated(aid, sex, h, seed, about, outfit, read=False, carry=None, extra=None):
    bind = SIT_A if sex == "m" else SIT_B
    n = 300 if sex == "m" else 270
    return dict(id=aid, sex=sex, height=h, seed=seed, about=about, outfit=outfit, bind=bind, carry=carry or [], extra_parts=extra or [], notes=SEAT_NOTE,
                clips=[clip("sit", n, lambda H, st, s=seed, r=read: m2.sit(H, n, seed=s, read=r), face=True)])


def pram(aid, sex, h, seed, about, outfit, col="navy", style="coach"):
    """Pushing a pram (letter p: the game casts these rarely). Its push is exported as `walk`, so the engine walks it with the pram."""
    n = 36 if sex == "m" else 34
    st = 1.30 if sex == "m" else 1.16
    return dict(id=aid, sex=sex, height=h, seed=seed, about=about, outfit=outfit, carry=[("pram", -1, col, style)],
                bones=["truck", "truck_wheel", "pram_wheel_f"], tris=2980,
                clips=[clip("idle", 260, lambda H, st_, s=seed: m2.pram_idle(H, 260, seed=s), face=True),
                       clip("walk", n, lambda H, st_, s=seed, sx=sex: m2.pram_push(H, n, st_, seed=s, style="man" if sx == "m" else "woman"), stride=st)])


def era_prams():
    """One parent with a pram per era from 1930: a coach-built pram until the 1970s, then a pushchair."""
    return [
        pram("person_1930_woman_p", "f", 1.63, 1191, "a young mother in a forest-green coat and a cloche, pushing a navy coach pram",
             look(top="coat", top_paint="forest", shirt="cream", hat="cloche", hat_paints=("camel", "brown", "red"), hair="bob", hair_paint="hair_brown",
                  **skirt(0.30, (0.225, 0.215)), lower_paint="forest", legs_paint="skin_tan", shoes="black", button_paint="black"), "navy"),
        pram("person_1955_woman_p", "f", 1.64, 1291, "a mother in a cornflower coat and a headscarf, pushing a cream coach pram",
             look(top="coat", top_paint="cornflower", shirt="white", hat="headscarf", hat_paints=("cherry", "cherry", "red"), hair="bob", hair_paint="hair_dark",
                  **skirt(0.32, (0.24, 0.23)), lower_paint="cornflower", legs_paint="skin_tan", shoes="black"), "cream"),
        pram("person_1972_woman_p", "f", 1.65, 1391, "a mother in a rust coat with long hair, pushing a navy pram",
             look(top="frock", top_paint="rust", top_cfg=dict(LONGCOAT, hem=0.44), shirt="cream", button_paint="brown", **skirt(0.40, (0.23, 0.22)),
                  lower_paint="rust", legs_paint="skin_tan", hair="long", hair_paint="hair_auburn", shoes="brown70"), "navy"),
        pram("person_1992_woman_p", "f", 1.64, 1491, "a mother in a teal anorak and jeans, pushing a pushchair",
             look(top="jacket", top_paint="teal", top_cfg=PARKA, zip="navy", lower="trousers", lower_paint="denim", trouser_r=STRAIGHT, hair="curly",
                  hair_paint="hair_brown", shoes="sole_white", soles="sole_white"), "blue_bright", "buggy"),
        pram("person_2015_man_p", "m", 1.79, 1591, "a father in a grey puffer and jeans, pushing a pushchair",
             look(top="jacket", top_paint="grey", top_cfg=PUFFER, quilt="charcoal", zip="black", lower_paint="denim", trouser_r=SLIM, hair_paint="hair_brown",
                  beard="full", shoes="sole_white", soles="sole_white"), "black_tech", "buggy"),
        pram("person_2045_woman_p", "f", 1.67, 1691, "a mother in a sand coat and wide navy trousers, pushing a sage pushchair",
             look(top="frock", top_paint="sand", top_cfg=dict(LONGCOAT, hem=0.40), zip="sand", shirt="offwhite", lower="trousers", lower_paint="navy",
                  trouser_r=WIDE, hair="bun", hair_paint="hair_black", skin="skin_brown", shoes="sole_white", soles="sole_white"), "sage", "buggy"),
    ]


def lapbag(F, ctx):
    A.lapbag(F, ctx)


# ---------------------------------------------------------------- the eras

def victorian_skirt(kind="bustle", hem=0.03):
    """Long skirts of the 1860s and 1870s: a crinoline's wide dome, or the bustle that pushed the fullness to the back."""
    if kind == "crinoline":
        return dict(lower="skirt", skirt_cfg=dict(hem=hem, r_hip=(0.215, 0.20), r_hem=(0.40, 0.40), fold_amp=0.020, folds=12, back=0.02))
    return dict(lower="skirt", skirt_cfg=dict(hem=hem, r_hip=(0.205, 0.205), r_hem=(0.27, 0.33), fold_amp=0.020, folds=10, back=0.13))


def era_1870():
    """The mid-Victorian town, 1850 to the late 1880s: top hats and frock coats, beards, crinolines then bustles, bonnets and
    shawls, the labourer's smock. Dark cloth with madder, mustard and blue shawls."""
    y = "person_1870_"
    return [
        walker(y + "man_a", "m", 1.74, 1001, "a gentleman in a black frock coat and a top hat, a full beard",
               look(top="frock", top_paint="black", waistcoat="black", tie="black", collar="white", lower_paint="charcoal", trouser_r=STRAIGHT, hat="tophat",
                    hat_paints=("black", "black", "red"), hair_paint="hair_dark", beard="full", shoes="black", button_paint="black"), carry=[("cane", -1)]),
        walker(y + "man_b", "m", 1.68, 1002, "a labourer in a linen smock and a soft felt hat",
               look(top="dress", top_paint="oatmeal", top_grow=0.020, lower="trousers", lower_paint="brown", trouser_r=STRAIGHT, hat="flatcap",
                    hat_paints=("brown", "brown", "red"), hair_paint="hair_brown", beard="full", skin="skin_tan", shoes="leather_dark", collar="oatmeal"), gesture="scratch"),
        walker(y + "man_c", "m", 1.76, 1003, "a clerk in a brown sack coat and a bowler with side whiskers",
               look(top="jacket", top_paint="brown", waistcoat="mustard", tie="black", collar="white", lower_paint="tweed", trouser_r=STRAIGHT, hat="bowler",
                    hat_paints=("brown", "black", "red"), hair_paint="hair_auburn", beard="moustache", shoes="black"), gesture="watch"),
        walker(y + "man_d", "m", 1.68, 1004, "an old man in a long dark greatcoat and a wide hat, a stick in his hand",
               look(top="frock", top_paint="ink", top_cfg=OVERCOAT, tie="black", collar="white", lower_paint="charcoal", hat="trilby", hat_paints=("black", "black", "red"),
                    hair_paint="hair_white", beard="full", beard_paint="hair_white", shoes="black"), carry=[("cane", -1)], old=True, gesture="coat"),
        walker(y + "woman_a", "f", 1.62, 1005, "a lady in a plum bustle dress and a small hat",
               look(top="dress", top_paint="purple", collar="cream", collar_h=0.04, **victorian_skirt("bustle"), lower_paint="purple", hat="toque",
                    hat_paints=("black", "purple", "cream"), hair="nape", hair_paint="hair_dark", gloves="cream"), carry=[("umbrella", -1)], gesture="hat"),
        walker(y + "woman_b", "f", 1.60, 1006, "a woman in a wide crinoline skirt and a bonnet, a madder shawl",
               look(top="dress", top_paint="slate_blue", shawl="madder", **victorian_skirt("crinoline"), lower_paint="slate_blue", hat="bonnet",
                    hat_paints=("cream", "cream", "cream"), hair="none", hat_z=1.70, skin="skin_fair"), gesture="coat"),
        walker(y + "woman_c", "f", 1.57, 1007, "a working woman in a brown dress, a white apron, a mustard shawl and a cap, a basket",
               look(top="dress", top_paint="brown", shawl="shawl_mustard", lower="skirt", lower_paint="brown", apron="white", skirt_cfg=dict(hem=0.06, r_hem=(0.26, 0.27), fold_amp=0.02),
                    hat="bonnet", hat_paints=("white", "white", "white"), hair="none", hat_z=1.70, skin="skin_tan"), carry=[("basket", 1, "white")], gesture="hip"),
        walker(y + "woman_d", "f", 1.55, 1008, "an old woman in black with a blue shawl and a widow's cap",
               look(top="dress", top_paint="black", shawl="shawl_blue", lower="skirt", lower_paint="black", skirt_cfg=dict(hem=0.04, r_hem=(0.28, 0.29), fold_amp=0.018),
                    hat="bonnet", hat_paints=("black", "black", "black"), hair="none", hat_z=1.70), carry=[("cane", -1)], old=True, gesture="coat"),
        child(y + "girl_a", "f", 1.24, 1009, "a girl in a dark dress to the calf with a white pinafore",
              look(top="dress", top_paint="ink", bib="white", lower_paint="ink", **skirt(0.30, (0.25, 0.24)), legs_paint="charcoal", apron="white", apron_hem=0.40,
                   hair="plaits", hair_paint="hair_brown", skin="skin_fair")),
        child(y + "boy_a", "m", 1.30, 1010, "a boy in a jacket, breeches and a cap",
              look(top="jacket", top_paint="tweed", shirt="cream", collar="white", collar_h=0.02, lower="shorts", lower_paint="brown", legs_paint="charcoal",
                   hat="flatcap", hat_paints=("brown", "brown", "red"), hair_paint="hair_fair", shoes="black")),
        traveller(y + "traveller_m_a", "m", 1.75, 1011, "a traveller in a caped greatcoat and a top hat with a carpet bag",
                  look(top="frock", top_paint="charcoal", top_cfg=OVERCOAT, shawl="charcoal", tie="black", collar="white", lower_paint="charcoal", hat="tophat",
                       hat_paints=("charcoal", "black", "red"), hair_paint="hair_brown", beard="full", shoes="black"), ("bag", 1, "burgundy")),
        traveller(y + "traveller_f_a", "f", 1.63, 1012, "a woman in a travelling dress with a bustle and a small hat, a bag",
                  look(top="dress", top_paint="forest", collar="cream", collar_h=0.04, **victorian_skirt("bustle"), lower_paint="forest", hat="toque",
                       hat_paints=("forest", "black", "madder"), hair="nape", hair_paint="hair_auburn", gloves="black"), ("bag", -1, "leather_dark"), gesture="hat"),
        seated(y + "seated_m_a", "m", 1.73, 1013, "a bearded man in a frock coat and a top hat, sitting with a paper",
               look(top="frock", top_paint="black", waistcoat="black", tie="black", collar="white", lower_paint="charcoal", hat="tophat", hat_paints=("black", "black", "red"),
                    hair_paint="hair_dark", beard="full"), read=True, carry=[("paper", 1)]),
        seated(y + "seated_f_a", "f", 1.60, 1014, "a woman in a dark dress and a bonnet, sitting with a bag on her lap",
               look(top="dress", top_paint="burgundy", shawl="shawl_blue", lower="skirt", lower_paint="burgundy", skirt_cfg=dict(hem=0.05), hat="bonnet",
                    hat_paints=("cream", "cream", "cream"), hair="none", hat_z=1.70, shoes="black"), extra=[lapbag]),
    ]


def era_1930():
    """Deco and Wire, 1918 to the war: trilbies and long overcoats, cloche hats then small brims, calf-length coats and dresses in
    green, burgundy and camel, school uniform, wide trousers."""
    y = "person_1930_"
    return [
        walker(y + "man_a", "m", 1.77, 1101, "a man in a camel overcoat to below the knee and a trilby",
               look(top="frock", top_paint="camel", top_cfg=OVERCOAT, shirt="white", tie="burgundy", collar="white", lower_paint="charcoal", trouser_r=WIDE,
                    hat="trilby", hat_paints=("charcoal", "black", "red"), hair_paint="hair_dark", shoes="black", button_paint="black")),
        walker(y + "man_b", "m", 1.70, 1102, "a working man in a flat cap, a brown jacket and wide trousers",
               look(top="jacket", top_paint="brown", waistcoat="grey", lower_paint="grey", trouser_r=WIDE, hat="flatcap", hat_paints=("tweed", "tweed", "red"),
                    hair_paint="hair_brown", skin="skin_tan", collar="cream"), gesture="scratch"),
        walker(y + "man_c", "m", 1.80, 1103, "a young man in a pale grey suit and a fawn trilby",
               look(top="jacket", top_paint="grey_light", waistcoat="grey_light", tie="cherry", collar="white", cuff="white", lower_paint="grey_light", trouser_r=WIDE,
                    hat="trilby", hat_paints=("camel", "brown", "red"), hair_paint="hair_fair", skin="skin_fair", shoes="leather"), gesture="hat"),
        walker(y + "man_d", "m", 1.69, 1104, "an old man in the bowler and black coat of his youth, a stick in his hand",
               look(top="frock", top_paint="black", top_cfg=dict(OVERCOAT, hem=0.46), tie="black", collar="white", lower_paint="charcoal", hat="bowler",
                    hat_paints=("black", "black", "red"), hair="short", hair_paint="hair_white", beard="moustache", shoes="black"),
               carry=[("cane", -1)], old=True, gesture="coat"),
        walker(y + "woman_a", "f", 1.64, 1105, "a woman in a camel coat to mid-calf and a burgundy cloche, a handbag on her arm",
               look(top="coat", top_paint="camel", shirt="cream", collar="brown", button_paint="brown", hat="cloche", hat_paints=("burgundy", "black", "red"),
                    hair="bob", hair_paint="hair_brown", **skirt(0.30, (0.225, 0.215)), lower_paint="camel", legs_paint="skin_tan", shoes="leather_dark", gloves="brown"),
               carry=[("bag", 1, "black")], gesture="coat"),
        walker(y + "woman_b", "f", 1.67, 1106, "a woman in a bottle-green dress to the calf and a small hat",
               look(top="dress", top_paint="forest", belt="black", lower_paint="forest", **skirt(0.31, (0.235, 0.225)), legs_paint="skin_tan", hat="toque",
                    hat_paints=("forest", "black", "cream"), hair="bob", hair_paint="hair_dark", collar="cream", collar_h=0.02, shoes="black"), gesture="hat"),
        walker(y + "woman_c", "f", 1.60, 1107, "a housewife in a cornflower cardigan and a slate-blue skirt, a basket on her arm, no hat",
               look(top="dress", top_paint="cornflower", lower_paint="slate_blue", **skirt(0.32, (0.24, 0.23)), legs_paint="skin", hair="bun", hair_paint="hair_auburn",
                    apron="cream", apron_hem=0.40, skin="skin_fair"), carry=[("basket", 1, "white")], gesture="hip"),
        walker(y + "woman_d", "f", 1.57, 1108, "an old woman in the long black skirt and coat of 1905, a toque and an umbrella",
               look(top="coat", top_paint="black", shirt="white", lower="skirt", lower_paint="black", hat="toque", hat_paints=("black", "black", "grey"),
                    hair="nape", hair_paint="hair_white", collar="white", button_paint="black", skirt_cfg=dict(hem=0.06, r_hem=(0.27, 0.28), fold_amp=0.016)),
               carry=[("umbrella", -1)], old=True, gesture="coat"),
        child(y + "girl_a", "f", 1.30, 1109, "a schoolgirl in a navy gymslip, a white blouse and a felt hat",
              look(top="dress", top_paint="navy", bib="navy", lower_paint="navy", **skirt(0.50, (0.22, 0.21)), legs_paint="skin_fair", hat="cloche",
                   hat_paints=("navy", "navy", "red"), hair="plaits", hair_paint="hair_fair", skin="skin_fair", collar="white", collar_h=0.02, sleeve="white")),
        child(y + "boy_a", "m", 1.34, 1110, "a schoolboy in a grey jumper, grey shorts and a school cap",
              look(top="jumper", top_paint="grey", top_grow=0.012, lower="shorts", lower_paint="grey", legs_paint="skin", hat="flatcap", hat_paints=("navy", "navy", "red"),
                   hair_paint="hair_brown", collar="white", collar_h=0.02, shoes="black")),
        traveller(y + "traveller_m_a", "m", 1.76, 1111, "a man in a belted trench coat and a brown trilby with a suitcase",
                  look(top="frock", top_paint="mac_beige", top_cfg=OVERCOAT, button_paint="brown", tie="burgundy", collar="white", lower_paint="brown", trouser_r=WIDE,
                       hat="trilby", hat_paints=("brown", "black", "red"), hair_paint="hair_brown"), ("suitcase", 1, "leather")),
        traveller(y + "traveller_f_a", "f", 1.65, 1112, "a woman in a burgundy coat and a black cloche with a bag",
                  look(top="coat", top_paint="burgundy", shirt="cream", collar="black", button_paint="black", hat="cloche", hat_paints=("black", "burgundy", "red"),
                       hair="bob", hair_paint="hair_dark", **skirt(0.30, (0.225, 0.215)), lower_paint="burgundy", legs_paint="skin_tan", shoes="black", gloves="black"),
                  ("bag", -1, "leather_dark"), gesture="hat"),
        seated(y + "seated_m_a", "m", 1.74, 1113, "a man in a bottle-green tweed suit and a trilby, sitting with a paper",
               look(top="jacket", top_paint="forest", waistcoat="forest", tie="burgundy", collar="white", lower_paint="forest", trouser_r=WIDE, hat="trilby",
                    hat_paints=("grey", "black", "red"), hair_paint="hair_brown"), read=True, carry=[("paper", 1)]),
        seated(y + "seated_f_a", "f", 1.62, 1114, "a woman in a camel dress and a green cloche, sitting with a bag on her lap",
               look(top="dress", top_paint="camel", lower_paint="camel", skirt_cfg=dict(hem=0.30), hat="cloche", hat_paints=("forest", "black", "red"), hair="bob",
                    hair_paint="hair_auburn", lower="skirt", shoes="leather_dark"), extra=[lapbag]),
    ]


def era_1955():
    """The war to the early sixties: hats going, headscarves, raincoats, full calf-length skirts, cardigans, the first jeans and
    leather jackets, pastel colours."""
    y = "person_1955_"
    return [
        walker(y + "man_a", "m", 1.77, 1201, "a man in a grey suit and tie, no hat",
               look(top="jacket", top_paint="grey", shirt="white", tie="navy", collar="white", lower_paint="grey", trouser_r=STRAIGHT, hair="short", hair_paint="hair_dark",
                    shoes="black")),
        walker(y + "man_b", "m", 1.72, 1202, "a working man in a navy donkey jacket and a flat cap",
               look(top="jacket", top_paint="ink", top_cfg=dict(hem=0.80, vee=(1.43, 1.30, 0.05)), shirt="grey_light", lower_paint="brown", trouser_r=STRAIGHT,
                    hat="flatcap", hat_paints=("grey", "grey", "red"), hair_paint="hair_brown", skin="skin_tan"), gesture="scratch"),
        walker(y + "man_c", "m", 1.79, 1203, "a young man in a black leather jacket, a white T-shirt and jeans, a quiff",
               look(top="jacket", top_paint="black", top_cfg=dict(hem=0.86, vee=(1.43, 1.18, 0.07)), shirt="white", lower_paint="denim", trouser_r=SLIM,
                    hair="full", hair_paint="hair_dark", shoes="black", button_paint="steel"), gesture="hip"),
        walker(y + "man_d", "m", 1.70, 1204, "an old man in a long grey overcoat and a trilby, a stick in his hand",
               look(top="frock", top_paint="grey", top_cfg=OVERCOAT, tie="burgundy", collar="white", lower_paint="charcoal", trouser_r=WIDE, hat="trilby",
                    hat_paints=("grey", "black", "red"), hair_paint="hair_grey", beard="moustache", shoes="black"), carry=[("cane", -1)], old=True, gesture="coat"),
        walker(y + "woman_a", "f", 1.65, 1205, "a woman in a full cherry-red dress to the calf with a white collar and a belt",
               look(top="dress", top_paint="cherry", belt="black", lower_paint="cherry", **skirt(0.32, (0.31, 0.29), fold=0.022, folds=11), legs_paint="skin_tan",
                    hair="bob", hair_paint="hair_dark", collar="white", collar_h=0.02, sleeve_len="short", shoes="black"), carry=[("bag", -1, "black")], gesture="hat"),
        walker(y + "woman_b", "f", 1.62, 1206, "a woman in a beige raincoat and a pink headscarf, a basket in her hand",
               look(top="coat", top_paint="mac_beige", shirt="cream", button_paint="brown", collar="mac_beige", hat="headscarf", hat_paints=("pastel_pink", "pastel_pink", "red"),
                    hair="bob", hair_paint="hair_brown", **skirt(0.31, (0.23, 0.22)), lower_paint="mac_beige", legs_paint="skin_tan", shoes="leather_dark"),
               carry=[("basket", 1, "white")], gesture="coat"),
        walker(y + "woman_c", "f", 1.67, 1207, "a woman in a powder-blue cardigan and a grey pencil skirt",
               look(top="dress", top_paint="pastel_blue", lower_paint="grey", **skirt(0.40, (0.19, 0.17), fold=0.008), legs_paint="skin_fair", hair="bob",
                    hair_paint="hair_blonde", skin="skin_fair", shoes="black"), carry=[("bag", 1, "cream")], gesture="hat"),
        walker(y + "woman_d", "f", 1.58, 1208, "an old woman in a dark calf-length coat of the thirties and a small hat",
               look(top="coat", top_paint="ink", shirt="cream", collar="brown", button_paint="black", hat="toque", hat_paints=("ink", "black", "claret"), hair="bun",
                    hair_paint="hair_white", **skirt(0.24, (0.225, 0.215)), lower_paint="ink", legs_paint="skin_tan", shoes="black"),
               carry=[("bag", -1, "black")], old=True, gesture="coat"),
        child(y + "girl_a", "f", 1.28, 1209, "a girl in a mint cotton dress with plaits",
              look(top="dress", top_paint="pastel_mint", lower_paint="pastel_mint", **skirt(0.52, (0.25, 0.24)), legs_paint="skin_fair", hair="plaits",
                   hair_paint="hair_auburn", skin="skin_fair", collar="white", collar_h=0.02, sleeve_len="short")),
        child(y + "boy_a", "m", 1.35, 1210, "a boy in a navy school blazer and grey shorts",
              look(top="jacket", top_paint="navy", shirt="white", tie="cherry", collar="white", lower="shorts", lower_paint="grey", legs_paint="skin", hair_paint="hair_fair",
                   shoes="black")),
        traveller(y + "traveller_m_a", "m", 1.76, 1211, "a man in a brown suit and a trilby with a suitcase",
                  look(top="jacket", top_paint="brown", tie="mustard", collar="white", lower_paint="brown", trouser_r=STRAIGHT, hat="trilby", hat_paints=("brown", "black", "red"),
                       hair_paint="hair_brown", skin="skin_olive"), ("suitcase", 1, "leather")),
        traveller(y + "traveller_f_a", "f", 1.66, 1212, "a woman in a slate-blue coat and a small hat with a bag",
                  look(top="coat", top_paint="slate_blue", shirt="white", collar="white", button_paint="black", hat="toque", hat_paints=("slate_blue", "black", "cream"),
                       hair="bob", hair_paint="hair_dark", **skirt(0.33, (0.24, 0.23)), lower_paint="slate_blue", legs_paint="skin_brown", skin="skin_brown",
                       shoes="black", gloves="white"), ("bag", -1, "black"), gesture="hat"),
        seated(y + "seated_m_a", "m", 1.75, 1213, "a man in a tweed jacket and a flat cap, sitting with a paper",
               look(top="jacket", top_paint="tweed", tie="forest", collar="white", lower_paint="grey", hat="flatcap", hat_paints=("tweed", "tweed", "red"),
                    hair_paint="hair_grey"), read=True, carry=[("paper", 1)]),
        seated(y + "seated_f_a", "f", 1.62, 1214, "a woman in a headscarf and a mac, sitting with a bag on her lap",
               look(top="coat", top_paint="mac_beige", lower="skirt", lower_paint="mac_beige", skirt_cfg=dict(hem=0.30), hat="headscarf",
                    hat_paints=("teal", "teal", "red"), hair="bob", hair_paint="hair_brown", shoes="leather_dark"), extra=[lapbag]),
    ]


def era_1972():
    """The sixties and seventies: flares, wide collars, long hair and beards, minis and maxis, parkas and denim; mustard, orange,
    brown and denim blue."""
    y = "person_1972_"
    return [
        walker(y + "man_a", "m", 1.78, 1301, "a man in a brown suit with wide lapels and a moustache",
               look(top="jacket", top_paint="brown70", top_cfg=dict(BLAZER, vee=(1.43, 1.14, 0.085)), shirt="cream", tie="rust", lower_paint="brown70", trouser_r=STRAIGHT,
                    hair_paint="hair_brown", beard="moustache", shoes="black")),
        walker(y + "man_b", "m", 1.74, 1302, "a man in a khaki parka with its hood down and jeans",
               look(top="jacket", top_paint="khaki_green", top_cfg=PARKA, zip="olive", hood="khaki_green", lower_paint="denim", trouser_r=STRAIGHT, hair="short",
                    hair_paint="hair_fair", skin="skin_fair", sleeve_grow=0.006, shoes="brown")),
        walker(y + "man_c", "m", 1.80, 1303, "a young man in a denim jacket and jeans with long hair and a beard",
               look(top="jacket", top_paint="denim_light", top_cfg=dict(hem=0.90, vee=(1.43, 1.20, 0.07)), shirt="orange70", lower_paint="denim", trouser_r=FLARE,
                    hair="long", hair_paint="hair_brown", beard="full", shoes="brown70", button_paint="steel"), gesture="scratch"),
        walker(y + "man_d", "m", 1.69, 1304, "an old man in a flat cap, a tweed jacket and grey trousers, a stick in his hand",
               look(top="jacket", top_paint="tweed", tie="forest", collar="white", lower_paint="grey", trouser_r=STRAIGHT, hat="flatcap", hat_paints=("grey", "grey", "red"),
                    hair_paint="hair_white", shoes="black"), carry=[("cane", -1)], old=True, gesture="scratch"),
        walker(y + "woman_a", "f", 1.66, 1305, "a young woman in a mustard mini dress with long fair hair",
               look(top="dress", top_paint="mustard", lower_paint="mustard", **skirt(0.66, (0.215, 0.20), fold=0.006), legs_paint="skin_fair", hair="long",
                    hair_paint="hair_blonde", skin="skin_fair", shoes="brown70"), carry=[("bag", 1, "brown70")], gesture="hip"),
        walker(y + "woman_b", "f", 1.64, 1306, "a woman in a mustard coat to below the knee with a shopping basket",
               look(top="frock", top_paint="mustard", top_cfg=dict(LONGCOAT, hem=0.40), shirt="rust", button_paint="brown", **skirt(0.36, (0.23, 0.22)), lower_paint="mustard",
                    legs_paint="skin_tan", hair="bob", hair_paint="hair_dark", skin="skin_olive", shoes="brown70"), carry=[("basket", 1, "oatmeal")], gesture="coat"),
        walker(y + "woman_c", "f", 1.68, 1307, "a woman in brown flared trousers and a cream polo-neck with a shoulder bag",
               look(top="jumper", top_paint="cream", top_grow=0.010, collar="cream", collar_h=0.05, lower="trousers", lower_paint="brown70", trouser_r=FLARE, hair="bob",
                    hair_paint="hair_auburn", shoes="brown70"), carry=[("shoulderbag", 1, "leather")], gesture="hat"),
        walker(y + "woman_d", "f", 1.58, 1308, "an old woman in a headscarf and a beige mac with a shopping basket",
               look(top="coat", top_paint="mac_beige", shirt="cream", button_paint="brown", collar="mac_beige", hat="headscarf", hat_paints=("burgundy", "burgundy", "red"),
                    hair="bob", hair_paint="hair_grey", **skirt(0.30, (0.23, 0.22)), lower_paint="mac_beige", legs_paint="skin_tan", shoes="black"),
               carry=[("basket", 1, "oatmeal")], old=True, gesture="coat"),
        child(y + "girl_a", "f", 1.27, 1309, "a girl in a red pinafore over a mustard jumper",
              look(top="dress", top_paint="red_bright", lower_paint="red_bright", **skirt(0.55, (0.23, 0.22)), legs_paint="brown70", sleeve="mustard", hair="plaits",
                   hair_paint="hair_brown", skin="skin_fair")),
        child(y + "boy_a", "m", 1.36, 1310, "a boy in a teal T-shirt and jeans",
              look(top="jumper", top_paint="teal", sleeve_len="short", lower="trousers", lower_paint="denim", trouser_r=(0.074, 0.056, 0.054, 0.050), hair="bob", hair_paint="hair_fair",
                   skin="skin_fair", shoes="brown70")),
        traveller(y + "traveller_m_a", "m", 1.77, 1311, "a man in a grey suit and a moustache with a suitcase",
                  look(top="jacket", top_paint="grey", top_cfg=BLAZER, shirt="pastel_blue", tie="navy", lower_paint="grey", trouser_r=STRAIGHT, hair="short",
                       hair_paint="hair_dark", beard="moustache", skin="skin_brown", shoes="black"), ("suitcase", 1, "brown70")),
        traveller(y + "traveller_f_a", "f", 1.66, 1312, "a woman in a cherry-red knee-length coat with long hair and a bag",
                  look(top="coat", top_paint="cherry", shirt="cream", button_paint="black", **skirt(0.48, (0.24, 0.23)), lower_paint="cherry", legs_paint="skin_tan",
                       hair="long", hair_paint="hair_auburn", shoes="black"), ("bag", -1, "black")),
        seated(y + "seated_m_a", "m", 1.75, 1313, "a man in a navy anorak and jeans, sitting with a paper",
               look(top="jacket", top_paint="navy", top_cfg=PARKA, zip="grey", lower_paint="denim", trouser_r=STRAIGHT, hair="bob", hair_paint="hair_brown"),
               read=True, carry=[("paper", 1)]),
        seated(y + "seated_f_a", "f", 1.63, 1314, "a woman in an orange jumper and a brown skirt, sitting with a bag on her lap",
               look(top="jumper", top_paint="orange70", lower="skirt", lower_paint="brown70", skirt_cfg=dict(hem=0.30), hair="long", hair_paint="hair_blonde",
                    shoes="brown70"), extra=[lapbag]),
    ]


def era_1992():
    """The eighties and nineties: denim, anoraks, shell suits and sportswear in bright primary colours, baseball caps, white trainers,
    backpacks, shoulder pads and perms."""
    y = "person_1992_"
    return [
        walker(y + "man_a", "m", 1.78, 1401, "a man in a navy suit and a red tie with a briefcase",
               look(top="jacket", top_paint="navy", top_cfg=BLAZER, shirt="white", tie="red_bright", collar="white", lower_paint="navy", trouser_r=STRAIGHT,
                    hair_paint="hair_brown", shoes="black"), carry=[("bag", 1, "black")]),
        walker(y + "man_b", "m", 1.75, 1402, "a man in a purple and teal shell suit, white trainers and a baseball cap",
               look(top="jacket", top_paint="purple", top_cfg=dict(hem=0.86, vee=None, grow=0.020), zip="teal", lower_paint="purple", trouser_r=STRAIGHT,
                    hat="baseball", hat_paints=("red_bright", "red_bright", "red"), hair_paint="hair_dark", shoes="sole_white", soles="sole_white", sleeve_grow=0.004),
               gesture="scratch"),
        walker(y + "man_c", "m", 1.81, 1403, "a young man in a stonewashed denim jacket, jeans and white trainers with a backpack",
               look(top="jacket", top_paint="denim_light", top_cfg=dict(hem=0.88, vee=(1.43, 1.18, 0.07)), shirt="white", lower_paint="denim_light", trouser_r=STRAIGHT,
                    hair="short", hair_paint="hair_black", skin="skin_deep", shoes="sole_white", soles="sole_white", button_paint="steel"),
               carry=[("backpack", 1, "green_bright")], gesture="hip"),
        walker(y + "man_d", "m", 1.70, 1404, "an old man in a beige anorak, a flat cap and grey trousers, a stick in his hand",
               look(top="jacket", top_paint="mac_beige", top_cfg=PARKA, zip="brown", lower_paint="grey", trouser_r=STRAIGHT, hat="flatcap", hat_paints=("tweed", "tweed", "red"),
                    hair_paint="hair_white", shoes="black"), carry=[("cane", -1)], old=True, gesture="scratch"),
        walker(y + "woman_a", "f", 1.67, 1405, "a woman in a fuchsia jacket with shoulder pads, a black skirt to the knee and a perm",
               look(top="jacket", top_paint="fuchsia", top_cfg=dict(BLAZER, grow=0.020), shirt="white", sleeve_grow=0.004, lower_paint="black",
                    **skirt(0.47, (0.205, 0.19), fold=0.006), legs_paint="skin_tan", hair="curly", hair_paint="hair_auburn", shoes="black"),
               carry=[("bag", -1, "black")], gesture="coat"),
        walker(y + "woman_b", "f", 1.64, 1406, "a woman in a big teal jumper and jeans with a carrier bag",
               look(top="jumper", top_paint="teal", top_grow=0.022, sleeve_grow=0.006, lower="trousers", lower_paint="denim", trouser_r=STRAIGHT, hair="curly",
                    hair_paint="hair_dark", skin="skin_brown", shoes="sole_white", soles="sole_white"), carry=[("carrier", 1, "plastic_white")], gesture="hat"),
        walker(y + "woman_c", "f", 1.66, 1407, "a woman in a red hooded cagoule, black leggings and trainers",
               look(top="jacket", top_paint="red_bright", top_cfg=PARKA, zip="navy", hood="red_bright", lower="trousers", lower_paint="black", trouser_r=SLIM,
                    hair="ponytail", hair_paint="hair_blonde", skin="skin_fair", shoes="sole_white", soles="sole_white"), gesture="hip"),
        walker(y + "woman_d", "f", 1.58, 1408, "an old woman with a white perm in a beige mac, a carrier bag in her hand",
               look(top="coat", top_paint="mac_beige", shirt="pastel_blue", button_paint="brown", collar="pastel_blue", hair="curly", hair_paint="hair_white",
                    **skirt(0.32, (0.23, 0.22)), lower_paint="mac_beige", legs_paint="skin_tan", shoes="black"),
               carry=[("carrier", 1, "plastic_blue")], old=True, gesture="coat"),
        child(y + "girl_a", "f", 1.28, 1409, "a girl in a pink T-shirt, purple leggings and trainers with a ponytail",
              look(top="jumper", top_paint="pastel_pink", sleeve_len="short", lower="trousers", lower_paint="purple", trouser_r=(0.072, 0.052, 0.050, 0.040),
                   hair="ponytail", hair_paint="hair_brown", shoes="sole_white", soles="sole_white")),
        child(y + "boy_a", "m", 1.36, 1410, "a boy in a royal-blue sweatshirt, jeans, trainers and a baseball cap",
              look(top="jumper", top_paint="blue_bright", top_grow=0.012, lower="trousers", lower_paint="denim",
                   hat="baseball", hat_paints=("yellow_bright", "blue_bright", "red"), hair_paint="hair_dark", skin="skin_olive", shoes="sole_white", soles="sole_white")),
        traveller(y + "traveller_m_a", "m", 1.77, 1411, "a man in a navy anorak and jeans with a backpack and a suitcase",
                  look(top="jacket", top_paint="navy", top_cfg=PARKA, zip="grey_light", lower_paint="denim", trouser_r=STRAIGHT, hair_paint="hair_fair", skin="skin_fair",
                       shoes="sole_white", soles="sole_white"), ("suitcase", 1, "black_tech"), extra_carry=[("backpack", 1, "red_bright")]),
        traveller(y + "traveller_f_a", "f", 1.67, 1412, "a woman in a beige trench coat with a bob and a bag",
                  look(top="frock", top_paint="mac_beige", top_cfg=dict(LONGCOAT, hem=0.42), button_paint="brown", shirt="white", lower="trousers", lower_paint="black",
                       trouser_r=SLIM, hair="bob", hair_paint="hair_dark", shoes="black"), ("bag", -1, "leather_dark"), gesture="coat"),
        seated(y + "seated_m_a", "m", 1.76, 1413, "a man in a green bomber jacket and jeans, sitting with a paper",
               look(top="jacket", top_paint="khaki_green", top_cfg=dict(hem=0.92, vee=None, grow=0.018), zip="orange70", lower_paint="denim", hair_paint="hair_brown",
                    shoes="sole_white", soles="sole_white"), read=True, carry=[("paper", 1)]),
        seated(y + "seated_f_a", "f", 1.63, 1414, "a woman in a purple jumper and black leggings, sitting with a bag on her lap",
               look(top="jumper", top_paint="purple", top_grow=0.016, lower="trousers", lower_paint="black", trouser_r=SLIM, hair="curly", hair_paint="hair_blonde",
                    shoes="black"), extra=[lapbag]),
    ]


def era_2015():
    """The 2000s to the late 2020s: grey and black puffer jackets, hoodies, skinny jeans, white trainers, phones, headphones,
    backpacks, takeaway coffee; a mixed town."""
    y = "person_2015_"
    return [
        walker(y + "man_a", "m", 1.80, 1501, "a man in a slim navy suit with no tie and a beard, looking at his phone",
               look(top="jacket", top_paint="navy", top_cfg=dict(BLAZER, hem=0.86), shirt="pastel_blue", lower_paint="navy", trouser_r=SLIM, hair_paint="hair_dark",
                    beard="full", shoes="brown"), carry=[("phone", -1)], gesture="phone"),
        walker(y + "man_b", "m", 1.76, 1502, "a man in a black puffer jacket, jeans, white trainers and a grey beanie",
               look(top="jacket", top_paint="black_tech", top_cfg=PUFFER, quilt="puffer_dark", zip="grey", sleeve_grow=0.010, lower_paint="denim_dark", trouser_r=SLIM,
                    hat="beanie", hat_paints=("grey_marl", "grey_marl", "red"), hair_paint="hair_brown", shoes="sole_white", soles="sole_white"),
               carry=[("phone", -1)], gesture="phone"),
        walker(y + "man_c", "m", 1.78, 1503, "a young man in a grey hoodie, black joggers and headphones with a backpack",
               look(top="jumper", top_paint="grey_marl", top_grow=0.016, hood="grey_marl", lower="trousers", lower_paint="black", trouser_r=SLIM, hat="headphones",
                    hat_paints=("black_tech", "black_tech", "red"), hair="short", hair_paint="hair_black", skin="skin_deep", shoes="sole_white", soles="sole_white"),
               carry=[("backpack", 1, "cobalt")], gesture="scratch"),
        walker(y + "man_d", "m", 1.71, 1504, "an old man in a red anorak and beige chinos with a flat cap",
               look(top="jacket", top_paint="red_bright", top_cfg=PARKA, zip="grey_light", lower_paint="sand", trouser_r=STRAIGHT, hat="flatcap", hat_paints=("tweed", "tweed", "red"),
                    hair_paint="hair_white", shoes="brown"), carry=[("cane", -1)], old=True, gesture="scratch"),
        walker(y + "woman_a", "f", 1.68, 1505, "a woman in a long camel coat, skinny jeans and ankle boots with a shoulder bag and a phone",
               look(top="frock", top_paint="camel", top_cfg=dict(LONGCOAT, hem=0.42), shirt="black", button_paint="brown", lower="trousers", lower_paint="denim_dark",
                    trouser_r=SLIM, hair="long", hair_paint="hair_brown", shoes="black"), carry=[("phone", -1), ("shoulderbag", 1, "black")], gesture="phone"),
        walker(y + "woman_b", "f", 1.64, 1506, "a woman in an olive puffer jacket, black leggings and trainers with a takeaway coffee",
               look(top="jacket", top_paint="khaki_green", top_cfg=PUFFER, quilt="olive", zip="black", sleeve_grow=0.010, lower="trousers", lower_paint="black",
                    trouser_r=SLIM, hair="ponytail", hair_paint="hair_blonde", skin="skin_fair", shoes="sole_white", soles="sole_white"),
               carry=[("coffee", 1, "black_tech")], gesture="hat"),
        walker(y + "woman_c", "f", 1.65, 1507, "a woman in a plum headscarf and a long navy coat with a carrier bag",
               look(top="frock", top_paint="ink", top_cfg=dict(LONGCOAT, hem=0.18, vee=(1.43, 1.30, 0.03)), button_paint="black", shirt="ink", lower="skirt",
                    lower_paint="ink", skirt_cfg=dict(hem=0.04, r_hem=(0.24, 0.24), fold_amp=0.012), hat="headscarf", hat_paints=("burgundy", "burgundy", "red"),
                    hair="bob", hair_paint="hair_black", skin="skin_olive", show_shoes=True, shoes="black"), carry=[("carrier", 1, "plastic_white")], gesture="coat"),
        walker(y + "woman_d", "f", 1.59, 1508, "an old woman with short white hair in a lilac anorak and trousers with a carrier bag",
               look(top="jacket", top_paint="pastel_blue", top_cfg=PARKA, zip="white", lower="trousers", lower_paint="grey", trouser_r=STRAIGHT, hair="curly",
                    hair_paint="hair_white", shoes="black"), carry=[("carrier", 1, "plastic_blue")], old=True, gesture="coat"),
        child(y + "girl_a", "f", 1.29, 1509, "a girl in a pink puffer jacket, leggings and trainers with a backpack",
              look(top="jacket", top_paint="pastel_pink", top_cfg=PUFFER, quilt="rose", zip="white", lower="trousers", lower_paint="black",
                   trouser_r=(0.072, 0.052, 0.050, 0.040), hair="ponytail", hair_paint="hair_dark", skin="skin_brown", shoes="sole_white", soles="sole_white"),
              carry=[("backpack", 1, "purple")]),
        child(y + "boy_a", "m", 1.38, 1510, "a boy in a red hoodie, grey joggers and trainers",
              look(top="jumper", top_paint="red_bright", top_grow=0.014, hood="red_bright", lower="trousers", lower_paint="grey_marl", hair_paint="hair_fair",
                   skin="skin_fair", shoes="sole_white", soles="sole_white")),
        traveller(y + "traveller_m_a", "m", 1.79, 1511, "a man in a teal jacket and jeans with a backpack and a wheeled case",
                  look(top="jacket", top_paint="teal", top_cfg=dict(hem=0.84, vee=None, grow=0.018), zip="black", lower_paint="denim", trouser_r=SLIM,
                       hair_paint="hair_brown", beard="full", shoes="sole_white", soles="sole_white"), ("wheelie", 1, "black_tech"),
                  extra_carry=[("backpack", 1, "black_tech")]),
        traveller(y + "traveller_f_a", "f", 1.66, 1512, "a woman in a beige trench coat and jeans with a suitcase and a phone",
                  look(top="frock", top_paint="mac_beige", top_cfg=dict(LONGCOAT, hem=0.42), button_paint="brown", shirt="white", lower="trousers", lower_paint="denim",
                       trouser_r=SLIM, hair="long", hair_paint="hair_dark", skin="skin_brown", shoes="black"), ("wheelie", 1, "teal"),
                  gesture="phone", extra_carry=[("phone", -1)]),
        seated(y + "seated_m_a", "m", 1.77, 1513, "a man in a black puffer jacket sitting with his phone",
               look(top="jacket", top_paint="black_tech", top_cfg=PUFFER, quilt="puffer_dark", zip="grey", lower_paint="denim_dark", trouser_r=SLIM, hair_paint="hair_black",
                    skin="skin_olive", shoes="sole_white", soles="sole_white"), read=True, carry=[("phone", 1)]),
        seated(y + "seated_f_a", "f", 1.63, 1514, "a woman in a red coat and jeans, sitting with a bag on her lap",
               look(top="jacket", top_paint="red_bright", top_cfg=dict(hem=0.80, vee=(1.43, 1.20, 0.06)), shirt="white", lower="trousers", lower_paint="denim", trouser_r=SLIM,
                    hair="long", hair_paint="hair_blonde", shoes="black"), extra=[lapbag]),
    ]


def era_2045():
    """The Quiet, 2030 on: light, simple, practical clothes in white, sand, sage, grey and navy; long light coats, loose trousers,
    cloth bags, bicycles; nobody in a hurry. The old dress as in 2015."""
    y = "person_2045_"
    return [
        walker(y + "man_a", "m", 1.80, 1601, "a man in a long sand coat, loose navy trousers and a sage sling bag",
               look(top="frock", top_paint="sand", top_cfg=dict(OVERCOAT, hem=0.42, vee=(1.43, 1.30, 0.04)), zip="sand", shirt="offwhite", lower_paint="navy",
                    trouser_r=WIDE, hair_paint="hair_dark", shoes="black", soles="sole_white"), carry=[("shoulderbag", 1, "sage")], gesture="watch"),
        walker(y + "man_b", "m", 1.76, 1602, "a man in a sage work jacket and grey trousers",
               look(top="jacket", top_paint="sage", top_cfg=dict(hem=0.82, vee=None, grow=0.016), zip="offwhite", lower_paint="grey", trouser_r=STRAIGHT,
                    hair_paint="hair_brown", skin="skin_brown", shoes="sole_white", soles="sole_white"), gesture="scratch"),
        walker(y + "man_c", "m", 1.79, 1603, "a young man in a rust work jacket and loose sand trousers with a navy backpack",
               look(top="jacket", top_paint="rust45", top_cfg=dict(hem=0.84, vee=None, grow=0.016), zip="rust45", sleeve_grow=0.004, lower="trousers", lower_paint="sand", trouser_r=WIDE, hair="curly", hair_paint="hair_black",
                    skin="skin_deep", shoes="sole_white", soles="sole_white"), carry=[("backpack", 1, "ink")], gesture="hip"),
        walker(y + "man_d", "m", 1.72, 1604, "an old man in a black puffer jacket, beige chinos and a mustard beanie, as in 2015",
               look(top="jacket", top_paint="black_tech", top_cfg=PUFFER, quilt="puffer_dark", zip="grey", lower_paint="sand", trouser_r=STRAIGHT, hair="bald",
                    hair_paint="hair_white", beard="full", beard_paint="hair_white", hat="beanie", hat_paints=("mustard45", "mustard45", "red"), shoes="sole_white", soles="sole_white"), old=True, gesture="scratch"),
        walker(y + "woman_a", "f", 1.69, 1605, "a woman in a long white coat over loose sand trousers, her hair in a bun",
               look(top="frock", top_paint="offwhite", top_cfg=dict(LONGCOAT, hem=0.28, vee=(1.43, 1.28, 0.04)), zip="offwhite", shirt="sand", lower="trousers",
                    lower_paint="sand", trouser_r=WIDE, hair="bun", hair_paint="hair_dark", skin="skin_olive", shoes="black"), gesture="coat"),
        walker(y + "woman_b", "f", 1.65, 1606, "a woman all in sage, loose knit and wide trousers, a cloth bag of shopping",
               look(top="jumper", top_paint="sage", top_grow=0.014, lower="trousers", lower_paint="sage", trouser_r=WIDE, hair="ponytail", hair_paint="hair_auburn",
                    skin="skin_fair", shoes="sole_white", soles="sole_white"), carry=[("carrier", 1, "canvas")], gesture="hat"),
        walker(y + "woman_c", "f", 1.66, 1607, "a woman in a clay jacket and a navy pleated skirt to the knee",
               look(top="jacket", top_paint="clay", top_cfg=dict(hem=0.86, vee=(1.43, 1.24, 0.05)), zip="clay", shirt="offwhite", lower_paint="navy",
                    **skirt(0.46, (0.24, 0.23), fold=0.012, folds=16), legs_paint="skin_brown", skin="skin_brown", hair="long", hair_paint="hair_black", shoes="black"),
               gesture="hip"),
        walker(y + "woman_d", "f", 1.60, 1608, "an old woman in a pale blue puffer and grey trousers with a short white bob, as in 2015",
               look(top="jacket", top_paint="pastel_blue", top_cfg=PUFFER, quilt="cornflower", zip="white", lower="trousers", lower_paint="grey", trouser_r=STRAIGHT,
                    hair="bob", hair_paint="hair_white", shoes="sole_white", soles="sole_white"), carry=[("carrier", 1, "canvas")], old=True, gesture="coat"),
        child(y + "girl_a", "f", 1.28, 1609, "a girl in a cobalt rain jacket with the hood down and navy trousers",
              look(top="jacket", top_paint="cobalt", top_cfg=PARKA, zip="navy", hood="cobalt", lower="trousers", lower_paint="navy",
                   trouser_r=(0.072, 0.052, 0.050, 0.040), hair="plaits", hair_paint="hair_blonde", skin="skin_fair", shoes="sole_white", soles="sole_white")),
        child(y + "boy_a", "m", 1.37, 1610, "a boy in a sage T-shirt and sand shorts",
              look(top="jumper", top_paint="sage", sleeve_len="short", lower="shorts", lower_paint="sand", legs_paint="skin_olive", skin="skin_olive", hair="curly",
                   hair_paint="hair_dark", shoes="sole_white", soles="sole_white")),
        traveller(y + "traveller_m_a", "m", 1.78, 1611, "a man in a grey coat with a backpack and a suitcase",
                  look(top="frock", top_paint="grey", top_cfg=dict(OVERCOAT, hem=0.46, vee=(1.43, 1.30, 0.04)), zip="grey", shirt="navy", lower_paint="navy",
                       trouser_r=STRAIGHT, hair_paint="hair_fair", skin="skin_fair", shoes="black"), ("wheelie", 1, "sage"), extra_carry=[("backpack", 1, "ink")]),
        traveller(y + "traveller_f_a", "f", 1.67, 1612, "a woman in a sage coat and mustard headphones with a wheeled case",
                  look(top="frock", top_paint="sage", top_cfg=dict(LONGCOAT, hem=0.40), zip="sage", shirt="offwhite", lower="trousers", lower_paint="ink", trouser_r=SLIM,
                       hat="headphones", hat_paints=("mustard45", "mustard45", "red"), hair="long", hair_paint="hair_brown", shoes="sole_white", soles="sole_white"),
                  ("wheelie", 1, "offwhite"), gesture="hat"),
        seated(y + "seated_m_a", "m", 1.76, 1613, "a man in a sage knit and loose trousers, sitting with a slate in his hands",
               look(top="jumper", top_paint="sage", top_grow=0.012, lower_paint="ink", trouser_r=WIDE, hair_paint="hair_grey", beard="full", beard_paint="hair_grey",
                    shoes="black"), read=True, carry=[("phone", 1)]),
        seated(y + "seated_f_a", "f", 1.63, 1614, "a woman in a sage dress, sitting with a bag on her lap",
               look(top="dress", top_paint="sage", lower="skirt", lower_paint="sage", skirt_cfg=dict(hem=0.30), hair="bob", hair_paint="hair_black", skin="skin_deep",
                    shoes="black"), extra=[lapbag]),
    ]


def staff(base, aid, about, outfit, **more):
    """A working figure of the 1905 cast (its tools, its clips) in the clothes of another era."""
    sp = dict(A.OLD_CAST[base])
    sp.update(id=aid, about=about, outfit=outfit, **more)
    return sp


def era_staff():
    """Railway staff and workers: 1955 (dark uniform, peaked cap; overalls), 1992 (hi-vis orange over navy; hard hats on site),
    2045 (hi-vis yellow over grey). The 1905 cast covers the years before 1930."""
    out = []
    for y, uni, vest, cap, skin in (("1955", "ink", None, ("ink", "black", "red"), "skin_tan"), ("1992", "navy", "hivis_orange", None, "skin_brown"),
                                    ("2045", "grey", "hivis_yellow", None, "skin_olive")):
        p = f"person_{y}_"
        hatted = dict(hat="peaked", hat_paints=cap) if cap else dict(hair="short")
        out += [
            staff("person_guard_a", p + "guard_a", f"a railway guard of {y} with his flag",
                  look(top="jacket", top_paint=uni, top_cfg=dict(hem=0.82, vee=(1.43, 1.24, 0.05)), shirt="white", tie="black", collar="white", lower_paint=uni,
                       trouser_r=STRAIGHT, hair_paint="hair_dark", shoes="black", button_paint="steel" if y != "1955" else "brass", **hatted,
                       **({"vest": vest} if vest else {}))),
            staff("person_porter_a", p + "porter_a", f"a station porter of {y} with a sack truck",
                  look(top="jacket", top_paint=uni, top_cfg=dict(hem=0.84, vee=None, grow=0.016), zip="grey", lower_paint=uni, trouser_r=STRAIGHT,
                       hair_paint="hair_brown", skin=skin, shoes="black", **({"vest": vest} if vest else {"hat": "peaked", "hat_paints": cap}))),
            staff("person_stationmaster_a", p + "stationmaster_a", f"the station manager of {y}",
                  look(top="jacket", top_paint="black" if y == "1955" else uni, top_cfg=BLAZER, shirt="white", tie="black" if y == "1955" else "red_bright",
                       collar="white", lower_paint="charcoal", trouser_r=STRAIGHT, hair_paint="hair_grey", shoes="black", button_paint="brass",
                       **(dict(hat="peaked", hat_paints=("black", "ochre", "red")) if y == "1955" else {}))),
            staff("person_labourer_a", p + "labourer_a", f"a labourer of {y} with a shovel",
                  look(top="jacket", top_paint="ink" if y == "1955" else uni, top_cfg=dict(hem=0.84, vee=(1.43, 1.30, 0.05)), shirt="grey_light", lower_paint="brown" if y == "1955" else "navy",
                       trouser_r=STRAIGHT, hair_paint="hair_brown", skin=skin, shoes="leather_dark",
                       **(dict(hat="flatcap", hat_paints=("grey", "grey", "red")) if y == "1955" else dict(hat="hardhat", hat_paints=("offwhite" if y == "1992" else "yellow_bright", "red", "red"), vest=vest)))),
            staff("person_farmhand_a", p + "farmhand_a", f"a farm hand of {y} with a hoe",
                  look(top="jumper", top_paint={"1955": "khaki", "1992": "navy", "2045": "sage"}[y], top_grow=0.012, lower_paint={"1955": "brown", "1992": "denim", "2045": "olive"}[y],
                       lower="trousers", trouser_r=STRAIGHT, hair_paint="hair_fair", skin="skin_tan", shoes="leather_dark",
                       **({"hat": "flatcap", "hat_paints": ("tweed", "tweed", "red")} if y == "1955" else {"hat": "baseball", "hat_paints": ("forest", "forest", "red")} if y == "1992" else {}))),
            staff("person_angler_a", p + "angler_a", f"an angler of {y} with his rod",
                  look(top="jacket", top_paint={"1955": "khaki_green", "1992": "forest", "2045": "olive"}[y], top_cfg=PARKA, zip="brown", lower_paint="khaki" if y == "1955" else "grey",
                       trouser_r=STRAIGHT, hair_paint="hair_grey", shoes="leather_dark", **({"hat": "flatcap", "hat_paints": ("khaki", "khaki", "red")} if y != "2045" else {"hat": "beanie", "hat_paints": ("rust45", "rust45", "red")}))),
        ]
    return out


ERAS = {"1870": era_1870, "1930": era_1930, "1955": era_1955, "1972": era_1972, "1992": era_1992, "2015": era_2015, "2045": era_2045}


def cast(years=None):
    out = []
    for y, fn in ERAS.items():
        if years is None or y in years:
            out += fn()
    if years is None or "staff" in years:
        out += era_staff()
    if years is None or "prams" in years:
        out += era_prams()
    for sp in out:
        sp.setdefault("lods", A.LODS)
    return out


# ---------------------------------------------------------------- preview: the sculpts only, coloured by paint, one row per era (on the build PC)

def preview(years, out_base):
    """No rig, no bakes: each figure sculpted in a relaxed stance, its vertices coloured by paint, one era to a row, on the review
    stage, close (profile and three-quarter) and from the game camera. For judging silhouette and colour before the real build."""
    import bpy
    import figure
    import stage
    for o in list(bpy.data.objects):          # the factory scene's cube, camera and light
        bpy.data.objects.remove(o, do_unlink=True)
    obs, rows = [], []
    for r, y in enumerate(years):
        specs = ERAS[y]()
        rows.append(len(specs))
        for i, sp in enumerate(specs):
            s = dict(sp)
            s["pose"] = s.get("bind") or dict(weight=1 if i % 2 else -1, head=(8 * ((i % 3) - 1), 0, 0), arm_l=("fk", 2, 7, 12, 3), arm_r=("fk", -3, 7, 10, 3))
            high, info = figure.build_person(s, voxel=float(C.ARGS.get("voxel", 0.006)))
            mat = bpy.data.materials.new("pv_" + sp["id"])
            mat.use_nodes = True
            nt = mat.node_tree
            attr = nt.nodes.new("ShaderNodeVertexColor")
            attr.layer_name = "paint"
            bsdf = nt.nodes.get("Principled BSDF")
            bsdf.inputs["Roughness"].default_value = 0.85
            nt.links.new(attr.outputs["Color"], bsdf.inputs["Base Color"])
            high.data.materials.clear()
            high.data.materials.append(mat)
            high.location = (r * 3.2, -i * 0.95, 0.0)
            high.rotation_euler = (0.0, 0.0, 0.0)
            obs.append(high)
            print("PREVIEW", sp["id"], len(high.data.polygons), flush=True)
    bpy.context.view_layer.update()
    n = max(rows)
    span = 0.95 * (n - 1)
    nr = len(years)
    tall = 1.8
    width = span + 1.55 * tall
    height = 1.56 * tall + (nr - 1) * 3.2 * 0.345
    centre = ((nr - 1) * 3.2 / 2, -span / 2, 0.44 * tall)
    stage.shoot(obs, out_base + "_side.jpg", (width * 135.0 / 36.0, 135.0, 8.0, 20.0), centre, az=270.0, res=(2560, int(2560 * height / width)), samples=32,
                sun=stage.CLOSE)
    for o in obs:
        o.rotation_euler = (0.0, 0.0, math.radians(-90.0))           # facing the camera
    bpy.context.view_layer.update()
    stage.shoot(obs, out_base + "_front.jpg", (width * 135.0 / 36.0, 135.0, 8.0, 20.0), centre, az=270.0, res=(2560, int(2560 * height / width)), samples=32,
                sun=stage.CLOSE)
    for o in obs:
        o.rotation_euler = (0.0, 0.0, math.radians(-90.0 + 37.0 * ((hash(o.name) % 7) - 3)))
    bpy.context.view_layer.update()
    stage.shoot(obs, out_base + "_game.jpg", "near", centre, az=225.0, res=(1920, 1080), samples=32)
    stage.shoot(obs, out_base + "_far.jpg", "mid", centre, az=225.0, res=(1920, 1080), samples=32)


def main():
    if "preview" in C.ARGS:
        years = C.ARGS["preview"].split(",")
        preview(years, C.wb.out("wardrobe", "preview_" + "_".join(years)))
        return
    C.reset()
    done = []
    for spec in cast():
        if not C.only(spec["id"]):
            continue
        try:
            A.build(spec)
            done.append(spec["id"])
        except Exception as e:  # noqa: BLE001
            import traceback
            traceback.print_exc()
            C.SUMMARY[spec["id"]] = {"id": spec["id"], "error": repr(e)}
    C.write_summary("summary_wardrobe.json")
    if "strips" in C.ARGS:
        for aid in done:
            A.strips([aid], portrait="portrait" in C.ARGS)


if __name__ == "__main__":
    main()
