// Aircraft money and cargo (docs/mechanics/18-aircraft-and-airports.md 4.5): loading at a stand,
// payment on arrival, landing fees, running costs, airport upkeep.
//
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

} // namespace air_impl

// One loading step (a second) at a stand: the shared rules of every mode (docs/core/api.md 20.1),
// with the aircraft's second hold (mail).
void aircraft_exchange(World& w, Aircraft& a, u32 id) {
    a.vehicles.assign(1, a.type);
    carrier_exchange(w, a, id, kModeAir, a.next_stop);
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
    world_event(w, EventType::AircraftLandingFee, id, a.dest, 0, 0, fee, kModeAir);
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
