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
| Bridges and tunnels | bridges of 5 to 10 tiles head to head; tunnels | 1,550 timber made; three stations |
| A stronger engine | the tender engine (burns coal) | 700 coal loaded; two towns linked |
| Passenger service | stations of more than 10 platform tiles (up to 32) | 2,250 passengers carried; a served village (12 houses) |
| Town supplies | towns want timber and coal | 3,000 passengers carried; two towns served |
| Iron | the ore mines wake; the ironworks; the ore wagon; the flat wagon; iron in the stock | 1,700 coal loaded; four trains |
| A goods engine | the goods engine; trains of more than six wagons | 250 iron made; a served town (32 houses) |
| Iron bridges and big stations | bridges longer than 10 tiles; stations of more than 32 platform tiles | 750 iron made; five stations |
| The next age (the gate) | closes the first age | 1,250 iron made; a served city (70 houses); every node above open |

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
every wagon and coach, every works (the sawmill and the ironworks), the first engine. Timber pays for the middling
things as before. Iron pays for the big ones. Coal pays for nothing: it is fuel.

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
| A tender engine | 300 timber | A stronger engine |
| A goods engine | 200 iron | A goods engine |
| A train's seventh wagon and more | free | A goods engine |
| The coal wagon; the ore and flat wagons; the ironworks | free | Coal; Iron |

Refusals, the preview, undo and clones work as in step 2a: `Outcome::cost` lists each good, `Outcome::missing` what
is short, `Outcome::locked_by` the node; undo gives every good back.

## The pace (modelled, `core/tests/scripts/age-pace.txt`, a ctest)

Seed 1 with the world, camps and mines, normal speed, minutes after the first log train starts, played the natural
way with a minute or two of building between steps: the first quarter of an hour as step 2a's model (one camp and a
three-wagon train, a second train that waits for Signalling, both sharing the line); two towns linked at 13.6 with
stations where the houses are (9 and 10 houses in reach); a second camp at 15.1; a tank engine and three coaches
between the towns at 16.8; a coal line from the nearest pit a minute and a half after Coal; the passenger train
replaced by a tender engine and five coaches a minute after A stronger engine; two open wagons on it for the
sawmill's timber a minute and a half after Town supplies; the ironworks and an ore line two minutes after Iron; the
coal train a goods engine with five wagons after A goods engine. Two camps, one pit, one mine, one ironworks, one
passenger line: ten stations, six trains.

| Node | Minutes | Unspent: timber | coal | iron |
|---|---|---|---|---|
| Signalling | 10.1 | 120 | | |
| Coal | 24.8 | 305 | | |
| Bridges and tunnels | 45.9 | 1,035 | 451 | |
| A stronger engine | 58.3 | 1,552 | 700 | |
| Passenger service | 76.3 | 1,966 | 813 | |
| Town supplies | 93.8 | 2,640 | 903 | |
| Iron | 108.3 | 2,908 | 966 | |
| A goods engine | 124.2 | 2,654 | 963 | 250 |
| Iron bridges and big stations | 149.2 | 2,658 | 929 | 550 |
| The next age | 174.2 | 2,648 | 893 | 1,050 |

- The test holds each node in a window (Signalling 9 to 11.5; Coal 22 to 28; Bridges and tunnels 41 to 51; A stronger
  engine 53 to 64; Passenger service 69 to 82; Town supplies 86 to 100; Iron 101 to 116; A goods engine 116 to 133;
  Iron bridges and big stations 139 to 160; the gate 163 to 187), that no train crawls, and that Kellholm is a city
  at the gate.
- **Timber levels off** once the timber wagons run (about 40 a minute sawn, about as much set down in Kellholm);
  **coal levels off** once the tender engines run (about 17 a minute loaded, about 19 burnt by three engines). Iron is
  unspent but for the goods engine: the model builds no iron bridge and no station past 32 tiles.
- **Towns** in the model: Kellholm 24 houses at the start, 36 at 76 minutes, 45 at 108, 63 at 149, 73 at the gate;
  Barrek 17 to 51. The passenger train carries about 40 people a minute once it is a tender engine.
- **Lean play** (`core/tests/scripts/age-first.txt`, a ctest; no pauses, two camps with one tank engine each, three
  coaches behind a tank engine, one pit, one mine, never a tender engine, no timber for the towns): every node opens;
  the nodes up to Iron bridges and big stations by 140 minutes, the gate at 258 (4 hours 18 minutes): the city takes
  that long on passengers alone. Fewer chains take longer, never for ever.
- **One camp alone** opens Signalling and nothing more: Coal asks for two camps served. That is a deed (go and join a
  second camp), not a number to wait for.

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
| `AGE1` | sources served; each train's fuel; the coal burnt; each town's growth and building site | on a map with the first age |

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
