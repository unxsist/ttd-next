"""The species of the flora area: one table per species (how it grows, what its leaves and bark are), and
build_<species>(seed, tid). The numbers are the tree's habit in plain terms:

  trunk    len (m, or a fraction of the height below 1; 9999 = to the top: an excurrent tree), r (radius at breast height)
  crown    z0 (where it starts: fraction of height), width (crown width / height), profile [(height 0..1, radius 0..1)]
  levels   one dict per branching order under the trunk:
             count or per_m (shoots per parent, or per metre of parent), span (where on the parent, 0 = base, 1 = tip),
             angle (degrees from the parent's direction, at the low and the high end of the span), jit (its scatter),
             len (m) or rel (of the parent's length), taper (how much shorter toward the parent's tip),
             segs, up (turn to the sky; negative: down), sag, wig (crookedness), hang (weeping), lift, out,
             phyllo ("spiral" or "planar"), whorl + whorl_gap (conifers), dead (share of dead shoots),
             sides (tube sides), smooth (subdivision passes)
  leaves   atlas (the specimen sheet in art/2d/flora), stations (where the outline polygon is measured: one = a kite of
           2 triangles, two = a hexagon of 4), size (leaf length, m), on {order: leaves per metre}, tip_tuft (extra leaves
           at each shoot end), angle, lift, out, roll, fold, curl, shade (sky light below which leaves are shed)
"""
import fl

DOME = [(0.0, 0.52), (0.07, 0.86), (0.26, 1.0), (0.55, 0.95), (0.78, 0.72), (0.92, 0.42), (1.0, 0.08)]
OVOID = [(0.0, 0.42), (0.10, 0.80), (0.35, 1.0), (0.60, 0.95), (0.80, 0.70), (0.93, 0.40), (1.0, 0.08)]

# the fine orders most broadleaf trees share: sub-branches, branchlets, twigs
def fine(k=1.0, wig=0.2, phyllo="spiral", lift=0.12, dead=0.02):
    return [
        dict(per_m=3.2 * k, span=(0.12, 1.0), angle=(62, 40), jit=14, rel=(0.34, 0.66), taper=0.45, segs=5, up=0.25, wig=wig, lift=lift, out=0.2,
             sides=4, drop=0.35, dead=dead, phyllo=phyllo),
        dict(per_m=6.5 * k, span=(0.08, 1.0), angle=(58, 38), jit=15, rel=(0.30, 0.56), taper=0.4, segs=2, up=0.2, wig=wig, lift=lift, out=0.1,
             sides=3, drop=0.25, dead=dead, phyllo=phyllo),
        dict(per_m=13.0 * k, span=(0.06, 1.0), angle=(52, 34), jit=16, rel=(0.30, 0.60), taper=0.35, segs=1, lift=lift, sides=3, min_len=0.03, phyllo=phyllo),
    ]


OAK = dict(
    species="oak", slot_bark="m_bark_oak", slot_leaf="foliage_oak", height=(17.5, 20.5), r_tip=0.0026,
    trunk=dict(len=(3.6, 4.8), segs=6, r=0.58, lean=0.05, wig=0.035, up=0.2, flare=0.75, flare_h=0.55, buttress=6, sides=14, smooth=1),
    crown=dict(z0=0.09, width=(0.92, 1.08), profile=DOME, bump=0.26, bites=1),
    levels=[
        dict(count=(7, 9), span=(0.52, 1.0), angle=(74, 10), jit=7, len=(7.8, 11.0), taper=0.0, segs=10, up=0.5, sag=0.12, wig=0.17,
             sides=9, smooth=1),
        dict(per_m=1.7, span=(0.20, 1.0), angle=(66, 40), jit=12, rel=(0.42, 0.80), taper=0.45, segs=7, up=0.35, wig=0.19, lift=0.12, out=0.3,
             sides=6, smooth=1, drop=0.3, dead=0.02),
    ] + fine(0.86, wig=0.2, dead=0.03),
    leaves=dict(atlas="leaf_oak", stations=(0.32, 0.70), size=0.135, on={5: 14.0, 4: 7.0}, tip_tuft=3.0, tipward=0.6, angle=58, lift=0.05,
                out=0.3, roll=34, fold=0.14, curl=0.2, shade=(0.05, 0.26), weights=(1, 0.8, 1, 0.5, 1, 1, 0.12, 0.8), patchy=0.35,
                rough=0.52, through=0.42, gain=(1.5, 1.42, 1.3), sat=0.92, normal_blend=0.4, ao_floor=0.5),
    bark=dict(src="bark_oak", tile_m=0.8),
    twig_tint=(0.78, 0.72, 0.68), algae_amount=0.7,
)

