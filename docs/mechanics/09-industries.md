# 09. Industries

Status: draft 2 (night 3, 2026-11-15). M2 built production, the two starting chains and the
statistics (4.1 to 4.4). Night 3 adds the three new chains (section 7), the industry life cycle
by service and by era (4.5 to 4.7, as built: 7.4 to 7.6) and the towns' demand for the new
cargoes (7.3). Funding and recessions stay for later.

## 1. Purpose

Industries are where freight comes from and goes to. A mine that is served well produces
more; one that is ignored runs down; chains reward carrying a raw material to a works and
the product on to a town. This is the freight half of **growing the business** and the
strongest pull toward **connecting everything**: every unserved industry on the map is an
open invitation.

## 2. How OpenTTD does it

Sources read: `src/industry_cmd.cpp` (`ProduceIndustryGoods`, `TransportIndustryGoods`,
`ChangeIndustryProduction`, `CheckIndustryCloseDownProtection`, the daily and monthly
economy callbacks, `IndustryBuildData::EconomyMonthlyLoop`, `PlantRandomFarmField`,
`CmdBuildIndustry`), `src/station_cmd.cpp` (`DeliverGoodsToIndustry`), `src/industry.h`,
`src/economy.cpp` (recession handling). The industry tables in
`src/table/build_industry.h` were looked at for their shape only.

**Kinds.** Every industry type is one of: *extractive* or *organic* (primary: produces from
nothing; mines, wells, farms, forests), *processing* (secondary: turns delivered cargo into
other cargo), or a pure consumer that accepts cargo and produces nothing (power stations,
and in effect towns). A type lists the cargoes it accepts and produces, its tile layouts,
the climates it exists in, and placement conditions (near a town, away from one, on the
coast, above the snow line, and so on).

**Production.** A primary industry adds a fixed amount to its outgoing stock at a regular
short interval; the amount is its production level times the type's base rates. A
processing industry adds to its outgoing stock whenever cargo is delivered to it, unit for
unit. Separately, as the map's periodic tile update reaches the industry's tiles, the
outgoing stock is offered to nearby stations (spec 06) and the industry records how much it
produced and how much was taken, month by month. The last month's percentage transported is
shown in the industry window.

**Changing production.** Two schemes exist.

- *Original*: at random intervals an industry is picked. With some probability it changes:
  if more than about 60 % of its output was carried last month the odds favour doubling its
  level, otherwise halving. An industry asked to halve while already at the lowest level
  closes.
- *Smooth* (the default): once a month each produced cargo of each primary industry has a
  small chance (around one in twenty) of changing. The direction is random but weighted by
  the percentage transported: mostly down below 60 %, mostly up above it, strongly up above
  80 %. The size is a few per cent to about a quarter of the current rate. If every cargo
  of an industry is already at the minimum rate and would not rise, the industry closes.
  Changes of ten per cent or more make a news item.

A third setting freezes the economy. Some types in the temperate climate can only decline.

**Closure.** A closing industry announces it and disappears from the map the following
month. Processing industries that have produced nothing for five years have a monthly
chance of closing. A protection rule stops the last industries of a kind from vanishing in
some cases, and a few types never close.

**New industries.** Every month the game compares the number of industries of each type
with a target derived from map size and a density setting and, with a probability per
type, tries to build one at a random valid place. Players can also fund industries: paying
directly for a processing industry at a chosen spot, or, for raw material industries,
paying for "prospecting" that may fail and otherwise places it at random.

**Recession.** The economy alternates between normal times and recessions on a random
timer of a few years. In a recession industry production and town passenger and mail
generation are halved. Start and end are news.

**Farms** plant fields on free land around them over time. The fields are scenery: they
cost more to clear but do not affect production.

**Quirks.**

- Production changes are dice with a thumb on the scale. A mine with 100 % transported can
  still halve, and players learn to distrust the whole system.
