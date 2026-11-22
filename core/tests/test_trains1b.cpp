// Step 1b: buying, orders, running between stations, depots, finding the way (docs/rules/08 and 09).
#include <chrono>

#include "helpers.h"

using namespace wb;
using namespace wbt;

namespace {
// A line on flat land, row y = 10: station A on x 5..8 (a terminus: nothing west of it), track 9..20, station B on
// x 21..24 (a terminus), a depot at (12, 11) with its exit S onto the line (joined both ways).
struct Line {
  Sim sim = flat(40, 2);
  uint32_t a = 0, b = 0, depot = 0;
  Line() {
    a = sim.exec(BuildStation{{5, 10}, {8, 10}, Axis::X}).station;
    CHECK(build(sim, 9, 10, Piece::WE, 20, 10).ok);
    b = sim.exec(BuildStation{{21, 10}, {24, 10}, Axis::X}).station;
    const Outcome o = sim.exec(BuildDepot{{12, 11}, Edge::S});
    CHECK(o.ok);
    depot = o.depots_added.empty() ? 0 : o.depots_added.front().id;
  }
  uint32_t buy_train(int wagons = 3, VehicleKind engine = VehicleKind::TankEngine) {
    const uint32_t t = sim.exec(BuyVehicle{depot, engine}).train;
    for (int i = 0; i < wagons; ++i) CHECK(sim.exec(BuyVehicle{depot, VehicleKind::Coach}).train == t);
    return t;
  }
};

template <class F>
bool run_until(Sim& sim, int max_ticks, F cond) {
  for (int i = 0; i < max_ticks; ++i) {
    if (cond()) return true;
    sim.step();
  }
  return cond();
}

TrainStatus status(const Sim& sim, uint32_t t) { return sim.train_status(t).key; }
}  // namespace

TEST(buy_sell_wagons_and_loose_rows) {
  Line l;
  Sim& sim = l.sim;
  // a wagon in an empty depot starts a loose row
  Outcome o = sim.exec(BuyVehicle{l.depot, VehicleKind::OpenWagon});
  CHECK(o.ok);
  const uint32_t row = o.train;
  CHECK(!sim.train(row).has_engine);
  CHECK(sim.test(StartStopTrain{row, false}).reason == Reason::NoEngine);
  CHECK(sim.test(CloneTrain{row, 0}).reason == Reason::NoEngine);
  CHECK(sim.exec(BuyVehicle{l.depot, VehicleKind::CoveredVan}).train == row);
  // an engine picks the loose row up
  o = sim.exec(BuyVehicle{l.depot, VehicleKind::TenderEngine});
  CHECK(o.ok);
  const uint32_t t = o.train;
  CHECK(sim.train(row).id == 0 || row == t);
  TrainInfo ti = sim.train(t);
  CHECK_EQ(int(ti.vehicles.size()), 3);
  CHECK(ti.vehicles[0] == VehicleKind::TenderEngine);
  CHECK(ti.vehicles[2] == VehicleKind::CoveredVan);
  CHECK(ti.stopped && ti.depot == l.depot);
  CHECK(status(sim, t) == TrainStatus::InDepot);
  CHECK_EQ(ti.top_speed_kmh, 95);
  CHECK_EQ(ti.weight_t, 82 + 12 + 13);
  // wagons join the newest train, up to 15
  for (int i = 0; i < 13; ++i) CHECK(sim.exec(BuyVehicle{l.depot, VehicleKind::Coach}).train == t);
  CHECK(sim.test(BuyVehicle{l.depot, VehicleKind::Coach}).reason == Reason::TrainFull);
  CHECK_EQ(int(sim.train(t).vehicles.size()), 16);
  // a second engine is newer: wagons join it
  const uint32_t t2 = sim.exec(BuyVehicle{l.depot, VehicleKind::TankEngine}).train;
  CHECK(t2 != t);
  CHECK(sim.exec(BuyVehicle{l.depot, VehicleKind::Coach}).train == t2);
  CHECK_EQ(int(sim.trains_in_depot(l.depot).size()), 2);
  CHECK(sim.trains_in_depot(l.depot).back() == t2);
  // sell the last vehicle, then the whole train; prices come back in full
  o = sim.exec(SellVehicle{t2, true});
  CHECK(o.ok && o.price.vehicles == -900);
  CHECK_EQ(int(sim.train(t2).vehicles.size()), 1);
  o = sim.exec(SellVehicle{t2, false});
  CHECK(o.ok && o.price.vehicles == -4200);
  CHECK(sim.train(t2).id == 0);
  // the lowest free number is used again
  CHECK(sim.exec(BuyVehicle{l.depot, VehicleKind::TankEngine}).train == t2);
  CHECK(sim.test(BuyVehicle{99, VehicleKind::TankEngine}).reason == Reason::NoDepot);
  // vehicle commands are not undo steps: the last undo step is still the depot, which has vehicles inside
  CHECK(sim.test(Undo{}).reason == Reason::VehiclesInDepot);
}

