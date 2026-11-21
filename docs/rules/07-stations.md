# Stations (step 1b)

Our own rules, after the plan (the notes of step 1b-stations-and-trains section 2) and how OpenTTD behaves
(`docs/mechanics/06-stations-and-ratings.md` section 2). Code: `core/src/stations.cpp`.

## Building

- Command: a rectangle (two corner tiles, any order) and a direction, W-E (axis X) or S-N (axis Y). Every tile in the
  rectangle becomes a platform tile carrying one straight piece along the direction. A station tile holds that one
  piece and nothing else.
- **All or nothing, as TTD.** When any tile cannot take a platform the whole rectangle is refused; the outcome lists
  every problem tile in `tiles_refused` (the preview draws them red) and the first one's reason.
- Per tile, refused:
  - outside the map or on its outer ring;
  - water ("That cannot be built on water");
  - ground that a level straight piece along the direction cannot take: its two end edges must be at the same height
    (the 1a edge rule; a slope rising along the direction is "The land slopes the wrong way here"), and that height
    must not be 0 ("Track cannot end at the water's edge"). A flat tile is fine, and so is a slope across the
    direction (one side or one corner up); the foundation brings it level at the edge height (one fee per tile, as
    for track);
  - any track other than the one straight piece along the direction ("Remove the track here first"). That one piece
    alone is taken over: it costs nothing as track, the platform price still applies. Not while a train is on it
    ("A train is on this track");
  - a bridge head, a tunnel mouth, a depot, or a platform of another station or of the other direction;
  - under a bridge ("A bridge is in the way": no bridge over a platform, as the plan says).
  Tiles that already are platforms of the joined station with the same direction are skipped; a rectangle with
  nothing new in it is refused ("That track is already there").
- Since both tiles at an edge see the same edge height, the tiles of one row along the direction are automatically
  at one height: each row is level by itself. Rows side by side may stand at different heights.
- Trees on the new tiles are cleared for their fee.

## Joining

- A new part that touches an existing station by a tile edge (a new tile's edge neighbour is a platform of it) joins
  that station. Touching two different stations is refused ("This would join two stations"); the tiles touching the
  second one are marked. Touching none makes a new station.
- The station must fit in 16 x 16 tiles: the bounding box of all its platforms, old and new ("A station can be at
  most 16 by 16 tiles"). This is TTD's station spread.
- A station can mix the two directions (TTD allows it): direction is per tile.

## Names

- There are no towns yet. A new station is named by the core's own name maker: two invented syllable parts (a first
  part and an ending, our own lists) picked by a hash of the map seed, the station's id and a try counter, the first
  name no other station has. Deterministic, uses no random numbers (so the preview shows the same name the build
  gives). Towns take over naming in step 2.
- Rename: 1 to 32 bytes of UTF-8 after trimming spaces, unique among stations ("Another station already has that
  name"). Renaming is not an undo step.

## Removing

- `RemoveStation` takes a rectangle and removes every platform tile in it, its track included (as TTD's station
  removal rectangle). Tiles in it that are not platforms are skipped. Nothing to remove: refused.
- Refused while a train is on any of those tiles ("A train is at this platform"), all or nothing.
- When the last tile of a station goes, the station is gone and every order for it is deleted from every train's
  list (the train's current order follows: see `09-orders-and-routes.md`).
- Price: a refund per tile.

## Undo

- Building and removing are undo steps. Undo of a build restores the tiles exactly (track that was taken over comes
  back as plain track). Undo of a removal brings the station back with its name, and the order lists as they were.
- Refused ("A train is on this track") when a train stands on a tile the undo would change; refused
  ("Trains have orders for this: remove it with the remove tool instead") when it would make a station vanish that
  some train's orders name.

## Elsewhere

- Track building over a platform: its own piece is "already there"; any other piece "A station is in the way".
  Track removal skips platform tiles (they go with the station tool).
- Raise and lower: refused for any corner of a platform tile ("A station is in the way"), as for bridge heads.
- A bridge cannot pass over a platform and cannot have a head on one; a tunnel mouth cannot be on one.

## Prices (placeholders)

Platform tile 300, refund 75, plus foundations and trees as for track.
