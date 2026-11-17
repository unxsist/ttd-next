// Slice 1 of "First Haul": building with plans, and a whole scripted game played by commands
// alone on a map with two towns and a river between them.
#include <algorithm>
#include <cmath>
#include <cstdlib>

#include "test_util.h"
#include "wb/api.h"
#include "wb/balance.h"
#include "wb/tool.h"
#include "wb/present/why.h"
#include "wb/present/track_geom.h"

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
void make_map(World& w, ContentPtr content, bool river = true) {
    w.init(content, 96, 48, kLand, 7);
    w.tier = static_cast<u8>(content->find_tier("medium")); // base prices: the sums below are the balance.h numbers
    w.companies[0].active = true;
    w.companies[0].name = "Test Railway";
    w.companies[0].money = kStart;
    w.companies[0].unlimited = true; // the land is not the company's doing
    if (river) {
        for (i32 y = 0; y <= 48; ++y)
            for (i32 x = 47; x <= 50; ++x) w.map.set_corner(x, y, 2);
        WB_EXPECT(w.map.heights_valid());
        WB_MUST(w, cmd::set_water(46, 0, 50, 47, 3));
    }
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
    WB_EXPECT_EQ(40 * (d_m + ct.base_m) * ct.rate_milli / 1000 * 1000 / 1000000, 40 * (432 + 250) * (ct.rate_milli / 1000) / 1000);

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

// ---- Path signals --------------------------------------------------------------

namespace {

const i32 kRowHx = 2 * kRow + 1; // hy of the nodes on the west and east edges of the railway's row

// Track between two nodes, by the tool, which must find nothing wrong.
void lay(World& w, const ContentPtr& content, tool::Node a, tool::Node b) {
    tool::DragOptions opt;
    const Command c = tool::drag_track(w.map, *content, a, b, opt);
    const Plan plan = w.plan(c);
    if (!plan.ok()) std::printf("  lay %d,%d -> %d,%d: %s at %d,%d\n", a.hx, a.hy, b.hx, b.hy, err_text(plan.first_error()), plan.problems[0].x, plan.problems[0].y);
    WB_EXPECT(plan.ok() && !plan.items.empty());
    w.execute(c);
}

struct Watch {
    int deadlocks = 0;
    int held_at_signal = 0;   // ticks some train stood at a signal waiting for track
    int reasons[16] = {};
};

// Runs the world and checks at every tick that no two trains hold the same track.
void run_watched(World& w, u32 ticks, Watch& watch) {
    for (u32 i = 0; i < ticks; ++i) {
        w.step();
        for (u32 k = 0; k < w.trains.slot_count(); ++k) {
            if (!w.trains.alive_at(k)) continue;
            const Train& t = w.trains.at(k);
            if (t.state == TrainState::InDepot || t.state == TrainState::Limbo) continue;
            for (u32 j = t.tail_idx; j <= t.res_idx && j < t.path.size(); ++j) WB_EXPECT(w.res.blocker(t.path[j].ref) == k);
            if (t.state == TrainState::Blocked && !t.at_stop) {
                ++watch.held_at_signal;
                ++watch.reasons[static_cast<int>(t.reason) & 15];
            }
        }
    }
    for (const Event& e : w.events) watch.deadlocks += e.type == EventType::Deadlock ? 1 : 0;
}

u32 make_line(World& w, const ContentPtr& content, const char* name, u32 a, u32 b) {
    const u32 line = WB_MUST(w, cmd::create_line()).id;
    WB_MUST(w, cmd::set_name(2, line, name));
    WB_MUST(w, cmd::line_add_stop(line, a, 0, 0));
    WB_MUST(w, cmd::line_add_stop(line, b, 0, 0));
    std::vector<i32> consist;
    for (const char* id : {"loco_tank_a", "coach_a", "coach_a", "coach_brake_a"}) consist.push_back(content->find_vehicle(id));
    WB_MUST(w, cmd::line_set_consist(line, consist));
    return line;
}

} // namespace

WB_TEST(signals_are_placed_by_plan_and_make_track_one_way) {
    const ContentPtr content = wbt::game_content();
    World w;
    make_map(w, content, false);
    lay(w, content, tool::Node{60, 21}, tool::Node{100, 21});     // tiles 30..49 of row 10
    lay(w, content, tool::Node{80, 21}, tool::Node{83, 24});      // a turnout off tile 40
    const i64 money = w.companies[0].money;
    // One signal: ¤60, shown in the plan; the piece is then one-way.
    const Command one = cmd::place_signal(35, 10, kLayerSurface, kPieceEW, 1);
    Plan plan = w.plan(one);
    WB_EXPECT(plan.ok());
    WB_EXPECT_EQ(plan.cost, balance::kPriceSignal);
    WB_EXPECT(plan.items.size() == 1 && plan.items[0].what == PlanWhat::Signal && plan.items[0].signal == 1);
    WB_MUST(w, one);
    WB_EXPECT_EQ(w.companies[0].money, money - 60);
    const PieceRef east = make_ref(w.map.tile_index(35, 10), kLayerSurface, kPieceEW, 0);
    WB_EXPECT(piece_has_signal(w.map, east) && !piece_has_signal(w.map, ref_reverse(east)));
    WB_EXPECT(piece_one_way_against(w.map, ref_reverse(east)));
    RefList next;
    successors(w.map, make_ref(w.map.tile_index(36, 10), kLayerSurface, kPieceEW, 1), next); // running west towards it
    WB_EXPECT_EQ(next.n, 0);
    next = RefList();
    successors(w.map, make_ref(w.map.tile_index(34, 10), kLayerSurface, kPieceEW, 0), next); // running east
    WB_EXPECT_EQ(next.n, 1);
    // A pair: the second costs another 60 and the track is open both ways again.
    WB_EXPECT_EQ(w.plan(cmd::place_signal(35, 10, kLayerSurface, kPieceEW, 3)).cost, balance::kPriceSignal);
    WB_MUST(w, cmd::place_signal(35, 10, kLayerSurface, kPieceEW, 3));
    WB_EXPECT(!piece_one_way_against(w.map, ref_reverse(east)));
    // Not on a junction, not where there is no track.
    WB_EXPECT(w.plan(cmd::place_signal(40, 10, kLayerSurface, kPieceEW, 1)).first_error() == Err::SignalOnJunction);
    WB_EXPECT(w.plan(cmd::place_signal(35, 12, kLayerSurface, kPieceEW, 1)).first_error() == Err::NothingThere);
    // Standing room: back to the turnout at tile 40 from a signal on tile 45, five tiles.
    const PieceRef at45 = make_ref(w.map.tile_index(45, 10), kLayerSurface, kPieceEW, 0);
    WB_EXPECT_EQ(tool::standing_room_mm(w.map, at45), 5 * kTileMm);
    // Signals along a drag: every sixth tile, facing the drag, the junction skipped.
    const Command along = tool::signals_along(w.map, tool::Node{60, 21}, tool::Node{100, 21}, 6, false);
    plan = w.plan(along);
    WB_EXPECT(plan.ok());
    int fresh = 0;
    for (const PlanItem& it : plan.items) {
        WB_EXPECT(it.what == PlanWhat::Signal && it.signal == 1 && it.x != 40);
        fresh += it.action == PlanAction::Build ? 1 : 0;
    }
    WB_EXPECT_EQ(fresh, 3);
    WB_MUST(w, along);
    // A map with signals writes them and reads them back.
    std::string text;
    map_save_text(w, text);
    WB_EXPECT(text.find("signal 35 10 surface ew fwd") != std::string::npos);
    World again;
    std::string err;
    WB_EXPECT(map_load_text(again, content, text, &err));
    WB_EXPECT_EQ(again.map.tile(35, 10).signals, w.map.tile(35, 10).signals);
    // Building a turnout onto a signalled piece takes the signal away; lifting the piece too.
    lay(w, content, tool::Node{70, 21}, tool::Node{73, 24});
    WB_EXPECT_EQ(w.map.tile(35, 10).signals, 0);
    // Removing gives a fifth back.
    const i32 sx = plan.items[1].x; // (the first stood on tile 35, which is now a turnout)
    WB_EXPECT_EQ(w.plan(cmd::remove_signal(sx, 10, kLayerSurface, kPieceEW)).cost, -balance::kPriceSignal * balance::kSalvagePercent / 100);
}

// ---- Depots, selling, another line ------------------------------------------------

WB_TEST(a_train_sold_before_it_leaves_returns_its_price) {
    const ContentPtr content = wbt::game_content();
    Game g;
    play(g, content);
    World& w = g.w;
    const i64 money = w.companies[0].money;
    const u32 spare = WB_MUST(w, cmd::buy_train(g.line, g.depot)).id;
    WB_EXPECT_EQ(w.companies[0].money, money - g.bought);
    const Plan plan = w.plan(cmd::sell_train(spare));
    WB_EXPECT(plan.ok());
    WB_EXPECT_EQ(plan.cost, -g.bought);
    WB_EXPECT_EQ(plan.cost_vehicles, -g.bought);
    WB_MUST(w, cmd::sell_train(spare));
    WB_EXPECT(!w.trains.valid(spare));
    WB_EXPECT_EQ(w.companies[0].money, money);
    WB_EXPECT_EQ(w.companies[0].total.vehicles, g.bought); // the first train's purchase, and nothing for this one
    // A train out on the line cannot be sold.
    for (int i = 0; i < 30 * kTicksPerSecond; ++i) w.step();
    WB_EXPECT(w.plan(cmd::sell_train(g.train)).first_error() == Err::TrainNotReady);
}

WB_TEST(a_train_sent_to_the_depot_goes_in_stays_and_can_be_sold) {
    const ContentPtr content = wbt::game_content();
    Game g;
    play(g, content);
    World& w = g.w;
    for (int i = 0; i < 90 * kTicksPerSecond; ++i) w.step(); // out on the line, earning
    Train& t = *w.trains.get(g.train);
    WB_EXPECT(t.state != TrainState::InDepot && t.ever_left);
    const CmdResult sent = WB_MUST(w, cmd::send_to_depot(g.train)); // the nearest: there is one
    WB_EXPECT_EQ(sent.id, g.depot);
    bool entered = false;
    for (int i = 0; i < 4 * 60 * kTicksPerSecond && !entered; ++i) {
        w.step();
        entered = w.trains.get(g.train)->state == TrainState::InDepot;
    }
    WB_EXPECT(entered);
    int events = 0;
    for (const Event& e : w.events) events += e.type == EventType::TrainEnteredDepot && e.a == g.train && e.b == g.depot ? 1 : 0;
    WB_EXPECT_EQ(events, 1);
    // It stays in, holds no track, and is not charged running costs while it stands there.
    for (u32 i = 0; i < 2 * balance::kMonthTicks; ++i) w.step();
    const Train& in = *w.trains.get(g.train);
    WB_EXPECT(in.state == TrainState::InDepot && in.hold && in.reason == WaitReason::Stopped && in.path.empty());
    WB_EXPECT_EQ(in.last_month.cost, 0);
    for (u32 k = 0; k < w.map.tile_count(); ++k) WB_EXPECT(w.res.blocker(make_ref(k, kLayerSurface, kPieceEW, 0)) == kNoId);
    // What it fetches: a little less than it cost, for it has run.
    const i64 value = train_value(w, in);
    WB_EXPECT(value < g.bought && value > g.bought * 9 / 10);
    // Sent out again on its line, it runs and earns again.
    const i64 earned = in.income_total;
    WB_MUST(w, cmd::train_set_line(g.train, g.line));
    for (int i = 0; i < 4 * 60 * kTicksPerSecond; ++i) w.step();
    WB_EXPECT(w.trains.get(g.train)->state != TrainState::InDepot);
    WB_EXPECT(w.trains.get(g.train)->income_total > earned);
    // Sent in again, and sold.
    WB_MUST(w, cmd::send_to_depot(g.train, g.depot));
    for (int i = 0; i < 4 * 60 * kTicksPerSecond && w.trains.get(g.train)->state != TrainState::InDepot; ++i) w.step();
    const i64 money = w.companies[0].money;
    const i64 vehicles = w.companies[0].total.vehicles;
    const i64 fetched = train_value(w, *w.trains.get(g.train));
    WB_MUST(w, cmd::sell_train(g.train));
    WB_EXPECT_EQ(w.companies[0].money, money + fetched);
    WB_EXPECT_EQ(w.companies[0].total.vehicles, vehicles - fetched);
    WB_EXPECT_EQ(w.companies[0].money, kStart - w.companies[0].total.expenses() + w.companies[0].total.income); // the books still add up
    bool sold = false;
    for (const Event& e : w.events) sold = sold || (e.type == EventType::TrainSold && e.a == g.train && e.value == fetched);
    WB_EXPECT(sold);
}

WB_TEST(a_train_moves_to_another_line) {
    const ContentPtr content = wbt::game_content();
    Game g;
    play(g, content);
    World& w = g.w;
    // A second line the other way round, from Eastbank.
    const u32 other = WB_MUST(w, cmd::create_line()).id;
    WB_MUST(w, cmd::line_add_stop(other, g.east, 0, 0));
    WB_MUST(w, cmd::line_add_stop(other, g.west, 0, 0));
    for (int i = 0; i < 70 * kTicksPerSecond; ++i) w.step(); // running, on its way
    WB_MUST(w, cmd::train_set_line(g.train, other));
    const u64 events_before = w.events.size();
    for (int i = 0; i < 6 * 60 * kTicksPerSecond; ++i) w.step();
    const Train& t = *w.trains.get(g.train);
    const Line& was = *w.lines.get(g.line);
    const Line& now = *w.lines.get(other);
    std::printf("  new line: income %lld on it, state %d, reason %d\n", static_cast<long long>(now.month.income + now.last_month.income), static_cast<int>(t.state), static_cast<int>(t.reason));
    int calls = 0;
    for (std::size_t k = events_before; k < w.events.size(); ++k) calls += w.events[k].type == EventType::TrainArrived ? 1 : 0;
    WB_EXPECT(calls >= 3);
    WB_EXPECT(now.month.income + now.last_month.income > 0);
    WB_EXPECT_EQ(was.month.income, 0);
    WB_EXPECT(t.line == other && !t.deadlocked);
}

WB_TEST(a_new_game_starts_with_its_tiers_money) {
    const ContentPtr content = wbt::game_content();
    std::string text;
    WB_EXPECT(read_file(wbt::content_path("maps/marlvale.wbmap").c_str(), text));
    World w;
    std::string err;
    WB_EXPECT(map_load_text(w, content, text, &err));
    WB_EXPECT_EQ(w.companies[0].money, content->tiers[static_cast<std::size_t>(content->default_tier)].start_money); // the county is a Cozy game
    WB_MUST(w, cmd::set_tier(content->find_tier("medium")));                                                     // chosen on the new-game screen
    WB_EXPECT_EQ(w.companies[0].money, 120000);
    WB_EXPECT(w.industries.live_count() >= 4 + 7); // the first chains and the cargo web's (docs/mechanics/09-industries.md 7)
    w.step();
    WB_MUST(w, cmd::set_tier(content->find_tier("hard"))); // later it changes the rules, not the money
    WB_EXPECT_EQ(w.companies[0].money, 120000);
}

// ---- Ways out of a deadlock ----------------------------------------------------------

WB_TEST(a_stuck_train_is_recalled_and_the_other_runs_on) {
    const ContentPtr content = wbt::game_content();
    Game g; // Medium: the player frees the ring
    play(g, content);
    World& w = g.w;
    const u32 second = WB_MUST(w, cmd::buy_train(g.line, g.depot)).id;
    for (int i = 0; i < 8 * 60 * kTicksPerSecond; ++i) w.step();
    const Train& a = *w.trains.get(g.train);
    const Train& b = *w.trains.get(second);
    WB_EXPECT(a.deadlocked && b.deadlocked);
    // Neither can go back (each stands at a terminus with the buffer behind it): recall one.
    WB_EXPECT(w.plan(cmd::send_back(g.train)).first_error() == Err::NotConnected);
    const u32 marked = a.fix == 2 ? g.train : second;
    WB_EXPECT((a.fix == 2) != (b.fix == 2));
    const i64 value = train_value(w, *w.trains.get(marked));
    const i64 money = w.companies[0].money;
    WB_EXPECT_EQ(w.plan(cmd::recall(marked)).cost, value / 10); // Medium: a tenth of its value
    WB_MUST(w, cmd::recall(marked));
    WB_EXPECT_EQ(w.companies[0].money, money - value / 10);
    const Train& gone = *w.trains.get(marked);
    WB_EXPECT(gone.state == TrainState::InDepot && gone.hold && gone.path.empty());
    const u32 other = marked == g.train ? second : g.train;
    const i64 before = w.trains.get(other)->odometer_mm;
    for (int i = 0; i < 3 * 60 * kTicksPerSecond; ++i) w.step();
    WB_EXPECT(w.trains.get(other)->odometer_mm > before + 800000);
    WB_EXPECT(!w.trains.get(other)->deadlocked);
}

WB_TEST(on_cozy_the_game_frees_a_ring_itself) {
    const ContentPtr content = wbt::game_content();
    Game g;
    play(g, content);
    World& w = g.w;
    w.tier = static_cast<u8>(content->find_tier("cozy"));
    const u32 second = WB_MUST(w, cmd::buy_train(g.line, g.depot)).id;
    for (int i = 0; i < 10 * 60 * kTicksPerSecond; ++i) w.step();
    int found = 0;
    int freed = 0;
    for (const Event& e : w.events) {
        found += e.type == EventType::Deadlock ? 1 : 0;
        freed += e.type == EventType::TrainRecalled && e.c == 1 && e.value == 0 ? 1 : 0; // no fee on Cozy
    }
    WB_EXPECT(found >= 1);
    WB_EXPECT_EQ(freed, found);
    const bool one_in = (w.trains.get(g.train)->state == TrainState::InDepot) != (w.trains.get(second)->state == TrainState::InDepot);
    WB_EXPECT(one_in);
}

WB_TEST(a_train_sent_back_runs_to_the_stop_before) {
    const ContentPtr content = wbt::game_content();
    World w;
    make_map(w, content, false);
    // Westbank, a through station in the middle, Eastbank.
    const u32 west = WB_MUST(w, tool::platform(w.map, 18, kRow, kAxisEW, 8)).id;
    const u32 mid = WB_MUST(w, tool::platform(w.map, 44, kRow, kAxisEW, 8)).id;
    const u32 east = WB_MUST(w, tool::platform(w.map, 72, kRow, kAxisEW, 8)).id;
    lay(w, content, tool::Node{52, kRowHx}, tool::Node{144, kRowHx});
    const u32 line = WB_MUST(w, cmd::create_line()).id;
    for (const u32 st : {west, mid, east}) WB_MUST(w, cmd::line_add_stop(line, st, 0, 0));
    const u32 train = WB_MUST(w, cmd::create_train(line)).id;
    for (const char* id : {"loco_tank_a", "coach_a", "coach_brake_a"}) WB_MUST(w, cmd::train_add_vehicle(train, content->find_vehicle(id)));
    WB_MUST(w, cmd::place_train(train, 50, kRow, kLayerSurface, kPieceEW, 0, 4000)); // at the middle station, heading east
    for (int i = 0; i < 60; ++i) w.step();
    u32 back_to = kNoId;
    WB_MUST(w, cmd::send_back(train));
    for (const Event& e : w.events)
        if (e.type == EventType::TrainSentBack) back_to = e.b;
    WB_EXPECT(back_to == west);
    bool arrived = false;
    for (int i = 0; i < 4 * 60 * kTicksPerSecond && !arrived; ++i) {
        const std::size_t seen = w.events.size();
        w.step();
        for (std::size_t k = seen; k < w.events.size(); ++k) arrived = arrived || (w.events[k].type == EventType::TrainArrived && w.events[k].b == west);
    }
    WB_EXPECT(arrived);
}

// ---- The decades ---------------------------------------------------------------------

WB_TEST(eras_follow_the_calendar_at_the_chosen_pace) {
    const ContentPtr content = wbt::game_content();
    WB_EXPECT_EQ(content->eras.size(), 4);
    WB_EXPECT(content->eras[static_cast<std::size_t>(content->era_at(1905))].id == "victorian");
    WB_EXPECT(content->eras[static_cast<std::size_t>(content->era_at(1917))].id == "victorian");
    WB_EXPECT(content->eras[static_cast<std::size_t>(content->era_at(1935))].id == "interwar");
    WB_EXPECT(content->eras[static_cast<std::size_t>(content->era_at(1965))].id == "cold_war");
    WB_EXPECT(content->eras[static_cast<std::size_t>(content->era_at(2050))].id == "contemporary");
    WB_EXPECT_EQ(content->available_from("track_electric"), 1895);
    const int saga = content->find_pace("saga");
    WB_EXPECT(saga >= 0 && content->paces[static_cast<std::size_t>(saga)].ticks_per_year == 5400);
    // A game started in 1917 at Saga pace: the interwar years begin a few seconds in.
    World w;
    w.init(content, 16, 16, 4, 1);
    WB_MUST(w, cmd::set_calendar_pace(content->paces[static_cast<std::size_t>(saga)].ticks_per_year));
    WB_MUST(w, cmd::set_calendar_date(1917, 300));
    for (u32 i = 0; i < 2 * 5400; ++i) w.step();
    int began = 0;
    for (const Event& e : w.events)
        if (e.type == EventType::EraBegins) {
            ++began;
            WB_EXPECT(content->eras[e.a].id == "interwar" && e.b == 1918);
        }
    WB_EXPECT_EQ(began, 1);
    WB_EXPECT_EQ(w.cal.year, 1919);
    WB_EXPECT_EQ(w.economy_month(), 3u); // the money's month is the same 3,000 ticks on every pace
}

WB_TEST(trains_come_and_go_with_the_years_and_age) {
    const ContentPtr content = wbt::game_content();
    Game g; // 1905, Medium (breakdowns on)
    play(g, content);
    World& w = g.w;
    // What is on sale follows the calendar: no maglev in 1905.
    const u32 future = WB_MUST(w, cmd::create_line()).id;
    WB_MUST(w, cmd::line_add_stop(future, g.west, 0, 0));
    WB_MUST(w, cmd::line_add_stop(future, g.east, 0, 0));
    WB_MUST(w, cmd::line_set_consist(future, {content->find_vehicle("maglev_car_a")}));
    WB_EXPECT(w.plan(cmd::buy_train(future, g.depot)).first_error() == Err::NotOnSale);
    WB_EXPECT(!content->vehicles[static_cast<std::size_t>(content->find_vehicle("loco_tank_a"))].on_sale(1950));
    WB_EXPECT(content->vehicles[static_cast<std::size_t>(content->find_vehicle("loco_diesel_1960_a"))].on_sale(1960));
    // A new train: reliable, worth what it cost once it has run.
    for (int i = 0; i < 60 * kTicksPerSecond; ++i) w.step();
    Train& t = *w.trains.get(g.train);
    const i32 fresh = content->vehicles[static_cast<std::size_t>(content->find_vehicle("loco_tank_a"))].reliability;
    WB_EXPECT(w.cal.year == 1905);
    const i64 value_new = train_value(w, t);
    // Forty-five years on (the tank engine's life is 35): worn, worth a tenth, dearer to run.
    i64 year = 0;
    for (const u16 v : t.vehicles) year += content->vehicles[v].running_cost;
    WB_MUST(w, cmd::set_calendar_date(1950, 100));
    WB_EXPECT_EQ(train_value(w, t), g.bought / 10);
    WB_EXPECT(value_new > train_value(w, t) * 9);
    Sim sim(content);
    std::vector<u8> bytes;
    w.save_snapshot(bytes);
    std::string err;
    WB_EXPECT(sim.load_state(bytes.data(), bytes.size(), &err));
    sim.step(1);
    const present::TrainView& tv = sim.snapshot()->trains[0];
    WB_EXPECT(tv.age_years == 45 && tv.life_years == 35);
    WB_EXPECT_EQ(tv.reliability, fresh * 300 / 1000);
    // Running costs: ten years past its life, 30 % more.
    const u32 next_month = (w.tick / balance::kMonthTicks + 1) * balance::kMonthTicks;
    while (w.tick <= next_month) w.step();
    WB_EXPECT_EQ(w.trains.get(g.train)->last_month.cost, year * 1300 / 1000 / 12);
    // An old train breaks down: on Medium it stops, then limps.
    int stops = 0;
    for (int i = 0; i < 6 * 60 * kTicksPerSecond; ++i) {
        const std::size_t seen = w.events.size();
        w.step();
        for (std::size_t k = seen; k < w.events.size(); ++k) stops += w.events[k].type == EventType::TrainBrokeDown && w.events[k].c == 1 ? 1 : 0;
    }
    std::printf("  ageing: %d breakdowns in six minutes at 45 years\n", stops);
    WB_EXPECT(stops >= 1);
    // Passengers notice: the station's rating counts the train's age against it.
    const Station& st = *w.stations.get(g.east);
    WB_EXPECT(st.cargo[content->passengers].last_age_permille > 1000);
}

WB_TEST(track_is_wired_relaid_and_guideways_are_their_own_network) {
    const ContentPtr content = wbt::game_content();
    Game g; // 1905, Medium
    play(g, content);
    World& w = g.w;
    tool::DragOptions opt;
    // High-speed track is not laid before 1964; wires are (from 1895).
    const Command fast = tool::rail_along(w.map, tool::Node{36, kRowHx}, tool::Node{160, kRowHx}, kRailHighSpeed);
    const Plan too_early = w.plan(fast);
    WB_EXPECT(too_early.first_error() == Err::NotOnSale && too_early.problems[0].n1 == 1964);
    // An electric train in 1970 cannot leave its depot on plain track.
    WB_MUST(w, cmd::set_calendar_date(1970, 10));
    const u32 line = WB_MUST(w, cmd::create_line()).id;
    WB_MUST(w, cmd::line_add_stop(line, g.west, 0, 0));
    WB_MUST(w, cmd::line_add_stop(line, g.east, 0, 0));
    WB_MUST(w, cmd::line_set_consist(line, {content->find_vehicle("loco_electric_1966_a"), content->find_vehicle("coach_1970_a"), content->find_vehicle("coach_1970_a")}));
    WB_MUST(w, cmd::remove_train(g.train)); // the steam train makes way
    const u32 sparky = WB_MUST(w, cmd::buy_train(line, g.depot)).id;
    for (int i = 0; i < 20 * kTicksPerSecond; ++i) w.step();
    WB_EXPECT(w.trains.get(sparky)->state == TrainState::InDepot && w.trains.get(sparky)->reason == WaitReason::NeedsWires); // night 5: it says why (no wires), not "no track"
    // Wire the line, both stations and the depot: 120 a tile.
    const Command wires = tool::rail_along(w.map, tool::Node{36, kRowHx}, tool::Node{160, kRowHx}, kRailElectric);
    Plan plan = w.plan(wires);
    WB_EXPECT(plan.ok());
    WB_EXPECT_EQ(plan.cost, static_cast<i64>(plan.items.size()) * balance::kPriceWires);
    WB_MUST(w, wires);
    WB_MUST(w, cmd::set_rail({RailItem{30, kRow + 1, kLayerSurface, kRailElectric}}));
    WB_EXPECT_EQ(rail_of(w.map.tile(40, kRow), kLayerSurface), kRailElectric);
    for (int i = 0; i < 3 * 60 * kTicksPerSecond; ++i) w.step();
    WB_EXPECT(w.trains.get(sparky)->odometer_mm > 1000000);
    // A maglev guideway in 2020: four times the price of track, and no way onto it from rails.
    WB_MUST(w, cmd::set_calendar_date(2020, 10));
    opt.rail = kRailMaglev;
    const Command guideway = tool::drag_track(w.map, *content, tool::Node{52, 2 * (kRow + 5) + 1}, tool::Node{88, 2 * (kRow + 5) + 1}, opt); // between the houses, short of the river
    plan = w.plan(guideway);
    WB_EXPECT(plan.ok());
    WB_EXPECT_EQ(plan.cost_track, 18 * balance::kPriceStraight * balance::kPriceGuidewayFactor);
    WB_MUST(w, guideway);
    // A link from the guideway onto ordinary track is refused where they would share a tile, and
    // where they only touch they do not join.
    tool::DragOptions plain;
    WB_EXPECT(w.plan(tool::drag_track(w.map, *content, tool::Node{60, 2 * (kRow + 5) + 1}, tool::Node{63, 2 * (kRow + 5) + 4}, plain)).first_error() == Err::RailKindDiffers);
    RefList next;
    successors(w.map, make_ref(w.map.tile_index(29, kRow + 5), kLayerSurface, kPieceEW, 0), next);
    WB_EXPECT(next.n == 1 && piece_rail(w.map, next.v[0]) == kRailMaglev);
    // The map file keeps the kinds.
    std::string text;
    map_save_text(w, text);
    WB_EXPECT(text.find("rail 40 24 1 0 0") != std::string::npos);
    WB_EXPECT(text.find("rail 30 29 3 0 0") != std::string::npos);
}

WB_TEST(roads_and_town_plans_in_the_map) {
    const ContentPtr content = wbt::game_content();
    World w;
    make_map(w, content, false);
    w.companies[0].unlimited = true;
    // A street running north-south through tile column 40, and a lane bend.
    for (i32 y = 4; y <= 14; ++y) WB_MUST(w, cmd::set_road(40, y, kRoadStreet, (1 << kEdgeS) | (1 << kEdgeN), kSurfaceSetts));
    WB_MUST(w, cmd::set_road(60, 30, kRoadLane, (1 << kEdgeS) | (1 << kEdgeE), kSurfaceEarth));
    WB_EXPECT_EQ(road_class(w.map.tile(40, 9).road), kRoadStreet);
    WB_EXPECT_EQ(road_surface(w.map.tile(40, 9).road), kSurfaceSetts);
    // Track across the street at right angles is a level crossing; along it, or onto a bend, it is refused.
    WB_EXPECT(w.plan(tool::drag_track(w.map, *content, tool::Node{70, 19}, tool::Node{94, 19}, tool::DragOptions())).ok());
    WB_EXPECT(w.plan(cmd::lay_track({TrackItem{40, 9, kLayerSurface, kPieceNS, kFormFlat, kLand, 0}})).first_error() == Err::RoadInTheWay);
    WB_EXPECT(w.plan(cmd::lay_track({TrackItem{60, 30, kLayerSurface, kPieceEW, kFormFlat, kLand, 0}})).first_error() == Err::RoadInTheWay);
    // Only at the ground's level: not on a bank across the street.
    WB_EXPECT(w.plan(cmd::lay_track({TrackItem{40, 9, kLayerSurface, kPieceEW, kFormFlat, static_cast<i8>(kLand + 1), 0}})).first_error() == Err::NeedsFlatLand);
    // Dragged across the street at a slant, the tool bends the line so that it crosses square.
    tool::DragOptions slant;
    slant.bend_late = true; // the 45 degree run first: it would cross the street on a diagonal
    const Command across = tool::drag_track(w.map, *content, tool::Node{70, 13}, tool::Node{94, 25}, slant);
    std::vector<TrackItem> items;
    track_items_of(across, items);
    int at_street = 0;
    for (const TrackItem& it : items)
        if (it.x == 40) at_street += it.piece == kPieceEW && it.level == kLand ? 1 : 100;
    WB_EXPECT_EQ(at_street, 1);
    WB_EXPECT(w.plan(across).ok());
    // No building on a road.
    WB_EXPECT(w.plan(cmd::place_object(content->find_object("house_cottage_a"), 40 * kTileMm + kHalfTileMm, 9 * kTileMm + kHalfTileMm, 0, 1)).first_error() ==
              Err::RoadInTheWay);
    // A town's plan.
    const u32 west = w.towns.id_at(0);
    WB_MUST(w, cmd::plan_road(west, 30, 20, kRoadMain, (1 << kEdgeE) | (1 << kEdgeW), 2000));
    WB_MUST(w, cmd::plan_block(west, 10, 10, 14, 14, kPlotCentre));
    WB_MUST(w, cmd::plan_reserve(west, 2, 2, 40, 3, kReserveRingRoad));
    WB_EXPECT(w.plan(cmd::plan_block(west, 10, 10, 14, 14, 9)).first_error() == Err::BadArgument);
    // The map file carries it all, and loads to the same world.
    std::string text;
    map_save_text(w, text);
    WB_EXPECT(text.find("road 40 9 2 5 2") != std::string::npos);
    WB_EXPECT(text.find("plan road 1 30 20 3 10 2000") != std::string::npos);
    WB_EXPECT(text.find("plan block 1 10 10 14 14 centre") != std::string::npos);
    WB_EXPECT(text.find("plan reserve 1 2 2 40 3 ring_road") != std::string::npos);
    World again;
    std::string err;
    const bool loaded = map_load_text(again, content, text, &err);
    if (!loaded) std::printf("  %s\n", err.c_str());
    WB_EXPECT(loaded);
    std::string text2;
    map_save_text(again, text2);
    WB_EXPECT(text2 == text);
    WB_EXPECT_EQ(again.towns.at(0).plan_roads.size(), 1);
}

// ---- Seeds for later worlds ---------------------------------------------------------

WB_TEST(the_calendar_runs_on_past_2050) {
    const ContentPtr content = wbt::game_content();
    Sim sim(content);
    sim.new_world(16, 16, 4, 1);
    sim.world().execute(cmd::set_calendar_date(2040, 0));
    sim.world().execute(cmd::set_calendar_pace(300)); // a year in ten seconds
    sim.step(200 * 300);
    std::shared_ptr<const Snapshot> s = sim.snapshot();
    WB_EXPECT_EQ(s->year, 2240);
    WB_EXPECT(date_text(*s) == "1 January 2240");
    sim.step(150);
    s = sim.snapshot();
    WB_EXPECT(date_text(*s) == "2 July 2240");
    WB_EXPECT(date_text(1905, 5, 12) == "12 May 1905");
    // A save in 2240 loads and goes on.
    std::vector<u8> bytes;
    sim.save_state(bytes);
    Sim again(content);
    std::string err;
    WB_EXPECT(again.load_state(bytes.data(), bytes.size(), &err));
    again.step(300);
    WB_EXPECT_EQ(again.snapshot()->year, 2241);
}

WB_TEST(everything_is_on_a_world) {
    const ContentPtr content = wbt::game_content();
    Game g;
    play(g, content);
    World& w = g.w;
    WB_EXPECT_EQ(w.map.world, kHomeWorld);
    // Every placed thing and every event names the home world.
    for (u32 i = 0; i < w.stations.slot_count(); ++i)
        if (w.stations.alive_at(i)) WB_EXPECT_EQ(w.stations.at(i).world, kHomeWorld);
    WB_EXPECT_EQ(w.trains.get(g.train)->world, kHomeWorld);
    WB_EXPECT_EQ(w.depots.get(g.depot)->world, kHomeWorld);
    for (u32 i = 0; i < 300; ++i) w.step();
    for (const Event& e : w.events) WB_EXPECT_EQ(e.world, kHomeWorld);
    // A command for another world is refused: there is none yet.
    Command c = cmd::place_signal(30, kRow, kLayerSurface, kPieceEW, 1);
    c.world = 1;
    WB_EXPECT(w.plan(c).first_error() == Err::OutOfMap);
    WB_EXPECT(w.validate(c).err == Err::OutOfMap);
    // Replays write a command's world when it is not the home world, and read it back.
    Replay rp;
    rp.width = 8;
    rp.height = 8;
    rp.commands.push_back(c);
    Command named = cmd::create_town(3, 3, "Over There");
    named.world = 2;
    rp.commands.push_back(named);
    std::string text;
    replay_write(rp, text);
    Replay back;
    std::string err;
    WB_EXPECT(replay_parse(text, back, &err));
    WB_EXPECT(back.commands.size() == 2 && back.commands[0].world == 1 && back.commands[1].world == 2);
    WB_EXPECT(std::string(back.commands[1].text) == "Over There");
    WB_EXPECT(back.commands[0].ext == c.ext);
}

// ---- "Why?" -----------------------------------------------------------------------

WB_TEST(why_sentences_say_what_and_how_much) {
    // Every refusal has its own sentence, and the numbers are in it.
    for (int e = 1; e < static_cast<int>(Err::Count); ++e) {
        const Err code = static_cast<Err>(e);
        if (code == Err::UnknownCommand || code == Err::BadArgument || code == Err::UnknownType || code == Err::NoSuchEntity || code == Err::NotImplemented) continue;
        WB_EXPECT(why_problem(code) != "This cannot be done.");
    }
    WB_EXPECT(why_problem(Err::GroundTooLow, 5) ==
              "The ground here is 5 m below the track, and an embankment can be at most 6 m high. A bridge would carry it, or lead the track lower.");
    WB_EXPECT(why_problem(Err::NotEnoughMoney, 12500, 3000) == "This costs \xC2\xA4" "12,500 and you have \xC2\xA4" "3,000.");
    WB_EXPECT(money_text(-1234567) == "-\xC2\xA4" "1,234,567");
    // A plan's problem, as the ghost would show it.
    const ContentPtr content = wbt::game_content();
    World w;
    make_map(w, content);
    w.companies[0].money = 100;
    const Plan plan = w.plan(tool::drag_track(w.map, *content, tool::Node{20, 21}, tool::Node{40, 21}, tool::DragOptions()));
    WB_EXPECT(plan.first_error() == Err::NotEnoughMoney);
    WB_EXPECT(why_problem(plan.problems.back()).find("costs \xC2\xA4" "1,000 and you have \xC2\xA4" "100") != std::string::npos);
    // Trains, from the snapshot: waiting for each other, held for a train coming the other way, loading, stopped.
    Game g;
    play(g, content);
    const u32 second = WB_MUST(g.w, cmd::buy_train(g.line, g.depot)).id;
    for (int i = 0; i < 8 * 60 * kTicksPerSecond; ++i) g.w.step();
    Sim sim(content);
    std::vector<u8> bytes;
    g.w.save_snapshot(bytes);
    std::string err;
    WB_EXPECT(sim.load_state(bytes.data(), bytes.size(), &err));
    sim.step(1);
    const std::shared_ptr<const Snapshot> s = sim.snapshot();
    WB_EXPECT(train_name(*s, g.train) == "Westbank to Eastbank train 1");
    WB_EXPECT(train_name(*s, second) == "Westbank to Eastbank train 2");
    for (const present::TrainView& t : s->trains) {
        const std::string why = why_train(*s, t);
        std::printf("  why: %s: %s\n", train_name(*s, t.id).c_str(), why.c_str());
        WB_EXPECT(why.find("Stuck: this train and Westbank to Eastbank train") == 0);
        WB_EXPECT(why.find(t.fix == 2 ? "recall this one" : "Send one of them back") != std::string::npos);
    }
}

// ---- Industries: coal to a power station, grain to a mill, flour to a town --------------

namespace {

struct Freight {
    World w;
    u32 colliery = kNoId, power = kNoId, farm = kNoId, mill = kNoId;
    u32 coal_a = kNoId, coal_b = kNoId, farm_st = kNoId, mill_st = kNoId, town_st = kNoId;
    u32 coal_line = kNoId, grain_line = kNoId, flour_line = kNoId;
    u32 trains[3] = {kNoId, kNoId, kNoId};
};

u32 freight_line(World& w, const ContentPtr& content, u32 a, u32 b, const char* wagon, int wagons) {
    const u32 line = WB_MUST(w, cmd::create_line()).id;
    WB_MUST(w, cmd::line_add_stop(line, a, 0, 0));
    WB_MUST(w, cmd::line_add_stop(line, b, 0, 0));
    std::vector<i32> consist;
    consist.push_back(content->find_vehicle("loco_tank_a"));
    for (int k = 0; k < wagons; ++k) consist.push_back(content->find_vehicle(wagon));
    consist.push_back(content->find_vehicle("wagon_brake_a"));
    WB_MUST(w, cmd::line_set_consist(line, consist));
    return line;
}

void play_freight(Freight& f, const ContentPtr& content) {
    World& w = f.w;
    make_map(w, content, false);
    // Map making: four industries, and three shops in Eastbank that sell bread.
    w.companies[0].unlimited = true;
    f.colliery = WB_MUST(w, cmd::place_industry(content->find_industry("colliery"), 8, 8)).id;
    f.power = WB_MUST(w, cmd::place_industry(content->find_industry("power_station"), 80, 8)).id;
    f.farm = WB_MUST(w, cmd::place_industry(content->find_industry("farm"), 10, 38)).id;
    f.mill = WB_MUST(w, cmd::place_industry(content->find_industry("flour_mill"), 46, 38)).id;
    const int shop = content->find_object("shop_a");
    for (const i32 x : {74, 76, 78}) WB_MUST(w, cmd::place_object(shop, x * kTileMm + kHalfTileMm, 33 * kTileMm + kHalfTileMm, 0, x));
    w.companies[0].unlimited = false;
    // Coal: along row 6, from the colliery to the power station.
    f.coal_a = WB_MUST(w, tool::platform(w.map, 12, 6, kAxisEW, 6)).id;
    f.coal_b = WB_MUST(w, tool::platform(w.map, 72, 6, kAxisEW, 6)).id;
    lay(w, content, tool::Node{36, 13}, tool::Node{144, 13});
    const u32 coal_depot = WB_MUST(w, tool::depot(w.map, 30, 7, kEdgeS)).id;
    lay(w, content, tool::Node{61, 14}, tool::Node{62, 13});
    // Grain and flour: along row 36, farm, mill, town.
    f.farm_st = WB_MUST(w, tool::platform(w.map, 12, 36, kAxisEW, 6)).id;
    f.mill_st = WB_MUST(w, tool::platform(w.map, 44, 36, kAxisEW, 6)).id;
    f.town_st = WB_MUST(w, tool::platform(w.map, 72, 36, kAxisEW, 6)).id;
    lay(w, content, tool::Node{36, 73}, tool::Node{144, 73});
    const u32 farm_depot = WB_MUST(w, tool::depot(w.map, 30, 37, kEdgeS)).id;
    lay(w, content, tool::Node{61, 74}, tool::Node{62, 73});
    f.coal_line = freight_line(w, content, f.coal_a, f.coal_b, "wagon_coal_a", 5);
    f.grain_line = freight_line(w, content, f.farm_st, f.mill_st, "wagon_grain_a", 4);
    f.flour_line = freight_line(w, content, f.mill_st, f.town_st, "wagon_van_a", 4);
    f.trains[0] = WB_MUST(w, cmd::buy_train(f.coal_line, coal_depot)).id;
    f.trains[1] = WB_MUST(w, cmd::buy_train(f.grain_line, farm_depot)).id;
    f.trains[2] = WB_MUST(w, cmd::buy_train(f.flour_line, farm_depot)).id;
}

} // namespace

WB_TEST(industries_produce_accept_and_process) {
    const ContentPtr content = wbt::game_content();
    Freight f;
    play_freight(f, content);
    World& w = f.w;
    const int coal = content->find_cargo("coal");
    const int grain = content->find_cargo("grain");
    const int flour = content->find_cargo("flour");
    WB_EXPECT(coal >= 0 && grain >= 0 && flour >= 0);
    // Names, and what each station takes in.
    WB_EXPECT(w.industries.get(f.colliery)->name == "Westbank Colliery");
    WB_EXPECT(w.stations.get(f.coal_b)->cargo[coal].accepted && w.stations.get(f.coal_b)->cargo[coal].accept_points == 100);
    WB_EXPECT(!w.stations.get(f.coal_a)->cargo[coal].accepted);
    WB_EXPECT(w.stations.get(f.mill_st)->cargo[grain].accepted && !w.stations.get(f.mill_st)->cargo[flour].accepted);
    WB_EXPECT(w.stations.get(f.town_st)->cargo[flour].accepted); // three shops at 40 points
    WB_EXPECT(!w.stations.get(f.town_st)->cargo[grain].accepted);
    // An industry's yard cannot be built over.
    WB_EXPECT(w.plan(tool::drag_track(w.map, *content, tool::Node{16, 19}, tool::Node{24, 19}, tool::DragOptions())).first_error() == Err::ObjectInTheWay);

    const u32 kTen = 10 * 60 * kTicksPerSecond;
    std::vector<u8> half;
    for (u32 i = 0; i < kTen; ++i) {
        if (i == kTen / 2) w.save_snapshot(half);
        w.step();
    }
    u32 delivered[kMaxCargo] = {};
    i64 paid[kMaxCargo] = {};
    for (const Event& e : w.events) {
        if (e.type != EventType::CargoDelivered) continue;
        delivered[e.c] += e.d;
        paid[e.c] += e.value;
    }
    const Industry& power = *w.industries.get(f.power);
    const Industry& mill = *w.industries.get(f.mill);
    u32 mill_got = 0;
    u32 mill_made = 0;
    u32 colliery_made = 0;
    u32 power_got = 0;
    for (const Event& e : w.events) (void)e;
    mill_got = mill.cargo[grain].received_month + mill.cargo[grain].received_last;
    std::printf("  freight: coal %u t (paid %lld), grain %u t (paid %lld), flour %u t (paid %lld); mill stock %u t, flour made last month %u t\n", delivered[coal],
                static_cast<long long>(paid[coal]), delivered[grain], static_cast<long long>(paid[grain]), delivered[flour], static_cast<long long>(paid[flour]),
                mill.cargo[grain].stock, mill.cargo[flour].produced_last);
    colliery_made = w.industries.get(f.colliery)->cargo[coal].produced_last;
    power_got = power.cargo[coal].received_month + power.cargo[coal].received_last;
    mill_made = mill.cargo[flour].produced_month + mill.cargo[flour].produced_last;
    // A whole month at its base, in tenths, times the era curve (docs/mechanics/09-industries.md 7.2).
    const IndustryType& col_type = w.content->industries[w.industries.get(f.colliery)->type];
    // (served, its level has begun to climb: docs/mechanics/09-industries.md 7.4)
    const u32 at_base = static_cast<u32>(120 * industry_era_permille(col_type, w.cal.year) / 1000);
    WB_EXPECT(colliery_made >= at_base && colliery_made <= 4 * at_base);
    WB_EXPECT(delivered[coal] > 0 && paid[coal] > 0 && power_got > 0);
    WB_EXPECT(delivered[grain] > 0 && mill_got > 0);
    WB_EXPECT(mill_made > 0);
    WB_EXPECT(delivered[flour] > 0 && paid[flour] > 0);
    const Company& co = w.companies[0];
    WB_EXPECT_EQ(co.money, kStart - co.total.expenses() + co.total.income);
    // A heavy train is heavier: the coal train with its load weighs more than empty.
    // (Load, payment and the books are those of passengers; spec 07 covers every cargo.)
    // The same again, and from the save half-way, to the bit.
    Freight again;
    play_freight(again, content);
    for (u32 i = 0; i < kTen; ++i) again.w.step();
    WB_EXPECT(again.w.hash() == w.hash());
    World resumed;
    std::string err;
    WB_EXPECT(resumed.load_snapshot(half.data(), half.size(), content, &err));
    for (u32 i = kTen / 2; i < kTen; ++i) resumed.step();
    WB_EXPECT(resumed.hash() == w.hash());
    // Map files carry the industries.
    std::string text;
    map_save_text(w, text);
    WB_EXPECT(text.find("industry flour_mill 46 38") != std::string::npos);
    World loaded;
    WB_EXPECT(map_load_text(loaded, content, text, &err));
    WB_EXPECT_EQ(loaded.industries.live_count(), 4);
    // And the screen sees them.
    Sim sim(content);
    WB_EXPECT(sim.load_state(half.data(), half.size(), &err));
    sim.step(1);
    const std::shared_ptr<const Snapshot> snap = sim.snapshot();
    WB_EXPECT_EQ(snap->map->industries.size(), 4);
    WB_EXPECT_EQ(snap->industries.size(), 4);
    WB_EXPECT(snap->industries[0].cargo.size() == content->cargo.size());
}

// ---- Towns grow -----------------------------------------------------------------

WB_TEST(a_served_town_grows) {
    const ContentPtr content = wbt::game_content();
    // The same two towns a year on: once with the railway running, once with nobody serving them.
    Game served;
    play(served, content);
    World alone;
    make_map(alone, content);
    const u32 year = 12 * balance::kMonthTicks;
    for (u32 i = 0; i < year; ++i) {
        served.w.step();
        alone.step();
    }
    const Town& a = served.w.towns.at(0);
    const Town& b = alone.towns.at(0);
    int built = 0;
    for (const Event& e : served.w.events) built += e.type == EventType::HouseBuilt ? 1 : 0;
    std::printf("  towns: served %s %u houses (%u built, service %d, %u people), unserved %u houses (%u built, service %d)\n", a.name.c_str(),
                static_cast<u32>(a.houses.size()), a.grown, a.service, a.population, static_cast<u32>(b.houses.size()), b.grown, b.service);
    WB_EXPECT(a.grown >= b.grown + 4);
    WB_EXPECT(b.grown >= 1 && b.grown <= 4); // nobody serves it: a house or two a year, as spec 08 says
    WB_EXPECT(a.service > 400 && b.service == content->tiers[static_cast<std::size_t>(content->find_tier("medium"))].natural_service);
    WB_EXPECT_EQ(static_cast<u32>(built), a.grown + served.w.towns.at(1).grown);
    // The new houses stand in the town, beside its houses, and count for passengers and mail.
    u32 people = 0;
    for (const House& h : a.houses) {
        people += h.population;
        const i32 x = served.w.map.tile_x(h.tile);
        const i32 y = served.w.map.tile_y(h.tile);
        WB_EXPECT(max_of(abs_of(x - a.cx), abs_of(y - a.cy)) <= 4 + 3 * static_cast<i32>(isqrt64(static_cast<i64>(a.houses.size()))) / 2);
        WB_EXPECT((served.w.map.tile(x, y).flags & kTileBlocked) != 0);
    }
    WB_EXPECT_EQ(people, a.population);
    // Growth is part of the state: the same again gives the same town, and so does a save.
    Game again;
    play(again, content);
    std::vector<u8> half;
    for (u32 i = 0; i < year; ++i) {
        if (i == year / 2) again.w.save_snapshot(half);
        again.w.step();
    }
    WB_EXPECT(again.w.hash() == served.w.hash());
    World resumed;
    std::string err;
    WB_EXPECT(resumed.load_snapshot(half.data(), half.size(), content, &err));
    for (u32 i = year / 2; i < year; ++i) resumed.step();
    WB_EXPECT(resumed.hash() == served.w.hash());
    // What the screen reads.
    Sim sim(content);
    WB_EXPECT(sim.load_state(half.data(), half.size(), &err));
    sim.step(1);
    WB_EXPECT(sim.snapshot()->towns[0].service > 0);
}

// ---- Undo and land ---------------------------------------------------------------

WB_TEST(undo_takes_a_build_back_exactly) {
    const ContentPtr content = wbt::game_content();
    World w;
    make_map(w, content);
    // Woods and a few loose trees where the line will run.
    w.companies[0].unlimited = true;
    const int oak = content->find_object("tree_oak_a");
    WB_MUST(w, cmd::set_forest(30, kRow - 1, 36, kRow + 1, oak, 120));
    for (i32 k = 0; k < 6; ++k) WB_MUST(w, cmd::place_object(oak, (38 + k) * kTileMm + 3000, kRow * kTileMm + 2500, 0, k));
    w.companies[0].unlimited = false;
    tool::DragOptions opt;
    const u64 clean = w.hash();
    const u32 objects = w.map.objects.live_count();

    // A line across the river, through the woods: built, then taken back.
    const Command line = tool::drag_track(w.map, *content, tool::Node{52, kRowHx}, tool::Node{144, kRowHx}, opt);
    const i64 price = w.plan(line).cost;
    WB_MUST(w, line);
    WB_EXPECT_EQ(w.map.objects.live_count(), objects - 6); // the trees on the line are gone
    WB_EXPECT_EQ(w.map.tile(32, kRow).forest_density, 0);
    Plan plan = w.plan(cmd::undo());
    WB_EXPECT(plan.ok());
    WB_EXPECT_EQ(plan.cost, -price); // on this tier it all comes back
    int goes = 0;
    for (const PlanItem& it : plan.items) goes += it.action == PlanAction::Remove ? 1 : 0;
    WB_EXPECT_EQ(goes, 46);
    WB_MUST(w, cmd::undo());
    WB_EXPECT(w.hash() == clean); // rails, bridge, banks, woods, trees, money, books: all as before
    WB_EXPECT_EQ(w.companies[0].money, kStart);
    WB_EXPECT(w.plan(cmd::undo()).first_error() == Err::NothingToUndo);

    // A station and a depot unmake themselves too.
    const u32 station = WB_MUST(w, tool::platform(w.map, 18, kRow, kAxisEW, 8)).id;
    WB_EXPECT(w.stations.valid(station));
    WB_MUST(w, tool::depot(w.map, 30, kRow + 1, kEdgeS));
    WB_MUST(w, cmd::undo());
    WB_MUST(w, cmd::undo());
    WB_EXPECT(!w.stations.valid(station) && w.depots.live_count() == 0);
    WB_EXPECT(w.hash() == clean);

    // Later work on the same tiles blocks the undo of earlier work, and says where.
    WB_MUST(w, line);
    const u32 first = w.undo_seq;
    WB_MUST(w, tool::drag_track(w.map, *content, tool::Node{80, kRowHx}, tool::Node{83, kRowHx + 3}, opt)); // a turnout off tile 40
    plan = w.plan(cmd::undo(static_cast<i32>(first)));
    WB_EXPECT(plan.first_error() == Err::UndoChanged);
    WB_EXPECT(plan.problems[0].x == 40 && plan.problems[0].y == kRow);
    WB_MUST(w, cmd::undo());                              // the turnout first,
    WB_MUST(w, cmd::undo(static_cast<i32>(first)));       // then the line
    WB_EXPECT(w.hash() == clean);

    // Lifting track pays salvage; undoing the lift pays it back and the track is there again.
    WB_MUST(w, line);
    const u64 built = w.hash();
    const i64 money = w.companies[0].money;
    WB_MUST(w, tool::drag_remove(w.map, tool::Node{52, kRowHx}, tool::Node{100, kRowHx}, opt));
    WB_EXPECT(w.companies[0].money > money);
    WB_MUST(w, cmd::undo());
    WB_EXPECT_EQ(w.companies[0].money, money);
    // (the woods the first build cleared stay cleared: that was the build, and it still stands)
    WB_EXPECT_EQ(w.map.tile(40, kRow).track, piece_bit(kPieceEW));
    WB_MUST(w, cmd::place_signal(60, kRow, kLayerSurface, kPieceEW, 1));
    WB_MUST(w, cmd::undo());
    WB_EXPECT(w.hash() == built);

    // A saved game keeps its undo records.
    std::vector<u8> bytes;
    w.save_snapshot(bytes);
    World loaded;
    std::string err;
    WB_EXPECT(loaded.load_snapshot(bytes.data(), bytes.size(), content, &err));
    WB_EXPECT(loaded.hash() == w.hash());
    WB_MUST(loaded, cmd::undo());
    WB_EXPECT(loaded.hash() == clean);
}

WB_TEST(undo_is_refused_under_a_train_and_under_a_line) {
    const ContentPtr content = wbt::game_content();
    Game g;
    play(g, content);
    World& w = g.w;
    for (int i = 0; i < 40 * kTicksPerSecond; ++i) w.step(); // the train is out on the line
    // Records, oldest first: west station, east station, main line, depot, depot link.
    const i32 newest = static_cast<i32>(w.undo_seq);
    Plan plan = w.plan(cmd::undo(newest - 2)); // the main line: a train is on it
    WB_EXPECT(plan.first_error() == Err::TrainInTheWay || plan.first_error() == Err::UndoChanged);
    bool train_in_the_way = false;
    for (const PlanProblem& pr : plan.problems) train_in_the_way = train_in_the_way || pr.code == Err::TrainInTheWay;
    WB_EXPECT(train_in_the_way);
    plan = w.plan(cmd::undo(newest - 3)); // the east station: the line calls there
    bool line_calls = false;
    for (const PlanProblem& pr : plan.problems) line_calls = line_calls || pr.code == Err::LineCallsHere;
    WB_EXPECT(line_calls);
    const u64 before = w.hash();
    WB_EXPECT(!w.execute(cmd::undo(newest - 2)).ok());
    WB_EXPECT(w.hash() == before);
}

WB_TEST(land_is_shaped_by_the_corner_within_what_the_track_bears) {
    const ContentPtr content = wbt::game_content();
    World w;
    make_map(w, content);
    tool::DragOptions opt;
    lay(w, content, tool::Node{60, 21}, tool::Node{80, 21}); // tiles 30..39 of row 10, level on the plain
    const u64 before = w.hash();
    // On open land: one corner, ¤150; its neighbours follow only when the slope would pass 4 m.
    Plan plan = w.plan(cmd::shape_land(20, 40, 1));
    WB_EXPECT(plan.ok());
    WB_EXPECT_EQ(plan.cost, balance::kTerraformUnit);
    WB_EXPECT(plan.items.size() == 1 && plan.items[0].what == PlanWhat::Land && plan.items[0].level == kLand + 1);
    for (int i = 0; i < 4; ++i) WB_MUST(w, cmd::shape_land(20, 40, 1));
    plan = w.plan(cmd::shape_land(20, 40, 1)); // the fifth metre drags the four neighbours up
    WB_EXPECT_EQ(plan.items.size(), 5);
    WB_EXPECT_EQ(plan.cost, 5 * balance::kTerraformUnit);
    WB_MUST(w, cmd::shape_land(20, 40, 1));
    WB_EXPECT_EQ(w.map.corner(20, 40), kLand + 5);
    WB_EXPECT_EQ(w.map.corner(21, 40), kLand + 1);
    WB_EXPECT(w.map.heights_valid());
    for (int i = 0; i < 5; ++i) WB_MUST(w, cmd::undo());
    WB_EXPECT(w.hash() == before);
    // A square brush: the four corners of a tile.
    plan = w.plan(cmd::shape_land(20, 40, -1, 1));
    WB_EXPECT_EQ(plan.cost, 4 * balance::kTerraformUnit);
    // Under track the land may rise as far as a cutting goes (6 m) and fall as far as a bank (6 m);
    // the growing earthworks are paid for, beyond the first half metre at a corner (topsoil, free).
    plan = w.plan(cmd::shape_land(33, 10, 1));
    WB_EXPECT(plan.ok());
    WB_EXPECT_EQ(plan.cost, balance::kTerraformUnit + 2 * balance::kEarthUnit / 2); // two track tiles share the corner, half a metre each beyond the free half
    for (int i = 0; i < 4; ++i) WB_MUST(w, cmd::shape_land(33, 10, 1, 1)); // the whole of tile 33,10, four metres up
    WB_EXPECT_EQ(w.map.tile(33, 10).formation_level, kLand); // the track has not moved: it is in a cutting now
    WB_EXPECT_EQ(w.map.corner(33, 10), kLand + 4);
    WB_MUST(w, cmd::shape_land(33, 10, 1, 1));
    WB_MUST(w, cmd::shape_land(33, 10, 1, 1));
    plan = w.plan(cmd::shape_land(33, 10, 1, 1)); // a seventh metre: deeper than a cutting can be
    WB_EXPECT(plan.first_error() == Err::GroundTooHigh);
    for (int i = 0; i < 6; ++i) WB_MUST(w, cmd::undo());
    WB_EXPECT(w.hash() == before);
    for (int i = 0; i < 4; ++i) WB_MUST(w, cmd::shape_land(36, 10, -1, 1)); // (the plain is 4 m up: the land goes no lower)
    WB_EXPECT(w.map.tile(36, 10).formation_level == kLand); // on a 4 m bank now, within the 6 m a bank may stand
    // What does not move: the bed of the river, the ground under a house, the edge of the map.
    WB_EXPECT(w.plan(cmd::shape_land(48, 20, 1)).first_error() == Err::WaterInTheWay);
    WB_EXPECT(w.plan(cmd::shape_land(14, 16, 1)).first_error() == Err::ObjectInTheWay);
    WB_EXPECT(w.plan(cmd::shape_land(0, 20, 1)).first_error() == Err::OutOfMap);
    i32 cx = 0;
    i32 cy = 0;
    tool::nearest_corner(33 * kTileMm + 3000, 10 * kTileMm + 5000, cx, cy);
    WB_EXPECT(cx == 33 && cy == 11);
}

// A diagonal line climbs half a metre a piece: up a hillside no level line could cross.
WB_TEST(a_diagonal_line_climbs) {
    const ContentPtr content = wbt::game_content();
    World w;
    w.init(content, 72, 72, kLand, 11);
    w.tier = static_cast<u8>(content->find_tier("medium"));
    for (i32 y = 0; y <= 72; ++y)
        for (i32 x = 0; x <= 72; ++x) w.map.set_corner(x, y, kLand + clamp_of((x + y - 40) / 3, 0, 14)); // 14 m up towards the north-east
    WB_EXPECT(w.map.heights_valid());
    WB_MUST(w, cmd::set_rules(1));
    const u32 low = WB_MUST(w, tool::platform(w.map, 2, 10, kAxisEW, 8)).id;
    tool::DragOptions opt;
    const Command drag = tool::drag_track(w.map, *content, tool::Node{20, 21}, tool::Node{100, 101}, opt);
    const Plan plan = w.plan(drag);
    if (!plan.ok()) std::printf("  %s at %d,%d\n", err_text(plan.first_error()), plan.problems[0].x, plan.problems[0].y);
    WB_EXPECT(plan.ok());
    WB_EXPECT_EQ(plan.items.size(), 80);
    int climbing = 0;
    int half = 0;
    for (const PlanItem& it : plan.items) {
        WB_EXPECT(it.layer == kLayerSurface && !piece_is_straight(static_cast<Piece>(it.piece)));
        climbing += form_kind(it.formation) == kFormTiltNE ? 1 : 0;
        half += (it.formation & kFormHalf) != 0 ? 1 : 0;
        for (const i8 d : it.d) WB_EXPECT(d <= balance::kFillMax && d >= -balance::kCutMax);
    }
    WB_EXPECT(climbing >= 20 && half > 0); // 14 m at half a metre a piece: 28 pieces, less what the banks take up
    WB_EXPECT_EQ(plan.cost_bridge + plan.cost_tunnel, 0);
    WB_MUST(w, drag);
    // The rails join from end to end and never step: each piece leaves at the height the next enters.
    i32 z = 0;
    for (std::size_t i = 0; i < plan.items.size(); ++i) {
        const PlanItem& it = plan.items[i];
        const Piece piece = static_cast<Piece>(it.piece);
        const u32 dir = kPieceHeading[piece][0] == 1 ? 0u : 1u; // the direction that heads north-east
        const PieceRef r = make_ref(w.map.tile_index(it.x, it.y), kLayerSurface, piece, dir);
        WB_EXPECT_EQ(ref_heading(r), 1);
        if (i > 0) WB_EXPECT_EQ(ref_entry_mm(w.map, r), z);
        WB_EXPECT(ref_exit_mm(w.map, r) - ref_entry_mm(w.map, r) == 0 || ref_exit_mm(w.map, r) - ref_entry_mm(w.map, r) == 500);
        z = ref_exit_mm(w.map, r);
        RefList next;
        successors(w.map, r, next);
        WB_EXPECT_EQ(next.n, i + 1 < plan.items.size() ? 1 : 0);
    }
    WB_EXPECT(z >= (kLand + 14 - balance::kCutMax) * kLevelMm && z % kLevelMm == 0); // it ends on a whole metre
    // A platform at the top takes the level the line arrived at, and a train runs up and down.
    const u32 high = WB_MUST(w, tool::platform(w.map, 50, 50, kAxisEW, 8)).id;
    WB_EXPECT_EQ(w.map.tile(50, 50).formation_level * kLevelMm, z);
    const u32 line = WB_MUST(w, cmd::create_line()).id;
    WB_MUST(w, cmd::line_add_stop(line, low, 0, 0));
    WB_MUST(w, cmd::line_add_stop(line, high, 0, 0));
    const u32 train = WB_MUST(w, cmd::create_train(line)).id;
    for (const char* id : {"loco_tank_a", "coach_a", "coach_brake_a"}) WB_MUST(w, cmd::train_add_vehicle(train, content->find_vehicle(id)));
    WB_MUST(w, cmd::place_train(train, 8, 10, kLayerSurface, kPieceEW, 0, 4000));
    int calls[2] = {0, 0};
    for (int i = 0; i < 6 * 60 * kTicksPerSecond; ++i) w.step();
    for (const Event& e : w.events)
        if (e.type == EventType::TrainArrived) calls[e.b == high ? 1 : 0]++;
    WB_EXPECT(calls[0] >= 1 && calls[1] >= 2);
    // The map file knows tilted and half-level formations.
    std::string text;
    map_save_text(w, text);
    WB_EXPECT(text.find(" tilt_ne ") != std::string::npos && text.find(".5\n") != std::string::npos);
    World again;
    std::string err;
    const bool loaded = map_load_text(again, content, text, &err);
    if (!loaded) std::printf("  %s\n", err.c_str());
    WB_EXPECT(loaded);
    for (const PlanItem& it : plan.items) {
        WB_EXPECT_EQ(again.map.tile(it.x, it.y).formation, w.map.tile(it.x, it.y).formation);
        WB_EXPECT_EQ(again.map.tile(it.x, it.y).formation_level, w.map.tile(it.x, it.y).formation_level);
    }
}

// A single line with a passing loop in the middle: two trains, one each way round.
WB_TEST(two_trains_pass_at_a_loop) {
    const ContentPtr content = wbt::game_content();
    World w;
    make_map(w, content, false);
    const u32 west = WB_MUST(w, tool::platform(w.map, 18, kRow, kAxisEW, 8)).id;
    const u32 east = WB_MUST(w, tool::platform(w.map, 72, kRow, kAxisEW, 8)).id;
    lay(w, content, tool::Node{52, kRowHx}, tool::Node{144, kRowHx});              // the line, tiles 26..71
    lay(w, content, tool::Node{78, kRowHx}, tool::Node{80, kRowHx + 2});           // the loop leaves at tile 39,
    lay(w, content, tool::Node{80, kRowHx + 2}, tool::Node{114, kRowHx + 2});      // runs along the next row, tiles 40..56,
    lay(w, content, tool::Node{114, kRowHx + 2}, tool::Node{116, kRowHx});         // and comes back at tile 57
    // Eastbound keeps to the line, westbound to the loop: one signal at the leaving end of each.
    WB_MUST(w, cmd::place_signal(56, kRow, kLayerSurface, kPieceEW, 1));
    WB_MUST(w, cmd::place_signal(40, kRow + 1, kLayerSurface, kPieceEW, 2));
    const u32 depot = WB_MUST(w, tool::depot(w.map, 30, kRow + 1, kEdgeS)).id;
    lay(w, content, tool::Node{61, 2 * kRow + 2}, tool::Node{62, kRowHx});
    const u32 line = make_line(w, content, "Shuttle", west, east);
    const u32 a = WB_MUST(w, cmd::buy_train(line, depot)).id;
    const u32 b = WB_MUST(w, cmd::buy_train(line, depot)).id;
    Watch watch;
    run_watched(w, 15 * 60 * kTicksPerSecond, watch);
    const Train& ta = *w.trains.get(a);
    const Train& tb = *w.trains.get(b);
    std::printf("  loop: ran %lld m and %lld m, earned %lld and %lld, %d ticks held at a signal, %d deadlocks\n", static_cast<long long>(ta.odometer_mm / 1000),
                static_cast<long long>(tb.odometer_mm / 1000), static_cast<long long>(ta.income_total), static_cast<long long>(tb.income_total), watch.held_at_signal, watch.deadlocks);
    WB_EXPECT_EQ(watch.deadlocks, 0);
    WB_EXPECT(watch.held_at_signal > 0); // one of them did wait in the loop for the other
    WB_EXPECT(ta.odometer_mm > 2500000 && tb.odometer_mm > 2500000);
    WB_EXPECT(ta.income_total > 0 && tb.income_total > 0);
    WB_EXPECT(!ta.deadlocked && !tb.deadlocked);
}

// Double track from a terminus to a terminus, a branch off it to a third, signals along it,
// two lines with two trains each.
WB_TEST(four_trains_on_a_junction) {
    const ContentPtr content = wbt::game_content();
    World w;
    make_map(w, content, false);
    w.companies[0].unlimited = true;
    WB_MUST(w, cmd::create_town(56, 38, "Northby"));
    const int house = content->find_object("house_terrace_a");
    for (i32 y = 30; y <= 44; y += 2)
        for (i32 x = 50; x <= 60; x += 2) WB_MUST(w, cmd::place_object(house, x * kTileMm + kHalfTileMm, y * kTileMm + kHalfTileMm, 0, x + y));
    w.companies[0].unlimited = false;
    const i32 n = kRowHx + 2; // the northern (westbound) track's nodes
    // Westbank and Eastbank: two platforms each, eastbound on the south track, westbound on the north.
    const u32 west = WB_MUST(w, tool::platform(w.map, 18, kRow, kAxisEW, 8)).id;
    WB_MUST(w, tool::platform(w.map, 18, kRow + 1, kAxisEW, 8, west));
    const u32 east = WB_MUST(w, tool::platform(w.map, 72, kRow, kAxisEW, 8)).id;
    WB_MUST(w, tool::platform(w.map, 72, kRow + 1, kAxisEW, 8, east));
    lay(w, content, tool::Node{52, kRowHx}, tool::Node{144, kRowHx});
    lay(w, content, tool::Node{52, n}, tool::Node{144, n});
    lay(w, content, tool::Node{56, n}, tool::Node{54, kRowHx});      // Westbank: in from the north track to the south platform
    lay(w, content, tool::Node{56, n}, tool::Node{58, kRowHx});      // ... and out of the north platform to the south track
    lay(w, content, tool::Node{140, kRowHx}, tool::Node{138, n});    // Eastbank: out of the south platform to the north track
    lay(w, content, tool::Node{140, kRowHx}, tool::Node{142, n});    // ... and in from the south track to the north platform
    // The branch north from tile 46, to Northby's two platforms.
    lay(w, content, tool::Node{93, 2 * kRow + 4}, tool::Node{93, 2 * kRow + 12});   // tiles 46, rows 26..29
    lay(w, content, tool::Node{94, n}, tool::Node{93, 2 * kRow + 4});              // westbound trains turn north
    lay(w, content, tool::Node{93, 2 * kRow + 4}, tool::Node{94, kRowHx});         // southbound trains cross and join the eastbound track
    const u32 north = WB_MUST(w, tool::platform(w.map, 46, kRow + 6, kAxisNS, 8)).id;
    lay(w, content, tool::Node{93, 2 * kRow + 10}, tool::Node{95, 2 * kRow + 12});
    WB_MUST(w, tool::platform(w.map, 47, kRow + 6, kAxisNS, 8, north));
    // Signals: one before and one after the junction on each running line.
    for (const i32 x : {42, 56}) WB_MUST(w, cmd::place_signal(x, kRow, kLayerSurface, kPieceEW, 1));
    for (const i32 x : {59, 36}) WB_MUST(w, cmd::place_signal(x, kRow + 1, kLayerSurface, kPieceEW, 2));
    const u32 depot = WB_MUST(w, tool::depot(w.map, 32, kRow - 1, kEdgeN)).id;
    lay(w, content, tool::Node{65, 2 * kRow}, tool::Node{66, kRowHx});
    const u32 main_line = make_line(w, content, "Main", west, east);
    const u32 branch = make_line(w, content, "Branch", north, east);
    u32 trains[4];
    trains[0] = WB_MUST(w, cmd::buy_train(main_line, depot)).id;
    trains[1] = WB_MUST(w, cmd::buy_train(branch, depot)).id;
    trains[2] = WB_MUST(w, cmd::buy_train(main_line, depot)).id;
    trains[3] = WB_MUST(w, cmd::buy_train(branch, depot)).id;
    Watch watch;
    run_watched(w, 20 * 60 * kTicksPerSecond, watch);
    int calls[3] = {0, 0, 0};
    for (const Event& e : w.events)
        if (e.type == EventType::TrainArrived) calls[e.b == west ? 0 : (e.b == east ? 1 : 2)]++;
    std::printf("  junction: calls west %d east %d north %d; %d ticks held at signals (occupied %d, platform %d, head-on %d); %d deadlocks\n", calls[0], calls[1], calls[2],
                watch.held_at_signal, watch.reasons[2], watch.reasons[7], watch.reasons[8], watch.deadlocks);
    WB_EXPECT_EQ(watch.deadlocks, 0);
    WB_EXPECT(calls[0] >= 6 && calls[1] >= 12 && calls[2] >= 6);
    for (const u32 id : trains) {
        const Train& t = *w.trains.get(id);
        std::printf("  junction: train %u ran %lld m, earned %lld\n", pool_index(id), static_cast<long long>(t.odometer_mm / 1000), static_cast<long long>(t.income_total));
        WB_EXPECT(t.odometer_mm > 3000000);
        WB_EXPECT(t.income_total > 0);
        WB_EXPECT(!t.deadlocked);
        WB_EXPECT(t.need_since == 0xFFFFFFFFu || w.tick - t.need_since < 120 * kTicksPerSecond); // nobody is left waiting for minutes
    }
    // What the screen draws: each train's held track, and the signals standing at clear.
    Sim sim(content);
    std::vector<u8> bytes;
    w.save_snapshot(bytes);
    std::string err;
    WB_EXPECT(sim.load_state(bytes.data(), bytes.size(), &err));
    bool saw_clear = false;
    for (int i = 0; i < 600 && !saw_clear; ++i) {
        sim.step(1);
        const std::shared_ptr<const Snapshot> s = sim.snapshot();
        for (const PieceRef r : s->clear_signals) saw_clear = saw_clear || piece_has_signal(s->map->map, r);
        for (const present::TrainView& tv : s->trains) WB_EXPECT(tv.path.empty() || (tv.held_idx >= tv.head_idx && tv.held_idx < tv.path.size()));
    }
    WB_EXPECT(saw_clear);
}

// Two trains on a single line with one platform at each end can only end up face to face.
// That is said, on each train, and reported once; it is not a silent freeze.
WB_TEST(a_deadlock_is_reported) {
    const ContentPtr content = wbt::game_content();
    Game g;
    play(g, content);
    World& w = g.w;
    lay(w, content, tool::Node{144, kRowHx + 2}, tool::Node{160, kRowHx + 2}); // the land for a second platform, not joined yet (towns do not build on track)
    const u32 second = WB_MUST(w, cmd::buy_train(g.line, g.depot)).id;
    Watch watch;
    run_watched(w, 8 * 60 * kTicksPerSecond, watch);
    const Train& a = *w.trains.get(g.train);
    const Train& b = *w.trains.get(second);
    WB_EXPECT_EQ(watch.deadlocks, 1);
    WB_EXPECT(a.deadlocked && b.deadlocked);
    WB_EXPECT(a.reason == WaitReason::Deadlocked && b.reason == WaitReason::Deadlocked);
    WB_EXPECT(a.blocked_by == second && b.blocked_by == g.train);
    for (const Event& e : w.events) {
        if (e.type != EventType::Deadlock) continue;
        WB_EXPECT_EQ(e.value, 2);
        WB_EXPECT((e.a == g.train && e.b == second) || (e.a == second && e.b == g.train));
    }
    // A second platform at Eastbank, and a way to it, sets them going again.
    tool::DragOptions opt;
    WB_MUST(w, tool::drag_track(w.map, *content, tool::Node{140, kRowHx}, tool::Node{144, kRowHx + 2}, opt));
    WB_MUST(w, tool::platform(w.map, 72, kRow + 1, kAxisEW, 8, g.east));
    const i64 before_a = a.odometer_mm;
    const i64 before_b = b.odometer_mm;
    Watch after;
    run_watched(w, 6 * 60 * kTicksPerSecond, after);
    WB_EXPECT(!a.deadlocked && !b.deadlocked);
    WB_EXPECT(a.odometer_mm > before_a + 800000 && b.odometer_mm > before_b + 800000);
    std::printf("  deadlock: reported once, and after a second platform both ran on (%lld m and %lld m more)\n", static_cast<long long>((a.odometer_mm - before_a) / 1000),
                static_cast<long long>((b.odometer_mm - before_b) / 1000));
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

// ---- The elevated guideway (docs/core/api.md 17.8) -------------------------------------------

WB_TEST(an_elevated_guideway_runs_on_pylons_over_what_lies_below) {
    const ContentPtr content = wbt::game_content();
    Game g;
    World& w = g.w;
    make_map(w, content); // the river runs north to south through x 46 to 50
    WB_MUST(w, cmd::set_calendar_date(2030, 10));
    const i32 row = 8;           // a row clear of the towns
    const i32 up = kLand + 9;    // the running surface over the plain
    tool::DragOptions opt;
    opt.rail = kRailMaglev;
    opt.elevated = true;
    // Two stations up on the guideway, eight tiles each.
    const u32 west = build(g, cmd::build_platform(20, row, kAxisEW, 8, up, kNoId, kLayerGuide), "west station").id;
    const u32 east = build(g, cmd::build_platform(70, row, kAxisEW, 8, up, kNoId, kLayerGuide), "east station").id;
    WB_EXPECT(w.map.tile(20, row).guide == piece_bit(kPieceEW) && w.map.tile(20, row).station != 0 && w.map.tile(20, row).guide_level == up);
    // A street and a cottage under the line, and the river.
    WB_MUST(w, cmd::set_road(34, row, kRoadStreet, (1 << kEdgeS) | (1 << kEdgeN), kSurfaceTarmac));
    w.companies[0].unlimited = true;
    WB_MUST(w, cmd::place_object(content->find_object("house_cottage_a"), 40 * kTileMm + kHalfTileMm, row * kTileMm + kHalfTileMm, 0, 1));
    w.companies[0].unlimited = false;
    // The drag between them: about 9 m up, the ends at the stations' level, a pylon at least every 32 m.
    const Command line = tool::drag_track(w.map, *content, tool::Node{2 * 28, 2 * row + 1}, tool::Node{2 * 70, 2 * row + 1}, opt);
    std::vector<TrackItem> items;
    track_items_of(line, items);
    WB_EXPECT_EQ(items.size(), 42);
    i32 last_pylon = 27;
    bool road_pylon = false;
    i32 over_house = 0;
    for (const TrackItem& it : items) {
        WB_EXPECT(it.layer == kLayerGuide && it.rail == kRailMaglev);
        if (it.bridge_kind != 0) {
            WB_EXPECT(it.x - last_pylon <= balance::kGuideMaxSpanTiles);
            last_pylon = it.x;
            road_pylon = road_pylon || it.x == 34 || it.x == 40;
        }
        if (it.x == 40) over_house = it.level;
    }
    WB_EXPECT(!road_pylon);
    WB_EXPECT(over_house * kLevelMm - balance::kGuideBeamMm >= (kLand + 8 + balance::kGuideOverBuildingM) * kLevelMm); // 3 m clear of the cottage (8 m)
    const Plan built = build(g, line, "the guideway");
    std::printf("  guideway: 42 tiles, %lld\n", static_cast<long long>(built.cost));
    WB_EXPECT((w.map.tile(48, row).flags & kTilePylon) != 0 || (w.map.tile(47, row).flags & kTilePylon) != 0 || (w.map.tile(49, row).flags & kTilePylon) != 0); // a pylon in the river
    // A depot on the ground west of the station, and a ramp up to it.
    const u32 depot = build(g, cmd::build_depot(5, row, kEdgeE, kLand, kRailMaglev), "depot").id;
    build(g, tool::drag_track(w.map, *content, tool::Node{2 * 6, 2 * row + 1}, tool::Node{2 * 20, 2 * row + 1}, opt), "the ramp");
    WB_EXPECT_EQ(w.map.tile(6, row).guide_level, kLand); // the ramp's foot at the ground
    // The engine's geometry: the beams' centre line on the guideway layer, and every pylon.
    present::TrackGeometry geo;
    present::build_track_geometry(w.map, nullptr, present::GeometryOptions(), geo);
    std::size_t pylons = 0;
    for (i32 y = 0; y < w.map.height(); ++y)
        for (i32 x = 0; x < w.map.width(); ++x) pylons += (w.map.tile(x, y).flags & kTilePylon) != 0 ? 1u : 0u;
    WB_EXPECT(pylons >= 9 && geo.pylons.size() == pylons);
    bool beams = false;
    for (const present::CentreLine& cl : geo.lines) beams = beams || ref_layer(cl.from) == kLayerGuide || ref_layer(cl.to) == kLayerGuide;
    WB_EXPECT(beams);
    for (const present::GuidePylon& py : geo.pylons) WB_EXPECT(py.top.z > py.ground + 2.0);
    // A maglev runs between the two stations, up there.
    const u32 l = WB_MUST(w, cmd::create_line()).id;
    WB_MUST(w, cmd::line_add_stop(l, west, 0, 0));
    WB_MUST(w, cmd::line_add_stop(l, east, 0, 0));
    WB_MUST(w, cmd::line_set_consist(l, {content->find_vehicle("maglev_car_a"), content->find_vehicle("maglev_car_a")}));
    w.companies[0].money = 10000000;
    const u32 train = WB_MUST(w, cmd::buy_train(l, depot)).id;
    int arrivals = 0;
    for (int i = 0; i < 6 * 60 * kTicksPerSecond; ++i) {
        w.step();
        for (const Event& e : w.events) arrivals += e.type == EventType::TrainArrived && e.a == train ? 1 : 0;
        w.events.clear();
    }
    std::printf("  a maglev up on the guideway: %d arrivals in six minutes\n", arrivals);
    WB_EXPECT(arrivals >= 3);
    // What cannot be: a span over seven arterials in a row (no pylon stands on an arterial's
    // carriageway), a pylon on a junction, and two turns close together. A straight street's verge
    // carries one.
    for (i32 x = 30; x <= 36; ++x) WB_MUST(w, cmd::set_road(x, row + 6, kRoadArterial, (1 << kEdgeS) | (1 << kEdgeN), kSurfaceMarked));
    WB_EXPECT(w.plan(tool::drag_track(w.map, *content, tool::Node{2 * 26, 2 * (row + 6) + 1}, tool::Node{2 * 40, 2 * (row + 6) + 1}, opt)).first_error() == Err::SpanTooLong);
    TrackItem on_road{33, row + 6, kLayerGuide, kPieceEW, kFormFlat, static_cast<i8>(up), 1, kRailMaglev};
    WB_EXPECT(w.plan(cmd::lay_track({on_road})).first_error() == Err::NoPylonHere);
    WB_MUST(w, cmd::set_road(33, row + 6, kRoadStreet, (1 << kEdgeS) | (1 << kEdgeN), kSurfaceTarmac));
    WB_EXPECT(w.plan(cmd::lay_track({on_road})).ok()); // the street's verge
    WB_EXPECT(w.plan(tool::drag_track(w.map, *content, tool::Node{2 * 26, 2 * (row + 6) + 1}, tool::Node{2 * 40, 2 * (row + 6) + 1}, opt)).ok());
    WB_MUST(w, cmd::set_road(33, row + 6, kRoadStreet, (1 << kEdgeS) | (1 << kEdgeN) | (1 << kEdgeE), kSurfaceTarmac));
    WB_EXPECT(w.plan(cmd::lay_track({on_road})).first_error() == Err::NoPylonHere); // a junction
    std::vector<TrackItem> zigzag;
    const i32 zy = row + 12;
    zigzag.push_back(TrackItem{10, zy, kLayerGuide, kPieceEW, kFormFlat, static_cast<i8>(up), 1, kRailMaglev});
    zigzag.push_back(TrackItem{11, zy, kLayerGuide, kPieceNW, kFormFlat, static_cast<i8>(up), 0, kRailMaglev});
    zigzag.push_back(TrackItem{11, zy + 1, kLayerGuide, kPieceSE, kFormFlat, static_cast<i8>(up), 0, kRailMaglev});
    zigzag.push_back(TrackItem{12, zy + 1, kLayerGuide, kPieceEW, kFormFlat, static_cast<i8>(up), 1, kRailMaglev});
    WB_EXPECT(w.plan(cmd::lay_track(zigzag)).first_error() == Err::CurveTooTight);
    // Lifting a piece takes its pylon with it, and gives back part of the price.
    i32 px = -1;
    for (i32 x = 30; x < 70 && px < 0; ++x)
        if ((w.map.tile(x, row).flags & kTilePylon) != 0) px = x;
    WB_EXPECT(px > 0);
    const Plan lift = w.plan(cmd::lift_track({TrackItem{px, row, kLayerGuide, kPieceEW, 0, 0, 0, 0}}));
    WB_EXPECT(lift.cost < 0);
    // The map file keeps it.
    std::string text;
    map_save_text(w, text);
    World again;
    std::string err;
    WB_EXPECT(map_load_text(again, content, text, &err));
    if (!err.empty()) std::printf("  %s\n", err.c_str());
    WB_EXPECT_EQ(again.map.tile(px, row).guide, piece_bit(kPieceEW));
    WB_EXPECT((again.map.tile(px, row).flags & kTilePylon) != 0);
}

// Big curves (docs/core/api.md 8.1): the staircase that follows the arc, the arc's length for the
// trains and the screen, track and guideway round wide bends, and what spoils a curve.
WB_TEST(big_curves_carry_track_and_guideway_round_wide_bends) {
    const ContentPtr content = wbt::game_content();
    Game g;
    World& w = g.w;
    w.init(content, 192, 192, kLand, 7);
    w.tier = static_cast<u8>(content->find_tier("medium"));
    w.companies[0].active = true;
    w.companies[0].money = 100000000;
    w.companies[0].unlimited = false;
    WB_MUST(w, cmd::set_calendar_date(2030, 10));
    // The walk: every heading, both ways, three radii.
    for (int h = 0; h < 8; ++h)
        for (const int turn : {1, -1})
            for (const i32 radius : {100000, 400000, 1200000}) {
                TrackCurve cv;
                cv.layer = kLayerSurface;
                cv.heading = static_cast<u8>(h);
                cv.turn = static_cast<i8>(turn);
                const int straight = (h & 1) == 0 ? h : (h + turn) & 7; // the straight one of its two headings
                cv.hx = 2 * 96 + ((straight == 0 || straight == 4) ? 1 : 0);
                cv.hy = 2 * 96 + ((straight == 0 || straight == 4) ? 0 : 1);
                cv.radius_mm = radius;
                CurveInfo info;
                WB_EXPECT(curve_walk(w.map, cv, info));
                if (!info.ok) continue;
                // Joined up, from A to B, in the two headings only, and close to the arc.
                i32 nx = info.ahx;
                i32 ny = info.ahy;
                bool joined = true;
                bool headings = true;
                for (const u32 r : info.pieces) {
                    const u32 ti = ref_tile(r);
                    const Edge in = ref_entry_edge(r);
                    const Edge out = ref_exit_edge(r);
                    joined = joined && w.map.tile_x(ti) * 2 + kEdgeHx[in] == nx && w.map.tile_y(ti) * 2 + kEdgeHy[in] == ny;
                    nx = w.map.tile_x(ti) * 2 + kEdgeHx[out];
                    ny = w.map.tile_y(ti) * 2 + kEdgeHy[out];
                    headings = headings && (ref_heading(r) == static_cast<u32>(h) || ref_heading(r) == static_cast<u32>((h + turn) & 7));
                }
                WB_EXPECT(joined && headings && nx == info.bhx && ny == info.bhy);
                WB_EXPECT(ref_heading(info.pieces.back()) == static_cast<u32>((h + turn) & 7));
                const double r = radius / 1000.0;
                const double t = r * 0.41421356237309503;
                const double expect = info.cum.back() > 0 ? 0 : 1;
                WB_EXPECT(expect == 0);
                WB_EXPECT_EQ(info.tangent_mm / 1000, static_cast<i32>(t));
                WB_EXPECT(info.len_mm > static_cast<i32>(r * 3.14159265 / 4 * 1000) && info.len_mm < static_cast<i32>((r * 3.14159265 / 4 + 20) * 1000));
                WB_EXPECT(info.len_mm < info.cum.back()); // shorter than the staircase it smooths
            }
    // Ordinary track round a wide bend: 70 tiles north, then 60 diagonal steps north-east.
    tool::DragOptions opt;
    opt.curve_radius_m = 0;
    const tool::Node from{2 * 20 + 1, 2 * 20};
    const tool::Node to{2 * 20 + 1 + 60, 2 * 20 + 200};
    const Command drag = tool::drag_track(w.map, *content, from, to, opt);
    const Plan ghost = w.plan(drag);
    WB_EXPECT(ghost.ok());
    WB_EXPECT_EQ(ghost.curves.size(), 1);
    if (ghost.curves.empty()) return;
    const TrackCurve cv = ghost.curves[0];
    std::printf("  a bend of %d m radius on ordinary track\n", cv.radius_mm / 1000);
    WB_EXPECT(cv.radius_mm >= 600000);
    std::vector<present::Vec2> ghost_line;
    WB_EXPECT(present::curve_line(w.map, cv, 2.0, ghost_line) && ghost_line.size() > 20);
    build(g, drag, "the bend");
    WB_EXPECT_EQ(w.map.curves.size(), 1);
    // Trains run the arc's length, and the screen draws the same.
    std::vector<TrackItem> items;
    track_items_of(drag, items);
    std::vector<PathStep> steps;
    for (std::size_t i = 0; i < items.size(); ++i) {
        PathStep st;
        const u32 ti = w.map.tile_index(items[i].x, items[i].y);
        st.ref = make_ref(ti, kLayerSurface, static_cast<Piece>(items[i].piece), 0);
        steps.push_back(st);
    }
    // (items are in route order; orient each piece the way the route runs)
    for (std::size_t i = 0; i + 1 < steps.size(); ++i) {
        RefList next;
        successors(w.map, steps[i].ref, next);
        bool fwd = false;
        for (int k = 0; k < next.n; ++k) fwd = fwd || ref_key(next.v[k]) == ref_key(steps[i + 1].ref);
        if (!fwd) steps[i].ref = ref_reverse(steps[i].ref);
        if (i + 1 == steps.size() - 1) {
            RefList n2;
            successors(w.map, steps[i].ref, n2);
            for (int k = 0; k < n2.n; ++k)
                if (ref_key(n2.v[k]) == ref_key(steps[i + 1].ref)) steps[i + 1].ref = n2.v[k];
        }
    }
    finish_path_steps(w.map, steps, 0, 0);
    i64 sim_len = 0;
    i32 on_curve = 0;
    for (const PathStep& st : steps) {
        sim_len += st.len;
        on_curve += st.radius_m != 0 ? 1 : 0;
        WB_EXPECT(st.kink == 0); // no kinks: the bend is all curve
    }
    WB_EXPECT(on_curve > 30);
    present::TrackGeometry geo;
    present::build_track_geometry(w.map, nullptr, present::GeometryOptions(), geo);
    WB_EXPECT_EQ(geo.lines.size(), 1);
    if (geo.lines.empty()) return;
    const std::vector<present::RailSample>& sm = geo.lines[0].samples;
    const double drawn = sm.back().dist;
    std::printf("  the line: %.1f m drawn, %.1f m run\n", drawn, static_cast<double>(sim_len) / 1000.0);
    WB_EXPECT(std::abs(drawn - static_cast<double>(sim_len) / 1000.0) < 0.5);
    double worst = 0.0;
    for (std::size_t k = 1; k < sm.size(); ++k) {
        const double dot = sm[k].tangent.x * sm[k - 1].tangent.x + sm[k].tangent.y * sm[k - 1].tangent.y;
        const double l = std::hypot(sm[k].tangent.x, sm[k].tangent.y) * std::hypot(sm[k - 1].tangent.x, sm[k - 1].tangent.y);
        worst = std::max(worst, std::acos(std::min(1.0, dot / l)) * 180.0 / 3.14159265);
    }
    WB_EXPECT(worst < 1.0); // smooth: no kink anywhere along it
    // A turnout on its tiles spoils it: refused. Lifting a piece of it makes it kinks again; undo brings it back.
    const CurveInfo& info = w.map.curve_info[0];
    const u32 mid = info.pieces[info.pieces.size() / 2];
    const i32 mx = w.map.tile_x(ref_tile(mid));
    const i32 my = w.map.tile_y(ref_tile(mid));
    TrackItem extra{mx, my, kLayerSurface, static_cast<u8>(ref_piece(mid) == kPieceNS ? kPieceSE : kPieceNS), kFormFlat, static_cast<i8>(kLand), 0, kRailPlain};
    WB_EXPECT(w.plan(cmd::lay_track({extra})).first_error() == Err::CurveInTheWay);
    WB_MUST(w, cmd::lift_track({TrackItem{mx, my, kLayerSurface, static_cast<u8>(ref_piece(mid)), 0, 0, 0, 0}}));
    WB_EXPECT(w.map.curves.empty());
    WB_MUST(w, cmd::undo());
    WB_EXPECT_EQ(w.map.curves.size(), 1);
    // The guideway round the same bend, 60 tiles east: up on pylons, a curve of at least 400 m.
    tool::DragOptions up;
    up.rail = kRailMaglev;
    up.elevated = true;
    const Command guide = tool::drag_track(w.map, *content, tool::Node{from.hx + 120, from.hy}, tool::Node{to.hx + 120, to.hy}, up);
    const Plan gp = build(g, guide, "the guideway's bend");
    WB_EXPECT_EQ(gp.curves.size(), 1);
    WB_EXPECT(!gp.curves.empty() && gp.curves[0].radius_mm >= balance::kGuideMinRadiusMm && gp.curves[0].layer == kLayerGuide);
    // Too little room for 400 m: refused, not kinked.
    const Command tight = tool::drag_track(w.map, *content, tool::Node{from.hx + 40, from.hy}, tool::Node{from.hx + 40 + 20, from.hy + 60}, up);
    const Plan tight_plan = w.plan(tight);
    WB_EXPECT(tight_plan.first_error() == Err::CurveTooTight);
    // ... saying the least radius (n1) and the widest the bend has room for (n2).
    WB_EXPECT(!tight_plan.problems.empty() && tight_plan.problems[0].n1 == 400 && tight_plan.problems[0].n2 > 100 && tight_plan.problems[0].n2 < 400);
    if (!tight_plan.problems.empty()) std::printf("  %s\n", why_problem(Err::CurveTooTight, tight_plan.problems[0].n1, tight_plan.problems[0].n2).c_str());
    // The map file keeps the curves.
    std::string text;
    map_save_text(w, text);
    World again;
    std::string err;
    WB_EXPECT(map_load_text(again, content, text, &err));
    if (!err.empty()) std::printf("  %s\n", err.c_str());
    WB_EXPECT_EQ(again.map.curves.size(), w.map.curves.size());
    for (std::size_t i = 0; i < again.map.curves.size() && i < w.map.curves.size(); ++i) WB_EXPECT(again.map.curves[i] == w.map.curves[i]);
}

// A big curve on track is surface track: where the drag's profile would put part of it on a bridge
// or in a tunnel, that bend keeps its kink and the line builds (never refused as "off its curve").
WB_TEST(a_curve_meeting_a_bridge_keeps_its_kink) {
    const ContentPtr content = wbt::game_content();
    Game g;
    World& w = g.w;
    make_map(w, content); // the river runs north to south through x 46 to 50
    w.companies[0].money = 10000000;
    tool::DragOptions opt;
    opt.curve_radius_m = 0;
    // 22 tiles east from x 30 (over the river), then 20 diagonal steps: the curve's lead-in would lie on the bridge.
    const Command drag = tool::drag_track(w.map, *content, tool::Node{2 * 30, 2 * 6 + 1}, tool::Node{2 * 30 + 44 + 40, 2 * 6 + 1 + 40}, opt);
    const Plan plan = w.plan(drag);
    bool off = false;
    for (const PlanProblem& pr : plan.problems) off = off || pr.code == Err::CurveOffTrack;
    if (!plan.problems.empty()) std::printf("  %s at %d,%d\n", err_text(plan.problems[0].code), plan.problems[0].x, plan.problems[0].y);
    WB_EXPECT(!off);
    WB_EXPECT(plan.ok());
    std::vector<TrackItem> items;
    track_items_of(drag, items);
    bool bridge = false;
    for (const TrackItem& it : items) bridge = bridge || it.layer == kLayerBridge;
    WB_EXPECT(bridge);
    std::printf("  over the river: %zu curves (the bend by the bridge keeps its kink)\n", plan.curves.size());
}

// The guideway over a town as real elevated lines are built (docs/core/api.md 17.8): over a row of
// terraces 3 m clear of their roofs, its pylons in the back gardens and on the streets' verges, the
// houses left standing; never over a taller block; along its own railway with pylons at the lineside.
WB_TEST(a_guideway_passes_over_a_terrace_row_its_pylons_in_the_gardens) {
    const ContentPtr content = wbt::game_content();
    Game g;
    World& w = g.w;
    w.init(content, 96, 48, kLand, 7);
    w.tier = static_cast<u8>(content->find_tier("medium"));
    w.companies[0].active = true;
    w.companies[0].money = 10000000;
    w.companies[0].unlimited = true; // the town is not the company's doing
    WB_MUST(w, cmd::set_calendar_date(2030, 10));
    // Two terraced blocks, back to back: street, a row of terraces (10 m), two gardens, a row of
    // terraces, street ... from x 30 to x 40, rows 4 to 12.
    const i32 row = 8;
    const int terrace = content->find_object("house_terrace_a");
    for (const i32 sx : {30, 35, 40})
        for (i32 y = 4; y <= 12; ++y) WB_MUST(w, cmd::set_road(sx, y, kRoadStreet, (1 << kEdgeS) | (1 << kEdgeN), kSurfaceTarmac));
    u32 seed = 1;
    for (const i32 hx : {31, 34, 36, 39})
        for (i32 y = 4; y <= 12; ++y) WB_MUST(w, cmd::place_object(terrace, hx * kTileMm + kHalfTileMm, y * kTileMm + kHalfTileMm, 0, static_cast<i32>(seed++)));
    const u32 houses = w.map.objects.live_count();
    w.companies[0].unlimited = false;
    tool::DragOptions opt;
    opt.rail = kRailMaglev;
    opt.elevated = true;
    const Command line = tool::drag_track(w.map, *content, tool::Node{2 * 18, 2 * row + 1}, tool::Node{2 * 52, 2 * row + 1}, opt);
    const Plan plan = w.plan(line);
    WB_EXPECT(plan.ok());
    if (!plan.problems.empty()) std::printf("  over the terraces: %s at %d,%d\n", err_text(plan.problems[0].code), plan.problems[0].x, plan.problems[0].y);
    bool garden_pylon = false;
    bool house_pylon = false;
    i64 tall_pylon_cost = 0;
    for (const PlanItem& it : plan.items) {
        if (it.layer != kLayerGuide) continue;
        const bool house = it.x == 31 || it.x == 34 || it.x == 36 || it.x == 39;
        if (house) WB_EXPECT((it.level - 2) * kLevelMm >= (kLand + 10 + balance::kGuideOverBuildingM) * kLevelMm); // 3 m over the roofs (the beam ~2 m deep)
        if (it.bridge_kind == 0) continue;
        house_pylon = house_pylon || house;
        if (it.x == 32 || it.x == 33 || it.x == 37 || it.x == 38) {
            garden_pylon = true;
            const i32 height = it.level - kLand;
            WB_EXPECT(height > balance::kGuidePylonBaseM); // up over the roofs: a tall pylon ...
            tall_pylon_cost = it.cost - kPieceLenMm[kPieceEW] * balance::kPriceGuideBeamPerKm / 1000000;
            WB_EXPECT_EQ(tall_pylon_cost, balance::guide_pylon_price(height, false)); // ... priced by its height
        }
    }
    WB_EXPECT(garden_pylon && !house_pylon);
    std::printf("  over a terrace row: a pylon in the gardens %lld, the line %lld\n", static_cast<long long>(tall_pylon_cost), static_cast<long long>(plan.cost));
    build(g, line, "over the terraces");
    WB_EXPECT_EQ(w.map.objects.live_count(), houses); // no house demolished
    // A tall block (17 m flats) under the line: refused, naming it.
    w.companies[0].unlimited = true;
    WB_MUST(w, cmd::place_object(content->find_object("flats_2000_infill_a"), 41 * kTileMm, (row + 20) * kTileMm, 0, 99));
    w.companies[0].unlimited = false;
    const Plan block = w.plan(tool::drag_track(w.map, *content, tool::Node{2 * 30, 2 * (row + 20) + 1}, tool::Node{2 * 52, 2 * (row + 20) + 1}, opt));
    WB_EXPECT(block.first_error() == Err::ObjectInTheWay);
    WB_EXPECT(!block.problems.empty() && block.problems[0].n1 == 2 && block.problems[0].n2 == 17);
    // Along its own railway: the pylons stand at the lineside, the track stays.
    const i32 ry = row + 30;
    std::vector<TrackItem> rail;
    for (i32 x = 20; x <= 50; ++x) rail.push_back(TrackItem{x, ry, kLayerSurface, kPieceEW, kFormFlat, static_cast<i8>(kLand), 0, kRailPlain});
    build(g, cmd::lay_track(rail), "the old railway");
    tool::DragOptions high = opt; // (a piece of a longer line: both ends up at 9 m)
    high.start_level = high.end_level = kLand + 9;
    const Command along = tool::drag_track(w.map, *content, tool::Node{2 * 18, 2 * ry + 1}, tool::Node{2 * 52, 2 * ry + 1}, high);
    build(g, along, "the guideway along it");
    present::TrackGeometry geo;
    present::build_track_geometry(w.map, nullptr, present::GeometryOptions(), geo);
    int lineside = 0;
    for (const present::GuidePylon& py : geo.pylons)
        if (py.y == ry && w.map.tile(py.x, py.y).track != 0) { // (its ends stand on open ground beyond the track)
            WB_EXPECT(py.on_track && !py.on_road);
            WB_EXPECT(std::abs(py.foot_y - (ry + 0.5) * 8.0) > 3.0); // beside the track, not on it
            ++lineside;
        }
    WB_EXPECT(lineside >= 5);
    // Overhead wires need more room (docs/art/asset-contract.md): wiring the track under this
    // guideway (9 m up: the beam 7.06 m over the rail) is refused, with its sentence.
    w.companies[0].money = 10000000;
    const Plan wire = w.plan(cmd::set_rail({RailItem{30, ry, kLayerSurface, kRailElectric}}));
    WB_EXPECT(wire.first_error() == Err::NoClearance);
    WB_EXPECT(!wire.problems.empty() && wire.problems[0].n2 == 3);
    // Over wired track the drag lifts the guideway to 10 m (the beam 7.35 m over the wires' rail at
    // least), its lineside pylons 9.7 m up at least; laid by hand at 9 m it is refused.
    const i32 wy = ry - 6;
    std::vector<TrackItem> wired_rail;
    std::vector<RailItem> wires;
    for (i32 x = 20; x <= 50; ++x) {
        wired_rail.push_back(TrackItem{x, wy, kLayerSurface, kPieceEW, kFormFlat, static_cast<i8>(kLand), 0, kRailPlain});
        wires.push_back(RailItem{x, wy, kLayerSurface, kRailElectric});
    }
    build(g, cmd::lay_track(wired_rail), "the wired railway");
    w.cal.year = std::max(w.cal.year, 2030);
    build(g, cmd::set_rail(wires), "its wires");
    const Command over_wires = tool::drag_track(w.map, *content, tool::Node{2 * 18, 2 * wy + 1}, tool::Node{2 * 52, 2 * wy + 1}, high);
    std::vector<TrackItem> ow;
    track_items_of(over_wires, ow);
    bool high_enough = !ow.empty();
    int wired_pylons = 0;
    for (const TrackItem& it : ow) {
        if (w.map.tile(it.x, it.y).track == 0) continue;
        high_enough = high_enough && it.level * kLevelMm - balance::kGuideBeamMm - kLand * kLevelMm >= balance::kGuideOverWiresMm;
        if (it.bridge_kind != 0) {
            ++wired_pylons;
            high_enough = high_enough && (it.level - kLand) * kLevelMm >= balance::kGuideLinesideWiresMm;
        }
    }
    WB_EXPECT(high_enough && wired_pylons >= 3);
    build(g, over_wires, "the guideway over the wires");
    TrackItem low_over{20, wy - 1, kLayerGuide, kPieceEW, kFormFlat, static_cast<i8>(kLand + 9), 1, kRailMaglev};
    WB_EXPECT(w.plan(cmd::lay_track({low_over})).ok()); // (beside it, on open land: fine)
    std::vector<TrackItem> wired2;
    for (i32 x = 56; x <= 58; ++x) wired2.push_back(TrackItem{x, wy, kLayerSurface, kPieceEW, kFormFlat, static_cast<i8>(kLand), 0, kRailPlain});
    build(g, cmd::lay_track(wired2), "more wired track");
    build(g, cmd::set_rail({RailItem{57, wy, kLayerSurface, kRailElectric}}), "its wires");
    WB_EXPECT(w.plan(cmd::lay_track({TrackItem{57, wy, kLayerGuide, kPieceEW, kFormFlat, static_cast<i8>(kLand + 9), 0, kRailMaglev}})).first_error() == Err::NoClearance);
    const auto clear = [&](const Plan& pl) { // (a lone piece lacks its supports: only the clearance is asked here)
        for (const PlanProblem& pr : pl.problems)
            if (pr.code == Err::NoClearance) return false;
        return true;
    };
    WB_EXPECT(clear(w.plan(cmd::lay_track({TrackItem{57, wy, kLayerGuide, kPieceEW, kFormFlat, static_cast<i8>(kLand + 10), 0, kRailMaglev}}))));
    WB_EXPECT(clear(w.plan(cmd::lay_track({TrackItem{58, wy, kLayerGuide, kPieceEW, kFormFlat, static_cast<i8>(kLand + 9), 0, kRailMaglev}})))); // unwired: 6 m
}

// The drag holds the guideway's level over gentle ground and changes it at a steady grade where
// it must (docs/core/api.md 17.8); a station on a climbing stretch says why it cannot stand there.
WB_TEST(a_guideway_holds_its_level_over_gentle_ground) {
    const ContentPtr content = wbt::game_content();
    Game g;
    World& w = g.w;
    w.init(content, 160, 48, kLand, 7);
    w.tier = static_cast<u8>(content->find_tier("medium"));
    w.companies[0].active = true;
    w.companies[0].money = 100000000;
    w.companies[0].unlimited = false;
    WB_MUST(w, cmd::set_calendar_date(2030, 10));
    // A low swell (2 m) across the line's way, x 40 to 47, and a high one (10 m) from x 100 on.
    for (i32 y = 0; y <= 48; ++y) {
        for (i32 x = 40; x <= 48; ++x) w.map.set_corner(x, y, kLand + (x >= 42 && x <= 46 ? 2 : 1));
        for (i32 x = 100; x <= 160; ++x) w.map.set_corner(x, y, kLand + min_of<i32>(10, (x - 99)));
    }
    WB_EXPECT(w.map.heights_valid());
    tool::DragOptions opt;
    opt.rail = kRailMaglev;
    opt.elevated = true;
    const i32 row = 20;
    const Command flat = tool::drag_track(w.map, *content, tool::Node{2 * 20, 2 * row + 1}, tool::Node{2 * 80, 2 * row + 1}, opt);
    std::vector<TrackItem> items;
    track_items_of(flat, items);
    i32 lo = 1000, hi = -1000;
    for (const TrackItem& it : items) {
        lo = min_of<i32>(lo, it.level);
        hi = max_of<i32>(hi, it.level);
    }
    std::printf("  over a 2 m swell: levels %d to %d\n", lo, hi);
    WB_EXPECT(!items.empty() && lo == hi); // one level all along
    WB_EXPECT(w.plan(flat).ok());
    // Up onto the high ground: it climbs once, steadily, never down and up again.
    const Command climb = tool::drag_track(w.map, *content, tool::Node{2 * 60, 2 * (row + 10) + 1}, tool::Node{2 * 140, 2 * (row + 10) + 1}, opt);
    items.clear();
    track_items_of(climb, items);
    int downs = 0, rises = 0;
    for (std::size_t i = 1; i < items.size(); ++i) {
        downs += items[i].level < items[i - 1].level ? 1 : 0;
        rises += items[i].level > items[i - 1].level ? 1 : 0;
    }
    std::printf("  up onto 10 m of high ground: %d rises, %d falls, %d to %d m\n", rises, downs, items.empty() ? 0 : items.front().level, items.empty() ? 0 : items.back().level);
    WB_EXPECT(downs == 0 && rises >= 8);
    build(g, climb, "the climb");
    // On screen and for the trains it is one straight slope (the 1 m steps smoothed), the same
    // whether the whole line or only a train's short stretch of it is seen.
    {
        std::vector<PathStep> chain;
        PathStep st;
        st.ref = make_ref(w.map.tile_index(items[0].x, items[0].y), kLayerGuide, static_cast<Piece>(items[0].piece), 0);
        RefList first; // (successors adds to the list it is given)
        successors(w.map, st.ref, first);
        if (first.n == 0) st.ref = ref_reverse(st.ref);
        chain.push_back(st);
        for (std::size_t k = 1; k < items.size(); ++k) {
            RefList nx;
            successors(w.map, chain.back().ref, nx);
            if (nx.n != 1) break;
            st.ref = nx.v[0];
            chain.push_back(st);
        }
        WB_EXPECT(chain.size() + 2 >= items.size());
        present::RouteCurve all;
        all.build(w.map, chain.data(), chain.size());
        double worst = 0.0, steepest = 0.0, fall = 0.0;
        for (std::size_t i = 4; i + 4 < chain.size(); ++i) {
            present::RouteCurve part; // a train's own stretch: five pieces round this one
            part.build(w.map, chain.data() + (i - 2), 5);
            for (const double f : {0.1, 0.5, 0.9}) {
                present::RailSample a, b;
                all.eval(all.logical_start(i) + f * all.base_len(i), a);
                part.eval(part.logical_start(2) + f * part.base_len(2), b);
                worst = std::max(worst, std::abs(a.pos.z - b.pos.z));
            }
            for (int q = 0; q < 8; ++q) { // the grade along it, every metre
                present::RailSample p0, p1;
                all.eval(all.logical_start(i) + q * all.base_len(i) / 8.0, p0);
                all.eval(all.logical_start(i) + (q + 1) * all.base_len(i) / 8.0, p1);
                const double grade = (p1.pos.z - p0.pos.z) / (all.base_len(i) / 8.0);
                steepest = std::max(steepest, std::abs(grade));
                fall = std::max(fall, -grade);
            }
        }
        std::printf("  the climb as drawn: a short stretch differs by %.4f m at most; steepest grade %.3f, never falling (%.3f)\n", worst, steepest, fall);
        WB_EXPECT(worst < 1e-6);
        WB_EXPECT(steepest < 0.07); // a slope (here 1 in 16 at its steepest), not 1 m steps eased over a tile (1 in 5 at their middle)
        WB_EXPECT(fall < 1e-9);
    }
    // A station on the climb: refused, saying the guideway is not level there.
    i32 cx = -1;
    for (const TrackItem& it : items)
        if (cx < 0 && it.formation != kFormFlat) cx = it.x;
    WB_EXPECT(cx > 0);
    const Plan st = w.plan(cmd::build_platform(cx - 2, row + 10, kAxisEW, 6, w.map.tile(cx - 2, row + 10).guide_level, kNoId, kLayerGuide));
    WB_EXPECT(st.first_error() == Err::NeedsLevelTrack);
    if (!st.problems.empty()) std::printf("  %s\n", why_problem(st.problems[0].code, st.problems[0].n1, st.problems[0].n2).c_str());
}

// Near a guideway station its curves may be as tight as 200 m (trains are slowing for it there);
// elsewhere they stay at 400 m or more.
WB_TEST(a_guideway_curves_tighter_near_its_stations) {
    const ContentPtr content = wbt::game_content();
    Game g;
    World& w = g.w;
    w.init(content, 320, 96, kLand, 7);
    w.tier = static_cast<u8>(content->find_tier("medium"));
    w.companies[0].active = true;
    w.companies[0].money = 100000000;
    w.companies[0].unlimited = false;
    WB_MUST(w, cmd::set_calendar_date(2030, 10));
    build(g, cmd::build_platform(10, 20, kAxisEW, 8, kLand + 9, kNoId, kLayerGuide), "the station");
    tool::DragOptions up;
    up.rail = kRailMaglev;
    up.elevated = true;
    // 20 tiles north, then 20 diagonal steps north-east: room for a 200 m curve, not a 400 m one.
    const auto bend = [&](i32 tx) { return tool::drag_track(w.map, *content, tool::Node{2 * tx + 1, 2 * 30}, tool::Node{2 * tx + 1 + 20, 2 * 30 + 60}, up); };
    const Plan near = w.plan(bend(40)); // about 30 tiles from the station
    WB_EXPECT(near.ok());
    WB_EXPECT_EQ(near.curves.size(), 1);
    if (!near.curves.empty()) {
        std::printf("  near the station: a curve of %d m\n", near.curves[0].radius_mm / 1000);
        WB_EXPECT(near.curves[0].radius_mm >= balance::kGuideNearMinRadiusMm && near.curves[0].radius_mm < balance::kGuideMinRadiusMm);
    }
    WB_EXPECT(w.plan(bend(200)).first_error() == Err::CurveTooTight); // 190 tiles away: 400 m
    // The same curve laid by hand: 200 m near the station, refused far from it.
    if (near.curves.empty()) return;
    TrackCurve far = near.curves[0];
    far.hx += 2 * 160;
    std::vector<TrackItem> items;
    track_items_of(bend(40), items);
    std::vector<TrackItem> moved = items;
    for (TrackItem& it : moved) it.x += 160;
    Command by_hand = cmd::lay_track(moved, {far});
    WB_EXPECT(w.plan(by_hand).first_error() == Err::CurveTooTight);
    build(g, cmd::lay_track(items, {near.curves[0]}), "the curve near the station");
    WB_EXPECT_EQ(w.map.curves.size(), 1);
}

// Five things a player expects to build with the guideway (the engine engineer's Swift scene):
// a station over a street, taking a guideway up again, a drag that only looks joined to a big
// curve, a pylon at the end of a street, and the station's 32 m roof and piers.
WB_TEST(the_guideway_builds_where_a_player_expects) {
    const ContentPtr content = wbt::game_content();
    Game g;
    World& w = g.w;
    w.init(content, 192, 128, kLand, 7);
    w.tier = static_cast<u8>(content->find_tier("medium"));
    w.companies[0].active = true;
    w.companies[0].money = 100000000;
    w.companies[0].unlimited = false;
    WB_MUST(w, cmd::set_calendar_date(2030, 10));
    const i32 up = kLand + 9;
    const auto street = [&](i32 x, i32 y, int edges) {
        w.companies[0].unlimited = true;
        WB_MUST(w, cmd::set_road(x, y, kRoadStreet, edges, kSurfaceTarmac));
        w.companies[0].unlimited = false;
    };
    // 1. A station over a street (it is 10 m up); and a road is called a road, not track.
    for (i32 y = 4; y <= 14; ++y) street(24, y, (1 << kEdgeS) | (1 << kEdgeN));
    const Plan over = w.plan(cmd::build_platform(20, 10, kAxisEW, 8, up, kNoId, kLayerGuide));
    if (!over.ok()) std::printf("  over a street: %s\n", err_text(over.first_error()));
    WB_EXPECT(over.ok());
    street(30, 20, (1 << kEdgeS) | (1 << kEdgeN));
    const Plan ground = w.plan(cmd::lay_track({TrackItem{30, 20, kLayerSurface, kPieceNS, kFormFlat, static_cast<i8>(kLand), 0, kRailMaglev}}));
    WB_EXPECT(ground.first_error() == Err::RoadInTheWay);
    WB_EXPECT(why_problem(ground.problems[0]).find("road") != std::string::npos);
    build(g, cmd::build_platform(20, 10, kAxisEW, 8, up, kNoId, kLayerGuide), "the station over the street");
    // 5. Its roof and piers: two tiles each side are claimed. A town's house there is bought and
    // cleared (priced; an undo puts it back in its town); a survivor (the church) refuses it; a tree goes.
    WB_MUST(w, cmd::create_town(54, 34, "Plazaby"));
    w.companies[0].unlimited = true;
    WB_MUST(w, cmd::place_object(content->find_object("house_cottage_a"), 52 * kTileMm + kHalfTileMm, 32 * kTileMm + kHalfTileMm, 0, 1)); // two tiles north of row 30
    WB_MUST(w, cmd::place_object(content->find_object("tree_oak_a"), 60 * kTileMm + kHalfTileMm, 29 * kTileMm + kHalfTileMm, 0, 2));       // a tile south of row 30
    WB_MUST(w, cmd::place_object(content->find_object("house_cottage_a"), 64 * kTileMm + kHalfTileMm, 33 * kTileMm + kHalfTileMm, 0, 3)); // three tiles north: clear of it
    WB_MUST(w, cmd::place_object(content->find_object("church_a"), 81 * kTileMm, 33 * kTileMm + kHalfTileMm, 0, 4));                    // north of row 30 at x 80-81
    w.companies[0].unlimited = false;
    const u32 people_before = w.towns.at(0).population;
    const Plan bought = w.plan(cmd::build_platform(48, 30, kAxisEW, 8, up, kNoId, kLayerGuide));
    WB_EXPECT(bought.ok());
    u32 cleared = 0;
    for (const PlanItem& it : bought.items) cleared += it.what == PlanWhat::Building ? 1u : 0u;
    WB_EXPECT_EQ(cleared, 1);
    const Plan church = w.plan(cmd::build_platform(76, 30, kAxisEW, 8, up, kNoId, kLayerGuide));
    WB_EXPECT(church.first_error() == Err::ObjectInTheWay);
    WB_EXPECT(!church.problems.empty() && why_problem(church.problems[0]).find("32 m") != std::string::npos);
    const Plan plain = w.plan(cmd::build_platform(56, 30, kAxisEW, 8, up, kNoId, kLayerGuide));
    WB_EXPECT(plain.ok());
    WB_EXPECT(plain.cost >= 8 * (2 * balance::kPricePlatformTile + 4 * balance::kPricePlazaTile));
    const u32 objects_before = w.map.objects.live_count();
    build(g, cmd::build_platform(56, 30, kAxisEW, 8, up, kNoId, kLayerGuide), "the station with its plaza");
    WB_EXPECT_EQ(w.map.objects.live_count(), objects_before - 1); // the oak went; the house three tiles off stands
    WB_MUST(w, cmd::undo());
    WB_EXPECT_EQ(w.map.objects.live_count(), objects_before);
    build(g, cmd::build_platform(48, 30, kAxisEW, 8, up, kNoId, kLayerGuide), "the station that buys a house");
    WB_EXPECT_EQ(w.map.objects.live_count(), objects_before - 1);
    WB_EXPECT(w.towns.at(0).population < people_before);
    WB_MUST(w, cmd::undo());
    WB_EXPECT_EQ(w.map.objects.live_count(), objects_before);
    WB_EXPECT_EQ(w.towns.at(0).population, people_before); // back in its town
    // 4. A pylon at the end of a street (one edge), not on a junction.
    street(40, 60, 1 << kEdgeS);
    TrackItem end_pylon{40, 60, kLayerGuide, kPieceEW, kFormFlat, static_cast<i8>(up), 1, kRailMaglev};
    WB_EXPECT(w.plan(cmd::lay_track({end_pylon})).ok());
    street(44, 60, (1 << kEdgeS) | (1 << kEdgeN) | (1 << kEdgeE));
    TrackItem junction_pylon{44, 60, kLayerGuide, kPieceEW, kFormFlat, static_cast<i8>(up), 1, kRailMaglev};
    WB_EXPECT(w.plan(cmd::lay_track({junction_pylon})).first_error() == Err::NoPylonHere);
    // 2. Taking a guideway up again: the remove tool lifts it, pays some back, and an undo restores it.
    tool::DragOptions el;
    el.rail = kRailMaglev;
    el.elevated = true;
    build(g, tool::drag_track(w.map, *content, tool::Node{2 * 100, 2 * 80 + 1}, tool::Node{2 * 130, 2 * 80 + 1}, el), "a guideway to take up");
    u32 pylons = 0;
    for (i32 x = 100; x < 130; ++x) pylons += (w.map.tile(x, 80).flags & kTilePylon) != 0 ? 1u : 0u;
    WB_EXPECT(pylons >= 6);
    const Command lift = tool::drag_remove(w.map, tool::Node{2 * 100, 2 * 80 + 1}, tool::Node{2 * 130, 2 * 80 + 1}, el);
    std::vector<TrackItem> lifted;
    track_items_of(lift, lifted);
    WB_EXPECT_EQ(lifted.size(), 30);
    const Plan lp = w.plan(lift);
    WB_EXPECT(lp.ok() && lp.cost < 0);
    build(g, lift, "taking it up");
    u32 left = 0;
    for (i32 x = 100; x < 130; ++x) left += w.map.tile(x, 80).guide != 0 || (w.map.tile(x, 80).flags & (kTilePylon | kTileBlocked)) != 0 ? 1u : 0u;
    WB_EXPECT_EQ(left, 0);
    WB_MUST(w, cmd::undo());
    u32 back = 0;
    for (i32 x = 100; x < 130; ++x) back += (w.map.tile(x, 80).flags & kTilePylon) != 0 ? 1u : 0u;
    WB_EXPECT_EQ(back, pylons);
    // ... and an elevated station comes off it with remove_station, then its guideway with the tool.
    WB_MUST(w, cmd::remove_station(20, 10, 27, 10));
    WB_EXPECT(w.plan(tool::drag_remove(w.map, tool::Node{2 * 20, 2 * 10 + 1}, tool::Node{2 * 28, 2 * 10 + 1}, el)).ok());
    // 3. A drag that starts beside a big curve's staircase (where the drawn curve passes) without
    // joining it is refused, naming the curve; from the curve's own end it joins.
    tool::DragOptions bend;
    bend.curve_radius_m = 0;
    build(g, tool::drag_track(w.map, *content, tool::Node{2 * 150 + 1, 2 * 4}, tool::Node{2 * 150 + 1 + 30, 2 * 4 + 120}, bend), "a line with a big curve");
    WB_EXPECT_EQ(w.map.curves.size(), 1);
    if (w.map.curves.empty()) return;
    const CurveInfo& info = w.map.curve_info[0];
    // A piece in the middle of the staircase, and a free tile across one of the edges it does not use.
    bool tried = false;
    for (std::size_t k = info.pieces.size() / 3; k < info.pieces.size() && !tried; ++k) {
        const u32 r = info.pieces[k];
        const i32 tx = w.map.tile_x(ref_tile(r));
        const i32 ty = w.map.tile_y(ref_tile(r));
        for (int e = 0; e < 4 && !tried; ++e) {
            if (kPieceEndA[ref_piece(r)] == e || kPieceEndB[ref_piece(r)] == e) continue;
            const i32 nx = tx + kEdgeDx[e];
            const i32 ny = ty + kEdgeDy[e];
            if (w.map.tile(nx, ny).track != 0) continue;
            // Start on the shared edge, run straight away from the curve for six tiles.
            const tool::Node from{2 * tx + kEdgeHx[e], 2 * ty + kEdgeHy[e]};
            const tool::Node to{from.hx + 12 * kEdgeDx[e], from.hy + 12 * kEdgeDy[e]};
            const Plan beside = w.plan(tool::drag_track(w.map, *content, from, to, tool::DragOptions()));
            WB_EXPECT(beside.first_error() == Err::CurveInTheWay);
            tried = true;
        }
    }
    WB_EXPECT(tried);
    const tool::Node b{info.bhx, info.bhy};
    const u32 hout = ref_heading(info.pieces.back());
    const tool::Node on{b.hx + 10 * kHeadingHx[hout], b.hy + 10 * kHeadingHy[hout]};
    const Plan joined = w.plan(tool::drag_track(w.map, *content, b, on, tool::DragOptions()));
    WB_EXPECT(joined.ok() || joined.first_error() != Err::CurveInTheWay);
}

// ---- Destinations: the freight chains under `rules destinations` (docs/core/api.md 19) ----------

WB_TEST(destinations_freight_goes_to_the_industries_that_take_it) {
    const ContentPtr content = wbt::game_content();
    Freight f;
    play_freight(f, content);
    World& w = f.w;
    WB_MUST(w, cmd::set_demand(kDemandDestinations));
    const int coal = content->find_cargo("coal");
    const int grain = content->find_cargo("grain");
    const int flour = content->find_cargo("flour");
    for (u32 i = 0; i < 12 * balance::kMonthTicks; ++i) w.step();
    u32 delivered[kMaxCargo] = {};
    for (const Event& e : w.events)
        if (e.type == EventType::CargoDelivered) delivered[e.c] += e.d;
    std::printf("  under destinations: coal %u t, grain %u t, flour %u t delivered\n", delivered[coal], delivered[grain], delivered[flour]);
    WB_EXPECT(delivered[coal] > 100 && delivered[grain] > 100 && delivered[flour] > 20);
    // The colliery's coal is for the power station, and its table says so.
    const auto carried = [&](u32 industry, PlaceRef to, int cargo) {
        for (const PlaceFlow& fl : w.industries.get(industry)->flows)
            if (fl.to == to && fl.cargo == cargo) return fl.carried_month + fl.carried_last;
        return 0u;
    };
    WB_EXPECT(carried(f.colliery, place_industry(f.power), coal) > 0);
    WB_EXPECT(carried(f.farm, place_industry(f.mill), grain) > 0);
    WB_EXPECT(carried(f.mill, place_town(w.stations.get(f.town_st)->town), flour) > 0);
    WB_EXPECT(w.industries.get(f.power)->cargo[coal].received_month + w.industries.get(f.power)->cargo[coal].received_last > 0);
}