TEST(orders_edit) {
  Line l;
  Sim& sim = l.sim;
  const uint32_t t = l.buy_train();
  CHECK(sim.exec(AddOrder{t, -1, OrderKind::Station, l.a}).ok);
  CHECK(sim.exec(AddOrder{t, -1, OrderKind::Station, l.b}).ok);
  CHECK(sim.orders(t)[0].non_stop);  // the default setting: trains stop only where ordered
  CHECK(sim.test(AddOrder{t, -1, OrderKind::Station, 77}).reason == Reason::NoStation);
  CHECK(sim.test(AddOrder{t, -1, OrderKind::Depot, 77}).reason == Reason::NoDepot);
  CHECK(sim.exec(SkipOrder{t, -1}).ok);
  CHECK_EQ(sim.train(t).current_order, 1);
  // insert before the current: it keeps heading where it was heading
  CHECK(sim.exec(AddOrder{t, 1, OrderKind::Depot, l.depot}).ok);
  CHECK_EQ(sim.train(t).current_order, 2);
  CHECK(sim.orders(t)[1].kind == OrderKind::Depot);
  CHECK(!sim.orders(t)[1].non_stop);
  CHECK(sim.test(SetOrderNonStop{t, 1, true}).reason == Reason::NotAStationOrder);
  CHECK(sim.exec(SetOrderNonStop{t, 0, false}).ok);
  CHECK(!sim.orders(t)[0].non_stop);
  // remove before the current: the index follows
  CHECK(sim.exec(RemoveOrder{t, 0}).ok);
  CHECK_EQ(sim.train(t).current_order, 1);
  // remove the current (the last): the first becomes current
  CHECK(sim.exec(RemoveOrder{t, 1}).ok);
  CHECK_EQ(sim.train(t).current_order, 0);
  CHECK(sim.test(RemoveOrder{t, 5}).reason == Reason::NoSuchOrder);
  CHECK(sim.test(SkipOrder{t, 3}).reason == Reason::NoSuchOrder);
  // the setting off: new orders stop on the way
  Settings st = sim.settings();
  st.stop_only_where_ordered = false;
  CHECK(sim.exec(SetSettings{st}).ok);
  CHECK(sim.exec(AddOrder{t, -1, OrderKind::Station, l.b}).ok);
  CHECK(!sim.orders(t).back().non_stop);
  for (int i = 0; i < 62; ++i) sim.exec(AddOrder{t, -1, OrderKind::Station, l.a});
  CHECK(sim.test(AddOrder{t, -1, OrderKind::Station, l.a}).reason == Reason::TooManyOrders);
  // clone copies the orders
  const uint32_t c = sim.exec(CloneTrain{t, 0}).train;
  CHECK(c != 0 && c != t);
  CHECK(sim.orders(c) == sim.orders(t));
  CHECK(sim.train(c).vehicles == sim.train(t).vehicles);
  CHECK(sim.train(c).stopped && sim.train(c).depot == l.depot);
}

