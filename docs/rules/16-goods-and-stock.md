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

Timber pays for the rest. Every number of the slice is in one table at the top of `core/include/wb/chain.h`
("The numbers"), set on 2026-11-22 for an hour's pace (`core/tests/scripts/chain-pace.txt`, below):

| What | Cost |
|---|---|
| A short bridge (up to 4 tiles head to head): each tile between its heads | 30 timber |
| A long bridge (opened by research): each tile between its heads | 100 timber |
| A tunnel (opened by research): each tile, mouths included | 120 timber |
| A new signal (on a piece without one; changing a signal's kind or facing is free) | 5 timber |
| A station's platform tiles beyond its first eight | 10 timber each |
| A tank engine while the company already has an engine | 120 timber (about two round trips of a first line) |
| A tender engine | 300 timber |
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
| Woodcutters' camp (source) | 2 x 2 | | 1 log | 90 ticks (20 a minute) | 60 logs (one three-wagon load) |
| Sawmill (works) | 3 x 2 | 1 log | 1 timber | 20 ticks (90 a minute: four camps' worth) | 60 timber (shown only) |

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
  - **Goods never go back where they came from** (as TTD refuses cargo at its source station): each wagon remembers
    the station its load was taken on at (the last one, when a wagon is topped up elsewhere) and never unloads it
    there, on this stop or any later one. A station that reaches both a camp and a sawmill does not loop on the spot;
    its logs go to a sawmill elsewhere.
  3. The train leaves when a step moves nothing, unless its order for this station has the **full-load** flag and a
     wagon that carries a good is not full: then it waits (TTD's "full load of everything").
- **First come, first loaded.** A train standing at a station loads a good only when no train that stopped there before
  it still has room for that good. The first takes what waits until it is full or leaves; the second waits its turn
  while goods it could take wait there (`Stall::WaitsTurn`), then loads. So a second train cannot starve a full-load
  order. (Order of arrival: the tick it stopped, then the train number.)
- `SetOrderFullLoad{train, index, on}` sets the flag on a station order (`NotAStationOrder` for a depot order). It is
  not an undo step, as the other order commands. A train with no orders, or stopping on the way at a station that is
  not its order's, loads and unloads but never waits for a full load.
- Trains run on nothing in 2a (fuel comes with the first whole age).

## Why nothing happens (`Stall`, for a small picture over the place)

| Where | Stall | When |
|---|---|---|
| Camp or works | NoStation | no station reaches it (a camp's pile fills and stays full) |
| Camp | PileFull | its pile and its station are both full: no train takes the logs away |
| Works | NoInput | nothing to work and not working (a sawmill without logs) |
| Station | ReachesNothing | it reaches no camp or works |
| Train at a station | NothingFits | goods wait here but none of its wagons takes them, or it waits for a full load of goods that never come here |
| Train at a station | WaitsTurn | goods it could take wait here, but a train that came first takes them |

## The pace (modelled, `core/tests/scripts/chain-pace.txt`, a ctest)

Seed 1 with the world and camps, normal speed, minutes after the first log train starts, played the natural way (the
plan's model): one camp and one three-wagon full-load train; when a second engine can be paid, half
a minute later a second train on the same line (it waits in its depot: the line is in use; Signalling counts it);
when Signalling opens, a minute and a half to add a second platform at each end and place signals by Suggest, and both
trains share the line; two minutes more for the town link; a minute and a half more for a second camp joined to the
same sawmill on its own line (signalled by Suggest); after A stronger engine, a minute and a half for a third camp
with a sawmill of its own.

| What | Minutes | Timber in the stock |
|---|---|---|
| The first timber | 0.7 | 1 |
| A short river bridge (60 timber) can be paid | 1.3 | 60 |
| A second engine (120 timber, about two round trips) can be paid | 4.1 | 120 |
| The second train bought and waiting in its depot | 4.6 | 0 |
| Signalling opens (240 made in all) | 10.1 | 120 |
| Both trains share the signalled line | 11.6 | 95 |
| The second camp's train starts (its line costs only the engine) | 15.1 | 25 |
| A stronger engine opens (700 made in all) | 24.8 | 425 (the tender engine is 300) |
| The third camp's train starts | 26.3 | 385 |
| Bridges and tunnels opens (1,550 made in all) | 39.3 | 1,155 (a ten-tile long bridge is 800, a six-tile tunnel 720) |

The research deeds count everything made since the game began (rule 17, changed). The test holds each time in a
window (a short bridge within 4 minutes, the second engine 2 to 7, Signalling 9 to 11.5, A stronger engine 21 to 27,
Bridges and tunnels 37 to 43), and checks that the second camp's line costs nothing but its engine, so a change of
the numbers that breaks the pace shows at once. With the first camp alone (`chain-first.txt`) the nodes open at about
10, 34 and 76 minutes.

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

## What the stock strip shows 

The strip at the top left shows the goods that can be spent. In step 2a everything is paid in timber, so the strip shows
timber and the dimmed chip of the next good. Logs still count in the stock when loaded (the rule above, kept for coal as
fuel later), but a raw good that pays for nothing is not listed: its chip only ever grew and read as money that cannot
be spent. Where logs are is shown on the map: the chips over camps, stations and sawmills.

## Step 2b: the first age

On a map made with `MapOptions::mines` the first age adds coal, iron ore, iron and passengers, coal pits, ore mines
and the ironworks, fuel, towns that grow, ten research nodes and costs in iron: `18-fuel.md`,
`19-passengers-and-towns.md`, `20-the-first-age.md`. What changes in this file's rules there:

- The coach carries 30 passengers; the open wagon's timber has somewhere to go (towns that want it).
- A raw good still counts when loaded and a made good when made. **Coal alone is set down at any station** other than
  where it was loaded (`18-fuel.md`); **timber set down in a town is spent** (`19-passengers-and-towns.md`).
- **A works shares what it makes among every station that reaches it**, one each in turn; a source still sends its
  pile to the nearest station. A works hands goods on only while something takes them: timber once towns want it;
  iron not at all in the first age.
- New stalls: `Asleep` (a pit or mine whose node is not open), `LacksInput` (an ironworks short of ore or of coal),
  `NoCoal` (a train crawling). Passengers waiting on a platform are nothing to a goods train (`NothingFits` looks only
  at goods), and a station that reaches houses reaches something.
- The stock strip: timber, coal, iron (`stock_strip`).
- Round 2: on an age map a tender engine costs 400 timber (600 until the morning of 2026-11-23; 300 without the age), the ironworks 400 timber, a goods
  engine 300 iron (`20-the-first-age.md`, "What things cost in the age").
