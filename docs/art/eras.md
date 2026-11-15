# The era bible

How the world looks in each of the four eras, how a town changes from one to the next, and what
has to be built. Written 2026-11-14 for the four Blender artists and three engineers who build
"the decades". The style bible (`style-bible.md`) still holds in every era: photoreal, weathered,
lived in, alive, seen through the game's camera and lens. Nothing toy-like, nothing CG-clean.
This document adds what changes with time.

![The town in 1935, 1965, 1995 and 2050; the street and the railway of each era](eras_sheet.jpg)

Concept art for every era is in `art/2d/concept/eras/` (section 8). It is the target for mood,
mix and density, not for exact designs: build our own shapes, true to the period.

## 1. The four eras at a glance

| | **Brick and Steam** | **Deco and Wire** | **Concrete and Sodium** | **Glass and Current** |
|---|---|---|---|---|
| Years | 1850–1917 | 1918–1949 | 1950–1989 | 1990 on; from 2030 its late phase, **The Quiet** |
| One line | A smoking, crowded brick town where everything moves by horse or steam | Paved roads, wires on poles, white render and the first wave of motor traffic | A replanned town of concrete, towers, ring roads and cars under orange light | Glass, regeneration, then white concrete, timber and green round a maglev |
| Tallest thing | the church spire | the spire, a cinema tower, a works chimney | tower blocks of 15–22 storeys | glass and timber towers of 25–45 storeys by the station |
| Roofs from 800 m | red-brown tile and blue-grey slate, chimneys everywhere | red tile of the suburbs in curves, flat white deco roofs | flat grey roofs, tar and gravel, lift towers | 1990s: red tile, blue glass; Quiet: green roofs, solar glass, terraces with trees |
| Roads | setts in town, gravel and sand lanes outside, no markings | dark tarmac main roads, setts in tram strips, gravel back lanes | grey asphalt everywhere, white and yellow lines, roundabouts, flyovers | 1990s: red brick paving, cycle lanes; Quiet: pale paving, trees, narrow lanes |
| Moving on the roads | horses, carts, handcarts, trams | dark cars, double-deck buses, trams, lorries, bicycles | many colourful boxy cars, rear-engine buses, articulated lorries | 1990s: rounded cars, low-floor trams; Quiet: driverless pods, bicycles, few cars |
| Railway | steam, semaphores, timber sleepers | streamlined steam, first electric suburban lines | diesel and electric, concrete sleepers, catenary portals, colour lights | high-speed electric on viaducts; then the maglev on slender white pylons |
| Air and light | warm coal haze | warm, clearer | cooler, whiter light under a thin high veil; sodium orange at dusk | neutral and clear; The Quiet the clearest air of all |
| Sound | hooves, iron tyres, chuff and whistle, bells | petrol engines, tram bells and squeal, horns | diesel drone, traffic roar, two-tone horns, sirens | tyre roar, then near silence: pods, the maglev's rush, birdsong |

**The two-second test.** At the game camera's middle zoom (the frame about 800 m across) a
player must name the era in two seconds without reading the date. If an era's frame could be
mistaken for its neighbour's, it lacks one of the signatures in the table above. The usual
culprits: roads (the colour and the markings), what moves on them, the roofline, the lamps.

**Era boundaries.** Each era's content is built from its first year; the look of the previous era
lingers until renewal replaces it (section 6). The war years 1914–18 and 1939–45 build nothing
new; the game never shows war. These four names replace the seven working names for 1850–2060 in
`docs/design/beyond.md` (Iron Road to The Quiet); its space eras from The Lift on are unchanged.

## 2. Brick and Steam, 1850–1917

**Mood.** Steam, smoke and horses. A working town crammed round its station: terraces put up by
the dozen, mills and maltings by the line, chapels and pubs on every corner, washing over the
yards. Everything is brick, slate, stone, iron and timber, everything is dirty with coal, and
everything moves: carts, people, livestock, smoke. The richness comes from clutter and life, not
from size; nothing stands higher than the church spire and the mill chimney. It is where the game
starts, and it is built (the M1 village, Marlvale): this era needs **towns of up to 20,000 and
the street life of a real Victorian town**, which the 1905 village does not yet have.

### Architecture

| Type | What | References and materials |
|---|---|---|
| Houses | Cottages (exist), then **terraces**: two-up two-down and larger bay-fronted terraces in long rows straight from the street, back yards with privies and wash-houses, back alleys | Northern English and Flemish industrial terraces. Red or yellow stock brick, stone or brick dressings, slate roofs, many chimney stacks, sash windows, doorsteps on the pavement |
| Better houses | Semi-detached and detached villas in their own gardens toward the edge, behind walls and railings | Victorian villas: polychrome brick, bay windows, gables with bargeboards, conservatories |
| Flats | Few: tenement blocks of four storeys near the works in the biggest towns | Model dwellings: plain brick, iron balconies, courtyards |
| Shops and centre | Shops on the ground floor of three- and four-storey buildings on the main streets, timber shop fronts with plate glass and striped canvas awnings; a covered market hall; a bank and a corn exchange in stone; hotels by the station | High Victorian commercial: stone, terracotta, cast iron, painted signs (legible invented names since 15 November 2026: `town-colour.md` section 6) |
| Civic | Town hall with a clock tower; board school (tall windows, bell turret); chapels; a Carnegie-style library; a drill hall; public baths | Gothic and classical revival in stone and red brick |
| Industry | Mills and warehouses of five storeys with rows of iron-framed windows and a tall square chimney; maltings with kilns; a gasworks with a gasholder in a lattice frame; foundries; a brewery; coal yards | Brick, iron, slate; everything sooted; steam and smoke from every stack |
| Stations | Brick or stone station building with platform canopies on iron columns with valance boards, footbridges, goods sheds, engine sheds, signal boxes, water towers (all exist for the country station). A town station has an iron-and-glass train shed over its platforms | Station building and canopy kit (exists); add the train shed |

### Streets

- **Surface**: granite or basalt **setts** in town streets and the market place; flagstone and
  brick pavements; gravel and sand lanes only outside town. **No sand paths inside a town of
  more than 1,000 people**: that was the first film's biggest giveaway.
- **Kerbs** of granite. Gutters of three rows of setts. Horse troughs, cast-iron bollards.
- **Markings**: none.
- **Lights**: cast-iron gas lamp posts with square glass lanterns, a lamplighter's ladder bar
  (`prop_life_lamp_gas_a` exists); wall lamps over pubs.
- **Wires**: telegraph poles along the railway and the main road only; from 1900, tram poles and
  span wires on tram streets.
- **Signs and furniture**: painted signs on gable walls, enamel advertising, pillar boxes,
  cast-iron signposts, a pump, a drinking fountain, a market cross.
- **Planting**: churchyard trees, a few street trees in the best streets, back-yard gardens,
  allotments at the edge.

### Road vehicles

Horses and people. Of every 100 road vehicles: 65 horse-drawn (carts, drays, carriers' wagons,
cabs, a horse bus), 20 handcarts and barrows, 10 bicycles (from the 1890s), 4 trams (horse until
about 1900, then electric open-top double-deck), 1 motor car (from 1900, rare and black).
Traction engines haul timber and threshing sets on the country roads.

### Railway

Steam on bullhead rail in chairs on timber sleepers, ballast of stone or ash; lower-quadrant
semaphores on timber posts (exist); telegraph poles along every line. Trains: express 4-4-0 with
tender (Kestrel, exists), 0-6-0 tank (Wren, exists), four-wheel and bogie coaches in company
livery (exist), four-wheel goods wagons and brake vans (exist). Big towns add an iron train shed,
a carriage shed and a busy goods yard with a crane and cattle pens.

### People

Dark clothes: black, brown, navy, grey, with white aprons, blouses and collars. Men in caps,
bowlers and toppers; women in long skirts and hats; children barefoot in the poor streets.
Carrying baskets, sacks, milk yokes, parcels; pushing handcarts; leading horses; sweeping steps;
gossiping at doors; queueing at the market. Many people, everywhere, at all times of day.

### Light at dusk

Gas: dim, warm, slightly green-yellow pools at long intervals, 1,800–2,200 K, most of the street
dark between them. (The game has no night; lamps are seen as fittings by day and lit only in the
winter dusk look and in films.)

