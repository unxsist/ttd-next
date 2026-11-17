// Night 3, core 1: roads the player builds, road stops and depots, road vehicles on lines
// (docs/core/api.md 20, docs/mechanics/14-road-vehicles.md section 7).
#include <algorithm>
#include <chrono>
#include <cmath>
#include <memory>

#include "test_util.h"
#include "wb/api.h"
#include "wb/road.h"
#include "wb/tool.h"
#include "wb/present/road_geom.h"
#include "wb/present/why.h"

using namespace wb;

namespace {

constexpr i32 kLand = 4;
constexpr i32 kRow = 16;

// The game content with two road vehicles added: a bus and a coal lorry.
ContentPtr road_content() {
    static ContentPtr content;
    if (content != nullptr) return content;
    auto c = std::make_shared<Content>(*wbt::game_content());
    VehicleType bus;
    bus.id = "test_bus";
    bus.name = "Test bus";
    bus.asset = "bus_1932_dd_a";
    bus.mode = kModeRoad;
    bus.role = VehicleRole::Coach;
    bus.length_mm = 8565;
    bus.mass_kg = 7000;
    bus.power_w = 60000;
    bus.tractive_n = 25000;
    bus.max_speed_mm_s = 13889;
    bus.brake_mm_s2 = 1500;
    bus.guide_front_mm = 1200;
    bus.guide_rear_mm = 6200;
    bus.price = 3500;
    bus.running_cost = 900;
    bus.cargo = static_cast<i16>(c->passengers);
    bus.capacity = 48;
    c->vehicles.push_back(bus);
    VehicleType lorry = bus;
    lorry.id = "test_lorry_coal";
    lorry.asset = "lorry_1932_a";
    lorry.length_mm = 6696;
    lorry.cargo = static_cast<i16>(c->find_cargo("coal"));
    lorry.capacity = 6;
    c->vehicles.push_back(lorry);
    content = c;
    return content;
}

void add_town(World& w, const char* name, i32 cx, i32 cy) {
    WB_MUST(w, cmd::create_town(cx, cy, name));
    const char* kinds[3] = {"house_cottage_a", "house_terrace_a", "house_cottage_b"};
    int n = 0;
    for (i32 y = cy - 6; y <= cy + 6; y += 2) {
        if (y == kRow || y == kRow + 1) continue;
        for (i32 x = cx - 5; x <= cx + 5; x += 2) {
            const int type = w.content->find_object(kinds[n % 3]);
            WB_MUST(w, cmd::place_object(type, x * kTileMm + kHalfTileMm, y * kTileMm + kHalfTileMm, 0, static_cast<i32>(n)));
            ++n;
        }
    }
}

struct RoadGame {
    World w;
    u32 west = kNoId;
    u32 east = kNoId;
    u32 depot = kNoId;
    u32 line = kNoId;
    u32 bus = kNoId;
};

Plan expect_plan_ok(World& w, const Command& c, const char* what) {
    const Plan p = w.plan(c);
    if (!p.ok()) std::printf("  %s: %s at %d,%d\n", what, err_text(p.problems[0].code), p.problems[0].x, p.problems[0].y);
    WB_EXPECT(p.ok());
    return p;
}

// A plain 72 x 32 with two towns and a road between them, a bus stop in each, a road depot.
void make_road_game(RoadGame& g) {
    World& w = g.w;
    ContentPtr content = road_content();
    w.init(content, 72, 32, kLand, 11);
    w.tier = static_cast<u8>(content->find_tier("medium"));
    w.companies[0].money = 200000;
    add_town(w, "Ashby", 12, kRow);
    add_town(w, "Brandon", 58, kRow);
    WB_MUST(w, cmd::set_rules(1));
    w.companies[0].unlimited = false;
    const Command road = tool::drag_road(w.map, 4, kRow, 66, kRow);
    const Plan rp = expect_plan_ok(w, road, "road");
    WB_EXPECT_EQ(rp.items.size(), 63u);
    WB_EXPECT_EQ(rp.cost, 61 * 2 * road_balance::kPriceArm[kRoadStreet] + 2 * road_balance::kPriceArm[kRoadStreet]);
    const i64 before = w.companies[0].money;
    WB_MUST(w, road);
    WB_EXPECT_EQ(before - w.companies[0].money, rp.cost);
    WB_EXPECT_EQ(road_edges(w.map.tile(30, kRow).road), 2 | 8);
    WB_EXPECT_EQ(w.map.tile(30, kRow).owner, 0);
    g.west = WB_MUST(w, cmd::build_road_stop(12, kRow, kPartBusStop, 0)).id;
    g.east = WB_MUST(w, cmd::build_road_stop(58, kRow, kPartBusStop, 0)).id;
    WB_EXPECT(g.west != g.east && w.stations.get(g.west) != nullptr);
    g.depot = WB_MUST(w, cmd::build_road_depot(20, kRow + 1, kEdgeS)).id;
    WB_EXPECT((road_edges(w.map.tile(20, kRow).road) & (1u << kEdgeN)) != 0);
    g.line = WB_MUST(w, cmd::create_line()).id;
    WB_MUST(w, cmd::line_add_stop(g.line, g.west, 0, 0));
    WB_MUST(w, cmd::line_add_stop(g.line, g.east, 0, 0));
    WB_MUST(w, cmd::line_set_consist(g.line, {content->find_vehicle("test_bus")}));
    WB_EXPECT_EQ(w.lines.get(g.line)->mode, kModeRoad);
    g.bus = WB_MUST(w, cmd::buy_road_vehicle(g.line, g.depot)).id;
}

} // namespace

WB_TEST(road_drag_builds_a_road_that_joins_and_is_priced) {
    RoadGame g;
    make_road_game(g);
    World& w = g.w;
    // Dragging along what is there is free; a road across the first one makes a junction.
    const Plan again = w.plan(tool::drag_road(w.map, 10, kRow, 20, kRow));
    WB_EXPECT(again.ok());
    WB_EXPECT_EQ(again.cost, 0);
    WB_MUST(w, tool::drag_road(w.map, 30, kRow - 4, 30, kRow + 4));
    WB_EXPECT_EQ(road_edges(w.map.tile(30, kRow).road), 15);
    // A stop cannot stand on the junction; a town's house is in the way of a road.
    WB_EXPECT(w.plan(cmd::build_road_stop(30, kRow, kPartBusStop, 0)).first_error() == Err::RoadJunction);
    WB_EXPECT(w.plan(cmd::build_road_stop(31, kRow + 3, kPartBusStop, 0)).first_error() == Err::NotARoad);
    WB_EXPECT(w.plan(tool::drag_road(w.map, 7, kRow - 6, 7, kRow - 2)).first_error() == Err::ObjectInTheWay);
    // Removing: the company's own arms only, a fifth back; undo puts it back exactly.
    const u64 h0 = w.hash();
    const Plan rm = w.plan(tool::drag_road_remove(w.map, 30, kRow + 1, 30, kRow + 4));
    WB_EXPECT(rm.ok());
    WB_EXPECT(rm.cost < 0);
    WB_MUST(w, tool::drag_road_remove(w.map, 30, kRow + 1, 30, kRow + 4));
    WB_EXPECT_EQ(road_edges(w.map.tile(30, kRow + 2).road), 0);
    WB_MUST(w, cmd::undo());
    WB_EXPECT_EQ(w.hash(), h0);
}

WB_TEST(road_stops_are_parts_of_a_station) {
    RoadGame g;
    make_road_game(g);
    World& w = g.w;
    const Station* st = w.stations.get(g.west);
    WB_EXPECT_EQ(st->parts.size(), 1u);
    WB_EXPECT_EQ(st->parts[0].kind, kPartBusStop);
    WB_EXPECT_EQ(st->parts[0].rot, 1); // the road runs east-west
    WB_EXPECT(st->tiles.empty());
    // A lorry bay beside the road two tiles on joins the same station; the road in front gains its arm.
    const u32 joined = WB_MUST(w, cmd::build_road_stop(14, kRow - 1, kPartLorryBay, kEdgeN)).id;
    WB_EXPECT_EQ(joined, g.west);
    WB_EXPECT_EQ(w.stations.get(g.west)->parts.size(), 2u);
    WB_EXPECT((road_edges(w.map.tile(14, kRow).road) & (1u << kEdgeS)) != 0);
    // -2 asks for a new station.
    const u32 apart = WB_MUST(w, cmd::build_road_stop(16, kRow, kPartLorryStop, 0, -2)).id;
    WB_EXPECT(apart != g.west);
    // Undo takes the part back out of its station; the station stays with its first part.
    WB_MUST(w, cmd::undo());
    WB_EXPECT(w.stations.get(apart) == nullptr);
    WB_MUST(w, cmd::undo());
    WB_EXPECT_EQ(w.stations.get(g.west)->parts.size(), 1u);
    // The houses round the stop are in its reach: it accepts passengers.
    for (int t = 0; t < 400; ++t) w.step();
    WB_EXPECT(w.stations.get(g.west)->cargo[w.content->passengers].accepted);
}

WB_TEST(a_bus_runs_its_line_and_earns) {
    RoadGame g;
    make_road_game(g);
    World& w = g.w;
    w.events.clear();
    u32 arrivals_west = 0, arrivals_east = 0, delivered = 0;
    i64 income = 0;
    for (int t = 0; t < 30 * 600; ++t) {
        w.step();
        for (const Event& e : w.events) {
            if (e.type == EventType::RoadVehicleArrived && e.b == g.west) ++arrivals_west;
            if (e.type == EventType::RoadVehicleArrived && e.b == g.east) ++arrivals_east;
            if (e.type == EventType::CargoDelivered && e.mode == kModeRoad) {
                delivered += e.d;
                income += e.value;
            }
        }
        w.events.clear();
    }
    const RoadVehicle* bus = w.road_vehicles.get(g.bus);
    WB_EXPECT(bus != nullptr);
    if (bus == nullptr) return;
    std::printf("  bus: arrivals west %u east %u, delivered %u, income %lld, state %d\n", arrivals_west, arrivals_east, delivered, static_cast<long long>(income),
                static_cast<int>(bus->state));
    const Station* sw = w.stations.get(g.west);
    std::printf("  west: waiting %u accepted %d points %u rating %d; bus cargo loads %zu\n", sw->cargo[w.content->passengers].waiting, sw->cargo[w.content->passengers].accepted ? 1 : 0,
                sw->cargo[w.content->passengers].accept_points, sw->cargo[w.content->passengers].rating, bus->cargo.size());
    WB_EXPECT(arrivals_west >= 3);
    WB_EXPECT(arrivals_east >= 3);
    WB_EXPECT(delivered > 0);
    WB_EXPECT(income > 0);
    WB_EXPECT(bus->ever_left);
}

WB_TEST(buses_queue_and_never_overlap) {
    RoadGame g;
    make_road_game(g);
    World& w = g.w;
    for (int k = 0; k < 3; ++k) WB_MUST(w, cmd::buy_road_vehicle(g.line, g.depot));
    u32 queued = 0;
    for (int t = 0; t < 30 * 400; ++t) {
        w.step();
        // No two vehicles' fronts within a car length on one step of the same lane.
        for (u32 i = 0; i < w.road_vehicles.slot_count(); ++i) {
            if (!w.road_vehicles.alive_at(i)) continue;
            const RoadVehicle& a = w.road_vehicles.at(i);
            if (a.state == RoadState::Queued) ++queued;
            if (a.state == RoadState::InDepot || a.path.empty()) continue;
            for (u32 j = i + 1; j < w.road_vehicles.slot_count(); ++j) {
                if (!w.road_vehicles.alive_at(j)) continue;
                const RoadVehicle& b = w.road_vehicles.at(j);
                if (b.state == RoadState::InDepot || b.path.empty()) continue;
                const RoadStep& sa = a.path[a.head_idx];
                const RoadStep& sb = b.path[b.head_idx];
                if (sa.tile == sb.tile && sa.entry == sb.entry && sa.exit == sb.exit && sa.move == kMoveStraight) WB_EXPECT(abs_of(a.head_off - b.head_off) >= 1500);
            }
        }
    }
    WB_EXPECT(queued > 0);
}

