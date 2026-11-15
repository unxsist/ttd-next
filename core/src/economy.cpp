// Passengers and mail, what a station accepts and how well it is rated, loading and
// unloading, payment, and the monthly books: docs/mechanics 06, 07, 08, 11 and 12 in the
// simplest form that is still honest (docs/core/api.md, "Playing", lists what is left out).
#include <algorithm>
#include <vector>

#include "air_internal.h"
#include "sim_internal.h"
#include "water_internal.h"
#include "wb/balance.h"
#include "wb/road.h"

namespace wb {

namespace economy_impl {

using namespace balance;

// A part's rectangle grown by its reach: does it touch the rectangle x0..x1, y0..y1 (inclusive)?
bool part_reaches_rect(const StationPart& p, i32 x0, i32 y0, i32 x1, i32 y1) {
    const i32 r = part_reach_tiles(p.kind);
    return x1 >= p.x0 - r && x0 <= p.x0 + p.w - 1 + r && y1 >= p.y0 - r && y0 <= p.y0 + p.h - 1 + r;
}

bool station_reaches(const Map& m, const Station& st, u32 tile) {
    const i32 x = m.tile_x(tile);
    const i32 y = m.tile_y(tile);
    for (const u32 ti : st.tiles)
        if (max_of(abs_of(m.tile_x(ti) - x), abs_of(m.tile_y(ti) - y)) <= kReachTiles) return true;
    for (const StationPart& p : st.parts)
        if (part_reaches_rect(p, x, y, x, y)) return true;
    return false;
}

// The rectangle every tile the station reaches lies in (its platforms' and parts' reach together):
// what station_reaches can be asked first, to pass over the far side of the map at once.
struct ReachBox {
    i32 x0 = 1 << 30, y0 = 1 << 30, x1 = -(1 << 30), y1 = -(1 << 30);
    bool has(i32 x, i32 y) const { return x >= x0 && x <= x1 && y >= y0 && y <= y1; }
    bool meets(const ReachBox& o) const { return o.x0 <= x1 && o.x1 >= x0 && o.y0 <= y1 && o.y1 >= y0; }
    void add(i32 x, i32 y) {
        x0 = min_of(x0, x);
        y0 = min_of(y0, y);
        x1 = max_of(x1, x);
        y1 = max_of(y1, y);
    }
};
ReachBox station_reach_box(const Map& m, const Station& st) {
    ReachBox b;
    for (const u32 ti : st.tiles) {
        b.x0 = min_of(b.x0, m.tile_x(ti) - kReachTiles);
        b.y0 = min_of(b.y0, m.tile_y(ti) - kReachTiles);
        b.x1 = max_of(b.x1, m.tile_x(ti) + kReachTiles);
        b.y1 = max_of(b.y1, m.tile_y(ti) + kReachTiles);
    }
    for (const StationPart& p : st.parts) {
        const i32 r = part_reach_tiles(p.kind);
        b.x0 = min_of(b.x0, p.x0 - r);
        b.y0 = min_of(b.y0, p.y0 - r);
        b.x1 = max_of(b.x1, p.x0 + p.w - 1 + r);
        b.y1 = max_of(b.y1, p.y0 + p.h - 1 + r);
    }
    return b;
}

// Does the station reach any tile of the rectangle x0..x1, y0..y1 (inclusive)?
bool station_reaches_rect(const Map& m, const Station& st, i32 x0, i32 y0, i32 x1, i32 y1) {
    for (const u32 ti : st.tiles) {
        const i32 sx = m.tile_x(ti);
        const i32 sy = m.tile_y(ti);
        const i32 dx = sx < x0 ? x0 - sx : (sx > x1 ? sx - x1 : 0);
        const i32 dy = sy < y0 ? y0 - sy : (sy > y1 ? sy - y1 : 0);
        if (max_of(dx, dy) <= kReachTiles) return true;
    }
    for (const StationPart& p : st.parts)
        if (part_reaches_rect(p, x0, y0, x1, y1)) return true;
    return false;
}

bool station_reaches_industry(const World& w, const Station& st, const Industry& ind) {
    if (ind.state == kIndustryClosed) return false; // derelict: it makes and takes nothing (docs/core/api.md 15.7)
    const IndustryType& it = w.content->industries[ind.type];
    return station_reaches_rect(w.map, st, ind.x, ind.y, ind.x + it.fp_w - 1, ind.y + it.fp_h - 1);
}

bool industry_accepts(const IndustryType& it, u32 cargo) {
    for (const i16 c : it.accepts)
        if (c >= 0 && static_cast<u32>(c) == cargo) return true;
    return false;
}

// Spec 06 4.4: what comes from a producer is shared among the stations in reach that collect it, in
// proportion to their ratings; whole shares first, then the units left over one each in order of rating
// (highest first, then the lower slot). One station takes it all.
struct RatedShare {
    u32 slot;
    i32 rating;
    u32 n;
};

void share_by_rating(std::vector<RatedShare>& c, u32 moved) {
    for (RatedShare& r : c) r.n = 0;
    if (c.empty() || moved == 0) return;
    if (c.size() == 1) {
        c[0].n = moved;
        return;
    }
    u64 sum = 0;
    for (const RatedShare& r : c) sum += static_cast<u64>(max_of(r.rating, 0));
    if (sum == 0) return;
    u32 given = 0;
    for (RatedShare& r : c) {
        r.n = static_cast<u32>(static_cast<u64>(moved) * static_cast<u64>(max_of(r.rating, 0)) / sum);
        given += r.n;
    }
    if (given == moved) return;
    std::vector<std::size_t> order(c.size());
    for (std::size_t i = 0; i < order.size(); ++i) order[i] = i;
    std::sort(order.begin(), order.end(), [&](std::size_t a, std::size_t b) { return c[a].rating != c[b].rating ? c[a].rating > c[b].rating : c[a].slot < c[b].slot; });
    for (std::size_t k = 0; given < moved; k = (k + 1) % order.size(), ++given) ++c[order[k]].n;
}

// `units` of a cargo made at an industry: the best rating among the stations in reach that collect it is the
// share that comes, shared among them by rating (above). Returns what came.
template <class Reaches>
u32 offer_cargo(World& w, u32 cargo, u32 units, Reaches reaches, PlaceRef from) {
    StationCargo* best = nullptr;
    std::vector<RatedShare> shares;
    for (u32 s = 0; s < w.stations.slot_count(); ++s) {
        if (!w.stations.alive_at(s)) continue;
        Station& st = w.stations.at(s);
        StationCargo& sc = st.cargo[cargo];
        if (!sc.active || !reaches(st)) continue;
        shares.push_back(RatedShare{s, sc.rating, 0});
        if (best == nullptr || sc.rating > best->rating) best = &sc;
    }
    if (best == nullptr) return 0;
    const u32 milli = best->carry + units * static_cast<u32>(max_of(best->rating, 0));
    best->carry = static_cast<u16>(milli % 1000u);
    share_by_rating(shares, milli / 1000u);
    for (const RatedShare& r : shares) {
        if (r.n == 0) continue;
        if (w.demand_rule == kDemandDestinations) demand_receive(w, r.slot, cargo, from, r.n);
        else w.stations.at(r.slot).cargo[cargo].waiting += r.n;
    }
    return milli / 1000u;
}

// An industry's production step, every balance::kGenPeriod ticks (spec 09 4.2, 4.4).
void industry_produce(World& w, u32 slot) {
    Industry& ind = w.industries.at(slot);
    if (ind.state == kIndustryClosed) return;
    const IndustryType& it = w.content->industries[ind.type];
    const auto reaches = [&](const Station& st) { return station_reaches_industry(w, st, ind); };
    const auto make = [&](i16 cargo, u32 units) {
        if (cargo < 0 || cargo >= kMaxCargo || units == 0) return;
        IndustryCargo& ic = ind.cargo[cargo];
        ic.produced_month += units;
        ic.transported_month += offer_cargo(w, static_cast<u32>(cargo), units, reaches, place_industry(w.industries.id_at(slot)));
    };
    if (it.kind == IndustryKind::Primary) {
        for (const CargoAmount& out : it.produce) { // a month's output in ten steps, the remainder carried
            if (out.cargo < 0 || out.cargo >= kMaxCargo) continue;
            IndustryCargo& ic = ind.cargo[out.cargo];
            const u32 sum = ic.rem + static_cast<u32>(static_cast<i64>(industry_level_of(ind, it, out.cargo)) * industry_era_permille(it, w.cal.year) / 1000); // its level, by the era curve (spec 09 7.2, 7.4)
            ic.rem = static_cast<u16>(sum % 10u);
            make(out.cargo, sum / 10u);
        }
    } else if (it.kind == IndustryKind::Processing) {
        const u32 cap = ind.cap_rem + static_cast<u32>(static_cast<i64>(it.capacity) * industry_era_permille(it, w.cal.year) / 1000);
        u32 runs = cap / 10u;
        for (const CargoAmount& in : it.inputs)
            if (in.cargo >= 0 && in.cargo < kMaxCargo) runs = min_of(runs, ind.cargo[in.cargo].stock / static_cast<u32>(in.amount));
        ind.cap_rem = static_cast<u16>(runs == cap / 10u ? cap % 10u : 0u); // unused capacity is not saved up
        if (runs == 0) return;
        for (const CargoAmount& in : it.inputs)
            if (in.cargo >= 0 && in.cargo < kMaxCargo) ind.cargo[in.cargo].stock -= runs * static_cast<u32>(in.amount);
        for (const CargoAmount& out : it.outputs) make(out.cargo, runs * static_cast<u32>(out.amount));
    }
}

// Delivered cargo goes to the first industry in the station's reach that takes it in: into a
// processing industry's stock, or a consumer's books; else to the station's town.
void deliver_to_industry(World& w, const Station& st, u32 cargo, u32 units, PlaceRef to = kPlaceNone) {
    if (to.kind == PlaceKind::Industry) { // its destination, when it is in reach and takes it
        if (Industry* ind = w.industries.get(to.id); ind != nullptr) {
            const IndustryType& it = w.content->industries[ind->type];
            if (industry_accepts(it, cargo) && station_reaches_industry(w, st, *ind)) {
                ind->cargo[cargo].received_month += units;
                if (it.kind == IndustryKind::Processing) ind->cargo[cargo].stock += units;
                return;
            }
        }
    }
    if (Town* town = w.towns.get(st.town); town != nullptr) {
        bool industry = false;
        for (u32 i = 0; i < w.industries.slot_count() && !industry; ++i)
            industry = w.industries.alive_at(i) && industry_accepts(w.content->industries[w.industries.at(i).type], cargo) &&
                       station_reaches_industry(w, st, w.industries.at(i));
        if (!industry) town->received_month[cargo] += units;
    }
    for (u32 i = 0; i < w.industries.slot_count(); ++i) {
        if (!w.industries.alive_at(i)) continue;
        Industry& ind = w.industries.at(i);
        const IndustryType& it = w.content->industries[ind.type];
        if (!industry_accepts(it, cargo) || !station_reaches_industry(w, st, ind)) continue;
        ind.cargo[cargo].received_month += units;
        if (it.kind == IndustryKind::Processing) ind.cargo[cargo].stock += units;
        return;
    }
}

// ---- Town service (spec 08 4.4) ----------------------------------------------------


// The cargo a town wants (flour, when an industry on the map makes it) and how much a month.
i32 town_want(const World& w, const Town& t, u32& amount) {
    amount = 0;
    if (t.population < kWantPopulation) return -1;
    const int flour = w.content->find_cargo("flour");
    if (flour < 0 || flour >= kMaxCargo) return -1;
    bool made = false;
    for (u32 i = 0; i < w.industries.slot_count() && !made; ++i) {
        if (!w.industries.alive_at(i)) continue;
        const IndustryType& it = w.content->industries[w.industries.at(i).type];
        for (const CargoAmount& out : it.outputs) made = made || out.cargo == flour;
        for (const CargoAmount& out : it.produce) made = made || out.cargo == flour;
    }
    if (!made) return -1;
    amount = t.population / kWantPeople;
    return flour;
}

// The first tick of a town's economy month: how well it was served last month. How it grows
// from that is towns.cpp, on calendar time.
void town_plan_growth(World& w, u32 slot) {
    Town& t = w.towns.at(slot);
    i64 service = w.tier_rules() != nullptr ? w.tier_rules()->natural_service : kNaturalService;
    if (t.last_month.passengers_offered > 0) service += static_cast<i64>(kServicePassengers) * t.last_month.passengers_carried / t.last_month.passengers_offered;
    if (t.last_month.mail_offered > 0) service += static_cast<i64>(kServiceMail) * t.last_month.mail_carried / t.last_month.mail_offered;
    u32 amount = 0;
    const i32 want = town_want(w, t, amount);
    if (want >= 0 && amount > 0 && t.received_last[want] >= amount) service += kServiceWant;
    t.service = static_cast<i32>(service); // what its fortune follows (towns.cpp)
}

// What customers expect of a train's top speed in a calendar year (spec 06 4.6): 40 km/h in
// 1850, 70 in 1900, 110 in 1950, 150 in 2000, 200 in 2050, in straight lines between.
i64 expected_speed_mm_s(i32 year) {
    const i32 years[5] = {1850, 1900, 1950, 2000, 2050};
    const i64 kmh[5] = {40, 70, 110, 150, 200};
    i64 v = kmh[0];
    if (year >= years[4]) v = kmh[4];
    for (int k = 0; k < 4; ++k)
        if (year >= years[k] && year < years[k + 1]) v = kmh[k] + (kmh[k + 1] - kmh[k]) * (year - years[k]) / (years[k + 1] - years[k]);
    return v * 1000000 / 3600;
}

// `top` points up to x0, falling in a straight line to none at x1.
i32 falling(i64 x, i64 x0, i64 x1, i32 top) {
    if (x <= x0) return top;
    if (x >= x1) return 0;
    return static_cast<i32>(top * (x1 - x) / (x1 - x0));
}

i32 comfort_of(const Station& st) {
    i32 c = kComfortBase + kComfortPlatformTile * static_cast<i32>(st.tiles.size());
    for (const StationPart& p : st.parts) c += part_comfort(p.kind);
    return c;
}

void update_rating(World& w, u32 slot) {
    Station& st = w.stations.at(slot);
    const i32 comfort = comfort_of(st);
    const std::size_t kinds = min_of<std::size_t>(w.content->cargo.size(), kMaxCargo);
    for (std::size_t c = 0; c < kinds; ++c) {
        StationCargo& sc = st.cargo[c];
        if (!sc.active) continue;
        const CargoType& ct = w.content->cargo[c];
        sc.since = w.tick - sc.served_tick;
        if (sc.since > static_cast<u32>(kLapseTicks)) { // nobody collects it any more
            sc.active = false;
            sc.lost_month += sc.waiting;
            sc.waiting = 0;
            sc.carry = 0;
            sc.packets.clear();
            continue;
        }
        // People give up and goods spoil when far more waits than the station is comfortable with.
        const i64 over = max_of<i64>(0, static_cast<i64>(sc.waiting) - 2 * comfort);
        i64 loss = (over + 7) / 8 + (sc.rating < 300 ? sc.waiting / 64 : 0);
        loss = min_of<i64>(loss / 2, sc.waiting);
        sc.waiting -= static_cast<u32>(loss);
        sc.lost_month += static_cast<u32>(loss);
        if (w.demand_rule == kDemandDestinations) demand_remove_waiting(sc, static_cast<u32>(loss));

        i32 target = 200;
        target += falling(sc.since, ct.patience_ticks / 4, 2 * static_cast<i64>(ct.patience_ticks), 400);
        target += falling(sc.waiting, comfort / 2, 2 * static_cast<i64>(comfort), 250);
        if (sc.last_speed_mm_s > 0) {
            const i64 expected = expected_speed_mm_s(w.cal.year);
            const i64 span = expected * 3 / 2;
            target += static_cast<i32>(100 * clamp_of<i64>(2 * static_cast<i64>(sc.last_speed_mm_s) - expected, 0, span) / span);
            target += clamp_of(50 * (1000 - sc.last_age_permille) / 750, 0, 50); // passengers prefer newer trains
        }
        target = clamp_of(target, w.tier_rules() != nullptr ? w.tier_rules()->rating_floor : static_cast<i32>(kRatingFloor), 1000);
        sc.rating += clamp_of(target - sc.rating, -static_cast<i32>(kRatingStep), static_cast<i32>(kRatingStep));
    }
}

// The houses of a town offer their passengers and mail to the stations in reach (shared by rating).
void town_produce(World& w, u32 slot) {
    Town& town = w.towns.at(slot);
    const Map& m = w.map;
    const i32 kinds[2] = {w.content->passengers, w.content->mail};
    const i32 rates[2] = {kPaxRate, kMailRate};
    // Only stations near the town can matter: gather them once (those whose reach box meets the box of
    // the town's houses), with their boxes, so each house asks only the stations whose box holds it.
    ReachBox town_box;
    for (const House& h : town.houses) {
        town_box.x0 = min_of(town_box.x0, m.tile_x(h.tile));
        town_box.y0 = min_of(town_box.y0, m.tile_y(h.tile));
        town_box.x1 = max_of(town_box.x1, m.tile_x(h.tile));
        town_box.y1 = max_of(town_box.y1, m.tile_y(h.tile));
    }
    std::vector<u32> candidates;
    std::vector<ReachBox> boxes;
    for (u32 s = 0; s < w.stations.slot_count(); ++s) {
        if (!w.stations.alive_at(s)) continue;
        const Station& st = w.stations.at(s);
        bool collects = false;
        for (int k = 0; k < 2; ++k)
            collects = collects || (kinds[k] >= 0 && kinds[k] < kMaxCargo && st.cargo[kinds[k]].active);
        if (!collects) continue;
        const ReachBox b = station_reach_box(m, st);
        if (b.x1 < town_box.x0 || b.x0 > town_box.x1 || b.y1 < town_box.y0 || b.y0 > town_box.y1) continue;
        candidates.push_back(s);
        boxes.push_back(b);
    }
    // Under the destinations rule the units are gathered per station and given their
    // destinations together (docs/core/api.md 19).
    const bool dest = w.demand_rule == kDemandDestinations;
    struct Gathered {
        u32 slot, cargo, n;
    };
    std::vector<Gathered> gathered;
    std::vector<RatedShare> shares;
    for (House& h : town.houses) {
        if (h.population == 0) continue;
        for (int k = 0; k < 2; ++k) {
            const i32 c = kinds[k];
            if (c < 0 || c >= kMaxCargo) continue;
            u16& rem = k == 0 ? h.rem_passengers : h.rem_mail;
            const u32 sum = rem + static_cast<u32>(h.population) * static_cast<u32>(rates[k]) / 10u;
            const u32 units = sum / 1000u;
            rem = static_cast<u16>(sum % 1000u);
            if (units == 0) continue;
            (k == 0 ? town.month.passengers_offered : town.month.mail_offered) += units;
            StationCargo* best = nullptr;
            shares.clear();
            for (std::size_t ci = 0; ci < candidates.size(); ++ci) {
                const u32 s = candidates[ci];
                Station& st = w.stations.at(s);
                StationCargo& sc = st.cargo[c];
                if (!sc.active || !boxes[ci].has(m.tile_x(h.tile), m.tile_y(h.tile)) || !station_reaches(m, st, h.tile)) continue;
                shares.push_back(RatedShare{s, sc.rating, 0});
                if (best == nullptr || sc.rating > best->rating) best = &sc;
            }
            if (best == nullptr) continue; // nobody collects it here
            // The best rating is the share that comes, shared among the stations by rating; the rest stays at home.
            const u32 milli = best->carry + units * static_cast<u32>(max_of(best->rating, 0));
            const u32 whole = milli / 1000u;
            best->carry = static_cast<u16>(milli % 1000u);
            share_by_rating(shares, whole);
            for (const RatedShare& r : shares) {
                if (r.n == 0) continue;
                if (dest) {
                    bool found = false;
                    for (Gathered& g : gathered)
                        if (g.slot == r.slot && g.cargo == static_cast<u32>(c)) {
                            g.n += r.n;
                            found = true;
                        }
                    if (!found) gathered.push_back(Gathered{r.slot, static_cast<u32>(c), r.n});
                } else {
                    w.stations.at(r.slot).cargo[c].waiting += r.n;
                }
            }
            (k == 0 ? town.month.passengers_carried : town.month.mail_carried) += whole;
        }
    }
    for (const Gathered& g : gathered) demand_receive(w, g.slot, g.cargo, place_town(w.towns.id_at(slot)), g.n);
}

int piece_count_of(u8 mask) {
    int n = 0;
    for (int p = 0; p < kPieceCount; ++p)
        if ((mask & (1u << p)) != 0) ++n;
    return n;
}

void charge(Company& co, i64 amount, i64 Books::*column) {
    if (co.unlimited) return;
    co.money -= amount;
    co.month.*column += amount;
    co.total.*column += amount;
}

// The first tick of an economy month: last month's running costs and upkeep, then the books roll over.
} // namespace economy_impl

// A year's upkeep of what a company owns on one tile: track, structures, stations, depots, its own
// roads and bridges, canals and locks, a guideway.
i64 tile_upkeep(const Tile& t) {
    using namespace economy_impl;
    i64 year = 0;
    const int pieces = piece_count_of(t.track);
    year += pieces * kUpkeepPiece + (pieces > 1 ? (pieces - 1) * kUpkeepTurnout : 0);
    if (t.bridge != kAxisNone) year += kUpkeepDeck;
    if (t.tunnel != kAxisNone) year += kUpkeepBore;
    if (t.station != 0) year += kUpkeepPlatformTile;
    if (t.depot != 0) year += kUpkeepDepot;
    if (t.road != 0 && t.track == 0) year += piece_count_of(road_edges(t.road)) * road_balance::kUpkeepArm; // the company's own road
    if ((t.flags & kTileRoadDeck) != 0) year += kUpkeepDeck;                                            // ... and its bridges
    if (water_work(t) == kWorkCanal) year += kUpkeepCanalTile; // canals and locks (docs/mechanics/15-water.md)
    else if (water_work(t) == kWorkLock) year += kUpkeepLock / 3;
    year = year * kUpkeepRailPermille[rail_of(t, kLayerSurface)] / 1000; // wires and fast track cost more to keep
    year += piece_count_of(t.guide) * kUpkeepGuidePiece; // an elevated guideway: its beams and pylons
    return year;
}

// The year's upkeep of every company's track and buildings, summed by tile chunk: a chunk not
// written since the last call gives the sums it gave then (docs/core/api.md 21.5).
void upkeep_by_chunk(World& w, i64* upkeep) {
    using namespace economy_impl;
    const Map& m = w.map; // read only: a writing access would copy every chunk a snapshot shares
    World::UpkeepCache& uc = w.upkeep_cache;
    const std::size_t nchunks = static_cast<std::size_t>(m.chunks_x()) * static_cast<std::size_t>(m.chunks_y());
    if (uc.version.size() != nchunks) {
        uc.version.assign(nchunks, 0);
        uc.sums.assign(nchunks * kMaxCompanies, 0);
    }
    for (i32 cy = 0; cy < m.chunks_y(); ++cy) {
        for (i32 cx = 0; cx < m.chunks_x(); ++cx) {
            const std::size_t ci = static_cast<std::size_t>(cy) * static_cast<std::size_t>(m.chunks_x()) + static_cast<std::size_t>(cx);
            i64* sums = &uc.sums[ci * kMaxCompanies];
            const u64 ver = m.chunk_version(cx, cy) + 1;
            if (uc.version[ci] != ver) {
                for (int k = 0; k < kMaxCompanies; ++k) sums[k] = 0;
                const i32 x1 = min_of(m.width(), (cx + 1) * kMapChunk), y1 = min_of(m.height(), (cy + 1) * kMapChunk);
                for (i32 y = cy * kMapChunk; y < y1; ++y) {
                    for (i32 x = cx * kMapChunk; x < x1; ++x) {
                        const Tile& t = m.tile(x, y);
                        if (t.owner >= kMaxCompanies) continue;
                        const i64 year = tile_upkeep(t);
                        sums[t.owner] += year;
                    }
                }
                uc.version[ci] = ver;
            }
            for (int k = 0; k < kMaxCompanies; ++k) upkeep[k] += sums[k];
        }
    }
}

namespace economy_impl {

void close_month(World& w) {
    const u32 ended = w.tick / static_cast<u32>(kMonthTicks) - 1u;
    for (u32 i = 0; i < w.trains.slot_count(); ++i) {
        if (!w.trains.alive_at(i)) continue;
        Train& t = w.trains.at(i);
        if (t.state != TrainState::Limbo && t.state != TrainState::InDepot && t.owner < kMaxCompanies) {
            i64 year = 0;
            for (const u16 v : t.vehicles) year += w.content->vehicles[v].running_cost;
            // Old trains cost more to run: 3 % more for every year past their design life, at most double.
            const i32 past = train_life_permille(w, t) - 1000;
            if (past > 0) {
                const VehicleType* e = train_engine(w, t);
                const i64 years_past = static_cast<i64>(past) * (e != nullptr ? e->life_years : 30) / 1000;
                year = year * (1000 + min_of<i64>(1000, 30 * years_past)) / 1000;
            }
            const TierRules* tr = w.tier_rules();
            const i64 cost = (tr != nullptr ? scale_permille(year, tr->running_permille) : year) / 12;
            if (!w.companies[t.owner].unlimited) {
                charge(w.companies[t.owner], cost, &Books::running);
                t.month.cost += cost;
                if (Line* line = w.lines.get(t.line)) line->month.cost += cost;
            }
        }
        t.last_month = t.month;
        t.month = MoneyPair();
    }
    air_close_month(w); // aircraft running costs, airport upkeep (docs/mechanics/18)
    road_vehicles_close_month(w);
    ships_close_month(w);
    i64 upkeep[kMaxCompanies] = {};
    upkeep_by_chunk(w, upkeep);
    for (int k = 0; k < kMaxCompanies; ++k) {
        Company& co = w.companies[k];
        if (!co.active) continue;
        if (!co.unlimited) {
            const TierRules* tr = w.tier_rules();
            const i64 due = (tr != nullptr ? scale_permille(upkeep[k], tr->upkeep_permille) : upkeep[k]) + co.upkeep_carry;
            co.upkeep_carry = due % 12;
            charge(co, due / 12, &Books::upkeep);
        }
        world_event(w, EventType::MonthClosed, static_cast<u32>(k), ended, 0, 0, co.month.income - co.month.expenses());
        co.last_month = co.month;
        co.month = Books();
    }
    for (u32 i = 0; i < w.lines.slot_count(); ++i) {
        if (!w.lines.alive_at(i)) continue;
        Line& l = w.lines.at(i);
        l.last_month = l.month;
        l.month = MoneyPair();
        for (int c = 0; c < kMaxCargo; ++c) {
            l.carried_last[c] = l.carried_month[c];
            l.carried_month[c] = 0;
        }
    }
    for (u32 i = 0; i < w.stations.slot_count(); ++i) {
        if (!w.stations.alive_at(i)) continue;
        for (StationCargo& sc : w.stations.at(i).cargo) {
            sc.loaded_last = sc.loaded_month;
            sc.delivered_last = sc.delivered_month;
            sc.lost_last = sc.lost_month;
            sc.loaded_month = 0;
            sc.delivered_month = 0;
            sc.lost_month = 0;
        }
    }
    for (u32 i = 0; i < w.towns.slot_count(); ++i) {
        if (!w.towns.alive_at(i)) continue;
        Town& town = w.towns.at(i);
        town.last_month = town.month;
        town.month = TownMonth();
        for (int c = 0; c < kMaxCargo; ++c) {
            town.received_last[c] = town.received_month[c];
            town.received_month[c] = 0;
        }
    }
    for (u32 i = 0; i < w.industries.slot_count(); ++i) {
        if (!w.industries.alive_at(i)) continue;
        for (IndustryCargo& ic : w.industries.at(i).cargo) {
            ic.produced_last = ic.produced_month;
            ic.transported_last = ic.transported_month;
            ic.received_last = ic.received_month;
            ic.produced_month = ic.transported_month = ic.received_month = 0;
        }
    }
    industries_month(w); // service, closing and opening (industries.cpp)
    demand_close_month(w);
}

// What `n` units pay, carried from the tile where they boarded to this station.
i64 payment(const World& w, const CargoType& ct, i64 n, u32 origin_tile, u32 dest_tile, u32 transit) {
    const Map& m = w.map;
    const i64 dx = static_cast<i64>(m.tile_x(origin_tile) - m.tile_x(dest_tile)) * kTileMm;
    const i64 dy = static_cast<i64>(m.tile_y(origin_tile) - m.tile_y(dest_tile)) * kTileMm;
    const i64 d_m = isqrt64(dx * dx + dy * dy) / 1000;
    if (d_m < kMinPaidM) return 0;
    i64 f = 1000;
    if (static_cast<i64>(transit) > ct.fast_ticks) {
        const i64 late = static_cast<i64>(transit) - ct.fast_ticks;
        f = (ct.slow_ticks <= 0 || late >= ct.slow_ticks) ? ct.floor_permille : 1000 - (1000 - ct.floor_permille) * late / ct.slow_ticks;
    }
    const i64 pay = n * (d_m + ct.base_m) * ct.rate_milli / 1000 * f / 1000000;
    const TierRules* tr = w.tier_rules();
    return tr != nullptr ? pay * tr->income_permille / 1000 : pay;
}

} // namespace economy_impl

i32 town_want_of(const World& w, const Town& t, u32& amount) { return economy_impl::town_want(w, t, amount); }

i64 cargo_payment(const World& w, const CargoType& ct, i64 n, u32 origin_tile, u32 dest_tile, u32 transit) {
    return economy_impl::payment(w, ct, n, origin_tile, dest_tile, transit);
}
void cargo_deliver(World& w, const Station& st, u32 cargo, u32 units, PlaceRef to) { economy_impl::deliver_to_industry(w, st, cargo, units, to); }
bool station_reaches_industry_of(const World& w, const Station& st, const Industry& ind) { return economy_impl::station_reaches_industry(w, st, ind); }
bool industry_takes(const IndustryType& it, u32 cargo) { return economy_impl::industry_accepts(it, cargo); }

namespace economy_impl {
// Each town's houses and building sites in one rectangle (empty for a dead town): what a station's reach is
// tested against first when every station's acceptance is brought up to date at once.
std::vector<ReachBox> town_boxes(const World& w) {
    std::vector<ReachBox> boxes(w.towns.slot_count());
    for (u32 ti = 0; ti < w.towns.slot_count(); ++ti) {
        if (!w.towns.alive_at(ti)) continue;
        const Town& t = w.towns.at(ti);
        for (const House& h : t.houses) boxes[ti].add(w.map.tile_x(h.tile), w.map.tile_y(h.tile));
        for (const Site& site : t.sites) boxes[ti].add(site.x0, site.y0);
    }
    return boxes;
}

void update_acceptance(World& w, u32 slot, const std::vector<ReachBox>* towns) {
    Station& st = w.stations.at(slot);
    i64 points[kMaxCargo] = {};
    const i32 pax = w.content->passengers;
    const i32 mail = w.content->mail;
    const ReachBox box = station_reach_box(w.map, st);
    for (u32 ti = 0; ti < w.towns.slot_count(); ++ti) {
        if (!w.towns.alive_at(ti)) continue;
        if (towns != nullptr && !box.meets((*towns)[ti])) continue;
        for (const House& h : w.towns.at(ti).houses) {
            if (!box.has(w.map.tile_x(h.tile), w.map.tile_y(h.tile)) || !station_reaches(w.map, st, h.tile)) continue;
            const MapObject* o = w.map.objects.get(h.object);
            if (o == nullptr) continue;
            const ObjectType& type = w.content->objects[o->type];
            if (pax >= 0 && pax < kMaxCargo) points[pax] += type.accept_passengers;
            if (mail >= 0 && mail < kMaxCargo) points[mail] += type.accept_mail;
            for (const auto& a : type.accepts)
                if (a.first >= 0 && a.first < kMaxCargo) points[a.first] += a.second;
        }
        // A building going up takes planks (docs/mechanics/09-industries.md 7.3).
        if (const int planks = w.content->find_cargo("planks"); planks >= 0 && planks < kMaxCargo)
            for (const Site& site : w.towns.at(ti).sites)
                if (box.has(site.x0, site.y0) && station_reaches(w.map, st, w.map.tile_index(site.x0, site.y0))) points[planks] += kSitePlanksPoints;
    }
    // An industry gives 100 points for each cargo it takes in (spec 09 4.1).
    for (u32 i = 0; i < w.industries.slot_count(); ++i) {
        if (!w.industries.alive_at(i)) continue;
        const Industry& ind = w.industries.at(i);
        const IndustryType& it = w.content->industries[ind.type];
        if (!box.meets(ReachBox{ind.x, ind.y, ind.x + it.fp_w - 1, ind.y + it.fp_h - 1}) || !station_reaches_industry(w, st, ind)) continue;
        for (const i16 c : it.accepts)
            if (c >= 0 && c < kMaxCargo) points[c] += 100;
    }
    const std::size_t kinds = min_of<std::size_t>(w.content->cargo.size(), kMaxCargo);
    for (std::size_t c = 0; c < kinds; ++c) {
        StationCargo& sc = st.cargo[c];
        sc.accept_points = static_cast<u16>(min_of<i64>(points[c], 65535));
        sc.accepted = points[c] >= kAcceptMin;
    }
}
} // namespace economy_impl

void station_update_acceptance(World& w, u32 slot) { economy_impl::update_acceptance(w, slot, nullptr); }

// Every station's at once (an industry opened, shut or cleared): the towns' boxes are found once, and a
// station passes over the towns out of its reach (400 stations by every house took 10 ms on the 32 km region).
void stations_update_acceptance(World& w) {
    const std::vector<economy_impl::ReachBox> towns = economy_impl::town_boxes(w);
    for (u32 s = 0; s < w.stations.slot_count(); ++s)
        if (w.stations.alive_at(s)) economy_impl::update_acceptance(w, s, &towns);
}

void economy_step(World& w) {
    using namespace economy_impl;
    if (w.tick != 0 && w.tick % static_cast<u32>(kMonthTicks) == 0) close_month(w);
    for (u32 s = 0; s < w.stations.slot_count(); ++s) {
        if (!w.stations.alive_at(s) || (w.tick + 7u * s) % static_cast<u32>(kRatingPeriod) != 0) continue;
        station_update_acceptance(w, s);
        update_rating(w, s);
        demand_station_update(w, s);
    }
    for (u32 s = 0; s < w.towns.slot_count(); ++s) {
        if (!w.towns.alive_at(s) || w.tick % static_cast<u32>(kGenPeriod) != (11u * s) % static_cast<u32>(kGenPeriod)) continue;
        town_produce(w, s);
    }
    for (u32 s = 0; s < w.industries.slot_count(); ++s) {
        if (!w.industries.alive_at(s) || w.tick % static_cast<u32>(kGenPeriod) != (13u * s) % static_cast<u32>(kGenPeriod)) continue;
        industry_produce(w, s);
    }
    // How well each town was served, each from its own point in the month; then they grow.
    for (u32 s = 0; s < w.towns.slot_count(); ++s)
        if (w.towns.alive_at(s) && w.tick >= kMonthTicks && w.tick % kMonthTicks == (37u * s) % kMonthTicks) town_plan_growth(w, s);
    demand_step(w);
    towns_step(w);
}

void train_refresh_spec(const World& w, Train& t) {
    t.spec = w.make_spec(t.vehicles);
    for (const CargoLoad& l : t.cargo)
        if (l.cargo < w.content->cargo.size()) t.spec.mass_kg += static_cast<i64>(l.amount) * w.content->cargo[l.cargo].mass_kg;
}

// One loading step (a second) of a train standing at a platform: every vehicle sets down
// what has arrived, then takes on what waits, up to its cargo's handling rate.
void train_exchange(World& w, u32 index) {
    Train& t = w.trains.at(index);
    const u16 stop = t.leg_count > 0 ? t.legs[0].stop : t.next_stop;
    carrier_exchange(w, t, w.trains.id_at(index), kModeRail, stop);
    train_refresh_spec(w, t);
}

i32 carrier_top_speed_mm_s(const World& w, const Carrier& c, u8 mode) {
    if (mode == kModeRail) return static_cast<const Train&>(c).spec.max_speed_mm_s;
    i32 v = 0;
    for (const u16 k : c.vehicles)
        if (k < w.content->vehicles.size()) {
            const i32 s = w.content->vehicles[k].max_speed_mm_s;
            if (s > 0 && (v == 0 || s < v)) v = s;
        }
    return v;
}

void carrier_exchange(World& w, Carrier& t, u32 train_id, u8 mode, u16 stop_index) {
    using namespace economy_impl;
    if (w.demand_rule == kDemandDestinations) { // destinations and transfers (docs/core/api.md 19)
        demand_exchange(w, t, train_id, mode, stop_index);
        return;
    }
    t.loaded_last_step = false;
    Station* st = w.stations.get(t.last_station);
    if (st == nullptr || t.owner >= kMaxCompanies) return;
    Company& co = w.companies[t.owner];
    Line* line = w.lines.get(t.line);
    i64 paid[kMaxCargo] = {};
    u32 set_down[kMaxCargo] = {};
    for (std::size_t hv = 0; hv < 2 * t.vehicles.size(); ++hv) { // each vehicle's hold, and an aircraft's second hold (mail)
        const std::size_t vi = hv / 2;
        const VehicleType& vt = w.content->vehicles[t.vehicles[vi]];
        const i16 hold_cargo = hv % 2 == 0 ? vt.cargo : vt.cargo2;
        const i32 hold_cap = hv % 2 == 0 ? vt.capacity : vt.capacity2;
        if (hold_cargo < 0 || hold_cargo >= kMaxCargo || hold_cap <= 0) continue;
        const u8 c = static_cast<u8>(hold_cargo);
        const CargoType& ct = w.content->cargo[c];
        StationCargo& sc = st->cargo[c];
        sc.active = true;
        sc.served_tick = w.tick;
        i64 budget = max_of(ct.handling, 1);
        i64 aboard = 0;
        for (std::size_t k = 0; k < t.cargo.size() && budget > 0;) {
            CargoLoad& load = t.cargo[k];
            if (load.vehicle != vi || load.cargo != c) {
                ++k;
                continue;
            }
            if (load.origin_station == t.last_station || !sc.accepted) { // it rides on
                aboard += load.amount;
                ++k;
                continue;
            }
            const i64 n = min_of<i64>(load.amount, budget);
            paid[c] += payment(w, ct, n, load.origin_tile, st->ref_tile, w.tick - load.loaded_tick) * vt.fare_permille / 1000; // a premium service's fare
            set_down[c] += static_cast<u32>(n);
            budget -= n;
            load.amount = static_cast<u16>(load.amount - n);
            t.loaded_last_step = true;
            if (load.amount == 0) {
                t.cargo.erase(t.cargo.begin() + static_cast<std::ptrdiff_t>(k));
            } else {
                aboard += load.amount;
                ++k;
            }
        }
        // Count what the loop above did not reach.
        aboard = 0;
        for (const CargoLoad& load : t.cargo)
            if (load.vehicle == vi && load.cargo == c) aboard += load.amount;
        const i64 take = min_of(min_of<i64>(budget, hold_cap - aboard), static_cast<i64>(sc.waiting));
        if (take > 0) {
            CargoLoad* into = nullptr;
            for (CargoLoad& load : t.cargo)
                if (load.vehicle == vi && load.cargo == c && load.origin_station == t.last_station) into = &load;
            if (into == nullptr) {
                CargoLoad fresh;
                fresh.vehicle = static_cast<u8>(vi);
                fresh.cargo = c;
                fresh.origin_station = t.last_station;
                fresh.origin_tile = st->ref_tile;
                fresh.loaded_tick = w.tick;
                t.cargo.push_back(fresh);
                into = &t.cargo.back();
            }
            into->amount = static_cast<u16>(into->amount + take);
            sc.waiting -= static_cast<u32>(take);
            sc.loaded_month += static_cast<u32>(take);
            sc.last_speed_mm_s = carrier_top_speed_mm_s(w, t, mode);
            sc.last_age_permille = train_life_permille(w, t);
            t.loaded_last_step = true;
        }
    }
    for (u32 c = 0; c < kMaxCargo; ++c) {
        if (set_down[c] == 0) continue;
        st->cargo[c].delivered_month += set_down[c];
        co.money += paid[c];
        co.month.income += paid[c];
        co.total.income += paid[c];
        t.month.income += paid[c];
        t.income_total += paid[c];
        if (line != nullptr) {
            line->month.income += paid[c];
            line->carried_month[c] += set_down[c];
        }
        world_event(w, EventType::CargoDelivered, train_id, t.last_station, c, set_down[c], paid[c], mode);
        deliver_to_industry(w, *st, c, set_down[c]);
    }
}

// A train has come to a stand at a platform of this station.
void train_called_at(World& w, u32 index, u32 station_id) {
    Station* st = w.stations.get(station_id);
    if (st == nullptr) return;
    Town* town = w.towns.get(st->town);
    if (town != nullptr && !town->visited) {
        town->visited = true;
        world_event(w, EventType::FirstTrainAtTown, w.trains.id_at(index), station_id, st->town);
    }
}

} // namespace wb
