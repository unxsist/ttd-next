# 11. Orders and lines

Status: draft 1. M2 needs lines with stops, the automatic loading behaviour, consists and
buying (4.1 to 4.5, 4.8). Spacing is wanted for M2 if cheap. Expert instructions,
conditions, timetables and folders are M3. Roads vehicles use the same model (spec 14).

## 1. Purpose

A **line** is how the player says what a vehicle should do: "run between these stops, with
this kind of train". The player draws a line and adds trains to it; the game fills in the
sensible defaults (what to load where, how long to wait, how to keep trains apart).
Everything an OpenTTD expert can do with an order list is still there, inside the line.
This serves **building networks** (a line is the thing the network diagram draws) and
**growing the business** (a line is the unit that makes or loses money).

## 2. How OpenTTD does it

Sources read: `src/order_cmd.cpp` (`CmdInsertOrder`, `CmdModifyOrder`, `ProcessOrders`,
`UpdateOrderDest`, `ProcessConditionalOrder`, `CmdCloneOrder`), `src/order_type.h`,
`src/order_base.h`, `src/timetable_cmd.cpp` (`UpdateVehicleTimetable`, autofill),
`src/group_cmd.cpp`, `src/economy.cpp` (`LoadUnloadVehicle`, `UpdateLoadUnloadTicks`,
`PrepareUnload`, the cargo reservation for full-load orders), `src/vehicle.cpp`
(`BeginLoading`, `LeaveStation`, implicit orders).

**Orders belong to vehicles.** Every vehicle has an ordered, cyclic list of orders and a
pointer to the current one. Several vehicles can share one list (a change to it changes all
of them); a new vehicle can copy or share another's list. There is no separate route
object: a "route" is whatever list some vehicles happen to share.

**Order types.**

- *Go to station*, with: a non-stop setting (whether to stop at stations met on the way,
  and whether to stop at the destination or merely pass it); a load setting (load what is
  there; wait for a full load of everything; wait for a full load of any one cargo; do not
  load); an unload setting (deliver if accepted; unload everything; transfer; do not
  unload); for trains, where along the platform to stop (near end, middle, far end).
- *Go to waypoint*: a named marker on track, used to force a route.
- *Go to depot*: always, or only if service is due; optionally stop there; a named depot or
  the nearest.
- *Conditional jump*: jump to another order if a tested value compares as stated. Values:
  load percentage, reliability, top speed, age, whether service is required, remaining
  lifetime, or unconditionally.
- *Implicit orders*: by default a train stops at any station it passes, and such stops are
  inserted into its list automatically, greyed. New players meet this as "why does my
  express stop everywhere".

**At a station.** Loading and unloading proceed in steps a short fixed time apart. In each
step each vehicle of the train moves up to its "load amount" of cargo, first unloading
whatever its order says, then loading. A train longer than the platform works on all
wagons but each step takes longer in proportion to the overhang. With "full load" the
vehicle stays until full; an option reserves waiting cargo for the first vehicle to arrive
so that two full-loading trains do not each wait half full. The vehicle then leaves, and
its order pointer advances.

**Timetables.** Each order can carry a travel time and a wait time, entered by hand or
recorded automatically from one run ("autofill"). A vehicle knows how late or early it is
and waits at stations if early. A start date offsets vehicles sharing a list, which is how
experts space them. There is no automatic spacing: vehicles sharing orders bunch up unless
the player staggers them.

**Groups.** Vehicles of one type can be placed in named, nested groups. A group is a
convenience: it carries replacement rules, a livery, and bulk commands. It is unrelated to
orders.

**Quirks.**

- Orders per vehicle make the common case (ten trains doing the same thing) depend on
  knowing about shared orders.
- Defaults are wrong for beginners: trains stop at every station they pass and leave
  half-empty.
- "Full load" at a station with a poor supply parks a train for months; without it the
  train shuttles empty. Nothing in between without timetables.
- Bunching: three buses arrive together, then nothing for a month. The cure (timetable
  with offsets) is the least approachable screen in the game.
