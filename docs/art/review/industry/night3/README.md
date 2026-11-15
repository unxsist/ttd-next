# Night 3: the new chains' industries, the road station parts and the cargo loads, review

2026-11-15, night. Every image is the **exported** `.glb` with its sidecar and weathering mask, the shared weathering
previewed at the sidecar's age, on the review ground in the low evening sun (21 degrees, west-north-west), Cycles,
neutral colour (`art/blender/industry/n3_review.py`). The industries stand at a country road with a cottage and a farm
for scale; the forests carry the flora area's spruce and pine on their `tree_*` anchors, as the engine plants them.
Smoke, steam and flare flames are the engine's (anchors in the sidecars); the stock piles are the engine's too, drawn
from the load meshes on the `pile_<cargo>_<n>` anchors, so the yards' stock places stand empty here.

The ids, footprints and asset years are core 3's (`content/industries.wbdata`): each type has an early asset and a
modern one from the year given there.

## The chains

Each sheet: the chain along a road from the game camera (early assets north of the road, their modern successors south of
it, turned to face it), then the early side and the modern side closer.

| Type | Footprint | Early | Modern (from) |
|---|---|---|---|
| forest | 4 x 4 | `industry_forest_1900_a`: a logging clearing, skid road, portable engine and saw bench, huts, log landing | `industry_forest_1980_a` (1980): harvester and forwarder, brash mats, gravel landing, cabin |
| sawmill | 3 x 3 | `industry_sawmill_1890_a`: open saw shed, brick engine house, log gantry | `industry_sawmill_1975_a` (1975): clad mill, kilns, silo, log loader (`_crane`, rocker) |
| paper mill | 4 x 4 | `industry_papermill_1890_a`: machine house, finishing house, chimney, tank tower, pond | `industry_papermill_1975_a` (1975): dryer hall with vents, pulp tower, chip piles, reel dock |
| printing works | 3 x 2 | `industry_printworks_1910_a`: brick and terracotta front, north-light press hall | `industry_printworks_1985_a` (1985): brick office, two-tone hall, reel store, car park |
| iron mine | 3 x 3 | `industry_ironmine_1890_a`: steel headgear (`_sheave` x 2), kilns, ore bins, chimney | `industry_ironmine_1970_a` (1970): benched face, crawler shovel, dump truck, crusher, bunker |
| steel mill | 5 x 5 | `industry_steelworks_1900_a`: two blast furnaces, hot-blast stoves, cast house, blowing-engine house | `industry_steelworks_1970_a` (1970): big furnace in its tower, stoves, BOS plant, gas holder, 62 m stack |
| factory | 4 x 4 | `industry_factory_1890_a`: brick engineering works, sawtooth shops, square stack | `industry_factory_1990_a` (1990): clad sheds with a colour band, brick office, docks, yard |
| oil wells | 4 x 4 | `industry_oilwells_1900_a`: timber derricks, walking beams and band wheels, stave tanks, crude pits | `industry_oilwells_1970_a` (1970): four pumpjacks (`_beam` rocker, `_crank` rotor, `_pitman` link), separator, tanks |
| refinery | 5 x 5 | `industry_refinery_1910_a`: fire stills, condenser box, guyed chimneys, tanks in bunds, cooperage | `industry_refinery_1970_a` (1970): columns, cracker, spheres, floating-roof tanks, flare |
| fuel depot | 3 x 3 | `industry_fueldepot_1920_a`: riveted tanks in an earth bund, drum shed, tanker stand | `industry_fueldepot_1980_a` (1980): white tanks in a concrete bund, covered loading gantry |

![Wood and paper](chain_wood.jpg)
![Iron and steel to goods](chain_steel.jpg)
![Oil and fuel](chain_oil.jpg)

## The original industries, modernised

The four industries of 1905 had no later asset, so a 1980 county showed Edwardian pits. Each now has a successor
(core 3 picks it by year): `industry_colliery_1960_a` (a steel tower headgear with two sheave rotors, clad heapstead
and washery, brick winder and fan houses, pithead baths, a rapid-loading bunker over the siding),
`industry_power_station_1960_a` (brick boiler house and turbine hall with tall glazing, a 70 m concrete stack, a
precipitator, coal galleries, a transformer compound; the cooling towers are their own asset), `industry_farm_1970_a`
(a steel portal barn of straw bales, galvanised grain bins and a dryer, a tractor and trailer) and
`industry_flour_mill_1960_a` (concrete silos with a head house, a concrete-frame mill block, intake and loading docks).

