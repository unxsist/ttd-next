# 02. Track and building

Status: draft 1, ready to implement for M2. Builds on spec 01 (formation, deck, bore).
Signals are in spec 04, stations in spec 06, roads in spec 14.

## 1. Purpose

Laying railway: the pieces a tile can hold, how they join into junctions, how a line crosses
valleys and hills, what it all costs, and how it is taken away again. This is the heart of the
**building networks** hook. Our additions are the things OpenTTD players have asked for
longest: one drag that shows the finished line with its earthworks, bridges, tunnels and price
before anything is spent, and an undo.

## 2. How OpenTTD does it

Sources read: `src/track_type.h`, `src/track_func.h`, `src/rail.h` (`RailBuildCost`,
`RailClearCost`, `RailConvertCost`, `RailMaintenanceCost`), `src/rail_cmd.cpp`
(`CmdBuildSingleRail`, `CmdRemoveSingleRail`, `CheckTrackCombination`, `ValidateAutoDrag`,
`CmdRailTrackHelper`, `CmdBuildTrainDepot`, `CmdConvertRail`), `src/tunnelbridge_cmd.cpp`
(`CmdBuildBridge`, `CheckBridgeAvailability`, `CalcBridgeLenCostFactor`, `CmdBuildTunnel`),
`src/bridge.h`.

**Pieces.** A rail tile holds any subset of six track pieces. Two are straight and run across
the tile from the middle of one edge to the middle of the opposite edge, one per axis. Four
are short diagonals, each joining the middles of two adjacent edges and so cutting off one
corner. Any combination may be built. Pieces that touch or cross "overlap"; the only pairs
that do not are the two pairs of parallel diagonals, which are two independent tracks sharing
a tile. There is no switch object: a junction is simply a tile where pieces meet at an edge,
and a train arriving there may continue on any piece that leaves from that edge. Each piece
has two directions of travel, and most of the code works with "piece plus direction".

**Turns.** A train moving from a diagonal piece onto the diagonal that turns the other way
makes a 90-degree turn inside two tiles. A setting forbids these for trains; when it is off
they are allowed with a heavy speed penalty. Experienced players switch them off.

**Building one piece.** The command names a tile, a rail type and a piece. What happens
depends on what the tile is:

- Already railway of the same owner: the piece is added if the types are compatible, no train
  is on a piece it would touch, and the slope still admits a foundation for the new set of
  pieces. If the tile has signals and the new piece would overlap, the signals must go first
  (or are removed automatically when the caller asks for that). If the existing type is a
  lesser one that the new one's engines can still use, the tile is converted on the way.
- Road: a level crossing is made if the road is a plain straight piece at right angles to the
  track, not one-way, the tile can be flat, no vehicle is on it, and neither the rail type
  nor the road type forbids crossings. Missing road halves are completed and charged.
