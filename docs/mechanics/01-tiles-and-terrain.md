# 01. Tiles and terrain

Status: draft 1, ready to implement for M2. Conventions (units, names, money) are in
`README.md` in this folder.

## 1. Purpose

The ground the whole game stands on: a grid of tiles with a height at every corner, water, and
the rules for what may be built on which ground and what it costs to reshape it. For the player
it is the puzzle board (hills and rivers are why a route is interesting) and the scenery. It
serves **building networks** first, and **watching it run** second, because terrain is what
makes a line climb, curve, bridge and tunnel.

## 2. How OpenTTD does it

Sources read: `src/map.cpp`, `src/tile_map.h`, `src/slope_type.h`, `src/slope_func.h`,
`src/landscape.cpp` (`ApplyFoundationToSlope`, `GetFoundationSlope`, `CmdLandscapeClear`,
`CmdClearArea`, `RunTileLoop`), `src/terraform_cmd.cpp` (`TerraformTileHeight`,
`CmdTerraformLand`, `CmdLevelLand`), `src/rail_cmd.cpp` (`GetRailFoundation`, `CheckRailSlope`,
`TestAutoslopeOnRailTile`), `src/clear_cmd.cpp` (`ClearTile_Clear`), `src/water_cmd.cpp`
(`TileLoop_Water`, `DoFloodTile`, `DoDryUp`), `docs/landscape.html`.

**The grid.** The map is a rectangle of square tiles, each side a power of two (64 to 4096).
Every tile stores one height: the height of its northern corner. The other three corners are
the northern corners of the neighbouring tiles, so heights really live on the grid points and a
tile's shape is derived from four of them. Heights are small integers (the ceiling is a
setting). Each tile has exactly one type (bare land, railway, road, house, trees, station,
water, industry, tunnel or bridge end, object, or the "void" border) and a handful of packed
bytes whose meaning depends on the type. A tile cannot be two things at once, apart from a few
hard-coded combinations (road with rail as a level crossing, road with tram).

**Slopes.** The generator and the terraform command keep one invariant: two grid points joined
by a tile edge differ by at most one level. A tile is therefore flat, has one, two or three
corners raised by one level, or is "steep": three corners raised and the one opposite the
lowest raised by two. That gives 19 legal shapes: flat, four with one corner up, four with two
adjacent corners up (a plain incline), two with opposite corners up (a saddle), four with three
corners up, four steep. Everything else in the game asks "which of the 19 is this tile" and
looks the answer up in small tables.

**Foundations.** Nothing is ever built on a tilted surface except a straight track or road
running straight up an incline. For everything else the game inserts a foundation: a wedge
that raises the build surface to the tile's highest corner ("levelled"), or to an incline along
one axis, or, for single diagonal rail pieces, levels only the half of the tile the track uses.
Steep tiles get special cases. Which foundation is needed is a pure function of slope shape
and the set of track pieces (`GetRailFoundation`); some combinations are impossible and give
the error "land sloped in wrong direction". A foundation costs one flat fee however much
earth it implies. A setting can forbid building on slopes altogether (the original game's
behaviour). The foundation is never stored; it is recomputed from shape and contents whenever
needed, which is why changing either can silently change it.

**Terraforming.** The basic command raises or lowers chosen corners of one tile by one level.
For each corner moved, any neighbouring grid point now more than one level away is dragged
along by the minimum needed, recursively, so raising one point on a plain builds a pyramid and
one command can move many points. The command first works on a scratch copy of the heights,
then asks every affected tile's type whether it accepts its new shape. Bare land always does.
Rail, road, houses, stations and industry tiles accept only with the "autoslope" setting on,
and only if the surface their contents stand on does not move, in other words if the change
can be absorbed by adding or changing a foundation. Land cannot be raised into a bridge deck,
cannot be lowered so far that a bridge becomes taller than the height limit, and cannot be
dug into a tunnel. The price is one fee per grid point moved, plus what each affected tile
charges for clearing or for a new foundation. Height cannot go below zero or above the
ceiling.

