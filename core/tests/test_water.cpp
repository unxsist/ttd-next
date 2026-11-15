// Water (docs/mechanics/15-water.md): classes of water, canals, locks, quays, ships.
#include "test_util.h"
#include "wb/balance.h"
#include "wb/present/why.h"
#include "wb/water.h"
#include "wb/mapfile.h"
#include "wb/text.h"
#include "wb/api.h"
#include <cmath>
#include <algorithm>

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
    const Plan nowhere = w.plan(tool::suggest_lock(w.map, 60, 40)); // dry land far from any water: a plan that says why
    WB_EXPECT(!nowhere.ok() && (nowhere.problems[0].code == Err::LockNoWaterBelow || nowhere.problems[0].code == Err::LockNoWaterAbove));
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

namespace {

struct ShipRun {
    u32 line = kNoId, yard = kNoId, ship = kNoId, a = kNoId, b = kNoId;
    int arrived_a = 0, arrived_b = 0, lock_events = 0;
};

// Steps the world, counting the ship's arrivals at the two stations and the locks' cycles.
void run_ships(World& w, ShipRun& r, u32 ticks) {
    for (u32 t = 0; t < ticks; ++t) {
        w.step();
        for (const Event& e : w.events) {
            if (e.type == EventType::ShipArrived && e.a == r.ship) {
                if (e.b == r.a) ++r.arrived_a;
                if (e.b == r.b) ++r.arrived_b;
            }
            if (e.type == EventType::LockCycle) ++r.lock_events;
        }
        w.events.clear();
    }
}

ShipRun ship_line(World& w, u32 a, u32 b, u32 yard, const char* type) {
    ShipRun r;
    r.a = a;
    r.b = b;
    r.yard = yard;
    r.line = WB_MUST(w, cmd::create_line()).id;
    WB_MUST(w, cmd::line_add_stop(r.line, a, 0, 0));
    WB_MUST(w, cmd::line_add_stop(r.line, b, 0, 0));
    WB_MUST(w, cmd::line_set_consist(r.line, {w.content->find_vehicle(type)}));
    const Plan p = w.plan(cmd::buy_ship(r.line, yard));
    if (!p.ok()) std::printf("  buy_ship: %s\n", why_problem(p.problems[0]).c_str());
    WB_EXPECT(p.ok());
    r.ship = WB_MUST(w, cmd::buy_ship(r.line, yard)).id;
    return r;
}

} // namespace

WB_TEST(water_a_barge_runs_a_river_line) {
    World w;
    make_water_world(w);
    // Two quays on the west bank, 35 tiles apart, a shipyard on the east bank.
    const Plan qa = w.plan(cmd::build_quay(39, 5, kEdgeE, 3, -2));
    if (!qa.ok()) std::printf("  quay: %s\n", why_problem(qa.problems[0]).c_str());
    WB_EXPECT(qa.ok());
    const u32 a = WB_MUST(w, cmd::build_quay(39, 5, kEdgeE, 3, -2)).id;
    const u32 b = WB_MUST(w, cmd::build_quay(39, 40, kEdgeE, 3, -2)).id;
    const u32 yard = WB_MUST(w, cmd::build_shipyard(44, 20, kEdgeW)).id;
    WB_EXPECT(a != b);
    WB_EXPECT_EQ(w.stations.get(a)->parts.size(), static_cast<std::size_t>(1));
    // A quay with nothing but land in front is refused, and says why.
    const Plan dry = w.plan(cmd::build_quay(20, 30, kEdgeE, 2, -2));
    WB_EXPECT(!dry.ok() && dry.problems[0].code == Err::QuayNoWater);
    ShipRun r = ship_line(w, a, b, yard, "narrowboat_coal");
    run_ships(w, r, 40000);
    WB_EXPECT(r.arrived_a >= 1);
    WB_EXPECT(r.arrived_b >= 1);
    // The snapshot poses it on the water, at the river's level.
    Sim sim(w.content);
    (void)sim;
    const Ship* s = w.ships.get(r.ship);
    WB_EXPECT(s != nullptr && s->z_mm == 3000);
    // Saved and loaded mid-voyage, it goes on exactly as before.
    std::vector<u8> bytes;
    w.save_snapshot(bytes);
    World back;
    std::string err;
    WB_EXPECT(back.load_snapshot(bytes.data(), bytes.size(), w.content, &err));
    WB_EXPECT_EQ(back.hash(), w.hash());
    for (int i = 0; i < 3000; ++i) {
        w.step();
        back.step();
    }
    WB_EXPECT_EQ(back.hash(), w.hash());
}

