// Step 2b: the first age (docs/rules/18-fuel.md, 19-passengers-and-towns.md, 20-the-first-age.md): coal and fuel,
// passengers and towns that grow, the ironworks, ten research nodes and the gate, saving.
#include <algorithm>
#include <cstring>

#include "helpers.h"

using namespace wb;
using namespace wbt;

namespace {

// A source or works placed by hand (as the map maker places it), on the raw state.
uint32_t place_source(Sim& sim, WorksKind kind, TileXY t) {
  detail::State& s = raw(sim);
  detail::UndoEntry e;
  const Outcome o = detail::plan_place_works(s, kind, t, false, true, &e);
  CHECK(o.ok);
  if (!o.ok) return 0;
  for (auto& [ti, nd] : e.tiles) s.tiles[ti] = nd;
  for (auto& [id, w] : e.works)
    if (w) s.works.push_back(*w);
  ++s.next_works;
  s.rebuild_caches();
  return o.works_added[0].id;
}

// Make a flat test map an age map: a game with the age's research.
void make_age(Sim& sim) {
  detail::State& s = raw(sim);
  s.opts.camps = true;
  s.opts.mines = true;
  s.sandbox = false;
  s.nodes.clear();
  detail::init_research(s);
}

// Open a node by hand (as research does when its deeds hold).
void open_node(Sim& sim, uint32_t id) {
  detail::State& s = raw(sim);
  if (s.nodes[id - 1].state == uint8_t(NodeState::Open)) return;
  s.nodes[id - 1].state = uint8_t(NodeState::Open);
  s.nodes[id - 1].opened_tick = s.tick + 1;
  if (s.selected == id) s.selected = 0;
  detail::node_opened(s, id);
}

void set_stock(Sim& sim, Good g, int64_t n) { raw(sim).stock[size_t(g)] = n; }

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

int64_t load_of(const Sim& sim, uint32_t t) {
  int64_t n = 0;
  for (const VehicleLoad& v : train_cargo(sim, t).vehicles) n += v.amount;
  return n;
}

NodeView node(const Sim& sim, uint32_t id) {
  NodeView v;
  CHECK(research_node(sim, id, v));
  return v;
}

bool has_event(const Sim& sim, ChainEventKind k) {
  for (const ChainEvent& e : chain_events(sim, 0))
    if (e.kind == k) return true;
  return false;
}

// A coal line on flat land, row 10: station A x 5..8 (a pit at 5,12 within reach), track 9..40, station B x 41..44
// (nothing in reach), a depot at 12,11 exit S. An age map, a game.
struct Coal {
  Sim sim = flat(60, 2);
  uint32_t a = 0, b = 0, depot = 0, pit = 0;
  Coal() {
    make_age(sim);
    pit = place_source(sim, WorksKind::CoalPit, {5, 12});
    a = sim.exec(BuildStation{{5, 10}, {8, 10}, Axis::X}).station;
    CHECK(build(sim, 9, 10, Piece::WE, 40, 10).ok);
    b = sim.exec(BuildStation{{41, 10}, {44, 10}, Axis::X}).station;
    const Outcome o = sim.exec(BuildDepot{{12, 11}, Edge::S});
    CHECK(o.ok);
    depot = o.depots_added.empty() ? 0 : o.depots_added.front().id;
  }
  uint32_t train(VehicleKind engine, VehicleKind wagon, int wagons, bool full = true) {
    const uint32_t t = sim.exec(BuyVehicle{depot, engine}).train;
    CHECK(t != 0);
    for (int i = 0; i < wagons; ++i) CHECK(sim.exec(BuyVehicle{depot, wagon}).train == t);
    CHECK(sim.exec(AddOrder{t, -1, OrderKind::Station, a}).ok);
    CHECK(sim.exec(AddOrder{t, -1, OrderKind::Station, b}).ok);
    if (full) CHECK(sim.exec(SetOrderFullLoad{t, 0, true}).ok);
    CHECK(sim.exec(StartStopTrain{t, false}).ok);
    return t;
  }
};

}  // namespace

