# 04. Path signals

Status: draft 1, ready to implement for M2. Uses pieces, nodes and conflicts from spec 02,
braking from spec 03, and asks spec 05 for routes.

## 1. Purpose

Signals let several trains share track without meeting. The player places one kind of signal;
the game reserves a path for each train from one safe stopping place to the next, shows the
reserved paths on the track, and says in plain words why a train is waiting. This serves
**building networks** (junctions are the puzzle) and **watching it run** (a busy junction
working smoothly is the reward). It is also where OpenTTD loses most newcomers, so the
explanation is as much part of the mechanic as the reservation.

## 2. How OpenTTD does it

Sources read: `src/signal.cpp` (`UpdateSignalsInBuffer` and the segment search behind it),
`src/pbs.cpp` (`TryReserveRailTrack`, `UnreserveRailTrack`, `FollowReservation`,
`FollowTrainReservation`, `IsSafeWaitingPosition`, `IsWaitingPositionFree`),
`src/train_cmd.cpp` (`TryPathReserve`, `ChooseTrainTrack`, `CheckNextTrainTile`,
`MarkTrainAsStuck`, the stuck handling in the train tick), `src/rail_cmd.cpp`
(`CmdBuildSingleSignal`), pathfinding settings.

**Two families of signal.**

*Block signals* divide track into blocks. A block is all track reachable from a point without
passing a signal. A block signal shows red while any train is anywhere in the block behind
it. Whenever track, signals or train positions change, the game floods outward from the
changed tile through connected track, collects the signals around the block and whether a
train is inside, and sets the signals. Three variants ("pre-signals": entry, exit, combo)
make an entry signal copy the state of the exits beyond it, which is how experts build
stations where a train only enters when some platform is free. A block signal can face one
way (the track is then one-way at that point) or both.

*Path signals* are red until a train asks to pass. The train then searches a route to its
destination and tries to reserve it, piece by piece, as far as the next **safe waiting
position**. If every piece is free the pieces are marked reserved, the signal shows green for
that train, and it returns to red behind it. Two trains may be in the same block as long as
their reserved paths do not touch. There are two variants: the standard one can be passed
from behind (the pathfinder merely penalises it), the one-way one cannot.

Modern OpenTTD hides block signals by default; path signals are the recommended tool.

**Reservation state.** Each rail tile stores which of its pieces are reserved. A piece cannot
be reserved if any overlapping piece on the tile already is. Reserving any tile of a station
platform reserves the whole platform row. Depots and level crossings have their own reserved
flag; a reserved crossing closes to road vehicles.

**Safe waiting position.** Seen from a train on a given piece and direction, the position is
safe when it is a depot; or it is on a tile with a block signal facing the train; or the next
tile ahead has exactly one continuing piece and that piece carries a path signal facing the
train (the train will stop in front of it); or, if the caller allows it, the track simply
ends, or the only thing ahead is the back of a one-way path signal. A safe position is *free*
when the tile itself is not reserved and no reachable piece on the next tile is reserved.
Train length plays no part: a position is judged for the head only.

**When a train reserves.** On leaving a depot, on starting from a station, on reaching a
signal, and, as a look-ahead, when it is on the tile before a path signal (so that a clear
road does not make it stop). If the reservation fails the train is marked stuck and stops
dead in front of the signal. It retries every few ticks. Pieces are un-reserved as the last
vehicle of the train leaves each tile.

**Giving up.** A stuck train counts time. After a configurable number of days it turns round
and tries the other way (with block signals the wait differs for one-way and two-way
signals; either can be set to never). After twice that time the player receives an advice
message that the train cannot find a path to continue. That message is the only explanation
the game offers. There is no deadlock detection.

**Placement.** A signal sits on a piece within a tile, and only on tiles whose pieces do not
overlap. Clicking again cycles direction and type; a drag places signals at a set spacing
along the track.

**Quirks.**

- Because length is ignored, a train stopped at a signal just beyond a junction leaves its
  tail across the junction. "Leave a train length after every junction" is the first rule
  every player has to learn the hard way.