- "Transfer" and "unload" differ subtly and both differ from the default.
- Conditional orders are jumps by index, which reads like a program.

## 3. What we keep, what we change, and why

| Keep | Why |
|---|---|
| A cyclic list of stops with per-stop instructions | It is the right primitive. |
| Full load, load what is there, no loading; deliver, transfer, no unloading | Experts need all of them (plan: "expert orders inside a line"). |
| Waypoints to force a route, depot visits, conditions, timetables | Same. |
| First-come cargo reservation between trains loading the same cargo | Stops two trains starving each other. |
| Shared behaviour for all vehicles of a route | Now by construction. |

| Change | Why |
|---|---|
| The list belongs to a **line**, a named object with a colour, a consist and vehicles | Plan: "lines first: draw a line, assign vehicles". It is also what the network diagram draws. |
| Trains stop only at the stops their line lists | The implicit-stop default is a historical accident. |
| The default instruction is **auto**: deliver what is accepted, load what the line carries, wait for a full load only where that is what a human would choose, never for ever | The benchmark player should get a working, profitable line from two clicks and a train. |
| Trains on a line keep apart by themselves | Bunching has no upside. A fixed timetable remains for those who want one. |
| Conditions read as sentences attached to a stop ("skip this stop when...") | Same power for nearly every real use, no index arithmetic. A raw jump remains for experts. |
| A line owns a consist, and "add a train" builds it | Buying is one action. |
| Lines report why they make or lose money | "Why?" on everything. |

## 4. Our design

### 4.1 Lines

A **line** has: owner, name, colour, transport type, a list of **entries**, a shape
(**loop**: after the last entry comes the first; or **there and back**: the list is run
forward then backward, end stops once each), a **consist** (4.8), its vehicles, options
(speed limit, allowed platforms per stop, spacing on or off, service depot), a folder
(4.10), and statistics (4.11).

Every vehicle that is not stopped in a depot belongs to exactly one line. (A vehicle
without a line stands in its depot.) Each vehicle keeps: its position in the line's list,
and whether it is running forward or backward on a there-and-back line.

Commands: `CreateLine`, `EditLine` (entries, options, consist), `AssignVehicle(vehicle,
line)`, `DeleteLine` (its vehicles go to the nearest depot and stop).

### 4.2 Entries

An entry is one of:

| Entry | Meaning |
|---|---|
| **Stop** at a station | Go there, stop at a platform, exchange cargo, depart. |
| **Via** a waypoint or a station | Pass it without stopping. Only shapes the route (spec 05). |
| **Depot** visit (expert) | Go to a named depot (or the nearest), be serviced, come out. |

A **waypoint** is a named marker on one plain track piece (`PlaceWaypoint`, ¤100).

A stop carries instructions. Each has a default so that a new stop needs none.

| Instruction | Values (default first) |
|---|---|
| `unload` | **auto**; deliver only; unload everything (transfer); nothing |
| `load` | **auto**; what is there; full (all cargoes); full (any one cargo); nothing |
| `max_wait` | **auto**; a time; none |
| `cargoes` | **all the consist carries**; a subset to load here |
| `platforms` | **any**; a set |
| `position` | **far end**; middle; near end (spec 06 4.3) |
| `condition` (expert) | **none**; one sentence from 4.7 |
| `depart` (expert) | **none**; a timetable offset (4.6) |

### 4.3 What a vehicle does next

When a vehicle finishes an entry (departs a stop, passes a via, leaves a depot) or is
assigned to a line, it advances to the next entry in its direction, wrapping or turning
round at the ends according to the line's shape. If that entry is a stop with a condition
that holds, it is skipped and the advance repeats (at most once round the list; if every
stop is skipped the vehicle stays where it is and reports `all_skipped`). The entry's
station, waypoint or depot becomes the destination for spec 05.

A train that has just been assigned heads for the first stop of the list it can reach.

Trains never stop at stations that are not their current destination.

### 4.4 At a stop