- Service quality only matters as "above or below 60 %".
- Closures feel arbitrary; the protection rule is invisible.
- Secondary industries have no capacity: a works turns any amount of input into output
  instantly.
- Nothing explains why an industry's output moved.

## 3. What we keep, what we change, and why

| Keep | Why |
|---|---|
| Primary, processing and consumer industries, with chains ending in towns | Plan M2 names the two starting chains; plan M3 "the full temperate cargo web". |
| Output offered to stations in reach, scaled by station rating, with produced and transported statistics | Same loop as passengers (spec 06). |
| Production responds to the share transported | Plan: "industries that respond to service". |
| Closures and new industries keep the map alive on the tiers that want it | Plan difficulty table. |
| Recessions as an economy-wide dip, by tier | Plan difficulty table. |

| Change | Why |
|---|---|
| Production follows service by a rule, not a weighted coin: good service raises the level a little every month, neglect lowers it | A cause the player can see and a "Why?" that is true. |
| Random events exist but are rare, bounded, named in the Gazette, and absent on Cozy | Surprise without distrust. |
| An industry warns a year before it closes, and can be saved | "Arbitrary" becomes "a deadline". |
| Processing industries have recipes and a capacity | Chains become a real planning problem (how many grain trains feed one mill?) and multi-input works become possible. |
| Farm fields count: a farm produces in proportion to the fields it has | The world is the interface. It also gives building across farmland a consequence beyond the price. |
| Every level change records its cause | "Why?" on everything. |

## 4. Our design

### 4.1 Industry types (content data)

Per type: name, kind (primary, processing, consumer), years it exists, footprint layouts
(sets of tiles, each a building tile needing a flat formation, spec 01), placement rule,
target density, and:

- **primary**: per output cargo a `base` (units per economy month), and whether it uses
  fields (4.3);
- **processing**: a recipe and a `capacity` (recipe runs per economy month);
- **consumer**: the cargoes it consumes.

A **recipe** lists inputs (cargo, units per run, required or optional) and outputs (cargo,
units per run).

M2 set (names are working names; they are ours):

| Type | Kind | In | Out | Numbers |
|---|---|---|---|---|
| Colliery | primary | | coal | `base` 120 t |
| Farm | primary, fields | | grain | `base` 90 t |
| Flour mill | processing | 10 t grain | 8 t flour | `capacity` 30 runs (300 t of grain a month) |
| Power station | consumer | coal | | |

Acceptance: an industry gives 100 acceptance points (spec 06 4.2) for each cargo it takes in.

### 4.2 Primary production

Per industry and output cargo: an integer **level** in units per economy month, starting at
`base`, and a remainder.

Every `PROD_PERIOD = 300` ticks (industry `id` at offset `(13 x id) mod 300`):

```
amount = level * field_factor / 1000 * recession_factor / 1000 / 10   (with the remainder carried)
```

The whole units are offered to stations as in spec 06 4.4. The industry adds `amount` to
this month's **produced** and whatever stations take to this month's **transported**.

### 4.3 Fields

A type that uses fields has a target `FIELDS = 60` tiles and a radius of 8 tiles around its
footprint. Field tiles are tiles with cover `farmland` owned by the farm (spec 01).

```
field_factor = min(1000, 400 + 600 * fields / FIELDS)
```

At the start of each economy month a farm below its target claims one tile: the nearest
tile within the radius that is empty, dry, unowned, has cover `open`, and relief at most 2
(ties: lower `y`, then `x`). A field tile that is built on or cleared stops being a field.
Types without fields have `field_factor` 1000.

### 4.4 Processing

Per industry: a stock per input cargo, a remainder for capacity.

Deliveries (spec 06 4.2) add to the stock of that cargo. Every `PROD_PERIOD`:

```
runs = min(capacity / 10 (remainder carried),
           for each required input: stock / units per run)
```

Each run removes its inputs from stock (optional inputs are removed if present and then add
their own outputs as the recipe says) and produces its outputs, which are offered to
stations exactly like primary output. Stock that cannot be used waits; there is no upper
limit, and deliveries are never refused.

