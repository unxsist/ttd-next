# 05. Pathfinding

Status: draft 1, ready to implement for M2. Trains only; road vehicles reuse the method with
their own costs (spec 14). The dispatcher of spec 04 is the main caller.

## 1. Purpose

Choosing which way a train goes: through which junction, onto which platform, round which
side of a slow train. When it works nobody notices it. When it cannot find a way, it has to
say what is missing. It serves **building networks** (a route that behaves as drawn is what
makes a junction design satisfying) and **connecting everything**.

## 2. How OpenTTD does it

Sources read: `src/pathfinder/yapf/yapf_base.hpp`, `yapf_costrail.hpp` (`PfCalcCost`,
`CurveCost`, `SlopeCost`, `SignalCost`, `ReservationCost`, `PlatformLengthPenalty`),
`yapf_destrail.hpp`, `yapf_rail.cpp` (`ChooseRailTrack`, `FindNearestDepot`,
`CheckReverseTrain`, `FindNearestSafeTile`), `yapf_costcache.hpp`, the pathfinding settings,
and `src/train_cmd.cpp` (`ChooseTrainTrack` and the lost-train handling).

**Search.** An A* search over "piece plus direction" states. The estimate to the goal is a
straight-line distance on the grid (diagonal steps counted at their true length). Runs of
track without a choice are collapsed into segments so that the search steps from junction to
junction. The cost of a segment that does not depend on traffic is cached and reused until
track or signals change anywhere on it. The search stops after a fixed number of nodes.

**Cost.** The unit is distance. Each piece costs its length. On top of that come penalties,
all settings with defaults expressed in tile lengths:

- a small one per 45-degree bend, a larger one per 90-degree turn, one for passing a
  double-slip style switch;
- one per piece climbed (downhill is free);
- one for a level crossing;
- one per platform tile of any station passed through that is not the destination;
- for stretches with a speed limit below what the train could do (bridges), a cost in
  proportion to the speed lost;
- one for passing the back of a path signal, and a large one for reversing in a depot.

**Traffic.** Only for the first handful of signals ahead of the train (a look-ahead count):

- a red block signal adds a penalty; the first red signal met and the last red signal on
  the route each carry their own; a red two-way signal as the very first signal can be
  treated as a dead end;
- a decreasing extra cost per signal passed in the look-ahead (so routes with fewer
  signals to wait at are preferred);
- pieces already reserved by another train add a cost per piece, and a reserved platform
  adds more, so that a train about to reserve prefers a free platform or a free track.

Beyond the look-ahead the cost is the static one. This matters for multiplayer too: the
comments note that dynamic terms are limited to the look-ahead so that all clients compute
the same thing.

**Goal.** Any tile of the destination station, or the waypoint, or a depot. At the
destination station two more penalties rank the platforms: one if the platform is longer
than the train needs (mild), a much larger one if it is shorter than the train.

**When it runs.** Whenever a train reaches a tile where more than one piece continues, and
whenever it tries to reserve a path. Trains do not keep a planned route; each decision is a
fresh search (helped by the segment cache). Starting from a station or a signal, a second
search checks whether turning round would be cheaper.

**No route.** If the goal is not found the search returns the direction of the node that
came closest by estimate, and the train follows it. The train is flagged lost and after a
while the player gets the message "{train} is lost". The train keeps driving, usually to the
far end of the network, turns round at a dead end and comes back. A separate bounded search
finds the nearest depot when a train needs servicing; if none is within the limit, the
train simply does not go.

**Quirks.**

- "Train is lost" says nothing about why: missing track, a one-way signal the wrong way
  round, an unelectrified gap, a dead-end with no room to reverse.
- Lost trains wander and clog the network.
- Platform choice surprises people: a train prefers an empty short platform or a far one for
  reasons that live in six penalty settings.
- The penalties are tuned in a settings file almost nobody opens.

## 3. What we keep, what we change, and why

