# 10. Vehicle life cycle

Status: draft 1. M2 needs buying, depots, running costs and the introduction news (4.1 to
4.4, 4.9). Wear, breakdowns, servicing, renewal and replacement are M3. Movement fields of
a vehicle model are in spec 03; lines and consists in spec 11; money categories in spec 12.

## 1. Purpose

Vehicles are bought, earn, wear, grow old and are replaced by something better. The arrival
of a new locomotive in the Gazette, and the pull to modernise, is one of the things the plan
keeps from the classics. This spec covers that whole arc. It serves **growing the business**
(fleet decisions are the main investment) and **watching it run** (new machines are the
reward the player looks at).

## 2. How OpenTTD does it

Sources read: `src/engine.cpp` (`StartupOneEngine`, `CalcEngineReliability`, the monthly
engine loop, `NewVehicleAvailable`, the preview offer logic), `src/vehicle.cpp`
(`CheckVehicleBreakdown`, `AgeVehicle`, `DecreaseVehicleValue`,
`Vehicle::HandleBreakdown`, `Vehicle::NeedsServicing`, `VehicleEnterDepot`, the daily
running-cost charge), `src/autoreplace_cmd.cpp` (`CmdAutoreplaceVehicle`, the wagon
removal logic), `src/train_cmd.cpp` (`CheckIfTrainNeedsService`), `src/depot.cpp`. The
engine tables in `src/table/engines.h` were looked at for their shape only.

**Models.** Each vehicle model ("engine") has an introduction date, a base life, a price
factor, a running-cost factor, and its performance. At the start of a game every model's
introduction date is shifted by a random amount of up to a couple of years, so no two games
have exactly the same calendar.

**A model's own life.** Independently of any vehicle, a model has a reliability figure that
changes over the model's commercial life in three phases, each with a randomised length:
it starts lowish and climbs to a peak; holds the peak for many years; then declines to a
final value, at which point the model is withdrawn from sale. A setting stops models from
ever expiring. A vehicle's maximum reliability is its model's current figure, so late
examples of an ageing design are worse.

**Introduction.** Shortly before a model goes on general sale it is offered as an exclusive
preview to one company, chosen by performance; that company may build it early for a
while. Then it becomes available to everyone and a news item with a picture announces it.
Wagons simply appear.

**Reliability and breakdowns.** Each vehicle has a reliability that falls a little every
day by a per-vehicle decay step. A visit to a depot restores it to the model's current
figure. Every day, a moving vehicle that is not already broken down raises a private
counter, and breaks down when that counter passes a threshold that is lower the lower its
reliability is. A setting chooses none, reduced or normal breakdowns. A broken-down train
or road vehicle stops where it is for a random while with smoke; an aircraft flies on
slowly to the next airport. Each breakdown is counted and shown.

**Servicing.** Each vehicle has a service interval, in days or as a percentage of
reliability lost. When it is due, the vehicle looks for a depot within a limited search
distance and, if it finds one, detours there before continuing its orders. If it finds
none it carries on, unreliable. Orders can also include explicit depot visits.

**Age.** A vehicle has a maximum age from its model's base life. A year before reaching it
the player is advised that the vehicle is getting old, again at the limit, and every year
after. From the limit on, the daily reliability decay doubles each year for five years, so
old vehicles break down constantly. Age does not change running cost or speed.

**Value.** A vehicle's value falls by a small fixed fraction at regular intervals. Selling
returns the current value.

**Renewal and replacement.** *Autorenew* is a company setting: a vehicle that is a set
number of months from (or past) its maximum age is replaced with a new one of the same
model the next time it is in a depot, provided the company's money stays above a set
minimum. *Autoreplace* is a table, per vehicle group, of "replace model A with model B";
it is applied when a vehicle enters a depot, keeps orders, name and statistics, can be
limited to vehicles that are old, and for trains can remove wagons from the end to keep
the train from growing longer. Both fail silently when money is short and report an advice
message.

**Running costs.** Each model has a yearly running cost. It is charged in small daily
portions to every vehicle that is not stopped in a depot, and shown per vehicle as part of
its profit.

**Quirks.**

