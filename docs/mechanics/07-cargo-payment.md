# 07. Cargo payment

Status: draft 1, ready to implement for M2 (subsidies and the squeeze arrive with M3). Batches
of cargo are defined in spec 06; cost categories and the difficulty price factors in spec 12.

## 1. Purpose

What a delivery earns. The rule has to be simple enough to hold in the head (further is
better, faster is better, more is better) and rich enough that a fast long line feels
different from a slow short one. It is the centre of **growing the business**, and through
subsidies and transfers it pulls the player toward **connecting everything**.

## 2. How OpenTTD does it

Sources read: `src/economy.cpp` (`GetTransportedGoodsIncome`, `DeliverGoods`,
`CargoPayment::PayFinalDelivery`, `CargoPayment::PayTransfer`, `AddInflation`,
`RecomputePrices`), `src/cargopacket.h` (`GetDistance`, the transit counter and feeder
share), `src/subsidy.cpp` (`FindSubsidyPassengerRoute`, `FindSubsidyTownCargoRoute`,
`FindSubsidyIndustryCargoRoute`, `CreateSubsidy`, `CheckSubsidised`, `Subsidy::AwardTo`),
`src/cargotype.h`. The per-cargo numbers in `src/table/cargo_const.h` were looked at for
their shape only and are not reproduced.

**The income formula.** Income for a batch is the product of four things: the number of
units; the distance; a time factor; and the cargo's current payment rate.

- **Distance** is measured between where the cargo was first loaded and where it is
  delivered, as horizontal plus vertical tile difference (not the length of the route). Over
  transfers the game accumulates the load-to-unload displacement of every leg and takes the
  size of the resulting vector, so carrying cargo away and back earns nothing extra.
- **Time** counts only while the cargo is inside a vehicle, in units of two and a half days.
  A setting scales how fast cargo ages, and a vehicle model can age its cargo slower.
- **Time factor.** Each cargo has two periods. Up to the first, the factor is at its
  maximum. Beyond it the factor falls by one step per unit of time; after a further stretch
  equal to the second period it falls twice as fast, down to a floor of about an eighth of
  the maximum. A later refinement lets it sink below that floor very slowly toward almost
  nothing for extremely late cargo.
- **Rate.** Each cargo has a base payment; the current rate is the base times the payment
  inflation index.

Passengers and perishables have short periods (lateness hurts quickly); bulk goods have long
ones (lateness hardly matters). Valuable cargo pays several times what coal pays.

**When.** Income is paid as cargo is unloaded at a station that accepts it. The amount
floats above the vehicle. It is booked to the company by vehicle type.

**Transfers.** Cargo unloaded where it is not accepted, or under a transfer order, stays in
the station for another vehicle. No money changes hands. The delivering vehicle is credited
a virtual amount: what the journey so far would have earned, minus what earlier vehicles
were credited, times a "feeder share" percentage. The packet carries the running total of
credits. On final delivery the company receives the full income for the whole journey; the
last vehicle's displayed profit is that income minus the credits already given out. The
last leg can therefore show a loss while the company profits, and a feeder can show a
profit for cargo that never arrives anywhere.

**Subsidies.** Once a month there is a chance that a subsidy is offered: for passengers
between two sizeable towns, for a town cargo, or for an industry's output to a consumer,
within a distance limit and only where no such subsidy already exists. An offer stands for
a year. The first company to deliver that cargo from a station covering the source to a
station covering the destination wins it: for a set number of years its income on that
relation is multiplied (one and a half to four times, by difficulty setting). Offers,
awards and expiries are news items.

**Inflation.** With inflation on, two indices grow every month: one for all prices, one for
cargo payment. The payment index grows about one percentage point a year slower, so real
income per delivery shrinks over the decades. The maximum loan follows the price index.
Inflation stops after 170 years; the source comments explain that otherwise costs outrun
any possible income and numbers overflow.

**Quirks.**

- The distance measure overpays diagonal journeys (a diagonal counts as both its legs).
- Feeder accounting confuses nearly everyone: red numbers on healthy trains.
- The time factor's three slopes and deep floor are invisible to players except through a
  graph window.
- Long games drift into a squeeze that was never designed, only bounded.

## 3. What we keep, what we change, and why