- A two-way signal in the middle of a single-track stretch lets two trains enter from both
  ends and meet nose to nose. Nothing warns of it and nothing resolves it.
- Trains that turn round after waiting produce wandering trains and secondary jams.
- Bridges and tunnels cannot hold signals (spec 02).
- With no signals at all, two trains on connected track will collide.
- Four block-signal variants, two path variants, one-way and two-way forms: a new player
  faces a toolbar of near-identical icons.

## 3. What we keep, what we change, and why

| Keep | Why |
|---|---|
| Path reservation from one safe stopping place to the next | It is the right model, and it is what the plan chose ("one smart signal type"). |
| A reserved piece blocks every piece that touches or crosses it on its tile | Simple and safe. |
| Release behind the tail, piece by piece | Lets a following train close up. |
| The choice of platform is made when the path into the station is reserved | What players expect, and it needs no extra signal types. |

| Change | Why |
|---|---|
| One signal. A lone signal makes its piece one-way; a back-to-back pair is two-way | One icon, and every signal doubles as a direction arrow the player can see on the track. |
| Trains hold a **movement authority** well ahead and brake to its end | Real braking (spec 03) needs it. It also removes the stop-dead-at-red look. |
| A stopping place only counts if the whole train fits clear of junctions and crossings behind it | Removes the most common jam without the player having to know the rule. |
| A stopping place is refused if the single track beyond it is held by a train coming the other way | Removes the classic head-on on single track. |
| Stations, depots and line ends are stopping places without any signal | A first line with two trains and passing platforms works with zero signals. |
| Waiting trains are served first come, first served | Predictable, and no train starves at a busy junction. |
| No turning round after a wait. Deadlocks are detected, explained, and can be resolved with one click (automatically on Cozy and Easy) | Plan: "jams explained". Wandering trains explain nothing. |
| No collisions, on rail or on level crossings | There is always an authority; a crossing is closed before a train is committed to it. |
| Reserved paths are drawn; the signal tool shows where trains can stand and where they cannot | Plan: "with reserved paths shown". |

## 4. Our design

### 4.1 Signals

A **signal** is attached to a directed piece: a piece and a direction of travel. It stands at
the exit node of that directed piece and faces trains travelling in that direction. A train
that must stop for it stops with its head `SIGNAL_MARGIN = 1,500` mm before the node.

- A piece may have a signal for one direction, for both (a two-way pair), or none.
- **One-way rule.** A piece with a signal for exactly one direction cannot be travelled in
  the other direction. Pathfinding treats that direction as absent.
- A signal may be placed only on a piece that conflicts with no other piece of its tile and
  layer (spec 02 conflicts): plain track, including each of two parallel diagonals, and
  including deck and bore pieces and platform pieces. Not on level crossings.
- Commands: `PlaceSignal(tile, layer, piece, direction or both)`, `RemoveSignal(...)`. Price
  `SIGNAL_PRICE = ¤60` per signal (a pair is two). Placing is refused if it would make the
  piece one-way against a train that occupies or has reserved it in the other direction
  (`train_using_track`). Removing is always allowed; a train whose authority ended at the
  removed signal keeps that end point until it extends.
- Adding a conflicting piece to a tile that has signals removes them as part of the build
  command (shown in the ghost and refunded at salvage rate), as in spec 02.

A signal shows **stop** unless a train's reservation passes it; then it shows **clear** until
that train's head has passed. (A third aspect, caution, when the reservation ends at the
next signal, is derived by the renderer and has no rule attached.)

### 4.2 Reservation state

Every piece has `reserved_by` (a train or none) with the direction of the reservation, and is
or is not occupied (spec 03). A train's **claim** on a piece is either.

A train may newly reserve piece `p` only if, for `p` and for every piece that conflicts with
`p` on its tile and layer, no *other* train has a claim, and:

- `p` is not flagged `closing` (spec 02);
- `p` is not one-way against the direction wanted;
- if `p` is on a level crossing, no road vehicle is on that tile (4.8).

A train's own claims never block it, with one exception: it may not reserve a piece it
currently occupies (a train longer than a loop cannot chase its own tail).

### 4.3 Movement authority