- Anything else: the tile is cleared (paying the clearing price; this fails on houses,
  industries and other companies' property) and becomes railway.

The price is the rail type's price per piece (a base price times a multiplier of the type),
plus one foundation fee if the tile newly needs a foundation, plus clearing.

**Dragging.** The build tool sends a start tile, an end tile and a starting piece. The two
tiles must lie on one of four lines: either axis, or either diagonal. The command walks from
start to end building one piece per tile, alternating between the two parallel-facing
diagonal pieces on a diagonal line. Pieces that already exist are skipped. On the first real
obstacle after at least one success it stops and keeps what it built; an option makes it fail
outright instead. The "autorail" tool chooses among the four lines from where the pointer is
inside the tile. Holding one key shows the estimated cost instead of building; another turns
the same drag into removal. There is no preview of the result beyond a highlighted line of
tiles, and no knowledge of slopes in the drag: a line across a hillside builds what it can
and silently stops.

**Removing.** Removing a piece needs ownership and no train on it. Signals on it are sold. If
a train had reserved a path over it, the reservation is released and the train tries to find
a new one. A level crossing reverts to plain road. Removal pays money back: the "clear rail"
price is negative, capped so that it never exceeds three quarters of the build price.

**Rail types.** Each type carries a price multiplier, a maintenance multiplier, a top speed
(or none), a factor for speed in curves, an introduction date, and two compatibility sets:
whose vehicles may run on it, and whose vehicles get power on it (electric engines can roll
onto plain track attached to other engines but get no power). Converting track from one type
to another costs a fraction of the new type's price plus any difference when the types are
related, and never more than removing and rebuilding.

**Depots.** One tile, one exit. It needs flat ground or a foundation, and the exit may not
face up a slope. Trains inside are not on the map at all: a depot holds any number of trains
of any length. Buying, selling, refitting and servicing happen there.

**Bridges.** A bridge is straight along an axis between two end tiles at the same height.
Each end tile is either flat or slopes suitably, and the ramp is part of the end tile. The
span passes one level or more above what is underneath: bare land, water, track, road and
some objects may be under it, buildings may not. A bridge may cross over another only at a
different height and on the other axis. Bridge kinds differ in price factor, speed limit,
shortest and longest span, and year of availability; the player picks one from a list after
dragging. The price is the end-tile clearing, the track or road along it, and the kind's
price factor times a length factor that grows faster than length (each further tile costs a
little more than the last), so long bridges are disproportionately dear. A bridge can be
replaced in place by a better kind.

**Tunnels.** A tunnel starts on a tile that is a plain incline, heading into the hill. The
command walks straight on at the starting height until it reaches a tile whose ground is back
at that height; that tile becomes the other mouth, and if its slope is not the mirror image of
the first the land is terraformed to make it so. A tunnel cannot meet another tunnel at the
same height, and its length is capped by a setting. The price per tile compounds: after each
tile a fraction of the running total is added on top, with the fraction eased for very long
tunnels. Long tunnels become very expensive very quickly.

**The inside of a bridge or tunnel is not map.** Only the two end tiles hold state. A vehicle
between them is flagged as being "in the wormhole" and simply advances along the axis. This
is why nothing can be on a bridge or in a tunnel: no signal, no junction, no curve, no
station, no gradient. A long bridge or tunnel is one block and takes one train per direction
of signalling at a time.

**Quirks players know.**

- No undo; removal refunds only a little.
- Tunnels need a hill with a clean incline at exactly the right height on both sides. "Site
  unsuitable for tunnel" is one of the most common newcomer errors.
- Bridges and tunnels throttle a busy main line because they cannot hold signals.
- A slow bridge kind silently limits every train that crosses it. New players do not find out
  why their express crawls.
- Drag-building across uneven ground stops without saying where or why.
- A depot swallowing a 20-wagon train is accepted, but nobody loves it.
- Removing track under an approaching train strands it; it reverses on the spot.

## 3. What we keep, what we change, and why

| Keep | Why |
|---|---|
| Six pieces per tile, joined at edge midpoints, any combination, junctions formed by pieces meeting | This is the junction puzzle the plan keeps ("a readable tile grid and the junction puzzle that comes with it"). |
| The two pairs of parallel diagonals as independent tracks | Dense diagonal main lines are a signature of good OpenTTD building. |
| Rail kinds with price, speed, compatibility and power | Needed for 1850 to 2050 (M4). |
| Level crossings as a tile holding one straight track and one straight road | Simple and familiar. |
| Removal gives a little money back | Familiar; keeps re-planning cheap. |

| Change | Why |
|---|---|
| 90-degree turns do not exist | The renderer draws real curves (plan: "same grid rules, smooth curves on screen"); a zero-radius corner cannot be drawn or driven. Most players forbid them anyway. |
| Bridges and tunnels are ordinary track on a deck or bore layer, tile by tile | Removes the wormhole. They can carry signals, hold several trains, and climb. Throughput limits on bridges are an accident of the old map format, not a design. |
| No "start on an incline" rule for tunnels; no "same height" rule for bridge ends | With formation levels, a tile is a cutting, a tunnel, an embankment or a viaduct by arithmetic (spec 01). The player drags a line; the ground decides the structure. |
| One drag with up to one bend, a solved vertical profile, a ghost of the finished line, and an itemised price | Plan M2: "smooth-grid rail tool with ghost preview and cost". The preview is what makes the building hook work for the benchmark player. |
| A build is all or nothing and always equals its preview | No half-built lines, no silent stops. |
| Track under or ahead of a train cannot be removed, but can be marked to go as soon as it is free | With real braking distances (spec 03) a reserved path is a safety promise. The mark keeps the player from having to wait and click again. |
| Undo, with refund by difficulty tier | Plan decision. |
| Bridge cost follows height, tunnel cost follows length almost linearly | Costs the player can predict from what they see. OpenTTD's compounding tunnel price exists to stop cheap map-spanning tunnels; our length cap and a mild surcharge do that. |
| Slow structures tell you | The speed limit of every bridge kind is on the ghost and in the train's "Why?". |

## 4. Our design

### 4.1 Nodes, pieces, headings

A tile has four **nodes**: the midpoints of its N, E, S and W edges. Leaving a tile by its E
node means entering the eastern neighbour at that neighbour's W node, and so on. A node has a
**level** (from the formation, deck or bore that carries the track there). Two pieces in
adjacent tiles are connected when they end at the same edge midpoint at the same level. That
is the only connection rule, for surface, deck and bore alike.

A **piece** joins two nodes of one tile:

| Piece | Joins | Length (mm) | Headings |
|---|---|---|---|
| `WE` | W and E | 8,000 | east, west |
| `NS` | N and S | 8,000 | north, south |
| `NE` | N and E | 5,657 | south-east (N to E), north-west |
| `ES` | E and S | 5,657 | south-west (E to S), north-east |
| `SW` | S and W | 5,657 | north-west (S to W), south-east |
| `WN` | W and N | 5,657 | north-east (W to N), south-west |

A piece with a direction of travel is a **directed piece**. It has one of eight headings.

**Continuing.** A train leaving a tile through a node may continue on any piece of the next
tile that starts at that node and whose heading differs from the train's current heading by
0 or 45 degrees. A 90-degree difference is never allowed. In practice the only forbidden move
is from a diagonal straight onto the diagonal that turns the other way.

**Conflicts.** Two pieces on the same layer of a tile **conflict** when they share a node or
cross: every pair except `NE` with `SW`, and `ES` with `WN`. Conflicting pieces can never be
used by two trains at once (spec 04).

Names for what a tile's pieces form, used by the UI and by pricing:

- **Turnout**: two pieces of a tile that share a node. A train entering through that node
  has a choice. A tile has as many turnouts as it has pairs of pieces sharing a node.
- **Diamond**: `WE` with `NS`, the only pair that crosses without sharing a node. No route
  leads from one to the other.
- **End**: a node where a piece ends with nothing connected. The renderer puts a buffer stop
  there. Trains stop short of it (spec 03).

### 4.2 What a tile may hold

- A **flat** formation may carry any subset of the six pieces.
- An **inclined** formation carries exactly one straight piece along its incline (spec 01).
- A **deck** or **bore** tile carries exactly one straight piece along its axis, flat or
  inclined by one level. No diagonals, turnouts, stations, depots or level crossings on decks
  or in bores in this version.
- Every piece records its **rail kind** and owner. All pieces of a tile's surface share one
  owner and one rail kind. Different companies never share a tile's track.
- A piece has the flags and state the other specs need: reserved-by (spec 04), signals at its
  ends (spec 04), platform (spec 06), `closing` (4.5).
- Every tile carries a **change stamp**: the sequence number of the last command that changed
  anything on it. Undo uses it.

### 4.3 Rail kinds

Content data, one record per kind: name, first year, last year sold, price factor (‰ of the
base track price), upkeep factor, top speed (or none), curve factor (spec 03), electrified or
not, which vehicle track classes may run on it, whether level crossings are allowed. M2 has
one kind (steel rail, about 1905). The rules here do not depend on how many there are.

### 4.4 Building track

One command, `BuildTrack`, carries a rail kind and an explicit list of items. Each item is:
tile, layer (surface, deck, bore), piece, and the level description for that tile (flat at
`L`, or inclined with direction and low level `L`), plus the bridge kind for deck items. It
may also carry signals to place (spec 04). The command never chooses anything itself: the
tool decides and the simulation checks. That keeps validation deterministic and makes the
build equal the preview.

Validation, item by item in list order, against the map as changed by the earlier items of
the same command. The first failure rejects the whole command with its reason code and tile.

1. The tile is inside the map and not in the locked outer ring.
2. Ownership: the tile is unowned, or owned by this company, or is a public road tile (for a
   level crossing, 4.7). Houses, industries, other companies' property and objects are never
   cleared by this command.
3. Layer rules of 4.2 and structure rules of spec 01: the formation, deck or bore named by
   the item is legal for the ground. If the tile already has a formation on that layer, the
   item must name the same one, and adding the piece must not break 4.2 (a second piece on an
   inclined tile is refused).
4. Rail kind: existing track on the tile must be this kind, or the command is refused with
   `mixed_rail_kind` (convert first, 4.5).
5. No train occupies any piece on that layer of the tile.
6. The piece does not exist yet. An item for an existing piece is skipped without error and
   without charge, so dragging over your own track is harmless.
7. The company can pay the total (spec 12).

Pieces need not connect to anything; a later command may join them.

Execution creates formations, decks and bores as needed, clears cover, adds the pieces, stamps
the tiles, charges the price as "construction", and writes an undo record (4.9).

### 4.5 Removing, closing, converting

`RemoveTrack` takes a list of (tile, layer, piece).

- A piece that a train occupies or has reserved cannot be removed (`train_using_track`).
- Otherwise it is removed with its signals. A layer left with no piece loses its formation,
  deck or bore. A level crossing reverts to road. The company receives the salvage value
  (4.8).
- `RemoveTrack` has an option `when_free`. Pieces that cannot go now get the flag `closing`:
  no new reservation may include a closing piece, pathfinding treats it as absent, and the
  simulation removes it (with salvage) in the first tick in which it is neither occupied nor
  reserved. A second command can cancel the flag.

`ConvertTrack` changes the rail kind of a list of tiles. Refused if a train that may not run
on the new kind is on or has reserved any of them. Price in 4.8.

### 4.6 Decks and bores

**Bridge kinds** (content data): name, first year, structure price per tile, extra price per
level of pier height, maximum pier height, top speed, whether it may stand in water. The
tool picks the cheapest available kind that satisfies height and the fastest rail kind's
speed unless the player chose one. Starting set for the temperate world, to be drawn by art:

| Kind | From | Per tile | Per level of height | Max height | Top speed |
|---|---|---|---|---|---|
| Timber trestle | 1850 | ¤350 | ¤40 | 12 | 50 km/h |
| Masonry arches | 1850 | ¤700 | ¤90 | 30 | 110 km/h |
| Iron and steel truss | 1870 | ¤900 | ¤60 | 40 | 160 km/h |
| Concrete | 1935 | ¤1,100 | ¤50 | 40 | none |

Pier height of a deck tile is the deck's lowest height on the tile minus the lowest ground or
bed vertex under it. A deck tile over open water or a bank costs 50 % more (foundations in
water). There is no limit on bridge length.

A deck run needs no special end tiles. Where the deck level meets ground within reach, the
next tile is simply an ordinary formation at the same node level; the renderer draws the
abutment. All tiles of one continuous deck run that are built by one command share a kind;
runs built at different times may differ.

**Tunnels.** A bore tile costs `TUNNEL_TILE` times `(100 + 2k) / 100`, where `k` is its
distance in tiles from the nearer end of its continuous bore run (0 for a mouth tile). Each
end of a run costs `TUNNEL_PORTAL` once. A run may be at most `TUNNEL_MAX = 200` tiles.
Because a mouth can be anywhere the cover rule allows, a tunnel no longer needs a hill face
of a particular shape; a line that runs into rising ground becomes a cutting, then a tunnel,
by itself.

Extending a run later re-prices nothing already built; the new tiles use their distance from
the nearer end of the run as it will be after the command.

Decks and bores can carry signals. Their pieces are reserved and occupied like any other.
Speed limits: the bridge kind's top speed applies to every piece of the deck run. Tunnels
have no limit of their own.

### 4.7 Level crossings

A level crossing is a flat surface tile with one straight track piece and one straight road
piece at right angles, and nothing else. It is created by building `WE` track across a plain
`NS` road tile or the reverse (and by building road across plain track, spec 14). Refused
when: the tile has any other piece, a turnout or a road junction, a road stop or a station;
the road is one-way; the rail kind forbids crossings (high-speed kinds); a vehicle is on the
tile. The road keeps its owner; the track belongs to the builder. How the crossing closes
for a train is in spec 04; what road vehicles do is in spec 14.

### 4.8 Prices

Base prices, before the rail kind's factor, the difficulty factor and inflation.

| Item | Price | Note |
|---|---|---|
| Straight piece | ¤100 | The anchor for every other construction price in the game. |
| Diagonal piece | ¤71 | Same price per metre. |
| Turnout, per pair of pieces forming one | ¤150 | Points cost more than plain track. Charged when the second piece of the pair is added. |
| Diamond | ¤100 | Charged when the second piece is added. |
| Level crossing | ¤200 | Gates and decking. |
| Earthworks | `EARTH_UNIT` (¤40) per corner-level | Spec 01. |
| Clearing | by cover | Spec 01. |
| Deck tile | kind's per-tile price + per-level price x pier height, x 1.5 over water, plus the piece | 4.6 |
| Bore tile | `TUNNEL_TILE` ¤900 x (100 + 2k)/100, plus the piece | 4.6 |
| Tunnel end | `TUNNEL_PORTAL` ¤1,500 | Per end of a run. |
| Depot | ¤1,500 plus its track | Spec 10 covers what a depot does. |
| Convert rail kind | 15 % of the new kind's piece price, plus the difference when the new kind is dearer | Per piece. Never more than remove and rebuild. |
| Salvage on removal | 20 % of the piece price paid (rail kind factor included), nothing for earthworks, turnout and crossing surcharges, decks, bores or portals | Returned as negative construction cost. |

Upkeep of track is a company running cost and is defined in spec 12.

### 4.9 Undo

Every executed construction command (terraform, clear, build, remove, convert, signals,
stations, depots, roads) writes an **undo record** into the simulation state:

- the command's sequence number, company, tick, and the money it moved;
- for every tile it changed: the tile's complete previous content (all fields of spec 01 4.2,
  pieces, signals, station membership) and, for terraforming, previous vertex heights;
