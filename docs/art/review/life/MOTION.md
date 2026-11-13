# Review: life in motion (vertex-animated people, animals, birds and washing)

This round they move. Every figure here is one mesh with its clips baked to vertex-animation textures, exactly as
`docs/art/asset-contract.md` ("Animated life") lays down; what the build adds to that section is noted there under "As
built".

**How they are made** (`art/blender/life/`). The figures are the SDF sculpts of the first pass, sculpted again in a bind pose with
every part tagged with the bone that owns it (`figure.py`, `quad.py`, `birds.py`). Skin weights come from those tags, smoothed over
the mesh so cloth bends across a joint instead of hinging (`rig.py`). A small numpy skeleton poses the mesh: feet and hooves are
*placed* and the legs follow by two-bone IK, so a planted foot is planted exactly; a walking body's pelvis rides on its legs (up
over the standing leg, down when both feet are down). Every clip is written as poses in code (`motion.py`, `motion2.py`, the gaits
in `quad.py`, `birds.py`); nothing is captured, bought or generated. No two figures share a clock: each has its own seed, its own
loop lengths and its own gestures. `actors.py`, `herd.py` and `washing.py` build and export; `playback.py` reads the exported
files back the way the engine will.

**The look.** The target is photoreal, so the first pass's model-figure finish is gone from everything that moves: no dry-brushed
edges, a lighter wash, the palette pulled back to the dyes, skin and coats daylight really shows (the signal red, the royal blue
and the glossy cattle of the first pass read as paint and vinyl), and faces now carry the dark of the eyes, the brows and the
line of the mouth.

**How it was judged.** From rendered strips (ten moments of every clip side by side, one Cycles frame per figure, on the GPU),
from the numbers the baker measures (planted-foot slide, leg reach, loop seams), and from frames of the playback scene at the
game camera's distance and close. I look at frame sequences; I cannot watch the film play, so rhythm and smoothness between
frames are judged from spacing in the strips and from the numbers, not from seeing it run. The films themselves are on the build PC
(`C:\ttd\ws\life\work\play\*.mp4`) for a human eye.

Verdicts: **good** = reads as the real movement from the game camera and holds at the near camera; **far only** = right from the
game camera, not good enough when the player zooms right in; **not yet** = do not show it.

**Read back from the files** (`playback.py`, 37 assets): every vertex's `vat` u lands in a column of its texture and the texture is `verts` x `rows` for all of them; frame 0 of the first clip differs from the .glb's rest mesh by at most 0.00 mm; a clip's extra last row differs from the row it repeats by at most 0.00 mm. The normal textures decode to unit vectors. Against the normals Blender gives the imported rest mesh they differ by 3.9 degrees for the typical asset (median over its vertices; 95 % of vertices within 21), the rest being UV seams, where the importer's split vertices get one-sided normals and the texture keeps the smooth one. Thin things are worst: `prop_life_washing_a` 15 degrees, `animal_starling_a` 14.

## From the game camera

### The meadow from the game camera (far, 150 m), every asset read back from its exported files

![far_000](motion/play_far_000.jpg)

### The same, 24 frames (0.8 s) later

![far_024](motion/play_far_024.jpg)

### The path, close (34 m)

![walk_000](motion/play_walk_000.jpg)

### The path, 12 frames (0.4 s) later

![walk_012](motion/play_walk_012.jpg)

### The herd, close (46 m)

![herd_000](motion/play_herd_000.jpg)

### The herd, 24 frames later

![herd_024](motion/play_herd_024.jpg)

## Every animated asset