Each train on the map has a **movement authority**: the chain of pieces it has reserved ahead
of its head, ending at an **authority end**, a point where it will be at rest if it gets no
further. Spec 03 brakes the train to that point.

**Invariant A.** The authority end never moves back toward the train. The only exception is
the trim in 4.7, which never moves it inside the train's current braking distance.

**Stopping places.** The authority may end only at:

1. the stop point of a signal that faces the train, if the train **fits** there (4.4);
2. the stop point of a platform where the train's current order has it stop (spec 06), fit
   or not;
3. the entry of the depot it is heading for (the train then drives in and leaves the map);
4. the end of the track (`END_MARGIN` before the last node, spec 03), only when the route
   ends there.

### 4.4 The fit rule

A train of length `LEN` stopped at a point occupies the route for `LEN` behind that point.
The stopping place **fits** when that span, extended by `FIT_MARGIN = 2,000` mm, contains no
**conflict piece**: a piece that conflicts with any other existing piece of its tile and
layer (so any piece of a turnout or diamond), or a level-crossing piece.

The span is measured back along the path the train will have taken, including pieces it
already occupies. A stopping place that does not fit is not a stopping place for this train:
its signal is passed at clear and the reservation continues to the next one. Platform stops
are exempt (rule 2 of 4.3); a train too long for its platform is reported by spec 06.

### 4.5 The head-on rule

A stopping place `W` is **refused** for train `T` when the track `T` would need next is held
against it. Walk forward from `W` along `T`'s route until the first of: a node where `T`
could legally continue on more than one piece; the next stopping place of kinds 1 to 4 for
`T` (ignoring fit); or `HEAD_ON_SCAN = 200` pieces. If any piece on that walk is claimed by
another train in the opposite direction of travel, `W` is refused, and `T` does not extend
its authority to it.

(Why it works: on plain single track the only way out of `W` is that stretch. A train
already coming along it must be let through first, and it can only be let through if `T`
stays where there is a way round.)

### 4.6 Extending the authority

The **dispatcher** runs once per tick, before trains move.

A train **needs** more authority when it is on the map, has somewhere to go, and

```
distance from head to authority end  <  v_cap * v_cap / (2 * B) + v_cap * LEAD_TICKS / 30
```

where `v_cap` is the lowest of the caps of spec 03 4.4 that apply at the train's position
(not the braking targets), `B` its braking rate, and `LEAD_TICKS = 60`. A train standing at
its authority end with a reason to move (loading finished, order to leave a depot) also
needs.

Each needing train records `need_since`: the tick it first needed this extension. The
dispatcher takes the needing trains in order of `need_since`, then id, and for each:

1. Ask spec 05 for a route from the authority end toward the train's current destination.
   No route: the train is `lost` (spec 05) and nothing is reserved.
2. Walk the route from the authority end. At each stopping place of kinds 1 to 4: if it is
   kind 1 and does not fit, continue; if the head-on rule refuses it, stop walking and fail
   with reason `head_on`; otherwise this is the candidate end `W`.
3. If every piece from the authority end to `W` can be reserved (4.2), reserve them all, set
   the authority end to `W`, clear `need_since`. If the train still needs (a fast train),
   repeat from 1 in the same tick, at most `EXTEND_STEPS = 4` times.
4. Otherwise reserve nothing. Record the reason, the first piece that could not be reserved,
   and the train or trains that hold it (`blocked_by`). The route search of step 1 is told
   which pieces are claimed (spec 05 penalises them), so a free platform or a free parallel
   track is found without any extra rule here.

A train that is refused keeps its existing authority, so it brakes to a stand at its end,
exactly at the signal or platform it was already promised.

**Canonical timing and a permitted shortcut.** The rule is: every needing train tries every
tick, in the order above. An implementation may skip a train's attempt in a tick only if no
claim, track piece, signal or `closing` flag has changed, since that train's last failed
attempt, on any piece that attempt examined. The result must be identical to trying.

**Release.** After movement (spec 03), every piece a tail has fully left loses that train's
reservation and occupancy. A piece is released exactly once, in the tick the tail's position
passes its exit node.

### 4.7 Stations, depots, changes of plan

