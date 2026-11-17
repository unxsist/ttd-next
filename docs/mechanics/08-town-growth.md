# 08. Town growth

Status: draft 1, ready to implement for M2 (growth, houses, passengers and mail, a simple
council). Town actions and wants beyond the first arrive with M3. Road pieces themselves are
in spec 14; this spec only says where a town puts them.

## 1. Purpose

Towns are the customers that answer back. Serve one and it grows: more houses, bigger
buildings, more passengers, and the skyline changes with the decades. Neglect it or bulldoze
it and its council makes building there harder. This is the visible reward of **growing the
business**, the reason for **connecting everything**, and, in a game whose world is a model
railway, a large part of **watching it run**.

## 2. How OpenTTD does it

Sources read: `src/town_cmd.cpp` (`TownTickHandler`, `GrowTown`, `GrowTownAtRoad`,
`GrowTownInTile`, `TryBuildTownHouse`, `UpdateTownRadius`, `GetTownRadiusGroup`,
`TownGenerateCargoOriginal`, `TownGenerateCargoBinomial`, `UpdateTownGrowth`,
`GetNormalGrowthRate`, `UpdateTownRating`, `ChangeTownRating`, `CheckforTownRating`,
`CheckIfAuthorityAllowsNewStation`, the `TownAction...` functions, `ClearTownHouse`),
`src/town.h`. The house tables in `src/table/town_land.h` were looked at for their shape
only.

**What a town is.** A centre tile, a name, a list of statistics, and whatever roads and
houses carry its id. Its size is its number of houses; population is the sum of the houses'
populations. Five concentric zones around the centre, whose radii grow with the house count,
decide which house types may appear where and how far the town's influence reaches.

**How it grows.** Each town has a countdown. When it reaches zero the town makes one growth
attempt and the countdown restarts at the town's growth interval. An attempt starts at a
road near the centre and walks along the town's roads in random directions for a number of
steps. At each step it may build a house on a free tile beside the road, extend a road end,
or start a side road, following one of several layout rules chosen at world creation (a
loose organic one, a tidier one, and strict 2 x 2 and 3 x 3 grids). It can bridge small
gaps and short dips. A house is picked from the types allowed in that zone, climate and
year, weighted by a probability; some occupy 1 x 2 or 2 x 2 tiles. New houses go through
construction stages. Old houses are occasionally torn down and replaced, which is how a
town modernises.

**What sets the interval.** Once a month the town recomputes it from: how many stations
near it were used recently (loaded or unloaded within about seven weeks), counted up to
five; its size (bigger towns attempt more often); whether it is a "city"; a global speed
setting; and whether a company has paid to "fund new buildings", which gives a few months
of fast growth. A town with no active station grows only by a one-in-twelve chance each
month. In the snowy and desert climates towns above the snow line or in the desert also
need food (and water) delivered or they do not grow at all. Passenger service quality does
not enter: what counts is that stations exist and are used.

**Passengers and mail.** Houses produce them. Periodically each house tile draws a random
number against its population and, when it wins, offers a small amount of passengers to the
stations covering it; the same for mail with the house's mail figure. A newer algorithm
uses a proper binomial draw. A recession halves it. The town records how much was produced
and how much was actually moved, per month; the town window shows both.

**The local authority.** The town holds an opinion of each company on a scale from
appalling to outstanding. It starts at a middling value. Every month it creeps up if it is
low, rises for each of the company's stations near the town that is in use, and falls for
each that is not. Deeds move it at once: felling trees lowers it, planting them raises it
(up to a point), demolishing houses lowers it by an amount set per house type, and removing
town roads, bridges and tunnels lowers it. The opinion gates three things, with thresholds
set by a difficulty setting: building a new station near the town, demolishing houses, and
removing town roads. A refused player gets "local authority refuses to allow this".

**Town actions.** For money, a company can: run an advertising campaign in three sizes
(lifts its station ratings within a radius); fund road reconstruction (blocks the town's
roads for half a year); build a statue (a permanent station-rating bonus); fund new
buildings; buy exclusive transport rights for a year; or bribe the council, which either
lifts the opinion a great deal or, if caught, drops it to the floor and bars the company
from the town for months.

