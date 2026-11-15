// The autopilot's road company (docs/core/api.md 20): bus lines in and between towns (feeding the
// railway's stations where they can join them) and lorry lines from producers to takers, built with
// the player's own commands, given vehicles as their stops fill up and the era's newest models as
// they come on sale. So the balance can measure road against rail. Included by autopilot.cpp.
#pragma once

#include <algorithm>
#include <cstdio>
#include <string>
#include <vector>

#include "wb/api.h"
#include "wb/road.h"

namespace road_pilot {

using namespace wb;

struct RLine {
    std::string name;
    bool freight = false;
    i32 cargo = -1;
    u32 line = kNoId;
    u32 st_a = kNoId, st_b = kNoId;
    u32 depot = kNoId;
    i32 tiles = 0;          // straight distance between its stops
    bool feeder = false;    // one of its stops is part of a railway station
    i64 built = 0;          // roads, stops, depot
    i64 bought = 0;
    i64 income = 0, running = 0;  // since it opened
    i64 year_income = 0, year_running = 0;
    u32 deliveries = 0;     // units delivered
    u32 arrivals = 0;       // at either stop
    i32 opened_year = 0;
    u32 opened_month = 0;
};

struct RoadPilot {
    std::vector<RLine> lines;
    std::vector<std::string> notes;
    int step = 0;           // the next project
    u32 next_month = 6;     // economy month it is tried
    int max_steps = 6;      // projects in all (the performance gate's busy game opens more)
    u32 step_gap = 9;       // months between them
    i64 reserve = 20000;    // money kept back

    // ---- helpers ----
    static bool joined(const World& w, u32 a, u32 b) {
        std::vector<u8> seen(w.map.tile_count(), 0);
        std::vector<u32> todo{a};
        seen[a] = 1;
        while (!todo.empty()) {
            const u32 t = todo.back();
            todo.pop_back();
            if (t == b) return true;
            const u8 e = road_edges(w.map.tile_at(t).road);
            for (int k = 0; k < 4; ++k) {
                if ((e & (1u << k)) == 0) continue;
                const i32 x = w.map.tile_x(t) + kEdgeDx[k], y = w.map.tile_y(t) + kEdgeDy[k];
                if (!w.map.has_tile(x, y)) continue;
                const u32 n = w.map.tile_index(x, y);
                if (seen[n] != 0 || (road_edges(w.map.tile_at(n).road) & (1u << ((k + 2) & 3))) == 0) continue;
                seen[n] = 1;
                todo.push_back(n);
            }
        }
        return false;
    }

    // A straight road tile for a drive-through stop near (cx, cy) within r, not within 6 of `avoid`.
    static bool stop_tile(const World& w, i32 cx, i32 cy, i32 r, i32& ox, i32& oy, const std::vector<u32>& avoid) {
        i64 best = -1;
        for (i32 y = cy - r; y <= cy + r; ++y)
            for (i32 x = cx - r; x <= cx + r; ++x) {
                if (!w.map.has_tile(x, y)) continue;
                const Tile& t = w.map.tile(x, y);
                const u8 e = road_edges(t.road);
                if ((e != 5 && e != 10) || t.track != 0 || t.station != 0 || (t.flags & kTileRoadDeck) != 0 || road_class(t.road) < kRoadStreet) continue;
                bool near = false;
                for (const u32 a : avoid) near = near || max_of(abs_of(w.map.tile_x(a) - x), abs_of(w.map.tile_y(a) - y)) < 6;
                if (near) continue;
                const i64 score = static_cast<i64>(abs_of(x - cx) + abs_of(y - cy)) * 1000 + y * 7 + x;
                if (best < 0 || score < best) {
                    best = score;
                    ox = x;
                    oy = y;
                }
            }
        return best >= 0;
    }