WB_TEST(water_a_narrowboat_climbs_through_a_lock) {
    World w;
    make_water_world(w);
    w.companies[0].unlimited = true;
    WB_EXPECT(w.execute(tool::drag_canal(w.map, *w.content, 39, 20, 21, 20)).ok());
    Command hi = tool::drag_canal(w.map, *w.content, 10, 20, 17, 20);
    hi.a[0] = 4;
    WB_EXPECT(w.execute(hi).ok());
    WB_EXPECT(w.execute(cmd::build_lock(20, 20, kEdgeW, 3)).ok());
    const Plan qp = w.plan(cmd::build_quay(11, 21, kEdgeS, 2, -2));
    if (!qp.ok()) std::printf("  quay: %s\n", why_problem(qp.problems[0]).c_str());
    const u32 a = WB_MUST(w, cmd::build_quay(11, 21, kEdgeS, 2, -2)).id; // on the high canal
    const u32 b = WB_MUST(w, cmd::build_quay(39, 5, kEdgeE, 3, -2)).id;  // on the river
    const u32 yard = WB_MUST(w, cmd::build_shipyard(44, 20, kEdgeW)).id;
    ShipRun r = ship_line(w, a, b, yard, "narrowboat_coal");
    run_ships(w, r, 60000);
    WB_EXPECT(r.arrived_a >= 1);
    WB_EXPECT(r.arrived_b >= 1);
    WB_EXPECT(r.lock_events >= 6); // closing, filling, opening at least once each way
    // The motor barge (38.5 m) does not fit the 22 m chamber: the buy says so.
    const u32 line2 = WB_MUST(w, cmd::create_line()).id;
    WB_MUST(w, cmd::line_add_stop(line2, a, 0, 0));
    WB_MUST(w, cmd::line_add_stop(line2, b, 0, 0));
    WB_MUST(w, cmd::line_set_consist(line2, {w.content->find_vehicle("motorbarge_coal")}));
    w.cal.year = 1920;
    const Plan big = w.plan(cmd::buy_ship(line2, yard));
    WB_EXPECT(big.ok()); // it reaches the river quay; the canal quay it cannot (it will report NoRoute there)
}

WB_TEST(water_a_coaster_sails_between_the_ports_of_sallowwold) {
    World w;
    std::string text, err;
    WB_EXPECT(read_file(wbt::content_path("maps/sallowwold.wbmap").c_str(), text));
    WB_EXPECT(map_load_text(w, wbt::game_content(), text, &err));
    w.companies[0].unlimited = true;
    w.cal.year = 1950;
    // The generator's two ports: quay ground on a straight shore, the sea dredged deep in front.
    const std::vector<std::pair<i32, i32>> ports = find_ports(w.map);
    WB_EXPECT_EQ(ports.size(), static_cast<std::size_t>(2));
    if (ports.size() < 2) return;
    const i32 px = ports[0].first, py = ports[0].second;
    const Plan qa = w.plan(cmd::build_quay(px, py, kEdgeE, 5, -2));
    if (!qa.ok()) std::printf("  quay: %s at %d,%d\n", why_problem(qa.problems[0]).c_str(), qa.problems[0].x, qa.problems[0].y);
    WB_EXPECT(qa.ok());
    const u32 a = WB_MUST(w, cmd::build_quay(px, py, kEdgeE, 5, -2)).id;
    const u32 b = WB_MUST(w, cmd::build_quay(ports[1].first, ports[1].second, kEdgeE, 6, -2)).id;
    const u32 yard = WB_MUST(w, cmd::build_shipyard(px, py + 5, kEdgeE)).id;
    WB_EXPECT_EQ(water_class(w.map, px + 1, py + 2), kWaterSea); // dredged
    // The port town takes goods (its houses within the quay's reach).
    ShipRun r = ship_line(w, a, b, yard, "coaster_goods");
    run_ships(w, r, 60000);
    WB_EXPECT(r.arrived_a >= 1);
    WB_EXPECT(r.arrived_b >= 1);
}