WB_TEST(a_road_game_saves_and_loads_identically) {
    RoadGame g;
    make_road_game(g);
    World& w = g.w;
    WB_MUST(w, cmd::buy_road_vehicle(g.line, g.depot));
    for (int t = 0; t < 30 * 90; ++t) w.step();
    std::vector<u8> bytes;
    w.save_snapshot(bytes);
    World copy;
    std::string err;
    WB_EXPECT(copy.load_snapshot(bytes.data(), bytes.size(), w.content, &err));
    WB_EXPECT_EQ(copy.hash(), w.hash());
    for (int t = 0; t < 30 * 120; ++t) {
        w.step();
        copy.step();
    }
    WB_EXPECT_EQ(copy.hash(), w.hash());
    WB_EXPECT_EQ(copy.road_vehicles.live_count(), 2u);
}

WB_TEST(a_bus_is_sent_to_its_depot_and_sold) {
    RoadGame g;
    make_road_game(g);
    World& w = g.w;
    for (int t = 0; t < 30 * 60; ++t) w.step();
    WB_MUST(w, cmd::road_vehicle_to_depot(g.bus));
    bool in = false;
    for (int t = 0; t < 30 * 240 && !in; ++t) {
        w.step();
        in = w.road_vehicles.get(g.bus)->state == RoadState::InDepot;
    }
    WB_EXPECT(in);
    const Plan sell = w.plan(cmd::sell_road_vehicle(g.bus));
    WB_EXPECT(sell.ok());
    WB_EXPECT(sell.cost < 0);
    WB_MUST(w, cmd::sell_road_vehicle(g.bus));
    WB_EXPECT(w.road_vehicles.get(g.bus) == nullptr);
}

WB_TEST(a_road_line_needs_stops_for_its_cargo) {
    RoadGame g;
    make_road_game(g);
    World& w = g.w;
    const u32 line = WB_MUST(w, cmd::create_line()).id;
    WB_MUST(w, cmd::line_add_stop(line, g.west, 0, 0));
    WB_MUST(w, cmd::line_add_stop(line, g.east, 0, 0));
    WB_MUST(w, cmd::line_set_consist(line, {w.content->find_vehicle("test_lorry_coal")}));
    const Err why = w.plan(cmd::buy_road_vehicle(line, g.depot)).first_error();
    WB_EXPECT(why == Err::NoStopForCargo);
    if (why != Err::NoStopForCargo) std::printf("  got %s\n", err_text(why));
    // Mixing modes in a consist is refused; a road line runs one vehicle.
    WB_EXPECT(w.validate(cmd::line_set_consist(line, {w.content->find_vehicle("test_bus"), w.content->find_vehicle("coach_a")})).err == Err::ModeMismatch);
    WB_EXPECT(w.validate(cmd::line_set_consist(g.line, {w.content->find_vehicle("coach_a")})).err == Err::ModeMismatch); // a bus runs it
}

WB_TEST(road_vehicle_poses_are_continuous_and_on_the_road) {
    Sim sim(road_content());
    RoadGame g;
    make_road_game(g);
    sim.world() = g.w;
    sim.publish();
    std::shared_ptr<const Snapshot> prev = sim.snapshot();
    double worst_jump = 0, worst_off_road = 0;
    u32 posed = 0;
    for (int t = 0; t < 30 * 200; ++t) {
        sim.step(1);
        std::shared_ptr<const Snapshot> now = sim.snapshot();
        WB_EXPECT_EQ(now->road_vehicles.size(), 1u);
        if (now->road_vehicles.empty() || prev->road_vehicles.empty()) {
            prev = now;
            continue;
        }
        present::RoadVehiclePose a, b;
        present::pose_road_vehicle(now->map->map, *now->map->content, prev->road_vehicles[0], 1.0, a);
        present::pose_road_vehicle(now->map->map, *now->map->content, now->road_vehicles[0], 0.0, b);
        if (a.visible && b.visible && !now->road_vehicles[0].path.empty() && !prev->road_vehicles[0].path.empty()) {
            const double dx = a.body.pos.x - b.body.pos.x, dy = a.body.pos.y - b.body.pos.y;
            worst_jump = std::max(worst_jump, std::sqrt(dx * dx + dy * dy));
            // The middle of the bus is on the road: within the road's 8 m across of the row's centre line.
            worst_off_road = std::max(worst_off_road, std::abs(b.body.pos.y - (kRow * 8.0 + 4.0)));
            ++posed;
        }
        prev = now;
    }
    std::printf("  posed %u ticks: worst jump between ticks %.4f m, furthest from the road's centre line %.2f m\n", posed, worst_jump, worst_off_road);
    WB_EXPECT(posed > 1000);
    WB_EXPECT(worst_jump < 0.01);
    WB_EXPECT(worst_off_road < 8.5); // the depot is the tile beside the road: 8 m off its centre line
}

WB_TEST(lorries_carry_coal_from_bay_to_bay_by_road) {
    // The real roster: a 1905 steam wagon for coal, a colliery and a power station 40 tiles apart.
    ContentPtr content = wbt::game_content();
    World w;
    w.init(content, 72, 32, kLand, 5);
    w.tier = static_cast<u8>(content->find_tier("medium"));
    w.companies[0].money = 200000;
    WB_MUST(w, cmd::place_industry(content->find_industry("colliery"), 6, kRow + 2));
    WB_MUST(w, cmd::place_industry(content->find_industry("power_station"), 60, kRow + 2));
    w.companies[0].unlimited = false;
    WB_MUST(w, tool::drag_road(w.map, 4, kRow, 66, kRow));
    const u32 pit = WB_MUST(w, cmd::build_road_stop(9, kRow + 1, kPartLorryBay, kEdgeS)).id;
    const u32 plant = WB_MUST(w, cmd::build_road_stop(59, kRow + 1, kPartLorryBay, kEdgeS)).id;
    const u32 depot = WB_MUST(w, cmd::build_road_depot(30, kRow - 1, kEdgeN)).id;
    const u32 line = WB_MUST(w, cmd::create_line()).id;
    WB_MUST(w, cmd::line_add_stop(line, pit, 0, 0));
    WB_MUST(w, cmd::line_add_stop(line, plant, 0, 0));
    WB_MUST(w, cmd::line_set_consist(line, {content->find_vehicle("lorry_1905_coal")}));
    for (int k = 0; k < 3; ++k) WB_MUST(w, cmd::buy_road_vehicle(line, depot));
    u32 coal = 0;
    i64 income = 0;
    for (int t = 0; t < 3000 * 6; ++t) {
        w.step();
        for (const Event& e : w.events)
            if (e.type == EventType::CargoDelivered && e.mode == kModeRoad) {
                coal += e.d;
                income += e.value;
            }
        w.events.clear();
    }
    std::printf("  three steam wagons, six months: %u t of coal, %lld earned, line running cost %lld last month\n", coal, static_cast<long long>(income),
                static_cast<long long>(w.lines.get(line)->last_month.cost));
    const Station* sp = w.stations.get(pit);
    std::printf("  pit: coal waiting %u rating %d active %d; plant accepts %d\n", sp->cargo[content->find_cargo("coal")].waiting, sp->cargo[content->find_cargo("coal")].rating,
                sp->cargo[content->find_cargo("coal")].active ? 1 : 0, w.stations.get(plant)->cargo[content->find_cargo("coal")].accepted ? 1 : 0);
    WB_EXPECT(coal > 30);
    WB_EXPECT(income > 0);
}

WB_TEST(a_road_bridges_a_river_and_buses_cross_it) {
    // A plain at level 4 with a river four tiles wide (water at 3 over a bed at 2) from north to south.
    ContentPtr content = road_content();
    World w;
    w.init(content, 72, 32, kLand, 21);
    w.tier = static_cast<u8>(content->find_tier("medium"));
    w.companies[0].money = 300000;
    for (i32 y = 0; y <= 32; ++y)
        for (i32 x = 35; x <= 38; ++x) w.map.set_corner(x, y, 2);
    WB_MUST(w, cmd::set_water(34, 0, 38, 31, 3));
    add_town(w, "Ashby", 12, kRow);
    add_town(w, "Brandon", 58, kRow);
    WB_MUST(w, cmd::set_rules(1));
    w.companies[0].unlimited = false;
    // The one-corner drag bridges the river on its straight; the plan prices the decks as a bridge.
    const Command road = tool::drag_road(w.map, 4, kRow, 66, kRow);
    const Plan p = expect_plan_ok(w, road, "road across the river");
    WB_EXPECT(p.cost_bridge > 0);
    WB_MUST(w, road);
    for (i32 x = 34; x <= 38; ++x) {
        WB_EXPECT((w.map.tile(x, kRow).flags & kTileRoadDeck) != 0);
        WB_EXPECT_EQ(w.map.tile(x, kRow).bridge_level, kLand);
    }
    WB_EXPECT((w.map.tile(33, kRow).flags & kTileRoadDeck) == 0);
    // Nothing joins a bridge in the middle.
    WB_EXPECT(w.plan(tool::drag_road(w.map, 36, kRow, 36, kRow + 3)).first_error() == Err::RoadJunction);
    // A bus line across it runs.
    const u32 west = WB_MUST(w, cmd::build_road_stop(12, kRow, kPartBusStop, 0)).id;
    const u32 east = WB_MUST(w, cmd::build_road_stop(58, kRow, kPartBusStop, 0)).id;
    const u32 depot = WB_MUST(w, cmd::build_road_depot(20, kRow + 1, kEdgeS)).id;
    const u32 line = WB_MUST(w, cmd::create_line()).id;
    WB_MUST(w, cmd::line_add_stop(line, west, 0, 0));
    WB_MUST(w, cmd::line_add_stop(line, east, 0, 0));
    WB_MUST(w, cmd::line_set_consist(line, {content->find_vehicle("test_bus")}));
    WB_MUST(w, cmd::buy_road_vehicle(line, depot));
    u32 at_east = 0;
    for (int t = 0; t < 30 * 300; ++t) {
        w.step();
        for (const Event& e : w.events) at_east += e.type == EventType::RoadVehicleArrived && e.b == east ? 1u : 0u;
        w.events.clear();
    }
    WB_EXPECT(at_east >= 1);
    // Taking a piece of it takes the whole bridge; undo puts it back.
    const Command rm = tool::drag_road_remove(w.map, 36, kRow, 37, kRow);
    std::vector<RoadItem> taken;
    road_items_of(rm, taken);
    WB_EXPECT_EQ(taken.size(), 5u);
}

WB_TEST(a_road_drag_crosses_plain_track_on_the_level) {
    RoadGame g;
    make_road_game(g);
    World& w = g.w;
    // A railway north to south across the road's line, laid by the player's drag (it may stand on a low bank).
    WB_MUST(w, tool::drag_track(w.map, *w.content, tool::Node{2 * 40 + 1, 2 * 4}, tool::Node{2 * 40 + 1, 2 * 28}, tool::DragOptions{}));
    WB_EXPECT(w.map.tile(40, kRow + 4).track != 0);
    // A second road across it, a little north: a level crossing.
    const Command road = tool::drag_road(w.map, 36, kRow + 4, 44, kRow + 4);
    const Plan p = expect_plan_ok(w, road, "road across the railway");
    WB_EXPECT(p.ok());
    WB_MUST(w, road);
    WB_EXPECT_EQ(road_edges(w.map.tile(40, kRow + 4).road), 2 | 8);
    // Turning on the track tile is refused, with the reason.
    WB_EXPECT(w.plan(tool::drag_road(w.map, 40, kRow + 6, 44, kRow + 8, tool::RoadDragOptions{true})).first_error() == Err::TrackInTheWay);
    // The routed drag finds a way that crosses square.
    tool::RoadDragOptions routed;
    routed.route = true;
    const Command way = tool::drag_road(w.map, 38, kRow + 9, 43, kRow + 11, routed);
    WB_EXPECT(w.plan(way).ok());
    std::vector<RoadItem> its;
    road_items_of(way, its);
    WB_EXPECT(its.size() <= 9u); // across the line where it is, not round by the crossing to the south
}