# Weeping willow: a short thick trunk, limbs that arch up and out, and thousands of whips hanging nearly to the ground.
WILLOW = dict(
    species="willow", slot_bark="m_bark_willow", slot_leaf="foliage_willow", height=(12.0, 14.5), r_tip=0.0042, sway_from=0.6,
    trunk=dict(len=(2.3, 3.0), segs=5, r=0.48, lean=0.10, wig=0.05, up=0.2, flare=0.7, flare_h=0.5, buttress=5, sides=12, smooth=1),
    crown=dict(z0=0.04, width=(1.0, 1.18), profile=[(0.0, 0.80), (0.25, 1.0), (0.6, 0.97), (0.85, 0.66), (1.0, 0.12)], bump=0.2),
    levels=[
        dict(count=(7, 9), span=(0.55, 1.0), angle=(64, 3), jit=8, len=(6.0, 8.5), taper=0.0, segs=9, up=0.3, sag=0.28, wig=0.14, sides=8, smooth=1),
        dict(per_m=1.5, span=(0.25, 1.0), angle=(58, 36), jit=12, rel=(0.40, 0.72), taper=0.4, segs=6, up=0.25, sag=0.32, wig=0.16, out=0.3,
             sides=5, smooth=1, drop=0.3),
        dict(per_m=2.8, span=(0.15, 1.0), angle=(52, 34), jit=14, rel=(0.34, 0.62), taper=0.4, segs=4, sag=0.4, wig=0.16, out=0.25, sides=3, drop=0.3),
        dict(per_m=8.0, span=(0.08, 1.0), angle=(62, 40), jit=16, len=(1.8, 5.2), taper=0.25, segs=7, hang=0.36, wig=0.035, out=0.2, sides=3,
             min_len=0.3, floor=0.35),
    ],
    leaves=dict(atlas="leaf_willow", stations=(0.48,), size=0.14, widen=1.45, on={4: 25.0, 3: 14.0}, tipward=0.95, angle=32, angle_jit=14, lift=-0.1,
                out=0.1, roll=70, fold=0.2, curl=0.25, shade=(0.02, 0.14), from_=0.05, rough=0.5, through=0.48, gain=(1.38, 1.38, 1.2), sat=0.9,
                normal_blend=0.45, ao_floor=0.55, face_out=1.2, k=0.4),
    bark=dict(src="bark_oak", tile_m=0.9, gain=(1.05, 1.0, 0.92), sat=0.85, tag="_willow"),
    twig_tint=(1.25, 1.12, 0.6), algae_amount=0.9,                         # the whips are yellow-olive
)