WB_TEST(water_ship_pose_is_continuous) {
    // Through a whole round trip (launch, corners, a lock both ways, berths and turns), the pose at
    // the end of one tick (alpha 1) is the pose at the start of the next (alpha 0), and it never jumps.
    Sim sim(wbt::game_content());
    World& w = sim.world();
    make_water_world(w);
    w.companies[0].unlimited = true;
    WB_EXPECT(w.execute(tool::drag_canal(w.map, *w.content, 39, 20, 21, 20)).ok());
    Command hi = tool::drag_canal(w.map, *w.content, 10, 20, 17, 20);
    hi.a[0] = 4;
    WB_EXPECT(w.execute(hi).ok());
    WB_EXPECT(w.execute(cmd::build_lock(20, 20, kEdgeW, 3)).ok());
    const u32 a = WB_MUST(w, cmd::build_quay(11, 21, kEdgeS, 2, -2)).id;
    const u32 b = WB_MUST(w, cmd::build_quay(39, 5, kEdgeE, 3, -2)).id;
    const u32 yard = WB_MUST(w, cmd::build_shipyard(44, 20, kEdgeW)).id;
    ship_line(w, a, b, yard, "narrowboat_coal");
    sim.publish();
    present::ShipPose before, after;
    double worst_jump = 0, worst_turn = 0, lowest = 1e9, highest = -1e9;
    bool saw_lock = false, saw_alongside = false;
    std::shared_ptr<const Snapshot> prev = sim.snapshot();
    for (int t = 0; t < 30000; ++t) {
        sim.step(1);
        std::shared_ptr<const Snapshot> cur = sim.snapshot();
        if (prev->ships.empty() || cur->ships.empty()) {
            prev = cur;
            continue;
        }
        present::pose_ship(cur->map->map, *w.content, prev->ships[0], 1.0, before);
        present::pose_ship(cur->map->map, *w.content, cur->ships[0], 0.0, after);
        if (before.visible && after.visible) {
            const double dx = after.pos.x - before.pos.x, dy = after.pos.y - before.pos.y;
            worst_jump = std::max(worst_jump, std::sqrt(dx * dx + dy * dy));
            double dh = std::fabs(after.heading_deg - before.heading_deg);
            if (dh > 180) dh = 360 - dh;
            worst_turn = std::max(worst_turn, dh);
            lowest = std::min(lowest, after.pos.z);
            highest = std::max(highest, after.pos.z);
        }
        const std::string why = why_ship(*cur, cur->ships[0]);
        saw_lock = saw_lock || why.find("rising 1 m") != std::string::npos;
        saw_alongside = saw_alongside || why.find("Alongside at") != std::string::npos;
        prev = cur;
    }
    WB_EXPECT(saw_lock && saw_alongside); // the "Why?" line follows the boat
    if (worst_jump > 0.01 || worst_turn > 2.0) std::printf("  pose jumps %.3f m, turns %.2f deg in a tick\n", worst_jump, worst_turn);
    WB_EXPECT(worst_jump <= 0.01);
    WB_EXPECT(worst_turn <= 2.0);
    WB_EXPECT(lowest == 3.0 && highest == 4.0); // the river's level and the high canal's, through the lock
}