WB_TEST(crossing_streams_take_turns_at_a_junction) {
    RoadGame g;
    make_road_game(g);
    World& w = g.w;
    // A road north to south across the first, a crossroads at (30, kRow); a bus line on it.
    WB_MUST(w, tool::drag_road(w.map, 30, 2, 30, 30));
    const u32 south = WB_MUST(w, cmd::build_road_stop(30, 4, kPartBusStop, 0, -2)).id;
    const u32 north = WB_MUST(w, cmd::build_road_stop(30, 28, kPartBusStop, 0, -2)).id;
    const u32 depot = WB_MUST(w, cmd::build_road_depot(31, 6, kEdgeW)).id;
    const u32 line = WB_MUST(w, cmd::create_line()).id;
    WB_MUST(w, cmd::line_add_stop(line, south, 0, 0));
    WB_MUST(w, cmd::line_add_stop(line, north, 0, 0));
    WB_MUST(w, cmd::line_set_consist(line, {w.content->find_vehicle("test_bus")}));
    for (int k = 0; k < 3; ++k) {
        WB_MUST(w, cmd::buy_road_vehicle(line, depot));
        WB_MUST(w, cmd::buy_road_vehicle(g.line, g.depot));
    }
    const u32 cross = w.map.tile_index(30, kRow);
    u32 clashes = 0, arrivals = 0, waits = 0;
    for (int t = 0; t < 30 * 600; ++t) {
        w.step();
        for (const Event& e : w.events) arrivals += e.type == EventType::RoadVehicleArrived ? 1u : 0u;
        w.events.clear();
        // The fronts in the crossroads: never two whose movements cross.
        std::vector<RoadStep> in;
        for (u32 i = 0; i < w.road_vehicles.slot_count(); ++i) {
            if (!w.road_vehicles.alive_at(i)) continue;
            const RoadVehicle& v = w.road_vehicles.at(i);
            if (v.state == RoadState::InDepot || v.path.empty()) continue;
            if (v.state == RoadState::Queued) ++waits;
            if (v.path[v.head_idx].tile == cross) in.push_back(v.path[v.head_idx]);
        }
        for (std::size_t a = 0; a < in.size(); ++a)
            for (std::size_t b = a + 1; b < in.size(); ++b) {
                const bool parallel = in[a].move == kMoveStraight && in[b].move == kMoveStraight && ((in[a].entry + 2) & 3) == in[b].entry;
                if (!parallel && !(in[a].entry == in[b].entry && in[a].exit == in[b].exit)) ++clashes;
            }
    }
    std::printf("  crossroads: %u arrivals, %u vehicle-ticks waiting, %u ticks with crossing fronts\n", arrivals, waits, clashes);
    WB_EXPECT(arrivals > 20);
    WB_EXPECT(clashes < 60); // two fronts arriving in the same tick may both go in (first come, first served)
}

// Night 5 (docs/mechanics/14 section 9): three junction kinds read from the roads, and the layout rules the player's
// road keeps: no paved squares, no touching junctions, a junction's arms straight on for a tile.
WB_TEST(junction_kinds_and_the_layout_rules) {
    RoadGame g;
    make_road_game(g);
    World& w = g.w;
    w.companies[0].unlimited = true;
    tool::RoadDragOptions main_road;
    main_road.cls = kRoadMain;
    // A main road north to south across the game's street at (30, kRow): the street gives way.
    WB_MUST(w, tool::drag_road(w.map, 30, 2, 30, 30, main_road));
    WB_EXPECT(road_junction_kind(w.map, 30, kRow) == RoadJunctionKind::Small);
    // The street made a main road there too: two main roads cross. Open corners: a roundabout; a house on a corner (a
    // town): lights.
    WB_MUST(w, tool::drag_road(w.map, 26, kRow, 34, kRow, main_road));
    std::printf("  game road class %d; crossroads kind %d\n", road_class(w.map.tile(30, kRow).road), static_cast<int>(road_junction_kind(w.map, 30, kRow)));
    WB_EXPECT(road_junction_kind(w.map, 30, kRow) == RoadJunctionKind::Roundabout);
    w.map.tile(29, kRow - 1).flags = static_cast<u8>(w.map.tile(29, kRow - 1).flags | kTileBlocked);
    WB_EXPECT(road_junction_kind(w.map, 30, kRow) == RoadJunctionKind::Lights);
    // A street off the main road (a T): small, give way.
    WB_MUST(w, tool::drag_road(w.map, 30, 24, 38, 24));
    WB_EXPECT(road_junction_kind(w.map, 30, 24) == RoadJunctionKind::Small);
    // A street beside the main road, side by side: a paved square, refused.
    Plan sq = w.plan(tool::drag_road(w.map, 31, 8, 31, 12));
    WB_EXPECT(!sq.ok() && sq.problems[0].code == Err::RoadSquare);
    // A street off the main road next to the crossroads: two junctions touching, refused.
    Plan touch = w.plan(tool::drag_road(w.map, 31, kRow + 1, 36, kRow + 1));
    WB_EXPECT(!touch.ok());
    bool touching = false;
    for (const PlanProblem& pr : touch.problems) touching = touching || pr.code == Err::RoadJunctionsTouch || pr.code == Err::RoadSquare;
    WB_EXPECT(touching);
    // An arterial crossroads with its four corners open: a roundabout; a house on a corner makes it lights.
    tool::RoadDragOptions art;
    art.cls = kRoadArterial;
    WB_MUST(w, cmd::set_calendar_date(1960, 1)); // (arterials from 1920)
    WB_MUST(w, tool::drag_road(w.map, 50, 4, 50, 12, art));
    WB_MUST(w, tool::drag_road(w.map, 46, 8, 54, 8, art));
    WB_EXPECT(road_junction_kind(w.map, 50, 8) == RoadJunctionKind::Roundabout);
    w.map.tile(51, 9).flags = static_cast<u8>(w.map.tile(51, 9).flags | kTileBlocked);
    WB_EXPECT(road_junction_kind(w.map, 50, 8) == RoadJunctionKind::Lights);
    // The lights: each arm has green a part of the cycle; north-south and east-west never green together.
    u32 green_ns = 0, green_ew = 0, both = 0;
    for (u32 t = 0; t < kLightsCycleTicks; ++t) {
        const bool ns = road_lights_state(30, kRow, kEdgeN, t) == 2, ew = road_lights_state(30, kRow, kEdgeE, t) == 2;
        green_ns += ns ? 1u : 0u;
        green_ew += ew ? 1u : 0u;
        both += ns && ew ? 1u : 0u;
    }
    WB_EXPECT_EQ(green_ns, kLightsGreenTicks);
    WB_EXPECT_EQ(green_ew, kLightsGreenTicks);
    WB_EXPECT_EQ(both, 0u);
    // Buses through the lights: they run, and none enters on red.
    const u32 south = WB_MUST(w, cmd::build_road_stop(30, 4, kPartBusStop, 0, -2)).id;
    const u32 north = WB_MUST(w, cmd::build_road_stop(30, 28, kPartBusStop, 0, -2)).id;
    const u32 depot = WB_MUST(w, cmd::build_road_depot(29, 6, kEdgeE)).id;
    const u32 line = WB_MUST(w, cmd::create_line()).id;
    WB_MUST(w, cmd::line_add_stop(line, south, 0, 0));
    WB_MUST(w, cmd::line_add_stop(line, north, 0, 0));
    WB_MUST(w, cmd::line_set_consist(line, {w.content->find_vehicle("test_bus")}));
    for (int k = 0; k < 3; ++k) {
        WB_MUST(w, cmd::buy_road_vehicle(line, depot));
        WB_MUST(w, cmd::buy_road_vehicle(g.line, g.depot));
    }
    const u32 cross = w.map.tile_index(30, kRow);
    std::vector<u32> was(w.road_vehicles.slot_count() + 8, 0xFFFFFFFFu);
    u32 arrivals = 0, on_red = 0;
    for (int t = 0; t < 30 * 600; ++t) {
        w.step();
        for (const Event& e : w.events) arrivals += e.type == EventType::RoadVehicleArrived ? 1u : 0u;
        w.events.clear();
        for (u32 i = 0; i < w.road_vehicles.slot_count() && i < was.size(); ++i) {
            if (!w.road_vehicles.alive_at(i)) continue;
            const RoadVehicle& v = w.road_vehicles.at(i);
            if (v.state == RoadState::InDepot || v.path.empty()) continue;
            // (a front standing on the line has its step's offset 0: it is in only once it has moved past it)
            const u32 now = v.path[v.head_idx].tile == cross && v.head_off > 0 ? cross : 0xFFFFFFFEu;
            const u8 in_by = v.path[v.head_idx].entry;
            if (now == cross && was[i] != cross && v.still < 1800 && road_lights_state(30, kRow, in_by, w.tick) == 0 && road_lights_state(30, kRow, in_by, w.tick - 1) == 0) {
                if (on_red < 4)
                    std::printf("  on red: tick %u slot %u entry %d head %u/%zu off %d speed %d\n", w.tick, i, in_by, v.head_idx, v.path.size(), v.head_off, v.speed_q);
                ++on_red;
            }
            was[i] = now;
        }
    }
    std::printf("  lights: %u arrivals, %u entries on red\n", arrivals, on_red);
    WB_EXPECT(arrivals > 12);
    WB_EXPECT_EQ(on_red, 0u);
}

WB_TEST(buses_cross_the_towns_stone_bridge) {
    // Marlvale's main road crosses the river on the county's stone bridge (an object, no road tiles).
    ContentPtr content = wbt::game_content();
    std::string text, err;
    World w;
    WB_EXPECT(read_file(wbt::content_path("maps/marlvale.wbmap").c_str(), text) && map_load_text(w, content, text, &err));
    w.companies[0].unlimited = true;
    WB_EXPECT_EQ(w.map.tile(122, 117).road, 0);
    const u32 south = WB_MUST(w, cmd::build_road_stop(122, 115, kPartBusStop, 0, -2)).id;
    const u32 north = WB_MUST(w, cmd::build_road_stop(122, 120, kPartBusStop, 0, -2)).id;
    i32 dx = 0, dy = 0;
    int rot = 0;
    bool found = false;
    for (i32 y = 112; y <= 124 && !found; ++y)
        for (int e = 0; e < 4 && !found; ++e)
            for (i32 x : {121, 123})
                if (!found && w.plan(cmd::build_road_depot(x, y, e)).ok()) {
                    dx = x;
                    dy = y;
                    rot = e;
                    found = true;
                }
    WB_EXPECT(found);
    const u32 depot = WB_MUST(w, cmd::build_road_depot(dx, dy, rot)).id;
    const u32 line = WB_MUST(w, cmd::create_line()).id;
    WB_MUST(w, cmd::line_add_stop(line, south, 0, 0));
    WB_MUST(w, cmd::line_add_stop(line, north, 0, 0));
    WB_MUST(w, cmd::line_set_consist(line, {content->find_vehicle("bus_1910_a")}));
    const u32 bus = WB_MUST(w, cmd::buy_road_vehicle(line, depot)).id;
    u32 at_south = 0, at_north = 0;
    bool on_bridge = false;
    for (int t = 0; t < 30 * 240; ++t) {
        w.step();
        for (const Event& e : w.events) {
            at_south += e.type == EventType::RoadVehicleArrived && e.b == south ? 1u : 0u;
            at_north += e.type == EventType::RoadVehicleArrived && e.b == north ? 1u : 0u;
        }
        w.events.clear();
        const RoadVehicle* v = w.road_vehicles.get(bus);
        if (v != nullptr && !v->path.empty() && w.map.tile_y(v->path[v->head_idx].tile) == 117) on_bridge = on_bridge || v->path[v->head_idx].deck_mm > 0;
    }
    WB_EXPECT(at_south >= 1);
    WB_EXPECT(at_north >= 1);
    WB_EXPECT(on_bridge);
}

WB_TEST(road_vehicles_say_why) {
    Sim sim(road_content());
    RoadGame g;
    make_road_game(g);
    sim.world() = g.w;
    sim.publish();
    std::shared_ptr<const Snapshot> s = sim.snapshot();
    WB_EXPECT_EQ(s->road_vehicles.size(), 1u);
    const std::string before = why_road_vehicle(*s, s->road_vehicles[0]);
    WB_EXPECT(before.find("depot") != std::string::npos || before.find("Depot") != std::string::npos);
    bool loading = false;
    for (int t = 0; t < 30 * 120 && !loading; ++t) {
        sim.step(1);
        s = sim.snapshot();
        const std::string why = why_road_vehicle(*s, s->road_vehicles[0]);
        loading = why.rfind("Loading at", 0) == 0;
    }
    WB_EXPECT(loading);
    WB_EXPECT(road_vehicle_name(*s, s->road_vehicles[0].id).find("bus") != std::string::npos);
}