![Colliery and power station from 1960, farm from 1970, flour mill from 1960](modern_originals.jpg)

## The road station parts

Core 1's four kinds (`docs/core/api.md` 20.1), five eras each (1910, 1930, 1965, 1995, 2045; depots 1905 to 2045):

| Kind | Ids | Where |
|---|---|---|
| drive-through bus stop (kPartBusStop) | `stop_bus_<era>_a` | drawn over the straight road module; anchors `stop_l`, `stop_r` |
| drive-through goods stop (kPartLorryStop) | `stop_lorry_kerb_<era>_a` | over the straight road module; `stop_l`, `stop_r` |
| bus bay (kPartBusBay) | `stop_bus_bay_<era>_a` | its own tile, opening to -Y; `bay_0`, `door` |
| lorry bay (kPartLorryBay) | `stop_lorry_<era>_a` | its own tile, opening to -Y; `bay_0`, `bay_1`, `door`, `pile_0`, `pile_1` on the dock |
| road depot | `depot_road_<era>_a` | its own tile, door on -Y; `door`, `inside` |

![1910](stops_1910.jpg)
![1930](stops_1930.jpg)
![1965](stops_1965.jpg)
![1995](stops_1995.jpg)
![2045](stops_2045.jpg)

From 1965 the flags carry the 2D pictogram plates (`art/2d/night3/signs/sign_faces`, GPT image, used as drawn
through UVs into the sheet): the blue bus sign on the bus stops and bus bays, the blue loading sign on the goods stops.
The 1910 and 1930 flags stay plain enamel and a red disc, as their years had them.

![1965: the bus flags (left) and the goods flag (right) with their pictograms](stops_signs_1965.jpg)

## An industry failing

Every industry has a struggling and a closed overlay (`art/blender/industry/n3_decay.py`), made from its own geometry:
its glass panes are boarded (on the wall's face, over the whole opening: fresh deal or old planks before 1950, plywood
or steel screens after) or smashed; its roofs lose slates in holes with the battens showing, their glazing is smashed,
moss greens them; ivy climbs its walls from the ground; weeds and willowherb take the yard; its steel blooms with rust;
the gate is shut. The engine adds the rest: cold chimneys, no fire glow, machines still, no stock, deeper weathering.
Each sheet: the industry as it runs, struggling and closed, from the game camera; then struggling and closed close.

![The 1890 factory: running, struggling, closed](decay_factory_1890_a.jpg)
![The 1900 steelworks (the pig beds' glow is the base mesh's: the engine dims it when closed)](decay_steelworks_1900_a.jpg)
![The 1910 refinery](decay_refinery_1910_a.jpg)
![The 1980 forest](decay_forest_1980_a.jpg)
![The 1985 printing works](decay_printworks_1985_a.jpg)

From the game camera the three states read apart by their roofs: running clean; struggling with faded plastic
tarpaulins weighted with tyres and sandbags over the leaks (a firm patching instead of repairing); closed with holes,
moss and overgrowth. The engine's thinner, then cold, chimneys complete it.

## The cargo loads

For wagons (about 6 x 2.4 m) and lorries (`_short_a`, about 3.2 x 2.2 m), origin at the bed's centre on its top, length
along Y; copies stand side by side as the yard piles. wood `load_logs`, planks `load_timber`, pulp `load_chips`, paper
`load_paper`, iron_ore `load_ore`, steel `load_coils`, goods `load_goods`, oil and fuel `load_tank_a` and `load_drums`.

![The loads, a second copy of each beside it](loads_near.jpg)
![Ore, the skid tank, drums](loads_near2.jpg)

Steel before coil (core 3: "steel plate and bar"): `load_bar_a` and `load_bar_short_a`, tied bundles of round bar, a
plate stack and rolled steel joists on bearers, for any year and the only steel load before about 1950 (hot-rolled coil
is a later product), here beside the coils.

![Bar, plate and joists (left, wagon and lorry) beside the coils (right)](loads_steel.jpg)

## In the game (v0.4 smoke, Marlvale 1905)

The integrator's v0.4 smoke caught the six early industries of Marlvale and the first road depot and bus stop in the
packaged game on the build PC (`C:\ttd\captures\v04-industries`, `v04-road1`), from the game camera at play distance.