# Lombardy poplar: a column. The trunk runs to the top and every branch turns up to hug it.
POPLAR = dict(
    species="poplar", slot_bark="m_bark_poplar", slot_leaf="foliage_poplar", height=(19.0, 22.0), r_tip=0.0034, sway_from=0.12,
    trunk=dict(len=(9999, 9999), segs=14, r=0.34, lean=0.02, wig=0.012, up=0.4, flare=0.5, flare_h=0.4, buttress=5, sides=12, smooth=1),
    crown=dict(z0=0.06, width=(0.19, 0.235), profile=[(0.0, 0.5), (0.12, 0.86), (0.4, 1.0), (0.7, 0.9), (0.9, 0.55), (1.0, 0.07)], bump=0.12),
    levels=[
        dict(per_m=2.7, span=(0.07, 0.97), angle=(34, 14), jit=6, len=(4.8, 7.5), len_z=[(0, 0.7), (0.3, 1.0), (0.7, 0.75), (1.0, 0.28)], taper=0.0,
             segs=7, up=1.3, wig=0.06, sides=5, smooth=1),
        dict(per_m=2.3, span=(0.15, 1.0), angle=(32, 18), jit=8, rel=(0.25, 0.5), taper=0.4, segs=4, up=0.9, wig=0.08, sides=3),
        dict(per_m=5.0, span=(0.1, 1.0), angle=(36, 22), jit=10, rel=(0.3, 0.52), taper=0.4, segs=2, up=0.5, wig=0.08, sides=3),
        dict(per_m=9.0, span=(0.08, 1.0), angle=(42, 26), jit=12, rel=(0.3, 0.55), taper=0.3, segs=1, sides=3, min_len=0.03),
    ],
    leaves=dict(atlas="leaf_poplar", stations=(0.25, 0.55), size=0.085, on={4: 16.0, 3: 9.0}, tip_tuft=3.0, tipward=0.7, angle=62, lift=-0.25,
                out=0.35, roll=55, fold=0.1, curl=0.15, stalk=0.03, shade=(0.04, 0.22), rough=0.42, through=0.42, gain=(1.5, 1.45, 1.3), sat=0.9,
                normal_blend=0.4, ao_floor=0.5, blade=0.3),
    bark=dict(src="bark_oak", tile_m=0.9, gain=(1.12, 1.1, 1.08), sat=0.6, tag="_poplar"),
    twig_tint=(0.95, 0.88, 0.7), algae_amount=0.5,
)

# Norway spruce: whorls of branches that droop and lift at the tip, side shoots hanging from them in flat combs, every shoot
# clothed in needles (slivers cut from photographed sprays, laid along the shoots and crossed). One of 800 on the map: kept cheap.
SPRUCE = dict(
    species="spruce", evergreen=True, slot_bark="m_bark_spruce", slot_leaf="foliage_spruce", height=(18.0, 24.0), r_tip=0.004, sway_from=0.1, voxel=0.4,
    trunk=dict(len=(9999, 9999), segs=14, r=0.27, lean=0.012, wig=0.008, up=0.4, flare=0.45, flare_h=0.4, buttress=5, sides=10, smooth=1),
    crown=dict(z0=0.07, width=(0.29, 0.35), profile=[(0.0, 0.72), (0.07, 1.0), (0.5, 0.60), (0.85, 0.22), (1.0, 0.02)], bump=0.12),
    levels=[
        dict(whorl=5, whorl_gap=0.60, span=(0.085, 0.985), angle=(104, 52), jit=6, len=(4.4, 5.2), len_z=[(0, 1.0), (0.5, 0.62), (0.85, 0.26), (1.0, 0.06)],
             taper=0.0, segs=6, up=-0.35, sag=-0.42, wig=0.04, sides=4, dead=0.03),
        dict(per_m=8.5, span=(0.12, 1.0), angle=(60, 42), jit=9, phyllo="planar", phi_jit=0.35, rel=(0.24, 0.44), taper=0.5, segs=2, sag=0.6, sides=3,
             min_len=0.08),
        dict(per_m=12.5, span=(0.15, 1.0), angle=(52, 36), jit=10, phyllo="planar", phi_jit=0.5, len=(0.10, 0.28), taper=0.3, segs=1, lift=-0.45, sides=3,
             min_len=0.05, nomesh=True, clip=False),
    ],
    leaves=dict(atlas="spray_spruce", what="needle-clad shoots", stations=(0.18, 0.8), strip=(0.125, 0.105), area_gain=1.7, size=0.21, on={3: 3.5, 2: 5.0, 1: 4.0},
                tip_tuft=0.5, tipward=1.0, angle=9, angle_jit=8, lift=-0.05, out=0.05, roll=90, fold=0.03, curl=0.12, shade=(0.03, 0.14), rough=0.7,
                through=0.1, gain=(0.98, 1.16, 0.92), sat=0.85, normal_blend=0.45, ao_floor=0.42, tint_level=1, tint_var=0.05, from_=0.1,
                size_var=(0.75, 1.2)),
    bark=dict(src="bark_spruce", tile_m=0.8),
    twig_tint=(0.82, 0.7, 0.6), algae_amount=0.5,
)

