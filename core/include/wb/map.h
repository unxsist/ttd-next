// The tile map: corner heights, ground, water, track layers, objects and the
// low-resolution backdrop beyond the map edge.
//
// Coordinates: x east, y north. Tile (x, y) covers [x, x+1] x [y, y+1] tiles;
// corner (x, y) is its south-west corner. One tile is 8 m, one level is 1 m.
#pragma once

#include <memory>
#include <string>
#include <vector>

#include "wb/pool.h"
#include "wb/serial.h"
#include "wb/track_curve.h"
#include "wb/types.h"

namespace wb {

enum class Ground : u8 {
    Grass = 0,
    Meadow = 1,        // long grass and flowers
    Pasture = 2,       // grazed grass
    FieldCereal = 3,
    FieldRapeseed = 4,
    FieldRoots = 5,    // beet, potatoes: green rows
    FieldPloughed = 6, // bare earth
    ForestFloor = 7,
    Rock = 8,
    Sand = 9,
    Water = 10,
    RoadCobble = 11,
    LaneDirt = 12,
    Paving = 13,       // flagstones: squares, forecourts
    Gravel = 14,       // yards, sidings
    Garden = 15,
    // Appended in the quality pass (docs/core/api.md 23.2); nothing above renumbers.
    Heath = 16,        // heather and bracken on high, poor ground
    Marsh = 17,        // reeds, rushes and wet grass by rivers and behind the coast
    SaltMarsh = 18,    // estuaries and sheltered coast
    Shingle = 19,      // pebble beaches
    Scrub = 20,        // rough grazing: gorse, bramble
    Orchard = 21,      // fruit trees in rows (tile cover)
    Allotment = 22,
    Park = 23,         // town parks and greens
    FieldMaize = 24,   // from 1975
    FieldFlax = 25,
    FieldBulbs = 26,
    FieldPotato = 27,
    Count = 28
};
// A field: its ground_var has the field layout below (rows, stage, tone).
constexpr bool ground_is_field(u8 g) {
    return (g >= static_cast<u8>(Ground::FieldCereal) && g <= static_cast<u8>(Ground::FieldPloughed)) || (g >= static_cast<u8>(Ground::FieldMaize) && g <= static_cast<u8>(Ground::FieldPotato));
}

// Tile::ground_var layout for field kinds (other kinds: free tone variant).
constexpr u8 kVarRowsMask = 0x03;  // 0 rows run east-west, 1 north-south, 2 NE-SW, 3 NW-SE
constexpr u8 kVarStageMask = 0x0C; // 0 follows the season, 1 young, 2 ripe, 3 cut (shifted by 2)
constexpr u8 kVarToneMask = 0xF0;  // tone variant so neighbouring patches differ (shifted by 4)

enum Edge : u8 { kEdgeS = 0, kEdgeE = 1, kEdgeN = 2, kEdgeW = 3 };
enum Axis : u8 { kAxisNone = 0, kAxisNS = 1, kAxisEW = 2 };

constexpr i8 kNoWater = -128;

constexpr u8 kTileBlocked = 0x01;   // covered by the footprint of a blocking object
constexpr u8 kTilePlatformA = 0x02; // station platform on the west side (NS track) or south side (EW track)
constexpr u8 kTilePlatformB = 0x04; // station platform on the east side (NS track) or north side (EW track)
constexpr u8 kTilePylon = 0x08;     // a guideway pylon stands here (docs/core/api.md 17.8); the tile is kTileBlocked too
// A road bridge deck (docs/core/api.md 20.5): Tile::road runs on a deck at bridge_level (a straight along
// its arms), of kind bridge_kind; Tile::bridge stays kAxisNone (that is a rail deck). Nothing else on the tile.
constexpr u8 kTileRoadDeck = 0x10;
// Land kept for a motorway that is planned and not yet built (docs/core/api.md 24.6): towns build no houses there.
constexpr u8 kTileRoadReserve = 0x20;

struct Tile {
    u8 ground = 0;       // Ground
    u8 ground_var = 0;
    i8 water_level = kNoWater; // surface level of the water, when ground == Water
    u8 track = 0;        // surface track pieces, bit (1 << Piece)
    u8 flags = 0;
    u8 bridge = 0;       // Axis of a rail bridge deck above this tile, or kAxisNone
    i8 bridge_level = 0; // level of the deck (track level on the bridge)
    u8 tunnel = 0;       // Axis of a rail tunnel below this tile, or kAxisNone
    i8 tunnel_level = 0; // track level in the tunnel
    u8 owner = 0xFF;     // company that owns the track here
    u16 station = 0;     // station slot index + 1, or 0
    u8 forest_type = 0;  // optional scattered forest: object type index + 1 of the tree, or 0
    u8 forest_density = 0;
    // The formation: the prepared surface everything built on this tile stands on. It is set
    // when the first thing is built and goes when the last is removed; the land itself (the
    // corner heights) is never changed by building. kFormNone when nothing is built.
    u8 formation = 0;        // Formation
    i8 formation_level = 0;  // its level; for a rising formation, the level of its low edge
    u8 bridge_kind = 0;      // index into Content::bridges of the deck above this tile
    u16 depot = 0;           // depot slot index + 1, or 0
    // Path signals: bit (2 * slot + direction), slot 0..5 a surface piece, 6 the bridge deck's
    // piece, 7 the tunnel's. A signal stands at the exit node of its directed piece and faces
    // trains travelling that way (wb/track.h: signal_bit, piece_has_signal).
    u16 signals = 0;
    // A road (docs/core/api.md 17.4): bits 0-3 the edges it leads out by (S 1, E 2, N 4, W 8),
    // bits 4-6 its class (0 no road, 1 lane, 2 street, 3 main road, 4 arterial), bits 8-10 its
    // surface (0 earth, 1 gravel, 2 setts, 3 tarmac, 4 tarmac with markings and kerbs). Under
    // straight track at right angles it is a level crossing.
    u16 road = 0;
    // The rail kind of each layer's track (docs/core/api.md 17.3): bits 0-1 surface, 2-3 deck,
    // 4-5 bore; RailKind. All pieces of a layer of a tile share it.
    u8 rail = 0;
    // An elevated guideway (kLayerGuide, docs/core/api.md 17.8): maglev pieces on beams about 9 m
    // up, over whatever lies below, carried by pylons (kTilePylon) on the tiles that have one.
    u8 guide = 0;           // its pieces, bit (1 << Piece)
    u8 guide_form = 0;      // its Formation: level, or climbing to a side as a surface formation does (no earthworks)
    i8 guide_level = 0;     // the running surface's level; for a climbing one, the level of its low edge
    u16 guide_signals = 0;  // signals on its pieces, as `signals` for the surface pieces
    // In a town (docs/core/api.md 17.5): what the open ground between its buildings is, Yard (0
    // none: the land's own ground). Derived from the towns' buildings and roads, not state: it is
    // neither saved nor hashed, and is set again after loading. It means nothing under a road,
    // track, a station, a building or a site.
    u8 yard = 0;
    // Field boundaries (docs/core/api.md 23.3): bits 0-1 the south edge's HedgeKind, 2-3 the west
    // edge's, 4-5 the diagonal's, bit 6 the diagonal's direction (0 south-west to north-east corner,
    // 1 north-west to south-east). The north and east edges are the neighbours' south and west.
    u8 hedge = 0;
};

enum HedgeKind : u8 { kHedgeNone = 0, kHedgeTrimmed = 1, kHedgeRow = 2, kHedgeWall = 3 };
constexpr u8 hedge_south(const Tile& t) { return static_cast<u8>(t.hedge & 3u); }
constexpr u8 hedge_west(const Tile& t) { return static_cast<u8>((t.hedge >> 2) & 3u); }
constexpr u8 hedge_diagonal(const Tile& t, bool* nw_se = nullptr) {
    if (nw_se != nullptr) *nw_se = (t.hedge & 0x40u) != 0;
    return static_cast<u8>((t.hedge >> 4) & 3u);
}
constexpr u8 with_hedge_south(u8 h, u8 kind) { return static_cast<u8>((h & ~3u) | (kind & 3u)); }
constexpr u8 with_hedge_west(u8 h, u8 kind) { return static_cast<u8>((h & ~0xCu) | ((kind & 3u) << 2)); }
constexpr u8 with_hedge_diagonal(u8 h, u8 kind, bool nw_se) { return static_cast<u8>((h & ~0x70u) | ((kind & 3u) << 4) | (nw_se ? 0x40u : 0u)); }

enum Yard : u8 { kYardNone = 0, kYardLawn = 1, kYardPaving = 2, kYardParking = 3, kYardGarden = 4 };

enum RailKind : u8 { kRailPlain = 0, kRailElectric = 1, kRailHighSpeed = 2, kRailMaglev = 3 };
constexpr u8 rail_of(const Tile& t, int layer) { return static_cast<u8>((t.rail >> (2 * layer)) & 3u); }
constexpr u8 with_rail(u8 rail, int layer, u8 kind) { return static_cast<u8>((rail & ~(3u << (2 * layer))) | ((kind & 3u) << (2 * layer))); }

constexpr u8 road_edges(u16 road) { return static_cast<u8>(road & 0xFu); }
constexpr u8 road_class(u16 road) { return static_cast<u8>((road >> 4) & 7u); }
constexpr u8 road_surface(u16 road) { return static_cast<u8>((road >> 8) & 7u); }
constexpr u16 make_road(int cls, int edges, int surface) {
    return static_cast<u16>((edges & 0xF) | ((cls & 7) << 4) | ((surface & 7) << 8));
}
enum RoadClass : u8 { kRoadNone = 0, kRoadLane = 1, kRoadStreet = 2, kRoadMain = 3, kRoadArterial = 4, kRoadMotorway = 5 }; // motorway: docs/core/api.md 24.6
// May a guideway pylon stand on this road's verge (docs/core/api.md 17.8)? A straight road or the
// end of one (no junction, no bend) of a lane, a street or a main road; never an arterial's
// carriageway. (A level crossing is refused by its track.)
constexpr bool road_takes_pylon(u16 road) {
    const u8 e = road_edges(road);
    return road_class(road) >= kRoadLane && road_class(road) <= kRoadMain && (e == 5 || e == 10 || e == 1 || e == 2 || e == 4 || e == 8);
}
// May a guideway pylon stand at this tile's lineside (a company's own railway: docs/core/api.md
// 17.8)? One straight piece of plain track, no turnout, no station, depot, bridge or level crossing.
constexpr bool track_takes_pylon(const Tile& t) {
    return (t.track == 1u || t.track == 2u) && t.station == 0 && t.depot == 0 && t.bridge == 0 && t.road == 0;
}

enum RoadSurface : u8 { kSurfaceEarth = 0, kSurfaceGravel = 1, kSurfaceSetts = 2, kSurfaceTarmac = 3, kSurfaceMarked = 4 };

// A formation is level, or rises exactly one metre across the tile towards one side (under
// one straight piece along the climb), or is tilted towards a corner, rising half a metre
// from the nodes of the two edges away from that corner to the nodes of the two at it (under
// the diagonal pieces that run that way: this is how a diagonal line climbs, 0.5 m a piece).
// The low four bits are the kind; kFormHalf says the formation lies half a metre above
// formation_level. Only tiles that hold nothing but diagonal pieces are at a half level, so
// straights, junctions, platforms, bridges and tunnels are always at whole metres.
enum Formation : u8 {
    kFormNone = 0,
    kFormFlat = 1,
    kFormRiseN = 2,
    kFormRiseE = 3,
    kFormRiseS = 4,
    kFormRiseW = 5,
    kFormTiltNE = 6, // low at the south and west edges, high at the north and east
    kFormTiltSE = 7, // low at the north and west, high at the south and east
    kFormTiltSW = 8, // low at the north and east, high at the south and west
    kFormTiltNW = 9  // low at the south and east, high at the north and west
};
constexpr u8 kFormKindMask = 0x0F;
constexpr u8 kFormHalf = 0x10;
constexpr u8 form_kind(u8 formation) { return static_cast<u8>(formation & kFormKindMask); }

// Heights of a formation in millimetres: at its low reference, where it meets the middle of
// edge e (a track node), and at a corner (0 south-west, 1 south-east, 2 north-east, 3 north-west).
constexpr i32 formation_base_mm(u8 formation, i32 level) { return level * 1000 + ((formation & kFormHalf) != 0 ? 500 : 0); }
constexpr i32 formation_edge_mm(u8 formation, i32 level, Edge e) {
    const i32 base = formation_base_mm(formation, level);
    switch (form_kind(formation)) {
    case kFormRiseN: return e == kEdgeN ? base + 1000 : (e == kEdgeS ? base : base + 500);
    case kFormRiseE: return e == kEdgeE ? base + 1000 : (e == kEdgeW ? base : base + 500);
    case kFormRiseS: return e == kEdgeS ? base + 1000 : (e == kEdgeN ? base : base + 500);
    case kFormRiseW: return e == kEdgeW ? base + 1000 : (e == kEdgeE ? base : base + 500);
    case kFormTiltNE: return (e == kEdgeN || e == kEdgeE) ? base + 500 : base;
    case kFormTiltSE: return (e == kEdgeS || e == kEdgeE) ? base + 500 : base;
    case kFormTiltSW: return (e == kEdgeS || e == kEdgeW) ? base + 500 : base;
    case kFormTiltNW: return (e == kEdgeN || e == kEdgeW) ? base + 500 : base;
    default: return base;
    }
}
constexpr i32 formation_corner_mm(u8 formation, i32 level, int corner) {
    const i32 base = formation_base_mm(formation, level);
    // A tilt: the corner it leans towards is 0.75 m up, the opposite one 0.25 m down, the others 0.25 m up.
    const auto tilt = [&](int high) { return corner == high ? base + 750 : (corner == ((high + 2) & 3) ? base - 250 : base + 250); };
    switch (form_kind(formation)) {
    case kFormRiseN: return corner >= 2 ? base + 1000 : base;
    case kFormRiseS: return corner <= 1 ? base + 1000 : base;
    case kFormRiseE: return (corner == 1 || corner == 2) ? base + 1000 : base;
    case kFormRiseW: return (corner == 0 || corner == 3) ? base + 1000 : base;
    case kFormTiltNE: return tilt(2);
    case kFormTiltSE: return tilt(1);
    case kFormTiltSW: return tilt(0);
    case kFormTiltNW: return tilt(3);
    default: return base;
    }
}
// The highest node of a formation: what a bridge over it must clear.
constexpr i32 formation_top_mm(u8 formation, i32 level) {
    const u8 k = form_kind(formation);
    return formation_base_mm(formation, level) + (k >= kFormTiltNE ? 500 : (k >= kFormRiseN ? 1000 : 0));
}
// The same in whole metres, rounded down (kept for callers that only know whole levels: exact
// for level formations and for the low and high edge of a one-metre rise).
constexpr i32 formation_edge_level(u8 formation, i32 level, Edge e) { return (formation_edge_mm(formation, level, e) + 1000000) / 1000 - 1000; }
constexpr i32 formation_corner_level(u8 formation, i32 level, int corner) { return (formation_corner_mm(formation, level, corner) + 1000000) / 1000 - 1000; }

void tile_save(Writer& w, const Tile& t); // the canonical tile record (21 bytes)
void tile_load(Reader& r, Tile& t);
bool tile_equal(const Tile& a, const Tile& b);

struct MapObject {
    u16 type = 0;     // index into Content::objects
    u8 rot = 0;       // quarter turns counter-clockwise seen from above; 0 = front faces south (-y).
                      // Edge objects (hedges, fences, walls): 0 or 2 = runs east-west, 1 or 3 = north-south.
    u8 fine = 0;      // objects without a footprint: a further turn counter-clockwise, in 64ths of a
                      // quarter turn (0..63), so yaw = (rot * 64 + fine) * 360 / 256 degrees
    i32 x_mm = 0;     // position: footprint centre, edge midpoint, or free position
    i32 y_mm = 0;
    u32 variant = 0;  // seed for visual variation
};

enum class SlopeKind : u8 { Flat = 0, RampN = 1, RampE = 2, RampS = 3, RampW = 4, Uneven = 5 };

struct TileSlope {
    SlopeKind kind = SlopeKind::Flat;
    i8 low = 0;
    i8 high = 0;
};

// Scenery beyond the map edge: a coarse height grid a renderer can continue the land with.
struct Backdrop {
    i32 cell_mm = 0;      // spacing of the samples; 0 = no backdrop
    i32 origin_x_mm = 0;  // position of sample (0, 0)
    i32 origin_y_mm = 0;
    i32 w = 0;            // samples per row
    i32 h = 0;            // rows
    std::vector<i16> height_dm; // decimetres, row-major, south row first
    std::vector<u8> cover;      // Ground per sample (what the land looks like there)
};

// The map keeps its tiles and corners in chunks of kMapChunk x kMapChunk, shared between copies
// until one of them writes (docs/core/api.md 12.1): a snapshot of the map costs a pointer a chunk,
// and the engine can tell which chunks changed between two snapshots (Map::chunk_unchanged).
constexpr i32 kMapChunkShift = 5;
constexpr i32 kMapChunk = 1 << kMapChunkShift; // 32 tiles, 256 m

// A road bridge (docs/core/api.md 24.5): a straight run of road pieces in one of the eight headings from node A,
// carried on a deck over whatever the tiles under it hold (they keep it: a road, a railway, a motorway's
// corridor, water). Its road rises from the bank at A at most a metre a tile to its top and falls to the bank at B.
struct RoadBridge {
    i32 hx = 0, hy = 0;  // node A (tool::Node, half tiles)
    u8 heading = 0;      // 0 N .. 7 NW, from A to B
    u16 pieces = 0;      // road pieces from A to B
    i32 a_mm = 0;        // the road's height at A and at B (the banks), mm
    i32 b_mm = 0;
    i32 top_mm = 0;      // its highest: the deck over what it crosses
    u16 road = 0;        // class and surface of its road (its arms mean nothing)
    u8 kind = 0;         // index into Content::bridges (its look)
    u8 owner = 0xFF;
};
constexpr bool operator==(const RoadBridge& a, const RoadBridge& b) {
    return a.hx == b.hx && a.hy == b.hy && a.heading == b.heading && a.pieces == b.pieces && a.a_mm == b.a_mm && a.b_mm == b.b_mm && a.top_mm == b.top_mm &&
           a.road == b.road && a.kind == b.kind && a.owner == b.owner;
}

// A slip road's link to or from a motorway (docs/core/api.md 24.6): a one-way lane from node A to node B, both
// on lines in `heading`, that eases sideways from the lane at A to the lane at B (an interchange's taper).
struct RoadLink {
    i32 ax = 0, ay = 0;    // node A (half tiles): where it leaves
    i32 bx = 0, by = 0;    // node B: where it joins
    u8 heading = 0;        // 0 N .. 7 NW, the way it is travelled
    u8 interchange = 0;    // 0 none, else which interchange made it (its index + 1, for taking it away together)
    i32 lane_a_mm = 0;     // its lane's offset to the left of the line through A (a motorway's outer lane, or a road's)
    i32 lane_b_mm = 0;
    i32 len_mm = 0;        // along its lane
    u16 road = 0;          // class and surface (its speed)
};

// What a curve is on the map (derived from TrackCurve by curve_walk; Map::rebuild_curves).
struct CurveInfo {
    bool ok = false;
    std::vector<u32> pieces;  // directed pieces (PieceRef) from its first node A to its last node B
    std::vector<i32> cum;     // their base lengths, summed (pieces.size() + 1 entries)
    i32 len_mm = 0;           // along the smooth line from A to B: straight, the arc, straight
    i32 tangent_mm = 0;       // from the corner to where the arc begins and ends
    i32 ahx = 0, ahy = 0;     // node A
    i32 bhx = 0, bhy = 0;     // node B
};

class Map {
public:
    void reset(i32 width, i32 height, i32 base_level);

