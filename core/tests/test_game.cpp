// Slice 1 of "First Haul": building with plans, and a whole scripted game played by commands
// alone on a map with two towns and a river between them.
#include <cstdlib>

#include "test_util.h"
#include "wb/api.h"
#include "wb/balance.h"
#include "wb/tool.h"

using namespace wb;

namespace {

constexpr i32 kLand = 4;   // level of the plain
constexpr i32 kRow = 24;   // the row the railway runs along
constexpr i64 kStart = balance::kStartMoney;

struct Game {
    World w;
    u32 west = kNoId;
    u32 east = kNoId;
    u32 depot = kNoId;
    u32 line = kNoId;
    u32 train = kNoId;
    i64 built = 0;   // what the plans said the building would cost
    i64 bought = 0;
    Plan main_line;
};

void add_town(World& w, const char* name, i32 cx, i32 cy) {
    WB_MUST(w, cmd::create_town(cx, cy, name));
    const char* kinds[3] = {"house_cottage_a", "house_terrace_a", "house_cottage_b"};
    int n = 0;
    for (i32 y = cy - 8; y <= cy + 6; y += 2) {
        if (y == kRow) continue;
        for (i32 x = cx - 6; x <= cx + 4; x += 2) {
            const int type = w.content->find_object(kinds[n % 3]);
            WB_MUST(w, cmd::place_object(type, x * kTileMm + kHalfTileMm, y * kTileMm + kHalfTileMm, 0, static_cast<i32>(n)));
            ++n;
        }
    }
}

// 96 x 48 tiles of plain at level 4, a river 5 tiles wide running north to south through the
// middle (water at level 3 over a bed at level 2), a town on either side.
void make_map(World& w, ContentPtr content) {
    w.init(content, 96, 48, kLand, 7);
    w.companies[0].active = true;
    w.companies[0].name = "Test Railway";
    w.companies[0].money = kStart;
    for (i32 y = 0; y <= 48; ++y)
        for (i32 x = 47; x <= 50; ++x) w.map.set_corner(x, y, 2);
    WB_EXPECT(w.map.heights_valid());
    w.companies[0].unlimited = true; // the land is not the company's doing
    WB_MUST(w, cmd::set_water(46, 0, 50, 47, 3));
    add_town(w, "Westbank", 20, kRow);
    add_town(w, "Eastbank", 76, kRow);
    WB_MUST(w, cmd::set_rules(1));
    w.companies[0].unlimited = false;
}

// Builds by plan: the plan must be clean, and executing must cost exactly what it said.
Plan build(Game& g, const Command& c, const char* what) {
    const Plan plan = g.w.plan(c);
    if (!plan.ok()) {
        const PlanProblem& pr = plan.problems[0];
        std::printf("  %s: %s at %d,%d (n1 %d)\n", what, err_text(pr.code), pr.x, pr.y, pr.n1);
    }
    WB_EXPECT(plan.ok());
    const i64 before = g.w.companies[0].money;
    const CmdResult r = g.w.execute(c);
    WB_EXPECT(r.ok());
    WB_EXPECT_EQ(before - g.w.companies[0].money, plan.cost);
    WB_EXPECT_EQ(r.cost, plan.cost);
    g.built += plan.cost;
    Plan out = plan;
    out.id = r.id;
    return out;
}

void play(Game& g, ContentPtr content) {
    World& w = g.w;
    make_map(w, content);
    // Two stations of eight tiles, each a terminus.
    g.west = build(g, tool::platform(w.map, 18, kRow, kAxisEW, 8), "west station").id;
    g.east = build(g, tool::platform(w.map, 72, kRow, kAxisEW, 8), "east station").id;
    // One drag from the end of one platform to the end of the other, across the river.
    tool::DragOptions opt;
    tool::Node reached;
    const Command drag = tool::drag_track(w.map, *content, tool::Node{52, 2 * kRow + 1}, tool::Node{144, 2 * kRow + 1}, opt, &reached);
    WB_EXPECT_EQ(reached.hx, 144);
    g.main_line = build(g, drag, "main line");
    // A depot north of the line, joined to it by one diagonal piece (a turnout).
    g.depot = build(g, tool::depot(w.map, 30, kRow + 1, kEdgeS), "depot").id;
    build(g, tool::drag_track(w.map, *content, tool::Node{61, 2 * kRow + 2}, tool::Node{62, 2 * kRow + 1}, opt), "depot link");
    // A line between the two, and a train for it.
    g.line = WB_MUST(w, cmd::create_line()).id;
    WB_MUST(w, cmd::set_name(2, g.line, "Westbank to Eastbank"));
    WB_MUST(w, cmd::line_add_stop(g.line, g.west, 0, 0));
    WB_MUST(w, cmd::line_add_stop(g.line, g.east, 0, 0));
    std::vector<i32> consist;
    for (const char* id : {"loco_tank_a", "coach_a", "coach_a", "coach_brake_a"}) consist.push_back(content->find_vehicle(id));
    WB_MUST(w, cmd::line_set_consist(g.line, consist));
    const Command buy = cmd::buy_train(g.line, g.depot);
    const Plan plan = w.plan(buy);
    WB_EXPECT(plan.ok());
    const CmdResult r = w.execute(buy);
    WB_EXPECT(r.ok());
    g.train = r.id;
    g.bought = r.cost;
    WB_EXPECT_EQ(plan.cost, r.cost);
}

struct Tally {
    i64 income = 0;
    u32 units_at[2][kMaxCargo] = {};
    int arrivals[2] = {0, 0};
    int turns = 0;
    int run_rounds = 0;
    int first_trains = 0;
    int months = 0;
    int left_depot = 0;
};

Tally tally(const Game& g) {
    Tally t;
    for (const Event& e : g.w.events) {
        const int at = e.b == g.east ? 1 : 0;
        switch (e.type) {
        case EventType::CargoDelivered:
            t.income += e.value;
            t.units_at[at][e.c] += e.d;
            break;
        case EventType::TrainArrived: ++t.arrivals[at]; break;
        case EventType::TrainTurned:
            ++t.turns;
            t.run_rounds += e.c == 1 ? 1 : 0;
            break;
        case EventType::FirstTrainAtTown: ++t.first_trains; break;
        case EventType::MonthClosed: ++t.months; break;
        case EventType::TrainLeftDepot: ++t.left_depot; break;
        default: break;
        }
    }
    return t;
}

} // namespace