    // A free tile beside a road near (cx, cy) for a depot or a bay (kind 0: a depot).
    static bool off_road(const World& w, i32 cx, i32 cy, i32 r, int kind, i32& ox, i32& oy, int& rot) {
        for (i32 d = 0; d <= r; ++d)
            for (i32 y = cy - d; y <= cy + d; ++y)
                for (i32 x = cx - d; x <= cx + d; ++x) {
                    if (max_of(abs_of(x - cx), abs_of(y - cy)) != d || !w.map.has_tile(x, y)) continue;
                    for (int e = 0; e < 4; ++e) {
                        const Command c = kind == 0 ? cmd::build_road_depot(x, y, e) : cmd::build_road_stop(x, y, kind, e, -2);
                        if (!w.plan(c).ok()) continue;
                        ox = x;
                        oy = y;
                        rot = e;
                        return true;
                    }
                }
        return false;
    }

    // The company's station with platforms nearest (x, y) within 16 tiles, to join a stop to (a feeder), or -1.
    static i32 rail_station_near(const World& w, i32 x, i32 y) {
        i32 best = -1, best_d = kStationJoinFarTiles + 1;
        for (u32 i = 0; i < w.stations.slot_count(); ++i) {
            if (!w.stations.alive_at(i) || w.stations.at(i).owner != 0 || w.stations.at(i).tiles.empty()) continue;
            for (const u32 ti : w.stations.at(i).tiles) {
                const i32 d = max_of(abs_of(w.map.tile_x(ti) - x), abs_of(w.map.tile_y(ti) - y));
                if (d < best_d) {
                    best_d = d;
                    best = static_cast<i32>(w.stations.id_at(i));
                }
            }
        }
        return best;
    }

    // The era's best road vehicle for a cargo: on sale, the most capacity times speed.
    static int best_vehicle(const World& w, i32 cargo) {
        int best = -1;
        i64 score = 0;
        for (std::size_t i = 0; i < w.content->vehicles.size(); ++i) {
            const VehicleType& vt = w.content->vehicles[i];
            if (vt.mode != kModeRoad || vt.cargo != cargo || !vt.on_sale(w.cal.year)) continue;
            const i64 s = static_cast<i64>(vt.capacity) * vt.max_speed_mm_s;
            if (best < 0 || s > score) {
                best = static_cast<int>(i);
                score = s;
            }
        }
        return best;
    }

    bool build(World& w, const Command& c, i64* cost, u32* id, const char* what) {
        const Plan p = w.plan(c);
        if (!p.ok()) {
            notes.push_back(std::string(what) + ": " + err_text(p.problems[0].code) + " at " + std::to_string(p.problems[0].x) + "," + std::to_string(p.problems[0].y));
            return false;
        }
        const CmdResult r = w.execute(c);
        if (!r.ok()) return false;
        if (cost != nullptr) *cost += r.cost;
        if (id != nullptr) *id = r.id;
        return true;
    }

    // Roads join tile a to tile b: if not, lays a routed main road (at most `budget`).
    bool connect(World& w, u32 a, u32 b, i64 budget, i64& cost) {
        if (joined(w, a, b)) return true;
        tool::RoadDragOptions o;
        o.route = true;
        o.cls = kRoadMain;
        const Command road = tool::drag_road(w.map, w.map.tile_x(a), w.map.tile_y(a), w.map.tile_x(b), w.map.tile_y(b), o);
        const Plan p = w.plan(road);
        if (!p.ok() || p.cost > budget) {
            notes.push_back(std::string("a road between ") + std::to_string(w.map.tile_x(a)) + "," + std::to_string(w.map.tile_y(a)) + " and " + std::to_string(w.map.tile_x(b)) + "," +
                            std::to_string(w.map.tile_y(b)) + ": " + (p.ok() ? "too dear" : err_text(p.problems[0].code)));
            return false;
        }
        return build(w, road, &cost, nullptr, "road") && joined(w, a, b);
    }

