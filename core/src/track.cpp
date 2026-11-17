#include "wb/track.h"
#include "wb/balance.h"

#include <algorithm>

namespace wb {

bool piece_present(const Map& map, PieceRef r) {
    const u32 ti = ref_tile(r);
    if (ti >= map.tile_count()) return false;
    const Tile& t = map.tile_at(ti);
    const Piece p = ref_piece(r);
    if (p >= kPieceCount) return false;
    switch (ref_layer(r)) {
    case kLayerSurface: return (t.track & piece_bit(p)) != 0;
    case kLayerBridge: return t.bridge != kAxisNone && axis_piece(t.bridge) == p;
    case kLayerTunnel: return t.tunnel != kAxisNone && axis_piece(t.tunnel) == p;
    case kLayerGuide: return (t.guide & piece_bit(p)) != 0;
    default: return false;
    }
}

bool piece_has_signal(const Map& map, PieceRef r) {
    const u32 ti = ref_tile(r);
    return ti < map.tile_count() && (layer_signals(map.tile_at(ti), ref_layer(r)) & signal_bit(r)) != 0;
}

bool piece_one_way_against(const Map& map, PieceRef r) {
    const u32 ti = ref_tile(r);
    if (ti >= map.tile_count()) return false;
    const u16 s = layer_signals(map.tile_at(ti), ref_layer(r));
    return (s & signal_bit(ref_reverse(r))) != 0 && (s & signal_bit(r)) == 0;
}

bool piece_in_conflict(const Map& map, PieceRef r) {
    if (ref_layer(r) == kLayerGuide) return surface_piece_in_conflict(map.tile_at(ref_tile(r)).guide, ref_piece(r));
    if (ref_layer(r) != kLayerSurface) return false;
    return surface_piece_in_conflict(map.tile_at(ref_tile(r)).track, ref_piece(r));
}

i32 ref_node_mm(const Map& map, PieceRef r, Edge e) {
    const u32 ti = ref_tile(r);
    const Tile& t = map.tile_at(ti);
    switch (ref_layer(r)) {
    case kLayerBridge: return t.bridge_level * kLevelMm;
    case kLayerTunnel: return t.tunnel_level * kLevelMm;
    case kLayerGuide: return formation_edge_mm(t.guide_form, t.guide_level, e);
    default: break;
    }
    return formation_edge_mm(t.formation, t.formation_level, e); // the formation, not the land
}

void pieces_from_edge(const Map& map, i32 x, i32 y, Edge e, i32 z_mm, RefList& out) {
    if (!map.has_tile(x, y)) return;
    const u32 ti = map.tile_index(x, y);
    const Tile& t = map.tile_at(ti);
    const i32 level = z_mm / kLevelMm;
    const bool whole = z_mm % kLevelMm == 0; // decks and bores are at whole metres
    if (t.track != 0) {
        if (formation_edge_mm(t.formation, t.formation_level, e) == z_mm) {
            for (int p = 0; p < kPieceCount; ++p) {
                if ((t.track & (1u << p)) == 0) continue;
                if (kPieceEndA[p] == e) out.add(make_ref(ti, kLayerSurface, static_cast<Piece>(p), 0));
                else if (kPieceEndB[p] == e) out.add(make_ref(ti, kLayerSurface, static_cast<Piece>(p), 1));
            }
        }
    }
    if (whole && t.bridge != kAxisNone && t.bridge_level == level) {
        const Piece p = axis_piece(t.bridge);
        if (kPieceEndA[p] == e) out.add(make_ref(ti, kLayerBridge, p, 0));
        else if (kPieceEndB[p] == e) out.add(make_ref(ti, kLayerBridge, p, 1));
    }
    if (whole && t.tunnel != kAxisNone && t.tunnel_level == level) {
        const Piece p = axis_piece(t.tunnel);
        if (kPieceEndA[p] == e) out.add(make_ref(ti, kLayerTunnel, p, 0));
        else if (kPieceEndB[p] == e) out.add(make_ref(ti, kLayerTunnel, p, 1));
    }
    if (t.guide != 0 && formation_edge_mm(t.guide_form, t.guide_level, e) == z_mm) { // an elevated guideway (it meets the ground where its height does)
        for (int p = 0; p < kPieceCount; ++p) {
            if ((t.guide & (1u << p)) == 0) continue;
            if (kPieceEndA[p] == e) out.add(make_ref(ti, kLayerGuide, static_cast<Piece>(p), 0));
            else if (kPieceEndB[p] == e) out.add(make_ref(ti, kLayerGuide, static_cast<Piece>(p), 1));
        }
    }
}

void successors(const Map& map, PieceRef r, RefList& out) {
    const u32 ti = ref_tile(r);
    const Edge e = ref_exit_edge(r);
    const i32 level = ref_node_mm(map, r, e);
    RefList cand;
    pieces_from_edge(map, map.tile_x(ti) + kEdgeDx[e], map.tile_y(ti) + kEdgeDy[e], opposite_edge(e), level, cand);
    const u32 h = ref_heading(r);
    const bool maglev = piece_rail(map, r) == kRailMaglev; // a guideway never joins ordinary track
    for (int i = 0; i < cand.n; ++i)
        if (heading_turn(h, ref_heading(cand.v[i])) != 2 && !piece_one_way_against(map, cand.v[i]) && (piece_rail(map, cand.v[i]) == kRailMaglev) == maglev)
            out.add(cand.v[i]);
}

i32 run_length(const Map& map, PieceRef first, i32 cap) {
    i32 len = 0;
    PieceRef cur = first;
    for (;;) {
        len += ref_base_len(cur);
        if (len >= cap) return cap;
        const u32 ti = ref_tile(cur);
        const i32 x = map.tile_x(ti);
        const i32 y = map.tile_y(ti);
        const Edge e = ref_exit_edge(cur);
        const i32 level = ref_node_mm(map, cur, e);
        RefList own;
        pieces_from_edge(map, x, y, e, level, own);
        RefList beyond;
        pieces_from_edge(map, x + kEdgeDx[e], y + kEdgeDy[e], opposite_edge(e), level, beyond);
        // The run continues only through a plain node: one piece on each side, straight on; and
        // it ends where a big curve begins (its own smooth line).
        if (own.n != 1 || beyond.n != 1 || ref_heading(beyond.v[0]) != ref_heading(cur)) return len;
        if (curve_at(map, beyond.v[0]) >= 0 && curve_at(map, beyond.v[0]) != curve_at(map, cur)) return len;
        cur = beyond.v[0];
    }
}

i32 kink_spacing(const Map& map, PieceRef arriving, PieceRef departing) {
    const i32 a = run_length(map, ref_reverse(arriving), kKinkSpacingCapMm);
    const i32 b = run_length(map, departing, kKinkSpacingCapMm);
    return min_of(a, b);
}

void finish_path_steps(const Map& map, std::vector<PathStep>& steps, std::size_t from, std::size_t first_len) {
    const std::size_t n = steps.size();
    if (from >= n) return;
    const bool any_curves = !map.curve_index.empty();
    for (std::size_t i = from; i < n; ++i) {
        steps[i].kink = 0;
        steps[i].radius_m = 0;
        const i32 ci = any_curves ? curve_at(map, steps[i].ref) : -1;
        if (ci >= 0) steps[i].radius_m = static_cast<u16>(min_of<i32>(65535, map.curves[static_cast<std::size_t>(ci)].radius_mm / 1000));
        if (i == 0) continue;
        const PieceRef a = steps[i - 1].ref;
        const PieceRef b = steps[i].ref;
        if (any_curves && (ci >= 0 || curve_at(map, a) >= 0)) continue; // a big curve's own line: no kinks in or at it
        if (ref_heading(a) != ref_heading(b)) steps[i].kink = static_cast<u16>(kink_spacing(map, a, b));
    }
    // A fillet reaches at most kKinkTangentCapMm from its node: three pieces.
    const std::size_t reach = 4;
    const std::size_t s0 = min_of(from, max_of(from > reach ? from - reach : 0, first_len));
    const std::size_t k0 = s0 > reach ? s0 - reach : 0;
    std::vector<i32> overlap(n - s0, 0);
    for (std::size_t i = max_of<std::size_t>(k0, 1); i < n; ++i) {
        if (steps[i].kink == 0) continue;
        const i32 t = kink_tangent_mm(steps[i].kink);
        i32 rem = t;
        for (std::size_t j = i; j-- > 0 && rem > 0;) {
            const i32 o = min_of(rem, ref_base_len(steps[j].ref));
            if (j >= s0) overlap[j - s0] += o;
            rem -= o;
        }
        rem = t;
        for (std::size_t j = i; j < n && rem > 0; ++j) {
            const i32 o = min_of(rem, ref_base_len(steps[j].ref));
            if (j >= s0) overlap[j - s0] += o;
            rem -= o;
        }
    }
    for (std::size_t j = s0; j < n; ++j) {
        i32 pos = 0;
        const i32 ci = any_curves ? curve_at(map, steps[j].ref, &pos) : -1;
        if (ci >= 0) { // on a big curve: its share of the curve's length
            steps[j].len = static_cast<u16>(curve_piece_len(map.curve_info[static_cast<std::size_t>(ci)], static_cast<std::size_t>(pos)));
            continue;
        }
        const i64 cut = (static_cast<i64>(overlap[j - s0]) * kArcShortenPpm + 500000) / 1000000;
        steps[j].len = static_cast<u16>(ref_base_len(steps[j].ref) - static_cast<i32>(cut));
    }
}

// ---- TrackGraph ------------------------------------------------------------

void TrackGraph::forget() {
    chunk_id_.clear();
    chunk_ver_.clear();
    chunk_at_.clear();
    chunk_n_.clear();
    chunk_keys_.clear();
}

void TrackGraph::build(const Map& map) {
    keys_.clear();
    first_.clear();
    succ_.clear();
    const i32 cxs = map.chunks_x();
    const i32 cys = map.chunks_y();
    const std::size_t chunks = static_cast<std::size_t>(cxs) * static_cast<std::size_t>(cys);
    if (chunk_id_.size() != chunks) {
        forget();
        chunk_id_.assign(chunks, nullptr);
        chunk_ver_.assign(chunks, 0);
        chunk_at_.assign(chunks, 0);
        chunk_n_.assign(chunks, 0);
    }
    std::vector<PieceRef> fresh;
    fresh.reserve(chunk_keys_.size() + 64);
    for (i32 cy = 0; cy < cys; ++cy)
        for (i32 cx = 0; cx < cxs; ++cx) {
            const std::size_t c = static_cast<std::size_t>(cy) * static_cast<std::size_t>(cxs) + static_cast<std::size_t>(cx);
            const u32 at = static_cast<u32>(fresh.size());
            if (chunk_id_[c] == map.chunk_id(cx, cy) && chunk_ver_[c] == map.chunk_version(cx, cy)) {
                fresh.insert(fresh.end(), chunk_keys_.begin() + chunk_at_[c], chunk_keys_.begin() + chunk_at_[c] + chunk_n_[c]);
            } else {
                const i32 x1 = min_of((cx + 1) * kMapChunk, map.width());
                const i32 y1 = min_of((cy + 1) * kMapChunk, map.height());
                for (i32 y = cy * kMapChunk; y < y1; ++y)
                    for (i32 x = cx * kMapChunk; x < x1; ++x) {
                        const Tile& t = map.tile(x, y);
                        if (t.track == 0 && t.bridge == kAxisNone && t.tunnel == kAxisNone && t.guide == 0) continue;
                        const u32 ti = map.tile_index(x, y);
                        for (int p = 0; p < kPieceCount; ++p)
                            if ((t.track & (1u << p)) != 0) fresh.push_back(make_ref(ti, kLayerSurface, static_cast<Piece>(p), 0));
                        if (t.bridge != kAxisNone) fresh.push_back(make_ref(ti, kLayerBridge, axis_piece(t.bridge), 0));
                        if (t.tunnel != kAxisNone) fresh.push_back(make_ref(ti, kLayerTunnel, axis_piece(t.tunnel), 0));
                        for (int p = 0; p < kPieceCount; ++p)
                            if ((t.guide & (1u << p)) != 0) fresh.push_back(make_ref(ti, kLayerGuide, static_cast<Piece>(p), 0));
                    }
                chunk_id_[c] = map.chunk_id(cx, cy);
                chunk_ver_[c] = map.chunk_version(cx, cy);
            }
            chunk_at_[c] = at;
            chunk_n_[c] = static_cast<u32>(fresh.size()) - at;
        }
    chunk_keys_ = fresh;
    keys_ = std::move(fresh);
    std::sort(keys_.begin(), keys_.end()); // (chunk by chunk is not tile order)
    const u32 dn = directed_count();
    first_.reserve(dn + 1);
    for (u32 d = 0; d < dn; ++d) {
        first_.push_back(static_cast<u32>(succ_.size()));
        RefList next;
        successors(map, ref_at(d), next);
        for (int i = 0; i < next.n; ++i) {
            const i32 idx = find(next.v[i]);
            if (idx >= 0) succ_.push_back(static_cast<u32>(idx));
        }
    }
    first_.push_back(static_cast<u32>(succ_.size()));
}

i32 TrackGraph::find(PieceRef ref) const {
    const PieceRef key = ref_key(ref);
    std::size_t lo = 0;
    std::size_t hi = keys_.size();
    while (lo < hi) {
        const std::size_t mid = (lo + hi) / 2;
        if (keys_[mid] < key) lo = mid + 1;
        else hi = mid;
    }
    if (lo == keys_.size() || keys_[lo] != key) return -1;
    return static_cast<i32>(lo * 2 + ref_dir(ref));
}

// ---- Reservations ----------------------------------------------------------

namespace track_impl {

constexpr bool pieces_disjoint(Piece a, Piece b) {
    return (a == kPieceNE && b == kPieceSW) || (a == kPieceSW && b == kPieceNE) || (a == kPieceSE && b == kPieceNW) ||
           (a == kPieceNW && b == kPieceSE);
}
constexpr u32 slot_value(Piece p, u32 train_index) { return (static_cast<u32>(p) << 28) | (train_index + 1u); }
constexpr Piece slot_piece(u32 v) { return static_cast<Piece>(v >> 28); }
constexpr u32 slot_train(u32 v) { return (v & 0x0FFFFFFFu) - 1u; }

} // namespace track_impl

void Reservations::reset(u32 tile_count) {
    pages_.clear();
    pages_.resize((static_cast<std::size_t>(tile_count) + (1u << kPageShift) - 1) >> kPageShift);
}

bool Reservations::can_reserve(PieceRef ref) const {
    const std::size_t base = static_cast<std::size_t>(ref_tile(ref)) * kSlotsPerTile;
    switch (ref_layer(ref)) {
    case kLayerBridge: return get(base + 2) == 0;
    case kLayerTunnel: return get(base + 3) == 0;
    default: break;
    }
    const Piece p = ref_piece(ref);
    const std::size_t pair = ref_layer(ref) == kLayerGuide ? 4 : 0; // the guideway's own pair
    for (std::size_t k = pair; k < pair + 2; ++k) {
        const u32 v = get(base + k);
        if (v != 0 && !track_impl::pieces_disjoint(track_impl::slot_piece(v), p)) return false;
    }
    return true;
}

bool Reservations::try_reserve(PieceRef ref, u32 train_index) {
    if (!can_reserve(ref)) return false;
    const std::size_t base = static_cast<std::size_t>(ref_tile(ref)) * kSlotsPerTile;
    const u32 v = track_impl::slot_value(ref_piece(ref), train_index);
    switch (ref_layer(ref)) {
    case kLayerBridge: set(base + 2, v); return true;
    case kLayerTunnel: set(base + 3, v); return true;
    default: break;
    }
    const std::size_t pair = ref_layer(ref) == kLayerGuide ? 4 : 0;
    if (get(base + pair) == 0) set(base + pair, v);
    else set(base + pair + 1, v);
    return true;
}

void Reservations::release(PieceRef ref, u32 train_index) {
    const std::size_t base = static_cast<std::size_t>(ref_tile(ref)) * kSlotsPerTile;
    const u32 v = track_impl::slot_value(ref_piece(ref), train_index);
    std::size_t lo = 0;
    std::size_t hi = 2;
    if (ref_layer(ref) == kLayerBridge) { lo = 2; hi = 3; }
    else if (ref_layer(ref) == kLayerTunnel) { lo = 3; hi = 4; }
    else if (ref_layer(ref) == kLayerGuide) { lo = 4; hi = 6; }
    for (std::size_t k = lo; k < hi; ++k) {
        if (get(base + k) == v) {
            set(base + k, 0);
            return;
        }
    }
}

u32 Reservations::blocker(PieceRef ref) const {
    const std::size_t base = static_cast<std::size_t>(ref_tile(ref)) * kSlotsPerTile;
    switch (ref_layer(ref)) {
    case kLayerBridge: return get(base + 2) != 0 ? track_impl::slot_train(get(base + 2)) : kNoId;
    case kLayerTunnel: return get(base + 3) != 0 ? track_impl::slot_train(get(base + 3)) : kNoId;
    default: break;
    }
    const Piece p = ref_piece(ref);
    const std::size_t pair = ref_layer(ref) == kLayerGuide ? 4 : 0;
    for (std::size_t k = pair; k < pair + 2; ++k) {
        const u32 v = get(base + k);
        if (v != 0 && !track_impl::pieces_disjoint(track_impl::slot_piece(v), p)) return track_impl::slot_train(v);
    }
    return kNoId;
}

u32 Reservations::holder(PieceRef ref) const {
    const std::size_t base = static_cast<std::size_t>(ref_tile(ref)) * kSlotsPerTile;
    std::size_t lo = 0;
    std::size_t hi = 2;
    if (ref_layer(ref) == kLayerBridge) { lo = 2; hi = 3; }
    else if (ref_layer(ref) == kLayerTunnel) { lo = 3; hi = 4; }
    else if (ref_layer(ref) == kLayerGuide) { lo = 4; hi = 6; }
    for (std::size_t k = lo; k < hi; ++k) {
        const u32 v = get(base + k);
        if (v != 0 && track_impl::slot_piece(v) == ref_piece(ref)) return track_impl::slot_train(v);
    }
    return kNoId;
}

} // namespace wb

