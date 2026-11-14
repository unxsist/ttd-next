# Beyond: from the valley to Mars

A proposal, written 2026-11-14 for the player to judge. Nothing here is decided; the decisions it
needs are in section 4.5, each with a recommendation.

This document asks one question of every idea: is it still a transport
game?

![The game today and 2050; the viaduct in 1905 and 2050; the launch field; the Moon; Mars in its third year and sixty years on](beyond_sheet.jpg)

## The argument in five lines

1. Space is worth doing only as **the next stretch of the same network**: the same stations,
   lines, trains, towns and cargo, on two more maps, joined by lines that run on the sky's
   timetable. No piloting, no orbital mechanics, no combat, no new genre.
2. It adds **two new ideas, the port and the window**. Everything else is a station, a line, a
   train, a town or a cargo she has known since her first hour.
3. The home county never becomes a feeder you stop looking at: **the colonies live on what the
   old county grows and makes**, and the people who settle Mars come from her own towns.
4. The look holds if space is shot like a mine or a port, never like science fiction: buried
   modules, dust in every crease, the same lens and low sun, **no sky in the frame**.
5. It belongs **after M4**, costs about as much as M3 and is mostly art. Until then only two
   cheap seeds go into the core. The first proof is one Mars window played by the autopilot,
   then one scene shot in Unreal.

## 1. The arc

### 1.1 Ten eras

One long game runs through ten eras, all named by us. An era changes the vehicles on offer, the
houses towns build, the cargo industries make, the Gazette's pictures and the music; the land
changes slowly underneath. The plan stopped at 2050. This continues the calendar to about 2150,
and the last era stays open-ended.

| Era | Years | On the map | Vehicles | Towns and cargo | Sound |
|---|---|---|---|---|---|
| **Iron Road** | 1850–1885 | Lanes and canals carry most; the first lines cut through land farmed to the last field | small tank engines, open wagons, horse carts | villages of timber, thatch and brick; coal, grain, livestock, wool | hooves, church bells, the first whistle |
| **High Steam** | 1885–1920 | Viaducts, branch lines, a siding at every mill. **The first game starts here, in 1905** | express 4-4-0s like the Kestrel, long goods trains | brick market towns, terraces by the station; goods, timber, milk | chuff and clank, shunting, smoke in every view |
| **Wire and Petrol** | 1920–1950 | Wires over the busiest lines; tarred roads; lorries take the short hauls | big steam, electric suburban trains, buses | suburbs, a cinema; oil, steel, machinery | motors, the hum of the wires, factory hooters |
| **Diesel Years** | 1950–1975 | Branch lines close unless kept busy; motorways; cooling towers | diesels, railcars, the first containers | estates, a tower block; cement, chemicals, fuel | diesel drone, two-tone horns |
| **Fast Lines** | 1975–2005 | High-speed lines on long straight formations; container terminals; coal declines | high-speed electrics, heavy freight | ring roads, sheds outside town; cars, aggregates | electric whine, motorway roar |
| **The Current** | 2005–2035 | Old pits become lakes and solar fields; trams return; old track beds become cycle paths | battery trains, trams, electric lorries | centres grow upward; timber, recycled materials | tyre hiss, tram bells |
| **The Quiet** | 2035–2060 | Maglev between towns; a third of the farmland wild again; panels over pasture; turbines on the ridge | maglev, driverless freight, delivery pods | compact towns of three to six storeys, solar roofs, few cars | wind, the maglev's hush, more birdsong than in 1905 |
| **The Lift** | 2060–2085 | A launch field at the county's edge; **the Moon opens** | launchers, lunar trains, the launch track | a port town, a lunar base; propellant, modules, ice | the flame first, the rumble seconds later; on the Moon, nothing |
| **The Crossing** | 2085–2115 | **Mars opens**; windows set the rhythm of the network | transfer ships, landers, Mars trains | camps under regolith; settlers leave, samples come home | countdowns, radio voices, Mars's thin wind |
| **Second Home** | 2115 on | Mars towns grow by themselves and trade back; the Long Ship (2.8) | the Mars main line | green halls, canyon towns; people both ways | a town's sound on another world |