"Level land" is a drag over a rectangle (or a diagonal one): the height of the tile where the
drag started is the target, and the command walks every tile, raising or lowering its northern
point one step at a time with the basic command. It pays as it goes and stops when money runs
out, leaving a half-finished job.

Each company has a terraform budget and a clearing budget that refill a little each tick and
cap at a burst size. They exist so that one player in multiplayer cannot flatten the map in a
second. The cost estimate for large jobs is known to be inaccurate, and says so in a comment.

**Clearing.** "Clear tile" asks the tile's type to remove its contents and returns the price.
Bare land costs by ground cover: nothing for bare earth, a little for grass, more for rough
ground, more for rocks and farm fields, a surcharge under snow. Trees are their own tile type
with a price per tree, and felling them lowers the local council's opinion. Clearing a house
or road has its own rules (spec 08).

**Water.** Sea level is height zero. A flat tile at height zero that is water is sea; a sloped
tile with its low edge at zero next to sea is coast. Water tiles have a class: sea, canal or
river. Sea is alive: the periodic tile update lets every sea or coast tile try to flood its
eight neighbours. A neighbour floods if its lowest point is at sea level and its slope faces
the water; a flat one becomes sea, a sloped one becomes coast. Flooding destroys whatever was
there, including track, and wrecks any vehicle on it. A coast tile with no flooding neighbour
dries out again. Canals and rivers never flood and can sit at any height; rivers may run down
inclines, canals need locks. Lowering land to sea level near the sea is therefore both how
players dig harbours and how they lose a main line by accident.

**The tile loop.** One counter walks all tiles in a fixed pseudo-random order so that every
tile is visited once every 256 ticks. Each visit runs the type's periodic routine: grass grows,
snow settles by altitude, sea floods, houses and industry tiles run their own small steps.

**Edges.** The outer ring is "void" (older maps) or the edge is free-form and can be land or
water. Nothing can be built or terraformed on the outermost tiles.

**Quirks worth knowing.**

- No undo. A mis-click with the lower-land tool next to the sea costs a railway.
- The 19 shapes and their lookup tables leak everywhere. "Why can't I build this piece here"
  is answered only by "land sloped in wrong direction".
- A foundation costs the same for a 1-level wedge under a single track as it would under
  anything else; price does not follow the work.
- Diagonal track cannot climb. A line running diagonally across a hillside needs a staircase
  of levelled tiles.
- Level land takes its target from where the drag starts, which newcomers discover by
  accidentally raising a valley.
- The one-level rule makes every hill a regular pyramid and every cutting as wide as it is
  deep. Terrain looks terraced because it is.

## 3. What we keep, what we change, and why

| Keep | Why |
|---|---|
| Heights on grid points, tile shape derived from four of them | Simple, deterministic, and the junction puzzle depends on a readable grid (plan: "tile-grid logic"). |
| A limit on how steep natural ground can be, with terraforming dragging neighbours along | Sculpting stays local and predictable. |
| Build surfaces are flat, or a straight incline along an axis | Keeps junctions, stations and buildings simple. |
| Terraform priced per point moved, clearing priced by ground cover | The player can read a cost off the work. |

| Change | Why |
|---|---|
| A height level is 1 m, not about half a tile. Edge neighbours may differ by up to 4 levels. | The fixed frame (8 m tiles, 1 m levels). Fine levels are what let the renderer draw eased slopes instead of terraces. Keeping the same maximum steepness as OpenTTD (a 1-in-2 hillside) needs 4 levels per tile. |
| Foundations become a stored **formation**: a per-tile build level that may sit above or below the natural ground within limits, drawn as an embankment, cutting or retaining wall, priced by volume. | With 1 m levels almost every natural tile is slightly sloped. Asking the player to level each one by hand would kill the building hook. A stored level also removes the 19-shape tables: rules become arithmetic on four numbers, and "Why?" can say "the ground is 5 m below the track here". |
| Out-of-reach ground becomes a bridge or a tunnel tile on its own layer, by rule | The plan asks for "proper bridges". The drag tool (spec 02) picks earthworks, bridge or tunnel per tile from the same numbers. |
| Water does not creep. A tile is water because of its water level field; terraforming that would make water or drown a structure shows it in the preview or is refused. | Flood-destroys-railway is a famous accident, not a design, and it is the opposite of Cozy. Also removes a per-tile periodic process. |
| No global tile loop in the simulation | On 2048 x 2048 it is four million visits per cycle for mostly cosmetic effects. Grass, snow and tree growth are presentation. Towns and industries update their own tiles. |
| No per-company terraform budget in single player | It is a multiplayer anti-grief device. Spec 13 covers rate limits for multiplayer. |
| Level-area takes its target from the drag start but shows it as a ghost plane with the cost before release | Same muscle memory for the benchmark player, without the surprise. |
| Undo | Plan decision. Specified in spec 02 (it applies to every build command). |