- Breakdowns stop trains on the main line at random. Many players turn them off at once,
  which is why the plan turns them off below Medium.
- Service detours send trains to the wrong depot, across junctions, and occasionally get
  them lost.
- The model-reliability phases are invisible; "why does my new engine break down more than
  my old one" has no answer in the UI.
- Autoreplace is powerful and hard to read: per-group tables, wagon rules, a separate
  "when old" switch.
- Renewal that fails for lack of money says so once in a message that scrolls away.

## 3. What we keep, what we change, and why

| Keep | Why |
|---|---|
| Models with an introduction year, a withdrawal year and a design life; a little randomness in the introduction date | "New vehicle generations arriving with a news item and the urge to replace the fleet." |
| An early prototype offered before general sale | A gentle goal and a Gazette story. |
| Wear that servicing removes, age that makes it worse, breakdowns as a consequence, all switchable by tier | Plan difficulty table: off, rare, normal, frequent. |
| Running cost per model, charged while in service | Simple and readable. |
| Depots as the place where trains are bought, sold, serviced and replaced | Familiar. |
| Automatic renewal and model replacement that keep orders and train length | Nobody wants to rebuild 40 trains by hand. |

| Change | Why |
|---|---|
| No per-model reliability phases; a model has one reliability, with a short teething period | The phases are invisible in OpenTTD and add nothing a player can act on. |
| On Medium a breakdown is a limp, not a stop; full stops only on Hard and Godlike | "Rare" should also mean "mild". A limping train delays; a dead one blocks a railway. |
| Age raises running cost and lowers the station rating (spec 06) on every tier, breakdowns or not | The urge to replace must exist on Cozy too. |
| Servicing is the line's business: trains go when worn, to a depot the line can reach, after unloading | No detours with passengers aboard, no random depots. |
| Renewal and replacement are fleet policies written in one sentence each, with a Gazette prompt and a price | "Replace all 12 for ¤x?" is one click. |
| A failed renewal is a standing alert with its reason | No silent failure. |
| Buying a train means "add a train to this line" | Lines first (spec 11). |

## 4. Our design

### 4.1 Models (content data)

Besides the movement fields of spec 03 4.1, each model has:

| Field | Note |
|---|---|
| `kind` | Engine, multiple unit, wagon, coach (and road vehicle kinds, spec 14). |
| `first_year`, `last_year` | Calendar years on sale. |
| `design_life` | Calendar years. |
| `price` | ¤, base. |
| `running_cost` | ¤ per economy year in service, base. |
| `reliability` | Per mille; engines and multiple units only. |
| `capacity` | Cargo and units, possibly several alternatives (refit, 4.3). |
| `track_class`, `traction` | Which rail kinds it may use and whether it needs electrification. |
| `successor` | Optional: the model that replaces it by default. |

**Introduction jitter.** When a game is created, each model's `first_year` gets an offset
drawn from -12 to +12 calendar months (kept in the game state). Models marked as starting
stock for the starting year have no offset.

M2 content: three locomotives and five wagon types around 1905. Two locomotives are on
sale from the start; the third is introduced during the first hour of play, so that the
introduction news is part of the slice.

### 4.2 Introduction and withdrawal

- **Prototype.** `PROTO_MONTHS = 12` calendar months before a model's introduction, the
  company with the highest fleet income from that vehicle kind last year (single player:
  the player, if they have any such vehicle) receives an offer: it may buy up to
  `PROTO_UNITS = 2` examples at 125 % of the price until general sale. The Gazette covers
  it.
- **On sale.** On the introduction date the model is available to all companies. The
  Gazette runs a feature. If the model is the `successor` of a model the company owns, the
  item carries the replacement prompt of 4.8.
- **Withdrawal.** One calendar year before `last_year` ends, the Gazette announces the end
  of production. After it, the model cannot be bought; existing vehicles are unaffected.

### 4.3 Buying, selling, depots

A **depot** is a building of 1 x 2 tiles at the end of a piece of the company's track (its
**entry node**). It needs a flat formation. Price in spec 02. A depot holds any number of
trains; a train in a depot is not on the map.

