# Signals (step 1c)

Our own rules, after the plan (the notes of step 1c-signals sections 2 and 3) and how OpenTTD behaves
(`docs/mechanics/04-path-signals.md` and `03-train-movement.md`, section 2 of each; their "our design" parts belong to
the old game and are not followed). Code: `core/src/signals.cpp` (placing, the drag, reading), `blocks.cpp` (blocks
and aspects), `reserve.cpp` (path reservation and trains at signals), `crash.cpp`, `suggest.cpp`, `hints.cpp`. The
contract with the game is `core/include/wb/signals.h`.

## Where a signal stands

- On one track piece of a plain track tile: a tile with one piece, or with the two parallel corner pieces (SW and NE,
  or SE and NW), each of which may carry its own signal. Not on a tile where pieces touch or cross (a junction or a
  diamond), a station, a depot, a bridge end, a tunnel mouth or a level crossing (TTD the same).
- A signal faces the trains running one way along its piece: **forward** (the piece's own direction, from its first
  edge to its second, `types.h`) or **backward**. Block signals may face both ways (a two-way pair on one piece). Path
  signals face one way only (TTD the same).
- A train the signal faces stops with its head at the end of the piece where it would enter it. Trains running the
  other way pass its back. (TTD stops a train in front of a path signal's tile and on a block signal's tile; we stop
  in front of the signal's piece for every kind, so a train always stands at the post. Tile-sized either way.)
- The post stands beside the track on the right-hand side of the trains it faces.

## Placing

- **Click:** on a piece without a signal, a signal of the chosen kind facing the trains for which the pointer is on
  their right. On a piece with a signal: the next facing (block kinds: both ways, forward, backward, both ways...;
  path kinds: forward, backward). **Ctrl+click:** the next kind with the same facing (block, entry, exit, combo, path,
  one-way path; a two-way block signal turned into a path kind faces forward). TTD's click and Ctrl+click.
- **Drag** (`BuildSignals`): from the start piece along the track towards the end tile, a signal on the first tile and
  then every N tiles (N from 1 to 16, default 4; TTD's signal density), all of the first one's kind and facing, the
  facing taken relative to the drag's direction of travel so it stays right through bends. If the start piece already
  has a signal, its kind and facing are used (TTD the same). The walk follows the track through bends, bridges and
  tunnels, and goes on over junctions as TTD's drag does: where more than one way leads on, it takes the one whose far
  end lies nearest the end tile (so a row along a line passes a turn-off or a depot's joining pieces, and a row dragged
  towards a branch takes the branch), the straighter of two equally near ways, and stops only when two ways are equally
  near and equally straight. It never goes into a depot. It ends at the end of the track or at the tile nearest the end
  tile. A tile on the way that cannot carry a signal (a junction or crossing tile, a platform, a bridge end) gets none:
  the count goes on over it and the signal goes on the next tile that can carry one. Signals on the way are replaced.
  One undo step. (Until 2026-11-22 the walk stopped at the first junction: a depot joined to a line cut a row.)
- **Remove:** `RemoveSignal` (both directions of a piece), the Remove tool's drag or Ctrl+drag (`RemoveSignals`, the
  same walk). Removing track removes its signals. Track that would touch or cross a piece with a signal cannot be
  added to its tile: "Remove the signals here first." (TTD the same.) Signals may be built, changed and removed under
  trains; trains re-check their way at once.
- Price: a placeholder 40 per signal direction (`Price::signals`), refunds half when removed. In goods: 5 timber for
  a new signal (`16-goods-and-stock.md`).

## Blocks

- A **block** is all track that can be reached from a point without passing a signal. Pieces that touch or cross on
  one tile are in the same block. A bridge or tunnel joins its two ends. A depot belongs to the block outside its
  doors. A piece carrying a signal is the border: it counts as part of the blocks on both of its ends.
- A block is **occupied** while any train stands on any of its pieces (a wreck too), **or** while a train's reserved
  path runs through it (our addition, so a block signal never lets a train into a path another train has reserved;
  TTD's block signals look at trains only, which makes mixing the two families risky there).

## Block signals and pre-signals

- **Block signal:** green when the block it leads into is free, red otherwise.
- **Exit pre-signal:** shows like a block signal. **Entry pre-signal:** red when its block is occupied; also red when
  the block has exit or combo signals leading out of it and every one of them is red; green otherwise (a block without
  exits behaves like a plain block signal). **Combo:** works as an entry for its own aspect and counts as an exit for
  the entry signals of the block before it. Combos can chain; a chain that loops back on itself counts as red.
  (TTD's pre-signal logic. TTD's special case for a two-way combo, which does not count its own other direction as an
  exit, is kept.)
- A train stops at a red block signal and goes on when it turns green. It never turns round at a red signal: modern
  OpenTTD's default (its "reverse at signals" setting is off). After a long wait the game says so in a hint.
- A train passing a block signal has no reservation beyond it.

## Path signals

- A path signal is red until a train **reserves** a path through it. A train that comes within its look-ahead of a
  path signal facing it asks for a path: the route finder (below) chooses the way, and the train reserves it piece by
  piece from the signal's piece to the next **safe place to stop**. If every piece is free, they are all reserved, the
  signal shows green for that train, and back to red once the train is past. If not, nothing is reserved, the train
  stops at the signal and asks again every 20 ticks (TTD's path back-off). A train that has waited 20 seconds asks every tick (ours:
  TTD's fixed order lets a train be passed over again and again by trains that come later; this keeps the longest
  wait at a busy terminus under two minutes).
- **A piece can be reserved** when no other train stands on it or on a piece that touches or crosses it on the same
  tile, and none of those pieces is reserved by another train. A bridge or tunnel inside is reserved as a whole.
- **Safe places to stop** (TTD's): in front of the next signal facing the train when the way into it is the only way
  on (a path signal) or on reaching any block-kind signal facing it; a depot; the end of the track (a buffer stop). The
  place must also be free: no piece of the tile beyond it that the train could enter may be reserved by another train.
  Stations are not safe places in themselves (TTD the same): signal a platform's end to make one.
- No safe place within 256 tiles along the way: the reservation fails, the train waits ("there is no safe place to
  stop beyond this signal"; the hint says to add a signal further on).
- Reserved pieces stay reserved until the train has passed them: a piece under the train is held by the train itself
  until its tail leaves it.
- **One-way path signal:** can never be passed from behind; to trains and the route finder its back is the end of the
  track (TTD the same). **Path signal** (two-way kind): can be passed from behind; the route finder adds a penalty.
- **Our addition:** a train whose head is in a block bordered by a path signal moves only on track it has reserved.
  Without a reservation (after turning round, after coming in past a block signal or a path signal's back, or on
  unsignalled track that a path signal borders) it reserves from where it stands, as if at a path signal, and waits
  until it can. TTD lets such a train run without a reservation, which is how mixed and half-signalled layouts crash
  there; with this rule a half-signalled layout runs safely or waits, and says why.
- After a long wait at a path signal the train keeps waiting (OpenTTD's default, as for block signals); the hint
  system speaks up instead (below).
- Changing the track or the signals under a reservation drops the reservations that now run over missing track or
  through a signal's back the wrong way; the trains holding them ask again.

## Leaving a depot

- TTD's rule: a train in a depot does not leave while the block outside its doors is occupied by a train. If that
  block is bordered by a path signal, it reserves a path from the doors instead and leaves only when it gets one.
  So on one unsignalled network, a second train waits in its depot until the first one is gone (TTD the same: that is
  why stations get signals).

## Finding the way with signals

- The search of `09-orders-and-routes.md`, with TTD's penalties added: entering the back of a one-way path signal is
  not possible; passing the back of a two-way path signal costs 10 tiles; a red block signal facing the train costs 2
  tiles; when reserving, a piece reserved or occupied by another train costs 10 tiles; a platform of the train's
  destination that another train holds anywhere along it costs 30 (2b: so a free platform wins over a busy one also
  when the train in it stands at the far end, and also when only the free platform has a signal at its end).
  Penalties, not bans, except the one-way back.

- **Where the way is chosen.** As in TTD, a train picks its branch at a junction when it comes to it, with the
  signals as they are then: on a map with signals the look-ahead's earlier choice is checked again within half a
  tile of the junction (every 4 ticks) and changed when the way is now better (a red exit pre-signal sends it to the
  other platform). Inside a reservation the way is fixed. Maps without signals choose as in 1b.

## Why a train waits (the plain status)

`train_wait`: at a path signal, the train whose reservation or body holds the first piece it could not get, and
whether that piece is on a junction ("Waiting for Train 4 to clear the junction"), on the destination station's
platforms ("Waiting for a free platform at Kellen"), or on the line ("Waiting for Train 4 to clear the line ahead");
at a block signal, the lowest-numbered train in the block, or "Waiting for a way out to clear" at an entry pre-signal
with all exits red; behind a wreck; crashed; in a depot that it cannot leave.

## Hints (our comfort)

Worked out from the state when asked (nothing saved):

- **Deadlock:** two or more trains each waiting for the next (a cycle in "waits for") for 20 seconds (600 ticks:
  shorter mutual waits clear by themselves and are no deadlock). The place is the first
  train's signal; the fix, when the helper knows the layout there, is its suggestion.
- **Long wait:** a train waiting at a signal for over 1,800 ticks (a minute), not in a deadlock.
- **No route:** a train that is lost (`TrainInfo::lost`).
- **No safe place:** a path signal with no safe place to stop beyond it within reach.
- **Crash:** while a wreck lies on the track: trains that meet on track without signals crash.
- **Depot blocked:** a train that has waited over 300 ticks in a depot for its block to clear.

## The helper's suggestions (our comfort)

`suggest_signals(tile)` looks at the track round the tile (about 64 tiles) and recognises one layout, then suggests
TTD players' rule of thumb with path signals only. A **junction tile** is plain track whose pieces touch or cross
(not the parallel corner pair). A **junction area** is the junction tiles joined by track, with a single plain tile
between two of them counted in (there is no room for a signal both sides could use). Its **legs** are the tracks
leading out of it.

- **Junction** (a branch, a merge, a diamond crossing, a cluster of them): on every leg, a path signal on the first
  tile within 8 tiles that can carry one, facing the trains coming in. None inside the area. A leg that leads to a
  depot needs none (a depot is a safe place). A leg without room before a platform or another junction: unusual.
- **Passing loop:** two junction areas of three legs each, two of which run to the other area (the loop's two tracks):
  the junction rule at both ends. The signals on the loop tracks face the single track ahead (`LoopEntry`), the ones
  on the single track face into the loop.
- **Terminus and through station:** an exit path signal on the first tile past each platform end that leads on, if it
  is plain track that can carry one, facing the trains leaving; an entry path signal on every leg of the platforms'
  fan (the junction area within 8 tiles of the platform ends) that does not lead back to the station, facing in.
  Without a fan, the entry goes on the second tile past the platform that can carry one. Open ends on opposite sides
  make it a through station.
- **Double line:** plain straight track with a parallel straight track beside it: one-way path signals every 4 tiles
  on both, each in its direction of travel: the direction of a one-way signal already on that track, else right-hand
  running (eastbound on the south track, northbound on the east track). This is a guess when nothing tells it. The
  first one stands 4 tiles past the junction or station the stretch leaves, so a train waiting there keeps its tail
  out of the junction (TTD's "leave a train length after a junction"). Signals standing on a plain tile counted into a
  junction area are suggested for removal (`Suggestion::remove`).
- Pointing at plain track up to 4 tiles from a junction area or a station gives that layout. A junction area whose legs
  reach a platform within 8 tiles is that station's fan.
- Anything else, including plain single track in the open that ends nowhere (signals in the middle of single track
  do not help: trains meet nose to nose between them): "This layout is unusual: signal it by hand."
- Known limits: diagonal double lines are unusual; a junction right against a platform has no room for an exit
  signal (trains still reserve from the platform, by the rule above); the helper does not judge whether a layout can
  deadlock (single track with more trains than places to pass does, in TTD too).

`PlaceSuggested{tile}` places exactly what `suggest_signals(tile)` shows as one undo step.

## The helper proposes the missing passing place (night of 2026-11-23)

Signals cannot make two trains pass on one track. The first railway every player builds is one line between two
stations of one platform each, and its second train is why Signalling is researched. So where the trains have no
place to pass, the helper's suggestion carries **track as well as signals**: the passing place, drawn as a ghost and
built with its signals by the same `PlaceSuggested`, one undo step, `test` equal to `exec`. Track and a station's first
eight platform tiles are free; each new signal costs what a signal costs (`16-goods-and-stock.md`).

- **A terminus with one platform at the end of a single line** (one platform row, one open end, no fan), when the line
  from it comes to the next station (its platform or its fan) with no passing loop or branch before it, or to a loop
  the work built (signalled the lean way, below): **a second platform** beside the first, as long as the first, joined to the line on the second tile past the platform end (a
  straight tile after the new platform, a corner tile beside the line, a corner piece on the line), so both platforms
  keep a plain tile at their end for a signal. Where that second tile cannot take the junction (the line bends there,
  or it is a crossing or a structure), the join is on the first tile past the platform (then the first platform has no
  room for its signal: trains still reserve from the platform). On the side where it can be built, the land adjusting
  as it does for any station and track; where both sides can, the side that costs less land and clearing (a tie: the
  south or west side). Signals standing on the tile that becomes the junction go. **Its signals:** a path signal at
  each platform's end, facing the trains that leave. None facing in: on a single line a train waiting outside a full
  terminus stands in the way of the train that must leave it. Without that signal an arriving train reserves its way
  from the passing place before (a loop, or the other station's platform) right into a free platform and waits there
  until it can. (TTD players signal single lines the same way.) With a branch on the line, or a loop built by hand
  (bare, or signalled with all six signals), the terminus keeps the answer above, as in step 1c.
- **A plain single line** pointed at more than 4 tiles from a station or junction, when the stretch through the point
  runs between two stations or junctions (either may be a depot's joining tile): **a passing loop.** Its standing room
  is the longest train on the map plus a tile, at least three tiles; the loop takes that plus two tiles of the line.
  It goes on a straight part of the stretch, as near the stretch's middle as it fits, keeping four plain tiles to a
  station (room for that station's second platform and two tiles between the junctions) and two to a junction; on the
  side that can be built (as for a platform). **Its signals:** a path signal at both ends of both loop tracks, facing
  the single track ahead; none on the single track facing in (a train standing there would block the loop it waits
  for). A stretch too short for a loop, or with no room on either side anywhere, gives the proposal of the nearer
  station at its ends that has one; when neither has, the nearer station's own signals.
- **A deadlock's place** is asked like any other tile: the hint's fix is whatever the helper answers there, a proposal
  included. **A depot** pointed at (and the hint of a train held in its depot) gives the answer of the nearest station
  along the line outside its doors that has a proposal, else of the junction at its doors. **A depot joined to a
  single line is no junction to signal**: a signal on each side of its joining tile (the junction rule) lets two
  trains stand nose to nose on the line. Pointed at, the joining tile answers for the line: the nearest station's
  second platform, a loop, or the stations' own signals; a line that ends nowhere keeps the junction rule.
- A junction area belongs to the **nearest** station as its fan (a short line reaches the stations at both its ends
  within 8 tiles), and a loop the work built is never a station's fan, however near it lies.
- **Where no passing place fits:** `Layout::SingleLine`, not known, with the thing in the way as an ordinary reason
  (`Suggestion::blocked`: "A house stands here.", "That cannot be built on water.") and its tile; `PlaceSuggested` is
  refused with that reason. Never "unusual" when the cause is that trains cannot pass.
- **Signalled the lean way counts as signalled.** A terminus at the end of a single line whose platform exits all
  stand and whose entry signal does not, and a passing loop whose four loop signals stand and whose two on the single
  track do not, are shown as in place: the helper does not add the signals it left out on purpose. Asked on a bare
  loop or terminus built by hand it still suggests the full set of the rules above (two trains run on either).
- Three trains run on a single line with a second platform at both ends (four places to stand, three trains); each
  loop adds two places. More trains than places minus one can still lock, in TTD too.

## Saved, hashed, undone

Signals live with the tiles; reservations live with the trains (their reserved pieces ahead); the waits, crashes and
wrecks are saved too. A map without any signal, reservation or crash saves and hashes exactly as before, so 1b saves
load unchanged and the fixed-seed hashes stay. Signal commands are undo steps like building track. An undo that would
remove a signal changes no train directly; trains re-check as after any change.