Consumers simply accept; the delivery is paid by spec 07 and counted in the industry's
**received** statistic.

### 4.5 Level changes (M3)

At the start of each economy month (industry `id` at offset `(41 x id) mod 3,000`), for
each output cargo of each primary industry:

```
share = transported * 1000 / produced      over the last three completed months; 0 if nothing was produced
```

The industry keeps `good_month`: the number of the last month in which `share` was 600 or
more.

| Condition | Change of level |
|---|---|
| `share >= 800` | + `base x 50 / 1000` |
| `600 <= share < 800` | + `base x 20 / 1000` |
| `300 <= share < 600` | none |
| `share < 300` and `good_month` within the last 12 months (**dropped**) | - `base x DECLINE_DROPPED / 1000` |
| `share < 300` otherwise (**unserved**) | - `base x DECLINE_UNSERVED / 1000` |

Each change is truncated to whole units and is at least 1 when its rate is not zero. Then
`level = clamp(level, base / 2, 4 x base)`.

So a well-served colliery climbs from 120 t to its ceiling of 480 t a month in about five
economy years, and one whose trains are withdrawn sinks back.

**Events.** In the first month of each economy year, for each primary industry, draw 0 to
999:

- below `BOOM`, if `share >= 600`: level + 25 % of `base` (clamped), event `boom`;
- otherwise below `BOOM + SLUMP`: level - 25 % of `base` (clamped), event `slump`.

Every change of level is stored with its cause (`well_served`, `served`, `dropped`,
`unserved`, `boom`, `slump`, `recession` is not a level change). The Gazette reports events
always, and trend changes each time the level crosses a quarter of `base`.

### 4.6 Closure (M3)

A primary industry is **failing** when its level is at the floor (`base / 2`) and `share`
is below 100. A processing industry is failing when it has made no run for a whole economy
year.

- After `WARN_YEARS` consecutive economy years of failing, the industry announces that it
  will close in one year (`closing` state, Gazette item, a marker on the map).
- If during that year it stops failing for three consecutive months, the notice is
  withdrawn.
- Otherwise it closes: its tiles are cleared, its fields become open ground, stations keep
  their waiting cargo, and lines that called only for its cargo report `source_closed`.

Never closed: consumers; any industry on tiers where closures are off; and, below Hard, the
last industry on the map producing a cargo that some existing industry consumes or some
town wants.

**Obsolescence.** When the calendar passes a type's last year, each industry of the type
is replaced in place by the type's successor if content names one (the works modernises;
levels and stock carry over), otherwise it closes with a two-year notice on every tier.

### 4.7 New industries (M3)

Each type has a target count: `density x map area`, rounded, at least 1 for every type
needed by the cargo web of the current era.

At the start of each economy month, for at most one type (the valid type furthest below its
target as a fraction; ties by type id): draw 0 to 999; below `NEW_CHANCE = 150`, try up to
40 random tiles for a site satisfying the type's placement rule; build there if one is
found. A new industry starts at `base` and is announced in the Gazette.

A **placement rule** is content data built from these tests: every footprint tile empty,
dry, unowned, relief over the footprint at most 2; minimum and maximum height; distance to
the nearest town centre between two bounds; distance to the nearest industry of the same
type at least a bound; for a few types, adjacency to water or to woods.

**Funding** by a company: `FundIndustry(type, site)` builds the type at a site the company
chooses that satisfies its placement rule, for `FUND_PRICE = ¤120,000` times the type's
factor. Not available for types flagged natural (mines, wells), which can only be found by
the monthly rule.

### 4.8 Recessions (M3)

A global state: normal, or recession with an end date.

In the first month of each economy year, in normal times and at least `RECESSION_GAP = 6`
economy years after the last one ended: draw 0 to 999; below `RECESSION_CHANCE` a recession
starts and lasts a drawn number of years in the tier's range. While it lasts,
`recession_factor` applies to primary production (4.2) and to town passenger and mail
generation (spec 08 4.5). Start and end are Gazette front pages.

