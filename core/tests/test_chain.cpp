// Step 2a: the first chain (docs/rules/16-goods-and-stock.md, 17-research.md): goods and the stock, camps on the map,
// works, reach, loading with the full-load flag, costs in goods, research, sandbox, saving, undo, determinism.
#include <algorithm>
#include <cstring>

#include "helpers.h"

using namespace wb;
using namespace wbt;

namespace {

// A source placed by hand (as the map maker places it), on the raw state.
uint32_t place_camp(Sim& sim, TileXY t) {
  detail::State& s = raw(sim);
  detail::UndoEntry e;
  const Outcome o = detail::plan_place_works(s, WorksKind::Camp, t, false, true, &e);
  CHECK(o.ok);
  if (!o.ok) return 0;
  for (auto& [ti, nd] : e.tiles) s.tiles[ti] = nd;
  for (auto& [id, w] : e.works)
    if (w) s.works.push_back(*w);
  ++s.next_works;
  s.rebuild_caches();
  return o.works_added[0].id;
}

void set_stock(Sim& sim, Good g, int64_t n) { raw(sim).stock[size_t(g)] = n; }

// A log line on flat land, row 10: station A x 5..8 (camp at 5,12 within reach), track 9..20, station B x 21..24
// (sawmill at 21,12 within reach), a depot at 12,11 exit S. A game (sandbox off), research as on a new map.
struct Chain {
  Sim sim = flat(40, 2);
  uint32_t a = 0, b = 0, depot = 0, camp = 0, mill = 0;
  explicit Chain(bool game = true) {
    if (game) CHECK(sim.exec(SetSandbox{false}).ok);
    camp = place_camp(sim, {5, 12});
    a = sim.exec(BuildStation{{5, 10}, {8, 10}, Axis::X}).station;
    CHECK(build(sim, 9, 10, Piece::WE, 20, 10).ok);
    b = sim.exec(BuildStation{{21, 10}, {24, 10}, Axis::X}).station;
    const Outcome w = sim.exec(BuildWorks{{21, 12}, WorksKind::Sawmill, false});
    CHECK(w.ok);
    mill = w.works_added.empty() ? 0 : w.works_added[0].id;
    const Outcome o = sim.exec(BuildDepot{{12, 11}, Edge::S});
    CHECK(o.ok);
    depot = o.depots_added.empty() ? 0 : o.depots_added.front().id;
  }
  uint32_t log_train(int wagons = 4, bool full = true) {
    const uint32_t t = sim.exec(BuyVehicle{depot, VehicleKind::TankEngine}).train;
    CHECK(t != 0);
    for (int i = 0; i < wagons; ++i) CHECK(sim.exec(BuyVehicle{depot, VehicleKind::LogWagon}).train == t);
    CHECK(sim.exec(AddOrder{t, -1, OrderKind::Station, a}).ok);
    CHECK(sim.exec(AddOrder{t, -1, OrderKind::Station, b}).ok);
    if (full) CHECK(sim.exec(SetOrderFullLoad{t, 0, true}).ok);
    CHECK(sim.exec(StartStopTrain{t, false}).ok);
    return t;
  }
};

int64_t load_of(const Sim& sim, uint32_t t) {
  int64_t n = 0;
  for (const VehicleLoad& v : train_cargo(sim, t).vehicles) n += v.amount;
  return n;
}

template <class F>
bool run_until(Sim& sim, int max_ticks, F cond) {
  for (int i = 0; i < max_ticks; ++i) {
    if (cond()) return true;
    sim.step();
  }
  return cond();
}

int32_t waiting(const Sim& sim, uint32_t st, Good g) {
  for (const GoodAmount& x : station_goods(sim, st).waiting)
    if (x.good == g) return int32_t(x.amount);
  return 0;
}

NodeView node(const Sim& sim, uint32_t id) {
  NodeView v;
  CHECK(research_node(sim, id, v));
  return v;
}

}  // namespace

TEST(chain_tables) {
  CHECK(std::strcmp(good_key(Good::Logs), "logs") == 0);
  CHECK(good_info(Good::Logs).raw);
  CHECK(!good_info(Good::Timber).raw);
  CHECK(works_kind_info(WorksKind::Camp).source);
  CHECK(!works_kind_info(WorksKind::Sawmill).source);
  CHECK_EQ(int(works_kind_info(WorksKind::Sawmill).w), 3);
  CHECK_EQ(int(works_kind_info(WorksKind::Sawmill).h), 2);
  Good g;
  int32_t cap = 0;
  CHECK(vehicle_carries(VehicleKind::LogWagon, g, cap) && g == Good::Logs && cap == 20);
  CHECK(!vehicle_carries(VehicleKind::TankEngine, g, cap));
  CHECK(vehicle_carries(VehicleKind::Coach, g, cap) && g == Good::Passengers && cap == kCoachSeats);  // 2b
  CHECK(std::strcmp(vehicle_model(VehicleKind::LogWagon).key, "vehicle_log_wagon") == 0);
  CHECK_EQ(int(research_nodes(Sim()).size()), 5);
}

TEST(chain_sandbox_by_default_and_camps_make_a_game) {
  Sim a;
  a.new_game(7, 64, 64);
  CHECK(sandbox(a));
  CHECK(works(a).empty());
  CHECK_EQ(selected_node(a), 0u);
  MapOptions o;
  o.towns = o.rivers = o.fields = true;
  Sim b;
  b.new_game(7, 128, 128, o);
  Sim c;
  o.camps = false;
  c.new_game(7, 128, 128, o);
  CHECK_EQ(b.state_hash(), c.state_hash());  // camps off: the map and hash exactly as without the option
  // the save of a sandbox map holds no chain block (older saves are such bytes)
  const std::vector<uint8_t> bytes = c.save();
  CHECK(std::search(bytes.begin(), bytes.end(), "CHN1", "CHN1" + 4) == bytes.end());
  Sim d;
  CHECK(d.load(bytes));
  CHECK(sandbox(d));
  CHECK_EQ(d.state_hash(), c.state_hash());
  o.camps = true;
  Sim e;
  e.new_game(7, 128, 128, o);
  CHECK(!sandbox(e));
  CHECK_EQ(selected_node(e), kNodeSignalling);
  CHECK(node(e, kNodeSignalling).state == NodeState::Selected);
  CHECK(node(e, kNodeBrickStone).state == NodeState::Later);
}