    i32 width() const { return w_; }
    i32 height() const { return h_; }
    u32 tile_count() const { return static_cast<u32>(w_) * static_cast<u32>(h_); }

    bool has_tile(i32 x, i32 y) const { return x >= 0 && y >= 0 && x < w_ && y < h_; }
    bool has_corner(i32 x, i32 y) const { return x >= 0 && y >= 0 && x <= w_ && y <= h_; }
    u32 tile_index(i32 x, i32 y) const { return static_cast<u32>(y) * static_cast<u32>(w_) + static_cast<u32>(x); }
    i32 tile_x(u32 index) const { return static_cast<i32>(wshift_ >= 0 ? index & static_cast<u32>(w_ - 1) : index % static_cast<u32>(w_)); }
    i32 tile_y(u32 index) const { return static_cast<i32>(wshift_ >= 0 ? index >> wshift_ : index / static_cast<u32>(w_)); }

    // Writing access copies the tile's chunk first when a snapshot still shares it: read through a
    // const Map where nothing is written.
    Tile& tile(i32 x, i32 y) { return own_tiles(x, y).t[in_chunk(x, y)]; }
    const Tile& tile(i32 x, i32 y) const { return tile_chunks_[tile_chunk_index(x, y)]->t[in_chunk(x, y)]; }
    Tile& tile_at(u32 index) { return tile(tile_x(index), tile_y(index)); }
    const Tile& tile_at(u32 index) const { return tile(tile_x(index), tile_y(index)); }