- side effects it caused elsewhere that must be reversed (council opinion changes of spec 08,
  salvage paid).

`Undo(sequence number)` is itself a command. It succeeds when:

1. the record exists and belongs to the company;
2. every tile in the record still has the change stamp that command gave it (nothing has
   touched it since), and every recorded vertex still has the height that command gave it;
3. no train occupies or has reserved a piece that the undo would remove or alter;
4. no vehicle or station cargo would be orphaned: a station part being un-built holds no
   cargo and no vehicle; a depot being un-built is empty;
5. the company can pay back any salvage it received (when undoing a removal).

It restores the recorded tile contents and heights exactly, reverses the side effects, and
moves money: the company gets back `refund ‰` of what the command cost (or pays back what it
received), by tier and by how long ago the command ran:

| Tier | Refund | Window |
|---|---|---|
| Sandbox | everything is free | records never expire |
| Cozy | 100 % | records never expire |
| Easy | 100 % within 90 s (2,700 ticks), then as plain removal | records kept 20 minutes |
| Medium | 75 % within 60 s, then as plain removal | 20 minutes |
| Hard | 40 % within 30 s, then as plain removal | 20 minutes |
| Godlike | as plain removal at any time | 20 minutes |

"As plain removal" means the undo still restores the map exactly, which is the convenience,
but pays only the salvage of 4.8. Time is simulation time: a paused game does not run the
clock down, fast-forward runs it faster.