TEST(chain_camps_on_the_map) {
  for (uint64_t seed : {1ull, 2ull, 3ull, 4ull, 5ull}) {
    MapOptions o;
    o.towns = o.rivers = o.fields = true;
    Sim off;
    off.new_game(seed, 128, 128, o);
    o.camps = true;
    Sim on;
    on.new_game(seed, 128, 128, o);
    const std::vector<WorksView> ws = works(on);
    CHECK(ws.size() >= 3 && ws.size() <= 10);
    for (size_t i = 0; i < ws.size(); ++i) {
      const WorksView& w = ws[i];
      CHECK(w.kind == WorksKind::Camp);
      CHECK_EQ(int(w.output[0].amount), kCampPile);  // the pile starts full
      // levelled, above the water, one-level rule kept
      for (int y = w.tile.y; y <= w.tile.y + 2; ++y)
        for (int x = w.tile.x; x <= w.tile.x + 2; ++x) CHECK_EQ(on.point_height({x, y}), int(w.level));
      CHECK(w.level >= 1);
      for (int y = w.tile.y; y < w.tile.y + 2; ++y)
        for (int x = w.tile.x; x < w.tile.x + 2; ++x) {
          CHECK(on.tile({x, y}).kind == TileKind::Works);
          CHECK_EQ(works_at(on, {x, y}), w.id);
          CHECK_EQ(int(on.tile({x, y}).trees), 0);
        }
      for (size_t j = 0; j < i; ++j)
        CHECK(std::max(std::abs(ws[j].tile.x - w.tile.x), std::abs(ws[j].tile.y - w.tile.y)) >= 14);
      for (int dy = -2; dy <= 3; ++dy)
        for (int dx = -2; dx <= 3; ++dx) {
          const TileInfo ti = on.tile({w.tile.x + dx, w.tile.y + dy});
          CHECK(ti.kind != TileKind::Water && ti.kind != TileKind::River);
        }
    }
    CHECK(one_level_rule(on));
    // everything else as without camps: heights differ only at camp points, tiles only on camp tiles
    for (int y = 0; y <= 128; ++y)
      for (int x = 0; x <= 128; ++x)
        if (on.point_height({x, y}) != off.point_height({x, y})) {
          bool camp = false;
          for (const WorksView& w : ws)
            camp = camp || (x >= w.tile.x && x <= w.tile.x + 2 && y >= w.tile.y && y <= w.tile.y + 2);
          CHECK(camp);
        }
    if (seed == 1) CHECK_EQ(int(ws.size()), 6);
  }
}

TEST(chain_works_build_rules) {
  Sim sim = flat(32, 2);
  CHECK(sim.exec(SetSandbox{false}).ok);
  // a camp cannot be placed by hand
  CHECK(sim.test(BuildWorks{{5, 5}, WorksKind::Camp, false}).reason == Reason::NotPlaceable);
  // a sawmill on free flat land: free, 3 x 2 (turned: 2 x 3)
  Outcome o = sim.test(BuildWorks{{5, 5}, WorksKind::Sawmill, false});
  CHECK(o.ok && o.cost.empty() && o.works_added.size() == 1 && o.tiles_changed.size() == 6);
  o = sim.test(BuildWorks{{5, 5}, WorksKind::Sawmill, true});
  CHECK(o.ok && o.works_added[0].w == 2 && o.works_added[0].h == 3);
  // track in the way: every problem tile listed
  CHECK(build(sim, 6, 6, Piece::SN, 6, 6).ok);
  o = sim.test(BuildWorks{{5, 5}, WorksKind::Sawmill, false});
  CHECK(!o.ok && o.reason == Reason::TrackInWay && o.tiles_refused.size() == 1);
  // the map's edge
  CHECK(!sim.test(BuildWorks{{0, 5}, WorksKind::Sawmill, false}).ok);
  // land that adjusts levels a slope under it; without it the slope refuses
  set_point(sim, 12, 12, 3);
  o = sim.test(BuildWorks{{11, 11}, WorksKind::Sawmill, false});
  CHECK(o.ok && !o.points_moved.empty());
  Sim plain = sim;
  no_adjust(plain);
  CHECK(plain.test(BuildWorks{{11, 11}, WorksKind::Sawmill, false}).reason == Reason::WrongSlope);
  // build it; its tiles take nothing else
  const uint64_t before = sim.state_hash();
  o = sim.exec(BuildWorks{{11, 11}, WorksKind::Sawmill, false});
  CHECK(o.ok);
  const uint32_t id = o.works_added[0].id;
  CHECK(sim.tile({13, 12}).kind == TileKind::Works);
  CHECK(build(sim, 12, 11, Piece::WE, 12, 11).reason == Reason::WorksInWay);
  CHECK(sim.test(BuildStation{{11, 12}, {11, 12}, Axis::X}).reason == Reason::WorksInWay);
  CHECK(sim.test(BuildDepot{{12, 12}, Edge::S}).reason == Reason::WorksInWay);
  CHECK(!sim.test(Terraform{{{12, 12}}, 1}).ok);
  CHECK(sim.test(BuildWorks{{12, 12}, WorksKind::Sawmill, false}).reason == Reason::WorksInWay);
  // undo and redo come back to the same hash
  const uint64_t built = sim.state_hash();
  CHECK(sim.exec(Undo{}).ok);
  CHECK_EQ(sim.state_hash(), before);
  CHECK(sim.exec(Redo{}).ok);
  CHECK_EQ(sim.state_hash(), built);
  // remove it (any tile), undo brings it back
  o = sim.exec(RemoveWorks{{13, 12}});
  CHECK(o.ok && o.works_removed.size() == 1 && o.works_removed[0].id == id);
  CHECK(works(sim).empty());
  CHECK(sim.tile({13, 12}).kind == TileKind::Land);
  CHECK(sim.exec(Undo{}).ok);
  CHECK_EQ(sim.state_hash(), built);
  CHECK(sim.test(RemoveWorks{{20, 20}}).reason == Reason::NoWorks);
  // a camp cannot be removed
  const uint32_t camp = place_camp(sim, {20, 20});
  CHECK(camp != 0);
  CHECK(sim.test(RemoveWorks{{21, 21}}).reason == Reason::SourceNotRemovable);
}

TEST(chain_reach) {
  Chain c;
  Sim& sim = c.sim;
  StationGoods ga = station_goods(sim, c.a);
  CHECK(ga.reaches.size() == 1 && ga.reaches[0] == c.camp);
  CHECK(ga.gives.size() == 1 && ga.gives[0] == Good::Logs);
  CHECK(ga.takes.empty());
  StationGoods gb = station_goods(sim, c.b);
  CHECK(gb.reaches.size() == 1 && gb.reaches[0] == c.mill);
  CHECK(gb.takes.size() == 1 && gb.takes[0] == Good::Logs);
  CHECK(gb.gives.empty());
  WorksView wv;
  CHECK(works_view(sim, c.camp, wv) && wv.sends_to == c.a);
  // three tiles away reaches, four does not
  Sim s2 = flat(40, 2);
  const uint32_t cp = place_camp(s2, {10, 10});  // tiles 10..11
  CHECK(works_in_reach(s2, {14, 10}, {14, 10}).size() == 1 && works_in_reach(s2, {14, 10}, {14, 10})[0] == cp);
  CHECK(works_in_reach(s2, {15, 10}, {15, 10}).empty());
  CHECK(works_in_reach(s2, {10, 7}, {10, 7}).size() == 1);
  CHECK(works_in_reach(s2, {10, 6}, {10, 6}).empty());
  // logs go to the nearest station that reaches the camp
  const uint32_t far = s2.exec(BuildStation{{14, 10}, {14, 13}, Axis::Y}).station;  // 3 away
  const uint32_t near = s2.exec(BuildStation{{12, 6}, {12, 9}, Axis::Y}).station;  // 1 away (corner)
  CHECK(works_view(s2, cp, wv) && wv.sends_to == near && wv.stations.size() == 2 && wv.stations[1] == far);
  s2.step();
  CHECK_EQ(waiting(s2, near, Good::Logs), kCampPile);
  CHECK_EQ(waiting(s2, far, Good::Logs), 0);
}