## 4. Our design

### 4.1 Grid and names

- The map is `W` x `H` tiles, each side 64 to 2048 (M2: 256 x 256). Tile `(x, y)`: `x` grows
  east, `y` grows north (matches `docs/m1-diorama.md`). A tile is 8,000 mm square.
- **Vertices** are the grid points, `(W+1)` x `(H+1)` of them. Tile `(x, y)` has corners
  SW `(x, y)`, SE `(x+1, y)`, NE `(x+1, y+1)`, NW `(x, y+1)`.
- Each tile has four **edges** (N, E, S, W). The midpoint of an edge is a **node**: track and
  road connect from tile to tile only through nodes (spec 02).
- A vertex has a **height** `h`: an integer number of levels, 0 to 255. One level is
  1,000 mm.

The simulation never samples the ground inside a tile. It only reads vertex heights. How the
surface is triangulated and smoothed between vertices is the renderer's business.

### 4.2 Natural ground

Invariant **G1**: two vertices joined by a tile edge differ by at most `SLOPE_MAX = 4` levels.
World generation and every terraform command preserve it.

Derived per tile, from its four vertex heights:

- `lo`, `hi`: lowest and highest vertex. `relief = hi - lo` (0 to 8).
- Relief class, used by the slope overlay and by "Why?" text: **flat** (0), **gentle** (1 to
  2), **steep** (3 to 5), **cliff** (6 to 8).

Each tile also carries:

| Field | Values | Meaning |
|---|---|---|
| `cover` | open, rock, woods 1 to 3, farmland | What must be cleared to build. Woods density also drives the renderer's trees. Farmland belongs to a farm (spec 09). |
| `owner` | none, a town, a company | Who may change what stands here. |
| `water` | none, or a surface level | See 4.5. |
| `formation` | none, flat at `L`, inclined (direction, low level `L`) | See 4.3. |
| `surface content` | empty, track, road, track and road (level crossing), a building tile, an object | Defined by the specs that own each. |
| `deck` | none, or a bridge layer | See 4.4. |
| `bore` | none, or a tunnel layer | See 4.4. |

This is the logical content, not a memory layout.

### 4.3 The formation

Anything built on the surface stands on the tile's **formation**: the prepared build surface.
It replaces OpenTTD's foundation.

- A **flat** formation has one level `L`. Its height at all four vertices and all four nodes
  is `L`.
- An **inclined** formation rises exactly one level across the tile along one axis. It has a
  direction (toward N, E, S or W) and a low level `L`. Its height is `L` at the two vertices
  and the node of the low edge and `L + 1` at the two vertices and the node of the high edge.
- A tile has at most one formation. Everything on the tile's surface shares it.
- Only a tile whose whole surface content is **one straight track piece or one straight road
  piece along the incline** may have an inclined formation. Junctions, diagonal pieces,
  crossings, stations, depots and buildings need a flat one.

Let `d(v) = formation height at v - h(v)` for each of the four vertices: positive is fill,
negative is cut. A formation is legal as **ground** when, for all four vertices,

```
-CUT_MAX <= d(v) <= FILL_MAX        CUT_MAX = 6, FILL_MAX = 3
```

