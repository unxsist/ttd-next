"""The words of docs/art/review/life/MOTION.md (docs_motion.py): what moves, how it was judged, and what is not good enough."""

INTRO = """
# Review: life in motion (vertex-animated people, animals, birds and washing)

This round they move. Every figure here is one mesh with its clips baked to vertex-animation textures, exactly as
`docs/art/asset-contract.md` ("Animated life") lays down; what the build adds to that section is noted there under
"As built".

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

**The second pass** (same ids, same contract). The horses are sculpted again as horses of 1905 (`horse.py`): a heavy cart horse
in harness and a lighter grey at grass, with the anatomy that shows under the hide and shoulders and quarters that work with
the legs. The dog is a collie with a dog's legs. Cattle carry a pied coat laid round the body instead of through it, on an
angular dairy frame; sheep are boxes of fleece with locks. Hair and cloth have weight (`cloth.py`): manes, tails, the feather
on the cart horse's legs, coat tails, aprons and the guard's flag follow the body late and swing past it; a skirt is no longer
part of the legs but hangs from the waist and is pushed by them, and its hem stays off the ground. New: a lying sheep, the
hen's standing idle, the angler's line and float, the starling's wingbeat at ten a second.

**How it was judged.** From rendered strips (ten moments of every clip side by side, one Cycles frame per figure, on the GPU),
from the numbers the baker measures (planted-foot slide, leg reach, loop seams), and from frames of the playback scene at the
game camera's distance and close. Since the second pass (2026-11-13, evening) nothing is judged on the shared review camera's
plain green plane, which makes anything look like a toy: every strip and every playback frame is rendered on the review stage
(`stage.py`: the flora area's real-grass ground, a low evening sun), close and from the game camera. I look at frame sequences; I cannot watch the film play, so rhythm and smoothness between
frames are judged from spacing in the strips and from the numbers, not from seeing it run. The films themselves are on the build PC
(`C:\\ttd\\ws\\life\\work\\play\\*.mp4`) for a human eye.

Verdicts: **good** = reads as the real movement from the game camera and holds at the near camera; **far only** = right from the
game camera, not good enough when the player zooms right in; **not yet** = do not show it.
"""