TEST(chain_camp_cuts_and_station_cap) {
  Sim sim = flat(40, 2);
  const uint32_t cp = place_camp(sim, {10, 10});
  WorksView wv;
  // unserved: the pile stays full, nothing is cut
  for (int i = 0; i < 200; ++i) sim.step();
  CHECK(works_view(sim, cp, wv) && wv.output[0].amount == kCampPile && wv.made == 0);
  const uint32_t st = sim.exec(BuildStation{{12, 6}, {12, 9}, Axis::Y}).station;
  for (int i = 0; i < kLoadStepTicks; ++i) sim.step();  // handed on at the next half-second step
  CHECK_EQ(waiting(sim, st, Good::Logs), kCampPile);
  // a log every kCampTicksPerLog; the station holds at most kStationWaitCap, then the pile fills and the camp waits
  for (int i = 0; i < kCampTicksPerLog * (kStationWaitCap + 40); ++i) sim.step();
  CHECK_EQ(waiting(sim, st, Good::Logs), kStationWaitCap);
  CHECK(works_view(sim, cp, wv) && wv.output[0].amount == kCampPile);
  CHECK_EQ(wv.made, kStationWaitCap);
  CHECK(wv.stall == Stall::PileFull);
  CHECK_EQ(stock(sim, Good::Logs), 0);  // nothing loaded: nothing counts
}

TEST(chain_full_load_and_delivery) {
  Chain c;
  Sim& sim = c.sim;
  const uint32_t t = c.log_train(3, true);
  const int64_t cap = 3 * kWagonCapacity;
  // the train fills at A (the camp's pile was full) and the logs count in the stock as it loads
  CHECK(run_until(sim, 3000, [&] { return load_of(sim, t) == cap; }));
  CHECK_EQ(stock(sim, Good::Logs), cap);
  CHECK(train_cargo(sim, t).vehicles[1].from == c.a);
  // it unloads at B into the sawmill; timber counts as it is sawn
  CHECK(run_until(sim, 4000, [&] { return train_cargo(sim, t).unloading; }));
  CHECK(sim.train(t).standing);
  CHECK(run_until(sim, 4000, [&] { return stock(sim, Good::Timber) >= cap; }));
  WorksView mv;
  CHECK(works_view(sim, c.mill, mv) && mv.made == cap && mv.output[0].amount == std::min<int64_t>(cap, kSawPile));
  CHECK_EQ(stock(sim, Good::Timber), cap);
  // back at A it waits for a full load: the camp cuts slower than the train runs
  CHECK(run_until(sim, 12000, [&] { return train_cargo(sim, t).waiting_full_load; }));
  CHECK(sim.train(t).standing);
  const int64_t had = load_of(sim, t);
  CHECK(had < cap);
  CHECK(run_until(sim, 12000, [&] { return load_of(sim, t) == cap && !sim.train(t).standing; }));
  // events: first logs at A, first logs at B, first timber
  const std::vector<ChainEvent> ev = chain_events(sim, 0);
  CHECK(ev.size() >= 3);
  CHECK(ev[0].kind == ChainEventKind::FirstArrival && ev[0].station == c.a && ev[0].good == Good::Logs);
  bool timber = false;
  for (const ChainEvent& e : ev) timber = timber || (e.kind == ChainEventKind::FirstMade && e.works == c.mill);
  CHECK(timber);
  CHECK(chain_events(sim, ev.back().seq).empty());
}

TEST(chain_without_full_load_leaves) {
  Chain c;
  Sim& sim = c.sim;
  // empty the camp's station first: a train takes the 80, a second one finds only what was cut since
  const uint32_t t = c.log_train(6, false);  // 120 capacity, 80 waiting
  CHECK(run_until(sim, 3000, [&] { return sim.train(t).standing && sim.train(t).stops == 1; }));
  CHECK(run_until(sim, 3000, [&] { return !sim.train(t).standing; }));
  CHECK(load_of(sim, t) >= kCampPile && load_of(sim, t) < 120);  // it left part full
  // a train with no wagon for the good waiting loads nothing and leaves after its three seconds
  Chain d;
  const uint32_t t2 = d.sim.exec(BuyVehicle{d.depot, VehicleKind::TankEngine}).train;
  CHECK(d.sim.exec(BuyVehicle{d.depot, VehicleKind::Coach}).ok);
  CHECK(d.sim.exec(AddOrder{t2, -1, OrderKind::Station, d.a}).ok);
  CHECK(d.sim.exec(AddOrder{t2, -1, OrderKind::Station, d.b}).ok);
  CHECK(d.sim.exec(SetOrderFullLoad{t2, 0, true}).ok);  // nothing it carries: full at once
  CHECK(d.sim.exec(StartStopTrain{t2, false}).ok);
  CHECK(run_until(d.sim, 3000, [&] { return d.sim.train(t2).stops == 1; }));
  int stood = 0;
  while (d.sim.train(t2).standing && stood < 1000) d.sim.step(), ++stood;
  CHECK(stood <= 3 * kTicksPerSecond + 1);
  CHECK_EQ(stock(d.sim, Good::Logs), 0);
  // the flag only on station orders
  CHECK(d.sim.test(SetOrderFullLoad{t2, 5, true}).reason == Reason::NoSuchOrder);
  CHECK(d.sim.exec(AddOrder{t2, -1, OrderKind::Depot, d.depot}).ok);
  CHECK(d.sim.test(SetOrderFullLoad{t2, 2, true}).reason == Reason::NotAStationOrder);
  CHECK(d.sim.orders(t2)[0].full_load);
}

TEST(chain_save_in_the_middle_of_loading) {
  Chain c;
  Sim& sim = c.sim;
  const uint32_t t = c.log_train(4, true);
  CHECK(run_until(sim, 3000, [&] { return train_cargo(sim, t).loading && load_of(sim, t) > 0 && load_of(sim, t) < 80; }));
  Sim copy;
  CHECK(copy.load(sim.save()));
  CHECK_EQ(copy.state_hash(), sim.state_hash());
  CHECK_EQ(load_of(copy, t), load_of(sim, t));
  CHECK(train_cargo(copy, t).loading);
  CHECK(copy.orders(t)[0].full_load);
  for (int i = 0; i < 6000; ++i) {
    sim.step();
    copy.step();
  }
  CHECK_EQ(copy.state_hash(), sim.state_hash());
  CHECK(stock(sim, Good::Timber) > 0);
  // and waiting for a full load
  CHECK(run_until(sim, 6000, [&] { return train_cargo(sim, t).waiting_full_load; }));
  Sim copy2;
  CHECK(copy2.load(sim.save()));
  for (int i = 0; i < 3000; ++i) {
    sim.step();
    copy2.step();
  }
  CHECK_EQ(copy2.state_hash(), sim.state_hash());
}

