# 15. Destinations and transfers

Status: built and tested on the night of 2026-11-14 (`core/src/demand.cpp`,
`core/tests/test_demand.cpp`); the integration guide is `docs/core/api.md` section 19. New county
and region games use it; Hollowbrook and older saves keep the anywhere rule. It extends spec 06
(4.4 what a station collects, 4.5 waiting cargo) and replaces spec 07 4.4 (transfers and line
shares). Section 5's cases are tests, except 10 (measured instead: api.md 19.6).

## 1. Purpose

the player's decisions (PLAN, "Night 3"): **passengers go to destinations** (each town sends people
to particular places, bigger and nearer more), and **modes connect by transfers** (a bus or
lorry feeds a train at a shared station; each leg is paid its share). The player must be able to
see demand: a demand overlay (flows between places, served and unserved), the town window (top
destinations, carried and waiting) and the station window (waiting by destination and next stop,
with a Why? when they cannot get there).

What this gives the game:

- A reason to build a **network** rather than isolated lines: a feeder bus brings people from the
  far side of town to the train, a lorry brings coal from a pit the railway does not reach.
- A map that **asks for something**: the overlay shows where people want to go and nobody takes
  them.
- Transfers that **pay each leg** at once, so a feeder bus line shows money of its own.

What it must not do: make the first line poorer than today, make a feeder steal passengers from
the train it feeds, or cost more than the served part of the map per tick on a 4,096-tile county.

## 2. How OpenTTD does it

Sources read: `src/linkgraph/` (`linkgraph.h`, `linkgraphjob.cpp`, `demands.cpp`, `mcf.cpp`,
`flowmapper.cpp`, `linkgraphschedule.cpp`), `src/station_base.h` (`FlowStat`, `GoodsEntry`),
`src/cargopacket.cpp` (`StationCargoList`, `VehicleCargoList::Stage`), `src/economy.cpp`
(`CargoPayment::PayTransfer`), `src/station_gui.cpp` (the "via / to / from" views).

**The link graph.** Every vehicle that loads at one station and unloads at the next records a
*link* between them for each cargo, with the capacity that ran over it and how much of it was
used. One graph exists per cargo and per connected component. Links that see no vehicle for a
while time out.

**Demand.** A background job, run on a separate thread every few days of game time, gives each
pair of stations in a component a demand. In the *symmetric* mode, the demand from A to B is
proportional to the supply of both, and about as much is sent back; *asymmetric* sends supply
to acceptors without the return; *manual* is the classic "anywhere". Distance enters through a
setting that weakens far pairs. Only stations connected by the graph are considered: there is no
demand between places the player has not linked.

**Paths.** A multi-commodity-flow solver assigns each demand to paths through the graph, first
within capacity, then (second pass) beyond it, with the overloaded links costing more. The
result is a *flow* at every station: for each origin, the shares of cargo to send to each next
hop. Cargo arriving at a station is assigned a next hop by those shares.

**At the station.** Waiting cargo is kept per next hop. A vehicle loads cargo whose next hop is
the vehicle's next stop. On arrival, cargo whose next hop is elsewhere is transferred: it is put
down and given a new next hop. Cargo can be made to stay aboard when the vehicle goes on to the
right place.

**Payment.** A transfer credits the leg's share as a *virtual* payment (feeder share, a
percentage setting); the company receives money only at the final delivery, where the total is
paid and the earlier credits are subtracted from the delivering vehicle's profit (often making
it negative).

**What players see.** The station window lists waiting cargo by next hop, destination or origin.
A link graph overlay draws the links with their usage. There is no view of unmet demand: an
unserved pair has no demand at all.

**What works and what does not.** The networks feel alive and transfers are real. But the job
runs late (results arrive days after a change, on its own thread, which we cannot have in a
lockstep simulation), demand exists only between linked stations (nothing tells the player what
they are missing), the flow solver is heavy, and the feeder accounting confuses everyone (the
delivering train shows a loss).

## 3. What we keep, what we change, and why

| OpenTTD | Ours | Why |
|---|---|---|
| Demand between linked stations | Demand between **places** (towns, industries), computed whether linked or not, by a gravity rule | The overlay must show unserved demand; places are what the player thinks in |
| Supply split among linked destinations | **Each destination brings its own passengers**, up to a cap | A feeder or a new line must add traffic, never steal it from the line it feeds |
| Background job, flows solved for every pair | Shortest paths computed **on demand** from the line graph, deterministic, on the simulation thread, cost O(served stations) | Lockstep determinism; no thread; big maps |
| Links learnt from vehicles that ran | Links **from lines** (stops and the vehicles assigned) | Known the moment a line is set up; a new line works at once |
| Next hop = the vehicle's next stop | Next hop = **the station where it next gets off** (a change or the destination) | One rule that also lets people stay aboard through intermediate stops |
| Feeder share as a virtual credit | Each leg **paid in money at once**, the final delivery settles the rest | |
| Capacity by a flow solver | Capacity by a **penalty on links that were overloaded last month** | Enough to spill an overloaded link onto an alternative; cheap |
| Per-cargo graph | One graph per company, a link carries a cargo mask | Fewer structures; modes share it |