| Keep | Why |
|---|---|
| A* on directed pieces with a distance-like cost and fixed penalties | Proven, cheap, and static costs can be cached and shared by all trains. |
| Traffic terms only near the train | Far-away traffic will have changed by the time the train arrives, and it keeps searches cacheable. |
| Platform choice as part of the route cost | One mechanism instead of signal tricks. |
| A fresh decision at every reservation | Trains react to what is in front of them. |

| Change | Why |
|---|---|
| A lost train does not move. It stops at the next place it may stand and says what is missing | Wandering trains are the opposite of an explanation. |
| The reason for "no route" is diagnosed by relaxed searches | "Why?" on everything. The usual causes are few and each has a one-click fix. |
| One-way signals are hard limits, not penalties | With one signal type that doubles as a direction arrow (spec 04), "one-way" should mean it. |
| Costs are written down once, in one table, and the search is specified exactly | The pathfinder is part of the deterministic simulation; two builds must agree. |
| A train at rest at a station or signal may plan a reversal; a moving train never does | Makes terminus stations work with no special case and removes surprise U-turns. |

## 4. Our design

### 4.1 The graph

- **State**: a directed piece (tile, layer, piece, direction of travel).
- **Successors** of a state: the directed pieces that continue from its exit node according
  to spec 02 4.1 (same node level, heading change 0 or 45 degrees), in this fixed order:
  straight on, then the left turn, then the right turn.
- A successor is **unusable** for train `T` when: its piece is `closing`; it is one-way
  against the direction (spec 04); its rail kind does not admit `T`; `T` needs power the
  rail kind does not give (electric traction on plain track).

### 4.2 Cost

The unit is the **cost millimetre**: one millimetre of plain level track at the train's top
speed. The cost of a route for train `T` is the sum of:

| Term | Cost | Applies |
|---|---|---|
| Length | piece length x max(1000, 1000 x `VMAX_T` / limit) / 1000, where limit is the lower of the piece's rail-kind and bridge-kind top speeds | every piece |
| Bend | `BEND_COST = 4,000`, plus `(64,000 - d)` when the previous bend on the route so far is `d` < 64,000 mm back | every 45-degree change of heading |
| Climb | `CLIMB_COST = 16,000` | every climbing piece |
| Level crossing | `CROSSING_COST = 24,000` | every crossing piece |
| Station passed | `PASS_COST = 80,000` | once per station whose platform the route runs through without it being the goal |
| Claimed piece | `CLAIM_COST = 24,000`, tripled when the claim runs in the opposite direction | every piece claimed by another train (spec 04 4.2), within the horizon |
| Busy platform | `PLATFORM_BUSY = 400,000` | goal platform with any piece claimed by another train, within the horizon |
| Short platform | `PLATFORM_SHORT = 800,000` | goal platform shorter than the train |
| Reversal at the start | `REVERSE_COST = 240,000`, plus `RUNROUND_COST = 160,000` if the train must run round (spec 03 4.7) | the reversed start state of 4.4 |

The **horizon**: traffic terms count only on pieces whose distance along the route from the
start of the search, in real millimetres, is at most `HORIZON = 1,600,000` (200 tiles).

Reasoning for the sizes: a bend alone costs half a tile, enough to prefer the straighter of
two equal routes; two bends close together cost up to eight tiles, about what the speed
limit of spec 03 loses a train. A climbing piece costs two extra tiles. A busy platform is
worth a 50-tile detour to a free one, a short platform twice that, so a train takes a
platform that is too short only when nothing else exists.

### 4.3 Goals

The caller supplies a goal set:

- **Station stop**: for every platform of the station that the train's line allows (all of
  them unless the line names some, spec 11), the stop point for a train arriving in each
  direction the platform can be entered (spec 06 4.3). Reaching the stop point's piece in
  that direction is reaching the goal.
- **Waypoint**: any directed piece of the waypoint (spec 11).
- **Depot**: the depot's entry node, arriving.
- **Nearest of a kind** (nearest depot, nearest stopping place for a send-back): every
  member of the kind is a goal and the estimate is zero.