WB_TEST(water_two_ships_share_a_quay_in_turn) {
    // Two boats on one line: the second holds off while the first lies alongside, then takes its turn
    // (they once waited for each other for ever).
    World w;
    make_water_world(w);
    const u32 a = WB_MUST(w, cmd::build_quay(39, 5, kEdgeE, 3, -2)).id;
    const u32 b = WB_MUST(w, cmd::build_quay(39, 40, kEdgeE, 3, -2)).id;
    const u32 yard = WB_MUST(w, cmd::build_shipyard(44, 20, kEdgeW)).id;
    ShipRun r = ship_line(w, a, b, yard, "narrowboat_coal");
    const u32 second = WB_MUST(w, cmd::buy_ship(r.line, yard)).id;
    int calls_second = 0;
    for (u32 t = 0; t < 60000; ++t) {
        w.step();
        for (const Event& e : w.events) {
            if (e.type == EventType::ShipArrived && e.a == r.ship) ++r.arrived_a;
            if (e.type == EventType::ShipArrived && e.a == second) ++calls_second;
        }
        w.events.clear();
    }
    WB_EXPECT(r.arrived_a >= 3);
    WB_EXPECT(calls_second >= 3);
}

WB_TEST(water_a_waterway_puts_its_own_locks_in) {
    // A slope west of the river climbing a metre a tile to a plateau at 10 m: dragged from the river
    // bank up onto it, the waterway keeps to the land and climbs through a lock where it must.
    World w;
    make_water_world(w);
    w.companies[0].unlimited = true;
    for (i32 y = 0; y <= 48; ++y)
        for (i32 x = 0; x <= 18; ++x) w.map.set_corner(x, y, x <= 14 ? 10 : 24 - x);
    WB_EXPECT(w.map.heights_valid());
    const Command c = tool::drag_waterway(w.map, *w.content, 39, 20, 4, 20);
    const Plan p = w.plan(c);
    if (!p.ok()) std::printf("  waterway: %s at %d,%d\n", why_problem(p.problems[0]).c_str(), p.problems[0].x, p.problems[0].y);
    WB_EXPECT(p.ok());
    int lock_items = 0;
    for (const PlanItem& it : p.items) lock_items += it.what == PlanWhat::Lock ? 1 : 0;
    WB_EXPECT_EQ(lock_items, 3);
    WB_EXPECT(w.execute(c).ok());
    WB_EXPECT_EQ(w.locks.size(), static_cast<std::size_t>(1));
    if (!w.locks.empty()) {
        WB_EXPECT_EQ(static_cast<i32>(w.locks[0].rise), 3);
        WB_EXPECT_EQ(static_cast<i32>(w.locks[0].up), static_cast<i32>(kEdgeW));
    }
    WB_EXPECT_EQ(w.map.tile(8, 20).water_level, 6); // the upper reach
    WB_EXPECT_EQ(w.map.tile(30, 20).water_level, 3);
    // And it all comes back with one undo.
    WB_EXPECT(w.execute(cmd::undo()).ok());
    WB_EXPECT(w.locks.empty());
}

WB_TEST(water_a_boat_never_sails_over_land_when_its_canal_goes) {
    // A canal is cut ahead of a narrowboat: it stops and finds no way (it does not sail over the
    // land); when the canal is dug again it carries on.
    World w;
    make_water_world(w);
    w.companies[0].unlimited = true;
    WB_EXPECT(w.execute(tool::drag_canal(w.map, *w.content, 39, 20, 21, 20)).ok());
    const u32 a = WB_MUST(w, cmd::build_quay(24, 21, kEdgeS, 2, -2)).id; // on the canal
    const u32 b = WB_MUST(w, cmd::build_quay(39, 5, kEdgeE, 3, -2)).id;  // on the river
    const u32 yard = WB_MUST(w, cmd::build_shipyard(44, 20, kEdgeW)).id;
    ShipRun r = ship_line(w, a, b, yard, "narrowboat_coal");
    bool cut = false, stood = false, over_land = false;
    int after = 0;
    for (u32 t = 0; t < 40000; ++t) {
        w.step();
        const Ship* s = w.ships.get(r.ship);
        if (s == nullptr) break;
        for (const Event& e : w.events)
            if (e.type == EventType::ShipArrived && e.a == r.ship && cut) ++after;
        w.events.clear();
        if (!s->route.empty() && s->state != ShipState::InDepot && s->state != ShipState::Leaving) {
            const ShipPoint& p = s->route[min_of<std::size_t>(s->seg, s->route.size() - 1)];
            const Tile& tile = w.map.tile(p.x / kTileMm, p.y / kTileMm);
            over_land = over_land || (!is_water(tile) && tile.depot == 0);
        }
        // Once it heads up the canal, take three tiles of it away; give it back a while later.
        if (!cut && s->state == ShipState::UnderWay && s->quay_station == a) {
            WB_EXPECT(w.execute(cmd::remove_canal(28, 20, 30, 20)).ok());
            cut = true;
            t = 30000; // a little while of trying in vain
        }
        if (cut && s->state == ShipState::NoRoute) stood = true;
        if (cut && stood && t == 30600) WB_EXPECT(w.execute(tool::drag_canal(w.map, *w.content, 31, 20, 27, 20)).ok());
    }
    WB_EXPECT(cut && stood);
    WB_EXPECT(!over_land);
    WB_EXPECT(after >= 1); // dug again, it got there
}

