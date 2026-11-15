// Destinations and transfers (docs/mechanics/15, docs/core/api.md 19): three towns in a row, a
// line from the west town to the middle one and another from the middle one to the east town,
// meeting at one station of two parts. People from the west for the east change in the middle.
#include <algorithm>
#include <cstdlib>

#include "test_util.h"
#include "wb/api.h"
#include "wb/balance.h"
#include "wb/present/why.h"
#include "wb/road.h"
#include "wb/tool.h"

using namespace wb;

namespace {

constexpr i32 kLand = 4;
constexpr i32 kRow = 24;

void add_town(World& w, const char* name, i32 cx, i32 cy) {
    WB_MUST(w, cmd::create_town(cx, cy, name));
    const char* kinds[3] = {"house_cottage_a", "house_terrace_a", "house_cottage_b"};
    int n = 0;
    for (i32 y = cy - 8; y <= cy + 6; y += 2) {
        if (y == kRow || y == kRow + 1) continue;
        for (i32 x = cx - 6; x <= cx + 4; x += 2) {
            const int type = w.content->find_object(kinds[n % 3]);
            WB_MUST(w, cmd::place_object(type, x * kTileMm + kHalfTileMm, y * kTileMm + kHalfTileMm, 0, static_cast<i32>(n)));
            ++n;
        }
    }
}

void lay(World& w, const ContentPtr& content, tool::Node a, tool::Node b) {
    tool::DragOptions opt;
    const Command c = tool::drag_track(w.map, *content, a, b, opt);
    const Plan plan = w.plan(c);
    if (!plan.ok()) std::printf("  lay %d,%d -> %d,%d: %s at %d,%d\n", a.hx, a.hy, b.hx, b.hy, err_text(plan.first_error()), plan.problems[0].x, plan.problems[0].y);
    WB_EXPECT(plan.ok() && !plan.items.empty());
    w.execute(c);
}

u32 build_id(World& w, const Command& c, const char* what) {
    const Plan plan = w.plan(c);
    if (!plan.ok()) std::printf("  %s: %s at %d,%d\n", what, err_text(plan.problems[0].code), plan.problems[0].x, plan.problems[0].y);
    const CmdResult r = w.execute(c);
    WB_EXPECT(r.ok());
    return r.id;
}

u32 make_line(World& w, const ContentPtr& content, const char* name, u32 a, u32 b, u32 depot) {
    const u32 line = WB_MUST(w, cmd::create_line()).id;
    WB_MUST(w, cmd::set_name(2, line, name));
    WB_MUST(w, cmd::line_add_stop(line, a, 0, 0));
    WB_MUST(w, cmd::line_add_stop(line, b, 0, 0));
    std::vector<i32> consist;
    for (const char* id : {"loco_tank_a", "coach_a", "coach_a", "coach_brake_a"}) consist.push_back(content->find_vehicle(id));
    WB_MUST(w, cmd::line_set_consist(line, consist));
    WB_MUST(w, cmd::buy_train(line, depot));
    return line;
}

// The game content with a test bus (core 1's tests do the same until content has buses).
ContentPtr bus_content() {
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
    content = c;
    return content;
}

struct Row {
    World w;
    u32 west = kNoId, mid = kNoId, east = kNoId; // stations
    u32 line_a = kNoId, line_b = kNoId;
    u32 town_west = kNoId, town_mid = kNoId, town_east = kNoId;
    u32 town_up = kNoId, up_stop = kNoId, bus_line = kNoId; // the feeder (make_row's `feeder`)
};

// 176 x 48 tiles of plain; Westbank at x 20, Midford at x 88, Eastholm at x 156.
// Line A: Westbank (18..25) to Midford's west part (72..79), a terminus at each end.
// Line B: Midford's east part (98..105, the same station) to Eastholm (150..157).
void make_row(Row& r, const ContentPtr& content, bool destinations, bool line_b = true, bool feeder = false) {
    World& w = r.w;
    w.init(content, 176, feeder ? 80 : 48, kLand, 11);
    w.tier = static_cast<u8>(content->find_tier("medium"));
    w.companies[0].active = true;
    w.companies[0].name = "Test Railway";
    w.companies[0].money = 10000000;
    add_town(w, "Westbank", 20, kRow);
    add_town(w, "Midford", 88, kRow);
    add_town(w, "Eastholm", 156, kRow);
    r.town_west = w.towns.id_at(0);
    r.town_mid = w.towns.id_at(1);
    r.town_east = w.towns.id_at(2);
    WB_MUST(w, cmd::set_rules(1));
    if (destinations) WB_MUST(w, cmd::set_demand(1));
    r.west = build_id(w, tool::platform(w.map, 18, kRow, kAxisEW, 8), "west");
    r.mid = build_id(w, tool::platform(w.map, 72, kRow, kAxisEW, 8), "mid west part");
    build_id(w, tool::platform(w.map, 98, kRow, kAxisEW, 8, r.mid), "mid east part");
    r.east = build_id(w, tool::platform(w.map, 150, kRow, kAxisEW, 8), "east");
    lay(w, content, tool::Node{52, 2 * kRow + 1}, tool::Node{144, 2 * kRow + 1});
    lay(w, content, tool::Node{212, 2 * kRow + 1}, tool::Node{300, 2 * kRow + 1});
    const u32 depot_a = build_id(w, tool::depot(w.map, 30, kRow + 1, kEdgeS), "depot a");
    lay(w, content, tool::Node{61, 2 * kRow + 2}, tool::Node{62, 2 * kRow + 1});
    const u32 depot_b = build_id(w, tool::depot(w.map, 120, kRow + 1, kEdgeS), "depot b");
    lay(w, content, tool::Node{241, 2 * kRow + 2}, tool::Node{242, 2 * kRow + 1});
    r.line_a = make_line(w, content, "Westbank - Midford", r.west, r.mid, depot_a);
    if (line_b) r.line_b = make_line(w, content, "Midford - Eastholm", r.mid, r.east, depot_b);
    if (!feeder) return;
    // Upton, a village 38 tiles south of Westbank, out of the railway's reach; a road from it to a bus
    // stop beside Westbank's platforms (a part of the same station), and a bus.
    add_town(w, "Upton", 20, 62);
    r.town_up = w.towns.id_at(3);
    WB_MUST(w, tool::drag_road(w.map, 28, 26, 28, 64));
    WB_EXPECT_EQ(WB_MUST(w, cmd::build_road_stop(28, 27, kPartBusStop, 0, static_cast<i32>(r.west))).id, r.west);
    r.up_stop = WB_MUST(w, cmd::build_road_stop(28, 61, kPartBusStop, 0, -2)).id;
    const u32 bus_depot = WB_MUST(w, cmd::build_road_depot(29, 44, kEdgeW)).id;
    r.bus_line = WB_MUST(w, cmd::create_line()).id;
    WB_MUST(w, cmd::set_name(2, r.bus_line, "Upton bus"));
    WB_MUST(w, cmd::line_add_stop(r.bus_line, r.up_stop, 0, 0));
    WB_MUST(w, cmd::line_add_stop(r.bus_line, r.west, 0, 0));
    WB_MUST(w, cmd::line_set_consist(r.bus_line, {content->find_vehicle("test_bus")}));
    WB_MUST(w, cmd::buy_road_vehicle(r.bus_line, bus_depot));
    WB_MUST(w, cmd::buy_road_vehicle(r.bus_line, bus_depot));
}

struct Sums {
    i64 delivered_money = 0;
    i64 leg_money = 0;
    u32 delivered = 0;
    u32 changed = 0;
    u32 changed_at_mid = 0;
};

Sums sums(const World& w, u32 mid) {
    Sums s;
    for (const Event& e : w.events) {
        if (e.type == EventType::CargoDelivered) {
            s.delivered_money += e.value;
            s.delivered += e.d;
        } else if (e.type == EventType::CargoTransferred) {
            s.leg_money += e.value;
            s.changed += e.d;
            if (e.b == mid) s.changed_at_mid += e.d;
        }
    }
    return s;
}

u32 waiting_sum(const StationCargo& sc) {
    u32 n = 0;
    for (const CargoPacket& p : sc.packets) n += p.amount;
    return n;
}

const PlaceFlow* flow_of(const Town& t, u32 to_town, int cargo) {
    for (const PlaceFlow& f : t.flows)
        if (f.to == place_town(to_town) && f.cargo == cargo) return &f;
    return nullptr;
}

} // namespace

