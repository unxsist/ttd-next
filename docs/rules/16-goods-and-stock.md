# Goods and the stock (step 2a)

Our own rules, after the plan (the notes of step 2a-first-chain section 2) and the player's decisions of 2026-11-22
(the working notes). The economy is ours, not TTD's: no money, no ratings, no calendar. Where a
rule says "as TTD" (a station's reach, loading, the full-load flag) it follows how OpenTTD behaves, written in our own
words in `docs/mechanics/06-stations-and-ratings.md` and `11-orders-and-lines.md` (their "our design" parts belong to
the old game). Code: `core/src/chain.cpp`, `core/src/mapchain.cpp`; the contract with the game is
`core/include/wb/chain.h`.

## Goods

- Every good has a stable id, a key (`logs`, `timber`) and an English name; ids are never reused and new goods are
  appended (dozens by the last age). A good is **raw** (cut, dug or grown at a source on the map) or **made** (at a
  works the player places).
- Step 2a has two: **logs** (raw) and **timber** (made from logs).

## The stock

- One count per good for the whole company, never below zero.
- **A raw good counts when a train loads it** at a station (the company has taken it). **A made good counts the
  moment a works makes it.** (The plan said only how timber enters; logs need a rule too, since later engines draw
  raw coal from the stock. Counting at loading keeps "by train, always": a camp nobody serves adds nothing.)
- The stock is credit: spending it removes no goods from the map, from stations or from wagons.

## What is free, what costs goods

The basics are free, always, so a player can never be stuck: track, land (raise, lower, land that adjusts), depots,
removing anything, a station's first **eight** platform tiles, wagons and coaches, works (a sawmill), and the first
engine while the company has none (the tank engine).

Timber pays for the rest (first numbers, `chain.h`):

| What | Cost |
|---|---|
| A bridge: each tile between its heads | 10 timber |
| A tunnel: each tile, mouths included | 15 timber |
| A new signal (on a piece without one; changing a signal's kind or facing is free) | 3 timber |
| A station's platform tiles beyond its first eight | 5 timber each |
| A tank engine while the company already has an engine | 30 timber |
| A tender engine | 60 timber |
| A clone | what its engines cost (its wagons are free) |

- **Sharpened from the plan:** "a small station (up to two tracks, four tiles long)" became "a station's first eight
  platform tiles are free", counted per station: a two by four station and a one by eight platform are both free, and
  a station that grows pays only for the tiles past eight. It is one rule the preview can say in a number, and it never
  refuses a shape. "Every engine after the first train's" became "an engine is free while the company has none", so
  selling the only engine and buying another is free again (never stuck).
- **The preview** carries the cost (`Outcome::cost`) for every command, nothing when free. When the stock is short the
  command is refused with `NotEnoughGoods` and `Outcome::missing` lists each good with what it needs and what the stock
  has ("needs 12, you have 5"); the preview's lists stay filled so the ghost can be drawn red.
- **Undo gives all of it back**, redo spends it again (refused when the stock is short now). Removing gives nothing
  back.
- Money: the old `Price` fields stay as placeholder numbers in the outcome; nothing is charged in money and nothing is
  refused for it. The game shows only goods.

## Sources and works

One table of kinds (`works_kind_info`). A kind has a footprint, what it takes and makes per unit, how many ticks a
unit takes, and the cap of its own pile.

| Kind | Footprint | Takes | Makes | A unit every | Pile cap |
|---|---|---|---|---|---|
| Woodcutters' camp (source) | 2 x 2 | | 1 log | 40 ticks (45 a minute) | 80 logs |
| Sawmill (works) | 3 x 2 | 1 log | 1 timber | 20 ticks (90 a minute) | 60 timber (shown only) |

- **A camp cuts logs at its steady rate into its pile, served or not, until the pile is full; then it waits.** A new
  map starts with every camp's pile full, so the first train loads at once.
- **A sawmill saws one log into one timber at its rate while it has logs.** Each timber counts in the stock at once.
  Its pile shows the last 60 made; a full pile never stops it (the stock is credit).
- **Handing on.** Every half second (`kLoadStepTicks`) a source hands its pile to the nearest station that reaches it
  (ties: the lower station id), up to that station's cap (`kStationWaitCap`, 160 of a good); what does not fit stays in
  the pile. A works hands on what it makes only when some works kind takes that good (none in 2a: timber stays in the
  sawmill's yard).
- **The sawmill takes every log unloaded for it**; logs wait in its input until sawn (no cap).
- A works shows as **working** for three seconds after each unit (saws turn, smoke rises).

### Placing and removing (the Works tool)

- `BuildWorks{tile, kind, rotated}`: the south-west tile and whether the footprint is turned (3 x 2 becomes 2 x 3).
  Only works the player may place (the sawmill); a source is refused (`NotPlaceable`).
- Every tile must be free land inside the map's inner area: no track, station, depot, bridge head, tunnel mouth, other
  works, river, house, road or water, and not under a bridge. All or nothing: every problem tile is listed in
  `tiles_refused` with the first one's reason.
- **The land adjusts** (`13-land-adjusts.md`): the footprint is levelled to one height, the least earth, as a station
  is; held land refuses it with the reason of what held it. With land that adjusts off, the footprint must already be
  flat (`WrongSlope`). Never at the water's edge.
- Trees, rocks and fields on its tiles are cleared. A works costs no goods.
- `RemoveWorks{tile}` (any of its tiles) takes it away with its piles; the land stays level. A camp cannot be removed
  (`SourceNotRemovable`). Both are undo steps; undo brings the works back with its piles as they were.
- On a works tile nothing else can be built (`WorksInWay`), its corners cannot be raised or lowered, it holds land that
  adjusts, and no bridge passes over it. A tunnel may pass under.

### Camps on the map

With `MapOptions::camps` the map maker places camps as its very last pass, with its own generator, so the land, woods,
rivers, towns and fields stay as before (with the option off nothing changes at all, and the map and hash are exactly
as without it):

- 6 to 10 on a 128 x 128 map (in proportion to the area on others, at least one), at least 14 tiles apart.
- Each on four free land tiles whose corners lie within one level, levelled to one height without breaking the
  one-level rule round it; not at the water's edge; no water or river within two tiles; no road or house within four.
- At the edge of a wood: at least 12 tiles with two or more trees within three tiles round it, and at most five trees
  on its own tiles (cleared).

## A station's reach (as TTD's catchment, simplified)

- A station **reaches** a works when one of its platform tiles lies within **3 tiles** of the works' footprint (the
  larger of the x and y distances). No ratings, nothing is lost, no acceptance thresholds.
- A source's goods go to the **nearest** station that reaches it. A station **takes** a good when a works it reaches
  uses it; unloaded goods go to the nearest such works (ties: the lower id).
- A station's waiting goods go with it when its last tile is removed (undo brings them back).

## Trains at stations (loading and unloading, as TTD)

- Wagons carry one good each: the **log wagon** 20 logs; the **open wagon** 20 timber (nothing waits for it in 2a);
  coaches and covered vans nothing yet; engines nothing.
- A train that stops at a station stands at least its three seconds, as before. Every half second (`kLoadStepTicks`,
  in step with the tick, so a save in the middle loads on exactly as without one) each wagon moves up to five
  (`kLoadPerStep`):
  1. **Unload** first: goods the station takes go to the works that takes them. While anything unloads nothing loads.
  2. **Load** then: each wagon takes what waits of its good, up to its capacity. A raw good counts in the stock now.
     Once it has loaded in a stop nothing more unloads in that stop, so a station that reaches both a camp and a
     sawmill never hands the logs it just gave straight back (TTD never delivers goods to the station they came from;
     ours is the simpler per-stop form).
  3. The train leaves when a step moves nothing, unless its order for this station has the **full-load** flag and a
     wagon that carries a good is not full: then it waits (TTD's "full load of everything").
- Two trains loading at one station share what waits, each on its own half-second beat (the beat is set by the tick
  and the train's number); there is no reservation for the first to arrive as yet.
- `SetOrderFullLoad{train, index, on}` sets the flag on a station order (`NotAStationOrder` for a depot order). It is
  not an undo step, as the other order commands. A train with no orders, or stopping on the way at a station that is
  not its order's, loads and unloads but never waits for a full load.
- Trains run on nothing in 2a (fuel comes with the first whole age).

## Sandbox

- A flag in the state: everything open and free, research does not count. `SetSandbox{on}` (not an undo step,
  logged); the headless line `sandbox on|off`.
- **A map made without `camps`, and every save from before 2a, is a sandbox**: the older scripts, tests, saves and the
  demo railway run exactly as before (their maps, saves and hashes are unchanged: the chain's save block is written
  only when anything in it is not default). A map made with `camps` starts as a game.

## Saving

A `CHN1` block after the rest, only when anything is not default: the sandbox flag, the stock, the works with their
piles and timers, the goods waiting at stations (and which goods have arrived there, for the news), research, and per
train its wagons' loads, its loading state and its orders' full-load flags. Events for the news are not saved.

## Events (for the news tray)

Not saved; each with a growing sequence number: the first time a good is loaded or unloaded at a station, a works'
first unit (the first timber), a node opened. The last 64 are kept.