TEST(train_runs_a_b_a) {
  Line l;
  Sim& sim = l.sim;
  const uint32_t t = l.buy_train(3);
  CHECK(sim.exec(AddOrder{t, -1, OrderKind::Station, l.a}).ok);
  CHECK(sim.exec(AddOrder{t, -1, OrderKind::Station, l.b}).ok);
  CHECK(status(sim, t) == TrainStatus::InDepot);
  CHECK(sim.exec(StartStopTrain{t, false}).ok);
  sim.step();
  CHECK(sim.train(t).depot == 0);
  CHECK(sim.train(t).depot_moving == l.depot);  // driving out
  CHECK(status(sim, t) == TrainStatus::Heading);
  CHECK_EQ(sim.train_status(t).station, l.a);
  // vehicle by vehicle out of the depot
  const present::TrainView v0 = present::train_view(sim, t);
  CHECK_EQ(int(v0.vehicles.size()), 4);
  CHECK(v0.depot == l.depot);
  CHECK(v0.vehicles[3].in_depot);
  // to A: stands with its head at the far end of the platform (the west end of tile 5)
  CHECK(run_until(sim, 3000, [&] { return status(sim, t) == TrainStatus::Standing; }));
  CHECK_EQ(sim.train_status(t).station, l.a);
  CHECK(sim.train(t).head_tile == (TileXY{5, 10}));
  CHECK(raw(sim).find_train(t)->head_off == kTrackUnit);
  CHECK_EQ(int(sim.train(t).stops), 1);
  // stands about three seconds, then turns round (A is a terminus) and heads for B
  CHECK(run_until(sim, 200, [&] { return status(sim, t) == TrainStatus::Heading; }));
  CHECK_EQ(sim.train_status(t).station, l.b);
  CHECK_EQ(sim.train(t).current_order, 1);
  CHECK(run_until(sim, 3000, [&] { return status(sim, t) == TrainStatus::Standing; }));
  CHECK_EQ(sim.train_status(t).station, l.b);
  CHECK(sim.train(t).head_tile == (TileXY{24, 10}));
  // and back to A
  CHECK(run_until(sim, 3000, [&] { return status(sim, t) == TrainStatus::Standing && sim.train_status(t).station == l.a; }));
  CHECK_EQ(int(sim.train(t).stops), 3);
  CHECK(sim.train(t).head_tile == (TileXY{5, 10}));
  // undo is refused while orders name a station, or a train stands on it
  CHECK(sim.undo().ok);  // the depot (nothing inside, nobody on it)
  CHECK(sim.test(Undo{}).reason == Reason::StationInOrders);  // B
  CHECK(sim.exec(RemoveOrder{t, 1}).ok);
  CHECK(sim.exec(RemoveOrder{t, 0}).ok);
  CHECK(sim.undo().ok);  // B
  CHECK(sim.undo().ok);  // the track
  CHECK(sim.test(Undo{}).reason == Reason::TrainInWay);  // A, under the train
}

TEST(train_longer_than_platform_stops_at_its_end) {
  Line l;
  Sim& sim = l.sim;
  const uint32_t t = l.buy_train(12);  // 6.5 tiles long, platforms 4
  CHECK(sim.exec(AddOrder{t, -1, OrderKind::Station, l.b}).ok);
  CHECK(sim.exec(StartStopTrain{t, false}).ok);
  CHECK(run_until(sim, 4000, [&] { return status(sim, t) == TrainStatus::Standing; }));
  CHECK(sim.train(t).head_tile == (TileXY{24, 10}));
}

TEST(depot_order_and_send_to_depot) {
  Line l;
  Sim& sim = l.sim;
  const uint32_t t = l.buy_train(2);
  CHECK(sim.exec(AddOrder{t, -1, OrderKind::Station, l.a}).ok);
  CHECK(sim.exec(AddOrder{t, -1, OrderKind::Depot, l.depot}).ok);
  CHECK(sim.exec(AddOrder{t, -1, OrderKind::Station, l.b}).ok);
  CHECK(sim.exec(StartStopTrain{t, false}).ok);
  CHECK(run_until(sim, 3000, [&] { return status(sim, t) == TrainStatus::Standing; }));
  CHECK(run_until(sim, 200, [&] { return status(sim, t) == TrainStatus::HeadingDepot; }));
  // it drives in, and out again for B
  bool was_in = false;
  CHECK(run_until(sim, 3000, [&] {
    was_in = was_in || sim.train(t).depot == l.depot;
    return status(sim, t) == TrainStatus::Standing;
  }));
  CHECK(was_in);
  CHECK_EQ(sim.train_status(t).station, l.b);
  CHECK_EQ(sim.train(t).current_order, 2);
  // send to depot: it goes there and stays, stopped
  CHECK(run_until(sim, 200, [&] { return status(sim, t) == TrainStatus::Heading; }));
  CHECK(sim.exec(SendToDepot{t}).ok);
  CHECK(status(sim, t) == TrainStatus::HeadingDepot);
  CHECK(sim.exec(SendToDepot{t}).ok);  // again: cancelled
  CHECK(status(sim, t) == TrainStatus::Heading);
  CHECK(sim.exec(SendToDepot{t}).ok);
  CHECK(run_until(sim, 3000, [&] { return status(sim, t) == TrainStatus::InDepot; }));
  CHECK(sim.train(t).stopped);
  CHECK_EQ(int(present::train_views(sim).size()), 0);
  CHECK(sim.test(SendToDepot{t}).reason == Reason::InDepot);
  CHECK(sim.test(TurnRound{t}).reason == Reason::InDepot);
  CHECK(sim.exec(SellVehicle{t, false}).ok);
}

