"""The honest verdicts of the life area, per asset: premium / good / not yet, and why. Read by docs.py."""

INTRO = """
# Review: life (figures, animals, props of daily life)

**Since 2026-11-13 the people, animals and birds move.** Everything alive is vertex-animated and has its own page: [MOTION.md](MOTION.md). The figures and animals below are the first pass's static meshes; the ones the map names keep their ids and now carry clips, the pose sets (`person_walk_*_1/2/3`, `animal_horse_b_1/2/3`, `animal_bird_a_1/2`) are retired, and their finish is no longer the painted-miniature one described here (the target became photoreal). The props on this page are unchanged, apart from a new `prop_life_clothesline_bare` for the washing that moves in the wind.

Hollowbrook, spring 1905: the platform crowd, the farm animals, the horse-drawn vehicles and the furniture of the platform,
the lane, the water and the farm. 64 exported meshes (19 figure meshes, 15 animal meshes, 26 props and 4 wheelsets), all built by
`tools/buildpc/bl.sh life art/blender/life/build_all.py`.

**How they are made.** Everything is finished the way a model builder finishes a piece (`art/blender/life/common.py`): the form is
either an SDF sculpt (figures, animals, sacks, hay, hulls) or hard-surface parts with real chamfers; every vertex carries a flat paint
from one palette; Cycles bakes that paint, ambient occlusion, curvature or edges, world position and normal, and a tangent normal map
for the sculpts; numpy then paints the texture: the wash in the recesses, the dry-brushed edges, the grain of the shared world texture
`timber_dark` on bare and painted timber, and the **weathering**. All people come from one parametric figure (`figure.py`): a small
skeleton with two-bone IK, clothes as painted SDF parts, 4.5 mm voxels, decimated to under 3,000 triangles.

**Real and lived in, not clean.** The weathering pass was added after it and answers "what happened here?" from the
geometry alone, broken up by 3D noise so nothing is an even coat: bare wood greys where the weather reaches it and
stays warm where sheltered; paint chips to the wood at edges and in patches, fades on top and takes rain streaks;
iron rusts in its joints and near the ground and polishes on its edges; zinc stains; stone grows moss on tops,
shaded sides and low down; earth splashes up the foot of everything that stands on the ground; boats and the jetty
carry a green band at the waterline; hems and shoes are dusty; cattle and the horse have mud up their legs. Things
that have stood a while lean a little and have weeds at their foot (a `foliage_weeds` slot). Luggage and the post
box are looked after and get less of it. Figures stay painted miniatures, as their plan asks.

**How to read the verdicts.** Judged from the game camera only, at the far (150 m) and near (30 m) pixel densities, against the key art
and the three concept paintings in `art/2d/life/`, and against the question "does this look lived in?". Premium = I would put it in the
showcase video as it is. Good = right silhouette, right palette, holds up at both distances, but something a model builder would still
improve. Not yet = do not show it close. Figures were never judged or rendered closer than the near camera.

**Known limits of the review renders.** They come from the shared review rig: one hard sun, no global illumination, plain
procedural grass. Shadow sides go nearly black, which Unreal's sky light and bounce will not do.
"""

FAMILY = [
    ("family_platform_near", "The platform, near camera (30 m)"),
    ("family_platform_near_b", "The platform, near camera, further along: bench, churns, stationmaster"),
    ("family_platform_mid", "The platform, mid (70 m)"),
    ("family_platform_far", "The platform, far: the gameplay zoom (150 m)"),
    ("family_meadow_mid", "The meadow and the lane, mid (70 m)"),
    ("family_meadow_near", "The lane, near: the hay cart with horse and driver"),
    ("family_meadow_near_b", "The lane, near: the pony trap"),
    ("family_meadow_far", "The meadow, far (150 m)"),
    ("family_water_mid", "The pond corner, mid: jetty, rowing boat, punt, ducks"),
    ("family_water_near", "The pond corner, near"),
    ("sheet_a_near", "Contact frame a: the figures, at the near camera's pixel density"),
    ("sheet_b_near", "Contact frame b: the animals and the first props"),
    ("sheet_c_near", "Contact frame c: props"),
    ("sheet_d_near", "Contact frame d: props, the large ones last"),
]

P = "premium"
G = "good"
N = "not yet"