VERDICTS = {
    "person_man_a": ("good", "The reference walk: heel strike, a nearly straight standing leg, push-off from the toe, arms counter-swinging. Idle checks his watch; talk gestures with one hand; step_up takes the rail."),
    "person_man_b": ("good", "A slower, heavier walk than man_a, leaning into it, the arms swinging less. In idle a hand comes up to scratch; talk turns his head to the listener and makes the points with his hands."),
    "person_man_c": ("good", "The longest, briskest stride on the platform; the parcel hangs steady in one hand while the other arm swings. A hand to his boater in idle."),
    "person_woman_a": ("good", "Short quick steps under a long skirt that hangs from her waist: the knee pushes the front of it forward, the hem follows late and stays off the ground. A hand goes to her hat in idle. In step_up the raised knee tents the front of the skirt and the back hangs."),
    "person_woman_b": ("good", "Carries the furled umbrella down by her side; in idle a hand goes to her coat. The long coat and the dress under it hang and swing as two layers."),
    "person_woman_c": ("good", "The basket hangs steady from one hand; in idle the other goes to her hip. Skirt and apron hang together and swing with the step. (The pale patch on the apron was the first pass's wash leaving convex cloth bright: gone with the wash.)"),
    "person_child_a": ("good", "Quick small steps; the run has a real flight phase and pumping arms, and her dress flies out behind the knees; never still in idle. She climbs the same 0.30 m step as the adults, with more of a climb."),
    "person_child_b": ("good", "The boy's run is the fastest thing on the platform (2.9 m/s); his idle is the most restless."),
    "person_stationmaster_a": ("good", "A measured walk with little arm swing, the tails of his frock coat following the legs late; in idle he stands very upright and takes out his watch."),
    "person_guard_a": ("good", "The flag is cloth: it hangs limp from the stick by his side, flies out when he swings it above his head and falls again, with a ripple running out to the fly. The wave reads from the game camera; his head follows the train."),
    "person_porter_a": ("good", "Walks behind the truck with both hands on its rail, the truck leant back on its wheels, which turn by exactly the ground covered. Waiting, the truck stands on its toe plate with his hand on it."),
    "person_seated_a": ("good", "Head down on his paper most of the time, a look round, a shift of his weight, a foot that moves. Small movements, as they should be; he needs a bench under him."),
    "person_seated_b": ("good", "Hands on the bag in her lap; breathes, looks round, shifts her weight."),
    "person_driver_a": ("good", "drive: the body rides the cart's jolts and the hands work the reins. sit: the same man waiting on his seat."),
    "person_traveller_a": ("good", "Walks leaning a little away from the suitcase, which swings less than the free arm. step_up takes the rail with the free hand."),
    "person_traveller_b": ("good", "Her bag on the right, short steps, the skirt hanging and swinging. In step_up the bag hangs into the skirt the knee has pushed out."),
    "person_labourer_a": ("good", "Thrust into the heap, lever, lift, turn and throw to the left. In idle the shovel stands on the ground under his right hand and the left wipes his brow."),
    "person_smith_a": ("good", "Three blows, the iron turned, a look at it; the left hand holds the work and his leather apron swings with him. He stays at his anvil: one clip."),
    "person_farmhand_a": ("good", "Lifts the blade, chops in ahead and draws back, three times, then a breath. In idle he rests on the hoe."),
    "person_mower_a": ("good", "One long stroke from right to left with the whole trunk, back with the blade lifted, a short step with each foot: 0.63 m of ground a loop."),
    "person_angler_a": ("good", "Holds the rod out, corrects it a little, lifts the tip once a loop. A line runs from the tip to a float on the water 0.30 m below his feet, about 3 m out; the float bobs and is drawn in when the tip lifts. On a bank of another height the float will sit wrong: see water_below_m."),
    "animal_cow_a": ("good", "Black and white, the patches wrapping the sides as hide does; the spine a ridge above the ribs, hook bones, a flat rump, the paunch. Idle: head up, chewing, a look round, ears and tail at the flies, a hind leg rested. Graze: the muzzle works an arc and tears, a foreleg steps. A four-beat walk. The legs are plain cylinders close up."),
    "animal_cow_a_brown": ("good", "As cow_a on her own clock."),
    "animal_cow_b": ("good", "The grazer: the .glb stands head down."),
    "animal_cow_b_brown": ("good", "As cow_b on her own clock."),
    "animal_cow_c": ("good", "Lying, chewing the cud: the jaw, the flanks breathing, an ear, the head comes round, the tail flicks."),
    "animal_cow_c_brown": ("good", "As cow_c on her own clock."),
    "animal_sheep_a": ("good", "A box of fleece with a level back, locks a few centimetres across, dark face and legs. Graze with quick small steps, a walk, a trot for when the dog comes, an idle with the head up. From the game camera a flock of them reads as a flock."),
    "animal_sheep_b": ("good", "The grazer of the pair."),
    "animal_sheep_c": ("good", "Lying on her brisket with her forelegs folded under the wool: chews, breathes, turns her head, flicks an ear."),
    "animal_horse_a": ("good", "A bay cart horse, 1.68 m at the withers, in collar and hames, traces, saddle, breeching and blinkers, with white feathered legs and a blaze. The walk is in draught: the body tipped forward and ahead of its feet, the neck stretched low into the collar and nodding, a short stride; shoulder and quarter work under the hide; mane, tail and feather swing after the movement. Reads as a horse from the game camera and close. The harness is leather and brass by paint and shape only: no buckles, no reins."),
    "animal_horse_c": ("good", "A lighter dapple grey with dark points. Graze takes the muzzle to the grass with the neck let down from low in the chest, as a horse's is; a free walk with the head nodding; an idle that rests a hind leg. Its legs are fine and a little plain close up."),
    "animal_dog_a": ("good", "A collie: broad skull, blunt muzzle, tipped ears, the white collar, chest, blaze, socks and tail tip. The legs bend where a dog's do (elbow and hock), so trot and walk are a dog's, and it sits on its haunches with the forelegs straight. The coat is smoother than a rough collie's."),
    "animal_duck_a": ("good", "Dabble is the best clip here: tips up, tail in the air, feet paddling, wobbles, comes back. Swim rocks and paddles; the waddle rolls."),
    "animal_hen_a": ("good", "Pecks in quick jabs, scratches with one foot, looks round; the walk thrusts the head with each step; the new idle stands and looks with jerks of the head that hold, shifts a foot, shakes her feathers. Her plumage is smooth paint close up."),
    "animal_rook_a": ("far only", "The wingbeat has a leading inner wing and a following hand; glide holds the wings up and banks a little; perch folds them and looks about. Close up the wings are planks."),
    "animal_starling_a": ("far only", "Flies as a starling does: wings beating ten times a second (as fast as 30 frames a second can show; the bird's own rate is eleven or twelve), in bursts with the wings shut between them, rising on the burst and dipping through the pause. Looked at frame by frame: up, half, down. Close up its wings are planks."),
    "prop_life_washing_a": ("good", "Each piece swings out with the gusts, late at its hem, ripples run across it and the corners flutter; the sheet is slow, the small cloth flies."),
}

NOT_GOOD_ENOUGH = """
## What is still not good enough

1. **At the nearest zoom people are game figures, not photographs.** The portraits (`motion/<id>_face.jpg`, three metres away) show
   it plainly: a head that is planes with eyes, brows and a mouth laid on, texture edges that stair-step at collar and cuff, a tie
   that is a bar of colour. Hands are now hands (a palm, four fingers a little curled, a thumb) and head and hands get about
   twice the mesh density of the rest out of the same 3,000 triangles; a nose tip, lips and cheekbones were tried and came out
   as lumps at this voxel size, so they were taken back. A face that holds at three metres needs its own finer sculpt and more
   triangles than the guideline allows a figure: a second, denser mesh for the nearest zoom, or a higher ceiling for the dozen
   people who stand on platforms. That is a decision, not a detail.
2. **Cloth is a model of cloth, not a simulation.** A skirt hangs from the waist and is pushed by the legs; it does not wrap
   round them, crease at the knee or keep its length exactly (pushed far out, as in step_up, it stretches). Coat tails and aprons
   are still carried by the thighs and only follow through. A bag or basket hangs through a skirt that is pushed out past it.
3. **The harness is shape and paint.** Collar, hames, saddle and traces are sculpted; girth, breeching, back strap and bridle are
   painted bands; there are no buckles and no reins, and the traces end at the shaft tugs whether or not there is a cart.
4. **Animals close up:** cattle, sheep and the grey horse have plain cylinders for lower legs; the hen and the duck are smooth
   paint where feathers should be; rook and starling have plank wings. From the game camera none of this shows.
5. **No transitions.** Every clip is a loop (step_up apart). There is no start or stop of a walk, no sitting down or getting up,
   no cow lying down, no bird taking off or landing: the engine has to cut or cross-fade between clips.
6. **Judged as frames, not as film.** See "How it was judged". The films are on the build PC for a human eye.
7. Small things: talk clips are not paired (two talkers do not take turns); the float is only right on a bank 0.30 m above the
   water; the lying sheep shows a hind foot on one side only.
"""