    i32 corner(i32 x, i32 y) const { return corner_chunks_[corner_chunk_index(x, y)]->c[in_chunk(x, y)]; }
    void set_corner(i32 x, i32 y, i32 level) { own_corners(x, y).c[in_chunk(x, y)] = static_cast<i8>(level); }

    // ---- Chunks: what changed between two copies of a map ----
    i32 chunks_x() const { return tcx_; } // tile chunks along x (the last may be partly outside the map)
    i32 chunks_y() const { return tcy_; }
    // True when tile chunk (cx, cy) and the corners round it are the very same as in `older`, a
    // copy of this map taken before (an earlier snapshot): nothing in it has changed since.
    bool chunk_unchanged(const Map& older, i32 cx, i32 cy) const;
    u64 chunk_copies() const { return copies_; } // chunks copied on write so far (a measure)
    u64 write_version() const { return versions_; } // changes whenever any chunk_version does
    // A number that changes whenever tile chunk (cx, cy) may have been written (any non-const
    // access to one of its tiles): caches of per-chunk sums compare it (docs/core/api.md 21.5).
    u64 chunk_version(i32 cx, i32 cy) const { return tile_chunks_[static_cast<std::size_t>(cy * tcx_ + cx)]->version; }
    // Which copy of tile chunk (cx, cy) this map holds: with chunk_version, what a cache of a chunk's
    // contents compares (a chunk shared with an older copy of the map is the same object).
    const void* chunk_id(i32 cx, i32 cy) const { return tile_chunks_[static_cast<std::size_t>(cy * tcx_ + cx)].get(); }