TEST(chain_costs_missing_and_undo) {
  Chain c;
  Sim& sim = c.sim;
  // the first engine is free, the second costs 30 timber
  CHECK(vehicle_cost(sim, VehicleKind::TankEngine).empty());
  Outcome o = sim.exec(BuyVehicle{c.depot, VehicleKind::TankEngine});
  CHECK(o.ok && o.cost.empty());
  const uint32_t t1 = o.train;
  CHECK(vehicle_cost(sim, VehicleKind::TankEngine).size() == 1);
  o = sim.test(BuyVehicle{c.depot, VehicleKind::TankEngine});
  CHECK(!o.ok && o.reason == Reason::NotEnoughGoods && o.missing.size() == 1);
  CHECK(o.missing[0].good == Good::Timber && o.missing[0].need == kCostTankEngine && o.missing[0].have == 0);
  CHECK(sim.test(BuyVehicle{c.depot, VehicleKind::LogWagon}).ok);  // wagons are free
  // a clone costs its engines
  o = sim.test(CloneTrain{t1, 0});
  CHECK(!o.ok && o.reason == Reason::NotEnoughGoods);
  set_stock(sim, Good::Timber, 1000);
  o = sim.exec(CloneTrain{t1, 0});
  CHECK(o.ok && o.cost.size() == 1 && o.cost[0].amount == kCostTankEngine);
  const int64_t x = 1000 - kCostTankEngine, c2 = 2 * kCostStationTile;
  CHECK_EQ(stock(sim, Good::Timber), x);
  // a station's first eight tiles are free; a ninth and tenth cost 5 each
  o = sim.test(BuildStation{{5, 9}, {8, 9}, Axis::X});  // A grows to 8: free
  CHECK(o.ok && o.cost.empty());
  CHECK(sim.exec(BuildStation{{5, 9}, {8, 9}, Axis::X}).ok);
  o = sim.exec(BuildStation{{5, 8}, {6, 8}, Axis::X});
  CHECK(o.ok && o.cost.size() == 1 && o.cost[0].amount == c2);
  CHECK_EQ(stock(sim, Good::Timber), x - c2);
  // undo gives it back, redo spends it again; removing gives nothing back
  const uint64_t h10 = sim.state_hash();
  o = sim.exec(Undo{});
  CHECK(o.ok && o.cost.size() == 1 && o.cost[0].amount == -c2);
  CHECK_EQ(stock(sim, Good::Timber), x);
  o = sim.exec(Redo{});
  CHECK(o.ok && o.cost.size() == 1 && o.cost[0].amount == c2);
  CHECK_EQ(stock(sim, Good::Timber), x - c2);
  CHECK_EQ(sim.state_hash(), h10);
  CHECK(sim.exec(RemoveStation{{5, 8}, {6, 8}}).ok);
  CHECK_EQ(stock(sim, Good::Timber), x - c2);
  // redo refused when the stock is short now
  CHECK(sim.exec(Undo{}).ok);  // the station tiles come back: free (removal)
  CHECK(sim.exec(Undo{}).ok);  // the two tiles go: given back
  CHECK_EQ(stock(sim, Good::Timber), x);
  set_stock(sim, Good::Timber, 3);
  o = sim.test(Redo{});
  CHECK(!o.ok && o.reason == Reason::NotEnoughGoods && o.missing.size() == 1 && o.missing[0].need == c2);
  // in sandbox everything is free and open
  CHECK(sim.exec(SetSandbox{true}).ok);
  o = sim.test(BuyVehicle{c.depot, VehicleKind::TenderEngine});
  CHECK(o.ok && o.cost.empty());
  CHECK(locked_by(sim, Unlock::Signals) == 0);
}

TEST(chain_bridges_tunnels_signals_cost_and_lock) {
  // a trench across the map: flat land at 3, the points of x 12 .. x1 at 2 (the tiles beside it slope down to it)
  auto trench = [](int x1) {
    Sim sim = flat(40, 3);
    CHECK(sim.exec(SetSandbox{false}).ok);
    for (int x = 12; x <= x1; ++x)
      for (int y = 0; y <= 40; ++y) set_point(sim, x, y, 2);
    raw(sim).rebuild_caches();
    return sim;
  };
  // a long bridge (heads on the slopes at x 11 and 17: 7 tiles) is locked by node 3; its ghost stays
  Sim lng = trench(17);
  Sim sb = lng;
  CHECK(sb.exec(SetSandbox{true}).ok);
  CHECK(sb.test(BuildBridge{{11, 10}, {17, 10}}).ok);
  Outcome o = lng.test(BuildBridge{{11, 10}, {17, 10}});
  CHECK(!o.ok && o.reason == Reason::Locked && o.locked_by == kNodeBridgesTunnels);
  CHECK(!o.bridges_added.empty());
  CHECK(o.cost.size() == 1 && o.cost[0].amount == 5 * kCostLongBridgeSpan);  // five tiles between its heads
  // a short bridge (x 11 to 13 over a trench of one tile: 3 tiles, 1 between the heads) is open and costs 10 timber
  Sim sht = trench(13);
  o = sht.test(BuildBridge{{11, 10}, {13, 10}});
  CHECK(!o.ok && o.reason == Reason::NotEnoughGoods);
  CHECK(o.cost.size() == 1 && o.cost[0].amount == kCostBridgeSpan);
  CHECK(o.missing.size() == 1 && o.missing[0].need == kCostBridgeSpan && o.missing[0].have == 0);
  set_stock(sht, Good::Timber, kCostBridgeSpan + 15);
  const uint64_t h0 = sht.state_hash();
  o = sht.exec(BuildBridge{{11, 10}, {13, 10}});
  CHECK(o.ok);
  CHECK_EQ(stock(sht, Good::Timber), 15);
  CHECK(sht.exec(Undo{}).ok);
  CHECK_EQ(stock(sht, Good::Timber), kCostBridgeSpan + 15);
  CHECK_EQ(sht.state_hash(), h0);
  // signals: locked by node 1 at the start, then 3 timber a new signal, a change is free
  Sim s2 = flat(40, 3);
  CHECK(s2.exec(SetSandbox{false}).ok);
  CHECK(build(s2, 2, 20, Piece::WE, 8, 20).ok);
  o = s2.test(BuildSignal{{4, 20}, Piece::WE, SignalKind::Block, SignalFacing::Forward});
  CHECK(!o.ok && o.reason == Reason::Locked && o.locked_by == kNodeSignalling);
  CHECK(locked_by(s2, Unlock::Signals) == kNodeSignalling);
  raw(s2).nodes[kNodeSignalling - 1].state = uint8_t(NodeState::Open);
  CHECK(locked_by(s2, Unlock::Signals) == 0);
  o = s2.test(BuildSignal{{4, 20}, Piece::WE, SignalKind::Block, SignalFacing::Forward});
  CHECK(!o.ok && o.reason == Reason::NotEnoughGoods && o.cost[0].amount == kCostSignal);
  set_stock(s2, Good::Timber, 10);
  CHECK(s2.exec(BuildSignal{{4, 20}, Piece::WE, SignalKind::Block, SignalFacing::Forward}).ok);
  CHECK_EQ(stock(s2, Good::Timber), 10 - kCostSignal);
  o = s2.exec(BuildSignal{{4, 20}, Piece::WE, SignalKind::Path, SignalFacing::Forward});
  CHECK(o.ok && o.cost.empty());
  CHECK_EQ(stock(s2, Good::Timber), 10 - kCostSignal);
  // the tender engine is locked by node 2 (buying and cloning)
  CHECK(vehicle_locked_by(s2, VehicleKind::TenderEngine) == kNodeStrongerEngine);
  CHECK(vehicle_locked_by(s2, VehicleKind::TankEngine) == 0);
  // tunnels locked by node 3: a hill, found with sandbox on
  Sim s3 = flat(40, 2);
  CHECK(s3.exec(SetSandbox{false}).ok);
  for (int y = 5; y <= 15; ++y)
    for (int x = 10; x <= 20; ++x) set_point(s3, x, y, std::min({x - 8, 22 - x, y - 3, 17 - y, 5}));
  raw(s3).rebuild_caches();
  Sim s3b = s3;
  CHECK(s3b.exec(SetSandbox{true}).ok);
  bool saw_tunnel = false;
  for (int x = 8; x <= 12 && !saw_tunnel; ++x) {
    if (!s3b.test(BuildTunnel{{x, 10}}).ok) continue;
    saw_tunnel = true;
    o = s3.test(BuildTunnel{{x, 10}});
    CHECK(!o.ok && o.reason == Reason::Locked && o.locked_by == kNodeBridgesTunnels);
    CHECK(!o.tunnels_added.empty());
  }
  CHECK(saw_tunnel);
}