# Scots pine: a bare leaning trunk, orange high up, and a flat, open crown of a few crooked limbs with needle brushes at the shoot ends.
PINE = dict(
    species="pine", evergreen=True, slot_bark="m_bark_pine", slot_leaf="foliage_pine", height=(16.5, 20.0), r_tip=0.004, sway_from=0.5,
    trunk=dict(len=(0.84, 0.9), segs=12, r=0.27, lean=0.07, wig=0.03, up=0.25, flare=0.5, flare_h=0.4, buttress=4, sides=12, smooth=1),
    crown=dict(z0=0.55, width=(0.50, 0.62), profile=[(0.0, 0.3), (0.2, 0.85), (0.55, 1.0), (0.82, 0.86), (1.0, 0.35)], bump=0.3, bites=1),
    levels=[
        dict(count=(11, 14), span=(0.62, 1.0), angle=(88, 26), jit=10, len=(3.2, 5.6), taper=0.0, segs=6, up=0.45, wig=0.22, sides=6, smooth=1, dead=0.1,
             extra=dict(count=(3, 5), span=(0.30, 0.62), angle=(80, 70), len=(0.5, 1.9), dead=1.0, up=-0.1, clip=False)),     # dead snags down the trunk
        dict(per_m=2.3, span=(0.2, 1.0), angle=(62, 40), jit=14, rel=(0.36, 0.66), taper=0.4, segs=4, up=0.35, wig=0.2, sides=4, dead=0.04),
        dict(per_m=4.6, span=(0.15, 1.0), angle=(58, 38), jit=14, rel=(0.36, 0.62), taper=0.4, segs=3, up=0.3, wig=0.16, sides=3),
        dict(per_m=11.0, span=(0.1, 1.0), angle=(50, 30), jit=14, rel=(0.4, 0.66), taper=0.3, segs=1, lift=0.3, sides=3, min_len=0.05),
    ],
    # a needle brush is a dense core (strips cut from the photographed brushes, crossed round the shoot) and a fringe of needle bundles
    leaves=dict(atlas="tuft_pine", what="needle brushes and bundles", stations=(0.2, 0.75), strip=(0.2, 0.17), area_gain=1.7, size=0.15, on={4: 9.0, 3: 3.0},
                tip_tuft=2.6, tipward=0.6, angle=14, angle_jit=10, lift=0.2, out=0.05, roll=90, fold=0.02, curl=0.05, shade=(0.03, 0.16), rough=0.65,
                through=0.12, gain=(1.0, 1.12, 0.95), sat=0.85, normal_blend=0.45, ao_floor=0.45, blade=0.35, size_var=(0.75, 1.15)),
    leaves_more=[dict(stations=(0.4,), strip=(0.1,), size=0.085, on={4: 40.0, 3: 0.0}, tip_tuft=12.0, angle=48, angle_jit=20)],
    bark=dict(src="bark_pine", tile_m=1.25),
    twig_tint=(0.7, 0.62, 0.55), algae_amount=0.2, base_tint=(7.0, (0.62, 0.52, 0.5)),       # grey-brown plates low down, orange above
)

