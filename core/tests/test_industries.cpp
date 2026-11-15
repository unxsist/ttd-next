// Industries through time (docs/mechanics/09-industries.md 7): the cargo web's content, service
// raising and lowering a level, closing with notice, industries opening, two-input works.
#include "test_util.h"
#include "wb/api.h"
#include "wb/balance.h"

using namespace wb;

namespace {

// A plain 128 x 128 map at level 4 with a company, on a tier.
void plain_map(World& w, const ContentPtr& content, const char* tier) {
    w.init(content, 128, 128, 4, 7);
    w.tier = static_cast<u8>(content->find_tier(tier));
    w.companies[0].active = true;
    w.companies[0].money = 10000000;
    w.companies[0].unlimited = true;
}

u32 place(World& w, const char* type, i32 x, i32 y) {
    return WB_MUST(w, cmd::place_industry(w.content->find_industry(type), x, y)).id;
}

// A month's books for an industry: `carried` per mille of what it made was taken.
void books(World& w, u32 id, int cargo, i32 carried_permille) {
    Industry* ind = w.industries.get(id);
    if (ind == nullptr) return;
    IndustryCargo& ic = ind->cargo[cargo];
    const i32 made = industry_level_of(*ind, w.content->industries[ind->type], cargo);
    ic.produced_last = static_cast<u32>(made);
    ic.transported_last = static_cast<u32>(made * carried_permille / 1000);
}
void next_month(World& w) {
    w.tick += static_cast<u32>(balance::kMonthTicks);
    industries_month(w);
}
// One economy month in which `carried` per mille of the industry's cargo was taken.
void month(World& w, u32 id, int cargo, i32 carried_permille) {
    books(w, id, cargo, carried_permille);
    next_month(w);
}
void month2(World& w, u32 a, i32 pa, u32 b, i32 pb, int cargo) {
    books(w, a, cargo, pa);
    books(w, b, cargo, pb);
    next_month(w);
}

} // namespace

WB_TEST(the_cargo_web_is_in_the_content) {
    const ContentPtr content = wbt::game_content();
    for (const char* id : {"passengers", "mail", "coal", "grain", "flour", "wood", "planks", "pulp", "paper", "iron_ore", "steel", "goods", "oil", "fuel"})
        WB_EXPECT(content->find_cargo(id) >= 0);
    WB_EXPECT(content->cargo.size() <= static_cast<std::size_t>(kMaxCargo));
    WB_EXPECT_EQ(content->cargo[static_cast<std::size_t>(content->find_cargo("oil"))].cls, kCargoLiquid);
    WB_EXPECT_EQ(content->cargo[static_cast<std::size_t>(content->find_cargo("wood"))].cls, kCargoTimber);
    // The chains: every input some industry takes is made by another; every product has a taker.
    for (const IndustryType& it : content->industries)
        for (const CargoAmount& in : it.inputs) {
            bool made = false;
            for (const IndustryType& o : content->industries) {
                for (const CargoAmount& p : o.produce) made = made || p.cargo == in.cargo;
                for (const CargoAmount& p : o.outputs) made = made || p.cargo == in.cargo;
            }
            WB_EXPECT(made);
        }
    for (const char* product : {"planks", "paper", "goods", "fuel", "steel", "pulp"}) {
        const int c = content->find_cargo(product);
        bool taken = false;
        for (const IndustryType& it : content->industries)
            for (const i16 a : it.accepts) taken = taken || a == c;
        for (const ObjectType& ot : content->objects) taken = taken || ot.accepts_points(c) > 0;
        if (!taken) std::printf("  nobody takes %s\n", product);
        WB_EXPECT(taken);
    }
    // Era curves and looks: a colliery in 2000 makes half its 1960s output; a sawmill looks modern from 1975.
    const IndustryType& col = content->industries[static_cast<std::size_t>(content->find_industry("colliery"))];
    WB_EXPECT(industry_era_permille(col, 1920) == 1300 && industry_era_permille(col, 2000) == 500);
    const IndustryType& saw = content->industries[static_cast<std::size_t>(content->find_industry("sawmill"))];
    WB_EXPECT(industry_asset(saw, 1950) == "industry_sawmill_1890_a" && industry_asset(saw, 1975) == "industry_sawmill_1975_a");
}