- `BuyTrain(line, depot)` builds one train to the line's **consist** (spec 11: an ordered
  list of models) in the depot, which must be connected to the line's first stop by a route
  the train can use. Refused if any model is not on sale, the consist is longer than
  `TRAIN_MAX_LEN` or 64 vehicles, or has no power. The company pays the sum of the prices.
  The train is assigned to the line and leaves when it has authority (spec 04).
- `BuyVehicles(depot, models)` and consist editing commands exist for expert use and for
  trains without a line.
- `Sell(train or vehicles)` only in a depot. The company receives the **value** (4.6).
  A vehicle that has never left the depot it was bought in sells for the full price paid.
  That is the undo of a purchase (spec 02 4.9).
- **Refit**: a vehicle whose model lists several capacities can be switched in a depot for
  `REFIT_PRICE = 5 %` of its price. No M2 model has alternatives.
- `SendToDepot(train)`: the train runs to the nearest depot it can reach (spec 05), enters
  and stops. `Recall(train)`: the train is removed from the track at once and placed,
  stopped, in the nearest depot by straight-line distance; fee `RECALL_FEE` of its value
  (4.10). Recall exists so that a stranded train (spec 04 4.9) is never unrecoverable.
- **Entering and leaving.** A train heading into a depot reserves to the entry node (spec
  04), is limited to `DEPOT_SPEED = 4,167` mm/s (15 km/h) once its head is within 16 m of
  the node, and each vehicle leaves the map as it passes the node. A train leaving appears
  vehicle by vehicle at the node, at the same speed limit until its tail is out.

### 4.4 Running costs

At the start of each economy month every vehicle that is not stopped inside a depot is
charged

```
running_cost * cost_index / 12  *  (1000 + age_surcharge) / 1000  *  tier running-cost factor
```

with the remainder of the division carried per company. `age_surcharge` is 30 ‰ for each
full calendar year the vehicle is past its `design_life`, at most 1000. The charge is
booked as running cost of the vehicle's transport type (spec 12) and against the vehicle's
and line's profit statistics.

### 4.5 Age