Each company keeps its last 64 records. Older ones, and on tiers with a limit those older
than the limit, are dropped. Records are part of the saved game and of the state hash.

The UI's undo key undoes the company's newest record that passes the checks. If the newest
record fails a check, the key reports why instead of silently skipping to an older one.
Redo is not provided: the original command can simply be issued again.

Undo of a vehicle purchase is not a tile restore; it is the rule "a vehicle that has never
left the depot it was bought in sells for its full price" in spec 10.

### 4.10 The drag tool

This is a contract for the UI. The simulation's part is small: `Estimate(command)` runs the
validation of any command without executing it and returns the itemised price or the reason
code, tile and numbers of every failing item (not only the first; spec 13).

**Plan shape.** Press on a start, drag, release.

- The start snaps to the nearest node under the pointer: an existing end, a node on existing
  track (to branch off), or a free node of an empty tile.
- The route from start node to the pointer's node is the **dogleg**: a run in one of the
  eight headings, at most one 45-degree bend, then a run in the neighbouring heading. Of the
  two possible orders (bend early or bend late) the tool picks the one whose first heading
  continues the track the drag started from; if it started in the open, the one whose first
  heading matches the first movement of the pointer. A key swaps the order.
- A second mode places waypoints by clicking; each leg is a dogleg. Bends within one leg and
  between legs never exceed 45 degrees at a node; if the pointer asks for more the ghost
  shows the nearest legal route and marks the pointer as unreachable.