WB_TEST(destinations_people_change_between_lines_and_each_leg_is_paid) {
    const ContentPtr content = wbt::game_content();
    Row r;
    make_row(r, content, true);
    World& w = r.w;
    const int pax = content->passengers;
    for (u32 i = 0; i < 6 * balance::kMonthTicks; ++i) {
        w.step();
        if (i % 997 == 0) // the packets always add up to what waits
            for (u32 s = 0; s < w.stations.slot_count(); ++s)
                if (w.stations.alive_at(s))
                    for (const StationCargo& sc : w.stations.at(s).cargo) WB_EXPECT_EQ(waiting_sum(sc), sc.waiting);
    }
    const Sums s = sums(w, r.mid);
    std::printf("  delivered %u for %lld, changed %u (at Midford %u) for %lld\n", s.delivered, static_cast<long long>(s.delivered_money), s.changed,
                s.changed_at_mid, static_cast<long long>(s.leg_money));
    WB_EXPECT(s.delivered > 100);
    WB_EXPECT(s.changed_at_mid > 20);   // people from Westbank for Eastholm (and back) change at Midford
    WB_EXPECT(s.leg_money > 0);         // the feeding leg is paid at once
    WB_EXPECT_EQ(s.changed, s.changed_at_mid);
    // Westbank's people reach Eastholm, and the town knows it.
    const Town& west = *w.towns.get(r.town_west);
    const PlaceFlow* to_east = flow_of(west, r.town_east, pax);
    // With one train a line the queues are long: Westbank's people for Eastholm have changed at
    // Midford and wait there for line B, or have already arrived.
    u32 changed_for_east = 0;
    for (const CargoPacket& p : w.stations.get(r.mid)->cargo[pax].packets)
        changed_for_east += p.from == place_town(r.town_west) && p.to == place_town(r.town_east) && p.next == r.east && p.transit > 0 ? p.amount : 0;
    WB_EXPECT(to_east != nullptr && (to_east->carried_month + to_east->carried_last > 0 || changed_for_east > 0));
    const PlaceFlow* to_mid = flow_of(west, r.town_mid, pax);
    WB_EXPECT(to_mid != nullptr && to_mid->carried_month + to_mid->carried_last > 0);
    // The nearer, equal town draws more than the farther one.
    WB_EXPECT(to_mid != nullptr && to_east != nullptr && to_mid->potential > to_east->potential);
    // Line B earns from its own deliveries; line A from its own and from the legs it fed.
    const Line& a = *w.lines.get(r.line_a);
    WB_EXPECT(a.leg_income_month + a.leg_income_last > 0);
    // At Westbank people for Eastholm wait for line A to Midford, where they change.
    const Station& wst = *w.stations.get(r.west);
    bool via_mid = false;
    for (const CargoPacket& p : wst.cargo[pax].packets) via_mid = via_mid || (p.to == place_town(r.town_east) && p.next == r.mid && p.target == r.east);
    WB_EXPECT(via_mid);
}