### 4.9 Constants and difficulty

| | Sandbox | Cozy | Easy | Medium | Hard | Godlike |
|---|---|---|---|---|---|---|
| Plan label | off | off | mild | on | on | harsh |
| `DECLINE_UNSERVED` (‰ of base per month) | 0 | 0 | 0 | 10 | 15 | 20 |
| `DECLINE_DROPPED` (‰ of base per month) | 0 | 0 | 20 | 30 | 30 | 40 |
| `BOOM` ‰ per year | 0 | 30 | 30 | 30 | 20 | 20 |
| `SLUMP` ‰ per year | 0 | 0 | 10 | 30 | 40 | 60 |
| `WARN_YEARS` | never | never | 10 | 5 | 3 | 2 |
| `RECESSION_CHANCE` ‰ per year | 0 | 0 | 40 | 70 | 80 | 100 |
| Recession length, years | | | 1 to 2 | 2 to 3 | 2 to 3 | 2 to 4 |
| `recession_factor` ‰ | 1000 | 1000 | 850 | 700 | 700 | 600 |

On Sandbox and Cozy a level can only rise. On Easy it falls only after a service is
withdrawn, and industries close only after ten years of producing for nobody.

### 4.10 "Why?" sentences

| Code | Sentence | One-click fix |
|---|---|---|
| `unserved` | "Nobody carries {industry}'s {cargo}. It produces {n} a month." | "Start a {cargo} line from here" (shows who accepts it, nearest first). |
| `rising` | "{Industry} is expanding: {x} % of its {cargo} was carried over the last three months." | none |
| `steady` | "{x} % of the {cargo} is carried. Above 60 % the {industry} will expand." | "Show the station's rating" (spec 06). |
| `falling_dropped` | "{Industry} is cutting back: only {x} % of its {cargo} has been carried since {month}." | "Show the line" / "Show the station's rating". |
| `falling_unserved` | "{Industry} is running down for want of customers." | as `unserved` |
| `boom`, `slump` | "{Event text}: production {up / down} by a quarter of normal." | none |
| `closing` | "{Industry} will close in {month} unless at least a tenth of its {cargo} is carried for three months running." | as `unserved` |
| `idle_works` | "{Works} has had no {input} for {n} months." | "Show who produces {input}". |
| `waiting_for_input` | "{Works} has {a} t of {input A} but needs {input B} as well." | "Show who produces {input B}". |
| `at_capacity` | "{Works} is working at capacity ({c} a month); {n} t of {input} are stockpiled." | "Show other {works type}s". |
| `fields_lost` | "{Farm} has {n} of its {N} fields and produces {x} % of what it could." | "Show the fields". |
| `recession` | "Production is down {x} % everywhere until the recession ends." | none |
| `source_closed` (on a line) | "{Industry} has closed. {Line} has nothing to collect at {station}." | "Reroute the line" / "Retire the line". |

## 7. The cargo web (night 3)

the player's choice for night 3: three new chains, industries that respond to service, and the eras
opening and closing them. Everything here is content data plus the rules of 4.5 to 4.7.

### 7.1 Cargoes