WB_TEST(plans_list_items_prices_and_every_problem) {
    World w;
    const ContentPtr content = wbt::game_content();
    make_map(w, content);
    tool::DragOptions opt;
    // Five tiles of plain track on level ground: five pieces, no earthworks.
    const Command five = tool::drag_track(w.map, *content, tool::Node{20, 21}, tool::Node{30, 21}, opt);
    Plan plan = w.plan(five);
    WB_EXPECT(plan.ok());
    WB_EXPECT_EQ(plan.items.size(), 5);
    WB_EXPECT_EQ(plan.cost, 5 * balance::kPriceStraight);
    WB_EXPECT_EQ(plan.cost_earth, 0);
    WB_EXPECT_EQ(plan.available, kStart);
    const u64 before = w.hash();
    WB_EXPECT_EQ(w.plan(five).cost, plan.cost); // planning changes nothing
    WB_EXPECT(w.hash() == before);
    WB_MUST(w, five);
    WB_EXPECT_EQ(w.companies[0].money, kStart - 500);
    // Over the same ground again: everything is kept, nothing is charged.
    plan = w.plan(five);
    WB_EXPECT(plan.ok());
    WB_EXPECT_EQ(plan.cost, 0);
    for (const PlanItem& it : plan.items) WB_EXPECT(it.action == PlanAction::Keep);
    // A diagonal off it makes a turnout, which has its price.
    plan = w.plan(tool::drag_track(w.map, *content, tool::Node{24, 21}, tool::Node{27, 24}, opt));
    WB_EXPECT(plan.ok());
    WB_EXPECT_EQ(plan.cost, 3 * balance::kPriceDiagonal + balance::kPriceTurnout);
    // Through two houses: both are named, each with its tile, and nothing is built.
    const Command through = tool::drag_track(w.map, *content, tool::Node{26, 2 * 18 + 1}, tool::Node{36, 2 * 18 + 1}, opt);
    plan = w.plan(through);
    WB_EXPECT(!plan.ok());
    int blocked = 0;
    for (const PlanProblem& pr : plan.problems) {
        if (pr.code != Err::ObjectInTheWay) continue;
        ++blocked;
        WB_EXPECT(pr.y == 18 && (pr.x == 14 || pr.x == 16));
        WB_EXPECT(pr.item >= 0 && plan.items[static_cast<std::size_t>(pr.item)].bad);
    }
    WB_EXPECT_EQ(blocked, 2);
    const i64 money = w.companies[0].money;
    WB_EXPECT(!w.execute(through).ok());
    WB_EXPECT_EQ(w.companies[0].money, money);
    // Lifting gives a fifth of the price back.
    const Plan lift = w.plan(tool::drag_remove(w.map, tool::Node{20, 21}, tool::Node{30, 21}, opt));
    WB_EXPECT(lift.ok());
    WB_EXPECT_EQ(lift.cost, -5 * balance::kPriceStraight * balance::kSalvagePercent / 100);
    // Too dear: the plan says so and says what there is.
    w.companies[0].money = 300;
    plan = w.plan(tool::drag_track(w.map, *content, tool::Node{20, 31}, tool::Node{40, 31}, opt));
    WB_EXPECT(plan.first_error() == Err::NotEnoughMoney);
    WB_EXPECT_EQ(plan.available, 300);
}

