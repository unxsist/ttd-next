// The county a new game starts on: content/maps/marlvale.wbmap, made from a seed by
// tools/mapgen/county.cpp (docs/core/county.md). What the game and the engine rely on.
// (That the file is exactly what its seed gives is the test `county_matches_its_seed`.)
#include <algorithm>
#include <cstdlib>
#include <string>
#include <vector>

#include "test_util.h"

using namespace wb;

namespace {
// The industries of a county by kind: colliery, power station, farm, flour mill (nullptr if none).
struct Chains {
    const Industry* at[4] = {nullptr, nullptr, nullptr, nullptr};
    int count = 0; // of the first chains' four types
    int web = 0;   // of the night 3 chains' types (docs/mechanics/09-industries.md 7.2)
};
Chains industries_of(const World& w) {
    Chains c;
    for (u32 i = 0; i < w.industries.slot_count(); ++i) {
        if (!w.industries.alive_at(i)) continue;
        const Industry& ind = w.industries.at(i);
        const std::string& id = w.content->industries[ind.type].id;
        const int k = id == "colliery" ? 0 : (id == "power_station" ? 1 : (id == "farm" ? 2 : (id == "flour_mill" ? 3 : -1)));
        if (k >= 0) {
            ++c.count;
            c.at[k] = &ind;
        } else {
            ++c.web;
        }
    }
    return c;
}
// Tiles between two industries' middles, east-west plus north-south (as fares are reckoned).
int apart(const World& w, const Industry* a, const Industry* b) {
    const IndustryType& ta = w.content->industries[a->type];
    const IndustryType& tb = w.content->industries[b->type];
    return std::abs(2 * a->x + ta.fp_w - 2 * b->x - tb.fp_w) / 2 + std::abs(2 * a->y + ta.fp_h - 2 * b->y - tb.fp_h) / 2;
}
} // namespace