### 4.4 The search

Normative. Any optimisation must return exactly the route this procedure returns.

1. **Start states.** For a moving train: the directed piece at its authority end, continuing
   forward. For a train at rest at a stopping place (spec 04 4.3): that state, and also the
   reversed state (the piece under its tail, travelling the other way) with the reversal
   cost of 4.2 as its starting cost.
2. **Estimate** for a state: with `dx`, `dy` the tile distances from the state's tile to the
   nearest goal tile, `h = max(0, 8,000 x |dx - dy| + 11,314 x min(dx, dy) - 16,000)`. Zero
   for nearest-of-a-kind searches.
3. **Open list** ordered by `g + h` ascending, then `g` descending, then order of insertion.
4. Take the first state. If it is a goal, stop: the route is the chain of predecessors. If
   it is already closed, skip it. Otherwise close it, and for each usable successor not yet
   closed compute `g` by adding the terms of 4.2 for the successor (the bend term looks back
   along the predecessor chain for the previous bend) and insert it.
5. Stop with **no route** when the open list is empty, or with **too far** when
   `SEARCH_MAX = 200,000` states have been closed.

A state is closed once, by whichever predecessor reached it first in open-list order. The
bend term depends on the path taken, so the result is not always the cheapest route in the
mathematical sense. It is always the same route, which is what matters.

**Permitted speed-ups** (invisible in the result): collapsing runs without choices into
sections with a cached static cost, invalidated when any piece, signal or flag in the
section changes; keeping the last route of a train and re-using it when the track is
unchanged and no traffic term within the horizon has changed since.

### 4.5 When it runs

- For the dispatcher, each time a train's authority is to be extended (spec 04 4.6). Only
  the part of the route up to the next stopping place is reserved; the rest is thrown away
  or kept as a cache.
- For the UI, without traffic terms, to draw the route of a line between two stops while
  the player edits it (spec 11), and to answer "can a train get from here to there".
- For nearest-depot and send-back searches, bounded by `NEAREST_MAX = 3,200,000` cost
  millimetres.

### 4.6 No route

When the search for a train returns no route or too far:

- The train does not get new authority. It runs to its existing authority end and stands
  there in state **lost**. A train already at rest stays where it is.
- The simulation diagnoses the cause by repeating the search with rules relaxed, in this
  order, stopping at the first that finds a route:
  1. ignoring `closing` flags: reason `track_closing`, with the first closing piece on that
     route;
  2. ignoring one-way signals: reason `one_way_ahead`, with the first signal passed the
     wrong way;
  3. ignoring rail kind and power: reason `wrong_track_kind`, with the first unusable piece;
  4. allowing 90-degree continuations: reason `sharp_turn`, with the node;
  5. none found: reason `not_connected`, with the state closed during the original search
     whose tile is nearest to a goal tile (the place where the track runs out).
- A lost train raises one event when it becomes lost (alert bar, and the Gazette if it
  lasts a month). It searches again in the first dispatcher run after any track, signal or
  flag anywhere has changed (a global change counter) or after its destination has changed.
  It does not search otherwise: nothing else can make a route appear.

A train whose current stop has been removed from its line, or whose line has no reachable
next stop but a later one, skips to the next stop in the line that has a route, and reports
`skipped_stop` once.

### 4.7 "Why?" sentences

| Code | Sentence | One-click fix |
|---|---|---|
| `not_connected` | "No track leads from here to {destination}. The track ends at {place}." | "Show me" (camera to the gap, track tool armed there). |
| `one_way_ahead` | "The only way to {destination} is against the one-way signal at {place}." | "Make it two-way" / "Turn it round". |
| `wrong_track_kind` | "The only way to {destination} uses {kind} track at {place}, which this train cannot use." | "Convert the stretch (¤{n})". |
| `sharp_turn` | "The track to {destination} turns too sharply at {place}." | "Show me". |
| `track_closing` | "The track to {destination} is marked for removal at {place}." | "Keep the track". |
| `too_far` | "{Destination} is too far through too complicated a network to plan a route." | none (this should not occur on supported map sizes; it is logged). |
| `skipped_stop` | "{Train} skipped {stop}: it cannot be reached from {previous stop}." | "Show the line". |
| `platform_short` (advice, not a failure) | "{Train} is {n} m longer than the longest platform at {station}." | "Extend the platform" / "Shorten the train". |

