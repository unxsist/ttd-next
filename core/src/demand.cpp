// Destinations and transfers (docs/mechanics/15-destinations-and-transfers.md, docs/core/api.md
// 19): where cargo goes (a gravity rule between places), the way it takes over the rides of the
// company's lines, changing at stations, and payment by leg.
//
// Everything here runs only under the destinations rule (World::demand_rule); under the anywhere
// rule economy.cpp plays slice 1 exactly as before.
#include <algorithm>
#include <memory>
#include <vector>

#include "sim_internal.h"
#include "wb/balance.h"

namespace wb {

namespace demand_impl {

using namespace balance;

static_assert(kMaxCargo <= 32, "a ride's cargo mask is 32 bits");

// ---- The line graph (spec 15 4.5) -------------------------------------------------------

// One line's ride from one of its stops to another: board at `from`, get off at `to`.
struct LineRide {
    u32 from = 0;      // station ids
    u32 to = 0;
    u32 line = 0;
    u32 travel = 0;    // ticks aboard, stops between included
    u32 headway = 0;   // ticks between its vehicles
    u32 mask = 0;      // cargoes it carries
    u32 cap[kMaxCargo] = {}; // units a month it can carry, per cargo
    bool operator==(const LineRide& o) const {
        if (from != o.from || to != o.to || line != o.line || travel != o.travel || headway != o.headway || mask != o.mask) return false;
        for (int c = 0; c < kMaxCargo; ++c)
            if (cap[c] != o.cap[c]) return false;
        return true;
    }
};

// The shortest ways from one station for one cargo: every reachable station with its cost and
// the station where the first ride ends.
struct Reach {
    u32 node = 0;  // station id
    u32 cost = 0;
    u32 first = 0; // station id where the first ride ends
};
struct Search {
    u32 source = 0;
    u8 cargo = 0;
    std::vector<Reach> reach; // sorted by node
};

struct Cache {
    u32 built_tick = 0xFFFFFFFFu;
    bool built = false;
    u32 month = 0xFFFFFFFFu;          // the economy month whose link counts the searches used
    std::vector<LineRide> rides;      // sorted by (from, to, line)
    std::vector<u32> out_first;       // per station slot: index of its first ride in `rides` ...
    std::vector<u32> out_count;       // ... and how many
    std::vector<Search> searches;     // kept until the graph changes
};

Cache& cache_of(World& w) {
    if (w.demand_cache.p == nullptr) w.demand_cache.p = std::make_shared<Cache>();
    return *static_cast<Cache*>(w.demand_cache.p.get());
}

// What one vehicle on a line brings to it.
struct LineVehicle {
    u32 line = kNoId;
    i32 speed_mm_s = 0;
    u32 cap[kMaxCargo] = {};
};

// Every vehicle that works a line, of every mode. Cores 1, 4 and 5: add your pool here.
template <class Fn>
void for_each_line_vehicle(const World& w, Fn fn) {
    for (u32 i = 0; i < w.trains.slot_count(); ++i) {
        if (!w.trains.alive_at(i)) continue;
        const Train& t = w.trains.at(i);
        if (t.line == kNoId || t.state == TrainState::Limbo || t.hold) continue;
        LineVehicle v;
        v.line = t.line;
        v.speed_mm_s = t.spec.max_speed_mm_s;
        for (const u16 vt : t.vehicles) {
            if (vt >= w.content->vehicles.size()) continue;
            const VehicleType& type = w.content->vehicles[vt];
            if (type.cargo >= 0 && type.cargo < kMaxCargo && type.capacity > 0) v.cap[type.cargo] += static_cast<u32>(type.capacity);
        }
        fn(v);
    }
    for (u32 i = 0; i < w.road_vehicles.slot_count(); ++i) { // road vehicles (docs/core/api.md 20)
        if (!w.road_vehicles.alive_at(i)) continue;
        const RoadVehicle& r = w.road_vehicles.at(i);
        if (r.line == kNoId || r.hold || r.depot_target != kNoId) continue;
        LineVehicle v;
        v.line = r.line;
        v.speed_mm_s = carrier_top_speed_mm_s(w, r, kModeRoad);
        for (const u16 vt : r.vehicles) {
            if (vt >= w.content->vehicles.size()) continue;
            const VehicleType& type = w.content->vehicles[vt];
            if (type.cargo >= 0 && type.cargo < kMaxCargo && type.capacity > 0) v.cap[type.cargo] += static_cast<u32>(type.capacity);
        }
        fn(v);
    }
    for (u32 i = 0; i < w.ships.slot_count(); ++i) { // ships (docs/core/api.md 22)
        if (!w.ships.alive_at(i)) continue;
        const Ship& sh = w.ships.at(i);
        if (sh.line == kNoId || sh.hold || sh.depot_target != kNoId || sh.vehicles.empty() || sh.vehicles[0] >= w.content->vehicles.size()) continue;
        const VehicleType& type = w.content->vehicles[sh.vehicles[0]];
        LineVehicle v;
        v.line = sh.line;
        v.speed_mm_s = type.max_speed_mm_s;
        if (type.cargo >= 0 && type.cargo < kMaxCargo && type.capacity > 0) v.cap[type.cargo] += static_cast<u32>(type.capacity);
        fn(v);
    }
    for (u32 i = 0; i < w.aircraft.slot_count(); ++i) { // aircraft (docs/core/api.md 21): passengers and a mail hold
        if (!w.aircraft.alive_at(i)) continue;
        const Aircraft& a = w.aircraft.at(i);
        if (a.line == kNoId || a.to_hangar) continue;
        LineVehicle v;
        v.line = a.line;
        v.speed_mm_s = carrier_top_speed_mm_s(w, a, kModeAir);
        for (const u16 vt : a.vehicles) {
            if (vt >= w.content->vehicles.size()) continue;
            const VehicleType& type = w.content->vehicles[vt];
            if (type.cargo >= 0 && type.cargo < kMaxCargo && type.capacity > 0) v.cap[type.cargo] += static_cast<u32>(type.capacity);
            if (type.cargo2 >= 0 && type.cargo2 < kMaxCargo && type.capacity2 > 0) v.cap[type.cargo2] += static_cast<u32>(type.capacity2);
        }
        fn(v);
    }
}

i64 tile_distance_mm(const Map& m, u32 a, u32 b) {
    const i64 dx = static_cast<i64>(m.tile_x(a) - m.tile_x(b)) * kTileMm;
    const i64 dy = static_cast<i64>(m.tile_y(a) - m.tile_y(b)) * kTileMm;
    return isqrt64(dx * dx + dy * dy);
}

void build_rides(const World& w, std::vector<LineRide>& out) {
    out.clear();
    // Vehicles per line, their capacity, and the slowest top speed among them.
    struct Service {
        u32 vehicles = 0;
        i32 speed = 0;
        u32 cap[kMaxCargo] = {};
    };
    std::vector<Service> service(w.lines.slot_count());
    for_each_line_vehicle(w, [&](const LineVehicle& v) {
        const u32 slot = pool_index(v.line);
        if (!w.lines.valid(v.line) || slot >= service.size()) return;
        Service& s = service[slot];
        s.speed = s.vehicles == 0 ? v.speed_mm_s : min_of(s.speed, v.speed_mm_s);
        ++s.vehicles;
        for (int c = 0; c < kMaxCargo; ++c) s.cap[c] += v.cap[c];
    });
    std::vector<u32> hop;
    for (u32 li = 0; li < w.lines.slot_count(); ++li) {
        if (!w.lines.alive_at(li)) continue;
        const Line& line = w.lines.at(li);
        const Service& s = service[li];
        const std::size_t n = line.stops.size();
        if (s.vehicles == 0 || n < 2) continue;
        bool ok = true;
        for (const LineStop& st : line.stops) ok = ok && w.stations.valid(st.station);
        if (!ok) continue;
        u32 mask = 0;
        for (int c = 0; c < kMaxCargo; ++c)
            if (s.cap[c] > 0) mask |= 1u << c;
        if (mask == 0) continue;
        // The time of each hop: the straight distance stretched by DETOUR at three quarters of the
        // top speed, and a stop.
        const i64 cruise = max_of<i64>(1, static_cast<i64>(max_of(s.speed, 1000)) * 3 / 4); // mm per second
        hop.assign(n, 0);
        u64 round = 0;
        for (std::size_t k = 0; k < n; ++k) {
            const Station* a = w.stations.get(line.stops[k].station);
            const Station* b = w.stations.get(line.stops[(k + 1) % n].station);
            const i64 d = tile_distance_mm(w.map, a->ref_tile, b->ref_tile) * kRouteDetourPermille / 1000;
            hop[k] = static_cast<u32>(min_of<i64>(d * kTicksPerSecond / cruise + kRouteDwellTicks, 0x0FFFFFFF));
            round += hop[k];
        }
        round = max_of<u64>(round, 1);
        LineRide r;
        r.line = w.lines.id_at(li);
        r.headway = static_cast<u32>(min_of<u64>(round / s.vehicles, 0x0FFFFFFF));
        r.mask = mask;
        for (int c = 0; c < kMaxCargo; ++c) r.cap[c] = static_cast<u32>(min_of<u64>(static_cast<u64>(s.cap[c]) * kMonthTicks / round, 0x7FFFFFFF));
        for (std::size_t i = 0; i < n; ++i) {
            u64 travel = 0;
            for (std::size_t step = 1; step < n; ++step) {
                travel += hop[(i + step - 1) % n];
                const u32 from = line.stops[i].station;
                const u32 to = line.stops[(i + step) % n].station;
                if (from == to) continue;
                r.from = from;
                r.to = to;
                r.travel = static_cast<u32>(min_of<u64>(travel, 0x0FFFFFFF));
                out.push_back(r);
            }
        }
    }
    std::sort(out.begin(), out.end(), [](const LineRide& a, const LineRide& b) {
        if (a.from != b.from) return a.from < b.from;
        if (a.to != b.to) return a.to < b.to;
        if (a.line != b.line) return a.line < b.line;
        return a.travel < b.travel;
    });
    // A line that calls at a station twice gives one ride per pair: the quicker.
    std::size_t keep = 0;
    for (std::size_t i = 0; i < out.size(); ++i) {
        if (keep > 0 && out[keep - 1].from == out[i].from && out[keep - 1].to == out[i].to && out[keep - 1].line == out[i].line) continue;
        out[keep++] = out[i];
    }
    out.resize(keep);
}

// The graph, rebuilt when its inputs changed (at most once a tick); the searches are kept while
// it and last month's link counts stay the same.
Cache& graph(World& w) {
    Cache& c = cache_of(w);
    if (c.built && c.built_tick == w.tick) return c;
    std::vector<LineRide> rides;
    build_rides(w, rides);
    const u32 month = w.tick / kMonthTicks;
    if (!c.built || rides.size() != c.rides.size() || !std::equal(rides.begin(), rides.end(), c.rides.begin()) || month != c.month) {
        c.rides = std::move(rides);
        c.searches.clear();
        c.month = month;
    }
    const u32 slots = w.stations.slot_count();
    c.out_first.assign(slots, 0);
    c.out_count.assign(slots, 0);
    for (u32 i = 0; i < c.rides.size(); ++i) {
        const u32 s = pool_index(c.rides[i].from);
        if (s >= slots) continue;
        if (c.out_count[s] == 0) c.out_first[s] = i;
        ++c.out_count[s];
    }
    c.built = true;
    c.built_tick = w.tick;
    return c;
}

const LinkCount* find_link_count(const World& w, u32 from, u32 to, u8 cargo) {
    const auto it = std::lower_bound(w.link_counts.begin(), w.link_counts.end(), LinkCount{from, to, cargo, 0, 0},
                                     [](const LinkCount& a, const LinkCount& b) {
                                         if (a.from != b.from) return a.from < b.from;
                                         if (a.to != b.to) return a.to < b.to;
                                         return a.cargo < b.cargo;
                                     });
    if (it == w.link_counts.end() || it->from != from || it->to != to || it->cargo != cargo) return nullptr;
    return &*it;
}

void count_link(World& w, u32 from, u32 to, u8 cargo, u32 n) {
    const LinkCount key{from, to, cargo, 0, 0};
    const auto it = std::lower_bound(w.link_counts.begin(), w.link_counts.end(), key, [](const LinkCount& a, const LinkCount& b) {
        if (a.from != b.from) return a.from < b.from;
        if (a.to != b.to) return a.to < b.to;
        return a.cargo < b.cargo;
    });
    if (it != w.link_counts.end() && it->from == from && it->to == to && it->cargo == cargo) {
        it->month += n;
        return;
    }
    LinkCount fresh = key;
    fresh.month = n;
    w.link_counts.insert(it, fresh);
}

// Dijkstra over rides from `source` for `cargo`, ties broken by the lower station slot.
const Search& search(World& w, u32 source, u8 cargo) {
    Cache& c = graph(w);
    for (const Search& s : c.searches)
        if (s.source == source && s.cargo == cargo) return s;
    const u32 slots = w.stations.slot_count();
    std::vector<u32> dist(slots, 0xFFFFFFFFu);
    std::vector<u32> first(slots, kNoId);
    std::vector<u8> done(slots, 0);
    std::vector<u64> heap;
    const auto push = [&](u32 cost, u32 slot) {
        heap.push_back((static_cast<u64>(cost) << 24) | slot);
        std::push_heap(heap.begin(), heap.end(), std::greater<u64>());
    };
    const u32 src = pool_index(source);
    if (src < slots && w.stations.valid(source)) {
        dist[src] = 0;
        push(0, src);
    }
    while (!heap.empty()) {
        std::pop_heap(heap.begin(), heap.end(), std::greater<u64>());
        const u64 top = heap.back();
        heap.pop_back();
        const u32 u = static_cast<u32>(top & kPoolIndexMask);
        if (done[u] != 0) continue;
        done[u] = 1;
        const u32 from_id = w.stations.id_at(u);
        // The rides out of u, grouped by where they end: one link, the frequencies of its lines added.
        const u32 end = c.out_first[u] + c.out_count[u];
        for (u32 i = c.out_first[u]; i < end;) {
            const u32 to = c.rides[i].to;
            u32 travel = 0xFFFFFFFFu;
            u64 inv = 0; // sum of 1/headway, scaled
            u64 cap = 0;
            for (; i < end && c.rides[i].to == to; ++i) {
                const LineRide& r = c.rides[i];
                if ((r.mask & (1u << cargo)) == 0) continue;
                travel = min_of(travel, r.travel);
                inv += 1000000000ull / max_of<u32>(r.headway, 1);
                cap += r.cap[cargo];
            }
            if (travel == 0xFFFFFFFFu || !w.stations.valid(to)) continue;
            const u32 v = pool_index(to);
            if (v >= slots || done[v] != 0) continue;
            const u64 wait = 1000000000ull / (2 * max_of<u64>(inv, 1));
            u64 over = 0;
            if (const LinkCount* lc = find_link_count(w, from_id, to, cargo); lc != nullptr && cap > 0 && lc->last > cap)
                over = min_of<u64>(static_cast<u64>(travel) * (lc->last - cap) / cap, 3ull * travel);
            const u64 cost = static_cast<u64>(dist[u]) + travel + wait + static_cast<u64>(kRouteBoardTicks) + over;
            if (cost >= 0xFFFFFFFFull || cost >= dist[v]) continue;
            dist[v] = static_cast<u32>(cost);
            first[v] = u == src ? to : first[u];
            push(dist[v], v);
        }
    }
    Search s;
    s.source = source;
    s.cargo = cargo;
    for (u32 i = 0; i < slots; ++i)
        if (i != src && dist[i] != 0xFFFFFFFFu) s.reach.push_back(Reach{w.stations.id_at(i), dist[i], first[i]});
    std::sort(s.reach.begin(), s.reach.end(), [](const Reach& a, const Reach& b) { return a.node < b.node; });
    c.searches.push_back(std::move(s));
    return c.searches.back();
}

const Reach* reach_of(const Search& s, u32 station) {
    const auto it = std::lower_bound(s.reach.begin(), s.reach.end(), station, [](const Reach& r, u32 id) { return r.node < id; });
    return it != s.reach.end() && it->node == station ? &*it : nullptr;
}

// ---- Places and attraction (spec 15 4.2) ------------------------------------------------

bool is_town_cargo(const World& w, u32 cargo) {
    return static_cast<i32>(cargo) == w.content->passengers || static_cast<i32>(cargo) == w.content->mail;
}

bool place_centre_tile(const World& w, PlaceRef p, i32& x, i32& y) {
    if (p.kind == PlaceKind::Town) {
        const Town* t = w.towns.get(p.id);
        if (t == nullptr) return false;
        x = t->cx;
        y = t->cy;
        return true;
    }
    if (p.kind == PlaceKind::Industry) {
        const Industry* ind = w.industries.get(p.id);
        if (ind == nullptr) return false;
        const IndustryType& it = w.content->industries[ind->type];
        x = ind->x + it.fp_w / 2;
        y = ind->y + it.fp_h / 2;
        return true;
    }
    return false;
}

i64 place_size(const World& w, PlaceRef p, bool freight) {
    if (freight) return kDemandFreightSize;
    if (p.kind == PlaceKind::Town) {
        const Town* t = w.towns.get(p.id);
        return t != nullptr ? static_cast<i64>(t->population) : 0;
    }
    return kDemandFreightSize;
}

// a(from, to) = size(to) x D0 / (d + D0)
i64 attraction(const World& w, PlaceRef from, PlaceRef to, bool freight) {
    i32 fx = 0, fy = 0, tx = 0, ty = 0;
    if (!place_centre_tile(w, from, fx, fy) || !place_centre_tile(w, to, tx, ty)) return 0;
    i64 d = from == to ? static_cast<i64>(kDemandSelfTiles) : isqrt64(static_cast<i64>(fx - tx) * (fx - tx) + static_cast<i64>(fy - ty) * (fy - ty));
    d = max_of<i64>(d, kDemandSelfTiles);
    return place_size(w, to, freight) * kDemandD0Tiles / (d + kDemandD0Tiles);
}

i64 share_of(i64 a) { return min_of<i64>(1000, a * 1000 / kDemandRefAttraction); }

// A destination this station's cargo can reach: the place, the station it makes for and the first change.
struct Candidate {
    PlaceRef place;
    u32 target = kNoId;
    u32 next = kNoId;
    u32 cost = 0;
    i64 weight = 0;
};

bool industry_takes_cargo(const World& w, const Industry& ind, u32 cargo) { return ind.state != kIndustryClosed && industry_takes(w.content->industries[ind.type], cargo); } // (a derelict works takes nothing: core 3)

// For each place a reachable station serves: its cheapest such station. Sorted by place.
void reachable_places(World& w, const Station& here, u32 here_id, u8 cargo, std::vector<Candidate>& out) {
    out.clear();
    const Search& s = search(w, here_id, cargo);
    const bool town_cargo = is_town_cargo(w, cargo);
    const auto offer = [&](PlaceRef p, const Reach& r) {
        for (Candidate& c : out) {
            if (c.place != p) continue;
            if (r.cost < c.cost || (r.cost == c.cost && r.node < c.target)) {
                c.target = r.node;
                c.next = r.first;
                c.cost = r.cost;
            }
            return;
        }
        Candidate c;
        c.place = p;
        c.target = r.node;
        c.next = r.first;
        c.cost = r.cost;
        out.push_back(c);
    };
    for (const Reach& r : s.reach) {
        const Station* st = w.stations.get(r.node);
        if (st == nullptr || st->owner != here.owner || !st->cargo[cargo].accepted) continue;
        if (town_cargo) {
            if (w.towns.valid(st->town)) offer(place_town(st->town), r);
            continue;
        }
        bool industry = false;
        for (u32 i = 0; i < w.industries.slot_count(); ++i) {
            if (!w.industries.alive_at(i)) continue;
            const Industry& ind = w.industries.at(i);
            if (!industry_takes_cargo(w, ind, cargo) || !station_reaches_industry_of(w, *st, ind)) continue;
            offer(place_industry(w.industries.id_at(i)), r);
            industry = true;
        }
        if (!industry && w.towns.valid(st->town)) offer(place_town(st->town), r); // the town's shops take it
    }
    std::sort(out.begin(), out.end(), [](const Candidate& a, const Candidate& b) { return a.place < b.place; });
}

u64 keyed(u64 a, u64 b, u64 c, u64 d) {
    u64 h = a * 0x9E3779B97F4A7C15ull;
    h = Hasher64::mix(h ^ (b + 0x632BE59BD9B4E019ull));
    h = Hasher64::mix(h ^ (c + 0x85157AF5ull));
    h = Hasher64::mix(h ^ (d + 0x2545F4914F6CDD1Dull));
    return h;
}

// ---- Waiting cargo --------------------------------------------------------------------

bool same_way(const CargoPacket& a, const CargoPacket& b) {
    return a.to == b.to && a.target == b.target && a.next == b.next && a.from == b.from && a.origin_station == b.origin_station && a.origin_tile == b.origin_tile;
}

// `p` joins `q`: amounts and money add, the time aboard is averaged by amount.
void join(CargoPacket& q, const CargoPacket& p) {
    const u64 total = static_cast<u64>(q.amount) + p.amount;
    if (total > 0) q.transit = static_cast<u32>((static_cast<u64>(q.transit) * q.amount + static_cast<u64>(p.transit) * p.amount) / total);
    q.amount += p.amount;
    q.paid += p.paid;
    q.since = min_of(q.since, p.since);
}

// Cargo that arrives within kPacketWindowTicks of a packet going the same way joins it, so that
// the packets stay in the order they came (vehicles take the oldest first) and stay few.
void add_packet(StationCargo& sc, const CargoPacket& p) {
    for (std::size_t i = sc.packets.size(); i-- > 0;) {
        CargoPacket& q = sc.packets[i];
        if (q.since + kPacketWindowTicks <= p.since) break;
        if (same_way(q, p)) {
            join(q, p);
            return;
        }
    }
    sc.packets.push_back(p);
}

// Plans a packet's next change from `here`; finds it another target of its place when its own
// can no longer be reached. Returns false when it cannot get there (next = kNoId).
bool plan_packet(World& w, u32 here_id, u8 cargo, CargoPacket& p) {
    if (p.to.none()) return true;
    const Search& s = search(w, here_id, cargo);
    if (const Reach* r = reach_of(s, p.target); r != nullptr) {
        const Station* t = w.stations.get(p.target);
        if (t != nullptr && t->cargo[cargo].accepted) {
            p.next = r->first;
            return true;
        }
    }
    const Station* here = w.stations.get(here_id);
    if (here == nullptr) return false;
    std::vector<Candidate> places;
    reachable_places(w, *here, here_id, cargo, places);
    for (const Candidate& c : places) {
        if (c.place != p.to) continue;
        p.target = c.target;
        p.next = c.next;
        return true;
    }
    // Its industry closed (or is gone): freight goes to the most attractive place it can reach that
    // takes it instead, or anywhere that does.
    if (p.to.kind == PlaceKind::Industry) {
        const Industry* ind = w.industries.get(p.to.id);
        if (ind == nullptr || !industry_takes_cargo(w, *ind, cargo)) {
            const Candidate* best = nullptr;
            i64 best_a = -1;
            for (const Candidate& c : places) {
                const i64 a = attraction(w, p.from.none() ? c.place : p.from, c.place, true);
                if (a > best_a) {
                    best_a = a;
                    best = &c;
                }
            }
            if (best != nullptr) {
                p.to = best->place;
                p.target = best->target;
                p.next = best->next;
            } else {
                p.to = kPlaceNone;
                p.target = p.next = kNoId;
            }
            return true;
        }
    }
    p.next = kNoId;
    return false;
}

// Losses (spec 06 4.5): the newest go first, and those still at the start of their journey before
// any who are halfway (they changed here: they do not go home).
void remove_newest(StationCargo& sc, u32 n) {
    for (int pass = 0; pass < 2 && n > 0; ++pass) {
        for (std::size_t i = sc.packets.size(); i-- > 0 && n > 0;) {
            CargoPacket& p = sc.packets[i];
            const bool travelling = p.transit > 0 || p.paid > 0;
            if (travelling != (pass == 1)) continue;
            const u32 k = min_of(n, p.amount);
            if (p.paid != 0 && p.amount > 0) p.paid -= p.paid * k / p.amount;
            p.amount -= k;
            n -= k;
            if (p.amount == 0) sc.packets.erase(sc.packets.begin() + static_cast<std::ptrdiff_t>(i));
        }
    }
}

PlaceFlow* flow_entry(std::vector<PlaceFlow>& flows, PlaceRef to, u8 cargo) {
    for (PlaceFlow& f : flows)
        if (f.to == to && f.cargo == cargo) return &f;
    PlaceFlow f;
    f.to = to;
    f.cargo = cargo;
    flows.push_back(f);
    return &flows.back();
}

std::vector<PlaceFlow>* flows_of(World& w, PlaceRef p) {
    if (p.kind == PlaceKind::Town) {
        Town* t = w.towns.get(p.id);
        return t != nullptr ? &t->flows : nullptr;
    }
    if (p.kind == PlaceKind::Industry) {
        Industry* ind = w.industries.get(p.id);
        return ind != nullptr ? &ind->flows : nullptr;
    }
    return nullptr;
}

bool line_calls_at(const Line* line, u32 station) {
    if (line == nullptr) return false;
    for (const LineStop& s : line->stops)
        if (s.station == station) return true;
    return false;
}

// Is `st` a station of the place (a town's own, or one in reach of the industry)?
bool serves_place(const World& w, const Station& st, PlaceRef p) {
    if (p.kind == PlaceKind::Town) return st.town == p.id;
    if (p.kind == PlaceKind::Industry) {
        const Industry* ind = w.industries.get(p.id);
        return ind != nullptr && station_reaches_industry_of(w, st, *ind);
    }
    return false;
}

void pay(World& w, Carrier& t, u32 train_id, Line* line, i64 money, bool leg) {
    if (money == 0 || t.owner >= kMaxCompanies) return;
    Company& co = w.companies[t.owner];
    co.money += money;
    co.month.income += money;
    co.total.income += money;
    t.month.income += money;
    t.income_total += money;
    (void)train_id;
    if (line != nullptr) {
        line->month.income += money;
        if (leg) line->leg_income_month += money;
    }
}

// ---- Monthly tables (spec 15 4.8) ----------------------------------------------------------

struct Ranked {
    PlaceRef to;
    i64 a = 0;
};

void keep_top(std::vector<Ranked>& v, std::size_t keep = static_cast<std::size_t>(kTopDestinations)) {
    std::sort(v.begin(), v.end(), [](const Ranked& x, const Ranked& y) { return x.a != y.a ? x.a > y.a : x.to < y.to; });
    if (v.size() > keep) v.resize(keep);
}

// Each destination's potential: for people, its share of what the houses offer, the shares
// together capped at MAX_SHARE as when all of them are served (spec 15 4.3); for freight, the
// output split by attraction.
void refresh_flows(std::vector<PlaceFlow>& flows, const std::vector<Ranked>& top, u8 cargo, i64 base, i64 total, bool shares) {
    for (PlaceFlow& f : flows)
        if (f.cargo == cargo) f.potential = 0;
    i64 share_sum = 0;
    if (shares)
        for (const Ranked& r : top) share_sum += share_of(r.a);
    const i64 capped = min_of<i64>(share_sum, kDemandMaxShare);
    for (const Ranked& r : top) {
        PlaceFlow* f = flow_entry(flows, r.to, cargo);
        const i64 pot = shares ? (share_sum > 0 ? base * share_of(r.a) / 1000 * capped / share_sum : 0) : (total > 0 ? base * r.a / total : 0);
        f->potential = static_cast<u32>(clamp_of<i64>(pot, 0, 0x7FFFFFFF));
    }
}

void prune_flows(std::vector<PlaceFlow>& flows) {
    std::size_t keep = 0;
    for (std::size_t i = 0; i < flows.size(); ++i) {
        PlaceFlow& f = flows[i];
        const bool live = f.potential > 0 || f.carried_month > 0 || f.carried_last > 0 || f.reached;
        f.idle = live ? 0 : static_cast<u8>(min_of(f.idle + 1, 100));
        if (f.idle >= 2) continue;
        flows[keep++] = f;
    }
    flows.resize(keep);
    std::sort(flows.begin(), flows.end(), [](const PlaceFlow& a, const PlaceFlow& b) {
        if (a.cargo != b.cargo) return a.cargo < b.cargo;
        return a.to < b.to;
    });
}

void town_month(World& w, u32 slot) {
    Town& t = w.towns.at(slot);
    const PlaceRef from = place_town(w.towns.id_at(slot));
    const i32 pax = w.content->passengers;
    if (pax < 0 || pax >= kMaxCargo) return;
    std::vector<Ranked> top;
    for (u32 i = 0; i < w.towns.slot_count(); ++i) {
        if (!w.towns.alive_at(i)) continue;
        const PlaceRef to = place_town(w.towns.id_at(i));
        const i64 a = attraction(w, from, to, false);
        if (a > 0) top.push_back(Ranked{to, a});
        if (top.size() > static_cast<std::size_t>(4 * kTopDestinations)) keep_top(top);
    }
    keep_top(top);
    // What its houses offer in a month (as town_produce makes it): known from the first tick on.
    const i64 offered = static_cast<i64>(t.population) * kPaxRate / 1000;
    refresh_flows(t.flows, top, static_cast<u8>(pax), offered, 0, true);
    prune_flows(t.flows);
}

void industry_month(World& w, u32 slot) {
    Industry& ind = w.industries.at(slot);
    const PlaceRef from = place_industry(w.industries.id_at(slot));
    const IndustryType& it = w.content->industries[ind.type];
    std::vector<i16> makes;
    for (const CargoAmount& c : it.produce) makes.push_back(c.cargo);
    for (const CargoAmount& c : it.outputs) makes.push_back(c.cargo);
    for (const i16 c : makes) {
        if (c < 0 || c >= kMaxCargo) continue;
        std::vector<Ranked> top;
        for (u32 i = 0; i < w.industries.slot_count(); ++i) {
            if (!w.industries.alive_at(i) || i == slot) continue;
            if (!industry_takes_cargo(w, w.industries.at(i), static_cast<u32>(c))) continue;
            const PlaceRef to = place_industry(w.industries.id_at(i));
            top.push_back(Ranked{to, attraction(w, from, to, true)});
        }
        for (u32 i = 0; i < w.towns.slot_count(); ++i) { // towns that want it (flour)
            if (!w.towns.alive_at(i)) continue;
            u32 amount = 0;
            if (town_want_of(w, w.towns.at(i), amount) != c) continue;
            const PlaceRef to = place_town(w.towns.id_at(i));
            top.push_back(Ranked{to, attraction(w, from, to, true)});
        }
        keep_top(top, static_cast<std::size_t>(kTopIndustryDestinations));
        i64 total = 0;
        for (const Ranked& r : top) total += r.a;
        i64 made = ind.cargo[c].produced_last;
        if (made == 0) // a new game: a primary industry's base output
            for (const CargoAmount& out : it.produce)
                if (out.cargo == c) made += out.amount;
        refresh_flows(ind.flows, top, static_cast<u8>(c), made, total, false);
    }
    prune_flows(ind.flows);
}

} // namespace demand_impl

// ---- The rule --------------------------------------------------------------------------

void demand_set_rule(World& w, u8 rule) {
    if (w.demand_rule == rule) return;
    w.demand_rule = rule;
    w.link_counts.clear();
    w.demand_cache.p.reset();
    for (u32 i = 0; i < w.stations.slot_count(); ++i) {
        if (!w.stations.alive_at(i)) continue;
        Station& st = w.stations.at(i);
        for (StationCargo& sc : st.cargo) {
            sc.packets.clear();
            sc.dest_carry = 0;
            sc.transferred_month = sc.transferred_last = 0;
            if (rule == kDemandDestinations && sc.waiting > 0) { // what waits keeps going anywhere
                CargoPacket p;
                p.amount = sc.waiting;
                p.origin_station = w.stations.id_at(i);
                p.origin_tile = st.ref_tile;
                p.since = w.tick;
                sc.packets.push_back(p);
            }
        }
    }
    for (u32 i = 0; i < w.trains.slot_count(); ++i) {
        if (!w.trains.alive_at(i)) continue;
        for (CargoLoad& l : w.trains.at(i).cargo) {
            l.from = l.to = kPlaceNone;
            l.target = l.next = kNoId;
            l.transit = 0;
            l.paid = 0;
        }
    }
    for (u32 i = 0; i < w.road_vehicles.slot_count(); ++i) {
        if (!w.road_vehicles.alive_at(i)) continue;
        for (CargoLoad& l : w.road_vehicles.at(i).cargo) {
            l.from = l.to = kPlaceNone;
            l.target = l.next = kNoId;
            l.transit = 0;
            l.paid = 0;
        }
    }
    for (u32 i = 0; i < w.ships.slot_count(); ++i) {
        if (!w.ships.alive_at(i)) continue;
        for (CargoLoad& l : w.ships.at(i).cargo) {
            l.from = l.to = kPlaceNone;
            l.target = l.next = kNoId;
            l.transit = 0;
            l.paid = 0;
        }
    }
    for (u32 i = 0; i < w.aircraft.slot_count(); ++i) {
        if (!w.aircraft.alive_at(i)) continue;
        for (CargoLoad& l : w.aircraft.at(i).cargo) {
            l.from = l.to = kPlaceNone;
            l.target = l.next = kNoId;
            l.transit = 0;
            l.paid = 0;
        }
    }
    for (u32 i = 0; i < w.lines.slot_count(); ++i)
        if (w.lines.alive_at(i)) w.lines.at(i).leg_income_month = w.lines.at(i).leg_income_last = 0;
    for (u32 i = 0; i < w.towns.slot_count(); ++i)
        if (w.towns.alive_at(i)) w.towns.at(i).flows.clear();
    for (u32 i = 0; i < w.industries.slot_count(); ++i)
        if (w.industries.alive_at(i)) w.industries.at(i).flows.clear();
    demand_refresh_tables(w);
}

// The places' tables at once, so that the overlay shows demand from the first tick of a game.
void demand_refresh_tables(World& w) {
    if (w.demand_rule != kDemandDestinations) return;
    for (u32 s = 0; s < w.towns.slot_count(); ++s)
        if (w.towns.alive_at(s)) demand_impl::town_month(w, s);
    for (u32 s = 0; s < w.industries.slot_count(); ++s)
        if (w.industries.alive_at(s)) demand_impl::industry_month(w, s);
}

// ---- A station receives cargo (spec 15 4.3) ----------------------------------------------

u32 demand_receive(World& w, u32 station_slot, u32 cargo, PlaceRef from, u32 n) {
    using namespace demand_impl;
    Station& st = w.stations.at(station_slot);
    StationCargo& sc = st.cargo[cargo];
    if (w.demand_rule != kDemandDestinations) {
        sc.waiting += n;
        return n;
    }
    const u32 here_id = w.stations.id_at(station_slot);
    const u8 c = static_cast<u8>(cargo);
    const bool freight = !is_town_cargo(w, cargo);
    std::vector<Candidate> places;
    if (n > 0) reachable_places(w, st, here_id, c, places);
    // People: each destination brings its own share (bigger and nearer more, at most a full
    // one), so a destination added never takes people from another unless all of them together
    // pass MAX_SHARE. Freight is drawn by attraction.
    i64 total = 0, shares = 0;
    for (Candidate& cand : places) {
        const i64 a = attraction(w, from, cand.place, freight);
        cand.weight = freight ? a : share_of(a);
        total += cand.weight;
        shares += share_of(a);
    }
    CargoPacket p;
    p.from = from;
    p.origin_station = here_id;
    p.origin_tile = st.ref_tile;
    p.since = w.tick;
    if (total <= 0) { // nowhere it can go: it goes anywhere, as in slice 1
        p.amount = n;
        if (n > 0) add_packet(sc, p);
        sc.waiting += n;
        return n;
    }
    u32 units = n;
    if (!freight) { // each destination brings its own passengers, up to MAX_SHARE
        const u32 milli = sc.dest_carry + n * static_cast<u32>(min_of<i64>(shares, kDemandMaxShare));
        units = milli / 1000u;
        sc.dest_carry = static_cast<u16>(milli % 1000u);
    }
    std::vector<u32> count(places.size(), 0);
    const u64 key = keyed(w.seed, w.tick, here_id, (static_cast<u64>(cargo) << 40) ^ (static_cast<u64>(from.kind) << 32) ^ from.id);
    for (u32 k = 0; k < units; ++k) {
        i64 r = static_cast<i64>(Hasher64::mix(key + k) % static_cast<u64>(total));
        std::size_t pick = 0;
        while (pick + 1 < places.size() && r >= places[pick].weight) {
            r -= places[pick].weight;
            ++pick;
        }
        ++count[pick];
    }
    for (std::size_t i = 0; i < places.size(); ++i) {
        if (count[i] == 0) continue;
        p.amount = count[i];
        p.to = places[i].place;
        p.target = places[i].target;
        p.next = places[i].next;
        add_packet(sc, p);
    }
    sc.waiting += units;
    return units;
}

void demand_remove_waiting(StationCargo& sc, u32 n) { demand_impl::remove_newest(sc, n); }

// At each rating update: packets whose way changed are planned again (spec 15 4.6).
void demand_station_update(World& w, u32 station_slot) {
    using namespace demand_impl;
    if (w.demand_rule != kDemandDestinations) return;
    Station& st = w.stations.at(station_slot);
    const u32 here_id = w.stations.id_at(station_slot);
    for (u32 c = 0; c < kMaxCargo; ++c) {
        StationCargo& sc = st.cargo[c];
        if (sc.packets.empty()) continue;
        bool changed = false;
        // Those who could not get there for longer than the cargo's patience give up, and so does
        // anyone who has waited several times that long for a vehicle with room.
        const u32 patience = c < w.content->cargo.size() ? static_cast<u32>(max_of(w.content->cargo[c].patience_ticks, 1)) : 3000u;
        for (std::size_t k = 0; k < sc.packets.size();) {
            const CargoPacket& p = sc.packets[k];
            const bool stranded = !p.to.none() && p.next == kNoId && w.tick - p.since > patience;
            const bool too_long = w.tick - p.since > static_cast<u32>(kGiveUpPatiences) * patience; // nobody waits for ever
            if (stranded || too_long) {
                sc.waiting -= min_of(sc.waiting, p.amount);
                sc.lost_month += p.amount;
                sc.packets.erase(sc.packets.begin() + static_cast<std::ptrdiff_t>(k));
            } else {
                ++k;
            }
        }
        for (CargoPacket& p : sc.packets) {
            if (p.to.none()) continue;
            const u32 before_next = p.next, before_target = p.target;
            plan_packet(w, here_id, static_cast<u8>(c), p);
            if (p.next == kNoId && before_next != kNoId) p.since = w.tick; // their patience runs from when the way was lost
            changed = changed || p.next != before_next || p.target != before_target;
        }
        if (!changed) continue;
        std::vector<CargoPacket> old;
        old.swap(sc.packets);
        for (const CargoPacket& p : old) { // join neighbours that now agree, keeping the order
            if (!sc.packets.empty() && same_way(sc.packets.back(), p) && p.since < sc.packets.back().since + kPacketWindowTicks) join(sc.packets.back(), p);
            else sc.packets.push_back(p);
        }
    }
}

// ---- A vehicle at a stop (spec 15 4.6, 4.7) ----------------------------------------------

void demand_exchange(World& w, Carrier& t, u32 train_id, u8 mode, u16 stop_index) {
    using namespace demand_impl;
    (void)stop_index;
    t.loaded_last_step = false;
    Station* st = w.stations.get(t.last_station);
    if (st == nullptr || t.owner >= kMaxCompanies) return;
    const u32 sid = t.last_station;
    Line* line = w.lines.get(t.line);
    i64 paid_final[kMaxCargo] = {};
    i64 paid_leg[kMaxCargo] = {};
    u32 delivered[kMaxCargo] = {};
    u32 changed[kMaxCargo] = {};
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
        // Unloading: final deliveries and changes.
        for (std::size_t k = 0; k < t.cargo.size() && budget > 0;) {
            CargoLoad& load = t.cargo[k];
            if (load.vehicle != vi || load.cargo != c) {
                ++k;
                continue;
            }
            const u32 transit = load.transit + (w.tick - load.loaded_tick);
            bool final = false, change = false;
            if (load.to.none()) {
                final = load.origin_station != sid && sc.accepted; // anywhere: as in slice 1
            } else if (sc.accepted && (sid == load.target || (sid != load.origin_station && serves_place(w, *st, load.to)))) { // never back where it began
                final = true;
            } else if (sid == load.next || load.next == kNoId || !line_calls_at(line, load.next)) {
                change = true;
            }
            if (!final && !change) {
                ++k;
                continue;
            }
            const i64 n = min_of<i64>(load.amount, budget);
            const i64 paid_part = load.amount > 0 ? load.paid * n / load.amount : 0;
            const i64 progress = cargo_payment(w, ct, n, load.origin_tile, st->ref_tile, transit) * vt.fare_permille / 1000;
            if (final) {
                const i64 money = max_of<i64>(0, progress - paid_part);
                paid_final[c] += money;
                delivered[c] += static_cast<u32>(n);
                if (!load.from.none() && !load.to.none())
                    if (std::vector<PlaceFlow>* flows = flows_of(w, load.from)) {
                        PlaceFlow* f = flow_entry(*flows, load.to, c);
                        f->carried_month += static_cast<u32>(n);
                        if (!f->reached && load.from != load.to) { // news: the first of them got there
                            f->reached = true;
                            const u32 bits = (load.from.kind == PlaceKind::Industry ? 1u : 0u) | (load.to.kind == PlaceKind::Industry ? 2u : 0u) |
                                             (load.transit > 0 || load.paid > 0 ? 4u : 0u);
                            world_event(w, EventType::FirstArrival, load.from.id, load.to.id, c, bits, train_id);
                            w.events.back().mode = mode;
                        }
                    }
                cargo_deliver(w, *st, c, static_cast<u32>(n), load.to);
            } else {
                const i64 money = max_of<i64>(0, progress * kLegSharePermille / 1000 - paid_part);
                paid_leg[c] += money;
                changed[c] += static_cast<u32>(n);
                CargoPacket p;
                p.amount = static_cast<u32>(n);
                p.from = load.from;
                p.to = load.to;
                p.target = load.target;
                p.origin_station = load.origin_station;
                p.origin_tile = load.origin_tile;
                p.transit = transit;
                p.paid = paid_part + money;
                p.since = w.tick;
                plan_packet(w, sid, c, p);
                add_packet(sc, p);
                sc.waiting += p.amount;
                sc.transferred_month += p.amount;
            }
            budget -= n;
            load.paid -= paid_part;
            load.amount = static_cast<u16>(load.amount - n);
            t.loaded_last_step = true;
            if (load.amount == 0) t.cargo.erase(t.cargo.begin() + static_cast<std::ptrdiff_t>(k));
            else ++k;
        }
        // Loading: packets whose next change is a stop of this line, oldest first.
        i64 aboard = 0;
        for (const CargoLoad& load : t.cargo)
            if (load.vehicle == vi && load.cargo == c) aboard += load.amount;
        i64 room = min_of<i64>(budget, hold_cap - aboard);
        for (std::size_t k = 0; k < sc.packets.size() && room > 0;) {
            CargoPacket& p = sc.packets[k];
            const bool boards = p.to.none() ? true : (p.next != kNoId && p.next != sid && line_calls_at(line, p.next));
            if (!boards || p.amount == 0) {
                ++k;
                continue;
            }
            const u32 take = static_cast<u32>(min_of<i64>(room, p.amount));
            const i64 paid_part = p.paid * take / p.amount;
            CargoLoad* into = nullptr;
            for (CargoLoad& load : t.cargo)
                if (load.vehicle == vi && load.cargo == c && load.origin_station == p.origin_station && load.origin_tile == p.origin_tile && load.from == p.from &&
                    load.to == p.to && load.target == p.target && load.next == p.next && load.transit == p.transit)
                    into = &load;
            if (into == nullptr) {
                CargoLoad fresh;
                fresh.vehicle = static_cast<u8>(vi);
                fresh.cargo = c;
                fresh.origin_station = p.origin_station;
                fresh.origin_tile = p.origin_tile;
                fresh.loaded_tick = w.tick;
                fresh.from = p.from;
                fresh.to = p.to;
                fresh.target = p.target;
                fresh.next = p.next;
                fresh.transit = p.transit;
                t.cargo.push_back(fresh);
                into = &t.cargo.back();
            }
            into->amount = static_cast<u16>(into->amount + take);
            into->paid += paid_part;
            if (!p.to.none()) count_link(w, sid, p.next, c, take);
            p.paid -= paid_part;
            p.amount -= take;
            room -= take;
            sc.waiting -= take;
            sc.loaded_month += take;
            sc.last_speed_mm_s = carrier_top_speed_mm_s(w, t, mode);
            sc.last_age_permille = train_life_permille(w, t);
            t.loaded_last_step = true;
            if (p.amount == 0) sc.packets.erase(sc.packets.begin() + static_cast<std::ptrdiff_t>(k));
            else ++k;
        }
    }
    for (u32 c = 0; c < kMaxCargo; ++c) {
        if (delivered[c] > 0) {
            st->cargo[c].delivered_month += delivered[c];
            pay(w, t, train_id, line, paid_final[c], false);
            if (line != nullptr) line->carried_month[c] += delivered[c];
            world_event(w, EventType::CargoDelivered, train_id, sid, c, delivered[c], paid_final[c], mode);
        }
        if (changed[c] > 0) {
            pay(w, t, train_id, line, paid_leg[c], true);
            world_event(w, EventType::CargoTransferred, train_id, sid, c, changed[c], paid_leg[c], mode);
        }
    }
}