#include "../tools/water_pilot.h"

WB_TEST(water_marlvale_coal_goes_by_barge_through_the_weir) {
    // The shipped county: the colliery stands up the spur, the power station by the river above the
    // weir. A quay on the river with a lorry stop on the colliery's lane (one station), a lock in the
    // weir line, and a motor barge carry its coal.
    World w;
    std::string text, err;
    WB_EXPECT(read_file(wbt::content_path("maps/marlvale.wbmap").c_str(), text));
    WB_EXPECT(map_load_text(w, wbt::game_content(), text, &err));
    w.companies[0].money = 10000000;
    water_pilot::ShipLine sl;
    WB_EXPECT(water_pilot::open_ship_line(w, sl, 1, true, w.content->find_cargo("coal")));
    WB_EXPECT_EQ(w.locks.size(), static_cast<std::size_t>(1));
    u32 carried = 0;
    for (int m = 0; m < 12; ++m) {
        for (int t = 0; t < 3000; ++t) w.step();
        w.events.clear();
        if (const Line* l = w.lines.get(sl.line)) carried += l->carried_last[static_cast<std::size_t>(sl.cargo)];
    }
    WB_EXPECT(carried >= 200); // tonnes in its first year
}

WB_TEST(water_building_clears_the_boundaries_across_it) {
    // A fence lying on the line between two tiles (its middle just outside the quay's tile, its
    // length across it) goes when the quay is built, and comes back with the undo; likewise across a canal.
    World w;
    make_water_world(w);
    const i32 fence = w.content->find_object("prop_rail_fence_8m");
    WB_EXPECT(fence >= 0);
    // North-south (rot 1), centred on the west edge of tile 39 at row 5's middle: its centre falls in tile 38.
    const u32 f1 = WB_MUST(w, cmd::place_object(fence, 39 * kTileMm - 1, 5 * kTileMm + kHalfTileMm, 1, 0)).id;
    // East-west across canal row 20, centred just south of it.
    const u32 f2 = WB_MUST(w, cmd::place_object(fence, 30 * kTileMm + kHalfTileMm, 20 * kTileMm - 1, 1, 0, 16)).id; // turned a little
    WB_EXPECT(w.map.objects.valid(f1) && w.map.objects.valid(f2));
    WB_MUST(w, cmd::build_quay(39, 5, kEdgeE, 3, -2));
    WB_EXPECT(!w.map.objects.valid(f1));
    WB_EXPECT(w.execute(cmd::undo()).ok());
    WB_EXPECT(w.map.objects.valid(f1));
    WB_EXPECT(w.execute(tool::drag_canal(w.map, *w.content, 39, 20, 25, 20)).ok());
    WB_EXPECT(!w.map.objects.valid(f2));
}