and the water rule in 4.5 holds. The numbers: up to 3 m of embankment or retaining wall reads
as earthworks; beyond that a viaduct looks right and lets things pass beneath. A cutting can be
6 m deep because at 7 m there is room for a tunnel roof, so there is no depth at which neither
a cutting nor a tunnel is allowed.

The **earthworks volume** of a formation is `E = sum over the four vertices of |d(v)|`, in
corner-levels (one corner-level is a quarter tile, 16 m2, moved by 1 m). It is priced at
`EARTH_UNIT` per corner-level and charged once, when the formation is created. A formation is
set once and lives until the tile's surface is empty again. Removing the last content removes
the formation; the natural vertices were never touched, so the land is simply back.

Adjacent tiles do not have to agree. Where two formations meet at different heights, or a
formation meets natural ground, the renderer draws a bank or a wall. Track connects across an
edge only when both sides have the same height at the shared node (spec 02).

Who chooses `L`:

- Track and road: the build command names the level for every tile. The drag tool computes a
  good profile and shows it (spec 02).
- Buildings placed by the player (stations, depots): flat at the level the tool proposes,
  default the level of the track they attach to, else `hi`.
- Houses and industries placed by the world: flat at `L = hi` (pure fill), and only where
  `relief <= max_relief` of that building (content data; houses 2, industry tiles 2). Towns
  and industries never cut.

### 4.4 Out of reach: decks and bores

When the level a route needs is out of the ground's reach, the tile carries the route on a
second layer.

**Deck (bridge or viaduct).** A deck tile carries one straight piece of track or road along an
axis, at a deck level, flat or inclined by one level like a formation. It is legal when:

- for all four vertices `d(v) >= 1` (the ground stays below the deck), and at least one
  `d(v) > FILL_MAX` or the tile has water or surface content (otherwise it should have been
  an embankment; the tool never proposes a deck there, and the command refuses it);
- `d(v) <= DECK_HEIGHT_MAX = 40` at every vertex, and the bridge kind's own height limit
  (content data) is respected;
- whatever is on the surface below has clearance: the deck's lowest height on the tile minus
  the surface formation's highest height on the tile is at least `UNDER_RAIL = 7` when track
  is beneath, `UNDER_ROAD = 6` for road, `UNDER_WATER = 2` above the water level for water
  (raised when ships arrive). Buildings are never allowed under a deck. Bare ground, cover
  and farmland are.

**Bore (tunnel).** A bore tile carries one straight piece along an axis at a rail or road
level `L`, flat or inclined by one level. It is legal when, with `d(v)` measured from the
bore's floor:

- for all four vertices `d(v) <= -BORE_COVER_MIN = -3`, and at least one `d(v) < -CUT_MAX`
  (otherwise it should have been a cutting);
- the surface above is clear of the bore: any surface formation on the tile is at least
  `BORE_HEADROOM = 7` levels above the bore's highest floor height on the tile; no water on
  the tile unless the bed is at least 7 above the floor.

Where a bore tile's ground is less than 7 above the floor at some vertex the renderer shows a
portal or a covered cutting. That is presentation; the rule above is the whole rule.

A tile may have the surface, one deck and one bore at once. Two decks or two bores on one
tile are not possible in this version (see open questions). Decks and bores hold ordinary
track pieces: they can carry signals and several trains, unlike OpenTTD where a bridge or
tunnel is a single opaque hop. Building, kinds, cost, speed limits and length limits are in
spec 02.

### 4.5 Water

Each tile may have a **water level** `wl`. A vertex of that tile is **wet** if `h < wl`.

- 4 wet vertices: **open water**. Nothing stands on its surface. It can be bridged.
- 1 to 3 wet: **bank**. A ground formation is allowed only if its height is at least
  `wl + 1` at every vertex and the normal reach rule holds (wet vertices count with their bed
  height). That gives quays and low causeways and nothing else.
- 0 wet: the field is cleared; the tile is dry land.

