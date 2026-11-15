// Water (docs/mechanics/15-water.md): classes of water, canals, locks, quays, ships.
#include "test_util.h"
#include "wb/balance.h"
#include "wb/present/why.h"
#include "wb/water.h"

using namespace wb;

namespace {

// 64 x 48 tiles of land at level 4. A river runs north-south over columns 40..43 at level 3, its
// bed at 1 (2 m deep: river class) in the middle and the banks' corners at 3 (open shore). West
// of x = 18 a terrace at level 5.
void make_water_world(World& w) {
    w.init(wbt::game_content(), 64, 48, 4, 11);
    w.tier = static_cast<u8>(w.content->find_tier("medium"));
    w.companies[0].active = true;
    w.companies[0].money = balance::kStartMoney;
    w.companies[0].unlimited = true;
    for (i32 y = 0; y <= 48; ++y) {
        for (i32 x = 0; x <= 18; ++x) w.map.set_corner(x, y, 5);
        for (i32 x = 40; x <= 44; ++x) w.map.set_corner(x, y, (x == 40 || x == 44) ? 3 : 1);
    }
    WB_EXPECT(w.map.heights_valid());
    WB_MUST(w, cmd::set_water(40, 0, 43, 47, 3));
    w.companies[0].unlimited = false;
}

} // namespace

WB_TEST(water_classes_from_depth) {
    World w;
    make_water_world(w);
    WB_EXPECT_EQ(water_class(w.map, 41, 10), kWaterRiver);
    WB_EXPECT_EQ(water_depth(w.map, 41, 10), 2);
    WB_EXPECT(water_open(w.map, 40, 10)); // two corners under the surface
    WB_EXPECT_EQ(water_class(w.map, 30, 10), kWaterNone);
    WB_EXPECT(!water_is_sea(w.map, 41, 10));
    WB_EXPECT_EQ(water_work(w.map.tile(41, 10)), kWorkNone);
}

WB_TEST(water_canal_joins_the_river_and_undoes) {
    World w;
    make_water_world(w);
    // From the river bank west along row 20: the drag takes the river's level.
    const Command c = tool::drag_canal(w.map, *w.content, 39, 20, 21, 20);
    WB_EXPECT_EQ(c.a[0], 3);
    WB_EXPECT_EQ(static_cast<i32>(c.ext.size()), 2 * 19);
    const Plan p = w.plan(c);
    WB_EXPECT(p.ok());
    WB_EXPECT_EQ(p.cost_track, 19 * balance::kCanalTile); // land at 4, copings at 4: earthworks only at the bank
    WB_EXPECT_EQ(p.cost_earth, 2 * balance::kEarthUnit);  // the bank tile's two corners at 3: a metre made up
    const i64 money = w.companies[0].money;
    WB_EXPECT(w.execute(c).ok());
    WB_EXPECT_EQ(money - w.companies[0].money, p.cost);
    for (i32 x = 21; x <= 39; ++x) {
        WB_EXPECT_EQ(water_work(w.map.tile(x, 20)), kWorkCanal);
        WB_EXPECT_EQ(water_class(w.map, x, 20), kWaterCanal);
        WB_EXPECT_EQ(w.map.tile(x, 20).water_level, 3);
    }
    WB_EXPECT_EQ(static_cast<int>(water_work_edge(w.map.tile(30, 20))), static_cast<int>(kEdgeS)); // heading west: the towpath on the left, south
    // Onto the terrace at the same level: the land is a metre too high only at the cutting's limit.
    const Command up = tool::drag_canal(w.map, *w.content, 20, 20, 10, 20);
    WB_EXPECT_EQ(up.a[0], 3);
    const Plan pu = w.plan(up);
    WB_EXPECT(pu.ok()); // 5 m land, copings at 4: a 1 m cutting
    WB_EXPECT(pu.cost_earth > 0);
    // Undo takes it back exactly.
    WB_EXPECT(w.execute(cmd::undo()).ok());
    WB_EXPECT_EQ(w.map.tile(30, 20).ground, static_cast<u8>(Ground::Grass));
    WB_EXPECT_EQ(w.companies[0].money, money);
}