TEST(age_tables) {
  CHECK_EQ(kGoodCount, 6);
  CHECK(std::strcmp(good_key(Good::Coal), "coal") == 0);
  CHECK(std::strcmp(good_key(Good::IronOre), "iron_ore") == 0);
  CHECK(good_info(Good::Coal).raw && good_info(Good::Coal).spent);
  CHECK(!good_info(Good::Iron).raw && good_info(Good::Iron).spent);
  CHECK(good_info(Good::Timber).spent && !good_info(Good::Logs).spent && !good_info(Good::IronOre).spent);
  CHECK(good_info(Good::Passengers).people && !good_info(Good::Passengers).spent);
  const WorksKindInfo& iw = works_kind_info(WorksKind::Ironworks);
  CHECK(!iw.source && iw.w == 4 && iw.h == 3 && iw.takes.size() == 2 && iw.makes.size() == 1);
  CHECK(iw.makes[0].good == Good::Iron);
  CHECK(works_kind_info(WorksKind::CoalPit).source && works_kind_info(WorksKind::OreMine).source);
  Good g;
  int32_t cap;
  CHECK(vehicle_carries(VehicleKind::CoalWagon, g, cap) && g == Good::Coal && cap == kWagonCapacity);
  CHECK(vehicle_carries(VehicleKind::OreWagon, g, cap) && g == Good::IronOre);
  CHECK(vehicle_carries(VehicleKind::FlatWagon, g, cap) && g == Good::Iron);
  CHECK(!vehicle_carries(VehicleKind::GoodsEngine, g, cap));
  CHECK(is_engine(VehicleKind::GoodsEngine));
  // fuel: the tank engine burns nothing; a longer train burns more
  CHECK_EQ(fuel_per_100_tiles(VehicleKind::TankEngine, 5), 0);
  CHECK_EQ(fuel_per_100_tiles(VehicleKind::TenderEngine, 0), kFuelTenderPer100Tiles);
  CHECK_EQ(fuel_per_100_tiles(VehicleKind::TenderEngine, 5), kFuelTenderPer100Tiles + 5 * kFuelWagonPer100Tiles);
  CHECK(fuel_per_100_tiles(VehicleKind::GoodsEngine, 5) > fuel_per_100_tiles(VehicleKind::TenderEngine, 5));
  // a town's class by its houses
  CHECK(town_tier(0) == TownSize::Hamlet && town_tier(kVillageHouses) == TownSize::Village);
  CHECK(town_tier(kTownHouses) == TownSize::Town && town_tier(kCityHouses) == TownSize::City);
  CHECK_EQ(vehicle_models().size(), size_t(kVehicleKindCount));
}

TEST(age_is_behind_its_own_option) {
  // without mines a camps map is step 2a's: five nodes, no pits, coaches carry nothing
  MapOptions o2a;
  o2a.towns = o2a.rivers = o2a.fields = o2a.camps = true;
  Sim a;
  a.new_game(1, 128, 128, o2a);
  CHECK(!age_rules(a));
  CHECK_EQ(research_nodes(a).size(), size_t(5));
  for (const WorksView& w : works(a)) CHECK(w.kind == WorksKind::Camp);
  CHECK_EQ(stock_strip(a).size(), size_t(1));
  // with mines: the same land, camps, towns; pits and mines added; ten nodes and the Later one
  MapOptions o2b = o2a;
  o2b.mines = true;
  Sim b;
  b.new_game(1, 128, 128, o2b);
  CHECK(age_rules(b));
  CHECK_EQ(research_nodes(b).size(), size_t(11));
  int camps_a = 0, camps_b = 0, pits = 0, mines = 0;
  for (const WorksView& w : works(a)) camps_a += w.kind == WorksKind::Camp;
  for (const WorksView& w : works(b)) {
    camps_b += w.kind == WorksKind::Camp;
    pits += w.kind == WorksKind::CoalPit;
    mines += w.kind == WorksKind::OreMine;
    if (w.kind != WorksKind::Camp) {
      CHECK(w.locked_by != 0);
      CHECK(w.stall == Stall::Asleep);
    }
  }
  CHECK_EQ(camps_a, camps_b);
  CHECK(pits >= 4 && pits <= 6);
  CHECK(mines >= 4 && mines <= 6);
  CHECK_EQ(a.towns().size(), b.towns().size());
  // mines without camps is ignored: the map and its hash are as without it
  MapOptions w0;
  w0.towns = w0.rivers = true;
  MapOptions w1 = w0;
  w1.mines = true;
  Sim c, d;
  c.new_game(3, 96, 96, w0);
  d.new_game(3, 96, 96, w1);
  CHECK_EQ(c.state_hash(), d.state_hash());
  CHECK(!age_rules(d));
}