# Common lime: tall, narrow-domed, dense with fine twigs, leaves in flat layered sprays. (Its skirt of basal sprouts is not built yet.)
LIME = dict(
    species="lime", slot_bark="m_bark_lime", slot_leaf="foliage_lime", height=(20.0, 24.0), r_tip=0.0026, sway_from=0.3,
    trunk=dict(len=(0.5, 0.62), segs=10, r=0.44, lean=0.02, wig=0.02, up=0.3, flare=0.6, flare_h=0.5, buttress=6, sides=12, smooth=1),
    crown=dict(z0=0.12, width=(0.56, 0.66), profile=OVOID, bump=0.16),
    levels=[
        dict(count=(13, 16), span=(0.24, 1.0), angle=(64, 10), jit=8, len=(5.5, 8.5), taper=0.0, segs=8, up=0.6, sag=0.16, wig=0.1, sides=7, smooth=1),
        dict(per_m=1.7, span=(0.2, 1.0), angle=(56, 36), jit=12, rel=(0.36, 0.66), taper=0.45, segs=6, up=0.2, sag=0.2, wig=0.14, out=0.3, sides=5,
             smooth=1, drop=0.3),
    ] + fine(1.0, wig=0.14, phyllo="planar", lift=0.05, dead=0.01),
    leaves=dict(atlas="leaf_lime", stations=(0.22, 0.58), size=0.11, on={5: 20.0, 4: 9.0}, tip_tuft=2.6, tipward=0.8, phyllo="planar", angle=60, lift=-0.1,
                out=0.3, roll=28, fold=0.08, curl=0.2, stalk=0.02, shade=(0.05, 0.26), patchy=0.25, rough=0.5, through=0.45, gain=(1.42, 1.4, 1.25),
                sat=0.9, normal_blend=0.4, ao_floor=0.5, blade=0.3),
    bark=dict(src="bark_oak", tile_m=0.9, gain=(1.0, 1.0, 1.0), sat=0.55, tag="_lime"),
    twig_tint=(0.85, 0.7, 0.6), algae_amount=0.8,
)

# Silver birch: a slender white stem to the top, ascending branches, and fine dark twigs that hang.
BIRCH = dict(
    species="birch", slot_bark="m_bark_birch", slot_leaf="foliage_birch", height=(14.0, 18.0), r_tip=0.0034, sway_from=0.2, voxel=0.4,
    trunk=dict(len=(9999, 9999), segs=12, r=0.165, lean=0.05, wig=0.028, up=0.35, flare=0.4, flare_h=0.3, buttress=4, sides=10, smooth=1),
    crown=dict(z0=0.24, width=(0.36, 0.46), profile=[(0.0, 0.3), (0.15, 0.8), (0.4, 1.0), (0.7, 0.8), (0.9, 0.45), (1.0, 0.06)], bump=0.32),
    levels=[
        dict(per_m=1.9, span=(0.27, 0.97), angle=(52, 24), jit=8, len=(2.6, 4.0), len_z=[(0, 1.0), (0.6, 0.8), (1.0, 0.35)], taper=0.0, segs=6, up=0.5,
             sag=0.3, wig=0.1, sides=5, smooth=1),
        dict(per_m=2.7, span=(0.15, 1.0), angle=(52, 36), jit=10, rel=(0.36, 0.62), taper=0.4, segs=4, sag=0.5, wig=0.12, sides=3),
        dict(per_m=7.5, span=(0.1, 1.0), angle=(52, 36), jit=12, rel=(0.4, 0.72), taper=0.35, segs=4, hang=0.10, sag=0.5, wig=0.08, sides=3),
        dict(per_m=17.0, span=(0.08, 1.0), angle=(55, 38), jit=14, len=(0.3, 0.95), taper=0.3, segs=3, hang=0.3, wig=0.05, sides=3, min_len=0.1),
    ],
    leaves=dict(atlas="leaf_birch", stations=(0.2, 0.52), size=0.066, on={4: 22.0, 3: 5.0}, tipward=0.95, angle=58, lift=-0.3, out=0.2, roll=55, fold=0.1,
                curl=0.15, stalk=0.015, shade=(0.03, 0.16), rough=0.45, through=0.5, gain=(1.42, 1.4, 1.2), sat=0.9, normal_blend=0.4, ao_floor=0.55,
                blade=0.3),
    bark=dict(src="bark_birch", tile_m=0.8, normal=0.9),
    twig_tint=(0.36, 0.27, 0.27), algae_amount=0.3, base_tint=(1.3, (0.42, 0.4, 0.38)),
)