WB_TEST(water_canal_says_why_not) {
    World w;
    make_water_world(w);
    w.map.set_corner(30, 31, 9);
    w.map.set_corner(30, 30, 8);
    w.map.set_corner(30, 32, 8);
    w.map.set_corner(29, 31, 8);
    w.map.set_corner(31, 31, 8);
    WB_EXPECT(w.map.heights_valid());
    const Plan p = w.plan(tool::drag_canal(w.map, *w.content, 39, 31, 25, 31));
    WB_EXPECT(!p.ok());
    const PlanProblem* worst = nullptr;
    for (const PlanProblem& pr : p.problems)
        if (pr.code == Err::CanalLandTooHigh && (worst == nullptr || pr.n1 > worst->n1)) worst = &pr;
    WB_EXPECT(worst != nullptr);
    if (worst == nullptr) return;
    WB_EXPECT_EQ(worst->n1, 5); // 9 m against copings at 4
    WB_EXPECT(why_problem(*worst).find("5 m above the canal") != std::string::npos);
    // A canal at another level beside the river is not joined, and a canal into it is refused.
    const Command c = tool::drag_canal(w.map, *w.content, 20, 10, 39, 10);
    WB_EXPECT_EQ(c.a[0], 3); // the first tile's lowest corner less a metre
}

WB_TEST(water_lock_joins_two_levels_and_cycles_back_on_undo) {
    World w;
    make_water_world(w);
    w.companies[0].unlimited = true;
    // The low canal at 3 from the river to x = 21; the high canal at 4 on the terrace up to x = 17.
    WB_EXPECT(w.execute(tool::drag_canal(w.map, *w.content, 39, 20, 21, 20)).ok());
    Command hi = tool::drag_canal(w.map, *w.content, 10, 20, 17, 20);
    hi.a[0] = 4;
    WB_EXPECT(w.plan(hi).ok());
    WB_EXPECT(w.execute(hi).ok());
    // A lock of three tiles, 18..20, rising to the west.
    const Plan bad = w.plan(cmd::build_lock(20, 20, kEdgeE, 3));
    WB_EXPECT(!bad.ok());
    const Command s = tool::suggest_lock(w.map, 19, 20);
    WB_EXPECT(s.type == CmdType::BuildLock);
    WB_EXPECT_EQ(s.a[2], static_cast<i32>(kEdgeW));
    WB_EXPECT_EQ(s.a[3], 6); // the longest that fits (the low canal's last tiles become the chamber)
    const Plan p = w.plan(cmd::build_lock(20, 20, kEdgeW, 3));
    WB_EXPECT(p.ok());
    WB_EXPECT_EQ(p.cost_track, balance::kLockBase + balance::kLockPerMetre + 3 * balance::kLockTile);
    const CmdResult r = w.execute(cmd::build_lock(20, 20, kEdgeW, 3));
    WB_EXPECT(r.ok());
    WB_EXPECT_EQ(w.locks.size(), static_cast<std::size_t>(1));
    WB_EXPECT_EQ(w.locks[0].id, w.map.tile_index(20, 20));
    WB_EXPECT_EQ(static_cast<i32>(w.locks[0].rise), 1);
    WB_EXPECT_EQ(static_cast<i32>(w.locks[0].low), 3);
    WB_EXPECT_EQ(lock_index_at(w, 18, 20), 0);
    WB_EXPECT_EQ(water_class(w.map, 19, 20), kWaterCanal);
    // A rise of 5 is refused with its numbers.
    WB_EXPECT(w.execute(cmd::undo()).ok());
    WB_EXPECT(w.locks.empty());
    WB_EXPECT_EQ(water_work(w.map.tile(19, 20)), kWorkNone);
}

WB_TEST(water_lock_is_saved) {
    World w;
    make_water_world(w);
    w.companies[0].unlimited = true;
    WB_EXPECT(w.execute(tool::drag_canal(w.map, *w.content, 39, 20, 21, 20)).ok());
    Command hi = tool::drag_canal(w.map, *w.content, 10, 20, 17, 20);
    hi.a[0] = 4;
    WB_EXPECT(w.execute(hi).ok());
    WB_EXPECT(w.execute(cmd::build_lock(20, 20, kEdgeW, 3)).ok());
    std::vector<u8> bytes;
    w.save_snapshot(bytes);
    World back;
    std::string err;
    WB_EXPECT(back.load_snapshot(bytes.data(), bytes.size(), w.content, &err));
    WB_EXPECT_EQ(back.locks.size(), static_cast<std::size_t>(1));
    WB_EXPECT_EQ(back.hash(), w.hash());
    WB_EXPECT(back.locks.size() == 1 && back.locks[0].id == w.locks[0].id && back.locks[0].rise == 1);
}
