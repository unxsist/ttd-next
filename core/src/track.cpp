#include "wb/track.h"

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
        // The run continues only through a plain node: one piece on each side, straight on.
        if (own.n != 1 || beyond.n != 1 || ref_heading(beyond.v[0]) != ref_heading(cur)) return len;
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
    for (std::size_t i = from; i < n; ++i) {
        steps[i].kink = 0;
        if (i == 0) continue;
        const PieceRef a = steps[i - 1].ref;
        const PieceRef b = steps[i].ref;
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
        const i64 cut = (static_cast<i64>(overlap[j - s0]) * kArcShortenPpm + 500000) / 1000000;
        steps[j].len = static_cast<u16>(ref_base_len(steps[j].ref) - static_cast<i32>(cut));
    }
}

// ---- TrackGraph ------------------------------------------------------------

void TrackGraph::build(const Map& map) {
    keys_.clear();
    first_.clear();
    succ_.clear();
    const u32 tiles = map.tile_count();
    for (u32 ti = 0; ti < tiles; ++ti) {
        const Tile& t = map.tile_at(ti);
        if (t.track != 0) {
            for (int p = 0; p < kPieceCount; ++p)
                if ((t.track & (1u << p)) != 0) keys_.push_back(make_ref(ti, kLayerSurface, static_cast<Piece>(p), 0));
        }
        if (t.bridge != kAxisNone) keys_.push_back(make_ref(ti, kLayerBridge, axis_piece(t.bridge), 0));
        if (t.tunnel != kAxisNone) keys_.push_back(make_ref(ti, kLayerTunnel, axis_piece(t.tunnel), 0));
        for (int p = 0; p < kPieceCount; ++p)
            if ((t.guide & (1u << p)) != 0) keys_.push_back(make_ref(ti, kLayerGuide, static_cast<Piece>(p), 0));
    }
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

void Reservations::reset(u32 tile_count) { slots_.assign(static_cast<std::size_t>(tile_count) * kSlotsPerTile, 0); }

bool Reservations::can_reserve(PieceRef ref) const {
    const std::size_t base = static_cast<std::size_t>(ref_tile(ref)) * kSlotsPerTile;
    switch (ref_layer(ref)) {
    case kLayerBridge: return slots_[base + 2] == 0;
    case kLayerTunnel: return slots_[base + 3] == 0;
    default: break;
    }
    const Piece p = ref_piece(ref);
    const std::size_t pair = ref_layer(ref) == kLayerGuide ? 4 : 0; // the guideway's own pair
    for (std::size_t k = pair; k < pair + 2; ++k) {
        const u32 v = slots_[base + k];
        if (v != 0 && !track_impl::pieces_disjoint(track_impl::slot_piece(v), p)) return false;
    }
    return true;
}

bool Reservations::try_reserve(PieceRef ref, u32 train_index) {
    if (!can_reserve(ref)) return false;
    const std::size_t base = static_cast<std::size_t>(ref_tile(ref)) * kSlotsPerTile;
    const u32 v = track_impl::slot_value(ref_piece(ref), train_index);
    switch (ref_layer(ref)) {
    case kLayerBridge: slots_[base + 2] = v; return true;
    case kLayerTunnel: slots_[base + 3] = v; return true;
    default: break;
    }
    const std::size_t pair = ref_layer(ref) == kLayerGuide ? 4 : 0;
    if (slots_[base + pair] == 0) slots_[base + pair] = v;
    else slots_[base + pair + 1] = v;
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
        if (slots_[base + k] == v) {
            slots_[base + k] = 0;
            return;
        }
    }
}

u32 Reservations::blocker(PieceRef ref) const {
    const std::size_t base = static_cast<std::size_t>(ref_tile(ref)) * kSlotsPerTile;
    switch (ref_layer(ref)) {
    case kLayerBridge: return slots_[base + 2] != 0 ? track_impl::slot_train(slots_[base + 2]) : kNoId;
    case kLayerTunnel: return slots_[base + 3] != 0 ? track_impl::slot_train(slots_[base + 3]) : kNoId;
    default: break;
    }
    const Piece p = ref_piece(ref);
    const std::size_t pair = ref_layer(ref) == kLayerGuide ? 4 : 0;
    for (std::size_t k = pair; k < pair + 2; ++k) {
        const u32 v = slots_[base + k];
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
        const u32 v = slots_[base + k];
        if (v != 0 && track_impl::slot_piece(v) == ref_piece(ref)) return track_impl::slot_train(v);
    }
    return kNoId;
}

} // namespace wb