| Id | Name | Unit | Class | Rate | Fast | Slow | Floor | Handling | Patience |
|---|---|---|---|---|---|---|---|---|---|
| `passengers` | Passengers | passenger | passengers | 12,000 | 1,800 | 7,200 | 300 | 6 | 3,000 |
| `mail` | Mail | bag | mail | 16,000 | 2,400 | 9,000 | 300 | 4 | 4,500 |
| `coal` | Coal | tonne | bulk | 28,000 | 9,000 | 36,000 | 500 | 10 | 6,000 |
| `grain` | Grain | tonne | bulk | 26,000 | 6,000 | 24,000 | 400 | 10 | 6,000 |
| `flour` | Flour | tonne | piece | 32,000 | 4,500 | 18,000 | 350 | 8 | 4,500 |
| `wood` | Wood | tonne | timber | 30,000 | 12,000 | 48,000 | 500 | 8 | 7,000 |
| `planks` | Sawn timber | tonne | piece | 30,000 | 7,500 | 30,000 | 450 | 8 | 6,000 |
| `pulp` | Wood pulp | tonne | bulk | 24,000 | 9,000 | 36,000 | 500 | 12 | 6,000 |
| `paper` | Paper | tonne | piece | 36,000 | 4,500 | 18,000 | 400 | 8 | 4,500 |
| `iron_ore` | Iron ore | tonne | bulk | 30,000 | 10,000 | 40,000 | 550 | 12 | 7,000 |
| `steel` | Steel | tonne | piece | 34,000 | 6,000 | 24,000 | 450 | 8 | 6,000 |
| `goods` | Goods | crate | piece | 44,000 | 3,000 | 12,000 | 300 | 6 | 3,000 |
| `oil` | Crude oil | kilolitre | liquid | 30,000 | 9,000 | 36,000 | 500 | 14 | 6,000 |
| `fuel` | Fuel | kilolitre | liquid | 38,000 | 4,500 | 18,000 | 350 | 12 | 4,500 |

Rate: thousandths of a unit of money per unit and kilometre; fast and slow in ticks; floor and
the rest as in spec 07 and `content/cargo.wbdata`. Raw materials pay little but wait long;
finished goods pay most and spoil fast, so a works near its market and a fast service for goods
both pay. The **class** says what kind of vehicle carries it: one wagon, lorry or ship carries
one cargo, and every mode needs a vehicle for each class in each era (7.7).

### 7.2 Industries

| Id | Kind | Footprint | Makes | Takes (one run) | Capacity | Years | Era curve (‰ of base) |
|---|---|---|---|---|---|---|---|
| `colliery` | primary | 3 x 3 | coal 120 | | | 1850 to 2050 | 1850: 900, 1920: 1300, 1960: 1100, 2000: 500, 2050: 250 |
| `farm` | primary | 2 x 2 | grain 90 | | | 1850 to 2050 | flat |
| `forest` | primary | 4 x 4 | wood 150 | | | 1850 to 2050 | 1850: 1100, 2050: 900 |
| `iron_mine` | primary | 3 x 3 | iron_ore 120 | | | 1850 to 2050 | 1850: 900, 1900: 1200, 1950: 1200, 1990: 600, 2050: 300 |
| `oil_wells` | primary | 4 x 4 | oil 120 | | | 1900 to 2050 | 1900: 500, 1950: 1300, 2000: 1000, 2050: 600 |
| `flour_mill` | processing | 2 x 2 | flour 8 | grain 10 | 30 | 1850 to 2050 | flat |
| `sawmill` | processing | 3 x 3 | planks 6, pulp 3 | wood 10 | 30 | 1850 to 2050 | flat |
| `paper_mill` | processing | 4 x 4 | paper 7 | pulp 10 | 30 | 1870 to 2050 | flat |
| `printing_works` | processing | 3 x 2 | goods 8 | paper 10 | 25 | 1850 to 2050 | flat |
| `steel_mill` | processing | 5 x 5 | steel 8 | iron_ore 10, coal 5 | 30 | 1860 to 2050 | 1860: 600, 1950: 1300, 2000: 700, 2050: 600 (of capacity) |
| `factory` | processing | 4 x 4 | goods 10 | steel 10 | 30 | 1880 to 2050 | flat |
| `refinery` | processing | 5 x 5 | fuel 9 | oil 10 | 40 | 1905 to 2050 | flat |
| `power_station` | consumer | 3 x 3 | | coal | | 1880 to 2050 | |
| `fuel_depot` | consumer | 3 x 3 | | fuel | | 1920 to 2050 | |