// ---- Big curves --------------------------------------------------------------

namespace wb {

namespace curve_impl {
constexpr i64 kUx[8] = {0, 707107, 1000000, 707107, 0, -707107, -1000000, -707107}; // unit vectors, ppm
constexpr i64 kUy[8] = {1000000, 707107, 0, -707107, -1000000, -707107, 0, 707107};
constexpr i64 kPpm = 1000000;
// Node to node along a heading, mm: the pieces' base lengths.
constexpr i64 step_mm(int h) { return (h & 1) != 0 ? kDiagonalMm : kStraightMm; }
// The same exactly, in millionths of a millimetre (a diagonal is 4 m times the root of 2).
constexpr i64 step_nmm(int h) { return (h & 1) != 0 ? 5656854249LL : 8000000000LL; }
// Can a piece leave node (hx, hy) with heading h? Straight north-south pieces leave the middle of a
// south or north edge, east-west ones of an east or west edge; diagonals any node.
constexpr bool leaves(i32 hx, int h) { return (h & 1) != 0 || ((h == 0 || h == 4) ? (hx & 1) != 0 : (hx & 1) == 0); }
} // namespace curve_impl

bool piece_between_nodes(const Map& map, Layer layer, i32 hx0, i32 hy0, i32 hx1, i32 hy1, PieceRef& out) {
    const i32 sx = hx0 + hx1;
    const i32 sy = hy0 + hy1;
    if (sx < 0 || sy < 0) return false;
    const i32 tx = sx / 4;
    const i32 ty = sy / 4;
    if (!map.has_tile(tx, ty)) return false;
    const auto edge_at = [&](i32 hx, i32 hy, Edge& e) {
        const i32 rx = hx - 2 * tx;
        const i32 ry = hy - 2 * ty;
        for (int k = 0; k < 4; ++k)
            if (kEdgeHx[k] == rx && kEdgeHy[k] == ry) {
                e = static_cast<Edge>(k);
                return true;
            }
        return false;
    };
    Edge a = kEdgeS;
    Edge b = kEdgeS;
    if (!edge_at(hx0, hy0, a) || !edge_at(hx1, hy1, b) || a == b) return false;
    for (int p = 0; p < kPieceCount; ++p) {
        if (kPieceEndA[p] == a && kPieceEndB[p] == b) out = make_ref(map.tile_index(tx, ty), layer, static_cast<Piece>(p), 0);
        else if (kPieceEndB[p] == a && kPieceEndA[p] == b) out = make_ref(map.tile_index(tx, ty), layer, static_cast<Piece>(p), 1);
        else continue;
        return true;
    }
    return false;
}

bool near_guide_station(const Map& map, i32 hx, i32 hy) {
    const i32 r = balance::kGuideNearStationTiles;
    const i32 cx = hx / 2;
    const i32 cy = hy / 2;
    const i32 x0 = max_of(0, cx - r);
    const i32 y0 = max_of(0, cy - r);
    const i32 x1 = min_of(map.width() - 1, cx + r);
    const i32 y1 = min_of(map.height() - 1, cy + r);
    for (i32 y = y0; y <= y1; ++y)
        for (i32 x = x0; x <= x1; ++x) {
            const Tile& t = map.tile(x, y);
            if (t.station != 0 && t.guide != 0) return true;
        }
    return false;
}

i32 curve_least_radius_mm(const Map& map, u8 layer, i32 hx, i32 hy) {
    if (layer != kLayerGuide) return kCurveMinRadiusMm;
    return near_guide_station(map, hx, hy) ? balance::kGuideNearMinRadiusMm : balance::kGuideMinRadiusMm;
}

bool curve_walk(const Map& map, const TrackCurve& c, CurveInfo& out) {
    using namespace curve_impl;
    out = CurveInfo();
    if ((c.turn != 1 && c.turn != -1) || c.heading > 7 || c.radius_mm < 1000 || c.radius_mm > kCurveMaxRadiusMm) return false;
    if (c.layer != kLayerSurface && c.layer != kLayerGuide) return false;
    const int hin = c.heading;
    const int hout = (hin + c.turn) & 7;
    const i64 r = c.radius_mm;
    const i64 t = r * kTan22Ppm / kPpm;
    const i64 px = static_cast<i64>(c.hx) * kHalfTileMm;
    const i64 py = static_cast<i64>(c.hy) * kHalfTileMm;
    const i64 t1x = px - t * kUx[hin] / kPpm;
    const i64 t1y = py - t * kUy[hin] / kPpm;
    const i64 t2x = px + t * kUx[hout] / kPpm;
    const i64 t2y = py + t * kUy[hout] / kPpm;
    const int side = (hin + (c.turn > 0 ? 2 : 6)) & 7; // towards the centre
    const i64 cx = t1x + r * kUx[side] / kPpm;
    const i64 cy = t1y + r * kUy[side] / kPpm;
    // How far a node lies from the smooth line (mm): the line in before the arc, the arc, the line out after it.
    const auto off = [&](i32 hx, i32 hy) -> i64 {
        const i64 x = static_cast<i64>(hx) * kHalfTileMm;
        const i64 y = static_cast<i64>(hy) * kHalfTileMm;
        if ((x - t1x) * kUx[hin] + (y - t1y) * kUy[hin] <= 0) return abs_of((x - t1x) * kUy[hin] - (y - t1y) * kUx[hin]) / kPpm;
        if ((x - t2x) * kUx[hout] + (y - t2y) * kUy[hout] >= 0) return abs_of((x - t2x) * kUy[hout] - (y - t2y) * kUx[hout]) / kPpm;
        return abs_of(isqrt64((x - cx) * (x - cx) + (y - cy) * (y - cy)) - r);
    };
    // A: whole steps back from the corner along the line in, at least the tangent.
    const i64 ka = (t * 1000000 + step_nmm(hin) - 1) / step_nmm(hin);
    i32 x = c.hx - static_cast<i32>(ka) * kHeadingHx[hin];
    i32 y = c.hy - static_cast<i32>(ka) * kHeadingHy[hin];
    out.ahx = x;
    out.ahy = y;
    int hc = hin;
    for (int n = 0; n < 4096; ++n) {
        // B: on the line out, at least the tangent beyond the corner, arrived along it.
        if (n > 0 && hc == hout) {
            const i64 dx = x - c.hx;
            const i64 dy = y - c.hy;
            const bool on_line = dx * kHeadingHy[hout] - dy * kHeadingHx[hout] == 0;
            const i64 along = dx * kHeadingHx[hout] + dy * kHeadingHy[hout]; // in units of half a step
            const i64 kb = along / (kHeadingHx[hout] * kHeadingHx[hout] + kHeadingHy[hout] * kHeadingHy[hout]);
            if (on_line && along > 0 && kb * step_nmm(hout) >= t * 1000000) {
                out.bhx = x;
                out.bhy = y;
                out.tangent_mm = static_cast<i32>(t);
                out.len_mm = static_cast<i32>(ka * step_mm(hin) - t + r * kQuarterPiPpm / kPpm + kb * step_mm(hout) - t);
                out.cum.assign(1, 0);
                for (const u32 p : out.pieces) out.cum.push_back(out.cum.back() + ref_base_len(p));
                out.ok = true;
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
        PieceRef pr = 0;
        const i32 nx = x + kHeadingHx[best];
        const i32 ny = y + kHeadingHy[best];
        if (!piece_between_nodes(map, static_cast<Layer>(c.layer), x, y, nx, ny, pr)) return false;
        out.pieces.push_back(pr);
        x = nx;
        y = ny;
        hc = best;
    }
    return false;
}

namespace curve_impl {
// A curve's smooth line in map millimetres: A to T1 straight, the arc about (cx, cy) to T2, straight on to B.
struct ArcLine {
    i64 ax, ay, t1x, t1y, t2x, t2y, bx, by, cx, cy, r;
    int hin, hout;
};

i64 seg_dist(i64 x, i64 y, i64 x0, i64 y0, i64 x1, i64 y1) {
    const i64 dx = x1 - x0;
    const i64 dy = y1 - y0;
    const i64 qx = x - x0;
    const i64 qy = y - y0;
    const i64 len2 = dx * dx + dy * dy;
    const i64 along = qx * dx + qy * dy;
    if (len2 == 0 || along <= 0) return isqrt64(qx * qx + qy * qy);
    if (along >= len2) return isqrt64((x - x1) * (x - x1) + (y - y1) * (y - y1));
    return abs_of(qx * dy - qy * dx) / max_of<i64>(1, isqrt64(len2));
}

// How far a point lies from the line (mm): the true distance, so it changes no faster than the point moves.
i64 line_dist(const ArcLine& l, i64 x, i64 y) {
    i64 d = min_of(seg_dist(x, y, l.ax, l.ay, l.t1x, l.t1y), seg_dist(x, y, l.t2x, l.t2y, l.bx, l.by));
    // On the arc's side of both radii to its ends: the wedge of 45 degrees the arc spans.
    if ((x - l.cx) * kUx[l.hin] + (y - l.cy) * kUy[l.hin] >= 0 && (x - l.cx) * kUx[l.hout] + (y - l.cy) * kUy[l.hout] <= 0)
        d = min_of(d, abs_of(isqrt64((x - l.cx) * (x - l.cx) + (y - l.cy) * (y - l.cy)) - l.r));
    return d;
}

// Does any point of the square of half-size `half` round (x, y) lie within kCurveClearMm of the line? Split in
// four while unsure; a square 0.5 m across that is unsure counts (at most 0.35 m more room).
bool square_near(const ArcLine& l, i64 x, i64 y, i64 half) {
    const i64 d = line_dist(l, x, y);
    if (d <= kCurveClearMm) return true;
    if (d > kCurveClearMm + half * 1415 / 1000 + 1) return false;
    if (half <= 250) return true;
    const i64 h = half / 2;
    return square_near(l, x - h, y - h, h) || square_near(l, x + h, y - h, h) || square_near(l, x - h, y + h, h) || square_near(l, x + h, y + h, h);
}
} // namespace curve_impl

void curve_cover(const Map& map, const TrackCurve& c, const CurveInfo& info, std::vector<u32>& out) {
    using namespace curve_impl;
    if (!info.ok) return;
    ArcLine l{};
    l.hin = c.heading;
    l.hout = (c.heading + c.turn) & 7;
    l.r = c.radius_mm;
    const i64 t = l.r * kTan22Ppm / kPpm;
    const i64 px = static_cast<i64>(c.hx) * kHalfTileMm;
    const i64 py = static_cast<i64>(c.hy) * kHalfTileMm;
    l.t1x = px - t * kUx[l.hin] / kPpm;
    l.t1y = py - t * kUy[l.hin] / kPpm;
    l.t2x = px + t * kUx[l.hout] / kPpm;
    l.t2y = py + t * kUy[l.hout] / kPpm;
    const int side = (l.hin + (c.turn > 0 ? 2 : 6)) & 7;
    l.cx = l.t1x + l.r * kUx[side] / kPpm;
    l.cy = l.t1y + l.r * kUy[side] / kPpm;
    l.ax = static_cast<i64>(info.ahx) * kHalfTileMm;
    l.ay = static_cast<i64>(info.ahy) * kHalfTileMm;
    l.bx = static_cast<i64>(info.bhx) * kHalfTileMm;
    l.by = static_cast<i64>(info.bhy) * kHalfTileMm;
    const i64 lo_x = min_of(min_of(l.ax, l.bx), px) - kCurveClearMm;
    const i64 hi_x = max_of(max_of(l.ax, l.bx), px) + kCurveClearMm;
    const i64 lo_y = min_of(min_of(l.ay, l.by), py) - kCurveClearMm;
    const i64 hi_y = max_of(max_of(l.ay, l.by), py) + kCurveClearMm;
    const i32 x0 = static_cast<i32>(max_of<i64>(0, lo_x / kTileMm));
    const i32 y0 = static_cast<i32>(max_of<i64>(0, lo_y / kTileMm));
    const i32 x1 = static_cast<i32>(min_of<i64>(map.width() - 1, hi_x / kTileMm));
    const i32 y1 = static_cast<i32>(min_of<i64>(map.height() - 1, hi_y / kTileMm));
    for (i32 y = y0; y <= y1; ++y)
        for (i32 x = x0; x <= x1; ++x)
            if (square_near(l, static_cast<i64>(x) * kTileMm + kHalfTileMm, static_cast<i64>(y) * kTileMm + kHalfTileMm, kHalfTileMm)) out.push_back(map.tile_index(x, y));
}

void Map::rebuild_curves() {
    curve_info.assign(curves.size(), CurveInfo());
    curve_index.clear();
    curve_cover_tiles.clear();
    for (std::size_t i = 0; i < curves.size(); ++i) {
        if (!curve_walk(*this, curves[i], curve_info[i])) continue;
        for (std::size_t k = 0; k < curve_info[i].pieces.size(); ++k) curve_index.push_back({ref_key(curve_info[i].pieces[k]), static_cast<u32>(i << 16 | k)});
        if (curves[i].layer == kLayerSurface) curve_cover(*this, curves[i], curve_info[i], curve_cover_tiles);
    }
    std::sort(curve_index.begin(), curve_index.end());
    std::sort(curve_cover_tiles.begin(), curve_cover_tiles.end());
    curve_cover_tiles.erase(std::unique(curve_cover_tiles.begin(), curve_cover_tiles.end()), curve_cover_tiles.end());
}

bool Map::under_curve(u32 tile_index) const { return std::binary_search(curve_cover_tiles.begin(), curve_cover_tiles.end(), tile_index); }

i32 curve_at(const Map& map, PieceRef r, i32* pos) {
    if (map.curve_index.empty()) return -1;
    const u32 key = ref_key(r);
    const auto it = std::lower_bound(map.curve_index.begin(), map.curve_index.end(), std::pair<u32, u32>{key, 0u});
    if (it == map.curve_index.end() || it->first != key) return -1;
    if (pos != nullptr) *pos = static_cast<i32>(it->second & 0xFFFFu);
    return static_cast<i32>(it->second >> 16);
}

} // namespace wb
