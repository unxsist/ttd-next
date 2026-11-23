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
- **An engine in steam burns coal by time** (round 3, 2026-11-23, after the playtest's finding 4). A tender
  engine or a goods engine is in steam while it is out of its depot and not stopped by the player. It then burns at
  one rate a game minute **whether it runs or waits** at a platform, for a full load or at a signal, and one coal
  more a minute for every two wagons behind it:

| Engine | Coal a minute in steam, alone | With five wagons | With six |
|---|---|---|---|
| Tank engine | 0 | 0 | 0 |
| Tender engine | 7 | 9 | 10 |
| Goods engine | 12 | 14 | 15 |

  In its depot, or stopped by the player, an engine burns nothing. The number on the buy tile and on the train's card
  is exact (`fuel_per_minute`, `TrainFuel::per_minute`): a train that says 9 a minute burns 9 a minute.
  - **Why by time.** Until round 3 an engine burnt by distance. The playtest put its first tender engine on a log
    train with a full-load order, the natural use of a stronger engine: its card said 1.4 a minute, it burnt 2.3, a
    pit brought 20; with the coal train stopped the warning came two hours later. A waiting engine burnt next to
    nothing, so coal piled up and fuel was never felt.
- **Fuel is a line the player keeps running** (a test holds all of it). One pit served by one train brings about 20
  coal a minute: it keeps **two tender engines in steam with a little to spare** (18 a minute with five wagons
  each); **a third needs a second pit** or a second coal train. With a normal stock of about 300 and the coal train
  stopped, **the warning comes after about 12 minutes and the crawl 5 minutes later, for a waiting train as for a
  working one**; when the coal train runs again the crawl ends with its next load.
- **The goods engine burns more** (14 a minute with five wagons): iron's best engine has a price in coal. Two of them
  already want more than one pit brings.
- **It stays kind.** The tank engine never burns. A crawl still moves and still serves its stations. The first tender
  engine cannot strand a newcomer: its node asks for 150 coal loaded (and Coal comes before it), coal is spent on
  nothing else, so about a quarter of an hour of steam for one engine is in the stock the minute it can be bought,
  and the coal train that loaded it brings more than one engine burns. A
  player who is short can also stop a strong engine or send it to its depot: it then burns nothing.
- Each engine in steam counts its rate every tick; at a coal's worth (a game minute's count) it takes one from the
  stock.
- **With the stock empty the train crawls**: 30 % of its top speed (`kCrawlPercent`), thin steam, until coal is in the
  stock again; then it takes one and runs on at once. It never stops, and it burns nothing while it crawls. Every
  burning train takes its coal one at a time, so a trickle of coal is shared by all of them.
- **The warning.** The coal chip warns (`StripChip::low`, `FuelView::low`, `ChainEvent::CoalLow` when it comes on)
  when the engines in steam have **less than five game minutes of coal left** (`kCoalLowMinutes`).
  `FuelView::burn_per_minute` is what the engines in steam burn a minute now (the sum of their rates) and
  `FuelView::minutes_left` how long the stock lasts at that rate with nothing coming in: both exact, not averages.
  `ChainEvent::CoalOut` is sent when the first train starts to crawl, `CoalBack` when coal is in the stock again and
  no train crawls.
- In a sandbox nothing burns. Trains on a map without the first age burn nothing.

## What the game reads

`train_fuel(sim, train)`: whether it burns, `per_minute` with its wagons now, `in_steam`, crawling, coal burnt so far
(`per_100_tiles` is no longer used and is 0). `fuel_per_minute(kind, wagons)` for the buy tile. `fuel(sim)`: the coal
in the stock, engines that burn, how many are in steam, `burn_per_minute`, `minutes_left`, trains crawling, coal
burnt and loaded in the last five game minutes, low, out. `TrainInfo::crawling`. A crawling train's stall is
`Stall::NoCoal`.

## Saving

Per train: its count towards its next coal, whether it crawls, the coal it has burnt; and the coal burnt by all
engines. In the `AGE2` block (`20-the-first-age.md`, "Saving"): the same layout as `AGE1`, which still loads (its
count was in distance and starts again at nothing).
