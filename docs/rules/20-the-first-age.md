# The first age (step 2b)

Our own rules, after the plan (the notes of step 2b-first-age section 2) and the player's decisions of 2026-11-22
(the working notes): resources and research kept simple, the basics free, every works fed by train,
an age playable by someone who has never seen a production chain. Our own goods, names and numbers. This file holds
what the age adds as a whole; coal and fuel are in `18-fuel.md`, passengers and towns in `19-passengers-and-towns.md`,
the stock and the first chain in `16-goods-and-stock.md`, research in `17-research.md`. Code: `core/src/age.cpp`,
`towngrow.cpp`, `chain.cpp`, `mapchain.cpp`; the contract with the game is `core/include/wb/age.h` and `chain.h`. Every
number is in the table at the top of `chain.h`.

## One switch

The age runs on a map made with `MapOptions::mines` (only with `camps`; the game's `world.mines`). Without it the map,
its hash and its rules are exactly step 2a's: five research nodes, coaches that carry nothing, towns that stand still,
no fuel. Every older seed, script and save therefore plays as it did. A save keeps the switch.

## Goods

| Good | Kind | Comes from | Counts in the stock | Used for |
|---|---|---|---|---|
| Logs | raw | woodcutters' camp | when loaded (not shown) | the sawmill |
| Timber | made | sawmill: 1 log | when sawn | building; towns want it |
| Coal | raw | coal pit | when loaded | fuel; the ironworks; towns want it |
| Iron ore | raw | ore mine | when loaded (not shown) | the ironworks |
| Iron | made | ironworks: 1 ore and 1 coal | when smelted | the big things |
| Passengers | people | the houses in a station's reach | never | towns grow |

**The stock strip** shows what can be spent or burnt: timber, coal, iron (`stock_strip`), coal and iron dimmed with
their node's picture until that node opens, then the next age's first good locked.

**The stock changes in five ways only:** a raw good is loaded onto a train (up), a works makes a good (up), the
company builds with it (down), an engine burns coal (down), timber is set down in a town that wants it (down).
Setting goods down at a works never changes it, nor coal in a town.

## Sources and works

| Kind | Footprint | Takes | Makes | A unit every | Pile |
|---|---|---|---|---|---|
| Woodcutters' camp (source) | 2 x 2 | | 1 log | 3 s (20 a minute) | 60 |
| Sawmill (works) | 3 x 2 | 1 log | 1 timber | 2/3 s (90 a minute) | 60, shown |
| Coal pit (source) | 2 x 2 | | 1 coal | 3 s (20 a minute) | 60 |
| Ore mine (source) | 2 x 2 | | 1 iron ore | 3 s (20 a minute) | 60 |
| Ironworks (works) | 4 x 3 | 1 iron ore and 1 coal | 1 iron | 1.5 s (40 a minute) | 60, shown |

- **Pits and mines sleep** until their node opens (Coal; Iron): `WorksView::locked_by` names the node, the stall is
  `Asleep`, nothing is dug and nothing handed on. They wake with a full pile (`ChainEvent::SourceWoke`) and then
  behave like a camp: a unit at a steady rate into the pile, the pile handed to the nearest station that reaches them.
- **The ironworks is the second works the player places** (the Works tool, once the Iron node is open; free, like the
  sawmill; four by three tiles or turned three by four; the land is levelled under it; an undo step). It is the age's
  puzzle: **two inputs, each by train** to a station that reaches it.
  - It smelts **one ore and one coal into one iron** every 1.5 seconds **while it has both**. With one missing it
    stands still: its stall is `LacksInput` and `WorksView::lacks` names the missing good (with neither: `NoInput`).
  - What is delivered waits in its input piles (no cap; drawn full at 120, `kInputPileShown`).
  - Iron counts in the stock the moment it is made. Its yard shows the last 60. Nothing takes iron off the map in the
    first age, so the works hands none to its station; the flat wagon (20 iron) is ready for the next age and finds
    nothing to load yet.
  - 40 iron a minute while fed is two mines' and two pits' worth: one mine and one pit keep it half busy.
- **Wagons**: the ore wagon carries 20 iron ore (comes with the Iron node, as the flat wagon does); the coal wagon 20
  coal (the Coal node); the open wagon 20 timber, which now has somewhere to go (towns); the coach 30 passengers.
- **A works shares what it makes among every station that reaches it**, one each in turn, as far as each has room
  (a source still sends its pile to the nearest station only). So the sawmill's timber, once towns want it, waits at
  every station by the sawmill: also at a passenger station beside it, where an open wagon on the passenger train
  can take it along.
- Everything of step 2a holds for them: reach 3, goods waiting at a station up to 160 of a kind, half-second loading
  steps, first come first loaded, the full-load flag, nothing unloaded where it was loaded, undo.
- **Served.** A source is served once a train has taken its goods (`WorksView::served`; the deed "sources served").

## Pits and mines on the map

With `MapOptions::mines` the map maker places them as its very last pass, after the camps, with its own generators
(coal pits first, then ore mines): everything else on the map stays as without the option.

- **Four to six of each on a 128 x 128 map** (in proportion to the area on others, at least one of each).
- Each on four free land tiles whose corners lie within one level, levelled to one height without breaking the
  one-level rule round it; never on a farm field; no water or river within two tiles; **no road or house within six**.
- **In hills and rocky land:** every place is scored by the sloping tiles (one each) and rocky tiles (two each) within
  three tiles round it plus its own height; the hilliest third of all places is used first.
- At least 12 tiles (the larger of the x and y distances) from every other source, camps included.
- Seed 1 at 128: coal pits at 3 33, 119 105, 66 32, 35 64 and 22 121; ore mines at 115 24, 41 93, 104 62 and 103 31.

## Research: ten nodes and the gate

Research works as in step 2a (`17-research.md`): every deed counts what was done since the game began, for every
node at once; a node opens the moment all its deeds hold; the selected node is only what the goal card shows. The age
adds deed kinds (below) and ten nodes. Amounts set by the model of the natural play ("The pace").

| Node | Opens | Deeds |
|---|---|---|
| Signalling | signals, Suggest | 240 timber made; two trains |
| Coal | the coal pits wake; the coal wagon; coal in the stock | 700 timber made; two camps served |
| A stronger engine | the tender engine (burns coal) | 150 coal loaded; two towns linked |
| Town supplies | towns want timber and coal | 500 passengers carried; two towns served |
| Bridges and tunnels | bridges of 5 to 10 tiles head to head; tunnels | 1,200 timber made; three stations |
| Passenger service | stations of more than 10 platform tiles (up to 32) | 1,400 passengers carried; a served village (12 houses) |
| Iron | the ore mines wake; the ironworks; the ore wagon; the flat wagon; iron in the stock | 450 coal loaded; four trains |
| A goods engine | the goods engine; trains of more than six wagons | 120 iron made; a served town (32 houses) |
| Iron bridges and big stations | bridges longer than 10 tiles; stations of more than 32 platform tiles | 300 iron made; five stations |
| The next age (the gate) | closes the first age | 400 iron made; a served city (70 houses); every node above open |

(Round 2 moved the amounts: the engine's coal from 700 to 300 so the first tender engine starts with a quarter of an
hour of fuel, not three quarters; Town supplies ahead of Passenger service so towns take timber from about half an
hour on; Bridges and tunnels later, between them. On a map without the age Bridges and tunnels keeps step 2a's
1,550.)

Beyond the gate one node of the next age is shown locked ("Brick and stone", `NodeState::Later`, `NodeView::age` 2).

| Deed | Done when |
|---|---|
| Passengers carried | that many passengers set down at another town's station since the game began |
| Towns served | that many towns where passengers have been set down |
| A town of a size | a town the company serves has that many houses (the largest served town counts) |
| Sources served | that many sources of a kind whose goods a train has taken |
| Nodes open | that many of the age's other nodes open (the gate: all nine) |

- A map without towns asks for no town deed; fewer towns than a deed asks for: as many as there are.
- **Nothing costs or asks for a good the player cannot yet make**: coal deeds stand only on nodes after Coal, iron
  deeds and iron costs only on nodes after Iron (a test holds this).
- **The gate.** When The next age opens, `age_closed(sim)` turns true and `ChainEvent::AgeClosed` follows its
  `NodeOpened`. The game goes on as it was (step 2b ends there; the second age is not built).
- In the tree (`NodeView::col`, `row`, `after`): Signalling, Coal and Passenger service in the first column; Bridges
  and tunnels, A stronger engine, Town supplies in the second; Iron; then Iron bridges and big stations and A goods
  engine; the gate; the next age's node beyond it.

## What things cost in the age

The basics stay free (`16-goods-and-stock.md`): track, land, depots, removing, a station's first eight platform tiles,
every wagon and coach, the sawmill, the first engine. Timber pays for the middling things. Iron pays for the big
ones. Coal pays for nothing: it is fuel.

| What | Cost | Lock |
|---|---|---|
| A station's platform tiles 9 to 32 | 10 timber each | more than 10 tiles: Passenger service |
| A station's platform tiles beyond 32 | 5 iron each | Iron bridges and big stations |
| A bridge of up to 4 tiles head to head | 30 timber per tile between its heads | |
| A bridge of 5 to 10 tiles | 100 timber per tile between its heads | Bridges and tunnels |
| A bridge longer than 10 tiles (an iron bridge) | 20 iron per tile between its heads | Iron bridges and big stations |
| A tunnel | 120 timber per tile | Bridges and tunnels |
| A signal | 5 timber | Signalling |
| A tank engine (after the first) | 120 timber | |
| A tender engine | 400 timber (600 until the morning of 2026-11-23; on a map without the age: 300) | A stronger engine |
| The ironworks | 400 timber | Iron |
| A goods engine | 300 iron | A goods engine |
| A train's seventh wagon and more | free | A goods engine |
| The coal wagon; the ore and flat wagons | free | Coal; Iron |
| Timber set down in a town that wants it | it leaves the stock, one for one | Town supplies |

Refusals, the preview, undo and clones work as in step 2a: `Outcome::cost` lists each good, `Outcome::missing` what
is short, `Outcome::locked_by` the node; undo gives every good back.

**Sinks that are choices** (round 2). Timber: towns take all a player sends them, so every timber train is a choice
between a town's growth and the stock; the tender engine and the ironworks cost enough to be saved for. Iron: every
300 buys a goods engine (longer trains, more coal burnt), an iron bridge is 20 a tile, a great station 5 a tile.
Coal: the strong engines. A player who sends all his timber to towns keeps none to build with: the model holds its
timber trains back while it saves for the ironworks.

## The pace (modelled on four maps, `core/tests/scripts/age-pace.txt`, ctests `age_pace_1`, `_3`, `_7`, `_36`)

**Since 2026-11-25 (step 3b) the model runs with works on the map**: its numbers are in `25-works-on-the-map.md`, "The
pace" (the first 40 minutes as below; from Iron on 15 to 23 minutes faster; Founding at 53 to 57; the gate at 64 to
72). The table below is M14's model, kept as `age-pace-m14.txt`.