The music walks the same road: ragtime, swing, bebop, cool, fusion, synth, then a sparse jazz of
piano, brushes and long electronic tones for Mars. The Gazette goes from engravings to
photographs, colour, the screen, and finally pictures sent back from Mars.

### 1.2 2050, the opposite of 1905

| | 1905 | 2050 |
|---|---|---|
| Air | smoke from every chimney and engine | clear; the one plume is the heritage engine's steam |
| Land | every field worked, hedges cut low | larger fields, a third of the land wild again: young wood, scrub, meadow, reed beds, beaver ponds |
| Towns | low, spread along the lanes, horses in the street | compact blocks round the old core, solar on most roofs, squares without cars |
| Railway | one line on the ground, a train an hour you hear across the valley | maglev on slim piers every ten minutes, almost silent; the old line a heritage railway or a cycle path |
| Freight | horses to the station, loading by hand | driverless trains, lorry platoons, a crane that never stops |
| Power | coal, carried by your trains | sun and wind; the line to the old pit is a footpath to a lake |

What stays is what lets you recognise the place at once: the church, the stone bridge, the
viaduct, the square, a few cottages, the old station building as the entrance to the new one,
the shape of the valley. The near future is shown as people living in it see it: shabby at the
edges, panels of three ages on one roof, scaffolding, a skip in a yard. No glass towers, no
glow, no flying cars.

### 1.3 One long game, and how anyone sees the end of it

At the default pace (a year is about twenty minutes) 1905 to 2050 is 48 hours of play, and Mars
comes some 20 hours later. A long game suits the genre and suits her, but players and every
showcase video need shorter ways to see the arc. Three, all cheap:

- **Era starts**: begin in any era on a county that has already grown to that year, with a
  railway left by an earlier company to take over or tear up.
- **A Saga pace**: the calendar is already a separate setting (`calendar_ticks_per_year`). At
  six minutes a calendar year the economy plays the same and 1850 to 2150 is about 30 hours.
- **Then and now** in Postcard mode: it remembers every view the player saved, offers years
  later to take the same view again, and shows the pair. The first two pairs in section 5 are
  that feature, made by hand.

## 2. Space as transport

### 2.1 Two new words

| What she knows | Its form beyond the Earth |
|---|---|
| Station, catchment, rating | **Port**: a station whose platforms are launch pads (Earth, Mars) or a launch track (the Moon) |
| Line with stops and orders | **Voyage line** between two ports. One new order: *leave in the window* |
| Train | Launcher, lander, transfer ship: bought, aged, renewed like trains |
| Cargo chains | The same chains with new cargo: propellant, habitat modules, machines, provisions, water, ice, settlers |
| A town that grows when served | **Colony**: a town whose wants are what keeps it alive |
| A county | The Moon and Mars, each one map of the same kind and size |
| Payment by distance and speed | The same formula; in space the distance is the effort of the trip (2.4) |
| The seasons | The **window**: Mars comes into reach every 26 months, a season of the sky |

### 2.2 Off the Earth: what carries the cargo up

| Option | Plausible | Beautiful, playable | Verdict |
|---|---|---|---|
| **Reusable launchers**, the booster landing back | Flying today, routine by the 2060s | A rising flame over a cloud of steam from the game camera; a port with pads; each launch burns propellant your trains bring | **Earth and Mars** |
| **A launch track** (mass driver: an electric track that throws cargo) | On Earth no, the air stops anything at orbital speed. **On the Moon yes**: no air, low gravity, cargo can take the acceleration | It *is* a railway, built with the track tool: dead straight, silent, a glint racing along it | **The Moon** |
| Launch loop, rotating tether | No prototype | One structure the size of a country, nothing to network | No |
| Space elevator | Needs a cable material that does not exist | A ribbon into a sky our camera never shows; a monument, not a network | No |

