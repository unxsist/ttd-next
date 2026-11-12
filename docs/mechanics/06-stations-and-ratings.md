# 06. Stations and ratings

Status: draft 1, ready to implement for M2 (rail parts; road stops are in spec 14). Loading
rules at the platform are in spec 11. What a delivery pays is in spec 07.

## 1. Purpose

A station is where the network meets the world: it gathers what the buildings around it
produce, hands it to vehicles, and delivers what the buildings around it want. Its **rating**,
one per cargo, says how good the service is, and decides how much of the local production the
company actually gets. It serves **growing the business** (better service, more cargo) and
**connecting everything** (catchments are what make a second station, a feeder bus or a
branch line worth building). It is also one of the two places where the player most often
asks "why?".

## 2. How OpenTTD does it

Sources read: `src/station_cmd.cpp` (`UpdateStationRating`, `UpdateStationAcceptance`,
`GetAcceptanceAroundTiles`, `MoveGoodsToStation`, `UpdateStationWaiting`,
`CanMoveGoodsToStation`, `CmdBuildRailStation`, the station tile loop), `src/station_type.h`,
`src/station_base.h` (`GoodsEntry`), `src/cargopacket.cpp`, `src/economy.cpp`
(the loading part of `LoadUnloadVehicle`, for what resets the rating clocks).

**Parts.** A station is a collection of facilities belonging to one company: rail platforms,
bus stops, lorry stops, a dock, an airport. Rail platforms are built as a rectangle of
parallel tracks of chosen length and count, on flat or foundation-levelled ground, all tiles
along one axis; a station tile holds one straight track and nothing else. New parts built
next to an existing station join it; parts further away can be joined explicitly as long as
the whole station stays inside a maximum spread. The station is named after its town and
position.

**Catchment.** Each part reaches a fixed number of tiles beyond itself, depending on kind
(road stops least, rail more, docks and airports most; an option makes all the same). The
station's catchment is the union of the tiles reached by its parts.

**Acceptance.** Every tile says how strongly it accepts each cargo, in eighths: houses accept
passengers, mail, goods and food to different degrees by house type; industry tiles accept
the industry's inputs. The station sums the eighths over its catchment and accepts a cargo
when the sum reaches eight. One industry tile is enough; one small house is not. The sums are
refreshed periodically.

**Supply.** When a house generates passengers or mail, or an industry produces, the producer
looks for stations whose catchment covers it. A station takes part only if it has a facility
suitable for that cargo, and (default setting) only once some vehicle has tried to load that
cargo there. With one such station, the amount handed over is the amount produced times the
station's rating as a fraction. With several, the total handed over is the amount times the
best rating among them, divided first between companies in proportion to each company's best
rating and then, inside a company, between its stations in proportion to their ratings.
Fractions of a unit are carried per station and cargo.

**Waiting cargo.** Cargo waits in packets that remember where they came from, how long they
have travelled, and any transfer credit (spec 07). Time waiting in a station does not count
as travel time.

**The rating.** Each station keeps, per cargo: a rating on a 0 to 255 scale, the time since a
vehicle last picked any up, the top speed and the age of the last vehicle that did, and the
amount waiting. Every two and a half days the game computes a target and moves the rating
toward it by at most two points:

- a stepped bonus for how recently cargo was picked up, worth about half the scale at its
  best (very recent) and nothing after roughly seven weeks; for ships the clock counts at a
  quarter speed;
- a small bonus for the top speed of the last vehicle above a threshold (it is the model's
  top speed, not how fast it actually ran);
- a term for cargo waiting: a penalty of about a third of the scale when a great deal is
  waiting, turning into a modest bonus when very little is;
- a small bonus when the last vehicle was nearly new;
- a bonus if the company has a statue in the town.

A new rating starts at about two thirds. While a vehicle is loading the pick-up clock is held
at zero, so a station that always has a vehicle at the platform scores the full bonus.

**Losses.** At each update, a low rating makes some waiting cargo vanish at random, more
when much is waiting. Above a few thousand units the pile is trimmed progressively and has
a hard ceiling. If nothing has been picked up for a very long time the station stops
handling that cargo altogether and its pile is cleared.