Kinds of water: **sea** (every sea tile has `wl = sea_level`, a map constant, default 4, so
the bed can be up to 4 m deep for the renderer to shade), **lake** and **river** (any `wl`,
set by world generation; a river is a chain of tiles whose `wl` steps down). The kind is
stored with the level.

Invariants. **W1**: if two edge-adjacent tiles both have water, their levels differ by at
most 1, and only river tiles may differ. **W2**: a tile with water has at least one wet vertex.
**W3**: if a tile has water at level `wl`, every tile that shares a vertex lower than `wl`
with it has water too. So a body of water is bounded by vertices at or above its level, and
the shoreline always runs through bank tiles.

Water never spreads on its own. It changes only through terraforming:

- Lowering a vertex below the `wl` of a water tile that touches it gives that water to every
  dry tile around the vertex (W3). Raising the last wet vertex of a tile dries it. Both
  effects are computed inside the command, appear in the ghost preview in the water colour,
  and are part of the price. Water never reaches a tile that does not share the moved vertex.
- A change that would make any vertex of a tile with surface content wet is refused.
- Vertices of lake and river tiles are locked in this version (no terraforming rivers). Sea
  can be dug and reclaimed.
- A vertex below `sea_level` on tiles that have no water stays dry (a polder). Nothing floods.

### 4.6 Terraforming

Commands (each is one undo step):

1. **Raise / lower** a set of vertices by one level: a single vertex, the four of a tile, or
   a square brush. For each requested vertex, set its new height, then repair G1: any
   edge-neighbour now more than `SLOPE_MAX` away moves by the least amount that restores the
   limit, recursively. Process in breadth-first order from the requested vertices, neighbours
   in the fixed order N, E, S, W, so every machine moves the same vertices.
2. **Level area**: a rectangle of vertices and a target height (the tool sends the height of
   the vertex where the drag began). Every vertex in the rectangle is set to the target, then
   G1 is repaired outward from the rectangle's border.
3. **Clear**: remove cover (and removable content, per its own spec) from a rectangle of
   tiles.

A terraform command is **all or nothing**. It is computed on a scratch copy; if any check
fails, nothing changes and the first failing tile is reported. There is no pay-as-you-go
partial result.

Checks, for every tile that touches a moved vertex:

| Tile has | Accepts the change when |
|---|---|
| nothing built | always (cover is destroyed; farmland is bought from the farm at its clearing price) |
| a ground formation | the formation is still legal (4.3) with the new heights. The earthworks volume difference is charged if it grew, nothing is refunded if it shrank. |
| a deck | the deck is still legal (4.4): ground at least 1 below, pier height within limits |
| a bore | the bore is still legal (4.4) |
| water | W1 and W2 hold after the change; lake and river vertices are locked |
| a locked vertex | never. Locked: the outermost ring of vertices of the map, lake and river vertices |

Also: no height below 0 or above 255, and at most `TERRAFORM_MAX_MOVES = 4096` vertex-levels
in one command.

Price:

```
cost = TERRAFORM_UNIT * (vertex-levels moved, counting dragged neighbours)
         * 2 for a vertex on a rock tile (any of its four tiles has rock cover)
         * 4 for a vertex that is wet before or after the move
     + clearing price of every tile whose cover is destroyed
     + EARTH_UNIT * (growth of earthworks volume on built tiles)
```

Clearing prices per tile: open 0, woods `CLEAR_WOODS` x density, rock `CLEAR_ROCK`,
farmland `CLEAR_FARMLAND`. Felling woods and taking farmland also affect the local council
(spec 08).

After terraforming, touched unbuilt tiles have cover `open`. (Fresh earth greening over is
drawn by the renderer from the time of the change; the simulation does not track it.)

### 4.7 Constants

All in balance data, all multiplied by the difficulty's construction-cost factor and by
inflation (spec 12).