## 4. Our design

### 4.1 Places and the rule

A **place** is a town or an industry. Every packet of cargo knows the place it comes from and
the place it goes to. A world has a **demand rule** (state, saved):

- **Anywhere** (0): the slice-1 rule. Cargo goes to any station that accepts it. Old saves and
  Hollowbrook keep it, and play exactly as before (same state stream, same hashes).
- **Destinations** (1): this spec. New county games use it (`rules destinations` in the map).

Cargo with no reachable destination falls back to *anywhere* even under the destinations rule
(4.3), so a line to a station that does not accept the cargo behaves as it always did.

### 4.2 Attraction (the gravity rule)

The **attraction** of destination `U` for people from town `T` is

```
a(T, U) = size(U) x D0 / (d(T, U) + D0)
```

- `size(U)`: a town's population. For freight, an industry that takes the cargo has size
  `FREIGHT_SIZE = 1,000`; a town that takes it (shops, flour) has `FREIGHT_SIZE` too.
- `d(T, U)`: the straight distance in tiles between the two centres (the town's centre tile; an
  industry's footprint centre). For `U = T` (a trip within the town) `d = 8`.
- `D0 = 128` tiles (1 km). Attraction falls with distance, slowly: a city of 100,000 at 2,000
  tiles (16 km) still attracts as much as a town of 6,000 next door. Long lines (maglev, air)
  have something to carry.

The **share** a destination brings, per mille of what the town's houses offer:

```
s(T, U) = min(1000, a(T, U) x 1000 / A_REF)          A_REF = 400
```

A neighbouring town of 600 to 800 people 50 to 100 tiles away brings about a full share: a
first line between two such towns carries what slice 1 carried. A hamlet of 100 brings a fifth.

### 4.3 What a station collects (replaces 06 4.4's last step)

Houses and industries offer cargo to the best-rated station in reach exactly as before; the
rating is the share that comes. Under the destinations rule, the `n` whole units a station
receives from town `T` in one offer then go out as follows:

1. **Reachable destinations.** From the line graph (4.5), the stations this station can reach,
   with their costs. For each place `U`: its best target, the cheapest reachable station of the
   same company that belongs to `U` (a town's stations: those whose town is `U`; an industry's:
   those whose reach touches its footprint), accepts the cargo, and is not this station.
2. **Volume (passengers and mail).** `S = min(MAX_SHARE, sum over reachable U of s(T, U))`,
   `MAX_SHARE = 3,000`. The station receives `n x S / 1000` units, the thousandths carried
   per station and cargo. One destination of full share gives today's volume; a second one (a
   feeder to another town, a bus across the city) adds its own, up to three times.
   **Freight** keeps its volume: `n` units, split by attraction alone.
3. **Each unit's destination** is drawn among the reachable places in proportion to `s(T, U)`
   for people (each destination brings its own share, so adding one never takes people from
   another until the shares together pass `MAX_SHARE`; a trip within the town is one destination,
   not the whole town's weight) and to `a` for freight, by keyed randomness (seed, tick, station,
   origin, unit number): deterministic and independent of every other draw.
4. **Nothing reachable**: the units wait with destination *anywhere* (4.1) and board any vehicle.

The town's statistics (offered, carried) count `n`, before the volume factor, so that town
growth (spec 08) keeps its meaning.

### 4.4 Waiting cargo (extends 06 4.5)

Per station and cargo the station holds **packets**:

| Field | |
|---|---|
| `amount` | units |
| `from` | the place it comes from (a town or an industry) |
| `to` | the place it goes to, or *anywhere* |
| `target` | the station of `to` it is making for |
| `next` | the station where it next gets off: a change, or `target`; *any* for anywhere cargo; *none* when it cannot get there |
| `origin_station`, `origin_tile` | where its journey began (payment is measured from here) |
| `transit` | ticks spent aboard vehicles on earlier legs |
| `paid` | money already paid for it on earlier legs |
| `since` | the tick it began waiting here |

Cargo that arrives within `PACKET_WINDOW` (900 ticks) of a packet going the same way (same
`from`, `to`, `target`, `next` and origin) joins it: amounts and `paid` add, `transit` is averaged
by amount. So packets stay in the order they came, vehicles take the oldest first, and a busy
station holds a few dozen packets, not thousands. The station's `waiting` is the sum of its
packets. Losses (06 4.5) take the newest packets first, and those still at the start of their
journey before any who changed here (people halfway do not go home). Whoever has waited four times the
cargo's patience at one station (four months for passengers) gives up too (`GIVE_UP` = 4): a crowd
that a line cannot carry does not grow old on the platform.