Clips: frames (seconds at 30 fps), the ground one loop covers and the speed that makes, and `slide`: the largest speed of a planted foot over the ground in cm per frame after adding the stride (the contract's limit is 1; the worst here is 0.43). A strip is one rendered frame with ten moments of every clip side by side, first clip at the front: walks in profile, standing clips turned to the camera.

| Asset | What | Tris / verts | Clips | Verdict | Why | |
|---|---|---|---|---|---|---|
| `person_angler_a` | an angler in a tweed jacket and a flat cap with his rod | 2980 / 1494 | `work_fish` 300 f (10.0 s), slide 0.02 | **good** | Holds the rod out, corrects it a little, lifts the tip once a loop. There is no line or float: the rod alone has to say it. | [strip](motion/person_angler_a.jpg) |
| `person_child_a` | a girl of about eight in a blue dress with a white pinafore and a straw hat | 2899 / 1454 | `idle` 190 f (6.3 s), slide 0.03<br>`walk` 24 f (0.8 s), 0.89 m a loop = 1.11 m/s, slide 0.10<br>`run` 18 f (0.6 s), 1.61 m a loop = 2.68 m/s, slide 0.12<br>`step_up` 56 f (1.9 s), plays once, ends 0.50 m on and 0.30 m up | **good** | Quick small steps; the run has a real flight phase and pumping arms; never still in idle. | [strip](motion/person_child_a.jpg) |
| `person_child_b` | a boy of about ten in a shirt, short trousers and a cap | 2900 / 1452 | `idle` 170 f (5.7 s), slide 0.03<br>`walk` 25 f (0.8 s), 0.96 m a loop = 1.15 m/s, slide 0.17<br>`run` 18 f (0.6 s), 1.76 m a loop = 2.94 m/s, slide 0.19 | **good** | The boy's run is the fastest thing on the platform (2.9 m/s); his idle is the most restless. | [strip](motion/person_child_b.jpg) |
| `person_driver_a` | a carter in a waistcoat and flat cap, seated, the reins in his hands | 2900 / 1452 | `drive` 120 f (4.0 s), slide 0.03<br>`sit` 240 f (8.0 s), slide 0.02 | **good** | drive: the body rides the cart's jolts and the hands work the reins. sit: the same man waiting on his seat. | [strip](motion/person_driver_a.jpg) |
| `person_farmhand_a` | a farm hand in shirt sleeves and a straw hat with a hoe | 2900 / 1454 | `work_hoe` 110 f (3.7 s), slide 0.00<br>`idle` 250 f (8.3 s), slide 0.02 | **good** | Lifts the blade, chops in ahead and draws back, three times, then a breath. In idle he rests on the hoe. | [strip](motion/person_farmhand_a.jpg) |
| `person_guard_a` | a railway guard in a navy uniform with his green flag | 2900 / 1454 | `idle` 240 f (8.0 s), slide 0.02<br>`wave` 150 f (5.0 s), slide 0.03<br>`walk` 34 f (1.1 s), 1.45 m a loop = 1.28 m/s, slide 0.08 | **good** | The wave reads from the game camera: the flag goes up, swings from side to side above his head and comes down, his head following the train. The flag is a stiff sheet: it does not flutter. | [strip](motion/person_guard_a.jpg) |
| `person_labourer_a` | a yard labourer in shirt sleeves with a shovel | 2900 / 1454 | `work_shovel` 96 f (3.2 s), slide 0.00<br>`idle` 240 f (8.0 s), slide 0.01 | **good** | Thrust into the heap, lever, lift, turn and throw to the left. In idle the shovel stands on the ground under his right hand and the left wipes his brow. | [strip](motion/person_labourer_a.jpg) |
| `person_man_a` | a man in a charcoal three-piece suit and a bowler | 2900 / 1452 | `idle` 240 f (8.0 s), slide 0.02<br>`walk` 34 f (1.1 s), 1.46 m a loop = 1.29 m/s, slide 0.09<br>`talk` 200 f (6.7 s), slide 0.02<br>`step_up` 64 f (2.1 s), plays once, ends 0.50 m on and 0.30 m up | **good** | The reference walk: heel strike, a nearly straight standing leg, push-off from the toe, arms counter-swinging. Idle checks his watch; talk gestures with one hand; step_up takes the rail. | [strip](motion/person_man_a.jpg) |
| `person_man_b` | a working man in a brown tweed jacket, a tan waistcoat and a flat cap | 2900 / 1452 | `idle` 270 f (9.0 s), slide 0.02<br>`walk` 36 f (1.2 s), 1.34 m a loop = 1.12 m/s, slide 0.06<br>`talk` 230 f (7.7 s), slide 0.02 | **good** | A slower, heavier walk than man_a, leaning into it, the arms swinging less. In idle a hand comes up to scratch; talk turns his head to the listener and makes the points with his hands. | [strip](motion/person_man_b.jpg) |
| `person_man_c` | a young man in a cream linen jacket and a straw boater, a parcel in his hand | 2900 / 1450 | `idle` 210 f (7.0 s), slide 0.02<br>`walk` 32 f (1.1 s), 1.57 m a loop = 1.47 m/s, slide 0.07 | **good** | The longest, briskest stride on the platform; the parcel hangs steady in one hand while the other arm swings. A hand to his boater in idle. | [strip](motion/person_man_c.jpg) |
| `person_mower_a` | a mower in shirt sleeves and a waistcoat with a scythe | 2900 / 1452 | `work_scythe` 64 f (2.1 s), 0.63 m a loop = 0.30 m/s, slide 0.01 | **good** | One long stroke from right to left with the whole trunk, back with the blade lifted, a short step with each foot: 0.63 m of ground a loop. | [strip](motion/person_mower_a.jpg) |
| `person_porter_a` | a railway porter in a waistcoat with rolled sleeves and a peaked cap, with his sack truck | 2980 / 1484 | `idle` 260 f (8.7 s), slide 0.01<br>`push` 36 f (1.2 s), 1.43 m a loop = 1.19 m/s, slide 0.09 | **good** | Walks behind the truck with both hands on its rail, the truck leant back on its wheels, which turn by exactly the ground covered. Waiting, the truck stands on its toe plate with his hand on it. | [strip](motion/person_porter_a.jpg) |
| `person_seated_a` | a man in a flat cap sitting with a folded paper | 2900 / 1450 | `sit` 300 f (10.0 s), slide 0.04 | **good** | Head down on his paper most of the time, a look round, a shift of his weight, a foot that moves. Small movements, as they should be; he needs a bench under him. | [strip](motion/person_seated_a.jpg) |
| `person_seated_b` | a woman in a mauve skirt sitting with a bag on her lap | 2898 / 1447 | `sit` 270 f (9.0 s), slide 0.04 | **good** | Hands on the bag in her lap; breathes, looks round, shifts her weight. | [strip](motion/person_seated_b.jpg) |
| `person_smith_a` | a blacksmith in a leather apron at his anvil | 2974 / 1487 | `work_hammer` 120 f (4.0 s), slide 0.00 | **good** | Three blows, the iron turned, a look at it; the left hand holds the work. He stays at his anvil: one clip. | [strip](motion/person_smith_a.jpg) |
| `person_stationmaster_a` | the stationmaster in a dark frock coat and a gold-banded cap | 2900 / 1452 | `idle` 300 f (10.0 s), slide 0.02<br>`walk` 38 f (1.3 s), 1.31 m a loop = 1.04 m/s, slide 0.06 | **good** | A measured walk with little arm swing; in idle he stands very upright and takes out his watch. | [strip](motion/person_stationmaster_a.jpg) |
| `person_traveller_a` | a man in tweed with a leather suitcase | 2900 / 1452 | `idle` 220 f (7.3 s), slide 0.02<br>`walk` 35 f (1.2 s), 1.42 m a loop = 1.21 m/s, slide 0.08<br>`step_up` 66 f (2.2 s), plays once, ends 0.50 m on and 0.30 m up | **good** | Walks leaning a little away from the suitcase, which swings less than the free arm. step_up takes the rail with the free hand. | [strip](motion/person_traveller_a.jpg) |
| `person_traveller_b` | a woman in a green jacket and a long mauve skirt with a bag | 2899 / 1454 | `idle` 260 f (8.7 s), slide 0.02<br>`walk` 31 f (1.0 s), 1.11 m a loop = 1.07 m/s, slide 0.09<br>`step_up` 70 f (2.3 s), plays once, ends 0.50 m on and 0.30 m up | **good** | Her bag on the right, short steps, the skirt swinging. | [strip](motion/person_traveller_b.jpg) |
| `person_woman_a` | a woman in a long blue skirt, a white blouse and a wide flowered hat | 2899 / 1454 | `idle` 250 f (8.3 s), slide 0.02<br>`walk` 32 f (1.1 s), 1.08 m a loop = 1.01 m/s, slide 0.09<br>`talk` 220 f (7.3 s), slide 0.02<br>`step_up` 72 f (2.4 s), plays once, ends 0.50 m on and 0.30 m up | **good** | Short quick steps under a long skirt that swings with the stride; a hand goes to her hat in idle. In step_up the skirt bells out more than cloth would. | [strip](motion/person_woman_a.jpg) |
| `person_woman_b` | a woman in a long claret coat and a small hat, a furled umbrella in her hand | 2900 / 1456 | `idle` 280 f (9.3 s), slide 0.02<br>`walk` 34 f (1.1 s), 1.06 m a loop = 0.94 m/s, slide 0.11 | **good** | Carries the furled umbrella down by her side; in idle a hand goes to her coat. | [strip](motion/person_woman_b.jpg) |
| `person_woman_c` | a countrywoman in a grey-green dress, an apron, a shawl and a bonnet, a basket in her hand | 2900 / 1450 | `idle` 230 f (7.7 s), slide 0.02<br>`walk` 34 f (1.1 s), 0.96 m a loop = 0.84 m/s, slide 0.06<br>`talk` 240 f (8.0 s), slide 0.02 | **good** | The basket hangs steady from one hand; in idle the other goes to her hip. A pale patch on the apron (a bake flaw) shows close up. | [strip](motion/person_woman_c.jpg) |
| `animal_cow_a` | a black-and-white dairy cow | 2950 / 1475 | `idle` 210 f (7.0 s), slide 0.38<br>`graze` 250 f (8.3 s), slide 0.00<br>`walk` 44 f (1.5 s), 1.36 m a loop = 0.93 m/s, slide 0.02 | **good** | Idle: head up, chewing, a look round, ears and tail at the flies, a hind leg rested. Graze: the muzzle works an arc and tears, a foreleg steps. A four-beat walk. | [strip](motion/animal_cow_a.jpg) |
| `animal_cow_a_brown` | a brown-and-white cow | 2950 / 1475 | `idle` 228 f (7.6 s), slide 0.35<br>`graze` 236 f (7.9 s), slide 0.00<br>`walk` 46 f (1.5 s), 1.36 m a loop = 0.89 m/s, slide 0.01 | **good** | As cow_a on her own clock. | [strip](motion/animal_cow_a_brown.jpg) |
| `animal_cow_b` | a black-and-white dairy cow, a grazer | 2950 / 1475 | `graze` 268 f (8.9 s), slide 0.00<br>`walk` 42 f (1.4 s), 1.36 m a loop = 0.97 m/s, slide 0.01<br>`idle` 196 f (6.5 s), slide 0.40 | **good** | The grazer: the .glb stands head down. | [strip](motion/animal_cow_b.jpg) |
| `animal_cow_b_brown` | a brown-and-white cow, a grazer | 2950 / 1475 | `graze` 222 f (7.4 s), slide 0.00<br>`walk` 45 f (1.5 s), 1.36 m a loop = 0.91 m/s, slide 0.02<br>`idle` 242 f (8.1 s), slide 0.33 | **good** | As cow_b on her own clock. | [strip](motion/animal_cow_b_brown.jpg) |
| `animal_cow_c` | a black-and-white cow lying down, chewing the cud | 2950 / 1477 | `lie` 280 f (9.3 s) | **good** | Lying, chewing the cud: the jaw, the flanks breathing, an ear, the head comes round, the tail flicks. | [strip](motion/animal_cow_c.jpg) |
| `animal_cow_c_brown` | a brown-and-white cow lying down | 2950 / 1477 | `lie` 250 f (8.3 s) | **good** | As cow_c on her own clock. | [strip](motion/animal_cow_c_brown.jpg) |
| `animal_dog_a` | a black-and-white farm collie | 1800 / 902 | `trot` 11 f (0.4 s), 0.75 m a loop = 2.04 m/s, slide 0.00<br>`walk` 18 f (0.6 s), 0.59 m a loop = 0.99 m/s, slide 0.07<br>`sit` 200 f (6.7 s), slide 0.00<br>`idle` 170 f (5.7 s), slide 0.18 | **far only** | Trot and walk read as a dog at once. The sit is an approximation (folded hind legs from a two-bone leg) and the head is too fox-like close up. | [strip](motion/animal_dog_a.jpg) |
| `animal_duck_a` | a mallard drake | 800 / 402 | `swim` 120 f (4.0 s), 1.40 m a loop = 0.35 m/s<br>`dabble` 180 f (6.0 s)<br>`waddle` 16 f (0.5 s), 0.13 m a loop = 0.24 m/s, slide 0.09 | **good** | Dabble is the best clip here: tips up, tail in the air, feet paddling, wobbles, comes back. Swim rocks and paddles; the waddle rolls. | [strip](motion/animal_duck_a.jpg) |
| `animal_hen_a` | a brown hen | 800 / 402 | `peck` 210 f (7.0 s), slide 1.46<br>`walk` 18 f (0.6 s), 0.17 m a loop = 0.28 m/s, slide 0.16 | **good** | Pecks in quick jabs, scratches with one foot, looks round with jerks of the head; the walk thrusts the head with each step. | [strip](motion/animal_hen_a.jpg) |
| `animal_horse_a` | a bay draught horse in harness | 2948 / 1476 | `idle` 230 f (7.7 s), slide 0.41<br>`walk` 36 f (1.2 s), 1.46 m a loop = 1.22 m/s, slide 0.08 | **far only** | The pulling walk is right (head low and reaching, short stride) and the idle rests a hind leg. Close up the horse itself is the weakest sculpt here: rounded masses, not a horse's anatomy. | [strip](motion/animal_horse_a.jpg) |
| `animal_horse_c` | a grey farm horse at grass | 2950 / 1477 | `graze` 264 f (8.8 s), slide 0.00<br>`idle` 216 f (7.2 s), slide 0.43<br>`walk` 35 f (1.2 s), 1.66 m a loop = 1.42 m/s, slide 0.11 | **far only** | Graze reaches the grass with a foreleg forward; walk and idle as the harness horse. Same sculpt, same weakness close up. | [strip](motion/animal_horse_c.jpg) |
| `animal_rook_a` | a rook | 900 / 452 | `fly` 27 f (0.9 s), 8.10 m a loop = 9.00 m/s<br>`glide` 110 f (3.7 s), 29.70 m a loop = 8.10 m/s<br>`perch` 200 f (6.7 s) | **far only** | The wingbeat has a leading inner wing and a following hand; glide holds the wings up and banks a little; perch folds them and looks about. Close up the wings are planks. | [strip](motion/animal_rook_a.jpg) |
| `animal_sheep_a` | a sheep | 2300 / 1152 | `idle` 190 f (6.3 s), slide 0.26<br>`graze` 200 f (6.7 s), slide 0.00<br>`walk` 27 f (0.9 s), 0.77 m a loop = 0.85 m/s, slide 0.16<br>`trot` 14 f (0.5 s), 1.03 m a loop = 2.21 m/s, slide 0.00 | **good** | Graze with quick small steps, a walk, a trot for when the dog comes, an idle with the head up. | [strip](motion/animal_sheep_a.jpg) |
| `animal_sheep_b` | a sheep, a grazer | 2300 / 1152 | `graze` 224 f (7.5 s), slide 0.00<br>`walk` 26 f (0.9 s), 0.77 m a loop = 0.88 m/s, slide 0.10<br>`trot` 13 f (0.4 s), 1.03 m a loop = 2.38 m/s, slide 0.00<br>`idle` 170 f (5.7 s), slide 0.28 | **good** | The grazer of the pair. | [strip](motion/animal_sheep_b.jpg) |
| `animal_starling_a` | a starling | 600 / 292 | `fly` 20 f (0.7 s), 6.67 m a loop = 10.00 m/s<br>`glide` 45 f (1.5 s), 13.50 m a loop = 9.00 m/s<br>`perch` 170 f (5.7 s) | **far only** | A fast flicker of wings, which is all a starling is from the game camera. Baked at 30 fps it flaps 6 times a second, half the real rate. | [strip](motion/animal_starling_a.jpg) |
| `prop_life_washing_a` | washing on a line: a sheet, a shirt, long johns, a red cloth and a towel | 2772 / 1416 | `wind` 180 f (6.0 s) | **good** | Each piece swings out with the gusts, late at its hem, ripples run across it and the corners flutter; the sheet is slow, the small cloth flies. | [strip](motion/prop_life_washing_a.jpg) |

## What is still not good enough

1. **Right up close, people are still game figures, not photographs.** 2,900 triangles and a 512 texture: the face is the planes
   of a head with eyes, brows and a mouth laid on, the hands are mittens. From the game camera and the near camera they read as
   people; with the player's nose on them they do not. That needs a second, denser mesh for the nearest zoom, not more paint.
2. **Cloth follows the body, it does not lag behind it.** Skirts, coat tails and aprons bend with the legs through the skin
   weights; there is no secondary motion (a hem that arrives late, a coat that flaps). The woman's step_up shows it: the skirt
   bells out like a solid.
3. **The horses and the dog are first-pass sculpts.** Their movement is right; their bodies are not good enough close up.
4. **No transitions.** Every clip is a loop (step_up apart). There is no start or stop of a walk, no sitting down or getting up,
   no cow lying down, no bird taking off or landing: the engine has to cut or cross-fade between clips, and should do it where
   the poses are near each other (a walk's mid-stance to idle, graze to idle with the head coming up is the worst case).
5. **Judged as frames, not as film.** See "How it was judged". Someone should watch the films before this is called done.
6. Small things: the guard's flag is stiff; the angler has no line; a pale patch on `person_woman_c`'s apron; there is no lying
   sheep and the hen has no standing idle; talk clips are not paired (two talkers do not take turns).
