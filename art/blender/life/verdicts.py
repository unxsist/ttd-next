"""The honest verdicts of the life area, per asset: premium / good / not yet, and why. Read by docs.py."""

INTRO = """
# Review: life (figures, animals, props of daily life)

Hollowbrook, spring 1905: the platform crowd, the farm animals, the horse-drawn vehicles and the furniture of the platform,
the lane, the water and the farm. 81 exported meshes (19 figure meshes, 17 animal meshes, 41 props and 4 wheelsets), all built by
`tools/buildpc/bl.sh life art/blender/life/build_all.py`.

**How they are made.** Everything is finished like a painted miniature (`art/blender/life/common.py`): the form is either an SDF
sculpt (figures, animals, sacks, hay, hulls) or hard-surface parts with real chamfers; every vertex carries a flat paint from one
palette; Cycles bakes that paint, a darker wash (ambient occlusion and concave curvature) and a dry-brushed highlight (convex edges)
into one 512 or 1024 texture set per asset, plus a tangent normal map for the sculpts. Bare and painted timber takes its grain from
the shared world texture `timber_dark`. All people come from one parametric figure (`figure.py`): a small skeleton with two-bone IK,
clothes as painted SDF parts, 4.5 mm voxels, decimated to under 3,000 triangles.

**How to read the verdicts.** Judged from the game camera only, far (150 m) and near (30 m), against the key art and the three
concept paintings in `art/2d/life/`. Premium = I would put it in the showcase video as it is. Good = right silhouette, right
palette, holds up at both distances, but something a model builder would still improve. Not yet = do not show it close.
Figures were never judged or rendered closer than the near camera.

**Known limits of the review renders.** They come from the shared review rig: one hard sun, no global illumination, plain
procedural grass. Shadow sides go nearly black, which Unreal's sky light and bounce will not do.
"""

FAMILY = [
    ("family_platform_near", "The platform, near camera (30 m)"),
    ("family_platform_near_b", "The platform, near camera, the left half: bench, churns, stationmaster"),
    ("family_platform_mid", "The platform, mid (70 m)"),
    ("family_platform_far", "The platform, far: the gameplay zoom (150 m)"),
    ("family_meadow_mid", "The meadow and the lane, mid (70 m)"),
    ("family_meadow_near", "The lane, near: the hay cart with horse and driver"),
    ("family_meadow_near_b", "The lane, near: the pony trap"),
    ("family_meadow_near_c", "The farm corner, mid: well, clothesline, woodpile, wheelbarrow"),
    ("family_meadow_far", "The meadow, far (150 m)"),
    ("family_water_mid", "The pond corner, mid: jetty, rowing boat, punt, ducks"),
    ("family_water_near", "The pond corner, near"),
    ("people_lineup_near", "All standing and walking figures in a row, near camera"),
    ("people_lineup_far", "The same row from the gameplay zoom"),
    ("animals_lineup_near", "All animals, near camera"),
]

P = "premium"
G = "good"
N = "not yet"