TEST(no_way_there_and_recovery) {
  Line l;
  Sim& sim = l.sim;
  // C on another row, not joined yet
  const uint32_t c = sim.exec(BuildStation{{20, 20}, {23, 20}, Axis::X}).station;
  CHECK(build(sim, 15, 20, Piece::WE, 19, 20).ok);
  const uint32_t t = l.buy_train(2);
  CHECK(sim.exec(AddOrder{t, -1, OrderKind::Station, c}).ok);
  CHECK(sim.exec(StartStopTrain{t, false}).ok);
  CHECK(run_until(sim, 60, [&] { return status(sim, t) == TrainStatus::NoWay; }));
  CHECK(std::string(sim.train_status_text(t)).find("No track leads to") == 0);
  sim.step();
  for (int i = 0; i < 600; ++i) sim.step();  // lost: it keeps moving
  CHECK(status(sim, t) == TrainStatus::NoWay);
  // join C: from the line's east end (20, 10) up to (15, 20)... build a branch: a bend off the main line at x 14
  CHECK(build(sim, 14, 11, Piece::SN, 14, 19).ok);
  CHECK(build(sim, 14, 20, Piece::SE, 14, 20).ok);  // joins S (14,19) and E (15,20)
  CHECK(build(sim, 14, 10, Piece::NE, 14, 10).ok);  // a junction on the main line: E and N
  CHECK(build(sim, 14, 10, Piece::NW, 14, 10).ok);  // and W and N
  CHECK(run_until(sim, 30, [&] { return status(sim, t) == TrainStatus::Heading; }));
  CHECK(run_until(sim, 5000, [&] { return status(sim, t) == TrainStatus::Standing; }));
  CHECK_EQ(sim.train_status(t).station, c);
  CHECK(sim.train(t).head_tile == (TileXY{23, 20}));
}

TEST(way_by_turning_at_a_dead_end_is_not_lost) {
  Line l;
  Sim& sim = l.sim;
  CHECK(sim.exec(RemoveTrack{{12, 10}, Piece::NW, {12, 10}}).ok);  // the depot now joins only towards B
  const uint32_t t = l.buy_train(2);
  CHECK(sim.exec(AddOrder{t, -1, OrderKind::Station, l.a}).ok);
  CHECK(sim.exec(StartStopTrain{t, false}).ok);
  for (int i = 0; i < 400; ++i) {
    sim.step();
    CHECK(status(sim, t) == TrainStatus::Heading);
  }
  CHECK(run_until(sim, 4000, [&] { return status(sim, t) == TrainStatus::Standing; }));
  CHECK_EQ(sim.train_status(t).station, l.a);
}

TEST(no_orders_roams_and_stops_everywhere) {
  Line l;
  Sim& sim = l.sim;
  const uint32_t t = l.buy_train(1);
  CHECK(sim.exec(StartStopTrain{t, false}).ok);
  sim.step();
  CHECK(status(sim, t) == TrainStatus::NoOrders);
  CHECK(run_until(sim, 6000, [&] { return sim.train(t).stops >= 2; }));
}