### Sound

Iron tyres and hooves on setts, harness jingle, whips, church bells, a mill hooter at shift
change, street cries, dogs, chickens, the chuff and whistle of steam, wagons buffering up in the
yard, rooks.

## 3. Deco and Wire, 1918–1949

**Mood.** The town opens up. Main roads are tarred and lined with poles and wires; motor buses and
the first wave of dark cars push the horses to the side streets; white rendered cinemas, garages
and factories with horizontal bands and curved corners stand out among the old brick; new
suburbs of semi-detached houses with red tile roofs and long gardens curve along the arterial
roads; trains are streamlined and the suburban lines go electric. Optimistic, speedy, cleaner
than before, still smoky. The colours are cream, white, green, black, chrome, red brick and red
tile.

### Architecture

| Type | What | References and materials |
|---|---|---|
| Houses | **Semi-detached pairs** (the signature): hipped clay-tile roofs, two-storey bay windows, pebbledash or render over brick, mock-timber gables on some, front gardens with low walls and privet, long back gardens with sheds; also council cottages in **garden-suburb** layouts: crescents and greens, red brick, steep roofs | London's interwar suburbs, Welwyn Garden City, Dutch Amsterdam School housing (brick, rounded corners) |
| Flats | Deco blocks of four to six storeys: white render or brown brick, curved corner balconies, steel windows in horizontal bands, flat roofs | Isokon-style, Dutch Nieuwe Bouwen, Berlin's modernist estates |
| Shops and centre | **Shopping parades** of two or three storeys with flats over, a continuous canopy, chrome and green-and-cream fronts; a department store in pale faience tiles; a branch bank; chain stores replacing old shops | 1930s high streets; faience, Vitrolite, chrome, bronze |
| Civic | **The cinema** (the landmark: white render, stepped fin tower, canopy, neon outline that shows only at dusk); a lido; a telephone exchange; a town hall extension in brick with a slim tower | Odeon-style cinemas; Dudok's Hilversum town hall for brick civic buildings |
| Industry | Deco factories along the bypass: white rendered office front with a central tower and green-glazed windows, long sawtooth-roofed sheds behind; a brick power station with tall chimneys; petrol depots | The interwar factory fronts of west London; brick power stations |
| Stations | **Deco station**: a brick and concrete booking hall with a tall glazed drum or box, flat concrete roof slab, horizontal steel windows, a clock; flat cantilevered concrete platform canopies on single columns; concrete footbridges; electric substation | Charles Holden's suburban stations; 1930s Southern Railway stations |

### Streets

- **Surface**: dark tarmac on all main streets and new roads, with setts left in the tram strips
  and in old side streets; gravel only on back lanes and farm tracks.
- **Kerbs**: granite, then concrete in the suburbs. Grass verges with young trees in the suburbs.
- **Markings**: a few white lines: centre lines on main roads, stop lines at junctions, studded
  pedestrian crossings with striped posts and amber globes (from 1934).
- **Lights**: tungsten lanterns on slender cast-iron or early concrete columns, at closer spacing.
- **Wires**: everywhere: timber poles with crossarms and many wires along every street (power and
  telephone), tram span wires, trolleybus wires on main roads from the late 1930s.
- **Signs and furniture**: enamel road signs with symbols, telephone kiosks, bus stop flags,
  petrol pumps at the kerb, pillar boxes, hoardings with posters (legible invented names: `town-colour.md` section 6), shelters on the
  promenade.
- **Planting**: street trees in the suburbs, front gardens, recreation grounds, allotments.

### Road vehicles

Of every 100: 35 cars (dark: black, maroon, dark green, navy; upright then rounded, separate
wings, running boards), 15 vans and lorries (bonneted), 8 double-deck motor buses (municipal
colours: maroon and cream, green and cream), 5 trams (declining from 1935), 2 trolleybuses, 20
bicycles, 5 motorcycles (some with sidecars), 10 horse-drawn (milk, coal, rag-and-bone).

### Railway

Steam at its peak: **streamlined express engines** in smooth casings for the named expresses,
big mixed-traffic 4-6-0s, heavy freight 2-8-0s; long steel-panelled coaches; the first **diesel
railcars**; **electric suburban multiple units** under overhead wire on lattice or tubular masts
(the game uses overhead wire, never third rail). Upper-quadrant semaphores on steel posts; the
first colour-light signals at big junctions. Track still bullhead on timber, but longer rails and
better ballast.

### People

Men in trilbies or caps, long overcoats, suits; women in cloche hats then brimmed hats, calf-length
coats and dresses, more colour (green, burgundy, camel); children in school uniform; prams;
shopping bags; bicycles everywhere; queues at the cinema and the bus stop.

### Light at dusk

Tungsten: warm yellow-white, 2,700 K, brighter and closer than gas; neon outlines on the cinema;
lit shop windows; headlamps.

### Sound

Petrol engines at low revs, gear whine of buses, bulb and electric horns, tram bells and the
squeal of tram wheels on curves, bicycle bells, the wireless from an open window, a factory
hooter, steam still, the hum of the overhead wire, the electric train's motor whine.

## 4. Concrete and Sodium, 1950–1989

**Mood.** The cold-war modern town: replanned, rebuilt and scaled for the car. Old terraces are
cleared and replaced by tower blocks standing in lawns; a ring road on stilts cuts round the old
core; the market becomes a concrete shopping precinct; multi-storey car parks, roundabouts,
underpasses and flyovers; diesel and electric trains under catenary portals; cooling towers on
the skyline. Raw concrete, grey and buff panels, orange and brown fascias, sodium-orange light.
It must feel **cold and planned**, confident and slightly brutal, and still lived in: washing on
balconies, kids on the planters, rust and rain streaks, a broken lamp. Grey-feeling, never murky.

### Architecture

| Type | What | References and materials |
|---|---|---|
| Houses | Post-war **prefab bungalows** (1946–55, short-lived); **council estates** of two-storey terraces in rows and squares, shallow-pitched or flat roofs, buff and grey brick with concrete or timber panels, garage blocks, footpaths separate from roads (Radburn layout); private estates of 1970s semis and bungalows with picture windows and open-plan front lawns | Stevenage and Harlow new towns, Dutch post-war Wederopbouw estates |
| Flats and towers | **Point blocks** of 15–22 storeys (the signature): precast concrete panels, balconies in vertical stacks, lift and plant towers on the flat roof, standing in mown grass; **slab blocks** of 8–12 storeys with deck access; **brutalist** megastructures in board-marked concrete in the big cities; East-style panel blocks (Plattenbau) for the most uniform estates | Park Hill and Trellick Tower; the Barbican; Bijlmermeer; Plattenbau WBS 70 |
| Shops and centre | **Shopping precinct**: pedestrian, two-storey flat-roofed blocks with continuous concrete canopies, orange, brown and white fascias, raised walkways and ramps; a covered mall from the 1970s; a supermarket with a car park; **multi-storey car parks** with exposed ramps; office slabs of 10–15 storeys with ribbon windows | Coventry precinct, Cumbernauld, the Tricorn Centre, Croydon's office slabs |
| Civic | Brutalist civic centre, library and college in board-marked concrete with deep window reveals; a swimming pool with a folded roof; a modern church with a concrete bell tower; a comprehensive school in prefab panels (CLASP) | Boston City Hall, Preston bus station, the National Theatre |
| Industry | Industrial estates of steel sheds with sawtooth or shallow roofs and big yards; a power station with **cooling towers** by the river (the landmark on every skyline); oil depots; a container depot by the railway; a motorway service area | Ratcliffe-on-Soar and Didcot cooling towers; 1960s trading estates |
| Stations | **Concrete station**: a long low flat-roofed concourse with a deep concrete fascia and glazing; platform canopies on V-shaped (butterfly) concrete columns; concrete footbridge with glazed sides; a power signal box with a long window strip; a station car park | Euston (1968), Birmingham New Street (1967), Coventry station (1962) |

### Streets

- **Surface**: grey asphalt everywhere, patched; the tram rails are torn up or tarmacked over and
  show as a **scar** of different tarmac down the old tram streets (a lovely renewal detail);
  pavements of concrete slabs; precincts of grey concrete paving.
