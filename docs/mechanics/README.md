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
| 14 | Road vehicles | Road pieces, stops, queuing, overtaking, level crossings, trams | Planned |

M2 ("First Haul") needs 01 to 08.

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