VERDICTS = {
    # ---- people
    "person_man_a": (G, "Reads at once as a gentleman in a bowler: weight on one leg, hand in pocket, tie and shirt as clean accents. The charcoal suit is the flattest value block of the crowd."),
    "person_man_b": (G, "Flat cap, tweed over a tan waistcoat, a red neckerchief: the working man. Pose is plain."),
    "person_man_c": (G, "Cream jacket and boater make him the lightest figure, a good counterweight in a crowd. The parcel under his arm is a plain box."),
    "person_woman_a": (G, "The 1905 silhouette is unmistakable from far: wide flowered hat, white blouse, long blue bell skirt with folds, hands folded. The best figure of the set, and still short of the concept sheet's painted detail."),
    "person_woman_b": (G, "Claret coat over a dark skirt, small hat, umbrella as a stick. Strong colour note; the coat front could use a clearer closure line."),
    "person_woman_c": (G, "Bonnet, shawl, white apron and a basket with a red cloth: the countrywoman reads from far by her apron and basket. The shawl is a simple cape shape."),
    "person_child_a": (G, "Clearly a child by proportion (bigger head, short dress, straw hat), not a shrunk adult. Plaits are small at this size."),
    "person_porter_a": (G, "Waistcoat, rolled sleeves, peaked cap, one hand on the sack truck that is part of his mesh. The truck's thin rails are the first thing to soften under decimation."),
    "person_guard_a": (G, "Navy uniform, brass buttons, peaked cap and the raised green flag: the clearest silhouette of the staff, readable at 150 m. The raised arm hides his face from the default view."),
    "person_stationmaster_a": (G, "Frock coat, double row of brass buttons, gold-banded cap, hands behind his back, chest out. Character from the pose alone; one of the three best figures."),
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
    "animal_cow_a": (G, "A dairy cow with a bony topline, blaze, pink muzzle, udder and horns; the black-and-white patches are different on every cow; mud up the legs. Legs are a little tubular and the hook bones still read as bumps from above."),
    "animal_cow_a_brown": (G, "The brown-and-white standing cow: same sculpt, its own patches."),
    "animal_cow_b": (G, "Grazing, head down to the grass, one foreleg forward: the pose that makes a meadow look alive."),
    "animal_cow_b_brown": (G, "Grazing, brown-and-white."),
    "animal_cow_c": (G, "Lying, forelegs folded, head up. Reads well from above; the folded legs are simplified."),
    "animal_cow_c_brown": (G, "Lying, brown-and-white."),
    "animal_sheep_a": (G, "Woolly body with real lumps, dark face and legs. Charming at both distances."),
    "animal_sheep_b": (G, "Grazing sheep."),
    "animal_horse_a": (G, "Second version, rebuilt on its landmarks after the first was a tube with a cone for a neck: withers, dipped back, round croup, slab-sided arched neck with a mane, pointed hocks, white feather over the hooves, collar with brass hames, painted straps. Reads as a draught horse in harness at both distances; the forelegs are still too straight and the body a little long."),
    "animal_horse_b_1": (G, "Walking, left fore forward: legs from IK to placed hooves, head lowered a little. Seen in the lane shot between the shafts. The three poses were judged in the scene and the contact frame, not swapped in motion."),
    "animal_horse_b_2": (G, "Walking, passing pose: one fore and one hind hoof lifted."),
    "animal_horse_b_3": (G, "Walking, right fore forward."),
    "animal_duck_a": (P, "A mallard drake afloat: green head, white ring, brown breast, grey flanks. Tiny, and exactly right."),
    "animal_bird_a_1": (G, "16 triangles, wings up. A dark fleck that reads as a bird in a flock from far, which is all it is for. Looks like a paper dart close up."),
    "animal_bird_a_2": (G, "Wings down."),
    # ---- vehicles
    "prop_life_cart_hay": (G, "Weathered red spoked wheels, chipped blue rails, hay ladders, a pitchfork left in the load. The cart is good; **the hay is not**: a smooth golden lump without strands, the weakest surface in the set. It reads as hay by colour and shape only."),
    "prop_life_wagon_delivery": (G, "Bottle-green panelled body, cream canvas roof, red wheels, a blank cream panel where lettering would be. Its chipped paint came out as even speckles over the big green panels, which reads as a pattern rather than as wear: the weathering needs tuning here. The driver's seat is dark and bare under the hood."),
    "prop_life_carriage": (G, "Black trap with yellow wheels, claret seat and brass lamps: the smartest colour scheme of the vehicles. Springs and shafts are thin and correct."),
    # ---- furniture
    "prop_life_lamp_gas_a": (G, "Fluted cast-iron pedestal, ladder bar, a glazed four-sided lantern with a brass finial and a lit mantle; rust low on the pedestal and in the joints, weeds at the foot, a degree off plumb. The rust is a little heavy for a lamp the railway looks after."),
    "prop_life_lamp_wall_a": (G, "The same lantern on a scrolled wall bracket."),
    "prop_life_bench_a": (P, "Cast-iron ends with scrolled arms, slats with real grain, each its own tone, varnish worn grey where people sit and weather reaches. Sits right under the figures."),
    "prop_life_luggage_trolley": (G, "Red-wheeled barrow with end racks, loaded with trunks, a hamper and a hat box. Busy and dark from far; reads better near."),
    "prop_life_trunks": (G, "Cabin trunk with brass corners and straps, two cases, a hat box."),
    "prop_life_milk_churns": (G, "Five conical galvanised churns, each turned a little differently. The zinc is a touch too shiny in the review light."),
    "prop_life_crates": (G, "Slatted crates with visible gaps and battens, stacked askew."),
    "prop_life_barrels": (G, "Faceted staves, iron hoops, one barrel on its side on chocks."),
    "prop_life_sacks": (G, "Six tied grain sacks, sculpted: soft, heavy, each sagging differently."),
    "prop_life_postbox": (P, "The red pillar box: cap, collar, black base, dark slot under a hood, a blank cream plate; kept by the Post Office, so only streaked and splashed at the foot. Reads at 150 m as the one red accent."),
    "prop_life_signpost": (G, "White finger post with three blank pointed arms: leaning a little, paint chipped to the wood, dirty at the foot, grass grown up round it."),
    "prop_life_well": (P, "Individually laid stones in two tones with moss low down and on the shaded side, cap stones, windlass with crank, rope and bucket, a roof of boards gone silver-grey, weeds round the foot. The most charming prop."),
    "prop_life_water_trough": (G, "Stained stone trough with dark water, a rusting cast-iron pump with spout and handle, a bucket left beside it, weeds along the back."),
    "prop_life_handcart": (G, "Green boards, red wheels, plain and right."),
    # ---- water
    "prop_life_rowboat": (G, "White hull with a green sheer strake, varnished inside, thwarts, bottom boards and shipped oars. The hull is a smooth sculpt: no clinker laps."),
    "prop_life_jetty": (G, "Uneven grey deck boards on leaning round piles, a rope coil, a ladder. Good story; needs a bank made for it in the world."),
    "prop_life_punt": (G, "Green punt with decks, cushions and its pole."),
    # ---- farm
    "prop_life_scarecrow": (G, "Faded blue coat, red scarf, sack head, straw at the cuffs, a floppy hat on a cross of poles; the most weathered thing in the set, as it should be."),
    "prop_life_beehives": (G, "Two white hives with tapered lifts and gabled roofs, a straw skep on a stool."),
    "prop_life_clothesline": (G, "Washing with wind in it between two posts, a prop, a laundry basket. The shirt and trousers are cut-out sheets."),
    "prop_life_woodpile": (G, "Split logs with pale ends between stakes, the chopping block with the axe left in it."),
    "prop_life_wheelbarrow": (G, "Blue boards, red wheel. Small; reads by colour."),
    "prop_life_plough": (G, "Blue beam, steel mouldboard, two wheels, wooden stilts. Thin: it is a far-view prop for a field edge."),
}