The same natural play on seeds 1, 3, 7 and 36 with the world, camps and mines, at normal speed, minutes after the
first log train starts, **with a layout the script finds itself** (headless `home` picks the camp a player would start
at; `routebuild` lays each line between the nearest camp, pit, mine, town or works: an L of track where one fits, a
way found tile by tile where not). A minute or two of building between steps:

- the home camp to a sawmill about 16 tiles off, a tank engine and three log wagons; when 120 timber is free a
  second camp with its own train; two minutes after Signalling the two nearest towns linked with stations where the
  houses are (7 to 18 houses in reach) and coaches when 120 timber is free;
- a minute and a half after Coal the nearest pit to a station with room for an ironworks later;
- a minute after A stronger engine the passenger train becomes a tender engine with five coaches (400 timber);
  when 400 timber is saved again (about ten minutes on) the first log train gets one too, with five wagons and
  full loads: it waits at the camp and burns all the same;
- a minute and a half after Town supplies a station by each sawmill to the nearest town, a tank engine and three
  open wagons each;
- two minutes after Iron the timber trains are held back until 520 timber is saved, then the ironworks by the coal
  station (400 timber) and the nearest mine to it (a tender engine if 400 timber is free, else a tank engine);
- from A goods engine on, every 300 iron buys a goods engine: for the coal train, the ore train, the two log trains,
  the passenger train; and whenever the engines in steam burn more than the coal trains bring, another pit is joined.

