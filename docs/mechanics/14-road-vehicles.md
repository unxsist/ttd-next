# 14. Road vehicles

Status: draft 1, for M3. M2 needs only 4.1 and 4.2 (road tiles, because towns build them
and track crosses them). Lines, loading, life cycle and money for road vehicles are the
same as for trains (specs 10, 11, 12); this spec covers what differs.

## 1. Purpose

Roads carry the short hops: the bus that brings a town's far side to the station, the lorry
from a farm to the goods shed, the tram along the high street. They are what makes
**connecting everything** literal, and in a living-miniature world a busy street is half
the charm of **watching it run**. Road vehicles share public roads with each other, so the
rules here are about sharing: lanes, junctions, stops and queues.

## 2. How OpenTTD does it

Sources read: `src/road_cmd.cpp` (`CmdBuildRoad`, `CmdRemoveRoad`, `CmdBuildRoadDepot`,
one-way handling, road works), `src/road_map.h`, `src/road.h`, `src/roadveh_cmd.cpp`
(`RoadVehicle::Tick` and the controller, `RoadFindCloseTo`, `RoadVehCheckOvertake`,
`CheckRoadBlockedForOvertaking`, the level-crossing and crash handling, turn-round
logic), `src/roadveh.h`, `src/roadstop.cpp` and `src/roadstop_base.h` (bays, entries,
occupancy), `src/station_cmd.cpp` (`CmdBuildRoadStop`),
`src/pathfinder/yapf/yapf_road.cpp`.

**Road on the map.** A road tile holds up to four half-pieces, one from the centre to each
edge. One piece is a stub, two opposite a straight, two adjacent a bend, three a T, four a
crossroads. Roads only run along the axes. A tile can carry a road type and a tram type at
once, each with its own pieces and owner. Roads built by towns belong to the town; any
company's vehicles may use any road. A straight company-owned piece can be made one-way.
Straight road may climb an incline. Bridges and tunnels work as for rail.

**Vehicles on the road.** Road vehicles keep to one side (a world setting). Within a tile a
vehicle follows a table of sub-positions for the movement it is making (straight on, left,
right, turning round), separately for each side of the road. They use the same physics
model as trains (spec 03) with a steeper slope setting, and slow down in bends.

**Not running into each other.** Before each step a vehicle looks for another road vehicle
close ahead of it, facing the same way. If there is one, it does not move, and a blocked
counter runs. Once that counter has run for a long time the check is abandoned and the
vehicle simply drives on, through the obstruction. That is how jams eventually clear.
There are no junction priorities: whoever is not blocked goes.

**Overtaking.** A vehicle held up by a slower or stopped one may pull out onto the other
side of the road if: it is not a tram and not articulated; both face the same way on
straight road; neither is in a stop; and the tile it is on and the next are straight,
with no junction or closed crossing and no third vehicle on them. It drives on the wrong
side for a limited time and pulls back in. Oncoming traffic further ahead is not
considered.

**Turning round.** A vehicle at a dead end, or whose route lies behind it, turns round on
the road within one tile.