**Quirks.**

- The speed bonus rewards the vehicle's brochure speed. A fast engine crawling up a hill
  still pleases the customers.
- "Keep a train loading at all times" is the standard way to hold a high rating, and feeder
  lines are built around it.
- Catchment is counted from every platform tile, so a long empty platform is also a wide
  catchment.
- The player sees a percentage and nothing about why it is what it is.
- Trains longer than the platform still load every wagon, only slower.

## 3. What we keep, what we change, and why

| Keep | Why |
|---|---|
| Stations as a set of parts sharing one cargo store, with a catchment that is the union of the parts' reach | Familiar, flexible, and it makes feeders worthwhile. |
| A threshold of acceptance (one house is not a market) | Stops trivial deliveries. |
| A rating per cargo that moves slowly toward a target built from a few service factors, and scales the cargo the station receives | It is the core loop: serve better, get more. |
| Holding the pick-up clock while a vehicle is loading | Long-time players rely on it and it is easy to explain: someone is always being served. |
| Waiting at a station is not travel time | Rating punishes slow pick-up; payment punishes slow travel (spec 07). One cause, one effect. |

| Change | Why |
|---|---|
| The rating is four named factors that add up to the whole scale, and each is reported | "Why?" on everything: a low rating always names its weakest factor and the fix. |
| Speed is judged against what the year expects, and the vehicle's age against its own life | The same train should not rate the same in 1905 and 1975. It also feeds "the urge to replace the fleet". |
| A station only collects a cargo that one of its lines carries | Lines-first makes this natural. No piles of coal at a passenger halt, and "nothing is collected here" has a one-line reason. |
| Losses are deterministic and tied to a visible comfort level of the station | No hidden dice. Platform crowds and cargo piles (plan: "the world is the interface") can show the real numbers. |
| Station buildings and goods sheds do something: they raise comfort and, for passengers, the rating | A reason to build a proper station, and something to grow as the town grows. |
| Only vehicles standing at the platform exchange cargo | It is what the player sees. The fix (longer platform, shorter train) is offered. |
| Rating floors on the gentle tiers | Cozy must never spiral. |

## 4. Our design

### 4.1 Stations and parts

A **station** has an owner, a name, a home town (the town nearest its first part) and a set of
**parts**. Every part occupies tiles and belongs to exactly one station.

| Part | Footprint | What it does |
|---|---|---|
| Platform tile | 1 tile: a flat formation with exactly one straight piece, flagged platform | Trains exchange cargo here. Reach 12. Comfort +20. |
| Station building, small / medium / large | 1x1, 1x2, 2x3 tiles, edge-adjacent to a platform tile of the station | Passenger and mail comfort +150 / +400 / +1,000. Passenger amenity 30 / 50 / 70. Reach 12. |
| Goods shed | 1x2 tiles, edge-adjacent to a platform tile | Freight comfort +300. Reach 12. |
| Road stops | spec 14 | Reach 8. |

Rules:

- A **platform** is a maximal run of platform tiles of one station connected end to end
  along one axis. Its length is 8,000 mm per tile. Platforms are numbered within the station
  in the order of the lowest tile coordinate.
- Building: `BuildStationPart(kind, tiles, axis, station or new)`. Platform tiles may be
  placed on empty ground (the track is built too) or over existing plain straight track of
  the company. All spec 01 and spec 02 checks apply. A part edge-adjacent to an existing
  station of the same owner joins it unless the command names another; a part may join a
  named station that is not adjacent if the station's bounding box stays within
  `STATION_SPREAD = 64` tiles on each side.
- Prices: platform tile ¤400 plus the piece; buildings ¤2,000 / ¤6,000 / ¤18,000; goods shed
  ¤3,500.
- Removing a part: refused for a platform tile a train occupies or has reserved. The track
  stays unless the player removes that too. When the last part goes, the station and its
  waiting cargo are gone (undo restores both).
- **Reach** is in tiles, measured as the larger of the east-west and north-south distance.
  The station's **catchment** is every tile within a part's reach of any tile of that part.

### 4.2 What a station accepts