VERDICTS = {
    # ---- people
    "person_man_a": (G, "Reads at once as a gentleman in a bowler: weight on one leg, hand in pocket, tie and shirt as clean accents. The charcoal suit is the flattest value block of the crowd."),
    "person_man_b": (G, "Flat cap, tweed over a tan waistcoat, a red neckerchief: the working man. Pose is plain."),
    "person_man_c": (G, "Cream jacket and boater make him the lightest figure, a good counterweight in a crowd. The parcel under his arm is a plain box."),
    "person_woman_a": (P, "The 1905 silhouette is unmistakable from far: wide flowered hat, white blouse, long blue bell skirt with folds, hands folded. The best figure of the set."),
    "person_woman_b": (G, "Claret coat over a dark skirt, small hat, umbrella as a stick. Strong colour note; the coat front could use a clearer closure line."),
    "person_woman_c": (G, "Bonnet, shawl, white apron and a basket with a red cloth: the countrywoman reads from far by her apron and basket. The shawl is a simple cape shape."),
    "person_child_a": (G, "Clearly a child by proportion (bigger head, short dress, straw hat), not a shrunk adult. Plaits are small at this size."),
    "person_porter_a": (G, "Waistcoat, rolled sleeves, peaked cap, one hand on the sack truck that is part of his mesh. The truck's thin rails are the first thing to soften under decimation."),
    "person_guard_a": (P, "Navy uniform, brass buttons, peaked cap and the raised green flag: the clearest silhouette of the staff, readable at 150 m."),
    "person_stationmaster_a": (P, "Frock coat, double row of brass buttons, gold-banded cap, hands behind his back, chest out. Character from the pose alone."),
    "person_seated_a": (G, "Sits convincingly on the bench with a folded paper; hips and knees at the right heights for a 0.46 m seat."),
    "person_seated_b": (G, "Seated woman with a bag on her lap. The seated skirt is a simple drape over the legs: fine from the near camera, plain if you came closer."),
    "person_driver_a": (G, "Carter in waistcoat and cap, hands forward with short reins. The reins end in the air a little way in front of his hands: Unreal should not rely on them reaching the horse."),
    "person_walk_man_a_1": (G, "Stride with the left foot forward, suitcase in hand. Three poses read as a walk when swapped; no in-between frames, so it is a model-railway walk, not an animation."),
    "person_walk_man_a_2": (G, "Passing pose of the same man."),
    "person_walk_man_a_3": (G, "Stride with the right foot forward."),
    "person_walk_woman_a_1": (G, "Walking woman in a green jacket and mauve skirt; the skirt swings forward with the leading leg."),
    "person_walk_woman_a_2": (G, "Passing pose."),
    "person_walk_woman_a_3": (G, "Stride on the other leg."),
    # ---- animals
    "animal_cow_a": (G, "A dairy cow with a bony topline, blaze, pink muzzle, udder and horns; the black-and-white patches are different on every cow. Legs are a little tubular."),
    "animal_cow_a_brown": (G, "The brown-and-white standing cow: same sculpt, its own patches."),
    "animal_cow_b": (G, "Grazing, head down to the grass, one foreleg forward: the pose that makes a meadow look alive."),
    "animal_cow_b_brown": (G, "Grazing, brown-and-white."),
    "animal_cow_c": (G, "Lying, forelegs folded, head up. Reads well from above; the folded legs are simplified."),
    "animal_cow_c_brown": (G, "Lying, brown-and-white."),
    "animal_sheep_a": (G, "Woolly body with real lumps, dark face and legs. Charming at both distances."),
    "animal_sheep_b": (G, "Grazing sheep."),
    "animal_horse_a": (N, "Reads as a bay draught horse in harness (collar, hames, straps, white feathered feet), but the anatomy is the weakest sculpt here: neck and shoulder are too conical, the legs too straight. Fine at 150 m, not good enough at 30 m next to the figures."),
    "animal_horse_b_1": (N, "Walking pose 1 of the same horse: the same anatomy problems, and the stride is stiff."),
    "animal_horse_b_2": (N, "Walking pose 2 (passing)."),
    "animal_horse_b_3": (N, "Walking pose 3."),
    "animal_duck_a": (P, "A mallard drake afloat: green head, white ring, brown breast, grey flanks. Tiny, and exactly right."),
    "animal_bird_a_1": (G, "16 triangles, wings up. A dark fleck that reads as a bird in a flock from far, which is all it is for. Looks like a paper dart close up."),
    "animal_bird_a_2": (G, "Wings down."),
    # ---- vehicles
    "prop_life_cart_hay": (G, "Red spoked wheels, blue rails, hay ladders, a heaped load. The hay is a lumpy sculpt without strands, so it reads as hay by colour and shape rather than by texture."),
    "prop_life_wagon_delivery": (G, "Bottle-green panelled body, cream canvas roof, red wheels, a blank cream panel where lettering would be. The driver's seat is dark and bare under the hood."),
    "prop_life_carriage": (G, "Black trap with yellow wheels, claret seat and brass lamps: the smartest colour scheme of the vehicles. Springs and shafts are thin and correct."),
    # ---- furniture
    "prop_life_lamp_gas_a": (G, "Fluted cast-iron pedestal, ladder bar, a glazed four-sided lantern with a brass finial and a lit mantle. Elegant; the lantern frame is plain."),
    "prop_life_lamp_wall_a": (G, "The same lantern on a scrolled wall bracket."),
    "prop_life_bench_a": (P, "Cast-iron ends with scrolled arms, warm varnished slats with grain, each slat its own tone. Sits right under the figures."),
    "prop_life_luggage_trolley": (G, "Red-wheeled barrow with end racks, loaded with trunks, a hamper and a hat box. Busy and dark from far; reads better near."),
    "prop_life_trunks": (G, "Cabin trunk with brass corners and straps, two cases, a hat box."),
    "prop_life_milk_churns": (G, "Five conical galvanised churns, each turned a little differently. The zinc is a touch too shiny in the review light."),
    "prop_life_crates": (G, "Slatted crates with visible gaps and battens, stacked askew."),
    "prop_life_barrels": (G, "Faceted staves, iron hoops, one barrel on its side on chocks."),
    "prop_life_sacks": (G, "Six tied grain sacks, sculpted: soft, heavy, each sagging differently."),
    "prop_life_postbox": (P, "The red pillar box: cap, collar, black base, dark slot under a hood, a blank cream plate. Reads at 150 m as the one red accent."),
    "prop_life_signpost": (G, "White finger post with a black base and three blank pointed arms."),
    "prop_life_well": (P, "Individually laid stones in two tones, cap stones, windlass with crank, rope and bucket, a board roof. The most charming prop."),
    "prop_life_water_trough": (G, "Stone trough with dark water and a cast-iron pump with spout and handle."),
    "prop_life_handcart": (G, "Green boards, red wheels, plain and right."),
    # ---- water
    "prop_life_rowboat": (G, "White hull with a green sheer strake, varnished inside, thwarts, bottom boards and shipped oars. The hull is a smooth sculpt: no clinker laps."),
    "prop_life_jetty": (G, "Uneven grey deck boards on leaning round piles, a rope coil, a ladder. Good story; needs a bank made for it in the world."),
    "prop_life_punt": (G, "Green punt with decks, cushions and its pole."),
    # ---- farm
    "prop_life_scarecrow": (G, "Blue coat, red scarf, sack head, straw at the cuffs, a floppy hat on a cross of poles."),
    "prop_life_beehives": (G, "Two white hives with tapered lifts and gabled roofs, a straw skep on a stool."),
    "prop_life_clothesline": (G, "Washing with wind in it between two posts, a prop, a laundry basket. The shirt and trousers are cut-out sheets."),
    "prop_life_woodpile": (G, "Split logs with pale ends between stakes, the chopping block with the axe left in it."),
    "prop_life_wheelbarrow": (G, "Blue boards, red wheel. Small; reads by colour."),
    "prop_life_plough": (G, "Blue beam, steel mouldboard, two wheels, wooden stilts. Thin: it is a far-view prop for a field edge."),
}

WEAKEST = """
## What is weakest, and what it needs

1. **The horse** (`animal_horse_a`, `animal_horse_b_*`): not yet. It needs a proper anatomy pass (shoulder, neck, hocks, a head with a jaw),
   and the walk needs bent knees and a head nod. Until then keep horses at gameplay zoom.
2. **Figures are good, a few premium, not uniformly premium.** What separates them from the concept sheet: richer painted detail (lapels, watch chains,
   hat trims) and larger, more deliberate folds. Faces are planes only, as designed.
3. **Hay** has no strands; the load is a lump with the right colour.
4. **Geometry reports** ran with a plan derived from each built mesh (bounds, budget, ground contact, floating parts, coplanar faces, manifold),
   not with hand-written part plans, so `part_bbox` checks nothing. Decimated figures and animals have some non-manifold edges.
5. **No LODs, no separate collision.** Nanite and the importer are expected to handle that.
"""
