# Orders and finding the way (step 1b)

Our own rules, after the plan (section 5) and how OpenTTD behaves (`docs/mechanics/11-orders-and-lines.md` and
`05-pathfinding.md`, section 2 of each). Code: `core/src/orders.cpp`, `core/src/route.cpp`, `core/src/trains.cpp`.

## The order list

- Each train has its own list (TTD; shared orders are not in 1b) of at most 64 orders and a current order. Orders:
  go to a station (with a non-stop flag), go to a depot. The list wraps round.
- **Add** before a line, or at the end. A station order is non-stop when the setting "trains stop only where
  ordered" is on (default), else not. Adding before or at the current order keeps the train heading where it was
  heading (the current index moves along). Adding to an empty list makes the new order current.
- **Remove**: removing an order before the current one moves the index back; removing the current one makes the
  next one current (wrapping). The train re-plans at once.
- **Skip**: to the next order (or a given one). A train standing at a station leaves.
- **Non-stop** is set per station order. A depot order has no non-stop flag (refused: "Only an order for a station
  can be non-stop").
- A station or depot that disappears takes every order for it out of every list (same index rules as Remove).
- Order commands are not undo steps.

## Stopping at stations

- A train stops at a station when:
  - the station is its current order's target; or
  - it has no orders (it roams and stops at every station it meets); or
  - its current order is a station order without non-stop (TTD's old default: stop at every station on the way);
  and it is not the station it last stopped at while still on it (so leaving a station never stops it there again).
  A train sent to a depot, or whose current order is a depot, stops nowhere on the way.
- **Where:** the train brakes so that its head halts at the far end of the platform row it runs along: the end of
  the last platform tile of that station in its way. A train longer than the platform still halts there, its tail
  outside. It looks for that point within its route ahead (about four tiles, more than the fastest engine's braking distance).
- It stands 90 ticks (3 seconds, the placeholder for loading), counts one stop, then:
  - if the station was its order's target, the next order becomes current;
  - it checks the way to its (new) destination both ahead and behind and turns round in place when the way behind is
    shorter (TTD checks this when a train leaves a station), then leaves. At a terminus the way ahead is blocked, so
    it turns.

## Depots in orders

- A depot order: the train drives in, and then out again for its next order.
- "Send to depot": the nearest depot the train can reach, ahead or behind (it turns round if behind is shorter), or
  as a second try one it reaches by turning at a dead end. None: refused ("No depot can be reached from here"). Sending again while on the way cancels it. On arrival it
  stays inside, stopped. Its order list is kept; the current order stays.
- **To the depot, head to head** (s3d-core-c, the decision after the newcomer's jam,
  the notes of step 3d-newcomer; our comfort: a depot it can actually reach; s3d-core-d: what counts as the jam). When
  the way ahead is held by a train that faces this one (each waits for the other) and the way to the depot ahead (the
  plain way, else the one that turns at a dead end) runs over track **the jam** holds, the train turns round at once and
  goes to a depot behind it (the plain way, else one it reaches by turning at a dead end), in one command.
  - **The jam** is the facing train and every train whose waits lead to either of the two (a train queued behind one
    of them). A train that waits on none of them is no part of it: it passes through, and track it holds for a moment
    neither blocks the way ahead nor the way behind. The turned train meets it as any train does, at a signal, and
    waits there until it has passed.
  - A way behind that runs over track the jam holds counts as none: it would turn at a dead end and come back through
    the facing train, or run head on into a train queued behind, a second jam.
  - With no depot behind the command is refused: "The depot ahead lies beyond a train that faces this one, and no
    depot lies behind" (`depot_beyond_train`), and the train is left as it stands.
  - A train turned round by hand first has a way ahead that no longer runs into the jam, even in the same tick (when
    its waits still name the other train): it chooses as before.
  - Everywhere else the choice is as above, unchanged.

## Start, stop, turn round

- A train in a depot is stopped until started; started, it drives out. Any train can be stopped where it stands (it
  brakes to a halt) and started again.
- Turn round: the train reverses in place as at a dead end (TTD's classic flip: the engine jumps to the other end),
  even while running (speed drops to 0). Not while any part is in a depot.

## Finding the way

- **When:** the train keeps a short route ahead (about four tiles; 1a: three). Each time it extends that route past a
  junction (more than one way on), it searches from each branch to its destination and takes the branch with the
  shortest way. It also checks its whole way (ahead and behind) when its order changes, when it leaves a station or
  depot, after it turns round, and, while lost, whenever track, stations or depots change.
- **The search** (A*, our own): nodes are runs of track between junctions (a run without a choice is followed in one
  go, piece by piece). Cost is the length in track units, plus a tile's length for each 90-degree joint, plus half a
  tile for each platform tile of another station it runs through. The estimate to the goal is the larger of the x and
  y distance to the destination's tiles (never more than the true length, so the first way found is the shortest).
  The goal is any platform tile of the destination station, or the destination depot's tile entered through its
  exit. A train does not plan to turn round at a dead end or in a depot on the way (TTD's planner does not either),
  except as a second try: when no direct way exists, the search is run again allowing a turn at a dead end (or in a
  depot) for four tiles' cost; a way found so is followed and the train is not lost. (Our addition, so that "No
  track leads to Elmbridge" is only said when it is true; TTD would call such a train lost.)
- **Ties** go to the branch that comes first in piece order; the open list is ordered by (estimate, cost, node key,
  insertion count), a strict order, so every platform picks the same way.
- **Bounds:** a search stops after 4,000 junction nodes or 100,000 pieces walked, whichever comes first. Searches run
  only at junctions, not every tick; a train between junctions costs nothing. The test `route_cost_250_trains`
  measures it on a 512 x 512 map with 250 trains on 24 lines of 494 tiles joined at both ends (2026-11-21 on the build PC:
  ten minutes of play in 0.8 s, 0.045 ms a tick for everything the trains do; 2,941 searches, 690 pieces walked a
  tick on average, the largest search 10,322).
- **No way there (lost):** when neither ahead nor behind leads to the destination, not even by turning round at a
  dead end on the way, the train is lost ("No track
  leads to Elmbridge"). It keeps moving like a lost TTD train: at a junction it takes the branch whose search came
  closest to the destination (by the estimate), at a dead end it turns round. Whenever the track changes it checks
  again, and finds its way as soon as there is one.
- **No orders:** it roams as in 1a (a random branch at each junction, the core's own generator).