- **The chains.** Wood: forest to sawmill; planks to towns; pulp to the paper mill, paper to the
  printing works, goods to towns. Iron and steel: iron mine and colliery to the steel mill (both
  needed: a run takes 10 t of ore and 5 t of coal), steel to the factory, goods to towns. Oil:
  oil wells to the refinery, fuel to towns and to fuel depots. Oil wells and refineries both prefer
  water (within 10 and 4 tiles), so oil can go by tanker barge where a river joins them.
- **Era curve** (`era <year> <‰>...` in the data): the type's production (primary) or capacity
  (processing) through the years, straight between the points. Collieries peak in the 1920s and
  run down after the 1960s; iron mines peak mid-century; oil arrives in 1900 and peaks in the
  1950s and 60s; steel peaks mid-century; paper and goods persist.
- **Years**: before its first year a type is not placed and none opens; after its last none
  opens and those standing close with notice (4.6).
- **Looks by era** (`asset <id> from <year>` in the data, the industry artist's models; gate on
  -Y): the works modernises in place when the calendar reaches the second look's year.

| Type | Early look | Modern look, from |
|---|---|---|
| `forest` | `industry_forest_1900_a` | `industry_forest_1980_a`, 1980 |
| `sawmill` | `industry_sawmill_1890_a` | `industry_sawmill_1975_a`, 1975 |
| `paper_mill` | `industry_papermill_1890_a` | `industry_papermill_1975_a`, 1975 |
| `printing_works` | `industry_printworks_1910_a` | `industry_printworks_1985_a`, 1985 |
| `iron_mine` | `industry_ironmine_1890_a` | `industry_ironmine_1970_a`, 1970 |
| `steel_mill` | `industry_steelworks_1900_a` | `industry_steelworks_1970_a`, 1970 |
| `factory` | `industry_factory_1890_a` | `industry_factory_1990_a`, 1990 |
| `oil_wells` | `industry_oilwells_1900_a` | `industry_oilwells_1970_a`, 1970 |
| `refinery` | `industry_refinery_1910_a` | `industry_refinery_1970_a`, 1970 |
| `fuel_depot` | `industry_fueldepot_1920_a` | `industry_fueldepot_1980_a`, 1980 |

### 7.3 What towns take

Towns take the finished goods through their buildings (`accepts <cargo> <points>`, which a
building may now give for several cargoes):

