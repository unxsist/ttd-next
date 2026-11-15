// The road network's geometry for drawing (wb/present/road_geom.h, docs/core/api.md 24.3). The lines
// are the vehicles' own centre lines: each is a chain of road steps filled exactly as the simulation
// fills a vehicle's path (wb/road.h road_fill_step) and evaluated with road_lane_at at no lane offset.
#include "wb/present/road_geom.h"

#include <algorithm>
#include <cmath>

#include "wb/hash.h"
#include "wb/present/road_pose.h"
#include "wb/road.h"

namespace wb::present {

namespace road_geom_present_impl {

constexpr double kArcStepM = 0.5;

bool plain(u16 road) { return road_class(road) != kRoadNone && road_arm_count(road) == 2; }

// The step leaving tile `t` by `exit`, coming in by the tile's other arm (a plain tile).
RoadStep plain_step(const Map& m, u32 t, u8 entry) {
    const u16 road = m.tile_at(t).road;
    RoadStep s;
    s.tile = t;
    s.entry = entry;
    s.exit = road_first_arm(road & 0xFu & ~(1u << entry));
    s.move = road_move_of(s.entry, s.exit);
    if ((m.tile_at(t).flags & kTileRoadDeck) != 0) s.deck_mm = m.tile_at(t).bridge_level * 1000;
    return s;
}

bool across(const Map& m, u32 t, u8 edge, u32& out) {
    const i32 x = m.tile_x(t) + kEdgeDx[edge], y = m.tile_y(t) + kEdgeDy[edge];
    if (!m.has_tile(x, y)) return false;
    out = m.tile_index(x, y);
    return true;
}

// The plain step beyond `s` (continuing the run), if its tile is plain road joined to it of the same kind.
bool next_plain(const Map& m, const RoadStep& s, RoadStep& out) {
    u32 nb = 0;
    if (!across(m, s.tile, s.exit, nb)) return false;
    const u16 a = m.tile_at(s.tile).road, b = m.tile_at(nb).road;
    const u8 back = static_cast<u8>((s.exit + 2) & 3u);
    if (!plain(b) || (b & (1u << back)) == 0) return false;
    out = plain_step(m, nb, back);
    (void)a;
    return true;
}
bool prev_plain(const Map& m, const RoadStep& s, RoadStep& out) {
    u32 nb = 0;
    if (!across(m, s.tile, s.entry, nb)) return false;
    const u16 b = m.tile_at(nb).road;
    const u8 back = static_cast<u8>((s.entry + 2) & 3u);
    if (!plain(b) || (b & (1u << back)) == 0) return false;
    const RoadStep r = plain_step(m, nb, back); // travelling away from s ...
    out = r;
    out.entry = r.exit; // ... turned round: towards s
    out.exit = r.entry;
    out.move = road_move_of(out.entry, out.exit);
    return true;
}

bool same_kind(const Map& m, u32 a, u32 b) {
    const Tile& ta = m.tile_at(a);
    const Tile& tb = m.tile_at(b);
    return road_class(ta.road) == road_class(tb.road) && road_surface(ta.road) == road_surface(tb.road) && ((ta.flags ^ tb.flags) & kTileRoadDeck) == 0;
}

bool in_rect(const Map& m, u32 t, i32 x0, i32 y0, i32 x1, i32 y1) {
    const i32 x = m.tile_x(t), y = m.tile_y(t);
    return x >= x0 && x < x1 && y >= y0 && y < y1;
}

void add_samples(const Map& m, const Terrain* terrain, const RoadStep& s, double from_mm, double to_mm, double step_m, RoadLine& line, bool last) {
    if (to_mm <= from_mm && !last) return;
    const bool curved = s.turn_in != 0 || s.turn_out != 0 || s.curve != 0 || s.move >= kMoveTurn;
    const double span = (to_mm - from_mm) / 1000.0;
    const int n = std::max(1, static_cast<int>(std::ceil(span / (curved ? kArcStepM : step_m))));
    for (int i = 0; i <= n; ++i) {
        if (i == n && !last) break; // the next step's first sample is this one's last
        RoadLanePoint p;
        road_lane_at(m, terrain, s, from_mm + (to_mm - from_mm) * i / n, 0.0, p);
        RoadSample q;
        q.pos = Vec3{p.x, p.y, p.z};
        q.dir = Vec2{p.hx, p.hy};
        q.curvature = static_cast<float>(p.curvature);
        if (!line.samples.empty()) {
            const RoadSample& b = line.samples.back();
            q.dist = b.dist + std::hypot(q.pos.x - b.pos.x, q.pos.y - b.pos.y);
        }
        line.samples.push_back(q);
    }
}

u64 shape_of(const RoadLine& l) {
    Hasher64 h(0x524F414447454F4Dull);
    for (const RoadSample& s : l.samples) {
        const i64 q[3] = {static_cast<i64>(std::llround(s.pos.x * 100)), static_cast<i64>(std::llround(s.pos.y * 100)), static_cast<i64>(std::llround(s.pos.z * 100))};
        h.bytes(q, sizeof q);
    }
    return h.finish();
}

// Where the arc that ends a step (its exit fillet, a big curve's piece) begins, in its millimetres: what of
// a run's step beside a junction belongs to the movement drawn through it.
double exit_arc_start(const RoadStep& s) {
    if (s.turn_out == 0 || s.k_out <= s.d_out) return s.len;
    const i32 base = kPieceLenMm[road_piece_of(s.entry, s.exit)];
    const double t = s.k_out, d = s.d_out;
    const double c = std::min(t - d, static_cast<double>(base));
    const double r = road_fillet_radius_mm(s.k_out, s.turn_out);
    const double arc = std::max(0.0, r) * std::abs(s.turn_out) * 3.14159265358979 / 4 * c / (2 * t);
    const double cin_t = s.turn_in != 0 && s.k_in > s.d_in ? std::min(static_cast<double>(s.k_in - s.d_in), static_cast<double>(base)) : 0.0;
    const double rin = s.turn_in != 0 ? road_fillet_radius_mm(s.k_in, s.turn_in) : 0.0;
    const double arc_in = s.turn_in != 0 && s.k_in > s.d_in ? rin * std::abs(s.turn_in) * 3.14159265358979 / 4 * cin_t / (2.0 * s.k_in) : 0.0;
    const double straight = std::max(0.0, base - cin_t - c);
    const double total = arc_in + straight + arc;
    return total > 0 ? (arc_in + straight) / total * s.len : s.len;
}

} // namespace road_geom_present_impl

void build_road_geometry(const Map& m, const Terrain* terrain, i32 x0, i32 y0, i32 x1, i32 y1, RoadGeometry& out, double step_m) {
    using namespace road_geom_present_impl;
    out = RoadGeometry();
    x0 = std::max(0, x0);
    y0 = std::max(0, y0);
    x1 = std::min(m.width(), x1);
    y1 = std::min(m.height(), y1);
    if (x1 <= x0 || y1 <= y0) return;
    const i32 rw = x1 - x0;
    std::vector<u8> seen(static_cast<std::size_t>(rw) * static_cast<std::size_t>(y1 - y0), 0);
    const auto mark = [&](u32 t) {
        if (!in_rect(m, t, x0, y0, x1, y1)) return false;
        u8& s = seen[static_cast<std::size_t>((m.tile_y(t) - y0) * rw + (m.tile_x(t) - x0))];
        const bool was = s != 0;
        s = 1;
        return !was;
    };
    for (i32 y = y0; y < y1; ++y)
        for (i32 x = x0; x < x1; ++x) {
            const u32 t = m.tile_index(x, y);
            const u16 road = m.tile_at(t).road;
            if (road_class(road) == kRoadNone) continue;
            const int arms = road_arm_count(road);
            if (arms == 0) continue; // a motorway's corridor: drawn with the motorway (RoadGeometry::motorways)
            if (arms == 1) { // a dead end
                RoadDeadEnd d;
                d.x = x;
                d.y = y;
                d.arm = road_first_arm(road & 0xFu);
                RoadStep s;
                s.tile = t;
                s.entry = d.arm;
                s.exit = d.arm;
                s.move = kMoveTurn;
                s.len = kMoveLenMm[kMoveTurn];
                RoadLanePoint p;
                road_lane_at(m, terrain, s, 0, 0, p);
                d.centre = Vec3{x * 8.0 + 4.0, y * 8.0 + 4.0, p.z};
                out.dead_ends.push_back(d);
                continue;
            }
            if (arms >= 3) { // a junction: one movement per piece, with the arcs reaching into the tiles beside it
                RoadJunctionView jv;
                jv.x = x;
                jv.y = y;
                jv.arms = static_cast<u8>(road & 0xFu);
                for (int p = 0; p < kPieceCount; ++p) {
                    if ((road_pieces(road) & (1u << p)) == 0) continue;
                    RoadStep s;
                    s.tile = t;
                    s.entry = kPieceEndA[p];
                    s.exit = kPieceEndB[p];
                    s.move = road_move_of(s.entry, s.exit);
                    if ((m.tile_at(t).flags & kTileRoadDeck) != 0) s.deck_mm = m.tile_at(t).bridge_level * 1000;
                    RoadStep before, after;
                    const bool hb = prev_plain(m, s, before), ha = next_plain(m, s, after);
                    RoadStep b2, a2; // and one more each side, for the fillets' runs
                    const bool hb2 = hb && prev_plain(m, before, b2), ha2 = ha && next_plain(m, after, a2);
                    if (hb) road_fill_step(m, hb2 ? &b2 : nullptr, before, &s);
                    road_fill_step(m, hb ? &before : nullptr, s, ha ? &after : nullptr);
                    if (ha) road_fill_step(m, &s, after, ha2 ? &a2 : nullptr);
                    RoadLine line;
                    line.kind = RoadLineKind::Movement;
                    line.cls = road_class(road);
                    line.surface = road_surface(road);
                    line.deck = s.deck_mm >= 0;
                    line.x0 = x;
                    line.y0 = y;
                    line.id = (static_cast<u64>(t) << 8) | 0x80u | static_cast<u64>(p);
                    if (hb && s.turn_in != 0) add_samples(m, terrain, before, exit_arc_start(before), before.len, step_m, line, false);
                    i32 in_end = 0; // the arc into the next tile: up to where it ends there
                    if (ha && s.turn_out != 0) {
                        // the movement's own step, then the part of the step beyond it that is still arc
                        add_samples(m, terrain, s, 0, s.len, step_m, line, false);
                        RoadLanePoint q;
                        (void)q;
                        // after's entry fillet part: from 0 to where its straight begins
                        const i32 base = kPieceLenMm[road_piece_of(after.entry, after.exit)];
                        const double t2 = after.k_in, d2 = after.d_in;
                        const double c = std::min(t2 - d2, static_cast<double>(base));
                        const double r = road_fillet_radius_mm(after.k_in, after.turn_in);
                        const double arc = r * std::abs(after.turn_in) * 3.14159265358979 / 4 * c / (2 * t2);
                        const double straight = std::max(0.0, base - c);
                        const double total = arc + straight + 0.0;
                        in_end = static_cast<i32>(total > 0 ? arc / total * after.len : 0);
                        add_samples(m, terrain, after, 0, in_end, step_m, line, true);
                    } else {
                        add_samples(m, terrain, s, 0, s.len, step_m, line, true);
                    }
                    line.shape_hash = shape_of(line);
                    jv.movements.push_back(static_cast<u32>(out.lines.size()));
                    out.lines.push_back(std::move(line));
                    // A chord's fillets give the corner's radius.
                    if (p >= kPieceNE && (s.turn_in != 0 || s.turn_out != 0)) {
                        const int corner = p == kPieceSE ? 0 : (p == kPieceNE ? 1 : (p == kPieceNW ? 2 : 3));
                        const i32 tt = s.turn_in != 0 ? s.k_in : s.k_out;
                        const i32 tu = s.turn_in != 0 ? s.turn_in : s.turn_out;
                        jv.corner_radius_m[corner] = static_cast<float>(road_fillet_radius_mm(tt, tu) / 1000.0);
                    }
                }
                RoadLanePoint c;
                RoadStep any;
                any.tile = t;
                any.entry = any.exit = 0;
                any.move = kMoveDepotIn;
                any.len = 4000;
                road_lane_at(m, terrain, any, 4000, 0, c);
                jv.centre = Vec3{x * 8.0 + 4.0, y * 8.0 + 4.0, c.z};
                out.junctions.push_back(jv);
                continue;
            }
            // A plain tile: the run through it, if it was not drawn yet from another of its tiles.
            if (!mark(t)) continue;
            // Back to where the run begins (in this rectangle), then forwards to where it ends.
            RoadStep s = plain_step(m, t, road_first_arm(road & 0xFu));
            RoadStep first = s;
            for (int guard = 0; guard < 4 * (rw + (y1 - y0)) + 8; ++guard) {
                RoadStep b;
                if (!prev_plain(m, first, b) || !in_rect(m, b.tile, x0, y0, x1, y1) || !same_kind(m, b.tile, first.tile) || b.tile == t) break;
                first = b;
            }
            // The run, with the plain step either side of it (another kind, or beyond the rectangle) as context for its arcs.
            std::vector<RoadStep> chain;
            RoadStep before;
            const bool has_before = prev_plain(m, first, before);
            if (has_before) chain.push_back(before);
            const std::size_t run0 = chain.size();
            chain.push_back(first);
            mark(first.tile);
            bool has_after = false;
            for (int guard = 0; guard < 4 * (rw + (y1 - y0)) + 8; ++guard) {
                RoadStep n;
                if (!next_plain(m, chain.back(), n)) break;
                if (!in_rect(m, n.tile, x0, y0, x1, y1) || !same_kind(m, n.tile, chain.back().tile) || n.tile == first.tile) {
                    chain.push_back(n);
                    has_after = true;
                    break;
                }
                chain.push_back(n);
                mark(n.tile);
            }
            const std::size_t run1 = chain.size() - (has_after ? 1u : 0u);
            road_fill_geometry(m, chain, 0, chain.size());
            RoadLine line;
            line.kind = RoadLineKind::Run;
            line.cls = road_class(m.tile_at(first.tile).road);
            line.surface = road_surface(m.tile_at(first.tile).road);
            line.deck = (m.tile_at(first.tile).flags & kTileRoadDeck) != 0;
            line.x0 = m.tile_x(first.tile);
            line.y0 = m.tile_y(first.tile);
            line.id = (static_cast<u64>(first.tile) << 8) | static_cast<u64>(first.entry << 2 | first.exit);
            for (std::size_t k = run0; k < run1; ++k) add_samples(m, terrain, chain[k], 0, chain[k].len, step_m, line, k + 1 == run1);
            line.shape_hash = shape_of(line);
            out.lines.push_back(std::move(line));
        }
    // Road bridges whose first piece is in the rectangle: each whole, as one deck line.
    for (std::size_t bi = 0; bi < m.road_bridges.size(); ++bi) {
        const RoadBridge& b = m.road_bridges[bi];
        const i32 tx = (2 * b.hx + kHeadingHx[b.heading]) / 4, ty = (2 * b.hy + kHeadingHy[b.heading]) / 4;
        if (tx < x0 || tx >= x1 || ty < y0 || ty >= y1) continue;
        RoadLine line;
        line.kind = RoadLineKind::Run;
        line.cls = road_class(b.road);
        line.surface = road_surface(b.road);
        line.deck = true;
        line.x0 = tx;
        line.y0 = ty;
        line.id = 0xB000000000000000ull | (static_cast<u64>(static_cast<u32>(b.hy)) << 24) | (static_cast<u64>(static_cast<u32>(b.hx)) << 3) | b.heading;
        for (i32 k = 0; k < b.pieces; ++k) {
            i32 ax = 0, ay = 0, bx = 0, by = 0;
            road_bridge_node(b, k, ax, ay);
            road_bridge_node(b, k + 1, bx, by);
            const i32 px = (ax + bx) / 4, py = (ay + by) / 4;
            RoadStep st;
            st.tile = m.tile_index(px, py);
            for (u8 e = 0; e < 4; ++e) {
                if (kEdgeHx[e] == ax - 2 * px && kEdgeHy[e] == ay - 2 * py) st.entry = e;
                if (kEdgeHx[e] == bx - 2 * px && kEdgeHy[e] == by - 2 * py) st.exit = e;
            }
            st.move = road_move_of(st.entry, st.exit);
            st.bridge = static_cast<u16>(bi + 1);
            st.len = static_cast<u16>((b.heading & 1) != 0 ? kDiagonalMm : kStraightMm);
            add_samples(m, terrain, st, 0, st.len, std::min(step_m, 2.0), line, k + 1 == b.pieces);
        }
        line.shape_hash = shape_of(line);
        RoadBridgeView v;
        v.index = static_cast<u32>(bi);
        v.heading = b.heading;
        v.pieces = b.pieces;
        v.top_m = b.top_mm / 1000.0;
        v.kind = b.kind;
        v.cls = line.cls;
        v.surface = line.surface;
        v.a = line.samples.empty() ? Vec3{} : line.samples.front().pos;
        v.b = line.samples.empty() ? Vec3{} : line.samples.back().pos;
        v.line = static_cast<u32>(out.lines.size());
        out.bridges.push_back(v);
        out.lines.push_back(std::move(line));
    }
}

} // namespace wb::present