    // A road line between two stations; its vehicle the era's best for the cargo; `n` of them.
    bool open_line(World& w, RLine& l, i32 cargo, int n) {
        const int v = best_vehicle(w, cargo);
        if (v < 0) {
            notes.push_back(l.name + ": no road vehicle on sale for it");
            return false;
        }
        i64 c = 0;
        if (!build(w, cmd::create_line(), &c, &l.line, "line")) return false;
        w.execute(cmd::set_name(2, l.line, l.name.substr(0, 31)));
        w.execute(cmd::line_add_stop(l.line, l.st_a, 0, 0));
        w.execute(cmd::line_add_stop(l.line, l.st_b, 0, 0));
        w.execute(cmd::line_set_consist(l.line, {v}));
        for (int k = 0; k < n; ++k) {
            i64 price = 0;
            if (!build(w, cmd::buy_road_vehicle(l.line, l.depot), &price, nullptr, "vehicle")) break;
            l.bought += price;
        }
        l.cargo = cargo;
        l.opened_year = w.cal.year;
        l.opened_month = w.economy_month();
        const Station* a = w.stations.get(l.st_a);
        const Station* b = w.stations.get(l.st_b);
        if (a != nullptr && b != nullptr)
            l.tiles = max_of(abs_of(w.map.tile_x(a->ref_tile) - w.map.tile_x(b->ref_tile)), abs_of(w.map.tile_y(a->ref_tile) - w.map.tile_y(b->ref_tile)));
        lines.push_back(l);
        return true;
    }

    // ---- projects ----
    std::vector<u32> towns_by_size(const World& w) const {
        std::vector<u32> t;
        for (u32 i = 0; i < w.towns.slot_count(); ++i)
            if (w.towns.alive_at(i)) t.push_back(i);
        std::sort(t.begin(), t.end(), [&](u32 a, u32 b) { return w.towns.at(a).population != w.towns.at(b).population ? w.towns.at(a).population > w.towns.at(b).population : a < b; });
        return t;
    }

    // Buses across a town: two stops either side of the centre; one joins the railway station if near.
    bool town_buses(World& w, u32 slot) {
        const Town& t = w.towns.at(slot);
        RLine l;
        l.name = t.name + " buses";
        std::vector<u32> used;
        i32 ax = 0, ay = 0, bx = 0, by = 0;
        const i32 rail = rail_station_near(w, t.cx, t.cy);
        // Far enough apart to be paid (a journey under 160 m pays nothing): about 30 tiles.
        if (!stop_tile(w, t.cx - 15, t.cy, 4, ax, ay, used)) return false;
        const i32 join_a = rail >= 0 && w.stations.get(static_cast<u32>(rail)) != nullptr ? rail : -2;
        if (!build(w, cmd::build_road_stop(ax, ay, kPartBusStop, 0, join_a), &l.built, &l.st_a, "bus stop") &&
            !build(w, cmd::build_road_stop(ax, ay, kPartBusStop, 0, -2), &l.built, &l.st_a, "bus stop"))
            return false;
        l.feeder = w.stations.get(l.st_a) != nullptr && !w.stations.get(l.st_a)->tiles.empty();
        used.push_back(w.map.tile_index(ax, ay));
        if (!stop_tile(w, t.cx + 15, t.cy, 4, bx, by, used) || !build(w, cmd::build_road_stop(bx, by, kPartBusStop, 0, -2), &l.built, &l.st_b, "bus stop")) return false;
        if (!joined(w, w.map.tile_index(ax, ay), w.map.tile_index(bx, by))) {
            notes.push_back(l.name + ": its stops are not joined by road");
            return false;
        }
        i32 dx = 0, dy = 0;
        int rot = 0;
        if (!off_road(w, t.cx, t.cy, 12, 0, dx, dy, rot) || !build(w, cmd::build_road_depot(dx, dy, rot), &l.built, &l.depot, "road depot")) return false;
        return open_line(w, l, w.content->passengers, 2);
    }