// ---- Months -------------------------------------------------------------------------------

void demand_close_month(World& w) {
    if (w.demand_rule != kDemandDestinations) return;
    std::size_t keep = 0;
    for (LinkCount& lc : w.link_counts) {
        lc.last = lc.month;
        lc.month = 0;
        if (lc.last > 0) w.link_counts[keep++] = lc;
    }
    w.link_counts.resize(keep);
    for (u32 i = 0; i < w.stations.slot_count(); ++i) {
        if (!w.stations.alive_at(i)) continue;
        for (StationCargo& sc : w.stations.at(i).cargo) {
            sc.transferred_last = sc.transferred_month;
            sc.transferred_month = 0;
        }
    }
    for (u32 i = 0; i < w.lines.slot_count(); ++i) {
        if (!w.lines.alive_at(i)) continue;
        Line& l = w.lines.at(i);
        l.leg_income_last = l.leg_income_month;
        l.leg_income_month = 0;
    }
    const auto roll = [](std::vector<PlaceFlow>& flows) {
        for (PlaceFlow& f : flows) {
            f.carried_last = f.carried_month;
            f.carried_month = 0;
        }
    };
    for (u32 i = 0; i < w.towns.slot_count(); ++i)
        if (w.towns.alive_at(i)) roll(w.towns.at(i).flows);
    for (u32 i = 0; i < w.industries.slot_count(); ++i)
        if (w.industries.alive_at(i)) roll(w.industries.at(i).flows);
}