### 4.5 The line graph and routing

**Links.** A line with at least two stops and at least one vehicle gives, for every ordered pair
of its stops `(i, j)`, `i != j`, a **ride** from station `i` to station `j`: board at `i`, stay
aboard through the stops between, get off at `j`. Lines of every mode (rail, road, water, air)
give rides the same way; a ride carries the cargoes of the line's consist. Rides of different
lines between the same two stations are one link, their frequencies added.

**Cost of a ride**, in ticks:

```
travel(i -> j) = sum over hops k between i and j of
                 ( dist(k) x DETOUR / (cruise) + DWELL )
cruise         = the consist's top speed x 3 / 4  (mm per tick)
DETOUR         = 5/4  (track and roads are longer than the straight line)
DWELL          = 450 ticks (15 s at a stop)
headway        = round trip of the line / vehicles on it
wait           = headway / 2         (for a link of several lines: 1 / (2 x sum of 1/headway))
cost           = travel + wait + BOARD + overload
BOARD          = 600 ticks: getting on costs something, so fewer changes win a tie
```

**Capacity.** A link's monthly capacity is the sum over its lines of
`vehicles x the consist's capacity for the cargo x 3,000 / round trip`. Every unit that boards
for a link is counted (state, per company, per link, this month and last). When last month's
count exceeds the capacity, `overload = travel x (count - capacity) / capacity`, at most
`3 x travel`. New packets then prefer an alternative where there is one: an overloaded link
spills. Packets already waiting keep their plan.

**Paths.** For a station, a shortest-path search (Dijkstra) over rides gives every reachable
station's cost and the first ride's end: the packet's `next`. Ties are broken by the lower
station id at each step, so the result is unique. The graph and the searches are derived data:
built from lines, vehicles, the stations' reference tiles and last month's link counts, cached,
and rebuilt when any of those changed. Nothing depends on when the cache was built.

Cost: building the graph is O(lines x stops^2 + vehicles); one search is O(R log R) for the R
rides of the company's network. Searches run when a station receives cargo or a packet changes,
cached per station until the graph changes. There is no per-tick work for unserved places.

### 4.6 Loading, staying aboard, changing

At a stop, for each vehicle (spec 11 4.4), in this order:

1. **Unloading.** For each packet aboard:
   - *Anywhere* cargo: as in slice 1 (unloaded where accepted, unless it boarded here).
   - Here is its `target`, or a station of `to` that accepts it (other than the one where its
     journey began): **final delivery** (4.7). The first delivery between two places is news
     (`FirstArrival`).
   - Here is its `next`, or its `next` is not a stop of this vehicle's line any more: it gets
     off and **changes**: paid its leg (4.7), a new `next` found from here (4.5), and it waits.
     If its `target` cannot be reached from here any more, the cheapest reachable station of
     `to` becomes its target; with none, `next` becomes *none* (it waits, and says so).
   - Otherwise it **stays aboard**.
2. **Loading.** Packets board in the order they wait (oldest first) when their `next` is a stop
   of this vehicle's line other than this station (or *any*), up to the handling rate and the
   room left. Each unit boarding counts on its link (4.5).

**Re-planning.** At each rating update (every `kRatingPeriod` ticks per station) packets whose
`next` can no longer be reached by a direct ride from this station, or whose `next` is *none*,
are planned again. A line removed or a bus taken off therefore re-routes the waiting crowd within
seconds; those who still cannot get there stay *none* and the station says why. They give up
and go home once they have waited so for longer than the cargo's patience (counted as lost). Freight
whose industry closes (or goes) makes for the most attractive place it can still reach that takes
it, or, with none, for anywhere that takes it.

### 4.7 Payment by leg (replaces 07 4.4)

`pay(from, to, transit)` is spec 07 4.1's payment for the straight distance from `from` to `to`
with time factor for `transit`.

- **A change** at station `X`: the leg's share is paid at once to the company, the line and the
  vehicle that carried it:
  ```
  leg = max(0, pay(origin_tile, X, transit) x LEG_SHARE / 1000 - paid)       LEG_SHARE = 750
  ```
  `paid += leg`. A feeder earns three quarters of the progress it made; a leg that takes cargo
  no nearer earns nothing.
- **Final delivery** at `X`: `max(0, pay(origin_tile, X, transit) - paid)`, paid to the
  delivering vehicle's company and line.
- **Single-leg journeys** pay exactly what slice 1 paid.

The company's money is about the whole journey's payment once (a detour can make the legs add
up to a little more; never less than the final leg alone). Events: `CargoTransferred` (the leg's
money) and `CargoDelivered` (the final payment).