**Profile.** The tool gives every node on the route a level:

- The start level is fixed when the start is on existing track. The end level is fixed when
  the pointer is on existing track (the tool joins it) or when the player has set it with the
  raise and lower keys. Otherwise the end is free.
- Constraints: level change across a straight piece is -1, 0 or +1; across a diagonal piece
  0; a tile that will hold more than one piece, or lies under a planned station, is flat.
- Among the profiles that satisfy the constraints, pick the one with the lowest **score**:
  the real price by `Estimate`, plus `PROFILE_LEVEL_COST = ¤150` for every level climbed or
  descended, plus `PROFILE_BEND_COST = ¤200` for every change of gradient along the route.
  The two extra terms are not charged; they stop the tool from following every bump to save
  a little earth, because gradients cost trains speed for ever. Among equal scores pick the
  profile that is higher at the first node where they differ. (A shortest-path search over
  position and level does this exactly; the route is a line, so the table is route length
  by 256 levels at most.)
- Three modifier modes bias it: **follow the ground** (default), **stay level** (bridge and
  tunnel freely to keep the start level), and **explicit** (player sets the end level, and
  can pin intermediate nodes).

**Ghost.** While dragging, the world shows the finished result in the ghost material: track,
banks and cuttings, bridge piers, tunnel mouths, buffer stops, and any water or clearing
changes. Tiles that fail validation are red, and the first failing tile shows its "Why?"
sentence with its fix. Next to the pointer: the total price, red when the company cannot
pay, and one line per category that is not zero (track, earthworks, bridge, tunnel,
clearing). If a bridge kind with a speed limit below the rail kind's is used, the limit is
shown on the bridge.