// Served well, a colliery grows a twentieth of its base a month to four times its base; neglected
// on Medium it sinks to half, and on Cozy it never falls.
WB_TEST(industries_grow_when_served_and_sink_when_neglected) {
    const ContentPtr content = wbt::game_content();
    World w;
    plain_map(w, content, "medium");
    const int coal = content->find_cargo("coal");
    const u32 a = place(w, "colliery", 10, 10);
    const u32 b = place(w, "colliery", 60, 60);
    place(w, "power_station", 100, 100);
    for (int m = 0; m < 3; ++m) month2(w, a, 1000, b, 0, coal);
    const i32 a3 = w.industries.get(a)->cargo[coal].level;
    std::printf("  after three months: served %d t, unserved %d t\n", a3, w.industries.get(b)->cargo[coal].level);
    WB_EXPECT_EQ(a3, 120 + 3 * 6);
    for (int m = 0; m < 80; ++m) month2(w, a, 1000, b, 0, coal);
    WB_EXPECT_EQ(w.industries.get(a)->cargo[coal].level, 480); // four times its base, no more
    WB_EXPECT(w.industries.get(b) == nullptr || w.industries.get(b)->cargo[coal].level == 60); // half its base (or gone)
    // Cozy: neglect never lowers it.
    World cozy;
    plain_map(cozy, content, "cozy");
    const u32 c = place(cozy, "colliery", 10, 10);
    for (int m = 0; m < 30; ++m) month(cozy, c, coal, 0);
    WB_EXPECT_EQ(cozy.industries.get(c)->cargo[coal].level, 120);
    // What its window says: the served one grows, the neglected one runs down.
    i32 wc = -1;
    WB_EXPECT_EQ(industry_why(w, *w.industries.get(a), wc), kWhyIndRising);
    WB_EXPECT_EQ(wc, coal);
    if (w.industries.get(b) != nullptr) {
        const u8 why = industry_why(w, *w.industries.get(b), wc);
        WB_EXPECT(why == kWhyIndFallingUnserved || why == kWhyIndUnserved || why == kWhyIndClosing);
    }
}

// A neglected industry on Medium is given a year's notice after five years at its floor, then
// closes; carrying from it again in that year saves it. The last of its kind stays.
WB_TEST(neglected_industries_close_with_notice) {
    const ContentPtr content = wbt::game_content();
    World w;
    plain_map(w, content, "medium");
    const int coal = content->find_cargo("coal");
    const u32 a = place(w, "colliery", 10, 10);
    const u32 b = place(w, "colliery", 60, 60);
    place(w, "power_station", 100, 100);
    int notice_month = -1, closed_month = -1;
    for (int m = 0; m < 150 && closed_month < 0; ++m) {
        month2(w, a, 0, b, 0, coal);
        for (const Event& e : w.events) {
            if (e.type == EventType::IndustryClosing && e.b != 0 && notice_month < 0) notice_month = m;
            if (e.type == EventType::IndustryClosed) closed_month = m;
        }
        w.events.clear();
    }
    std::printf("  notice after %d months, closed after %d\n", notice_month, closed_month);
    WB_EXPECT(notice_month > 60 && notice_month < 130);
    WB_EXPECT(closed_month == notice_month + 12);
    // One of the two closed: it stands derelict (making nothing) for five years, then its yard is cleared.
    const bool a_alive = w.industries.get(a) != nullptr && w.industries.get(a)->state != kIndustryClosed;
    const bool b_alive = w.industries.get(b) != nullptr && w.industries.get(b)->state != kIndustryClosed;
    const u32 shut = a_alive ? b : a;
    WB_EXPECT(w.industries.get(shut) != nullptr && w.industries.get(shut)->state == kIndustryClosed);
    for (int m = 0; m < kIndustryDerelictMonths - 1; ++m) next_month(w);
    WB_EXPECT(w.industries.get(shut) != nullptr);
    next_month(w);
    next_month(w);
    WB_EXPECT(w.industries.get(shut) == nullptr);
    WB_EXPECT(a_alive != b_alive);
    const u32 last = a_alive ? a : b;
    for (int m = 0; m < 120; ++m) month(w, last, coal, 0);
    WB_EXPECT(w.industries.get(last) != nullptr);
    // Saved: a closing industry carried from again for three months is open once more.
    World s;
    plain_map(s, content, "medium");
    const u32 x = place(s, "colliery", 10, 10);
    place(s, "colliery", 60, 60);
    place(s, "power_station", 100, 100);
    for (int m = 0; m < 200 && s.industries.get(x)->state != kIndustryClosing; ++m) month(s, x, coal, 0);
    WB_EXPECT_EQ(s.industries.get(x)->state, kIndustryClosing);
    for (int m = 0; m < 4; ++m) month(s, x, coal, 1000);
    WB_EXPECT(s.industries.get(x) != nullptr && s.industries.get(x)->state == kIndustryOpen);
}