void demand_step(World& w) {
    if (w.demand_rule != kDemandDestinations) return;
    using balance::kMonthTicks;
    const u32 at = w.tick % kMonthTicks;
    for (u32 s = 0; s < w.towns.slot_count(); ++s)
        if (w.towns.alive_at(s) && at == (37u * s + kMonthTicks / 2) % kMonthTicks) demand_impl::town_month(w, s);
    for (u32 s = 0; s < w.industries.slot_count(); ++s)
        if (w.industries.alive_at(s) && at == (41u * s + kMonthTicks / 3) % kMonthTicks) demand_impl::industry_month(w, s);
}

// ---- Saving (the 'DEST' block, docs/core/api.md 19.5) ----------------------------------------

namespace demand_impl {

void put_place(Writer& o, PlaceRef p) {
    o.put_u8(static_cast<u8>(p.kind));
    o.put_u32(p.id);
}
PlaceRef get_place(Reader& r) {
    PlaceRef p;
    p.kind = static_cast<PlaceKind>(r.get_u8());
    p.id = r.get_u32();
    if (p.kind != PlaceKind::Town && p.kind != PlaceKind::Industry && p.kind != PlaceKind::None) r.fail();
    return p;
}
void put_flows(Writer& o, const std::vector<PlaceFlow>& flows) {
    o.put_u32(static_cast<u32>(flows.size()));
    for (const PlaceFlow& f : flows) {
        put_place(o, f.to);
        o.put_u8(f.cargo);
        o.put_u32(f.potential);
        o.put_u32(f.carried_month);
        o.put_u32(f.carried_last);
        o.put_u8(static_cast<u8>(f.idle | (f.reached ? 0x80 : 0)));
    }
}
void get_flows(Reader& r, std::vector<PlaceFlow>& flows) {
    flows.resize(r.get_count(19));
    for (PlaceFlow& f : flows) {
        f.to = get_place(r);
        f.cargo = r.get_u8();
        f.potential = r.get_u32();
        f.carried_month = r.get_u32();
        f.carried_last = r.get_u32();
        const u8 bits = r.get_u8();
        f.idle = static_cast<u8>(bits & 0x7F);
        f.reached = (bits & 0x80) != 0;
        if (f.cargo >= kMaxCargo) r.fail();
    }
}

} // namespace demand_impl