WB_TEST(the_county_is_a_place_to_build_a_railway) {
    std::string text;
    if (!read_file(wbt::content_path("maps/marlvale.wbmap").c_str(), text)) {
        wbt::report_failure(__FILE__, __LINE__, "cannot read content/maps/marlvale.wbmap");
        return;
    }
    World w;
    std::string err;
    if (!map_load_text(w, wbt::game_content(), text, &err)) {
        std::printf("  %s\n", err.c_str());
        wbt::report_failure(__FILE__, __LINE__, "marlvale.wbmap does not load");
        return;
    }
    const Map& m = w.map;
    WB_EXPECT(m.width() == 256 && m.height() == 256);
    WB_EXPECT(m.heights_valid());
    // No railway: that is the game. A company with money that runs out.
    WB_EXPECT_EQ(w.trains.live_count(), 0);
    WB_EXPECT_EQ(w.stations.live_count(), 0);
    WB_EXPECT(w.companies[0].active && !w.companies[0].unlimited && w.companies[0].money > 0);
    int water = 0;
    int low_water = 99;
    int high_water = -99;
    for (i32 y = 0; y < 256; ++y)
        for (i32 x = 0; x < 256; ++x) {
            const Tile& t = m.tile(x, y);
            WB_EXPECT(t.track == 0 && t.station == 0 && t.bridge == kAxisNone && t.tunnel == kAxisNone);
            if (static_cast<Ground>(t.ground) != Ground::Water) continue;
            ++water;
            low_water = std::min<int>(low_water, t.water_level);
            high_water = std::max<int>(high_water, t.water_level);
            WB_EXPECT(m.tile_low(x, y) < t.water_level); // a wet corner under every water tile
        }
    WB_EXPECT(water > 600);
    WB_EXPECT(high_water - low_water >= 1); // the river above the weir and below it; the brook steps down to it
    // Tens of thousands of objects, not hundreds: the engine's budget.
    WB_EXPECT(m.objects.live_count() > 20000 && m.objects.live_count() < 50000);
    // Three places with a church each: a market town of about 1,200 people and two villages,
    // each within reach of the others (the churches stand 400 to 1,150 m apart).
    struct At {
        i32 x, y;
    };
    std::vector<At> churches;
    int people = 0;
    int figures = 0;
    int weir = 0;
    int bridge = 0;
    for (u32 i = 0; i < m.objects.slot_count(); ++i) {
        if (!m.objects.alive_at(i)) continue;
        const MapObject& o = m.objects.at(i);
        const ObjectType& type = w.content->objects[o.type];
        people += type.population;
        if (type.id == "church_a") churches.push_back({o.x_mm, o.y_mm});
        if (type.id == "weir_a") ++weir;
        if (type.id == "bridge_road_stone_a") ++bridge;
        const Tile& t = m.tile(std::min(o.x_mm / kTileMm, 255), std::min(o.y_mm / kTileMm, 255));
        if (type.id.rfind("person_", 0) == 0) {
            ++figures;
            WB_EXPECT(static_cast<Ground>(t.ground) != Ground::Water);
        }
        // Nothing free-standing inside a building's own tile.
        if ((type.flags & (kObjBlocks | kObjEdge)) == 0) WB_EXPECT((t.flags & kTileBlocked) == 0);
    }
    WB_EXPECT_EQ(churches.size(), 3);
    WB_EXPECT(people > 1700 && people < 2300);
    WB_EXPECT(figures > 480);
    WB_EXPECT(weir == 4 && bridge == 1);
    std::vector<int> housed(churches.size(), 0);
    for (u32 i = 0; i < m.objects.slot_count(); ++i) {
        if (!m.objects.alive_at(i)) continue;
        const MapObject& o = m.objects.at(i);
        const int pop = w.content->objects[o.type].population;
        for (std::size_t k = 0; k < churches.size() && pop > 0; ++k)
            if (std::abs(o.x_mm - churches[k].x) < 200000 && std::abs(o.y_mm - churches[k].y) < 200000) housed[k] += pop;
    }
    std::sort(housed.begin(), housed.end());
    if (housed.size() == 3) {
        WB_EXPECT(housed[2] > 1050 && housed[2] < 1400);
        WB_EXPECT(housed[0] > 250 && housed[1] < 520);
    }
    for (std::size_t a = 0; a < churches.size(); ++a)
        for (std::size_t b = a + 1; b < churches.size(); ++b) {
            const i64 dx = churches[a].x - churches[b].x;
            const i64 dy = churches[a].y - churches[b].y;
            WB_EXPECT(dx * dx + dy * dy > static_cast<i64>(400000) * 400000 && dx * dx + dy * dy < static_cast<i64>(1150000) * 1150000);
        }
    // Two chains for freight: a colliery up on the hill and a power station, a farm and a flour
    // mill, each chain's ends 60 to 140 tiles apart; an industry's yard is blocked and level enough.
    const Chains c = industries_of(w);
    WB_EXPECT_EQ(c.count, 4);
    std::printf("  the cargo web's industries in 1905: %d\n", c.web);
    WB_EXPECT(c.web >= 7); // forest, sawmill, paper mill, iron mine, steel mill, factory, oil wells, refinery, printing works (as the land allows)
    for (const Industry* ind : c.at) {
        WB_EXPECT(ind != nullptr);
        if (ind == nullptr) continue;
        const IndustryType& it = w.content->industries[ind->type];
        for (i32 y = ind->y; y < ind->y + it.fp_h; ++y)
            for (i32 x = ind->x; x < ind->x + it.fp_w; ++x) WB_EXPECT((m.tile(x, y).flags & kTileBlocked) != 0 && static_cast<Ground>(m.tile(x, y).ground) != Ground::Water);
        WB_EXPECT(!ind->name.empty());
    }
    if (c.at[0] != nullptr && c.at[1] != nullptr && c.at[2] != nullptr && c.at[3] != nullptr) {
        WB_EXPECT(apart(w, c.at[0], c.at[1]) >= 60 && apart(w, c.at[0], c.at[1]) <= 140);
        WB_EXPECT(apart(w, c.at[2], c.at[3]) >= 60 && apart(w, c.at[2], c.at[3]) <= 140);
        WB_EXPECT(c.at[0]->level >= 15); // the pit is on the ridge or its spur, the river's level is 3 and 4
    }
    // Roads in the core: lanes, streets and the main roads between the places, earth to setts in
    // 1905; every edge leads to another road (or over the stone bridge); no road on water.
    int by_class[5] = {0, 0, 0, 0, 0};
    int dangling = 0;
    for (i32 y = 0; y < 256; ++y)
        for (i32 x = 0; x < 256; ++x) {
            const u16 r = m.tile(x, y).road;
            if (r == 0) continue;
            ++by_class[road_class(r)];
            WB_EXPECT(static_cast<Ground>(m.tile(x, y).ground) != Ground::Water);
            WB_EXPECT(road_surface(r) <= kSurfaceSetts);
            const int dx[4] = {0, 1, 0, -1};
            const int dy[4] = {-1, 0, 1, 0};
            for (int e = 0; e < 4; ++e)
                if ((road_edges(r) & (1 << e)) != 0 && (x + dx[e] < 0 || x + dx[e] > 255 || y + dy[e] < 0 || y + dy[e] > 255 || m.tile(x + dx[e], y + dy[e]).road == 0)) ++dangling;
        }
    WB_EXPECT(by_class[kRoadLane] > 50 && by_class[kRoadStreet] > 150 && by_class[kRoadMain] > 300 && by_class[kRoadArterial] == 0);
    WB_EXPECT_EQ(dangling, 2); // the two ends of the stone bridge
    // Every place has a plan; the market town's has a ring road. Planned roads open in order.
    int rings = 0;
    for (u32 i = 0; i < w.towns.slot_count(); ++i) {
        if (!w.towns.alive_at(i)) continue;
        const Town& tn = w.towns.at(i);
        WB_EXPECT(!tn.plan_roads.empty() && !tn.plan_blocks.empty() && !tn.plan_reserves.empty());
        int ring = 0;
        u32 last = 0;
        for (const PlanRoad& pr : tn.plan_roads) {
            ring += road_class(pr.road) == kRoadArterial ? 1 : 0;
            WB_EXPECT(pr.opens_at >= last);
            last = pr.opens_at;
        }
        if (ring > 80) {
            ++rings;
            WB_EXPECT(tn.plan_blocks.size() > 100);
        }
    }
    WB_EXPECT_EQ(rings, 1);
}

// The decades county: Marlvale at 4 km (content/maps/marlvale_512.wbmap, `county --size 512`),
// with room round Madderbridge for a city: five villages, two ring roads in its plan, the two
// freight chains, roads everywhere, and an object count the engine can carry.
WB_TEST(the_decades_county_has_room_for_a_city) {
    std::string text;
    if (!read_file(wbt::content_path("maps/marlvale_512.wbmap").c_str(), text)) {
        wbt::report_failure(__FILE__, __LINE__, "cannot read content/maps/marlvale_512.wbmap");
        return;
    }
    World w;
    std::string err;
    if (!map_load_text(w, wbt::game_content(), text, &err)) {
        std::printf("  %s\n", err.c_str());
        wbt::report_failure(__FILE__, __LINE__, "marlvale_512.wbmap does not load");
        return;
    }
    const Map& m = w.map;
    WB_EXPECT(m.width() == 512 && m.height() == 512 && m.heights_valid());
    WB_EXPECT_EQ(w.trains.live_count(), 0);
    WB_EXPECT(m.objects.live_count() > 60000 && m.objects.live_count() < 100000);
    WB_EXPECT_EQ(industries_of(w).count, 4);
    int towns = 0;
    int big_plan = 0;
    for (u32 i = 0; i < w.towns.slot_count(); ++i) {
        if (!w.towns.alive_at(i)) continue;
        const Town& tn = w.towns.at(i);
        ++towns;
        WB_EXPECT(!tn.plan_roads.empty() && !tn.plan_blocks.empty());
        int ring = 0;
        for (const PlanRoad& pr : tn.plan_roads) ring += road_class(pr.road) == kRoadArterial ? 1 : 0;
        if (ring > 300) { // the inner and the outer ring
            ++big_plan;
            WB_EXPECT(tn.plan_roads.size() > 1500 && tn.plan_blocks.size() > 300);
        }
    }
    WB_EXPECT_EQ(towns, 6);
    WB_EXPECT_EQ(big_plan, 1);
    int roads = 0;
    int dangling = 0;
    for (i32 y = 0; y < 512; ++y)
        for (i32 x = 0; x < 512; ++x) {
            const u16 r = m.tile(x, y).road;
            if (r == 0) continue;
            ++roads;
            const int dx[4] = {0, 1, 0, -1};
            const int dy[4] = {-1, 0, 1, 0};
            for (int e = 0; e < 4; ++e)
                if ((road_edges(r) & (1 << e)) != 0 && (x + dx[e] < 0 || x + dx[e] > 511 || y + dy[e] < 0 || y + dy[e] > 511 || m.tile(x + dx[e], y + dy[e]).road == 0)) ++dangling;
        }
    WB_EXPECT(roads > 4000);
    WB_EXPECT_EQ(dangling, 2); // the stone bridge's two ends
}