WEAKEST = """
## What is weakest, and what it needs

1. **The hay** on `prop_life_cart_hay`: a smooth lump. It needs strands: a fibre normal map baked from real strand geometry, or a GPT image hay swatch sampled like the timber grain.
2. **The horse** is good, not premium: forelegs too straight, the three walking poses were never judged in motion, and a 3,000-triangle horse next to a 190-pixel figure
   is the first thing an eye for horses will catch.
3. **Figures are good, none premium.** They read as period people at both distances and are a clear family, which was the risk; what separates them from the concept
   sheet is richer painted detail (lapels, watch chains, hat trims) and larger, more deliberate folds. Faces are planes only, as designed. Their weathering is light on purpose (dust on hems and shoes).
4. **Weathering is procedural and was tuned on six props in one pass**, then applied to everything: nobody has looked at each asset's dirt one by one. Expect some that are
   too rusty (the lamp post) or too even. The strength is one number per asset (`weather=` in the spec).
5. **Review coverage.** Per-asset tiles come from contact frames, and the far tile is the near frame reduced, because the shared GPU was queued for minutes per render.
   Nothing here was judged in motion or in Unreal. No critique sheets or macro shots of the final, weathered assets exist.
6. **Geometry reports** ran with a plan derived from each built mesh (bounds, budget, ground contact, floating parts, coplanar faces, manifold), not with hand-written
   part plans, so `part_bbox` checks nothing. Flags that remain: `coplanar_faces` on the delivery wagon, hand cart, beehives and clothesline (possible z-fighting where
   boards meet; not seen in the renders but not tracked down); `floating` on several joined props, which I read as false positives on embedded joints; a few open edges
   on decimated figures (hat brims, fingers).
7. **No LODs, no collision meshes.** Nanite and the importer are expected to handle that.
"""