WB_TEST(forty_buses_cost_little) {
    RoadGame g;
    make_road_game(g);
    World& w = g.w;
    w.companies[0].unlimited = true;
    for (int k = 0; k < 39; ++k) WB_MUST(w, cmd::buy_road_vehicle(g.line, g.depot));
    for (int t = 0; t < 30 * 200; ++t) w.step(); // all out of the depot
    const auto t0 = std::chrono::steady_clock::now();
    for (int t = 0; t < 30 * 100; ++t) w.step();
    const double us = std::chrono::duration<double, std::micro>(std::chrono::steady_clock::now() - t0).count() / (30 * 100);
    u32 out = 0, queued = 0;
    for (u32 i = 0; i < w.road_vehicles.slot_count(); ++i) {
        if (!w.road_vehicles.alive_at(i)) continue;
        out += w.road_vehicles.at(i).state != RoadState::InDepot ? 1u : 0u;
        queued += w.road_vehicles.at(i).state == RoadState::Queued ? 1u : 0u;
    }
    std::printf("  40 buses on one road: %.1f microseconds a tick; %u out of the depot, %u queued\n", us, out, queued);
    WB_EXPECT(us < 2000.0);
}

WB_TEST(stops_and_depots_face_the_road_by_themselves) {
    RoadGame g;
    make_road_game(g);
    World& w = g.w;
    // On the road: a drive-through stop. Beside it, north of the road: a bay opening south.
    Command c = tool::road_stop(w.map, 40, kRow, false);
    WB_EXPECT_EQ(c.a[2], kPartBusStop);
    c = tool::road_stop(w.map, 40, kRow + 1, true);
    WB_EXPECT_EQ(c.a[2], kPartLorryBay);
    WB_EXPECT_EQ(c.a[3], kEdgeS);
    WB_EXPECT(w.plan(c).ok());
    c = tool::road_depot(w.map, 41, kRow - 1);
    WB_EXPECT_EQ(c.a[2], kEdgeN);
    WB_EXPECT(w.plan(c).ok());
}

WB_TEST(a_main_road_dragged_over_a_street_upgrades_it) {
    RoadGame g;
    make_road_game(g);
    World& w = g.w;
    WB_EXPECT_EQ(road_class(w.map.tile(40, kRow).road), kRoadStreet);
    tool::RoadDragOptions main;
    main.cls = kRoadMain;
    const Command up = tool::drag_road(w.map, 36, kRow, 44, kRow, main);
    const Plan p = expect_plan_ok(w, up, "upgrade");
    WB_EXPECT_EQ(p.cost, 9 * 2 * (road_balance::kPriceArm[kRoadMain] - road_balance::kPriceArm[kRoadStreet]) - 0);
    WB_MUST(w, up);
    WB_EXPECT_EQ(road_class(w.map.tile(40, kRow).road), kRoadMain);
    WB_EXPECT_EQ(road_edges(w.map.tile(40, kRow).road), 2 | 8);
}

WB_TEST(a_platform_beside_a_bus_stop_joins_its_station) {
    RoadGame g;
    make_road_game(g);
    World& w = g.w;
    const u32 stop = WB_MUST(w, cmd::build_road_stop(26, kRow, kPartBusStop, 0, -2)).id;
    const Plan p = w.plan(tool::platform(w.map, 24, kRow + 3, kAxisEW, 6));
    if (!p.ok()) std::printf("  platform: %s at %d,%d\n", err_text(p.problems[0].code), p.problems[0].x, p.problems[0].y);
    WB_EXPECT_EQ(p.id, stop);
    const u32 st = WB_MUST(w, tool::platform(w.map, 24, kRow + 3, kAxisEW, 6)).id;
    WB_EXPECT_EQ(st, stop);
    WB_EXPECT_EQ(w.stations.get(stop)->tiles.size(), 6u);
    WB_EXPECT_EQ(w.stations.get(stop)->parts.size(), 1u);
}

WB_TEST(a_road_clears_the_hedge_across_it_and_undo_plants_it_again) {
    ContentPtr content = road_content();
    World w;
    w.init(content, 48, 32, kLand, 3);
    w.tier = static_cast<u8>(content->find_tier("medium"));
    w.companies[0].money = 100000;
    w.companies[0].unlimited = false;
    // A hedge running north-south on the boundary between tiles 20 and 21 (rotation 1), across row 10.
    const int hedge = content->find_object("hedge_8m_a");
    WB_MUST(w, cmd::place_object(hedge, 21 * kTileMm, 10 * kTileMm + kHalfTileMm, 1, 0));
    // A field under the road's line.
    WB_MUST(w, cmd::set_ground(10, 10, 30, 10, static_cast<i32>(Ground::FieldCereal), 0));
    const u32 before = w.map.objects.live_count();
    const u64 h0 = w.hash();
    WB_MUST(w, tool::drag_road(w.map, 10, 10, 30, 10));
    WB_EXPECT_EQ(w.map.objects.live_count(), before - 1);
    WB_EXPECT_EQ(w.map.tile(20, 10).ground, static_cast<u8>(Ground::Grass));
    WB_MUST(w, cmd::undo());
    WB_EXPECT_EQ(w.map.objects.live_count(), before);
    WB_EXPECT_EQ(w.hash(), h0);
}

WB_TEST(a_depot_clears_the_trees_round_it_and_undo_plants_them_again) {
    RoadGame g;
    make_road_game(g);
    World& w = g.w;
    const ContentPtr& content = w.content;
    // A pine on the tile, one 5 m off its south edge (crown over the yard), one 20 m off (it stays).
    const int pine = content->find_object("tree_pine_a");
    WB_EXPECT(pine >= 0);
    const i32 cx = 44 * kTileMm + kHalfTileMm, cy = (kRow + 3) * kTileMm + kHalfTileMm;
    WB_MUST(w, cmd::place_object(pine, cx + 1000, cy, 0, 1));
    WB_MUST(w, cmd::place_object(pine, cx, (kRow + 3) * kTileMm + kTileMm + 5000, 0, 2));
    WB_MUST(w, cmd::place_object(pine, cx, (kRow + 3) * kTileMm + kTileMm + 20000, 0, 3));
    WB_MUST(w, tool::drag_road(w.map, 44, kRow, 44, kRow + 2));
    const u32 before = w.map.objects.live_count();
    const u64 h0 = w.hash();
    WB_MUST(w, tool::road_depot(w.map, 44, kRow + 3));
    WB_EXPECT_EQ(w.map.objects.live_count(), before - 2);
    WB_MUST(w, cmd::undo());
    WB_EXPECT_EQ(w.map.objects.live_count(), before);
    WB_EXPECT_EQ(w.hash(), h0);
}

// ---- The quality pass: roads in eight directions (docs/mechanics/14 section 8) ------------------------
namespace {

// Lays road along nodes: from (hx, hy), `n` pieces in each heading of `legs` in turn. Arms are added to
// what the tiles have. Returns the build command.
Command road_along_nodes(const Map& m, i32 hx, i32 hy, std::initializer_list<std::pair<int, int>> legs, std::vector<std::pair<i32, i32>>* nodes = nullptr) {
    std::vector<RoadItem> items;
    const auto add = [&](i32 x, i32 y, u8 arms) {
        for (RoadItem& it : items)
            if (it.x == x && it.y == y) {
                it.arms = static_cast<u8>(it.arms | arms);
                return;
            }
        items.push_back(RoadItem{x, y, arms, false});
    };
    if (nodes != nullptr) nodes->push_back({hx, hy});
    for (const auto& leg : legs)
        for (int k = 0; k < leg.second; ++k) {
            const i32 nx = hx + kHeadingHx[leg.first], ny = hy + kHeadingHy[leg.first];
            const i32 tx = (hx + nx) / 4, ty = (hy + ny) / 4;
            u8 arms = 0;
            for (int e = 0; e < 4; ++e)
                if ((kEdgeHx[e] == hx - 2 * tx && kEdgeHy[e] == hy - 2 * ty) || (kEdgeHx[e] == nx - 2 * tx && kEdgeHy[e] == ny - 2 * ty)) arms = static_cast<u8>(arms | (1u << e));
            add(tx, ty, arms);
            hx = nx;
            hy = ny;
            if (nodes != nullptr) nodes->push_back({hx, hy});
        }
    (void)m;
    return cmd::build_road(items, kRoadMain);
}

} // namespace

WB_TEST(a_lorry_takes_a_diagonal_road_and_a_curve_without_a_zigzag) {
    ContentPtr content = road_content();
    World w;
    w.init(content, 96, 96, kLand, 3);
    w.tier = static_cast<u8>(content->find_tier("medium"));
    w.companies[0].money = 500000;
    w.companies[0].unlimited = false;
    // East along a row for 12 tiles, a 45 degree kink north-east, a long diagonal, a big curve back to east, east again.
    // Start at the west edge's middle of tile (4, 10): node (8, 21).
    const i32 hx0 = 8, hy0 = 21;
    TrackCurve curve;
    curve.layer = kRoadCurveLayer;
    curve.heading = 1;
    curve.turn = 1;
    curve.hx = hx0 + 12 * 2 + 30; // the corner: 12 east, then 30 north-east
    curve.hy = hy0 + 30;
    curve.radius_mm = 60000;
    CurveInfo info;
    { // where its staircase runs (on a map with road everywhere)
        Map full = w.map;
        for (i32 y = 0; y < full.height(); ++y)
            for (i32 x = 0; x < full.width(); ++x) full.tile(x, y).road = make_road(kRoadMain, 15, kSurfaceMarked);
        WB_EXPECT(road_curve_walk(full, curve, info));
    }
    WB_MUST(w, road_along_nodes(w.map, hx0, hy0, {{2, 12}, {1, info.ahx - (hx0 + 24)}}));
    {
        std::vector<RoadItem> items;
        for (const PieceRef r : info.pieces) {
            const u32 t = ref_tile(r);
            items.push_back(RoadItem{w.map.tile_x(t), w.map.tile_y(t), static_cast<u8>((1u << kPieceEndA[ref_piece(r)]) | (1u << kPieceEndB[ref_piece(r)])), false});
        }
        WB_MUST(w, cmd::build_road(items, kRoadMain));
    }
    WB_MUST(w, road_along_nodes(w.map, info.bhx, info.bhy, {{2, 12}}));
    std::printf("  curve: %zu pieces, %d mm, A (%d,%d) B (%d,%d)\n", info.pieces.size(), info.len_mm, info.ahx, info.ahy, info.bhx, info.bhy);
    WB_MUST(w, cmd::set_road_curve(curve.hx, curve.hy, curve.heading, curve.turn, curve.radius_mm));
    WB_EXPECT(w.map.road_curve_info.size() == 1 && w.map.road_curve_info[0].ok);
    // Stops at both ends, a depot, a lorry line (the coal lorry carries nothing here: it just runs).
    const u32 a = WB_MUST(w, cmd::build_road_stop(6, 10, kPartBusStop, 0, -2)).id;
    const u32 b = WB_MUST(w, cmd::build_road_stop(info.bhx / 2 + 8, info.bhy / 2, kPartBusStop, 0, -2)).id;
    const u32 depot = WB_MUST(w, cmd::build_road_depot(8, 11, kEdgeS)).id;
    const u32 line = WB_MUST(w, cmd::create_line()).id;
    WB_MUST(w, cmd::line_add_stop(line, a, 0, 0));
    WB_MUST(w, cmd::line_add_stop(line, b, 0, 0));
    WB_MUST(w, cmd::line_set_consist(line, {content->find_vehicle("test_bus")}));
    const u32 bus = WB_MUST(w, cmd::buy_road_vehicle(line, depot)).id;
    // Drive it; measure the heading change between ticks of the lane at its front, and how far it strays.
    double worst_turn_deg = 0, worst_jump = 0;
    u32 driven = 0, arrivals = 0;
    double prev_h = 1e9, px = 0, py = 0;
    bool had = false;
    i32 diag_steps = 0, diag_kinks = 0, seams = 0;
    for (int t = 0; t < 30 * 300; ++t) {
        w.step();
        for (const Event& e : w.events) arrivals += e.type == EventType::RoadVehicleArrived ? 1u : 0u;
        w.events.clear();
        const RoadVehicle* v = w.road_vehicles.get(bus);
        if (v == nullptr || v->state == RoadState::InDepot || v->path.empty() || v->at_stop) {
            had = false;
            continue;
        }
        const RoadStep& s = v->path[v->head_idx];
        if (t % 30 == 0) // every step boundary ahead joins up
            for (u32 k = v->head_idx; k + 1 < v->path.size(); ++k) {
                present::RoadLanePoint e0, e1;
                present::road_lane_at(w.map, nullptr, v->path[k], v->path[k].len, 1.5, e0);
                present::road_lane_at(w.map, nullptr, v->path[k + 1], 0, 1.5, e1);
                const double gap = std::hypot(e0.x - e1.x, e0.y - e1.y);
                const double dh = std::abs(std::atan2(e0.hy, e0.hx) - std::atan2(e1.hy, e1.hx));
                if ((gap > 0.02 || (dh > 0.01 && dh < 6.27)) && v->path[k + 1].move <= kMoveRight && v->path[k].move <= kMoveRight) {
                    ++seams;
                    if (seams < 8)
                        std::printf("    seam %.3f m %.2f deg: %d,%d %d->%d (tin %d k %d d %d / tout %d k %d d %d len %d) then %d,%d %d->%d (tin %d k %d d %d / tout %d k %d d %d len %d)\n", gap, dh * 57.3,
                                    w.map.tile_x(v->path[k].tile), w.map.tile_y(v->path[k].tile), v->path[k].entry, v->path[k].exit, v->path[k].turn_in, v->path[k].k_in, v->path[k].d_in,
                                    v->path[k].turn_out, v->path[k].k_out, v->path[k].d_out, v->path[k].len, w.map.tile_x(v->path[k + 1].tile), w.map.tile_y(v->path[k + 1].tile),
                                    v->path[k + 1].entry, v->path[k + 1].exit, v->path[k + 1].turn_in, v->path[k + 1].k_in, v->path[k + 1].d_in, v->path[k + 1].turn_out,
                                    v->path[k + 1].k_out, v->path[k + 1].d_out, v->path[k + 1].len);
                }
            }
        if (s.move > kMoveRight) {
            had = false;
            continue;
        }
        if (s.move != kMoveStraight && s.curve == 0) {
            ++diag_steps;
            if (s.turn_in != 0) ++diag_kinks;
        }
        present::RoadLanePoint p;
        present::road_lane_at(w.map, nullptr, s, v->head_off, 1.5, p);
        const double h = std::atan2(p.hy, p.hx);
        if (had) {
            double d = std::abs(h - prev_h);
            if (d > 3.14159265) d = 2 * 3.14159265 - d;
            worst_turn_deg = std::max(worst_turn_deg, d * 180 / 3.14159265);
            worst_jump = std::max(worst_jump, std::hypot(p.x - px, p.y - py));
            ++driven;
        }
        prev_h = h;
        px = p.x;
        py = p.y;
        had = true;
    }
    std::printf("  driven %u ticks, %u arrivals; worst heading change between ticks %.2f deg, worst move %.3f m; diagonal steps %d, kinked %d\n", driven,
                arrivals, worst_turn_deg, worst_jump, diag_steps, diag_kinks);
    WB_EXPECT(arrivals >= 2);
    WB_EXPECT(driven > 1000);
    WB_EXPECT(worst_turn_deg < 2.0);
    WB_EXPECT(worst_jump < 0.8);
    WB_EXPECT_EQ(seams, 0);
    // It saves and loads with its curve and its vehicle's steps, and runs on identically.
    std::vector<u8> snap;
    w.save_snapshot(snap);
    World back;
    std::string err;
    WB_EXPECT(back.load_snapshot(snap.data(), snap.size(), content, &err));
    WB_EXPECT_EQ(back.hash(), w.hash());
    for (int t = 0; t < 600; ++t) {
        w.step();
        back.step();
    }
    WB_EXPECT_EQ(back.hash(), w.hash());
    WB_EXPECT_EQ(back.map.road_curves.size(), 1u);
}