# Beech: a tall smooth grey trunk, limbs that rise steeply and arch over, leaves in flat layered sprays.
BEECH = dict(
    species="beech", slot_bark="m_bark_beech", slot_leaf="foliage_beech", height=(20.0, 24.0), r_tip=0.0024,
    trunk=dict(len=(4.6, 6.0), segs=7, r=0.5, lean=0.02, wig=0.02, up=0.3, flare=0.9, flare_h=0.6, buttress=7, sides=14, smooth=1, wobble=0.04),
    crown=dict(z0=0.13, width=(0.60, 0.70), profile=DOME, bump=0.18),
    levels=[
        dict(count=(9, 11), span=(0.58, 1.0), angle=(54, 6), jit=7, len=(9.5, 13.0), taper=0.0, segs=10, up=0.4, sag=0.22, wig=0.09, sides=9, smooth=1,
             wobble=0.03),
        dict(per_m=2.0, span=(0.22, 1.0), angle=(60, 38), jit=10, rel=(0.4, 0.74), taper=0.45, segs=7, up=0.1, sag=0.25, wig=0.12, out=0.3, flat=0.5,
             sides=6, smooth=1, drop=0.3, phyllo="planar"),
    ] + fine(0.7, wig=0.13, phyllo="planar", lift=0.0, dead=0.01),
    leaves=dict(atlas="leaf_beech", fallback="leaf_lime", stations=(0.46,), size=0.10, on={5: 30.0, 4: 13.0}, tip_tuft=3.6, tipward=0.8, phyllo="planar",
                angle=55, lift=-0.05, out=0.3, roll=22, fold=0.08, curl=0.14, shade=(0.05, 0.26), patchy=0.2, rough=0.42, through=0.45,
                gain=(1.42, 1.4, 1.25), sat=0.9, normal_blend=0.4, ao_floor=0.5),
    bark=dict(src="bark_smooth", fallback="bark_oak", tile_m=0.9, normal=0.5, gain=(1.25, 1.25, 1.25), sat=0.4, tag="_beech"),
    twig_tint=(0.7, 0.6, 0.55), algae_amount=1.0,
)

