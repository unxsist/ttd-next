# Coal and fuel (step 2b)

Code: `core/src/age.cpp` (fuel), `core/src/chain.cpp` (loading and unloading), `core/src/mapchain.cpp` (the pits on
the map). The numbers are in the table at the top of `core/include/wb/chain.h`. All of it runs only on a map made with
`MapOptions::mines`.

## Coal

- **Coal pits** lie on the map from the start, asleep: a padlock on their chip, nothing dug, nothing handed on. When
  the **Coal** node opens they wake with a full pile (60) and dig a coal every 3 seconds (20 a minute), like a camp
  cuts logs.
- The **coal wagon** carries 20 coal. It comes with the same node.
- **Coal counts in the stock when a train loads it** (a raw good, as logs do). The coal chip of the stock strip is
  dimmed with the Coal node's picture until that node opens.
- **A coal wagon empties at any other station it stops at** (never where it loaded). If an ironworks is in reach
  there, or a town that wants coal, the coal goes to it; anywhere else it goes into the company's store, which is the
  stock that already counts it. So the first coal line needs only the pit's station and any other station: the stock
  fills, the wagons come back empty.
  - **Sharpened from the plan.** The plan had coal "in the stock when loaded" and used at the ironworks and by towns,
    but both of those come nodes later; in between, a coal wagon had nowhere to empty and the second load would never
    fit. Rather than a new building for it, coal alone may be set down anywhere.
- **Setting coal down never changes the stock.** Coal carried to an ironworks or a town was counted once, at loading;
  setting it down there takes nothing from the stock. (As logs in step 2a: counted when loaded, then sawn.) The
  player never has to choose between coal for iron and coal for the engines: every coal train is both. And a coal
  line that happens to end at a town's station keeps fuelling the engines when towns start to want coal: with coal
  taken from the stock there, the engines of a player who changed nothing would have begun to crawl.

## Fuel

- **The tank engine burns nothing, for ever.** It is a basic: a player with no coal can always run trains.
- **The tender engine and the goods engine burn coal from the stock as they run**, by distance, more for a longer
  train:

| Engine | Coal over 100 tiles, alone | More per wagon |
|---|---|---|
| Tank engine | 0 | 0 |
| Tender engine | 16 | 2 |
| Goods engine | 22 | 2 |

  A tender engine with five wagons burns 26 coal over 100 tiles: one coal about every four tiles. A train standing
  still burns nothing. An engine in a depot burns nothing.
- **Fuel is a line the player keeps running** (round 2; a test holds it). One pit served by one train brings 12 to
  22 coal a minute; **one busy strong engine burns about as much** (a tender engine with six coaches working a line
  without long waits: 12 to 22 a minute); an engine that waits for full loads burns a quarter of that. So one pit
  carries one hard-working strong engine and a couple of waiting ones, and the stock no longer grows once they run.
  With some 300 coal in the stock, **a coal train that stops brings the warning after about ten minutes and the
  crawl a few minutes later**; when it runs again the crawl ends with its next load. **A second pit makes the player
  safe**: its coal is surplus again.
- **It stays kind.** The tank engine never burns. A crawl still moves and still serves its stations. The first tender
  engine cannot strand a newcomer: its node asks for 300 coal loaded (and Coal comes before it), coal is spent on
  nothing else, so at least a quarter of an hour of running is in the stock the minute the engine can be bought. What
  an engine burns is on its buy tile (`fuel_per_100_tiles`).
- Each train keeps count of how far it has run since it last took a coal; when that reaches a coal's worth it takes
  one from the stock.
- **With the stock empty the train crawls**: 30 % of its top speed (`kCrawlPercent`), thin steam, until coal is in the
  stock again; then it takes one and runs on at once. It never stops, and it burns nothing while it crawls. Every
  burning train takes its coal one at a time, so a trickle of coal is shared by all of them.
- **The warning.** The coal chip warns (`StripChip::low`, `FuelView::low`, `ChainEvent::CoalLow` when it comes on)
  when engines burn coal and the stock holds less than they burnt in the last five game minutes, or less than 30
  coal per burning engine. `FuelView::minutes_left` says how long the coal lasts at that rate with nothing coming in.
  `ChainEvent::CoalOut` is sent when the first train starts to crawl, `CoalBack` when coal is in the stock again and
  no train crawls.
- In a sandbox nothing burns. Trains on a map without the first age burn nothing.

## What the game reads

`train_fuel(sim, train)`: whether it burns, coal per 100 tiles with its wagons now, crawling, coal burnt so far.
`fuel(sim)`: the coal in the stock, engines that burn, trains crawling, coal burnt and loaded in the last five game
minutes, low, out. `TrainInfo::crawling`. A crawling train's stall is `Stall::NoCoal`.

## Saving

Per train: the distance run towards its next coal, whether it crawls, the coal it has burnt; and the coal burnt by all
engines. In the `AGE1` block (`20-the-first-age.md`, "Saving").