| Keep | Why |
|---|---|
| Income = amount x distance x time factor x rate | Plan: "pay that rewards distance and speed". |
| Distance between origin and destination, not along the route | A detour should not pay; a good route is its own reward (less time). |
| Only time on board counts | Waiting is the rating's business (spec 06). |
| Per-cargo patience: passengers and perishables hurry, bulk does not | It makes cargoes feel different with two numbers each. |
| Money is paid only on final delivery | A transfer is not a sale. |
| Subsidies as offered, time-limited bonuses on a relation | They are the "gentle goals" of the plan. |

| Change | Why |
|---|---|
| Straight-line distance | Our world has eight headings; a diagonal should not pay 41 % more. |
| One straight decline to a floor that is never near zero | Readable on a graph and in a sentence. Very late cargo still pays something, so a jam hurts but does not zero a line. |
| A boarding distance added to every paid delivery, and a minimum distance | Short hops (a town bus, a tram) earn something sensible; crossing the street earns nothing. |
| Transfers: on delivery the income is shared between the lines that carried the cargo, by leg length | Every line shows what it contributed. No phantom profits, no red feeder numbers. |
| Inflation applies equally to prices and payment; a separate, capped, per-tier "squeeze" makes income lag | Inflation becomes flavour that cannot break the game; the tightening is a stated difficulty rule, not an accident. |
| Every payment can be itemised | "Why did this pay so little?" has an exact answer. |

## 4. Our design

### 4.1 The payment

When `n` units of cargo `C` from one batch are unloaded at a station that accepts `C`, and
the station is not the batch's origin station:

```
d_m     = isqrt(dx*dx + dy*dy) / 1000        dx, dy in mm between the batch's origin tile
                                             and the delivering station's reference tile
if d_m < MIN_PAID_M:  income = 0
else:
  f      = time_factor(C, t)                 per mille, t = the batch's transit ticks
  income = n * (d_m + base_m(C)) * rate(C) / 1000 * f / 1,000,000
           * pay_index / 1,000,000           (4.5)
           * subsidy multiplier per mille / 1000   (4.4, normally 1000)
```

Evaluate left to right in 64-bit integers, truncating at each division. `rate(C)` is in
milli-¤ per unit per kilometre.

- A station's **reference tile** is the tile of its oldest existing part.
- The batch's **origin tile** is the reference tile of its origin station at the moment the
  batch was first loaded onto a vehicle.
- `MIN_PAID_M = 160` (20 tiles).
- The income is credited to the company in the tick of unloading, as income of the
  vehicle's transport type (spec 12).
- Cargo unloaded at its own origin station is not delivered; it goes back into the
  station's waiting cargo with its transit time kept.

### 4.2 The time factor

Per cargo: `fast` (ticks at full pay), `slow` (ticks over which pay declines), `floor`
(per mille).

```
time_factor = 1000                                             t <= fast
            = 1000 - (1000 - floor) * (t - fast) / slow        fast < t < fast + slow
            = floor                                            otherwise
```

### 4.3 Cargo table (starting values)

| Cargo (M2 set) | Unit | `rate` (m¤ per unit-km) | `base_m` | `fast` | `slow` | `floor` | `mass_per_unit` kg |
|---|---|---|---|---|---|---|---|
| Passengers | person | 4,000 | 250 | 1,800 (1 min) | 7,200 (4 min) | 300 | 80 |
| Mail | bag | 5,500 | 250 | 2,400 | 9,000 | 300 | 50 |
| Coal | tonne | 4,500 | 100 | 9,000 (5 min) | 36,000 (20 min) | 500 | 1,000 |
| Grain | tonne | 4,800 | 100 | 6,000 | 24,000 | 400 | 1,000 |
| Flour | tonne | 6,500 | 100 | 4,500 | 18,000 | 350 | 1,000 |

Reasoning. A 1905 passenger train averaging 50 km/h covers about 100 tiles in a minute, so
full pay reaches as far as a neighbouring town and a cross-map run arrives at roughly two
thirds. By 2000 a train three times as fast keeps full pay three times as far: speed opens
up distance, as the plan wants. Coal is patient: a slow heavy train is the right tool.
The first passenger train of M2 (200 seats, 150 tiles, on time) earns 200 x (1,200 + 250) x
4,000 / 1000 / 1000 = ¤1,160 per full trip; a train of about ¤19,500 with a dozen such trips
a year pays for itself in under two years even half full.

Other cargoes join this table with the cargo web (spec 09).

### 4.4 Transfers and line shares