WB_TEST(road_geometry_draws_diagonals_and_junctions_and_joins_across_chunks) {
    ContentPtr content = road_content();
    World w;
    w.init(content, 64, 64, kLand, 3);
    // A street east-west along row 20, a diagonal one from it to the north-east, a street crossing it north to south.
    WB_MUST(w, road_along_nodes(w.map, 4, 41, {{2, 40}}));  // row 20: from x 2 to x 21 (40 half tiles)
    WB_MUST(w, road_along_nodes(w.map, 21, 42, {{0, 2}, {1, 30}})); // north off it for two tiles (a junction's arm runs straight on), then a diagonal north-east
    WB_MUST(w, cmd::build_road({RoadItem{10, 20, 4, false}}, kRoadStreet)); // (its arm out of the street: the T)
    WB_MUST(w, road_along_nodes(w.map, 31, 42, {{4, 10}})); // south across the street at x 15 (a crossroads), on for 9 tiles
    present::RoadGeometry all;
    present::build_road_geometry(w.map, nullptr, 0, 0, 64, 64, all);
    std::printf("  whole map: %zu lines, %zu junctions, %zu dead ends\n", all.lines.size(), all.junctions.size(), all.dead_ends.size());
    WB_EXPECT(all.junctions.size() >= 2); // the T and where the diagonal leaves the street
    // Every line is continuous (no gap over 2.1 m between samples, no turn over 25 degrees between them).
    double worst_gap = 0, worst_turn = 0;
    for (const present::RoadLine& l : all.lines)
        for (std::size_t i = 1; i < l.samples.size(); ++i) {
            const present::RoadSample& a = l.samples[i - 1];
            const present::RoadSample& b = l.samples[i];
            worst_gap = std::max(worst_gap, std::hypot(b.pos.x - a.pos.x, b.pos.y - a.pos.y));
            worst_turn = std::max(worst_turn, std::acos(std::clamp(a.dir.x * b.dir.x + a.dir.y * b.dir.y, -1.0, 1.0)) * 57.2958);
        }
    std::printf("  worst gap %.3f m, worst turn between samples %.2f deg\n", worst_gap, worst_turn);
    WB_EXPECT(worst_gap < 2.1);
    WB_EXPECT(worst_turn < 25.0);
    // The diagonal is one straight line at 45 degrees, nowhere a staircase: its middle samples all head north-east.
    bool diag = false;
    for (const present::RoadLine& l : all.lines) {
        if (l.kind != present::RoadLineKind::Run || l.samples.size() < 20) continue;
        const present::RoadSample& mid = l.samples[l.samples.size() / 2];
        if (std::abs(mid.dir.x - 0.7071) < 0.01 && std::abs(mid.dir.y - 0.7071) < 0.01) diag = true;
    }
    WB_EXPECT(diag);
    // In 32-tile chunks: every run's ends meet another run's end at the same point (or the map's road ends there).
    std::vector<present::RoadLine> parts;
    for (i32 cy = 0; cy < 64; cy += 32)
        for (i32 cx = 0; cx < 64; cx += 32) {
            present::RoadGeometry g;
            present::build_road_geometry(w.map, nullptr, cx, cy, cx + 32, cy + 32, g);
            for (present::RoadLine& l : g.lines)
                if (l.kind == present::RoadLineKind::Run) parts.push_back(std::move(l));
        }
    u32 unmatched = 0;
    for (const present::RoadLine& l : parts) {
        const present::RoadSample& e = l.samples.back();
        const double ex = e.pos.x, ey = e.pos.y;
        if (std::fmod(ex, 256.0) > 0.01 && std::fmod(ey, 256.0) > 0.01) continue; // not on a chunk edge
        bool found = false;
        for (const present::RoadLine& o : parts) {
            if (&o == &l) continue;
            for (const present::RoadSample* s : {&o.samples.front(), &o.samples.back()})
                if (std::hypot(s->pos.x - ex, s->pos.y - ey) < 0.001 && std::abs(std::abs(s->dir.x * e.dir.x + s->dir.y * e.dir.y) - 1) < 1e-6) found = true;
        }
        if (!found && ex > 0.01 && ey > 0.01) ++unmatched;
    }
    std::printf("  %zu runs in 4 chunks, %u ends on a chunk edge without a partner\n", parts.size(), unmatched);
    WB_EXPECT_EQ(unmatched, 0u);
}

WB_TEST(the_node_drag_lays_a_run_a_bend_on_a_big_curve_and_a_diagonal) {
    ContentPtr content = road_content();
    World w;
    w.init(content, 96, 96, kLand, 3);
    w.tier = static_cast<u8>(content->find_tier("medium"));
    w.companies[0].money = 500000;
    w.companies[0].unlimited = false;
    tool::RoadDragOptions opt;
    opt.cls = kRoadMain;
    tool::Node reached;
    const Command c = tool::drag_road(w.map, tool::Node{8, 21}, tool::Node{78, 51}, opt, &reached);
    std::vector<TrackCurve> curves;
    road_curves_of(c, curves);
    const Plan p = expect_plan_ok(w, c, "drag");
    std::printf("  drag: %zu tiles, %zu curve(s), radius %d m, reached (%d, %d), price %lld\n", p.items.size(), curves.size(), curves.empty() ? 0 : curves[0].radius_mm / 1000,
                reached.hx, reached.hy, static_cast<long long>(p.cost));
    WB_EXPECT(reached.hx == 78 && reached.hy == 51);
    WB_EXPECT_EQ(curves.size(), 1u);
    WB_EXPECT_EQ(p.curves.size(), 1u);
    WB_MUST(w, c);
    WB_EXPECT_EQ(w.map.road_curves.size(), 1u);
    WB_EXPECT(!w.map.road_curve_info.empty() && w.map.road_curve_info[0].ok);
    // Every tile of it is a plain road (two arms): no staircase corners left over, no junctions.
    u32 plain = 0, other = 0;
    for (i32 y = 0; y < 96; ++y)
        for (i32 x = 0; x < 96; ++x) {
            const u16 r = w.map.tile(x, y).road;
            if (r == 0) continue;
            (road_arm_count(r) == 2 ? plain : other) += 1;
        }
    WB_EXPECT_EQ(other, 0u);
    WB_EXPECT(plain > 40);
    // A drag that ends on a house stops short of it.
    WB_MUST(w, cmd::place_object(content->find_object("house_cottage_a"), 60 * kTileMm + kHalfTileMm, 10 * kTileMm + kHalfTileMm, 0, 1));
    const Command short_c = tool::drag_road(w.map, tool::Node{80, 21}, tool::Node{122, 21}, opt, &reached);
    std::printf("  a drag onto a house at tile 60: reached node (%d, %d)\n", reached.hx, reached.hy);
    WB_EXPECT(reached.hx == 120 && reached.hy == 21);
    WB_EXPECT(w.plan(short_c).ok());
    // A polyline: snapped into eight headings with curves at its bends.
    const Command pl = tool::road_polyline(w.map, {{8000 * 5, 8000 * 60 + 4000}, {8000 * 30, 8000 * 60 + 4000}, {8000 * 50, 8000 * 80 + 4000}, {8000 * 80, 8000 * 80 + 4000}}, opt, &reached);
    road_curves_of(pl, curves);
    std::printf("  polyline: %zu curves, reached (%d, %d)\n", curves.size(), reached.hx, reached.hy);
    WB_EXPECT_EQ(curves.size(), 2u);
    WB_MUST(w, pl);
}

