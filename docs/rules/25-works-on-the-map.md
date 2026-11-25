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

## The pace (with works on the map)

To be filled in from the models (`age-pace.txt`, `age2-pace.txt`, `age-first.txt`, `age2-first.txt` with `world works
1`): see the table below once measured. The rule for the model's play: it builds its first line from the start camp
to the start sawmill, its second camp to the nearest sawmill, its coal line from the pit nearest the start to the
nearest ironworks, its ore line from the mine nearest that ironworks; after the turn it uses the turn's brickworks and
steelworks. It never founds a works. If the first age is more than a few minutes slower than M14's, the placement's
distances change (the start sawmill's 10 to 18, the inputs' 24), never the deeds.