WB_TEST(destinations_a_feeder_adds_traffic_and_a_lost_line_strands_them) {
    const ContentPtr content = wbt::game_content();
    // Midford's passengers on line B only: with line A gone they have one destination less.
    Row both, alone;
    make_row(both, content, true);
    make_row(alone, content, true, true);
    WB_MUST(alone.w, cmd::train_set_line(alone.w.trains.id_at(0), -1)); // line A has no train: only Midford - Eastholm runs
    for (u32 i = 0; i < 4 * balance::kMonthTicks; ++i) {
        both.w.step();
        alone.w.step();
    }
    const int pax = content->passengers;
    const u32 loaded_both = both.w.stations.get(both.mid)->cargo[pax].loaded_last;
    const u32 loaded_alone = alone.w.stations.get(alone.mid)->cargo[pax].loaded_last;
    std::printf("  Midford boarded last month: %u with both lines, %u with one\n", loaded_both, loaded_alone);
    WB_EXPECT(loaded_both > loaded_alone); // a second destination adds its own people

    // Take line B's train off: those waiting at Midford for Eastholm cannot get there any more.
    World& w = both.w;
    WB_MUST(w, cmd::train_set_line(w.trains.id_at(1), -1));
    for (u32 i = 0; i < 2 * balance::kRatingPeriod + 10; ++i) w.step();
    const Station& mid = *w.stations.get(both.mid);
    u32 stuck = 0, moving = 0;
    for (const CargoPacket& p : mid.cargo[pax].packets) (p.to == place_town(both.town_east) && p.next == kNoId ? stuck : moving) += p.amount;
    WB_EXPECT(stuck > 0);
    Sim sim(content);
    // Their Why? says so, in the station window's words.
    std::vector<u8> bytes;
    w.save_snapshot(bytes);
    std::string err;
    WB_EXPECT(sim.load_state(bytes.data(), bytes.size(), &err));
    const auto snap = sim.snapshot();
    bool said = false;
    for (std::size_t i = 0; i < snap->stations.size(); ++i) {
        if (snap->stations[i].id != both.mid) continue;
        for (const WaitingGroup& g : snap->stations[i].cargo[pax].groups) {
            if (g.next != kNoId || g.to != place_town(both.town_east)) continue;
            const std::string text = why_waiting(*snap, both.mid, static_cast<u8>(pax), g);
            std::printf("  %s\n", text.c_str());
            said = text.find("cannot get there") != std::string::npos && text.find("Eastholm") != std::string::npos;
        }
    }
    WB_EXPECT(said);
    // Past their patience they give up and go home: the platform empties.
    for (u32 i = 0; i < static_cast<u32>(content->cargo[static_cast<std::size_t>(pax)].patience_ticks) + 2 * balance::kRatingPeriod; ++i) w.step();
    u32 still = 0;
    for (const CargoPacket& p : w.stations.get(both.mid)->cargo[pax].packets) still += p.to == place_town(both.town_east) && p.next == kNoId ? p.amount : 0;
    WB_EXPECT(still < stuck / 4);
}