| Name | Start value | Reasoning |
|---|---|---|
| `SLOPE_MAX` | 4 levels per edge | 1 in 2, the steepest hillside OpenTTD can show, so hills can be as dramatic. |
| `FILL_MAX` | 6 (3 until 2026-11-15) | Raised by spec 19: real lines cross floodplains on 5 to 8 m banks, and a 3 m limit put viaducts over fields. The first 0.5 m at a corner is not charged (topsoil and ballast). |
| `CUT_MAX` | 6 | One less than the 7 m a tunnel needs, so there is never a gap. |
| `BORE_COVER_MIN` | 3 | Lets a portal start in a hillside without a deep approach cutting. |
| `UNDER_RAIL`, `UNDER_ROAD`, `UNDER_WATER` | 7, 6, 2 | 6 m and 5 m of vehicle clearance plus 1 m of bridge structure. |
| `BORE_HEADROOM` | 7 | 6 m bore plus 1 m of roof. |
| `DECK_HEIGHT_MAX` | 40 | A tall viaduct is a landmark; taller than 40 m stops looking like a model. |
| `TERRAFORM_UNIT` | ¤150 per vertex-level | One and a half tiles of plain track (¤100, spec 02). Moving a hill is a decision, not a habit. |
| `EARTH_UNIT` | ¤40 per corner-level | A vertex-level is four corner-levels, so automatic earthworks cost about the same per cubic metre as manual terraforming. |
| `CLEAR_WOODS` | ¤30 per density step | |
| `CLEAR_ROCK` | ¤120 | |
| `CLEAR_FARMLAND` | ¤200 | Buying a farmer's field. |

Per difficulty: only the construction-cost factor varies (Sandbox 0, Cozy 0.75, Easy 0.9,
Medium 1, Hard 1.15, Godlike 1.3; owned by spec 12). The rules are the same on every tier.

### 4.8 "Why?" sentences

Every refusal carries a reason code, the tile, and the numbers. The inspector turns it into
one sentence and one fix.

| Code | Sentence | One-click fix |
|---|---|---|
| `ground_too_low` | "The ground here is {n} m below the track. An embankment can be at most 3 m." | "Bridge this stretch" (rebuild the stretch as deck) or "Raise the land" (level the tile to within reach; shows the price). |
| `ground_too_high` | "The ground here is {n} m above the track. A cutting can be at most 6 m and a tunnel needs at least 3 m of cover at its mouth." | "Tunnel this stretch" or "Lower the land". |
| `ground_uneven` | "The ground changes too sharply across this tile for a tunnel mouth." | "Smooth this tile" (level its four corners to their average, priced). |
| `needs_flat` | "A {junction / station / building} needs level ground, and the track here is climbing." | "Flatten the track here" (re-profile through the tool). |
| `would_drown` | "Lowering this would put the {track / road / building} on the next tile under water." | "Lower only the far side" where that is possible, else none. |
| `would_undermine` | "This would leave the {track} on the next tile {n} m in the air." | "Lower the track too" where the profile allows, else "Build a bridge there". |
| `bridge_in_way` | "The bridge above needs the ground to stay at least 1 m below it." | none |
| `tunnel_in_way` | "There is a tunnel {n} m under here. It needs 3 m of cover." | none |
| `locked_edge` | "The edge of the map cannot be reshaped." | none |
| `locked_water` | "Rivers and lakes cannot be reshaped yet." | "Bridge it" when a route is being drawn. |
| `too_steep_for_house` | (town inspector) "The town cannot build here: the ground rises {n} m across the plot." | "Level this plot for the town" (priced). |
| `too_much` | "That is more earth than one order can move. Do it in two steps." | none |

## 5. Test cases

Vertex heights are written SW, SE, NE, NW.

1. **Cascade.** On a flat plain at 10, raise one vertex five times. The first four commands
   move one vertex-level each. The fifth moves five: the vertex goes to 15 and its four
   edge-neighbours are dragged to 11. Nothing else moves. Nine vertex-levels charged in all.
2. **Cascade order is fixed.** The same raise command applied to two copies of the same map
   gives identical heights and an identical state hash.
3. **Flat formation reach.** Tile heights 10, 10, 13, 13. A flat formation at 13 is legal
   (`d` = 3, 3, 0, 0; volume 6; cost 6 x `EARTH_UNIT`). At 14 it is refused with
   `ground_too_low` (4 m). At 7 it is legal (cut 3, 3, 6, 6); at 6 it is refused.