A vehicle's **age** is the calendar time since it was built. `life_‰ = age x 1000 /
design_life` (capped at 1000) is what spec 06 uses for the newness part of a rating.

Advice events: one calendar year before `design_life` ("getting old"), at `design_life`
("old"), and every year after. They are suppressed for vehicles covered by a renewal or
replacement policy that can currently be carried out.

Because age follows the calendar, a slower calendar setting makes vehicles last longer in
play time. That is intended: the player chose a longer era.

### 4.6 Value

`value = price paid x max(100, 1000 - 900 x age / design_life) / 1000`: a straight line from
the price to a tenth of it at the end of the design life, constant after.

### 4.7 Wear, breakdowns, servicing (Medium and above)

On tiers where breakdowns are off, nothing in this section runs: there is no wear, and
trains never need a depot after leaving one.

**Wear.** Every engine and multiple unit has `wear`, 0 to 1,000. Every `WEAR_PERIOD = 300`
ticks in which the train moved, each powered vehicle gains

```
WEAR_STEP * (1000 + 1000 * years past design_life) / 1000        WEAR_STEP = 2
```

(so 20 per economy month of running when new; a train reaches the service point of 400 in
about 20 months of running, and an engine three years past its life in five).

A train's **condition** is `reliability_eff = reliability x (1000 - worst wear) / 1000`,
using its worst powered vehicle. During a model's first `TEETHING = 2` calendar years on
sale its reliability is reduced by 100.

**Breakdowns.** Every `WEAR_PERIOD` in which the train is moving faster than 1,400 mm/s and
is not already affected, draw 0 to 9,999. It breaks down if the draw is below

```
HAZARD * (1000 - reliability_eff) / 1000 * tier breakdown factor / 1000      HAZARD = 40
```

Then draw 0 to 999 for the kind, by tier (4.10):

- **Limp**: speed capped at half `VMAX` for `LIMP_TICKS = 1,800`.
- **Failure**: the train brakes normally to a stand, stands `FAIL_TICKS = 600`, then limps
  as above.

Either way the event is counted on the vehicle, the alert bar shows it, and the train's
`wear` is set to at least 400 so that it seeks service. With `reliability` 900 and wear
200 the hazard on Medium is 11 in 10,000 per period: about one limp per train every eight
years of running.

**Servicing.** A train **wants service** when its worst wear is at least `SERVICE_AT = 400`.
A train that wants service, at the first moment it stands at a station of its line with
unloading finished and nothing aboard that it would carry onward, asks spec 05 for the
nearest depot within `NEAREST_MAX`. If there is one it goes there before continuing; if
not it continues and the line reports `no_depot_in_reach`. A line may instead name a depot
and a stop after which trains visit it (spec 11).

In the depot the train stands `SERVICE_TICKS = 300`, all `wear` becomes 0, and any pending
renewal or replacement (4.8) is carried out. Servicing costs nothing beyond the running
cost.

### 4.8 Renewal and replacement

Two **fleet policies**, set for the company and optionally overridden per line.

- **Renew**: "replace vehicles when they reach {design life minus N months} with the same
  model, or its successor when it is no longer made". Default N = 6. Default on for Cozy
  and Easy, off elsewhere.
- **Replace**: a list of rules "replace {model A} with {model B}", each with the option
  "now" or "when old". Created by hand or by accepting a Gazette prompt.

A vehicle is **due** when a policy applies to it. A train with any due vehicle behaves as
if it wanted service (4.7), on every tier. In the depot, for each due vehicle, in consist
order:

1. The new model must be on sale, usable on the line's track, and affordable: the company's
   money after paying `price(new) - value(old)` must stay at or above the policy's
   `keep_cash` (default ¤0; the loan is not drawn on).
2. The swap keeps the vehicle's place in the consist, its cargo type where the new model
   can carry it, and the train's line, number, name and statistics.
3. After all swaps, if the train is longer than the line's `max_length` (spec 11), wagons
   are removed from the tail and sold until it fits. The event `shortened` reports how
   many.

If step 1 fails for any vehicle, nothing on that train is swapped; the train leaves the
depot and the policy raises a **standing alert** (`cannot_renew`) that stays until it
succeeds or the policy changes. It retries at the train's next depot visit, at most once
per economy month per train.

**The prompt.** When a model that is the `successor` of a model the company owns goes on
sale, and whenever the player asks from a model's page, the simulation can price a rule:
the number of vehicles affected and the total of `price(new) - value(old)` today.
Accepting creates the rule.

### 4.9 "Why?" sentences

| Code | Sentence | One-click fix |
|---|---|---|
| `old` | "{Train}'s {model} is {n} years old; it was built to last {m}. It costs {x} % more to run and passengers notice." | "Renew it (¤{n})" / "Renew all old vehicles automatically". |
| `worn` | "{Train} is due for service." With `no_depot_in_reach`: "No depot can be reached from {line}." | "Build a depot near {station}" (track tool armed with a depot at a suitable siding). |
| `limping` | "{Train} is running at half speed after a fault. It will recover in {t} or at the next service." | "Send to depot now". |
| `failed` | "{Train} has broken down at {place} and will move again in {t}." | none |
| `cannot_renew` | "{n} vehicles on {line} are due for renewal but it would leave less than ¤{k} in the bank (¤{c} needed)." / "... but the {model} is no longer made and has no successor." | "Renew anyway" (lowers `keep_cash` for this once) / "Choose a replacement". |
| `shortened` | "{Train} lost {n} wagons in the changeover: the new engine is longer and {line} allows {m} m." | "Lengthen the platforms on {line}" (shows the shortest). |
| `no_depot_for_line` | "No depot is connected to {line}." | "Build a depot". |
| `not_on_sale` | "The {model} is no longer made." / "The {model} is not available until {year}." | "Use {successor}" when there is one. |
| `prototype` (offer) | "{Maker} offers you two prototype {model}s a year early, at a premium." | "Buy one for {line}". |

### 4.10 Constants and difficulty

| | Sandbox | Cozy | Easy | Medium | Hard | Godlike |
|---|---|---|---|---|---|---|
| Plan label | off | off | off | rare | normal | frequent |
| Wear and breakdowns | off | off | off | on | on | on |
| Breakdown factor ‰ | | | | 1000 | 2000 | 4000 |
| Share of breakdowns that are failures ‰ | | | | 0 | 300 | 500 |
| `RECALL_FEE` ‰ of value | 0 | 0 | 0 | 100 | 200 | 300 |
| Renew policy default | on | on | on | off | off | off |

Running-cost and price factors by tier are in spec 12.

## 5. Test cases

1. **Jitter is part of the state.** Two games with the same seed have the same
   introduction dates; two seeds usually differ; a saved game keeps its dates.
2. **Introduction.** A model with effective `first_year` 1907 cannot be bought on 31
   December 1906 (`not_on_sale`) and can on 1 January 1907; the introduction event fires
   once.
3. **Buy for a line.** A line whose consist is one engine (¤12,000) and five wagons
   (¤1,500 each): `BuyTrain` costs ¤19,500 on Medium in year one, builds six vehicles in
   order, and assigns the train. With no depot connected: `no_depot_for_line`.
4. **Sell back unused.** Selling that train before it has left the depot returns ¤19,500.
   After one trip it returns the value of 4.6.
5. **Value line.** A ¤12,000 engine with a 25-year life is worth ¤7,680 at 10 years,
   ¤1,200 at 25 and at 40.
6. **Running cost.** A vehicle with `running_cost` ¤2,400 is charged ¤200 each economy
   month in service and nothing while stopped in a depot. Three years past its design life
   it is charged ¤218.
7. **No wear on Cozy.** After 100 economy years of running, a train on Cozy has no wear, no
   breakdowns, and has never visited a depot of its own accord (with the renew policy off).
8. **Wear.** Medium, new engine: 20 wear per economy month of continuous running; wants
   service in month 20.
9. **Service after unloading.** A train that reaches wear 400 while loaded continues to its
   unloading stop, unloads, then goes to the depot; it does not divert with cargo aboard.
10. **Hazard.** `reliability` 900, wear 200, Medium: `reliability_eff` = 720; threshold =
    40 x 280 / 1000 = 11 (truncated) per 10,000.
11. **Medium only limps.** In 500 simulated train-years on Medium no train ever stands
    still because of a breakdown.
12. **Renewal.** Cozy, default policy: an engine with a 25-year life is due at 24 years 6
    months; at its next stop with nothing aboard it goes to the depot and comes out as a
    new example of the same model with the same number, line and statistics; the company
    pays price minus value.
13. **Renewal without money.** The same with too little money: no swap, the train
    continues, `cannot_renew` stands; after the company earns enough, the next depot visit
    succeeds and the alert clears.
14. **Replacement keeps length.** A rule replaces a 16 m engine by a 22 m one on a line
    with `max_length` 96 m and trains of exactly 96 m: each train loses its last wagon and
    reports `shortened` with 1.
15. **Recall.** A train recalled on Medium disappears from the track in that tick, its
    reservations are released, it is in the nearest depot stopped, and the company paid 10 %
    of its value.

## 6. Open questions

1. **Depots and the diorama.** A train driving into a small shed and vanishing is the old
   convention. A depot drawn as the mouth of a larger works, or one that needs sidings as
   long as its trains, would look better and cost design work. Decide with the art
   direction after M1.
2. **Buying without a depot.** For the benchmark player the first purchase must be
   effortless. The guided first line (plan M2 onboarding) can place a depot for her; a
   later option is to let trains be delivered "by rail" at any station of the line.
3. **Breakdowns below Medium are off entirely.** A cosmetic, harmless limp on Easy would
   teach the mechanic gently. Not planned.
4. **Is wear worth having on Medium?** With limps only, the mechanic costs a little speed
   now and then. If play-tests show nobody notices, Medium could simply be "off" and the
   plan's "rare" realised as Hard's rules at a low factor.
5. **Prototype offers** assume rivals to compete for them. In single player the offer is
   always to the player; whether that is a treat or noise is a play-test question.
6. **Consist editing** for experts (shunting individual wagons in a depot window) is
   implied but not specified. It belongs to the M3 UI design.