- **Arriving.** The route of step 1 ends on a platform of the destination station; which
  one is the pathfinder's choice (spec 05), made at the moment the reservation into the
  station is made. If no usable platform can be reserved the train waits at its current
  authority end with reason `platforms_full`.
- **Leaving.** A train standing at a platform stop needs authority like any other. The
  platform is a stopping place, so a station needs no exit signal to work.
- **Depots.** A train entering reserves to the depot's entry node, drives in, and each piece
  is released as its tail leaves it. A train leaving appears with its head at the entry node
  and needs authority from there; because of the fit rule it will not come out unless it can
  stand clear of the depot's own turnout.
- **Reversing** (spec 03 4.7). A train at rest that must leave the way it came releases its
  authority ahead (it is standing at its end, so nothing is lost), swaps head and tail, and
  needs authority in the new direction. It does not move until it has it.
- **Trim.** When a train's destination changes (new order, player command, line edited), it
  keeps its reservation up to the first stopping place (kinds 1 to 4, fit required for kind
  1) at or beyond its current braking distance `v * v / (2 * B)`, releases everything beyond
  that, and plans from there. If there is no such place within its authority it keeps it
  all.

### 4.8 Level crossings

A crossing tile has a state: open, or closed for a train.

- When the dispatcher wants to reserve a crossing piece and a road vehicle is on the tile,
  the attempt fails with reason `crossing_busy`, and the crossing is marked **requested**:
  no further road vehicle may enter it. Road vehicles already on it drive off (spec 14).
- When the piece is reserved the crossing is **closed** until the train's tail has left the
  tile. Road vehicles wait at its edge.
- Because a train's authority never includes an occupied crossing, trains and road vehicles
  never collide.

### 4.9 Deadlocks

A **waiting** train is one at rest at its authority end with a failed extension. From the
failure records the simulation keeps a wait-for relation: `T` waits for every train in its
`blocked_by`.

Every `DEADLOCK_CHECK = 30` ticks the simulation looks for cycles in that relation (depth
first, trains in ascending id, so the same cycle is found on every machine). A cycle whose
members have all been waiting for at least `DEADLOCK_AFTER = 300` ticks (10 s) is a
**deadlock**: each member gets the state `deadlocked` and the cycle is reported once as an
event (the Gazette may carry it; the alert bar always does).

**Resolution.** The simulation computes a suggested fix: the member with the shortest clear
way back. For each member, ask spec 05 for the nearest stopping place the train could reach
running in reverse from where it stands (a signal facing that way where it fits, any
platform it may use, or a line end), no further than `SENDBACK_MAX = 400` pieces, and test
whether the pieces to it can be reserved. Among members for which this works, pick the one
with the shortest way, then the lowest id.
The fix is the command `SendBack(train)`: the train reverses (spec 03 4.7), runs to that
place, waits there until the piece it originally wanted has been used and released by
another train or `SENDBACK_HOLD = 900` ticks have passed, then resumes its orders.

- Cozy and Easy: if the deadlock still exists `AUTO_RESOLVE = 600` ticks after detection, the
  simulation issues the suggested `SendBack` itself and reports it ("{Train} was sent back
  to {place} to clear a jam").
- Medium and above: the fix is offered, never taken automatically.
- If no member can go back, the deadlock is reported as `deadlock_stuck` with the fix "Remove
  a train to the depot" (spec 10: a stranded train can always be recalled, at a fee on
  Medium and above).

Trains never turn round by themselves for any other reason.

### 4.10 What the simulation reports, and what the UI does with it

Per train: its reserved pieces; its state (running, braking for signal, waiting, deadlocked);
when waiting, the reason code, the blocking piece, and `blocked_by`.

Per signal, on request: for a given train length, whether a train stopped there fits, and how
long a train could be (distance back to the nearest conflict piece or the next signal
behind).

**Visual aids** (required for M2):

1. **Reserved paths.** A ribbon on the track in the train's line colour, from head to
   authority end. Always shown for the selected train and for trains through a selected
   signal; a toggle shows all.