So: **launchers on Earth and Mars, a launch track on the Moon.** The first needs no explaining.
The second is the moment the railway itself leaves the ground, and it happens where the physics
allows it.

**The launch field** stands on a coast or an empty upland at the county's edge, inside a
safety ring where no house may stand (the council hates the noise and likes the jobs). It takes
pads, a tank farm, a cargo hall and later a passenger terminal, and accepts propellant, modules,
machines, provisions, water and settlers from its catchment. Launchers belong to the port and
shuttle automatically to its yard in orbit. Each launch burns a fixed amount of propellant, so
**the launch rate is set by how much propellant her trains deliver**. Long tank trains from a
propellant works (power, water and captured carbon in, methane and oxygen out) become the late
game's coal trains, and the tank farm fills where she can see it.

### 2.3 Between worlds: yards, voyage lines and windows

Every port has a **yard** in orbit above it, a transfer point with storage where the vertical
shuttles meet the voyages. Yards are not built on tiles; they come with the port and grow as
modules are delivered to them. Voyage lines run between yards with transfer ships.

- **Earth to Moon**: three days, always open; ten seconds of play.
- **Earth to Mars**: a **window** every 26 months (43 minutes at the default pace); ships that
  leave in it arrive about seven months later (12 minutes). Outside the window a ship loads and
  waits. The return window comes the same way.

The window is the late game's heartbeat. Once a Mars line exists the top bar counts down to it;
for months the whole Earth network stocks the yard; in the window the launches come one after
another and a fleet leaves together; months later the landers come down on Mars. It works like a
harvest: a season the network prepares for, readable as a date. Windows are integer arithmetic on
the calendar, never an orbital simulation, so every machine computes the same ones.

### 2.4 What pays