TEST(non_stop_off_stops_on_the_way) {
  Line l;
  Sim& sim = l.sim;
  const uint32_t m = sim.exec(BuildStation{{15, 10}, {16, 10}, Axis::X}).station;  // over the track, in the middle
  CHECK(m != 0);
  Settings st = sim.settings();
  st.stop_only_where_ordered = false;
  CHECK(sim.exec(SetSettings{st}).ok);
  const uint32_t t = l.buy_train(1);
  CHECK(sim.exec(AddOrder{t, -1, OrderKind::Station, l.b}).ok);
  CHECK(sim.exec(StartStopTrain{t, false}).ok);
  CHECK(run_until(sim, 3000, [&] { return status(sim, t) == TrainStatus::Standing; }));
  CHECK_EQ(sim.train_status(t).station, m);
  CHECK(sim.train(t).head_tile == (TileXY{16, 10}));
  CHECK(run_until(sim, 3000, [&] { return status(sim, t) == TrainStatus::Standing && sim.train_status(t).station == l.b; }));
  // non-stop on: it runs through
  detail::set_crashes(sim, false);  // 1c: a second train on the unsignalled line (1b's rules)
  const uint32_t t2 = l.buy_train(1);
  CHECK(sim.exec(AddOrder{t2, -1, OrderKind::Station, l.b}).ok);
  CHECK(sim.exec(SetOrderNonStop{t2, 0, true}).ok);
  CHECK(sim.exec(StartStopTrain{t2, false}).ok);
  CHECK(run_until(sim, 3000, [&] { return status(sim, t2) == TrainStatus::Standing; }));
  CHECK_EQ(sim.train_status(t2).station, l.b);
  CHECK_EQ(int(sim.train(t2).stops), 1);
}

TEST(stop_start_and_turn_round) {
  Line l;
  Sim& sim = l.sim;
  const uint32_t t = l.buy_train(2);
  CHECK(sim.exec(AddOrder{t, -1, OrderKind::Station, l.b}).ok);
  CHECK(sim.exec(StartStopTrain{t, false}).ok);
  CHECK(run_until(sim, 400, [&] { return sim.train(t).speed > 1500 && sim.train(t).depot_moving == 0; }));
  CHECK(sim.exec(StartStopTrain{t, true}).ok);
  CHECK(run_until(sim, 200, [&] { return sim.train(t).speed == 0; }));
  CHECK(status(sim, t) == TrainStatus::Stopped);
  const TileXY h = sim.train(t).head_tile;
  for (int i = 0; i < 100; ++i) sim.step();
  CHECK(sim.train(t).head_tile == h);
  CHECK(sim.exec(StartStopTrain{t, false}).ok);
  CHECK(sim.exec(TurnRound{t}).ok);
  CHECK(sim.train(t).head_tile != h);
  CHECK(run_until(sim, 4000, [&] { return status(sim, t) == TrainStatus::Standing; }));
  CHECK_EQ(sim.train_status(t).station, l.b);
}

TEST(save_load_mid_run_and_replay) {
  Line l;
  Sim& sim = l.sim;
  const uint32_t t1 = l.buy_train(3);
  const uint32_t t2 = l.buy_train(1, VehicleKind::TenderEngine);
  for (uint32_t t : {t1, t2}) {
    CHECK(sim.exec(AddOrder{t, -1, OrderKind::Station, l.a}).ok);
    CHECK(sim.exec(AddOrder{t, -1, OrderKind::Station, l.b}).ok);
  }
  CHECK(sim.exec(AddOrder{t2, 1, OrderKind::Depot, l.depot}).ok);
  CHECK(sim.exec(StartStopTrain{t1, false}).ok);
  for (int i = 0; i < 400; ++i) sim.step();
  CHECK(sim.exec(StartStopTrain{t2, false}).ok);
  for (int i = 0; i < 377; ++i) sim.step();
  const std::vector<uint8_t> mid = sim.save();
  Sim other;
  CHECK(other.load(mid));
  CHECK(other.state_hash() == sim.state_hash());
  for (int i = 0; i < 3000; ++i) {
    sim.step();
    other.step();
  }
  CHECK(other.state_hash() == sim.state_hash());
  CHECK(sim.train(t1).stops >= 3);
  // the same seed and commands give the same hash
  Sim replay = flat(40, 2);
  uint64_t tick = 0;
  for (const LoggedCommand& lc : sim.command_log()) {
    while (replay.tick() + 0 < lc.tick) replay.step();
    replay.exec(lc.cmd);
  }
  while (replay.tick() < sim.tick()) replay.step();
  (void)tick;
  CHECK(replay.state_hash() == sim.state_hash());
}

