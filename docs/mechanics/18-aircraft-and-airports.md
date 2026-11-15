# 18. Aircraft and airports

Status: draft 1, night 3 (2026-11-15). Core 5 owns it. The core implements section 4; the numbers
are starting values for balance (core 3) and play-test. The api for the engine and the
interface is `docs/core/api.md` section 21.

## 1. Purpose

Aircraft are the long hop. A train ties two towns together with a line on the ground that the
player builds tile by tile; an aircraft needs only two airports and the sky between them, so it
is the mode that makes a **32 km county** one country. It pays well for distance and badly for
short hops, it costs a great deal of land, and towns do not want it next door. On screen it is
the most theatrical thing in the game: a biplane lifting off a grass field in 1925, a jet
rolling out at dusk in 1975 with its lights on, a widebody holding over the city in 2010.

## 2. How OpenTTD does it

Read as a reference only (the station and airport building commands, the aircraft controller,
the airport layout tables and their movement state machines, the noise settings). In our own
words:

- **Airports are fixed layouts.** The player picks a type (small, city, metropolitan,
  international, commuter, intercontinental, heliport, helidepot) and places the whole block of
  tiles at once, optionally rotated. Each type is available from a year and has its own size,
  a fixed number of terminals (stands), runways and a built-in hangar. There is no freeform
  runway building in the base game.
- **Movement is a state machine over named positions.** Each airport type has a table of
  positions (stands, taxi points, runway ends, points in the air round it) and allowed moves
  between them. An aircraft moves from position to position; parts of the airport are "blocks"
  that only one aircraft may hold at a time (a runway, a taxi crossing), which is how collisions
  are avoided. Aircraft that cannot get a runway or a free stand circle the airport in a loop
  above it.
- **Flight between airports** is a straight move on the map towards the destination at a cruise
  height that is only visual. Speeds are divided by a setting (a quarter by default) so that
  planes do not cross the map in seconds.
- **Short runways and big planes**: large aircraft landing at a small airport may crash (a
  setting).
- **Noise**: each airport type has a noise level; a town allows airports up to a noise limit
  that grows with its population, and the noise an airport causes a town falls with distance
  from it (a setting can turn this off, and then only a per-town airport count limits them).
- **Money**: planes are paid like other vehicles, by distance and time; aircraft carry
  passengers plus a separate mail hold. Running costs are high.
- **Breakdowns and servicing**: aircraft go to a hangar for service, can break down in the air
  and must then land.

What we keep: whole-layout airports with a hangar; one aircraft on a runway at a time; holding
when there is no runway or stand; a noise rule tied to towns; passengers plus a mail hold.
What we change: our airports are true scale and their parts are art (runway pieces, taxiways,
stands, terminals, towers, hangars) that the engine lays from the layout; our aircraft fly a
real (if compressed) flight profile in integer state: taxi, take-off roll, climb, cruise, descent,
hold, approach, flare and roll-out, with the runway direction set by the wind; the noise rule is a
footprint on the ground the player can see, not a number per town; short hops are poor because
of landing fees, not because of a hidden rule.

## 3. What the player sees and does

1. In the build bar, **Airport** shows the layouts the year allows, each with its size, runway,
   stands, noise footprint and price. The ghost shows the whole airport, its earthworks, and its
   **noise footprint** (a long shape over the approach and departure paths) with any houses in it
   marked. If a town refuses, the ghost is red and the Why? sentence names the town and the
   houses: "Elmby will not have it: 14 of its houses lie under the approach. Move it 600 m
   south-west, or build an airfield."
2. Built, the airport is a station part (it joins a station within 4 tiles, or starts one). It
   collects passengers and mail from 40 tiles (320 m) round its whole footprint: people come to an airport from across the town.
3. The player makes a **line** between two airports and buys aircraft for it in the airport's
   hangar. The buy window says which airports of the line the type can use; a type whose runway
   is too short for one of them is refused with that airport's name.
4. The aircraft taxis out, waits at the hold line, rolls, climbs, cruises in a straight line,
   descends, holds if the far runway or its stands are busy, lands into the wind, taxis to a
   stand, unloads and is paid, loads, and goes back.
5. Every landing charges a **landing fee** (shown on the line and in the floating number).
   Short hops therefore earn little; long hops earn a lot.

## 4. Our design

### 4.1 Airport layouts (content `airports.wbdata`)