WB_TEST(queues_and_junctions_move_without_jitter) {
    // The crossroads of crossing_streams_take_turns_at_a_junction, busier: eight buses each way.
    RoadGame g;
    make_road_game(g);
    World& w = g.w;
    WB_MUST(w, tool::drag_road(w.map, 30, 2, 30, 30));
    const u32 south = WB_MUST(w, cmd::build_road_stop(30, 4, kPartBusStop, 0, -2)).id;
    const u32 north = WB_MUST(w, cmd::build_road_stop(30, 28, kPartBusStop, 0, -2)).id;
    const u32 depot = WB_MUST(w, cmd::build_road_depot(31, 6, kEdgeW)).id;
    const u32 line = WB_MUST(w, cmd::create_line()).id;
    WB_MUST(w, cmd::line_add_stop(line, south, 0, 0));
    WB_MUST(w, cmd::line_add_stop(line, north, 0, 0));
    WB_MUST(w, cmd::line_set_consist(line, {w.content->find_vehicle("test_bus")}));
    for (int k = 0; k < 7; ++k) {
        WB_MUST(w, cmd::buy_road_vehicle(line, depot));
        WB_MUST(w, cmd::buy_road_vehicle(g.line, g.depot));
    }
    // Per vehicle: when it last started moving; a start followed by a stop within a second is jitter.
    std::vector<i32> started(64, -1000), last_speed(64, 0);
    u32 jitter = 0, stops = 0, arrivals = 0, backwards = 0;
    std::vector<i64> odo(64, 0);
    for (int t = 0; t < 30 * 900; ++t) {
        w.step();
        for (const Event& e : w.events) arrivals += e.type == EventType::RoadVehicleArrived ? 1u : 0u;
        w.events.clear();
        for (u32 i = 0; i < w.road_vehicles.slot_count() && i < 64; ++i) {
            if (!w.road_vehicles.alive_at(i)) continue;
            const RoadVehicle& v = w.road_vehicles.at(i);
            if (v.odometer_mm < odo[i]) ++backwards;
            odo[i] = v.odometer_mm;
            if (v.state == RoadState::InDepot || v.at_stop) {
                last_speed[i] = 0;
                continue;
            }
            if (last_speed[i] == 0 && v.speed_q > 0) started[i] = t;
            if (last_speed[i] > 0 && v.speed_q == 0) {
                ++stops;
                if (t - started[i] < 30) ++jitter;
            }
            last_speed[i] = v.speed_q;
        }
    }
    std::printf("  14 buses, 15 minutes: %u arrivals, %u stops in the street, %u of them within a second of starting, %u ticks going backwards\n", arrivals, stops,
                jitter, backwards);
    WB_EXPECT(arrivals > 40);
    WB_EXPECT_EQ(backwards, 0u);
    WB_EXPECT(jitter * 20 <= stops); // at most one stop in twenty comes right after a start
}

WB_TEST(a_motorway_with_its_corridor_carries_coaches_faster) {
    auto c = std::make_shared<Content>(*road_content());
    VehicleType coach = c->vehicles[static_cast<std::size_t>(c->find_vehicle("test_bus"))];
    coach.id = "test_coach";
    coach.max_speed_mm_s = 33333; // 120 km/h
    coach.power_w = 250000;
    coach.length_mm = 12000;
    coach.guide_rear_mm = 9000;
    c->vehicles.push_back(coach);
    VehicleType slow = coach;
    slow.id = "test_slow_lorry";
    slow.max_speed_mm_s = 16667; // 60 km/h
    c->vehicles.push_back(slow);
    ContentPtr content = c;
    World w;
    w.init(content, 192, 48, kLand, 3);
    w.tier = static_cast<u8>(content->find_tier("medium"));
    w.companies[0].money = 5000000;
    w.companies[0].unlimited = false;
    WB_MUST(w, cmd::set_calendar_date(1955, 100));
    tool::RoadDragOptions opt;
    opt.cls = kRoadMotorway;
    // Not before 1960.
    const Command early = tool::drag_road(w.map, tool::Node{40, 41}, tool::Node{340, 41}, opt);
    WB_EXPECT(!w.plan(early).ok() && w.plan(early).problems[0].code == Err::NotOnSale);
    WB_MUST(w, cmd::set_calendar_date(1990, 100));
    // Arterials at both ends (tiles 4..19 and 170..187 of row 20), a motorway between them (tiles 20..169).
    tool::RoadDragOptions art;
    art.cls = kRoadArterial;
    WB_MUST(w, tool::drag_road(w.map, tool::Node{8, 41}, tool::Node{40, 41}, art));
    WB_MUST(w, tool::drag_road(w.map, tool::Node{340, 41}, tool::Node{376, 41}, art));
    const Command mw = tool::drag_road(w.map, tool::Node{40, 41}, tool::Node{340, 41}, opt);
    const Plan mp = expect_plan_ok(w, mw, "motorway");
    std::printf("  motorway: %zu tiles of centre line, %lld\n", mp.items.size(), static_cast<long long>(mp.cost));
    WB_MUST(w, mw);
    // Its corridor: two tiles each side, nothing else may be built there; no junction on it.
    WB_EXPECT(road_is_corridor(w.map.tile(80, 22).road) && road_is_corridor(w.map.tile(80, 18).road) && !road_is_corridor(w.map.tile(80, 23).road));
    WB_EXPECT(road_is_motorway(w.map.tile(80, 20).road) && road_edges(w.map.tile(80, 20).road) == 10);
    const Plan cross = w.plan(tool::drag_road(w.map, 80, 10, 80, 30));
    WB_EXPECT(!cross.ok());
    bool corridor_said = false;
    for (const auto& p : cross.problems) corridor_said = corridor_said || p.code == Err::MotorwayInTheWay;
    WB_EXPECT(corridor_said);
    // Coaches between stops at both ends: they run the motorway at its speed.
    const u32 a = WB_MUST(w, cmd::build_road_stop(6, 20, kPartBusStop, 0, -2)).id;
    const u32 b = WB_MUST(w, cmd::build_road_stop(186, 20, kPartBusStop, 0, -2)).id;
    const u32 depot = WB_MUST(w, cmd::build_road_depot(10, 21, kEdgeS)).id;
    const u32 line = WB_MUST(w, cmd::create_line()).id;
    WB_MUST(w, cmd::line_add_stop(line, a, 0, 0));
    WB_MUST(w, cmd::line_add_stop(line, b, 0, 0));
    WB_MUST(w, cmd::line_set_consist(line, {content->find_vehicle("test_coach")}));
    const u32 slow_line = WB_MUST(w, cmd::create_line()).id;
    WB_MUST(w, cmd::line_add_stop(slow_line, a, 0, 0));
    WB_MUST(w, cmd::line_add_stop(slow_line, b, 0, 0));
    WB_MUST(w, cmd::line_set_consist(slow_line, {content->find_vehicle("test_slow_lorry")}));
    for (int k = 0; k < 2; ++k) WB_MUST(w, cmd::buy_road_vehicle(slow_line, depot));
    for (int k = 0; k < 3; ++k) WB_MUST(w, cmd::buy_road_vehicle(line, depot));
    i32 top = 0;
    u32 arrivals = 0, overtaking = 0, changes = 0;
    for (int t = 0; t < 30 * 600; ++t) {
        w.step();
        for (const Event& e : w.events) arrivals += e.type == EventType::RoadVehicleArrived ? 1u : 0u;
        w.events.clear();
        for (u32 i = 0; i < w.road_vehicles.slot_count(); ++i)
            if (w.road_vehicles.alive_at(i)) {
                const RoadVehicle& v = w.road_vehicles.at(i);
                if (v.vehicles[0] == static_cast<u16>(content->find_vehicle("test_coach"))) top = std::max(top, v.speed_q);
                overtaking += v.mlane > 0 ? 1u : 0u;
                changes += v.mlane_t == kLaneChangeTicks ? 1u : 0u;
            }
    }
    const double kmh = top / 65536.0 * kTicksPerSecond * 3.6 / 1000.0;
    std::printf("  coaches and slow lorries: %u arrivals in 10 minutes, coaches' top speed %.0f km/h, %u lane changes, %u vehicle-ticks in an overtaking lane\n", arrivals,
                kmh, changes, overtaking);
    WB_EXPECT(changes >= 2);
    WB_EXPECT(arrivals >= 4);
    WB_EXPECT(kmh > 112);
}

WB_TEST(a_motorway_taken_away_takes_its_corridor) {
    ContentPtr content = road_content();
    World w;
    w.init(content, 96, 32, kLand, 3);
    w.tier = static_cast<u8>(content->find_tier("medium"));
    w.companies[0].money = 5000000;
    w.companies[0].unlimited = false;
    WB_MUST(w, cmd::set_calendar_date(1970, 100));
    tool::RoadDragOptions opt;
    opt.cls = kRoadMotorway;
    WB_MUST(w, tool::drag_road(w.map, tool::Node{20, 33}, tool::Node{160, 33}, opt));
    u32 corridor = 0;
    for (i32 y = 0; y < 32; ++y)
        for (i32 x = 0; x < 96; ++x) corridor += road_is_corridor(w.map.tile(x, y).road) ? 1u : 0u;
    WB_EXPECT_EQ(corridor, 70u * 4u);
    // Take away its east half: the corridor there goes, the rest stays.
    WB_MUST(w, tool::drag_road_remove(w.map, 50, 16, 79, 16));
    u32 left = 0;
    for (i32 y = 0; y < 32; ++y)
        for (i32 x = 0; x < 96; ++x) left += road_is_motorway(w.map.tile(x, y).road) ? 1u : 0u;
    std::printf("  corridor %u tiles; after taking away the east half, %u motorway tiles left\n", corridor, left);
    WB_EXPECT(left >= 40u * 5u && left <= 42u * 5u); // (the tile drag leaves a stub at each end of what it takes)
    WB_EXPECT(w.map.tile(70, 18).road == 0 && w.map.tile(70, 16).road == 0);
    WB_EXPECT(road_is_corridor(w.map.tile(30, 18).road));
}

WB_TEST(a_diagonal_drag_crosses_a_railway_square) {
    RoadGame g;
    make_road_game(g);
    World& w = g.w;
    WB_MUST(w, tool::drag_track(w.map, *w.content, tool::Node{2 * 40 + 1, 2 * 2}, tool::Node{2 * 40 + 1, 2 * 30}, tool::DragOptions{}));
    // A diagonal from the south-west to the north-east across the line at 45 degrees.
    tool::Node reached;
    tool::RoadDragOptions opt;
    // (night 5: it ends before the game's own road along row kRow: a diagonal across a straight road makes a paved square)
    const Command c = tool::drag_road(w.map, tool::Node{2 * 32, 2 * 2 + 1}, tool::Node{2 * 44, 2 * 14 + 1}, opt, &reached);
    const Plan p = expect_plan_ok(w, c, "a diagonal across the railway");
    WB_MUST(w, c);
    // It crosses on one tile, square, on the level; everywhere else it is a diagonal.
    u32 crossings = 0;
    for (i32 y = 0; y < kRow; ++y) // (the game's own road runs along row kRow)
        if (w.map.tile(40, y).road != 0) {
            ++crossings;
            WB_EXPECT_EQ(road_edges(w.map.tile(40, y).road), 2 | 8);
        }
    std::printf("  %zu tiles, %u crossing; reached (%d, %d)\n", p.items.size(), crossings, reached.hx, reached.hy);
    WB_EXPECT_EQ(crossings, 1u);
    WB_EXPECT(reached.hx == 88 && reached.hy == 29);
}