TEST(route_cost_250_trains) {
  // 512 x 512, 24 parallel lines joined at both ends by a line up and down the map: every line end is a junction.
  Sim sim = flat(512, 2);
  constexpr int kLines = 24;
  std::vector<uint32_t> west, east;
  CHECK(build(sim, 8, 11, Piece::SN, 8, 10 + 20 * (kLines - 1) - 1).ok);
  CHECK(build(sim, 503, 11, Piece::SN, 503, 10 + 20 * (kLines - 1) - 1).ok);
  for (int k = 0; k < kLines; ++k) {
    const int y = 10 + 20 * k;
    CHECK(build(sim, 9, y, Piece::WE, 502, y).ok);
    // the ends: corner pieces to the north-south lines (and on through them between lines)
    if (k < kLines - 1) CHECK(sim.exec(BuildTrack{{8, y}, Piece::NE, {8, y}}).ok);
    if (k > 0) CHECK(sim.exec(BuildTrack{{8, y}, Piece::SE, {8, y}}).ok);
    if (k < kLines - 1) CHECK(sim.exec(BuildTrack{{503, y}, Piece::NW, {503, y}}).ok);
    if (k > 0) CHECK(sim.exec(BuildTrack{{503, y}, Piece::SW, {503, y}}).ok);
    west.push_back(sim.exec(BuildStation{{100, y}, {103, y}, Axis::X}).station);
    east.push_back(sim.exec(BuildStation{{400, y}, {403, y}, Axis::X}).station);
  }
  // 250 trains, each between a station on one line and one on another line
  for (int i = 0; i < kMaxTrains; ++i) {
    const int k = i % kLines;
    const int y = 10 + 20 * k;
    const Outcome o = sim.exec(PlaceTrain{{120 + (i / kLines) * 25, y}, Piece::WE, true});  // heading west
    CHECK(o.ok);
    if (!o.ok) break;
    const uint32_t t = o.trains_added.front();
    CHECK(sim.exec(AddOrder{t, -1, OrderKind::Station, west[size_t(k)]}).ok);
    CHECK(sim.exec(AddOrder{t, -1, OrderKind::Station, east[size_t((k + 5 + i / kLines) % kLines)]}).ok);
  }
  CHECK_EQ(int(sim.trains().size()), kMaxTrains);
  detail::set_crashes(sim, false);  // 1c: ten trains a line, no signals: this measures 1b's route finding
  detail::State& s = raw(sim);
  s.route_searches = s.route_steps = s.route_max_steps = 0;
  constexpr int kTicks = 18000;  // ten minutes of play
  const auto t0 = std::chrono::steady_clock::now();
  for (int i = 0; i < kTicks; ++i) sim.step();
  const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
  uint32_t stops = 0, lost = 0;
  for (const TrainInfo& ti : sim.trains()) {
    stops += ti.stops;
    lost += ti.lost ? 1 : 0;
  }
  std::printf("route_cost_250_trains: %d ticks in %.0f ms (%.3f ms a tick), %llu searches, %llu steps (%.0f a tick, "
              "largest search %llu), %u stops, %u lost\n",
              kTicks, ms, ms / kTicks, (unsigned long long)s.route_searches, (unsigned long long)s.route_steps,
              double(s.route_steps) / kTicks, (unsigned long long)s.route_max_steps, stops, lost);
  CHECK_EQ(lost, 0u);
  CHECK(stops >= 250);
  CHECK(s.route_max_steps <= 100000 + 64);
  CHECK(double(s.route_steps) / kTicks < 20000.0);  // a budget: about 1 ms of searching a tick on the build PC
  CHECK(ms / kTicks < 4.0);                         // the whole step, 250 trains (at 30 ticks a second)
}