// Where the map is short of a type, one opens over the years at a site that keeps its rule.
WB_TEST(industries_open_over_time) {
    const ContentPtr content = wbt::game_content();
    World w;
    plain_map(w, content, "medium");
    w.cal.year = 1950;
    WB_MUST(w, cmd::create_town(64, 64, "Testbury"));
    int opened = 0;
    std::vector<std::string> kinds;
    for (int m = 0; m < 240; ++m) {
        w.tick += static_cast<u32>(balance::kMonthTicks);
        industries_month(w);
        for (const Event& e : w.events)
            if (e.type == EventType::IndustryOpened) {
                ++opened;
                const Industry* ind = w.industries.get(e.a);
                WB_EXPECT(ind != nullptr);
                if (ind == nullptr) continue;
                kinds.push_back(content->industries[ind->type].id);
                WB_EXPECT(industry_site_ok(w, ind->type, ind->x, ind->y) || content->industries[ind->type].apart >= 0); // (its own rule, it standing there)
            }
        w.events.clear();
    }
    std::printf("  in twenty years %d opened:", opened);
    for (const std::string& k : kinds) std::printf(" %s", k.c_str());
    std::printf("\n");
    WB_EXPECT(opened >= 3);
    // None of a type outside its years: no fuel depot before 1920.
    World early;
    plain_map(early, content, "medium");
    early.cal.year = 1900;
    WB_MUST(early, cmd::create_town(64, 64, "Oldbury"));
    for (int m = 0; m < 240; ++m) {
        early.tick += static_cast<u32>(balance::kMonthTicks);
        industries_month(early);
    }
    for (u32 i = 0; i < early.industries.slot_count(); ++i)
        if (early.industries.alive_at(i)) WB_EXPECT(content->industries[early.industries.at(i).type].id != "fuel_depot");
}

// A steel mill needs ore and coal both; a sawmill makes planks and pulp from one run.
WB_TEST(works_with_two_inputs_and_two_outputs) {
    const ContentPtr content = wbt::game_content();
    World w;
    plain_map(w, content, "medium");
    w.cal.year = 1950;
    const int ore = content->find_cargo("iron_ore");
    const int coal = content->find_cargo("coal");
    const int steel = content->find_cargo("steel");
    const u32 mill = place(w, "steel_mill", 20, 20);
    w.industries.get(mill)->cargo[ore].stock = 100;
    for (u32 t = 0; t < static_cast<u32>(balance::kMonthTicks); ++t) w.step();
    WB_EXPECT_EQ(w.industries.get(mill)->cargo[steel].produced_month + w.industries.get(mill)->cargo[steel].produced_last, 0u);
    w.industries.get(mill)->cargo[coal].stock = 50;
    for (u32 t = 0; t < static_cast<u32>(balance::kMonthTicks); ++t) w.step();
    const Industry& m = *w.industries.get(mill);
    std::printf("  steel made %u t; ore left %u t, coal left %u t\n", m.cargo[steel].produced_month + m.cargo[steel].produced_last, m.cargo[ore].stock, m.cargo[coal].stock);
    WB_EXPECT_EQ(m.cargo[steel].produced_month + m.cargo[steel].produced_last, 80u);
    WB_EXPECT(m.cargo[ore].stock == 0 && m.cargo[coal].stock == 0);
    const int wood = content->find_cargo("wood");
    const u32 saw = place(w, "sawmill", 60, 20);
    w.industries.get(saw)->cargo[wood].stock = 50;
    for (u32 t = 0; t < static_cast<u32>(balance::kMonthTicks); ++t) w.step();
    const Industry& s = *w.industries.get(saw);
    const u32 planks = s.cargo[content->find_cargo("planks")].produced_month + s.cargo[content->find_cargo("planks")].produced_last;
    const u32 pulp = s.cargo[content->find_cargo("pulp")].produced_month + s.cargo[content->find_cargo("pulp")].produced_last;
    WB_EXPECT(planks == 30 && pulp == 15);
}