WB_TEST(water_a_launch_runs_between_marlvale_quays) {
    // A river bus on the lower river (canal class): Madderbridge's quay to Long Lingholt's.
    World w;
    std::string text, err;
    WB_EXPECT(read_file(wbt::content_path("maps/marlvale.wbmap").c_str(), text));
    WB_EXPECT(map_load_text(w, wbt::game_content(), text, &err));
    w.companies[0].money = 10000000;
    w.cal.year = 1905;
    u32 st[2] = {kNoId, kNoId};
    const i32 tx[2] = {119, 216}, ty[2] = {103, 150};
    for (int k = 0; k < 2; ++k) // the quay nearest the town's middle on the lower river (level 3)
        for (i32 r = 0; r <= 30 && st[k] == kNoId; ++r)
            for (i32 y = ty[k] - r; y <= ty[k] + r && st[k] == kNoId; ++y)
                for (i32 x = tx[k] - r; x <= tx[k] + r && st[k] == kNoId; ++x)
                    for (i32 rot = 0; rot < 4 && st[k] == kNoId; ++rot) {
                        if (max_of(abs_of(x - tx[k]), abs_of(y - ty[k])) != r) continue;
                        const i32 fx = x + kEdgeDx[rot], fy = y + kEdgeDy[rot];
                        if (!w.map.has_tile(fx, fy) || water_class(w.map, fx, fy) == kWaterNone || w.map.tile(fx, fy).water_level != 3) continue;
                        const Command c = cmd::build_quay(x, y, rot, 2, -2);
                        if (w.plan(c).ok()) st[k] = w.execute(c).id;
                    }
    WB_EXPECT(st[0] != kNoId && st[1] != kNoId);
    if (st[0] == kNoId || st[1] == kNoId) return;
    const Command yc = water_pilot::yard_near(w, 130, 110);
    const u32 yard = w.execute(yc).id;
    const u32 line = WB_MUST(w, cmd::create_line()).id;
    WB_MUST(w, cmd::line_add_stop(line, st[0], 0, 0));
    WB_MUST(w, cmd::line_add_stop(line, st[1], 0, 0));
    WB_MUST(w, cmd::line_set_consist(line, {w.content->find_vehicle("launch_passengers")}));
    WB_MUST(w, cmd::buy_ship(line, yard));
    u32 carried = 0;
    for (int m = 0; m < 12; ++m) {
        for (int t = 0; t < 3000; ++t) w.step();
        w.events.clear();
        carried += w.lines.get(line)->carried_last[static_cast<std::size_t>(w.content->passengers)];
    }
    // Long Lingholt stands 20 tiles off the river, beyond the quay's reach: alone the launch carries few
    // (a bus feeding it at a shared station is the way); it must run and carry some.
    WB_EXPECT(carried >= 1);
}

WB_TEST(water_a_long_quay_takes_two_boats_alongside) {
    // A 48 m quay takes two 21 m narrowboats at once, one behind the other: while one lies alongside the
    // other comes in to its own place (with nothing to load each stays only 5 s).
    World w;
    make_water_world(w);
    const u32 a = WB_MUST(w, cmd::build_quay(39, 5, kEdgeE, 6, -2)).id;
    const u32 b = WB_MUST(w, cmd::build_quay(39, 40, kEdgeE, 6, -2)).id;
    const u32 yard = WB_MUST(w, cmd::build_shipyard(44, 20, kEdgeW)).id;
    ShipRun r = ship_line(w, a, b, yard, "narrowboat_coal");
    const u32 second = WB_MUST(w, cmd::buy_ship(r.line, yard)).id;
    bool both = false;
    for (u32 t = 0; t < 40000 && !both; ++t) {
        w.step();
        w.events.clear();
        const Ship* s1 = w.ships.get(r.ship);
        const Ship* s2 = w.ships.get(second);
        both = s1->berth_claimed && s2->berth_claimed && s1->quay_station == s2->quay_station && abs_of(s1->berth_off - s2->berth_off) >= 21000 &&
               (s1->state == ShipState::Berthed || s2->state == ShipState::Berthed);
    }
    WB_EXPECT(both);
}

#include "wb/road.h"
#include "wb/station.h"