WB_TEST(a_road_bridges_a_motorway_and_buses_climb_over_it) {
    ContentPtr content = road_content();
    World w;
    w.init(content, 96, 48, kLand, 3);
    w.tier = static_cast<u8>(content->find_tier("medium"));
    w.companies[0].money = 5000000;
    w.companies[0].unlimited = false;
    WB_MUST(w, cmd::set_calendar_date(1970, 100));
    tool::RoadDragOptions mo;
    mo.cls = kRoadMotorway;
    WB_MUST(w, tool::drag_road(w.map, tool::Node{20, 41}, tool::Node{170, 41}, mo)); // row 20, tiles 10..84
    // A street north to south across it: it must bridge the corridor, with ramps.
    tool::RoadDragOptions st;
    const Command c = tool::drag_road(w.map, tool::Node{81, 4}, tool::Node{81, 78}, st); // column 40, rows 2..38
    std::vector<RoadBridge> bridges;
    road_bridges_of(c, bridges);
    const Plan p = expect_plan_ok(w, c, "a street over the motorway");
    WB_EXPECT_EQ(bridges.size(), 1u);
    if (!bridges.empty())
        std::printf("  bridge: %d pieces from node (%d, %d), top %.1f m, banks %.1f and %.1f m; plan %lld (bridge %lld)\n", bridges[0].pieces, bridges[0].hx, bridges[0].hy,
                    bridges[0].top_mm / 1000.0, bridges[0].a_mm / 1000.0, bridges[0].b_mm / 1000.0, static_cast<long long>(p.cost), static_cast<long long>(p.cost_bridge));
    // Its parts, in order (ground, the bridge, ground), and its side profile a point a node.
    std::printf("  parts:");
    for (const PlanPart& pp : p.parts) std::printf(" %d(%d tiles, %d m, extent %d, %lld)", static_cast<int>(pp.kind), pp.tiles, pp.length_m, pp.extent_m, static_cast<long long>(pp.cost));
    std::printf("; profile %zu points\n", p.profile.size());
    WB_EXPECT(p.parts.size() == 3 && p.parts[1].kind == PartKind::Bridge && p.parts[1].extent_m >= 6 && p.parts[1].why == Err::RoadInTheWay);
    WB_EXPECT_EQ(p.profile.size(), 38u);
    i32 top = 0;
    for (const ProfilePoint& pt : p.profile) top = std::max(top, pt.track_mm);
    WB_EXPECT(top >= (kLand + 6) * 1000);
    WB_MUST(w, c);
    WB_EXPECT_EQ(w.map.road_bridges.size(), 1u);
    // The corridor under it is untouched.
    WB_EXPECT(road_is_corridor(w.map.tile(40, 18).road) && road_is_motorway(w.map.tile(40, 20).road) && road_edges(w.map.tile(40, 20).road) == 10);
    // Buses run over it.
    const u32 a = WB_MUST(w, cmd::build_road_stop(40, 4, kPartBusStop, 0, -2)).id;
    const u32 b = WB_MUST(w, cmd::build_road_stop(40, 36, kPartBusStop, 0, -2)).id;
    const u32 depot = WB_MUST(w, cmd::build_road_depot(41, 6, kEdgeW)).id;
    const u32 line = WB_MUST(w, cmd::create_line()).id;
    WB_MUST(w, cmd::line_add_stop(line, a, 0, 0));
    WB_MUST(w, cmd::line_add_stop(line, b, 0, 0));
    WB_MUST(w, cmd::line_set_consist(line, {content->find_vehicle("test_bus")}));
    const u32 bus = WB_MUST(w, cmd::buy_road_vehicle(line, depot)).id;
    u32 arrivals = 0;
    double highest = 0;
    bool on_deck = false;
    for (int t = 0; t < 30 * 300; ++t) {
        w.step();
        for (const Event& e : w.events) arrivals += e.type == EventType::RoadVehicleArrived ? 1u : 0u;
        w.events.clear();
        const RoadVehicle* v = w.road_vehicles.get(bus);
        if (v == nullptr || v->path.empty() || v->state == RoadState::InDepot) continue;
        const RoadStep& s = v->path[v->head_idx];
        if (s.bridge != 0) {
            on_deck = true;
            present::RoadLanePoint lp;
            present::road_lane_at(w.map, nullptr, s, v->head_off, 1.5, lp);
            highest = std::max(highest, lp.z);
        }
    }
    std::printf("  a bus over it: %u arrivals, highest %.1f m (the land is at %d m)\n", arrivals, highest, kLand);
    WB_EXPECT(on_deck);
    WB_EXPECT(arrivals >= 3);
    WB_EXPECT(highest >= kLand + 6.0);
    // It saves and loads with its bridge.
    std::vector<u8> snap;
    w.save_snapshot(snap);
    World back;
    std::string err;
    WB_EXPECT(back.load_snapshot(snap.data(), snap.size(), content, &err));
    WB_EXPECT_EQ(back.hash(), w.hash());
    WB_EXPECT_EQ(back.map.road_bridges.size(), 1u);
    // Ambient traffic's walker goes over it too: from the street south of it northwards, straight on.
    {
        RoadStep ws;
        WB_EXPECT(present::road_step_start(w.map, 40, 8, kPieceNS, 0, ws));
        u32 on = 0, after = 0;
        for (int k = 0; k < 40; ++k) {
            present::RoadStepList next;
            present::road_next_steps(w.map, ws, next);
            if (next.n == 0) break;
            int pick = 0;
            for (int q = 0; q < next.n; ++q)
                if (next.v[q].exit == kEdgeN) pick = q;
            ws = next.v[pick];
            if (ws.bridge != 0) ++on;
            else if (on > 0) ++after;
        }
        std::printf("  the walker: %u steps on the bridge, %u after it\n", on, after);
        WB_EXPECT_EQ(on, 17u);
        WB_EXPECT(after > 3);
    }
    // The geometry draws it.
    present::RoadGeometry g;
    present::build_road_geometry(w.map, nullptr, 0, 0, 96, 48, g);
    WB_EXPECT_EQ(g.bridges.size(), 1u);
}

WB_TEST(a_diagonal_road_bridges_a_river) {
    ContentPtr content = road_content();
    World w;
    w.init(content, 64, 64, kLand, 3);
    w.tier = static_cast<u8>(content->find_tier("medium"));
    w.companies[0].money = 5000000;
    w.companies[0].unlimited = false;
    // A river four tiles wide, north to south (water at 3 over a bed at 2).
    for (i32 y = 0; y <= 64; ++y)
        for (i32 x = 31; x <= 34; ++x) w.map.set_corner(x, y, 2);
    WB_MUST(w, cmd::set_water(30, 0, 34, 63, 3));
    const Command c = tool::drag_road(w.map, tool::Node{2 * 14, 2 * 14 + 1}, tool::Node{2 * 50, 2 * 50 + 1}, tool::RoadDragOptions{});
    std::vector<RoadBridge> bridges;
    road_bridges_of(c, bridges);
    const Plan p = expect_plan_ok(w, c, "a diagonal over the river");
    WB_EXPECT_EQ(bridges.size(), 1u);
    if (!bridges.empty()) std::printf("  a diagonal bridge of %d pieces, top %.1f m\n", bridges[0].pieces, bridges[0].top_mm / 1000.0);
    WB_MUST(w, c);
    WB_EXPECT(!bridges.empty() && (bridges[0].heading & 1) == 1);
    // Taken away whole from either end.
    if (!bridges.empty()) {
        i32 bx = 0, by = 0;
        road_bridge_node(bridges[0], bridges[0].pieces, bx, by);
        WB_MUST(w, cmd::remove_road_bridge(bx, by));
        WB_EXPECT(w.map.road_bridges[0].pieces == 0 && road_bridge_from(w.map, bridges[0].hx, bridges[0].hy, bridges[0].heading) < 0);
    }
}

WB_TEST(the_road_authority_lays_a_planned_motorway_when_its_year_comes) {
    ContentPtr content = road_content();
    World w;
    w.init(content, 192, 48, kLand, 3);
    w.tier = static_cast<u8>(content->find_tier("medium"));
    add_town(w, "Ashby", 12, kRow);
    add_town(w, "Brandon", 178, kRow);
    WB_MUST(w, cmd::set_calendar_date(1955, 100));
    // From the edge of one town to the other's, along row 30 with a bend north-east and back.
    const std::vector<std::pair<i32, i32>> line = {{20 * 8000, 30 * 8000 + 4000}, {60 * 8000, 30 * 8000 + 4000}, {75 * 8000, 45 * 8000 + 4000}, {170 * 8000, 45 * 8000 + 4000}};
    WB_MUST(w, cmd::plan_motorway(1962, -1, line));
    WB_EXPECT_EQ(w.motorway_plans.size(), 1u);
    WB_EXPECT((w.map.tile(40, 30).flags & kTileRoadReserve) != 0 && w.map.tile(40, 30).road == 0);
    // It saves and loads as a plan.
    std::vector<u8> snap;
    w.save_snapshot(snap);
    World back;
    std::string err;
    WB_EXPECT(back.load_snapshot(snap.data(), snap.size(), content, &err));
    WB_EXPECT_EQ(back.motorway_plans.size(), 1u);
    // 1962 comes: it is laid, a town's road, with its corridor; its land is no longer kept.
    WB_MUST(w, cmd::set_calendar_date(1962, 364));
    for (int t = 0; t < 30 * 60 * 3; ++t) w.step();
    std::printf("  in %d: plan state %u, tries %u\n", w.cal.year, w.motorway_plans[0].state, w.motorway_plans[0].tries);
    WB_EXPECT_EQ(w.motorway_plans[0].state, 1u);
    WB_EXPECT(road_is_motorway(w.map.tile(40, 30).road) && w.map.tile(40, 30).owner == 0xFF);
    WB_EXPECT((w.map.tile(40, 30).flags & kTileRoadReserve) == 0);
    WB_EXPECT(road_is_corridor(w.map.tile(40, 32).road));
    // A plan whose year has passed is laid at once (a map that starts late), with its interchange where a road crosses.
    WB_MUST(w, tool::drag_road(w.map, tool::Node{2 * 90 + 1, 2}, tool::Node{2 * 90 + 1, 2 * 30}, tool::RoadDragOptions{})); // column 90, rows 0..29
    WB_MUST(w, cmd::plan_motorway(1960, -1, {{50 * 8000, 10 * 8000 + 4000}, {130 * 8000, 10 * 8000 + 4000}}, {{180, 21}}));
    WB_EXPECT(w.motorway_plans.back().state == 1 && road_is_motorway(w.map.tile(80, 10).road));
    std::printf("  a late plan with an interchange: built %u, %zu links\n", w.motorway_plans.back().built, w.map.road_links.size());
    WB_EXPECT_EQ(w.motorway_plans.back().built, 1u);
    WB_EXPECT_EQ(w.map.road_links.size(), 4u);
}

WB_TEST(a_road_is_upgraded_in_place_along_a_drag) {
    RoadGame g;
    make_road_game(g);
    World& w = g.w;
    // The street between the towns (row kRow) becomes a main road between x 20 and 50, a town's road staying the town's.
    const Command up = tool::road_upgrade_along(w.map, tool::Node{40, 2 * kRow + 1}, tool::Node{100, 2 * kRow + 1}, kRoadMain);
    const Plan p = expect_plan_ok(w, up, "upgrade");
    std::printf("  upgrade: %zu tiles, %lld\n", p.items.size(), static_cast<long long>(p.cost));
    WB_EXPECT(p.items.size() >= 29u && p.cost > 0);
    WB_MUST(w, up);
    WB_EXPECT_EQ(road_class(w.map.tile(30, kRow).road), kRoadMain);
    WB_EXPECT_EQ(road_class(w.map.tile(55, kRow).road), kRoadStreet);
    // Nothing to do over a main road already.
    const Command again = tool::road_upgrade_along(w.map, tool::Node{40, 2 * kRow + 1}, tool::Node{100, 2 * kRow + 1}, kRoadMain);
    std::vector<RoadItem> its;
    road_items_of(again, its);
    WB_EXPECT(its.empty());
}

// How many of the map's slip links a vehicle can drive onto (the piece into the link's start runs in its heading)
// and off (the tile beyond its end has the arm to it).
u32 links_joined(const Map& m) {
    u32 n = 0;
    for (const RoadLink& l : m.road_links) {
        const u32 h = l.heading;
        const i32 ax = (2 * l.ax - kHeadingHx[h]) / 4, ay = (2 * l.ay - kHeadingHy[h]) / 4;
        const i32 bx = (2 * l.bx + kHeadingHx[h]) / 4, by = (2 * l.by + kHeadingHy[h]) / 4;
        if (!m.has_tile(ax, ay) || !m.has_tile(bx, by)) continue;
        int out_edge = -1, in_edge = -1;
        for (int e = 0; e < 4; ++e) {
            if (kEdgeHx[e] == l.ax - 2 * ax && kEdgeHy[e] == l.ay - 2 * ay) out_edge = e;
            if (kEdgeHx[e] == l.bx - 2 * bx && kEdgeHy[e] == l.by - 2 * by) in_edge = e;
        }
        const u16 ra = m.tile(ax, ay).road, rb = m.tile(bx, by).road;
        bool onto = false;
        if (out_edge >= 0 && (ra & (1u << out_edge)) != 0)
            for (u8 e = 0; e < 4; ++e) {
                u32 dir = 0;
                if (e == out_edge || (ra & (1u << e)) == 0) continue;
                const int pc = road_piece_of(e, static_cast<u8>(out_edge), &dir);
                if (pc >= 0 && kPieceHeading[pc][dir] == h) onto = true;
            }
        if (onto && in_edge >= 0 && (rb & (1u << in_edge)) != 0) ++n;
    }
    return n;
}