WB_TEST(drag_banks_bridges_and_bores_by_arithmetic) {
    World w;
    const ContentPtr content = wbt::game_content();
    make_map(w, content);
    // A ridge 12 m high across the east of the plain, between the river and the town.
    for (i32 y = 0; y <= 48; ++y) {
        for (i32 x = 56; x <= 64; ++x) {
            const i32 up = min_of(x - 55, 65 - x) * 4;
            w.map.set_corner(x, y, kLand + min_of(up, 12));
        }
    }
    WB_EXPECT(w.map.heights_valid());
    tool::DragOptions opt;
    const Command c = tool::drag_track(w.map, *content, tool::Node{60, 21}, tool::Node{140, 21}, opt);
    const Plan plan = w.plan(c);
    if (!plan.ok()) std::printf("  %s at %d,%d\n", err_text(plan.first_error()), plan.problems[0].x, plan.problems[0].y);
    WB_EXPECT(plan.ok());
    int decks = 0;
    int bores = 0;
    int banks = 0;
    for (const PlanItem& it : plan.items) {
        if (it.layer == kLayerBridge) {
            ++decks;
            WB_EXPECT(it.x >= 46 && it.x <= 50);        // only over the river
            WB_EXPECT(it.level >= 3 + balance::kUnderWater); // clear of the water
        } else if (it.layer == kLayerTunnel) {
            ++bores;
            WB_EXPECT(it.x >= 56 && it.x <= 63); // only under the ridge
        } else {
            for (const i8 d : it.d) {
                WB_EXPECT(d <= balance::kFillMax && d >= -balance::kCutMax);
                banks += d != 0 ? 1 : 0;
            }
        }
    }
    WB_EXPECT(decks >= 3); // the three tiles of open water at least
    WB_EXPECT(bores >= 2);
    WB_EXPECT(banks > 0);
    WB_EXPECT(plan.cost_bridge > 0 && plan.cost_tunnel > 0 && plan.cost_earth > 0);
    WB_EXPECT_EQ(plan.cost, plan.cost_track + plan.cost_earth + plan.cost_bridge + plan.cost_tunnel);
    WB_MUST(w, c);
    // The land itself is untouched: building never moves a corner.
    WB_EXPECT_EQ(w.map.corner(60, 10), kLand + 12);
    // A train's way exists from end to end: every piece joins the next.
    const TrackGraph& g = w.track_graph();
    WB_EXPECT_EQ(g.piece_count(), plan.items.size());
    for (std::size_t i = 0; i + 1 < plan.items.size(); ++i) {
        const PlanItem& a = plan.items[i];
        const i32 d = g.find(make_ref(w.map.tile_index(a.x, a.y), static_cast<Layer>(a.layer), static_cast<Piece>(a.piece), 0));
        WB_EXPECT(d >= 0 && g.succ_end(static_cast<u32>(d)) > g.succ_first(static_cast<u32>(d)));
    }

    // The abutment rule: no curve right off the end of a bridge.
    std::vector<TrackItem> bad;
    TrackItem curve;
    curve.x = 51;
    curve.y = 30;
    curve.piece = kPieceSW; // meets the deck's east end and turns away south
    curve.level = 5;
    bad.push_back(curve);
    for (i32 x = 47; x <= 50; ++x) {
        TrackItem deck;
        deck.x = x;
        deck.y = 30;
        deck.layer = kLayerBridge;
        deck.piece = kPieceEW;
        deck.level = 5;
        bad.push_back(deck);
    }
    // Rails that meet must meet at one level: two level tiles a metre apart are refused.
    std::vector<TrackItem> stepped(2);
    stepped[0].x = 20;
    stepped[0].y = 40;
    stepped[0].piece = kPieceEW;
    stepped[0].level = kLand;
    stepped[1] = stepped[0];
    stepped[1].x = 21;
    stepped[1].level = kLand + 1;
    WB_EXPECT(w.plan(cmd::lay_track(stepped)).first_error() == Err::FormationDiffers);
    stepped[1].formation = kFormRiseE; // climbing from the first tile's level instead: fine
    stepped[1].level = kLand;
    WB_EXPECT(w.plan(cmd::lay_track(stepped)).ok());

    const Plan refused = w.plan(cmd::lay_track(bad));
    bool said = false;
    for (const PlanProblem& pr : refused.problems) said = said || (pr.code == Err::BridgeNeedsStraight && pr.x == 51 && pr.y == 30);
    WB_EXPECT(said);
}