    // Buses between two towns near each other (a short hop).
    bool intertown_buses(World& w) {
        const std::vector<u32> t = towns_by_size(w);
        if (t.size() < 2) return false;
        u32 a = t[0], b = t[1];
        i32 best = 1 << 30;
        for (std::size_t i = 0; i < t.size(); ++i)
            for (std::size_t j = i + 1; j < t.size(); ++j) {
                const i32 d = max_of(abs_of(w.towns.at(t[i]).cx - w.towns.at(t[j]).cx), abs_of(w.towns.at(t[i]).cy - w.towns.at(t[j]).cy));
                if (d < best) {
                    best = d;
                    a = t[i];
                    b = t[j];
                }
            }
        RLine l;
        l.name = w.towns.at(a).name + " - " + w.towns.at(b).name + " buses";
        std::vector<u32> used;
        for (const RLine& o : lines) {
            if (const Station* s = w.stations.get(o.st_a)) used.push_back(s->ref_tile);
            if (const Station* s = w.stations.get(o.st_b)) used.push_back(s->ref_tile);
        }
        i32 ax = 0, ay = 0, bx = 0, by = 0;
        if (!stop_tile(w, w.towns.at(a).cx, w.towns.at(a).cy, 8, ax, ay, used) || !stop_tile(w, w.towns.at(b).cx, w.towns.at(b).cy, 8, bx, by, used)) return false;
        if (!connect(w, w.map.tile_index(ax, ay), w.map.tile_index(bx, by), 40000, l.built)) return false;
        const i32 ra = rail_station_near(w, ax, ay);
        if (!build(w, cmd::build_road_stop(ax, ay, kPartBusStop, 0, ra >= 0 ? ra : -2), &l.built, &l.st_a, "bus stop") &&
            !build(w, cmd::build_road_stop(ax, ay, kPartBusStop, 0, -2), &l.built, &l.st_a, "bus stop"))
            return false;
        if (!build(w, cmd::build_road_stop(bx, by, kPartBusStop, 0, -2), &l.built, &l.st_b, "bus stop")) return false;
        l.feeder = !w.stations.get(l.st_a)->tiles.empty();
        i32 dx = 0, dy = 0;
        int rot = 0;
        if (!off_road(w, ax, ay, 10, 0, dx, dy, rot) || !build(w, cmd::build_road_depot(dx, dy, rot), &l.built, &l.depot, "road depot")) return false;
        return open_line(w, l, w.content->passengers, 2);
    }