On arrival (head at the stop point, speed zero) the train is **standing** at the station
and is added to the end of the station's arrival order. Then, every `LOAD_STEP = 30` ticks,
the station processes the vehicles standing at it in arrival order. For each vehicle that
is at the platform (spec 06 4.3):

1. **Unload**, up to the cargo's `handling` units per step (content: passengers 6, mail 4,
   bulk freight 3, flour 2; per vehicle), choosing per batch aboard:
   - `auto`: deliver it if the station accepts the cargo and is not the batch's origin;
     otherwise keep it aboard.
   - `deliver only`: the same.
   - `unload everything`: deliver if accepted and not the origin; otherwise put it in the
     station's waiting cargo as a transfer (spec 07 4.4).
   - `nothing`: keep everything.
2. **Load**, only once the vehicle has nothing left to unload, up to `handling` units per
   step, from the station's waiting cargo of each cargo the vehicle can carry and the stop
   allows, longest transit time first (spec 06 4.5). Waiting cargo is handed out in
   arrival order, so the train that came first fills first.
   - `nothing`: do not load.

A vehicle beyond the platform does neither (spec 06, `beyond_platform`).

### 4.5 Departure

A standing train is **ready to depart** when all of these hold:

1. It has stood at least `DWELL_MIN = 150` ticks.
2. Nothing remains that it should unload here.
3. Its load rule is satisfied:
   - `what is there`: the last step loaded nothing, or it is full.
   - `full (all)`: every vehicle that carries an allowed cargo is full. `full (any)`: for
     at least one cargo, every vehicle carrying it is full.
   - `nothing`: always.
   - `auto`: decided per stop when the train arrives:
     - if the train carries passengers or mail: as `what is there`;
     - otherwise, if the station accepts none of the train's cargoes (a pure pick-up
       point): as `full (all)`;
     - otherwise: as `what is there`.
4. Or its wait has run out: the time standing has reached `max_wait`. `auto` means
   `AUTO_WAIT = 3,000` ticks (one economy month) when rule 3 is acting as `full`, and
   `DWELL_MAX = 600` ticks otherwise; `none` means rule 3 must be met.
5. Spacing or timetable allows it (4.6).

A ready train asks for authority (spec 04) and leaves when it has it. Leaving removes it
from the station's arrival order.

### 4.6 Spacing and timetables

**Spacing** (default on for lines whose consist carries passengers or mail, off for
others). A line keeps, per stop, the tick of the last departure in each direction, and a
measured **round time**: the average of the last `ROUND_SAMPLES = 4` completed circuits of
the list by any of its vehicles (not available until one circuit is complete).

At the line's first stop only (the **timing point**; a there-and-back line also uses its
last stop), a train is not ready to depart before

```
last departure here in this direction + round time / number of vehicles on the line * SPACING / 1000
```

`SPACING = 800`. So trains spread to within 80 % of even spacing and a late train is not
held further. With one vehicle, or no round time yet, there is no hold.

**Timetable** (expert, replaces spacing on that line). The line has a **cycle** in ticks
(entered, or "measure" sets it to the round time rounded up to 10 s). Each stop has a
`depart` offset within the cycle, filled in automatically from measured running times and
editable. The line's `n` vehicles are given slots `k x cycle / n`. A train in slot `k` is
not ready to depart a stop before the next tick `T` with `T mod cycle = (offset + k x cycle
/ n) mod cycle` that is not more than half a cycle after its arrival; a train that arrives
later than that leaves when otherwise ready, and its lateness is recorded.

### 4.7 Expert entries and conditions

**Conditions.** A stop may carry one: "skip this stop when {subject} {is below / is above}
{value}". Subjects:

| Subject | Value |
|---|---|
| the train's load of {cargo} | percent of capacity |
| {cargo} waiting at this station | units |
| this station's rating for {cargo} | percent |
| the train's wear | percent (spec 10) |
| always | (disables a stop without deleting it) |

An expert line may also contain a raw **jump** entry: "go to entry {k} when {condition},
otherwise continue", with the same subjects.

**How OpenTTD's orders map.**