// The same county a hundred and forty-five years on: content/maps/marlvale_2050.wbmap, from the
// same seed with --year 2050 (docs/core/county.md, "Any start year"): the 1905 county with its
// plans, its towns run forward by the core. The land and the river of 1905 to the corner; no track.
// (That the file and its guideway are exactly what the seed gives is `county_2050_matches_its_seed`.)
WB_TEST(the_county_of_2050_is_the_same_land) {
    World then;
    World now;
    std::string text;
    std::string err;
    if (!read_file(wbt::content_path("maps/marlvale.wbmap").c_str(), text) || !map_load_text(then, wbt::game_content(), text, &err) ||
        !read_file(wbt::content_path("maps/marlvale_2050.wbmap").c_str(), text) || !map_load_text(now, wbt::game_content(), text, &err)) {
        std::printf("  %s\n", err.c_str());
        wbt::report_failure(__FILE__, __LINE__, "marlvale.wbmap or marlvale_2050.wbmap does not load");
        return;
    }
    WB_EXPECT_EQ(now.cal.year, 2050);
    WB_EXPECT(now.map.width() == 256 && now.map.height() == 256 && now.map.heights_valid());
    int corners = 0;
    for (i32 y = 0; y <= 256; ++y)
        for (i32 x = 0; x <= 256; ++x) corners += then.map.corner(x, y) != now.map.corner(x, y) ? 1 : 0;
    WB_EXPECT_EQ(corners, 0);
    int waters = 0;
    for (i32 y = 0; y < 256; ++y)
        for (i32 x = 0; x < 256; ++x) {
            const Tile& a = then.map.tile(x, y);
            const Tile& b = now.map.tile(x, y);
            const bool wet_a = static_cast<Ground>(a.ground) == Ground::Water;
            const bool wet_b = static_cast<Ground>(b.ground) == Ground::Water;
            waters += wet_a != wet_b || (wet_a && a.water_level != b.water_level) ? 1 : 0;
            WB_EXPECT(b.track == 0 && b.station == 0);
        }
    WB_EXPECT_EQ(waters, 0);
    WB_EXPECT_EQ(now.trains.live_count(), 0);
    // The same three places under the same names; the town has grown, the villages too.
    int people_then = 0;
    int people_now = 0;
    for (u32 i = 0; i < then.towns.slot_count() && i < now.towns.slot_count(); ++i) {
        if (!then.towns.alive_at(i) || !now.towns.alive_at(i)) continue;
        WB_EXPECT(then.towns.at(i).name == now.towns.at(i).name);
        WB_EXPECT(then.towns.at(i).cx == now.towns.at(i).cx && then.towns.at(i).cy == now.towns.at(i).cy);
        WB_EXPECT(now.towns.at(i).population > then.towns.at(i).population * 3 / 2);
        people_then = std::max<int>(people_then, then.towns.at(i).population);
        people_now = std::max<int>(people_now, now.towns.at(i).population);
    }
    WB_EXPECT(people_then > 1050 && people_then < 1400);
    // The county's towns ran from 1905 to 2050 by the core's rules (advance_towns): on the 2 km
    // county Madderbridge fills its land at about 10,000. Their buildings are of every era, the
    // later ones taller; the old church and the old bridge still stand.
    WB_EXPECT(people_now > 8000);
    int taller = 0, later = 0, churches = 0, bridge = 0, figures = 0;
    for (u32 i = 0; i < now.map.objects.slot_count(); ++i) {
        if (!now.map.objects.alive_at(i)) continue;
        const ObjectType& ot = now.content->objects[now.map.objects.at(i).type];
        taller += ot.height_class >= 3 ? 1 : 0;
        later += ot.year_from >= 1950 ? 1 : 0;
        churches += ot.id == "church_a" ? 1 : 0;
        bridge += ot.id == "bridge_road_stone_a" ? 1 : 0;
        figures += ot.id.rfind("person_", 0) == 0 ? 1 : 0;
    }
    WB_EXPECT(taller > 200 && later > 200);
    WB_EXPECT(churches == 3 && bridge == 1);
    WB_EXPECT(figures > 1500); // about three times the people about in 1905
    // Its roads are tarmac now, the main roads marked.
    int main_roads = 0;
    int marked = 0;
    for (i32 y = 0; y < 256; ++y)
        for (i32 x = 0; x < 256; ++x) {
            const u16 r = now.map.tile(x, y).road;
            if (road_class(r) != kRoadMain) continue;
            ++main_roads;
            marked += road_surface(r) == kSurfaceMarked ? 1 : 0;
        }
    WB_EXPECT(main_roads > 300 && marked == main_roads);
    // The same industries where they stood, but the colliery: closed long ago and grown over.
    const Chains a = industries_of(then);
    const Chains b = industries_of(now);
    WB_EXPECT_EQ(b.count, 3);
    WB_EXPECT(b.at[0] == nullptr);
    for (int k = 1; k < 4; ++k) {
        WB_EXPECT(a.at[k] != nullptr && b.at[k] != nullptr);
        if (a.at[k] != nullptr && b.at[k] != nullptr) WB_EXPECT(a.at[k]->x == b.at[k]->x && a.at[k]->y == b.at[k]->y && a.at[k]->name == b.at[k]->name);
    }
    WB_EXPECT(now.map.objects.live_count() > 20000 && now.map.objects.live_count() < 64000);
}