WB_TEST(destinations_save_load_and_continue_is_identical) {
    const ContentPtr content = wbt::game_content();
    Row r;
    make_row(r, content, true);
    for (u32 i = 0; i < 2 * balance::kMonthTicks + 377; ++i) r.w.step();
    std::vector<u8> bytes;
    r.w.save_snapshot(bytes);
    World again;
    std::string err;
    WB_EXPECT(again.load_snapshot(bytes.data(), bytes.size(), content, &err));
    WB_EXPECT(again.hash() == r.w.hash());
    for (u32 i = 0; i < balance::kMonthTicks; ++i) {
        r.w.step();
        again.step();
    }
    WB_EXPECT(again.hash() == r.w.hash());
    WB_EXPECT_EQ(again.companies[0].money, r.w.companies[0].money);
}

WB_TEST(destinations_one_line_earns_about_what_anywhere_did) {
    // Line A alone (no line B): under destinations everyone from Westbank goes to Midford and
    // back, at about slice 1's volume.
    const ContentPtr content = wbt::game_content();
    Row dest, any;
    make_row(dest, content, true, false);
    make_row(any, content, false, false);
    for (u32 i = 0; i < 8 * balance::kMonthTicks; ++i) {
        dest.w.step();
        any.w.step();
    }
    const i64 a = sums(any.w, any.mid).delivered_money;
    const i64 d = sums(dest.w, dest.mid).delivered_money;
    std::printf("  income over 8 months: anywhere %lld, destinations %lld\n", static_cast<long long>(a), static_cast<long long>(d));
    WB_EXPECT(d * 10 >= a * 8 && d * 10 <= a * 13);
}

WB_TEST(destinations_snapshot_shows_flows_destinations_and_groups) {
    const ContentPtr content = wbt::game_content();
    Row r;
    make_row(r, content, true);
    for (u32 i = 0; i < 3 * balance::kMonthTicks; ++i) r.w.step();
    std::vector<u8> bytes;
    r.w.save_snapshot(bytes);
    Sim sim(content);
    std::string err;
    WB_EXPECT(sim.load_state(bytes.data(), bytes.size(), &err));
    const auto snap = sim.snapshot();
    WB_EXPECT_EQ(snap->demand_rule, kDemandDestinations);
    WB_EXPECT(!snap->flows.empty());
    bool served = false;
    for (const FlowView& f : snap->flows) {
        if (f.from == place_town(r.town_west) && f.to == place_town(r.town_east) && f.state == FlowState::Served) {
            served = true;
            std::printf("  %s\n", why_flow(*snap, f).c_str());
        }
        double x = 0, y = 0;
        WB_EXPECT(present::place_centre(*snap, f.to, x, y));
    }
    WB_EXPECT(served);
    bool listed = false;
    for (const TownStatus& t : snap->towns)
        if (t.id == r.town_west)
            for (const DestinationView& d : t.destinations) listed = listed || d.to == place_town(r.town_east);
    WB_EXPECT(listed);
    bool grouped = false;
    for (const StationStatus& st : snap->stations) {
        if (st.id != r.west) continue;
        for (const WaitingGroup& g : st.cargo[static_cast<std::size_t>(content->passengers)].groups) {
            if (g.to != place_town(r.town_east)) continue;
            grouped = g.next == r.mid;
            std::printf("  %s\n", why_waiting(*snap, r.west, static_cast<u8>(content->passengers), g).c_str());
        }
    }
    WB_EXPECT(grouped);
}