TEST(chain_research_select_count_open) {
  Chain c;
  Sim& sim = c.sim;
  CHECK_EQ(selected_node(sim), kNodeSignalling);
  CHECK(sim.test(SelectNode{kNodeBrickStone}).reason == Reason::NodeLater);
  CHECK(sim.test(SelectNode{99}).reason == Reason::NoSuchNode);
  // selecting only picks the goal card's node
  CHECK(sim.exec(SelectNode{kNodeBridgesTunnels}).ok);
  CHECK(node(sim, kNodeSignalling).state == NodeState::Waiting);
  CHECK(node(sim, kNodeBridgesTunnels).state == NodeState::Selected);
  // Made deeds count everything made since the game began, for every node at once
  const uint32_t t = c.log_train(3, true);
  CHECK(run_until(sim, 12000, [&] { return stock(sim, Good::Timber) >= 30; }));
  const int64_t made = stock(sim, Good::Timber);
  CHECK_EQ(node(sim, kNodeSignalling).deeds[0].progress, made);
  CHECK_EQ(node(sim, kNodeStrongerEngine).deeds[0].progress, made);
  CHECK_EQ(node(sim, kNodeBridgesTunnels).deeds[0].progress, made);
  // switching changes no count; with nothing selected counting goes on
  CHECK(sim.exec(SelectNode{kNodeSignalling}).ok);
  CHECK_EQ(node(sim, kNodeSignalling).deeds[0].progress, made);
  CHECK(sim.exec(SelectNode{0}).ok);
  CHECK_EQ(selected_node(sim), 0u);
  for (int i = 0; i < 3000; ++i) sim.step();
  CHECK(node(sim, kNodeSignalling).deeds[0].progress > made);
  // spending does not take timber off the count: it is what was made
  set_stock(sim, Good::Timber, 0);
  CHECK(node(sim, kNodeSignalling).deeds[0].progress > made);
  // Signalling with its timber still waits for two trains (not selected; nothing is)
  raw(sim).made[size_t(Good::Timber)] = kDeedSignallingTimber;
  for (int i = 0; i < 30; ++i) sim.step();
  CHECK(node(sim, kNodeSignalling).state == NodeState::Waiting);
  CHECK(sim.test(BuildSignal{{15, 10}, Piece::WE, SignalKind::Path, SignalFacing::Forward}).reason == Reason::Locked);
  // a second train bought opens it, even standing stopped in its depot (an engine alone is no train yet), though it
  // is not selected; the selection stays as it is
  set_stock(sim, Good::Timber, 1000);
  const uint32_t t2 = sim.exec(BuyVehicle{c.depot, VehicleKind::TankEngine}).train;
  CHECK(t2 != 0);
  for (int i = 0; i < 40; ++i) sim.step();
  CHECK(node(sim, kNodeSignalling).state == NodeState::Waiting);
  CHECK(sim.exec(BuyVehicle{c.depot, VehicleKind::LogWagon}).train == t2);
  CHECK(sim.train(t2).depot != 0 && sim.train(t2).stopped);
  CHECK(run_until(sim, 200, [&] { return node(sim, kNodeSignalling).state == NodeState::Open; }));
  CHECK(node(sim, kNodeSignalling).opened_tick > 0);
  CHECK_EQ(selected_node(sim), 0u);
  CHECK(sim.test(SelectNode{kNodeSignalling}).reason == Reason::NodeOpen);
  CHECK(locked_by(sim, Unlock::Signals) == 0);
  bool opened_event = false;
  for (const ChainEvent& e : chain_events(sim, 0))
    opened_event = opened_event || (e.kind == ChainEventKind::NodeOpened && e.node == kNodeSignalling);
  CHECK(opened_event);
  (void)t;
  // node 2 asks for two towns, the map has none: it asks for none
  CHECK_EQ(node(sim, kNodeStrongerEngine).deeds[1].target, 0);
  // node 3 selected: three stations and its timber open it, the selection moves on (node 2, opened in the same
  // check before it, leaves nothing waiting)
  CHECK(sim.exec(SelectNode{kNodeBridgesTunnels}).ok);
  CHECK(!node(sim, kNodeBridgesTunnels).deeds[1].done);
  CHECK(sim.exec(BuildStation{{30, 30}, {30, 33}, Axis::Y}).ok);
  CHECK(node(sim, kNodeBridgesTunnels).deeds[1].done);
  raw(sim).made[size_t(Good::Timber)] = kDeedBridgesTimber;
  CHECK(run_until(sim, 40, [&] { return node(sim, kNodeBridgesTunnels).state == NodeState::Open; }));
  CHECK(node(sim, kNodeStrongerEngine).state == NodeState::Open);
  CHECK_EQ(selected_node(sim), 0u);
}