A batch carries a **leg list**: for each leg completed so far, the line that carried it and
the straight-line length of the leg in metres (between the reference tiles of the stations
where it was loaded and unloaded). At most `LEGS_MAX = 4` entries; if a fifth is needed the
two oldest are merged, keeping the line of the longer.

- Unloading at a station that does not accept the cargo, or under a "transfer" instruction
  (spec 11), appends a leg and puts the batch in the station's waiting cargo. No money
  moves. Transit time stops while it waits.
- On final delivery, 4.1 computes the income from the original origin. The delivering leg is
  appended to the list. The income is then **attributed**, for statistics only, to the
  lines in the list in proportion to their leg lengths (truncating; the remainder to the
  delivering line). Each line's income statistic, and the delivering vehicle's, are
  credited with their share. Vehicles of earlier legs are credited through their line only.

The company's money is the whole income, once. Shares are bookkeeping, shown in the line and
vehicle windows as "earned" with a note when part of it came through transfers.

### 4.5 Inflation and the squeeze

Two indices, fixed point with 1,000,000 = 1.0, both 1,000,000 at the start of a game
whatever the starting year.

At the start of each calendar year:

```
cost_index = cost_index * (1000 + INFLATION) / 1000
pay_index  = pay_index  * (1000 + INFLATION - SQUEEZE) / 1000
pay_index  = max(pay_index, cost_index * (1000 - SQUEEZE_CAP) / 1000)
```

Every price in the game is `base price x tier factor x cost_index`, rounded to the nearest
¤, at least ¤1. Every payment rate, town payment and subsidy uses `pay_index`. The loan
limit follows `cost_index` (spec 12).

| | Sandbox | Cozy | Easy | Medium | Hard | Godlike |
|---|---|---|---|---|---|---|
| `INFLATION` ‰ per year | 0 | 0 | 10 | 15 | 20 | 20 |
| `SQUEEZE` ‰ per year | 0 | 0 | 0 | 2 | 4 | 6 |
| `SQUEEZE_CAP` ‰ | 0 | 0 | 0 | 250 | 350 | 450 |

Inflation follows the calendar, so a slower calendar means slower inflation. On Medium the
squeeze reaches its cap after about 145 years: over a full game income per delivery falls a
quarter behind costs, and better vehicles have to make up the difference.

### 4.6 Subsidies (M3)

An **offer** names a cargo, a source (a town or an industry) and a destination (a town or an
industry that accepts the cargo).

- At the start of each economy month, if fewer than `OFFERS_MAX = 3` offers are open, draw a
  number 0 to 999; below `OFFER_CHANCE` create one offer:
  - draw 0 to 2: 0 gives passengers between two towns each of at least `OFFER_TOWN_POP =
    400` people; otherwise a producer's cargo to a consumer;
  - candidates are pairs whose straight-line distance is between 150 and 600 tiles, where
    less than 10 % of the source's production of that cargo was transported last year (for
    towns: no passengers delivered between the two towns in the last year), and for which
    no offer or award exists; pick one by a uniform draw. No candidates: no offer.
- An offer lapses after `OFFER_LIFE = 36,000` ticks.
- A company **wins** an offer in the tick its deliveries of that cargo, from a station whose
  catchment contains the source to a station whose catchment contains the destination,
  reach `OFFER_QUALIFY = 50` units since the offer opened.
- The **award** lasts `AWARD_YEARS` economy years. While it lasts, deliveries by that
  company on that relation are paid with the multiplier. Then it ends, with a notice one
  month before.

| | Cozy | Easy | Medium | Hard | Godlike |
|---|---|---|---|---|---|
| `OFFER_CHANCE` ‰ per month | 250 | 200 | 150 | 100 | 80 |
| `AWARD_YEARS` | 3 | 3 | 2 | 2 | 1 |
| Multiplier ‰ | 2000 | 2000 | 1750 | 1500 | 1500 |

Offers, awards and endings are Gazette items, and open offers are part of the "next thing"
list the UI always shows.

### 4.7 What is recorded, and "Why?"

