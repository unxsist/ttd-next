# 03. Train movement

Status: draft 1, ready to implement for M2. Uses the pieces and nodes of spec 02. Where a
train is allowed to go is spec 04 (signals) and spec 05 (routes); this spec is how it moves
once it may.

## 1. Purpose

How a train gathers speed, climbs, takes curves, slows and stops. It is what makes a heavy
coal train feel different from a light express, and what makes a well-laid line (gentle
grades, wide curves) pay off against a cheap one. It serves **watching it run** first: motion
has to look right from the game camera. It serves **building networks** second, because every
rule here is a reason to build better track.

## 2. How OpenTTD does it

Sources read: `src/ground_vehicle.cpp` (`PowerChanged`, `CargoChanged`, `GetAcceleration`),
`src/ground_vehicle.hpp` (`GetSlopeResistance`, `DoUpdateSpeed`,
`UpdateZPositionAndInclination`), `src/train_cmd.cpp` (`GetCurveSpeedLimit`,
`GetCurrentMaxSpeed`, `UpdateSpeed`, `TrainCheckIfLineEnds`, `TrainApproachingLineEnd`,
`ReverseTrainDirection`, `ReverseTrainSwapVehicles`), `src/train.h`
(`GetAccelerationStatus`), `src/vehicle_base.h` (`GetAdvanceSpeed`, `GetAdvanceDistance`).

**Two models.** The original model gives each engine a fixed acceleration number and ignores
weight and hills. The "realistic" model, the default for many years, is a small physics
simulation. Everything below describes the realistic one.

**Cached train properties.** Recomputed when the consist or its load changes: total weight
(each vehicle's empty weight plus its cargo's weight, with a setting that multiplies freight
weight); total power; maximum tractive effort (for powered vehicles only: their weight times
a per-engine adhesion coefficient); an air drag coefficient (from the lead vehicle, by
default derived from its top speed, plus a small share per vehicle in the train); the lowest
top speed of any vehicle; and per vehicle a "slope resistance" equal to its weight times the
slope-steepness setting.

**Forces, each tick.**

- Driving force is power divided by speed, capped at the maximum tractive effort. At
  standstill it is the tractive effort, but never less than what is needed to overcome
  resistance with a little to spare, so a train can always start.
- Resistance is the sum of: a small constant share of weight (bearings), rolling friction
  proportional to weight and growing gently with speed, air drag proportional to the drag
  coefficient and to speed squared, and slope resistance.
- Slope resistance is summed per vehicle: each vehicle currently on an upward incline adds
  its share, each on a downward incline subtracts it. A long train half over a summit feels
  half the hill. The steepness is not taken from the map (all inclines look the same); it is
  a setting, a few per cent for trains.
- Acceleration is (force minus resistance) divided by mass and a constant, and is at least
  one small step in whichever direction the sign says. A train on a hill it cannot climb does
  not stop; it sinks to a minimum crawl and keeps going.
- Braking (only when the train is told to stop, is reversing, or is stuck) applies a strong
  fixed deceleration plus the resistances.

Speed is kept with a fractional part. A train above its current limit sheds roughly a tenth
of its speed per tick until it is at the limit, so limits are obeyed almost at once.

**Speed limits.** The current limit is the lowest of: the slowest vehicle's top speed; the
rail type's top speed; the speed limit of any bridge a vehicle of the train is on; a limit
in the current order; a low fixed limit while any part is in a depot; a low fixed limit when
driving backwards without a leading cab; the curve limit; and, when about to stop in a
station, a limit that falls as the stopping point comes nearer.

**Curve limit.** It is computed from the train itself, not from the track. Walking down the
consist, the code compares the heading of each vehicle with the next. Each 45-degree
difference is a bend. If there are bends, it takes the average distance between successive
bends, in vehicle lengths, and maps it through a curve that rises with that distance, to
"no limit" at about a dozen vehicle lengths; two bends less than one vehicle apart force a
lower fixed cap, and a 90-degree difference a still lower one. One special case: exactly one
left bend and one right bend (a lane change) gives no limit at all. The rail type can raise
the result, tilting trains raise it by a fifth. Consequences players know: a single isolated
bend costs nothing; the limit applies while any pair of vehicles straddles the bends; and
because bends are counted within the train, a short train can take a tight reverse curve
faster than a long one.