TEST(chain_towns_linked) {
  Sim sim = flat(48, 2);
  CHECK(sim.exec(SetSandbox{false}).ok);
  detail::State& s = raw(sim);
  for (uint32_t i = 1; i <= 2; ++i) {
    Town tw;
    tw.id = i;
    tw.name = i == 1 ? "A" : "B";
    tw.centre = i == 1 ? TileXY{8, 10} : TileXY{36, 10};
    tw.lo = tw.hi = tw.centre;
    s.towns.push_back(tw);
  }
  auto linked = [&] { return node(sim, kNodeStrongerEngine).deeds[1].progress; };
  CHECK_EQ(linked(), 0);
  CHECK(sim.exec(BuildStation{{8, 12}, {11, 12}, Axis::X}).ok);   // within 5 of A
  CHECK(sim.exec(BuildStation{{33, 12}, {36, 12}, Axis::X}).ok);  // within 5 of B
  CHECK_EQ(linked(), 1);
  CHECK(build(sim, 12, 12, Piece::WE, 32, 12).ok);
  CHECK_EQ(linked(), 2);
  CHECK(sim.exec(RemoveTrack{{20, 12}, Piece::WE, {20, 12}}).ok);
  CHECK_EQ(linked(), 1);
  // a station six tiles from the centre does not count
  Sim s2 = flat(48, 2);
  detail::State& r2 = raw(s2);
  r2.towns = s.towns;
  CHECK(s2.exec(BuildStation{{14, 12}, {17, 12}, Axis::X}).ok);  // 6 from A's centre
  CHECK(s2.exec(BuildStation{{33, 12}, {36, 12}, Axis::X}).ok);
  CHECK(build(s2, 18, 12, Piece::WE, 32, 12).ok);
  NodeView nv;
  CHECK(research_node(s2, kNodeStrongerEngine, nv) && nv.deeds[1].progress == 1);
}

TEST(chain_test_equals_exec_random) {
  Chain c;
  Sim& sim = c.sim;
  set_stock(sim, Good::Timber, 50);
  detail::set_crashes(sim, false);
  c.log_train(3, true);
  detail::Rng rng;
  rng.seed(42);
  for (int i = 0; i < 600; ++i) {
    Command cmd;
    const int x = 2 + int(rng.below(36)), y = 2 + int(rng.below(36));
    const uint32_t tr = 1 + rng.below(3);
    switch (rng.below(12)) {
      case 0: cmd = BuildWorks{{x, y}, WorksKind::Sawmill, rng.below(2) == 0}; break;
      case 1: cmd = RemoveWorks{{x, y}}; break;
      case 2: cmd = SelectNode{rng.below(6)}; break;
      case 3: cmd = SetOrderFullLoad{tr, int32_t(rng.below(3)), rng.below(2) == 0}; break;
      case 4: cmd = BuildStation{{x, y}, {x + int(rng.below(3)), y}, Axis::X}; break;
      case 5: cmd = BuyVehicle{c.depot, VehicleKind(rng.below(kVehicleKindCount))}; break;
      case 6: cmd = BuildSignal{{x, y}, Piece::WE, SignalKind::Path, SignalFacing::Forward}; break;
      case 7: cmd = Undo{}; break;
      case 8: cmd = Redo{}; break;
      case 9: cmd = BuildTrack{{x, y}, Piece::WE, {x + int(rng.below(5)), y}}; break;
      case 10: cmd = CloneTrain{tr, c.depot}; break;
      default: cmd = BuildBridge{{x, y}, {x + 2 + int(rng.below(4)), y}}; break;
    }
    const Outcome t = sim.test(cmd);
    const Outcome e = sim.exec(cmd);
    CHECK(t.ok == e.ok);
    CHECK(t.reason == e.reason);
    CHECK(t.locked_by == e.locked_by);
    CHECK(t.cost.size() == e.cost.size());
    for (size_t k = 0; k < t.cost.size() && k < e.cost.size(); ++k) CHECK(t.cost[k] == e.cost[k]);
    CHECK(t.missing.size() == e.missing.size());
    CHECK(stock(sim, Good::Timber) >= 0);
    for (int k = 0; k < 20; ++k) sim.step();
  }
}

TEST(chain_determinism_long_run_and_replay) {
  auto make = [] {
    Chain c;
    detail::set_crashes(c.sim, false);
    set_stock(c.sim, Good::Timber, 1000);  // the second engine costs timber
    c.log_train(4, true);
    c.log_train(2, false);
    return c;
  };
  Chain a = make();
  Chain b = make();
  for (int i = 0; i < 30 * 60 * 15; ++i) {  // fifteen minutes of play
    a.sim.step();
    b.sim.step();
    if (i == 9000) {
      CHECK(a.sim.exec(SelectNode{0}).ok);
      CHECK(b.sim.exec(SelectNode{0}).ok);
    }
  }
  CHECK_EQ(a.sim.state_hash(), b.sim.state_hash());
  CHECK(stock(a.sim, Good::Timber) > 1000 - kCostTankEngine + 150);
  CHECK(stock(a.sim, Good::Logs) > 150);
  // a replay of the log on the same start gives the same hash
  Chain r;
  detail::set_crashes(r.sim, false);
  set_stock(r.sim, Good::Timber, 1000);
  const std::vector<LoggedCommand> log = a.sim.command_log();
  // the fixture's own commands are in both logs: replay those made after it
  const size_t skip = r.sim.command_log().size();
  size_t k = skip;
  while (r.sim.tick() < a.sim.tick()) {
    while (k < log.size() && log[k].tick == r.sim.tick()) r.sim.exec(log[k++].cmd);
    r.sim.step();
  }
  CHECK_EQ(r.sim.state_hash(), a.sim.state_hash());
}

TEST(chain_old_scripts_unchanged_in_sandbox) {
  // a map without camps: a 1b line with open wagons runs as before and saves no chain block
  Sim sim = flat(40, 2);
  CHECK(sandbox(sim));
  const uint32_t a = sim.exec(BuildStation{{5, 10}, {8, 10}, Axis::X}).station;
  CHECK(build(sim, 9, 10, Piece::WE, 20, 10).ok);
  const uint32_t b = sim.exec(BuildStation{{21, 10}, {24, 10}, Axis::X}).station;
  const uint32_t depot = sim.exec(BuildDepot{{12, 11}, Edge::S}).depots_added.front().id;
  const uint32_t t = sim.exec(BuyVehicle{depot, VehicleKind::TankEngine}).train;
  CHECK(sim.exec(BuyVehicle{depot, VehicleKind::OpenWagon}).ok);
  CHECK(sim.exec(AddOrder{t, -1, OrderKind::Station, a}).ok);
  CHECK(sim.exec(AddOrder{t, -1, OrderKind::Station, b}).ok);
  CHECK(sim.exec(StartStopTrain{t, false}).ok);
  for (int i = 0; i < 3000; ++i) sim.step();
  CHECK(sim.train(t).stops >= 2);
  const std::vector<uint8_t> bytes = sim.save();
  CHECK(std::search(bytes.begin(), bytes.end(), "CHN1", "CHN1" + 4) == bytes.end());
  CHECK_EQ(stock(sim, Good::Logs) + stock(sim, Good::Timber), 0);
}