**Quirks.**

- Growth depends on the number of used stations, not on service. Five token bus stops
  maximise it. Players call it bus-stop spam.
- Planting trees is the standard way to repair one's standing: cheap, instant, slightly
  absurd.
- "Local authority refuses" gives no number, no reason and no remedy.
- Towns never shrink. A town once grown is permanent.
- Town roads grow wherever the walk takes them, including across the player's planned
  right of way.

## 3. What we keep, what we change, and why

| Keep | Why |
|---|---|
| Towns grow by adding houses and roads one at a time, more often when served | Plan: "towns that grow because you serve them". Watching it happen is the reward. |
| House types by zone, era and town size; old houses are replaced | "Everything ages with the era." |
| Houses produce passengers and mail in proportion to population | Simple and legible. |
| A per-company opinion that deeds move and that gates stations, demolition and road changes | It makes towns feel inhabited and gives the harder tiers teeth. |
| Funding growth, advertising and a statue as paid actions | Useful money sinks. |

| Change | Why |
|---|---|
| Growth follows the share of the town's passengers and mail actually carried, and what it has asked for | Rewards real service instead of station count. It also lets "Why?" answer "why is this town not growing". |
| Every town has a street plan (an irregular grid from its seed) and grows its roads only along it | The player can see where the town will go (an overlay) and plan around it. Blocks of varying size avoid a chessboard look. |
| Growth steps are chosen by a rule with a small bounded draw, not a random walk | Compact towns, easier to test, and no copying of the walk. |
| Towns can decline on the harder tiers when a service they had is withdrawn | The plan lists "a shrinking town" among the things "Why?" must explain. Never on Cozy or Easy. |
| The council's opinion is a number with a list of what moved it | No more unexplained refusals. |
| Wants: from a certain size a town asks for specific cargo and grows faster when it gets it | The plan's "town requests" as gentle goals, and the reason the M2 flour chain ends in a town. |
| No bribes, no road-blocking action | Out of tone for the game, and both exist to hurt rivals. Revisit with M5. |

## 4. Our design

### 4.1 State

Per town: id, name, centre tile, seed, street plan (4.3), its houses and road tiles, the
council's opinion of each company (4.8), monthly statistics for passengers and mail
(generated, transported), deliveries received per cargo last month, its wants (4.6), a
growth budget (4.4), peak house count, and timers for funded growth and advertising.

Per house: type, tiles, town, the tick it was built, and one remainder each for passengers
and mail (4.5).

Derived: `houses` (count), `population` (sum over completed houses), and the **radius**
`R = 4 + 3 x isqrt(houses) / 2` tiles (11 for 30 houses, 22 for 150, 40 for 600).
Distances to the centre are the larger of the east-west and north-south tile distances.
**Zones** by distance `d` of a tile from the centre: *centre* `d <= R / 4`, *inner*
`d <= R / 2`, *outer* otherwise up to `R`.

### 4.2 House types (content data)

Each type has: footprint (1x1, 1x2, 2x2), population, acceptance points per cargo (spec 06),
first and last calendar year it is built, zones allowed, minimum town population, maximum
relief (spec 01, normally 2), and a weight. A house is **under construction** for
`BUILD_TICKS = 3,000` (the renderer shows scaffolding); it has no population and no
acceptance until then. A few types are **landmarks** (church, town hall, market square):
at most one of each per town, placed in the centre zone when the town first reaches the
type's minimum population.

### 4.3 The street plan

From the town's seed, draw two sequences of block sizes for each of the four directions
from the centre, each size a draw from {3, 4, 4, 5, 6} tiles, until the sum passes 64
tiles. The **plan lines** are the centre's row and column, and the rows and columns at the
cumulative sums plus one tile for each street passed (so a block of size 4 is four tiles of
plots between two streets). A tile is a **plan tile** if it lies on a plan line.