WB_TEST(destinations_a_bus_feeds_the_train_and_each_leg_is_paid) {
    const ContentPtr content = bus_content();
    Row r;
    make_row(r, content, true, true, true);
    World& w = r.w;
    const int pax = content->passengers;
    u32 bus_changes = 0, rail_changes = 0, firsts = 0;
    i64 bus_legs = 0;
    std::vector<Event> news;
    u32 up_mid_all = 0; // Upton's people arrived in Midford, month by month over the whole run
    for (u32 i = 0; i < 8 * balance::kMonthTicks; ++i) {
        w.step();
        if (w.tick % balance::kMonthTicks == 1)
            if (const PlaceFlow* f = flow_of(*w.towns.get(r.town_up), r.town_mid, content->passengers)) up_mid_all += f->carried_last;
        for (const Event& e : w.events) {
            if (e.type == EventType::FirstArrival) {
                ++firsts;
                if (e.a == r.town_up && (e.d & 4) != 0) news.push_back(e);
            }
            if (e.type != EventType::CargoTransferred) continue;
            if (e.mode == kModeRoad) {
                bus_changes += e.d;
                bus_legs += e.value;
            } else {
                rail_changes += e.d;
            }
        }
        w.events.clear();
    }
    const Line& bus = *w.lines.get(r.bus_line);
    std::printf("  people off the bus to change: %u (legs paid %lld); off a train to change: %u; bus line income last month %lld (legs %lld)\n", bus_changes,
                static_cast<long long>(bus_legs), rail_changes, static_cast<long long>(bus.last_month.income), static_cast<long long>(bus.leg_income_last));
    WB_EXPECT(bus_changes > 50);
    // The news says when Upton's people first got somewhere by changing.
    WB_EXPECT(!news.empty());
    if (!news.empty()) {
        std::vector<u8> bytes;
        w.save_snapshot(bytes);
        Sim sim(content);
        std::string err;
        WB_EXPECT(sim.load_state(bytes.data(), bytes.size(), &err));
        const std::string text = news_first_arrival(*sim.snapshot(), news[0]);
        std::printf("  %s (%u first arrivals in all)\n", text.c_str(), firsts);
        WB_EXPECT(text.find("The first passengers from Upton have arrived in") == 0 && text.find("changing on the way") != std::string::npos);
    }     // Upton's people for Midford and Eastholm change from the bus to the train at Westbank
    WB_EXPECT(bus_legs > 0);         // and the bus is paid its leg when they get off
    WB_EXPECT(bus.leg_income_last > 0 || bus.leg_income_month > 0);
    // Upton's people arrive in Midford, two modes and one change later: counted over the whole run (until 2026-11-15
    // only this month and last were looked at, and whether those two months had arrivals swung with the towns'
    // house types; the arrivals themselves never stopped).
    const PlaceFlow* up_mid = flow_of(*w.towns.get(r.town_up), r.town_mid, pax);
    if (up_mid != nullptr) up_mid_all += up_mid->carried_month;
    std::printf("  Upton to Midford over the run: %u arrived\n", up_mid_all);
    WB_EXPECT(up_mid != nullptr && up_mid->reached && up_mid_all > 0);
    // At Westbank's bus stop people from the trains wait for the bus to Upton.
    bool for_upton = false;
    for (const CargoPacket& p : w.stations.get(r.west)->cargo[pax].packets) for_upton = for_upton || (p.to == place_town(r.town_up) && p.next == r.up_stop);
    WB_EXPECT(for_upton);
}

WB_TEST(destinations_an_overloaded_link_spills_onto_another_way) {
    // A direct express from Westbank to Eastholm beside the two-line way through Midford. People
    // for Eastholm take the express; when it was overloaded last month, new ones go by Midford.
    const ContentPtr content = wbt::game_content();
    Row r;
    make_row(r, content, true);
    World& w = r.w;
    const int pax = content->passengers;
    const u32 express = make_line(w, content, "Westbank - Eastholm express", r.west, r.east, w.depots.id_at(0));
    (void)express;
    while (w.tick % balance::kMonthTicks != balance::kMonthTicks - 400) w.step();
    const auto next_for_east = [&]() {
        u32 direct = 0, via_mid = 0;
        for (const CargoPacket& p : w.stations.get(r.west)->cargo[pax].packets) {
            if (p.to != place_town(r.town_east)) continue;
            (p.next == r.east ? direct : p.next == r.mid ? via_mid : direct) += p.amount;
        }
        return std::pair<u32, u32>(direct, via_mid);
    };
    for (u32 i = 0; i < 300; ++i) w.step();
    const auto before = next_for_east();
    WB_EXPECT(before.first > 0 && before.second == 0);
    // The express carried far more than it can last month (as if a crowd took it).
    LinkCount lc;
    lc.from = r.west;
    lc.to = r.east;
    lc.cargo = static_cast<u8>(pax);
    lc.month = 100000;
    w.link_counts.push_back(lc);
    std::sort(w.link_counts.begin(), w.link_counts.end(), [](const LinkCount& a, const LinkCount& b) {
        if (a.from != b.from) return a.from < b.from;
        if (a.to != b.to) return a.to < b.to;
        return a.cargo < b.cargo;
    });
    for (u32 i = 0; i < 400 + 2 * balance::kRatingPeriod; ++i) w.step(); // the month closes (that is last month now), and they re-plan
    const auto after = next_for_east();
    std::printf("  waiting at Westbank for Eastholm: %u direct, %u via Midford before; %u direct, %u via Midford after\n", before.first, before.second, after.first,
                after.second);
    WB_EXPECT(after.second > 0 && after.first == 0);
}