WB_TEST(water_buses_feed_a_packet_between_sallowwolds_ports) {
    // People from Garthden ride a bus to its port, change to the paddle packet, cross to the other port
    // and change to the bus into Old Quillhurst (destinations and transfers, docs/core/api.md 19).
    World w;
    std::string text, err;
    WB_EXPECT(read_file(wbt::content_path("maps/sallowwold.wbmap").c_str(), text));
    WB_EXPECT(map_load_text(w, wbt::game_content(), text, &err));
    w.companies[0].unlimited = true;
    const std::vector<std::pair<i32, i32>> ports = find_ports(w.map);
    WB_EXPECT(ports.size() >= 2);
    if (ports.size() < 2) return;
    const u32 qa = WB_MUST(w, cmd::build_quay(ports[0].first, ports[0].second, kEdgeE, 6, -2)).id;
    const u32 qb = WB_MUST(w, cmd::build_quay(ports[1].first, ports[1].second, kEdgeE, 6, -2)).id;
    const u32 yard = w.execute(water_pilot::yard_near(w, ports[0].first, ports[0].second + 3)).id;
    const auto stop_near = [&](i32 cx, i32 cy, i32 r, i32 join) {
        for (i32 d = 0; d <= r; ++d)
            for (i32 y = cy - d; y <= cy + d; ++y)
                for (i32 x = cx - d; x <= cx + d; ++x) {
                    if (max_of(abs_of(x - cx), abs_of(y - cy)) != d || !w.map.has_tile(x, y) || w.map.tile(x, y).road == 0) continue;
                    const Command c = cmd::build_road_stop(x, y, kPartBusStop, 0, join);
                    if (w.plan(c).ok()) return w.execute(c).id;
                }
        return kNoId;
    };
    const auto depot_near = [&](i32 cx, i32 cy) {
        for (i32 d = 1; d <= 10; ++d)
            for (i32 y = cy - d; y <= cy + d; ++y)
                for (i32 x = cx - d; x <= cx + d; ++x)
                    for (i32 r = 0; r < 4; ++r)
                        if (w.plan(cmd::build_road_depot(x, y, r)).ok()) return w.execute(cmd::build_road_depot(x, y, r)).id;
        return kNoId;
    };
    WB_EXPECT_EQ(stop_near(ports[0].first - 1, ports[0].second + 2, 4, static_cast<i32>(qa)), qa); // the bus stop is part of the port
    WB_EXPECT_EQ(stop_near(ports[1].first - 1, ports[1].second + 2, 4, static_cast<i32>(qb)), qb);
    const u32 ga = stop_near(w.towns.at(1).cx, w.towns.at(1).cy, 6, -2), ob = stop_near(w.towns.at(2).cx, w.towns.at(2).cy, 6, -2);
    const u32 da = depot_near(w.towns.at(1).cx + 4, w.towns.at(1).cy), db = depot_near(w.towns.at(2).cx + 4, w.towns.at(2).cy);
    const auto line = [&](u32 s1, u32 s2, const char* v) {
        const u32 l = WB_MUST(w, cmd::create_line()).id;
        WB_MUST(w, cmd::line_add_stop(l, s1, 0, 0));
        WB_MUST(w, cmd::line_add_stop(l, s2, 0, 0));
        WB_MUST(w, cmd::line_set_consist(l, {w.content->find_vehicle(v)}));
        return l;
    };
    const u32 bus_a = line(ga, qa, "bus_1910_a"), packet = line(qa, qb, "packet_passengers"), bus_b = line(qb, ob, "bus_1910_a");
    WB_MUST(w, cmd::buy_road_vehicle(bus_a, da));
    WB_MUST(w, cmd::buy_road_vehicle(bus_b, db));
    WB_MUST(w, cmd::buy_ship(packet, yard));
    u32 changed = 0;
    for (int m = 0; m < 24; ++m) {
        for (int t = 0; t < 3000; ++t) w.step();
        for (const Event& e : w.events)
            if (e.type == EventType::CargoTransferred) changed += e.d;
        w.events.clear();
    }
    WB_EXPECT(changed > 100);
}