WB_TEST(scripted_game_two_towns_and_a_river) {
    const ContentPtr content = wbt::game_content();
    Game g;
    play(g, content);
    World& w = g.w;

    // What was built: a bridge over the open water, banks up to it, the rest on the plain.
    int decks = 0;
    for (const PlanItem& it : g.main_line.items) decks += it.layer == kLayerBridge ? 1 : 0;
    WB_EXPECT(decks >= 3 && decks <= 5);
    WB_EXPECT(g.main_line.cost_bridge > 0);
    WB_EXPECT_EQ(w.companies[0].money, kStart - g.built - g.bought);
    WB_EXPECT_EQ(w.companies[0].total.construction, g.built);
    WB_EXPECT_EQ(w.companies[0].total.vehicles, g.bought);
    const Station& west = *w.stations.get(g.west);
    WB_EXPECT(west.name == "Westbank");
    WB_EXPECT(w.stations.get(g.east)->name == "Eastbank");

    // Ten minutes of game time, with a save half-way.
    const u32 kTen = 10 * 60 * kTicksPerSecond;
    std::vector<u8> half;
    for (u32 i = 0; i < kTen; ++i) {
        if (i == kTen / 2) w.save_snapshot(half);
        w.step();
    }
    const Tally t = tally(g);
    const Train& train = *w.trains.get(g.train);
    const Company& co = w.companies[0];
    const int pax = content->passengers;
    const int mail = content->mail;
    std::printf("  game: built %lld (track %lld, earth %lld, bridge %lld), train %lld\n", static_cast<long long>(g.built),
                static_cast<long long>(g.main_line.cost_track), static_cast<long long>(g.main_line.cost_earth),
                static_cast<long long>(g.main_line.cost_bridge), static_cast<long long>(g.bought));
    std::printf("  game: arrivals west %d east %d, turns %d (run-rounds %d), passengers to east %u to west %u, mail east %u west %u\n",
                t.arrivals[0], t.arrivals[1], t.turns, t.run_rounds, t.units_at[1][pax], t.units_at[0][pax], t.units_at[1][mail], t.units_at[0][mail]);
    std::printf("  game: income %lld, running %lld, upkeep %lld, balance %lld -> %lld, ran %lld m, ratings %d / %d, waiting %u / %u\n",
                static_cast<long long>(co.total.income), static_cast<long long>(co.total.running), static_cast<long long>(co.total.upkeep),
                static_cast<long long>(kStart), static_cast<long long>(co.money), static_cast<long long>(train.odometer_mm / 1000),
                west.cargo[pax].rating, w.stations.get(g.east)->cargo[pax].rating, west.cargo[pax].waiting, w.stations.get(g.east)->cargo[pax].waiting);

    // It left the depot once, called at both towns, and has turned round at each end.
    WB_EXPECT_EQ(t.left_depot, 1);
    WB_EXPECT_EQ(t.first_trains, 2);
    WB_EXPECT(t.arrivals[0] >= 2 && t.arrivals[1] >= 2);
    WB_EXPECT(t.turns >= 3);
    WB_EXPECT_EQ(t.turns, t.run_rounds); // a tank engine and coaches: the engine runs round every time
    WB_EXPECT(content->vehicles[train.vehicles[0]].power_w > 0); // ... so it leads again
    // Passengers and mail went both ways.
    WB_EXPECT(t.units_at[0][pax] > 0 && t.units_at[1][pax] > 0);
    WB_EXPECT(t.units_at[0][mail] > 0 && t.units_at[1][mail] > 0);
    // The balance moved as the sums say: every movement of money is in exactly one column.
    WB_EXPECT_EQ(co.total.income, t.income);
    WB_EXPECT(co.total.income > 0);
    WB_EXPECT_EQ(co.money, kStart - co.total.expenses() + co.total.income);
    WB_EXPECT_EQ(co.total.construction, g.built);
    WB_EXPECT_EQ(train.income_total, co.total.income);
    // Five months closed (ticks 3,000 to 15,000); the train ran in each.
    WB_EXPECT_EQ(t.months, 5);
    i64 year = 0;
    for (const u16 v : train.vehicles) year += content->vehicles[v].running_cost;
    WB_EXPECT_EQ(co.total.running, 5 * (year / 12));
    WB_EXPECT(co.total.upkeep > 0);
    // One delivery, by hand: a full coach from Westbank to Eastbank in good time.
    const CargoType& ct = content->cargo[static_cast<std::size_t>(pax)];
    const i64 d_m = (72 - 18) * 8; // between the two stations' first tiles
    WB_EXPECT_EQ(40 * (d_m + ct.base_m) * ct.rate_milli / 1000 * 1000 / 1000000, 40 * (432 + 250) * 4 / 1000);

    // The same script again gives the same world, to the bit.
    Game again;
    play(again, content);
    for (u32 i = 0; i < kTen; ++i) again.w.step();
    WB_EXPECT(again.w.hash() == w.hash());

    // A save taken half-way, loaded and continued, arrives at the same state.
    World resumed;
    std::string err;
    WB_EXPECT(resumed.load_snapshot(half.data(), half.size(), content, &err));
    WB_EXPECT_EQ(resumed.tick, kTen / 2);
    for (u32 i = kTen / 2; i < kTen; ++i) resumed.step();
    WB_EXPECT(resumed.hash() == w.hash());
    WB_EXPECT_EQ(resumed.companies[0].money, co.money);
}