**Stops.** Two kinds, each for buses or for lorries. A *bay* stop is a dead-end tile with
two bays: a vehicle drives in, stops, and comes out the way it went in. A *drive-through*
stop sits on a straight road tile (it may be a town's road): one vehicle per direction
stands in its lane while others queue behind, and vehicles not calling drive through when
it is free. The stop keeps count of free bays and of vehicles queuing; the pathfinder adds
a cost for occupied bays so that vehicles spread over several stop tiles of a station. A
setting makes vehicles queue in the road rather than circle.

**Level crossings.** When a train approaches or has reserved the crossing, the barrier
closes and road vehicles wait. A vehicle already on the crossing when a train arrives is
destroyed, with a news item.

**Trams** run only on tram pieces, cannot overtake, and are usually articulated. They turn
round only at the end of the track.

**Towns** build roads (spec 08), sometimes dig them up for a while ("road works"), and
decide through the local authority whether a company may remove them.

**Quirks.**

- A drive-through stop on a main road is a tap that turns the whole road off.
- Vehicles driving through one another after a long block is the game's own admission that
  its junction logic can lock up.
- U-turns on the spot, including by long vehicles in narrow streets.
- Overtaking into oncoming traffic that the check did not look for.
- Level-crossing crashes: loved as spectacle, hated as a cause of lost vehicles the player
  could do nothing about.

## 3. What we keep, what we change, and why

| Keep | Why |
|---|---|
| Road tiles as up to four arms meeting at the centre, axis-aligned, shared by all companies, owned by towns or companies | The same readable grid as track, and what towns build on. |
| Two lanes, a driving side set per world | Familiar; the side is a matter of taste and nationality. |
| Roadside stops on the road itself and yards off it | Both are needed: one fits a town street, the other a busy terminus. |
| The train physics model for road vehicles | One model to implement and tune. |
| Trams as road vehicles bound to track laid in the street | Plan M3. |

| Change | Why |
|---|---|
| Vehicles follow lanes as a chain of segments with real following distances and braking | Smooth, believable motion from the game camera. No stepping, no vehicles inside each other. |
| Junctions have a rule: first to arrive goes first, nobody enters a junction or a crossing they cannot clear | Removes the lock-ups that the drive-through hack exists for. |
| Overtaking only where a second lane exists (one-way roads) | Safe by construction. It also gives the player something to build: a dual carriageway. |
| No level-crossing crashes | Spec 04: a crossing is closed before a train is committed to it. |
| No U-turns in the street: vehicles turn at stubs, yards and round the block | Looks right. The pathfinder plans it. |
| Blocked vehicles re-plan, then report | A jam gets a "Why?" instead of a ghost. |

## 4. Our design

### 4.1 Road tiles

A road tile has a set of **arms**, a subset of N, E, S, W, each running from the tile's
centre to that edge's node. Two tiles' roads connect across an edge when both have the arm
there at the same node level.

- One arm: a **stub**. Two opposite: **straight**. Two adjacent: **bend**. Three or four: a
  **junction**.
- Formation (spec 01): flat for anything; inclined only for a straight, along its axis.
  Decks and bores carry straights only.
- Each tile has a **road kind** (content: name, years, top speed, price and upkeep factors,
  whether it carries tram track) and an owner: a town or a company. Every company's
  vehicles may drive on every road.
- A straight may be **one-way** in one of its two directions. On company roads the player
  sets it; on town roads it needs the council (`T_ROAD`, spec 08).
- A straight may carry **tram track** (an overlay on its arms; bends and junctions may
  carry it on any of their arms).
- A straight crossed at right angles by one straight track piece is a level crossing (spec
  02 4.7).

Commands: `BuildRoad(items: tile, arms, level description, kind)`, all or nothing and
planned like track (spec 02 4.4), `RemoveRoad`, `SetOneWay`, `BuildTramTrack`. The drag
tool is the track tool restricted to the four axis headings, with one right-angle corner.
Prices: ¤40 per arm; tram track ¤50 per arm more; earthworks, clearing, decks and bores as
for track. Joining a company road to a town road is free and needs no permission. Removing
or altering a town's road is spec 08 4.8. Upkeep: ¤3 per arm per economy year for company
roads.

### 4.2 Lanes

Every arm has two **lane ends** at its edge, each `LANE_OFFSET = 1,500` mm from the arm's
centre line. The **outbound** lane end, where vehicles leave the tile, is on the driving
side of the centre line as seen by a vehicle leaving. The **inbound** lane end is on the
other side, which is the driving side for a vehicle entering. So a vehicle is always on
the driving side of the centre line in its own direction of travel.

A **movement** through a tile goes from the inbound lane end of one arm to the outbound
lane end of another:

| Movement | Length (mm) | Speed cap |
|---|---|---|
| Straight on | 8,000 | the road kind's |
| Turn toward the driving side (the tight turn) | 3,900 | `TURN_SPEED = 4,167` mm/s (15 km/h) |
| Turn across the other lane (the wide turn) | 8,600 | 5,556 mm/s (20 km/h) |
| Turn round at a stub | 9,400 | 2,222 mm/s (8 km/h) |

Turning round is possible only at a stub, in a yard, and in a depot.

On a **one-way straight** both lanes run the same way: the driving-side lane is the
**running lane**, the other the **passing lane**. A vehicle may enter either from an
ordinary two-way tile behind (the running lane by default) and leaves into the single
outbound lane of the next two-way tile; where two one-way tiles follow each other the lanes
continue side by side.

A vehicle's position is a movement or lane segment and a distance along it; a vehicle
occupies its own length back from its front along the chain of segments it has travelled,
as a train does (spec 03 4.2).

### 4.3 Following

A vehicle is limited by the vehicle ahead in its lane chain. With `gap` the distance from
its front to the tail of the vehicle ahead:

```
v_allow = isqrt(2 * B * max(0, gap - MIN_GAP))        MIN_GAP = 1,500 mm
```

(it can always stop behind the vehicle ahead even if that one stops dead). This is one
more braking target in the scheme of spec 03 4.4, alongside stop points, speed caps of
movements ahead, closed crossings and junction stop lines. Vehicles are processed in id
order using the positions of the previous tick for everyone ahead, so the result does not
depend on order.

**Physics.** Spec 03 4.3 with `GRADE_ROAD` in place of `GRADE_RAIL` (Cozy 40, Easy 50,
Medium 60, Hard 70, Godlike 80 ‰), the same `DYN_SCALE`, and per-model content. A road
vehicle has no crawl floor problem in practice; the same floor applies.

### 4.4 Junctions and crossings

A **junction tile** (three or four arms) and a **level-crossing tile** are **boxes**.

- Each box has a **stop line** on every inbound lane, at the tile edge.
- A vehicle whose route passes through a box may cross the stop line only when:
  1. **Clear to leave.** The lane beyond the box has room for the whole vehicle plus
     `MIN_GAP`, counting vehicles already inside the box that are heading for the same lane.
  2. **No conflict.** No vehicle inside the box is on a movement that conflicts with its
     own. Two movements conflict when they end in the same outbound lane, or when the
     straight lines from their inbound lane end to their outbound lane end cross.
  3. **Its turn.** Among the vehicles waiting at this box's stop lines for which 1 and 2
     hold, it has waited longest (ties: lower id).
  4. For a level crossing: the crossing is open (spec 04 4.8).
- Otherwise the stop line is a zero-speed braking target.

Several vehicles may be in a box at once when their movements do not conflict (the two
straight-through streams of a crossroads, a tight turn beside a straight).

Bends and plain straights are not boxes.

### 4.5 Passing

Only on one-way road. A vehicle in the running lane whose speed is held by the vehicle
ahead to less than 80 % of its own cap moves to the passing lane at the next lane-change
point (the boundary between two one-way tiles) if the passing lane has no vehicle within
its own length plus `2 x MIN_GAP` of that point, ahead or behind. It returns to the
running lane at a lane-change point when the running lane is clear in the same sense and
it is no longer held, or `PASS_RETURN = 8` tiles before the one-way stretch ends, where
it has priority over running-lane vehicles behind it.

Trams never change lane. On two-way road nobody passes.

### 4.6 Stops, yards, depots

| Part | Footprint | Behaviour |
|---|---|---|
| **Roadside stop** (bus or goods) | A straight road tile, company or town road | One standing place per lane direction. A vehicle calling stops with its midpoint at the tile centre, in its lane. Others queue behind it. Consecutive stop tiles of one station along a road form a row; a calling vehicle uses the furthest free place of the row. |
| **Yard** (bus or goods) | One tile beside a road, open on one side, with a stub connecting it | Two standing places. A vehicle enters when a place is free, stands, turns inside and leaves by the same side. Vehicles waiting queue on the approach lane. |
| **Tram stop** | A roadside stop on a tile with tram track | Trams and buses share it. |
| **Road depot** | One tile beside a road, open on one side | As a rail depot (spec 10 4.3). |

All stops are station parts (spec 06 4.1): reach 8, comfort +30 per standing place; bus
stops handle passengers and mail, goods stops handle freight and mail. Prices: roadside
stop ¤300, yard ¤900, depot ¤1,200. A roadside stop on a town road needs `T_STATION` like
any station part.

A vehicle **is at the platform** (spec 06 4.3) when it stands in a standing place. Loading
and departure follow spec 11 unchanged.

### 4.7 Routes

Spec 05's search, with states being movements (tile, inbound arm, outbound arm) and these
terms, in cost millimetres:

| Term | Cost |
|---|---|
| Length | movement length x max(1000, 1000 x vehicle top speed / speed cap) / 1000 |
| Climb | 16,000 per climbing straight |
| Box | 8,000 per junction or level crossing passed |
| Occupied standing place at the goal | 120,000 |
| Stop passed in the same lane (roadside stop of any station, not the goal) | 24,000 |
| Queue | 12,000 per vehicle standing still on a segment, within 60 tiles of the start |

A vehicle keeps its route. It searches again when it departs a stop, when the global
change counter for roads has moved, and when it has been at rest outside a stop for
`REPLAN_AFTER = 300` ticks; in that last case the segment it is waiting to enter costs an
extra 400,000 for that search, so it takes another way if a reasonable one exists.

A vehicle at rest outside a stop for `JAM_AFTER = 1,800` ticks reports `jammed`.

No route: the vehicle drives to the next stub, yard or depot on its current road where it
can stand clear, and waits there in state lost, with the diagnosis of spec 05 4.6 (the
relaxations are: one-way, road kind, missing tram track).

### 4.8 Trams

A tram is a road vehicle that may only use arms with tram track. It follows lanes, boxes
and stops like any other. All tram models are double-ended in this version: at a stub
with tram track a tram reverses in `REVERSE_TICKS` (spec 03) instead of turning round.

### 4.9 Ambient traffic

Private cars, carts and pedestrians are presentation (plan 5.2). They are not in the
simulation, do not occupy lanes, and never delay a simulated vehicle. The renderer makes
them give way to simulated vehicles, using the positions it is given.

### 4.10 "Why?" sentences

| Code | Sentence | One-click fix |
|---|---|---|
| `queued_at_stop` | "Waiting for a free place at {stop}: {n} vehicles call here and it has {m} places." | "Add a stop tile next to it" / "Build a yard". |
| `stop_blocks_road` | "Vehicles standing at {stop} are holding up {n} others on {road}." | "Move the stop into a yard" / "Add a second stop tile". |
| `jammed` | "{Vehicle} has not moved for a minute: the road ahead at {place} is full." With the head of the queue: "It starts at {junction / stop / crossing}." | "Show me". |
| `crossing_wait` | status: "Waiting at the level crossing." If over a third of a vehicle's time: "{Line} loses {x} % of its time at the crossing at {place}." | "Bridge the railway here (¤{n})". |
| `slow_road` | "This {road kind} allows {n} km/h." | "Upgrade the road (¤{n})" for company roads; for town roads "Fund a better road (¤{n})". |
| `steep_road` | spec 03 `struggling`, for a road vehicle | "Show the gradient". |
| `no_tram_track` | "The tram track stops at {place}." | "Show me". |
| `one_way_ahead`, `not_connected` | spec 05 | spec 05 |
| `held_up` | "{Vehicle} is stuck behind a slower {model} for most of its trip." | "Make {road} a pair of one-way roads" (information), or "Use a faster {model} on {other line}". |

### 4.11 Constants

`LANE_OFFSET` 1,500 mm; `MIN_GAP` 1,500 mm; movement lengths and speed caps of 4.2;
`PASS_RETURN` 8 tiles; `REPLAN_AFTER` 300 ticks; `JAM_AFTER` 1,800 ticks; `GRADE_ROAD` by
tier (4.3). Road kinds and their speeds are content; a starting set: cart track 25 km/h
(1850), cobbles 35 (towns, 1850), macadam 55 (1890), asphalt 90 (1925), expressway 130
(1960, one-way only, no level crossings, no roadside stops).

## 5. Test cases

1. **Connection.** Two straights at the same level sharing an edge connect; with a level
   difference of 1 at the shared node they do not.
2. **Lanes.** On a two-way straight, two vehicles travelling in opposite directions pass
   without either being a braking target for the other.
3. **Following.** A bus behind a slower cart on a two-way road never comes closer than
   1,500 mm and matches its speed; it does not pass.
4. **Never inside each other.** In a randomised hour of traffic on a town grid, no two
   vehicles' occupied spans overlap in any lane at any tick.
5. **Box rule.** A vehicle does not enter a crossroads when the lane beyond has room for
   only half of it; cross traffic keeps flowing.
6. **First come.** Two vehicles with conflicting movements reach the stop lines of a
   crossroads at ticks 100 and 130: the first crosses first. With equal ticks the lower id
   goes first.
7. **Non-conflicting movements together.** Two opposite straight-through vehicles are in a
   crossroads at the same time.
8. **Grid does not lock.** A 4 x 4 block grid loaded with 200 vehicles on random lines for
   an hour: no vehicle is at rest for more than 1,800 ticks, or, if one is, it reports
   `jammed` and the count of such reports is recorded as a balance figure (expected zero).
9. **Level crossing.** A lorry does not enter a crossing when the road beyond is full, even
   with the crossing open. When a train's reservation wants the crossing while a bus is on
   it, the bus leaves, no other vehicle enters, the crossing closes, the train passes, the
   crossing opens (spec 04 test 14).
10. **Roadside stop blocks.** A bus standing 150 ticks at a roadside stop on a two-way
    road holds the vehicle behind it for those ticks; `stop_blocks_road` is reported when
    it happens to more than a set number of vehicles in a month.
11. **Yard.** Three buses arrive at a two-place yard: two stand, the third waits on the
    approach lane and enters when a place frees; through traffic on the main road is not
    held.
12. **Passing.** On a one-way stretch of 40 tiles a bus (cap 60 km/h) behind a cart (15
    km/h) moves to the passing lane at the first lane-change point with room, passes, and
    is back in the running lane before the stretch ends.
13. **No U-turn.** A vehicle whose destination is behind it on a two-way road reaches it by
    a route through a stub, a yard or round a block; it never reverses direction on a
    straight.
14. **Re-plan.** A vehicle at rest 300 ticks behind a blocked junction takes a parallel
    street when one exists within 400,000 cost.
15. **Tram.** A tram reaches the end of its track at a stub, stands 150 ticks and returns;
    it never leaves the tram track; a bus on the same street queues behind it and does not
    pass.
16. **Town road permission.** `SetOneWay` on a town road with the council's opinion below
    `T_ROAD` is refused with `council_refuses`.

## 6. Open questions

1. **Passing on two-way roads.** Left out because doing it safely needs a check of
   oncoming traffic over the whole manoeuvre. If slow carts make 1850 to 1900 streets
   painful to watch, it has to come back in some form, or horse carts must stay off the
   roads buses use.
2. **Roadside stops on town main streets** will hold up traffic, as in OpenTTD. A lay-by
   variant (a standing lane beside the through lane) would cure it but needs a tile wider
   than two lanes. Depends on the street art: is there room in an 8 m tile?
3. **Diagonal roads** do not exist. Towns are therefore grids (spec 08, question 1), and a
   road across country staircases. Worth revisiting with the art direction.
4. **Junction capacity.** One rule for all junctions (first come) is simple and fair. Busy
   towns may want priority roads or roundabouts as buildable pieces. A balance run with
   dense bus networks will show.
5. **Single-ended trams and turning loops** are a nice historical touch for 1900 to 1950
   and need the no-U-turn pathfinder to plan loops. Later.
6. **Level-crossing accidents** as an optional hazard on harsh tiers: see spec 04,
   question 2.

## 7. Night 3: what is built now (decided 2026-11-14)

the player's decisions for the transport company (the plan, "Night 3") narrow this spec to
what a player needs to run buses and lorries as a business tonight. Where this section and 4
differ, this section is what the core does; 4 stays the direction for later.

### 7.1 Roads the player builds

- **The road network is the one towns already have** (`Tile::road`, api 17.4: arms, class,
  surface). A player's road is the same thing with an owner: towns pave it, may lay side
  streets from it, and every vehicle drives on it. There are no road kinds in content; class
  and surface carry the look and the speed.
- **The drag** goes from one tile to another along the axes with at most one right-angle
  corner (which leg comes first is the player's choice, as with track). Each tile of the route
  gains the arms that join it to the tiles before and after it; tiles that already have them
  are kept and cost nothing. The player picks the class (a street, or a main road for the
  country between towns); the surface is the era's: gravel before 1920, tarmac from 1920, a
  main road marked and kerbed from 1950.
- **Where a road may go:** any land tile that is not built on (a building, an industry, a
  station other than a drive-through stop, a depot, a pylon), not water, and not track,
  except that a straight road may cross one straight track piece at right angles on level
  ground (a level crossing, the 17.4 rule, both ways round: road over track and track over
  road). Trees, hedges and props on the way are cleared. Roads follow the ground: there is no
  formation and no earthworks; a tile whose corners differ by more than 2 m is too steep.
- **Prices** (Medium base): ¤40 per arm of a street, ¤70 per arm of a main road, so a straight
  tile is ¤80 or ¤140; ¤150 more for a level crossing. Upkeep ¤2 per arm a year. Removal pays
  back a fifth. A player may remove only the company's own arms, never a town's, and never
  under a stop or beside a depot or bay that would be cut off.
- **Plans and undo**: the drag returns a plan like track (items per tile, cost, every problem
  with the tile and a sentence); the build and the removal are undo records like track.
- **No road bridges or tunnels tonight.** A river stops a player's road (the plan says so); the
  towns' own bridges are crossed as before.

### 7.2 Stops, bays and depots: parts of a station

A station is one thing with **parts**: its platforms (as before) and now its road stops, and
later quays and an airport. Catchment, acceptance, ratings, waiting cargo and the name belong
to the station; transfers between its parts are transfers at one station.

| Part | Where | Places | Takes |
|---|---|---|---|
| Bus stop (drive-through) | a straight road tile, any owner's, no track, no junction | 2: one per direction, at the kerb | passengers, mail |
| Lorry stop (drive-through) | the same | 2 | freight, mail |
| Bus bay | a free land tile beside a road, opening onto it | 2, side by side | passengers, mail |
| Lorry bay | the same | 2 | freight, mail |
| Road depot | a free land tile beside a road, door onto it | (vehicles inside are off the road) | |

- A drive-through stop leaves the road as it was; through traffic passes when its lane's place
  is free, and queues behind a vehicle standing there. A bay is off the road: a vehicle turns
  in, stands, turns round inside and leaves the way it came, so it never blocks the street.
- **Joining:** a new part joins the company's station that has a platform tile or part within
  4 tiles of it (the nearest), unless the player names a station (within 16 tiles) or asks for
  a new one. A part's reach is 8 tiles round its tiles (a platform's stays 12); the station's
  catchment is the union.
- **Comfort** (the rating's room-to-wait term): +30 per standing place of a road part.
- **Prices**: drive-through stop ¤300, bay ¤900, depot ¤1,200. Upkeep ¤20, ¤40, ¤150 a year.

### 7.3 Road vehicles

- **Content**: buses, coaches, lorries and vans are rows of the one vehicle roster with
  `mode road`. One row is one vehicle you can buy: it carries one cargo (a coal lorry and a
  grain lorry are two rows that may share their art). An articulated lorry is one row whose
  trailer is drawn behind its tractor (`trailer` art id and length).
- **Lines are the same lines** as trains: stations in order, round and round; the consist of a
  road line is exactly one vehicle type, which also fixes the line's mode. A road line may call
  only at stations with a part that takes its cargo.
- **Life and money exactly as trains**: price, running cost per year, design life, value
  falling over it, reliability falling with age and breakdowns by tier (a road vehicle that
  breaks down stands 10 s and limps), running cost rising past its life. Bought in a road
  depot; sold there.
- **Movement:** keep left. A vehicle follows a chain of movements through tiles (straight on,
  a tight left turn, a wide right turn, turning round). Physics are simple: it accelerates by
  its power and tractive effort, brakes at its own rate, and keeps below the lowest of its own
  top speed, the road's (earth 30 km/h, gravel 50, setts 50, tarmac 80, a marked main road
  100, an arterial 110), 15 km/h in a left turn, 20 in a right turn, 8 turning round.
- **Following:** a vehicle never comes closer than 1.5 m to the tail of a vehicle ahead in its
  own lane, and brakes for it as for a stop. Vehicles going the other way are in the other
  lane and never hold it up. **Ambient town traffic never holds it up** (the player's decision).
  No overtaking. Junctions have no box rule tonight: crossing streams pass through each other.
- **At a stop:** it stands at its place, the cargo is exchanged exactly as for a train (one
  rule for every mode: transfers, leg payment), and it leaves when loading is done. When its
  place is taken it waits behind the vehicle standing there (`Queued`).
- **Routes:** the cheapest way over the road graph to any free place of a part of the next
  station that takes its cargo, both directions of every road. Costs: length; a junction
  passed 8 m; a stop of another station passed in the same lane 24 m; a taken place at the
  goal 120 m; turning round: free at a dead end or inside a bay or depot, 15 m at a stop it
  just served (a terminus), 60 m anywhere else (a three-point turn in the street, which it
  avoids when there is a block to go round).
- **Level crossings:** a vehicle does not enter a crossing whose track a train holds or has
  reserved; it waits at the edge.
- **No route:** it stands where it is and reports `NoRoute` with the stop it cannot reach;
  it retries every 5 s.

### 7.4 Built after the first landing (night 3)

- **Road bridges**: a straight drag bridges water (up to 16 tiles) between banks at one level; the
  deck sits at the banks' level, a metre at least over the water; removed whole. The towns' stone
  bridges carry road vehicles too.
- **The junction rule**, simplified from 4.4: a vehicle waits at the line while another in the
  junction is on a movement crossing its own; the straight streams and opposite left turns share.
  No "clear to leave" test yet: a jam is broken by a vehicle stood 30 s driving on.
- **Breakdowns** as trains', by tier; **level crossings** by the road tool across one plain straight
  track piece; **road upgrades** (a main road dragged over a street).
- Building clears hedges, walls and props on and beside its tiles, and crops under them.

### 7.5 Left for later (said plainly)

One-way roads and passing, trams, tunnels, raised bridge decks with approach ramps (so a deck can
clear boats by more than a metre), the council's permission for town roads, road works, roadside
stops holding up ambient traffic, rows of stop tiles used furthest-first (each tile is its own
place), undo of a removed stop, and the "Why?" sentences of 4.10 beyond waiting, crossing, no route
and breakdowns.