    // Lorries from a producer to the nearest taker of its cargo within 70 tiles, bay to bay.
    bool lorries(World& w, int nth) {
        struct Cand {
            i32 d;
            u32 a, b;
            i32 cargo;
        };
        std::vector<Cand> cands;
        for (u32 i = 0; i < w.industries.slot_count(); ++i) {
            if (!w.industries.alive_at(i)) continue;
            const IndustryType& it = w.content->industries[w.industries.at(i).type];
            std::vector<i32> makes;
            for (const CargoAmount& c : it.produce) makes.push_back(c.cargo);
            for (const CargoAmount& c : it.outputs) makes.push_back(c.cargo);
            for (const i32 cargo : makes) {
                for (u32 j = 0; j < w.industries.slot_count(); ++j) {
                    if (j == i || !w.industries.alive_at(j)) continue;
                    const IndustryType& jt = w.content->industries[w.industries.at(j).type];
                    bool takes = false;
                    for (const i16 c : jt.accepts) takes = takes || c == cargo;
                    for (const CargoAmount& c : jt.inputs) takes = takes || c.cargo == cargo;
                    if (!takes) continue;
                    const i32 d = max_of(abs_of(w.industries.at(i).x - w.industries.at(j).x), abs_of(w.industries.at(i).y - w.industries.at(j).y));
                    if (d <= 70) cands.push_back(Cand{d, i, j, cargo});
                }
            }
        }
        std::sort(cands.begin(), cands.end(), [](const Cand& x, const Cand& y) { return x.d != y.d ? x.d < y.d : (x.a != y.a ? x.a < y.a : x.b < y.b); });
        int skip = nth;
        for (const Cand& c : cands) {
            bool done = false;
            for (const RLine& o : lines) done = done || (o.freight && o.cargo == c.cargo && o.name.find(w.industries.at(c.a).name) != std::string::npos);
            if (done) continue;
            if (best_vehicle(w, c.cargo) < 0) continue;
            // Not where a station already collects it (the trains would take it all: the best-rated station gets
            // the output), and not from works that make nothing yet.
            bool served = false;
            const Industry& from = w.industries.at(c.a);
            for (u32 s = 0; s < w.stations.slot_count() && !served; ++s) {
                if (!w.stations.alive_at(s) || !w.stations.at(s).cargo[c.cargo].active) continue;
                const Station& st = w.stations.at(s);
                const i32 sx = w.map.tile_x(st.ref_tile), sy = w.map.tile_y(st.ref_tile);
                served = max_of(abs_of(sx - from.x), abs_of(sy - from.y)) <= 18;
            }
            if (served || w.content->industries[from.type].produce.empty()) continue;
            if (skip-- > 0) continue;
            RLine l;
            l.freight = true;
            l.name = w.industries.at(c.a).name + " to " + w.industries.at(c.b).name + " lorries";
            const Industry* ends[2] = {&w.industries.at(c.a), &w.industries.at(c.b)};
            u32 st[2] = {kNoId, kNoId};
            u32 fronts[2] = {0, 0};
            bool good = true;
            for (int k = 0; k < 2 && good; ++k) {
                const IndustryType& it = w.content->industries[ends[k]->type];
                i32 bxp = 0, byp = 0;
                int rot = 0;
                good = off_road(w, ends[k]->x + it.fp_w / 2, ends[k]->y + it.fp_h / 2, it.fp_w + 4, kPartLorryBay, bxp, byp, rot);
                if (!good) {
                    // No road by the yard: lay one from the nearest road the network reaches, then the bay.
                    const i32 cx = ends[k]->x + it.fp_w / 2, cy = ends[k]->y - 2;
                    if (!w.map.has_tile(cx, cy - 1)) break;
                    i64 best = -1;
                    u32 to = 0;
                    for (i32 y = cy - 40; y <= cy + 40; ++y)
                        for (i32 x = cx - 40; x <= cx + 40; ++x)
                            if (w.map.has_tile(x, y) && w.map.tile(x, y).road != 0 && w.map.tile(x, y).track == 0 && (abs_of(x - cx) + abs_of(y - cy) < best || best < 0)) {
                                best = abs_of(x - cx) + abs_of(y - cy);
                                to = w.map.tile_index(x, y);
                            }
                    if (best < 0) break;
                    tool::RoadDragOptions o;
                    o.route = true;
                    const Command road = tool::drag_road(w.map, cx, cy - 1, w.map.tile_x(to), w.map.tile_y(to), o);
                    const Plan p = w.plan(road);
                    if (!p.ok() || p.cost > 30000 || !build(w, road, &l.built, nullptr, "lorry road")) break;
                    good = off_road(w, cx, cy, 3, kPartLorryBay, bxp, byp, rot);
                    if (!good) break;
                }
                good = build(w, cmd::build_road_stop(bxp, byp, kPartLorryBay, rot, -2), &l.built, &st[k], "lorry bay");
                fronts[k] = w.map.tile_index(bxp + kEdgeDx[rot], byp + kEdgeDy[rot]);
            }
            if (!good || st[0] == kNoId || st[1] == kNoId) continue;
            if (!connect(w, fronts[0], fronts[1], 60000, l.built)) continue;
            l.st_a = st[0];
            l.st_b = st[1];
            const Station* sa = w.stations.get(st[0]);
            i32 dx = 0, dy = 0;
            int rot = 0;
            if (!off_road(w, sa->parts[0].x0, sa->parts[0].y0, 8, 0, dx, dy, rot) || !build(w, cmd::build_road_depot(dx, dy, rot), &l.built, &l.depot, "road depot")) continue;
            if (open_line(w, l, c.cargo, 2)) return true;
        }
        return false;
    }

