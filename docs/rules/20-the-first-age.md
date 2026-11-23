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

**The stock changes in four ways only:** a raw good is loaded onto a train (up), a works makes a good (up), the
company builds with it (down), an engine burns coal (down). Setting goods down at a works or a town never changes it.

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