### 4.8 Demand for the screen

Monthly, each town at its own tick (as town growth, spec 08), and each industry likewise:

- **Potential**: its top `TOP_DESTINATIONS = 8` destinations by attraction among all towns (an
  industry: its top 4 among the places that take its cargo; a 32 km region has 1,200 industries), with a monthly potential
  what the houses offer in a month times each destination's share, all of them together capped at
  `MAX_SHARE` as if all were served (industries: base or last month's output split by
  attraction). A town's first destination is often itself
  (trips within the town: `from == to`; the overlay draws it as a ring at the town or leaves it out). Searching all towns
  for one town is O(towns); the month spreads the towns over its 3,000 ticks. On a 4,096-tile
  county with 500 towns this is 250,000 attraction sums a month, about 80 a tick.
- **Carried**: every final delivery adds to the origin place's entry for the destination (this
  month and last); a destination carried to that is not in the top eight gets an entry of its
  own. Entries with no potential and nothing carried for two months are dropped.
- **Waiting**: counted from the stations' packets when the snapshot is made.

A **flow** is (from, to, cargo) with potential, carried last month, waiting, and a state:
*served* (carried or waiting now), *unserved* (neither), *stuck* (packets for it wait with
`next` none).

### 4.9 "Why?" sentences

One plain sentence per waiting group and per flow, in `present_why.cpp`:

- "42 passengers for Elmby wait for a train to Madderbridge, where they change."
- "12 passengers for Elmby wait for the Elmby bus; it last called 3 minutes ago."
- "8 passengers for Upper Lark cannot get there: none of your lines from here reaches a station
  in Upper Lark that takes passengers."
- "Coal for Northfield Power Station waits: your lines from here do not reach it; it goes to any
  station that takes coal."
- Flow: "About 120 people a month would travel from Madderbridge to Elmby. You carry none of them:
  no line of yours connects the two."

### 4.10 Constants

| Name | Value | Where |
|---|---|---|
| `D0` | 128 tiles | `balance::kDemandD0Tiles` |
| `A_REF` | 400 | `balance::kDemandRefAttraction` |
| `MAX_SHARE` | 3,000 per mille | `balance::kDemandMaxShare` |
| within-town distance | 8 tiles | `balance::kDemandSelfTiles` |
| `FREIGHT_SIZE` | 1,000 | `balance::kDemandFreightSize` |
| `DETOUR` | 1,250 per mille | `balance::kRouteDetourPermille` |
| `DWELL` | 450 ticks | `balance::kRouteDwellTicks` |
| `BOARD` | 600 ticks | `balance::kRouteBoardTicks` |
| `LEG_SHARE` | 750 per mille | `balance::kLegSharePermille` |
| `TOP_DESTINATIONS` | 8 | `balance::kTopDestinations` |
| industry destinations | 4 | `balance::kTopIndustryDestinations` |
| packet window | 900 ticks | `balance::kPacketWindowTicks`: cargo arriving this close together, going the same way, waits as one packet (vehicles take the oldest first) |

## 5. Test cases

1. Anywhere rule: a game without `rules destinations` gives the same state hashes as before
   (Hollowbrook's golden and the loop golden unchanged).
2. Two towns, one line: under the destinations rule every passenger is for the other town, and
   the money per month is within 10 % of the anywhere game's.
3. A feeder: town A, B on a train line; a bus from a far stop C (outside the train's reach) in A
   to A's station. Passengers from C for B change at A's station; the bus is paid its leg on
   arrival at A, the train the rest at B; the sum is within a few per cent of `pay(C, B)`.
4. A feeder adds traffic: the train's passengers per month rise when the bus line is added.
5. Stay aboard: a line A-B-C; passengers from A for C do not get off at B.
6. Spill: two parallel lines A-B, one overloaded last month; new packets choose the other.
7. A line removed: waiting packets re-plan within one rating period; with no way left their
   `next` is none and the Why? says so.
8. Determinism: save, load and continue under the destinations rule gives the same hashes as
   running on; the derived graph is rebuilt identically after a load.
9. Freight: coal from a pit reachable to two power stations splits by attraction; a pit with a
   lorry to a station and a train onward reaches the power station by transfer.
10. Scale: 500 towns, 200 stations: a month of demand bookkeeping costs under 1 ms a tick on
    average.

## 6. Open questions

- Walking between two nearby stations of one company (a change on foot). Not tonight: stations
  of parts (spec 06 4.1, core 1) make one station the place to change.
- Whether a big city should send people within itself by buses at a lower rate than between
  towns. For now the within-town distance makes intra-city trips short and cheap by distance.
- Return trips (symmetric demand). People do not come back on purpose here; the gravity rule is
  symmetric enough that flows look balanced.
- Timetables (M3) will make `wait` exact for timetabled lines.