WB_TEST(recorded_game_replays_from_its_text) {
    const ContentPtr content = wbt::game_content();
    // The same game as a log of commands on an empty world, as a front end would record it.
    World w;
    w.init(content, 64, 32, kLand, 3);
    std::vector<Command> log;
    w.log = &log;
    WB_MUST(w, cmd::set_rules(1));
    WB_MUST(w, cmd::create_town(10, 16, "Aston"));
    WB_MUST(w, cmd::create_town(50, 16, "Beeby"));
    const int house = content->find_object("house_terrace_a");
    for (i32 k = 0; k < 16; ++k) {
        WB_MUST(w, cmd::place_object(house, (6 + k % 8) * kTileMm + kHalfTileMm, (13 + 6 * (k / 8)) * kTileMm + kHalfTileMm, 0, k));
        WB_MUST(w, cmd::place_object(house, (46 + k % 8) * kTileMm + kHalfTileMm, (13 + 6 * (k / 8)) * kTileMm + kHalfTileMm, 0, k));
    }
    const u32 a = WB_MUST(w, tool::platform(w.map, 6, 16, kAxisEW, 8)).id;
    const u32 b = WB_MUST(w, tool::platform(w.map, 46, 16, kAxisEW, 8)).id;
    tool::DragOptions opt;
    WB_MUST(w, tool::drag_track(w.map, *content, tool::Node{28, 33}, tool::Node{92, 33}, opt));
    const u32 depot = WB_MUST(w, tool::depot(w.map, 20, 17, kEdgeS)).id;
    WB_MUST(w, tool::drag_track(w.map, *content, tool::Node{41, 34}, tool::Node{42, 33}, opt));
    const u32 line = WB_MUST(w, cmd::create_line()).id;
    WB_MUST(w, cmd::line_add_stop(line, a, 0, 0));
    WB_MUST(w, cmd::line_add_stop(line, b, 0, 0));
    WB_MUST(w, cmd::line_set_consist(line, {content->find_vehicle("loco_tank_a"), content->find_vehicle("coach_a"), content->find_vehicle("coach_brake_a")}));
    WB_MUST(w, cmd::buy_train(line, depot));
    for (int i = 0; i < 6000; ++i) w.step();
    WB_EXPECT(w.companies[0].total.income > 0);

    Replay rp;
    rp.width = 64;
    rp.height = 32;
    rp.base_level = kLand;
    rp.seed = 3;
    rp.commands = log;
    rp.end_tick = 6000;
    ReplayCheck end;
    end.tick = 6000;
    end.hash = w.hash();
    rp.checks.push_back(end);
    std::string text;
    replay_write(rp, text);
    WB_EXPECT(text.find("lay_track") != std::string::npos && text.find(" ext ") != std::string::npos);
    Replay back;
    std::string err;
    WB_EXPECT(replay_parse(text, back, &err));
    WB_EXPECT_EQ(back.commands.size(), log.size());
    World again;
    const bool same = replay_run(back, content, std::string_view(), again, &err); // checks the hash at the end
    if (!same) std::printf("  %s\n", err.c_str());
    WB_EXPECT(same);
    WB_EXPECT(again.hash() == w.hash());
}

