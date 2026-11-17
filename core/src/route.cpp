// Routing: A* over the track graph from the end of a train's path to a
// platform of the next stop on its line.
#include <algorithm>
#include <functional>
#include <vector>

#include "sim_internal.h"
#include "wb/balance.h"

namespace wb {

namespace route_impl {

constexpr i32 kTurnPenaltyMm = 2000; // a 45 degree connection costs this much extra

struct Goal {
    PieceRef entry = 0; // first platform piece, in the direction of travel
    i32 hx = 0;         // its entry node, half-tile coordinates
    i32 hy = 0;
    i32 tiles = 0;      // length of the platform run
    bool busy = false;  // another train holds some of it
};

void node_of(const Map& m, PieceRef r, Edge e, i32& hx, i32& hy) {
    const u32 ti = ref_tile(r);
    hx = m.tile_x(ti) * 2 + kEdgeHx[e];
    hy = m.tile_y(ti) * 2 + kEdgeHy[e];
}

// No track route between two nodes is shorter than this.
i32 octile_mm(i32 dx, i32 dy) {
    dx = abs_of(dx);
    dy = abs_of(dy);
    const i32 lo = min_of(dx, dy);
    const i32 hi = max_of(dx, dy);
    return (hi - lo) * kHalfTileMm + lo * kDiagonalMm;
}

i32 heuristic(const Map& m, PieceRef r, const std::vector<Goal>& goals) {
    i32 hx = 0;
    i32 hy = 0;
    node_of(m, r, ref_exit_edge(r), hx, hy);
    i32 best = 0x7FFFFFFF;
    for (const Goal& g : goals) {
        if (g.entry == r) return 0;
        best = min_of(best, octile_mm(g.hx - hx, g.hy - hy));
    }
    return best;
}

void collect_goals(const World& w, u32 index, const LineStop& stop, std::vector<Goal>& goals) {
    const Station* st = w.stations.get(stop.station);
    if (st == nullptr) return;
    std::vector<PlatformRun> runs;
    w.station_runs(*st, runs);
    const Map& m = w.map;
    for (std::size_t i = 0; i < runs.size(); ++i) {
        if (stop.platform != 0 && static_cast<std::size_t>(stop.platform - 1) != i) continue;
        const PlatformRun& run = runs[i];
        const Piece p = axis_piece(run.axis);
        const i32 x = m.tile_x(run.first_tile);
        const i32 y = m.tile_y(run.first_tile);
        const i32 dx = run.axis == kAxisEW ? 1 : 0;
        const i32 dy = run.axis == kAxisNS ? 1 : 0;
        bool busy = false;
        for (i32 k = 0; k < run.tiles && !busy; ++k) {
            const u32 holder = w.res.blocker(make_ref(m.tile_index(x + dx * k, y + dy * k), static_cast<Layer>(run.layer), p, 0));
            busy = holder != kNoId && holder != index;
        }
        Goal fwd;
        fwd.busy = busy;
        fwd.entry = make_ref(run.first_tile, static_cast<Layer>(run.layer), p, 0);
        fwd.tiles = run.tiles;
        node_of(m, fwd.entry, ref_entry_edge(fwd.entry), fwd.hx, fwd.hy);
        goals.push_back(fwd);
        Goal rev;
        rev.busy = busy;
        rev.entry = make_ref(m.tile_index(x + dx * (run.tiles - 1), y + dy * (run.tiles - 1)), static_cast<Layer>(run.layer), p, 1);
        rev.tiles = run.tiles;
        node_of(m, rev.entry, ref_entry_edge(rev.entry), rev.hx, rev.hy);
        goals.push_back(rev);
    }
}

// The platform pieces after the entry piece, in travel order.
void append_run(const Map& m, const Goal& g, std::vector<PieceRef>& refs) {
    const Edge e = ref_exit_edge(g.entry);
    i32 x = m.tile_x(ref_tile(g.entry));
    i32 y = m.tile_y(ref_tile(g.entry));
    for (i32 i = 1; i < g.tiles; ++i) {
        x += kEdgeDx[e];
        y += kEdgeDy[e];
        refs.push_back(make_ref(m.tile_index(x, y), ref_layer(g.entry), ref_piece(g.entry), ref_dir(g.entry)));
    }
}

} // namespace route_impl

namespace route_impl {

// A* from the piece `start` (the search begins with the pieces after it, so it may well come
// round to `start` again) to the first platform piece of a goal. Returns the cost in mm, or
// -1. With station blocks, track another train holds costs extra and a platform another
// train stands at costs a great deal: the train goes round a blockage when it can and
// prefers the free platform.
i64 search(World& w, u32 index, PieceRef start, const std::vector<Goal>& goals, std::vector<PieceRef>* refs, const Goal** reached_out, bool any_rail = false) {
    const Map& m = w.map;
    const TrackGraph& g = w.track_graph();
    const i32 start_d = g.find(start);
    if (start_d < 0 || goals.empty()) return -1;
    const bool traffic = w.signalling != 0;
    const u8 needs = w.trains.at(index).spec.needs;

    World::RouteScratch& sc = w.route;
    const u32 dn = g.directed_count();
    if (sc.stamp.size() != dn) {
        sc.stamp.assign(dn, 0);
        sc.cost.assign(dn, 0);
        sc.parent.assign(dn, 0);
        sc.generation = 0;
    }
    if (++sc.generation == 0) {
        std::fill(sc.stamp.begin(), sc.stamp.end(), 0u);
        sc.generation = 1;
    }
    const u32 gen = sc.generation;
    sc.heap.clear();
    const u32 kRoot = 0xFFFFFFFFu; // parent of the pieces right after the start
    const auto push = [&](u32 d, i32 cost, u32 parent) {
        if (sc.stamp[d] == gen && sc.cost[d] <= cost) return;
        sc.stamp[d] = gen;
        sc.cost[d] = cost;
        sc.parent[d] = parent;
        const i64 f = static_cast<i64>(cost) + heuristic(m, g.ref_at(d), goals);
        sc.heap.push_back((static_cast<u64>(f) << 32) | d);
        std::push_heap(sc.heap.begin(), sc.heap.end(), std::greater<u64>());
    };
    const auto expand = [&](u32 d, i32 cost, bool root) {
        const u32 heading = ref_heading(g.ref_at(d));
        for (u32 k = g.succ_first(d); k < g.succ_end(d); ++k) {
            const u32 nd = g.succ(k);
            const PieceRef nr = g.ref_at(nd);
            if (!any_rail && !rail_allows(piece_rail(m, nr), needs)) continue; // track this train cannot run on
            i32 step = ref_base_len(nr) + (ref_heading(nr) != heading ? kTurnPenaltyMm : 0);
            if (traffic) {
                const u32 holder = w.res.blocker(nr);
                if (holder != kNoId && holder != index) step += static_cast<i32>(balance::kClaimCostMm);
                for (const Goal& goal : goals)
                    if (goal.entry == nr && goal.busy) step += static_cast<i32>(balance::kPlatformBusyMm);
            }
            push(nd, cost + step, root ? kRoot : d);
        }
    };

    const Goal* reached = nullptr;
    u32 reached_d = 0;
    i64 total = -1;
    expand(static_cast<u32>(start_d), 0, true);
    while (!sc.heap.empty() && reached == nullptr) {
        std::pop_heap(sc.heap.begin(), sc.heap.end(), std::greater<u64>());
        const u64 top = sc.heap.back();
        sc.heap.pop_back();
        const u32 d = static_cast<u32>(top & 0xFFFFFFFFu);
        const i32 cost = sc.cost[d];
        const PieceRef r = g.ref_at(d);
        if (static_cast<i64>(top >> 32) > static_cast<i64>(cost) + heuristic(m, r, goals)) continue; // stale entry
        for (const Goal& goal : goals) {
            if (goal.entry == r) {
                reached = &goal;
                reached_d = d;
                total = cost;
                break;
            }
        }
        if (reached == nullptr) expand(d, cost, false);
    }
    if (reached == nullptr) return -1;
    if (refs != nullptr) {
        std::vector<PieceRef> rev;
        for (u32 d = reached_d;;) {
            rev.push_back(g.ref_at(d));
            if (sc.parent[d] == kRoot) break;
            d = sc.parent[d];
            if (rev.size() > dn) return -1; // cannot happen; guards a corrupt parent chain
        }
        refs->assign(rev.rbegin(), rev.rend());
    }
    if (reached_out != nullptr) *reached_out = reached;
    return total;
}

} // namespace route_impl

// Night 5: no route for this train, but one for a train that could run on any track: it is the rail kind
// (an electric train on track without wires), not a gap, that keeps it in.
bool route_needs_rail(World& w, u32 index, PieceRef start) {
    const Line* line = w.lines.get(w.trains.at(index).line);
    if (line == nullptr) return false;
    for (const LineStop& stop : line->stops) {
        std::vector<route_impl::Goal> goals;
        route_impl::collect_goals(w, index, stop, goals);
        if (!goals.empty() && route_impl::search(w, index, start, goals, nullptr, nullptr, true) >= 0) return true;
    }
    return false;
}

PieceRef depot_entry_ref(const Depot& d) {
    const Piece piece = (d.entry == kEdgeN || d.entry == kEdgeS) ? kPieceNS : kPieceEW;
    return make_ref(d.tile, kLayerSurface, piece, kPieceEndA[piece] == d.entry ? 0u : 1u); // it enters by the door
}

namespace route_impl {
void depot_goal(const World& w, u32 index, const Depot& d, std::vector<Goal>& goals) {
    Goal g;
    g.entry = depot_entry_ref(d);
    g.tiles = 1;
    node_of(w.map, g.entry, ref_entry_edge(g.entry), g.hx, g.hy);
    const u32 holder = w.res.blocker(g.entry);
    g.busy = holder != kNoId && holder != index;
    goals.push_back(g);
}
} // namespace route_impl

i64 route_cost_to_depot(World& w, u32 index, PieceRef start, u32 depot) {
    const Depot* d = w.depots.get(depot);
    if (d == nullptr) return -1;
    std::vector<route_impl::Goal> goals;
    route_impl::depot_goal(w, index, *d, goals);
    return route_impl::search(w, index, start, goals, nullptr, nullptr);
}

i64 route_cost_target(World& w, u32 index, PieceRef start) {
    const Train& t = w.trains.at(index);
    if (w.depots.valid(t.depot_target)) return route_cost_to_depot(w, index, start, t.depot_target);
    const Line* line = w.lines.get(t.line);
    if (line == nullptr || line->stops.empty()) return -1;
    const u16 stop = static_cast<u16>((t.leg_count > 0 && t.legs[0].stop != kLegDepot ? t.legs[0].stop : t.next_stop) % line->stops.size());
    return route_cost(w, index, start, line->stops[stop], nullptr);
}

i64 route_cost(World& w, u32 index, PieceRef start, const LineStop& stop, std::vector<PieceRef>* refs) {
    std::vector<route_impl::Goal> goals;
    route_impl::collect_goals(w, index, stop, goals);
    return route_impl::search(w, index, start, goals, refs, nullptr);
}

bool train_plan_leg(World& w, u32 index, i64* cost_out) {
    using namespace route_impl;
    Train& t = w.trains.at(index);
    if (t.leg_count >= 2 || t.path.empty()) return false;
    if (t.leg_count > 0 && t.legs[t.leg_count - 1].stop == kLegDepot) return false; // nothing after the depot
    const Line* line = w.lines.get(t.line);
    const Depot* depot = w.depots.get(t.depot_target);
    if (depot == nullptr && (line == nullptr || line->stops.empty())) return false;
    const u16 stop_index = depot != nullptr ? kLegDepot : static_cast<u16>(t.next_stop % line->stops.size());

    std::vector<Goal> goals;
    if (depot != nullptr) depot_goal(w, index, *depot, goals);
    else collect_goals(w, index, line->stops[stop_index], goals);
    if (goals.empty()) return false;

    const Map& m = w.map;
    const PieceRef start = t.path.back().ref;

    // The start piece itself only counts as reached when a train has just been
    // put on the first piece of the platform. Otherwise the train has to come
    // round to it, so the search begins with the pieces after the start and
    // may well arrive at the start piece again (a loop).
    const Goal* reached = nullptr;
    std::vector<PieceRef> refs;
    i64 cost = 0;
    for (const Goal& goal : goals)
        if (goal.entry == start && t.head_idx + 1 == t.path.size() && t.leg_count == 0) reached = &goal;
    if (reached == nullptr) {
        cost = search(w, index, start, goals, &refs, &reached);
        if (cost < 0 || reached == nullptr) return false;
    }
    if (cost_out != nullptr) *cost_out = cost;
    const std::size_t old_size = t.path.size();
    const std::size_t run_first = refs.empty() ? old_size - 1 : old_size + refs.size() - 1;
    append_run(m, *reached, refs);
    for (const PieceRef r : refs) {
        PathStep s;
        s.ref = r;
        t.path.push_back(s);
    }
    finish_path_steps(m, t.path, old_size, static_cast<std::size_t>(t.head_idx) + 1);

    Leg& leg = t.legs[t.leg_count++];
    leg.stop = stop_index;
    leg.run_first = static_cast<u32>(run_first);
    leg.run_last = static_cast<u32>(t.path.size() - 1);
    if (depot == nullptr) t.next_stop = static_cast<u16>((stop_index + 1u) % line->stops.size());
    train_update_stops(t);
    return true;
}

} // namespace wb
