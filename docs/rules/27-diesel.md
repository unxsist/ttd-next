# 27. Diesel, the second fuel (step 4a)

Our own rules, after the notes of step 4a-third-age and the plan ("engines draw fuel (coal, later diesel, electricity)
from the stock; when it runs dry they crawl"). Everything of `18-fuel.md` holds; this file adds a second fuel beside
coal and says how the two live together. The goods, works and engines are in `26-the-third-age.md`. The numbers go in
the table of the third age at the top of `core/include/wb/chain.h`.

## The one thing to know

**Steam burns coal, diesel burns diesel. Each engine burns one fuel, from its own well of the stock.** Coal is dug;
diesel is made at a refinery from oil. Nothing else about fuel is new: the same "by time, in service" rule, the same
warning, the same crawl.

## Which engine burns what

| Engine | Fuel | A minute in service, alone | One more a minute for every |
|---|---|---|---|
| Linnet tank engine | none, for ever (the free basic) | 0 | |
| Kestrel, Bittern, Lapwing, Heron (steam) | coal | 7, 12, 9, 15 (as now) | two wagons |
| **Wagtail diesel** | **diesel** | **4** | two wagons |
| **Swift mainline diesel** | **diesel** | **8** | two wagons |
| **Godwit heavy diesel** | **diesel** | **12** | two wagons |

- `VehicleKindInfo::fuel` (new): `None`, `Coal` or `Diesel`. A train's fuel is its engine's. The rear half of a Swift
  or Godwit burns nothing of its own and is not a wagon (it is a tender in the core's sense, `26`).
- **In service** is `18`'s "in steam": out of its depot and not stopped by the player, running or waiting. In its
  depot or stopped: nothing.
- Each engine counts its rate every tick and takes one of its fuel from the stock at each whole unit, as now.
  `fuel_per_minute(kind, wagons)` and `TrainFuel::per_minute` stay exact.
- Why these rates: a diesel does more work for its fuel than steam. A Wagtail with ten wagons burns 9 a minute and has
  more power than a Kestrel (900 kW against 750) that burns 12 with ten; a Godwit with 22 wagons burns 23 and pulls
  half as much again as a Heron burning 26. **One oil well (20 a minute) keeps two Wagtails in service with a little
  to spare**, exactly as one coal pit keeps two Kestrels (`18`): the player already knows that sum.

## Two wells, never mixed

- **Diesel is never a price.** It is burnt and nothing else, as coal is only burnt and set down. So everything a
  refinery makes stays in the stock for the engines.
- **One fuel never stands in for the other.** With diesel at nothing and coal plenty, the diesel engines crawl and the
  steam engines run, and the other way round.
- Every burning train takes its fuel one at a time from its own well, so a trickle of diesel is shared by all diesel
  engines, a trickle of coal by all steam engines (as `18`).
- Setting oil down at a refinery never changes the stock (oil was counted when loaded, as coal and clay are).

## When diesel runs dry

- **The train crawls**: 30 % of its top speed (`kCrawlPercent`, unchanged), until diesel is in the stock again; then
  it takes one and runs on at once. It never stops and burns nothing while it crawls. Its stall is `Stall::NoDiesel`
  (new, 10); a steam train's stays `NoCoal`. Drawn: no exhaust shimmer, a slow engine note.
- **The warning**: the diesel well warns when the diesel engines in service have less than five game minutes left
  (`kCoalLowMinutes` 5, now read as "fuel low minutes" for both). `FuelView` becomes one view per fuel:
  `fuel(sim, Fuel::Coal)` as today, `fuel(sim, Fuel::Diesel)` the same fields for diesel (stock, engines that burn it,
  in service, `burn_per_minute`, `minutes_left`, crawling, burnt and made in the last five game minutes, low, out).
  `fuel(sim)` without a fuel stays the coal view, so old callers do not change.
- Events: `ChainEvent::DieselLow`, `DieselOut`, `DieselBack`, sent as their coal twins are.

## Never stuck

1. **The first diesel comes before the first diesel engine.** Oil opens with the age (`26`): the oil wells and the
   first refinery are on the map at the turn, awake, and the oil line needs only the free basics (track, a small
   station, the tank engine, tank wagons). The Wagtail opens with Diesel engines, which asks for 150 diesel made, and
   diesel is spent on nothing: so at least 150 diesel lies in the stock the minute a Wagtail can be bought, a quarter
   of an hour of service for one Wagtail with six wagons, while the oil line that made it brings more than three
   Wagtails burn.
2. **Steam stays.** No steam engine is withdrawn, no coal rate changes. A player who never builds an oil line keeps
   playing on coal; only the diesel nodes wait for him.
3. **The tank engine burns nothing**, for ever: a player with neither fuel can always run trains.
4. **A crawl still serves**: a crawling oil train still brings oil, so diesel comes back by itself unless the oil line
   itself has stopped. The diesel well's warning comes five minutes before.
5. **No refinery on the map**: when the turn's pass finds no place for one, Founding counts as open for the refinery
   (`25-works-on-the-map.md`, "never stuck"); its founding price (`26`) is then waived for the first one.

## Buying, the buy tile and the train card

- The buy tile shows the engine's fuel as the fuel's own picture (the coal heap or the diesel can) with its rate a
  minute. A diesel engine can be bought with no diesel in the stock; it then crawls from the moment it leaves the
  depot (the buy tile's fuel picture is drawn with the empty well's red ring, never a refusal).
- The train card shows the fuel picture and the rate, and while it crawls the empty well.

## Sandbox and old maps

In a sandbox nothing burns. Trains on a map without the ages burn nothing. In the first and second ages no diesel
engine exists, so the diesel well is not in the tray until the turn into the third age.

## Saving

Per train: its count towards its next unit of fuel and whether it crawls, as now (the fuel is its engine's, never
saved). The company's diesel burnt in all, beside the coal burnt (the core chooses the place: the block that holds
coal burnt grows a list of fuel totals with its length, or a small `FUL1` block; a save without diesel's entry has
burnt none). Nothing else.