// Random commands of every 1b kind with ticks between: test() always equals exec(), nothing crashes, a replay of the
// log gives the same hash, and a save and load mid-run goes on exactly as the original.
TEST(random_1b_commands_replay_and_save) {
  for (uint64_t fuzz_seed : {11ull, 12ull, 13ull}) {
  Line l;
  Sim& sim = l.sim;
  CHECK(build(sim, 12, 12, Piece::SN, 12, 20).ok);
  CHECK(sim.exec(BuildTrack{{12, 21}, Piece::SE, {12, 21}}).ok);
  CHECK(build(sim, 13, 21, Piece::WE, 26, 21).ok);
  detail::Rng rng;
  rng.seed(fuzz_seed);
  int okays = 0;
  for (int it = 0; it < 2500; ++it) {
    Command c;
    const std::vector<TrainInfo> trs = sim.trains();
    const uint32_t tr = trs.empty() ? 1 : trs[rng.below(uint32_t(trs.size()))].id;
    const TileXY p{3 + int(rng.below(30)), 6 + int(rng.below(20))};
    const uint32_t st = 1 + rng.below(4);
    switch (rng.below(18)) {
      case 0: c = BuyVehicle{l.depot, VehicleKind(rng.below(5))}; break;
      case 1: c = SellVehicle{tr, rng.below(2) == 0}; break;
      case 2: c = CloneTrain{tr, rng.below(2) ? l.depot : 0}; break;
      case 3: case 4: c = StartStopTrain{tr, rng.below(4) == 0}; break;
      case 5: c = TurnRound{tr}; break;
      case 6: c = SendToDepot{tr}; break;
      case 7: case 8: c = AddOrder{tr, int32_t(rng.below(4)) - 1, rng.below(5) ? OrderKind::Station : OrderKind::Depot, rng.below(5) ? st : l.depot}; break;
      case 9: c = RemoveOrder{tr, int32_t(rng.below(3))}; break;
      case 10: c = SkipOrder{tr, int32_t(rng.below(3)) - 1}; break;
      case 11: c = SetOrderNonStop{tr, int32_t(rng.below(3)), rng.below(2) == 0}; break;
      case 12: c = BuildStation{p, {p.x + int(rng.below(4)), p.y + int(rng.below(2))}, Axis(rng.below(2))}; break;
      case 13: c = RemoveStation{p, {p.x + int(rng.below(3)), p.y}}; break;
      case 14: c = BuildTrack{p, Piece(rng.below(6)), {p.x + int(rng.below(9)) - 4, p.y + int(rng.below(9)) - 4}}; break;
      case 15: c = RemoveTrack{p, Piece(rng.below(6)), {p.x + int(rng.below(5)) - 2, p.y}}; break;
      case 16: c = rng.below(2) ? Command{Undo{}} : Command{Redo{}}; break;
      default: c = BuildDepot{p, Edge(rng.below(4))}; break;
    }
    const Outcome t = sim.test(c);
    const Outcome e = sim.exec(c);
    CHECK(t.ok == e.ok);
    CHECK(t.reason == e.reason);
    CHECK(t.price.total() == e.price.total());
    CHECK(t.train == e.train);
    okays += e.ok;
    const int ticks = int(rng.below(40));
    for (int k = 0; k < ticks; ++k) sim.step();
    for (const TrainInfo& ti : sim.trains()) {
      CHECK(ti.depot != 0 || raw(sim).find_train(ti.id)->path.size() > 0);
      CHECK(ti.vehicles.size() >= 1 && ti.vehicles.size() <= 16);
      CHECK(ti.current_order >= 0 && (ti.order_count == 0 || ti.current_order < ti.order_count));
    }
    if (it == 1200) {
      Sim other;
      CHECK(other.load(sim.save()));
      for (int k = 0; k < 500; ++k) {
        other.step();
        sim.step();
      }
      CHECK(other.state_hash() == sim.state_hash());
    }
  }
  CHECK(okays > 500);
  // replay
  Sim replay = flat(40, 2);
  for (const LoggedCommand& lc : sim.command_log()) {
    while (replay.tick() < lc.tick) replay.step();
    replay.exec(lc.cmd);
  }
  while (replay.tick() < sim.tick()) replay.step();
  CHECK(replay.state_hash() == sim.state_hash());
  uint32_t stops = 0;
  for (const TrainInfo& ti : sim.trains()) stops += ti.stops;
  std::printf("random_1b_commands seed %llu: %d of 2500 commands done, %zu trains, %zu stations, %u stops at the end\n",
              (unsigned long long)fuzz_seed, okays, sim.trains().size(), sim.stations().size(), stops);
  }
}
