// Industries through time: service, closing and opening (docs/mechanics/09-industries.md 7.4 to
// 7.6). Once an economy month, after the month's books close: each primary output's level follows
// the share of it carried over the last three months; an industry that has failed long enough is
// given notice and then closes; and one industry may open where the map is short of its type.
#include "sim_internal.h"

#include "wb/balance.h"
#include "wb/rng.h"
#include "wb/water.h"

#include <algorithm>
#include <vector>

namespace wb {

namespace industries_impl {

// The tier's rules, or Medium's when the game has none.
struct IndRules {
    i32 unserved = 10, dropped = 30, warn_years = 5;
    bool keep_last = true;
};
IndRules ind_rules(const World& w) {
    IndRules r;
    if (const TierRules* t = w.tier_rules(); t != nullptr) {
        r.unserved = t->ind_decline_unserved;
        r.dropped = t->ind_decline_dropped;
        r.warn_years = t->ind_warn_years;
        r.keep_last = t->ind_keep_last;
    }
    return r;
}

i32 base_of(const IndustryType& it, int cargo) {
    for (const CargoAmount& p : it.produce)
        if (p.cargo == cargo) return p.amount;
    return 0;
}

// The share (per mille) of a cargo carried over the last three months, -1 when nothing was made.
i32 share3(const IndustryCargo& ic) {
    u64 p = 0, t = 0;
    for (int k = 0; k < 3; ++k) {
        p += ic.prod3[k];
        t += ic.trans3[k];
    }
    return p == 0 ? -1 : static_cast<i32>(t * 1000 / p);
}

// Does some standing industry or town take this cargo (so the last maker of it is kept)?
bool cargo_wanted(const World& w, int cargo, u32 except) {
    for (u32 i = 0; i < w.industries.slot_count(); ++i) {
        if (!w.industries.alive_at(i) || i == except) continue;
        for (const i16 c : w.content->industries[w.industries.at(i).type].accepts)
            if (c == cargo) return true;
    }
    for (const ObjectType& ot : w.content->objects)
        if (ot.accepts_points(cargo) > 0 && ot.built_in(w.cal.year)) return true;
    return false;
}

u32 alive_of_type(const World& w, u16 type) { // (working: a derelict one does not count)
    u32 n = 0;
    for (u32 i = 0; i < w.industries.slot_count(); ++i) n += w.industries.alive_at(i) && w.industries.at(i).type == type && w.industries.at(i).state != kIndustryClosed ? 1u : 0u;
    return n;
}

bool open_in(const IndustryType& it, i32 year) { return (it.year_from == 0 || year >= it.year_from) && (it.year_to == 0 || year <= it.year_to); }

// The industry closes: it stands derelict, making and taking nothing, until its yard is cleared.
void shut_industry(World& w, u32 slot) {
    Industry& ind = w.industries.at(slot);
    ind.state = kIndustryClosed;
    ind.closes_month = static_cast<i32>(w.economy_month()); // (now: when it closed)
    world_event(w, EventType::IndustryClosed, w.industries.id_at(slot), 0, ind.type);
    for (u32 s = 0; s < w.stations.slot_count(); ++s)
        if (w.stations.alive_at(s)) station_update_acceptance(w, s);
    ++w.meta_revision;
}

// The derelict yard is cleared: its tiles free again, stations keep what waits.
void close_industry(World& w, u32 slot) {
    const Industry ind = w.industries.at(slot);
    const IndustryType& it = w.content->industries[ind.type];
    const u32 id = w.industries.id_at(slot);
    for (i32 y = ind.y; y < ind.y + it.fp_h; ++y)
        for (i32 x = ind.x; x < ind.x + it.fp_w; ++x)
            if (w.map.has_tile(x, y)) {
                Tile& t = w.map.tile(x, y);
                t.flags = static_cast<u8>(t.flags & ~kTileBlocked);
            }
    w.industries.destroy(id);
    world_event(w, EventType::LandChanged, 0, 0);
    for (u32 s = 0; s < w.stations.slot_count(); ++s)
        if (w.stations.alive_at(s)) station_update_acceptance(w, s);
    ++w.land_revision;
    ++w.meta_revision;
}

// One industry's monthly review: its levels, then whether it is failing.
void review(World& w, u32 slot, const IndRules& rules) {
    Industry& ind = w.industries.at(slot);
    if (ind.state == kIndustryClosed) { // derelict: cleared after a while
        if (static_cast<i32>(w.economy_month()) - ind.closes_month >= kIndustryDerelictMonths) close_industry(w, slot);
        return;
    }
    const IndustryType& it = w.content->industries[ind.type];
    const i32 month = static_cast<i32>(w.economy_month());
    const int k3 = month % 3;
    bool failing = false;
    if (it.kind == IndustryKind::Primary) {
        failing = true; // every output at its floor and almost none of it carried
        for (const CargoAmount& out : it.produce) {
            if (out.cargo < 0 || out.cargo >= kMaxCargo) continue;
            IndustryCargo& ic = ind.cargo[out.cargo];
            if (ic.level <= 0) ic.level = out.amount;
            ic.prod3[k3] = ic.produced_last;
            ic.trans3[k3] = ic.transported_last;
            const i32 share = share3(ic);
            if (share >= 600) ic.good_month = month;
            const i32 base = out.amount;
            i32 change = 0;
            u8 cause = kChangeNone;
            if (share >= 800) {
                change = max_of(1, base * 50 / 1000);
                cause = kChangeWellServed;
            } else if (share >= 600) {
                change = max_of(1, base * 20 / 1000);
                cause = kChangeServed;
            } else if (share < 300) {
                const bool dropped = month - ic.good_month <= 12;
                const i32 rate = dropped ? rules.dropped : rules.unserved;
                if (rate > 0) change = -max_of(1, base * rate / 1000);
                cause = dropped ? kChangeDropped : kChangeUnserved;
            }
            const i32 before = ic.level;
            ic.level = clamp_of(ic.level + change, max_of(1, base / 2), 4 * base);
            if (ic.level != before) ind.last_change = cause;
            const i32 quarter = max_of(1, base / 4);
            if (ic.level / quarter != before / quarter)
                world_event(w, EventType::IndustryChanged, w.industries.id_at(slot), static_cast<u32>(out.cargo), static_cast<u32>(ic.level), cause);
            failing = failing && ic.level <= max_of(1, base / 2) && share < 100;
        }
    } else if (it.kind == IndustryKind::Processing) {
        u32 made = 0;
        for (const CargoAmount& out : it.outputs)
            if (out.cargo >= 0 && out.cargo < kMaxCargo) made += ind.cargo[out.cargo].produced_last;
        failing = made == 0; // a year of these in a row (below) before notice
    }
    // Closing: past its type's years (two years' notice on every tier), or failing long enough.
    const u32 id = w.industries.id_at(slot);
    const bool obsolete = it.year_to != 0 && w.cal.year > it.year_to;
    if (ind.state == kIndustryOpen) {
        ind.failing_months = static_cast<u16>(failing ? min_of(ind.failing_months + 1, 60000) : 0);
        const i32 need = it.kind == IndustryKind::Processing ? max_of(12, rules.warn_years * 12) : rules.warn_years * 12;
        bool notice = obsolete;
        if (!notice && it.kind != IndustryKind::Consumer && rules.warn_years > 0 && ind.failing_months >= need) {
            notice = true;
            if (rules.keep_last && alive_of_type(w, ind.type) <= 1) { // the last of its kind, whose cargo is wanted, stays
                bool wanted = false;
                for (const CargoAmount& out : it.kind == IndustryKind::Primary ? it.produce : it.outputs) wanted = wanted || cargo_wanted(w, out.cargo, slot);
                notice = !wanted;
            }
        }
        if (notice) {
            ind.state = kIndustryClosing;
            ind.closes_month = month + (obsolete ? 24 : 12);
            ind.ok_months = 0;
            world_event(w, EventType::IndustryClosing, id, static_cast<u32>(ind.closes_month));
        }
    } else if (ind.state == kIndustryClosing) {
        ind.ok_months = static_cast<u16>(failing ? 0 : ind.ok_months + 1);
        if (!obsolete && ind.ok_months >= 3) { // saved: the notice is withdrawn
            ind.state = kIndustryOpen;
            ind.failing_months = 0;
            world_event(w, EventType::IndustryClosing, id, 0);
        } else if (month >= ind.closes_month) {
            // The last of its kind, whose cargo is still wanted, is kept after all (below Hard).
            bool keep = false;
            if (!obsolete && rules.keep_last && alive_of_type(w, ind.type) <= 1)
                for (const CargoAmount& out : it.kind == IndustryKind::Primary ? it.produce : it.outputs) keep = keep || cargo_wanted(w, out.cargo, slot);
            if (keep) {
                ind.state = kIndustryOpen;
                ind.failing_months = 0;
                world_event(w, EventType::IndustryClosing, id, 0);
            } else {
                shut_industry(w, slot);
            }
        }
    }
}

// Is (x, y) a site the type's placement rule allows (docs/mechanics/09-industries.md 7.6)? Only the
// rule: the footprint itself (land, flat enough, free) is PlaceIndustry's.
bool site_ok(const World& w, const IndustryType& it, i32 x0, i32 y0, bool dry_ok = false) {
    const Map& m = w.map;
    if (x0 < 2 || y0 < 2 || x0 + it.fp_w + 2 >= m.width() || y0 + it.fp_h + 2 >= m.height()) return false;
    const i32 cx = x0 + it.fp_w / 2;
    const i32 cy = y0 + it.fp_h / 2;
    if (it.town_min >= 0) {
        i32 best = 1 << 30;
        for (u32 i = 0; i < w.towns.slot_count(); ++i)
            if (w.towns.alive_at(i)) best = min_of(best, max_of(abs_of(w.towns.at(i).cx - cx), abs_of(w.towns.at(i).cy - cy)));
        if (best < it.town_min || best > it.town_max) return false;
    }
    if (it.apart >= 0)
        for (u32 i = 0; i < w.industries.slot_count(); ++i) {
            if (!w.industries.alive_at(i)) continue;
            const Industry& o = w.industries.at(i);
            if (&w.content->industries[o.type] == &it && max_of(abs_of(o.x - x0), abs_of(o.y - y0)) < it.apart) return false;
        }
    if (it.supply_min >= 0) // a works near what feeds it: a maker of its first input this far off, of the others twice as far at most
        for (std::size_t n = 0; n < it.inputs.size(); ++n) {
            const CargoAmount& in = it.inputs[n];
            const i32 lo = n == 0 ? it.supply_min : 0;
            const i32 hi = n == 0 ? it.supply_max : 2 * it.supply_max;
            bool fed = false;
            for (u32 i = 0; i < w.industries.slot_count() && !fed; ++i) {
                if (!w.industries.alive_at(i)) continue;
                const Industry& o = w.industries.at(i);
                const IndustryType& ot = w.content->industries[o.type];
                bool makes = false;
                for (const CargoAmount& p : ot.produce) makes = makes || p.cargo == in.cargo;
                for (const CargoAmount& p : ot.outputs) makes = makes || p.cargo == in.cargo;
                const i32 d = max_of(abs_of(o.x + ot.fp_w / 2 - cx), abs_of(o.y + ot.fp_h / 2 - cy));
                fed = makes && d >= lo && d <= hi;
            }
            if (!fed) return false;
        }
    if (it.near_water >= 0 && !dry_ok) {
        bool wet = false;
        for (i32 y = y0 - it.near_water; y < y0 + it.fp_h + it.near_water && !wet; ++y)
            for (i32 x = x0 - it.near_water; x < x0 + it.fp_w + it.near_water && !wet; ++x)
                wet = m.has_tile(x, y) && water_class(m, x, y) >= kWaterRiver; // a river's channel or the sea (core 4), not a pond or canal
        if (!wet) return false;
    }
    if (it.hills) { // above the lowest land within 16 tiles by 3 m or more
        i32 low = kMaxHeight;
        for (i32 y = cy - 16; y <= cy + 16; y += 2)
            for (i32 x = cx - 16; x <= cx + 16; x += 2)
                if (m.has_tile(x, y)) low = min_of(low, m.tile_low(x, y));
        if (m.tile_low(cx, cy) < low + 3) return false;
    }
    if (it.woods >= 0) { // trees about (scattered forest or tree objects)
        i32 trees = 0;
        for (i32 y = cy - 6; y <= cy + 6; ++y)
            for (i32 x = cx - 6; x <= cx + 6; ++x)
                if (m.has_tile(x, y) && (m.tile(x, y).forest_density > 0 || m.tile(x, y).ground == static_cast<u8>(Ground::ForestFloor))) ++trees;
        if (trees < it.woods) return false;
    }
    return true;
}

// Once a month, now and then (kIndustryOpenChance): of the types furthest below their targets, the
// first that finds a site keeping its rule in 40 keyed tries opens one (up to three types tried).
void open_one(World& w) {
    const Map& m = w.map;
    const u32 month = w.economy_month();
    if (hash3(static_cast<u32>(w.seed), month, 0x1D57u) % 1000u >= static_cast<u32>(balance::kIndustryOpenChance)) return;
    const i64 area = static_cast<i64>(m.width()) * m.height();
    struct Want {
        i64 num, den;
        u32 type;
    };
    std::vector<Want> wants;
    for (std::size_t t = 0; t < w.content->industries.size(); ++t) {
        const IndustryType& it = w.content->industries[t];
        if (it.density <= 0 || !open_in(it, w.cal.year)) continue;
        const i64 target = max_of<i64>(1, it.density * area / 1000000);
        const i64 have = alive_of_type(w, static_cast<u16>(t));
        if (have < target) wants.push_back(Want{target - have, target, static_cast<u32>(t)});
    }
    std::sort(wants.begin(), wants.end(), [](const Want& a, const Want& b) {
        if (a.num * b.den != b.num * a.den) return a.num * b.den > b.num * a.den; // the furthest below its target first
        return a.type < b.type;
    });
    for (std::size_t n = 0; n < wants.size() && n < 3; ++n) {
        const IndustryType& it = w.content->industries[wants[n].type];
        for (u32 k = 0; k < 40; ++k) {
            const u32 h = hash3(static_cast<u32>(w.seed), month, 0x51E0u + 64u * static_cast<u32>(n) + k);
            const i32 x = 2 + static_cast<i32>(h % static_cast<u32>(max_of(1, m.width() - 4 - it.fp_w)));
            const i32 y = 2 + static_cast<i32>((h >> 16) % static_cast<u32>(max_of(1, m.height() - 4 - it.fp_h)));
            if (!site_ok(w, it, x, y)) continue;
            const Plan p = build_command(w, cmd::place_industry(static_cast<i32>(wants[n].type), x, y), true);
            if (!p.ok()) continue;
            if (Industry* ind = w.industries.get(p.id); ind != nullptr) ind->opened_month = static_cast<i32>(month);
            world_event(w, EventType::IndustryOpened, p.id, 0);
            return;
        }
    }
}

} // namespace industries_impl

void industries_month(World& w) {
    using namespace industries_impl;
    if (w.content == nullptr) return;
    const IndRules rules = ind_rules(w);
    for (u32 s = 0; s < w.industries.slot_count(); ++s)
        if (w.industries.alive_at(s)) review(w, s, rules);
    open_one(w);
}

bool industry_site_ok(const World& w, u16 type, i32 x, i32 y) {
    if (w.content == nullptr || type >= w.content->industries.size()) return false;
    return industries_impl::site_ok(w, w.content->industries[type], x, y);
}

i32 industries_place_start(World& w, i32 year, u64 seed, TileFree free, const void* ctx, const std::vector<std::string>& skip) {
    const Map& m = w.map;
    const i32 N = m.width();
    const i64 area = static_cast<i64>(m.width()) * m.height();
    i32 placed_all = 0;
    for (std::size_t t = 0; t < w.content->industries.size(); ++t) {
        const IndustryType& it = w.content->industries[t];
        if (std::find(skip.begin(), skip.end(), it.id) != skip.end()) continue;
        if (it.density <= 0 || (it.year_from != 0 && year < it.year_from) || (it.year_to != 0 && year > it.year_to)) continue;
        const i64 target = max_of<i64>(1, it.density * area / 1000000);
        // A works is looked for round the makers of its first input (the supply rule's band).
        std::vector<std::pair<i32, i32>> feeders;
        if (it.supply_min >= 0 && !it.inputs.empty())
            for (u32 i = 0; i < w.industries.slot_count(); ++i) {
                if (!w.industries.alive_at(i)) continue;
                const Industry& o = w.industries.at(i);
                const IndustryType& ot = w.content->industries[o.type];
                bool makes = false;
                for (const CargoAmount& p : ot.produce) makes = makes || p.cargo == it.inputs.front().cargo;
                for (const CargoAmount& p : ot.outputs) makes = makes || p.cargo == it.inputs.front().cargo;
                if (makes) feeders.push_back({o.x + ot.fp_w / 2, o.y + ot.fp_h / 2});
            }
        if (it.supply_min >= 0 && feeders.empty()) continue; // nothing to feed it
        i64 placed = 0;
        for (u32 k = 0; k < 12000 && placed < target; ++k) {
            const bool dry_ok = k >= 6000; // (water is a preference: the second half of the tries go without it)
            const u32 h = hash3(static_cast<u32>(seed), static_cast<u32>(t) * 7919u + 17u, k);
            i32 x = 4 + static_cast<i32>(h % static_cast<u32>(max_of(1, N - 8 - it.fp_w)));
            i32 y = 4 + static_cast<i32>((h >> 16) % static_cast<u32>(max_of(1, m.height() - 8 - it.fp_h)));
            if (!feeders.empty()) {
                const auto& f = feeders[h % static_cast<u32>(feeders.size())];
                const i32 span = 2 * it.supply_max + 1;
                x = f.first - it.supply_max + static_cast<i32>((h >> 4) % static_cast<u32>(span)) - it.fp_w / 2;
                y = f.second - it.supply_max + static_cast<i32>((h >> 18) % static_cast<u32>(span)) - it.fp_h / 2;
                if (x < 4 || y < 4 || x > N - 8 - it.fp_w || y > m.height() - 8 - it.fp_h) continue;
            }
            bool ok = true;
            for (i32 yy = y - 1; yy <= y + it.fp_h && ok; ++yy)
                for (i32 xx = x - 1; xx <= x + it.fp_w && ok; ++xx) ok = m.has_tile(xx, yy) && (free == nullptr || free(ctx, xx, yy));
            if (!ok || !industries_impl::site_ok(w, it, x, y, dry_ok)) continue;
            if (!w.execute(cmd::place_industry(static_cast<i32>(t), x, y)).ok()) continue;
            ++placed;
            ++placed_all;
        }
    }
    return placed_all;
}

i32 industry_share3(const IndustryCargo& ic) { return industries_impl::share3(ic); }

u8 industry_why(const World& w, const Industry& ind, i32& cargo) {
    const IndustryType& it = w.content->industries[ind.type];
    cargo = -1;
    if (ind.state == kIndustryClosing || ind.state == kIndustryClosed) {
        const std::vector<CargoAmount>& outs = it.kind == IndustryKind::Primary ? it.produce : it.outputs;
        if (!outs.empty()) cargo = outs.front().cargo;
        return kWhyIndClosing;
    }
    if (it.kind == IndustryKind::Consumer) {
        if (!it.accepts.empty()) cargo = it.accepts.front();
        return kWhyIndConsumer;
    }
    if (it.kind == IndustryKind::Primary) {
        u8 why = kWhyIndSteady;
        for (const CargoAmount& out : it.produce) { // the worst of its outputs
            if (out.cargo < 0 || out.cargo >= kMaxCargo) continue;
            const IndustryCargo& ic = ind.cargo[out.cargo];
            const i32 share = industries_impl::share3(ic);
            u8 now = kWhyIndSteady;
            if (share <= 0 && ic.good_month < 0) now = kWhyIndUnserved;
            else if (share >= 600) now = kWhyIndRising;
            else if (share < 300) now = static_cast<i32>(w.economy_month()) - ic.good_month <= 12 ? kWhyIndFallingDropped : kWhyIndFallingUnserved;
            const auto rank = [](u8 x) { return x == kWhyIndUnserved ? 4 : (x == kWhyIndFallingDropped ? 3 : (x == kWhyIndFallingUnserved ? 2 : (x == kWhyIndSteady ? 1 : 0))); };
            if (cargo < 0 || rank(now) > rank(why)) {
                why = now;
                cargo = out.cargo;
            }
        }
        return why;
    }
    // A works: idle, short of one input, or working flat out.
    bool any = false, all = true;
    i32 short_of = -1;
    for (const CargoAmount& in : it.inputs) {
        if (in.cargo < 0 || in.cargo >= kMaxCargo) continue;
        const bool has = ind.cargo[in.cargo].stock >= static_cast<u32>(in.amount);
        any = any || ind.cargo[in.cargo].stock > 0 || ind.cargo[in.cargo].received_last > 0;
        all = all && has;
        if (!has && short_of < 0) short_of = in.cargo;
    }
    if (!any) {
        cargo = it.inputs.empty() ? -1 : it.inputs.front().cargo;
        return kWhyIndIdleWorks;
    }
    if (!all) {
        cargo = short_of;
        return kWhyIndWaitingForInput;
    }
    for (const CargoAmount& in : it.inputs)
        if (in.cargo >= 0 && in.cargo < kMaxCargo && ind.cargo[in.cargo].stock > static_cast<u32>(in.amount) * static_cast<u32>(max_of(1, it.capacity))) {
            cargo = in.cargo;
            return kWhyIndAtCapacity;
        }
    return kWhyIndSteady;
}

i32 industry_level_of(const Industry& ind, const IndustryType& it, int cargo) {
    if (cargo < 0 || cargo >= kMaxCargo) return 0;
    if (ind.cargo[cargo].level > 0) return ind.cargo[cargo].level;
    return industries_impl::base_of(it, cargo);
}

} // namespace wb