**Stopping.** There is no braking distance. At a red signal or the end of the line, the
train's speed is capped only within the last tile by a short table indexed by how far into
the tile it is, and it is set to zero at the boundary. Stations taper the limit over the
platform length. The result is trains that run at full speed up to a red signal and stop
within a tile.

**Position and length.** A vehicle's position is a point with 16 sub-positions per tile
side. Movement spends "progress": a straight step and a diagonal step cost different amounts
so that ground speed is the same in all eight directions. Each vehicle is a separate object
following the one in front at a fixed distance; standard vehicles are half a tile long and
shorter ones are possible. A setting caps train length in tiles.

**Reversing.** A train reverses at the end of a line, at a station when its next order lies
behind it, and when stuck with no path. In the classic behaviour the consist is flipped in
place: vehicles swap positions end for end, so the engine jumps to the other end of the
train. Current versions add a difficulty setting that can forbid the flip (everywhere, or
everywhere except line ends); the train then drives backwards, at a low speed limit if the
vehicle now leading has no cab.

**Quirks.**

- Instant stops look wrong and let players pack signals as tightly as they like.
- Trains never stall, so the price of an underpowered train is a crawl and a queue behind it,
  with nothing telling the player why.
- The curve limit depends on train length and composition in ways few players can predict.
- A slow bridge or one slow wagon caps the whole train silently.
- The flip-in-place reversal is the most visibly "gamey" motion in the game.

## 3. What we keep, what we change, and why

| Keep | Why |
|---|---|
| A physics model: power over speed capped by tractive effort, against rolling, air and gradient | "Pay that rewards distance and speed, so a fast long line feels different from a slow short one" needs speed to be earned. |
| Gradient felt per vehicle, with a tunable steepness that is not the drawn one | A long train over a summit behaving correctly is free realism. The drawn 1-in-8 ramp is far steeper than any railway; like OpenTTD we give it a playable physical value. |
| Curve speed set by how far apart bends are, and a single bend costing nothing | Familiar to the benchmark player; fixed by the project frame. |
| The lowest of several limits rules | Simple and explainable. |
| Trains never stall dead | A stalled train blocks a line until the player intervenes. A crawl with a clear "Why?" teaches the same lesson without the punishment. |

| Change | Why |
|---|---|
| True scale: 60 km/h on screen is 16.7 m of world per second | The world is drawn at true scale and wheels, rods and exhaust are animated from ground speed. Any hidden speed factor would show. |
| Real braking, with a look-ahead braking curve | Instant stops would ruin the look that the whole project is built on. Costs: trains need movement authority well ahead (spec 04). |
| Acceleration and braking are multiplied by one "dynamics scale" | Our runs are short (stations 1 to 3 km apart). At real accelerations a steam train would never reach line speed. One knob keeps relative behaviour right. |
| Curve limits come from the track along the train's route, not from the vehicles | Predictable: the limit can be drawn on the track and shown in the ghost while building. |
| No flip. A train that needs its engine at the other end runs round, which takes time | The flip cannot be shown in a 3D model world. A timed run-round keeps terminus stations usable and makes push-pull sets and double-ended engines a real upgrade later. |
| Every limit names itself | "Why is it slow?" is answered by the constraint that set the speed this tick. |

## 4. Our design

### 4.1 What a train is, for movement

A **train** is an ordered list of vehicles. From content data each vehicle model has:

| Field | Unit | Note |
|---|---|---|
| `length` | mm | Over couplers. |
| `empty_mass` | kg | |
| `power` | W | 0 for unpowered vehicles. |
| `tractive_effort` | N | Starting effort; 0 for unpowered. |
| `top_speed` | mm/s | |
| `brake` | mm/s2 | Deceleration this vehicle can give its own mass, real-world scale. 0 for an unbraked wagon. |
| `air_front`, `air_follow` | mN per (m/s)2 | Drag when leading, and when anywhere else in the train. |
| `roll` | ‰ | Multiplier on rolling resistance (plain bearings 1000, roller bearings less). |
| `cab` | none, front, both | Which ends can lead. |
| `stays_with_engine` | flag | Tenders. |

