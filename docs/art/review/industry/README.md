# Industries: review

## First pass, night of 13 to 14 November 2026

The four freight industries the simulation names (`content/industries.wbdata`) and the grain wagon, one pass each.
Every image is the **exported** `.glb` with its sidecar and weathering mask, the shared weathering previewed at the
sidecar's age, on the photographed review ground among the 1905 village's own exported buildings, in a low spring
evening sun (21 degrees, from the west-north-west), Cycles, neutral colour (`art/blender/industry/review.py`). The
main line and its train are stand-ins of the track kit and the rolling stock area's exported wagons. Smoke and steam
are the engine's (the anchors are in the sidecars), so the chimneys stand cold here.

![All four along a main line, from the game camera](family_game.jpg)
![Low, with a goods train of coal and grain](family_low.jpg)

| Id | Tiles | Height | Tris | Anchors |
|---|---|---|---|---|
| `industry_colliery` (+ `industry_colliery_sheave`, rotor x 2) | 3 x 3 | 24.2 m (chimney) | 88,944 (+ 888) | `chimney_a/b`, `steam_a/b`, `loading_a/b`, `light_firing`, `door`, `dust_screens` |
| `industry_power_station` | 3 x 3 | 31.2 m (chimney) | 86,299 | `chimney_a/b`, `steam_a/b/c`, `soot_boilers`, `light_firing`, `door` |
| `industry_farm` | 2 x 2 | 6.3 m | 73,976 | `door`, `door_b`, `pump`, `hens` |
| `industry_flour_mill` | 2 x 2 | 24.1 m (chimney; eaves 15.4) | 78,403 | `chimney_a`, `steam_a`, `hoist`, `door` |
| `wagon_grain_a` (shares `wagon_wheelset_a`) | 6.00 m over couplers | 3.62 m | 31,016 | `hatch_a..c`, `outlet_a/b`, couplers |

How they are made and what the engine must know is in `docs/art/asset-contract.md`, "Industries". The asset log is
the working notes.

### The colliery

![from the game camera](colliery_game.jpg)
![the pit bank, the screens and the wagons](colliery_near.jpg)

A small pit in hill country: the timber headframe over the shaft with its two sheave wheels (one mesh, turned opposite
ways by `spin`), the pit bank deck at 4.4 m with tubs and a cage at bank, the winding engine house with its ropes going
in high in the gable, the boiler house with its firing doors open and one fire glowing, the 24 m chimney, the screens in
corrugated iron on timber trestles over the colliery's own siding with loaded wagons under the chutes, the spoil tip at
the back with its tub way and a tub tipping, a boundary of old sleepers, pit props, land-sale coal and a coal cart, a
lamp room. Coal dust blackest under the screens, black puddles, weeds where nobody treads.

### The power station

![from the game camera](power_game.jpg)
![the generating hall's gable and the coal road](power_near.jpg)

A municipal electricity works: the generating hall of red brick with buff bands, pilasters and tall round-headed iron
windows, a great window and doors in its gable, a glazed lantern on the ridge; the boiler house with a ridge
ventilator its whole length; two round chimneys of 28 and 31 m; the coal road along the front with loaded wagons over
the hopper, a bucket elevator in a corrugated tower and a covered gantry into the boiler house; brick coal staithes;
a timber cooling tower over its pond; a fenced transformer compound and switch house; a setted forecourt with a gas
lamp and a cable drum on a handcart.

### The farm

![from the game camera](farm_game.jpg)
![the yard](farm_near.jpg)

An arable farm yard: the barn in silver-grey weatherboard on a brick plinth, half-hipped, its midstrey porch open on
the threshing floor; the cart shed with two carts; a corn rick on staddle stones with a thatched cone and a long rick
half used; the tarred granary on nine staddle stones, its steps stopping short; sacks of grain at their foot and on a
cart; the pump and trough, a hen house on iron wheels, the muck heap with a fork in it, mud, straw, ruts, puddles, the
field gate standing open. It is placed beside `farmhouse_a` and `barn_a` here, and belongs with them.

### The flour mill

![from the game camera](mill_game.jpg)
![the loading side](mill_near.jpg)

A steam roller mill: five floors of red brick with buff bands at each floor, rows of segmental iron windows, tie
plates where the floors bear, the lucam in weatherboard with the loading doors stacked under it (some open), a sack of
grain on its way up on the hoist rope, the cart door under a floury canopy, the engine and boiler wing and a square
chimney standing in the yard, a cart of grain sacks, flour sacks on a sack barrow, flour dust on the setts.

### The grain wagon

![on the rolling stock area's stage](wagon_grain_stage.jpg)
![in a train with the coal wagon and the van](wagon_line.jpg)

A covered grain hopper wagon on the four-wheel kit (`art/blender/industry/wagon_grain.py` uses the rolling stock area's
`wagons.py`): red-oxide planked body without side doors, three roof hatches on a running board (the middle lid thrown
back), an end ladder, two discharge hoppers under the floor. Its geometry report fails only `coplanar_faces` (framing
on framing), as the kit's own van does.

## Not good enough yet

- **Nothing moves in these stills.** The chimneys, the winding engine's exhaust, the boilers and the cooling tower carry
  anchors, and the colliery's sheaves are rotor parts, but smoke, steam and turning wheels are the engine's to add; none
  of it has been seen in Unreal or in motion. There are no people, horses or hens at work (the anchors `hens`, `door*`,
  `hoist`, `loading_*` are there for the engine).
- **Over the triangle guideline**: 74k to 89k against 60k for a building, a third of it the flora area's grass tufts
  joined in. Per tile it is 9k to 18k, below a village cottage, and Nanite carries it, but the files are 53 to 83 MB
  with their embedded textures.
- **Puddles** are flat sheets in hollows: they read as water from the game camera, but close to, their shores are too
  clean, and they need the engine's water material to look wet rather than glossy.
- **The spoil tip is small and partly hidden** behind the screens: a 3 x 3 footprint leaves room for a 3.7 m tip, not
  the hill a real one would be. It reads as a grey heap, not yet as the landmark of a colliery.
- **Flour dust** is pale patches on the setts and the sills; it reads as dust from the game camera, as paper close to.
- **The farm is dark** under the low sun: weathered boards and old mossy tiles. Right for the material, but it needs
  the brighter game light to sit beside the village.
- Small parts that only resolve close: the cage, the sheave platform's railings, the transformer bushings, the wires.
- The power station's cooling tower top is a flat dark opening (its steam will hide it), and the long rick is plainer
  than the round one.