An airport is one **station part** of kind `kPartAirport` (core 1's model, `wb/station.h`):
`x0, y0, w, h` its footprint in tiles, `rot` 0..3, `extra` = the layout index. The layout is
data. At rotation 0 the **runway runs north-south (along +y)**, as the art kit's runway pieces
do. A layout is a character grid, south row first, one character per tile, with run-length rows:

| Char | Tile |
|---|---|
| `R` | runway (its surface from the layout) |
| `T` | taxiway |
| `H` | taxiway hold point (the aircraft waits here for the runway) |
| `A` | apron |
| `S` | stand (an aircraft parks here; numbered in reading order) |
| `B` | building footprint (from the `object` lines) |
| `G` | grass inside the fence (verge, windsock, lights) |
| `.` | grass inside the fence |

and, per layout, `object <asset> <x> <y> <rot>` lines for the terminal, tower, hangar, shed and
windsock (positions in tiles of the footprint's south-west corner at rotation 0, footprint from
the object registry), and `hangar <x> <y>` naming the tile at the hangar door where bought
aircraft appear.

The four layouts:

| id | Name | Years | Runway | Size (w x h tiles) | Stands | Buildings | Noise footprint (side, beyond each end) | Price (base) |
|---|---|---|---|---|---|---|---|---|
| `airfield` | Airfield | 1919 on | grass, 3 wide, 48 long (384 m) | 12 x 52 | 2 | shed, windsock, hangar 2x2 | 6, 40 tiles | 9,000 |
| `airport_1930` | Airport | 1932 on | paved, 4 wide, 100 long (800 m) | 16 x 104 | 4 | terminal with tower 3x2, hangar 3x3 | 10, 90 | 60,000 |
| `airport_1960` | City airport | 1958 on | jet, 6 wide, 200 long (1.6 km) | 22 x 204 | 8 | terminal 4x2, tower, hangar 4x4 | 14, 160 | 320,000 |
| `airport_2000` | International airport | 1990 on | jet, 6 wide, 280 long (2.24 km) | 28 x 284 | 12 | terminal 6x3, tower, hangar 5x5 | 18, 200 | 900,000 |

Runway lengths are about two thirds of real ones (a real DC-3 field was 1 km, a 1960s jet
runway 2.5 km); the widths are the art kit's (grass 24 m, paved 32 m, jet 48 m). A layout also
names its runway surface (`grass`, `paved`, `jet`), which the art kit's piece ids use. Upkeep is
2 % of the price a year.

**Building** (`cmd::build_airport(x, y, rot, layout, station)`): the footprint must be inside
the map, clear of track, roads, water, stations, depots, guideway pylons and buildings (houses,
industries). Trees, hedges, walls, figures and animals are cleared (as track clears them). The
land is **levelled**: every corner of the footprint is set to one level (the rounded mean of
the footprint's corners, then the cheapest of that and its neighbours), and the ring of corners
round it is eased out so no edge steps more than 4 m (the terrain rule); earthworks cost
`balance::kEarthPerCornerM` per corner-metre moved, like track. The levelling is refused when
any corner would move more than 12 m (`Err::AirportTooSteep`, n1 = the most). Tiles get
`Tile::station` = the station's slot + 1 and `kTileBlocked`; the ground is left as it was
(the engine draws the airport's own surfaces over it). Undo takes it all back, land included.

**Removing** (`cmd::remove_airport(station)`): refused while an aircraft is on the ground there
or has it as its next stop (`Err::AircraftUsingIt`); the land stays level; 20 % back.

### 4.2 Noise and the towns

Each layout has a **noise footprint**: the runway's tiles widened by `side` tiles on both sides
and lengthened by `end` tiles beyond each end (along the runway axis, where aircraft climb out
and come in). A town **refuses** the airport when more than `balance::kAirNoiseHouses` = 2 of
its houses (buildings with people) stand inside the footprint
(`Err::TownRefusesNoise`, n1 = the town, n2 = its houses inside). Farmsteads and a cottage or
two may be overflown; a town may not. The plan lists the houses inside so the ghost can mark
them, and the footprint rectangle so the ghost can draw it.

The rule is checked when building only. Towns that later grow into the footprint are not
stopped (their plans already keep growth reserves free; noise reserves are a later step).

The 2040s aircraft are quiet: from 2040 on, an airport's footprint `end` shrinks by a quarter
when every aircraft that uses it is quiet. (Not tonight: noted for later.)

### 4.3 Aircraft types (content `vehicles.wbveh`, `mode air`)

| id | In service | Seats | Mail (bags) | Cruise km/h | Approach km/h | Cruise level (game m) | Runway needed | Price | Running / year | Landing fee |
|---|---|---|---|---|---|---|---|---|---|---|
| `aircraft_1922_biplane_a` | 1919-1940 | 4 | 10 | 160 | 90 | 150 | grass 40 | 3,000 | 600 | 150 |
| `aircraft_1934_twin_a` | 1933-1960 | 16 | 30 | 300 | 140 | 250 | grass 48 | 9,000 | 1,500 | 600 |
| `aircraft_1953_turboprop_a` | 1952-1980 | 76 | 80 | 560 | 210 | 350 | paved 100 | 30,000 | 4,500 | 2,000 |
| `aircraft_1966_jet_a` | 1965-2000 | 110 | 120 | 850 | 260 | 450 | paved 180 | 60,000 | 9,000 | 3,000 |
| `aircraft_1994_widebody_a` | 1993-2045 | 300 | 300 | 900 | 270 | 500 | paved 250 | 140,000 | 18,000 | 8,000 |
| `aircraft_2042_clean_a` | 2040- | 180 | 150 | 760 | 230 | 450 | paved 100 | 90,000 | 9,000 | 4,000 |

"Runway needed" is a surface and a length in tiles: grass runways take only `grass` types;
paved and jet runways take every type whose length fits (a biplane may use a jet runway).
So: the airfield takes the biplane and the twin; the 1930s airport the biplane, twin,
turboprop and the 2040s aircraft; the city airport everything but the widebody; the
international airport everything.

Aircraft carry passengers and mail at once (`VehicleType::capacity` passengers and
`capacity2` of the second cargo, mail). Cruise level is the **game altitude**: real cruising
heights (3 to 11 km) would leave the camera's view, so the simulation flies at these heights and
the screen draws exactly what the simulation says. Real-size models; the art ids are the vehicle
ids.

### 4.4 The flight

State is integers: position `x_mm, y_mm`, altitude `z_mm` above sea level (level 0), heading
as a binary angle (`u16`, 0 = north, 16,384 = east), speed in Q16 mm per tick, and a phase.
Angles use a 1,024-entry integer sine table. Each tick the aircraft steers towards its current
target point with at most its turn rate, changes speed towards the phase's target speed at
most by its acceleration, and changes altitude towards the phase's target altitude at most by
its climb or sink rate. The same inputs give the same flight on every machine.

| Phase | What happens | Ends |
|---|---|---|
| `InHangar` | bought, waiting for a free stand | a stand is free: taxis out of the hangar door to it |
| `AtStand` | parked, unloading then loading (the shared loading rules, as trains) | loaded: asks for a taxi route to the departure hold point |
| `TaxiOut` | follows the taxi route at 18 m/s (stand to hold point; 6 m/s in turns; brisk on purpose, so ground time stays a fraction of a flight) | at the hold point |
| `HoldShort` | waits at the hold line | the runway is given to it |
| `TakeoffRoll` | lines up and accelerates along the runway | rotation speed reached |
| `Climb` | climbs at its climb gradient (1 in 8) straight out, then turns for its destination | cruise level |
| `Cruise` | straight line towards the destination airport's entry point | top of descent |
| `Descent` | sinks at 1 in 12 towards the approach level (120 m), slowing to approach speed | at the entry point |
| `Holding` | circles the hold fix (a circle tangent to the extended centre line, flown with left turns), stacked 60 m apart | cleared (a stand, and its place in the sequence): it turns onto the approach from the near side of the circle |
| `Approach` | follows the extended centre line from the final fix (12 x approach level out) down a 1 in 12 glide | over the threshold |
| `Landing` | flare, touch down, brake along the runway | at the exit (taxi speed) |
| `TaxiIn` | to its stand | parked: `AtStand` |

The **wind** decides the runway direction. It changes each economy month, from a keyed hash of
the world seed and the month (no random stream): each airport lands and takes off into it. An
aircraft keeps the direction it was cleared with.

**Runway occupancy.** One aircraft holds a runway at a time. An arrival is **sequenced** (a
stand reserved, its place in line) while it descends or holds: several may be, each at least 45 s
behind the one before by its estimated time to the threshold. It takes the runway only 1.2 km
before the threshold and keeps it until it has left it at a taxiway exit; if the runway is still
held then, it goes round. A departure gets the runway when it is free and the next sequenced
arrival is at least 70 s from the threshold, and keeps it until 100 m up. Requests are served
first come, first served; aircraft never meet on a runway.

**Take-off and landing rolls** use an acceleration that fits the roll into 70 % of the
runway the type needs (rotation at 1.25 x approach speed), so a type always fits the runway it
is allowed on.

**Short flights**: when the two airports are closer than climb plus descent, the aircraft
levels off where the two meet. Airports of the same station or under 2 km apart cannot both be
stops of an air line (`Err::AirportsTooClose`).

**Turns**: 5 degrees a second (tighter than a real rate-one turn, so holding circles stay small),
at most 30 degrees of bank on screen; slow types turn tighter (the radius is speed over turn rate).

**Throughput, measured** (core 3's run, `region --play`): on a 6 km hop four 1966 jets made 10
landings a game year at first, holding 32 % and taxiing 31 % of their time; after the changes above
(faster ground handling, late runway occupancy, several sequenced arrivals, turning in from the
near side of the circle) three twins on a 4.3 km test line went from 11 to 17 landings. Jets on short
hops are still runway- and ground-bound: about 2.5 legs a game year each, where 4 to 6 is the aim.
The next steps are parallel taxiways with more exits on the long layouts, intersection departures,
and a second runway for the international airport.

### 4.5 Money and cargo

- Loading and unloading are the shared rules of every mode (core 2's `Carrier`), at the stand.
  A stand loads 6 passengers and 4 bags a second per aircraft door, as the cargo table says.
- Payment is the ordinary payment (spec 07): straight-line distance between the stations, the
  cargo's time factor. Planes are fast, so the time factor seldom bites.
- **Landing fee** per landing, by type (table above), in the running column, and on the
  line's cost. With the running cost per year it makes a 3 km hop lose money and a 20 km hop
  earn well (worked figures in 4.7).
- Ratings: the station's rating for passengers and mail uses the aircraft's speed and age as
  for trains; air speeds give the full speed term.

### 4.6 Hangar, buying, selling

Each layout has a hangar. `cmd::buy_aircraft(line, station)` buys one of the line's type into
the hangar of that station's airport (the station must be a stop of the line, the type must fit
every airport of the line: `Err::RunwayTooShort` names the first that does not). It costs the
price, appears in the hangar and waits there for a stand. Selling (`cmd::sell_aircraft`): only
in a hangar or at a stand; sent there first otherwise (`cmd::send_aircraft_to_hangar`). An
aircraft whose line is deleted lands at its next airport and goes to the hangar.

No breakdowns and no servicing tonight (spec 10's wear applies to its value and running cost
only).

### 4.7 Worked figures (base prices)

(Prices were lowered to the railway's scale when the code landed: a 1960s train set costs about
50,000. The fee is roughly what two kilometres of a full load pays, so the first two kilometres of
every flight earn nothing. Measured in `core/tests/test_air.cpp`: three twins on a 4.3 km line
between small towns, 33 game minutes: 14 take-offs, 11 landings, income 11,000, fees 5,000.)

A jet (110 seats, 120 bags) on a 20 km line, full both ways: about 110 x 20.25 km x 12 +
120 x 20.25 x 16 = 65,600 a flight at full time factor; flight about 3.5 minutes stand to stand
including taxi and holding margins, so about 14 flights a game year (20 minutes): 920,000 a
year against 90,000 running and 12,600 in fees. The same jet on a 3 km hop: 9,600 a flight
gross, 40 flights a year, 36,000 in fees: still positive full, but the towns at 3 km rarely fill
it, and a train does it for a fraction. A biplane on a 6 km hop: 4 x 6.25 x 12 + 10 x 6.25 x 16 =
1,300 a flight, about 30 flights a year: 39,000 against 1,800 + 1,200: a real business in 1925.
Core 3 balances these with the autopilot; these are the starting numbers.

### 4.8 What is simplified tonight

- Fixed layouts only (no freeform runways and taxiways); one runway per airport.
- No crashes, no breakdowns, no servicing visits, no helicopters.
- Noise is checked only when building.
- High-value freight by air: later (the hold is mail only).

## 5. Map scale (4,096 tiles)

Aircraft need room: a jet climbs out over 3.6 km and comes in over 5.4 km. The core runs maps up
to **4,096 x 4,096 tiles (32.8 km)**:

- `kMaxMapSize` is 4,096. Tile and corner storage stays chunked (32 x 32), copy-on-write.
- Memory, generator time, tick cost and save size are measured and reported in `docs/core/api.md`
  21.5, with the big county preset `county --size 4096`.

## 6. Open questions

1. A second, parallel runway for the international airport (one for landings, one for take-offs).
2. Freeform airports: lay runways, taxiways and stands as parts, the way stations are built.
3. Noise reserves in town plans; quiet aircraft shrinking the footprint.
4. Helicopters and heliports on roofs in the 2000s.
