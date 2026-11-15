// A signal where the player points (docs/core/api.md 25.10): tool::signal_at and tool::signals_between.
// Presentation side: it measures to the line the screen draws (a big curve's arc), in plan metres.
#include <algorithm>
#include <cmath>
#include <map>
#include <queue>
#include <vector>

#include "wb/present/track_geom.h"
#include "wb/tool.h"

namespace wb::tool {

// ---- A signal where the player points (docs/core/api.md 25.10) ------------------------------
namespace {
using present::Vec2;

// The nearest point of polyline `pts` to p: its distance and where it lies along the line (0..1 of its length).
void nearest_on(const std::vector<Vec2>& pts, Vec2 p, double& dist, double& along) {
    double total = 0;
    for (std::size_t i = 1; i < pts.size(); ++i) total += std::hypot(pts[i].x - pts[i - 1].x, pts[i].y - pts[i - 1].y);
    dist = 1e18;
    along = 0;
    double run = 0;
    for (std::size_t i = 1; i < pts.size(); ++i) {
        const double dx = pts[i].x - pts[i - 1].x, dy = pts[i].y - pts[i - 1].y;
        const double len2 = dx * dx + dy * dy;
        const double len = std::sqrt(len2);
        const double u = len2 > 0 ? std::clamp(((p.x - pts[i - 1].x) * dx + (p.y - pts[i - 1].y) * dy) / len2, 0.0, 1.0) : 0.0;
        const double d = std::hypot(pts[i - 1].x + dx * u - p.x, pts[i - 1].y + dy * u - p.y);
        if (d < dist) {
            dist = d;
            along = total > 0 ? (run + u * len) / total : 0.0;
        }
        run += len;
    }
}

// The part of polyline `pts` from fraction f0 to f1 of its length.
std::vector<Vec2> sub_line(const std::vector<Vec2>& pts, double f0, double f1) {
    double total = 0;
    for (std::size_t i = 1; i < pts.size(); ++i) total += std::hypot(pts[i].x - pts[i - 1].x, pts[i].y - pts[i - 1].y);
    const double s0 = f0 * total, s1 = f1 * total;
    std::vector<Vec2> out;
    double run = 0;
    const auto at = [&](std::size_t i, double s) {
        const double len = std::hypot(pts[i].x - pts[i - 1].x, pts[i].y - pts[i - 1].y);
        const double u = len > 0 ? (s - run) / len : 0.0;
        return Vec2{pts[i - 1].x + (pts[i].x - pts[i - 1].x) * u, pts[i - 1].y + (pts[i].y - pts[i - 1].y) * u};
    };
    for (std::size_t i = 1; i < pts.size(); ++i) {
        const double len = std::hypot(pts[i].x - pts[i - 1].x, pts[i].y - pts[i - 1].y);
        if (run + len >= s0 && out.empty()) out.push_back(at(i, s0));
        if (!out.empty() && run + len > s0 && run + len < s1) out.push_back(pts[i]);
        if (run + len >= s1) {
            out.push_back(at(i, s1));
            break;
        }
        run += len;
    }
    if (out.size() < 2) out = {pts.front(), pts.back()};
    return out;
}
} // namespace

SignalPick signal_at(const Map& map, i32 x_mm, i32 y_mm, bool both, u8 company) {
    SignalPick out;
    const Vec2 p{x_mm / 1000.0, y_mm / 1000.0};
    const i32 tx = static_cast<i32>(std::floor(p.x / 8.0)), ty = static_cast<i32>(std::floor(p.y / 8.0));
    std::map<i32, std::vector<Vec2>> curve_pts; // a big curve's drawn line, made once
    struct Cand {
        PieceRef ref = 0; // direction 0
        double d = 1e18;
        double along = 0;
        Vec2 a, b; // the piece's ends on the drawn line
    };
    Cand any, plain;
    const double reach = kSignalPickMm / 1000.0;
    for (i32 y = ty - 2; y <= ty + 2; ++y)
        for (i32 x = tx - 2; x <= tx + 2; ++x) {
            if (!map.has_tile(x, y)) continue;
            const Tile& t = map.tile(x, y);
            const u32 ti = map.tile_index(x, y);
            for (const Layer layer : {kLayerSurface, kLayerGuide, kLayerBridge}) {
                u8 mask = 0;
                if (layer == kLayerSurface) mask = t.track;
                else if (layer == kLayerGuide) mask = t.guide;
                else if (t.bridge != kAxisNone) mask = piece_bit(axis_piece(t.bridge));
                for (int pc = 0; pc < kPieceCount; ++pc) {
                    if ((mask & (1u << pc)) == 0) continue;
                    const Piece piece = static_cast<Piece>(pc);
                    const PieceRef ref = make_ref(ti, layer, piece, 0);
                    std::vector<Vec2> line;
                    i32 pos = 0;
                    const i32 k = layer == kLayerBridge ? -1 : curve_at(map, ref, &pos);
                    if (k >= 0 && static_cast<std::size_t>(k) < map.curve_info.size() && map.curve_info[static_cast<std::size_t>(k)].ok) {
                        const CurveInfo& ci = map.curve_info[static_cast<std::size_t>(k)];
                        auto it = curve_pts.find(k);
                        if (it == curve_pts.end()) {
                            std::vector<Vec2> pts;
                            if (!present::curve_line(map, map.curves[static_cast<std::size_t>(k)], 0.5, pts)) pts.clear();
                            it = curve_pts.emplace(k, std::move(pts)).first;
                        }
                        const double whole = ci.cum.empty() ? 0.0 : static_cast<double>(ci.cum.back());
                        if (it->second.size() >= 2 && whole > 0 && static_cast<std::size_t>(pos) + 1 < ci.cum.size()) {
                            line = sub_line(it->second, ci.cum[static_cast<std::size_t>(pos)] / whole, ci.cum[static_cast<std::size_t>(pos) + 1] / whole);
                            if (ref_dir(ci.pieces[static_cast<std::size_t>(pos)]) != 0) std::reverse(line.begin(), line.end()); // A to B of the piece
                        }
                    }
                    if (line.size() < 2) {
                        const Edge ea = kPieceEndA[pc], eb = kPieceEndB[pc];
                        line = {Vec2{(2 * x + kEdgeHx[ea]) * 4.0, (2 * y + kEdgeHy[ea]) * 4.0}, Vec2{(2 * x + kEdgeHx[eb]) * 4.0, (2 * y + kEdgeHy[eb]) * 4.0}};
                    }
                    Cand c;
                    c.ref = ref;
                    nearest_on(line, p, c.d, c.along);
                    c.a = line.front();
                    c.b = line.back();
                    const bool conflict = layer != kLayerBridge && surface_piece_in_conflict(mask, piece);
                    if (c.d < any.d) any = c;
                    if (!conflict && c.d < plain.d) plain = c;
                }
            }
        }
    if (any.d > reach) {
        out.why = Err::NothingThere;
        out.reason = "No track here: point at the rails.";
        return out;
    }
    const Cand& c = plain.d <= (any.ref == plain.ref ? reach : 2 * reach) ? plain : any;
    if (c.ref != plain.ref || plain.d > 2 * reach) {
        out.why = Err::SignalOnJunction;
        out.reason = "A signal cannot stand on points or a crossing: point at plain track before or after them.";
        return out;
    }
    const u32 ti = ref_tile(c.ref);
    const Tile& t = map.tile_at(ti);
    const Layer layer = ref_layer(c.ref);
    const Piece piece = ref_piece(c.ref);
    if (t.owner != company) {
        out.why = Err::NotOwner;
        out.reason = "This track belongs to another company.";
        return out;
    }
    const u32 dir = c.along >= 0.5 ? 0u : 1u; // the end nearer the point: a train running towards it meets the signal
    out.ok = true;
    out.ref = make_ref(ti, layer, piece, dir);
    out.has = static_cast<u8>((layer_signals(t, layer) >> (2 * signal_slot(layer, piece))) & 3u);
    out.item.x = map.tile_x(ti);
    out.item.y = map.tile_y(ti);
    out.item.layer = static_cast<u8>(layer);
    out.item.piece = static_cast<u8>(piece);
    out.item.directions = static_cast<u8>(both ? 3u : (out.has | (1u << dir)));
    const Vec2 at = dir == 0 ? c.b : c.a;
    out.at_x_mm = static_cast<i32>(std::lround(at.x * 1000.0));
    out.at_y_mm = static_cast<i32>(std::lround(at.y * 1000.0));
    out.off_mm = static_cast<i32>(std::lround(c.d * 1000.0));
    out.room_mm = standing_room_mm(map, out.ref);
    return out;
}

Command signals_between(const Map& map, const SignalPick& from, const SignalPick& to, i32 spacing, bool both, u8 company) {
    std::vector<SignalItem> items;
    if (spacing < 1) spacing = 1;
    if (from.ok && to.ok) {
        // The shortest way along the track from `from`'s piece (either way) to `to`'s.
        std::map<PieceRef, PieceRef> parent;
        std::queue<PieceRef> open;
        for (const PieceRef r : {ref_key(from.ref), ref_key(from.ref) | 1u}) {
            parent[r] = r;
            open.push(r);
        }
        PieceRef found = 0;
        bool reached = false;
        while (!open.empty() && parent.size() < 4000 && !reached) {
            const PieceRef r = open.front();
            open.pop();
            if (ref_key(r) == ref_key(to.ref) && ref_key(r) != ref_key(from.ref)) {
                found = r;
                reached = true;
                break;
            }
            RefList next;
            successors(map, r, next);
            for (int i = 0; i < next.n; ++i)
                if (parent.emplace(next.v[i], r).second) open.push(next.v[i]);
        }
        if (!reached && ref_key(from.ref) == ref_key(to.ref)) {
            found = from.ref;
            reached = true;
        }
        if (reached) {
            std::vector<PieceRef> path;
            for (PieceRef r = found;; r = parent[r]) {
                path.push_back(r);
                if (parent[r] == r) break;
            }
            std::reverse(path.begin(), path.end());
            i32 since = spacing; // the first piece gets one
            for (std::size_t i = 0; i < path.size(); ++i) {
                const PieceRef r = path[i];
                ++since;
                const bool last = i + 1 == path.size();
                if ((since < spacing && !(last && since >= 2)) || piece_in_conflict(map, r)) continue;
                SignalItem it;
                it.x = map.tile_x(ref_tile(r));
                it.y = map.tile_y(ref_tile(r));
                it.layer = static_cast<u8>(ref_layer(r));
                it.piece = static_cast<u8>(ref_piece(r));
                it.directions = static_cast<u8>(both ? 3u : (ref_dir(r) == 0 ? 1u : 2u));
                items.push_back(it);
                since = 0;
            }
        }
    }
    Command c = cmd::set_signals(items);
    c.company = company;
    return c;
}

} // namespace wb::tool