| Node | Seed 1 | Seed 3 | Seed 7 | Seed 36 |
|---|---|---|---|---|
| Signalling | 7.1 | 7.0 | 6.9 | 7.6 |
| Coal | 18.9 | 18.8 | 18.7 | 18.8 |
| A stronger engine | 24.9 | 24.8 | 24.7 | 24.8 |
| Town supplies | 29.9 | 29.9 | 21.1 | 22.5 |
| Bridges and tunnels | 31.1 | 31.0 | 30.9 | 31.0 |
| Iron | 39.9 | 39.8 | 39.7 | 39.8 |
| Passenger service | 56.4 | 63.0 | 37.3 | 39.4 |
| A goods engine | 73.2 | 67.1 | 72.3 | 64.2 |
| Iron bridges and big stations | 80.0 | 75.0 | 83.1 | 70.3 |
| The next age | 93.3 | 80.5 | 95.7 | 78.1 |

**The morning of 2026-11-23: the amounts after Coal were cut.** The playtest played the age to its gate in 162
minutes and found about 150 of them the clock running with nothing left to build (the notes of step 2b-playtest,
finding 7: 12 minutes for the engine's 300 coal, 16 for Bridges and tunnels, 41 for Iron, 69 from the first iron to
the gate). The gate stood at about three hours (the table before this one: 186.4, 176.7, 204.2, 179.1). Now: A
stronger engine 150 coal (was 300), Town supplies 500 passengers (800), Bridges and tunnels 1,200 timber (2,300),
Passenger service 1,400 passengers (2,600), Iron 450 coal (1,500), A goods engine 120 iron (250), Iron bridges and big
stations 300 iron (750), the gate 400 iron (1,400), a tender engine 400 timber (600); and a house costs 40 points plus 1 for every house the town has
(was 60 plus 3), so a served town is a city before the iron is made. Signalling and Coal are as they were: the first
twenty minutes held. **The half hour from Iron to A goods engine is this model's own**: it sends all its timber to
the towns and has to save for the ironworks (twice on maps where the mine does not reach the first); a player with
timber in the stock is through it in a few minutes. **Played** (the playtest's session 7, seed 1, through the real
input, with the gate at 500 iron and the tender engine at 600 timber): the gate at 77.3 minutes, about 41 of them
waiting (162 and about 150 before): 8.6 minutes for Coal's timber, 15.6 saving 600 timber for the tender engine
while the towns took half the timber, 17.1 for the gate's last 200 iron. The last two were then cut once more (the
tender engine to 400 timber, the gate to 400 iron: the table above); that last cut is not played.

