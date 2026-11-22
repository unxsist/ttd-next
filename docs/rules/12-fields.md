# Farm fields (night of 2026-11-22)

Our own rules, after the plan (the notes of step night-2026-11-22, the fields helper) and how OpenTTD's farms surround
themselves with fields (`docs/mechanics/09-industries.md`, 4.3: there fields are planted over time and feed a farm's
output; here they are **scenery only**, laid once by the map maker). Code: `core/src/fields.cpp` (the pass),
`core/src/commands.cpp` and `stations.cpp` (clearing), `core/src/present_world.cpp` (edges, stooks).

**Nothing here is a rule the player has to learn.** A field is a tile decoration like rocks: it never refuses
anything, it never grows or is harvested, and building over it simply clears it for a small fee shown in the preview.

## What a field is

- A field tile carries a **crop** and belongs to a **block** (a number, the same for all its tiles). A block is one
  rectangle of farmland in one crop, with its rows running along one of its two axes (`rows_y`: rows along Y, else
  along X). Blocks are about 2 x 2 to 5 x 6 tiles; obstacles and neighbours clip them, so some have odd corners.
- Crops: **wheat** (gold), **barley** (pale gold), **green** (a root or leaf crop in rows), **ploughed** earth,
  **hay** (mown, with stooks or a haystack now and then), **pasture** (grazed grass).
- A block may have a **gate** on one tile: an edge of that tile that faces a road or lane.

## Making fields (the map maker, the very last pass)

1. Only with the map options `towns` and `fields` both on. With `fields` off nothing changes: the map, the save and
   the state hash are exactly what they were. The pass runs after rivers, rocks, woods and towns and uses its own
   generator (seeded from the map seed), so every earlier thing stays exactly where it was.
2. **Where.** Round every town (its roads and houses) and once more round every farmhouse: a hamlet gets about 9 to
   12 blocks, a village 13 to 17, a town 18 to 23, each farmhouse 3 to 5 more (some do not fit: woods, water and
   hills stop them).
3. **A free tile** for a field: inside the map's inner ring; land with no corner at level 0; flat or one level of
   slope (not steep); no river, road, house, rocks, track or structure; not already a field; not inside a town's
   bounding box (a hamlet's may be used); and either no trees or only loose trees: a tile with trees whose eight
   neighbours hold fewer than four treed tiles. Loose trees on a field tile are cleared; woods are never touched.
4. **A block** starts at a tile near what is already there (the town, the farm, the blocks laid before it): a few
   tries pick a size, a place round that tile, and keep the best by how much of it is free (at least seven tenths,
   and at least three tiles), how much it touches roads and other blocks, and how near it lies. Only its free tiles
   become field. Now and then (one in eight) a block keeps one tile of meadow between itself and its neighbour.
5. **Crop:** drawn by weight (wheat 24, pasture 20, green 16, barley 14, hay 14, ploughed 12), drawn once more if
   it equals a touching block's. Rows run along the block's longer side seven times in ten.
6. **Gate:** each block with an edge on a road tile gets one gate on one of those edges.

## Building on a field

- Track, a platform, a depot, a bridge head or a tunnel mouth on a field tile clears that tile's field for a fee
  (`kPriceField`, 20 a tile), shown in the preview (`Price::fields`, `fields_cleared`). The rest of the block stays.
- Raising or lowering a corner clears the field on every tile round it (as TTD turns farmland it digs into back into
  bare land), for the same fee. Undo brings the field back.
- A cleared field is plain land; it does not come back.

## What the game is told (`present`)

- `TileInfo::field`: crop, rows axis, block, a stable variant, and for each of the four edges what stands on it:
  nothing, a hedge, a post-and-rail fence, a dry stone wall, or a gate; a hedgerow tree on some hedge edges; on hay
  tiles, stooks (0 to 3) or a haystack.
- **One boundary per edge.** An edge between two blocks is drawn by one of the two tiles only (the one on its W or S
  side owns its E or N edge); its kind is picked from both block numbers, so the same edge always looks the same. An
  outer edge takes a kind per block and side (a hedge seven times in ten, a fence, a wall; a pasture is fenced more
  often). Along a road the block's side keeps its boundary, with the gate in it. There is no boundary where a field
  meets a river, water, track, a structure, a house, or the map's edge; nor inside a block; nor round a tile the
  block went round (a rock or a wood tile with the block on three or four sides: the crop simply runs round it).