| OpenTTD | Here |
|---|---|
| Go to station | Stop |
| Non-stop, via | The default behaviour; a Via entry |
| Implicit stops | Do not exist |
| Go to waypoint | Via |
| Go to depot, service if needed | Automatic (spec 10 4.7); or a Depot entry; or the line's service depot option |
| Go to depot and stop | `SendToDepot` command, not an order |
| Full load, full load any, no loading | `load` |
| Unload, transfer, no unloading | `unload` |
| Stop location | `position` |
| Conditional jump on load, reliability, service | Condition on a stop; raw jump |
| Conditional on age, top speed, remaining life | Not provided: fleet policies cover them (spec 10 4.8) |
| Speed limit on an order | Line speed limit |
| Timetable times, start date offsets | Spacing; cycle with offsets |
| Shared orders, cloning | Every vehicle on a line shares it; "add a train" |
| Groups | Lines, and folders of lines |

### 4.8 The consist

A line's **consist** is an ordered list of vehicle models. `BuyTrain` (spec 10 4.3) builds
it. Rules: at least one powered vehicle; all models usable on one track class; length at
most the line's `max_length`.

`max_length` is, by default, the length of the shortest platform among the line's stops
(the longest platform at each station that the line may use), and follows changes to them;
it can be set by hand. With no stops yet it is `TRAIN_MAX_LEN`.

When a line is created the UI proposes a consist: the newest engine on sale that can pull
it, and as many wagons as fit `max_length` for the cargoes produced and accepted at the
chosen stops (passengers and mail between towns; the produced cargo for an industry). The
proposal is UI; the command carries an explicit list.

Changing a line's consist does not change trains already running. Each such train is
flagged `differs`; it is rebuilt to the new consist at its next depot visit if the line's
option "keep trains to the consist" is on (default), paying prices and receiving values as
in spec 10 4.8, with the same affordability rule and alert.

### 4.9 Editing a line while trains run

- Adding, removing or reordering entries takes effect at once. A vehicle's position follows
  the entry it was heading for; if that entry was removed it heads for the next. Its
  authority is trimmed (spec 04 4.7).
- A stop whose station is demolished is removed from every line; lines left with fewer
  than two stops are **incomplete**: their vehicles finish unloading where they can and
  then wait at their current station, reporting `line_incomplete`.
- Assigning a loaded vehicle to another line is allowed; its cargo stays aboard until some
  stop accepts it or it is unloaded by instruction.

### 4.10 Folders

Lines can be placed in named, nested **folders**. A folder can carry the fleet policies of
spec 10 4.8 and a livery; a line inherits from its folder, a folder from its parent, the
top from the company. Nothing else depends on folders.

### 4.11 Statistics and "Why?"

Per line and economy year (this and last): income (its shares, spec 07 4.4), running costs
of its vehicles, profit, units carried per cargo, average load on departure (‰ of
capacity), time share of its trains spent running, loading, and waiting for a path,
average lateness if timetabled.

| Code | Sentence | One-click fix |
|---|---|---|
| `runs_empty` | "{Line}'s trains leave {x} % full on average." With the cause that fits: "There is not enough {cargo} at {station} for {n} trains" / "They do not wait to fill up at {station}". | "Remove a train" / "Wait for a full load at {station}". |
| `waits_long` | "Trains on {line} spend {x} % of their time waiting at {station} for a full load." | "Leave after at most {t}" / "Remove a train". |
| `too_few` | "{Cargo} piles up at {station} ({n} waiting, rating {r} %)." | "Add a train (¤{n})". |
| `losing_money` | "{Line} lost ¤{n} last year: it earned ¤{a} and its {k} trains cost ¤{b} to run." Followed by the largest of the three above. | as there |
| `bunched` | "Trains on {line} run in a pack." (only when spacing is off) | "Keep trains apart". |
| `line_incomplete` | "{Line} needs at least two stops." | "Edit the line". |
| `all_skipped` | "Every stop of {line} is being skipped by its conditions." | "Edit the line". |
| `no_route` | from spec 05, shown on the line: "{Line} cannot get from {A} to {B}: ..." | as in spec 05 |
| `differs` | "{n} trains on {line} do not match its consist yet; they will be changed at their next depot visit." | "Send them now". |
| `stuck_cargo` | "{Train} is carrying {cargo} that none of its stops accepts." | "Unload everything at {station}". |