Cargo adds mass: units carried times the cargo's `mass_per_unit` (kg, content data).

Cached per train, recomputed when the consist or load changes:

```
M        = sum of (empty_mass + cargo mass)                    kg
LEN      = sum of length                                       mm
P        = sum of power                                        W
TE       = sum of tractive_effort                              N
VMAX     = minimum top_speed                                   mm/s
B        = max(B_MIN, DYN_SCALE * sum(mass_i * brake_i) / M)    mm/s2
C_AIR    = air_front of the leading vehicle + sum of air_follow of the others
ROLL_M   = sum of (mass_i * roll_i / 1000)                     kg, friction-weighted mass
```

A train with `P = 0` cannot move and reports `no_power`.

### 4.2 Where a train is

A train lies on a contiguous chain of directed pieces. The simulation stores the chain from
tail to head, the head's distance into its piece, and the tail's distance into its piece.
The distance between them along the chain is always `LEN`. The position of any vehicle or
bogie is found by walking back from the head by the lengths of the vehicles ahead of it.

A piece is **occupied** by a train while any part of the span between tail and head lies on
it. Distances along the chain use the piece lengths of spec 02 (8,000 and 5,657 mm).

The renderer rounds the chain into curves and eased gradients. It places the head at the
point of its smooth line that corresponds to the head's logical position, then sets the
vehicles back along the smooth line at their true spacing. The smooth line is slightly
shorter than the logical chain at each bend (well under a metre), so a tail can be drawn a
little ahead of its logical place. The simulation never sees this.

### 4.3 Forces

All integers; use 64-bit intermediates. `v` is speed in mm/s.

```
F_drive = TE                              when v = 0
        = min(TE, P * 1000 / v)           otherwise                       N

R_roll  = ROLL_M * (ROLL_A + ROLL_B * v / 1000) / 1,000,000               N
            ROLL_A = 20,000 (20 N per tonne at rest)
            ROLL_B = 720    (rises to 40 N per tonne at 100 km/h)

R_air   = C_AIR * v * v / 1,000,000,000                                    N

R_grade = sum over vehicles of mass_i * 9,810 * g_i / 1,000,000            N
            g_i = +GRADE_RAIL when the vehicle's midpoint is on a piece that
                  climbs in the direction of travel, -GRADE_RAIL when it
                  descends, 0 on level track. In per mille.

a = DYN_SCALE * (F_drive - R_roll - R_air - R_grade) * 1000 / M            mm/s2
```

`DYN_SCALE = 4`. `GRADE_RAIL` is 30 ‰ on Medium (see 4.9).

A piece climbs when its two nodes differ in level (a straight on an inclined formation, deck
or bore). The drawn gradient of such a piece is 125 ‰; the physical one is `GRADE_RAIL`.
This is deliberate, and the same compression a model railway uses.

### 4.4 The speed the driver aims for

Each tick the train computes a **target speed** `v_t` and remembers which rule produced it
(the **limiting factor**, 4.8).

**Caps that apply where the train is now:**

1. `VMAX`.
2. The top speed of the rail kind of every piece the train occupies.
3. The top speed of the bridge kind of every deck piece the train occupies.
4. The curve limit (4.5) of every bend that lies between the train's tail and head.
5. A speed limit given by the line or the current order (spec 11).

**Targets ahead.** A target is a point on the train's route ahead of the head with a speed
`u` the head must not exceed there:

- the end of the train's movement authority (spec 04): `u = 0`;
- the stopping point at a station or depot where it will stop (spec 06, spec 11): `u = 0`;
- the end of the track: `u = 0`, at `END_MARGIN = 2,000` mm before the node;
- the start of any piece or bend ahead whose cap (rules 2 to 4) is lower than the current
  one: `u` = that cap.

