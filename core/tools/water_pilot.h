// The autopilot's ship line (docs/core/api.md 22, docs/mechanics/15-water.md 6): find a cargo an
// industry makes and another industry takes, both near the same water, and serve them by ship.
// Header-only so that wb_autopilot (core 3) and wb_water_scene share it.
#pragma once

#include <algorithm>
#include <cstdio>
#include <string>
#include <vector>

#include "wb/command.h"
#include "wb/content.h"
#include "wb/road.h"
#include "wb/station.h"
#include "wb/water.h"
#include "wb/world.h"

namespace wb::water_pilot {

struct ShipLine {
    u32 line = kNoId;
    u32 from = kNoId, to = kNoId; // stations
    u32 yard = kNoId;
    u32 producer = kNoId, consumer = kNoId; // industries
    i32 cargo = -1;
    std::string ship;             // roster id
    i64 cost = 0;                 // what building and buying cost
};

inline bool industry_takes(const Content& c, const Industry& ind, i32 cargo) {
    const IndustryType& t = c.industries[ind.type];
    for (const i16 a : t.accepts)
        if (a == cargo) return true;
    for (const CargoAmount& in : t.inputs)
        if (in.cargo == cargo) return true;
    return false;
}

inline std::vector<i32> industry_makes(const Content& c, const Industry& ind) {
    std::vector<i32> out;
    const IndustryType& t = c.industries[ind.type];
    for (const CargoAmount& p : t.produce) out.push_back(p.cargo);
    for (const CargoAmount& p : t.outputs) out.push_back(p.cargo);
    return out;
}

// A quay of 3 tiles (2, 1) whose catchment (8 tiles) covers the industry's yard and whose front lies on
// water of at least `cls`. Returns the plan-clean command, or a Nop.
inline Command quay_for(const World& w, const Industry& ind, u8 cls, i32* front_level = nullptr, i32 reach = 8) {
    const IndustryType& t = w.content->industries[ind.type];
    Command best;
    i64 best_d = static_cast<i64>(1) << 60;
    for (i32 len = 3; len >= 1; --len)
        for (i32 y = ind.y - reach; y < ind.y + t.fp_h + reach; ++y)
            for (i32 x = ind.x - reach; x < ind.x + t.fp_w + reach; ++x)
                for (i32 rot = 0; rot < 4; ++rot) {
                    const i32 fx = x + kEdgeDx[rot], fy = y + kEdgeDy[rot];
                    if (!w.map.has_tile(fx, fy) || water_class(w.map, fx, fy) < cls) continue;
                    const i64 dx = (2 * x + 1) - (2 * ind.x + t.fp_w), dy = (2 * y + 1) - (2 * ind.y + t.fp_h);
                    const i64 d = dx * dx + dy * dy;
                    if (d >= best_d) continue;
                    const Command c = cmd::build_quay(x, y, rot, len, -2);
                    if (!w.plan(c).ok()) continue;
                    best = c;
                    best_d = d;
                    if (front_level != nullptr) *front_level = w.map.tile(fx, fy).water_level;
                }
    return best;
}

inline Command yard_near(const World& w, i32 cx, i32 cy) {
    for (i32 r = 1; r <= 12; ++r)
        for (i32 y = cy - r; y <= cy + r; ++y)
            for (i32 x = cx - r; x <= cx + r; ++x) {
                if (max_of(abs_of(x - cx), abs_of(y - cy)) != r) continue;
                for (i32 rot = 0; rot < 4; ++rot) {
                    const Command c = cmd::build_shipyard(x, y, rot);
                    if (w.plan(c).ok()) return c;
                }
            }
    return Command();
}

// The roster's best ship for the cargo in this year that may use water of class `cls` (canal boats
// on canals; the biggest that fits), or -1.
inline i32 ship_for(const Content& c, i32 cargo, i32 year, u8 cls) {
    i32 best = -1;
    for (std::size_t i = 0; i < c.vehicles.size(); ++i) {
        const VehicleType& v = c.vehicles[i];
        if (v.waters == 0 || v.cargo != cargo || !v.on_sale(year) || v.waters > cls) continue;
        if (best < 0 || v.capacity > c.vehicles[static_cast<std::size_t>(best)].capacity) best = static_cast<i32>(i);
    }
    return best;
}

// Opens the best ship line it can: an industry pair 30 tiles or more apart, each with a quay on
// water ships can sail between. Buys `ships` ships. Executes on `w` (company 0). False when none.
// A lorry stop on a straight road within reach of the industry, as a part of `station` (a quay up to
// 16 tiles away): one station of many parts, so the quay's boats take what the industry makes (or bring
// what it takes). Plans and builds on `w`; false when no road there takes one.
inline bool gather_by_road(World& w, const Industry& ind, u32 station) {
    const IndustryType& t = w.content->industries[ind.type];
    // First a stop that joins the quay's station by the ordinary rule (within 4 tiles of it: what a player's
    // click does), then one named to it (within 16).
    for (int pass = 0; pass < 2; ++pass)
        for (i32 r = 0; r <= 8; ++r)
            for (i32 y = ind.y - r; y < ind.y + t.fp_h + r; ++y)
                for (i32 x = ind.x - r; x < ind.x + t.fp_w + r; ++x) {
                    if (!w.map.has_tile(x, y) || w.map.tile(x, y).road == 0) continue;
                    const Command c = cmd::build_road_stop(x, y, kPartLorryStop, 0, pass == 0 ? -1 : static_cast<i32>(station));
                    const Plan p = w.plan(c);
                    if (!p.ok() || (pass == 0 && p.id != station)) continue;
                    return w.execute(c).ok();
                }
    return false;
}

// water (2026-11-16): a quay the company has already that serves the industry: a quay part within `reach` tiles of
// its footprint whose front lies on water of at least `cls`. Its station (and the part's first tile), or kNoId. The
// showcase games built a new one-tile quay and a new shipyard for every ship line:
inline u32 quay_station_near(const World& w, i32 x0, i32 y0, i32 fw, i32 fh, u8 cls, i32 reach, i32* qx = nullptr, i32* qy = nullptr) {
    u32 best = kNoId;
    i32 best_d = reach + 1;
    for (u32 i = 0; i < w.stations.slot_count(); ++i) {
        if (!w.stations.alive_at(i) || w.stations.at(i).owner != 0) continue;
        for (const StationPart& p : w.stations.at(i).parts) {
            if (p.kind != kPartQuay) continue;
            const i32 fx = p.x0 + kEdgeDx[p.rot & 3], fy = p.y0 + kEdgeDy[p.rot & 3];
            if (!w.map.has_tile(fx, fy) || water_class(w.map, fx, fy) < cls) continue;
            const i32 dx = max_of(max_of(x0 - (p.x0 + p.w - 1), p.x0 - (x0 + fw - 1)), 0);
            const i32 dy = max_of(max_of(y0 - (p.y0 + p.h - 1), p.y0 - (y0 + fh - 1)), 0);
            const i32 d = max_of(dx, dy);
            if (d >= best_d) continue;
            best_d = d;
            best = w.stations.id_at(i);
            if (qx != nullptr) *qx = p.x0;
            if (qy != nullptr) *qy = p.y0;
        }
    }
    return best;
}

// The company's shipyard within 12 tiles of (cx, cy), or kNoId.
inline u32 yard_station_near(const World& w, i32 cx, i32 cy) {
    for (u32 i = 0; i < w.depots.slot_count(); ++i) {
        if (!w.depots.alive_at(i)) continue;
        const Depot& d = w.depots.at(i);
        if (d.mode != kModeWater || d.owner != 0) continue;
        const i32 x = w.map.tile_x(d.tile), y = w.map.tile_y(d.tile);
        if (max_of(abs_of(x - cx), abs_of(y - cy)) <= 12) return w.depots.id_at(i);
    }
    return kNoId;
}

// Can a ship of this type reach both stations' quays from the yard? (Each stop on its own: a line
// that calls at one station twice.)
inline bool reaches_both(World& trial, u32 yard, u32 sa, u32 sb, i32 type) {
    for (const u32 st : {sa, sb}) {
        const u32 line = trial.execute(cmd::create_line()).id;
        trial.execute(cmd::line_add_stop(line, st, 0, 0));
        trial.execute(cmd::line_add_stop(line, st, 0, 0));
        trial.execute(cmd::line_set_consist(line, {type}));
        const bool ok = trial.plan(cmd::buy_ship(line, yard)).ok();
        trial.execute(cmd::delete_line(line));
        if (!ok) return false;
    }
    return true;
}

// The weirs' locks: a lock in each weir line (tool::suggest_lock at its piece), built on `w`. Returns
// how many it built.
inline int lock_the_weirs(World& w) {
    int built = 0;
    for (u32 i = 0; i < w.map.objects.slot_count(); ++i) {
        if (!w.map.objects.alive_at(i)) continue;
        const MapObject& o = w.map.objects.at(i);
        if (w.content->objects[o.type].id != "weir_a") continue;
        bool locked = false; // one lock to a weir
        for (const Lock& l : w.locks) locked = locked || (abs_of(l.x - o.x_mm / kTileMm) <= 8 && abs_of(l.y - o.y_mm / kTileMm) <= 8);
        if (locked) continue;
        const Command c = tool::suggest_lock(w.map, o.x_mm / kTileMm, o.y_mm / kTileMm);
        if (c.type == CmdType::BuildLock && w.plan(c).ok() && w.execute(c).ok()) ++built;
    }
    return built;
}

// `cargo`: only pairs of that cargo (index into Content::cargo), -1 any.
// `quay_cls`: the least water a quay may face (a river or the sea for the big ships: the showcase games).
// `reuse`: join the company's quays and shipyards that already serve the place (the showcase games) instead of building more.
inline bool open_ship_line(World& w, ShipLine& out, int ships = 2, bool quiet = false, i32 cargo = -1, u8 quay_cls = kWaterCanal, bool reuse = false) {
    struct Pair {
        u32 a, b;
        i32 cargo;
        i64 d;
    };
    std::vector<Pair> pairs;
    for (u32 i = 0; i < w.industries.slot_count(); ++i) {
        if (!w.industries.alive_at(i)) continue;
        const Industry& a = w.industries.at(i);
        for (const i32 cg : industry_makes(*w.content, a)) {
            if (cargo >= 0 && cg != cargo) continue;
            for (u32 j = 0; j < w.industries.slot_count(); ++j) {
                if (j == i || !w.industries.alive_at(j)) continue;
                const Industry& b = w.industries.at(j);
                if (!industry_takes(*w.content, b, cg)) continue;
                const i64 d = abs_of(a.x - b.x) + abs_of(a.y - b.y);
                if (d < 30) continue;
                pairs.push_back({w.industries.id_at(i), w.industries.id_at(j), cg, d});
            }
        }
    }
    // Primary producers first (a mine or a farm makes its cargo from the start; a mill only from what it is
    // brought), then the shorter leg.
    const auto primary = [&](u32 id) { return w.content->industries[w.industries.get(id)->type].kind == IndustryKind::Primary; };
    std::stable_sort(pairs.begin(), pairs.end(), [&](const Pair& x, const Pair& y) {
        const bool px = primary(x.a), py = primary(y.a);
        return px != py ? px : x.d < y.d;
    });
    for (const Pair& p : pairs) {
        const Industry& a = *w.industries.get(p.a);
        const Industry& b = *w.industries.get(p.b);
        i32 la = 0, lb = 0;
        const IndustryType& ta = w.content->industries[a.type];
        const IndustryType& tb = w.content->industries[b.type];
        // `reuse` (the showcase games): a quay of the company's that already serves the industry, and its shipyard.
        i32 rax = 0, ray = 0, rbx = 0, rby = 0;
        u32 have_a = reuse ? quay_station_near(w, a.x, a.y, ta.fp_w, ta.fp_h, quay_cls, 8, &rax, &ray) : kNoId;
        u32 have_b = reuse ? quay_station_near(w, b.x, b.y, tb.fp_w, tb.fp_h, quay_cls, 8, &rbx, &rby) : kNoId;
        if (have_a != kNoId && have_a == have_b) continue;
        Command qa = have_a == kNoId ? quay_for(w, a, quay_cls, &la) : Command();
        Command qb = have_b == kNoId ? quay_for(w, b, quay_cls, &lb) : Command();
        // An industry away from the water: a quay within 14 tiles, and a lorry stop by the industry joins it.
        const bool feed_a = have_a == kNoId && qa.type != CmdType::BuildQuay, feed_b = have_b == kNoId && qb.type != CmdType::BuildQuay;
        if (feed_a && reuse) have_a = quay_station_near(w, a.x, a.y, ta.fp_w, ta.fp_h, quay_cls, 14, &rax, &ray);
        if (feed_b && reuse) have_b = quay_station_near(w, b.x, b.y, tb.fp_w, tb.fp_h, quay_cls, 14, &rbx, &rby);
        if (feed_a && have_a == kNoId) qa = quay_for(w, a, quay_cls, &la, 14);
        if (feed_b && have_b == kNoId) qb = quay_for(w, b, quay_cls, &lb, 14);
        if ((have_a == kNoId && qa.type != CmdType::BuildQuay) || (have_b == kNoId && qb.type != CmdType::BuildQuay)) continue;
        if (have_a != kNoId && have_b != kNoId) continue; // served already (or one quay serves both): another pair
        const i32 vt = ship_for(*w.content, p.cargo, w.cal.year, kWaterSea);
        if (vt < 0) continue;
        // Try it on a copy first: the shipyard, the line, and whether the ship can sail it.
        World trial = w;
        const u32 sa = have_a != kNoId ? have_a : trial.execute(qa).id, sb = have_b != kNoId ? have_b : trial.execute(qb).id;
        if ((feed_a && !gather_by_road(trial, *trial.industries.get(p.a), sa)) || (feed_b && !gather_by_road(trial, *trial.industries.get(p.b), sb))) continue;
        const i32 qax = have_a != kNoId ? rax : qa.a[0], qay = have_a != kNoId ? ray : qa.a[1];
        const u32 have_yard = reuse ? yard_station_near(trial, qax, qay) : kNoId;
        const Command yc = have_yard == kNoId ? yard_near(trial, qax, qay) : Command();
        if (have_yard == kNoId && yc.type != CmdType::BuildShipyard) continue;
        const u32 yard = have_yard != kNoId ? have_yard : trial.execute(yc).id;
        const u32 line = trial.execute(cmd::create_line()).id;
        trial.execute(cmd::line_add_stop(line, sa, 0, 0));
        trial.execute(cmd::line_add_stop(line, sb, 0, 0));
        // The biggest ship that reaches both quays from the yard; if none, a lock at the weir may join them.
        bool weir_locks = false;
        i32 chosen = -1;
        for (int attempt = 0; attempt < 2 && chosen < 0; ++attempt) {
            if (attempt == 1) {
                if (lock_the_weirs(trial) == 0) break;
                weir_locks = true;
            }
            for (u8 cls = kWaterSea; cls >= kWaterCanal && chosen < 0; --cls) {
                const i32 v = ship_for(*w.content, p.cargo, w.cal.year, cls);
                if (v >= 0 && reaches_both(trial, yard, sa, sb, v)) chosen = v;
            }
        }
        if (chosen < 0) continue;
        (void)line;
        // Build it for real.
        const i64 before = w.companies[0].money;
        if (weir_locks) lock_the_weirs(w);
        out.from = have_a != kNoId ? have_a : w.execute(qa).id;
        out.to = have_b != kNoId ? have_b : w.execute(qb).id;
        if (feed_a) gather_by_road(w, *w.industries.get(p.a), out.from);
        if (feed_b) gather_by_road(w, *w.industries.get(p.b), out.to);
        out.yard = have_yard != kNoId ? have_yard : w.execute(yc).id;
        out.line = w.execute(cmd::create_line()).id;
        w.execute(cmd::line_add_stop(out.line, out.from, 0, 0));
        w.execute(cmd::line_add_stop(out.line, out.to, 0, 0));
        w.execute(cmd::line_set_consist(out.line, {chosen}));
        for (int k = 0; k < ships; ++k) w.execute(cmd::buy_ship(out.line, out.yard));
        out.producer = p.a;
        out.consumer = p.b;
        out.cargo = p.cargo;
        out.ship = w.content->vehicles[static_cast<std::size_t>(chosen)].id;
        out.cost = before - w.companies[0].money;
        if (!quiet) {
            std::printf("  quay at %d,%d facing %d, %d tiles; quay at %d,%d facing %d, %d tiles; shipyard at %d,%d facing %d\n", qa.a[0], qa.a[1], qa.a[2], qa.a[3], qb.a[0], qb.a[1], qb.a[2],
                        qb.a[3], yc.a[0], yc.a[1], yc.a[2]);
            for (const Lock& l : w.locks) std::printf("  lock at %d,%d up %d, %d tiles, rise %d\n", l.x, l.y, l.up, l.length, l.rise);
            for (const u32 st : {out.from, out.to})
                if (const Station* stn = w.stations.get(st))
                    for (const StationPart& part : stn->parts)
                        if (part.kind == kPartLorryStop) std::printf("  lorry stop at %d,%d (part of %s)\n", part.x0, part.y0, stn->name.c_str());
        }
        if (!quiet)
            std::printf("ship line: %s from %s to %s (%lld tiles apart), %d x %s, cost %lld\n", w.content->cargo[static_cast<std::size_t>(p.cargo)].id.c_str(), a.name.c_str(), b.name.c_str(),
                        static_cast<long long>(p.d), ships, out.ship.c_str(), static_cast<long long>(out.cost));
        return true;
    }
    return false;
}

// For measuring (balance, docs/mechanics/15-water.md 6): places a producer and a consumer by the
// same water, `min_d` to `max_d` tiles apart (east-west plus north-south), where the land allows.
inline bool place_waterside_pair(World& w, const char* producer, const char* consumer, i32 min_d, i32 max_d, bool quiet = false) {
    const i32 tp = w.content->find_industry(producer), tc = w.content->find_industry(consumer);
    if (tp < 0 || tc < 0) return false;
    struct Spot {
        i32 x, y, level;
    };
    const auto spots = [&](i32 type) {
        std::vector<Spot> out;
        const IndustryType& t = w.content->industries[static_cast<std::size_t>(type)];
        for (i32 y = 4; y + t.fp_h + 4 < w.map.height(); y += 3)
            for (i32 x = 4; x + t.fp_w + 4 < w.map.width(); x += 3) {
                i32 level = kNoWater;
                for (i32 dy = -4; dy <= t.fp_h + 3 && level == kNoWater; ++dy)
                    for (i32 dx = -4; dx <= t.fp_w + 3 && level == kNoWater; ++dx)
                        if (water_class(w.map, x + dx, y + dy) >= kWaterCanal) level = w.map.tile(x + dx, y + dy).water_level;
                if (level == kNoWater || !w.plan(cmd::place_industry(type, x, y)).ok()) continue;
                out.push_back({x, y, level});
            }
        return out;
    };
    const std::vector<Spot> ps = spots(tp), cs = spots(tc);
    for (const Spot& a : ps)
        for (const Spot& b : cs) {
            const i32 d = abs_of(a.x - b.x) + abs_of(a.y - b.y);
            if (d < min_d || d > max_d || a.level != b.level) continue;
            World trial = w;
            if (!trial.execute(cmd::place_industry(tp, a.x, a.y)).ok() || !trial.execute(cmd::place_industry(tc, b.x, b.y)).ok()) continue;
            // Both must get a quay.
            const Industry* ia = nullptr;
            const Industry* ib = nullptr;
            for (u32 i = 0; i < trial.industries.slot_count(); ++i) {
                if (!trial.industries.alive_at(i)) continue;
                const Industry& ind = trial.industries.at(i);
                if (ind.x == a.x && ind.y == a.y) ia = &ind;
                if (ind.x == b.x && ind.y == b.y) ib = &ind;
            }
            if (ia == nullptr || ib == nullptr || quay_for(trial, *ia, kWaterCanal).type != CmdType::BuildQuay || quay_for(trial, *ib, kWaterCanal).type != CmdType::BuildQuay) continue;
            w.execute(cmd::place_industry(tp, a.x, a.y));
            w.execute(cmd::place_industry(tc, b.x, b.y));
            if (!quiet) std::printf("placed %s at %d,%d and %s at %d,%d (%d tiles apart, water at %d m)\n", producer, a.x, a.y, consumer, b.x, b.y, d, a.level);
            return true;
        }
    return false;
}

} // namespace wb::water_pilot
