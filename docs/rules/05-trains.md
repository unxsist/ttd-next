# Trains in step 1a

**Changed in 1b** (`08-depots-and-vehicles.md`, `09-orders-and-routes.md`): trains come from depots and have any
length (one engine and 0 to 15 wagons, half a tile each); top speed, acceleration and climbing come from the
engine's power and the train's weight; at a junction a train with a destination takes the branch on the shortest way
(random only without orders); trains stop at stations; at most 250 trains; a train gets the lowest free number as
its id. What follows is still true for the 1a placing tool and for everything not named here.

Our own rules, after the plan (section 6) and how OpenTTD behaves (`docs/mechanics/03-train-movement.md`
section 2). Code: `core/src/trains.cpp`.

## Placing and removing

- Click a piece: a train (a tank engine and three wagons: coal wagons for odd ids, coaches for even ids) appears with
  its head at the far end of that piece in the chosen direction, the rest of it on the track behind (following, at
  each junction behind, the first continuation in piece order). If the track behind is too short, the train is pushed
  forward along the track ahead. If there are not two tiles of track in all: "There is not enough track here for a
  train." At most 16 trains.
- Remove by id. Placing and removing are undo steps; undoing a placement removes that train wherever it is now.
- Placing uses no random numbers, so `test` and `exec` agree and undo restores the exact state.

## Moving

- Length: four vehicles of half a tile, two tiles of straight track (`kTrackUnit` units each).
- The head moves along the pieces in fixed-point units. A route is chosen ahead of the head, about three tiles: at
  each join the next piece is drawn at random from the continuations (the core's own generator), 90-degree turns left
  out when they are not allowed. The route ahead is checked every tick and re-chosen from the first step that no
  longer exists; a dead end ahead is looked at again every tick (new track there is used).
- Inside a bridge or tunnel the train simply advances along the axis.
- Speed (placeholders, in tiles a second): top 1.2 (about 70 km/h at 16 m a tile); on a rising ramp (head going up) the top is three quarters; while
  any joint inside the train or ahead within braking distance is a 90-degree joint, at most a third. Accelerates to
  the top in about 6 seconds, brakes in about 2 to the limit or to a stop.
- Dead end: the train brakes to stop with its head at the end of the last piece (the buffer stop), stands for half a
  second, then turns round in place as in TTD: the line is reversed, the old tail becomes the head, and the engine
  is again in front (it jumps to the other end, as TTD's classic reversal does).
- Trains pass through each other in 1a. Track under a train cannot be removed; land changes never move track ends,
  so they never affect a train.