### 4.8 Constants and difficulty

All of 4.2, `SEARCH_MAX`, `NEAREST_MAX`. None varies by tier: routing is not
where difficulty comes from.

## 5. Test cases

1. **Straight beats bent.** Two routes of equal length between the same nodes, one with two
   isolated bends: the straight one is chosen.
2. **Fixed tie-break.** Two mirror-image routes of exactly equal cost leaving a node to the
   left and right: the left one is chosen, every time, on every machine.
3. **Climb.** A level route 30 tiles long against a route 27 tiles long with two climbing
   pieces: 240,000 against 216,000 + 32,000; the level route wins.
4. **Slow bridge.** A train with top speed 27,778 mm/s choosing between 10 tiles of trestle
   (limit 13,889) and a 16-tile detour on plain track: the trestle costs 10 x 8,000 x 2 =
   160,000, the detour 128,000 plus bends; the detour wins if it has fewer than eight
   isolated bends.
5. **Free platform.** Three platforms equally far, the nearest two claimed: the third is
   chosen. All three claimed: the first by the tie-break; the dispatcher then waits with
   `platforms_full`.
6. **Short platform.** A 120 m train, a free 80 m platform and a claimed 160 m platform: it
   chooses the claimed long one (400,000 against 800,000) and waits for it.
7. **Horizon.** A claimed piece 250 tiles ahead does not change the route; the same piece
   150 tiles ahead does when an alternative within 24,000 cost exists.
8. **Opposing claim.** A passing loop: one track claimed by a train coming the other way,
   the other free. The free track is chosen even if it is two tiles longer.
9. **Terminus.** A train standing at a buffer-stop platform with its next stop behind it:
   the reversed start state yields a route; the train reverses (spec 03) and leaves.
10. **Moving trains do not reverse.** The same destination requested while the train is
    running: the search uses only the forward state.
11. **One-way.** A network where the only connection passes a lone signal the wrong way:
    `one_way_ahead`, naming that signal. After `PlaceSignal` for the other direction the
    train finds its route in the same tick's dispatcher or the next.
12. **Gap.** Track from A stops 3 tiles short of the track to B: `not_connected`, the place
    reported is the dead end on A's side nearest to B. The train stays in A's platform.
13. **Lost trains stand still.** A running train whose destination becomes unreachable
    (track removed far ahead) continues to its authority end and stops there; it never
    passes that point and never reverses.
14. **Optimisation equivalence.** With section collapsing and route caching on and off, a
    recorded hour of traffic yields the same state hash every tick.
15. **Nearest depot.** Two depots at cost 500,000 and 900,000: the first is returned. With
    the first unreachable (one-way), the second. With both beyond `NEAREST_MAX`: none.

## 6. Open questions

1. **Cost by train.** Climb cost is the same for a light railcar and a heavy coal train. A
   per-train factor would route heavy trains round hills, at the price of per-train section
   costs. Wait for evidence that players build alternative routes for this.
2. **Line-level routes.** Lines (spec 11) could pin a route ("via the north loop") by
   waypoints. That is how OpenTTD players force routes, and it is supported. Whether a line
   should store a preferred track permanently, so that trains ignore traffic, is an expert
   feature to decide in M3.
3. **Search cost at 2048 x 2048 with thousands of trains.** The section graph should keep
   it small; the scale spike (M0 spike 3) covers rendering, not this. It needs its own
   measurement in the headless runner before M3.
4. **Reversing in depots** as a way to turn round mid-route is not planned for. OpenTTD
   allows it with a penalty. Our depots are leaves (spec 10); revisit if depots become
   through sheds.
