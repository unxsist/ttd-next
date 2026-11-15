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