void demand_save(const World& w, Writer& o) {
    using namespace demand_impl;
    o.put_u8(w.demand_rule);
    o.put_u32(static_cast<u32>(w.link_counts.size()));
    for (const LinkCount& lc : w.link_counts) {
        o.put_u32(lc.from);
        o.put_u32(lc.to);
        o.put_u8(lc.cargo);
        o.put_u32(lc.month);
        o.put_u32(lc.last);
    }
    for (u32 i = 0; i < w.stations.slot_count(); ++i) {
        if (!w.stations.alive_at(i)) continue;
        for (const StationCargo& sc : w.stations.at(i).cargo) {
            o.put_u16(sc.dest_carry);
            o.put_u32(sc.transferred_month);
            o.put_u32(sc.transferred_last);
            o.put_u32(static_cast<u32>(sc.packets.size()));
            for (const CargoPacket& p : sc.packets) {
                o.put_u32(p.amount);
                put_place(o, p.from);
                put_place(o, p.to);
                o.put_u32(p.target);
                o.put_u32(p.next);
                o.put_u32(p.origin_station);
                o.put_u32(p.origin_tile);
                o.put_u32(p.transit);
                o.put_i64(p.paid);
                o.put_u32(p.since);
            }
        }
    }
    for (u32 i = 0; i < w.lines.slot_count(); ++i) {
        if (!w.lines.alive_at(i)) continue;
        o.put_i64(w.lines.at(i).leg_income_month);
        o.put_i64(w.lines.at(i).leg_income_last);
    }
    for (u32 i = 0; i < w.trains.slot_count(); ++i) {
        if (!w.trains.alive_at(i)) continue;
        for (const CargoLoad& l : w.trains.at(i).cargo) {
            put_place(o, l.from);
            put_place(o, l.to);
            o.put_u32(l.target);
            o.put_u32(l.next);
            o.put_u32(l.transit);
            o.put_i64(l.paid);
        }
    }
    for (u32 i = 0; i < w.road_vehicles.slot_count(); ++i) {
        if (!w.road_vehicles.alive_at(i)) continue;
        for (const CargoLoad& l : w.road_vehicles.at(i).cargo) {
            put_place(o, l.from);
            put_place(o, l.to);
            o.put_u32(l.target);
            o.put_u32(l.next);
            o.put_u32(l.transit);
            o.put_i64(l.paid);
        }
    }
    for (u32 i = 0; i < w.ships.slot_count(); ++i) {
        if (!w.ships.alive_at(i)) continue;
        for (const CargoLoad& l : w.ships.at(i).cargo) {
            put_place(o, l.from);
            put_place(o, l.to);
            o.put_u32(l.target);
            o.put_u32(l.next);
            o.put_u32(l.transit);
            o.put_i64(l.paid);
        }
    }
    for (u32 i = 0; i < w.aircraft.slot_count(); ++i) {
        if (!w.aircraft.alive_at(i)) continue;
        for (const CargoLoad& l : w.aircraft.at(i).cargo) {
            put_place(o, l.from);
            put_place(o, l.to);
            o.put_u32(l.target);
            o.put_u32(l.next);
            o.put_u32(l.transit);
            o.put_i64(l.paid);
        }
    }
    for (u32 i = 0; i < w.towns.slot_count(); ++i)
        if (w.towns.alive_at(i)) put_flows(o, w.towns.at(i).flows);
    for (u32 i = 0; i < w.industries.slot_count(); ++i)
        if (w.industries.alive_at(i)) put_flows(o, w.industries.at(i).flows);
}