WB_TEST(destinations_a_bus_across_one_town_carries_trips_within_it) {
    // Bigton: two quarters 40 tiles apart along one road, a bus stop in each, a bus between.
    const ContentPtr content = bus_content();
    World w;
    w.init(content, 80, 40, kLand, 5);
    w.tier = static_cast<u8>(content->find_tier("medium"));
    w.companies[0].active = true;
    w.companies[0].money = 1000000;
    WB_MUST(w, cmd::create_town(38, 20, "Bigton"));
    const char* kinds[3] = {"house_cottage_a", "house_terrace_a", "house_cottage_b"};
    int n = 0;
    for (const i32 qx : {16, 58})
        for (i32 y = 12; y <= 28; y += 2) {
            if (y == 20 || y == 21) continue;
            for (i32 x = qx - 6; x <= qx + 6; x += 2) {
                WB_MUST(w, cmd::place_object(content->find_object(kinds[n % 3]), x * kTileMm + kHalfTileMm, y * kTileMm + kHalfTileMm, 0, n));
                ++n;
            }
        }
    WB_MUST(w, cmd::set_rules(1));
    WB_MUST(w, cmd::set_demand(1));
    WB_MUST(w, tool::drag_road(w.map, 4, 20, 74, 20));
    const u32 a = WB_MUST(w, cmd::build_road_stop(17, 20, kPartBusStop, 0, -2)).id;
    const u32 b = WB_MUST(w, cmd::build_road_stop(57, 20, kPartBusStop, 0, -2)).id;
    const u32 depot = WB_MUST(w, cmd::build_road_depot(37, 21, kEdgeS)).id;
    const u32 line = WB_MUST(w, cmd::create_line()).id;
    WB_MUST(w, cmd::line_add_stop(line, a, 0, 0));
    WB_MUST(w, cmd::line_add_stop(line, b, 0, 0));
    WB_MUST(w, cmd::line_set_consist(line, {content->find_vehicle("test_bus")}));
    WB_MUST(w, cmd::buy_road_vehicle(line, depot));
    WB_EXPECT(w.towns.at(0).houses.size() > 100);
    u32 delivered = 0;
    i64 income = 0;
    int firsts = 0;
    for (u32 i = 0; i < 4 * balance::kMonthTicks; ++i) {
        w.step();
        for (const Event& e : w.events) {
            if (e.type == EventType::CargoDelivered) {
                delivered += e.d;
                income += e.value;
            }
            firsts += e.type == EventType::FirstArrival ? 1 : 0;
        }
        w.events.clear();
    }
    const u32 town = w.towns.id_at(0);
    const PlaceFlow* self = flow_of(w.towns.at(0), town, content->passengers);
    std::printf("  within Bigton: %u delivered for %lld; the town's own flow carried %u + %u\n", delivered, static_cast<long long>(income),
                self != nullptr ? self->carried_last : 0, self != nullptr ? self->carried_month : 0);
    WB_EXPECT(delivered > 50 && income > 0);
    WB_EXPECT(self != nullptr && self->carried_last + self->carried_month > 0);
    WB_EXPECT_EQ(firsts, 0); // trips within a town are not news
}

WB_TEST(destinations_a_new_county_game_shows_its_demand_at_once) {
    // Marlvale as a new game starts: no railway yet, and the overlay already shows who would travel where.
    const ContentPtr content = wbt::game_content();
    std::string text, err;
    WB_EXPECT(read_file(wbt::content_path("maps/marlvale.wbmap").c_str(), text));
    Sim sim(content);
    WB_EXPECT(sim.load_map(text, &err));
    const auto snap = sim.snapshot();
    WB_EXPECT_EQ(snap->demand_rule, kDemandDestinations);
    u32 between = 0, freight = 0;
    for (const FlowView& f : snap->flows) {
        WB_EXPECT(f.state == FlowState::Unserved);
        if (f.from != f.to && f.from.kind == PlaceKind::Town && f.potential > 0) ++between;
        if (f.from.kind == PlaceKind::Industry && f.potential > 0) ++freight;
    }
    std::printf("  at the start: %zu flows, %u between towns, %u of freight\n", snap->flows.size(), between, freight);
    WB_EXPECT(between >= 3);
    WB_EXPECT(freight >= 2);
    bool listed = false;
    for (const TownStatus& t : snap->towns) listed = listed || !t.destinations.empty();
    WB_EXPECT(listed);
}

WB_TEST(destinations_with_buses_save_load_and_continue_is_identical) {
    const ContentPtr content = bus_content();
    Row r;
    make_row(r, content, true, true, true);
    for (u32 i = 0; i < 3 * balance::kMonthTicks + 1234; ++i) r.w.step();
    std::vector<u8> bytes;
    r.w.save_snapshot(bytes);
    World again;
    std::string err;
    WB_EXPECT(again.load_snapshot(bytes.data(), bytes.size(), content, &err));
    if (!err.empty()) std::printf("  %s\n", err.c_str());
    WB_EXPECT(again.hash() == r.w.hash());
    for (u32 i = 0; i < balance::kMonthTicks + 500; ++i) {
        r.w.step();
        again.step();
    }
    WB_EXPECT(again.hash() == r.w.hash());
    std::printf("  end state hash %016llx (compare across compilers)\n", static_cast<unsigned long long>(r.w.hash()));
    u32 aboard = 0;
    for (u32 i = 0; i < r.w.road_vehicles.slot_count(); ++i)
        if (r.w.road_vehicles.alive_at(i))
            for (const CargoLoad& l : r.w.road_vehicles.at(i).cargo) aboard += l.to.none() ? 0 : l.amount;
    WB_EXPECT(aboard > 0 || r.w.stations.get(r.up_stop)->cargo[content->passengers].loaded_last > 0);
}