(Round 3, burning by time: the model now also gives its first log train a tender engine when 600 timber is saved
again, about ten minutes after the first; and joins another pit whenever its engines in steam burn more than its coal
trains bring. Against round 2 the first seven nodes stand within a minute and a half; A goods engine, Iron bridges and
big stations and the gate come 6 to 16 minutes later on seeds 1, 3 and 36, because the ironworks now has to be
saved for: 129.1, 120.1, 122.6, 120.0 were 112.9, 107.6, 116.1, 114.4; the gate 186.4, 176.7, 204.2, 179.1 was
170.2, 168.3, 204.7, 173.5.)

- The test holds every node in one window for all four maps (Signalling 6 to 9; Coal 17 to 21; A stronger engine 23
  to 28; Town supplies 19 to 33; Bridges and tunnels 29 to 34; Passenger service 35 to 68; Iron 37 to 43; A goods
  engine 60 to 78; Iron bridges and big stations 66 to 88; the gate 74 to 101), and that no more than 1,200
  timber, 1,500 coal or 400 iron is ever held. (The paragraphs below describe the three-hour table of round 3.)
- **What differs between maps is passengers**: where the stations reach 14 to 18 houses (seeds 7 and 36) the two
  passenger nodes come half an hour sooner than where they reach 7 or 8. Timber, coal and iron run alike everywhere.
  Seed 7's gate is half an hour later: its served town starts at 21 houses with 7 in reach.
- **Unspent, seed 1** (timber / coal / iron at the tick each node opens): Signalling 120; Coal 460; A stronger
  engine 874 / 300; Town supplies 46 / 413; Bridges and tunnels 100 / 453; Iron 154 / 517; Passenger service 60 /
  499; A goods engine 0 / 875 / 250; Iron bridges and big stations 20 / 977 / 150; the gate 60 / 712 / 200.