# An old orchard apple: short crooked trunk, low spreading limbs, a mass of short spurs; blossom on the spur tips in spring.
APPLE = dict(
    species="apple", slot_bark="m_bark_apple", slot_leaf="foliage_apple", height=(5.2, 6.8), r_tip=0.002, voxel=0.25, sway_from=0.8,
    trunk=dict(len=(1.45, 1.9), segs=5, r=0.17, lean=0.16, wig=0.08, up=0.2, flare=0.5, flare_h=0.25, buttress=4, sides=10, smooth=1),
    crown=dict(z0=0.22, width=(1.02, 1.22), profile=[(0.0, 0.6), (0.2, 1.0), (0.6, 0.92), (0.85, 0.6), (1.0, 0.12)], bump=0.25),
    levels=[
        dict(count=(5, 7), span=(0.7, 1.0), angle=(72, 22), jit=10, len=(2.4, 3.6), taper=0.0, segs=6, up=0.4, sag=0.25, wig=0.22, sides=7, smooth=1),
        dict(per_m=3.6, span=(0.2, 1.0), angle=(62, 40), jit=14, rel=(0.4, 0.76), taper=0.4, segs=5, up=0.3, wig=0.22, out=0.3, sides=5, smooth=1, dead=0.03),
        dict(per_m=7.0, span=(0.12, 1.0), angle=(60, 40), jit=14, rel=(0.36, 0.62), taper=0.4, segs=3, up=0.3, wig=0.2, sides=3, dead=0.03),
        dict(per_m=13.0, span=(0.08, 1.0), angle=(58, 38), jit=16, rel=(0.3, 0.56), taper=0.35, segs=2, up=0.2, wig=0.18, sides=3),
        dict(per_m=24.0, span=(0.05, 1.0), angle=(62, 40), jit=18, len=(0.04, 0.13), taper=0.2, segs=1, sides=3, min_len=0.02, clip=False),
    ],
    leaves=dict(atlas="leaf_apple", fallback="leaf_lime", stations=(0.3, 0.66), size=0.085, on={5: 30.0, 4: 16.0}, tip_tuft=5.0, tipward=0.6, angle=55,
                lift=0.1, out=0.3, roll=36, fold=0.2, curl=0.15, shade=(0.05, 0.24), patchy=0.25, rough=0.55, through=0.42, gain=(1.35, 1.35, 1.2),
                sat=0.88, normal_blend=0.4, ao_floor=0.5),
    # the clusters stand proud of the leaves on the spur ends, so the tree is white from outside while the leaves are still small
    blossom=dict(atlas="blossom_apple", key="blue", what="blossom clusters", stations=(0.5,), size=0.095, on={5: 4.0, 4: 5.0}, tip_tuft=3.2,
                 tipward=0.4, angle=30, lift=0.5, out=0.8, roll=60, fold=0.05, curl=0.05, stalk=0.03, share=0.95, normal_blend=0.5, ao_floor=0.62, blade=0.5,
                 tint_var=0.02, gain=(1.06, 1.03, 1.0)),
    bark=dict(src="bark_oak", tile_m=0.45, gain=(0.95, 0.95, 0.92), sat=0.8, tag="_apple"),
    twig_tint=(0.72, 0.6, 0.55), algae_amount=1.2, algae=(0.84, 1.0, 0.82),
)

TABLES = {"oak": OAK, "willow": WILLOW, "poplar": POPLAR, "spruce": SPRUCE, "pine": PINE, "lime": LIME, "birch": BIRCH, "beech": BEECH, "apple": APPLE}

# per-individual changes: a tree_<species>_<letter> is the species table with these applied
VARIANTS = {
    "tree_oak_a": dict(height=(20.0, 21.0), crown=dict(z0=0.09, width=(0.92, 0.98), profile=DOME, bump=0.28, bites=1), old=True),   # broad, storm-bitten, one dead limb
    "tree_oak_b": dict(height=(17.0, 18.0)),
    "tree_oak_c": dict(height=(18.5, 19.5), crown=dict(z0=0.11, width=(0.78, 0.86), profile=DOME, bump=0.24, bites=0)),
}


def build(name, seed=1, tid=None, **over):
    tid = tid or f"tree_{name}_x"
    S = dict(TABLES[name])
    S.update(VARIANTS.get(tid, {}))
    S.update(over)
    if S.pop("old", False):                                   # stag-headed: a dead limb that still carries its branches
        lv = [dict(x) for x in S["levels"]]
        lv[0]["extra"] = dict(count=(1, 1), span=(0.62, 0.9), angle=(58, 50), len=(6.5, 8.0), dead=1.0, clip=False)
        S["levels"] = lv
    return fl.build_tree(S, seed, tid)


# name, seeds (one exported tree per seed: tree_<name>_a, _b, ...)
SPECIES = [
    ("oak", (1, 2, 3)),
    ("willow", (1, 2)),
    ("poplar", (1, 2)),
    ("spruce", (1, 2, 3)),
    ("pine", (1,)),
    ("lime", (1, 2)),
    ("birch", (1, 2)),
    ("beech", (1,)),
    ("apple", (1, 2)),
]