4. **Inclined formation.** Tile heights 10, 11, 11, 10 (rising east). An inclined formation
   toward E with `L = 10` has `d` = 0 everywhere, volume 0.
5. **Incline needs a single straight.** Adding a second track piece to a tile with an inclined
   formation is refused with `needs_flat`.
6. **Deck clearance.** A flat track formation at 10 with a deck at 17 over it: legal. A deck
   at 16: refused (needs 7). A road formation at 10 with a deck at 16: legal.
7. **Deck over nothing.** A deck at level 12 over bare flat ground at 10 with no water and no
   content: refused (should be an embankment).
8. **Bore.** Ground 20 at all four vertices, bore floor 12: legal. A flat surface formation
   at 19 above it: legal (19 - 12 = 7). At 18: refused. Ground 14, 14, 20, 20 with floor 12:
   refused with `ground_uneven` (`d` = -2 at two vertices, so no bore; -8 at the others, so
   no cutting).
9. **No gap.** Over empty, dry, flat ground at height `g`, for every level `L` from `g - 40`
   to `g + 40` exactly one structure is legal: a bore when `L - g < -6`, a ground formation
   when `-6 <= L - g <= 3`, a deck when `L - g > 3`.
10. **Terraform under track.** A flat formation at 12 on ground 12, 12, 12, 12. Lower one of
    its vertices three times: accepted each time, volume grows 1, 2, 3 and each step charges
    one `EARTH_UNIT` on top of the terraform price. A fourth time: refused with
    `would_undermine`, nothing changes, nothing is charged.
11. **Water appears in the preview.** Sea level 4. Tile A is a bank: 3, 5, 5, 3 (wet on its
    west side). Tile B to its east is dry: 5, 5, 5, 5. Lower the vertex they share at A's SE
    corner from 5 to 3 (two commands). After the second, B and the two tiles south of A and B
    that share the vertex have `wl = 4` and are banks; A has three wet vertices. The command
    result lists the three tiles as "becomes water", and the same list is in the estimate.
12. **No creeping.** A pit dug to height 0 in the middle of dry land, not touching any water
    tile, has no water and stays that way for any number of ticks.
13. **All or nothing.** A level-area command whose rectangle contains one tile that would
    fail (`would_drown`) changes no vertex and charges nothing.
14. **Polder.** With sea level 4, a tile at 2, 2, 2, 2 with no water field accepts a flat
    formation at 2.
15. **Locked edge.** Raising a vertex in the outermost ring is refused. Raising a vertex whose
    cascade would move an outer-ring vertex is refused.
16. **Price.** Raising one vertex by one level on open ground, no neighbours dragged, costs
    exactly `TERRAFORM_UNIT` times the difficulty factor; the same on a rock tile costs
    double; the same for a wet vertex costs four times.

## 6. Open questions

1. **Layer count.** Surface plus one deck plus one bore per tile. A bridge over a bridge, or
   two crossing tunnels at different depths, is not possible. A general stack of layers is
   cleaner but costs the core more. Depends on how often play-tests hit the limit.
2. **`SLOPE_MAX`.** Four gives OpenTTD's steepness. A gentler world (2 or 3) is prettier and
   easier to build in; a harsher one (6) allows real cliffs. Depends on what the terrain spike
   and the art direction want. The rules do not change with the number.
3. **Rivers and lakes are locked.** Good enough for M2. Canals, locks and river terraforming
   wait for ships (M8).
4. **Land ownership.** OpenTTD lets a company buy empty tiles to block rivals and towns. Not
   specified here; it matters only with AI rivals (M5).
5. **The map edge.** Lines cannot leave the map. An "off-map connection" (a line to the wider
   world that buys and sells cargo) would suit small maps; it is a design question for M3
   goals, not terrain.
6. **Height above 255 m.** Enough for temperate worlds. Alpine climates (M6) may want 16-bit
   heights; the rules do not care.