### 4.12 Constants

`LOAD_STEP` 30 ticks; `DWELL_MIN` 150; `DWELL_MAX` 600; `AUTO_WAIT` 3,000;
`ROUND_SAMPLES` 4; `SPACING` 800 ‰; `handling` per cargo in content data. Nothing varies by
tier.

## 5. Test cases

1. **Two clicks.** A line "colliery station, power station stop", loop, all defaults, one
   train of eight coal wagons: at the colliery the load rule resolves to `full (all)` with
   a wait of at most 3,000 ticks; at the power station to `what is there`; the train
   delivers there and returns empty; it never stops at a station in between.
2. **Never for ever.** The colliery's line is cut off from supply (the station's rating
   collapses): the train still leaves the colliery 3,000 ticks after arriving, part
   loaded.
3. **Passenger auto.** A passenger train at a town station stands at least 150 ticks,
   leaves when a step boards nobody, and at the latest after 600 ticks.
4. **Handling rate.** Five coaches at the platform board at most 30 passengers per step;
   200 waiting passengers take seven steps (210 ticks).
5. **Unload before load.** A coach with 30 passengers to deliver and 40 waiting to board
   needs five unloading steps before its first loading step.
6. **First come.** Two coal trains with `full` stand at one station; 50 t arrive per month:
   the first to arrive receives all of it until it is full or its wait runs out; only then
   does the second receive any.
7. **Transfer.** `unload everything` at a station that does not accept the cargo leaves the
   batch in the station with a new leg recorded and no payment (spec 07 test 7).
8. **Own origin.** With `auto`, cargo arriving back at its origin station stays aboard.
9. **There and back.** Entries A, B, C: a train visits A, B, C, B, A, B, C...; C and A
   once per circuit.
10. **Spacing.** Four trains start together on a loop with a round time of 4,000 ticks:
    at the timing point the second is held until 800 ticks after the first departed, and
    so on; after two circuits no two consecutive departures from the timing point are
    less than 800 ticks apart.
11. **Late trains are not held.** A train that reaches the timing point 2,000 ticks after
    the previous departure leaves as soon as it is otherwise ready.
12. **Condition.** "Skip this stop when the train's load of coal is above 90 %" on a second
    pick-up stop: a train full after the first pick-up runs straight to the delivery stop.
13. **Edit under way.** Removing the stop a train is running toward makes it head for the
    following stop from its next stopping place; it does not reverse on the main line.
14. **Station demolished.** A two-stop line loses a stop: the line is incomplete, its
    train unloads if it can and waits, `line_incomplete` is reported; adding a stop
    resumes service.
15. **Consist change.** A line's consist gains a wagon: running trains are `differs`; each
    gains the wagon at its next depot visit and pays its price.
16. **Max length follows platforms.** Extending the shortest platform of a line by two
    tiles raises `max_length` by 16,000 mm.

## 6. Open questions

1. **How smart should `auto` be?** The rule in 4.5 is deliberately small. It does not know about
   return loads, seasonal supply or two pick-ups.
2. **One consist per line.** OpenTTD lets every vehicle of a shared order list differ. A
   line with mixed trains (a long one and a short one) is not possible here except by
   switching "keep trains to the consist" off. Acceptable?
3. **Spacing at one timing point** is simple but lets trains bunch again on a long line.
   Holding at every stop evens it out more and slows the line. Tune on real lines.
4. **Passing through a station as a Via** currently never stops. A "request stop" (stop
   only if cargo waits) is a natural small addition for rural lines.
5. **Line colours and the network diagram** need a rule for shared track (parallel
   ribbons). That is UI, but the simulation must be able to list which lines use which
   pieces: spec 05's UI route search provides it.
6. **Raw jumps** keep parity with OpenTTD experts. If nobody uses them in M3 play-tests
   they should go.