Every building has **acceptance points** per cargo (content data): an industry that consumes
a cargo has 100 for it; houses have small values for passengers, mail and goods according to
their kind (typical: cottage 8 passengers, 4 mail; shop row 20 passengers, 10 mail, 25
goods). A building counts once, with its full points, if any of its tiles is in the
catchment.

A station **accepts** a cargo when the points of the buildings in its catchment sum to
`ACCEPT_MIN = 100` or more. So any consuming industry in reach is enough, and passengers need
roughly a dozen houses.

Acceptance is recomputed in the same tick as any change to a part of the station or to a
building in or entering its catchment.

**Who receives a delivery.** When accepted cargo is unloaded: if industries in the catchment
consume it, the one whose nearest tile is closest to the station's first-built part gets all
of it (ties: lower id); otherwise it goes to the houses, and is credited to the town that
owns the most acceptance points for that cargo in the catchment (ties: the home town).

### 4.3 The stop point

Where a train's head stops at a platform, for a train entering in a given direction:

- **Far end** (default): `SIGNAL_MARGIN` (1,500 mm) before the platform's last node.
- **Middle** and **near end** are options on a line's stop (spec 11): the train is centred
  on the platform, or its tail is just inside.
- A train longer than the platform always uses the far end.

A vehicle **is at the platform** when its midpoint lies on a platform piece of the station.
Only such vehicles load and unload (spec 11).

### 4.4 What a station collects

A station **serves** cargo `C` when at least one line (spec 11) has a stop at the station
where loading `C` is allowed and has at least one vehicle with capacity for `C`. The pair
(station, cargo) becomes **active** the first time such a vehicle arrives at the station,
and stops being active `LAPSE = 36,000` ticks (one economy year) after it stops being served;
its waiting cargo is then discarded.

When a producer (an industry's output step, spec 09; a house's passengers or mail, spec 08)
has `amount` of `C` to offer:

1. Candidates: stations whose catchment contains a tile of the producer, with (station, `C`)
   active, having a part that handles the cargo's class (platforms handle everything; bus
   stops passengers; lorry stops freight and mail).
2. No candidates: the cargo is lost (and counted as produced but not transported).
3. Otherwise `moved = amount x best / 1000`, where `best` is the highest rating among the
   candidates. `moved` is divided among the candidates in proportion to their ratings; each
   share is truncated, and the units left over go one each to candidates in order of rating
   (highest first, then lower id). Sub-unit remainders of `amount x best` are carried per
   producer and cargo, so nothing is lost to rounding over time.