- **The most ever held** (seeds 1, 3, 7, 36): timber 960, 917, 924, 918 (at 34 minutes, just before the first tender
  engine: 24 minutes of sawing); iron 300 on every map (a quarter of an hour of one mine); **coal 1,067, 1,044, 1,188
  and 562**: it stands at 300 to 520 while one pit feeds two tender engines (a quarter to half an hour of a pit), at
  860 to 980 after a second pit is joined for a second ironworks, and falls again as the goods engines come (712,
  683, 1,166 and 370 at the gate). Coal no longer piles into the thousands; seed 36 ends with the chip's warning on
  and three minutes of coal left, its next pit not yet joined.
- **Lean play** (`core/tests/scripts/age-first.txt`, a ctest, seed 1, fixed places; two camps with one tank engine
  each, three coaches behind a tank engine, one pit, one mine, never a tender engine, no timber for the towns): every
  node opens, the gate at 259 minutes.

## Saving

`Sim::save()` gives the whole game as bytes (no undo history, no news events, none of the views' "recent" counts) and
`Sim::load()` reads them; the game writes the files, keeps the autosaves and shows the slots. **A save is its
blocks, in order, each with its own version; a later build adds a block or a new version of one and still reads
every older one.**

| Block | Holds | Written |
|---|---|---|
| `WBS1` (version 2) | the land, track, bridges, tunnels, stations, depots, trains, orders | always |
| `WLD1`, `WLD2` | rivers, rocks, roads, houses, towns (2: with farm fields) | when the map has towns or rivers |
| `SIG1` | signals, reservations, wrecks | when there is anything |
| `CHN1` to `CHN3` | the stock, works and piles, goods waiting at stations, research, wagon loads (3: totals made) | when anything is not default |
| `AGE1`, `AGE2` | sources served; each train's fuel (2: counted in time); the coal burnt; each town's growth and building site | on a map with the first age |

- **Every older save loads**: a save from before the first chain is a sandbox as it was; a save of step 2a is the
  game of step 2a (five nodes, no passengers, no fuel) and plays on exactly as that build did: a test loads a save
  written by step 2a's build (11,178 bytes, in the tests as hex text) and holds this build to the stock, the research
  and the train stops that build reached nine thousand ticks later. A list of goods in an older block is shorter
  (step 2a had two goods, this build six): each block says how many it holds and is read by that.
- **`AGE1` carries its length**, so a later build can add to its end and this build skips what it does not know. A
  save from a newer build with a block this build has never heard of is refused whole; `load` then leaves the game
  as it was. Bytes cut short or changed are refused or load as written, never a crash (a test cuts and flips them).
- **The age's switch** (`MapOptions::mines`) is in the save: the `AGE1` block is there or it is not.
- **Towns** are tiles (houses, streets, levelled land) in the world block, plus their growth in `AGE1`: a save in the
  middle of a building site loads with the site and finishes it on the same tick.
- **`save_info(bytes)`** tells what a save holds without loading it into the game, for Continue and the slots: the
  format, the seed and size, the ticks played, sandbox or not, the age and whether it is closed, nodes open of how
  many, trains, stations, towns, the strip's stock, the largest town and its houses. It reads the save into a
  scratch game (a few milliseconds).
- `kSaveFormat` (4) is the newest block this build writes: 1 is step 1b, 2 signals, 3 the first chain, 4 the first age.

### The soak (`core/tests/scripts/age-soak.txt`, a ctest)

Twenty trains on the age map of seed 1 (38 stations, three ironworks, six camps with five sawmills, five pits, four
mines, passenger lines between all five towns), built at tick 0 in a sandbox so the lines depend on the map alone,
then played for **ten game hours** as a game. Beside it runs a copy that is never saved; the first is saved and loaded
back every five game minutes and plays on from the loaded game.

| | |
|---|---|
| Saves loaded back | 120, every one equal to the unsaved game (0 mismatches, 0 failed loads) |
| Save size | 91,086 bytes at the start, 107,248 after ten hours (the towns' 737 houses) |
| Memory | 8.8 MB at its peak, the same before and after |
| Speed | 13 to 38 s for both games on a shared machine: 28,000 to 82,000 ticks a second each, a thousand times normal speed or more |
| The game | all ten nodes open; 24,036 coal burnt; 2,789 train-seconds of crawling (before the first coal came); no lost train, no wreck; two towns boxed in by track and water wait |

A hundred hours is ten times this: the save grows only with the towns (they stop at their reach), memory does not
grow, and the run would take about two minutes.