TEST(age_mines_on_several_seeds) {
  MapOptions o;
  o.towns = o.rivers = o.fields = o.camps = o.mines = true;
  for (uint64_t seed : {2ull, 7ull, 11ull, 23ull}) {
    Sim sim;
    sim.new_game(seed, 128, 128, o);
    int pits = 0, mines = 0;
    for (const WorksView& w : works(sim)) {
      pits += w.kind == WorksKind::CoalPit;
      mines += w.kind == WorksKind::OreMine;
      // level ground, every tile its own
      for (int y = w.tile.y; y < w.tile.y + w.h; ++y)
        for (int x = w.tile.x; x < w.tile.x + w.w; ++x) {
          CHECK(sim.tile({x, y}).kind == TileKind::Works);
          CHECK_EQ(works_at(sim, {x, y}), w.id);
        }
    }
    CHECK(pits >= 1 && mines >= 1);
    CHECK(one_level_rule(sim));
    // a save of a fresh age map loads to the same state
    Sim again;
    CHECK(again.load(sim.save()));
    CHECK_EQ(again.state_hash(), sim.state_hash());
    CHECK(age_rules(again));
  }
}

TEST(age_pit_sleeps_until_coal_opens) {
  Coal c;
  Sim& sim = c.sim;
  WorksView w;
  CHECK(works_view(sim, c.pit, w));
  CHECK(w.locked_by == kNodeCoal && w.stall == Stall::Asleep && !w.working);
  // nothing is dug and nothing handed on while it sleeps
  for (int i = 0; i < 600; ++i) sim.step();
  CHECK_EQ(waiting(sim, c.a, Good::Coal), 0);
  CHECK(works_view(sim, c.pit, w));
  CHECK_EQ(w.made, 0);
  // the coal wagon comes with the same node
  CHECK(vehicle_locked_by(sim, VehicleKind::CoalWagon) == kNodeCoal);
  const Outcome locked = sim.test(BuyVehicle{c.depot, VehicleKind::CoalWagon});
  CHECK(!locked.ok && locked.reason == Reason::Locked && locked.locked_by == kNodeCoal);
  // the strip: coal dimmed until then
  std::vector<StripChip> strip = stock_strip(sim);
  CHECK_EQ(strip.size(), size_t(3));
  CHECK(strip[0].good == Good::Timber && strip[0].locked_by == 0);
  CHECK(strip[1].good == Good::Coal && strip[1].locked_by == kNodeCoal);
  CHECK(strip[2].good == Good::Iron && strip[2].locked_by == kNodeIron);
  open_node(sim, kNodeCoal);
  CHECK(has_event(sim, ChainEventKind::SourceWoke));
  CHECK(works_view(sim, c.pit, w));
  CHECK(w.locked_by == 0 && w.stall != Stall::Asleep);
  CHECK(sim.test(BuyVehicle{c.depot, VehicleKind::CoalWagon}).ok);
  CHECK(stock_strip(sim)[1].locked_by == 0);
  // it wakes with a full pile and hands it to its station
  for (int i = 0; i < 60; ++i) sim.step();
  CHECK_EQ(waiting(sim, c.a, Good::Coal), kPitPile);
}

TEST(age_coal_counts_when_loaded_and_is_set_down_anywhere) {
  Coal c;
  Sim& sim = c.sim;
  open_node(sim, kNodeCoal);
  const uint32_t t = c.train(VehicleKind::TankEngine, VehicleKind::CoalWagon, 3);
  CHECK(run_until(sim, 6000, [&] { return load_of(sim, t) == 60; }));
  CHECK_EQ(stock(sim, Good::Coal), 60);  // counted at loading
  WorksView w;
  CHECK(works_view(sim, c.pit, w));
  CHECK(w.served);
  // station B reaches nothing: the coal is set down there all the same, and the stock keeps what it counted
  CHECK(run_until(sim, 6000, [&] { return sim.train(t).standing && sim.train_status(t).station == c.b; }));
  CHECK(run_until(sim, 600, [&] { return load_of(sim, t) == 0; }));
  CHECK_EQ(stock(sim, Good::Coal), 60);
  CHECK_EQ(waiting(sim, c.b, Good::Coal), 0);
  // and the train comes back for more: the second load counts too
  CHECK(run_until(sim, 9000, [&] { return stock(sim, Good::Coal) >= 120; }));
  // a tank engine burns nothing
  CHECK(!train_fuel(sim, t).burns);
  CHECK_EQ(train_fuel(sim, t).burnt, 0);
  CHECK_EQ(fuel(sim).engines, 0);
}

