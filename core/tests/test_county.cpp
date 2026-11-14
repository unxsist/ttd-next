// The county a new game starts on: content/maps/marlvale.wbmap, made from a seed by
// tools/mapgen/county.cpp (docs/core/county.md). What the game and the engine rely on.
// (That the file is exactly what its seed gives is the test `county_matches_its_seed`.)
#include <algorithm>
#include <cstdlib>
#include <string>
#include <vector>

#include "test_util.h"

using namespace wb;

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
}

// The same county a hundred and forty-five years on: content/maps/marlvale_2050.wbmap, from the
// same seed with --era 2050 (docs/core/county.md, "2050"). The land and the river of 1905 to the
// corner; the market town four times the size, built with the houses of 2050; no track.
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
    WB_EXPECT(people_now > 4800 && people_now < 6600); // asked for: about 6,000; the level ground carries a little over 5,000
    // The houses of 2050 are there, each kind; the old church and the old bridge still stand.
    int flats = 0, terraces = 0, corner_houses = 0, halls = 0, infill = 0, churches = 0, bridge = 0, figures = 0;
    for (u32 i = 0; i < now.map.objects.slot_count(); ++i) {
        if (!now.map.objects.alive_at(i)) continue;
        const std::string& id = now.content->objects[now.map.objects.at(i).type].id;
        flats += id == "building_2050_apartments_a" ? 1 : 0;
        terraces += id == "building_2050_terrace_a" ? 1 : 0;
        corner_houses += id == "building_2050_corner_a" ? 1 : 0;
        halls += id == "building_2050_market_a" ? 1 : 0;
        infill += id == "building_2050_infill_a" ? 1 : 0;
        churches += id == "church_a" ? 1 : 0;
        bridge += id == "bridge_road_stone_a" ? 1 : 0;
        figures += id.rfind("person_", 0) == 0 ? 1 : 0;
    }
    WB_EXPECT(flats > 60 && terraces > 100 && corner_houses > 8 && infill > 40);
    WB_EXPECT_EQ(halls, 1);
    WB_EXPECT(churches == 3 && bridge == 1);
    WB_EXPECT(figures > 1500); // about three times the people about in 1905
    WB_EXPECT(now.map.objects.live_count() > 20000 && now.map.objects.live_count() < 64000);
}