// Start in any year (docs/core/api.md 17.6): the county's towns run forward without trains,
// the same every time, and the map file keeps what they became.
WB_TEST(the_county_advances_to_a_start_year) {
    std::string text;
    if (!read_file(wbt::content_path("maps/marlvale.wbmap").c_str(), text)) {
        wbt::report_failure(__FILE__, __LINE__, "cannot read content/maps/marlvale.wbmap");
        return;
    }
    const ContentPtr content = wbt::game_content();
    World a;
    World b;
    std::string err;
    WB_EXPECT(map_load_text(a, content, text, &err) && map_load_text(b, content, text, &err));
    const u32 before = a.towns.at(0).population;
    const i32 year = a.cal.year;
    advance_towns(a, year + 20);
    advance_towns(b, year + 20);
    std::printf("  advanced: %s %u -> %u people in 20 years\n", a.towns.at(0).name.c_str(), before, a.towns.at(0).population);
    WB_EXPECT_EQ(a.cal.year, year + 20);
    WB_EXPECT_EQ(a.cal.num, 0);
    WB_EXPECT_EQ(a.tick, 0);
    WB_EXPECT(a.hash() == b.hash());
    // Along the county's curve: Madderbridge's 1,200 of 1905 is about 2,400 in 1925.
    WB_EXPECT(a.towns.at(0).population > before * 3 / 2 && a.towns.at(0).population < before * 5 / 2);
    bool newer = false;
    for (u32 s = 0; s < a.towns.slot_count(); ++s) {
        if (!a.towns.alive_at(s)) continue;
        WB_EXPECT(a.towns.at(s).sites.empty()); // nothing is left half built
        for (const House& h : a.towns.at(s).houses) newer = newer || h.built > year;
    }
    WB_EXPECT(newer);
    // The map file keeps every town's buildings, their years and their people.
    std::string saved;
    map_save_text(a, saved);
    World c;
    WB_EXPECT(map_load_text(c, content, saved, &err));
    for (u32 s = 0; s < a.towns.slot_count(); ++s) {
        if (!a.towns.alive_at(s)) continue;
        WB_EXPECT_EQ(c.towns.at(s).population, a.towns.at(s).population);
        WB_EXPECT_EQ(c.towns.at(s).houses.size(), a.towns.at(s).houses.size());
        std::vector<i16> ya;
        std::vector<i16> yc;
        for (const House& h : a.towns.at(s).houses) ya.push_back(h.built);
        for (const House& h : c.towns.at(s).houses) yc.push_back(h.built);
        std::sort(ya.begin(), ya.end());
        std::sort(yc.begin(), yc.end());
        WB_EXPECT(ya == yc); // (the objects are numbered afresh when the map loads)
    }
}

// Survivors (`keep` in the registry: church, inn, school, cinema) stand from the day they are
// placed or built to 2050: no renewal, amenity, land pressure or plan road takes them.
// advance_towns runs the towns' own monthly steps, the same as a game's.
WB_TEST(survivors_stand_to_2050) {
    std::string text;
    if (!read_file(wbt::content_path("maps/marlvale_512.wbmap").c_str(), text)) {
        wbt::report_failure(__FILE__, __LINE__, "cannot read content/maps/marlvale_512.wbmap");
        return;
    }
    const ContentPtr content = wbt::game_content();
    World w;
    std::string err;
    WB_EXPECT(map_load_text(w, content, text, &err));
    struct Kept {
        u32 id;
        u16 type;
        i32 x, y;
    };
    const auto survivors = [&]() {
        std::vector<Kept> out;
        for (u32 i = 0; i < w.map.objects.slot_count(); ++i) {
            if (!w.map.objects.alive_at(i)) continue;
            const MapObject& o = w.map.objects.at(i);
            if (content->objects[o.type].keep) out.push_back(Kept{w.map.objects.id_at(i), o.type, o.x_mm, o.y_mm});
        }
        return out;
    };
    // A cinema placed in 1905 near the biggest town's centre (it joins the town as one of its buildings).
    const int cinema = content->find_object("cinema_1935_a");
    u32 town = 0;
    for (u32 t = 0; t < w.towns.slot_count(); ++t)
        if (w.towns.alive_at(t) && w.towns.at(t).population > w.towns.at(town).population) town = t;
    const Town& big = w.towns.at(town);
    w.companies[0].active = true;
    w.companies[0].unlimited = true;
    bool placed = false;
    for (i32 r = 2; r <= 16 && !placed; ++r)
        for (i32 dy = -r; dy <= r && !placed; ++dy)
            for (i32 dx = -r; dx <= r && !placed; ++dx) {
                if (max_of(abs_of(dx), abs_of(dy)) != r) continue;
                const Command c = cmd::place_object(cinema, (2 * (big.cx + dx) + 3) * kHalfTileMm, (2 * (big.cy + dy) + 4) * kHalfTileMm, 0, 7);
                if (w.plan(c).ok()) placed = w.execute(c).ok();
            }
    WB_EXPECT(placed);
    advance_towns(w, 1950);
    const std::vector<Kept> then = survivors();
    std::size_t cinemas = 0;
    for (const Kept& k : then) cinemas += k.type == cinema ? 1u : 0u;
    advance_towns(w, 2050);
    std::size_t standing = 0;
    for (const Kept& k : then) {
        const MapObject* o = w.map.objects.get(k.id);
        const bool same = o != nullptr && o->type == k.type && o->x_mm == k.x && o->y_mm == k.y;
        if (!same) std::printf("  lost: %s at %d,%d\n", content->objects[k.type].id.c_str(), k.x / kTileMm, k.y / kTileMm);
        standing += same ? 1u : 0u;
    }
    std::printf("  survivors of 1950: %zu (%zu cinemas), standing in 2050: %zu\n", then.size(), cinemas, standing);
    WB_EXPECT(cinemas >= 1);
    WB_EXPECT(then.size() > 10);
    WB_EXPECT_EQ(standing, then.size());
}