**Release** sends one `BuildTrack` command. It is built only if nothing is red.

**Also on the tool.** A remove mode with the same dogleg (the ghost shows what goes and the
salvage). An upgrade mode (convert). Holding the estimate key freezes the ghost so the price
can be read without building. Auto-signals along the drag are specified in spec 04.

### 4.11 "Why?" sentences

| Code | Sentence | One-click fix |
|---|---|---|
| `not_yours` | "This land belongs to {owner}." | none |
| `building_in_way` | "A {house / industry / object} is in the way." | For a house: "Buy and demolish it (¤{n}; {town} will not like it)". Otherwise none. |
| `train_on_tile` | "A train is on this tile. Track can be changed once it has left." | "Build when clear" (re-issue automatically). |
| `train_using_track` | "{Train} is using or about to use this track." | "Remove when free" (the `when_free` option). |
| `needs_flat` | "A junction needs level track, and the track here is climbing." | "Flatten here" (re-solve the profile with this tile pinned flat). |
| `mixed_rail_kind` | "This is {kind A} track; you are building {kind B}." | "Convert the stretch to {kind B} (¤{n})". |
| `ground_too_low`, `ground_too_high`, `ground_uneven` | as in spec 01 | as in spec 01 |
| `no_clearance` | "The {track / road} below needs {n} m of headroom; the bridge here gives {m} m." | "Raise the bridge" (re-solve with the deck pinned higher). |
| `bridge_too_high` | "{Kind} can stand at most {n} m tall; here it would be {m} m." | "Use {other kind} (¤{n})". |
| `tunnel_too_long` | "A tunnel can be at most 200 tiles long." | none |
| `crossing_not_possible` | "A level crossing needs plain straight road meeting plain straight track." | "Bridge over the road instead". |
| `sharp_turn` | "Trains cannot turn 90 degrees. The tightest turn is 45 degrees per tile." | The ghost already shows the nearest legal route. |
| `cannot_afford` | "This costs ¤{n}; you have ¤{m} available." | "Borrow ¤{k}" when the loan limit allows (spec 12). |
| `undo_changed_since` | "This cannot be undone: {what} was changed here afterwards." | none |
| `undo_in_use` | "This cannot be undone while {train} is on it." | "Undo when free" |
| `slow_bridge` (inspector on a train, not a refusal) | "{Train} is held to {n} km/h by the {kind} bridge at {place}." | "Rebuild as {faster kind} (¤{n})". |

## 5. Test cases

1. **Continuation.** A train runs `NE` from N to E (heading south-east) and enters the
   eastern neighbour at its W node. There it may take `SW` from W to S (south-east, straight
   on) or `WE` (east, a 45-degree turn). It may not take `WN` (north-east, 90 degrees).
2. **Conflict table.** Of the 15 pairs of pieces exactly 2 do not conflict: `NE` with `SW`,
   `ES` with `WN`.
3. **Flat plain price.** Twenty straight pieces on flat open ground: ¤2,000. Twenty diagonal
   pieces: ¤1,420.
4. **Turnout surcharge.** Adding `WN` to a tile that has `WE` costs ¤71 + ¤150 (they share
   node W). Adding `NE` to that tile forms two more turnouts (with `WE` at node E, with `WN`
   at node N): ¤71 + ¤300.
5. **Dragging over existing track** charges only for the pieces that did not exist and
   changes nothing else.
6. **All or nothing.** A 30-piece command whose 17th item hits a house builds nothing and
   costs nothing. `Estimate` reports item 17 with `building_in_way`.