- **Kerbs**: concrete. Steel **guard railings** at junctions and outside schools.
- **Markings**: the full set: white centre and lane lines, zebra crossings (later pelican
  crossings with signals), yellow lines along the kerbs, box junctions, arrows, roundabout
  markings.
- **Lights**: tall slim concrete or steel columns with curved heads holding **low-pressure sodium**
  lanterns (monochrome deep orange) on main roads, high-pressure sodium (golden pink) from the
  1970s; floodlit roundabouts.
- **Wires**: fewer on the street: cables buried in the new areas; old poles linger in old streets;
  **pylons** carry power lines across the country; catenary over the railway.
- **Signs and furniture**: big rectangular blue and green direction signs on grey posts, traffic
  signals, concrete planters, concrete bus shelters, phone boxes, litter bins, subway entrances
  with tiled walls, parking meters.
- **Planting**: mown lawns round towers, shrub beds in planters, a few London planes along the
  ring road, cherry trees in the estates.

### Road vehicles

Of every 100: 70 cars (boxy saloons, hatchbacks and estates in white, beige, mustard, orange,
brown, light blue, red; rounded in the 1950s, boxy by 1970, wedge-shaped by the 1980s), 10 vans,
8 lorries (cab-over rigid lorries and **articulated lorries** with box trailers), 5 buses
(rear-engine double-deck and single-deck in municipal liveries), 3 mopeds and motorcycles, 4
bicycles. No trams in most towns. Traffic jams at the roundabouts.

### Railway

Steam ends in the 1960s. **Diesel locomotives** with box bodies and flat cabs, two-tone green then
corporate blue with **yellow warning ends**; **electric locomotives** and multiple units under
**catenary on steel portal masts** (headspans over station throats); a **diesel high-speed train**
with a wedge nose and power cars at both ends from the mid 1970s. Track: flat-bottom continuous
welded rail on **concrete sleepers** and clean grey stone ballast. Signals: red, yellow and green
colour lights on posts and gantries; the semaphores and the old signal boxes go. Freight: container
trains, block trains of oil tanks and coal hoppers. Branch lines with poor service close: their
track is lifted and the formation becomes a footpath (another renewal detail you can watch).

### People

1950s: grey and brown coats, hats disappearing, headscarves; 1960s: slim suits, miniskirts,
parkas; 1970s: flares, wide collars, mustard, orange and brown, long hair; 1980s: shell suits,
denim, shoulder pads. Prams, shopping trolleys on wheels, string bags, transistor radios,
teenagers on the precinct planters, people at bus shelters, kids on bikes in the estates.

### Light at dusk

**Sodium**: low-pressure monochrome orange (about 1,800 K, colours vanish under it) on roads and
car parks, high-pressure golden pink later; cool fluorescent tubes in shop windows, offices and
station canopies; flickering tower block stairwells. This contrast (cold blue-grey daylight,
orange lamps, green-white fluorescents) is the era's colour at dusk.

### Sound

Diesel engines (clattering idles, the drone of a diesel locomotive), traffic roar on the ring
road, the whine of a rear-engine bus, two-tone horns of the trains, two-tone sirens, the hum and
hiss of catenary, a jet overhead, construction and pile drivers, a transistor radio, an ice-cream
van's chimes.

## 5. Glass and Current, 1990 on; The Quiet from 2030

### 5.1 Contemporary, 1990–2029

**Mood.** Regeneration. The town repairs the 1960s: the worst towers come down, the rest are
overclad in coloured panels; old mills become flats with new balconies; blue and green glass
offices rise near the station; retail parks and big-box sheds line the ring road; brick
cul-de-sac estates fill the edges; trams come back on new low-floor lines; high-speed trains run
on new concrete viaducts with noise walls. Busy, commercial, mixed, a bit shiny, a lot of red
brick paving and street furniture. Wind turbines on the hills.

| Type | What | References and materials |
|---|---|---|
| Houses | Brick estate houses in cul-de-sacs: red or buff brick, concrete tile roofs, small porches, garages, open front lawns, then townhouses of three storeys | 1990s British volume housebuilding, Dutch Vinex districts (Ypenburg) |
| Flats | Postmodern blocks of four to seven storeys in brick and render with curved metal roofs and coloured panels; **loft conversions** of old mills (the same mill with new windows and balconies); 2000s glass-balcony towers of 20–30 storeys | Manchester's Castlefield, Rotterdam's Kop van Zuid |
| Offices and centre | Glass offices of 8–15 storeys near the station (blue or green glass, granite base); a covered shopping mall replacing part of the precinct; pedestrianised streets with red brick paving; a multiplex cinema | Broadgate, Canary Wharf's first phase (for the type), Dutch station districts |
| Civic | A glass atrium library, a leisure centre, an arena by the ring road | |
| Industry | Distribution sheds by the motorway, business parks, a recycling centre; old works become brownfield, then flats; wind turbines | |
| Stations | The old station refurbished under a **new glazed roof** on white steel arches; a new high-speed station of glass and steel; tram stops with canopies | Lille Europe, Liège-Guillemins (for the high end) |

**Streets.** Asphalt with red brick paving for pedestrian zones, speed humps, roundabouts with
planting, **cycle lanes** painted green or red, bus lanes, tactile paving, bollards; lamps:
high-pressure sodium on roads, then **white metal halide** and from 2010 **LED** (cool white);
CCTV poles, bus shelters of glass, satellite dishes on the flats. Traffic of every 100: 65 cars
(rounded 1990s hatchbacks, then SUVs, then the first electric cars), 10 vans, 8 lorries, 4 buses
(low-floor), 2 trams, 10 bicycles, 1 motorcycle.

**Railway.** **High-speed electric trains** (long tapered noses, white with a coloured band) on
new lines: slab track or deep ballast, **tubular cantilever catenary masts**, concrete viaducts
with oval piers, **noise walls**, signalling in the cab (marker boards instead of signals);
regional electric multiple units; electric freight locomotives with container trains; light rail
returns in the streets.

**People.** Denim, anoraks, sportswear in bright primary colours, baseball caps, then grey and
black puffer jackets, phones, earbuds, wheeled suitcases, prams, dog walkers, joggers.

**Light at dusk.** Golden-pink high-pressure sodium on the roads, white metal halide at stations
and car parks, LED from 2010 cool and bright, blue-white screens in windows.

**Sound.** Tyre roar on dual carriageways, car stereos, reversing beepers, a tram bell, the swish
and rising whine of a high-speed train, announcements, wind turbines' whoosh, a helicopter.

### 5.2 The Quiet, 2030 on

**Mood.** Sleek, futuristic, believable: the cleanest air and the calmest streets the town has had
since the horses. White concrete, glass and pale timber; towers with planted terraces round the
maglev station; courtyard blocks with green roofs and solar glass; wide boulevards with trees where
the ring road was; parks where the car parks were; driverless pods, bicycles, a light railway on
slender white pylons; the river given back to reeds and willows. It is **clean-lined, never
CG-clean**: rain streaks on the white concrete, grey timber, worn grass where people sit, leaves in
corners, bikes everywhere.

| Type | What | References and materials |
|---|---|---|
| Houses | Townhouses of three storeys in rows: timber and brick, solar roofs, roof terraces, front gardens with bikes; the old terraces kept and refurbished | Freiburg Vauban, Copenhagen Nordhavn |
| Flats | **Courtyard blocks** of six to eight storeys: white concrete frames, timber cladding, deep balconies, green roofs, solar glass; refurbished 1960s towers wrapped in new timber balconies | Nordhavn, Lacaton & Vassal's tower refurbishments |
| Towers | **Timber-hybrid towers** of 20–30 storeys with planted terraces (the signature), and two or three landmark towers of 35–45 storeys in white concrete and glass at the station | Bosco Verticale (for planting), Mjøstårnet (timber), Sara Kulturhus |
| Centre | Pedestrian streets of pale stone with trees and water channels; a timber market hall; ground floors of cafes and workshops behind big glazing; a mobility hub where pods wait | |
| Civic | Schools and libraries in timber and glass with green roofs; parks over former car parks | |
| Industry | Clean, compact and out of town: automated warehouses, a recycling works, solar fields, wind on the ridge; old industrial land is parks and housing | |
| Stations | **The maglev station**: one long sweeping timber-ribbed roof over glass, elevated platforms with glass edge doors, white concrete piers, a planted plaza below, the old station building kept as its entrance; light-rail stops with slim glass canopies | Concept image `rail_2050`; Zaha Hadid's Nordpark stations, Calatrava's Liège for the lightness |