bool demand_load(World& w, Reader& r) {
    using namespace demand_impl;
    w.demand_rule = r.get_u8();
    if (w.demand_rule > kDemandDestinations) return false;
    w.link_counts.resize(r.get_count(17));
    for (LinkCount& lc : w.link_counts) {
        lc.from = r.get_u32();
        lc.to = r.get_u32();
        lc.cargo = r.get_u8();
        lc.month = r.get_u32();
        lc.last = r.get_u32();
    }
    for (u32 i = 0; i < w.stations.slot_count(); ++i) {
        if (!w.stations.alive_at(i)) continue;
        for (StationCargo& sc : w.stations.at(i).cargo) {
            sc.dest_carry = r.get_u16();
            sc.transferred_month = r.get_u32();
            sc.transferred_last = r.get_u32();
            sc.packets.resize(r.get_count(54));
            for (CargoPacket& p : sc.packets) {
                p.amount = r.get_u32();
                p.from = get_place(r);
                p.to = get_place(r);
                p.target = r.get_u32();
                p.next = r.get_u32();
                p.origin_station = r.get_u32();
                p.origin_tile = r.get_u32();
                p.transit = r.get_u32();
                p.paid = r.get_i64();
                p.since = r.get_u32();
                if (p.origin_tile >= w.map.tile_count()) r.fail();
            }
        }
    }
    for (u32 i = 0; i < w.lines.slot_count(); ++i) {
        if (!w.lines.alive_at(i)) continue;
        w.lines.at(i).leg_income_month = r.get_i64();
        w.lines.at(i).leg_income_last = r.get_i64();
    }
    for (u32 i = 0; i < w.trains.slot_count(); ++i) {
        if (!w.trains.alive_at(i)) continue;
        for (CargoLoad& l : w.trains.at(i).cargo) {
            l.from = get_place(r);
            l.to = get_place(r);
            l.target = r.get_u32();
            l.next = r.get_u32();
            l.transit = r.get_u32();
            l.paid = r.get_i64();
        }
    }
    for (u32 i = 0; i < w.road_vehicles.slot_count(); ++i) {
        if (!w.road_vehicles.alive_at(i)) continue;
        for (CargoLoad& l : w.road_vehicles.at(i).cargo) {
            l.from = get_place(r);
            l.to = get_place(r);
            l.target = r.get_u32();
            l.next = r.get_u32();
            l.transit = r.get_u32();
            l.paid = r.get_i64();
        }
    }
    for (u32 i = 0; i < w.ships.slot_count(); ++i) {
        if (!w.ships.alive_at(i)) continue;
        for (CargoLoad& l : w.ships.at(i).cargo) {
            l.from = get_place(r);
            l.to = get_place(r);
            l.target = r.get_u32();
            l.next = r.get_u32();
            l.transit = r.get_u32();
            l.paid = r.get_i64();
        }
    }
    for (u32 i = 0; i < w.aircraft.slot_count(); ++i) {
        if (!w.aircraft.alive_at(i)) continue;
        for (CargoLoad& l : w.aircraft.at(i).cargo) {
            l.from = get_place(r);
            l.to = get_place(r);
            l.target = r.get_u32();
            l.next = r.get_u32();
            l.transit = r.get_u32();
            l.paid = r.get_i64();
        }
    }
    for (u32 i = 0; i < w.towns.slot_count(); ++i)
        if (w.towns.alive_at(i)) get_flows(r, w.towns.at(i).flows);
    for (u32 i = 0; i < w.industries.slot_count(); ++i)
        if (w.industries.alive_at(i)) get_flows(r, w.industries.at(i).flows);
    return r.ok();
}