CONVENTIONS = """
## What the Unreal import must know

- **Categories and ids.** `life/person_*`, `life/animal_*`, `prop/prop_life_*`. Everything faces Blender -Y. No vertex colours anywhere.
- **Slots.** One textured slot per asset, named `m_<asset id>` (albedo sRGB, ORM; a tangent normal map on the sculpted ones: figures, animals, sacks,
  scarecrow). Wheelsets use `nosnow_<wheelset id>`. The two lamps add `glass_lamp` (four panes) and `emit_lamp` (the mantle), both untextured.
  The bird is one untextured dark slot `m_animal_bird_a`. Textures are 512 (figures, animals, small props; the duck 256) or 1024 (vehicles and the larger timber props).
- **Origins.** Standing and walking figures: on the ground between the feet; the soles go 1.2 cm under z = 0 (not the 5 to 15 cm of the contract: they stand on platforms).
  Seated figures (`person_seated_a/b`, `person_driver_a`): on the ground straight under the hips, with `seat_height` (0.46) in the sidecar: place the origin
  `seat_height` below a seat surface. Animals: on the ground under the middle of the body. `animal_duck_a`, `prop_life_rowboat`, `prop_life_punt` and `prop_life_jetty`:
  z = 0 is the waterline (`"waterline": 0.0`; the jetty also gives `deck_height`). `prop_life_lamp_wall_a`: on the wall face, mount about 2.6 m up.
  `prop_life_signpost`: the foot of the post. Other props: the centre of their footprint, sunk a few centimetres.
- **Pose sets.** `"pose_set"` and `"pose_index"` in the sidecar; the meshes of a set share one origin and are swapped in place.
  `person_walk_man_a_1..3`, `person_walk_woman_a_1..3` and `animal_horse_b_1..3`: 1 = left foot (left fore) forward, 2 = passing, 3 = right forward; play 1-2-3-2.
  One step (1 to 3) covers about 0.56 m for the people and 0.54 m for the horse: swap by distance travelled so feet do not slide much.
  `animal_bird_a_1/2`: wings up, wings down; swap a few times a second.
- **Vehicles.** `prop_life_cart_hay`, `prop_life_wagon_delivery`, `prop_life_carriage` have their origin on the ground under the body and list their wheels as
  `parts` of kind `wheelset` (`at` = axle centre, `radius`, and `track`); each wheelset is its own .glb with the origin at the axle centre and spins about X.
  Anchors: `hitch` = where the horse's origin goes, on the ground between the shafts (same heading as the vehicle); `seat` = the top of the driver's seat
  (put `person_driver_a` `seat_height` below it). The pony trap wants a pony: the sidecar says to scale the horse to about 0.8.
- **Other anchors.** `prop_life_bench_a`: `seat_left`, `seat_middle`, `seat_right` on the seat surface (0.462 m). Lamps: `light` at the mantle.
  `prop_life_rowboat`: `seat`, `mooring`. `prop_life_punt`: `seat`, `stand`. `prop_life_jetty`: `mooring_left`, `mooring_right`, `shore`. `prop_life_plough`: `hitch_ring`.
- **Extra sidecar fields** beyond the contract: `about`, `height`, `seat_height`, `pose_set`, `pose_index`, `waterline`, `deck_height`, `draught`, `parent` and `radius` (wheelsets).
- **Static wheels.** The luggage trolley, hand cart, wheelbarrow and plough are furniture: their wheels are part of the mesh.
"""