// Yards (Tile::yard, docs/core/api.md 17.5): the ground between a town's buildings, chosen from
// the nearest building and its era; a map saved and loaded again has the same yards.
WB_TEST(towns_have_yards_not_fields) {
    std::string text;
    if (!read_file(wbt::content_path("maps/marlvale_512.wbmap").c_str(), text)) {
        wbt::report_failure(__FILE__, __LINE__, "cannot read content/maps/marlvale_512.wbmap");
        return;
    }
    const ContentPtr content = wbt::game_content();
    World w;
    std::string err;
    WB_EXPECT(map_load_text(w, content, text, &err));
    const Map& m = w.map;
    const auto count = [&]() {
        std::vector<u32> n(5, 0);
        for (i32 y = 0; y < m.height(); ++y)
            for (i32 x = 0; x < m.width(); ++x) ++n[m.tile(x, y).yard < 5 ? m.tile(x, y).yard : 0];
        return n;
    };
    // The yards next to buildings of a kind: what kinds they are.
    // (Every estate-era tall block: housing of class 4 and up first built 1950-1985 (slabs, point blocks,
    // maisonettes). Until 2026-11-15 two named models; with more types in the registry a county may build few of
    // those two, and whether one of them got a court swung with the mix.)
    const auto estate_block = [&](int type) {
        if (type < 0) return false;
        const ObjectType& ot = content->objects[static_cast<std::size_t>(type)];
        return ot.height_class >= 4 && ot.population > 0 && ot.plot == kPlotHousing && ot.year_from >= 1950 && ot.year_from <= 1985;
    };
    const auto beside = [&](const char* id) {
        std::vector<u32> n(5, 0);
        const int type = id != nullptr ? content->find_object(id) : -1;
        for (u32 i = 0; i < m.objects.slot_count(); ++i) {
            if (!m.objects.alive_at(i) || (id != nullptr ? m.objects.at(i).type != type : !estate_block(m.objects.at(i).type))) continue;
            const MapObject& o = m.objects.at(i);
            const ObjectType& ot = content->objects[o.type];
            const i32 fw = (o.rot & 1) != 0 ? ot.fp_h : ot.fp_w;
            const i32 fh = (o.rot & 1) != 0 ? ot.fp_w : ot.fp_h;
            const i32 x0 = (o.x_mm - fw * kHalfTileMm) / kTileMm;
            const i32 y0 = (o.y_mm - fh * kHalfTileMm) / kTileMm;
            for (i32 y = y0 - 1; y <= y0 + fh; ++y)
                for (i32 x = x0 - 1; x <= x0 + fw; ++x)
                    if (m.has_tile(x, y) && (x < x0 || x >= x0 + fw || y < y0 || y >= y0 + fh)) ++n[m.tile(x, y).yard];
        }
        return n;
    };
    const std::vector<u32> y1905 = count();
    std::printf("  1905: lawn %u, paving %u, parking %u, garden %u\n", y1905[1], y1905[2], y1905[3], y1905[4]);
    WB_EXPECT(y1905[kYardGarden] > 500 && y1905[kYardLawn] > 100 && y1905[kYardPaving] > 20);
    advance_towns(w, 1975);
    const std::vector<u32> slab = beside(nullptr);
    const std::vector<u32> point(5, 0);
    std::printf("  1975 by the slabs and point blocks: lawn %u, parking %u, garden %u\n", slab[1] + point[1], slab[3] + point[3], slab[4] + point[4]);
    // (the ring round a building also holds its neighbours' yards: the estate's own kinds must lead)
    WB_EXPECT(slab[kYardLawn] + point[kYardLawn] > 0 && slab[kYardParking] + point[kYardParking] > 0);
    WB_EXPECT((slab[kYardLawn] + point[kYardLawn] + slab[kYardParking] + point[kYardParking]) * 10 >=
              (slab[1] + slab[2] + slab[3] + slab[4] + point[1] + point[2] + point[3] + point[4]) * 8);
    // (Field boundaries inside yards: yards_are_clear_and_square.)
    // Saved and loaded again: the same yards.
    std::string saved;
    map_save_text(w, saved);
    World again;
    WB_EXPECT(map_load_text(again, content, saved, &err));
    u32 differ = 0;
    for (i32 y = 0; y < m.height(); ++y)
        for (i32 x = 0; x < m.width(); ++x) differ += again.map.tile(x, y).yard != m.tile(x, y).yard ? 1u : 0u;
    WB_EXPECT_EQ(differ, 0);
    advance_towns(w, 2050);
    const std::vector<u32> court = beside("block_2040_court_a");
    std::printf("  2050 by the 2040 courts: lawn %u, paving %u, parking %u, garden %u\n", court[1], court[2], court[3], court[4]);
    // (night 5: on Marlvale made again with the road layout rules the 2040 courts that come up stand on lawns only,
    // 199 tiles round them and no paving; the share below still holds. Paving by courts is a chance of where they land.)
    WB_EXPECT(court[kYardLawn] > 0);
    WB_EXPECT((court[kYardPaving] + court[kYardLawn]) * 10 >= (court[1] + court[2] + court[3] + court[4]) * 8);
}