// ---- What the screen reads -------------------------------------------------------------------

void demand_station_groups(const World& w, const StationCargo& sc, std::vector<WaitingGroup>& out) {
    out.clear();
    for (const CargoPacket& p : sc.packets) {
        WaitingGroup* g = nullptr;
        for (WaitingGroup& q : out)
            if (q.to == p.to && q.target == (p.to.none() ? kNoId : p.target) && q.next == (p.to.none() ? kNoId : p.next)) g = &q;
        if (g == nullptr) {
            WaitingGroup fresh;
            fresh.to = p.to;
            fresh.target = p.to.none() ? kNoId : p.target;
            fresh.next = p.to.none() ? kNoId : p.next;
            out.push_back(fresh);
            g = &out.back();
        }
        g->amount += p.amount;
        g->oldest_ticks = max_of(g->oldest_ticks, w.tick - p.since);
    }
    std::sort(out.begin(), out.end(), [](const WaitingGroup& a, const WaitingGroup& b) {
        if (a.amount != b.amount) return a.amount > b.amount;
        if (a.to != b.to) return a.to < b.to;
        return a.next < b.next;
    });
}

namespace demand_impl {
struct WaitKey {
    PlaceRef from, to;
    u8 cargo = 0;
    u32 amount = 0;
    bool stuck = false;
};
} // namespace demand_impl