**The payment formula stays** (units × distance × time factor × rate, spec 07). In space the
distance is the effort of the leg, its change of speed, turned into kilometres at a fixed rate
in content data: about 9.4 km/s from Earth's ground to its yard, about 4 from the Earth yard to
Mars (braking in Mars's air), 4 to the Moon, 2 from the Moon's ground, 4 from Mars's ground.
The first two hundred kilometres up from Earth cost more than the rest of the way to Mars.

The game never shows those numbers, only what follows from them: **water lifted from the Moon
reaches the Earth yard for about a third of the effort of water lifted from Earth.** Once the
Moon exports, propellant at the yard gets cheap, Earth's launches carry modules and people, and
Mars voyages cost far less. Nobody has to know why to see that it pays.

Money comes from carriage on every leg (shared between legs as transfers are, spec 07 4.4); from
the Earth network that feeds the port, because every space cargo first rides an ordinary train
at ordinary pay; from **charters**, the space form of subsidies ("¤4 million to the first company
to land 400 t of supplies at the lunar south pole by 2068"); from colonies, which pay more for
what they are short of; from settlers, the dearest fare in the game; and from exports: Moon water
and oxygen sold at the yards, and from Mars first samples (light and valuable, like mail), then
heavy water (Mars's water holds several times Earth's share of deuterium, which the Gazette's
fusion plants of the 2090s want), then Mars-made goods.

### 2.5 The Moon: the polar county

The Moon opens with its first charter. Its map is a crater rim at the south pole: grey dust,
boulders, craters of every size, and the crater floor in permanent shadow, where the ice is. At
the pole the sun never climbs more than a degree or two, so **the game's low sun is simply the
truth there**: every rise throws a shadow many times its length, and the sun circles the horizon
once a lunar day (one game month). It is the one place where the sun could move, if the engine
can afford it.

Ice comes up from the shadowed floor by train; a water works makes water, oxygen and propellant;
the launch track throws canisters to the yard. The launch track is a rail kind with three rules:
dead straight, a minimum length, cargo only (no person survives the acceleration). Finding a
straight run and feeding it is a railway puzzle, not a menu. The base grows like a small town of
crews: modules buried under regolith, solar panels standing upright on masts because the sun is
always at the horizon.

Train physics gains one constant per world, gravity. At a sixth of Earth's weight a train grips
and brakes far less, so braking distances grow and signals must be spaced further apart: one
number, a difference she can see.

### 2.6 Mars: from camp to town

Mars opens when the first lander touches down. Its map is a valley floor under a layered
escarpment, with ice beneath a dry channel. A colony is a town with one change: its wants are
what keeps people alive, and it holds a **reserve** of air, water and food, counted in months.

| Stage | What you see | Needs from you | Makes itself | Grows by |
|---|---|---|---|---|
| **Camp** | a landing field, six to ten modules under berms, people in suits | everything | nothing | deliveries |
| **Settlement** | twenty to sixty modules, greenhouses, an ice mine, the first railway | modules, machines, some food | water, oxygen, propellant, some food | deliveries and settlers |
| **Town** | glazed halls, homes in the canyon wall, a station, children | machines, specialist goods | food, bricks, module shells | itself, like an Earth town |
| **City** | a main line to a second town, its own launch field | little | almost everything, and exports | itself |

The first railway on Mars is where the game is itself again: from the landing field to the camp,
then to the ice mine, then to the next settlement. Mars trains are electric and light, and at
38 % of Earth's gravity they too brake long. Mars has its own year (about 23 game months) and its
own season: the dust season hazes the air, cuts solar output and raises what a colony needs. It
is a season, regular and announced, not weather, so the plan's "no weather" holds.

### 2.7 People

A colony that makes its own water and air **opens to settlers**. Earth towns then produce a new
passenger kind, settlers, in proportion to their size and to how well the colony is doing. They
ride her ordinary trains to the port and leave in the window, and each keeps a home town. The
colony panel says "214 people from Madderbridge live here", and the first settlement takes the
name of the town that sent most of its first settlers: Madderbridge Landing, unless she renames
it. Inside the halls people walk without suits. In Second Home people travel both ways.

Nobody dies. A colony whose reserve runs low stops growing; if it runs out, people go home on the
next ship and the Gazette says why. On Cozy a colony never shrinks.

### 2.8 After Mars, and "interstellar"

Ceres, the moons of Jupiter and Titan would each be another county with its own ground and its
own chain. They could follow after release; they do not change the idea.

Real travel to another star is not honest in this game's century: any fast starship needs physics
we do not have, and inventing it would break the grounded world the game stands on. The honest
answer to is an ending, **the Long Ship**. Late in Second Home a
charter asks for a slow ship to another star, crewed for generations. It is assembled at the Mars
yard over decades from what the network delivers, and composed like a consist: habitat rings,
farms, water, engines, coupled in a line, the longest train in the game. Its departure ends the
saga with the Gazette's last front page; the game goes on, and the destination is never shown.

### 2.9 What she does, sees, and what goes wrong

**She decides** where the port goes and how to feed it, how many launchers and ships to buy,
what to send in a window, where the first track runs on the Moon and on Mars, which settlement
grows first. **She watches** tank trains rolling to the coast; the tank farm filling; launches
one after another in the window, the flame first and the sound after; a fleet leaving on the sky
map; landers coming down in their own dust; the first train on Mars carrying a module to the
camp and a bulldozer burying it; the first green behind greenhouse glass; people walking between
halls without suits; a photograph from Mars in the Gazette.

| What goes wrong | What she sees, and the "Why?" | Tiers |
|---|---|---|
| Too little propellant | Launchers wait on the pad. "Launches need 600 t of propellant; the tank farm holds 210. The tank trains from Saltmere Works are held behind a freight at Elmby junction." | all |
| A missed window | The cargo waits at the yard 26 months; the colony's reserve falls | all |
| The yard is full | Launches stop until a voyage takes the stock away | all |
| Dust season | Solar output falls, the ice works slows, the colony needs more power | Easy and up |
| A colony short of something | It stops growing, settlers stop coming, then people go home | Easy and up |
| A launcher lost | Cargo and machine lost, never people | Medium and up |
| Noise | The council near the launch field complains, and grows from its jobs | Medium and up |

**How it stays readable** to someone who is not a gamer: the two new words arrive through the
Gazette and a first charter with a guided first step, as the first railway line does in M2.
Dates, never orbits ("Ships leaving in March 2071 arrive in October"). The **sky map** is the
network diagram (plan, creative direction 9) grown to three worlds: Earth, Moon and Mars as
stations on a ring, voyage lines in their colours, ships as dots, the window as a band on a
calendar. The colony panel is a town panel: a bar per need, the reserve in months, the next
arrival. And the world stays the interface: stock is a pile, a short colony looks short.

### 2.10 Several players

Everything is a command on the fixed tick and windows are calendar arithmetic, so lockstep
holds. Several companies can serve one colony, as they serve one town. Two modes come almost
free and suit a couple: **co-op across worlds**, one partner running Earth and the other Mars,
each feeding the other; and a **race** for the charters.

## 3. Unique, and what could ruin it

### 3.1 Why it is unique

Transport games stop at the present or a little after it. Space games are colony builders or
rocket simulators; the nearest relative, Factorio's space expansion, is a factory game with a
drawn look. Nothing takes one company and one county from a steam branch line in 1905 to a town
on Mars, with the settlers boarding her own trains in her own valley, photoreal through one lens.

### 3.2 What could ruin it

| Risk | Why it is real | The answer |
|---|---|---|
| **The living railway becomes a rocket's supply chain** | She loves green valleys, trains and towns that grow. A port that eats cargo can turn the late game into a spreadsheet, and Mars is a red desert for hours | Space cargo first rides ordinary trains, so the home county grows busier. Mars gets its own railway in the first window, and the colony turns green inside. Play stays mostly on Earth |
| **Waiting** | A window every 43 minutes can mean 40 minutes of nothing | The Moon has no windows; colonies at different stages need different things; the build-up before a window is play; fast-forward exists |
| **Two games in one** | A cosy 1905 railway that ends on Mars can feel bolted on | The Quiet bridges it; the Gazette foreshadows space from the 1960s; space arrives as a station, cargo and trains, never a ship to fly |
| **The look turns into science fiction** | Models and artists default to glossy domes, neon, lens flare and starfields; even these drafts push saturation and borrow real hardware | Earth's rules: the same lens and low sun, no sky in frame, weathering everywhere, modules under regolith as real designs bury them, muted Martian colour, nothing glows. Test: could it pass for a photograph of a mine in the Atacama? |
| **Scope** | Two worlds, a launch complex, new vehicles, effects and a map view | Moon and Mars have small palettes next to Earth's two centuries of architecture. Nothing is built before M4. One proof first |
| **Physics leaks into the interface** | Effort, gravity and windows invite numbers | Each is shown as its consequence: a price, a date, a longer braking distance, never a km/s |
| **"Interstellar" pulls it into fantasy** | Faster-than-light travel breaks the grounded world | The Long Ship: slow, honest, an ending rather than a map |
| **It costs the core game its quality** | Usage is finite (2026-11-13) | Seeds only until M4; the proof is played by the autopilot before anyone draws a module |

### 3.3 How the late game stays tied to the 1905 valley

- **Same company, same county, same save.** The port is built at the edge of her home county.
- **Her towns send the settlers**, and the first settlement carries a home town's name.
- **Heritage**: the first line and its engine can be kept as a heritage railway that earns from
  visitors; a steam train still crosses the 1905 viaduct beside the maglev (picture 2). The first
  station building is listed, and towns renewing round it keep it.
- **The livery**: the first train on Mars wears the company's 1905 bottle green.
- **Anniversaries** in the Gazette: "A hundred years since the first train crossed the viaduct."
- **Then and now** postcards (1.3).
- **The bird classes**: the company names its classes after birds, from the Kestrel 4-4-0 of
  1905 to the Swift maglev, the Crane launcher, the Petrel lunar shuttle, the Wheatear Mars
  locomotive (a bird of stony deserts that migrates further than any songbird its size) and the
  Tern transfer ship (the longest migration of any animal).

## 4. Cost and place in the plan

### 4.1 Where it goes

After M4 (Two Centuries), whose gate is that 1850 to 2050 feels like a journey. Space only
matters if that journey is already good; otherwise it is a bigger ending to a weaker game. So:
insert **M5 Beyond** after M4, and move Rivals, Worlds, Together and Open the Box one place down.
The Moon and Mars are also the first two "worlds" of today's M6 (new climates with their own
industries and look), so Beyond builds the machinery every later climate needs. The Quiet (2050)
is already M4 content; it can be shown sooner as a look proof (decision 5).

### 4.2 What each side needs

Sizes in M2-style slices (one playable build by two or three jobs on the main line).

| Side | What | Size |
|---|---|---|
| Core | **Several worlds in one game**: a world id in every position, tick order by world, a calendar and season per world | half a slice now; several later (4.4) |
| Core | Ports with pads and a launch-track kind; yards; vertical shuttles; voyage lines with the window order; effort as distance; charters | one slice |
| Core | Colonies (town rules with survival wants, a reserve, stages); settlers with a home town; Moon and Mars chains as content data; gravity per world; the dust season | one slice |
| Engine | Switching worlds and pinned views of another world; two new looks (airless and black-shadowed; dusty and hazed); launches and landings (the steam system reused for the deluge cloud and the dust); the launch track | one and a half slices |
| Art | Launch field kit (pads, tower, launcher, booster, tank farm, propellant works, tank and module wagons); lunar and Martian ground and rock; module and berm kit; greenhouse halls; canyon homes; Moon and Mars trains; landers, ships, rovers; animated people in suits | the largest part: about two M1 dioramas |
| Interface | Sky map, port window, voyage lines, colony window, world tabs, the countdown | one slice |
| Sound | A launch with its delayed rumble, airless silence, Mars wind, late-era music | small, after the plan's music decision |

In all, Beyond is about as large as M3, and art is its biggest part. It is not a side project.

### 4.3 The first proof: one window

1. **The autopilot plays it, on the small machine, with no art.** A scenario: an Earth county in 2066
   with a working network, a launch field, one voyage line, and a 128 by 128 Mars map with a
   landing field, ice and a camp site. Twenty windows answer: does a fed camp reach Settlement in
   about three windows; does an unfed one decline readably; is the time between windows full of
   things to do; do the numbers pay.
2. **One scene in Unreal, at the bar.** The Mars landing field, the first railway, the buried
   modules, people in suits, dust in the air, judged in motion on the build PC. And the showcase cut: a
   launch from the coast of the home county, the landing, the first train on Mars.
3. **the player plays it** with that art, before any further world is built.

### 4.4 Seeds now

Two things are cheap before M3 and expensive after M5:

- **A world id** in the core's positions and state, and a tick order that names it, while there
  is still only one world. Added after multiplayer and saves exist, it means migrating both.
- **A calendar that runs to 2200** without overflow or a hard stop at 2050, and gravity as a
  per-world constant in train movement instead of a literal.

Nothing else should be built for space before M4.

### 4.5 Decisions for the player

| # | Decision | Recommendation |
|---|---|---|
| 1 | Space in the game, as the last third of the arc | **Yes, as transport**: ports, voyage lines, colonies; no piloting, no combat, no orbital mechanics |
| 2 | How far | **The Moon and Mars, and the Long Ship as the ending.** Further worlds after release, if Mars proves fun |
| 3 | How cargo leaves a world | **Launchers on Earth and Mars, a launch track on the Moon.** No space elevator, no launch loop |
| 4 | When | **After M4, as M5 Beyond.** Only the seeds of 4.4 before then;|
| 6 | Seeing the arc in one game | **Era starts, a Saga pace and then-and-now postcards**, all three |
| 7 | Death and disaster | **Nobody dies.** Losses are cargo, machines and money; on Cozy nothing fails |
| 8 | Names | Adopt the era names and the bird classes as working names |

## 5. The pictures

Six concept images, made with GPT image and logged as AI-generated in
the working notes. Each folder under `art/2d/concept/beyond/` holds the
PNG as generated and a 1600 px JPG. They show what the late game should feel like from the game
camera. They are not assets, and their hardware is not our design.

A = `art/2d/concept/beyond/`. What is still wrong in each is said plainly; none of it changes
the argument, but all of it would have to be right in the game.

**1. The game today and 2050, same camera.** `A/valley_2050/`. Hollowbrook (the M1 village,
the frame the player played) as it is in the engine today, and the same view in May 2050: the cottages
become compact blocks, the church and the square kept, the railway curve become a maglev with a
cycle path under it, sheep under solar rows, allotments, a third of the fields gone wild, a
building in scaffolding. The layout follows the frame closely. Not good enough: it is graded
warmer and more saturated than the engine, so side by side the engine looks dull (the engine's
grade is the truth; the gap is a look task for M4); the maglev reads as a single-beam monorail.

![Hollowbrook in 2050](../../art/2d/concept/beyond/valley_2050/beyond_valley_2050.jpg)

**2. The viaduct, 1905 and 2050.** `A/viaduct_2050/`. The key-art valley 145 years on: the
1905 viaduct and station kept for a heritage steam train, a maglev on slim piers sweeping over
the river beside it, a timber and glass station, a tram in the street, turbines on the ridge,
kayaks and a beaver lodge on the river. The strongest image of the set and the one to show
first. Not good enough: the steam train stands at the platform instead of crossing; again a
monorail beam rather than a twin guideway; the warm grade.

![The viaduct in 2050](../../art/2d/concept/beyond/viaduct_2050/beyond_viaduct_2050.jpg)

**3. The launch field, 2071.** `A/launch_field/`. Where the railway meets space: a launcher
lifting off over its deluge cloud (the 1905 steam, a century and a half on), a landed booster
under a crane, a yard of frosted tank wagons and wrapped habitat modules under a gantry, the
propellant works, the maglev terminal, the old harbour town grown round it, sheep on the marsh.
Not good enough: the launcher and booster borrow the look of today's real boosters (slim body,
dark interstage, landing legs); ours has to be our own design. The flame is small for the cloud.