For a target at distance `d` (mm, along the route) the speed allowed now is

```
v_allow = isqrt(u * u + 2 * B * d)
```

and for a zero target it is never less than `APPROACH_MIN = 500` mm/s while `d > 0`, so the
last metres are not an endless crawl.

`v_t` is the minimum of all caps and all `v_allow`. Targets are searched only as far ahead as
the authority reaches, which is always enough: the train may not pass the end of its
authority at all.

### 4.5 Curve limits

A **bend** is a node on the train's route where the heading changes by 45 degrees. Its limit
depends on the distance along the route to the nearest other bend, in either direction and
of either hand:

```
d      = min(distance to previous bend, distance to next bend, BEND_FREE)
R      = 1,207 * d / 1000
v_bend = isqrt(A_CURVE * curve_factor / 1000 * R)
```

`BEND_FREE = 512,000` mm (64 tiles). `A_CURVE = 12,000` mm/s2. `curve_factor` is the rail
kind's, 1000 for plain track. The route beyond the end of the train's known path counts as
having no bend. "Previous" looks back along the pieces the train still occupies and no
further.

Starting values this gives on plain track:

| Bends this far apart | Limit |
|---|---|
| one diagonal piece (5.7 m) | 32 km/h |
| 1 tile | 38 km/h |
| 2 tiles | 54 km/h |
| 4 tiles | 77 km/h |
| 8 tiles | 109 km/h |
| 16 tiles | 155 km/h |
| 32 tiles | 219 km/h |
| 64 tiles or more, or a single bend alone | 310 km/h |

Reasoning: two 45-degree bends a distance `d` apart can be joined by an arc of radius about
1.2 `d`, and speed through an arc goes with the square root of its radius. The constant is
chosen so that a 1905 train (up to about 100 km/h) is free of curve limits when bends are
seven or more tiles apart, and so that 300 km/h needs bends about 60 tiles apart. The drawn
curves are tighter than the formula implies ("curves on the railway are tight, like a model
layout", style bible); the rule is about spacing, as the project frame says.

A bend's limit binds from the moment the head reaches the bend until the tail has passed it.

### 4.6 Updating speed and position

Per train, each tick, in this order:

1. Compute `v_t` (4.4).
2. If `v > v_t`: brake. `v = max(v_t, v - B/30)`, with the remainder of `B/30` carried in an
   accumulator.
3. Otherwise: accelerate with `a` from 4.3. `v_acc += a; dv = floor(v_acc / 30); v_acc -=
   30 * dv; v = clamp(v + dv, 0, v_t)`. **Crawl floor:** if `a <= 0` and the result is below
   `CRAWL = 1,400` mm/s (5 km/h) and `v_t >= CRAWL`, set `v = CRAWL` and raise the
   `struggling` flag. Clear the flag when `a > 0` at a speed above `CRAWL`. (A train starting
   normally passes through speeds below `CRAWL` with `a > 0`; the floor does not touch it.)
4. Move. `s_acc += v; ds = s_acc / 30; s_acc = s_acc mod 30`. If a zero target lies at
   distance `d <= ds + STOP_SNAP` (`STOP_SNAP = 100` mm), move exactly `d`, set `v = 0` and
   clear the accumulators: the head never passes a zero target. Advance the head by the
   distance moved, entering the next piece of the route when it crosses a node. Advance the
   tail by the same distance; pieces the tail leaves stop being occupied (spec 04 releases
   them).
5. Raise events: arrived at stop, reached end of authority, entered tile (for station and
   crossing logic).

Trains are processed in ascending id. A train's movement in a tick depends only on its own
state and on its authority, which was settled before movement (spec 04), so the order does
not change the result.

### 4.7 Reversing and running round

A train changes direction only at a standstill, and only when it holds authority for the way
out (spec 04). Occasions: its next stop lies behind it (terminus platforms, spec 11), the
end of the track, a player's "reverse" command, or the lost-train rule of spec 05.

- Every vehicle in a consist has an orientation, set when the train is assembled (spec 10).
  A vehicle can lead if it has a cab at the end that would then face forward (`cab = both`,
  or `front` with the right orientation). If the vehicle at the new leading end can lead,
  the train simply reverses: after `REVERSE_TICKS = 150` (5 s, the driver changes ends) the
  tail becomes the head.
- Otherwise the engine **runs round**. The train stands for `RUNROUND_TICKS = 450` (15 s).
  Then the consist is re-ordered: the block of vehicles at the old front that are powered or
  marked `stays_with_engine` moves, as a block and in the same internal order, to the new
  front; the remaining vehicles keep their places. The train occupies exactly the same span
  of track as before. Then it proceeds normally.

The renderer shows the run-round as well as it can (M2: uncouple, a short dissolve, couple
at the other end; later a real move along an adjacent track when one exists). The
simulation's rule is only the delay and the re-ordering.

#### Turning round (night 5)

When a train turns by itself, and what the player's "Turn around" does (`core/src/train.cpp`,
`try_turn`, `train_turn_round`; tests in `core/tests/test_turn.cpp`):

