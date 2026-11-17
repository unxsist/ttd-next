// The road in eight directions (docs/core/api.md 24, docs/mechanics/14-road-vehicles.md 8): pieces
// from a tile's arms, big road curves, kinks and their fillets, and the lane length of a vehicle's
// steps. Integer millimetres throughout: the simulation measures with this and the screen draws it.
#include <algorithm>

#include "wb/road.h"

namespace wb {

namespace road_geom_impl {

constexpr i64 kTan22 = 414214;   // tan(22.5 degrees), ppm
constexpr i64 kPi8 = 392699;     // pi / 8, ppm
constexpr i64 kPi4 = 785398;

int road_cls_of(const Map& m, u32 tile) { return road_class(m.tile_at(tile).road); }

bool across(const Map& m, u32 tile, u8 edge, u32& out) {
    const i32 x = m.tile_x(tile) + kEdgeDx[edge];
    const i32 y = m.tile_y(tile) + kEdgeDy[edge];
    if (!m.has_tile(x, y)) return false;
    out = m.tile_index(x, y);
    return true;
}

// The half of a fillet's lane arc that lies in one step (mm).
// The part of a fillet's lane arc that lies in one step of base length `base`: the step covers
// min(t - d, base) of the fillet's 2 t of tangent (its node d beyond the step's end).
i64 part_arc(i32 base, i32 t, i32 d, i32 turn, i32 lane) {
    if (turn == 0 || t <= 0 || d >= t) return 0;
    const i64 r = road_fillet_radius_mm(t, turn);
    const i64 rl = max_of<i64>(0, r + (turn > 0 ? lane : -lane));
    return rl * abs_of(turn) * kPi8 / 1000000 * min_of(t - d, base) / t;
}

// The plain piece on the map beyond edge `edge` of `tile`, travelled away from it (forward) or towards it.
bool plain_beyond(const Map& m, u32 tile, u8 edge, bool forward, RoadStep& out) {
    u32 nb = 0;
    if (!across(m, tile, edge, nb)) return false;
    if (!m.road_bridge_ends.empty() && road_bridge_end_at(m, 2 * m.tile_x(tile) + kEdgeHx[edge], 2 * m.tile_y(tile) + kEdgeHy[edge])) return false; // a bridge goes on there
    const u16 road = m.tile_at(nb).road;
    if (road_class(road) == kRoadNone || road_arm_count(road) != 2) return false;
    const u8 back = static_cast<u8>((edge + 2) & 3u);
    if ((road & (1u << back)) == 0) return false;
    const u8 other = road_first_arm(road & 0xFu & ~(1u << back));
    out = RoadStep();
    out.tile = nb;
    out.entry = forward ? back : other;
    out.exit = forward ? other : back;
    out.move = road_move_of(out.entry, out.exit);
    return true;
}

} // namespace road_geom_impl

bool road_piece_between(const Map& map, i32 hx0, i32 hy0, i32 hx1, i32 hy1, PieceRef& out) {
    const i32 sx = hx0 + hx1;
    const i32 sy = hy0 + hy1;
    if (sx < 0 || sy < 0) return false;
    const i32 tx = sx / 4;
    const i32 ty = sy / 4;
    if (!map.has_tile(tx, ty)) return false;
    const auto edge_at = [&](i32 hx, i32 hy, int& e) {
        for (int k = 0; k < 4; ++k)
            if (kEdgeHx[k] == hx - 2 * tx && kEdgeHy[k] == hy - 2 * ty) {
                e = k;
                return true;
            }
        return false;
    };
    int a = 0, b = 0;
    if (!edge_at(hx0, hy0, a) || !edge_at(hx1, hy1, b) || a == b) return false;
    const u16 road = map.tile(tx, ty).road;
    if (road_class(road) == kRoadNone || (road & (1u << a)) == 0 || (road & (1u << b)) == 0) return false;
    u32 dir = 0;
    const int p = road_piece_of(static_cast<u8>(a), static_cast<u8>(b), &dir);
    if (p < 0) return false;
    out = make_ref(map.tile_index(tx, ty), kLayerSurface, static_cast<Piece>(p), dir);
    return true;
}

bool road_curve_nodes(const TrackCurve& c, std::vector<std::pair<i32, i32>>& nodes, i32* len_mm, i32* tangent_mm) {
    // The track's own walk (track.cpp curve_walk), on nodes alone: at each node the piece that stays closest
    // to the smooth line (the line in, the arc, the line out), from A (whole steps back from the corner, at
    // least the tangent) to B (the same on the line out).
    constexpr i64 kUx[8] = {0, 707107, 1000000, 707107, 0, -707107, -1000000, -707107};
    constexpr i64 kUy[8] = {1000000, 707107, 0, -707107, -1000000, -707107, 0, 707107};
    constexpr i64 kPpm = 1000000;
    const auto step_mm = [](int h) -> i64 { return (h & 1) != 0 ? kDiagonalMm : kStraightMm; };
    const auto step_nmm = [](int h) -> i64 { return (h & 1) != 0 ? 5656854249LL : 8000000000LL; };
    const auto leaves = [](i32 hx, int h) { return (h & 1) != 0 || ((h == 0 || h == 4) ? (hx & 1) != 0 : (hx & 1) == 0); };
    nodes.clear();
    if ((c.turn != 1 && c.turn != -1) || c.heading > 7 || c.radius_mm < 1000 || c.radius_mm > kRoadCurveMaxRadiusMm) return false;
    const int hin = c.heading;
    const int hout = (hin + c.turn) & 7;
    const i64 r = c.radius_mm;
    const i64 t = r * kTan22Ppm / kPpm;
    const i64 px = static_cast<i64>(c.hx) * kHalfTileMm, py = static_cast<i64>(c.hy) * kHalfTileMm;
    const i64 t1x = px - t * kUx[hin] / kPpm, t1y = py - t * kUy[hin] / kPpm;
    const i64 t2x = px + t * kUx[hout] / kPpm, t2y = py + t * kUy[hout] / kPpm;
    const int side = (hin + (c.turn > 0 ? 2 : 6)) & 7;
    const i64 cx = t1x + r * kUx[side] / kPpm, cy = t1y + r * kUy[side] / kPpm;
    const auto off = [&](i32 hx, i32 hy) -> i64 {
        const i64 x = static_cast<i64>(hx) * kHalfTileMm, y = static_cast<i64>(hy) * kHalfTileMm;
        if ((x - t1x) * kUx[hin] + (y - t1y) * kUy[hin] <= 0) return abs_of((x - t1x) * kUy[hin] - (y - t1y) * kUx[hin]) / kPpm;
        if ((x - t2x) * kUx[hout] + (y - t2y) * kUy[hout] >= 0) return abs_of((x - t2x) * kUy[hout] - (y - t2y) * kUx[hout]) / kPpm;
        return abs_of(isqrt64((x - cx) * (x - cx) + (y - cy) * (y - cy)) - r);
    };
    const i64 ka = (t * 1000000 + step_nmm(hin) - 1) / step_nmm(hin);
    i32 x = c.hx - static_cast<i32>(ka) * kHeadingHx[hin];
    i32 y = c.hy - static_cast<i32>(ka) * kHeadingHy[hin];
    nodes.push_back({x, y});
    int hc = hin;
    for (int n = 0; n < 4096; ++n) {
        if (n > 0 && hc == hout) {
            const i64 dx = x - c.hx, dy = y - c.hy;
            const bool on_line = dx * kHeadingHy[hout] - dy * kHeadingHx[hout] == 0;
            const i64 along = dx * kHeadingHx[hout] + dy * kHeadingHy[hout];
            const i64 kb = along / (kHeadingHx[hout] * kHeadingHx[hout] + kHeadingHy[hout] * kHeadingHy[hout]);
            if (on_line && along > 0 && kb * step_nmm(hout) >= t * 1000000) {
                if (len_mm != nullptr) *len_mm = static_cast<i32>(ka * step_mm(hin) - t + r * kQuarterPiPpm / kPpm + kb * step_mm(hout) - t);
                if (tangent_mm != nullptr) *tangent_mm = static_cast<i32>(t);
                return true;
            }
        }
        int best = -1;
        i64 best_off = 0;
        for (const int h : {hc, hc == hin ? hout : hin}) {
            if (!leaves(x, h)) continue;
            const i64 o = off(x + kHeadingHx[h], y + kHeadingHy[h]);
            if (best < 0 || o < best_off) {
                best = h;
                best_off = o;
            }
        }
        if (best < 0) return false;
        x += kHeadingHx[best];
        y += kHeadingHy[best];
        hc = best;
        nodes.push_back({x, y});
    }
    return false;
}

bool road_curve_walk(const Map& map, const TrackCurve& c, CurveInfo& out) {
    out = CurveInfo();
    std::vector<std::pair<i32, i32>> nodes;
    i32 len = 0, tangent = 0;
    if (!road_curve_nodes(c, nodes, &len, &tangent)) return false;
    for (std::size_t i = 0; i + 1 < nodes.size(); ++i) {
        PieceRef pr = 0;
        if (!road_piece_between(map, nodes[i].first, nodes[i].second, nodes[i + 1].first, nodes[i + 1].second, pr)) {
            out.pieces.clear();
            return false;
        }
        out.pieces.push_back(pr);
    }
    out.ahx = nodes.front().first;
    out.ahy = nodes.front().second;
    out.bhx = nodes.back().first;
    out.bhy = nodes.back().second;
    out.len_mm = len;
    out.tangent_mm = tangent;
    out.cum.assign(1, 0);
    for (const u32 p : out.pieces) out.cum.push_back(out.cum.back() + ref_base_len(p));
    out.ok = !out.pieces.empty();
    return out.ok;
}

void Map::rebuild_road_curves() {
    road_curve_info.assign(road_curves.size(), CurveInfo());
    road_curve_index.clear();
    for (std::size_t i = 0; i < road_curves.size(); ++i) {
        if (road_curves[i].radius_mm <= 0 || !road_curve_walk(*this, road_curves[i], road_curve_info[i])) continue; // (a hole: taken away)
        for (std::size_t k = 0; k < road_curve_info[i].pieces.size(); ++k)
            road_curve_index.push_back({ref_key(road_curve_info[i].pieces[k]), static_cast<u32>(i << 16 | k)});
    }
    std::sort(road_curve_index.begin(), road_curve_index.end());
}

void Map::rebuild_road_bridges() {
    road_bridge_ends.clear();
    for (std::size_t i = 0; i < road_bridges.size(); ++i) {
        const RoadBridge& b = road_bridges[i];
        if (b.pieces == 0) continue; // taken away (its index stays, so vehicles' steps keep theirs)
        i32 bx = 0, by = 0;
        road_bridge_node(b, b.pieces, bx, by);
        road_bridge_ends.push_back({(static_cast<u32>(b.hy & 0xFFFF) << 16) | static_cast<u32>(b.hx & 0xFFFF), static_cast<u32>(i << 1)});
        road_bridge_ends.push_back({(static_cast<u32>(by & 0xFFFF) << 16) | static_cast<u32>(bx & 0xFFFF), static_cast<u32>(i << 1 | 1u)});
    }
    std::sort(road_bridge_ends.begin(), road_bridge_ends.end());
}

i32 road_bridge_from(const Map& map, i32 hx, i32 hy, u32 heading, bool* from_b) {
    const u32 key = (static_cast<u32>(hy & 0xFFFF) << 16) | static_cast<u32>(hx & 0xFFFF);
    for (auto it = std::lower_bound(map.road_bridge_ends.begin(), map.road_bridge_ends.end(), std::pair<u32, u32>{key, 0u});
         it != map.road_bridge_ends.end() && it->first == key; ++it) {
        const u32 i = it->second >> 1;
        const bool b_end = (it->second & 1u) != 0;
        const u32 h = b_end ? (map.road_bridges[i].heading + 4u) & 7u : map.road_bridges[i].heading;
        if (h != (heading & 7u)) continue;
        if (from_b != nullptr) *from_b = b_end;
        return static_cast<i32>(i);
    }
    return -1;
}

void Map::rebuild_road_links() {
    road_link_starts.clear();
    for (std::size_t i = 0; i < road_links.size(); ++i) {
        const RoadLink& l = road_links[i];
        if (l.len_mm <= 0) continue; // taken away (its index stays)
        road_link_starts.push_back({(static_cast<u32>(l.ay & 0xFFFF) << 16) | static_cast<u32>(l.ax & 0xFFFF), static_cast<u32>(i)});
    }
    std::sort(road_link_starts.begin(), road_link_starts.end());
}

i32 road_link_from(const Map& map, i32 hx, i32 hy, u32 heading) {
    const u32 key = (static_cast<u32>(hy & 0xFFFF) << 16) | static_cast<u32>(hx & 0xFFFF);
    for (auto it = std::lower_bound(map.road_link_starts.begin(), map.road_link_starts.end(), std::pair<u32, u32>{key, 0u});
         it != map.road_link_starts.end() && it->first == key; ++it)
        if (map.road_links[it->second].heading == (heading & 7u)) return static_cast<i32>(it->second);
    return -1;
}

i32 road_link_len_mm(const RoadLink& l) {
    // The lane eases sideways by D over the run L as D (3 t^2 - 2 t^3); 16 chords, whole millimetres.
    constexpr i64 kUx[8] = {0, 707107, 1000000, 707107, 0, -707107, -1000000, -707107};
    constexpr i64 kUy[8] = {1000000, 707107, 0, -707107, -1000000, -707107, 0, 707107};
    const i64 dx = static_cast<i64>(l.bx - l.ax) * kHalfTileMm, dy = static_cast<i64>(l.by - l.ay) * kHalfTileMm;
    const i64 along = (dx * kUx[l.heading] + dy * kUy[l.heading]) / 1000000;
    const i64 side = (dx * -kUy[l.heading] + dy * kUx[l.heading]) / 1000000 + l.lane_b_mm - l.lane_a_mm; // to the left
    i64 len = 0, pa = 0, pd = 0;
    for (i64 k = 1; k <= 16; ++k) {
        const i64 a = along * k / 16;
        const i64 d = side * (3 * k * k * 16 - 2 * k * k * k) / 4096;
        len += isqrt64((a - pa) * (a - pa) + (d - pd) * (d - pd));
        pa = a;
        pd = d;
    }
    return static_cast<i32>(len);
}

bool road_bridge_end_at(const Map& map, i32 hx, i32 hy) {
    const u32 key = (static_cast<u32>(hy & 0xFFFF) << 16) | static_cast<u32>(hx & 0xFFFF);
    const auto it = std::lower_bound(map.road_bridge_ends.begin(), map.road_bridge_ends.end(), std::pair<u32, u32>{key, 0u});
    return it != map.road_bridge_ends.end() && it->first == key;
}

bool road_link_end_at(const Map& map, i32 hx, i32 hy) {
    for (const RoadLink& l : map.road_links)
        if (l.len_mm > 0 && ((l.ax == hx && l.ay == hy) || (l.bx == hx && l.by == hy))) return true;
    return false;
}

i32 road_curve_at(const Map& map, u32 tile, int piece, i32* pos) {
    if (map.road_curve_index.empty() || piece < 0) return -1;
    const u32 key = ref_key(make_ref(tile, kLayerSurface, static_cast<Piece>(piece), 0));
    const auto it = std::lower_bound(map.road_curve_index.begin(), map.road_curve_index.end(), std::pair<u32, u32>{key, 0u});
    if (it == map.road_curve_index.end() || it->first != key) return -1;
    if (pos != nullptr) *pos = static_cast<i32>(it->second & 0xFFFFu);
    return static_cast<i32>(it->second >> 16);
}

i32 road_run_mm(const Map& map, u32 tile, int piece, u32 dir, bool forward) {
    using namespace road_geom_impl;
    if (piece < 0 || piece >= kPieceCount) return 0;
    const u32 h = kPieceHeading[piece][dir];
    i32 total = kPieceLenMm[piece];
    if (road_arm_count(map.tile_at(tile).road) != 2) return total; // a junction's piece is a run of its own
    u8 edge = static_cast<u8>(forward ? (dir == 0 ? kPieceEndB[piece] : kPieceEndA[piece]) : (dir == 0 ? kPieceEndA[piece] : kPieceEndB[piece]));
    u32 t = tile;
    while (total < kRoadRunCapMm) {
        u32 nb = 0;
        if (!across(map, t, edge, nb)) break;
        const u16 road = map.tile_at(nb).road;
        if (road_class(road) == kRoadNone || road_arm_count(road) != 2) break;
        const u8 back = static_cast<u8>((edge + 2) & 3u);
        if ((road & (1u << back)) == 0) break;
        const u8 other = road_first_arm(road & 0xFu & ~(1u << back));
        u32 qd = 0;
        const int q = forward ? road_piece_of(back, other, &qd) : road_piece_of(other, back, &qd);
        if (q < 0 || kPieceHeading[q][qd] != h) break;
        if (road_curve_at(map, nb, q) >= 0) break;
        total += kPieceLenMm[q];
        edge = other;
        t = nb;
    }
    return min_of(total, kRoadRunCapMm);
}

void road_kink(const Map& map, const RoadStep& a, const RoadStep& b, i32& turn, i32& tangent) {
    using namespace road_geom_impl;
    turn = 0;
    tangent = 0;
    if (!road_step_on_piece(a) || !road_step_on_piece(b)) return;
    u32 nb = 0;
    if (!across(map, a.tile, a.exit, nb) || nb != b.tile || b.entry != ((a.exit + 2) & 3u)) return;
    const u32 d = (road_step_heading(b) - road_step_heading(a)) & 7u;
    turn = d == 0 ? 0 : (d <= 2 ? static_cast<i32>(d) : (d >= 6 ? static_cast<i32>(d) - 8 : 0));
    if (turn == 0) return;
    u32 da = 0, db = 0;
    const int pa = road_piece_of(a.entry, a.exit, &da);
    const int pb = road_piece_of(b.entry, b.exit, &db);
    const i32 ca = road_curve_at(map, a.tile, pa);
    const i32 cb = road_curve_at(map, b.tile, pb);
    if (ca >= 0 && ca == cb) { // inside a big curve: the arc is the curve's own
        turn = 0;
        return;
    }
    if (ca >= 0 || cb >= 0) return; // a curve's end meeting another heading: a sharp corner
    const int cls = min_of(road_cls_of(map, a.tile), road_cls_of(map, b.tile));
    const i32 back = road_run_mm(map, a.tile, pa, da, false);
    const i32 fwd = road_run_mm(map, b.tile, pb, db, true);
    tangent = min_of(min_of(back / 2, fwd / 2), kRoadKinkCapMm[clamp_of(cls, 0, 5)]);
}

i32 road_lane_len_mm(i32 base, i32 t_in, i32 d_in, i32 turn_in, i32 t_out, i32 d_out, i32 turn_out, i32 lane) {
    using namespace road_geom_impl;
    const i32 a = turn_in != 0 ? clamp_of(t_in - d_in, 0, base) : 0;
    const i32 b = turn_out != 0 ? clamp_of(t_out - d_out, 0, base) : 0;
    return static_cast<i32>(max_of(0, base - a - b) + part_arc(base, t_in, d_in, turn_in, lane) + part_arc(base, t_out, d_out, turn_out, lane));
}

// ---- Roundabouts (night 5, roads tool): the lane lengths of present_road.cpp's ring, in integer millimetres --------
// The ring is one lane at 7.5 m round a 4 m island, driven clockwise; it is joined 30 degrees past each arm and left
// 30 degrees before the next, so its sweep is 30 (left), 120 (straight on), 210 (right) or 300 degrees (round again).
// Onto and off it: an easy curve from the arm tile's far edge (12 m out) at the lane, the same both ways; measured on
// the drawing's own curve at lanes 0, 0.5, ... 3 m and taken between them.
namespace road_geom_impl {
constexpr i32 kRbRingMm[4] = {39270, 3927, 15708, 27489}; // by (entry - exit) & 3: round again, left, straight on, right
constexpr i32 kRbArmMm[7] = {7038, 6752, 6501, 6290, 6122, 6002, 5933};
bool rb_tile(const Map& map, i32 x, i32 y) {
    if (!map.has_tile(x, y)) return false;
    const u16 r = map.tile(x, y).road;
    return road_ordinary(r) && road_arm_count(r) == 4 && road_junction_kind(map, x, y) == RoadJunctionKind::Roundabout;
}
// The step's length when it is onto (an arm tile's straight into the ring), round, or off a roundabout; 0 otherwise.
i32 roundabout_len_mm(const Map& map, const RoadStep& s, i32 lane) {
    if (s.bridge != 0 || s.tile >= map.tile_count() || s.move > kMoveTurn) return 0;
    const i32 x = map.tile_x(s.tile), y = map.tile_y(s.tile);
    if (rb_tile(map, x, y)) return kRbRingMm[(s.entry - s.exit) & 3];
    if (s.move != kMoveStraight) return 0;
    const bool to = rb_tile(map, x + kEdgeDx[s.exit & 3], y + kEdgeDy[s.exit & 3]);
    const bool from = rb_tile(map, x + kEdgeDx[s.entry & 3], y + kEdgeDy[s.entry & 3]);
    if (to == from) return 0; // neither, or an arm between two roundabouts: a plain straight
    const i32 l = clamp_of(lane, 0, 3000);
    const i32 k = min_of(l / 500, 5), f = l - k * 500;
    return kRbArmMm[k] + (kRbArmMm[k + 1] - kRbArmMm[k]) * f / 500;
}
} // namespace road_geom_impl

void road_fill_step(const Map& map, const RoadStep* prev, RoadStep& s, const RoadStep* next, i32 lane) {
    using namespace road_geom_impl;
    // night 5 (roads tool): a roundabout's steps are the ring's lane (present_road.cpp draws them by their fraction)
    if (const i32 rb = road_geom_impl::roundabout_len_mm(map, s, lane); rb > 0) {
        s.turn_in = s.turn_out = 0;
        s.k_in = s.k_out = s.d_in = s.d_out = 0;
        s.curve = s.cpos = 0;
        s.len = static_cast<u16>(rb);
        s.rmin_mm = map.has_tile(map.tile_x(s.tile), map.tile_y(s.tile)) && road_geom_impl::rb_tile(map, map.tile_x(s.tile), map.tile_y(s.tile)) ? 7500 : 10000;
        return;
    }
    s.turn_in = s.turn_out = 0;
    s.k_in = s.k_out = 0;
    s.d_in = s.d_out = 0;
    s.curve = 0;
    s.cpos = 0;
    s.rmin_mm = 0;
    if (s.move == kMoveLink) { // a slip-road link: its own length
        s.len = s.bridge != 0 && s.bridge <= map.road_links.size() ? static_cast<u16>(min_of(map.road_links[s.bridge - 1u].len_mm, 65535)) : 1;
        s.rmin_mm = 0;
        return;
    }
    if (!road_step_on_piece(s)) {
        s.len = kMoveLenMm[s.move];
        return;
    }
    if (s.bridge != 0) { // on a bridge: straight on, its own length
        s.len = static_cast<u16>(kPieceLenMm[road_piece_of(s.entry, s.exit)]);
        return;
    }
    u32 dir = 0;
    const int p = road_piece_of(s.entry, s.exit, &dir);
    if (road_is_motorway(map.tile_at(s.tile).road)) lane = 0; // a motorway's lanes are measured on its centre line (its curves are wide)
    i32 pos = 0;
    const i32 c = road_curve_at(map, s.tile, p, &pos);
    if (c >= 0 && map.road_curve_info[static_cast<std::size_t>(c)].ok) {
        const CurveInfo& info = map.road_curve_info[static_cast<std::size_t>(c)];
        const TrackCurve& tc = map.road_curves[static_cast<std::size_t>(c)];
        const bool along = info.pieces[static_cast<std::size_t>(pos)] == make_ref(s.tile, kLayerSurface, static_cast<Piece>(p), dir);
        const i32 turn = along ? tc.turn : -tc.turn;
        const i64 total = road_curve_lane_len_mm(info, turn, lane);
        const i64 sum = info.cum.back();
        s.curve = static_cast<u16>(c + 1);
        s.cpos = static_cast<u16>(pos);
        s.len = static_cast<u16>(total * info.cum[static_cast<std::size_t>(pos) + 1] / sum - total * info.cum[static_cast<std::size_t>(pos)] / sum);
        s.rmin_mm = tc.radius_mm + (turn > 0 ? lane : -lane);
        return;
    }
    // The kink behind whose fillet reaches into it: at its entry node (with the step before it on the path),
    // or further back along a plain run of the same heading (the map's own pieces).
    i32 ti = 0, ki = 0, di = 0, to2 = 0, ko = 0, dout = 0;
    {
        RoadStep cur = s;
        i32 d = 0;
        for (int guard = 0; guard < 16; ++guard) {
            RoadStep before;
            if (d == 0) {
                if (prev == nullptr || !road_step_on_piece(*prev)) break;
                before = *prev;
            } else if (!plain_beyond(map, cur.tile, cur.entry, false, before)) {
                break;
            }
            i32 turn = 0, t = 0;
            road_kink(map, before, cur, turn, t);
            if (turn != 0) {
                if (t > d) {
                    ti = turn;
                    ki = t;
                    di = d;
                }
                break;
            }
            if (road_arm_count(map.tile_at(before.tile).road) != 2 || road_curve_at(map, before.tile, road_piece_of(before.entry, before.exit)) >= 0) break;
            u32 bd = 0;
            d += kPieceLenMm[road_piece_of(before.entry, before.exit, &bd)];
            if (d >= kRoadKinkCapMm[5]) break;
            cur = before;
        }
    }
    {
        RoadStep cur = s;
        i32 d = 0;
        for (int guard = 0; guard < 16; ++guard) {
            RoadStep after;
            if (d == 0) {
                if (next == nullptr || !road_step_on_piece(*next)) break;
                after = *next;
            } else if (!plain_beyond(map, cur.tile, cur.exit, true, after)) {
                break;
            }
            i32 turn = 0, t = 0;
            road_kink(map, cur, after, turn, t);
            if (turn != 0) {
                if (t > d) {
                    to2 = turn;
                    ko = t;
                    dout = d;
                }
                break;
            }
            if (road_arm_count(map.tile_at(after.tile).road) != 2 || road_curve_at(map, after.tile, road_piece_of(after.entry, after.exit)) >= 0) break;
            d += kPieceLenMm[road_piece_of(after.entry, after.exit)];
            if (d >= kRoadKinkCapMm[5]) break;
            cur = after;
        }
    }
    s.turn_in = static_cast<i8>(ti);
    s.k_in = static_cast<u16>(ki);
    s.d_in = static_cast<u16>(di);
    s.turn_out = static_cast<i8>(to2);
    s.k_out = static_cast<u16>(ko);
    s.d_out = static_cast<u16>(dout);
    s.len = static_cast<u16>(road_lane_len_mm(kPieceLenMm[p], ki, di, ti, ko, dout, to2, lane));
    i32 r = 0;
    for (int e = 0; e < 2; ++e) {
        const i32 t = e == 0 ? ki : ko;
        const i32 tu = e == 0 ? ti : to2;
        if (tu == 0) continue;
        const i32 rl = max_of(500, road_fillet_radius_mm(t, tu) + (tu > 0 ? lane : -lane));
        r = r == 0 ? rl : min_of(r, rl);
    }
    s.rmin_mm = r;
}

i64 road_curve_lane_len_mm(const CurveInfo& info, i32 turn, i32 lane) {
    return info.len_mm + (turn > 0 ? 1 : -1) * static_cast<i64>(lane) * road_geom_impl::kPi4 / 1000000;
}

void road_fill_geometry(const Map& map, std::vector<RoadStep>& path, std::size_t from, std::size_t to, i32 lane) {
    to = min_of(to, path.size());
    for (std::size_t i = from; i < to; ++i)
        road_fill_step(map, i > 0 ? &path[i - 1] : nullptr, path[i], i + 1 < path.size() ? &path[i + 1] : nullptr, lane);
}

// ---- The box rule's conflicts (docs/mechanics/14 8.3) ---------------------------------------------
namespace road_geom_impl {
// A movement's lane through a junction tile, from its lane end at the entry edge to its lane end at the
// exit edge (mm from the tile's south-west corner), keeping left.
void lane_ends(u8 entry, u8 exit, i64& ax, i64& ay, i64& bx, i64& by) {
    static constexpr i64 mx[4] = {4000, 8000, 4000, 0}, my[4] = {0, 4000, 8000, 4000};
    static constexpr i64 inx[4] = {0, -1, 0, 1}, iny[4] = {1, 0, -1, 0}; // heading in through each edge
    ax = mx[entry] - iny[entry] * 1500; // left of the heading in
    ay = my[entry] + inx[entry] * 1500;
    const i64 ox = -inx[exit], oy = -iny[exit]; // heading out through the exit edge
    bx = mx[exit] - oy * 1500;
    by = my[exit] + ox * 1500;
}
i64 cross_of(i64 ax, i64 ay, i64 bx, i64 by, i64 cx, i64 cy) { return (bx - ax) * (cy - ay) - (by - ay) * (cx - ax); }
bool lanes_cross(u8 e1, u8 x1, u8 e2, u8 x2) {
    i64 a[4], b[4];
    lane_ends(e1, x1, a[0], a[1], a[2], a[3]);
    lane_ends(e2, x2, b[0], b[1], b[2], b[3]);
    const i64 d1 = cross_of(a[0], a[1], a[2], a[3], b[0], b[1]);
    const i64 d2 = cross_of(a[0], a[1], a[2], a[3], b[2], b[3]);
    const i64 d3 = cross_of(b[0], b[1], b[2], b[3], a[0], a[1]);
    const i64 d4 = cross_of(b[0], b[1], b[2], b[3], a[2], a[3]);
    return ((d1 > 0 && d2 < 0) || (d1 < 0 && d2 > 0)) && ((d3 > 0 && d4 < 0) || (d3 < 0 && d4 > 0));
}
} // namespace road_geom_impl

bool road_movements_conflict(u16 road, u8 e1, u8 x1, u8 e2, u8 x2) {
    using namespace road_geom_impl;
    (void)road; // the lanes of a junction tile are the same whatever its other arms
    if (e1 == e2) return false;            // one behind the other in one lane (following keeps them apart)
    if (x1 == x2) return true;             // they merge into one lane
    if (e1 == x1 || e2 == x2) return true; // turning round in a junction blocks it
    struct Table {
        bool v[4][4][4][4] = {};
    };
    static const Table table = [] { // (thread-safe once; integer geometry, the same on every machine)
        Table t;
        for (int a = 0; a < 4; ++a)
            for (int b = 0; b < 4; ++b)
                for (int c = 0; c < 4; ++c)
                    for (int d = 0; d < 4; ++d)
                        t.v[a][b][c][d] = a != b && c != d && lanes_cross(static_cast<u8>(a), static_cast<u8>(b), static_cast<u8>(c), static_cast<u8>(d));
        return t;
    }();
    return table.v[e1 & 3][x1 & 3][e2 & 3][x2 & 3];
}

} // namespace wb