    // Lorries from works to a town that takes what they make (goods, fuel, flour, planks, paper): the
    // short hops road freight is good at. A works that made some last month, a town within 60 tiles.
    bool town_lorries(World& w) {
        struct Cand {
            i32 d;
            u32 ind, town;
            i32 cargo;
        };
        std::vector<Cand> cands;
        for (u32 i = 0; i < w.industries.slot_count(); ++i) {
            if (!w.industries.alive_at(i)) continue;
            const Industry& ind = w.industries.at(i);
            const IndustryType& it = w.content->industries[ind.type];
            for (const CargoAmount& o : it.outputs) {
                const std::string& id = w.content->cargo[static_cast<std::size_t>(o.cargo)].id;
                if (id != "goods" && id != "fuel" && id != "flour" && id != "planks" && id != "paper") continue;
                if (o.cargo < 0 || o.cargo >= kMaxCargo || ind.cargo[o.cargo].produced_last == 0 || best_vehicle(w, o.cargo) < 0) continue;
                bool done = false;
                for (const RLine& l : lines) done = done || (l.freight && l.cargo == o.cargo && l.name.find(ind.name) != std::string::npos);
                for (u32 st = 0; st < w.stations.slot_count() && !done; ++st) // the railway carries it already: it would get all of it
                    done = w.stations.alive_at(st) && w.stations.at(st).cargo[o.cargo].active &&
                           max_of(abs_of(w.map.tile_x(w.stations.at(st).ref_tile) - ind.x), abs_of(w.map.tile_y(w.stations.at(st).ref_tile) - ind.y)) <= 18;
                if (done) continue;
                for (u32 t = 0; t < w.towns.slot_count(); ++t) {
                    if (!w.towns.alive_at(t)) continue;
                    const i32 d = max_of(abs_of(w.towns.at(t).cx - ind.x), abs_of(w.towns.at(t).cy - ind.y));
                    if (d >= 20 && d <= 60) cands.push_back(Cand{d, i, t, o.cargo});
                }
            }
        }
        std::sort(cands.begin(), cands.end(), [](const Cand& x, const Cand& y) { return x.d != y.d ? x.d < y.d : (x.ind != y.ind ? x.ind < y.ind : x.town < y.town); });
        for (const Cand& c : cands) {
            const Industry& ind = w.industries.at(c.ind);
            const Town& town = w.towns.at(c.town);
            const IndustryType& it = w.content->industries[ind.type];
            RLine l;
            l.freight = true;
            l.name = ind.name + " to " + town.name + " lorries";
            i32 ax = 0, ay = 0, bx = 0, by = 0;
            int ra = 0, rb = 0;
            if (!off_road(w, ind.x + it.fp_w / 2, ind.y + it.fp_h / 2, it.fp_w + 4, kPartLorryBay, ax, ay, ra)) continue;
            if (!off_road(w, town.cx, town.cy, 8, kPartLorryBay, bx, by, rb)) continue;
            const u32 fa = w.map.tile_index(ax + kEdgeDx[ra], ay + kEdgeDy[ra]);
            const u32 fb = w.map.tile_index(bx + kEdgeDx[rb], by + kEdgeDy[rb]);
            if (!connect(w, fa, fb, 40000, l.built)) continue;
            if (!build(w, cmd::build_road_stop(ax, ay, kPartLorryBay, ra, -2), &l.built, &l.st_a, "lorry bay")) continue;
            if (!build(w, cmd::build_road_stop(bx, by, kPartLorryBay, rb, -2), &l.built, &l.st_b, "lorry bay")) continue;
            const Station* sb = w.stations.get(l.st_b);
            if (sb == nullptr || !sb->cargo[c.cargo].accepted) { // the town's shops do not take enough of it there
                notes.push_back(l.name + ": the town does not take it there");
                w.execute(cmd::remove_road_stop(bx, by));
                continue;
            }
            i32 dx = 0, dy = 0;
            int rot = 0;
            if (!off_road(w, ax, ay, 8, 0, dx, dy, rot) || !build(w, cmd::build_road_depot(dx, dy, rot), &l.built, &l.depot, "road depot")) continue;
            if (open_line(w, l, c.cargo, 2)) return true;
        }
        return false;
    }