- **Its stop lies behind it.** A standing train with nowhere planned (arrived at a platform,
  or stopped out on the line under station blocks) asks the way to its current stop both
  ahead and from its tail, turned round. It turns when only the way back exists, or when
  the way back plus the cost of turning (`kReverseCostMm`, plus `kRunRoundCostMm` when the
  engine must run round) is cheaper. So a train nose to a buffer stop turns, and so does a
  train at the last stop of a through line (track goes on beyond it) whose next stop is
  back the way it came. Under the diorama's braking-distance rule (no station blocks) only a
  train standing at a platform does this; out on the line it waits.
- **No way either way.** A train standing nose to a buffer stop (no successor ahead before
  the track divides, within 64 pieces) with no way to its stop in either direction still
  turns, once, so that it faces the open line; then it waits with the "no route" reason.
  `turned` keeps it from turning again until it moves on, so it never shuttles. When the
  gap is mended it sets off the way it faces.
- **A tail beyond the points.** A train can stand with its tail where no route leads: still
  inside the depot it came out of (`emerging`), or beyond the start of the path it knows (a
  consist that grew while it stood). Turning from its tail would then lead nowhere. With no
  way ahead, it turns from the first step of its body from which track leads to its stop;
  the steps behind that are given up and `emerging` ends. The case that showed it: a depot
  on a stub beside the points of a terminus, and a 113 m train that is longer than the way
  from the points to the buffer stop. Out of the depot it could only reach the terminus,
  and there it could never turn. The cost: for its first few seconds away from the buffer
  stop, the vehicles that stood beyond its path are drawn straight on from the path's end.
- **The player's "Turn around"** (`TurnTrain`, `cmd::turn_train`). A standing train starts
  changing ends at once (passengers keep boarding at a platform). A running train gives back
  everything it holds beyond the point where it can still stop, brakes to a stand (state
  Blocked or Braking, reason Turning), then changes ends. It then heads for its current stop
  if track leads there the new way, else for the first stop of its line after that one that
  it can reach. Without one, it waits facing the new way with the "no route" reason. It does
  not turn back by itself before it has moved on (`turned`). Refused (`Err::CannotTurn`) in a
  depot, before it is placed, as a wreck, while it changes ends or is already asked to, and
  while still coming out of its depot; refused (`Err::OneWayBehind`, with the tile) when a
  signal on the track it stands on lets trains through only towards it. The request survives
  a save: bit 2 of the byte after the depot target (older saves have it clear).
- **Not done.** A route that needs a reversal on the way (run into a siding, change ends,
  carry on) is not searched. A train only turns where it stands.

### 4.8 Limiting factors and "Why?"

The simulation reports for every train, on request: its target speed, the rule that set it,
and where. The inspector turns it into one sentence. A sentence is only shown as a problem
when the train is well below what it could do (below 70 % of `VMAX` for more than 10 s, or
struggling).

