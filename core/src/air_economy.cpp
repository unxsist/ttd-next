// Aircraft money and cargo (docs/mechanics/18-aircraft-and-airports.md 4.5): loading at a stand,
// payment on arrival, landing fees, running costs, airport upkeep.
//
// Until the shared Carrier exchange of every mode lands (Core 2), aircraft load and pay with
// the same rules as trains: the station's waiting cargo, the same payment and ratings.
#include "air_internal.h"
#include "sim_internal.h"

namespace wb {

namespace air_impl {}
using namespace air_impl;

namespace air_impl {

i64 age_q16(const World& w, const Aircraft& a) {
    return max_of<i64>(0, (static_cast<i64>(w.cal.year - a.built_year) << 16) + static_cast<i64>(w.cal.year_q16()) - static_cast<i64>(a.built_q16));
}

i32 life_permille(const World& w, const Aircraft& a, const VehicleType& vt) {
    return static_cast<i32>(min_of<i64>(4000, age_q16(w, a) * 1000 / (static_cast<i64>(max_of(vt.life_years, 1)) << 16)));
}

void book_income(World& w, Aircraft& a, u32 id, Station& st, u32 cargo, u32 units, i64 paid) {
    Company& co = w.companies[a.owner];
    st.cargo[cargo].delivered_month += units;
    co.money += paid;
    co.month.income += paid;
    co.total.income += paid;
    a.month.income += paid;
    a.income_total += paid;
    if (Line* line = w.lines.get(a.line)) {
        line->month.income += paid;
        line->carried_month[cargo] += units;
    }
    Event e;
    e.tick = w.tick;
    e.world = w.map.world;
    e.type = EventType::CargoDelivered;
    e.a = id;
    e.b = a.last_station;
    e.c = cargo;
    e.d = units;
    e.value = paid;
    e.mode = 3;
    w.events.push_back(e);
    cargo_deliver(w, st, cargo, units, PlaceRef());
}

} // namespace air_impl

// One loading step (a second) at a stand: set down what has arrived (paid at once), then take
// on what waits, up to the holds' capacity and the cargo's handling rate.
void aircraft_exchange(World& w, Aircraft& a, u32 id) {
    a.loaded_last_step = false;
    Station* st = w.stations.get(a.last_station);
    const VehicleType* vt = aircraft_type(w, a);
    if (st == nullptr || vt == nullptr || a.owner >= kMaxCompanies) return;
    const i16 holds[2] = {vt->cargo, vt->cargo2};
    const i32 caps[2] = {vt->capacity, vt->capacity2};
    for (int h = 0; h < 2; ++h) {
        if (holds[h] < 0 || holds[h] >= kMaxCargo || caps[h] <= 0) continue;
        const u8 c = static_cast<u8>(holds[h]);
        const CargoType& ct = w.content->cargo[c];
        StationCargo& sc = st->cargo[c];
        sc.active = true;
        sc.served_tick = w.tick;
        i64 budget = max_of(ct.handling, 1) * 2; // two doors
        u32 set_down = 0;
        i64 paid = 0;
        for (std::size_t k = 0; k < a.cargo.size() && budget > 0;) {
            CargoLoad& load = a.cargo[k];
            if (load.cargo != c || load.origin_station == a.last_station || !sc.accepted) {
                ++k;
                continue;
            }
            const i64 n = min_of<i64>(load.amount, budget);
            paid += cargo_payment(w, ct, n, load.origin_tile, st->ref_tile, w.tick - load.loaded_tick) * vt->fare_permille / 1000;
            set_down += static_cast<u32>(n);
            budget -= n;
            load.amount = static_cast<u16>(load.amount - n);
            a.loaded_last_step = true;
            if (load.amount == 0) a.cargo.erase(a.cargo.begin() + static_cast<std::ptrdiff_t>(k));
            else ++k;
        }
        if (set_down > 0) book_income(w, a, id, *st, c, set_down, paid);
        i64 aboard = 0;
        for (const CargoLoad& load : a.cargo)
            if (load.cargo == c) aboard += load.amount;
        const i64 take = min_of(min_of<i64>(budget, caps[h] - aboard), static_cast<i64>(sc.waiting));
        if (take > 0) {
            CargoLoad* into = nullptr;
            for (CargoLoad& load : a.cargo)
                if (load.cargo == c && load.origin_station == a.last_station) into = &load;
            if (into == nullptr) {
                CargoLoad fresh;
                fresh.vehicle = 0;
                fresh.cargo = c;
                fresh.origin_station = a.last_station;
                fresh.origin_tile = st->ref_tile;
                fresh.loaded_tick = w.tick;
                a.cargo.push_back(fresh);
                into = &a.cargo.back();
            }
            into->amount = static_cast<u16>(into->amount + take);
            if (w.demand_rule == kDemandDestinations) demand_remove_waiting(sc, static_cast<u32>(take)); // (until the shared carrier exchange: they board whatever their destination)
            sc.waiting -= static_cast<u32>(take);
            sc.loaded_month += static_cast<u32>(take);
            sc.last_speed_mm_s = vt->max_speed_mm_s;
            sc.last_age_permille = life_permille(w, a, *vt);
            a.loaded_last_step = true;
        }
    }
}

void aircraft_called_at(World& w, Aircraft& a, u32 id) {
    (void)id;
    Station* st = w.stations.get(a.airport);
    if (st == nullptr) return;
    if (Town* town = w.towns.get(st->town)) town->visited = true;
}

void aircraft_landing_fee(World& w, Aircraft& a, u32 id) {
    const VehicleType* vt = aircraft_type(w, a);
    if (vt == nullptr || a.owner >= kMaxCompanies) return;
    Company& co = w.companies[a.owner];
    if (co.unlimited) return;
    const TierRules* tr = w.tier_rules();
    const i64 fee = tr != nullptr ? scale_permille(vt->air.landing_fee, tr->running_permille) : vt->air.landing_fee;
    co.money -= fee;
    co.month.running += fee;
    co.total.running += fee;
    a.month.cost += fee;
    if (Line* line = w.lines.get(a.line)) line->month.cost += fee;
    world_event(w, EventType::AircraftLandingFee, id, a.dest, 0, 0, fee);
    w.events.back().mode = 3;
}

void air_close_month(World& w) {
    const TierRules* tr = w.tier_rules();
    for (u32 i = 0; i < w.aircraft.slot_count(); ++i) {
        if (!w.aircraft.alive_at(i)) continue;
        Aircraft& a = w.aircraft.at(i);
        const VehicleType* vt = aircraft_type(w, a);
        if (vt != nullptr && a.owner < kMaxCompanies && a.ever_left && !w.companies[a.owner].unlimited) {
            i64 year = vt->running_cost;
            const i32 past = life_permille(w, a, *vt) - 1000; // old aircraft cost more, as old trains do
            if (past > 0) year = year * (1000 + min_of<i64>(1000, 30 * (static_cast<i64>(past) * vt->life_years / 1000))) / 1000;
            const i64 cost = (tr != nullptr ? scale_permille(year, tr->running_permille) : year) / 12;
            Company& co = w.companies[a.owner];
            co.money -= cost;
            co.month.running += cost;
            co.total.running += cost;
            a.month.cost += cost;
            if (Line* line = w.lines.get(a.line)) line->month.cost += cost;
        }
        a.last_month = a.month;
        a.month = MoneyPair();
    }
    // Airport upkeep: 2 % of the layout's price a year.
    for (u32 k = 0; k < w.airports.slot_count(); ++k) {
        if (!w.airports.alive_at(k)) continue;
        const AirportState& ap = w.airports.at(k);
        if (ap.owner >= kMaxCompanies || ap.layout >= w.content->airports.size()) continue;
        Company& co = w.companies[ap.owner];
        if (co.unlimited) continue;
        const i64 year = static_cast<i64>(w.content->airports[ap.layout].price) * 2 / 100;
        const i64 due = (tr != nullptr ? scale_permille(year, tr->upkeep_permille) : year) / 12;
        co.money -= due;
        co.month.upkeep += due;
        co.total.upkeep += due;
    }
}

i64 aircraft_value(const World& w, const Aircraft& a) {
    const VehicleType* vt = aircraft_type(w, a);
    if (vt == nullptr) return 0;
    if (!a.ever_left) return a.price_paid;
    const i64 life = static_cast<i64>(max_of(vt->life_years, 1)) << 16;
    const i64 age = min_of(age_q16(w, a), life);
    return a.price_paid - (a.price_paid * 9 / 10) * age / life; // to a tenth over its design life
}

} // namespace wb