**Streets.** Pale stone and concrete paving, narrow lanes for slow driverless traffic, wide cycle
tracks, two rows of trees and beds of grasses, rain gardens, benches, water; **LED** lamps of warm
white (3,000 K), slender, low, dimmed and dark-sky friendly; no poles or wires; signs few and
small. Of every 100 road movements: 35 driverless pods, 10 delivery vans and robots, 5 lorries
(driverless, in platoons on the trunk roads), 5 buses (driverless), 10 private cars, 35 bicycles,
scooters and cargo bikes.

**Railway.** **The maglev**: a next-generation bullet (section 7.6), on slender white guideways;
regional electric trains; **driverless freight** (an electric locomotive with a sensor nose and no
cab windows, or self-propelled container wagons); light rail on slender white pylons over the
boulevards. The old main line keeps working beside the guideway; the first line can run steam as
a heritage railway.

**People.** Light, simple, practical clothes in white, sand, sage, grey, navy; cyclists, families,
people sitting outside; nobody in a hurry.

**Light at dusk.** Warm-white LED, low and dimmed; glowing timber interiors through glass; the fine
light strip along the maglev (an accent, never a glow); dark sky between.

**Sound.** Near silence: tyre whisper of pods and their soft warning hum, bicycle bells, voices and
footsteps, birdsong (louder than in 1905), fountains, the light rail's chime, the maglev arriving
as a rising rush of air with no wheel noise.

## 6. How a town changes

### 6.1 The rules

1. **Time brings each era's style everywhere; service decides how big and how modern.** A
   building is replaced by the current era's type when it is old and its place is busy. A town
   with good service renews fast and grows tall; a neglected place keeps its old buildings and
   its old roads.
2. **Renewal is something you watch.** Every replacement goes through visible stages over weeks
   of game time: scaffolding on the old building or a fence round it; demolition (a machine, a
   dust plume, a heap of rubble); a cleared site with puddles; foundations; a crane and a rising
   frame; the new building in scaffolding; done. Big projects (a tower, the ring road, the
   precinct) take a season and are the most visible thing on the map while they last.
3. **What survives**: the church and churchyard, the market hall, the town hall, the old bridge,
   the viaduct, the first station building (listed: every later station keeps it as an entrance
   or a wing), pubs (they survive longest), and a **conservation core** of the oldest buildings
   round the church (about three tiles out) that is only ever refurbished. Survivors age: cleaned
   in the 1990s, sooty before.
4. **What goes first**: the cheapest and most crowded: back-to-back terraces near the station and
   the works, then old cottages in the way of a new road; the 1950s prefabs; in the 1990s the
   worst 1960s towers and the precinct.
5. **Roads renew before buildings.** Lanes in town are setted by 1880; main roads are tarred
   from 1920 and every town road by 1950; markings, kerbs and lamps change with the era within a
   few years of its start, street by street from the centre out. A road the town has outgrown
   becomes a wider one.

### 6.2 Density climbs with service

Height classes and the eras that build them:

| Class | Storeys | Typical | Eras |
|---|---|---|---|
| H1 | 1–2 | cottage, bungalow, prefab | all |
| H2 | 2–3 | terrace, semi, townhouse | all |
| H3 | 3–5 | shops with flats, town blocks, deco flats | all |
| H4 | 6–12 | slab blocks, offices, courtyard blocks | from 1930 (to 6), from 1950 (to 12) |
| H5 | 13–25 | point blocks, glass offices, timber towers | from 1955 |
| H6 | 26–45 | high-rise towers | from 1995 |

**Where the towers go: round the station, by service.** The tallest class a tile may build is set
by its town's size and by how close it is to a well-served station. Starting values for the core
(tune by eye):

| Within | of a station whose service is | allows up to |
|---|---|---|
| 6 tiles (48 m) | good (rating above 60 % and 4 or more trains an hour) | H6 (in towns above 50,000), else H5 |
| 12 tiles | good | H5 |
| 25 tiles | any regular service | H4 |
| anywhere in a town above 10,000 | | H3 |
| elsewhere | | H2 |

The result is the skyline as a picture of the railway: a cluster of towers at the best station,
falling away to blocks, then terraces, then houses with gardens; a second cluster where a second
good station grows. A town without a station stays low.

### 6.3 A town's life, era by era

What a well-served market town of 1,200 in 1905 (Madderbridge) becomes. The concept series in
section 8 shows exactly this, from the game camera.

- **1905 → 1917**: terraces fill the streets by the station; a mill or maltings by the line; the
  square setted; gas lamps; trams if it passes 10,000.
- **1918 → 1949** (image `town_1935`): main roads tarred, poles and wires; a deco cinema and a
  shopping parade on the square; a garage with pumps; a school; **semi-detached suburbs** ribbon
  out along the main roads with long gardens; a council estate in a crescent; a deco factory by
  the line; the railway doubled and the suburban line electrified. About 6,000 to 15,000 people.
- **1950 → 1989** (image `town_1965`): slum clearance round the station and the square; **point
  blocks and a slab block** in lawns; the square becomes a **precinct** with a multi-storey car
  park; a **ring road** with a roundabout and a flyover cuts between the old core and the
  station; council estates on the old fields; the station rebuilt in concrete under catenary;
  trams gone; an industrial estate and, by the river, a power station with cooling towers. 30,000
  to 80,000.
- **1990 → 2029** (image `town_1995`): one tower demolished and its site made a park, the others
  overclad; glass offices by the station; the precinct roofed or rebuilt as streets; mills to
  lofts; retail parks on the ring road; cul-de-sac estates; trams return; a high-speed line on a
  viaduct with a new station roof. 60,000 to 120,000.
- **2030 →** (image `town_2050`): **timber and glass towers round the maglev station**, courtyard
  blocks with green roofs, the ring road narrowed to a tree-lined boulevard with light rail, car
  parks turned into parks, solar on every roof, the river rewilded, pods instead of cars. The
  church, the square and a few streets of 1905 cottages still in the middle of it all. 100,000 to
  200,000.

### 6.4 For the engineers

- **Map size.** 200,000 people need room. At realistic densities (about 50 people per hectare
  across a whole city, 300 in a tower district) a city of 150,000 covers about 30 km², far more
  than Marlvale's 2 km square. A county of 256 tiles holds a town of up to about 30,000 at full
  density. The decades build therefore needs **maps of 1,024 tiles (8 km)** for real cities, or
  the core caps a town's population by the land it has. This is the first decision for the
  core.
- **State per building**: type, build year, condition, and a renewal stage (scaffold, demolish,
  cleared, frame, finished) with a timer, so the renderer can draw the stage.
- **State per road tile**: surface era (gravel, setts, tarmac, marked asphalt, pale paving),
  furniture era (lamps, kerbs, signs), a tram rail flag and a tram scar flag.
- **Ambient traffic** is presentation only, as all ambient life: the mix per era is in sections
  2 to 5; the density follows the town's population and the road's class.
- **A start year from 1850 to 2050** generates the county in that era's state: run the town and
  road rules forward from 1850 with a typical service level instead of hand-building each era.

## 7. What to build: buildings, roads, vehicles, trains

Ids follow `asset-contract.md`: `<kind>_<design year>_<variant>`, except roads and street furniture, which use the contract's "Roads" ids (`road_<surface>_<kind>`, `prop_road_*`). One tile is 8 m. Footprints are
tiles (x by y), sizes are metres (width x depth x height to the top). Kinds new to the contract:
`flats_`, `tower_`, `shop_`, `office_`, `civic_`, `cinema_`, `carpark_`, `factory_`, `retail_`
(buildings); `road_` (surfaces); `car_`, `van_`, `lorry_`, `bus_`, `tram_`, `pod_` (road
vehicles, category `rolling`); `emu_`, `dmu_`, `hst_`, `maglev_` (trains). Named classes follow the
company's bird tradition (Kestrel, Wren already exist). Road vehicles are generic types of their
era: **never copy a real model's face or a real make**.

