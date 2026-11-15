# Mechanics specifications

These are the documents the simulation (`core/`) is implemented from. Each one studies how
OpenTTD handles a mechanic, then specifies **our** version in our own words, units and
constants. They keep the design of this game its own (the plan):

- Implement from section 4 ("Our design") of a spec. Never from the OpenTTD source.
- Section 2 of each spec describes OpenTTD's behaviour so that design choices can be judged.
  It names files and functions so a reader can verify the description. It contains no code and
  no data tables, and nothing in it is a constant of our game.
- Every constant in section 4 is ours, chosen for our scale, and is a starting value for
  balance simulations and play-tests. Constants live in balance data under `content/`, not in
  code.

Reference studied: OpenTTD master as cloned on 2026-11-12 at
`../_reference/OpenTTD` (outside this repository).

## The specs

| # | Spec | One line | Status |
|---|---|---|---|
| 01 | [Tiles and terrain](01-tiles-and-terrain.md) | Heights at grid points in 1 m levels, a stored per-tile formation instead of foundations, decks and bores for out-of-reach ground, water that never creeps, terraforming | Draft 1 |
| 02 | [Track and building](02-track-and-building.md) | Six pieces per tile joined at edge midpoints, no 90-degree turns, bridges and tunnels as ordinary track on their own layer, one all-or-nothing drag with ghost and price, undo by tier | Draft 1 |
| 03 | [Train movement](03-train-movement.md) | True-scale speeds, force model with a dynamics scale, gradient felt per vehicle, curve limits from bend spacing, real braking curves, run-round instead of flip | Draft 1 |
| 04 | [Path signals](04-path-signals.md) | One signal, movement authority to the next place the whole train fits, head-on rule, first come first served, deadlocks detected and explained, no collisions | Draft 1 |
| 05 | [Pathfinding](05-pathfinding.md) | A* on directed pieces, one cost table, traffic terms within a horizon, platform choice by cost, lost trains stand still and say what is missing | Draft 1 |
| 06 | [Stations and ratings](06-stations-and-ratings.md) | Parts with reach and comfort, acceptance points, a station collects only what its lines carry, a four-factor rating that names its weakest factor, deterministic losses | Draft 1 |
| 07 | [Cargo payment](07-cargo-payment.md) | Units x straight-line distance x one-slope time factor x rate, a boarding distance for short hops, transfer income shared by leg, subsidies, equal inflation plus a capped per-tier squeeze | Draft 1 |
| 08 | [Town growth](08-town-growth.md) | A fixed street plan per town, growth budget from the share of passengers and mail carried and from wants, renewal with the era, decline on harder tiers, a council opinion with a visible log | Draft 1 |
| 09 | [Industries](09-industries.md) | Levels that follow the share carried by rule, rare named events, recipes with capacity, farm fields that count, closure with a year's warning, new industries, recessions by tier | Draft 1 |
| 10 | [Vehicle life cycle](10-vehicles-lifecycle.md) | Models with jittered introduction and a prototype offer, buying a train for a line, age that costs on every tier, wear and limps from Medium up, one-sentence renewal and replacement policies | Draft 1 |
| 11 | [Orders and lines](11-orders-and-lines.md) | A line owns stops, a consist and vehicles; automatic load and wait rules; no implicit stops; self-spacing; conditions as sentences; how every OpenTTD order maps | Draft 1 |
| 12 | [Company finance](12-company-finance.md) | Start with cash and no debt, borrowing offered when needed, a loan limit that grows with the company, linear upkeep, every figure traceable to a line, six answers to running out of money | Draft 1 |
| 13 | [Commands and multiplayer](13-commands-and-multiplayer.md) | Commands planned then applied (estimate equals charge), a fixed tick order, keyed randomness with no stream, per-subsystem state hashes, saves and replays that reproduce exactly, lockstep outline | Draft 1 |
| 14 | [Road vehicles](14-road-vehicles.md) | Road arms and lanes, following distances, junction boxes with first-come priority, passing only on one-way roads, roadside stops and yards, trams, no crashes | Draft 1 |
| 15 | [Destinations and transfers](15-destinations-and-transfers.md) | Gravity demand between places, routes over rides of every mode, changes at stations, each leg paid at once, demand overlay, waiting by next stop | Built (night 3) |
| 18 | [Aircraft and airports](18-aircraft-and-airports.md) | Fixed airport layouts as station parts, a noise footprint towns judge, six aircraft from biplane to 2040s, an integer flight profile with wind, runway occupancy and holding, landing fees; maps to 4,096 tiles | Draft 1 |