7. **Second piece on an incline** is refused with `needs_flat`.
8. **Viaduct by arithmetic.** A level drag at height 20 across a valley whose floor is at 8:
   tiles where the ground is 17 to 26 are formations (fill up to 3, cut up to 6), tiles
   where the ground is 16 or lower are deck. With masonry arches at pier height 12 a deck
   tile costs 700 + 90 x 12 + 100 = ¤1,880.
9. **Tunnel by arithmetic.** A level drag at height 10 into a hill: ground 11 to 16 gives a
   cutting, ground 17 and above a bore. A 21-tile bore run has distances 0, 1, ... 10, ...
   1, 0 from the nearer end, so the bore tiles cost 21 x 900 + 18 x 100 = ¤20,700; with two
   portals (¤3,000) and 21 pieces (¤2,100) the run costs ¤25,800.
10. **Signals in a tunnel.** A 60-tile bore run with a signal every 12 tiles lets a second
    train enter while the first is still inside (see spec 04 tests).
11. **Remove under reservation.** Removing a reserved piece is refused. With `when_free` the
    piece is flagged, the reserving train passes, and the piece is gone in the tick after its
    last axle clears and the reservation is released; salvage is paid then.
12. **Closing track is invisible to routing.** A train whose only route uses a closing piece
    reports "no route" (spec 05) rather than reserving over it.
13. **Undo restores exactly.** Build a 40-piece line through woods with two turnouts and
    earthworks; record the state hash before. Undo. The hash equals the one before the build,
    except for the command counter and the money when the tier's refund is under 100 %.
14. **Undo blocked by later change.** Build line A. Build a branch off one of A's tiles.
    Undo of A fails with `undo_changed_since`; undo of the branch succeeds; then undo of A
    succeeds.
15. **Undo refund by tier.** The same ¤10,000 build undone after 10 s returns ¤10,000 on
    Cozy and Easy, ¤7,500 on Medium, ¤4,000 on Hard. Undone after 120 s it returns ¤10,000
    on Cozy and the salvage value elsewhere.
16. **Paused undo clock.** On Medium, build, pause for five minutes of real time, undo:
    75 %.
17. **Level crossing.** `WE` across a plain `NS` town road: accepted, +¤200. Across a road
    junction: `crossing_not_possible`.
18. **Profile solver.** A `WE` route over tiles x = 0 to 9 on a plain at 10, except that the
    two vertices at x = 5 on the route's row are at 14 (a sharp ridge). End level free,
    default mode. Staying level costs 16 corner-levels of cut (¤640) and scores 640 above
    the track price. Humping over (up one in tile 4, down one in tile 5) costs 12
    corner-levels (¤480) but scores 480 + 2 x 150 + 3 x 200 = 1,380. The tool returns the
    level profile; the command costs ¤1,000 + ¤640.

## 6. Open questions

1. **Track centres.** Parallel straight tracks are 8 m apart, twice the real spacing. A
   double-track main line will look like two single lines. A "twin track" tile holding two
   parallel straights would fix the look but breaks the one-node-per-edge model. Needs the
   track spike's verdict (does 8 m spacing look wrong from the game camera?).
2. **Diagonals cannot climb.** As in OpenTTD, gradients exist only on straight pieces. Half
   levels at nodes would let a diagonal run climb at about 9 %. Worth it only if play-tests
   show hillside diagonals are a common frustration.
3. **Curves and junctions on bridges.** Excluded for now to keep the art set and the rules
   small. The layer model allows them later.
4. **Depots.** This spec prices a depot and leaves its footprint and behaviour to spec 10.
   Whether a train vanishing into a shed is acceptable in a game whose pitch is "the best
   diorama ever" is an art-direction question as much as a rules question.
5. **Buying houses.** The "buy and demolish" fix exists in OpenTTD as plain demolition with
   a council penalty. Its price and penalty are in spec 08.
6. **Bridge kind numbers** are placeholders until the art set exists; kinds must match what
   is modelled.

## Night 5: deterministic building