**P1** is the minimum set that makes each era read in the first "decades" build; **P2** follows;
**P3** is later. Existing assets are marked *(exists)*.

P1 is about 84 models plus four outfits of people per era: some 21 each for four artists. If that
is too much for the first build, start with the **signatures**, the models that carry the
two-second read on their own, and fill in P1 behind them:

| Era | Signatures (build these first) |
|---|---|
| Brick and Steam | `house_1890_terrace_a`, `shop_1890_a`, `industry_mill_1880_a`, `road_cobble_*` (straight, curve, t, x, end) |
| Deco and Wire | `house_1930_semi_a`, `cinema_1935_a`, `road_tarred_*` with `prop_road_pole_power` and `prop_road_lamp_1930`, `bus_1932_dd_a`, `car_1936_a`, `loco_stream_1937_a` |
| Concrete and Sodium | `tower_1965_point_a`, `flats_1960_slab_a`, `shop_1965_precinct_a`, `road_dual_straight` and `road_roundabout` with `prop_road_lamp_1960`, `car_1972_a`, `loco_diesel_1960_a`, `track_catenary_portal_1965_a` |
| Contemporary | `office_1995_a`, `tower_1965_point_a_clad`, `car_1995_a`, `hst_1995_a` with `bridge_1995_viaduct_*` and `prop_rail_noisewall_8m` |
| The Quiet | `tower_2045_timber_a`, `block_2040_court_a`, `road_boulevard_straight`, `pod_2045_a`, `maglev_2045_*`, `guideway_2045_*`, `station_2045_maglev_a` |

The infill and row flats of each era (`flats_1960_walkup_a`, `block_1965_maison_a`,
`flats_2000_*`, `flats_2035_*`) are how the core makes a town denser one old plot at a time:
they are the buildings a player sees going up most often, so they are P1 and must be as good as
the towers.

A split that keeps each artist on one kind of thing across all eras, so each era's set comes out
consistent: **houses and flats** (terraces, semis, estates, slabs, towers, courtyard blocks);
**centre, civic, industry and stations** (shops, precinct, cinema, offices, mill, factories,
station buildings and canopies); **road vehicles and street furniture** (cars, buses, lorries,
trams, pods, lamps, poles, signs, road surfaces with the engine team); **railway** (trains,
track, catenary, signals, viaducts, the guideway).

### 7.1 Brick and Steam (1850–1917)

| Id | What | Tiles | Metres | People | P |
|---|---|---|---|---|---|
| `house_cottage_a/b/c`, `house_terrace_a/b`, `house_villa_a`, `shop_a/b`, `inn_a`, `school_a`, `church_a` | the village set | 1x1–2x2 | | | *(exists)* |
| `house_1890_terrace_a` | long-row town terrace, two houses per tile, bay fronts, yards behind | 1x2 | 8 x 16 x 9 | 10 | P1 |
| `house_1890_terrace_b` | plain two-up two-down for the works streets | 1x2 | 8 x 14 x 8 | 10 | P1 |
| `shop_1890_a` | three-storey shop with flats over, awning | 1x2 | 8 x 14 x 12 | 6 | P1 |
| `shop_1890_corner_a` | corner shop or pub, four storeys | 2x2 | 16 x 16 x 14 | 16 | P2 |
| `industry_mill_1880_a` | five-storey brick mill with square chimney (becomes lofts in 1995) | 6x3 | 48 x 24 x 20, chimney 40 | | P1 |
| `industry_gasworks_1880_a` | gasholder in a lattice frame, retort house | 5x5 | 40 x 40 x 25 | | P2 |
| `civic_1880_townhall_a` | town hall with clock tower | 4x3 | 32 x 24 x 30 | | P2 |
| `civic_1885_chapel_a` | nonconformist chapel, stone front | 2x3 | 14 x 22 x 13 | | P2 |
| `market_1880_hall_a` | covered market hall, iron and glass | 4x3 | 32 x 24 x 12 | | P3 |
| `station_1890_shed_a` | iron-and-glass train shed over two to four tracks | 8x4 (modular, 8 m bays) | 64 x 32 x 14 | | P2 |
| `road_cobble_*` | setted street, granite kerbs, sett gutters, flagstone footways (built 2026-11-14) | per tile | | | P1 |
| `tram_1905_a` | open-top double-deck electric tram, trolley pole | | 9 x 2.1 x 4.8 | | P2 |
| `prop_tram_pole_a`, `prop_tram_wire_span` | tram poles and span wire | | pole 9 m | | P2 |

### 7.2 Deco and Wire (1918–1949)

| Id | What | Tiles | Metres | People | P |
|---|---|---|---|---|---|
| `house_1930_semi_a` | pair of semis: hipped tile roof, two-storey bays, pebbledash, gardens | 2x2 | 15 x 9 x 9 (lot 16 x 16) | 8 | P1 |
| `house_1930_semi_b` | the same with mock-timber gables, brick | 2x2 | as above | 8 | P1 |
| `house_1925_council_a` | garden-suburb cottage pair, brick, steep roof | 2x2 | 14 x 8 x 9 | 8 | P2 |
| `flats_1935_deco_a` | four-storey deco block, white render, curved corner balconies | 4x2 | 32 x 12 x 14 | 32 | P1 |
| `shop_1930_parade_a` | two-storey shopping parade with flats over, continuous canopy | 4x1 | 32 x 10 x 9 | 8 | P1 |
| `cinema_1935_a` | the landmark: white render, fin tower, canopy | 3x4 | 24 x 32 x 15, tower 22 | | P1 |
| `garage_1930_a` | rendered garage, forecourt, two pumps | 2x2 | 16 x 14 x 7 | | P1 |
| `factory_1935_a` | deco works: rendered office front with tower, sawtooth sheds behind, chimney | 6x4 | 48 x 32 x 12, chimney 30 | | P1 |
| `civic_1935_exchange_a` | brick telephone exchange or school | 3x2 | 24 x 14 x 12 | | P3 |
| `station_1935_deco_a` | deco booking hall: glazed drum, flat slab roof | 3x2 | 24 x 16 x 14 | | P1 |
| `platform_canopy_1935_8m` | flat cantilevered concrete canopy on one central column | 1 | 8 x 6 x 4 | | P1 |
| `road_tarred_*` | dark tarmac, granite kerbs, flagstone footway, a stop line at junctions (built 2026-11-14; the setted tram strip variant is not built) | per tile | | | P1 |
| `prop_road_lamp_1930` | tungsten lamp in an open bowl on a steel post with a swan neck (built) | | 6 m | | P1 |
| `prop_road_pole_power` | timber pole with a cross arm and four insulators, anchors `wire_0..3` for the wires to the next (built) | | 9 m | | P1 |
| `prop_road_beacon` (built), `prop_phonebox_1935_a`, `prop_road_bus_stop_1930` (built), `prop_petrol_pump_1930_a` | street furniture | | | | P2 |
| `car_1928_a` | upright tourer, black, separate wings | | 3.8 x 1.6 x 1.8 | | P2 |
| `car_1936_a` | rounded saloon, running boards, dark colours | | 4.1 x 1.6 x 1.6 | | P1 |
| `van_1935_a` | small delivery van | | 4.3 x 1.7 x 2.1 | | P2 |
| `lorry_1932_a` | bonneted flatbed lorry | | 6.5 x 2.2 x 2.6 | | P1 |
| `bus_1932_dd_a` | double-deck motor bus, maroon and cream | | 8.0 x 2.4 x 4.4 | | P1 |
| `tram_1930_a` | single-deck bogie tram | | 13 x 2.2 x 3.3 | | P3 |
| `loco_stream_1937_a` | **Hobby class** 4-6-2, streamlined casing, low rounded nose, valances, with tender (our own design; not the A4) | | 22 + 10 tender, 4.0 high | | P1 |
| `coach_1935_a` | steel-panelled bogie coach, rounded roof | | 20 x 2.9 x 3.9 | | P1 |
| `emu_1932_a` | **Starling** electric suburban unit, three cars, pantograph | | 3 x 19 | | P2 |
| `dmu_1936_a` | **Dipper** streamlined diesel railcar | | 20 | | P3 |
| `track_catenary_mast_1932_a` | lattice steel mast with registration arm, 60 m spacing | | 9 m | | P2 |
| `prop_rail_signal_semaphore_b` | upper-quadrant semaphore on a steel post | | 8 m | | P2 |