WB_TEST(destinations_a_lorry_brings_coal_to_the_train) {
    // A colliery 20 tiles from the railway; steam wagons bring its coal by road to a lorry bay of
    // the railway's station, and a coal train takes it on to the power station.
    const ContentPtr content = wbt::game_content();
    World w;
    w.init(content, 120, 60, kLand, 9);
    w.tier = static_cast<u8>(content->find_tier("medium"));
    w.companies[0].active = true;
    w.companies[0].money = 2000000;
    const int coal = content->find_cargo("coal");
    const u32 pit = WB_MUST(w, cmd::place_industry(content->find_industry("colliery"), 6, 44)).id;
    const u32 plant = WB_MUST(w, cmd::place_industry(content->find_industry("power_station"), 100, 21)).id;
    WB_MUST(w, cmd::set_rules(1));
    WB_MUST(w, cmd::set_demand(1));
    // The railway: a station by the road's end, one by the power station, a depot, a coal train.
    const u32 a = build_id(w, tool::platform(w.map, 30, 20, kAxisEW, 6), "rail a");
    const u32 b = build_id(w, tool::platform(w.map, 92, 20, kAxisEW, 6), "rail b");
    lay(w, content, tool::Node{72, 41}, tool::Node{184, 41});
    const u32 rail_depot = build_id(w, tool::depot(w.map, 50, 21, kEdgeS), "rail depot");
    lay(w, content, tool::Node{101, 42}, tool::Node{102, 41});
    const u32 coal_line = WB_MUST(w, cmd::create_line()).id;
    WB_MUST(w, cmd::line_add_stop(coal_line, a, 0, 0));
    WB_MUST(w, cmd::line_add_stop(coal_line, b, 0, 0));
    std::vector<i32> consist{content->find_vehicle("loco_tank_a")};
    for (int k = 0; k < 5; ++k) consist.push_back(content->find_vehicle("wagon_coal_a"));
    consist.push_back(content->find_vehicle("wagon_brake_a"));
    WB_MUST(w, cmd::line_set_consist(coal_line, consist));
    WB_MUST(w, cmd::buy_train(coal_line, rail_depot));
    // The road: from the pit east, then north to a lorry bay beside the platforms.
    WB_MUST(w, tool::drag_road(w.map, 4, 42, 40, 42));
    WB_MUST(w, tool::drag_road(w.map, 40, 42, 40, 22));
    const u32 pit_bay = WB_MUST(w, cmd::build_road_stop(9, 43, kPartLorryBay, kEdgeS, -2)).id;
    WB_EXPECT_EQ(WB_MUST(w, cmd::build_road_stop(41, 22, kPartLorryBay, kEdgeW, static_cast<i32>(a))).id, a);
    const u32 road_depot = WB_MUST(w, cmd::build_road_depot(20, 43, kEdgeS)).id;
    const u32 lorry_line = WB_MUST(w, cmd::create_line()).id;
    WB_MUST(w, cmd::line_add_stop(lorry_line, pit_bay, 0, 0));
    WB_MUST(w, cmd::line_add_stop(lorry_line, a, 0, 0));
    WB_MUST(w, cmd::line_set_consist(lorry_line, {content->find_vehicle("lorry_1905_coal")}));
    for (int k = 0; k < 3; ++k) WB_MUST(w, cmd::buy_road_vehicle(lorry_line, road_depot));
    u32 off_lorries = 0, by_train = 0;
    i64 lorry_legs = 0, train_pay = 0;
    for (u32 i = 0; i < 8 * balance::kMonthTicks; ++i) {
        w.step();
        for (const Event& e : w.events) {
            if (e.type == EventType::CargoTransferred && e.mode == kModeRoad && e.c == static_cast<u32>(coal)) {
                off_lorries += e.d;
                lorry_legs += e.value;
            }
            if (e.type == EventType::CargoDelivered && e.mode == kModeRail && e.c == static_cast<u32>(coal)) {
                by_train += e.d;
                train_pay += e.value;
            }
        }
        w.events.clear();
    }
    u32 carried = 0;
    for (const PlaceFlow& f : w.industries.get(pit)->flows)
        if (f.to == place_industry(plant) && f.cargo == coal) carried = f.carried_month + f.carried_last;
    const Industry& ps = *w.industries.get(plant);
    std::printf("  coal off the lorries at the railway: %u t (legs %lld); by train to the power station: %u t (%lld); its table %u t; received %u t\n", off_lorries,
                static_cast<long long>(lorry_legs), by_train, static_cast<long long>(train_pay), carried, ps.cargo[coal].received_month + ps.cargo[coal].received_last);
    WB_EXPECT(off_lorries > 30 && lorry_legs > 0);
    WB_EXPECT(by_train > 30 && train_pay > 0);
    WB_EXPECT(carried > 0);
    // The power station goes (as an industry closing would): the coal on its way makes for any
    // station that takes coal instead of waiting for nothing.
    u32 before = 0;
    for (const u32 st : {a, pit_bay})
        for (const CargoPacket& p : w.stations.get(st)->cargo[coal].packets) before += p.to == place_industry(plant) ? p.amount : 0;
    w.industries.destroy(plant);
    for (u32 i = 0; i < 3 * balance::kRatingPeriod; ++i) w.step();
    u32 still = 0, anywhere = 0;
    for (const u32 st : {a, pit_bay})
        for (const CargoPacket& p : w.stations.get(st)->cargo[coal].packets) {
            still += p.to == place_industry(plant) ? p.amount : 0;
            anywhere += p.to.none() ? p.amount : 0;
        }
    std::printf("  the power station gone: %u t were for it, %u t still are, %u t now go anywhere\n", before, still, anywhere);
    WB_EXPECT(before > 0 && still == 0 && anywhere > 0);
}

