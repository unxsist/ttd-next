// The region generator's driver (docs/core/api.md 23.1, docs/core/region.md).
#include "wb/region.h"

#include <chrono>
#include <cstdio>

#include "wb/balance.h"
#include "wb/command.h"

#include "region_internal.h"

namespace wb {

namespace region_impl {

namespace {
// The share of the whole run each stage takes (per mille, summing to 1000), for the progress bar.
constexpr u32 kRgStageShare[kRegionStages] = {80, 40, 60, 60, 120, 110, 330, 170, 30};
const char* const kRgStageName[kRegionStages] = {"The land", "Rivers", "The coast and the valleys", "Towns and villages", "Roads", "Streets and houses",
                                                 "Farms, fields and woods", "Industries", "Finishing"};
double rg_since(std::chrono::steady_clock::time_point t0) { return std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count(); }
} // namespace

void Gen::industries() {
    // Core 3's rules (forests by woods, mines in the hills, a refinery by water, works near their
    // suppliers): not in the places, on roads, water, farmyards or the coast's covers.
    const i32 inds = industries_place_start(*w, year, seed, [](const void* ctx, i32 x, i32 y) {
        const Gen& g = *static_cast<const Gen*>(ctx);
        return g.in_map(x, y) && (g.mark[g.ti(x, y)] & (kMarkWater | kMarkTown | kMarkRoad | kMarkFarm | kMarkKeep)) == 0;
    }, this, {});
    // Where an industry stands, no field boundary runs through it.
    Map& m = w->map;
    for (i32 y = 0; y < N; ++y)
        for (i32 x = 0; x < N; ++x) {
            const Tile& t = static_cast<const Map&>(m).tile(x, y);
            if (t.hedge != 0 && ((t.flags & kTileBlocked) != 0 || t.road != 0 || t.track != 0 || t.station != 0)) m.tile(x, y).hedge = 0;
        }
    char b[80];
    std::snprintf(b, sizeof b, "industries %d", inds);
    note(b);
}

void Gen::finish() {
    w->map.name = rg_place_name(seed * 31 + 5, gseed) + " Region";
    w->execute(cmd::set_calendar_pace(36000));
    w->execute(cmd::set_rules(1));
    w->execute(cmd::set_demand(kDemandDestinations));
    town_yards_settle(*w);
    Company& co = w->companies[0];
    co.active = true;
    co.name = w->map.name + " Transport";
    const TierRules* tier = w->tier_rules();
    co.money = tier != nullptr ? tier->start_money : balance::kStartMoney;
    co.unlimited = false;
    w->rebuild_derived();
}

} // namespace region_impl

const char* region_stage_name(u32 stage) { return stage < kRegionStages ? region_impl::kRgStageName[stage] : ""; }

bool generate_region(const RegionParams& p, ContentPtr content, World& out, RegionProgress* progress, std::string* err, RegionReport* report) {
    using namespace region_impl;
    if (p.size != 1024 && p.size != 2048 && p.size != 4096) {
        if (err != nullptr) *err = "the size must be 1024, 2048 or 4096 tiles";
        return false;
    }
    Gen g;
    g.N = p.size;
    g.year = clamp_of(p.year, 1850, 2050);
    g.seed = p.seed;
    g.hedge_share = clamp_of(p.hedge_share, 0, 100);
    g.gseed = rg_mix(p.seed * 0x2545F4914F6CDD1Dull + 0x9E3779B97F4A7C15ull);
    g.w = &out;
    g.prog = progress;
    g.rep = report;
    out = World();
    out.init(content, g.N, g.N, 10, p.seed);
    out.execute(cmd::set_calendar_date(g.year, 131));
    g.mark.assign(static_cast<std::size_t>(g.N) * static_cast<std::size_t>(g.N), 0);
    u32 base = 0;
    u32 st = 0;
    g.pbase = 0;
    g.pshare = kRgStageShare[0];
    auto t0 = std::chrono::steady_clock::now();
    const auto next = [&](const char* name) {
        if (report != nullptr) report->times.emplace_back(name, rg_since(t0));
        t0 = std::chrono::steady_clock::now();
        base += kRgStageShare[st];
        ++st;
        g.pbase = base;
        g.pshare = st < kRegionStages ? kRgStageShare[st] : 0;
        if (progress != nullptr) {
            progress->stage.store(st);
            progress->permille.store(base);
        }
        return !g.stop();
    };
    if (progress != nullptr) progress->stage.store(0);

    g.lay_out_land();
    g.shape_land();
    if (!next("land")) return false;
    g.lay_sea();
    g.find_rivers();
    if (!next("rivers found")) return false;
    g.carve_rivers();
    if (!next("rivers carved")) return false;
    g.choose_places();
    g.level_places();
    g.lay_sea(); // (the coast's corners again, after the places' levelling)
    g.settle_heights();
    g.write_land();
    if (!next("places, land written")) return false;
    g.road_network();
    if (!next("roads")) return false;
    g.build_places();
    if (!next("streets and houses")) return false;
    g.farms_and_fields();
    g.weirs();
    if (!next("farms, fields, woods")) return false;
    g.industries();
    if (!next("industries")) return false;
    g.finish();
    next("finish");
    int bad_x = 0, bad_y = 0;
    if (!out.map.heights_valid(&bad_x, &bad_y)) {
        if (err != nullptr) *err = "heights break the slope rule at corner (" + std::to_string(bad_x) + ", " + std::to_string(bad_y) + ")";
        return false;
    }
    if (report != nullptr)
        for (const Place& pl : g.places) {
            RegionPlace rp;
            rp.x = pl.x;
            rp.y = pl.y;
            rp.rank = pl.rank;
            rp.kind = pl.kind;
            rp.town = pl.town;
            rp.name = pl.name;
            report->places.push_back(rp);
        }
    return true;
}

} // namespace wb