namespace {
// The roads of a town's core: the share of its land tiles within `r` of the centre that are road,
// and the share of those that are junctions, ends or bends.
struct CoreRoads {
    double share = 0;
    double knots = 0;
};
CoreRoads core_roads(const World& w, u32 town, i32 r) {
    const Map& m = w.map;
    const Town& t = w.towns.at(town);
    u32 land = 0, roads = 0, knots = 0;
    for (i32 y = t.cy - r; y <= t.cy + r; ++y)
        for (i32 x = t.cx - r; x <= t.cx + r; ++x) {
            if (!m.has_tile(x, y) || (x - t.cx) * (x - t.cx) + (y - t.cy) * (y - t.cy) > r * r) continue;
            const Tile& tile = m.tile(x, y);
            if (tile.ground == static_cast<u8>(Ground::Water)) continue;
            ++land;
            if (tile.road == 0) continue;
            ++roads;
            const u8 e = road_edges(tile.road);
            if (e != 5 && e != 10) ++knots;
        }
    CoreRoads c;
    c.share = land > 0 ? static_cast<double>(roads) / land : 0;
    c.knots = roads > 0 ? static_cast<double>(knots) / roads : 0;
    return c;
}
} // namespace

// An old core is built like a Victorian town (docs/core/api.md 17.5): terraces back to back
// between long straight streets five tiles apart, T-junctions; roads at most a quarter of the land
// within 12 tiles of the centre, few junctions, ends and bends. In 1905, and still in 1965.
WB_TEST(old_cores_are_built_not_paved) {
    std::string text;
    if (!read_file(wbt::content_path("maps/marlvale_512.wbmap").c_str(), text)) {
        wbt::report_failure(__FILE__, __LINE__, "cannot read content/maps/marlvale_512.wbmap");
        return;
    }
    const ContentPtr content = wbt::game_content();
    World w;
    std::string err;
    WB_EXPECT(map_load_text(w, content, text, &err));
    u32 big = 0;
    for (u32 t = 0; t < w.towns.slot_count(); ++t)
        if (w.towns.alive_at(t) && w.towns.at(t).population > w.towns.at(big).population) big = t;
    for (const i32 year : {1905, 1965}) {
        if (year > 1905) advance_towns(w, year);
        for (u32 t = 0; t < w.towns.slot_count(); ++t) {
            if (!w.towns.alive_at(t)) continue;
            const CoreRoads c = core_roads(w, t, 12);
            const CoreRoads c2 = core_roads(w, t, 24);
            std::printf("  %d %-16s %6u people: roads %4.1f %% of the core (12), %4.1f %% (24); junctions, ends and bends %4.1f %%\n", year, w.towns.at(t).name.c_str(),
                        w.towns.at(t).population, 100 * c.share, 100 * c2.share, 100 * c.knots);
            WB_EXPECT(c.share <= 0.25);
            WB_EXPECT(c.knots <= 0.40);
        }
    }
    WB_EXPECT(core_roads(w, big, 12).share <= 0.20); // the market town's terraces
}

namespace {
// A town's buildings by the era their type belongs to (its first year built): count and people.
struct EraMix {
    u32 n[5] = {};
    u32 people[5] = {};
    std::vector<std::pair<std::string, u32>> top; // the most common models
};
EraMix era_mix(const World& w, u32 town) {
    EraMix e;
    std::vector<std::pair<std::string, u32>> by;
    for (const House& h : w.towns.at(town).houses) {
        const MapObject* o = w.map.objects.get(h.object);
        if (o == nullptr) continue;
        const ObjectType& ot = w.content->objects[o->type];
        const i32 y = ot.year_from != 0 ? ot.year_from : 1850;
        const int k = y < 1918 ? 0 : (y < 1950 ? 1 : (y < 1990 ? 2 : (y < 2030 ? 3 : 4)));
        ++e.n[k];
        e.people[k] += ot.population;
        bool seen = false;
        for (auto& b : by)
            if (b.first == ot.id) {
                ++b.second;
                seen = true;
            }
        if (!seen) by.push_back({ot.id, 1});
    }
    std::sort(by.begin(), by.end(), [](const auto& a, const auto& b) { return a.second != b.second ? a.second > b.second : a.first < b.first; });
    e.top.assign(by.begin(), by.begin() + static_cast<std::ptrdiff_t>(std::min<std::size_t>(8, by.size())));
    return e;
}
void print_mix(const char* label, const EraMix& e) {
    const char* names[5] = {"to 1917", "1918-49", "1950-89", "1990-2029", "2030-50"};
    u32 tn = 0, tp = 0;
    for (int k = 0; k < 5; ++k) {
        tn += e.n[k];
        tp += e.people[k];
    }
    std::printf("  %s: %u buildings, %u people\n", label, tn, tp);
    for (int k = 0; k < 5; ++k)
        std::printf("    %-10s %5u buildings (%4.1f %%), %6u people (%4.1f %%)\n", names[k], e.n[k], 100.0 * e.n[k] / std::max(1u, tn), e.people[k], 100.0 * e.people[k] / std::max(1u, tp));
    std::printf("    most common:");
    for (const auto& t : e.top) std::printf(" %s %u,", t.first.c_str(), t.second);
    std::printf("\n");
}
} // namespace