TEST(age_coal_never_set_down_where_it_was_loaded) {
  Coal c;
  Sim& sim = c.sim;
  open_node(sim, kNodeCoal);
  // a train whose only stop is the pit's station keeps its coal
  const uint32_t t = sim.exec(BuyVehicle{c.depot, VehicleKind::TankEngine}).train;
  CHECK(sim.exec(BuyVehicle{c.depot, VehicleKind::CoalWagon}).train == t);
  CHECK(sim.exec(AddOrder{t, -1, OrderKind::Station, c.a}).ok);
  CHECK(sim.exec(StartStopTrain{t, false}).ok);
  CHECK(run_until(sim, 6000, [&] { return load_of(sim, t) == 20; }));
  for (int i = 0; i < 3000; ++i) sim.step();
  CHECK_EQ(load_of(sim, t), 20);
  CHECK_EQ(stock(sim, Good::Coal), 20);
}

TEST(age_tender_engine_burns_coal_and_crawls_without) {
  Coal c;
  Sim& sim = c.sim;
  open_node(sim, kNodeCoal);
  open_node(sim, kNodeStrongerEngine);
  set_stock(sim, Good::Timber, 1000);
  set_stock(sim, Good::Coal, 200);
  // a tender engine with three coaches (nothing to carry here): it runs up and down and burns by distance
  const uint32_t t = c.train(VehicleKind::TenderEngine, VehicleKind::Coach, 3, false);
  const TrainFuel f0 = train_fuel(sim, t);
  CHECK(f0.burns && !f0.crawling);
  CHECK_EQ(f0.per_100_tiles, kFuelTenderPer100Tiles + 3 * kFuelWagonPer100Tiles);
  CHECK_EQ(fuel(sim).engines, 1);
  const uint32_t stops0 = sim.train(t).stops;
  CHECK(run_until(sim, 20000, [&] { return sim.train(t).stops >= stops0 + 4; }));  // two round trips of about 36 tiles
  const int64_t burnt = train_fuel(sim, t).burnt;
  // about 4 x 36 tiles at 11 coal per 100 tiles: 12 to 18
  CHECK(burnt >= 10 && burnt <= 20);
  CHECK_EQ(stock(sim, Good::Coal), 200 - burnt);
  CHECK_EQ(age_totals(sim).coal_burnt, burnt);
  CHECK(!has_event(sim, ChainEventKind::CoalOut));
  // the stock empties: it crawls, never stops, and burns nothing
  set_stock(sim, Good::Coal, 0);
  CHECK(run_until(sim, 3000, [&] { return train_fuel(sim, t).crawling; }));
  CHECK(has_event(sim, ChainEventKind::CoalOut));
  CHECK(sim.train(t).crawling);
  CHECK(train_fuel(sim, t).stall == Stall::NoCoal);
  CHECK(fuel(sim).out && fuel(sim).low && fuel(sim).crawling == 1);
  CHECK(stock_strip(sim)[1].low);
  const int32_t top = vehicle_model(VehicleKind::TenderEngine).top_speed_kmh;
  (void)top;
  int32_t fastest = 0;
  const uint32_t stops1 = sim.train(t).stops;
  const int64_t burnt1 = train_fuel(sim, t).burnt;
  for (int i = 0; i < 9000; ++i) {
    sim.step();
    if (i >= 300) fastest = std::max(fastest, sim.train(t).speed);  // after it has slowed down from full speed
  }
  CHECK(sim.train(t).stops > stops1);  // it still gets there
  CHECK_EQ(train_fuel(sim, t).burnt, burnt1);
  CHECK_EQ(stock(sim, Good::Coal), 0);
  // its speed: 30 % of what the same train does with coal
  Coal ref;
  open_node(ref.sim, kNodeCoal);
  open_node(ref.sim, kNodeStrongerEngine);
  set_stock(ref.sim, Good::Timber, 1000);
  set_stock(ref.sim, Good::Coal, 1000);
  const uint32_t rt = ref.train(VehicleKind::TenderEngine, VehicleKind::Coach, 3, false);
  int32_t full = 0;
  for (int i = 0; i < 3000; ++i) {
    ref.sim.step();
    full = std::max(full, ref.sim.train(rt).speed);
  }
  CHECK(fastest > 0 && fastest <= full * kCrawlPercent / 100 + 1);
  CHECK(fastest >= full * kCrawlPercent / 100 - 1);
  // coal arrives: it takes one and runs on
  set_stock(sim, Good::Coal, 50);
  CHECK(run_until(sim, 600, [&] { return !train_fuel(sim, t).crawling; }));
  CHECK(run_until(sim, 600, [&] { return has_event(sim, ChainEventKind::CoalBack); }));
  CHECK(stock(sim, Good::Coal) < 50);
  CHECK(!sim.train(t).crawling);
}