(With rival companies, M5, the same formula applies across companies. It is simpler than
OpenTTD's two-stage split and gives nearly the same shares.)

### 4.5 Waiting cargo

Per (station, cargo) the station holds **batches**: origin station, origin tile, amount,
transit time so far in ticks (it grows only on board vehicles), and transfer credit (spec
07). Cargo from a producer enters as a batch with this station as origin and zero transit
time; batches with the same origin whose transit times fall in the same second are merged.
Vehicles take the batch with the longest transit time first, then the oldest arrival.

**Comfort.** `S` for (station, cargo) is `COMFORT_BASE = 100` plus the comfort of every part
that applies to the cargo's class (4.1). It is the amount that can wait without anyone
minding.

**Losses**, applied at each rating update, in whole units:

```
over  = max(0, waiting - 2 * S)
loss  = ceil(over / 8)                      people give up, goods spoil in the open
      + (rating < 300 ? waiting / 64 : 0)   a badly served station loses custom
```

Lost cargo is removed from the batches with the shortest transit time first (the newest
arrivals leave first) and is counted in the station's statistics.

### 4.6 The rating

A rating is an integer 0 to 1,000 (shown as a percentage). Every active (station, cargo) has
one. It starts at `RATING_START` (4.8). It is updated every `RATING_PERIOD = 150` ticks; the
station with id `i` updates in ticks where `(tick + 7 i) mod 150 = 0`.

Inputs kept per (station, cargo):

- `since`: ticks since a vehicle last loaded at least one unit of this cargo here. It is
  held at 0 during every tick in which a vehicle that can load this cargo is at the platform
  with loading allowed.
- `last_speed`, `last_age_‰`: top speed of the last vehicle that loaded this cargo (for a
  train, its `VMAX`), and how far through its model life its oldest cargo-carrying vehicle
  for this cargo was (0 new, 1000 at the end of its design life; spec 10).
- `waiting`: units waiting now.

Per cargo, content data gives `patience` in ticks (passengers 1,500; mail 3,000; perishable
food 3,000; goods 4,500; bulk freight 6,000).

The **target** is the sum of four factors plus bonuses, capped at 1,000:

| Factor | Points | Rule |
|---|---|---|
| Service exists | 200 | Always. |
| Frequency | 0 to 400 | 400 when `since <= patience / 4`; falling in a straight line to 0 at `since >= 2 x patience`. |
| Room | 0 to 250 | 250 when `waiting <= S / 2`; falling in a straight line to 0 at `waiting >= 2 x S`. |
| Vehicle | 0 to 150 | Speed part, 0 to 100: `100 x clamp(2 x last_speed - expected, 0, 1.5 x expected) / (1.5 x expected)`, where `expected` is the year's expected speed (below). Newness part, 0 to 50: `50 x (1000 - last_age_‰) / 750`, capped at 50, floor 0. |
| Amenity | passengers only | The amenity of the station's largest building (4.1). |
| Goodwill | 0 to 100 | From the home town (spec 08: statue, advertising). |

`expected` speed by calendar year, interpolated in a straight line between the points
(balance data): 1850: 40 km/h; 1900: 70; 1950: 110; 2000: 150; 2050: 200. The speed part is
0 at half the expected speed, 66 at exactly the expected speed, and 100 at one and a
quarter times it. Divisions truncate.

Then

```
target = max(target, RATING_FLOOR)                                (4.8)
rating = rating + clamp(target - rating, -RATING_STEP, +RATING_STEP)      RATING_STEP = 8
```

So a rating crosses the whole scale in about ten minutes of play, half an economy year. It
is slow on purpose: a service has to be kept up, and one late train is not a disaster.

**Feedback.** The rating scales what the station receives (4.4). It is also what towns and
industries look at: spec 08 uses the passenger and mail ratings, spec 09 the share of
production transported.

### 4.7 "Why?" sentences

The inspector shows the four factors as bars and one sentence for the factor that has lost
the most points, when the rating or its target is below 600.

| Code | Sentence | One-click fix |
|---|---|---|
| `rare_pickup` | "{Cargo} is picked up here about every {t}. It needs a pick-up at least every {p} to stay happy." | "Add a train to {line}" (spec 11), or "Let trains wait here to fill up". |
| `crowded` | "{n} {units} are waiting. This station is comfortable up to {S}." | "Add a {goods shed / station building} (¤{n})" and "Add capacity to {line}". |
| `spoiling` | "{n} {units} were lost here last month because too much was waiting." | as `crowded` |
| `slow_vehicle` | "The {model} does {v} km/h. In {year} customers expect about {e}." | "Replace with {model} (¤{n})" when a faster one exists. |
| `old_vehicle` | "The {model}s on {line} are {n} years old and worn." | "Renew them (¤{n})" (spec 10). |
| `not_served` | "Nothing collects {cargo} here: no line that calls at this station carries it." | "Start a {cargo} line from here". |
| `not_accepted` | "{Station} does not accept {cargo}: the buildings in reach want {points} of the 100 needed." | "Show the catchment". For houses: "A station building closer to the town centre would reach more houses." |
| `no_producer` | "Nothing in reach produces {cargo}." | "Show the catchment". |
| `beyond_platform` | "{n} wagons of {train} stop beyond the platform and cannot load." | "Extend the platform by {k} tiles (¤{n})" or "Shorten the train". |
| `shared` | "{Other station} also serves {producer} and takes {x} % of its {cargo}." | Information only. |

While placing a station part, the ghost shows the catchment, the cargoes that would be
accepted with their points, and the producers in reach.

### 4.8 Constants and difficulty

| | Sandbox | Cozy | Easy | Medium | Hard | Godlike |
|---|---|---|---|---|---|---|
| `RATING_START` | 800 | 700 | 650 | 600 | 550 | 500 |
| `RATING_FLOOR` (minimum target) | 600 | 400 | 250 | 100 | 50 | 0 |
| Losses (4.5) | off | half (rounded down) | on | on | on | on |

Everything else (`RATING_PERIOD`, `RATING_STEP`, factor sizes, `ACCEPT_MIN`, reaches,
comforts, `STATION_SPREAD`, `LAPSE`) is the same on all tiers.

Reasoning for the reaches: our tiles are about a third of the size OpenTTD's are relative to
buildings and trains, so a reach of 12 tiles covers about what its rail stations cover. A
village fits inside one station's catchment; a town does not, which is what makes a second
station or a bus feeder worth building.

## 5. Test cases

1. **Catchment.** A single platform of 10 tiles along the x axis reaches a 34 x 25 tile
   rectangle. Adding a small station building against it extends the rectangle by the
   building's own reach where that goes further.
2. **Acceptance threshold.** Eleven cottages (8 points each) in reach: passengers not
   accepted (88). A twelfth enters the catchment (a new house is built): accepted from that
   tick. A power station with one tile in reach: coal accepted.
3. **Not served.** A station next to a coal mine with only a passenger line calling: no coal
   ever waits there; the mine's coal is counted as not transported; the inspector reports
   `not_served`.
4. **Activation.** The first coal train arrives at tick `t`: coal is active from `t` with
   rating `RATING_START`; the mine's next production step sends `amount x rating / 1000`.
5. **Steady good service.** `since` held under `patience / 4`, `waiting` under `S / 2`,
   vehicle at expected speed and new, no building, coal: target = 200 + 400 + 250 + 66 + 50
   = 966. From 600 the rating reaches 966 after 46 updates (6,900 ticks, 3 min 50 s).
6. **Neglect.** No pick-up for `2 x patience` with `waiting >= 2 x S` and an old slow
   vehicle: target = 200, raised to the tier's floor if higher. On Medium the rating falls 8
   per update to 200.
7. **Frequency line.** Passengers, `patience` 1,500: `since` = 375 gives 400; 1,687 gives
   200; 3,000 gives 0.
8. **Speed part.** In 1900 (`expected` 70 km/h): a 35 km/h vehicle scores 0, 70 km/h scores
   66, 87.5 km/h and above scores 100.
9. **Two stations, one producer.** Ratings 800 and 400, production step of 30 units: moved
   = 24; shares 16 and 8.
10. **Rounding is conserved.** A producer offering 1 unit per step to a station rated 500
    delivers exactly 50 units over 100 steps.
11. **Losses.** `S` = 120, `waiting` = 400, rating 500: over = 160, loss = 20. With rating
    250: loss = 20 + 6 = 26. On Cozy: 10 and 13.
12. **Loading holds the clock.** A train that stands loading coal for 4,000 ticks keeps
    `since` at 0 for those ticks; the frequency factor stays 400.
13. **Beyond the platform.** A train of ten 12 m wagons at an 80 m platform, far-end stop:
    the wagons whose midpoints are within 80 m of the stop point load; the rest report
    `beyond_platform`.
14. **Delivery target.** A station with a mill and houses in reach receives grain: the mill
    gets all of it. Two mills in reach: the nearer.
15. **Lapse.** A line is deleted. The station keeps its waiting cargo and rating for 36,000
    ticks, then both are cleared; if a new line starts serving the cargo within that time
    nothing is lost.
16. **Staggered updates.** With stations 0 to 149, every tick updates exactly one station's
    ratings (7 and 150 share no factor).

## 6. Open questions

1. **Cargo with destinations.** Here cargo has no destination: passengers board the first
   train. The plan lists destination-aware cargo as "later". It changes waiting cargo,
   ratings and line design, so it should be decided before M3 freezes the cargo web.
2. **Should wagons beyond the platform load slowly instead of not at all?** Not at all is clearer
   and matches what is drawn.
3. **Amenity and comfort numbers** depend on what the art set offers as station buildings.
4. **Catchment from every platform tile** keeps the long-platform trick. Counting reach
   only from buildings and platform ends would be stricter and arguably more natural; it
   would also surprise OpenTTD players. Left as is.
5. **Reaches** (12 and 8) need the first procedural towns to tune against.