![Sawmill, paper mill / iron mine, steel mill / oil wells, refinery, in the game](game_v04_industries_1905.jpg)
![The 1905 road depot and the 1910 bus stop the player just built, in the game (2x crop)](game_depot_stop_1905.jpg)

Verdicts: the paper mill, the refinery, the iron mine and the sawmill read as real Edwardian works in their fields,
weathered and smoking, and fit their sites; the depot reads as a brick and slate garage, not a toy. Faults:

- **The steel mill's cast house** showed its pig beds as near-white diagonal stripes behind the arches: the engine
  multiplies `emit_` tints by 14 on an orange base, so a floor of beds at tints of 0.6 to 0.85 blew out. Fixed the same
  morning: the beds are now an uneven cast (a third bright orange at 0.12 to 0.2, a third dull red, a third crusted
  dark), the runner 0.24, the tapholes 0.4; the 1970 works' cast house and the 1910 refinery's still door likewise.
  Re-exported (no geometry change, so the overlays stand); not yet seen in the game.
- **Map trees stand inside the yards** of the oil wells and the sawmill and crowd the steel mill, and in the 1955 lorry
  scene (`v04b-road_lorries`) a pine grows through the 1930 road depot's roof: the forest scatter keeps off neither
  industry footprints nor the player's road buildings (not mine; raised).
- **The 1910 bus stop** is right for its year (a shelter, a bench, two posts) but barely reads at play distance.
- **The 1910 refinery's tanks** come out one even rust-pink in the game (the integrator's read too): the iron class's
  weathering covers their oxide and black paints alike. They want differing paints and ages per tank, stains and runs
  that show at play distance (runs as geometry or their own slot, since vertex tints need vertices).
- **The 1890 iron mine's calcining kilns** read from above as a box with three round holes (the integrator took them for
  ore bins). True to a kiln bank, but they need ore heaps and tubs on the charging deck, a hoist, and the engine's smoke
  on their `smoke_kiln_*` anchors to read as kilns.
- The refinery's footprint shows a neat two-step kerb all round, a little like a model's base board: that is the
  engine's levelled site, not the asset (the yard's own ground sinks its rim below z = 0).

## Counts and budgets

| Set | Assets | Triangles |
|---|---|---|
| New-chain industries, early and modern | 20 (+ 7 moving parts) | 12k to 60k each |
| The four original industries, modernised | 4 (+ sheave rotor) | 20k to 42k |
| The four 1905 industries, made leaner tonight | 4 | 92k/90k/76k/83k down to 59k/67k/55k/62k |
| Struggling and closed overlays | 56 | 1k to 46k each (most of it merged weeds) |
| Road station parts (bus stop, goods stop, bus bay, lorry bay, five eras; depots 1905-2045) | 25 | 0.8k to 6k |
| Cargo loads | 22 | 0.4k to 6.7k |

## Not good enough yet

- **The machines** (the 1970 mine's shovel and dump truck, the 1970 works' goliath crane, the forest's harvester and
  forwarder) were rebuilt in a second pass: crawlers with shoes and grousers, lugged tyres with rims and bolts, bogie
  tracks, chamfered panels, chipped paint, a harvester head with feed rollers and knives. They hold up from the game
  camera and at the near views; at a hand's breadth they are still plainer than the buildings.
- **The modern paper mill's colour bands** come out grey under the cladding texture; the 1975 and 1985 buildings lean on
  their textures and read plainer than the brick works of 1890.
- **The yards' stock places stand empty** until the engine fills them; a bare levelled deck reads a little sterile on its own.
- **Seen in the game only in part**: the six 1905 industries of Marlvale, the 1905 depot and the 1910 bus stop (above).
  The modern variants, the lorry bays, the loads on piles and the decay overlays switched by state are still unjudged
  in Unreal.
- **The tall modern assets** (the 70 m stack, the 30 m silo mill) are cropped by the review's game camera framing.
- **The 1905 power station and flour mill** are still a little over the 60k guideline (67k, 62k) after tonight's slimming;
  their slate roofs are laid slate by slate and could move to course roofs.
- **Drive-through goods stops** are modest (a shelter and a bench each side); they could carry more.
- The lorries' beds (another artist's) carry built-in loads or closed bodies, so the engine cannot show our loads on them yet
  (raised with the plan).