Each delivery produces a record available to the UI: units, distance, rate, transit time,
time factor, indices, multiplier, income, and the leg list. The floating number above the
vehicle is the income; clicking it (or the vehicle's last-delivery line) opens the
breakdown: "200 passengers x 1.45 km x ¤4.00 x 82 % = ¤951".

Each vehicle keeps, since it last had an empty hold: ticks running, ticks waiting for a path
(spec 04), ticks standing at stations with cargo aboard. These explain a low time factor.

| Code | Sentence | One-click fix |
|---|---|---|
| `late` | "{Cargo} took {t} to arrive and was paid at {f} %. Full pay needs under {fast}." With the largest of the three counters: "{x} of that was spent waiting for a clear track near {place}" / "standing in stations" / "simply travelling: the trip is {d} long at an average of {v} km/h". | Waiting: "Show me" (spec 04). Stations: "Stop waiting for a full load at {station}" (spec 11). Travelling: "Faster vehicles" or "Show the slow spots" (spec 03). |
| `too_close` | "{A} and {B} are {n} tiles apart. Deliveries pay from 20 tiles." | none |
| `own_origin` | "This {cargo} came from {station} and has come back to it." | "Show the line's stops". |
| `not_accepted_here` | "{Station} does not accept {cargo}, so it is waiting here for another line." | "Show what is in reach" (spec 06). |
| `squeezed` (finance screen, yearly) | "Fares have risen {x} % less than costs since {year}." | none; information. |

## 5. Test cases

1. **Reference delivery.** 200 passengers, origin and destination 150 tiles apart on the x
   axis (`d_m` = 1,200), transit 1,500 ticks, indices 1.0, no subsidy:
   200 x 1,450 x 4,000 / 1000 = 1,160,000; x 1000 / 1,000,000 = ¤1,160.
2. **Late.** The same with transit 5,400 ticks: factor = 1000 - 700 x 3,600 / 7,200 = 650;
   income ¤754.
3. **Very late.** Transit 20,000 ticks: factor 300; income ¤348.
4. **Diagonal.** Origin and destination 100 tiles apart on both axes: `d_m` = 1,131, not
   1,600.
5. **Too close.** 19 tiles apart: ¤0, record carries `too_close`. 20 tiles: paid on 160 +
   `base_m`.
6. **Detour.** Cargo carried 400 tiles away and brought back to a station 30 tiles from its
   origin is paid for 30 tiles and for its whole transit time.
7. **Transfer shares.** A bus line carries 40 passengers 60 tiles (480 m) to a station; a
   train carries them 240 tiles further in a straight line (1,920 m), total on board 1,700
   ticks. Origin to destination is 300 tiles (2,400 m): income = 40 x 2,650 x 4,000 / 1000
   x 1000 / 1,000,000 = ¤424. Attribution: bus line 424 x 480 / 2,400 = ¤84, train line
   ¤340. The company receives ¤424 once.
8. **Waiting does not age.** A batch that waits 10,000 ticks at a transfer station has the
   same transit time when loaded as when unloaded.
9. **Indices.** Medium, after 10 calendar years of the update above with truncation at each
   step: `cost_index` = 1,160,537 and `pay_index` = 1,137,872. A ¤100 piece of track costs
   ¤116.
10. **Squeeze cap.** Medium, after 200 years: `pay_index` is exactly `cost_index x 750 /
    1000` (truncated).
11. **Cozy.** Indices never change.
12. **Subsidy.** An award with multiplier 1750 on the reference delivery pays ¤2,030.
    The 49th unit delivered does not win an offer; the 50th does, in that tick.
13. **Own origin.** Unloading a batch at its origin station returns it to waiting cargo,
    pays nothing and does not reset its transit time.
14. **Overflow.** 10,000 units over the longest distance on a 2048 x 2048 map at the highest
    rate and an index of 60.0 does not overflow.

## 6. Open questions

1. **Rates** are placeholders until the balance simulation runs. Their ratios matter more
   than their size; the size is tied to the ¤100 track piece.
2. **Should distance be capped or taper?** Linear distance makes the longest possible line
   the best one on big maps, as in OpenTTD. The time factor limits it for impatient cargo
   but not for coal. A taper beyond some distance would favour networks over one long
   line. Decide with M3 balance runs on 1024 maps.
3. **Inflation at all?** It is off on Cozy. On the other tiers it is flavour plus an
   erosion of savings. If the Gazette does not make something of it, it may be noise.
   the player's call.
4. **Cargo that never arrives.** A feeder whose main line is broken shows no income at all
   under 4.4. That is honest but may puzzle; the line window should say "{n} {cargo}
   delivered to {transfer station}, waiting for onward transport".
5. **Subsidy details** (qualifying amount, distance band) need towns and industries on real
   maps.