### 7.3 Concrete and Sodium (1950–1989)

| Id | What | Tiles | Metres | People | P |
|---|---|---|---|---|---|
| `house_1948_prefab_a` | prefab bungalow, aluminium panels | 1x2 | 7 x 10 x 4 | 3 | P3 |
| `house_1960_estate_a` | two-storey council terrace of four, shallow roof, buff brick and panels | 3x2 | 24 x 9 x 7 | 14 | P1 |
| `house_1975_semi_a` | 1970s private semi with picture window and open lawn | 2x2 | 13 x 8 x 7 | 7 | P2 |
| `flats_1960_slab_a` | eight- to ten-storey deck-access slab, precast panels | 8x2 | 64 x 14 x 30 | 200 | P1 |
| `tower_1965_point_a` | **the signature**: 20-storey point block, balcony stacks, roof plant, in lawns (built until 1985) | 3x3 | 24 x 24 x 60 | 160 | P1 |
| `flats_1960_walkup_a` | four-storey walk-up flats on an old plot: buff brick and concrete bands, flat roof, open stair, balconies; the everyday cold-war renewal of a terrace plot | 3x2 | 24 x 14 x 13 | 36 | P1 |
| `block_1965_maison_a` | six-storey maisonette block: precast panels, two-storey flats reached from access decks on every second floor, a lift tower | 4x2 | 32 x 14 x 20 | 60 | P1 |
| `tower_1972_brutal_a` | brutalist tower in board-marked concrete, 25 storeys | 3x3 | 22 x 22 x 75 | 180 | P3 |
| `shop_1965_precinct_a` | two-storey precinct block, continuous concrete canopy, coloured fascias | 4x2 | 32 x 16 x 8 | | P1 |
| `road_precinct` | precinct paving with a concrete planter and a bench, one tile (built) | per tile | | | P1 |
| `carpark_1968_a` | multi-storey car park, open decks, ramps | 6x4 | 48 x 32 x 15 | | P1 |
| `office_1970_a` | 12-storey office slab, ribbon windows | 5x2 | 40 x 15 x 42 | 100 | P2 |
| `civic_1970_a` | brutalist civic centre or library, board-marked concrete | 6x5 | 48 x 40 x 18 | | P2 |
| `factory_1965_a` | steel shed with sawtooth roof, concrete office | 8x6 | 64 x 48 x 10 | | P2 |
| `industry_power_1965_tower_a` | cooling tower (place three to six) | 12x12 | base 90, 110 high | | P2 |
| `garage_1965_a` | petrol station with flat canopy | 4x3 | 32 x 24 x 6 | | P2 |
| `station_1965_a` | long flat-roofed concrete and glass concourse | 8x2 | 64 x 16 x 8 | | P1 |
| `platform_canopy_1965_8m` | butterfly canopy on V-shaped concrete columns | 1 | 8 x 7 x 5 | | P1 |
| `road_tarmac_*`, `road_main_*`, `road_tarmac_straight_zebra` | grey asphalt with concrete kerbs and gullies, centre lines, double yellow lines, give-way lines; `main` 7.3 m with edge lines and no footway (built; the tram scar variant is not built) | per tile | | | P1 |
| `road_dual_straight`, `road_roundabout` (built), `road_1965_flyover`, `road_1965_underpass` | ring road pieces | per tile | flyover deck 7 m up | | P1 (dual, roundabout), P2 |
| `prop_road_lamp_1960` | precast concrete column, curved bracket, long sodium lantern (built) | | 8 m | | P1 |
| `prop_guardrail_1965_8m`, `prop_sign_1965_a`, `prop_road_bus_stop_1960` (built), `prop_planter_1965_a`, `prop_road_traffic_light` (built) | furniture | | | | P2 |
| `prop_pylon_1960_a` | power pylon and lines across the country | | 50 m | | P3 |
| `car_1955_a` | rounded post-war saloon | | 4.2 x 1.6 x 1.5 | | P3 |
| `car_1965_a` | small two-box car | | 3.5 x 1.5 x 1.4 | | P1 |
| `car_1972_a` | boxy saloon, chrome bumpers | | 4.3 x 1.7 x 1.4 | | P1 |
| `car_1984_a` | wedge hatchback | | 4.0 x 1.7 x 1.4 | | P2 |
| `van_1968_a` | panel van | | 4.6 x 1.9 x 2.1 | | P1 |
| `lorry_1972_artic_a` | cab-over tractor with box trailer | | 15.5 x 2.5 x 3.9 | | P1 |
| `bus_1970_dd_a` | rear-engine double-deck, municipal livery | | 9.5 x 2.5 x 4.4 | | P1 |
| `loco_diesel_1960_a` | **Raven class** Co-Co diesel, box body, flat cabs, green then blue with yellow ends | | 20 x 2.8 x 3.9 | | P1 |
| `loco_electric_1966_a` | **Heron class** Bo-Bo electric, flat ends, pantograph | | 17 x 2.8 x 4.0 | | P1 |
| `coach_1970_a` | blue-and-grey steel coach, corrugated sides | | 23 x 2.8 x 3.9 | | P1 |
| `emu_1970_a` | four-car electric multiple unit in blue | | 4 x 20 | | P2 |
| `hst_1976_a` | **Harrier** diesel high-speed set: wedge-nosed power cars at both ends, eight coaches | | 2 x 18 + 8 x 23 | | P2 |
| `wagon_container_1970_a` | flat wagon with two containers | | 20 | | P1 |
| `wagon_hopper_1970_a` | coal hopper (the core's coal wagon from 1975) | | 15 | | P1 |
| `wagon_grain_1970_a` | covered grain hopper (the core's grain wagon from 1975) | | 15 | | P1 |
| `wagon_tank_1965_a` | oil tanks | | 15 | | P2 |
| `track_panel_1965_concrete` | flat-bottom welded rail on concrete sleepers, clean ballast | 1 | | | P1 |
| `track_catenary_portal_1965_a` | steel portal spanning two to four tracks | | 9 m | | P1 |
| `prop_rail_signal_colour_1965_a` | colour-light signal on a post; gantry variant | | 5 m | | P1 |
| `signal_box_1965_a` | power signal box, concrete, long window strip | 4x2 | 32 x 12 x 9 | | P3 |

### 7.4 Contemporary (1990–2029)

| Id | What | Tiles | Metres | People | P |
|---|---|---|---|---|---|
| `house_1995_a` | brick detached house, concrete tile roof, garage | 2x2 | 10 x 9 x 8 | 4 | P1 |
| `house_2005_town_a` | three-storey townhouse row of three | 3x2 | 18 x 10 x 11 | 10 | P2 |
| `flats_1995_a` | postmodern block of five storeys, brick and render, curved metal roof | 4x2 | 32 x 14 x 18 | 40 | P1 |
| `flats_2000_infill_a` | five-storey infill flats on a single old plot between older buildings: brick with a rendered top floor set back, glass balconies, a shop on the ground floor | 2x2 | 16 x 14 x 16 | 20 | P1 |
| `flats_2000_row_a` | four-storey flats on a terrace plot: brick and coloured render panels, a shallow curved metal roof, balconies to the street | 3x2 | 24 x 14 x 15 | 30 | P1 |
| `industry_mill_1880_a_loft` | the 1880 mill as lofts: new windows, balconies, roof terrace | 6x3 | as the mill | 60 | P2 |
| `tower_1965_point_a_clad` | the point block overclad in coloured panels | 3x3 | as the tower | 160 | P1 |
| `office_1995_a` | glass office of ten storeys, granite base | 4x3 | 32 x 24 x 38 | | P1 |
| `tower_1995_glass_a` | 18-storey glass tower in the station quarter: blue-green glass curtain wall in horizontal bands, a two-storey stone base with shops and an entrance canopy, offices low and flats above with recessed balconies, a plant crown on the flat roof; streaked glass, a window-cleaning cradle | 3x3 | 24 x 24 x 62 | 170 | P1 |
| `tower_2005_a` | 28-storey glass-balcony residential tower: **the tallest of 1995–2029**, so the skyline shows service in that era | 3x3 | 24 x 24 x 90 | 220 | P1 |
| `retail_1995_shed_a` | big-box retail shed with car park | 10x8 | 80 x 64 x 10 | | P2 |
| `station_1995_roof_a` | white steel arched glazed roof over an older station (modular, 8 m bays) | 8xN | 64 wide, 18 high | | P1 |
| `road_1995_paved` | red brick paving for pedestrian streets, bollards | per tile | | | P2 |
| `road_cycle_*` | asphalt with red cycle lanes behind a white line (built; bus lanes, speed humps and tactile paving are not) | per tile | | | P1 |
| `prop_road_lamp_led` | slim galvanised column, flat LED head (built) | | 8 m | | P1 |
| `prop_road_bus_stop_2000`, `prop_road_bollard` (built), `prop_cctv_a`, `prop_dish_a` | furniture | | | | P2 |
| `car_1995_a` | rounded hatchback | | 4.0 x 1.7 x 1.45 | | P1 |
| `car_2012_a` | compact SUV | | 4.5 x 1.8 x 1.65 | | P1 |
| `car_2025_a` | electric saloon, smooth | | 4.7 x 1.85 x 1.45 | | P2 |
| `van_2000_a` | high-roof panel van | | 5.9 x 2.0 x 2.5 | | P1 |
| `lorry_2000_artic_a` | modern tractor and curtain-side trailer | | 16.5 x 2.55 x 4.0 | | P1 |
| `bus_2000_a` | low-floor single-deck bus | | 12 x 2.55 x 3.0 | | P1 |
| `tram_2000_a` | **Sparrow** low-floor articulated tram | | 30 x 2.65 x 3.4 | | P2 |
| `hst_1995_a` | **Peregrine** high-speed electric: power cars with long tapered noses, ten trailers, white with a coloured band (our own design: not TGV, ICE or Eurostar) | | 2 x 22 + 10 x 18.7 | | P1 |
| `emu_2005_a` | **Linnet** regional electric unit, four cars (`emu_2005_a_cab`, `_mid` x 2, `_cab_rear`) | | 4 x 24 | | P1 |
| `loco_electric_2000_a` | **Shrike** electric locomotive, freight and passenger, raked cab ends | | 19 x 3 x 4.2 | | P1 |
| `loco_diesel_2005_a` | **Curlew** modern diesel locomotive, raked cab ends, for the lines without wires | | 21 x 2.8 x 3.9 | | P1 |
| `track_panel_1995_slab` | high-speed slab track (no ballast) | 1 | | | P1 |
| `track_catenary_mast_1995_a` | tubular cantilever mast, 60 m spacing | | 8 m | | P1 |
| `bridge_1995_viaduct_span_16m`, `..._pier` | concrete viaduct with oval piers | | | | P1 |
| `prop_rail_noisewall_8m` | noise wall, grey and glazed panels | | 3 m | | P1 |

### 7.5 The Quiet (2030 on)

| Id | What | Tiles | Metres | People | P |
|---|---|---|---|---|---|
| `house_2040_row_a` | three-storey townhouse row of three: timber, brick, solar roof, roof terrace | 3x2 | 18 x 10 x 11 | 10 | P1 |
| `flats_2035_infill_a` | five-storey timber infill flats on a single old plot: a white concrete ground floor, timber above, deep planted balconies, a green roof with solar glass | 2x2 | 16 x 14 x 18 | 24 | P1 |
| `flats_2035_row_a` | five-storey timber flats on a terrace plot: the same language as the infill, a roof terrace, bikes at the door | 3x2 | 24 x 14 x 17 | 36 | P1 |
| `block_2040_court_a` | **courtyard block**, seven storeys, white concrete frame, timber, green roof, solar glass | 6x6 | 48 x 48 x 24 | 300 | P1 |
| `tower_2035_mid_a` | 16-storey timber mid-rise in the station quarter: white concrete core and ground floor, pale timber facade with deep planted balconies that step back near the top, a green roof with solar glass; greyed timber, rain marks on the concrete | 3x3 | 24 x 24 x 58 | 180 | P1 |
| `tower_2045_timber_a` | **the signature**: timber-hybrid tower, 28 storeys, planted terraces | 3x3 | 24 x 24 x 90 | 250 | P1 |
| `tower_2045_white_a` | landmark tower by the station, 42 storeys, white concrete and glass, sky gardens | 4x4 | 32 x 32 x 150 | 400 | P1 |
| `tower_1965_point_a_timber` | the 1965 point block wrapped in new timber balconies | 3x3 | 28 x 28 x 60 | 160 | P2 |
| `market_2040_hall_a` | timber market hall | 5x3 | 40 x 24 x 12 | | P3 |
| `hub_2040_pods_a` | mobility hub: canopy, pod bays, bike parking | 4x3 | 32 x 24 x 6 | | P2 |
| `station_2045_maglev_a` | **the maglev station**: elevated platforms, one long timber-ribbed roof, glass walls, white concrete piers, plaza below; modular in 16 m bays to fit the train | 4 x (bays) | 32 wide, roof 22 high, platforms at 10 | | P1 |
| `road_boulevard_straight` | two tiles: pod lane, planted beds with tree spots, red cycle tracks, pale footways (built) | per tile | | | P1 |
| `road_shared_*` | shared street of pale paving, no kerbs, a stone rill each side, tree spots (built) | per tile | | | P1 |
| `prop_road_lamp_2040` | low slim LED lamp, warm white | | 5 m | | P1 |
| `prop_bench_2040_a`, `prop_raingarden_2040_a`, `prop_bikerack_2040_a` | furniture | | | | P2 |
| `pod_2045_a` | **driverless pod**: four seats, rounded, glass top, white, grey or pale green | | 3.4 x 1.7 x 1.7 | | P1 |
| `van_2045_a` | driverless delivery van, no cab | | 5.0 x 2.0 x 2.3 | | P2 |
| `lorry_2045_a` | driverless electric lorry, sensor nose, platoons | | 16.5 x 2.55 x 4.0 | | P2 |
| `bus_2045_a` | driverless electric bus | | 12 x 2.55 x 3.0 | | P2 |
| `car_2040_a` | the few private cars: electric, smooth | | 4.6 x 1.9 x 1.5 | | P2 |
| `maglev_2045_lead_a` | **Swift** maglev lead car (section 7.6) | | 38 x 3.7 x 3.6 | | P1 |
| `maglev_2045_mid_a` | Swift middle car | | 26 x 3.7 x 3.6 | | P1 |
| `guideway_2045_beam_16m`, `guideway_2045_pylon` | slender white guideway and pylon (replace `guideway_beam_*` and `guideway_pylon*`) | | beam 1.8 deep; pylon 8–18 high | | P1 |
| `lightrail_2045_a` | **Martin** two-car light railway on a slender white beam over the street | | 2 x 14 x 2.6 x 3.2 | | P2 |
| `lightrail_2045_beam_16m`, `..._pylon` | its single tapering pylons with a curved head | | 7 m up | | P2 |
| `loco_auto_2040_a` | **Rook** driverless electric freight locomotive, sensor nose, no cab windows | | 20 x 3 x 4.2 | | P2 |
| `emu_2040_a` | **Avocet** regional electric unit, smooth, wide windows (`emu_2040_a_cab`, `_mid` x 2, `_cab_rear`; the core's working name Wren is already the 1905 tank engine's class) | | 4 x 25 | | P2 |
| `hst_2040_a` | **Tern** high-speed electric after the Peregrine: longer, smoother noses, white and dark grey (`hst_2040_a_power`, `_power_rear`, `_trailer`) | | 2 x 24 + 10 x 20 | | P2 |

### 7.6 The maglev: Swift class

The current `maglev_car_a` and `guideway_*` (the first film) read as a regional train on a motorway
bridge: blunt, tall, short, on thick beams and square piers. Replace them.

| | Swift (2045) |
|---|---|
| Set | 12 cars, 334 m (2 lead cars of 38 m, 10 middle cars of 26 m); shorter sets of 6 and 8 for smaller lines |
| Nose | a needle: **15 m of taper** from the full section to a point a hand wide, flattened slightly like a duckbill, the windscreen a narrow dark slit blended into the top of the taper |
| Body | **low**: 3.6 m above the guideway top (a 1905 coach is 3.9 m above rail); 3.7 m wide; a rounded, almost oval section that wraps down over the guideway as a skirt; no bogies, wheels, pantographs or roof equipment visible |
| Surface | white (warm white, not blue-white) with a satin finish; one continuous band of **dark glass** along the whole train at window height, unbroken over the car joints; a **fine light strip** of white-blue light (2 cm) under the glass band, the full length of the train: an accent, not a glow; flush doors marked only by fine seams |
| Wear | the white goes grey-brown along the skirt and nose underside, insects on the nose tip, rain streaks from the glass band, a faint line of grime along every door seam |
| Guideway | **slender white concrete beam** 1.8 m deep, 2.8 m wide, with a soft rounded underside; on **single tapering pylons** (1.2 m at the head, 2.0 m at the foot, oval) with a curved head that cups the beam, spaced **32 m** apart; long smooth curves; no visible rails, only a fine dark slot on top |
| Station | elevated platforms at 10 m, **one long timber-ribbed roof** sweeping over them (glulam ribs, glass between, solar glass in parts), glass platform-edge doors, white concrete piers, lifts and stairs down to a planted plaza; the older station building kept as the way in (concept `rail_2050`) |
| Sound | arrival as a rising rush of air, no wheel noise, a soft chime, the doors' hiss |

### 7.7 People, per era

Rigs and animations are shared; each era is a set of outfits and carried things on the same
people (`person_<era>_<role>`): `person_1935_*`, `person_1970_*`, `person_1995_*`, `person_2045_*`
alongside the existing 1905 set. From the game camera people are a few pixels: **the colour
palette per era carries it**: 1905 dark (black, brown, navy, white); 1935 dark with camel, green
and burgundy; 1970 browns, mustard, orange, denim, white; 1995 denim, black, bright primaries;
2045 white, sand, sage, grey. P1: commuters and shoppers per era (four outfits each); P2: workers,
children, cyclists; P3: the rest.

### 7.8 The look per era

The sun keeps its direction and height in every era (the game's one curated light). What changes
is the air and the grade, set per era in the look settings:

| Era | Air | Grade |
|---|---|---|
| Brick and Steam | warm coal haze, visibility about 5 km, smoke layers over the town | warm, slightly golden |
| Deco and Wire | lighter haze | warm, clearer |
| Concrete and Sodium | a **thin high veil of cloud**: about 20 % less direct sun, more sky fill, softer shadows; a little industrial haze | cooler and whiter light, greens 10 % less saturated; full contrast kept (**never murky**) |
| Contemporary | clear | neutral |
| The Quiet | the clearest: no smoke anywhere | crisp, natural saturation |

## 8. The concept art

All AI-generated (GPT image), logged in the working notes
beside each image in `art/2d/concept/eras/<job>/`. The town series is drawn from the game camera
over the 2244 game frame (the village the player played), each image built on the previous one so that
what survives stays in place; it stands in for Madderbridge.

What each image is for, and what is wrong in it: the image is the target for mood, mix and
density; where it copies a real vehicle, build our own.

**The town series** (the game camera, the same frame in every year):

| Image | Use it for | Wrong in it |
|---|---|---|
| `town_1935` | the interwar town: tarred main roads with poles and wires, the deco cinema on the square, a garage with pumps, semis with hipped roofs and long gardens, a deco factory, a double-deck bus, the doubled railway with semaphores | the centre is a little too tidy for 1935 |
| `town_1965` | **the reference for cold-war modern**: two point blocks and a slab in lawns, council terraces, the precinct, a multi-storey car park, the ring road with roundabout and flyover, a demolition site with a crane, catenary portals and colour lights on the curve, the concrete station with a blue diesel and a container train; the church and the cinema survive in place | cars a little too clean |
| `town_1995` | regeneration: towers overclad in terracotta and blue, a demolished tower's site as a park, glass offices by the station, the precinct as red-paved streets under a glazed arcade, a tram, the high-speed viaduct with noise walls on the curve, the mill as lofts, a supermarket | over-sharpened, slightly illustrated finish; the game's finish is softer |
| `town_2050_b` | the city round the maglev: slim towers of white concrete, glass and timber by the new station (one of about 40 storeys), courtyard blocks with green and solar roofs, the slender white guideway sweeping along the curve into a timber-ribbed station, the old station building kept, light rail on pylons, the river rewilded; church, cinema, school and mill still in place | the finish is over-sharpened and illustrated (it built up along the chain of images: the game's finish is the soft one of 1905); no maglev train visible on the guideway; still more tan timber than white; the towers should be taller and more of them for 180,000 people. A first take (`town_2050`) had low towers and a heavy guideway |

![1935](../../art/2d/concept/eras/town_1935/eras_town_1935.jpg)
![1965](../../art/2d/concept/eras/town_1965/eras_town_1965.jpg)
![1995](../../art/2d/concept/eras/town_1995/eras_town_1995.jpg)
![2050](../../art/2d/concept/eras/town_2050_b/eras_town_2050_b.jpg)

**Street level** (the closer game camera; the frame about 150 m across):

| Image | Use it for | Wrong in it |
|---|---|---|
| `street_1905` | the Victorian town street the game lacks: setts with tram rails, an open-top electric tram, drays and cabs, gas lamps, awnings, a chapel, terraces with yards, smoke | very crowded (right for a market day, not for every street) |
| `street_1935` | **the reference for the interwar street**: deco cinema, faience department store, shopping parade, garage with pumps, tram and double-deck bus, dark saloons, Belisha beacons, poles and wires | zebra stripes came in 1951: use the studded crossing for 1934–50 |
| `street_1970` | **the reference for cold-war street life**: the concrete precinct with planters and a canopy, the ring road flyover, point blocks and deck-access flats, sodium lamp heads, boxy cars, a rear-engine double-deck | the cars and the van are close copies of real 1970s models: ours must be generic |
| `street_2050` | the future street: a boulevard of trees, a cycle track, a light railway on white pylons, driverless pods, timber blocks with green roofs, a kept Victorian terrace, a timber market hall | edges toward an architect's rendering: more wear, more mess in the game |

![1905](../../art/2d/concept/eras/street_1905/eras_street_1905.jpg)
![1935](../../art/2d/concept/eras/street_1935/eras_street_1935.jpg)
![1970](../../art/2d/concept/eras/street_1970/eras_street_1970.jpg)
![2050](../../art/2d/concept/eras/street_2050/eras_street_2050.jpg)

**The railway of each era:**

| Image | Use it for | Wrong in it |
|---|---|---|
| `rail_1935` | the deco station (glazed drum with clock, flat cantilevered canopies, concrete footbridge), the streamliner's proportions, the green electric unit, the forecourt with a bus | the streamliner is very close to a real 1937 engine (blue with silver lines): the Hobby class needs its own nose and livery |
| `rail_1970` | **the reference for the 1970s railway**: butterfly canopies on V-columns, catenary portals, colour lights, the power signal box, sodium light on wet concrete, a container train | the locomotive, unit and shunter copy real British designs closely: build our own Raven and Heron |
| `rail_1995` | the high-speed line: concrete viaduct with round piers and noise walls, tubular masts, a long white train with a red band, a new station roof, regeneration round it | the regional unit copies a real one |
| `rail_2050` | **the reference for the maglev, its guideway and its station**: needle nose, white and dark glass with a light strip, timber-ribbed roof over glass, the old station building as the entrance, pods and light rail below | the pylon is heavier than section 7.6 asks (keep the shape, halve the bulk) |

![1935](../../art/2d/concept/eras/rail_1935/eras_rail_1935.jpg)
![1970](../../art/2d/concept/eras/rail_1970/eras_rail_1970.jpg)
![1995](../../art/2d/concept/eras/rail_1995/eras_rail_1995.jpg)
![2050](../../art/2d/concept/eras/rail_2050/eras_rail_2050.jpg)

