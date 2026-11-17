// Track pieces, the connections between them, and the derived track graph.
//
// Each tile can hold six surface pieces: two straights between opposite edge
// midpoints and four diagonals between adjacent edge midpoints. A bridge deck
// or a tunnel adds one straight piece on its own layer. Pieces meet at tile
// edge midpoints ("nodes"); two pieces connect when they share a node at the
// same level and their headings differ by at most 45 degrees.
// See docs/core/design.md, "Track".
#pragma once

#include <vector>

#include "wb/map.h"
#include "wb/types.h"

namespace wb {

enum Piece : u8 {
    kPieceNS = 0, // south edge to north edge
    kPieceEW = 1, // west edge to east edge
    kPieceNE = 2, // north edge to east edge
    kPieceSE = 3, // south edge to east edge
    kPieceSW = 4, // south edge to west edge
    kPieceNW = 5, // north edge to west edge
    kPieceCount = 6
};

enum Layer : u8 { kLayerSurface = 0, kLayerBridge = 1, kLayerTunnel = 2, kLayerGuide = 3 }; // kLayerGuide: an elevated guideway (Tile::guide)

// A piece runs from end A to end B; direction 0 travels A to B, direction 1 B to A.
constexpr Edge kPieceEndA[kPieceCount] = {kEdgeS, kEdgeW, kEdgeN, kEdgeS, kEdgeS, kEdgeN};
constexpr Edge kPieceEndB[kPieceCount] = {kEdgeN, kEdgeE, kEdgeE, kEdgeE, kEdgeW, kEdgeW};
// Compass heading per piece and direction: 0 N, 1 NE, 2 E, 3 SE, 4 S, 5 SW, 6 W, 7 NW.
constexpr u8 kPieceHeading[kPieceCount][2] = {{0, 4}, {2, 6}, {3, 7}, {1, 5}, {7, 3}, {5, 1}};
constexpr i32 kPieceLenMm[kPieceCount] = {kStraightMm, kStraightMm, kDiagonalMm, kDiagonalMm, kDiagonalMm, kDiagonalMm};
// Edge midpoints in half-tile units relative to the tile's south-west corner.
constexpr int kEdgeHx[4] = {1, 2, 1, 0};
constexpr int kEdgeHy[4] = {0, 1, 2, 1};

constexpr u8 piece_bit(Piece p) { return static_cast<u8>(1u << p); }
constexpr bool piece_is_straight(Piece p) { return p == kPieceNS || p == kPieceEW; }
constexpr Piece axis_piece(u8 axis) { return axis == kAxisNS ? kPieceNS : kPieceEW; }

// ---- PieceRef: a directed track piece packed into 32 bits --------------------
// bit 0 direction, bits 1-3 piece, bits 4-5 layer, bits 6-31 tile index.
using PieceRef = u32;

constexpr PieceRef make_ref(u32 tile, Layer layer, Piece piece, u32 dir) {
    return (tile << 6) | (static_cast<u32>(layer) << 4) | (static_cast<u32>(piece) << 1) | (dir & 1u);
}
constexpr u32 ref_tile(PieceRef r) { return r >> 6; }
constexpr Layer ref_layer(PieceRef r) { return static_cast<Layer>((r >> 4) & 3u); }
constexpr Piece ref_piece(PieceRef r) { return static_cast<Piece>((r >> 1) & 7u); }
constexpr u32 ref_dir(PieceRef r) { return r & 1u; }
constexpr PieceRef ref_reverse(PieceRef r) { return r ^ 1u; }
constexpr PieceRef ref_key(PieceRef r) { return r & ~1u; } // the undirected piece
constexpr Edge ref_entry_edge(PieceRef r) { return ref_dir(r) != 0 ? kPieceEndB[ref_piece(r)] : kPieceEndA[ref_piece(r)]; }
constexpr Edge ref_exit_edge(PieceRef r) { return ref_dir(r) != 0 ? kPieceEndA[ref_piece(r)] : kPieceEndB[ref_piece(r)]; }
constexpr u32 ref_heading(PieceRef r) { return kPieceHeading[ref_piece(r)][ref_dir(r)]; }
constexpr i32 ref_base_len(PieceRef r) { return kPieceLenMm[ref_piece(r)]; }

// ---- Signals -------------------------------------------------------------------
// A signal belongs to a directed piece: it stands at the piece's exit node and faces trains
// travelling in that direction. A piece with a signal for one direction only is one-way.
constexpr int signal_slot(Layer layer, Piece piece) { return layer == kLayerSurface || layer == kLayerGuide ? piece : (layer == kLayerBridge ? 6 : 7); }
// The signal bits a layer's pieces keep: the guideway its own (Tile::guide_signals), the others Tile::signals.
constexpr u16 layer_signals(const Tile& t, Layer layer) { return layer == kLayerGuide ? t.guide_signals : t.signals; }
inline u16& layer_signals(Tile& t, Layer layer) { return layer == kLayerGuide ? t.guide_signals : t.signals; }
constexpr u16 signal_bit(Layer layer, Piece piece, u32 dir) { return static_cast<u16>(1u << (signal_slot(layer, piece) * 2 + static_cast<int>(dir & 1u))); }
constexpr u16 signal_bit(PieceRef r) { return signal_bit(ref_layer(r), ref_piece(r), ref_dir(r)); }
// Two surface pieces of one tile exclude each other unless they are the two diagonals that never touch.
constexpr bool pieces_conflict(Piece a, Piece b) {
    return a != b && !((a == kPieceNE && b == kPieceSW) || (a == kPieceSW && b == kPieceNE) || (a == kPieceSE && b == kPieceNW) || (a == kPieceNW && b == kPieceSE));
}
// A conflict piece: part of a turnout or a crossing. No signal stands on one, and no train
// may be made to wait on one.
constexpr bool surface_piece_in_conflict(u8 track_mask, Piece p) {
    for (int q = 0; q < kPieceCount; ++q)
        if ((track_mask & (1u << q)) != 0 && pieces_conflict(p, static_cast<Piece>(q))) return true;
    return false;
}

// 0 straight on, +1 a 45 degree turn to the right, -1 to the left, 2 not connectable.
constexpr int heading_turn(u32 from, u32 to) {
    const u32 d = (to - from) & 7u;
    return d == 0 ? 0 : (d == 1 ? 1 : (d == 7 ? -1 : 2));
}

struct RefList {
    PieceRef v[6] = {};
    int n = 0;
    void add(PieceRef r) {
        if (n < 6) v[n++] = r;
    }
};

bool piece_present(const Map& map, PieceRef r);
bool piece_has_signal(const Map& map, PieceRef r);    // a signal faces trains travelling along r
bool piece_one_way_against(const Map& map, PieceRef r); // r's piece is signalled for the other direction only
bool piece_in_conflict(const Map& map, PieceRef r);   // it shares its tile with a piece it crosses or joins
inline u8 piece_rail(const Map& map, PieceRef r) { return ref_layer(r) == kLayerGuide ? static_cast<u8>(kRailMaglev) : rail_of(map.tile_at(ref_tile(r)), ref_layer(r)); }
// May a train that needs `needs` (VehicleType::needs) run on track of `kind`? Maglevs only on
// guideway, everything else never on it; electric trains need wires, high-speed sets high-speed track.
constexpr bool rail_allows(u8 kind, u8 needs) { return needs == kRailMaglev ? kind == kRailMaglev : (kind != kRailMaglev && kind >= needs); }
// The highest speed the track itself allows, mm/s: plain 120 km/h, wired 160, high-speed 300, maglev 450.
constexpr i32 rail_speed_mm_s(u8 kind) { return kind == kRailPlain ? 33333 : (kind == kRailElectric ? 44444 : (kind == kRailHighSpeed ? 83333 : 125000)); }
// Height in millimetres of the track node where the piece meets edge e of its tile. Nodes are
// at whole metres, except along a climbing diagonal, where every other one is at a half.
i32 ref_node_mm(const Map& map, PieceRef r, Edge e);
inline i32 ref_entry_mm(const Map& map, PieceRef r) { return ref_node_mm(map, r, ref_entry_edge(r)); }
inline i32 ref_exit_mm(const Map& map, PieceRef r) { return ref_node_mm(map, r, ref_exit_edge(r)); }
// The same in whole metres, rounded down.
inline i32 ref_node_level(const Map& map, PieceRef r, Edge e) { return ref_node_mm(map, r, e) / 1000; }
inline i32 ref_entry_level(const Map& map, PieceRef r) { return ref_node_level(map, r, ref_entry_edge(r)); }
inline i32 ref_exit_level(const Map& map, PieceRef r) { return ref_node_level(map, r, ref_exit_edge(r)); }

// Every piece of tile (x, y) with a node at edge e at height z_mm, directed away from that edge.
void pieces_from_edge(const Map& map, i32 x, i32 y, Edge e, i32 z_mm, RefList& out);
// The pieces a train on r can continue onto beyond r's exit node.
void successors(const Map& map, PieceRef r, RefList& out);

// ---- Curves ----------------------------------------------------------------
// A "kink" is a 45 degree connection. How sharp it is, on screen and for the
// speed limit, depends on its spacing: the length of plain straight track on
// either side of it, up to the nearest other kink, junction or track end.
constexpr i32 kKinkSpacingCapMm = 64000; // speed stops improving beyond this
constexpr i32 kKinkTangentCapMm = 12400; // the fillet tangent never exceeds this
constexpr i64 kCurveAccelMmS2 = 6279;    // v_limit^2 = kCurveAccelMmS2 * spacing
// A fillet arc is shorter than the two tangents it replaces by this fraction
// of their length: 1 - (pi/4) / (2 tan(pi/8)), in parts per million.
constexpr i64 kArcShortenPpm = 51941;

i32 run_length(const Map& map, PieceRef first, i32 cap);
i32 kink_spacing(const Map& map, PieceRef arriving, PieceRef departing);
constexpr i32 kink_tangent_mm(i32 spacing) { return min_of(spacing / 2, kKinkTangentCapMm); }
inline i32 kink_speed_limit_mm_s(i32 spacing) { return static_cast<i32>(isqrt64(kCurveAccelMmS2 * spacing)); }

// ---- Big curves (docs/core/api.md 8.1) ------------------------------------------
// A TrackCurve (map.h) is a 45 degree turn of a given radius: the arc, tangent to the straight
// line in and the straight line out, with the staircase of grid pieces that follows it closest
// on the tiles. Trains run the arc's length and take its speed limit; the screen draws the arc.
constexpr i32 kCurveMinRadiusMm = 100000;      // the smallest big curve (ordinary track; a guideway: balance::kGuideMinRadiusMm)
constexpr i32 kCurveMaxRadiusMm = 4000000;
constexpr i64 kCurveAccelPerRadius = 5202;     // v^2 = this * radius (mm/s^2): the same rule as the kinks' fillets
constexpr i64 kTan22Ppm = 414214;              // tan(22.5 degrees), parts per million
constexpr i64 kQuarterPiPpm = 785398;
// Half-tile moves per heading (0 N .. 7 NW).
constexpr int kHeadingHx[8] = {0, 1, 2, 1, 0, -1, -2, -1};
constexpr int kHeadingHy[8] = {2, 1, 0, -1, -2, -1, 0, 1};
inline i32 curve_speed_limit_mm_s(i32 radius_mm) { return static_cast<i32>(isqrt64(kCurveAccelPerRadius * radius_mm)); }
// The directed piece from node (hx0, hy0) to the next node (hx1, hy1) on `layer`, or false.
bool piece_between_nodes(const Map& map, Layer layer, i32 hx0, i32 hy0, i32 hx1, i32 hy1, PieceRef& out);
// The staircase of a curve: from the last node A at or before the arc's start on the line in, to the
// first node B at or after its end on the line out. False when there is none (off the map, a
// radius out of range).
bool curve_walk(const Map& map, const TrackCurve& c, CurveInfo& out);
// Whether a guideway station stands within balance::kGuideNearStationTiles (1 km) of the tile under
// node (hx, hy): there trains are slowing for it, and a guideway may curve tighter.
bool near_guide_station(const Map& map, i32 hx, i32 hy);
// The smallest radius a big curve on `layer` may have with its corner at node (hx, hy) (mm):
// kCurveMinRadiusMm for track; for a guideway 400 m, or 200 m near a guideway station.
i32 curve_least_radius_mm(const Map& map, u8 layer, i32 hx, i32 hy);
// The tiles a big curve's drawn line passes over (Map::curve_cover_tiles): every tile some point of which lies
// within kCurveClearMm of the smooth line from its node A to its node B (straight in, the arc, straight out),
// appended to `out` (unsorted, no repeats from one curve). The staircase follows the arc only roughly, so
// the arc and the trains on it cross tiles that hold no piece of it; those are kept clear too. 2.5 m: half a
// carriage and a hand's breadth, less than the 2.83 m from a diagonal piece to the tile across its corner, so
// straight track keeps no more than its own tiles.
constexpr i32 kCurveClearMm = 2500;
void curve_cover(const Map& map, const TrackCurve& c, const CurveInfo& info, std::vector<u32>& out);
// The curve a piece belongs to (an index into Map::curves), or -1; `pos` its place along it.
i32 curve_at(const Map& map, PieceRef r, i32* pos = nullptr);
// A piece's share of its curve's length (mm): the curve's length spread over its pieces by their base lengths.
inline i32 curve_piece_len(const CurveInfo& c, std::size_t pos) {
    const i64 s = c.cum.back();
    return static_cast<i32>(static_cast<i64>(c.len_mm) * c.cum[pos + 1] / s - static_cast<i64>(c.len_mm) * c.cum[pos] / s);
}

// ---- Paths -----------------------------------------------------------------
// One step of a train's path. `len` is the length of the smooth centre line
// over this piece: the base length minus what the curve fillets cut off.
struct PathStep {
    PieceRef ref = 0;
    u16 len = 0;  // mm
    u16 kink = 0; // spacing (mm) of the kink at the entry node, 0 when the path runs straight on
    u16 radius_m = 0; // on a big curve: its radius in metres (its speed limit), else 0
};

// Fills `kink` for steps [from, end) and `len` for every step the new kinks can
// affect: the new steps and a few before them, but never one below `first_len`
// (steps a train has already passed keep the lengths it measured them with).
void finish_path_steps(const Map& map, std::vector<PathStep>& steps, std::size_t from, std::size_t first_len);

// ---- Track graph (derived from the map, rebuilt when track changes) ----------
// Nodes are directed pieces, edges are the allowed connections.
class TrackGraph {
public:
    // Rebuilds the graph. The pieces are gathered chunk by chunk, and a chunk the map has not
    // written since the last build is not read again (on a 32 km map a full read took 100 ms).
    void build(const Map& map);
    void forget(); // the next build reads every chunk (a map loaded or replaced)
    u32 directed_count() const { return static_cast<u32>(keys_.size() * 2); }
    u32 piece_count() const { return static_cast<u32>(keys_.size()); }
    i32 find(PieceRef ref) const; // dense directed index, or -1
    PieceRef ref_at(u32 d) const { return keys_[d >> 1] | (d & 1u); }
    u32 succ_first(u32 d) const { return first_[d]; }
    u32 succ_end(u32 d) const { return first_[d + 1]; }
    u32 succ(u32 k) const { return succ_[k]; }

private:
    std::vector<PieceRef> keys_; // undirected pieces in ascending order
    std::vector<u32> first_;
    std::vector<u32> succ_;
    // The pieces of each tile chunk as last read, and which copy and version of the chunk that was.
    std::vector<const void*> chunk_id_;
    std::vector<u64> chunk_ver_;
    std::vector<u32> chunk_at_;  // offset into chunk_keys_
    std::vector<u32> chunk_n_;
    std::vector<PieceRef> chunk_keys_;
};

// ---- Reservations (derived from the trains, rebuilt on load) ------------------
// A piece is held by at most one train. Two pieces of the same tile and layer
// exclude each other unless they are the two diagonals that never touch.
class Reservations {
public:
    void reset(u32 tile_count);
    bool can_reserve(PieceRef ref) const;
    bool try_reserve(PieceRef ref, u32 train_index);
    void release(PieceRef ref, u32 train_index);
    u32 holder(PieceRef ref) const; // train index holding exactly this piece, or kNoId
    u32 blocker(PieceRef ref) const; // train index holding this piece or one that excludes it, or kNoId

private:
    static constexpr std::size_t kSlotsPerTile = 6;
    // 6 per tile: surface, surface, bridge, tunnel, guideway, guideway. Kept in pages of 1,024
    // tiles that are made on the first reservation in them, so a 4,096-tile map with a railway in
    // one corner holds a few pages, not 400 MB (docs/core/api.md 21.5).
    static constexpr u32 kPageShift = 10;
    std::vector<std::vector<u32>> pages_;
    u32 get(std::size_t i) const {
        const std::vector<u32>& pg = pages_[i / (kSlotsPerTile << kPageShift)];
        return pg.empty() ? 0u : pg[i % (kSlotsPerTile << kPageShift)];
    }
    void set(std::size_t i, u32 v) {
        std::vector<u32>& pg = pages_[i / (kSlotsPerTile << kPageShift)];
        if (pg.empty()) {
            if (v == 0) return;
            pg.assign(kSlotsPerTile << kPageShift, 0u);
        }
        pg[i % (kSlotsPerTile << kPageShift)] = v;
    }
};

} // namespace wb