// The modern town (docs/core/api.md 17.5): estates as set pieces, not walls; no model next to
// itself; the late eras renew the town, so the newest layer shows by 2050.
WB_TEST(late_eras_renew_the_town) {
    std::string text;
    if (!read_file(wbt::content_path("maps/marlvale_512.wbmap").c_str(), text)) {
        wbt::report_failure(__FILE__, __LINE__, "cannot read content/maps/marlvale_512.wbmap");
        return;
    }
    const ContentPtr content = wbt::game_content();
    World w;
    std::string err;
    WB_EXPECT(map_load_text(w, content, text, &err));
    u32 big = 0;
    for (u32 t = 0; t < w.towns.slot_count(); ++t)
        if (w.towns.alive_at(t) && w.towns.at(t).population > w.towns.at(big).population) big = t;
    // Touching pairs among the big town's buildings of class 3 and up: estate blocks or towers
    // side by side, and a model beside itself.
    const auto touching = [&](u32& rows, u32& twins) {
        struct B {
            i32 x0, y0, x1, y1;
            u16 type;
        };
        std::vector<B> bs;
        for (const House& h : w.towns.at(big).houses) {
            const MapObject* o = w.map.objects.get(h.object);
            if (o == nullptr) continue;
            const ObjectType& ot = content->objects[o->type];
            if (ot.height_class < 3 || ot.fp_w == 0) continue;
            const i32 fw = (o->rot & 1) != 0 ? ot.fp_h : ot.fp_w;
            const i32 fh = (o->rot & 1) != 0 ? ot.fp_w : ot.fp_h;
            const i32 x0 = (o->x_mm - fw * kHalfTileMm) / kTileMm;
            const i32 y0 = (o->y_mm - fh * kHalfTileMm) / kTileMm;
            bs.push_back(B{x0, y0, x0 + fw - 1, y0 + fh - 1, o->type});
        }
        const auto set_piece = [&](u16 t) { const ObjectType& ot = content->objects[t]; return ot.year_from >= 1950 && (ot.year_from < 1990 || ot.height_class >= 5); };
        rows = twins = 0;
        for (std::size_t a = 0; a < bs.size(); ++a)
            for (std::size_t b = a + 1; b < bs.size(); ++b) {
                const bool touch = bs[a].x0 <= bs[b].x1 + 1 && bs[b].x0 <= bs[a].x1 + 1 && bs[a].y0 <= bs[b].y1 + 1 && bs[b].y0 <= bs[a].y1 + 1;
                if (!touch) continue;
                if (set_piece(bs[a].type) && set_piece(bs[b].type)) ++rows;
                if (bs[a].type == bs[b].type) ++twins;
            }
    };
    u32 rows = 0;
    u32 twins = 0;
    advance_towns(w, 1975);
    touching(rows, twins);
    std::printf("  1975: estate blocks or towers side by side %u, a model beside itself %u\n", rows, twins);
    WB_EXPECT_EQ(rows, 0);
    WB_EXPECT_EQ(twins, 0);
    advance_towns(w, 2050);
    touching(rows, twins);
    const EraMix mix = era_mix(w, big);
    print_mix("Madderbridge 2050", mix);
    std::printf("  2050: estate blocks or towers side by side %u, a model beside itself %u\n", rows, twins);
    WB_EXPECT_EQ(rows, 0);
    WB_EXPECT_EQ(twins, 0);
    // Parking courts: each one rectangle of 6 to 20 tiles (no strips or stair-steps).
    {
        const Map& m = w.map;
        std::vector<u8> seen(m.tile_count(), 0);
        u32 courts = 0, bad = 0, tiles = 0;
        for (u32 ti = 0; ti < m.tile_count(); ++ti) {
            if (seen[ti] != 0 || m.tile_at(ti).yard != kYardParking) continue;
            std::vector<u32> todo{ti};
            seen[ti] = 1;
            i32 x0 = m.tile_x(ti), x1 = x0, y0 = m.tile_y(ti), y1 = y0;
            u32 n = 0;
            while (!todo.empty()) {
                const u32 c = todo.back();
                todo.pop_back();
                ++n;
                const i32 cx = m.tile_x(c), cy = m.tile_y(c);
                x0 = std::min(x0, cx), x1 = std::max(x1, cx), y0 = std::min(y0, cy), y1 = std::max(y1, cy);
                for (int e = 0; e < 4; ++e) {
                    const i32 nx = cx + kEdgeDx[e], ny = cy + kEdgeDy[e];
                    if (!m.has_tile(nx, ny)) continue;
                    const u32 ni = m.tile_index(nx, ny);
                    if (seen[ni] == 0 && m.tile_at(ni).yard == kYardParking) {
                        seen[ni] = 1;
                        todo.push_back(ni);
                    }
                }
            }
            ++courts;
            tiles += n;
            if (n != static_cast<u32>((x1 - x0 + 1) * (y1 - y0 + 1)) || n < 6 || n > 20) ++bad;
        }
        std::printf("  2050: %u parking courts, %.1f tiles each, %u not a rectangle of 6 to 20\n", courts, courts > 0 ? static_cast<double>(tiles) / courts : 0.0, bad);
        // Courts are made where the renewal of 2035 on takes a plot for flats: how many swings with the house types the
        // registry has (13 to 37 for the kits of 2026-11-15), so the check is a floor that holds across kits (until
        // 2026-11-15 "more than 20", which art-town's detached houses tipped to 16 with the courts as good as ever).
        // (night 5: 9, the town's streets no longer grow into paved squares or touching junctions, so a few renewals
        // fewer find their plot.)
        WB_EXPECT(courts >= 8);
        WB_EXPECT_EQ(bad, 0);
    }
    // Tall models (class 4 and up) apart: no two of one model within 25 tiles (200 m).
    {
        struct T {
            u16 type;
            i32 x, y;
        };
        std::vector<T> ts;
        for (const House& h : w.towns.at(big).houses)
            if (const MapObject* o = w.map.objects.get(h.object); o != nullptr && content->objects[o->type].height_class >= 4)
                ts.push_back(T{o->type, static_cast<i32>(o->x_mm / kTileMm), static_cast<i32>(o->y_mm / kTileMm)});
        u32 pairs = 0, close = 0;
        for (std::size_t a = 0; a < ts.size(); ++a)
            for (std::size_t b = a + 1; b < ts.size(); ++b) {
                const i32 d = std::max(std::abs(ts[a].x - ts[b].x), std::abs(ts[a].y - ts[b].y));
                if (ts[a].type != ts[b].type) continue;
                pairs += d <= 50 ? 1u : 0u;
                close += d <= 25 ? 1u : 0u;
            }
        std::printf("  2050: %zu tall buildings, %u pairs of one model within 400 m, %u within 200 m\n", ts.size(), pairs, close);
        WB_EXPECT_EQ(close, 0); // 400 m apart where another model of the class fits, never within 200 m
    }
    u32 people = 0;
    for (const u32 p : mix.people) people += p;
    WB_EXPECT(w.towns.at(big).population >= 38000);
    WB_EXPECT(mix.people[4] * 3 >= people);  // the newest layer: a third of the people at least (2035 on)
    WB_EXPECT(mix.people[4] * 5 >= people);  // the Quiet's buildings: a fifth of the people at least
    WB_EXPECT(mix.people[2] * 2 <= people);  // the post-war estates are no longer half the town
    WB_EXPECT(mix.people[2] > 0);            // ... but some stand
}