| Cargo | Who takes it in towns |
|---|---|
| `flour` | shops, inns, courts (as before) |
| `goods` | shops, offices, department stores, courts |
| `planks` | shops (the builders' merchants among them) and every town building site while it is going up |
| `fuel` | garages and car parks; fuel depots (an industry, in or by a town) |
| `paper` | offices (a little); printing works (an industry) |

A town building site accepts planks: a growing town is a market for timber.

### 7.4 Service: the level (4.5, as built)

Each output cargo of each primary industry has a **level** (its base at the start). Its monthly
production is `level x era(year) / 1000`. Once an economy month, staggered by industry
(`(41 x id) mod 3,000` ticks), the share of the last three months that was carried decides:

| Share carried (last three months) | Level |
|---|---|
| 80 % or more | + 5 % of base |
| 60 % to 80 % | + 2 % of base |
| 30 % to 60 % | no change |
| under 30 %, served well within the last 12 months (**dropped**) | - `DECLINE_DROPPED` |
| under 30 %, otherwise (**unserved**) | - `DECLINE_UNSERVED` |

The level stays between half its base and four times its base. The tier constants are 4.9's
table. Processing industries have no level: their output follows their input; their capacity
follows the era curve. A served industry grows from 120 to 480 t in about five economy years.

### 7.5 Closing (4.6, as built)

**Failing**: a primary industry at its floor carrying less than 10 %; a processing industry
that has made no run for twelve months. After `WARN_YEARS` economy years of failing it gives a
year's notice (`closing`, with the month), withdrawn if it stops failing for three months;
then it closes and its tiles are cleared. Never closed: consumers, and below Hard the last
industry of a type whose cargo some standing industry or town takes. Industries past their
type's last year close with two years' notice on every tier.

### 7.6 Opening (4.7, as built)

Each type has a target count per 1,000 square tiles of land (`density` in the data, scaled by
map area, at least one while the type's chain has a taker). Once an economy month the type
furthest below its target, among those whose years cover the date, tries to open one: a chance
of 150 ‰, then up to 40 keyed tries for a site that keeps the type's placement rule:

| Rule | Meaning |
|---|---|
| `town_dist <min> <max>` | tiles from the nearest town centre |
| `apart <tiles>` | from the nearest industry of the same type |
| `near_water <tiles>` (a preference: where no site has water, one without) | river or sea water (`wb::water_class(map, x, y) >= kWaterRiver`, core 4) within this many tiles of the yard (4: a quay there reaches the yard) |
| `hills` | the site at least 3 m above the lowest land within 16 tiles (iron mine, colliery) |
| `woods <n>` | at least n tiles of woodland within 6 tiles (forest) |
| `supply <min> <max>` | a works: for each input, an industry making it this many tiles off (so chains are short enough to pay; none opens without its suppliers). Most works take 30 to 90 or 100; the factory 50 to 110, because steel travels in short runs and a steel line under about 40 pieces never paid back (measured 2026-11-15) |

The county generator places the starting industries by the same rules (`tools/mapgen/county.cpp`),
those of types open in the start year.

### 7.7 Vehicles for the new cargoes

One vehicle carries one cargo. Rail wagons per cargo and era (`content/vehicles.wbveh`):

| Cargo | 1860 to 1975 | From 1965 |
|---|---|---|
| `wood` | `wagon_timber_a` (bolster wagon with logs) | `wagon_timber_1970_a` (bogie log wagon) |
| `planks` | `wagon_plank_a` (stake wagon, sawn timber) | `wagon_timber_1970_a` (with planks) |
| `pulp` | `wagon_coal_a` look (open wagon, chips) | `wagon_hopper_1970_a` look |
| `paper` | `wagon_van_a` look | `wagon_container_1970_a` look |
| `iron_ore` | `wagon_ore_a` (small ore hopper) | `wagon_ore_1970_a` (bogie ore hopper) |
| `steel` | `wagon_steel_a` (flat with plate and bar) | `wagon_steel_1970_a` (coil and plate carrier) |
| `goods` | `wagon_van_a` look | `wagon_container_1970_a` look |
| `oil` | `wagon_tank_a` (four-wheel tank, black) | `wagon_tank_1970_a` (bogie tank) |
| `fuel` | `wagon_tank_a` look | `wagon_tank_1970_a` look |

New wagon art needed (nine): `wagon_timber_a`, `wagon_plank_a`, `wagon_ore_a`, `wagon_steel_a`,
`wagon_tank_a`, `wagon_timber_1970_a`, `wagon_ore_1970_a`, `wagon_steel_1970_a`,
`wagon_tank_1970_a`. Until they exist each draws an existing wagon (`asset` in the roster).

Lorries (core 1) and ships (core 4) need one vehicle per **class** and era: `bulk` (tipper,
hopper barge), `piece` (flatbed or van, general cargo ship), `liquid` (tanker, tank barge),
`timber` (log lorry, timber barge), plus passengers and mail. A vehicle whose `capacity` names
a class may be offered for every cargo of that class (each bought vehicle still carries one).

### 7.8 Balance targets (the decades autopilot)

Each chain must pay where it fits: a primary-to-works line pays back within about three years on
Medium; a full chain (raw to works to town) earns more per train than either half alone; road
pays on hops under about 3 km and as feeder, ships pay on bulk over water, aircraft on long
passenger hops only. Measured in docs/core/api.md 16.1 once the modes land.

## 5. Test cases

1. **Steady production.** A colliery at level 120 offers exactly 120 t over ten periods and
   1,440 t over an economy year, with no recession.
2. **Rating scales it.** With one station in reach rated 750: 90 t a month reach the
   station; produced 120, transported 90, share 750.
3. **Climb.** Share held at 800 or more: the level goes 120, 126, 132, ... and reaches 480
   after 60 monthly reviews; it never exceeds 480.
4. **Middle band.** Share 450: the level never changes.
5. **Dropped.** Medium: a colliery at 300 with share falling to 0: for the first two
   reviews the three-month window still holds served months; once `share` is below 300 it
   loses 3 t per review (30 ‰ of 120, truncated) and stops at 60.
6. **Unserved on Cozy.** A colliery nobody has ever served stays at 120 for ever.
7. **Mill.** 100 t of grain delivered at once: the mill makes 3 runs per period (capacity
   30 a month), so 24 t of flour per period, and has used the 100 t after four periods (the
   last period makes 1 run with 10 t; 0 t left); total flour 80 t.
8. **Capacity.** 1,000 t of grain delivered in a month to one mill: 300 t are used that
   month, 700 t wait; the inspector reports `at_capacity`.
9. **Fields.** A farm with 60 fields has factor 1000; with 30 fields 700; with none 400. A
   player's track across 12 of 60 fields leaves factor 880; the farm replants one field a
   month where land is free.
10. **Closure warning.** Medium: a colliery at the floor with nothing carried for five
    consecutive economy years announces closure; twelve months later it is gone. If in
    between at least a tenth of its output (6 t of 60 a month) is carried for long enough
    that `share` is 100 or more at three consecutive reviews, the notice is withdrawn.
11. **Last of its kind.** Medium: the only colliery on a map with a power station never
    closes, whatever its service.
12. **Recession.** Medium: during a recession a colliery at level 120 offers 84 t a month,
    and its level is unchanged when the recession ends.
13. **New industry.** With targets 4 collieries and 3 present, a month in which the draw is
    below 150 and a valid site exists adds one; the Gazette event carries its position.
14. **Events are bounded.** Over 200 simulated years on Medium no level leaves the range
    60 to 480, and on Cozy no level ever decreases.
15. **Staggering.** Production, reviews and field planting of different industries fall on
    different ticks according to their offsets; the totals per month do not depend on the
    offset.

16. **Two inputs.** A steel mill with 100 t of ore and no coal makes nothing and reports
    `waiting_for_input`; with 50 t of coal added it makes 10 runs, 80 t of steel.
17. **Era curve.** A colliery at level 120 in 2000 makes 60 t a month (era 500 ‰); its level
    still climbs with service.
18. **Opening.** On a map below its forest target, forests open over the years at sites that
    keep their rule; no type opens outside its years.
19. **Closing by era.** A type whose last year passes gives every industry of it two years'
    notice, then they close.
20. **Towns take goods.** Shops in a station's reach take goods; a town building site in reach
    takes planks while it goes up.

## 6. Open questions

1. **Seasons.** The plan has visible seasons. A harvest (grain mostly in autumn) would make
   freight seasonal and the year feel like a year, but it ties production to the calendar
   clock, which may run at a different pace from the economy. Not in this draft. Worth a
   prototype once M2 plays.
2. **Demand limits.** A power station takes unlimited coal at full price. A monthly demand
   beyond which the price falls would push players to spread deliveries and is a natural
   Hard and Godlike rule. Wait for the balance simulation.
3. **The full cargo web** (M3) needs its own content document: which industries, which
   recipes, which town wants per era. This spec only fixes the mechanics they run on.
4. **Stock without limit** at processing industries is forgiving and can hide a broken
   chain for a long time. A soft limit with a "Why?" is the alternative.
5. **Funding prices and who may fund what** depend on what M5's AI rivals are allowed to
   do.
6. **Industry footprints** at 8 m tiles are much larger in tiles than OpenTTD's. Catchment
   (reach 12, spec 06) must be checked against real footprints so that one station can
   always reach an industry it stands beside.