![The launch field](../../art/2d/concept/beyond/launch_field/beyond_launch_field.jpg)

**4. The Moon's south pole, 2068.** `A/moon_pole/`. Modules buried under regolith, solar
panels standing upright on masts, an ice train with frosted canisters climbing out of the
shadowed crater, the launch track running dead straight off the top of the frame. The greys and
gold foil read as real, not as science fiction. Not good enough: the lander copies the Apollo
lunar module; the locomotive has pantographs and no wire; the sun stands higher than the pole
allows, so the shadows are too short; the crater wall is a cliff.

![The Moon's south pole](../../art/2d/concept/beyond/moon_pole/beyond_moon_pole.jpg)

**5. Mars, the third year, 2088.** `A/mars_landing/`. The most convincing space image: landers
on a scorched pad, a gantry lowering a module onto a rail wagon, the camp as long earthworks of
regolith with airlocks at the ends, a bulldozer burying a new module, the ice mine and its tank
siding, a rover trailing dust. It looks like a mining camp, which is the point. Not good enough:
the locomotive is an Earth diesel freight engine; the dry channel looks wet; the colour leans
orange-brown where real Mars is more muted.

![Mars in its third year](../../art/2d/concept/beyond/mars_landing/beyond_mars_landing.jpg)

**6. Mars, sixty years on, 2142.** `A/mars_town/`. A town where people live: long greenhouse
halls with gardens, an orchard and a pond inside, homes cut into the canyon wall, a station, a
freight train, a brick works making regolith bricks. Not good enough: people stand on an open
platform and plants grow on open balconies, which on Mars kills them; chimneys smoke where
nothing can burn; it reads as a large settlement more than a town of twenty thousand.

![Mars sixty years on](../../art/2d/concept/beyond/mars_town/beyond_mars_town.jpg)