// Spec 06 4.4: two stations at one colliery share its coal by rating (the better-rated one no longer takes all),
// and between them carry the best rating's share.
WB_TEST(two_stations_share_an_industrys_output_by_rating) {
    World w;
    const ContentPtr content = wbt::game_content();
    plain_map(w, content, "cozy");
    w.companies[0].unlimited = false;
    const u32 col = place(w, "colliery", 60, 60);
    const u32 a = WB_MUST(w, cmd::build_platform(56, 57, kAxisEW, 6, 4)).id;
    const u32 b = WB_MUST(w, cmd::build_platform(56, 65, kAxisEW, 6, 4)).id;
    const int coal = content->find_cargo("coal");
    Station* sa = w.stations.get(a);
    Station* sb = w.stations.get(b);
    WB_EXPECT(sa != nullptr && sb != nullptr && sa != sb);
    if (sa == nullptr || sb == nullptr) return;
    sa->cargo[coal].active = true;
    sa->cargo[coal].rating = 700;
    sb->cargo[coal].active = true;
    sb->cargo[coal].rating = 350;
    for (u32 t = 0; t < balance::kGenPeriod * 4; ++t) w.step();
    const u32 wa = w.stations.get(a)->cargo[coal].waiting, wb = w.stations.get(b)->cargo[coal].waiting;
    const Industry& ind = *w.industries.get(col);
    std::printf("  colliery made %u, carried %u: %u to the better station, %u to the other\n", ind.cargo[coal].produced_month, ind.cargo[coal].transported_month, wa, wb);
    WB_EXPECT(wb > 0 && wa > wb);
    WB_EXPECT(wa < 4 * wb);
    WB_EXPECT_EQ(wa + wb, ind.cargo[coal].transported_month);
}

// No tree in an industry's yard (the integrator's v0.4 frames): placing an industry clears the trees and bushes
// on its footprint and a tile round it, and the forest's own trees there; a tree further off stays.
WB_TEST(an_industry_clears_the_trees_in_and_beside_its_yard) {
    World w;
    const ContentPtr content = wbt::game_content();
    plain_map(w, content, "cozy");
    const i32 oak = content->find_object("tree_oak_a");
    const i32 bush = content->find_object("bush_a");
    WB_EXPECT(oak >= 0 && bush >= 0);
    WB_MUST(w, cmd::set_forest(36, 36, 48, 48, oak, 200));
    const auto at = [&](i32 type, i32 tx, i32 ty) { return WB_MUST(w, cmd::place_object(type, tx * kTileMm + kHalfTileMm, ty * kTileMm + kHalfTileMm, 0, 0)).id; };
    const u32 inside = at(oak, 41, 41);   // in the yard (40..42)
    const u32 beside = at(oak, 39, 41);   // a tile west of it
    const u32 corner = at(bush, 43, 43);  // the margin's corner
    const u32 off = at(oak, 46, 41);      // four tiles off
    place(w, "colliery", 40, 40);         // 3 x 3
    WB_EXPECT(!w.map.objects.valid(inside) && !w.map.objects.valid(beside) && !w.map.objects.valid(corner));
    WB_EXPECT(w.map.objects.valid(off));
    for (i32 y = 39; y <= 43; ++y)
        for (i32 x = 39; x <= 43; ++x) WB_EXPECT_EQ(static_cast<int>(w.map.tile(x, y).forest_density), 0);
    WB_EXPECT(w.map.tile(45, 41).forest_density > 0);
}