    // ---- each month ----
    void monthly(World& w, bool quiet) {
        const u32 month = w.economy_month();
        // The year's books, from the vehicles.
        for (RLine& l : lines) {
            i64 inc = 0, run = 0;
            for (u32 i = 0; i < w.road_vehicles.slot_count(); ++i) {
                if (!w.road_vehicles.alive_at(i) || w.road_vehicles.at(i).line != l.line) continue;
                inc += w.road_vehicles.at(i).last_month.income;
                run += w.road_vehicles.at(i).last_month.cost;
            }
            l.income += inc;
            l.running += run;
            l.year_income += inc;
            l.year_running += run;
        }
        if (month >= next_month && step < max_steps && w.companies[0].money > reserve + 60000) {
            const std::vector<u32> t = towns_by_size(w);
            bool okp = false;
            const char* what = "";
            switch (step) {
            case 0: okp = !t.empty() && town_buses(w, t[0]); what = "town buses"; break;
            case 1: okp = lorries(w, 0) || town_lorries(w); what = "lorries"; break;
            case 2: okp = intertown_buses(w); what = "buses between towns"; break;
            case 3: okp = town_lorries(w) || lorries(w, 0); what = "lorries"; break;
            case 4: okp = t.size() > 1 && town_buses(w, t[1]); what = "town buses"; break;
            default:
                if (step >= 6 && step % 2 == 0 && t.size() > static_cast<std::size_t>(step / 2)) { okp = town_buses(w, t[static_cast<std::size_t>(step / 2)]); what = "town buses"; }
                else { okp = town_lorries(w) || lorries(w, 0); what = "lorries"; }
                break;
            }
            if (!quiet) std::printf("  road: %s %s%s\n", what, okp ? "opened: " : "not built", okp ? lines.back().name.c_str() : "");
            ++step;
            next_month = month + step_gap;
        }
        // More vehicles where the first stop fills up; the era's model for new ones.
        for (RLine& l : lines) {
            const int v = best_vehicle(w, l.cargo);
            Line* line = w.lines.get(l.line);
            if (line == nullptr) continue;
            if (v >= 0 && (line->consist.empty() || line->consist[0] != static_cast<u16>(v))) w.execute(cmd::line_set_consist(l.line, {v}));
            const Station* a = w.stations.get(l.st_a);
            if (a == nullptr || l.cargo < 0 || line->consist.empty()) continue;
            u32 n = 0;
            for (u32 i = 0; i < w.road_vehicles.slot_count(); ++i) n += w.road_vehicles.alive_at(i) && w.road_vehicles.at(i).line == l.line ? 1u : 0u;
            const i32 cap = w.content->vehicles[line->consist[0]].capacity;
            if (n < 6 && a->cargo[l.cargo].waiting > static_cast<u32>(3 * cap) && w.companies[0].money > reserve + 30000) {
                i64 price = 0;
                if (build(w, cmd::buy_road_vehicle(l.line, l.depot), &price, nullptr, "vehicle")) l.bought += price;
            }
            // Old ones go: sent home past their life plus five years, sold there, replaced by the line's model.
            for (u32 i = 0; i < w.road_vehicles.slot_count(); ++i) {
                if (!w.road_vehicles.alive_at(i) || w.road_vehicles.at(i).line != l.line) continue;
                RoadVehicle& rv = w.road_vehicles.at(i);
                const u32 id = w.road_vehicles.id_at(i);
                const VehicleType& vt = w.content->vehicles[rv.vehicles[0]];
                if (rv.state == RoadState::InDepot && rv.hold) {
                    if (w.execute(cmd::sell_road_vehicle(id)).ok()) {
                        i64 price = 0;
                        if (build(w, cmd::buy_road_vehicle(l.line, l.depot), &price, nullptr, "vehicle")) l.bought += price;
                    }
                } else if (w.cal.year - rv.built_year > vt.life_years + 5 && rv.depot_target == kNoId) {
                    w.execute(cmd::road_vehicle_to_depot(id, l.depot));
                }
            }
        }
    }

