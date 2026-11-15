// Far field and streaming queries for big maps (docs/core/api.md 21.5): which objects stand in a
// tile chunk (kept up to date in time proportional to what changed), a chunk's summary for distant
// colour and forest, and the towns' footprints for impostors. Presentation only.
#pragma once

#include <vector>

#include "wb/content.h"
#include "wb/map.h"

namespace wb {
struct MapSnapshot;
}

namespace wb::present {

// The map's objects by tile chunk (kMapChunk x kMapChunk tiles), each with a revision that changes
// whenever an object in it appears, goes or moves. update() against the map of a newer snapshot
// re-reads only the object pool's slot chunks that changed (the pool shares unchanged chunks
// between snapshots), so a step that changed a few objects costs a few thousand slot checks.
class ObjectChunks {
public:
    // The first call (or a map of another size) reads every object.
    void update(const Map& map);
    i32 chunks_x() const { return cx_; }
    i32 chunks_y() const { return cy_; }
    // The object ids standing in tile chunk (cx, cy), by their position (footprint centre or
    // free position); in no particular order.
    const std::vector<u32>& in_chunk(i32 cx, i32 cy) const { return lists_[index(cx, cy)]; }
    // Changes whenever the chunk's objects do; 0 before the first update.
    u32 revision(i32 cx, i32 cy) const { return rev_[index(cx, cy)]; }

private:
    std::size_t index(i32 cx, i32 cy) const { return static_cast<std::size_t>(cy) * static_cast<std::size_t>(cx_) + static_cast<std::size_t>(cx); }
    void bin(const Map& map, u32 slot);
    void unbin(u32 slot);
    i32 w_ = 0, h_ = 0, cx_ = 0, cy_ = 0;
    std::vector<std::vector<u32>> lists_;
    std::vector<u32> rev_;
    std::vector<u32> where_;   // per object slot: chunk index + 1 it is binned in (0 none)
    std::vector<u32> id_;      // ... the id it was binned under
    std::vector<i32> x_, y_;   // ... and where it stood
    CowPool<MapObject> seen_;  // the pool as last read: unchanged slot chunks are shared with it
};

// What a tile chunk looks like from afar.
struct ChunkSummary {
    i16 lowest = 0, highest = 0, mean = 0; // levels (m) of its corners
    u8 cover = 0;                // the commonest Ground of its tiles
    u16 water = 0, forest = 0, field = 0, built = 0, road = 0, track = 0; // per mille of its tiles
    u16 forest_density = 0;      // mean Tile::forest_density over its forest tiles (0..255)
    u8 forest_type = 0;          // the commonest Tile::forest_type among them (object type index + 1; 0 none)
    u16 forest_tiles = 0;        // how many of its tiles carry forest
    u32 objects = 0;             // objects standing in it (from an ObjectChunks, when given)
};
void summarize_chunk(const Map& map, i32 cx, i32 cy, ChunkSummary& out, const ObjectChunks* objects = nullptr);

// A town as an impostor sees it: the rectangle of its buildings, its people, how tall it is.
struct TownFootprint {
    u32 town = kNoId;
    i32 x0 = 0, y0 = 0, x1 = 0, y1 = 0; // tiles, inclusive: the buildings' footprints
    i32 cx = 0, cy = 0;                  // its centre tile
    u32 population = 0;
    u32 buildings = 0;
    u32 by_class[7] = {};                // buildings by height class (0 none .. 6)
    u8 tallest_m = 0;
    i32 level = 0;                       // the land's level at the centre
};
void town_footprints(const MapSnapshot& map, std::vector<TownFootprint>& out);

} // namespace wb::present