TEST(chain_station_goods_go_with_it_and_undo) {
  Sim sim = flat(40, 2);
  place_camp(sim, {10, 10});
  const uint32_t st = sim.exec(BuildStation{{12, 6}, {12, 9}, Axis::Y}).station;
  for (int i = 0; i < kLoadStepTicks; ++i) sim.step();
  CHECK_EQ(waiting(sim, st, Good::Logs), kCampPile);
  const uint64_t h = sim.state_hash();
  CHECK(sim.exec(RemoveStation{{12, 6}, {12, 9}}).ok);
  CHECK(sim.station(st) == nullptr);
  CHECK(raw(sim).waiting.count(st) == 0);
  CHECK(sim.exec(Undo{}).ok);
  CHECK_EQ(waiting(sim, st, Good::Logs), kCampPile);
  CHECK_EQ(sim.state_hash(), h);
  // a camp map keeps its option through a save
  MapOptions o;
  o.camps = true;
  Sim c;
  c.new_game(3, 64, 64, o);
  Sim d;
  CHECK(d.load(c.save()));
  CHECK(d.map_options().camps);
  CHECK_EQ(d.state_hash(), c.state_hash());
}

TEST(chain_goods_never_go_back_to_their_station) {
  // station A reaches the camp and a sawmill: logs loaded at A are never unloaded at A, on this stop or a later one;
  // they go to the sawmill at B
  Sim sim = flat(40, 2);
  CHECK(sim.exec(SetSandbox{false}).ok);
  place_camp(sim, {5, 12});
  const uint32_t a = sim.exec(BuildStation{{5, 10}, {8, 10}, Axis::X}).station;
  const Outcome wa = sim.exec(BuildWorks{{7, 6}, WorksKind::Sawmill, false});  // 7..9, 6..7: within reach of A
  CHECK(wa.ok);
  CHECK(build(sim, 9, 10, Piece::WE, 20, 10).ok);
  const uint32_t b = sim.exec(BuildStation{{21, 10}, {24, 10}, Axis::X}).station;
  const uint32_t depot = sim.exec(BuildDepot{{12, 11}, Edge::S}).depots_added.front().id;
  CHECK(station_goods(sim, a).takes.size() == 1 && station_goods(sim, a).gives.size() == 1);
  const uint32_t t = sim.exec(BuyVehicle{depot, VehicleKind::TankEngine}).train;
  for (int i = 0; i < 3; ++i) CHECK(sim.exec(BuyVehicle{depot, VehicleKind::LogWagon}).ok);
  CHECK(sim.exec(AddOrder{t, -1, OrderKind::Station, a}).ok);
  CHECK(sim.exec(AddOrder{t, -1, OrderKind::Station, b}).ok);
  CHECK(sim.exec(SetOrderFullLoad{t, 0, true}).ok);
  CHECK(sim.exec(StartStopTrain{t, false}).ok);
  CHECK(run_until(sim, 3000, [&] { return sim.train(t).stops == 1; }));
  CHECK(run_until(sim, 3000, [&] { return !sim.train(t).standing; }));
  CHECK_EQ(load_of(sim, t), 3 * kWagonCapacity);
  // B takes nothing (no sawmill there yet): back at A with the same logs, still nothing unloads at A
  CHECK(run_until(sim, 6000, [&] { return sim.train(t).stops == 3 && sim.train(t).standing; }));
  for (int i = 0; i < 300; ++i) sim.step();
  WorksView mv;
  CHECK(works_view(sim, wa.works_added[0].id, mv) && mv.made == 0 && mv.input[0].amount == 0);
  CHECK_EQ(stock(sim, Good::Timber), 0);
  // a sawmill at B: the logs go there
  const Outcome wb = sim.exec(BuildWorks{{21, 12}, WorksKind::Sawmill, false});
  CHECK(wb.ok);
  CHECK(run_until(sim, 12000, [&] { return stock(sim, Good::Timber) > 0; }));
  CHECK(works_view(sim, wb.works_added[0].id, mv) && mv.made > 0);
  CHECK(works_view(sim, wa.works_added[0].id, mv) && mv.made == 0);
}

TEST(chain_first_come_first_loaded) {
  // two full-load trains at one camp station: the first fills before the second takes a log
  Chain c;
  Sim& sim = c.sim;
  detail::set_crashes(sim, false);  // one platform: the trains stand on it together (the 1b behaviour)
  set_stock(sim, Good::Timber, 1000);
  detail::State& st = raw(sim);
  for (detail::WorksData& w : st.works)
    if (w.id == c.camp) w.out[0] = 0;  // an empty pile: the logs come slowly
  const uint32_t t1 = c.log_train(3, true);
  CHECK(run_until(sim, 3000, [&] { return sim.train(t1).standing && sim.train(t1).stops == 1; }));
  const uint32_t t2 = c.log_train(3, true);
  CHECK(run_until(sim, 3000, [&] { return sim.train(t2).standing && sim.train(t2).stops == 1; }));
  CHECK(load_of(sim, t1) < 3 * kWagonCapacity);
  bool turn_seen = false;
  while (sim.train(t1).standing && sim.tick() < 40000) {
    CHECK_EQ(load_of(sim, t2), 0);
    turn_seen = turn_seen || train_cargo(sim, t2).stall == Stall::WaitsTurn;
    sim.step();
  }
  CHECK_EQ(load_of(sim, t1), 3 * kWagonCapacity);
  CHECK(turn_seen);
  CHECK(run_until(sim, 6000, [&] { return load_of(sim, t2) > 0; }));
  CHECK(train_cargo(sim, t2).stall == Stall::None);
}