WB_TEST(second_train_waits_for_the_block) {
    const ContentPtr content = wbt::game_content();
    Game g;
    play(g, content);
    World& w = g.w;
    const u32 second = WB_MUST(w, cmd::buy_train(g.line, g.depot)).id;
    // One platform at each end: a second train out on the line would leave both standing
    // face to face for good. It stays in the depot and says why.
    for (int i = 0; i < 90 * kTicksPerSecond; ++i) w.step();
    WB_EXPECT(w.trains.get(second)->state == TrainState::InDepot);
    WB_EXPECT(w.trains.get(second)->reason == WaitReason::NoPlatform);
    WB_EXPECT(w.trains.get(g.train)->odometer_mm > 0);

    // A second platform at Eastbank, reached by a turnout off the line. (Lay it while no train is on that track.)
    tool::DragOptions opt;
    bool laid = false;
    for (int i = 0; i < 200 * kTicksPerSecond && !laid; ++i) {
        const Command link = tool::drag_track(w.map, *content, tool::Node{140, 2 * kRow + 1}, tool::Node{144, 2 * kRow + 3}, opt);
        if (w.plan(link).ok()) {
            WB_MUST(w, link);
            WB_MUST(w, tool::platform(w.map, 72, kRow + 1, kAxisEW, 8, g.east));
            laid = true;
        }
        w.step();
    }
    WB_EXPECT(laid);
    std::vector<PlatformRun> runs;
    w.station_runs(*w.stations.get(g.east), runs);
    WB_EXPECT_EQ(runs.size(), 2);

    // Now it comes out, but only when the first train is out of its way; and from then on
    // each waits for the other at a platform, never out on the line.
    bool waited_in_depot = false;
    bool waited_at_platform = false;
    for (u32 i = 0; i < 8 * 60 * kTicksPerSecond; ++i) {
        w.step();
        const Train& a = *w.trains.get(g.train);
        const Train& b = *w.trains.get(second);
        if (b.state == TrainState::InDepot && b.reason == WaitReason::TrackOccupied && b.blocked_by == g.train) waited_in_depot = true;
        for (const Train* t : {&a, &b}) {
            if (t->state == TrainState::InDepot) continue;
            if (t->reason == WaitReason::TrackOccupied) {
                WB_EXPECT(t->at_stop && t->speed_q == 0); // it waits where passengers can still board
                WB_EXPECT(t->blocked_by == (t == &a ? second : g.train));
                waited_at_platform = true;
            }
            // A train only ever stands or moves on track it holds, and nobody else does.
            for (u32 k = t->tail_idx; k <= t->head_idx; ++k) WB_EXPECT(w.res.blocker(t->path[k].ref) == pool_index(t == &a ? g.train : second));
        }
    }
    const Train& a = *w.trains.get(g.train);
    const Train& b = *w.trains.get(second);
    WB_EXPECT(waited_in_depot);
    WB_EXPECT(waited_at_platform);
    WB_EXPECT(b.state != TrainState::InDepot);
    // Neither is stuck: both went on running and earning to the end.
    WB_EXPECT(a.income_total > 0 && b.income_total > 0);
    WB_EXPECT(a.odometer_mm > 1500000 && b.odometer_mm > 1500000);
    std::printf("  two trains: ran %lld m and %lld m, earned %lld and %lld\n", static_cast<long long>(a.odometer_mm / 1000), static_cast<long long>(b.odometer_mm / 1000),
                static_cast<long long>(a.income_total), static_cast<long long>(b.income_total));
}