M2 ("First Haul") needs 01 to 08, and the parts of 10, 11, 12 and 13 that each spec's
status line names. All 14 are first drafts: complete enough to implement from, with the
numbers still to be tuned by balance simulation and play-test. Each ends with its open
questions.

`docs/core/` did not exist when these were written. Where the core chooses a different
representation (coordinate names, unit of speed, how a position is stored), the core wins
and the spec's numbers are converted. Where it chooses a different rule or constant, the
difference is listed below until one side is changed.

## Differences from `core/` as first committed (checked 2026-11-12)

The first core (built for the M1 diorama) already agrees with these specs on the grid, the
six pieces, the three layers, the 45-degree rule, piece conflicts, a 4-level slope limit,
the force model and the braking curve. These points differ and need a decision or a change:

| Topic | Core today | Spec | What to do |
|---|---|---|---|
| Economy month | 1,800 ticks (30 "days" of 60 ticks) | 3,000 ticks, so that an economy year equals the default calendar year (README, Time) | One decision for the whole project. Every "per month" rate in specs 06 to 12 assumes 3,000. |
| Track on uneven ground | Track needs level land or an exact one-level ramp; bridges and tunnels are separate commands with an explicit level | A stored formation with 3 m of fill and 6 m of cut, structures chosen by arithmetic (spec 01 4.3, 4.4; spec 02 4.4) | Core to adopt for M2. It is what makes drag-building over rolling 1 m terrain possible. |
| Curve speed | Limit from spacing, capped at 64 m of spacing: no bend is ever faster than about 72 km/h; junctions and track ends also count as spacing | Capped at 512 m; a lone bend is free; only bends count (spec 03 4.5) | Core's numbers suit the diorama. The spec's range is needed once trains exceed 70 km/h. |
| Dynamics | Real-scale acceleration; gradient from head-to-tail height difference at 0.16 of the drawn slope; braking planned at 85 % | A dynamics scale of 4; gradient per vehicle at a per-tier physical value; braking curve followed exactly (spec 03 4.3, 4.6) | Tune together on the diorama, then fix in spec 03. |
| Distance along a route | Measured along the smooth centre line (fillets shorten it) | Logical piece lengths; smoothing left to the renderer (spec 03 4.2) | Keep the core's. Spec 03's lengths then mean centre-line lengths; pathfinding cost keeps logical lengths. |
| Maximum height | 60 levels | 255 | Raise when maps need it. |
| Randomness | One stream generator, plus a stateless hash for variants | Keyed draws only, no stream (spec 13 4.6) | Switch before any gameplay rule draws. |
| Command results | One error per command; validate and execute as two calls | A plan that execution applies; every problem reported (spec 13 4.3) | Needed for the ghost preview of spec 02. |
| Speed unit | Q16.16 mm per tick | mm/s with accumulators | Representation only. Spec 03's exact force figures hold; its tolerant ranges were written to survive this. |

## Conventions used in every spec

**Space.** One tile is 8,000 mm square. One height level is 1,000 mm. Lengths and positions
are integers in millimetres. `x` grows east, `y` grows north. The world is at true scale:
a 16 m coach is two tiles long.

**Time.** The simulation advances in **ticks**, 30 per second at normal speed. Fast-forward
runs more ticks per real second; nothing in the rules changes. "Seconds" in a spec always
means 30 ticks.

- **Economy time** drives everything that earns or costs: production, ratings, payment,
  interest, wear. An **economy month** is 3,000 ticks (100 seconds). An **economy year** is
  12 economy months: 36,000 ticks (20 minutes).
- **Calendar time** drives the date, the season, the era and what is available to buy. Its
  pace is a setting, `calendar_ticks_per_year`, default 36,000, so that by default a calendar
  year and an economy year are the same thing and every screen can simply say "month" and
  "year". At other settings the calendar runs faster or slower over the same economy; where
  that matters, the spec says which clock a rule uses.

**Speed, mass, force.** Speed is an integer in mm/s (1 km/h is 278 mm/s, rounded). Mass in
kg, force in newtons, power in watts, all integers. The world is true scale, so a speed shown
to the player as 60 km/h moves 16,667 mm per second.

**Money.** A 64-bit integer count of the currency unit, written ¤. There are no fractions of a
¤. Prices given in specs are base prices in the money of the starting era, before the
difficulty factor and inflation (spec 12).

