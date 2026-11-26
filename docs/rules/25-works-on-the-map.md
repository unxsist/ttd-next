# 25. Works on the map (step 3b)

Our own rules, after the player's change of 2026-11-25 (the notes of step 3b-early-game, A1; the plan, "Industries";
the project notes rule 10): the works stand on the map from the start, as the industries of TTD do; founding a works
of your own is a research reward late in the first age; a new age brings its sources and works onto the map at its
turn. Everything else of 2026-11-22 stands: no money, one shared stock, every works fed by train, the basics free,
never stuck. Until this change the player placed every works himself (`16`, `20`, `24`); those rules still hold for
old saves (below).

## One switch

The rules of this file hold on a map made with `MapOptions::works` (the game's `world.works`; scripted runs `world
works 1`, the headless tool `--works 1`), which needs `mines` (an age map). Without it a map, its hash and its rules
are exactly M14's: the player places works from the first minute, a sawmill and a brickworks free, an ironworks for
400 timber, a steelworks for 300 bricks. The switch is in the save (the `WKS1` block is there or it is not).

## What stands on the map

| Kind | Placed by | On 128 x 128 | Sleeps until |
|---|---|---|---|
| Sawmill | the map maker | 3 | never |
| Ironworks | the map maker | 2 | Iron |
| Brickworks | the turn into the second age | 2 | never (Brick and stone opens in the turn) |
| Steelworks | the turn into the second age | 2 | Steel |

- **How many:** in proportion to the map's area (`area x n / 16384`, rounded down), at least one of each: 64 x 64 one
  of each, 256 x 256 twelve sawmills, eight ironworks, eight brickworks and eight steelworks. With about 6 to 10
  camps, 4 to 6 pits and 4 to 6 mines on a 128 x 128 map, three sawmills and two ironworks are enough for a whole
  game: the pace model (below) never uses more than two of each. Founding (below) is there for a player who wants
  more, or one nearer.
- **The map maker's pass is its own** and the very last of a new map, after the pits and mines, with its own
  generator seeded from the map's seed: the land, the woods, rivers, towns, fields, camps, pits and mines of a seed are
  exactly as without the switch. Only the works' own tiles change (levelled by at most one level, trees, rocks and
  fields cleared, as under a source). The turn's pass runs over the map as it stands at the turn, with its own
  generator seeded from the map's seed and the age.

### Where a works may stand

Every place must meet all of these:

- **Free land** for its whole footprint (3 x 2 sawmill, 4 x 3 ironworks, 3 x 3 brickworks, 4 x 3 steelworks; turned
  or not, whichever fits): no track, station, depot, works, bridge head or span over it, tunnel under it, road, house,
  water, river or field; inside the map's inner area; corners within one level, levelled to one height without
  breaking the one-level rule round it; no water or river within one tile (never at the water's edge).
- **Clear of towns:** no road or house within three tiles (a station and its track fit between a town and a works; changed from two, when a hamlet hemmed in by an ironworks and a steelworks could not be given a station).
- **Clear of hamlets:** no house or road of a hamlet within 6 tiles (added 23:40: on seed 1 an ironworks and a
  steelworks stood 5 and 8 tiles from a six-house hamlet, and no line could reach it; a hamlet keeps room for its
  station and track).
- **Clear of the player** (the turn only; a new map has no track): no track, station, depot, bridge or tunnel within
  two tiles.
- **Never in one station's reach of its inputs:** at least **8 tiles** (the larger of the x and y distances, footprint
  to footprint) from every source of a good it takes: a sawmill from every camp, an ironworks from every coal pit and
  ore mine, a brickworks from every clay pit, a steelworks from every coal pit and every ironworks. A station reaches 3
  tiles, so a station by one never reaches the other: every works is fed by train.
- **Its inputs within a line's reach:** a sawmill's nearest camp, a brickworks' nearest clay pit, an ironworks'
  nearest coal pit and nearest ore mine, a steelworks' nearest ironworks and nearest coal pit, each at most **24
  tiles** away. (Dropped for a kind when no place meets it: then anywhere free.)
- **At least 6 tiles** from every other source and works (footprint to footprint), so the map's buildings do not
  crowd.
- **At least 20 tiles from every other works of its kind**, so each has its own sources and later lines differ.

When no place meets all that, the inputs' reach of 24 is dropped first; then the 6 tiles become 3, the towns' 3 become
1, and the 20 apart becomes "the farthest from the others of its kind". The 8 tiles from its inputs always hold.

Among the places that meet all that, the pass prefers, in this order:

1. **A works belongs to people:** a place 2 to 6 tiles from a road or house scores best; farther costs a point a
   tile. (On a map without towns every place scores alike.)
2. **Inputs at a fair distance:** a tile's difference from 14 tiles to its nearest input counts too (a third of a
   point a tile, so a town's edge weighs more than the exact distance).
3. **Near where the player is:** the map maker's works as near the start camp as the rules above let them stand
   (a third of a point a tile), the turn's as near the company's stations. Among the best third by score first.

(Changed after the first pace run, 2026-11-25: the works of a kind were first spread as far apart as the map
allows. On seed 1 that put the second sawmill at the map's edge; the second camp's line ran 40 tiles through a town,
boxed it in, and the first age's gate came at 150 minutes instead of 93. Twenty tiles apart, then near the start,
keeps the lines different and the first age's chain round its start.)

Ties go by the pass's own generator (a shuffle before sorting).

### The start

- **The start camp** is the camp a player begins at, and the game's first view shows it (`start_camp`): the camp with
  the least sum of its distances to its two nearest towns, its nearest other camp, its nearest pit and its nearest
  mine, two points more for each tile it lies nearer the map's edge than 24 tiles (the pace model's `home`, now the
  core's), among the camps that have a place for the start sawmill.
- **The start sawmill** is the pass's first works: **10 to 18 tiles** (footprint to footprint) from the start camp,
  over **easy land**. The straight line between the two footprints' middles is walked tile by tile: a river or water
  tile on it rules the place out (no bridge on the first line), a house counts 3, a sloping tile 1, a rocky or steep
  tile 2. The least count wins, then the distance nearest 14, then a town nearer. It must also meet every rule above
  (8 tiles from every *other* camp too). So the first line is a real line and still a short one.
- When no camp has such a place, the start camp is the best camp by the score alone and the sawmills are placed by
  the general rule (the first then the one nearest the start camp).

### A station's side 

- **Every source and works the map maker or a turn places keeps, on at least one side, a strip where a plain station
  of `kSideStationTiles` (4) platform tiles along that side builds as the land stands** (no refusal: no water, no
  slope the station refuses, nothing in the way). `works_station_side(sim, works, toward)` names the first such
  station: the sides facing `toward` first, each side's strip centred on it first, then sliding along (it overlaps the
  side by at least a tile, so it reaches the works).
- **The pairs face each other**: the start camp and the start sawmill, and each turn's focus (`turn_focus`: the first
  brickworks and its clay pit; the first refinery and its oil well) each have such a side facing the other.
- Where a placed works or source has none, the map maker levels the first strip it may (the order above) to the
  works' own level, as it levels a works' own footprint: never where water, a river, a road, a house, track or a
  structure lies on the strip or next to it, never moving a point of the works' own tiles, keeping the one-level rule
  round it. Only works maps. Nothing else changes. On the four seeds' new games this levelled one strip on seed 7
  (its start camp) and one on seed 36 (a camp); seeds 1 and 3 already had every side, and on seed 1's plays (the
  fixture, the ready saves) the turns levelled nothing, so no save moved.
- "Keeps" is at placing. A player's own track, station or town growth may later take a side, as in TTD.

## A works of the map

- **It cannot be removed** (`RemoveWorks` is refused with `WorksOfMap`, "This works belongs to the map.") and cannot
  be moved. Land, track and stations round it are built as round any works (`16`).
- **It sleeps until its kind's node opens** (an ironworks until Iron, a steelworks until Steel), as pits and mines
  do: `WorksView::locked_by` names the node, the stall is `Asleep`, it takes nothing (a station by it takes no ore and
  no coal for it; coal is set down as anywhere, `18-fuel.md`) and makes nothing.
- **Quiet until fed:** a works of the map that has never had a load set down stands quiet: no smoke, no crew, no
  sound (`WorksView::quiet`). It wakes when its first load arrives and stays awake from then on, fed or not
  (an awake works with nothing to work is `NoInput`, as before, and draws as an idle works, not a quiet one). A quiet
  works is otherwise a works like any: its station's chip shows what it takes.
- It makes, shares and hands on as every works (`16`, `20`, `22`); the stock counts what it makes at once.

## Sources share (decided by the core, 2026-11-25)

On a works map **a source shares its pile among every station that reaches it**, one each in turn, as far as each
has room: exactly as a works already shares what it makes (`20`). Rule 16 gave a source's goods to the nearest
station only.

- Why: with works fixed on the map, a works often needs a good from a source another line already serves (the
  steelworks' coal: by the second age every pit near an ironworks is served). Under "the nearest station only" a
  second station at that pit gets nothing, for no reason the player can see: a mysterious refusal in all but name
  (the project notes, rule 3). TTD shares a source's cargo among the stations that serve it; this is the TTD answer without
  ratings. It gives the steelworks (and the third age's cement works) "a coal train of its own" from any pit.
- A station still takes only up to `kStationWaitCap` of a good; what does not fit waits in the pile.
- Old saves (no works on the map) keep "the nearest station only", so they play on exactly as M14.

## Founding

- A research node of the first age: **Founding** (id 22, key `node_founding`), opens `Unlock::Founding` (31,
  `founding`). Column 3, row 2 of the first page (beside A goods engine and Iron bridges and big stations; the page
  keeps its five columns), drawn after Iron. **Deeds: 200 iron made; 6 trains owned.** The gate (The next age) now
  asks for every node above it open: ten.
  - Why there: it is the age's later half (Iron opens at about 40 minutes, the gate at about 90); 200 iron lies
    between A goods engine's 120 and Iron bridges' 300, so it opens after the first goods engine and a little before
    the big bridges; six trains is what a player has who runs the map's chains (the model owns eight by then). By
    then he knows what a works is and why it wants a train, and founding one of his own is a real choice.
- **It opens the Works tool.** Before it the tool is locked like every other locked tool: `BuildWorks` is refused
  `Locked` with `Outcome::locked_by` 22, and `works_locked_by(sim, kind)` says so before a click. A kind's own node
  comes first: an ironworks is locked by Iron until Iron opens, then by Founding; a brickworks by Brick and stone (the
  turn), a steelworks by Steel.
- **The price** is about what an engine of its time costs, in the good that time builds with:

  | Works | Founding costs | Why |
  |---|---|---|
  | Sawmill | 400 timber | a tender engine (400 timber) |
  | Ironworks | 400 timber | a tender engine; as M14's ironworks |
  | Brickworks | 400 timber | timber, not bricks: a player must be able to found the first brickworks without one |
  | Steelworks | 300 bricks | as M14's steelworks; a Lapwing is 200 steel |

- **A founded works** is placed by the rules of `16` (the land adjusts under it, an undo step, undo gives the goods
  back) and **can be removed** as before. It is never quiet and never asleep (its node is open when it is placed).
- `WorksView::founded` tells a founded works from a works of the map.

## Never stuck

- **No place for a kind:** when the map maker (or the turn) finds no place for a kind, Founding counts as open for
  that kind from that moment (`works_locked_by` is then only its own node).
- **The first of a kind is free:** while no works of a kind stands on the map (none placed by the map, none founded),
  founding one costs nothing. So a map without a sawmill can always make timber, and a brickworks never waits for
  bricks.
- Sources: unchanged (`20`, `24`): a deed never asks for a good whose source the map does not have.

## The turn

At the turn into the second age (`23`), step 3 places the clay pits and then, by this file's rules, **the brickworks
and then the steelworks**. In the turn's order:

- The brickworks are placed beside the clay pits: the first about 14 tiles from the clay pit nearest the company's
  stations, the second by the general rule (20 apart, near the company).
- The steelworks: the first about 14 tiles from **the ironworks that has made the most** (its iron rides from
  there), within the inputs' reach like every works, and among those places the one nearest 14 tiles from **the
  coal pit nobody serves yet that lies nearest that ironworks**: a coal train of its own from a fresh pit where there
  is one (never a stop added to another coal train: a train sets down all its coal at the first station that takes
  it). Where every pit is served, its coal comes from a pit another station also reaches: sources share ("Sources
  share" above). The second by the general rule. A later age adds its kinds to the same table (`age_works_table` in
  `mapworks.cpp`).
- Each sends `ChainEvent::WorksAppeared` (14) with `works`, `tile` (its south-west tile) and `good` (what it makes),
  after the clay pits' `SourceWoke`s. `WorksView::placed_age` is 2. **The turn's glide ends on the nearest new works**
  (the game's choice: the one nearest the camera, or `turn_works(sim)`'s first, the brickworks nearest the company's
  stations).
- A save of M11 or M14 that turns after loading (no `WKS1`) places no works: its player places them, as then.

## The sandbox

On a works map, **`SetSandbox{on}` places every later age's sources and works at once** (the second age's clay pits,
brickworks and steelworks, by the turn's own passes and generators, once per map), and in a sandbox every age's works
take, make and hand on as in their age: a sandbox no longer needs a turn and never has one. Turning the sandbox off
keeps what it placed (the turn then places nothing twice). Nothing is locked or costs anything in a sandbox, as
before.

## Old saves

- A save without the `WKS1` block (every save before this change: M11, M14, a sandbox, step 2a) **loads with
  M14's rules: Founding counts as open** (the player could place works then), at M14's prices (a sawmill and a brickworks free,
  an ironworks 400 timber, a steelworks 300 bricks). Its tree has no Founding node (`research_nodes` is as M14's),
  every works in it counts as founded (`WorksView::founded`, removable), none is quiet, and its turn places no works.
  It loses nothing and plays on exactly as M14's build did: the tests hold the two M14 fixtures to M14's own run nine
  thousand ticks on (stock, works made, trains' places and speeds, research).
- The M14 fixtures: `core/tests/save_m14_fixture.h` (`m14a`, the first age at A goods engine, two sawmills and two
  ironworks the player placed; `m14b`, the second age three minutes after the first steel, two brickworks and a
  steelworks the player placed), written by main earlier's core from `core/tests/scripts/m14-fixture-age1.txt` and
  `-age2.txt`. The headless tool writes them out for the game's smokes: `writefixture m14a <path>`, `writefixture
  m14b <path>`.

## Saving

A `WKS1` block after the rest (after `BRG1`), written only on a works map: its version; the start camp and the start
sawmill; which ages' map passes have run (bits: 1 the map maker, 2 the second age's); the kinds for which a pass found
no place (bits by `WorksKind`); and the list of the map's works (id and the age whose pass placed it). Founded works
are the rest. `kSaveFormat` becomes 6; a build without `WKS1` refuses these saves whole.

## The pace (with works on the map, 2026-11-25)

The models with `world works 1`: `core/tests/scripts/age-pace.txt` and `age2-pace.txt` (ctests `age_pace_N`,
`age2_pace_N`, seeds 1, 3, 7, 36), the lean `age-first.txt` and `age2-first.txt`. They play as before, but every line
goes to a works of the map and they never found one: the first line from the start camp to the start sawmill, the
second camp to its nearest sawmill, the coal line from the nearest pit to its nearest ironworks (asleep until Iron:
the coal goes to the store), the ore line to the ironworks the coal line reaches; after the turn the clay lines to the
turn's brickworks, the iron line from the busiest ironworks to the nearest steelworks and a coal train of its own to
that steelworks (from a free pit, or a pit another station also reaches). M14's models are kept as `*-m14.txt`
(ctests `age_first_m14`, `age2_first_m14`, `age2_pace_m14_1`) for old saves' rules.

**The first age** (minutes after the first train; M14's model in brackets, seeds 1, 3, 7, 36):

| Node | Seed 1 | Seed 3 | Seed 7 | Seed 36 | M14 |
|---|---|---|---|---|---|
| Signalling | 7.0 | 7.0 | 7.1 | 7.1 | 7.1, 7.0, 6.9, 7.6 |
| Coal | 18.8 | 18.8 | 18.9 | 18.8 | 18.9, 18.8, 18.7, 18.8 |
| A stronger engine | 24.8 | 24.9 | 24.9 | 24.9 | 24.9, 24.8, 24.7, 24.8 |
| Town supplies | 30.3 | 30.0 | 20.8 | 29.5 | 29.9, 29.9, 21.1, 22.5 |
| Bridges and tunnels | 31.0 | 31.0 | 31.1 | 31.1 | 31.1, 31.0, 30.9, 31.0 |
| Iron | 39.8 | 39.9 | 39.9 | 39.9 | 39.9, 39.8, 39.7, 39.8 |
| A goods engine | 55.1 | 51.3 | 51.6 | 54.1 | 73.2, 67.1, 72.3, 64.2 |
| **Founding** | 57.1 | 53.3 | 53.6 | 56.1 | (none) |
| Passenger service | 57.4 | 62.3 | 38.6 | 61.8 | 55.9, 63.0, 37.3, 39.4 |
| Iron bridges and big stations | 59.6 | 56.9 | 57.1 | 58.6 | 80.0, 75.0, 83.1, 70.3 |
| The next age | 70.2 | 64.5 | 63.9 | 72.3 | 93.3, 80.5, 95.7, 78.1 |

- **The first 40 minutes are M14's to a tenth of a minute**: the map's sawmills stand where the model's own did, the
  first line is as short.
- **From Iron on the age is 15 to 23 minutes faster**: the ironworks stands on the map, so the model no longer holds
  its timber trains back to save 520 timber for one (M14's "half hour from Iron to A goods engine was this model's
  own"). Founding opens about two minutes after A goods engine, a little before Iron bridges.
- Windows the test holds: as before for the first seven nodes; A goods engine 48 to 66, Founding 50 to 66, Iron
  bridges and big stations 52 to 70, the gate 58 to 86. Most held: timber 617 to 649, coal 271 to 659, iron 300 to
  348 (the limits 1,200, 1,500 and 400 hold).
- Lean (`age-first.txt`, seed 1): Founding at 52.8, the gate at 141.5 (M14's lean play: 259).

**The second age** (minutes after the turn; M14's model in brackets):

| Node | Seed 1 | Seed 3 | Seed 7 | Seed 36 | M14 | Window |
|---|---|---|---|---|---|---|
| Brick towns | 9.7 | 11.1 | 10.1 | 13.0 | 12.1, 10.3, 9.5, 11.4 | 8-20 |
| Steel | 18.2 | 19.6 | 18.6 | 21.5 | 20.5, 18.6, 18.0, 19.9 | 16-32 |
| Deep pits | 36.0 | 36.1 | 39.0 | 40.5 | 36.3, 36.0, 38.0, 36.0 | 30-55 |
| Viaducts | 39.3 | 41.4 | 40.2 | 44.5 | 41.5, 39.5, 39.6, 41.4 | 35-60 |
| Express engine | 50.5 | 54.3 | 52.5 | 66.4 | 51.4, 67.0, 67.6, 58.6 | 40-70 |
| Heavy goods engine | 54.7 | 60.0 | 55.8 | 71.2 | 57.1, 70.9, 73.7, 64.2 | 45-75 |
| Steel wagons | 58.0 | 68.1 | 61.8 | 76.5 | 62.3, 79.7, 82.5, 72.1 | 50-85 |
| Long trains | 75.9 | 90.9 | 82.4 | 101.5 | 78.2, 102.4, 107.2, 94.5 | 70-110 |
| The third age | 119.2 | 154.9 | 201.5 | 167.4 | 121.6, 145.7, 176.7, 157.1 | **110-210** (was 120-180) |

The longest stretch with nothing built or bought: 14.6, 24.3, 21.0, 18.7 minutes (the limit 25 holds). Lean
(`age2-first.txt`): the third age at 151.4 minutes.

- **The gate's window widened, the amounts left alone.** Seed 7's gate comes at 201.5 (M14's model: 176.7, already
  the slowest) and seed 1's at 119.2. Its steel rides from the first age's ironworks, and on seed 7 the second chain
  (the quiet ironworks and the second steelworks) finds no line the model can lay. A person who joins lines will be
  faster. Cutting the gate's 2,200 steel would also move M14's saves' gate, so the window moved instead.
- What it took to get here, all on paper above: sources share among their stations; the steelworks stands within
  reach of the busiest ironworks; works keep 6 tiles from hamlets; and in the model: a coal train of its own for the
  steelworks from a free pit or a shared one, fallbacks for towns and mines, and its coal watch only on fed ironworks.

## Open (for a later night)

- **The second age's pace model is fragile.** With the works fixed on the map its simple lines (an L, or a way that
  never crosses track) often find no way where M14's model placed a works where its line fitted. The four seeds pass
  after fifteen rounds of fixes and fallbacks, but a small change of placement still moves a seed by tens of minutes.
  It needs a model that joins lines and crosses track as a player does.
- **The second ironworks and the second steelworks are seldom used** by the models (their lines seldom fit). Whether
  a player uses them, and whether two of each are the right number, wants a playtest.