WB_TEST(destinations_hold_together_while_the_network_changes) {
    // The bus and train game, changed every month: a train off its line and back, the bus line's
    // stops cleared and set again, the Upton stop taken away. What waits always adds up, nothing
    // points at a station that is gone, and a save mid-way plays on identically.
    const ContentPtr content = bus_content();
    Row r;
    make_row(r, content, true, true, true);
    World& w = r.w;
    const auto check = [&]() {
        for (u32 s = 0; s < w.stations.slot_count(); ++s) {
            if (!w.stations.alive_at(s)) continue;
            for (const StationCargo& sc : w.stations.at(s).cargo) {
                WB_EXPECT_EQ(waiting_sum(sc), sc.waiting);
                for (const CargoPacket& p : sc.packets)
                    if (!p.to.none() && p.next != kNoId) WB_EXPECT(w.stations.valid(p.next));
            }
        }
    };
    const u32 train_b = w.trains.id_at(1);
    std::vector<u8> mid_save;
    for (u32 month = 0; month < 10; ++month) {
        switch (month) {
        case 1: WB_MUST(w, cmd::train_set_line(train_b, -1)); break;               // line B loses its train
        case 2: WB_MUST(w, cmd::train_set_line(train_b, static_cast<i32>(r.line_b))); break; // and gets it back
        case 3: WB_MUST(w, cmd::line_clear_stops(r.bus_line)); break;              // the buses have nowhere to go
        case 4:
            WB_MUST(w, cmd::line_add_stop(r.bus_line, r.up_stop, 0, 0));
            WB_MUST(w, cmd::line_add_stop(r.bus_line, r.west, 0, 0));
            break;
        case 6: w.save_snapshot(mid_save); break;
        case 7: w.execute(cmd::remove_road_stop(28, 61)); break;                  // Upton's stop goes (refused if a bus stands there)
        default: break;
        }
        for (u32 i = 0; i < balance::kMonthTicks; ++i) {
            w.step();
            if (i % 500 == 0) check();
        }
    }
    check();
    World again;
    std::string err;
    WB_EXPECT(again.load_snapshot(mid_save.data(), mid_save.size(), content, &err));
    // Replay months 7 to 9 on the loaded copy the same way and compare.
    w.events.clear();
    for (u32 month = 6; month < 10; ++month) {
        if (month == 7) again.execute(cmd::remove_road_stop(28, 61));
        for (u32 i = 0; i < balance::kMonthTicks; ++i) again.step();
    }
    WB_EXPECT(again.hash() == w.hash());
}

WB_TEST(destinations_the_rule_is_kept_in_map_files) {
    // A county map says `rules destinations`; writing the map out keeps it, and `rules anywhere`
    // reads as the slice 1 rule.
    const ContentPtr content = wbt::game_content();
    std::string text, err, out;
    WB_EXPECT(read_file(wbt::content_path("maps/marlvale.wbmap").c_str(), text));
    World w;
    WB_EXPECT(map_load_text(w, content, text, &err));
    WB_EXPECT_EQ(w.demand_rule, kDemandDestinations);
    map_save_text(w, out);
    WB_EXPECT(out.find("\nrules destinations\n") != std::string::npos);
    World again;
    WB_EXPECT(map_load_text(again, content, out, &err));
    WB_EXPECT_EQ(again.demand_rule, kDemandDestinations);
    std::string anywhere = out;
    anywhere.replace(anywhere.find("\nrules destinations\n"), 20, "\nrules anywhere\n");
    World old;
    WB_EXPECT(map_load_text(old, content, anywhere, &err));
    WB_EXPECT_EQ(old.demand_rule, kDemandAnywhere);
    WB_EXPECT(old.towns.at(0).flows.empty());
    // Hollowbrook (M1) has no such line: it stays on the anywhere rule.
    WB_EXPECT(read_file(wbt::content_path("maps/hollowbrook.wbmap").c_str(), text));
    World hb;
    WB_EXPECT(map_load_text(hb, content, text, &err));
    WB_EXPECT_EQ(hb.demand_rule, kDemandAnywhere);
}