TEST(chain_stalls) {
  Sim sim = flat(40, 2);
  CHECK(sim.exec(SetSandbox{false}).ok);
  const uint32_t cp = place_camp(sim, {5, 12});
  const Outcome w = sim.exec(BuildWorks{{25, 25}, WorksKind::Sawmill, false});
  WorksView v;
  CHECK(works_view(sim, cp, v) && v.stall == Stall::NoStation);
  CHECK(works_view(sim, w.works_added[0].id, v) && v.stall == Stall::NoStation);
  const uint32_t far = sim.exec(BuildStation{{30, 5}, {33, 5}, Axis::X}).station;
  CHECK(station_goods(sim, far).stall == Stall::ReachesNothing);
  const uint32_t a = sim.exec(BuildStation{{5, 10}, {8, 10}, Axis::X}).station;
  CHECK(station_goods(sim, a).stall == Stall::None);
  CHECK(works_view(sim, cp, v) && v.stall == Stall::None);
  const uint32_t b = sim.exec(BuildStation{{25, 23}, {28, 23}, Axis::X}).station;
  CHECK(works_view(sim, w.works_added[0].id, v) && v.stall == Stall::NoInput);
  // a coach train standing at A where logs wait: nothing of it fits
  CHECK(build(sim, 9, 10, Piece::WE, 20, 10).ok);
  const uint32_t depot = sim.exec(BuildDepot{{12, 11}, Edge::S}).depots_added.front().id;
  const uint32_t t = sim.exec(BuyVehicle{depot, VehicleKind::TankEngine}).train;
  CHECK(sim.exec(BuyVehicle{depot, VehicleKind::Coach}).ok);
  CHECK(sim.exec(AddOrder{t, -1, OrderKind::Station, a}).ok);
  CHECK(sim.exec(AddOrder{t, -1, OrderKind::Station, far}).ok);
  CHECK(sim.exec(StartStopTrain{t, false}).ok);
  CHECK(run_until(sim, 3000, [&] { return sim.train(t).standing && sim.train(t).stops == 1; }));
  bool fits_nothing = false;
  while (sim.train(t).standing) {
    fits_nothing = fits_nothing || train_cargo(sim, t).stall == Stall::NothingFits;
    sim.step();
  }
  CHECK(fits_nothing);
  CHECK(train_cargo(sim, t).stall == Stall::None);  // under way: no stall
  (void)b;
  CHECK(std::strcmp(stall_key(Stall::PileFull), "stall_pile_full") == 0);
}

TEST(chain_turned_sawmill_and_locked_clone) {
  Sim sim = flat(40, 2);
  CHECK(sim.exec(SetSandbox{false}).ok);
  // a turned sawmill is 2 x 3; reach counts from its turned footprint
  Outcome o = sim.exec(BuildWorks{{10, 10}, WorksKind::Sawmill, true});
  CHECK(o.ok && o.works_added[0].w == 2 && o.works_added[0].h == 3);
  CHECK(sim.tile({11, 12}).kind == TileKind::Works);
  CHECK(sim.tile({12, 10}).kind != TileKind::Works);
  CHECK(works_in_reach(sim, {10, 15}, {10, 15}).size() == 1);  // 3 above its top row (12)
  CHECK(works_in_reach(sim, {10, 16}, {10, 16}).empty());
  CHECK(works_in_reach(sim, {14, 10}, {14, 10}).size() == 1);  // 3 east of its east column (11)
  CHECK(works_in_reach(sim, {15, 10}, {15, 10}).empty());
  // a train with a tender engine (bought in sandbox) cannot be cloned until node 2 opens
  const uint32_t depot = sim.exec(BuildDepot{{20, 20}, Edge::S}).depots_added.front().id;
  CHECK(sim.exec(SetSandbox{true}).ok);
  const uint32_t t = sim.exec(BuyVehicle{depot, VehicleKind::TenderEngine}).train;
  CHECK(t != 0);
  CHECK(sim.exec(SetSandbox{false}).ok);
  set_stock(sim, Good::Timber, 500);
  o = sim.test(CloneTrain{t, 0});
  CHECK(!o.ok && o.reason == Reason::Locked && o.locked_by == kNodeStrongerEngine);
  raw(sim).nodes[kNodeStrongerEngine - 1].state = uint8_t(NodeState::Open);
  o = sim.exec(CloneTrain{t, 0});
  CHECK(o.ok && o.cost.size() == 1 && o.cost[0].amount == kCostTenderEngine);
  CHECK_EQ(stock(sim, Good::Timber), 500 - kCostTenderEngine);
  // selling gives nothing back
  CHECK(sim.exec(SellVehicle{o.train, false}).ok);
  CHECK_EQ(stock(sim, Good::Timber), 500 - kCostTenderEngine);
}

TEST(chain_depot_hint_while_signals_are_locked) {
  // a second train on the first train's line is held in the depot (1c's rule); while signals are locked the hint
  // names the Signalling node and asks for a line of its own instead of pointing at the locked signal tool
  Chain c;
  Sim& sim = c.sim;
  set_stock(sim, Good::Timber, 1000);
  const uint32_t t1 = c.log_train(3, true);
  CHECK(run_until(sim, 600, [&] { return !sim.train(t1).depot; }));
  const uint32_t t2 = c.log_train(3, true);
  CHECK(run_until(sim, 2000, [&] {
    for (const Hint& h : hints(sim))
      if (h.kind == HintKind::DepotBlocked) return true;
    return false;
  }));
  CHECK(sim.train(t2).depot != 0);
  for (const Hint& h : hints(sim))
    if (h.kind == HintKind::DepotBlocked) {
      CHECK(h.locked_by == kNodeSignalling);
      CHECK(hint_text(sim, h) == "Train " + std::to_string(t2) +
                                     " waits in the depot: the line is in use. Signalling lets trains share a line.");
    }
  // the held train counts for Signalling: the company owns two trains
  CHECK(node(sim, kNodeSignalling).deeds[1].kind == DeedKind::TrainsOwned);
  CHECK_EQ(node(sim, kNodeSignalling).deeds[1].progress, 2);
  CHECK(node(sim, kNodeSignalling).deeds[1].done);
  CHECK(sim.exec(SetSandbox{true}).ok);
  for (const Hint& h : hints(sim))
    if (h.kind == HintKind::DepotBlocked) {
      CHECK(h.locked_by == 0);
      CHECK(hint_text(sim, h).find("Signals let it go") != std::string::npos);
    }
}

TEST(chain_older_block_loads_with_made_totals) {
  // a save from earlier (CHN2: no made totals) loads; the totals come from the stock (logs are never spent) and
  // from what the works have made (timber)
  Chain c;
  Sim& sim = c.sim;
  c.log_train(3, true);
  CHECK(run_until(sim, 12000, [&] { return stock(sim, Good::Timber) >= 30; }));
  set_stock(sim, Good::Timber, stock(sim, Good::Timber) - 10);  // something was spent
  std::vector<uint8_t> b = sim.save();
  const std::string tag = "CHN3";
  auto it = std::search(b.begin(), b.end(), tag.begin(), tag.end());
  CHECK(it != b.end());
  if (it == b.end()) return;
  it[3] = '2';
  b.resize(b.size() - (4 + 8 * size_t(kGoodCount)));  // the made totals at the block's end (the last block)
  Sim old;
  CHECK(old.load(b));
  CHECK_EQ(node(old, kNodeSignalling).deeds[0].progress, node(sim, kNodeSignalling).deeds[0].progress);
  CHECK_EQ(stock(old, Good::Logs), stock(sim, Good::Logs));
}
