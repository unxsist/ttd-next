// Airport and aircraft commands (docs/mechanics/18-aircraft-and-airports.md 4.1, 4.2, 4.6):
// build and remove an airport, buy, sell, send to the hangar, change line.
#include <algorithm>

#include "air_internal.h"
#include "sim_internal.h"

namespace wb {

namespace air_impl {}
using namespace air_impl;

namespace build_impl { // build.cpp
void book_construction(World& w, u8 company, i64 cost);
void clear_loose_objects(World& w, std::vector<u32> tiles, UndoRecord* rec);
void keep_undo(World& w, UndoRecord& rec, const Command& c, i64 money);
void finish_money(const World& w, const Command& c, Plan& plan);
u32 nearest_town(const World& w, i32 x, i32 y, i32 within);
} // namespace build_impl

namespace air_impl {

constexpr i64 kAirEarthUnit = 12;   // per corner-metre of levelling: bulk earthworks for a whole field
constexpr i32 kAirMaxCut = 12;      // the most any corner may move
constexpr i32 kAirNoiseHouses = 2;  // a town lets this many of its houses be overflown
constexpr i32 kJoinTiles = 4;       // a new airport joins the company's station this close
constexpr i32 kLineMinApartMm = 2000000;

void air_problem(Plan& p, Err code, i32 x, i32 y, i32 n1 = 0, i32 n2 = 0) {
    PlanProblem pr;
    pr.code = code;
    pr.x = x;
    pr.y = y;
    pr.n1 = n1;
    pr.n2 = n2;
    p.problems.push_back(pr);
}

struct Footprint {
    i32 x0 = 0, y0 = 0, w = 0, h = 0;
};

// The noise footprint of a layout placed at (x0, y0, rot), in map tiles, inclusive; clipped to the map.
void noise_rect(const Map& m, const AirportLayout& l, i32 x0, i32 y0, int rot, i32 out[4]) {
    const i32 lx0 = l.rw_x0 - l.noise_side;
    const i32 lx1 = l.rw_x0 + l.rw_w - 1 + l.noise_side;
    const i32 ly0 = static_cast<i32>(l.rw_y0) - static_cast<i32>(l.noise_end);
    const i32 ly1 = static_cast<i32>(l.rw_y0 + l.rw_len) - 1 + static_cast<i32>(l.noise_end);
    i32 ax, ay, bx, by;
    // airport_to_map works on any layout coordinates, also outside the footprint.
    airport_to_map(l, rot, lx0, ly0, ax, ay);
    airport_to_map(l, rot, lx1, ly1, bx, by);
    out[0] = clamp_of(x0 + min_of(ax, bx), 0, m.width() - 1);
    out[1] = clamp_of(y0 + min_of(ay, by), 0, m.height() - 1);
    out[2] = clamp_of(x0 + max_of(ax, bx), 0, m.width() - 1);
    out[3] = clamp_of(y0 + max_of(ay, by), 0, m.height() - 1);
}

struct Levelling {
    i32 level = 0;
    std::vector<UndoCorner> moves;
    i64 corner_m = 0; // metres moved, summed
    i32 most = 0;
};

// Level the footprint's corners to one level and ease the land round it so no edge steps more
// than kMaxCornerStep. The ring of corners k out may lie at most 4k from the level.
void plan_levelling(const Map& m, const Footprint& f, i32 level, Levelling& out) {
    out.level = level;
    out.moves.clear();
    out.corner_m = 0;
    out.most = 0;
    const auto move = [&](i32 x, i32 y, i32 to) {
        const i32 from = m.corner(x, y);
        if (from == to) return;
        UndoCorner uc;
        uc.x = static_cast<i16>(x);
        uc.y = static_cast<i16>(y);
        uc.before = static_cast<i8>(from);
        uc.after = static_cast<i8>(to);
        out.moves.push_back(uc);
        out.corner_m += abs_of(to - from);
        out.most = max_of(out.most, abs_of(to - from));
    };
    for (i32 y = f.y0; y <= f.y0 + f.h; ++y)
        for (i32 x = f.x0; x <= f.x0 + f.w; ++x) move(x, y, level);
    for (i32 k = 1; k <= kMaxHeight / kMaxCornerStep + 1; ++k) {
        bool any = false;
        const i32 lo = level - kMaxCornerStep * k;
        const i32 hi = level + kMaxCornerStep * k;
        for (i32 y = f.y0 - k; y <= f.y0 + f.h + k; ++y) {
            for (i32 x = f.x0 - k; x <= f.x0 + f.w + k; ++x) {
                if (y != f.y0 - k && y != f.y0 + f.h + k && x != f.x0 - k && x != f.x0 + f.w + k) continue; // the ring only
                if (!m.has_corner(x, y)) continue;
                const i32 h = m.corner(x, y);
                const i32 to = clamp_of(h, lo, hi);
                if (to != h) {
                    move(x, y, to);
                    any = true;
                }
            }
        }
        if (!any) break;
    }
}

// The tiles a corner touches.
void corner_tiles(const Map& m, i32 cx, i32 cy, std::vector<u32>& out) {
    for (i32 dy = -1; dy <= 0; ++dy)
        for (i32 dx = -1; dx <= 0; ++dx)
            if (m.has_tile(cx + dx, cy + dy)) out.push_back(m.tile_index(cx + dx, cy + dy));
}

// The company's station that a part at this rectangle joins: one with a platform tile or an
// airport within kJoinTiles, nearest first.
u32 join_station(const World& w, u8 company, const Footprint& f) {
    u32 best = kNoId;
    i32 best_d = kJoinTiles + 1;
    const auto dist = [&](i32 x, i32 y) {
        const i32 dx = x < f.x0 ? f.x0 - x : (x >= f.x0 + f.w ? x - (f.x0 + f.w - 1) : 0);
        const i32 dy = y < f.y0 ? f.y0 - y : (y >= f.y0 + f.h ? y - (f.y0 + f.h - 1) : 0);
        return max_of(dx, dy);
    };
    for (u32 i = 0; i < w.stations.slot_count(); ++i) {
        if (!w.stations.alive_at(i)) continue;
        const Station& st = w.stations.at(i);
        if (st.owner != company) continue;
        for (const u32 ti : st.tiles) {
            const i32 d = dist(w.map.tile_x(ti), w.map.tile_y(ti));
            if (d < best_d) {
                best_d = d;
                best = w.stations.id_at(i);
            }
        }
    }
    return best;
}

void plan_build_airport(const World& w, const Command& c, Plan& plan, Footprint& f, Levelling& lev, const AirportLayout*& lay) {
    const Map& m = w.map;
    const i32 x0 = c.a[0], y0 = c.a[1], rot = c.a[2], li = c.a[3];
    lay = nullptr;
    if (rot < 0 || rot > 3 || li < 0 || li >= static_cast<i32>(w.content->airports.size())) {
        air_problem(plan, Err::BadArgument, x0, y0);
        return;
    }
    const AirportLayout& l = w.content->airports[static_cast<std::size_t>(li)];
    lay = &l;
    if (l.year_from > w.cal.year) air_problem(plan, Err::NotOnSale, x0, y0, l.year_from);
    f.x0 = x0;
    f.y0 = y0;
    airport_extent(l, rot, f.w, f.h);
    if (x0 < 1 || y0 < 1 || x0 + f.w >= m.width() || y0 + f.h >= m.height()) {
        air_problem(plan, Err::OutOfMap, x0, y0);
        return;
    }
    // What stands in the way.
    for (i32 y = y0; y < y0 + f.h; ++y)
        for (i32 x = x0; x < x0 + f.w; ++x) {
            const Tile& t = m.tile(x, y);
            if (t.track != 0 || t.bridge != kAxisNone || t.tunnel != kAxisNone || t.guide != 0 || (t.flags & kTilePylon) != 0) air_problem(plan, Err::TrackInTheWay, x, y);
            else if (t.station != 0 || t.depot != 0) air_problem(plan, Err::StationInTheWay, x, y);
            else if ((t.flags & kTileBlocked) != 0) air_problem(plan, Err::ObjectInTheWay, x, y);
            else if (t.road != 0) air_problem(plan, Err::RoadInTheWay, x, y);
            else if (t.ground == static_cast<u8>(Ground::Water)) air_problem(plan, Err::WaterInTheWay, x, y);
        }
    if (plan.problems.size() > 64) plan.problems.resize(64); // the ghost marks the first; the sentence names one
    // The level: the rounded mean of the footprint's corners, or a metre either side when cheaper.
    i64 sum = 0;
    i64 n = 0;
    for (i32 y = y0; y <= y0 + f.h; ++y)
        for (i32 x = x0; x <= x0 + f.w; ++x) {
            sum += m.corner(x, y);
            ++n;
        }
    const i32 mean = static_cast<i32>((sum + n / 2) / n);
    Levelling best;
    best.corner_m = -1;
    for (const i32 lv : {mean, mean - 1, mean + 1}) {
        if (lv < 1 || lv > kMaxHeight) continue;
        Levelling t;
        plan_levelling(m, f, lv, t);
        if (best.corner_m < 0 || t.corner_m < best.corner_m) best = std::move(t);
    }
    lev = std::move(best);
    if (lev.most > kAirMaxCut) air_problem(plan, Err::AirportTooSteep, x0, y0, lev.most);
    // Moving land round it: not under anything built, nor water.
    std::vector<u32> ring;
    for (const UndoCorner& uc : lev.moves) {
        if (uc.x >= x0 && uc.x <= x0 + f.w && uc.y >= y0 && uc.y <= y0 + f.h) continue;
        corner_tiles(m, uc.x, uc.y, ring);
    }
    std::sort(ring.begin(), ring.end());
    ring.erase(std::unique(ring.begin(), ring.end()), ring.end());
    for (const u32 ti : ring) {
        const i32 x = m.tile_x(ti), y = m.tile_y(ti);
        if (x >= x0 && x < x0 + f.w && y >= y0 && y < y0 + f.h) continue;
        const Tile& t = m.tile_at(ti);
        if (t.track != 0 || t.bridge != kAxisNone || t.tunnel != kAxisNone || t.station != 0 || t.depot != 0 || t.guide != 0) air_problem(plan, Err::TrackInTheWay, x, y);
        else if ((t.flags & kTileBlocked) != 0) air_problem(plan, Err::ObjectInTheWay, x, y);
        else if (t.road != 0) air_problem(plan, Err::RoadInTheWay, x, y);
        else if (t.ground == static_cast<u8>(Ground::Water)) air_problem(plan, Err::WaterInTheWay, x, y);
    }
    for (const UndoCorner& uc : lev.moves) {
        PlanItem it;
        it.what = PlanWhat::Land;
        it.x = uc.x;
        it.y = uc.y;
        it.level = uc.after;
        it.d[0] = static_cast<i8>(uc.after - uc.before);
        plan.items.push_back(it);
    }
    // Noise: no town lets more than a couple of its houses be overflown.
    noise_rect(m, l, x0, y0, rot, plan.noise);
    std::vector<std::pair<u32, i32>> per_town; // (town id, houses inside)
    for (u32 i = 0; i < w.towns.slot_count(); ++i) {
        if (!w.towns.alive_at(i)) continue;
        const Town& t = w.towns.at(i);
        i32 inside = 0;
        for (const House& h : t.houses) {
            const i32 hx = m.tile_x(h.tile), hy = m.tile_y(h.tile);
            if (hx < plan.noise[0] || hx > plan.noise[2] || hy < plan.noise[1] || hy > plan.noise[3]) continue;
            ++inside;
            plan.noise_houses.push_back(h.object);
        }
        if (inside > 0) per_town.emplace_back(w.towns.id_at(i), inside);
    }
    for (const auto& pt : per_town)
        if (pt.second > kAirNoiseHouses) {
            const Town* t = w.towns.get(pt.first);
            air_problem(plan, Err::TownRefusesNoise, t != nullptr ? t->cx : x0, t != nullptr ? t->cy : y0, static_cast<i32>(pt.first), pt.second);
        }
    // Reach: houses and people it would serve (round the footprint, as the station part reaches).
    const i32 reach = part_reach_tiles(kPartAirport);
    for (u32 i = 0; i < w.towns.slot_count(); ++i) {
        if (!w.towns.alive_at(i)) continue;
        for (const House& h : w.towns.at(i).houses) {
            const i32 hx = m.tile_x(h.tile), hy = m.tile_y(h.tile);
            if (hx < x0 - reach || hx >= x0 + f.w + reach || hy < y0 - reach || hy >= y0 + f.h + reach) continue;
            plan.info[0] += 1;
            plan.info[1] += h.population;
        }
    }
    plan.info[2] = static_cast<i64>(plan.noise_houses.size());
    plan.info[3] = per_town.empty() ? static_cast<i64>(kNoId) : static_cast<i64>(per_town[0].first);
    plan.cost_track = l.price;
    plan.cost_earth = lev.corner_m * kAirEarthUnit;
    plan.cost = plan.cost_track + plan.cost_earth;
    // The station it joins.
    if (c.a[4] >= 0) {
        const Station* st = w.stations.get(static_cast<u32>(c.a[4]));
        if (st == nullptr) air_problem(plan, Err::NoSuchEntity, x0, y0);
        else if (st->owner != c.company) air_problem(plan, Err::NotOwner, x0, y0);
        else if (airport_of_station(w, static_cast<u32>(c.a[4])) != nullptr) air_problem(plan, Err::AlreadyBuilt, x0, y0);
    }
}

bool on_ground_at(const Aircraft& a, u32 station) {
    switch (a.phase) {
    case AirPhase::InHangar:
    case AirPhase::AtStand:
    case AirPhase::TaxiOut:
    case AirPhase::HoldShort:
    case AirPhase::TakeoffRoll:
    case AirPhase::Landing:
    case AirPhase::TaxiIn: return a.airport == station;
    default: return false;
    }
}

bool airport_in_use(const World& w, u32 station) {
    for (u32 i = 0; i < w.aircraft.slot_count(); ++i) {
        if (!w.aircraft.alive_at(i)) continue;
        const Aircraft& a = w.aircraft.at(i);
        if (on_ground_at(a, station) || a.dest == station) return true;
    }
    return false;
}

} // namespace air_impl

bool air_handles(CmdType t) {
    switch (t) {
    case CmdType::BuildAirport:
    case CmdType::RemoveAirport:
    case CmdType::BuyAircraft:
    case CmdType::SellAircraft:
    case CmdType::AircraftToHangar:
    case CmdType::AircraftSetLine: return true;
    default: return false;
    }
}

Plan air_command(World& w, const Command& c, bool exec) {
    using namespace build_impl;
    Plan plan;
    if (c.company >= kMaxCompanies || !w.companies[c.company].active) {
        air_problem(plan, Err::BadArgument, -1, -1);
        return plan;
    }
    switch (c.type) {
    case CmdType::BuildAirport: {
        Footprint f;
        Levelling lev;
        const AirportLayout* l = nullptr;
        plan_build_airport(w, c, plan, f, lev, l);
        if (l == nullptr) break;
        finish_money(w, c, plan);
        if (!exec || !plan.ok()) break;
        UndoRecord rec;
        Map& m = w.map;
        // The land.
        std::vector<u32> cleared;
        for (const UndoCorner& uc : lev.moves) {
            m.set_corner(uc.x, uc.y, uc.after);
            rec.corners.push_back(uc);
            corner_tiles(m, uc.x, uc.y, cleared);
        }
        // The field and a tile round it: hedges, walls, gates, trees and props go.
        for (i32 y = f.y0 - 1; y <= f.y0 + f.h; ++y)
            for (i32 x = f.x0 - 1; x <= f.x0 + f.w; ++x)
                if (m.has_tile(x, y)) cleared.push_back(m.tile_index(x, y));
        std::sort(cleared.begin(), cleared.end());
        cleared.erase(std::unique(cleared.begin(), cleared.end()), cleared.end());
        clear_loose_objects(w, cleared, &rec);
        // The station.
        u32 sid = c.a[4] >= 0 ? static_cast<u32>(c.a[4]) : (c.a[4] == -1 ? join_station(w, c.company, f) : kNoId);
        if (sid == kNoId) {
            Station st;
            st.owner = c.company;
            const i32 cx = f.x0 + f.w / 2, cy = f.y0 + f.h / 2;
            st.ref_tile = m.tile_index(cx, cy);
            st.town = nearest_town(w, cx, cy, balance::kTownReachTiles * 4);
            const Town* town = w.towns.get(st.town);
            st.name = (town != nullptr ? town->name + " " : std::string()) + l->name;
            for (StationCargo& sc : st.cargo) sc.rating = tier_rating_start(w);
            sid = w.stations.create(st);
            rec.station = sid;
        }
        const u16 tag = static_cast<u16>(pool_index(sid) + 1);
        for (i32 y = f.y0; y < f.y0 + f.h; ++y)
            for (i32 x = f.x0; x < f.x0 + f.w; ++x) {
                Tile& t = m.tile(x, y);
                UndoTile ut;
                ut.index = m.tile_index(x, y);
                ut.before = t;
                t.station = tag;
                t.flags = static_cast<u8>(t.flags | kTileBlocked);
                t.forest_type = 0;
                t.forest_density = 0;
                t.ground = static_cast<u8>(Ground::Grass); // mown airfield grass (the engine lays runway, taxiways and apron over it)
                t.ground_var = static_cast<u8>(t.ground_var & 0xF0);
                ut.after = t;
                rec.tiles.push_back(ut);
            }
        // Crops in the tile round it go to grass too (a field does not run up to the fence).
        for (i32 y = f.y0 - 1; y <= f.y0 + f.h; ++y)
            for (i32 x = f.x0 - 1; x <= f.x0 + f.w; ++x) {
                if (!m.has_tile(x, y) || (x >= f.x0 && x < f.x0 + f.w && y >= f.y0 && y < f.y0 + f.h)) continue;
                const u8 g = static_cast<const Map&>(m).tile(x, y).ground;
                if (g < static_cast<u8>(Ground::FieldCereal) || g > static_cast<u8>(Ground::FieldPloughed)) continue;
                Tile& t = m.tile(x, y);
                UndoTile ut;
                ut.index = m.tile_index(x, y);
                ut.before = t;
                t.ground = static_cast<u8>(Ground::Grass);
                t.ground_var = static_cast<u8>(t.ground_var & 0xF0);
                ut.after = t;
                rec.tiles.push_back(ut);
            }
        Station& st = *w.stations.get(sid);
        StationPart part;
        part.kind = kPartAirport;
        part.x0 = static_cast<i16>(f.x0);
        part.y0 = static_cast<i16>(f.y0);
        part.w = static_cast<u16>(f.w);
        part.h = static_cast<u16>(f.h);
        part.rot = static_cast<u8>(c.a[2]);
        part.built_year = static_cast<i16>(w.cal.year);
        part.extra = static_cast<u32>(c.a[3]);
        st.parts.push_back(part);
        AirportState ap;
        ap.station = sid;
        ap.layout = static_cast<u16>(c.a[3]);
        ap.x0 = f.x0;
        ap.y0 = f.y0;
        ap.rot = static_cast<u8>(c.a[2]);
        ap.level = lev.level;
        ap.built_year = w.cal.year;
        ap.owner = c.company;
        ap.stands.assign(l->stands.size(), kNoId);
        ap.wind_end = wind_end_for(w, ap);
        const u32 apid = w.airports.create(ap);
        book_construction(w, c.company, plan.cost);
        keep_undo(w, rec, c, plan.cost);
        w.airports.get(apid)->built_seq = w.undo_seq;
        station_update_acceptance(w, pool_index(sid));
        ++w.land_revision;
        ++w.track_revision;
        ++w.meta_revision;
        world_event(w, EventType::LandChanged, 0, 0);
        world_event(w, EventType::TrackChanged, 0, 0);
        plan.id = sid;
        break;
    }
    case CmdType::RemoveAirport: {
        const u32 sid = static_cast<u32>(c.a[0]);
        Station* st = w.stations.get(sid);
        AirportState* ap = airport_of_station(w, sid);
        if (st == nullptr || ap == nullptr) {
            air_problem(plan, Err::NotAnAirport, -1, -1);
            break;
        }
        if (st->owner != c.company) {
            air_problem(plan, Err::NotOwner, ap->x0, ap->y0);
            break;
        }
        if (airport_in_use(w, sid)) air_problem(plan, Err::AircraftUsingIt, ap->x0, ap->y0);
        const AirportLayout* l = ap->layout < w.content->airports.size() ? &w.content->airports[ap->layout] : nullptr;
        bool other_parts = !st->tiles.empty();
        for (const StationPart& p : st->parts) other_parts = other_parts || p.kind != kPartAirport;
        if (!other_parts)
            for (u32 i = 0; i < w.lines.slot_count(); ++i) {
                if (!w.lines.alive_at(i)) continue;
                for (const LineStop& s : w.lines.at(i).stops)
                    if (s.station == sid) {
                        air_problem(plan, Err::LineCallsHere, ap->x0, ap->y0);
                        i = w.lines.slot_count() - 1;
                        break;
                    }
            }
        plan.cost = l != nullptr ? -static_cast<i64>(l->price) / 5 : 0;
        plan.cost_track = plan.cost;
        finish_money(w, c, plan);
        if (!exec || !plan.ok()) break;
        i32 fw, fh;
        airport_extent(*l, ap->rot, fw, fh);
        for (i32 y = ap->y0; y < ap->y0 + fh; ++y)
            for (i32 x = ap->x0; x < ap->x0 + fw; ++x) {
                Tile& t = w.map.tile(x, y);
                t.station = 0;
                t.flags = static_cast<u8>(t.flags & ~kTileBlocked);
            }
        for (std::size_t k = 0; k < st->parts.size(); ++k)
            if (st->parts[k].kind == kPartAirport) {
                st->parts.erase(st->parts.begin() + static_cast<std::ptrdiff_t>(k));
                break;
            }
        for (u32 k = 0; k < w.airports.slot_count(); ++k)
            if (w.airports.alive_at(k) && &w.airports.at(k) == ap) {
                w.airports.destroy(w.airports.id_at(k));
                break;
            }
        if (!other_parts) w.stations.destroy(sid);
        book_construction(w, c.company, plan.cost);
        ++w.land_revision;
        ++w.track_revision;
        ++w.meta_revision;
        world_event(w, EventType::TrackChanged, 0, 0);
        break;
    }
    case CmdType::BuyAircraft: {
        const u32 lid = static_cast<u32>(c.a[0]);
        const u32 sid = static_cast<u32>(c.a[1]);
        const Line* line = w.lines.get(lid);
        AirportState* ap = airport_of_station(w, sid);
        if (line == nullptr || line->owner != c.company) {
            air_problem(plan, line == nullptr ? Err::NoSuchEntity : Err::NotOwner, -1, -1);
            break;
        }
        if (ap == nullptr) {
            air_problem(plan, Err::NotAnAirport, -1, -1);
            break;
        }
        if (line->consist.size() != 1 || line->consist[0] >= w.content->vehicles.size() || !w.content->vehicles[line->consist[0]].is_aircraft()) {
            air_problem(plan, Err::NoConsist, ap->x0, ap->y0);
            break;
        }
        const VehicleType& vt = w.content->vehicles[line->consist[0]];
        if (!vt.on_sale(w.cal.year)) air_problem(plan, Err::NotOnSale, ap->x0, ap->y0, w.cal.year < vt.year_from ? vt.year_from : 0);
        if (line->stops.size() < 2) air_problem(plan, Err::LineIncomplete, ap->x0, ap->y0);
        i32 at = -1;
        for (std::size_t k = 0; k < line->stops.size(); ++k) {
            const u32 s = line->stops[k].station;
            if (s == sid && at < 0) at = static_cast<i32>(k);
            const AirportState* other = airport_of_station(w, s);
            if (other == nullptr) {
                air_problem(plan, Err::NotAnAirport, -1, -1, static_cast<i32>(s));
                continue;
            }
            if (!aircraft_fits(w, vt, *other)) air_problem(plan, Err::RunwayTooShort, other->x0, other->y0, static_cast<i32>(s), vt.air.runway_tiles);
            const AirportState* next = airport_of_station(w, line->stops[(k + 1) % line->stops.size()].station);
            if (next != nullptr && next != other) {
                const i64 dx = static_cast<i64>(next->x0 - other->x0) * kTileMm, dy = static_cast<i64>(next->y0 - other->y0) * kTileMm;
                if (isqrt64(dx * dx + dy * dy) < kLineMinApartMm) air_problem(plan, Err::AirportsTooClose, other->x0, other->y0);
            }
        }
        if (at < 0) air_problem(plan, Err::NotConnected, ap->x0, ap->y0);
        plan.cost_vehicles = vt.price;
        plan.cost = vt.price;
        plan.info[0] = vt.capacity;
        plan.info[1] = vt.capacity2;
        plan.info[2] = static_cast<i64>(vt.length_mm);
        finish_money(w, c, plan);
        if (!exec || !plan.ok()) break;
        const AirportLayout& l = w.content->airports[ap->layout];
        Aircraft a;
        a.owner = c.company;
        a.type = line->consist[0];
        a.vehicles.assign(1, a.type);
        a.line = lid;
        a.phase = AirPhase::InHangar;
        a.airport = sid;
        a.last_station = sid;
        a.next_stop = static_cast<u16>(at);
        i64 x, y;
        airport_tile_centre_mm(l, *ap, l.hangar_x, l.hangar_y, x, y);
        a.px = a.prev_px = x * 256;
        a.py = a.prev_py = y * 256;
        a.pz = a.prev_pz = static_cast<i64>(ap->level) * kLevelMm * 256;
        a.heading = a.prev_heading = static_cast<Angle>(airport_north(*ap) + 49152); // out of the hangar door (layout west)
        a.built_year = w.cal.year;
        a.built_q16 = w.cal.year_q16();
        a.price_paid = plan.cost;
        const u32 id = w.aircraft.create(a);
        Company& co = w.companies[c.company];
        if (!co.unlimited) {
            co.money -= plan.cost;
            co.month.vehicles += plan.cost;
            co.total.vehicles += plan.cost;
        }
        // The station collects passengers and mail from now on (as for a train bought for a line).
        for (const LineStop& s : line->stops)
            if (Station* st = w.stations.get(s.station))
                for (const i16 cg : {vt.cargo, vt.cargo2})
                    if (cg >= 0 && cg < kMaxCargo) st->cargo[cg].active = true;
        world_event(w, EventType::AircraftBought, id, sid, 0, 0, plan.cost, kModeAir);
        plan.id = id;
        break;
    }
    case CmdType::SellAircraft: {
        const u32 id = static_cast<u32>(c.a[0]);
        Aircraft* a = w.aircraft.get(id);
        if (a == nullptr || a->owner != c.company) {
            air_problem(plan, a == nullptr ? Err::NoSuchEntity : Err::NotOwner, -1, -1);
            break;
        }
        if (a->phase != AirPhase::InHangar && a->phase != AirPhase::AtStand) {
            air_problem(plan, Err::TrainNotReady, -1, -1);
            break;
        }
        plan.cost = -aircraft_value(w, *a);
        plan.cost_vehicles = plan.cost;
        if (!exec) break;
        if (AirportState* ap = airport_of_station(w, a->airport))
            if (a->stand >= 0 && static_cast<std::size_t>(a->stand) < ap->stands.size()) ap->stands[static_cast<std::size_t>(a->stand)] = kNoId;
        Company& co = w.companies[c.company];
        if (!co.unlimited) {
            co.money -= plan.cost;
            co.month.vehicles += plan.cost;
            co.total.vehicles += plan.cost;
        }
        world_event(w, EventType::AircraftSold, id, 0, 0, 0, -plan.cost, kModeAir);
        w.aircraft.destroy(id);
        break;
    }
    case CmdType::AircraftToHangar:
    case CmdType::AircraftSetLine: {
        Aircraft* a = w.aircraft.get(static_cast<u32>(c.a[0]));
        if (a == nullptr || a->owner != c.company) {
            air_problem(plan, a == nullptr ? Err::NoSuchEntity : Err::NotOwner, -1, -1);
            break;
        }
        if (c.type == CmdType::AircraftSetLine) {
            const Line* line = w.lines.get(static_cast<u32>(c.a[1]));
            if (line == nullptr || line->owner != c.company) {
                air_problem(plan, line == nullptr ? Err::NoSuchEntity : Err::NotOwner, -1, -1);
                break;
            }
            if (line->consist.size() != 1 || line->consist[0] != a->type) air_problem(plan, Err::NoConsist, -1, -1);
            if (!exec || !plan.ok()) break;
            a->line = static_cast<u32>(c.a[1]);
            a->to_hangar = false;
            // Its next stop: where it is, when the line calls there; else the line's first.
            a->next_stop = 0;
            for (std::size_t k = 0; k < line->stops.size(); ++k)
                if (line->stops[k].station == a->airport) a->next_stop = static_cast<u16>(k);
        } else if (exec) {
            a->to_hangar = true;
        }
        break;
    }
    default: air_problem(plan, Err::UnknownCommand, -1, -1); break;
    }
    return plan;
}

namespace air_impl {
u32 airport_built_by(const World& w, const UndoRecord& rec) {
    if (rec.type != static_cast<u8>(CmdType::BuildAirport)) return kNoId;
    for (u32 k = 0; k < w.airports.slot_count(); ++k)
        if (w.airports.alive_at(k) && w.airports.at(k).built_seq == rec.seq && w.airports.at(k).owner == rec.company) return w.airports.id_at(k);
    return kNoId;
}
} // namespace air_impl

bool air_undo_blocked(const World& w, const UndoRecord& rec) {
    const AirportState* ap = w.airports.get(airport_built_by(w, rec));
    return ap != nullptr && airport_in_use(w, ap->station);
}

void air_undo(World& w, const UndoRecord& rec) {
    const u32 apid = airport_built_by(w, rec);
    const AirportState* ap = w.airports.get(apid);
    if (ap == nullptr) return;
    if (Station* st = w.stations.get(ap->station))
        for (std::size_t k = 0; k < st->parts.size(); ++k)
            if (st->parts[k].kind == kPartAirport) {
                st->parts.erase(st->parts.begin() + static_cast<std::ptrdiff_t>(k));
                break;
            }
    w.airports.retract(apid);
}

} // namespace wb