| Code | Sentence | One-click fix |
|---|---|---|
| `curve` | "Held to {n} km/h by the bend at {place}: the next bend is only {d} tiles away." | "Show me" (highlights both bends) and "Ease this curve" (opens the track tool on the stretch). |
| `bridge` | "Held to {n} km/h by the {kind} bridge at {place}." | "Rebuild as {faster kind} (¤{n})". |
| `rail_kind` | "This track allows {n} km/h." | "Upgrade the stretch (¤{n})" when a faster kind exists. |
| `slow_vehicle` | "The {wagon model} in this train can only do {n} km/h." | "Replace with {faster model}" when one exists. |
| `order_limit` | "The line limits this train to {n} km/h." | "Remove the limit". |
| `struggling` | "Too heavy for the climb at {place}: {mass} t on a {n}-tile gradient with {power} kW." | "Add a second engine (¤{n})", "Shorten the train", "Show the gradient". |
| `underpowered` (level track, balancing speed below 70 % of `VMAX`) | "This engine can only pull this train at {n} km/h." | "Add a second engine", "Use {stronger model}". |
| `braking_for_signal`, `braking_for_station`, `braking_for_end` | not a problem; shown as status ("Slowing for {station}") | |
| `no_power` | "This train has no engine." | "Add an engine". |
| `running_round` | status: "The engine is running round its train." | |

### 4.9 Constants and difficulty

| Name | Value | Reasoning |
|---|---|---|
| `DYN_SCALE` | 4 | A loaded 290 t train behind a 700 kW engine reaches 60 km/h in about 20 s and 26 tiles, 90 km/h in about a minute. Lively, and still clearly slower than a light train. |
| `GRADE_RAIL` | Cozy 20, Easy 25, Medium 30, Hard 35, Godlike 40 ‰ | At 30 ‰ the same train balances at 27 km/h on a continuous ramp and at about 47 km/h on a ramp of alternating level and climbing tiles. Hills matter and gentle ramps are worth building. |
| `B_MIN` | 600 mm/s2 | Even an 1850 train with hand brakes stops from 50 km/h in 20 tiles. |
| `A_CURVE` | 12,000 mm/s2 | See 4.5. |
| `BEND_FREE` | 512,000 mm | |
| `CRAWL` | 1,400 mm/s | Slow enough to be an obvious problem. |
| `APPROACH_MIN` | 500 mm/s | |
| `STOP_SNAP` | 100 mm | |
| `END_MARGIN` | 2,000 mm | Room for the buffer stop. |
| `REVERSE_TICKS`, `RUNROUND_TICKS` | 150, 450 | |
| `TRAIN_MAX_LEN` | 480,000 mm, and at most 64 vehicles | Sixty tiles. Bounds look-ahead and platform lengths. |

Typical `brake` values for content: unbraked wagon 0; hand-braked van 300; continuous vacuum
or air brake stock around 1905, 400 to 500; modern stock 900 to 1,100. With `DYN_SCALE` a
1905 passenger train has `B` near 2,000 mm/s2 and stops from 100 km/h in about 24 tiles.

## 5. Test cases

Reference train **T**: one engine (90,000 kg, 700,000 W, 110,000 N, `air_front` 6,000) and
eight wagons of 25,000 kg loaded (`air_follow` 600 each), all `roll` 1000. `M` = 290,000,
`C_AIR` = 10,800.

1. **Forces at rest.** `F_drive` = 110,000; `R_roll` = 5,800; `a` = 4 x 104,200 x 1000 /
   290,000 = 1,437 mm/s2.
2. **Forces at 100 km/h** (27,778 mm/s) on the level: `F_drive` = 25,199; `R_roll` =
   290,000 x (20,000 + 720 x 27,778 / 1000) / 1,000,000 = 11,600; `R_air` = 10,800 x
   27,778 x 27,778 / 1,000,000,000 = 8,333.
3. **Acceleration run** on level track with no limit, from rest, with the integer update of
   4.6: after 600 ticks the speed is between 16,500 and 17,200 mm/s and the distance between
   200 and 220 m; after 1,800 ticks between 25,400 and 26,100 mm/s. (An implementation
   should then freeze its exact figures as a golden test.)