    TileSlope slope(i32 x, i32 y) const;
    bool tile_flat(i32 x, i32 y) const { return slope(x, y).kind == SlopeKind::Flat; }
    i32 tile_low(i32 x, i32 y) const { return slope(x, y).low; }
    i32 tile_high(i32 x, i32 y) const { return slope(x, y).high; }

    // Level of a tile edge when both of its corners are equal (a track node can sit there).
    bool edge_level(i32 x, i32 y, Edge e, i32& level) const;

    // True when every pair of corners along a tile edge differs by at most
    // kMaxCornerStep and every corner is within [0, kMaxHeight].
    bool heights_valid(i32* bad_x = nullptr, i32* bad_y = nullptr) const;

    void save(Writer& w) const;
    bool load(Reader& r);

    std::string name;
    WorldId world = kHomeWorld; // which world this map is
    CowPool<MapObject> objects; // chunks shared between copies until written (wb/pool.h)
    Backdrop backdrop;
    // Big curves (docs/core/api.md 8.1), and what each is on the map (rebuild_curves() after a change).
    std::vector<TrackCurve> curves;
    std::vector<CurveInfo> curve_info;
    std::vector<std::pair<u32, u32>> curve_index; // (piece key, curve << 16 | position along it), sorted
    void rebuild_curves(); // (track.cpp)
    // The tiles a big curve on the surface passes over (track.h: curve_cover), sorted: no town builds on
    // them and no tree grows there, whether a piece of its staircase lies on them or not. Made by rebuild_curves().
    std::vector<u32> curve_cover_tiles;
    bool under_curve(u32 tile_index) const; // (track.cpp)
    // Big road curves (docs/core/api.md 24.2): TrackCurve records on the road (layer 0), what each is on
    // the map, and an index (road piece key, curve << 16 | position), sorted. rebuild_road_curves() after a change.
    std::vector<TrackCurve> road_curves;
    std::vector<CurveInfo> road_curve_info;
    std::vector<std::pair<u32, u32>> road_curve_index;
    void rebuild_road_curves(); // (road_geom.cpp)
    // Road bridges (docs/core/api.md 24.5), and an index of their ends: (node key, bridge << 1 | end), sorted;
    // node key (hy << 16 | hx). rebuild_road_bridges() after a change.
    std::vector<RoadBridge> road_bridges;
    std::vector<std::pair<u32, u32>> road_bridge_ends;
    void rebuild_road_bridges(); // (road_geom.cpp)
    // Slip-road links (docs/core/api.md 24.6), indexed by node A: ((ay << 16 | ax), link), sorted.
    std::vector<RoadLink> road_links;
    std::vector<std::pair<u32, u32>> road_link_starts;
    void rebuild_road_links(); // (road_geom.cpp)

private:
    struct TileChunk {
        Tile t[kMapChunk * kMapChunk];
        u64 version = 0; // set from Map::versions_ at each writing access (chunk_version)
    };
    struct CornerChunk {
        i8 c[kMapChunk * kMapChunk];
    };
    static std::size_t in_chunk(i32 x, i32 y) { return static_cast<std::size_t>(((y & (kMapChunk - 1)) << kMapChunkShift) | (x & (kMapChunk - 1))); }
    std::size_t tile_chunk_index(i32 x, i32 y) const { return static_cast<std::size_t>((y >> kMapChunkShift) * tcx_ + (x >> kMapChunkShift)); }
    std::size_t corner_chunk_index(i32 x, i32 y) const { return static_cast<std::size_t>((y >> kMapChunkShift) * ccx_ + (x >> kMapChunkShift)); }
    TileChunk& own_tiles(i32 x, i32 y) {
        std::shared_ptr<TileChunk>& p = tile_chunks_[tile_chunk_index(x, y)];
        if (p.use_count() > 1) {
            p = std::make_shared<TileChunk>(*p);
            ++copies_;
        }
        p->version = ++versions_;
        return *p;
    }
    CornerChunk& own_corners(i32 x, i32 y) {
        std::shared_ptr<CornerChunk>& p = corner_chunks_[corner_chunk_index(x, y)];
        if (p.use_count() > 1) {
            p = std::make_shared<CornerChunk>(*p);
            ++copies_;
        }
        return *p;
    }
    i32 w_ = 0;
    i32 h_ = 0;
    i32 wshift_ = -1;       // log2 of the width when it is a power of two (every county), else -1
    i32 tcx_ = 0, tcy_ = 0; // tile chunks per row and column
    i32 ccx_ = 0, ccy_ = 0; // corner chunks (the corners run one further than the tiles)
    std::vector<std::shared_ptr<TileChunk>> tile_chunks_;
    std::vector<std::shared_ptr<CornerChunk>> corner_chunks_;
    u64 copies_ = 0;
    u64 versions_ = 0;
};

constexpr int kEdgeDx[4] = {0, 1, 0, -1};
constexpr int kEdgeDy[4] = {-1, 0, 1, 0};
constexpr Edge opposite_edge(Edge e) { return static_cast<Edge>((e + 2) & 3); }

const char* ground_name(Ground g);
char ground_code(Ground g);              // one character, used in map files
bool ground_from_code(char c, Ground& out);

// The HedgeKind on any edge of tile (x, y) (docs/core/api.md 23.3): the south and west edges are the
// tile's own, the north and east its neighbours'. Off the map: none.
inline u8 hedge_on_edge(const Map& m, i32 x, i32 y, Edge e) {
    if (e == kEdgeS) return m.has_tile(x, y) ? hedge_south(m.tile(x, y)) : 0;
    if (e == kEdgeW) return m.has_tile(x, y) ? hedge_west(m.tile(x, y)) : 0;
    if (e == kEdgeN) return m.has_tile(x, y + 1) ? hedge_south(m.tile(x, y + 1)) : 0;
    return m.has_tile(x + 1, y) ? hedge_west(m.tile(x + 1, y)) : 0;
}
// Is the hedge on this edge drawn (and does it count)? Only where both tiles beside it are open land:
// no road, track, station, depot, guideway or building on either (building over a field boundary
// leaves its bits, which come back when the land is cleared). `edge` kEdgeS..kEdgeW.
inline bool hedge_side_open(const Tile& t) {
    return t.road == 0 && t.track == 0 && t.station == 0 && t.depot == 0 && t.guide == 0 && (t.flags & kTileBlocked) == 0 && t.ground != static_cast<u8>(Ground::Water);
}
inline u8 hedge_drawn(const Map& m, i32 x, i32 y, Edge e) {
    const u8 k = hedge_on_edge(m, x, y, e);
    if (k == 0 || !m.has_tile(x, y) || !hedge_side_open(m.tile(x, y))) return 0;
    const i32 nx = x + (e == kEdgeE ? 1 : e == kEdgeW ? -1 : 0), ny = y + (e == kEdgeN ? 1 : e == kEdgeS ? -1 : 0);
    if (m.has_tile(nx, ny) && !hedge_side_open(m.tile(nx, ny))) return 0;
    return k;
}
// The diagonal's kind as drawn (the tile must be open land).
inline u8 hedge_diagonal_drawn(const Map& m, i32 x, i32 y, bool* nw_se = nullptr) {
    if (!m.has_tile(x, y) || !hedge_side_open(m.tile(x, y))) return 0;
    return hedge_diagonal(m.tile(x, y), nw_se);
}
// Does a hedgerow (kHedgeRow) carry a standard tree on this tile's edge (kEdgeS, kEdgeW, or 4 the
// diagonal)? Keyed by place, so the engine and the core agree without storing it: about one in five.
inline bool hedge_tree_at(i32 x, i32 y, int edge) {
    u32 h = static_cast<u32>(x) * 0x9E3779B1u ^ static_cast<u32>(y) * 0x85EBCA77u ^ static_cast<u32>(edge) * 0xC2B2AE3Du;
    h ^= h >> 15;
    h *= 0x2C1B3C6Du;
    h ^= h >> 12;
    return h % 5u == 0;
}

} // namespace wb