WB_TEST(sim_snapshot_shows_what_the_screen_needs) {
    const ContentPtr content = wbt::game_content();
    Game g;
    play(g, content);
    Sim sim(content);
    std::vector<u8> bytes;
    g.w.save_snapshot(bytes);
    std::string err;
    WB_EXPECT(sim.load_state(bytes.data(), bytes.size(), &err));
    sim.step(4 * 60 * kTicksPerSecond);
    const std::shared_ptr<const Snapshot> s = sim.snapshot();
    const std::shared_ptr<const MapSnapshot> m = s->map;
    WB_EXPECT_EQ(s->month_tick, s->tick % static_cast<u32>(balance::kMonthTicks));
    WB_EXPECT_EQ(s->economy_month, 2);
    WB_EXPECT_EQ(s->towns.size(), 2);
    WB_EXPECT(s->towns[0].name == "Westbank" && s->towns[0].population > 200);
    WB_EXPECT_EQ(s->stations.size(), 2);
    WB_EXPECT(s->stations[0].cargo.size() >= 2);
    WB_EXPECT(s->stations[0].cargo[static_cast<std::size_t>(content->passengers)].rating > 0);
    WB_EXPECT(s->stations[0].cargo[static_cast<std::size_t>(content->passengers)].accepted);
    WB_EXPECT_EQ(s->lines.size(), 1);
    WB_EXPECT(s->lines[0].trains == 1);
    WB_EXPECT_EQ(s->trains.size(), 1);
    const present::TrainView& tv = s->trains[0];
    WB_EXPECT(tv.income_total > 0);
    WB_EXPECT(tv.next_station == g.west || tv.next_station == g.east);
    WB_EXPECT_EQ(s->companies[0].total.income, tv.income_total);
    WB_EXPECT_EQ(m->depots.size(), 1);
    WB_EXPECT(m->stations[0].town != kNoId);
}