TEST(age_sandbox_and_older_maps_burn_nothing) {
  // sandbox on an age map: the tender engine is free and burns nothing
  Coal c;
  Sim& sim = c.sim;
  CHECK(sim.exec(SetSandbox{true}).ok);
  const uint32_t t = c.train(VehicleKind::TenderEngine, VehicleKind::Coach, 2, false);
  for (int i = 0; i < 6000; ++i) sim.step();
  CHECK(!train_fuel(sim, t).burns && !sim.train(t).crawling);
  CHECK_EQ(train_fuel(sim, t).burnt, 0);
  // a map without the age (a game of step 2a): the same
  Sim old = flat(60, 2);
  CHECK(old.exec(SetSandbox{false}).ok);
  set_stock(old, Good::Timber, 1000);
  raw(old).nodes[kNodeStrongerEngine - 1].state = uint8_t(NodeState::Open);
  const uint32_t a = old.exec(BuildStation{{5, 10}, {8, 10}, Axis::X}).station;
  CHECK(build(old, 9, 10, Piece::WE, 40, 10).ok);
  const uint32_t b = old.exec(BuildStation{{41, 10}, {44, 10}, Axis::X}).station;
  const uint32_t dep = old.exec(BuildDepot{{12, 11}, Edge::S}).depots_added.front().id;
  const uint32_t ot = old.exec(BuyVehicle{dep, VehicleKind::TenderEngine}).train;
  CHECK(ot != 0);
  CHECK(old.exec(BuyVehicle{dep, VehicleKind::Coach}).train == ot);
  CHECK(old.exec(AddOrder{ot, -1, OrderKind::Station, a}).ok);
  CHECK(old.exec(AddOrder{ot, -1, OrderKind::Station, b}).ok);
  CHECK(old.exec(SetOrderFullLoad{ot, 0, true}).ok);  // a coach carries nothing there: it does not wait
  CHECK(old.exec(StartStopTrain{ot, false}).ok);
  for (int i = 0; i < 6000; ++i) old.step();
  CHECK(old.train(ot).stops >= 2);
  CHECK(!train_fuel(old, ot).burns && !old.train(ot).crawling);
  CHECK(!train_cargo(old, ot).vehicles[1].carries);
}

TEST(age_save_in_the_middle_of_a_coal_run) {
  Coal c;
  Sim& sim = c.sim;
  open_node(sim, kNodeCoal);
  open_node(sim, kNodeStrongerEngine);
  set_stock(sim, Good::Timber, 1000);
  set_stock(sim, Good::Coal, 9);
  const uint32_t t = c.train(VehicleKind::TenderEngine, VehicleKind::CoalWagon, 3);
  (void)t;
  for (int i = 0; i < 1777; ++i) sim.step();
  Sim other;
  CHECK(other.load(sim.save()));
  CHECK_EQ(other.state_hash(), sim.state_hash());
  for (int i = 0; i < 9000; ++i) {
    sim.step();
    other.step();
  }
  CHECK_EQ(other.state_hash(), sim.state_hash());
  CHECK_EQ(train_fuel(other, t).burnt, train_fuel(sim, t).burnt);
  CHECK(train_fuel(sim, t).burnt > 0);
}