The plan never changes. It is what the town will try to build, not what exists. The UI can
show it as a faint overlay around any town.

### 4.4 Growth

**Budget.** At the start of each economy month (each town at tick offset `(37 x id) mod
3,000` into the month):

```
size_term = 1000 + 250 * isqrt(houses)                      per mille
budget   += GROW_UNIT * size_term / 1000 * service / 1000   GROW_UNIT = 600
steps     = budget / 1000;  budget = budget mod 1000
```

The `steps` growth steps of the month are spread evenly over the following 3,000 ticks.

**Service** (per mille), from last month's statistics:

```
service = NATURAL
        + 600 * passengers transported / passengers generated
        + 200 * mail transported / mail generated
        + 150 for each want met last month (at most two counted)
        + 1000 while growth is funded (4.9)
```

`NATURAL` is the growth of a town nobody serves (4.10). A term with nothing generated is
zero.

With these numbers a 40-house village with all its passengers and mail carried
(`service` = 900 on Medium) adds about four houses every three months, some 40 % a year; a
400-house town adds about three a month, 10 % a year; a 1,600-house city about 4 %.
Unserved, the village adds a house or two a year.

**A growth step:**

1. Collect **plots**: tiles within `R` of the centre that are empty (no content, no
   formation, no deck above), dry, unowned, not plan tiles, with relief at most 2, and
   edge-adjacent to a road tile of any owner that is on the surface and is not a level
   crossing.
2. If there are plots: order them by distance to the centre, then `y`, then `x`; take the
   first `K = min(8, count)`; draw `r` in `0..K-1`; build a house on plot `r` (step 4). Then
   draw 0 to 999; below `STREET_CHANCE = 250`, also do step 3.
3. **Extend a street.** Candidates: plan tiles within `R + 2` of the centre that are empty,
   dry, unowned, admit a road formation (flat, or inclined along the plan line, by the
   reach rules of spec 01), and are next to an existing road tile along their plan line.
   Order by distance to the centre, then `y`, then `x`; take the first `min(4, count)`;
   draw one; build a town road tile there, joined to its neighbours (spec 14). If there are
   no candidates and the nearest blocked plan tile is water, and the town has at least
   `BRIDGE_POP = 500` people, and dry buildable land lies on the same line within
   `TOWN_BRIDGE_MAX = 6` tiles, build a road bridge across at once.
4. **Choose a house.** Candidates are the types whose years include the calendar year,
   whose zones include the plot's, and whose minimum population the town has reached. A 1x2
   or 2x2 type is a candidate only if all its tiles are plots (for 1x2: the tile behind the
   plot, away from the road; for 2x2: the square containing the plot that lies nearest the
   centre) and their combined relief is at most the type's limit. Draw by weight. Build it
   with a flat formation at the highest vertex of its footprint. A landmark due under 4.2
   takes precedence when its footprint fits.
5. If there are no plots and step 3 built nothing, the step is lost and the town is flagged
   `no_room` until a step succeeds.

A new town at world creation is the centre, four road tiles in a cross, and as many growth
steps (with `service` irrelevant) as its target size needs.

**Renewal.** Once per economy month a town replaces up to `1 + houses / 100` houses, oldest
first, that are **outdated** (the calendar year is more than `RENEW_AFTER = 10` years past
the type's last year) or **outgrown** (the house is a type not allowed in the zone its tile
now falls in). The replacement is drawn as in step 4 for the same footprint or a smaller
one. A replaced house is under construction again. People do not notice anything else.

**Decline** (Medium and above, 4.10). A town is **neglected** when it had `service` of at
least 500 in some month of the last economy year and has had less than 200 for
`DECLINE_AFTER = 6` consecutive months. Each month while neglected it loses one house: the
completed non-landmark house furthest from the centre (ties: newest). It never falls below
80 % of its peak house count, and neglect ends the first month `service` is 200 or more.

### 4.5 Passengers and mail

Every `GEN_PERIOD = 300` ticks (ten times per economy month; town `id` at offset `(11 x id)
mod 300`), every completed house produces:

```
passengers: population * PAX_RATE  / 10   thousandths of a unit    PAX_RATE  = 600
mail:       population * MAIL_RATE / 10   thousandths of a unit    MAIL_RATE = 150
```

(the rates are per mille per person per economy month). The thousandths are added to the
house's remainder; whole units are taken out and offered to stations as in spec 06 4.4.
A house of 6 people offers a passenger roughly every three periods. A village of 250 people
generates 150 passengers and about 37 bags of mail a month.

Everything offered is added to the town's "generated" statistic; whatever a station takes
is added to "transported". During a recession both rates are multiplied by the tier's
recession factor (spec 09 4.8).

### 4.6 Wants

A town has up to two **wants**: a cargo and a monthly amount. They are the town's requests.

- A town gains its first want when its population first reaches `WANT1_POP = 300`, and its
  second at `WANT2_POP = 1,200`. The cargo is drawn from the cargoes flagged "town want" in
  content data for the era (M2: flour) that some industry on the map produces; a town
  never wants the same cargo twice.
- The amount is `population / WANT_DIV` per month, recomputed each January (flour: one
  tonne per 20 people).
- A want is **met** in a month when deliveries of that cargo credited to the town (spec 06
  4.2) reach the amount. Meeting it adds to `service` next month and to the council's
  opinion of each company that delivered at least a third of it.
- A town accepts a wanted cargo wherever its houses provide the acceptance points; the want
  itself adds no acceptance.

Wants appear in the town's panel and in the "next thing" list: "{Town} would like {n} t of
flour a month."

### 4.7 Statistics shown

Population, houses, passengers and mail generated and transported last month, the service
figure broken into its terms, each want with last month's delivery, and the growth of the
last twelve months. The inspector's sentence comes from 4.11.

### 4.8 The council

The council's **opinion** of a company is an integer 0 to 1,000, starting at
`OPINION_START`. Names for display: below 200 hostile, below 350 poor, below 500 wary,
below 650 content, below 850 pleased, otherwise delighted.

**Monthly**, with the town's other monthly work:

| Cause | Change |
|---|---|
| Each station of the company with a part inside `R` whose passenger or mail rating is 600 or more | +10, at most +30 |
| Each such station that neither loaded nor unloaded anything last month | -10, at most -30 |
| The company delivered at least a third of a want that was met | +15 per want |
| The company has no station in the town | 5 toward 500 |

**Deeds**, applied at once and scaled by the tier's sternness (4.10):

| Deed inside `R` | Change |
|---|---|
| Demolishing a house | -(20 + 2 x its population), at most -150 |
| Removing a town road tile | -15 |
| Clearing woods | -3 per density step per tile |
| Planting woods (a build action, ¤20 per density step) | +2 per density step per tile, only while the opinion is below 600 |
| Building a statue (4.9) | +100 once |
| Funding growth (4.9) | +40 |

Every change is logged with its cause; the last twelve entries are shown in the town panel.

**What it gates.** A command is refused with `council_refuses` when the company's opinion
is below the tier's threshold for the deed:

| Deed inside `R` | Threshold name |
|---|---|
| Building a new station, or adding a part that extends a station's catchment | `T_STATION` |
| Demolishing a house (the company also pays the house's price: ¤300 per person housed, at least ¤1,500) | `T_DEMOLISH` |
| Removing or rerouting a town road tile | `T_ROAD` |

Building track, signals and anything outside `R` needs no permission. Undoing a deed (spec
02) undoes its opinion change.

### 4.9 Town actions (M3)

| Action | Price | Effect |
|---|---|---|
| Fund new buildings | ¤6,000 + ¤30 per house | `service` +1000 for 3 economy months. |
| Advertise | ¤4,000 | Goodwill +60 on the ratings of the company's stations in the town (spec 06) for 6 economy months. |
| Statue | ¤25,000, once per town and company | Goodwill +40 permanently; opinion +100. |
| Plant a park (drag woods inside `R`) | per tile | Opinion, as above. |

### 4.10 Constants and difficulty

| | Sandbox | Cozy | Easy | Medium | Hard | Godlike |
|---|---|---|---|---|---|---|
| Plan label | always friendly | forgiving | forgiving | normal | strict | hostile |
| `OPINION_START` | 1000 | 700 | 600 | 500 | 450 | 400 |
| `T_STATION` | 0 | 100 | 150 | 250 | 350 | 450 |
| `T_DEMOLISH` | 0 | 250 | 300 | 400 | 500 | 600 |
| `T_ROAD` | 0 | 200 | 250 | 350 | 450 | 550 |
| Sternness (multiplies negative deeds) | 0 | 0.5 | 0.75 | 1 | 1.25 | 1.5 |
| `NATURAL` | 200 | 150 | 120 | 100 | 80 | 60 |
| Decline | off | off | off | on | on | on |

### 4.11 "Why?" sentences

| Code | Sentence | One-click fix |
|---|---|---|
| `unserved` | "Nobody carries {town}'s passengers. Towns grow when their people can travel." | "Build a station here" (station tool with the catchment shown over the centre). |
| `partly_served` | "Only {x} % of {town}'s passengers find a seat ({a} of {b} last month)." Then the weaker of: "Your stations reach {y} % of its houses" / "{Station}'s rating for passengers is {r} %". | "Show uncovered houses" (suggests a bus stop or second station) / opens the station's "Why?" (spec 06). |
| `want_unmet` | "{Town} asked for {n} t of {cargo} and received {m} t." | "Show who produces {cargo}". |
| `no_room` | "{Town} has nowhere to build: its streets are blocked by {water / steep ground / your track / the map edge} at {place}." | "Show the street plan"; where it helps, "Level this ground for the town (¤{n})". |
| `neglected` | "{Town} is losing people: it had a good service until {month} and has almost none now." | "Show the stations". |
| `growing` (not a problem) | "{Town} is adding about {n} houses a month." | |
| `council_refuses` | "{Town}'s council is {name} toward you ({o}); it needs to be {name} ({t}) to allow this." With the two largest recent causes from the log. | "What would help": lists serving its stations, meeting its want, planting a park (with price). |

## Night 5: towns and trees keep off track

A wide curve's track is a staircase of tile pieces, but the screen draws the arc and the trains run on the arc. The
arc wanders up to half a tile off the staircase, so it passes over tiles that hold no piece of it: a bend of 819 m
covers 152 tiles, 48 of them without a piece. Towns used to build on those tiles (they only kept off tiles with
track), so trains ran through houses.

- **The curve's tiles.** Every tile with any point within 2.5 m of the curve's line, from its first node to its
  last (straight in, the arc, straight out), belongs to the curve (`curve_cover`, kept in `Map::curve_cover_tiles`
  and rebuilt with the curve index). 2.5 m is half a carriage plus a margin. It is less than the 2.83 m from a
  diagonal piece to the tile across its corner, so where the line runs straight it claims only its own tiles.
  Only surface curves count; an elevated guideway keeps its own height rule.
- **Towns.** A tile under a curve is not land a town may build on: no new building, no renewal over it, no street
  laid or opened from the plan across it. Buildings beside it are fine, as beside any track.
- **Laying a curve.** A town building on a curve tile without a piece is bought with the rest when the player
  asks for buying, otherwise the plan is refused there ("object in the way"). Forest on those tiles is cleared in
  the plan, so an undo brings it back. Loose trees and bushes go when the curve is laid.
- **Old games.** On load, forest under a curve is cleared and a town building with a tile under a curve is
  removed as a bought one would be: its people leave the town and its tiles are freed. A building that a site is
  replacing is left to the site. This runs on every load and gives the same result each time; a game saved under
  the rule loads unchanged.
- **Trees beside new track (screen).** The core already cleared forest on every tile that gets track, and the
  screen grows no tree on a tile that is, or touches, track. Trees grown before the track was laid stayed until the
  camera went far away, because a wood chunk was only grown once. The wood chunks over changed tiles (and three
  tiles round them) are now grown again.
- **Not covered here.** Ordinary 45-degree kinks are not curves. On a tight S of two kinks about 11 m apart, a long
  carriage swings several metres off the centre line over the tiles beside the track. That is how the train in
  the note met the flats and houses. Those buildings stood before the track, which the drag laid through
  a gap in the town. That case belongs to the track drag and the train drawing.

## 5. Test cases

1. **Radius and zones.** 30 houses: `R` = 4 + 3 x 5 / 2 = 11 (integer arithmetic); a tile 2
   from the centre is centre zone, 5 is inner, 9 is outer, 12 is outside.
2. **Plan is fixed.** The plan lines of a town depend only on its seed and centre; two runs
   give the same lines; no command changes them.
3. **Budget.** Medium, 40 houses, all passengers and mail carried, no wants: `service` =
   900; `size_term` = 1000 + 250 x 6 = 2,500; budget gain = 600 x 2,500 / 1000 x 900 / 1000
   = 1,350 per month: 1 step the first month (350 left), 1 the second (700 left), 2 the
   third (50 left), averaging 1.35.
4. **Unserved.** The same town with no service: gain = 600 x 2.5 x 100 / 1000 = 150 per
   month: one house about every seven months.
5. **Compact growth.** From a fresh centre on open flat land, 200 growth steps produce a
   town in which every house touches a road, no house stands on a plan tile, and at least
   90 % of the houses are within `R` at the time they were built.
6. **Determinism of the draw.** With the same seed the 200 steps place the same houses in
   the same order.
7. **Blocked.** A town enclosed by the player's track on all sides, with all plots used,
   reports `no_room` and its budget keeps accumulating without building.
8. **Generation.** A house of 6 people produces exactly 36 passengers and 9 bags of mail
   over 100 periods. A town of 250 people in completed houses generates 150 passengers in
   an economy month.
9. **Share.** Half the town's houses are in the catchment of a station rated 800 for
   passengers, the rest uncovered: transported is 40 % of generated; `service` gains 240
   from passengers.
10. **Want.** Population 300 on 1 January: flour want of 15 t a month. 14 t delivered: not
    met. 15 t: met; next month's `service` includes +150; the delivering company's opinion
    rises 15.
11. **Renewal.** In 1960 a house type whose last year is 1940 is outdated; the town of 250
    houses replaces at most 3 such houses that month, oldest first.
12. **Decline.** Medium: a town served at 900 for a year, then with every station removed,
    starts losing one house a month from the seventh month and stops at 80 % of its peak.
    The same on Easy never loses a house.
13. **Demolition gate.** Medium, opinion 380: demolishing a house is refused with
    `council_refuses` (needs 400). Opinion 420: allowed; a cottage of 6 people costs ¤1,800
    and the opinion falls 32 to 388.
14. **Undo restores opinion.** Undoing that demolition restores the house and the opinion
    of 420.
15. **Monthly opinion.** A company with four well-rated stations in a town gains 30 a
    month, not 40.
16. **Sternness.** The same demolition on Cozy costs 16 opinion; on Godlike 48.

## 6. Open questions

1. **The street plan is a grid.** Irregular block sizes soften it, but a European market
   town is not a grid. The M1 village is hand-built; whether procedurally grown towns look
   good enough is a look question for M2. Curved or diagonal streets would need diagonal
   road pieces (spec 14 has none).
2. **Passengers have no destination**, so "share carried" is the only measure of service.
   If cargo destinations come (spec 06, question 1) growth should look at where people
   wanted to go.
3. **Growth numbers** (`GROW_UNIT`, the size term) decide how fast the world changes within
   a session. They need a 50-year balance run and the player's eye: is a town doubling in half
   an hour of play exciting or silly?
4. **Bribes and hostile actions** are left out. They belong to competitive play (M5 and
   M7) if anywhere.
5. **Town founding by the player** and new towns appearing over time are not specified.
6. **Buying houses** costs money and opinion. Should Cozy allow it at all without the
   council? Currently yes, above a low threshold.