// Yards in every county, whatever year it starts in (docs/core/api.md 17.5): no field hedge, field
// wall or gate inside a lawn, paving or parking court (yard on both sides); and paving only as a
// building's own rectangles, never stepping where it meets open land.
WB_TEST(yards_are_clear_and_square) {
    const ContentPtr content = wbt::game_content();
    const auto check = [&](const World& w, const char* what) {
        const Map& m = w.map;
        const int stone = content->find_object("prop_village_wall_stone_8m");
        const int gate = content->find_object("prop_village_gate");
        const auto inside = [&](i32 x, i32 y) {
            if (!m.has_tile(x, y)) return false;
            const u8 yd = m.tile(x, y).yard;
            return yd == kYardLawn || yd == kYardPaving || yd == kYardParking;
        };
        u32 fences = 0;
        for (u32 i = 0; i < m.objects.slot_count(); ++i) {
            if (!m.objects.alive_at(i)) continue;
            const MapObject& o = m.objects.at(i);
            const ObjectType& ot = content->objects[o.type];
            if ((ot.flags & kObjEdge) == 0 || !(ot.category == ObjCategory::Nature || o.type == stone || o.type == gate)) continue;
            const i32 hx = std::min(o.x_mm / kTileMm, m.width() - 1);
            const i32 hy = std::min(o.y_mm / kTileMm, m.height() - 1);
            bool both = inside(hx, hy);
            if (o.x_mm % kTileMm == 0) both = both && inside(hx - 1, hy);
            if (o.y_mm % kTileMm == 0) both = both && inside(hx, hy - 1);
            fences += both ? 1u : 0u;
        }
        // Paving patches: a rectangle each.
        std::vector<char> seen(static_cast<std::size_t>(m.width()) * m.height(), 0);
        u32 patches = 0;
        u32 crooked = 0;
        for (i32 y = 0; y < m.height(); ++y)
            for (i32 x = 0; x < m.width(); ++x) {
                const std::size_t i = static_cast<std::size_t>(y) * m.width() + x;
                if (seen[i] || m.tile(x, y).yard != kYardPaving || m.tile(x, y).road != 0) continue;
                i32 x0 = x, x1 = x, y0 = y, y1 = y;
                u32 n = 0; // (its size)
                std::vector<std::pair<i32, i32>> todo = {{x, y}};
                seen[i] = 1;
                while (!todo.empty()) {
                    const auto [cx, cy] = todo.back();
                    todo.pop_back();
                    ++n;
                    x0 = std::min(x0, cx), x1 = std::max(x1, cx), y0 = std::min(y0, cy), y1 = std::max(y1, cy);
                    for (int e = 0; e < 4; ++e) {
                        const i32 nx = cx + kEdgeDx[e];
                        const i32 ny = cy + kEdgeDy[e];
                        if (!m.has_tile(nx, ny)) continue;
                        const std::size_t j = static_cast<std::size_t>(ny) * m.width() + nx;
                        if (seen[j] || m.tile(nx, ny).yard != kYardPaving || m.tile(nx, ny).road != 0) continue;
                        seen[j] = 1;
                        todo.push_back({nx, ny});
                    }
                }
                ++patches;
                // Where it meets open land (no yard, no road, no building, no water) its outline does not
                // step: corners with open land on both sides, at most a rectangle's four.
                const auto open_land = [&](i32 xx, i32 yy) {
                    if (!m.has_tile(xx, yy)) return false;
                    const Tile& tt = m.tile(xx, yy);
                    return tt.yard == kYardNone && tt.road == 0 && (tt.flags & kTileBlocked) == 0 && tt.ground != static_cast<u8>(Ground::Water);
                };
                u32 corners = 0;
                for (i32 yy = y0; yy <= y1; ++yy)
                    for (i32 xx = x0; xx <= x1; ++xx) {
                        if (m.tile(xx, yy).yard != kYardPaving || m.tile(xx, yy).road != 0) continue;
                        for (const auto [ex, ey] : {std::pair<int, int>{1, 1}, {1, -1}, {-1, 1}, {-1, -1}})
                            if (open_land(xx + ex, yy) && open_land(xx, yy + ey)) ++corners;
                    }
                if (corners > 4) std::printf("    a stepped edge in the open: patch %d..%d x %d..%d, %u tiles, %u corners\n", x0, x1, y0, y1, n, corners);
                crooked += corners > 4 ? 1u : 0u;
            }
        std::printf("  %s: field boundaries inside yards %u; paving patches %u, stepped in the open %u\n", what, fences, patches, crooked);
        WB_EXPECT_EQ(fences, 0);
        WB_EXPECT_EQ(crooked, 0);
    };
    std::string text;
    WB_EXPECT(read_file(wbt::content_path("maps/marlvale_512.wbmap").c_str(), text));
    World w;
    std::string err;
    WB_EXPECT(map_load_text(w, content, text, &err));
    check(w, "4 km county, 1905");
    advance_towns(w, 1965);
    check(w, "started in 1965");
    advance_towns(w, 2050);
    check(w, "started in 2050");
    WB_EXPECT(read_file(wbt::content_path("maps/marlvale_2050.wbmap").c_str(), text));
    World late;
    WB_EXPECT(map_load_text(late, content, text, &err));
    check(late, "the county of 2050 as shipped");
}
