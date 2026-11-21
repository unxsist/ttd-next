# Depots and vehicles (step 1b)

Our own rules, after the plan (sections 3 and 4) and how OpenTTD behaves (`docs/mechanics/10-vehicles-lifecycle.md`
section 2, `03-train-movement.md`). Code: `core/src/stations.cpp` (depots), `core/src/vehicles.cpp`,
`core/src/trains.cpp`.

## Depots

- One tile, with its exit on one of its four edges. The tile carries the straight piece along the exit's axis; that
  piece joins track only at the exit edge. Behind the back wall the depot has an inside (8 tiles of virtual track,
  enough for the longest train) where a train drives in and out of sight.
- Ground: as a platform along the exit's axis (a level straight piece: flat, or a slope across it on a foundation;
  not at the water's edge). The tile must be free: no track, no structure, not under a bridge, not water, inside the
  map's inner area. Trees are cleared for their fee.
- **Joining pieces.** Building a depot also lays, on the tile in front of the exit, the corner or straight pieces
  that join the exit to every other edge of that tile where track already ends (that tile already has a piece
  touching that edge). Each such piece must pass the 1a piece rules; a piece that cannot be built is left out. Only
  plain track tiles get them (not platforms, bridge heads, tunnel mouths, depots). They are in the preview
  (`pieces_added`) and the price. If the tile in front has no track, nothing is laid. (OpenTTD's depot tool joins a
  new depot to the track in front of it this way.)
- Removing (`RemoveDepot`) is refused while any vehicle is inside or any train is on the depot tile (driving in or
  out). Orders for the depot are deleted from every list. The joining pieces stay (they are ordinary track).
- Undo as for stations: refused when it would remove a depot with vehicles inside, a depot a train is driving
  through, or a depot that orders name.

## Driving in and out

- A train reaches the depot through its exit and drives in along the depot's piece and on into the inside. Once its
  last vehicle is behind the doors (the exit edge) it is inside: off the map, stopped or not as below. While any part
  is in, the train is held to a crawl (a quarter of its top speed), as TTD limits speed in depots.
- Coming out it starts with its head at the doors and the whole train inside, and drives out head first; vehicles
  appear one by one at the doors.
- What a train does when it is in:
  - sent there by "send to depot": it stays, stopped ("In depot");
  - its current order is this depot: the order is done, it moves to the next and the train leaves again;
  - anything else (it wandered in, as a roaming train may in TTD): it leaves again at once.
- A train inside that is not stopped drives out on the next tick.

## Vehicles

All on sale in 1b (years come in step 4). Our own names; placeholder numbers.

| Kind | Name | Price | Top speed | Power | Weight |
|---|---|---|---|---|---|
| tank engine | Linnet tank engine | 4,200 | 70 km/h | 400 kW | 45 t |
| tender engine | Kestrel tender engine | 7,800 | 95 km/h | 750 kW | 82 t |
| coach | Four-wheel coach | 900 | | | 16 t |
| open wagon | Open wagon | 600 | | | 12 t |
| covered van | Covered van | 700 | | | 13 t |

Every vehicle is half a tile long. A train is one engine and 0 to 15 wagons; at most 250 trains (loose rows count).

## Buying, selling, cloning

- **Buy** (in a depot, the depot must exist): an engine starts a new train, stopped, inside the depot. If the depot
  holds a loose row of wagons, the new engine picks the newest such row up (the plan asks for this; in TTD the player
  drags the wagons on), as long as the train stays within 15 wagons. A wagon joins the end of the newest stopped train
  in the depot (engine or loose row); when there is none it starts a loose row. When that train already has 15 wagons:
  "A train can have at most 15 wagons".
- A new train gets the lowest number no other train has (TTD's unit numbers). Its id is that number.
- **Sell** a whole train: it must be inside a depot and stopped ("The train must be stopped inside a depot"). Sell
  its last vehicle: the same; selling the last vehicle of a one-vehicle train sells the train. Selling an engine
  from the front is not possible (only the last vehicle). Refund: the full price (no ageing yet).
- **Clone**: a copy of the train's vehicles and orders (copied, not shared), stopped, in the given depot, or with
  depot 0 in the depot the original is inside ("The train must be stopped inside a depot" otherwise). The price is
  the sum of its vehicles. A loose row of wagons cannot be cloned.
- None of these are undo steps.

## Speed

- A train's top speed is its engine's. Its power is the engine's; its weight is the sum of all its vehicles.
- Acceleration per tick grows with power and falls with weight: power / weight times a constant, at least a
  minimum step. The 1a train (tank engine and three wagons) reaches its top in about 6 seconds as in 1a; a long train
  behind the same engine takes several times longer.
- Climbing (the head on a rising ramp): the top speed is cut to a share that falls with weight per power, between a
  quarter and the whole top; the 1a train still climbs at about three quarters.
- Braking is fixed (as 1a), the 90-degree slow-down and the dead end as 1a.
- Starting and stopping where it stands: a stopped train brakes to a halt and stays there ("Stopped").