void demand_flows(const World& w, std::vector<FlowView>& flows, std::vector<std::vector<DestinationView>>* town_dest,
                  std::vector<std::vector<DestinationView>>* industry_dest) {
    using namespace demand_impl;
    flows.clear();
    if (w.demand_rule != kDemandDestinations) return;
    // What waits, by origin, destination and cargo.
    std::vector<WaitKey> waits;
    for (u32 i = 0; i < w.stations.slot_count(); ++i) {
        if (!w.stations.alive_at(i)) continue;
        const Station& st = w.stations.at(i);
        for (u32 c = 0; c < kMaxCargo; ++c)
            for (const CargoPacket& p : st.cargo[c].packets)
                if (!p.from.none() && !p.to.none() && p.amount > 0) waits.push_back(WaitKey{p.from, p.to, static_cast<u8>(c), p.amount, p.next == kNoId});
    }
    const auto key_less = [](const WaitKey& a, const WaitKey& b) {
        if (a.from != b.from) return a.from < b.from;
        if (a.to != b.to) return a.to < b.to;
        return a.cargo < b.cargo;
    };
    std::sort(waits.begin(), waits.end(), key_less);
    std::size_t kept = 0;
    for (std::size_t i = 0; i < waits.size(); ++i) {
        if (kept > 0 && !key_less(waits[kept - 1], waits[i])) {
            waits[kept - 1].amount += waits[i].amount;
            waits[kept - 1].stuck = waits[kept - 1].stuck || waits[i].stuck;
        } else {
            waits[kept++] = waits[i];
        }
    }
    waits.resize(kept);
    const auto make = [&](PlaceRef from, const PlaceFlow& f, FlowView& v) {
        v.from = from;
        v.to = f.to;
        v.cargo = f.cargo;
        v.potential = f.potential;
        v.carried_month = f.carried_month;
        v.carried_last_month = f.carried_last;
        bool stuck = false;
        const WaitKey key{from, f.to, f.cargo, 0, false};
        const auto it = std::lower_bound(waits.begin(), waits.end(), key, key_less);
        if (it != waits.end() && !key_less(key, *it)) {
            v.waiting = it->amount;
            stuck = it->stuck;
        }
        v.state = stuck ? FlowState::Stuck : (v.waiting > 0 || f.carried_month > 0 || f.carried_last > 0 ? FlowState::Served : FlowState::Unserved);
    };
    const auto to_dest = [](const FlowView& v) {
        DestinationView d;
        d.to = v.to;
        d.cargo = v.cargo;
        d.potential = v.potential;
        d.carried_month = v.carried_month;
        d.carried_last_month = v.carried_last_month;
        d.waiting = v.waiting;
        d.state = v.state;
        return d;
    };
    const auto by_potential = [](const DestinationView& a, const DestinationView& b) {
        if (a.potential != b.potential) return a.potential > b.potential;
        if (a.carried_last_month != b.carried_last_month) return a.carried_last_month > b.carried_last_month;
        if (a.cargo != b.cargo) return a.cargo < b.cargo;
        return a.to < b.to;
    };
    for (u32 i = 0; i < w.towns.slot_count(); ++i) {
        if (!w.towns.alive_at(i)) continue;
        std::vector<DestinationView> dest;
        for (const PlaceFlow& f : w.towns.at(i).flows) {
            FlowView v;
            make(place_town(w.towns.id_at(i)), f, v);
            if (v.potential == 0 && v.carried_month == 0 && v.carried_last_month == 0 && v.waiting == 0) continue;
            flows.push_back(v);
            dest.push_back(to_dest(v));
        }
        std::sort(dest.begin(), dest.end(), by_potential);
        if (town_dest != nullptr) town_dest->push_back(std::move(dest));
    }
    for (u32 i = 0; i < w.industries.slot_count(); ++i) {
        if (!w.industries.alive_at(i)) continue;
        std::vector<DestinationView> dest;
        for (const PlaceFlow& f : w.industries.at(i).flows) {
            FlowView v;
            make(place_industry(w.industries.id_at(i)), f, v);
            if (v.potential == 0 && v.carried_month == 0 && v.carried_last_month == 0 && v.waiting == 0) continue;
            flows.push_back(v);
            dest.push_back(to_dest(v));
        }
        std::sort(dest.begin(), dest.end(), by_potential);
        if (industry_dest != nullptr) industry_dest->push_back(std::move(dest));
    }
}

} // namespace wb