4. **Balancing on a ramp.** On a continuous climbing run with `GRADE_RAIL` 30 the train
   settles between 7,300 and 7,700 mm/s and holds it. On a run of alternating level and
   climbing tiles it settles between 12,000 and 14,500 mm/s (about 47 km/h).
5. **Half over the summit.** With the engine and four wagons on the level past a summit and
   four wagons still climbing, `R_grade` equals 4 x 25,000 x 9,810 x 30 / 1,000,000 =
   29,430 N.
6. **Crawl.** T with twenty loaded wagons (590,000 kg) on a continuous ramp cannot
   accelerate (`R_grade` = 173,637 N exceeds `TE`). It moves at 1,400 mm/s with `struggling`
   set, and "Why?" reports `struggling`.
7. **Braking distance.** With `B` = 2,000 and `v` = 27,778, a zero target appears in the
   authority at 200 m: the train stops with its head exactly on the target, and never
   decelerates faster than 2,100 mm/s2 averaged over any 30 ticks. **Clip:** if a test
   places a zero target closer than the braking distance (spec 04 never does), the head
   still stops exactly on it and the event `hard_stop` is raised for diagnosis.
8. **Exact stop.** A train approaching a station stop point from 60 km/h ends with `v = 0`
   and the head within 0 mm of the point, in fewer than 30 ticks after first reaching
   `APPROACH_MIN`.
9. **Curve table.** `v_bend` for `d` = 5,657, 8,000, 16,000, 32,000, 64,000, 128,000,
   512,000 mm is 9,051, 10,764, 15,223, 21,528, 30,446, 43,057, 86,115 mm/s.
10. **A single bend is free.** A route with one bend and no other within 64 tiles has the
    bend limit 86,115 mm/s.
11. **Bend binds for the whole train.** A 100 m train at a 38 km/h bend stays at or below
    10,764 mm/s from the tick the head reaches the bend until the tick the tail passes it,
    and starts braking early enough to be at the limit when the head arrives.
12. **Slow bridge.** T crossing a timber trestle (50 km/h) is at or below 13,889 mm/s while
    any vehicle is on the deck, and its limiting factor is `bridge`.
13. **Run-round.** A train of engine, tender (`stays_with_engine`) and five coaches reverses
    in a terminus platform: it stands 450 ticks, the consist becomes engine, tender, then
    the coaches in their old order counted from the new front, and the occupied span is
    unchanged. A double-ended railcar stands 150 ticks and its consist is unchanged.
14. **Determinism.** Two runs of any scenario above produce identical speed and position
    every tick. No floating point appears in the computation.
15. **Order independence.** Swapping the ids of two trains in a scenario with settled
    authorities does not change either train's trajectory.
16. **Overflow.** The largest train (64 vehicles, 6,400,000 kg) at 100,000 mm/s does not
    overflow 64-bit intermediates in any formula of 4.3 and 4.4.

## 6. Open questions

1. **`DYN_SCALE` and `B`.** They set the tempo of the whole game and the length of signal
   blocks. They need the M1 diorama on screen to tune by eye, then balance runs.
2. **Should trains stall on Hard and Godlike?** A true stall is a real consequence but can
   lock a network. Left as a crawl on all tiers until play-tests ask for more.
3. **Run-round look.** The simulation rule is settled; whether a dissolve is acceptable to
   the eye is an art decision. Alternatives: require a loop track at a terminus (too harsh
   for the benchmark player), or let early engines propel their trains at reduced speed.
4. **Braking on gradients.** Braking ignores the gradient: a train stops in the same
   distance uphill and down. Simple and exact. Revisit only if it looks wrong.
5. **Curve limit and train length.** OpenTTD lets short trains take tight reverse curves
   faster. Ours does not. Nobody is expected to miss it.
6. **Tilting, cant and high-speed track** are a `curve_factor` on the rail kind and possibly
   on the vehicle. Numbers wait for M4.
