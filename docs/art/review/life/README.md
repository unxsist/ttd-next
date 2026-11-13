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
geometry alone, broken up by 3D noise so nothing is an even coat: bare wood greys where the weather reaches it and stays
warm where sheltered; paint chips to the wood at edges and in patches, fades on top and takes rain streaks; iron rusts
in its joints and near the ground and polishes on its edges; zinc stains; stone grows moss on tops, shaded sides and low
down; earth splashes up the foot of everything that stands on the ground; boats and the jetty carry a green band at the
waterline; hems and shoes are dusty; cattle and the horse have mud up their legs. Things that have stood a while lean a
little and have weeds at their foot (a `foliage_weeds` slot). Luggage and the post box are looked after and get less of
it. Figures stay painted miniatures, as their plan asks.

**How to read the verdicts.** Judged from the game camera only, at the far (150 m) and near (30 m) pixel densities, against the key art
and the three concept paintings in `art/2d/life/`, and against the question "does this look lived in?". Premium = I would put it in the
showcase video as it is. Good = right silhouette, right palette, holds up at both distances, but something a model builder would still
improve. Not yet = do not show it close. Figures were never judged or rendered closer than the near camera.

**Known limits of the review renders.** They come from the shared review rig: one hard sun, no global illumination, plain
procedural grass. Shadow sides go nearly black, which Unreal's sky light and bounce will not do.

## Family shots

### The platform, near camera (30 m)

![family_platform_near](family_platform_near.jpg)

### The platform, far: the gameplay zoom (150 m)

![family_platform_far](family_platform_far.jpg)

### The lane, near: the hay cart with horse and driver

![family_meadow_near](family_meadow_near.jpg)

### The meadow, far (150 m)

![family_meadow_far](family_meadow_far.jpg)

### The pond corner, mid: jetty, rowing boat, punt, ducks

![family_water_mid](family_water_mid.jpg)

### Contact frame a: the figures, at the near camera's pixel density

![sheet_a_near](sheet_a_near.jpg)

### Contact frame b: the animals and the first props

![sheet_b_near](sheet_b_near.jpg)

### Contact frame c: props

![sheet_c_near](sheet_c_near.jpg)

## Every asset

Near and far are tiles cut from the contact frames above, rendered through `wb.gamecam` (`sheets.py`) with the near camera's lens, elevation, sun and grass at the near camera's pixel density (148 px per metre). **The far tile is that same cut reduced to the far camera's 48 px per metre and shown at 3x with hard pixels; it is not a separate render from 150 m.** They are not 160 separate renders because the build PC's GPU was shared and queued; the family shots are real far, mid and near renders. The red figure beside props and animals is the 1.7 m scale proxy of the review rig.