WB_TEST(a_diamond_interchange_takes_buses_on_and_off_a_motorway) {
    ContentPtr content = road_content();
    World w;
    w.init(content, 200, 72, kLand, 3);
    w.tier = static_cast<u8>(content->find_tier("medium"));
    w.companies[0].money = 50000000;
    w.companies[0].unlimited = false;
    WB_MUST(w, cmd::set_calendar_date(1970, 100));
    tool::RoadDragOptions mo;
    mo.cls = kRoadMotorway;
    WB_MUST(w, tool::drag_road(w.map, tool::Node{20, 61}, tool::Node{360, 61}, mo)); // row 30, tiles 10..179
    tool::RoadDragOptions art;
    art.cls = kRoadArterial;
    WB_MUST(w, tool::drag_road(w.map, tool::Node{360, 61}, tool::Node{392, 61}, art)); // on east to tile 195
    WB_MUST(w, tool::drag_road(w.map, tool::Node{201, 4}, tool::Node{201, 138}, tool::RoadDragOptions{})); // column 100, over the motorway
    const Command ic = cmd::build_interchange(200, 61, 2);
    const Plan ip = w.plan(ic);
    if (!ip.ok()) std::printf("  interchange: %s at %d,%d\n", err_text(ip.problems[0].code), ip.problems[0].x, ip.problems[0].y);
    WB_EXPECT(ip.ok());
    WB_MUST(w, ic);
    std::printf("  interchange: %zu links, %zu tiles of slip road, %lld\n", w.map.road_links.size(), ip.items.size(), static_cast<long long>(ip.cost));
    WB_EXPECT_EQ(w.map.road_links.size(), 4u);
    WB_EXPECT_EQ(links_joined(w.map), 4u);
    // A bus from the crossing road north of the motorway to the arterial at its east end, and back.
    const u32 a = WB_MUST(w, cmd::build_road_stop(100, 60, kPartBusStop, 0, -2)).id;
    const u32 b = WB_MUST(w, cmd::build_road_stop(192, 30, kPartBusStop, 0, -2)).id;
    const u32 depot = WB_MUST(w, cmd::build_road_depot(101, 62, kEdgeW)).id;
    const u32 line = WB_MUST(w, cmd::create_line()).id;
    WB_MUST(w, cmd::line_add_stop(line, a, 0, 0));
    WB_MUST(w, cmd::line_add_stop(line, b, 0, 0));
    WB_MUST(w, cmd::line_set_consist(line, {content->find_vehicle("test_bus")}));
    const u32 bus = WB_MUST(w, cmd::buy_road_vehicle(line, depot)).id;
    u32 arrivals = 0, on_links = 0;
    for (int t = 0; t < 30 * 900; ++t) {
        w.step();
        for (const Event& e : w.events) arrivals += e.type == EventType::RoadVehicleArrived ? 1u : 0u;
        w.events.clear();
        const RoadVehicle* v = w.road_vehicles.get(bus);
        if (v != nullptr && !v->path.empty() && v->state != RoadState::InDepot && v->path[v->head_idx].move == kMoveLink) ++on_links;
    }
    std::printf("  a bus through the interchange: %u arrivals, %u ticks on its links; state %d reason %d\n", arrivals, on_links, static_cast<int>(w.road_vehicles.get(bus)->state), static_cast<int>(w.road_vehicles.get(bus)->reason));
    WB_EXPECT(arrivals >= 3);
    WB_EXPECT(on_links > 0);
    // It saves and loads with its links.
    std::vector<u8> snap;
    w.save_snapshot(snap);
    World back;
    std::string err;
    const bool loaded = back.load_snapshot(snap.data(), snap.size(), content, &err);
    if (!loaded) std::printf("  load: %s\n", err.c_str());
    WB_EXPECT(loaded);
    if (loaded) WB_EXPECT_EQ(back.hash(), w.hash());
}

WB_TEST(the_road_authority_gives_a_town_near_its_new_motorway_a_way_on) {
    ContentPtr content = road_content();
    World w;
    w.init(content, 256, 96, kLand, 3);
    w.tier = static_cast<u8>(content->find_tier("medium"));
    add_town(w, "Ashby", 120, 16);
    WB_MUST(w, tool::drag_road(w.map, 104, 16, 136, 16)); // its high street (rows kRow and kRow + 1 are clear of houses)
    WB_MUST(w, cmd::set_calendar_date(1975, 100));
    WB_MUST(w, cmd::plan_motorway(1970, -1, {{20 * 8000, 48 * 8000 + 4000}, {230 * 8000, 48 * 8000 + 4000}}));
    std::printf("  laid: state %u, %zu links, %zu bridges\n", w.motorway_plans[0].state, w.map.road_links.size(), w.map.road_bridges.size());
    WB_EXPECT_EQ(w.motorway_plans[0].state, 1u);
    WB_EXPECT_EQ(w.map.road_links.size(), 4u);
    WB_EXPECT(w.map.road_bridges.size() >= 1u);
    WB_EXPECT_EQ(links_joined(w.map), 4u);
}

// A diamond on a motorway running north and south: its four slip roads start and end at their links' nodes
// (a polyline keeps its first point when its first leg runs from there; 2026-11-15 two slips came loose).
WB_TEST(a_diamond_on_a_north_south_motorway_joins_all_four_links) {
    ContentPtr content = road_content();
    World w;
    w.init(content, 72, 200, kLand, 3);
    w.tier = static_cast<u8>(content->find_tier("medium"));
    w.companies[0].unlimited = true;
    WB_MUST(w, cmd::set_calendar_date(1970, 100));
    tool::RoadDragOptions mo;
    mo.cls = kRoadMotorway;
    WB_MUST(w, tool::drag_road(w.map, tool::Node{61, 20}, tool::Node{61, 360}, mo)); // column 30, tiles 10..179
    WB_MUST(w, tool::drag_road(w.map, tool::Node{4, 201}, tool::Node{138, 201}, tool::RoadDragOptions{})); // row 100, over the motorway
    for (const i32 h : {0, 4}) {
        const Command ic = cmd::build_interchange(61, 200, h);
        const Plan ip = w.plan(ic);
        if (!ip.ok()) std::printf("  interchange %d: %s at %d,%d\n", h, err_text(ip.problems[0].code), ip.problems[0].x, ip.problems[0].y);
        if (ip.ok()) {
            WB_MUST(w, ic);
            break;
        }
    }
    std::printf("  north-south diamond: %zu links, %u joined\n", w.map.road_links.size(), links_joined(w.map));
    WB_EXPECT_EQ(w.map.road_links.size(), 4u);
    WB_EXPECT_EQ(links_joined(w.map), 4u);
}

// A polyline whose first point is a node starts there even when its first leg cannot run exactly from it (a slip
// road from its link's node); one from a tile's centre starts at a node near it from which the leg runs.
WB_TEST(a_polyline_keeps_a_first_point_given_on_a_node) {
    ContentPtr content = road_content();
    World w;
    w.init(content, 64, 64, kLand, 3);
    tool::RoadDragOptions o;
    const auto mm = [](i32 hx, i32 hy) { return std::pair<i32, i32>{hx * kHalfTileMm, hy * kHalfTileMm}; };
    tool::RoadRoute rr;
    // from the south edge of tile (30, 10) towards a point ten half tiles east and two north: no exact dogleg from there
    const Command c = tool::road_polyline(w.map, {mm(61, 20), mm(71, 22), mm(71, 40)}, o);
    WB_EXPECT(road_route_of(c, rr));
    WB_EXPECT(rr.hx == 61 && rr.hy == 20);
    // from the tile's centre: a node near it
    const Command d = tool::road_polyline(w.map, {{30 * 8000 + 4000, 10 * 8000 + 4000}, {30 * 8000 + 4000, 30 * 8000 + 4000}}, o);
    WB_EXPECT(road_route_of(d, rr));
    WB_EXPECT(abs_of(rr.hx - 61) <= 2 && abs_of(rr.hy - 21) <= 2 && !rr.heads.empty());
}

// Trunk roads: the road authority makes the country road between two big towns arterial, a stretch at a time,
// leaving a level crossing on it as it was.
WB_TEST(the_road_authority_makes_the_road_between_two_big_towns_arterial) {
    ContentPtr content = road_content();
    World w;
    w.init(content, 256, 64, kLand, 3);
    w.tier = static_cast<u8>(content->find_tier("medium"));
    WB_MUST(w, cmd::set_calendar_date(1935, 100));
    tool::RoadDragOptions mo;
    mo.cls = kRoadMain;
    WB_MUST(w, tool::drag_road(w.map, 20, kRow, 200, kRow, mo));
    add_town(w, "Ashby", 20, kRow);
    add_town(w, "Brandon", 200, kRow);
    for (u32 s = 0; s < w.towns.slot_count(); ++s)
        if (w.towns.alive_at(s)) w.towns.at(s).population = 8000;
    trunk_roads_month(w);
    u32 arterial = 0, main = 0;
    for (i32 x = 20; x <= 200; ++x) {
        const i32 c = road_class(w.map.tile(x, kRow).road);
        arterial += c == kRoadArterial ? 1u : 0u;
        main += c == kRoadMain ? 1u : 0u;
    }
    std::printf("  trunk road: %u tiles arterial, %u main\n", arterial, main);
    WB_EXPECT(arterial >= 170u);
    // Small towns: nothing.
    World v;
    v.init(content, 256, 64, kLand, 3);
    WB_MUST(v, cmd::set_calendar_date(1935, 100));
    WB_MUST(v, tool::drag_road(v.map, 20, kRow, 200, kRow, mo));
    add_town(v, "Ashby", 20, kRow);
    add_town(v, "Brandon", 200, kRow);
    trunk_roads_month(v);
    WB_EXPECT_EQ(road_class(v.map.tile(100, kRow).road), kRoadMain);
}

WB_TEST(a_save_from_before_the_road_geometry_loads_and_its_buses_run_on) {
    // A running road game saved, then its 'RGEO' block taken out: what a save from before this pass looks like.
    RoadGame g;
    make_road_game(g);
    World& w = g.w;
    for (int k = 0; k < 3; ++k) WB_MUST(w, cmd::buy_road_vehicle(g.line, g.depot));
    for (int t = 0; t < 30 * 90; ++t) w.step();
    std::vector<u8> raw;
    w.save_snapshot_raw(raw);
    const u8 tag[4] = {'R', 'G', 'E', 'O'};
    std::size_t at = 0;
    for (std::size_t i = 0; i + 8 <= raw.size(); ++i)
        if (std::equal(tag, tag + 4, raw.begin() + static_cast<std::ptrdiff_t>(i))) at = i;
    WB_EXPECT(at != 0);
    const u32 n = static_cast<u32>(raw[at + 4]) | (static_cast<u32>(raw[at + 5]) << 8) | (static_cast<u32>(raw[at + 6]) << 16) | (static_cast<u32>(raw[at + 7]) << 24);
    raw.erase(raw.begin() + static_cast<std::ptrdiff_t>(at), raw.begin() + static_cast<std::ptrdiff_t>(at + 8 + n));
    World old;
    std::string err;
    const bool loaded = old.load_snapshot(raw.data(), raw.size(), w.content, &err);
    if (!loaded) std::printf("  load: %s\n", err.c_str());
    WB_EXPECT(loaded);
    if (!loaded) return;
    u32 arrivals = 0;
    for (int t = 0; t < 30 * 300; ++t) {
        old.step();
        for (const Event& e : old.events) arrivals += e.type == EventType::RoadVehicleArrived ? 1u : 0u;
        old.events.clear();
    }
    std::printf("  an old save's buses: %u arrivals in 5 minutes\n", arrivals);
    WB_EXPECT(arrivals >= 4);
}

WB_TEST(a_motorway_polyline_curves_every_bend_both_ways) {
    ContentPtr content = road_content();
    World w;
    w.init(content, 320, 320, kLand, 3);
    w.tier = static_cast<u8>(content->find_tier("medium"));
    w.companies[0].unlimited = true;
    WB_MUST(w, cmd::set_calendar_date(1990, 100));
    // North, north-east, north, north-east, north: four bends, every run 40 tiles or more (as world's seed 19 line).
    const auto p = [](i32 x, i32 y) { return std::pair<i32, i32>{x * 8000, y * 8000 + 4000}; };
    tool::RoadDragOptions mo;
    mo.cls = kRoadMotorway;
    const Command c = tool::road_polyline(w.map, {p(40, 10), p(40, 60), p(90, 110), p(90, 200), p(140, 250), p(140, 300)}, mo);
    std::vector<TrackCurve> curves;
    road_curves_of(c, curves);
    const Plan pl = w.plan(c);
    for (const auto& pr : pl.problems) std::printf("    problem %s at %d,%d\n", err_text(pr.code), pr.x, pr.y);
    std::printf("  %zu curves:", curves.size());
    for (const TrackCurve& cv : curves) std::printf(" (%d,%d h%d %+d r%d)", cv.hx, cv.hy, cv.heading, cv.turn, cv.radius_mm / 1000);
    std::printf("\n");
    WB_EXPECT_EQ(curves.size(), 4u);
    WB_EXPECT(pl.ok());
}
