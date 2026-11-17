// wb_drag_probe: how the track drag tool fares on a real map (docs/mechanics/19-earthworks.md). Many
// drags between random nodes, each planned as the game would: how many come back buildable, why the
// others do not, what structures they used, and what drag_track and plan cost.
//
//   wb_drag_probe [--content dir] (--map file.wbmap | --state file.wbsave) [--drags 500] [--seed 1]
//                 [--min 20] [--max 400] [--show 5]
#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <string>
#include <vector>

#include "wb/api.h"
#include "wb/rng.h"
#include "wb/text.h"
#include "wb/tool.h"
#include "wb/world.h"
#include "../src/sim_internal.h" // (route_cost, route_needs_rail: the probe looks inside)

using namespace wb;

namespace {
double ms_since(std::chrono::steady_clock::time_point t0) { return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count(); }
} // namespace

int main(int argc, char** argv) {
    std::string content_dir = "content";
    std::string map_file;
    std::string state_file;
    int drags = 500;
    u64 seed = 1;
    int min_len = 20;
    int max_len = 400;
    int show = 5;
    bool stay = false;
    bool kinks = false;
    bool route = false; // tool::route_track instead of drag_track // the game asks for the widest big curves (curve_radius_m 0); --kinks keeps 45 degree kinks
    for (int i = 1; i < argc; ++i) {
        const bool more = i + 1 < argc;
        if (std::strcmp(argv[i], "--content") == 0 && more) content_dir = argv[++i];
        else if (std::strcmp(argv[i], "--map") == 0 && more) map_file = argv[++i];
        else if (std::strcmp(argv[i], "--state") == 0 && more) state_file = argv[++i];
        else if (std::strcmp(argv[i], "--drags") == 0 && more) drags = std::atoi(argv[++i]);
        else if (std::strcmp(argv[i], "--seed") == 0 && more) seed = static_cast<u64>(std::atoll(argv[++i]));
        else if (std::strcmp(argv[i], "--min") == 0 && more) min_len = std::atoi(argv[++i]);
        else if (std::strcmp(argv[i], "--max") == 0 && more) max_len = std::atoi(argv[++i]);
        else if (std::strcmp(argv[i], "--show") == 0 && more) show = std::atoi(argv[++i]);
        else if (std::strcmp(argv[i], "--stay") == 0) stay = true;
        else if (std::strcmp(argv[i], "--kinks") == 0) kinks = true;
        else if (std::strcmp(argv[i], "--route") == 0) route = true;
    }
    std::string err;
    const ContentPtr content = load_content_dir(content_dir.c_str(), &err);
    if (content == nullptr) {
        std::fprintf(stderr, "%s\n", err.c_str());
        return 1;
    }
    Sim sim(content);
    std::string bytes;
    if (!map_file.empty()) {
        if (!read_file(map_file.c_str(), bytes) || !sim.load_map(bytes, &err)) {
            std::fprintf(stderr, "cannot load %s: %s\n", map_file.c_str(), err.c_str());
            return 1;
        }
    } else if (!state_file.empty()) {
        if (!read_file(state_file.c_str(), bytes) || !sim.load_state(reinterpret_cast<const u8*>(bytes.data()), bytes.size(), &err)) {
            std::fprintf(stderr, "cannot load %s: %s\n", state_file.c_str(), err.c_str());
            return 1;
        }
    } else {
        std::fprintf(stderr, "--map or --state\n");
        return 1;
    }
    bytes.clear();
    bytes.shrink_to_fit();
    World& w = const_cast<World&>(sim.world());
    w.companies[0].unlimited = true;
    const Map& m = w.map;
    // Night 5 (track): looking at one place of a save, and trying the player's tools there.
    //   --look x0 y0 x1 y1                 tiles: track, station, depot, road, forest, blocked; reserved pieces and their train
    //   --depot x y                        depot_facing on that tile, each pointer edge, and the plans
    //   --drag hx0 hy0 hx1 hy1 [p|c|r|l]   drag_join with the game's options (p parallel instead, r route, l level crossing): plan problems
    bool probed = false;
    for (int i = 1; i < argc; ++i) {
        const auto I = [&](int k) { return std::atoi(argv[i + k]); };
        if (std::strcmp(argv[i], "--look") == 0 && i + 4 < argc) {
            for (i32 y = I(2); y <= I(4); ++y)
                for (i32 x = I(1); x <= I(3); ++x) {
                    if (!m.has_tile(x, y)) continue;
                    const Tile& t = m.tile(x, y);
                    if (t.track == 0 && t.station == 0 && t.depot == 0 && t.road == 0 && (t.flags & kTileBlocked) == 0 && t.forest_density == 0) continue;
                    std::printf("tile %d,%d track %02x form %d lvl %d station %d depot %d road %04x flags %x forest %d/%d", x, y, t.track, t.formation, t.formation_level, t.station, t.depot, t.road, t.flags,
                                t.forest_type, t.forest_density);
                    if (t.depot != 0 && w.depots.alive_at(static_cast<u32>(t.depot - 1))) std::printf(" depot-entry %d", w.depots.at(static_cast<u32>(t.depot - 1)).entry);
                    for (int pc = 0; pc < kPieceCount; ++pc) {
                        const u32 h = w.res.holder(make_ref(m.tile_index(x, y), kLayerSurface, static_cast<Piece>(pc), 0));
                        if (h != kNoId) std::printf(" res[%d]=train#%u", pc, h);
                        const PieceRef pr = make_ref(m.tile_index(x, y), kLayerSurface, static_cast<Piece>(pc), 0);
                        if ((t.track & (1u << pc)) != 0 && curve_at(m, pr) >= 0) std::printf(" curve[%d]=%d", pc, curve_at(m, pr));
                    }
                    std::printf("\n");
                }
            for (u32 o = 0; o < m.objects.slot_count(); ++o) {
                if (!m.objects.alive_at(o)) continue;
                const MapObject& mo = m.objects.at(o);
                const i32 ox = mo.x_mm / kTileMm, oy = mo.y_mm / kTileMm;
                if (ox < I(1) || ox > I(3) || oy < I(2) || oy > I(4)) continue;
                std::printf("object %u %s at %d,%d mm (tile %d,%d) rot %d\n", o, content->objects[mo.type].id.c_str(), mo.x_mm, mo.y_mm, ox, oy, mo.rot);
            }
            for (std::size_t k = 0; k < w.trains.slot_count(); ++k) {
                if (!w.trains.alive_at(static_cast<u32>(k))) continue;
                const Train& tr = w.trains.at(static_cast<u32>(k));
                std::printf("train slot %zu state %d path %zu", k, static_cast<int>(tr.state), tr.path.size());
                if (!tr.path.empty()) std::printf(" head tile %d,%d", m.tile_x(ref_tile(tr.path.front().ref)), m.tile_y(ref_tile(tr.path.front().ref)));
                std::printf("\n");
            }
            probed = true;
            i += 4;
            continue;
        }
        if (std::strcmp(argv[i], "--trains") == 0 && i + 1 < argc) { // --trains <ticks>: every train now, then after so many ticks
            for (int round = 0; round < 2; ++round) {
                if (round == 1) sim.step(I(1));
                std::printf("-- after %d ticks\n", round == 0 ? 0 : I(1));
                for (u32 k = 0; k < w.trains.slot_count(); ++k) {
                    if (!w.trains.alive_at(k)) continue;
                    const Train& tr = w.trains.at(k);
                    std::printf("train slot %u id %u state %d reason %d line %u depot %u next_stop %u last_station %u path %zu", k, w.trains.id_at(k), static_cast<int>(tr.state), static_cast<int>(tr.reason),
                                tr.line, tr.depot, tr.next_stop, tr.last_station, tr.path.size());
                    if (!tr.path.empty() && tr.head_idx < tr.path.size()) {
                        const PieceRef h = tr.path[tr.head_idx].ref;
                        std::printf(" head %d,%d piece %d dir %u", m.tile_x(ref_tile(h)), m.tile_y(ref_tile(h)), ref_piece(h), ref_dir(h));
                    }
                    std::printf("\n");
                }
            }
            probed = true;
            i += 1;
            continue;
        }
        if (std::strcmp(argv[i], "--route") == 0 && i + 1 < argc) { // --route <train slot>: from its depot's door to each stop of its line
            const u32 k = static_cast<u32>(I(1));
            if (w.trains.alive_at(k)) {
                const Train& tr = w.trains.at(k);
                const Depot* d = w.depots.get(tr.depot);
                const Line* ln = w.lines.get(tr.line);
                if (d != nullptr && ln != nullptr) {
                    const Piece pc = (d->entry == kEdgeN || d->entry == kEdgeS) ? kPieceNS : kPieceEW;
                    const PieceRef out = make_ref(d->tile, kLayerSurface, pc, kPieceEndB[pc] == d->entry ? 0u : 1u);
                    const TrackGraph& g = w.track_graph();
                    std::printf("depot tile %d,%d entry %d exit piece %d dir %u heading %u graph %d; train needs rail %d, the track here is %d, vehicles", m.tile_x(d->tile), m.tile_y(d->tile), d->entry, pc, ref_dir(out),
                                ref_heading(out), g.find(out), tr.spec.needs, piece_rail(m, out));
                    for (const u16 v : tr.vehicles) std::printf(" %s", content->vehicles[v].id.c_str());
                    std::printf("\n");
                    const i32 gd = g.find(out);
                    if (gd >= 0)
                        for (u32 q = g.succ_first(static_cast<u32>(gd)); q < g.succ_end(static_cast<u32>(gd)); ++q) {
                            const PieceRef nr = g.ref_at(g.succ(q));
                            std::printf("  succ %d,%d piece %d dir %u heading %u\n", m.tile_x(ref_tile(nr)), m.tile_y(ref_tile(nr)), ref_piece(nr), ref_dir(nr), ref_heading(nr));
                        }
                    for (std::size_t si = 0; si < ln->stops.size(); ++si) {
                        std::vector<PieceRef> refs;
                        const i64 cost = route_cost(w, k, out, ln->stops[si], &refs);
                        const Station* st = w.stations.get(ln->stops[si].station);
                        std::printf("  stop %zu station %u (%s) platform %u: cost %lld, %zu pieces\n", si, ln->stops[si].station, st != nullptr ? st->name.c_str() : "?", ln->stops[si].platform,
                                    static_cast<long long>(cost), refs.size());
                        if (st != nullptr) {
                            std::vector<PlatformRun> runs;
                            w.station_runs(*st, runs);
                            for (const PlatformRun& r : runs)
                                std::printf("    run first %d,%d tiles %d axis %d layer %d\n", m.tile_x(r.first_tile), m.tile_y(r.first_tile), r.tiles, r.axis, r.layer);
                        }
                    }
                }
            }
            probed = true;
            i += 1;
            continue;
        }
        if (std::strcmp(argv[i], "--depot") == 0 && i + 2 < argc) {
            for (int e = 0; e < 4; ++e) {
                const tool::DepotPick pk = tool::depot_facing(m, *content, I(1), I(2), static_cast<Edge>(e), tool::DragOptions());
                const Plan pd = w.plan(pk.depot);
                std::printf("pointer edge %d: entry %d joined %d level %d depot ok %d", e, pk.entry, pk.joined ? 1 : 0, pk.level, pd.ok() ? 1 : 0);
                for (const PlanProblem& pr : pd.problems) std::printf(" [%s at %d,%d]", err_text(pr.code), pr.x, pr.y);
                if (!pk.stub.ext.empty()) {
                    const Plan ps = w.plan(pk.stub);
                    std::printf(" stub %zu items ok %d", pk.stub.ext.size() / 4, ps.ok() ? 1 : 0);
                    for (const PlanProblem& pr : ps.problems) std::printf(" [%s at %d,%d]", err_text(pr.code), pr.x, pr.y);
                }
                std::printf("\n");
            }
            probed = true;
            i += 2;
            continue;
        }
        if ((std::strcmp(argv[i], "--drag") == 0 || std::strcmp(argv[i], "--dragm") == 0) && i + 4 < argc) {
            const bool metres = std::strcmp(argv[i], "--dragm") == 0; // map metres, to the nearest nodes
            const char* f = i + 5 < argc ? argv[i + 5] : "";
            tool::DragOptions o;
            o.curve_radius_m = 0;
            o.curve_size = 0;
            o.player = true;
            o.bridge_roads = true;
            o.level_crossing = std::strchr(f, 'l') != nullptr;
            o.rail = std::strchr(f, 'g') != nullptr ? kRailMaglev : kRailPlain;
            o.elevated = std::strchr(f, 'g') != nullptr;
            o.station_throat = true;
            const tool::Node a = metres ? tool::nearest_node(I(1) * 1000, I(2) * 1000) : tool::Node{I(1), I(2)};
            const tool::Node b = metres ? tool::nearest_node(I(3) * 1000, I(4) * 1000) : tool::Node{I(3), I(4)};
            tool::Node end = b;
            if (std::strchr(f, 'k') != nullptr) { o.player = false; o.bridge_roads = false; o.curve_size = -1; } // the old tool, for the before
            o.bend_late = std::strchr(f, 'b') != nullptr;
            Command c = std::strchr(f, 'r') != nullptr ? tool::route_track(m, *content, a, b, o, &end)
                      : std::strchr(f, 't') != nullptr ? tool::drag_track(m, *content, a, b, o, &end) : tool::drag_join(m, *content, a, b, o, &end);
            const Plan pl = w.plan(c);
            std::vector<TrackItem> its;
            track_items_of(c, its);
            std::vector<TrackCurve> cvs;
            track_curves_of(c, cvs);
            std::printf("drag %d,%d -> %d,%d: ended %d,%d, %zu items, %zu curves, ok %d, cost %lld\n", a.hx, a.hy, b.hx, b.hy, end.hx, end.hy, its.size(), cvs.size(), pl.ok() ? 1 : 0,
                        static_cast<long long>(pl.cost));
            for (const TrackCurve& cv : cvs) std::printf("  curve at %d,%d radius %d m\n", cv.hx, cv.hy, cv.radius_mm / 1000);
            int bridges = 0;
            for (const TrackItem& it : its) bridges += it.layer == kLayerBridge ? 1 : 0;
            std::printf("  bridge items %d\n", bridges);
            for (const PlanProblem& pr : pl.problems) std::printf("  problem %s at %d,%d n1 %d n2 %d\n", err_text(pr.code), pr.x, pr.y, pr.n1, pr.n2);
            if (std::strchr(f, 'v') != nullptr)
                for (const TrackItem& it : its) std::printf("    item %d,%d layer %d piece %d form %d level %d\n", it.x, it.y, it.layer, it.piece, it.formation, it.level);
            probed = true;
            i += 4;
            continue;
        }
    }
    if (probed) return 0;
    Rng rng;
    rng.seed(seed);
    int empty = 0, ok = 0, bad = 0, short_of = 0;
    i64 bends = 0, pieces = 0;
    std::map<std::string, int> first_codes;
    std::map<std::string, int> all_codes;
    std::vector<double> t_drag, t_plan;
    i64 bridges = 0, tunnels = 0, cut_tiles = 0, fill_tiles = 0;
    int shown = 0;
    for (int k = 0; k < drags; ++k) {
        const i32 len = min_len + static_cast<i32>(rng.below(static_cast<u32>(max_len - min_len + 1)));
        const i32 x0 = 8 + static_cast<i32>(rng.below(static_cast<u32>(m.width() - 16)));
        const i32 y0 = 8 + static_cast<i32>(rng.below(static_cast<u32>(m.height() - 16)));
        const int heading = static_cast<int>(rng.below(8));
        static const int kDx[8] = {0, 1, 1, 1, 0, -1, -1, -1};
        static const int kDy[8] = {1, 1, 0, -1, -1, -1, 0, 1};
        // A pointer roughly `len` tiles away, a little off the heading.
        const i32 x1 = clamp_of(x0 + kDx[heading] * len + static_cast<i32>(rng.below(9)) - 4, 4, m.width() - 5);
        const i32 y1 = clamp_of(y0 + kDy[heading] * len + static_cast<i32>(rng.below(9)) - 4, 4, m.height() - 5);
        // Starts and ends out at sea are not drags anyone makes.
        if (m.tile(x0, y0).ground == static_cast<u8>(Ground::Water) || m.tile(x1, y1).ground == static_cast<u8>(Ground::Water)) {
            --k;
            continue;
        }
        const tool::Node a = tool::nearest_node(x0 * kTileMm + kHalfTileMm, y0 * kTileMm + 1000);
        const tool::Node b = tool::nearest_node(x1 * kTileMm + kHalfTileMm, y1 * kTileMm + 1000);
        tool::DragOptions opt;
        if (stay) opt.profile = tool::Profile::StayLevel;
        opt.curve_radius_m = kinks ? -1 : 0;
        auto t0 = std::chrono::steady_clock::now();
        tool::Node got = b;
        const Command c = route ? tool::route_track(m, *content, a, b, opt, &got) : tool::drag_track(m, *content, a, b, opt, &got);
        if (got.hx != b.hx || got.hy != b.hy) ++short_of;
        t_drag.push_back(ms_since(t0));
        std::vector<TrackItem> items;
        track_items_of(c, items);
        if (items.empty()) {
            ++empty;
            first_codes["(empty command)"]++;
            if (shown < show) {
                std::printf("empty: (%d,%d) -> (%d,%d) len %d, ground %d..%d\n", x0, y0, x1, y1, len, m.tile_low(x0, y0), m.tile_low(x1, y1));
                ++shown;
            }
            continue;
        }
        // Bends: changes of heading along the route (a diagonal run alternates two pieces: no bend).
        for (std::size_t i = 2; i < items.size(); ++i) {
            const bool s0 = piece_is_straight(static_cast<Piece>(items[i].piece));
            const bool s1 = piece_is_straight(static_cast<Piece>(items[i - 1].piece));
            const bool s2 = piece_is_straight(static_cast<Piece>(items[i - 2].piece));
            if (s0 != s1 || (s0 && items[i].piece != items[i - 1].piece) || (!s0 && !s1 && !s2 && items[i].piece != items[i - 2].piece)) ++bends;
        }
        pieces += static_cast<i64>(items.size());
        t0 = std::chrono::steady_clock::now();
        const Plan p = w.plan(c);
        t_plan.push_back(ms_since(t0));
        for (const TrackItem& it : items) {
            if (it.layer == kLayerBridge) ++bridges;
            if (it.layer == kLayerTunnel) ++tunnels;
        }
        for (const PlanItem& pi : p.items) {
            if (pi.layer != kLayerSurface) continue;
            const i8 lo = std::min({pi.d[0], pi.d[1], pi.d[2], pi.d[3]});
            const i8 hi = std::max({pi.d[0], pi.d[1], pi.d[2], pi.d[3]});
            if (lo < -1) ++cut_tiles;
            if (hi > 1) ++fill_tiles;
        }
        if (p.ok()) {
            ++ok;
            continue;
        }
        ++bad;
        first_codes[err_text(p.problems[0].code)]++;
        std::vector<Err> seen;
        for (const PlanProblem& pr : p.problems)
            if (std::find(seen.begin(), seen.end(), pr.code) == seen.end()) {
                seen.push_back(pr.code);
                all_codes[err_text(pr.code)]++;
            }
        if (shown < show) {
            const PlanProblem& pr = p.problems[0];
            std::printf("bad: (%d,%d) -> (%d,%d), %zu pieces, %zu problems, first %s at (%d,%d) n1 %d n2 %d", x0, y0, x1, y1, items.size(), p.problems.size(),
                        err_text(pr.code), pr.x, pr.y, pr.n1, pr.n2);
            if (pr.item >= 0) {
                const PlanItem& it = p.items[static_cast<std::size_t>(pr.item)];
                const Tile& t = m.tile(it.x, it.y);
                std::printf(" | item %d/%zu piece %d layer %d level %d form %d; ground %d..%d road %x blocked %d water %d track %x", pr.item, p.items.size(), it.piece, it.layer, it.level,
                            it.formation, m.tile_low(it.x, it.y), m.tile_high(it.x, it.y), t.road, (t.flags & kTileBlocked) != 0, t.ground == static_cast<u8>(Ground::Water), t.track);
            }
            std::printf("\n");
            ++shown;
        }
    }
    std::sort(t_drag.begin(), t_drag.end());
    std::sort(t_plan.begin(), t_plan.end());
    const auto pct = [](const std::vector<double>& v, double q) { return v.empty() ? 0.0 : v[std::min(v.size() - 1, static_cast<std::size_t>(q * static_cast<double>(v.size())))]; };
    std::printf("\n%d drags of %d to %d tiles on %s: %d buildable, %d with problems, %d empty\n", drags, min_len, max_len, m.name.c_str(), ok, bad, empty);
    std::printf("ended short of the pointer: %d; %.2f bends a route, %.0f pieces a route\n", short_of, static_cast<double>(bends) / drags, static_cast<double>(pieces) / drags);
    std::printf("bridge tiles %lld, tunnel tiles %lld, tiles with >1 m cut %lld, >1 m fill %lld\n", static_cast<long long>(bridges), static_cast<long long>(tunnels),
                static_cast<long long>(cut_tiles), static_cast<long long>(fill_tiles));
    std::printf("first problem:\n");
    for (const auto& [k, v] : first_codes) std::printf("  %5d  %s\n", v, k.c_str());
    std::printf("any problem:\n");
    for (const auto& [k, v] : all_codes) std::printf("  %5d  %s\n", v, k.c_str());
    std::printf("drag_track ms: median %.3f, 90%% %.3f, 99%% %.3f, max %.3f\n", pct(t_drag, 0.5), pct(t_drag, 0.9), pct(t_drag, 0.99), t_drag.empty() ? 0 : t_drag.back());
    std::printf("plan ms:       median %.3f, 90%% %.3f, 99%% %.3f, max %.3f\n", pct(t_plan, 0.5), pct(t_plan, 0.9), pct(t_plan, 0.99), t_plan.empty() ? 0 : t_plan.back());
    return 0;
}