    void event(const World& w, const Event& e) {
        if (e.type == EventType::RoadVehicleArrived) {
            const RoadVehicle* v = w.road_vehicles.get(e.a);
            for (RLine& l : lines)
                if (v != nullptr && l.line == v->line) ++l.arrivals;
        }
        if (e.type != EventType::CargoDelivered || e.mode != kModeRoad) return;
        const RoadVehicle* v = w.road_vehicles.get(e.a);
        if (v == nullptr) return;
        for (RLine& l : lines)
            if (l.line == v->line) l.deliveries += e.d;
    }

    // One cell for the decades table: road lines, vehicles, the decade's... (income this year so far).
    std::string summary(const World& w) const {
        u32 n = 0;
        for (u32 i = 0; i < w.road_vehicles.slot_count(); ++i) n += w.road_vehicles.alive_at(i) ? 1u : 0u;
        i64 inc = 0, run = 0;
        for (const RLine& l : lines) {
            inc += l.income;
            run += l.running;
        }
        char b[96];
        std::snprintf(b, sizeof(b), "road %zu lines %u veh, %lld in %lld out", lines.size(), n, static_cast<long long>(inc), static_cast<long long>(run));
        return b;
    }

    void report(const World& w) const {
        std::printf("road lines:\n");
        for (const RLine& l : lines) {
            const u32 months = max_of<u32>(1, w.economy_month() - l.opened_month);
            u32 n = 0;
            for (u32 i = 0; i < w.road_vehicles.slot_count(); ++i) n += w.road_vehicles.alive_at(i) && w.road_vehicles.at(i).line == l.line ? 1u : 0u;
            const i64 per_vehicle_year = n > 0 ? (l.income - l.running) * 12 / static_cast<i64>(months) / static_cast<i64>(n) : 0;
            std::printf("  %-52s %3d tiles%s, %u vehicles, built %7lld, bought %7lld, income %8lld, running %7lld, profit per vehicle-year %6lld, units %u\n", l.name.c_str(), l.tiles,
                        l.feeder ? " (feeds the railway)" : "", n, static_cast<long long>(l.built), static_cast<long long>(l.bought), static_cast<long long>(l.income),
                        static_cast<long long>(l.running), static_cast<long long>(per_vehicle_year), l.deliveries);
            const Station* a = w.stations.get(l.st_a);
            if (a != nullptr && l.cargo >= 0) {
                int states[12] = {};
                for (u32 i = 0; i < w.road_vehicles.slot_count(); ++i)
                    if (w.road_vehicles.alive_at(i) && w.road_vehicles.at(i).line == l.line) ++states[static_cast<int>(w.road_vehicles.at(i).state) % 12];
                std::printf("      arrivals %u; first stop: waiting %u, rating %d%%; vehicles now: driving %d, queued %d, loading %d, no route %d, in depot %d\n", l.arrivals, a->cargo[l.cargo].waiting,
                            a->cargo[l.cargo].rating / 10, states[4] + states[5] + states[6], states[7], states[8], states[11], states[1]);
            }
        }
        for (const std::string& s : notes) std::printf("  road note: %s\n", s.c_str());
    }
};

} // namespace road_pilot