These rules apply to the player's track tool only. The map generator, the autopilot and scripted layouts call the same
functions without them (every rule is an option of `tool::DragOptions` that the game's tool turns on), so maps and the
balance tests do not move. Old saves load as they are: track that breaks these rules stays; only new building follows
them.

**Pieces and joints.** A line is made of straight and 45-degree diagonal pieces. At a joint it turns at most 45 degrees
(no 90-degree turn exists at all, see 4.1). A joint that is not on a big curve is a *kink*. Two kinks must stand at
least two pieces apart, and four pieces apart when they turn the same way: two kinks turning the same way close
together are a 90-degree corner in a couple of tiles, which trains cannot take and which looks wrong. The plan checks
this on the track as it would stand after the drag, including the track the drag joins, and refuses with "Too sharp:
two kinks here turn the same way ..." (`Err::KinkTooClose`). A turnout's diverging piece is not counted where the line
goes on straight beside it, so ladders and crossovers stay possible.

**Curves in three sizes.** Where a drag turns, it turns on a big curve of one of three fixed sizes: tight, normal and
wide. Ordinary track: 100, 200 and 400 m. A guideway: 400, 800 and 1,600 m (200 m near its stations, as before). By
default the drag takes the widest of the three that fits between its ends; a bend with no room for the tight one keeps
its 45-degree kink. Shift+T steps through "widest that fits", tight, normal and wide. A chosen size, and every
guideway, gets its curve without the player drawing it: when a leg of the drag is too short for the curve's tangents
(R x tan 22.5 degrees each side), the free end runs on along the leg until it fits, and the ghost shows the longer line.
An end that joins track never moves.

**Joining.** A drag that starts or ends within a tile of existing track joins it with points, at 45 degrees at most.
Where the end lands on a big curve or next to one, the join moves to the nearest node one to three pieces beyond the
curve's end, reached by the dogleg or, failing that, by a route that bends to arrive along the straight. A join never
runs the new line along the track it joins: a drag beside a line with both ends near it is not snapped onto it.

**Turning at a line's end.** A drag that starts at the free end of a line (or ends on one) and would turn there too
sharply for the kink rules, for example square off a line whose last piece is a single diagonal, is not refused: the
new line first runs straight on out of the end in the end's own heading until the kinks are far enough apart, then
turns (one or two 45-degree kinks, spaced as above, or a curve where one fits), and goes on to the target; into an end
it arrives the same way, straight in along the end's heading. Of the lines that keep the rules, the tool takes one that
stays clear of buildings, stations and depots and crosses roads only where it has room to bridge them, then one that
reaches the target, then the cheapest. When no legal line reaches a free target, the end stops at the nearest node
a legal line reaches, at most three tiles from it, and the ghost shows where. A drag pressed within two tiles of a line's
free end (with nothing nearer) and going on ahead of it, or square to it, continues the line from that end, so the next
drag from where the last one was released still joins. Where no legal line fits at all, the plan is refused with the
kink sentence above. (The first-line smoke of 17 November: out of the station east with a one-piece diagonal at the
end, then a quarter turn north, was refused and the line had a gap.)

**A second track.** Ctrl-drag beside a line lays a second track one track-spacing over on the side where the drag
began: the same straights a tile over, the parallel diagonals in the same tiles, at the line's own levels. A big curve
keeps its tiles to itself (no other track on them), so the second track stops before a curve and goes on after it; a
curved double line is laid as one double drag with kinks. It has no points; join it with the track tool or make a passing loop
(a plain drag beside a line; when the loop's points cannot go in, for instance because a train has reserved the line,
the plain drag lays the second track without them). "A train is on this track" now holds a new piece up only when a train holds (occupies or
has reserved) a piece the new one touches or crosses: a parallel diagonal laid in a tile whose other diagonal is
reserved goes ahead. (In the drag beside the line was snapped onto it at both ends and ran along it,
through tiles a waiting train had reserved; that is what fired the refusal while paused.)

**Depots and stations.** A depot placed beside track faces it and lays its own stub to it (a straight or one 45-degree
piece, meeting the line at points); turning it (T) only chooses among doors that join equally well, so it can no longer
be turned away from the line. (In the depot was joined; the train in it was electric and the line had no
wires, which the game reported as "the track does not connect". A train held in its depot by its rail kind alone now
says so: `WaitReason::NeedsWires`.) A station dropped on a line takes the platforms under the pointer, sized for the
longest train that calls on that line (trains of lines that stop at the stations joined to that track), not the
company's longest train anywhere; with no trains yet, five tiles.

**Roads.** A drag across a road goes over it on a bridge (6 m clear, straight over the road tiles, ramps on the line's
gradient) or under it in a tunnel where a hill carries it. With no room for either the drag is refused with how much
straight a bridge needs, and the fix "A level crossing" (or Alt held) crosses it on the level, square and on flat
ground as before. Motorways are only ever bridged.

**Trains at the end of the line.** Trains turn round at a buffer stop and at the last stop of a line, and the player
can turn a train round from its panel (see 03-train-movement.md, "Turning round").

**Towns and trees.** Towns never build on track or on the tiles a big curve passes over, and laying track clears the
trees from its tiles (see 08-town-growth.md).