| Asset | What | Tris | Verdict | Why | Renders |
|---|---|---|---|---|---|
| `animal_bird_a_1` | a small dark bird in flight | 12 | **good** | 16 triangles, wings up. A dark fleck that reads as a bird in a flock from far, which is all it is for. Looks like a paper dart close up. | [far](animal_bird_a_1_01_far.jpg) [near](animal_bird_a_1_02_near.jpg) |
| `animal_bird_a_2` | a small dark bird in flight | 12 | **good** | Wings down. | [far](animal_bird_a_2_01_far.jpg) [near](animal_bird_a_2_02_near.jpg) |
| `animal_cow_a` | a black-and-white dairy cow, standing | 2900 | **good** | A dairy cow with a bony topline, blaze, pink muzzle, udder and horns; the black-and-white patches are different on every cow; mud up the legs. Legs are a little tubular and the hook bones still read as bumps from above. | [far](animal_cow_a_01_far.jpg) [near](animal_cow_a_02_near.jpg) |
| `animal_cow_a_brown` | a brown-and-white cow, standing | 2900 | **good** | The brown-and-white standing cow: same sculpt, its own patches. | [far](animal_cow_a_brown_01_far.jpg) [near](animal_cow_a_brown_02_near.jpg) |
| `animal_cow_b` | a black-and-white cow grazing, head down | 2900 | **good** | Grazing, head down to the grass, one foreleg forward: the pose that makes a meadow look alive. | [far](animal_cow_b_01_far.jpg) [near](animal_cow_b_02_near.jpg) |
| `animal_cow_b_brown` | a brown-and-white cow grazing | 2900 | **good** | Grazing, brown-and-white. | [far](animal_cow_b_brown_01_far.jpg) [near](animal_cow_b_brown_02_near.jpg) |
| `animal_cow_c` | a black-and-white cow lying down, chewing the cud | 2900 | **good** | Lying, forelegs folded, head up. Reads well from above; the folded legs are simplified. | [far](animal_cow_c_01_far.jpg) [near](animal_cow_c_02_near.jpg) |
| `animal_cow_c_brown` | a brown-and-white cow lying down | 2900 | **good** | Lying, brown-and-white. | [far](animal_cow_c_brown_01_far.jpg) [near](animal_cow_c_brown_02_near.jpg) |
| `animal_duck_a` | a swimming duck | 700 | **premium** | A mallard drake afloat: green head, white ring, brown breast, grey flanks. Tiny, and exactly right. | [far](animal_duck_a_01_far.jpg) [near](animal_duck_a_02_near.jpg) |
| `animal_horse_a` | a bay draught horse standing in harness | 2950 | **good** | Second version, rebuilt on its landmarks after the first was a tube with a cone for a neck: withers, dipped back, round croup, slab-sided arched neck with a mane, pointed hocks, white feather over the hooves, collar with brass hames, painted straps. Reads as a draught horse in harness at both distances; the forelegs are still too straight and the body a little long. | [far](animal_horse_a_01_far.jpg) [near](animal_horse_a_02_near.jpg) |
| `animal_horse_b_1` | a bay draught horse walking in harness | 2950 | **good** | Walking, left fore forward: legs from IK to placed hooves, head lowered a little. Seen in the lane shot between the shafts. The three poses were judged in the scene and the contact frame, not swapped in motion. | [far](animal_horse_b_1_01_far.jpg) [near](animal_horse_b_1_02_near.jpg) |
| `animal_horse_b_2` | a bay draught horse walking in harness | 2949 | **good** | Walking, passing pose: one fore and one hind hoof lifted. | [far](animal_horse_b_2_01_far.jpg) [near](animal_horse_b_2_02_near.jpg) |
| `animal_horse_b_3` | a bay draught horse walking in harness | 2950 | **good** | Walking, right fore forward. | [far](animal_horse_b_3_01_far.jpg) [near](animal_horse_b_3_02_near.jpg) |
| `animal_sheep_a` | a sheep standing, head up | 2200 | **good** | Woolly body with real lumps, dark face and legs. Charming at both distances. | [far](animal_sheep_a_01_far.jpg) [near](animal_sheep_a_02_near.jpg) |
| `animal_sheep_b` | a sheep grazing | 2200 | **good** | Grazing sheep. | [far](animal_sheep_b_01_far.jpg) [near](animal_sheep_b_02_near.jpg) |
| `person_child_a` | a girl of about eight in a blue dress with a white pinafore and a straw hat | 2850 | **good** | Clearly a child by proportion (bigger head, short dress, straw hat), not a shrunk adult. Plaits are small at this size. | [far](person_child_a_01_far.jpg) [near](person_child_a_02_near.jpg) |
| `person_driver_a` | a carter in a waistcoat and flat cap, seated, hands forward on the reins | 2850 | **good** | Carter in waistcoat and cap, hands forward with short reins. The reins end in the air a little way in front of his hands: Unreal should not rely on them reaching the horse. | [far](person_driver_a_01_far.jpg) [near](person_driver_a_02_near.jpg) |
| `person_guard_a` | a railway guard in a navy uniform with brass buttons, holding up a green flag | 2950 | **good** | Navy uniform, brass buttons, peaked cap and the raised green flag: the clearest silhouette of the staff, readable at 150 m. The raised arm hides his face from the default view. | [far](person_guard_a_01_far.jpg) [near](person_guard_a_02_near.jpg) |
| `person_man_a` | a man in a charcoal three-piece suit and a bowler, one hand in his pocket | 2850 | **good** | Reads at once as a gentleman in a bowler: weight on one leg, hand in pocket, tie and shirt as clean accents. The charcoal suit is the flattest value block of the crowd. | [far](person_man_a_01_far.jpg) [near](person_man_a_02_near.jpg) |
| `person_man_b` | a working man in a brown tweed jacket, a tan waistcoat and a flat cap | 2850 | **good** | Flat cap, tweed over a tan waistcoat, a red neckerchief: the working man. Pose is plain. | [far](person_man_b_01_far.jpg) [near](person_man_b_02_near.jpg) |
| `person_man_c` | a young man in a cream linen jacket and a straw boater, a parcel under his arm | 2850 | **good** | Cream jacket and boater make him the lightest figure, a good counterweight in a crowd. The parcel under his arm is a plain box. | [far](person_man_c_01_far.jpg) [near](person_man_c_02_near.jpg) |
| `person_porter_a` | a railway porter in a waistcoat with rolled sleeves and a peaked cap, one hand on his sack truck | 2950 | **good** | Waistcoat, rolled sleeves, peaked cap, one hand on the sack truck that is part of his mesh. The truck's thin rails are the first thing to soften under decimation. | [far](person_porter_a_01_far.jpg) [near](person_porter_a_02_near.jpg) |
| `person_seated_a` | a man in a flat cap sitting on a bench with a folded paper | 2850 | **good** | Sits convincingly on the bench with a folded paper; hips and knees at the right heights for a 0.46 m seat. | [far](person_seated_a_01_far.jpg) [near](person_seated_a_02_near.jpg) |
| `person_seated_b` | a woman in a mauve skirt sitting on a bench with a bag on her lap | 2850 | **good** | Seated woman with a bag on her lap. The seated skirt is a simple drape over the legs: fine from the near camera, plain if you came closer. | [far](person_seated_b_01_far.jpg) [near](person_seated_b_02_near.jpg) |
| `person_stationmaster_a` | the stationmaster in a dark frock coat and a gold-banded cap, hands behind his back | 2849 | **good** | Frock coat, double row of brass buttons, gold-banded cap, hands behind his back, chest out. Character from the pose alone; one of the three best figures. | [far](person_stationmaster_a_01_far.jpg) [near](person_stationmaster_a_02_near.jpg) |
| `person_walk_man_a_1` | a man in tweed walking with a leather suitcase | 2849 | **good** | Stride with the left foot forward, suitcase in hand. Three poses read as a walk when swapped; no in-between frames, so it is a model-railway walk, not an animation. | [far](person_walk_man_a_1_01_far.jpg) [near](person_walk_man_a_1_02_near.jpg) |
| `person_walk_man_a_2` | a man in tweed walking with a leather suitcase | 2850 | **good** | Passing pose of the same man. | [far](person_walk_man_a_2_01_far.jpg) [near](person_walk_man_a_2_02_near.jpg) |
| `person_walk_man_a_3` | a man in tweed walking with a leather suitcase | 2849 | **good** | Stride with the right foot forward. | [far](person_walk_man_a_3_01_far.jpg) [near](person_walk_man_a_3_02_near.jpg) |
| `person_walk_woman_a_1` | a woman in a green jacket and a long mauve skirt walking with a bag | 2845 | **good** | Walking woman in a green jacket and mauve skirt; the skirt swings forward with the leading leg. | [far](person_walk_woman_a_1_01_far.jpg) [near](person_walk_woman_a_1_02_near.jpg) |
| `person_walk_woman_a_2` | a woman in a green jacket and a long mauve skirt walking with a bag | 2846 | **good** | Passing pose. | [far](person_walk_woman_a_2_01_far.jpg) [near](person_walk_woman_a_2_02_near.jpg) |
| `person_walk_woman_a_3` | a woman in a green jacket and a long mauve skirt walking with a bag | 2847 | **good** | Stride on the other leg. | [far](person_walk_woman_a_3_01_far.jpg) [near](person_walk_woman_a_3_02_near.jpg) |
| `person_woman_a` | a woman in a long deep-blue skirt, a white blouse and a wide flowered hat, hands folded | 2846 | **good** | The 1905 silhouette is unmistakable from far: wide flowered hat, white blouse, long blue bell skirt with folds, hands folded. The best figure of the set, and still short of the concept sheet's painted detail. | [far](person_woman_a_01_far.jpg) [near](person_woman_a_02_near.jpg) |
| `person_woman_b` | a woman in a long claret coat and a small hat, a furled umbrella as a stick | 2850 | **good** | Claret coat over a dark skirt, small hat, umbrella as a stick. Strong colour note; the coat front could use a clearer closure line. | [far](person_woman_b_01_far.jpg) [near](person_woman_b_02_near.jpg) |
| `person_woman_c` | a countrywoman in a grey-green dress, a white apron, a shawl and a bonnet, a basket on her arm | 2850 | **good** | Bonnet, shawl, white apron and a basket with a red cloth: the countrywoman reads from far by her apron and basket. The shawl is a simple cape shape. | [far](person_woman_c_01_far.jpg) [near](person_woman_c_02_near.jpg) |
| `prop_life_barrels` | three coopered barrels, one on its side on chocks | 3544 | **good** | Faceted staves, iron hoops, one barrel on its side on chocks. | [far](prop_life_barrels_01_far.jpg) [near](prop_life_barrels_02_near.jpg) |
| `prop_life_beehives` | two white hives with gabled roofs and a straw skep on a stool | 1543 | **good** | Two white hives with tapered lifts and gabled roofs, a straw skep on a stool. | [far](prop_life_beehives_01_far.jpg) [near](prop_life_beehives_02_near.jpg) |
| `prop_life_bench_a` | a platform bench with cast-iron ends and varnished slats, 1.84 m | 1456 | **premium** | Cast-iron ends with scrolled arms, slats with real grain, each its own tone, varnish worn grey where people sit and weather reaches. Sits right under the figures. | [far](prop_life_bench_a_01_far.jpg) [near](prop_life_bench_a_02_near.jpg) |
| `prop_life_carriage` | a pony trap: a light two-wheel carriage, black with a claret seat, yellow wheels and brass lamps | 1628 | **good** | Black trap with yellow wheels, claret seat and brass lamps: the smartest colour scheme of the vehicles. Springs and shafts are thin and correct. | [far](prop_life_carriage_01_far.jpg) [near](prop_life_carriage_02_near.jpg) |
| `prop_life_cart_hay` | a two-wheel farm cart with hay ladders and a load of hay | 5550 | **good** | Weathered red spoked wheels, chipped blue rails, hay ladders, a pitchfork left in the load. The cart is good; **the hay is not**: a smooth golden lump without strands, the weakest surface in the set. It reads as hay by colour and shape only. | [far](prop_life_cart_hay_01_far.jpg) [near](prop_life_cart_hay_02_near.jpg) |
| `prop_life_clothesline` | a clothesline between two posts with washing, a prop and a laundry basket | 2647 | **good** | Washing with wind in it between two posts, a prop, a laundry basket. The shirt and trousers are cut-out sheets. | [far](prop_life_clothesline_01_far.jpg) [near](prop_life_clothesline_02_near.jpg) |
| `prop_life_crates` | four slatted goods crates, stacked | 3520 | **good** | Slatted crates with visible gaps and battens, stacked askew. | [far](prop_life_crates_01_far.jpg) [near](prop_life_crates_02_near.jpg) |
| `prop_life_handcart` | a two-wheel costermonger's hand cart | 3580 | **good** | Green boards, red wheels, plain and right. | [far](prop_life_handcart_01_far.jpg) [near](prop_life_handcart_02_near.jpg) |
| `prop_life_jetty` | a short timber jetty on round piles, 4.1 m long, with a rope coil and a ladder | 2736 | **good** | Uneven grey deck boards on leaning round piles, a rope coil, a ladder. Good story; needs a bank made for it in the world. | [far](prop_life_jetty_01_far.jpg) [near](prop_life_jetty_02_near.jpg) |
| `prop_life_lamp_gas_a` | a cast-iron gas lamp post, 3.4 m, glazed lantern | 1635 | **good** | Fluted cast-iron pedestal, ladder bar, a glazed four-sided lantern with a brass finial and a lit mantle; rust low on the pedestal and in the joints, weeds at the foot, a degree off plumb. The rust is a little heavy for a lamp the railway looks after. | [far](prop_life_lamp_gas_a_01_far.jpg) [near](prop_life_lamp_gas_a_02_near.jpg) |
| `prop_life_lamp_wall_a` | a bracket gas lamp for building walls | 908 | **good** | The same lantern on a scrolled wall bracket. | [far](prop_life_lamp_wall_a_01_far.jpg) [near](prop_life_lamp_wall_a_02_near.jpg) |
| `prop_life_luggage_trolley` | a four-wheel platform barrow loaded with trunks, cases, a hamper and a hat box | 5456 | **good** | Red-wheeled barrow with end racks, loaded with trunks, a hamper and a hat box. Busy and dark from far; reads better near. | [far](prop_life_luggage_trolley_01_far.jpg) [near](prop_life_luggage_trolley_02_near.jpg) |
| `prop_life_milk_churns` | five conical milk churns waiting for the train | 4280 | **good** | Five conical galvanised churns, each turned a little differently. The zinc is a touch too shiny in the review light. | [far](prop_life_milk_churns_01_far.jpg) [near](prop_life_milk_churns_02_near.jpg) |
| `prop_life_plough` | a horse plough: blue beam, steel mouldboard and share, two wheels, wooden stilts | 2409 | **good** | Blue beam, steel mouldboard, two wheels, wooden stilts. Thin: it is a far-view prop for a field edge. | [far](prop_life_plough_01_far.jpg) [near](prop_life_plough_02_near.jpg) |
| `prop_life_postbox` | a red pillar box, no lettering | 1003 | **premium** | The red pillar box: cap, collar, black base, dark slot under a hood, a blank cream plate; kept by the Post Office, so only streaked and splashed at the foot. Reads at 150 m as the one red accent. | [far](prop_life_postbox_01_far.jpg) [near](prop_life_postbox_02_near.jpg) |
| `prop_life_punt` | a flat-bottomed river punt with a cushioned seat and its pole | 2560 | **good** | Green punt with decks, cushions and its pole. | [far](prop_life_punt_01_far.jpg) [near](prop_life_punt_02_near.jpg) |
| `prop_life_rowboat` | a clinker rowing boat, white with a green sheer strake, oars shipped | 3252 | **good** | White hull with a green sheer strake, varnished inside, thwarts, bottom boards and shipped oars. The hull is a smooth sculpt: no clinker laps. | [far](prop_life_rowboat_01_far.jpg) [near](prop_life_rowboat_02_near.jpg) |
| `prop_life_sacks` | a pile of six tied grain sacks | 2998 | **good** | Six tied grain sacks, sculpted: soft, heavy, each sagging differently. | [far](prop_life_sacks_01_far.jpg) [near](prop_life_sacks_02_near.jpg) |
| `prop_life_scarecrow` | a scarecrow: an old coat and a sack head on a cross of poles | 2663 | **good** | Faded blue coat, red scarf, sack head, straw at the cuffs, a floppy hat on a cross of poles; the most weathered thing in the set, as it should be. | [far](prop_life_scarecrow_01_far.jpg) [near](prop_life_scarecrow_02_near.jpg) |
| `prop_life_signpost` | a white finger post with three blank arms | 672 | **good** | White finger post with three blank pointed arms: leaning a little, paint chipped to the wood, dirty at the foot, grass grown up round it. | [far](prop_life_signpost_01_far.jpg) [near](prop_life_signpost_02_near.jpg) |
| `prop_life_trunks` | a small stack of luggage: a cabin trunk, two cases and a hat box | 1276 | **good** | Cabin trunk with brass corners and straps, two cases, a hat box. | [far](prop_life_trunks_01_far.jpg) [near](prop_life_trunks_02_near.jpg) |
| `prop_life_wagon_delivery` | a four-wheel covered delivery wagon in bottle green with a canvas roof, no lettering | 2568 | **good** | Bottle-green panelled body, cream canvas roof, red wheels, a blank cream panel where lettering would be. Its chipped paint came out as even speckles over the big green panels, which reads as a pattern rather than as wear: the weathering needs tuning here. The driver's seat is dark and bare under the hood. | [far](prop_life_wagon_delivery_01_far.jpg) [near](prop_life_wagon_delivery_02_near.jpg) |
| `prop_life_water_trough` | a stone water trough with a cast-iron hand pump and a bucket | 1183 | **good** | Stained stone trough with dark water, a rusting cast-iron pump with spout and handle, a bucket left beside it, weeds along the back. | [far](prop_life_water_trough_01_far.jpg) [near](prop_life_water_trough_02_near.jpg) |
| `prop_life_well` | a round stone well with a windlass, a bucket and a little board roof | 3936 | **premium** | Individually laid stones in two tones with moss low down and on the shaded side, cap stones, windlass with crank, rope and bucket, a roof of boards gone silver-grey, weeds round the foot. The most charming prop. | [far](prop_life_well_01_far.jpg) [near](prop_life_well_02_near.jpg) |
| `prop_life_wheelbarrow` | a wooden wheelbarrow, blue boards and a red wheel | 1200 | **good** | Blue boards, red wheel. Small; reads by colour. | [far](prop_life_wheelbarrow_01_far.jpg) [near](prop_life_wheelbarrow_02_near.jpg) |
| `prop_life_woodpile` | a stack of split firewood between stakes, with the chopping block and an axe | 2034 | **good** | Split logs with pale ends between stakes, the chopping block with the axe left in it. | [far](prop_life_woodpile_01_far.jpg) [near](prop_life_woodpile_02_near.jpg) |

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