**Arithmetic.** Integers and fixed point only. Division truncates toward zero unless a spec
says otherwise. Where a formula needs a fraction it is written as a ratio of integers or in
per-mille (‰) or basis points. Percentages shown to players are computed from the integers.

**Randomness.** Every random draw comes from the simulation's own generator and is named in
the spec that makes it ("draw a number 0 to 99"). A command's validation never draws.

**Order.** Whenever a rule iterates over several things (neighbours, vehicles, stations), the
spec gives the order. If it does not, the order is ascending id.

**Difficulty tiers.** Sandbox, Cozy, Easy, Medium, Hard, Godlike. A spec lists what varies by
tier in its section 4; everything else is the same on all tiers.

**"Why?".** Every refusal and every low score has a reason code with the numbers behind it.
Specs list the codes, the plain sentence the inspector shows, and the one-click fix it offers.
The sentence is presentation; the code and its numbers are simulation output.

## Glossary

| Term | Meaning |
|---|---|
| Tile | One 8 m square of the map grid. |
| Vertex | A grid point; a tile corner. Terrain height lives here. |
| Level | One metre of height. |
| Edge, node | A tile has four edges. The midpoint of an edge is a node, the only place where track or road passes from one tile to the next. |
| Relief | Highest minus lowest vertex of a tile. |
| Formation | The prepared build surface of a tile: flat at a level, or inclined by one level along an axis. Our replacement for OpenTTD's foundations. |
| Fill, cut | Formation above, or below, the natural ground at a vertex. |
| Earthworks volume | Sum of fill and cut over a tile's four vertices, in corner-levels. |
| Deck | A bridge or viaduct layer over a tile. |
| Bore | A tunnel layer under a tile. |
| Bank | A tile that is partly under water. |
| Economy month, economy year | 3,000 and 36,000 ticks of simulation, whatever the calendar says. |
| ¤ | The currency unit. |
| Piece | One of the six track pieces a tile can hold; with a direction of travel, a directed piece (spec 02). |
| Conflict | Two pieces of a tile that share a node or cross; they can never be used by two trains at once. |
| Turnout, diamond, end | Two pieces sharing a node; the crossing of the two straights; a piece end with nothing connected. |
| Bend | A node where a route changes heading by 45 degrees. Curve speed depends on the distance between bends (spec 03). |
| Dynamics scale | The single factor by which accelerations are larger than real ones (spec 03). |
| Movement authority | The track a train has reserved ahead of it, ending where it could stand (spec 04). |
| Stopping place | A place an authority may end: a signal the train fits at, a platform stop, a depot entry, a line end. |
| Fit | A train fits a stopping place when it stands clear of every junction and crossing behind it. |
| Dispatcher | The per-tick step that extends movement authorities, first come first served. |
| Cost millimetre | The pathfinder's unit: one millimetre of plain level track at the vehicle's top speed (spec 05). |
| Station part, reach, catchment | What a station is built from; how far a part collects and delivers; the union of the parts' reach (spec 06). |
| Acceptance points | What a building contributes toward a station accepting a cargo; 100 are needed. |
| Comfort | The amount of a cargo that can wait at a station without loss. |
| Rating | 0 to 1,000 per station and cargo: service exists, frequency, room, vehicle (spec 06). |
| Batch | A quantity of one cargo with its origin, transit time and leg list. |
| Transit time | Ticks a batch has spent on board vehicles. Waiting in stations does not count. |
| Squeeze | The per-tier rate at which payment falls behind prices, with a cap (spec 07). |
| Street plan | The fixed irregular grid along which a town will build its roads (spec 08). |
| Service (of a town) | The per-mille figure that drives growth: share of passengers and mail carried, wants met. |
| Want | A cargo a town asks for, with a monthly amount. |
| Opinion | A town council's view of a company, 0 to 1,000. |
| Level (of an industry) | Its production per economy month; it follows the share carried (spec 09). |
| Wear | 0 to 1,000 per engine; removed by servicing; drives breakdowns on Medium and above (spec 10). |
| Line | A named list of stops with a consist and vehicles; the unit of service (spec 11). |
| Consist | The ordered list of vehicle models a line's trains are built to. |
| Spacing | The rule that holds a line's vehicles apart at its timing point. |
| Distress | Negative cash with no credit left (spec 12). |
| Plan (of a command) | The complete list of changes and costs produced by validating a command; execution applies it (spec 13). |
| State hash | The per-subsystem checksum of the world state, computed every second. |
| Arm, lane, movement, box | A road tile's link to an edge; one direction of travel on it; a path through a tile; a junction or level crossing that is entered only when it can be cleared (spec 14). |