2. **Direction arrows.** With the signal tool open, every signalled piece shows its
   direction (one arrow or a double arrow) and every conflict tile is tinted.
3. **Standing room.** The signal ghost shows the stretch a train would occupy if it stopped
   there, as far back as the nearest junction, with its length ("room for 96 m"). If the
   longest train of any line that uses the piece does not fit, the stretch is amber and the
   ghost says so.
4. **Head-on hint.** Placing a two-way pair on a stretch with no turnout between it and the
   next stopping places both ways shows: "Trains can pass each other only where there are
   two tracks. This signal lets a train wait here, but not pass."
5. **Auto-signals.** Dragging the signal tool along track places one-way signals facing the
   drag direction every `spacing` tiles (default: the longest train on the lines using the
   track, plus two tiles; 12 tiles when there is none), skipping conflict tiles. A modifier
   places two-way pairs. The track tool can do the same while laying a new line.
6. **The waiting line.** Selecting a waiting train draws a line from it to what it waits
   for and shows the sentence below.

**"Why?" sentences.**

| Code | Sentence | One-click fix |
|---|---|---|
| `path_occupied` | "Waiting for {B} to clear the track at {place}." | "Show me". Not a problem unless it lasts. |
| `platforms_full` | "Waiting for a free platform at {station}." After 30 s: "{Station} has {n} platforms for {m} trains." | "Add a platform" (opens the station tool there). |
| `no_standing_room` | "Waiting further back: the room after the junction at {place} is {n} m and this train is {m} m long." | "Move the signal at {place} {k} tiles on" (one command) or "Show me". |
| `head_on` | "Holding here to let {B} through the single track." | none needed. If it happens more than a few times a year: "Add a passing loop about here" (marks the midpoint). |
| `crossing_busy` | status only | |
| `one_way_ahead` (from spec 05) | "The signal at {place} makes this track one-way against the train." | "Make it two-way". |
| `track_closing` | "The track ahead is marked for removal." | "Keep the track". |
| `deadlocked` | "{A}, {B} and {C} are waiting for each other." | "Send {A} back to {place}". Also "Show me": highlights the cycle and the signal where the first of them stopped. |
| `deadlock_stuck` | "{A} and {B} are nose to nose and neither can go back." | "Recall {A} to the depot (¤{n})". |
| `too_long_for_loop` | "{A} is longer than the loop it is trying to go round." | "Shorten the train". |

### 4.11 Constants and difficulty

| Name | Value | Note |
|---|---|---|
| `SIGNAL_MARGIN` | 1,500 mm | |
| `FIT_MARGIN` | 2,000 mm | |
| `LEAD_TICKS` | 60 | Two seconds of running in hand before the brakes would come on. |
| `EXTEND_STEPS` | 4 | |
| `HEAD_ON_SCAN` | 200 pieces | |
| `DEADLOCK_CHECK`, `DEADLOCK_AFTER` | 30, 300 ticks | |
| `AUTO_RESOLVE` | 600 ticks, Cozy and Easy only | |
| `SENDBACK_HOLD`, `SENDBACK_MAX` | 900 ticks, 400 pieces | |
| `SIGNAL_PRICE` | ¤60 | |

Nothing else varies by tier. The rules that keep trains apart are the same for everyone.

## 5. Test cases

1. **Following.** A long single line, one-way signals every 12 tiles, two trains of 80 m
   leaving one station 20 s apart: the second never stops between stations, never enters a
   piece the first claims, and the gap in pieces between first tail and second head is
   never negative.
2. **No signals, two platforms.** Stations A and B, each with two platforms, joined by one
   unsignalled single track. Two trains shuttle. Neither ever waits more than one trip time,
   no deadlock is reported in 30 minutes, and both platforms at each end are used.
3. **No signals, one platform each.** The same with one platform per station and two
   trains, one standing in each: both extensions fail with `platforms_full`, each blocked by
   the other; a deadlock is reported after 300 ticks; neither can go back; the report is
   `deadlock_stuck`.
4. **First come, first served.** A flat junction where a branch joins a main line. A branch
   train starts waiting at tick 1000; main-line trains arrive needing the junction at ticks
   1100 and 1400. The junction is released at tick 1200. The branch train gets it at 1200.
5. **Fit.** A signal 3 tiles after a turnout. A 16 m train stops at it when the block beyond
   is occupied. A 96 m train does not accept it: with the block beyond occupied it waits at
   the signal before the turnout, reason `no_standing_room`, and the turnout stays free for
   crossing traffic.
6. **Head-on.** Passing loops at A and C joined by single track with a two-way pair at B in
   the middle and nothing else. Trains start simultaneously from A and C toward each other.
   Exactly one of them is granted authority to B (the lower `need_since`, then lower id);
   the other waits in its loop with reason `head_on`; they pass at the loop; no deadlock is
   reported.
7. **Platform choice.** A terminus with three platforms behind one entry signal, platforms 1
   and 2 occupied: an arriving train is routed to platform 3. With all three occupied it
   waits at the entry signal with `platforms_full`, and enters the first one released.
8. **Authority never shrinks.** In a randomised hour of traffic on a test network, for every
   train and every tick the distance from the map position of the previous tick's authority
   end to the current one, measured along the route, is never negative, except in ticks
   where a trim (4.7) is logged.
9. **Never beyond authority.** In the same run, no train's head is ever beyond its
   authority end, and no two trains ever claim conflicting pieces.
10. **Release timing.** A piece is released in the tick its tail passes its exit node and
    is reservable by another train in the next tick's dispatcher.
11. **Deadlock and send-back.** Station A (two platforms, both free), passing loop B (two
    tracks, a two-way pair at each end of each), station C (one platform), joined by single
    track. Trains X1 and X2 stand on the two loop tracks at B, bound for C. Train Y stands
    in C's platform, bound for A. X1 and X2 wait with `platforms_full`, blocked by Y; Y
    waits with `path_occupied`, blocked by an X. The cycle is detected within 330 ticks of
    the last train stopping. The suggestion is `SendBack` of the lower-numbered X to a
    platform at A. On Cozy it is issued 600 ticks later: that X runs back to A, Y runs to
    the freed loop track, the other X runs to C, and the X at A resumes once Y has passed
    or after 900 ticks. On Medium nothing moves until the player accepts the fix.
12. **One-way.** A lone signal facing east on a piece: a westbound route over that piece
    does not exist (spec 05 reports `one_way_ahead` if it was the only way).
13. **Signals in a tunnel.** A 60-tile bore run with one-way signals every 12 tiles: a second
    train enters while the first is still inside (spec 02 test 10).
14. **Level crossing.** A bus is on the crossing when a train's extension wants it: the
    extension fails with `crossing_busy` and no further road vehicle enters; the bus leaves;
    the next attempt succeeds; the crossing is closed until the train's tail has left; no
    two vehicles overlap at any tick.
15. **Fast train, several blocks.** A train at 44,444 mm/s with `B` = 4,000 on 12-tile blocks
    holds at least three blocks of authority while running freely and never brakes for a
    signal on a clear line.
16. **Shortcut equivalence.** Running the dispatcher with and without the permitted
    shortcut of 4.6 over the same command log gives the same state hash every tick.

## 6. Open questions

1. **Line priority.** First come, first served is fair but lets a slow goods train out in
   front of an express. A per-line priority that reorders the queue is easy to add; whether
   it belongs in the base game or in expert orders depends on play-tests in M3.
2. **Level-crossing accidents.** None, by design. OpenTTD players know them as a hazard and
   as a way to hurt rivals. They could return as an event on Hard and Godlike. Depends on
   the tone the player wants for the harsher tiers.
3. **`SendBack` on Cozy** is the simulation moving a player's train unasked. The alternative is to
   leave the jam and nag.
4. **The head-on rule is a heuristic.** It covers plain single track. A jam involving three
   or more trains across several junctions is still possible and falls to deadlock
   detection. A full "never create a cycle" dispatcher is possible but costly; decide after
   measuring how often detection fires in balance runs.
5. **Authority length versus capacity.** `LEAD_TICKS` and the braking rate decide how far
   ahead fast trains reserve, and so how many trains a junction passes per minute. Tune with
   spec 03's constants.
