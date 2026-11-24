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
  CHECK_EQ(kGoodCount, 9);  // 3: clay, bricks, steel appended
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
  // (round 3: by time) the tank engine burns nothing; one more coal a minute for every two wagons; the goods engine more
  CHECK_EQ(fuel_per_minute(VehicleKind::TankEngine, 5), 0);
  CHECK_EQ(fuel_per_minute(VehicleKind::TenderEngine, 0), kFuelTenderPerMinute);
  CHECK_EQ(fuel_per_minute(VehicleKind::TenderEngine, 5), kFuelTenderPerMinute + 2);
  CHECK_EQ(fuel_per_minute(VehicleKind::GoodsEngine, 6), kFuelGoodsPerMinute + 3);
  CHECK(fuel_per_minute(VehicleKind::GoodsEngine, 5) > fuel_per_minute(VehicleKind::TenderEngine, 5));
  CHECK_EQ(fuel_per_100_tiles(VehicleKind::TenderEngine, 5), 0);  // no longer used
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
  // a tender engine with three coaches (nothing to carry here): in steam it burns by time, running or standing
  const uint32_t t = c.train(VehicleKind::TenderEngine, VehicleKind::Coach, 3, false);
  CHECK(!train_fuel(sim, t).in_steam);  // still inside its depot: nothing burns
  CHECK(run_until(sim, 600, [&] { return train_fuel(sim, t).in_steam; }));
  const uint64_t t0 = sim.tick();
  CHECK_EQ(train_fuel(sim, t).burnt, 0);
  const TrainFuel f0 = train_fuel(sim, t);
  CHECK(f0.burns && !f0.crawling && f0.in_steam);
  CHECK_EQ(f0.per_minute, kFuelTenderPerMinute + 1);  // three wagons: one more a minute
  CHECK_EQ(f0.per_100_tiles, 0);
  CHECK(fuel(sim).engines == 1 && fuel(sim).in_steam == 1 && fuel(sim).burn_per_minute == f0.per_minute);
  CHECK_EQ(fuel(sim).minutes_left, 200 / f0.per_minute);
  const uint32_t stops0 = sim.train(t).stops;
  CHECK(run_until(sim, 20000, [&] { return sim.train(t).stops >= stops0 + 4; }));  // two round trips
  const int64_t burnt = train_fuel(sim, t).burnt;
  // exactly its rate times the minutes it was in steam (its stops at the platforms included)
  const int64_t due = int64_t(sim.tick() - t0) * f0.per_minute / 1800;
  CHECK(burnt >= due - 1 && burnt <= due + 1);
  CHECK(burnt >= 10);
  CHECK_EQ(stock(sim, Good::Coal), 200 - burnt);
  CHECK_EQ(age_totals(sim).coal_burnt, burnt);
  CHECK(!has_event(sim, ChainEventKind::CoalOut));
  // the stock empties: it crawls, never stops, and burns nothing
  set_stock(sim, Good::Coal, 0);
  CHECK(run_until(sim, 3000, [&] { return train_fuel(sim, t).crawling; }));
  CHECK(has_event(sim, ChainEventKind::CoalOut));
  CHECK(has_event(sim, ChainEventKind::CoalLow));  // the warning came first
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

// ---- passengers and towns (docs/rules/19-passengers-and-towns.md) ----

namespace {

// A little town laid by hand on the raw state: a street along x through `c` (`half` tiles each way) and cottages on
// the given tiles, facing the street.
uint32_t add_town(Sim& sim, TileXY c, int half, const std::vector<TileXY>& houses) {
  detail::State& s = raw(sim);
  Town tw;
  tw.id = uint32_t(s.towns.size() + 1);
  tw.name = "Town " + std::to_string(tw.id);
  tw.centre = c;
  tw.lo = tw.hi = c;
  for (int x = c.x - half; x <= c.x + half; ++x) {
    detail::TileData& d = s.td({x, c.y});
    d.road = uint8_t((x > c.x - half ? 1u : 0u) | (x < c.x + half ? 2u : 0u));  // W, E
    d.town = uint16_t(tw.id);
    tw.lo.x = std::min(tw.lo.x, x);
    tw.hi.x = std::max(tw.hi.x, x);
  }
  for (TileXY h : houses) {
    detail::TileData& d = s.td(h);
    d.house = uint8_t(uint8_t(HouseKind::Cottage) + 1);
    d.house_info = uint8_t(h.y > c.y ? Edge::S : Edge::N);
    d.town = uint16_t(tw.id);
    tw.lo = {std::min(tw.lo.x, h.x), std::min(tw.lo.y, h.y)};
    tw.hi = {std::max(tw.hi.x, h.x), std::max(tw.hi.y, h.y)};
  }
  tw.houses = uint32_t(houses.size());
  tw.size = town_tier(tw.houses);
  s.towns.push_back(tw);
  s.grow.resize(s.towns.size());
  s.opts.towns = true;  // the world block is saved
  s.bump();
  return tw.id;
}

TownGrowth growth(const Sim& sim, uint32_t town) {
  TownGrowth g;
  CHECK(town_growth(sim, town, g));
  return g;
}

int count_houses(const Sim& sim, uint32_t town, bool sites) {
  int n = 0;
  for (TileXY t : sim.town_tiles(town)) {
    const TileInfo ti = sim.tile(t);
    if (ti.kind == TileKind::House && ti.house.site == sites) ++n;
  }
  return n;
}

// Two towns on flat land and a passenger line between them on row 27: town A centred 10,30 (houses on row 29, in
// the reach of station A at x 8..11), town B centred 44,30 (station B at x 42..45), a depot at 20,28.
struct Line {
  Sim sim = flat(60, 2);
  uint32_t ta = 0, tb = 0, a = 0, b = 0, depot = 0;
  explicit Line(int houses_a = 6, int houses_b = 5) {
    make_age(sim);
    std::vector<TileXY> ha, hb;
    const int xs[7] = {9, 11, 10, 7, 13, 8, 12};  // not the grid column through the centre first
    for (int i = 0; i < houses_a && i < 7; ++i) ha.push_back({xs[i], 29});
    for (int i = 0; i < houses_b && i < 7; ++i) hb.push_back({xs[i] + 34, 29});
    ta = add_town(sim, {10, 30}, 3, ha);
    tb = add_town(sim, {44, 30}, 3, hb);
    a = sim.exec(BuildStation{{8, 27}, {11, 27}, Axis::X}).station;
    CHECK(build(sim, 12, 27, Piece::WE, 41, 27).ok);
    b = sim.exec(BuildStation{{42, 27}, {45, 27}, Axis::X}).station;
    const Outcome o = sim.exec(BuildDepot{{20, 28}, Edge::S});
    CHECK(o.ok);
    depot = o.depots_added.empty() ? 0 : o.depots_added.front().id;
  }
  uint32_t train(VehicleKind wagon, int wagons) {
    const uint32_t t = sim.exec(BuyVehicle{depot, VehicleKind::TankEngine}).train;
    CHECK(t != 0);
    for (int i = 0; i < wagons; ++i) CHECK(sim.exec(BuyVehicle{depot, wagon}).train == t);
    CHECK(sim.exec(AddOrder{t, -1, OrderKind::Station, a}).ok);
    CHECK(sim.exec(AddOrder{t, -1, OrderKind::Station, b}).ok);
    CHECK(sim.exec(StartStopTrain{t, false}).ok);
    return t;
  }
};

}  // namespace

TEST(age_station_gathers_passengers_from_houses_in_reach) {
  Line l;
  Sim& sim = l.sim;
  const StationPeople p = station_people(sim, l.a);
  CHECK_EQ(p.town, l.ta);
  CHECK_EQ(p.houses, 6);
  CHECK_EQ(p.cap, kPassengerWaitCap);
  CHECK_EQ(p.per_minute, 6 * 1800 / kPassengerTicksPerHouse);
  uint32_t town = 0;
  CHECK_EQ(houses_in_reach(sim, {20, 27}, {23, 27}, &town), 0);
  CHECK_EQ(houses_in_reach(sim, {8, 32}, {11, 32}, &town), 6);
  CHECK_EQ(town, l.ta);
  // one passenger per house every kPassengerTicksPerHouse ticks
  for (int i = 0; i < kPassengerTicksPerHouse; ++i) sim.step();
  CHECK_EQ(waiting(sim, l.a, Good::Passengers), 6);
  CHECK_EQ(waiting(sim, l.b, Good::Passengers), 5);
  const StationGoods g = station_goods(sim, l.a);
  CHECK(std::find(g.gives.begin(), g.gives.end(), Good::Passengers) != g.gives.end());
  CHECK(std::find(g.takes.begin(), g.takes.end(), Good::Passengers) != g.takes.end());
  CHECK(g.stall == Stall::None);
  // up to the cap, then people stay at home
  for (int i = 0; i < 40 * kPassengerTicksPerHouse; ++i) sim.step();
  CHECK_EQ(waiting(sim, l.a, Good::Passengers), kPassengerWaitCap);
  CHECK_EQ(station_people(sim, l.a).per_minute, 0);
  // a station out in the country gathers nobody and serves no town
  const uint32_t far = sim.exec(BuildStation{{30, 40}, {33, 40}, Axis::X}).station;
  for (int i = 0; i < 3000; ++i) sim.step();
  CHECK_EQ(waiting(sim, far, Good::Passengers), 0);
  CHECK_EQ(station_people(sim, far).town, uint32_t(0));
  CHECK(station_goods(sim, far).stall == Stall::ReachesNothing);
}

TEST(age_coaches_carry_passengers_to_another_town) {
  Line l;
  Sim& sim = l.sim;
  for (int i = 0; i < 4 * kPassengerTicksPerHouse; ++i) sim.step();  // 24 wait at A, 20 at B
  const uint32_t t = l.train(VehicleKind::Coach, 2);
  CHECK(run_until(sim, 6000, [&] { return load_of(sim, t) >= 24; }));
  CHECK_EQ(age_totals(sim).made[size_t(Good::Passengers)], 0);  // nobody has arrived yet
  CHECK(run_until(sim, 9000, [&] { return age_totals(sim).made[size_t(Good::Passengers)] >= 24; }));
  const TownGrowth ga = growth(sim, l.ta), gb = growth(sim, l.tb);
  CHECK(gb.passengers_in >= 24 && ga.passengers_out >= 24);
  CHECK(ga.passengers_in == 0);
  // each passenger set down: a point to the town reached and a point to the town left
  CHECK(ga.growth >= 24 * kGrowthPerPassenger && gb.growth >= 24 * kGrowthPerPassenger);
  CHECK(ga.growing && gb.growing && gb.passengers_recent >= 24);
  CHECK_EQ(stock(sim, Good::Passengers), 0);  // people are not in the stock
  // and back: those of B get off at A
  CHECK(run_until(sim, 12000, [&] { return growth(sim, l.ta).passengers_in >= 20; }));
  CHECK(node(sim, kNodeTownSupplies).deeds[1].progress == 2);  // two towns served
  CHECK(node(sim, kNodePassengerService).deeds[0].progress >= 44);
}

TEST(age_passengers_never_get_off_in_their_own_town_or_nowhere) {
  Line l;
  Sim& sim = l.sim;
  // a second station of town A, and a halt in the country: a coach train between them never empties
  const uint32_t a2 = sim.exec(BuildStation{{8, 32}, {11, 32}, Axis::X}).station;
  CHECK(a2 != 0 && a2 != l.a);
  CHECK_EQ(station_people(sim, a2).town, l.ta);
  for (int i = 0; i < 4 * kPassengerTicksPerHouse; ++i) sim.step();
  detail::State& s = raw(sim);
  // put the load on by hand: 20 passengers who boarded at A's first station
  CHECK_EQ(detail::town_takes(s, a2, Good::Passengers, l.a, 20, true), 0);     // their own town
  CHECK_EQ(detail::town_takes(s, l.b, Good::Passengers, l.a, 20, true), 20);   // another town
  const uint32_t far = sim.exec(BuildStation{{30, 40}, {33, 40}, Axis::X}).station;
  CHECK_EQ(detail::town_takes(s, far, Good::Passengers, l.a, 20, true), 0);    // no town there
  CHECK_EQ(age_totals(sim).made[size_t(Good::Passengers)], 0);
}

TEST(age_town_grows_a_house_at_a_time) {
  Line l;
  Sim& sim = l.sim;
  detail::State& s = raw(sim);
  const uint32_t before = sim.town(l.ta)->houses;
  CHECK_EQ(before, uint32_t(6));
  TownGrowth g = growth(sim, l.ta);
  CHECK_EQ(g.growth_need, kHousePointsBase + kHousePointsPerHouse * 6);
  CHECK(g.tier == TownSize::Hamlet && g.next_tier_houses == kVillageHouses && g.sites.empty());
  // not enough points: nothing happens
  detail::town_points(s, l.ta, g.growth_need - 1);
  for (int i = 0; i < 60; ++i) sim.step();
  CHECK(growth(sim, l.ta).sites.empty());
  // the last point: a building site on the free plot nearest the centre, never on the street grid
  detail::town_points(s, l.ta, 1);
  const uint64_t rev = sim.revision();
  for (int i = 0; i < 30; ++i) sim.step();
  g = growth(sim, l.ta);
  CHECK_EQ(g.sites.size(), size_t(1));
  CHECK(has_event(sim, ChainEventKind::SiteStarted));
  if (g.sites.empty()) return;
  const TileXY site = g.sites[0].tile;
  CHECK(site.y == 29 || site.y == 31);
  CHECK(site.x != 10 && site.x != 6 && site.x != 14);  // the grid's columns stay free for streets
  CHECK(g.sites[0].kind == SiteKind::House);
  CHECK_EQ(g.growth, 0);  // the points are spent
  const TileInfo ti = sim.tile(site);
  CHECK(ti.kind == TileKind::House && ti.house.site && ti.house.town == l.ta);
  CHECK(wb::present::house_view(sim, site).site);
  CHECK_EQ(sim.town(l.ta)->houses, before);       // a site is no house yet
  CHECK_EQ(station_people(sim, l.a).houses, 6);   // and sends nobody
  const Changes ch = sim.changed_since(rev);
  CHECK(ch.all || std::find(ch.tiles.begin(), ch.tiles.end(), site) != ch.tiles.end());
  // nothing can be built on it
  CHECK(!sim.test(BuildTrack{site, Piece::WE, site}).ok);
  // twenty seconds later the house stands
  for (int i = 0; i < kSiteTicks + 30; ++i) sim.step();
  g = growth(sim, l.ta);
  CHECK(g.sites.empty());
  CHECK_EQ(sim.town(l.ta)->houses, before + 1);
  CHECK_EQ(g.built, uint32_t(1));
  CHECK(g.grew_tick != 0);
  CHECK(!sim.tile(site).house.site);
  CHECK(has_event(sim, ChainEventKind::HouseBuilt));
  CHECK_EQ(count_houses(sim, l.ta, false), int(before) + 1);
  CHECK_EQ(count_houses(sim, l.ta, true), 0);
}

TEST(age_town_lays_a_street_when_no_plot_is_free_and_grows_a_class) {
  Line l;
  Sim& sim = l.sim;
  detail::State& s = raw(sim);
  // plenty of points: the town fills its plots, lays street along its grid, and becomes a village
  detail::town_points(s, l.ta, 100000);
  CHECK(run_until(sim, 60000, [&] { return sim.town(l.ta)->houses >= kVillageHouses + 6; }));
  CHECK(sim.town(l.ta)->size == TownSize::Village);
  CHECK(has_event(sim, ChainEventKind::TownGrew));
  // every house stands beside a road of the town, none on its street grid, none on the track or the station
  int roads = 0;
  for (TileXY t : sim.town_tiles(l.ta)) {
    const TileInfo ti = sim.tile(t);
    if (ti.kind == TileKind::Road) {
      ++roads;
      continue;
    }
    CHECK(ti.kind == TileKind::House);
    bool beside = false;
    for (Edge e : {Edge::W, Edge::E, Edge::S, Edge::N}) {
      const TileInfo n = sim.tile(across(t, e));
      beside = beside || (n.kind == TileKind::Road && n.road.town == l.ta);
    }
    CHECK(beside);
    CHECK(t.y != 27);
  }
  CHECK(roads > 7);  // street was laid: it started with seven tiles
  CHECK(sim.station(l.a) != nullptr && sim.station_tiles(l.a).size() == 4);
  // a village builds its church
  bool church = false;
  for (TileXY t : sim.town_tiles(l.ta)) church = church || (sim.tile(t).house.house && sim.tile(t).house.kind == HouseKind::Church);
  CHECK(church);
  CHECK(wbt::one_level_rule(sim));
  // the bounding box follows
  for (TileXY t : sim.town_tiles(l.ta)) {
    CHECK(t.x >= sim.town(l.ta)->lo.x && t.x <= sim.town(l.ta)->hi.x);
    CHECK(t.y >= sim.town(l.ta)->lo.y && t.y <= sim.town(l.ta)->hi.y);
  }
}

TEST(age_town_boxed_in_waits_and_grows_when_freed) {
  Sim sim = flat(40, 2);
  make_age(sim);
  // a one-road hamlet with houses on every plot and track all round it
  const uint32_t tw = add_town(sim, {20, 20}, 1, {{19, 21}, {21, 21}, {19, 19}, {21, 19}});
  CHECK(build(sim, 17, 22, Piece::WE, 23, 22).ok);
  CHECK(build(sim, 17, 18, Piece::WE, 23, 18).ok);
  CHECK(build(sim, 17, 19, Piece::SN, 17, 21).ok);
  CHECK(build(sim, 23, 19, Piece::SN, 23, 21).ok);
  CHECK(build(sim, 18, 20, Piece::SN, 18, 20).ok);
  CHECK(build(sim, 22, 20, Piece::SN, 22, 20).ok);
  CHECK(build(sim, 20, 21, Piece::WE, 20, 21).ok);
  CHECK(build(sim, 20, 19, Piece::WE, 20, 19).ok);
  detail::State& s = raw(sim);
  detail::town_points(s, tw, 5000);
  for (int i = 0; i < 1200; ++i) sim.step();
  CHECK(growth(sim, tw).blocked);
  CHECK_EQ(sim.town(tw)->houses, uint32_t(4));
  CHECK(growth(sim, tw).sites.empty());
  // the track goes: the town grows again within ten seconds
  CHECK(sim.exec(RemoveTrack{{22, 20}, Piece::SN, {22, 20}}).ok);
  CHECK(sim.exec(RemoveTrack{{23, 19}, Piece::SN, {23, 21}}).ok);
  CHECK(run_until(sim, 3000, [&] { return sim.town(tw)->houses > 4 || !growth(sim, tw).sites.empty(); }));
  CHECK(!growth(sim, tw).blocked);
}

TEST(age_undo_cannot_bring_back_a_tile_a_town_built_on) {
  Line l;
  Sim& sim = l.sim;
  detail::State& s = raw(sim);
  // track on a plot, then removed: two undo steps hold that tile
  CHECK(build(sim, 12, 29, Piece::WE, 12, 29).ok);
  CHECK(sim.exec(RemoveTrack{{12, 29}, Piece::WE, {12, 29}}).ok);
  CHECK(sim.can_undo());
  detail::town_points(s, l.ta, 100000);
  CHECK(run_until(sim, 30000, [&] { return sim.tile({12, 29}).kind == TileKind::House && !sim.tile({12, 29}).house.site; }));
  const uint32_t houses = sim.town(l.ta)->houses;
  // those steps are forgotten: undo never puts track through the house
  while (sim.can_undo()) sim.undo();
  CHECK(sim.tile({12, 29}).kind == TileKind::House);
  CHECK(sim.town(l.ta)->houses >= houses);
  CHECK_EQ(count_houses(sim, l.ta, false), int(sim.town(l.ta)->houses));
}

TEST(age_towns_want_timber_and_coal_once_their_node_opens) {
  Line l;
  Sim& sim = l.sim;
  detail::State& s = raw(sim);
  // before the node: a town takes neither
  CHECK(growth(sim, l.tb).wants_locked_by == kNodeTownSupplies);
  CHECK(!growth(sim, l.tb).wants[0].wanted);
  CHECK_EQ(detail::town_takes(s, l.b, Good::Timber, l.a, 20, true), 0);
  CHECK_EQ(detail::town_takes(s, l.b, Good::Coal, l.a, 20, true), 0);
  open_node(sim, kNodeTownSupplies);
  TownGrowth g = growth(sim, l.tb);
  CHECK(g.wants_locked_by == 0 && g.wants.size() == 2 && g.wants[0].wanted && g.wants[1].wanted);
  CHECK(g.wants[0].good == Good::Timber && g.wants[1].good == Good::Coal);
  const StationGoods sg = station_goods(sim, l.b);
  CHECK(std::find(sg.takes.begin(), sg.takes.end(), Good::Timber) != sg.takes.end());
  CHECK(std::find(sg.takes.begin(), sg.takes.end(), Good::Coal) != sg.takes.end());
  const int32_t p0 = g.growth;
  set_stock(sim, Good::Timber, 500);
  // (five of each: 25 points, under a small town's next house at kHousePointsBase, so the bar shows them all)
  CHECK_EQ(detail::town_takes(s, l.b, Good::Timber, l.a, 5, false), 5);
  CHECK_EQ(detail::town_takes(s, l.b, Good::Coal, l.a, 5, false), 5);
  g = growth(sim, l.tb);
  CHECK_EQ(g.growth, p0 + 5 * kGrowthPerTimber + 5 * kGrowthPerCoal);
  CHECK_EQ(g.wants[0].delivered, 5);
  CHECK_EQ(g.wants[1].delivered, 5);
  CHECK(g.wants[0].recent == 5);
  CHECK_EQ(stock(sim, Good::Timber), 495);  // timber set down in a town is spent; coal is not
  CHECK_EQ(stock(sim, Good::Coal), 0);
  // by train: a sawmill by station A hands its timber on now, an open wagon carries it to town B
  CHECK(sim.exec(BuildWorks{{8, 24}, WorksKind::Sawmill, false}).ok);
  s.works.back().in[0] = 200;  // logs to saw
  const uint32_t t = l.train(VehicleKind::OpenWagon, 2);
  CHECK(run_until(sim, 12000, [&] { return growth(sim, l.tb).wants[0].delivered >= 60; }));
  CHECK(load_of(sim, t) >= 0);
}

TEST(age_towns_grow_the_same_after_a_save_in_the_middle) {
  Line l;
  Sim& sim = l.sim;
  for (int i = 0; i < 3 * kPassengerTicksPerHouse; ++i) sim.step();
  l.train(VehicleKind::Coach, 3);
  detail::town_points(raw(sim), l.ta, 400);
  detail::town_points(raw(sim), l.tb, 300);
  for (int i = 0; i < 333; ++i) sim.step();  // a building site stands
  CHECK(!growth(sim, l.ta).sites.empty());
  Sim other;
  CHECK(other.load(sim.save()));
  CHECK_EQ(other.state_hash(), sim.state_hash());
  CHECK_EQ(growth(other, l.ta).sites.size(), size_t(1));
  for (int i = 0; i < 20000; ++i) {
    sim.step();
    other.step();
  }
  CHECK_EQ(other.state_hash(), sim.state_hash());
  CHECK(sim.town(l.ta)->houses > 6);
  CHECK_EQ(other.town(l.ta)->houses, sim.town(l.ta)->houses);
}

// ---- ore, the ironworks, iron (docs/rules/20-the-first-age.md) ----

namespace {

// An ore mine and a coal pit both in reach of station A (x 5..8, row 10), track to station B (x 41..44) and an
// ironworks to be placed at 40,12 (4 x 3, in reach of B); a depot at 12,11. An age map with Coal and Iron open.
struct Iron {
  Sim sim = flat(60, 2);
  uint32_t a = 0, b = 0, depot = 0, mine = 0, pit = 0, works = 0;
  explicit Iron(bool open = true, bool place = true) {
    make_age(sim);
    mine = place_source(sim, WorksKind::OreMine, {5, 12});
    pit = place_source(sim, WorksKind::CoalPit, {5, 7});
    a = sim.exec(BuildStation{{5, 10}, {8, 10}, Axis::X}).station;
    CHECK(build(sim, 9, 10, Piece::WE, 40, 10).ok);
    b = sim.exec(BuildStation{{41, 10}, {44, 10}, Axis::X}).station;
    const Outcome o = sim.exec(BuildDepot{{12, 11}, Edge::S});
    CHECK(o.ok);
    depot = o.depots_added.empty() ? 0 : o.depots_added.front().id;
    set_stock(sim, Good::Timber, 3 * kCostIronworks);
    if (open) {
      open_node(sim, kNodeCoal);
      open_node(sim, kNodeIron);
    }
    if (open && place) {
      const Outcome w = sim.exec(BuildWorks{{40, 12}, WorksKind::Ironworks, false});
      CHECK(w.ok);
      works = w.works_added.empty() ? 0 : w.works_added[0].id;
    }
  }
  uint32_t train(const std::vector<VehicleKind>& wagons, bool full = true) {
    const uint32_t t = sim.exec(BuyVehicle{depot, VehicleKind::TankEngine}).train;
    CHECK(t != 0);
    for (VehicleKind k : wagons) CHECK(sim.exec(BuyVehicle{depot, k}).train == t);
    CHECK(sim.exec(AddOrder{t, -1, OrderKind::Station, a}).ok);
    CHECK(sim.exec(AddOrder{t, -1, OrderKind::Station, b}).ok);
    if (full) CHECK(sim.exec(SetOrderFullLoad{t, 0, true}).ok);
    CHECK(sim.exec(StartStopTrain{t, false}).ok);
    return t;
  }
};

}  // namespace

TEST(age_ironworks_is_placed_once_its_node_is_open) {
  Iron c(false);
  Sim& sim = c.sim;
  // locked: the tray leaves it out, the command says which node
  CHECK(works_locked_by(sim, WorksKind::Ironworks) == kNodeIron);
  std::vector<WorksKind> tray = placeable_works(sim);
  CHECK(std::find(tray.begin(), tray.end(), WorksKind::Ironworks) == tray.end());
  CHECK(std::find(tray.begin(), tray.end(), WorksKind::Sawmill) != tray.end());
  const std::vector<WorksKind> all = player_works();
  CHECK(std::find(all.begin(), all.end(), WorksKind::Ironworks) != all.end());
  const Outcome locked = sim.test(BuildWorks{{40, 12}, WorksKind::Ironworks, false});
  CHECK(!locked.ok && locked.reason == Reason::Locked && locked.locked_by == kNodeIron);
  CHECK(!locked.works_added.empty());  // the ghost still knows its footprint
  CHECK(sim.test(BuyVehicle{c.depot, VehicleKind::OreWagon}).reason == Reason::Locked);
  CHECK(sim.test(BuyVehicle{c.depot, VehicleKind::FlatWagon}).reason == Reason::Locked);
  WorksView mv;
  CHECK(works_view(sim, c.mine, mv));
  CHECK(mv.locked_by == kNodeIron);
  open_node(sim, kNodeCoal);
  open_node(sim, kNodeIron);
  CHECK(works_locked_by(sim, WorksKind::Ironworks) == 0);
  tray = placeable_works(sim);
  CHECK(std::find(tray.begin(), tray.end(), WorksKind::Ironworks) != tray.end());
  // four by three, turned three by four; 400 timber (the sawmill stays free); an undo step that gives it back
  CHECK(works_cost(sim, WorksKind::Ironworks).size() == 1 && works_cost(sim, WorksKind::Sawmill).empty());
  const int64_t timber0 = stock(sim, Good::Timber);
  const Outcome o = sim.exec(BuildWorks{{40, 12}, WorksKind::Ironworks, false});
  CHECK(o.ok && o.cost.size() == 1 && o.cost[0].good == Good::Timber && o.cost[0].amount == kCostIronworks);
  CHECK_EQ(stock(sim, Good::Timber), timber0 - kCostIronworks);
  CHECK(o.works_added.size() == 1 && o.works_added[0].w == 4 && o.works_added[0].h == 3);
  for (int y = 12; y <= 14; ++y)
    for (int x = 40; x <= 43; ++x) CHECK(sim.tile({x, y}).kind == TileKind::Works);
  CHECK(sim.tile({44, 12}).kind != TileKind::Works);
  const StationGoods g = station_goods(sim, c.b);
  CHECK(std::find(g.takes.begin(), g.takes.end(), Good::IronOre) != g.takes.end());
  CHECK(std::find(g.takes.begin(), g.takes.end(), Good::Coal) != g.takes.end());
  CHECK(sim.undo().ok);
  CHECK(sim.tile({40, 12}).kind == TileKind::Land);
  CHECK_EQ(stock(sim, Good::Timber), timber0);
  set_stock(sim, Good::Timber, kCostIronworks - 1);
  const Outcome poor = sim.test(BuildWorks{{50, 30}, WorksKind::Ironworks, true});
  CHECK(!poor.ok && poor.reason == Reason::NotEnoughGoods && poor.missing[0].good == Good::Timber);
  set_stock(sim, Good::Timber, kCostIronworks);
  const Outcome t = sim.exec(BuildWorks{{50, 30}, WorksKind::Ironworks, true});
  CHECK(t.ok && t.works_added[0].w == 3 && t.works_added[0].h == 4);
  CHECK(sim.tile({52, 33}).kind == TileKind::Works);
  // on a map without the age it cannot be placed at all
  Sim old = flat(40, 2);
  CHECK(sim.test(BuyVehicle{c.depot, VehicleKind::OreWagon}).ok);
  CHECK(old.test(BuildWorks{{10, 10}, WorksKind::Ironworks, false}).reason == Reason::NotPlaceable);
}

TEST(age_ironworks_works_only_with_both_inputs) {
  Iron c;
  Sim& sim = c.sim;
  detail::State& s = raw(sim);
  WorksView w;
  CHECK(works_view(sim, c.works, w));
  CHECK(w.input.size() == 2 && w.input[0].good == Good::IronOre && w.input[1].good == Good::Coal);
  CHECK(w.stall == Stall::NoInput && w.lacks.size() == 2);
  CHECK_EQ(w.per_minute, 1800 / kIronTicksPerIron);
  // ore alone: nothing is made, it lacks coal
  s.works.back().in[0] = 30;
  for (int i = 0; i < 600; ++i) sim.step();
  CHECK(works_view(sim, c.works, w));
  CHECK_EQ(w.made, 0);
  CHECK(w.stall == Stall::LacksInput && w.lacks.size() == 1 && w.lacks[0] == Good::Coal);
  CHECK(!w.working);
  CHECK_EQ(stock(sim, Good::Iron), 0);
  // coal comes: one ore and one coal make one iron, counted in the stock at once
  s.works.back().in[1] = 10;
  for (int i = 0; i < kIronTicksPerIron * 10 + 5; ++i) sim.step();
  CHECK(works_view(sim, c.works, w));
  CHECK_EQ(w.made, 10);
  CHECK_EQ(stock(sim, Good::Iron), 10);
  CHECK_EQ(w.input[0].amount, 20);
  CHECK_EQ(w.input[1].amount, 0);
  CHECK(w.working);
  CHECK(has_event(sim, ChainEventKind::FirstMade));
  // out of coal again: it stops, and says so
  for (int i = 0; i < 300; ++i) sim.step();
  CHECK(works_view(sim, c.works, w));
  CHECK_EQ(w.made, 10);
  CHECK(w.stall == Stall::LacksInput && w.lacks[0] == Good::Coal);
  // the strip shows iron in play
  const std::vector<StripChip> strip = stock_strip(sim);
  CHECK(strip[2].good == Good::Iron && strip[2].locked_by == 0 && strip[2].amount == 10);
  const std::vector<Good> play = goods_in_play(sim);
  CHECK(std::find(play.begin(), play.end(), Good::Iron) != play.end());
}

TEST(age_ore_and_coal_by_train_make_iron) {
  Iron c;
  Sim& sim = c.sim;
  const uint32_t t = c.train({VehicleKind::OreWagon, VehicleKind::OreWagon, VehicleKind::CoalWagon, VehicleKind::CoalWagon});
  CHECK(run_until(sim, 30000, [&] { return stock(sim, Good::Iron) >= 80; }));
  // coal counted when loaded stays counted: feeding the works takes nothing from the stock
  CHECK(stock(sim, Good::Coal) >= 80);
  CHECK(stock(sim, Good::IronOre) >= 80);
  WorksView w;
  CHECK(works_view(sim, c.works, w));
  CHECK(w.made >= 80);
  CHECK(w.output[0].good == Good::Iron && w.output[0].amount > 0 && w.output[0].amount <= kIronPile);
  WorksView mv;
  CHECK(works_view(sim, c.mine, mv));
  CHECK(mv.served);
  // iron stays in its yard: nothing takes it in the first age, a station does not offer it
  CHECK_EQ(waiting(sim, c.b, Good::Iron), 0);
  const StationGoods g = station_goods(sim, c.b);
  CHECK(std::find(g.gives.begin(), g.gives.end(), Good::Iron) == g.gives.end());
  CHECK(load_of(sim, t) >= 0);
  // the Made deed for iron counts what was made
  CHECK(node(sim, kNodeGoodsEngine).deeds[0].progress >= 80);
  // removing the works gives nothing back and takes its piles; undo brings them back
  const int64_t iron = stock(sim, Good::Iron);
  CHECK(sim.exec(RemoveWorks{{41, 13}}).ok);
  CHECK(sim.tile({41, 13}).kind == TileKind::Land);
  CHECK_EQ(stock(sim, Good::Iron), iron);
  CHECK(sim.undo().ok);
  CHECK(works_at(sim, {41, 13}) == c.works);
}

// ---- research: ten nodes, the new deeds, the gate, costs and locks (docs/rules/17-research.md, 20-the-first-age.md) ----

TEST(age_research_ten_nodes_and_the_gate) {
  Sim sim = flat(40, 2);
  make_age(sim);
  const std::vector<NodeView> nodes = research_nodes(sim);
  CHECK_EQ(nodes.size(), size_t(11));
  int later = 0, gates = 0;
  for (const NodeView& n : nodes) {
    CHECK_EQ(n.id, uint32_t(&n - nodes.data()) + 1);
    if (n.state == NodeState::Later) {
      ++later;
      CHECK(n.id == kNodeBrickStone && n.age == 2 && n.deeds.empty());
      continue;
    }
    CHECK(n.age == 1 && n.deeds.size() >= 2 && !n.opens.empty());
    gates += n.gate ? 1 : 0;
    // no two nodes share a place in the tree
    for (const NodeView& o : nodes) CHECK(o.id == n.id || o.col != n.col || o.row != n.row);
    // nothing asks for a good before the node that brings it: iron deeds only on nodes after Iron, coal deeds after Coal
    for (const DeedView& d : n.deeds) {
      if (d.kind == DeedKind::Made && d.good == Good::Iron) CHECK(n.id == kNodeGoodsEngine || n.id == kNodeGrand || n.gate);
      if (d.kind == DeedKind::Made && d.good == Good::Coal) CHECK(n.id == kNodeStrongerEngine || n.id == kNodeIron);
      // a town deed says which class it means (a map without towns asks for none: the target is 0)
      if (d.kind == DeedKind::TownHouses) CHECK(d.tier != TownSize::Hamlet && d.target == 0);
    }
  }
  CHECK_EQ(later, 1);
  CHECK_EQ(gates, 1);
  CHECK(node(sim, kNodeNextAge).gate);
  CHECK_EQ(selected_node(sim), kNodeSignalling);
  // everything that costs iron is opened by a node that asks for iron made: nothing costs a good not yet makeable
  for (Unlock u : {Unlock::GoodsEngine, Unlock::IronBridges, Unlock::GrandStations}) {
    const NodeView n = node(sim, locked_by(sim, u));
    bool iron = false;
    for (const DeedView& d : n.deeds) iron = iron || (d.kind == DeedKind::Made && d.good == Good::Iron && d.target > 0);
    CHECK(iron);
  }
  // when the selected node opens, the next in tree order is selected (columns left to right, rows top to bottom)
  open_node(sim, kNodeSignalling);
  raw(sim).selected = 0;
  CHECK(sim.exec(SelectNode{kNodeCoal}).ok);
  CHECK(!sim.exec(SelectNode{kNodeBrickStone}).ok);
  CHECK(sim.exec(SelectNode{kNodeNextAge}).ok);  // the gate can be the goal
  // a map without the age keeps step 2a's five
  Sim old = flat(40, 2);
  CHECK(old.exec(SetSandbox{false}).ok);
  CHECK_EQ(research_nodes(old).size(), size_t(5));
  CHECK(node(old, kNodeNextAge).state == NodeState::Later);
  CHECK(node(old, kNodeStrongerEngine).deeds[0].good == Good::Timber);
}

TEST(age_deeds_count_what_was_done) {
  Line l;
  Sim& sim = l.sim;
  detail::State& s = raw(sim);
  // a town of a size: only towns the company serves count
  const uint32_t big = add_town(sim, {30, 50}, 3, {{27, 49}, {28, 49}, {29, 49}, {31, 49}, {32, 49}, {33, 49}, {27, 51},
                                                   {28, 51}, {29, 51}, {31, 51}, {32, 51}, {33, 51}, {30, 53}});
  CHECK_EQ(sim.town(big)->houses, uint32_t(13));
  DeedView dv = node(sim, kNodePassengerService).deeds[1];
  CHECK(dv.kind == DeedKind::TownHouses && dv.target == kDeedPassengerHouses && dv.progress == 0 && !dv.done);
  CHECK(node(sim, kNodeTownSupplies).deeds[1].kind == DeedKind::TownsServed);
  CHECK_EQ(node(sim, kNodeTownSupplies).deeds[1].progress, 0);
  // passengers set down in town B: it is served, its six houses count
  CHECK_EQ(detail::town_takes(s, l.b, Good::Passengers, l.a, 30, false), 30);
  CHECK_EQ(node(sim, kNodePassengerService).deeds[0].progress, 30);
  CHECK_EQ(node(sim, kNodePassengerService).deeds[1].progress, 5);
  CHECK_EQ(node(sim, kNodeTownSupplies).deeds[1].progress, 1);
  // sources served: a camp a train has taken logs from
  dv = node(sim, kNodeCoal).deeds[1];
  CHECK(dv.kind == DeedKind::SourcesServed && dv.works == WorksKind::Camp && dv.progress == 0);
  const uint32_t camp = place_source(sim, WorksKind::Camp, {8, 24});
  for (int i = 0; i < 60; ++i) sim.step();
  CHECK(waiting(sim, l.a, Good::Logs) > 0);
  const uint32_t t = l.train(VehicleKind::LogWagon, 1);
  CHECK(run_until(sim, 3000, [&] { return load_of(sim, t) > 0; }));
  WorksView cv;
  CHECK(works_view(sim, camp, cv));
  CHECK(cv.served);
  CHECK_EQ(node(sim, kNodeCoal).deeds[1].progress, 1);
  // the gate: every other node open, iron made, a served city; nothing less opens it
  for (uint32_t id : {kNodeSignalling, kNodeStrongerEngine, kNodeBridgesTunnels, kNodeCoal, kNodePassengerService,
                      kNodeTownSupplies, kNodeIron, kNodeGoodsEngine})
    open_node(sim, id);
  s.made[size_t(Good::Iron)] = kDeedGateIron;
  s.towns[1].houses = kCityHouses;  // town B, served
  for (int i = 0; i < 60; ++i) sim.step();
  NodeView gate = node(sim, kNodeNextAge);
  CHECK(gate.state != NodeState::Open);
  CHECK(gate.deeds[2].kind == DeedKind::NodesOpen && gate.deeds[2].target == 9 && gate.deeds[2].progress == 8);
  CHECK(gate.deeds[0].done && gate.deeds[1].done && !gate.deeds[2].done);
  CHECK(!age_closed(sim) && age_closed_tick(sim) == 0);
  open_node(sim, kNodeGrand);
  for (int i = 0; i < 60; ++i) sim.step();
  CHECK(node(sim, kNodeNextAge).state == NodeState::Open);
  // 3: the age turns in the gate's tick: the second age's gate is the present one now
  CHECK(has_event(sim, ChainEventKind::AgeClosed) && has_event(sim, ChainEventKind::AgeBegan));
  CHECK_EQ(age_number(sim), 2);
  CHECK(age_closed(sim) && age_closed_tick(sim) != 0);  // the first age's gate, as in step 2b
  CHECK(!present_age_closed(sim) && present_age_closed_tick(sim) == 0);
  const AgeTotals tot = age_totals(sim, 1);
  CHECK_EQ(tot.nodes_open, 10);
  CHECK_EQ(tot.nodes_total, 10);
  CHECK(tot.made[size_t(Good::Passengers)] == 30 && tot.largest_houses == kCityHouses);
  // the game goes on: trains run, nothing is locked
  CHECK(locked_by(sim, Unlock::NextAge) == 0);
  for (int i = 0; i < 300; ++i) sim.step();
}

TEST(age_costs_and_locks_in_three_goods) {
  Sim sim = flat(80, 2);
  make_age(sim);
  set_stock(sim, Good::Timber, 5000);
  // stations: up to ten tiles from the start; more with Passenger service; past 32 with the last node, in iron
  CHECK_EQ(max_station_tiles(sim), kStationTilesStart);
  const Outcome s10 = sim.exec(BuildStation{{10, 10}, {14, 11}, Axis::X});  // 2 x 5
  CHECK(s10.ok && s10.cost.size() == 1 && s10.cost[0].good == Good::Timber && s10.cost[0].amount == 2 * kCostStationTile);
  Outcome big = sim.test(BuildStation{{10, 12}, {14, 12}, Axis::X});  // 15 tiles
  CHECK(!big.ok && big.reason == Reason::Locked && big.locked_by == kNodePassengerService);
  CHECK(!big.platforms_added.empty());  // the ghost is still drawn
  open_node(sim, kNodePassengerService);
  CHECK_EQ(max_station_tiles(sim), kStationTilesBig);
  big = sim.exec(BuildStation{{10, 12}, {14, 14}, Axis::X});  // 25 tiles
  CHECK(big.ok && big.cost.size() == 1 && big.cost[0].amount == 15 * kCostStationTile);
  Outcome grand = sim.test(BuildStation{{10, 15}, {14, 16}, Axis::X});  // 35 tiles
  CHECK(!grand.ok && grand.reason == Reason::Locked && grand.locked_by == kNodeGrand);
  open_node(sim, kNodeGrand);
  grand = sim.test(BuildStation{{10, 15}, {14, 16}, Axis::X});
  CHECK(!grand.ok && grand.reason == Reason::NotEnoughGoods);
  CHECK(grand.missing.size() == 1 && grand.missing[0].good == Good::Iron && grand.missing[0].need == 3 * kCostGrandStationTile);
  set_stock(sim, Good::Iron, 1000);
  grand = sim.exec(BuildStation{{10, 15}, {14, 16}, Axis::X});
  CHECK(grand.ok);
  int64_t timber = 0, iron = 0;
  for (const GoodAmount& a : grand.cost) (a.good == Good::Timber ? timber : iron) += a.amount;
  CHECK_EQ(timber, 7 * kCostStationTile);  // tiles 26 to 32
  CHECK_EQ(iron, 3 * kCostGrandStationTile);  // tiles 33 to 35
  CHECK_EQ(stock(sim, Good::Iron), 1000 - iron);
  CHECK(sim.undo().ok);  // undo gives both back
  CHECK_EQ(stock(sim, Good::Iron), 1000);
  // bridges: up to four tiles open; up to ten with Bridges and tunnels, in timber; longer with the last node, in iron
  Sim b = flat(80, 2);
  make_age(b);
  set_stock(b, Good::Timber, 5000);
  for (int x = 22; x <= 38; ++x) set_point(b, x, 30, 1), set_point(b, x, 31, 1);  // a long hollow to bridge
  open_node(b, kNodeBridgesTunnels);
  const Outcome long_b = b.test(BuildBridge{{20, 30}, {29, 30}});  // ten tiles head to head
  CHECK(long_b.ok && long_b.cost.size() == 1 && long_b.cost[0].good == Good::Timber &&
        long_b.cost[0].amount == 8 * kCostLongBridgeSpan);
  Outcome iron_b = b.test(BuildBridge{{20, 30}, {31, 30}});  // twelve
  CHECK(!iron_b.ok && iron_b.reason == Reason::Locked && iron_b.locked_by == kNodeGrand);
  open_node(b, kNodeGrand);
  iron_b = b.test(BuildBridge{{20, 30}, {31, 30}});
  CHECK(!iron_b.ok && iron_b.reason == Reason::NotEnoughGoods && iron_b.missing[0].good == Good::Iron);
  set_stock(b, Good::Iron, 500);
  iron_b = b.exec(BuildBridge{{20, 30}, {31, 30}});
  CHECK(iron_b.ok && iron_b.cost.size() == 1 && iron_b.cost[0].good == Good::Iron &&
        iron_b.cost[0].amount == 10 * kCostIronBridgeSpan);
  CHECK_EQ(stock(b, Good::Timber), 5000);
  // trains: six wagons from the start, more with A goods engine; the goods engine costs iron
  Coal c;
  Sim& t = c.sim;
  set_stock(t, Good::Timber, 5000);
  CHECK_EQ(max_wagons(t), kWagonsStart);
  const uint32_t tr = t.exec(BuyVehicle{c.depot, VehicleKind::TankEngine}).train;
  for (int i = 0; i < kWagonsStart; ++i) CHECK(t.exec(BuyVehicle{c.depot, VehicleKind::Coach}).train == tr);
  Outcome seventh = t.test(BuyVehicle{c.depot, VehicleKind::Coach});
  CHECK(!seventh.ok && seventh.reason == Reason::Locked && seventh.locked_by == kNodeGoodsEngine);
  Outcome goods = t.test(BuyVehicle{c.depot, VehicleKind::GoodsEngine});
  CHECK(!goods.ok && goods.reason == Reason::Locked && goods.locked_by == kNodeGoodsEngine);
  CHECK(vehicle_locked_by(t, VehicleKind::GoodsEngine) == kNodeGoodsEngine);
  open_node(t, kNodeGoodsEngine);
  CHECK_EQ(max_wagons(t), kMaxWagons);
  CHECK(t.exec(BuyVehicle{c.depot, VehicleKind::Coach}).train == tr);
  goods = t.test(BuyVehicle{c.depot, VehicleKind::GoodsEngine});
  CHECK(!goods.ok && goods.reason == Reason::NotEnoughGoods && goods.missing[0].good == Good::Iron &&
        goods.missing[0].need == kCostGoodsEngine && goods.missing[0].have == 0);
  CHECK(vehicle_cost(t, VehicleKind::GoodsEngine).size() == 1 && vehicle_cost(t, VehicleKind::GoodsEngine)[0].good == Good::Iron);
  set_stock(t, Good::Iron, kCostGoodsEngine + 5);
  goods = t.exec(BuyVehicle{c.depot, VehicleKind::GoodsEngine});
  CHECK(goods.ok);
  CHECK_EQ(stock(t, Good::Iron), 5);
  // a clone of a goods-engine train costs its engine again
  const Outcome clone = t.test(CloneTrain{goods.train, 0});
  CHECK(!clone.ok && clone.reason == Reason::NotEnoughGoods);
  // in a sandbox everything is open and free
  CHECK(t.exec(SetSandbox{true}).ok);
  CHECK(t.test(BuyVehicle{c.depot, VehicleKind::GoodsEngine}).ok);
  CHECK(t.test(BuyVehicle{c.depot, VehicleKind::GoodsEngine}).cost.empty());
  CHECK_EQ(max_wagons(t), kMaxWagons);
}

// ---- saving (docs/rules/20-the-first-age.md, "Saving") ----

#include "save_2a_fixture.h"

namespace {
std::vector<uint8_t> save_2a() {
  std::vector<uint8_t> b;
  auto nib = [](char c) { return uint8_t(c <= '9' ? c - '0' : c - 'a' + 10); };
  for (const char* line : wbt::kSave2aHex)
    for (size_t i = 0; line[i] && line[i + 1]; i += 2) b.push_back(uint8_t(nib(line[i]) << 4 | nib(line[i + 1])));
  return b;
}
}  // namespace

TEST(age_a_save_of_step_2a_loads_and_plays_on) {
  const std::vector<uint8_t> bytes = save_2a();
  CHECK_EQ(bytes.size(), size_t(11178));
  Sim sim;
  CHECK(sim.load(bytes));
  // it is the game it was: step 2a's rules, its stock, its research, its train in the middle of loading
  CHECK(!age_rules(sim) && !sandbox(sim));
  CHECK_EQ(sim.tick(), uint64_t(18838));
  CHECK_EQ(stock(sim, Good::Logs), 269);
  CHECK_EQ(stock(sim, Good::Timber), 120);
  CHECK_EQ(research_nodes(sim).size(), size_t(5));
  CHECK(node(sim, kNodeSignalling).state == NodeState::Open);
  CHECK(node(sim, kNodeStrongerEngine).state == NodeState::Selected);
  CHECK_EQ(node(sim, kNodeStrongerEngine).deeds[0].progress, 240);
  CHECK(node(sim, kNodeNextAge).state == NodeState::Later);
  const TrainCargo c1 = train_cargo(sim, 1);
  CHECK(c1.vehicles.size() == 4 && c1.vehicles[1].amount == 19 && c1.vehicles[2].amount == 5 && c1.loading);
  CHECK_EQ(works(sim).size(), size_t(2));
  CHECK_EQ(stock_strip(sim).size(), size_t(1));
  for (const Town& tw : sim.towns()) CHECK(growth(sim, tw.id).sites.empty());
  const SaveInfo info = save_info(bytes);
  CHECK(info.ok && info.format == 3 && !info.age && !info.sandbox && info.ticks == 18838);
  CHECK(info.trains == 2 && info.stations == 2 && info.w == 48 && info.h == 48 && info.seed == 4);
  CHECK(info.nodes_open == 1 && info.nodes_total == 3);
  CHECK(info.stock.size() == 1 && info.stock[0].good == Good::Timber && info.stock[0].amount == 120);
  // it plays on exactly as step 2a's build did from there: the same goods, the same stops, nine thousand ticks later
  for (int i = 0; i < 9000; ++i) sim.step();
  CHECK_EQ(stock(sim, Good::Logs), 360);
  CHECK_EQ(stock(sim, Good::Timber), 188);
  CHECK_EQ(node(sim, kNodeStrongerEngine).deeds[0].progress, 308);
  CHECK_EQ(sim.train(1).stops, uint32_t(12));
  CHECK_EQ(load_of(sim, 1), 0);
  // towns stand still and nobody waits on a platform: no first age here
  CHECK_EQ(waiting(sim, 1, Good::Passengers), 0);
  // saved by this build it loads to the same game
  Sim again;
  CHECK(again.load(sim.save()));
  CHECK_EQ(again.state_hash(), sim.state_hash());
  CHECK(!age_rules(again));
}

TEST(age_save_info_and_bad_bytes) {
  Line l;
  Sim& sim = l.sim;
  for (int i = 0; i < 3 * kPassengerTicksPerHouse; ++i) sim.step();
  l.train(VehicleKind::Coach, 2);
  open_node(sim, kNodeCoal);
  set_stock(sim, Good::Timber, 321);
  set_stock(sim, Good::Coal, 45);
  detail::town_points(raw(sim), l.ta, 500);
  for (int i = 0; i < 4000; ++i) sim.step();
  const std::vector<uint8_t> bytes = sim.save();
  const SaveInfo info = save_info(bytes);
  CHECK(info.ok && info.format == kSaveFormat && info.age && !info.sandbox && !info.age_closed);
  CHECK_EQ(info.ticks, sim.tick());
  CHECK(info.trains == 1 && info.stations == 2 && info.towns == 2);
  CHECK(info.nodes_open == 1 && info.nodes_total == 10 && info.age_number == 1);
  CHECK(info.stock.size() == 3 && info.stock[0].amount == 321 && info.stock[1].amount == 45 && info.stock[2].amount == 0);
  CHECK(!info.largest_town.empty() && info.largest_houses >= 6);
  // bad bytes: refused, never a crash, the game it was is untouched
  CHECK(!save_info(nullptr, 0).ok);
  Sim other;
  other.new_game(5, 32, 32);
  const uint64_t before = other.state_hash();
  detail::Rng rng;
  rng.seed(99);
  int refused = 0;
  for (int k = 0; k < 300; ++k) {  // cut short anywhere
    const size_t n = size_t(rng.below(uint32_t(bytes.size())));
    if (!other.load(bytes.data(), n)) ++refused;
    else other.new_game(5, 32, 32);
  }
  CHECK_EQ(refused, 300);
  CHECK_EQ(other.state_hash(), before);
  for (int k = 0; k < 400; ++k) {  // a byte changed anywhere: it loads or it does not; either way nothing breaks
    std::vector<uint8_t> b = bytes;
    b[size_t(rng.below(uint32_t(b.size())))] ^= uint8_t(1u << rng.below(8));
    Sim t;
    if (t.load(b))
      for (int i = 0; i < 30; ++i) t.step();
  }
  // bytes after the last block are refused (a save is exactly its blocks)
  std::vector<uint8_t> longer = bytes;
  longer.push_back(0);
  CHECK(!other.load(longer));
  // the age block can grow at its end in a later build: an older reader skips what it does not know
  const std::string tag = "AGE3";
  auto it = std::search(longer.begin(), longer.end(), tag.begin(), tag.end());
  CHECK(it != longer.end());
  if (it != longer.end()) {
    const size_t at = size_t(it - longer.begin()) + 4;
    const uint32_t len = uint32_t(longer[at]) | uint32_t(longer[at + 1]) << 8 | uint32_t(longer[at + 2]) << 16 |
                         uint32_t(longer[at + 3]) << 24;
    CHECK_EQ(at + 4 + len, bytes.size());  // the last block, its length in its header
    const uint32_t grown = len + 1;
    for (int i = 0; i < 4; ++i) longer[at + size_t(i)] = uint8_t(grown >> (8 * i));
    Sim t;
    CHECK(t.load(longer));
    CHECK_EQ(t.state_hash(), sim.state_hash());
  }
}

// ---- round 2: towns that grow like towns (docs/rules/19-passengers-and-towns.md) ----

TEST(age_town_rebuilds_its_centre_as_it_climbs) {
  Line l;
  Sim& sim = l.sim;
  detail::State& s = raw(sim);
  detail::town_points(s, l.ta, 400000);
  // a hamlet rebuilds nothing; the count of houses never falls while it grows
  uint32_t last = sim.town(l.ta)->houses;
  bool fell = false, rebuilt_as_hamlet = false;
  for (int i = 0; i < 120000 && sim.town(l.ta)->houses < kTownHouses + 12; ++i) {
    sim.step();
    const uint32_t h = sim.town(l.ta)->houses;
    fell = fell || h < last;
    last = h;
    if (sim.town(l.ta)->size == TownSize::Hamlet && has_event(sim, ChainEventKind::HouseRebuilt)) rebuilt_as_hamlet = true;
    if (i % 600 == 0) {  // a rebuild's site is a site of its own kind and is no new house
      const TownGrowth g = growth(sim, l.ta);
      if (!g.sites.empty() && g.sites[0].kind == SiteKind::Rebuild) CHECK(sim.tile(g.sites[0].tile).house.site);
    }
  }
  CHECK(!fell && !rebuilt_as_hamlet);
  CHECK(sim.town(l.ta)->size == TownSize::Town);
  // the six cottages it began with stood in the middle: most are terraces, shops or landmarks now
  int still_cottage = 0, landmarks[kHouseKindCount] = {};
  for (int x : {7, 8, 9, 11, 12, 13})
    if (sim.tile({x, 29}).house.house && sim.tile({x, 29}).house.kind == HouseKind::Cottage) ++still_cottage;
  CHECK(still_cottage <= 2);
  int dense = 0, houses = 0;
  for (TileXY t : sim.town_tiles(l.ta)) {
    const TileInfo ti = sim.tile(t);
    if (ti.kind != TileKind::House) continue;
    ++houses;
    ++landmarks[size_t(ti.house.kind)];
    if (std::max(std::abs(t.x - 10), std::abs(t.y - 30)) <= 2 &&
        (ti.house.kind == HouseKind::Terrace || ti.house.kind == HouseKind::Shop))
      ++dense;
  }
  CHECK(dense >= 4);
  // what a town has: one church, an inn, a town hall and its square
  CHECK_EQ(landmarks[size_t(HouseKind::Church)], 1);
  CHECK_EQ(landmarks[size_t(HouseKind::Inn)], 1);
  CHECK_EQ(landmarks[size_t(HouseKind::TownHall)], 1);
  CHECK_EQ(landmarks[size_t(HouseKind::Square)], 1);
  CHECK(has_event(sim, ChainEventKind::HouseRebuilt));
  CHECK(landmarks[size_t(HouseKind::Cottage)] + landmarks[size_t(HouseKind::Farmhouse)] > 0);  // the edge stays low
  // the town's count is its house tiles (a rebuild adds none)
  CHECK_EQ(uint32_t(houses), sim.town(l.ta)->houses);
  // streets in the town's own manner: not every row of the grid is built
  int road_rows = 0;
  for (int y = 14; y <= 46; ++y) {
    int n = 0;
    for (int x = 0; x < 30; ++x) n += sim.tile({x, y}).kind == TileKind::Road && sim.tile({x, y}).road.town == l.ta ? 1 : 0;
    road_rows += n >= 4 ? 1 : 0;
  }
  CHECK(road_rows >= 1 && road_rows <= 5);
  // the same after a save in the middle of it all
  Sim other;
  CHECK(other.load(sim.save()));
  CHECK_EQ(other.state_hash(), sim.state_hash());
  for (int i = 0; i < 6000; ++i) {
    sim.step();
    other.step();
  }
  CHECK_EQ(other.state_hash(), sim.state_hash());
}

// ---- round 2: fuel that is felt (docs/rules/18-fuel.md) ----

TEST(age_a_coal_train_that_stops_brings_the_warning_then_the_crawl) {
  // Round 3: engines in steam burn by time. One pit and its coal train (row 10); two tender engines with five wagons
  // each on lines of their own: one working up and down (row 30), one waiting at a platform for a full load that
  // never comes (row 40): the playtest's log train.
  Coal c;
  Sim& sim = c.sim;
  open_node(sim, kNodeCoal);
  open_node(sim, kNodeStrongerEngine);
  set_stock(sim, Good::Timber, 9000);
  set_stock(sim, Good::Coal, 3000);
  const uint32_t coal = c.train(VehicleKind::TankEngine, VehicleKind::CoalWagon, 3);
  auto line = [&](int row, VehicleKind wagon, bool full) {
    const uint32_t a = sim.exec(BuildStation{{5, row}, {8, row}, Axis::X}).station;
    CHECK(build(sim, 9, row, Piece::WE, 40, row).ok);
    const uint32_t b = sim.exec(BuildStation{{41, row}, {44, row}, Axis::X}).station;
    const uint32_t dep = sim.exec(BuildDepot{{12, row + 1}, Edge::S}).depots_added.front().id;
    const uint32_t t = sim.exec(BuyVehicle{dep, VehicleKind::TenderEngine}).train;
    for (int i = 0; i < 5; ++i) CHECK(sim.exec(BuyVehicle{dep, wagon}).train == t);
    CHECK(sim.exec(AddOrder{t, -1, OrderKind::Station, a}).ok);
    CHECK(sim.exec(AddOrder{t, -1, OrderKind::Station, b}).ok);
    if (full) CHECK(sim.exec(SetOrderFullLoad{t, 0, true}).ok);
    CHECK(sim.exec(StartStopTrain{t, false}).ok);
    return t;
  };
  const uint32_t busy = line(30, VehicleKind::Coach, false);
  const uint32_t waits = line(40, VehicleKind::LogWagon, true);  // no logs ever wait there: it stands for ever
  const int32_t rate = kFuelTenderPerMinute + 5 / kFuelWagonsPerCoal;  // 9 a minute each
  CHECK_EQ(train_fuel(sim, busy).per_minute, rate);
  CHECK_EQ(train_fuel(sim, waits).per_minute, rate);
  for (int i = 0; i < 3600; ++i) sim.step();
  CHECK(train_cargo(sim, waits).waiting_full_load && sim.train(waits).standing);
  CHECK(train_fuel(sim, waits).in_steam);
  // the waiting engine burns exactly what the working one does; the card's numbers are exact
  const int64_t b0 = train_fuel(sim, busy).burnt, w0 = train_fuel(sim, waits).burnt;
  const int64_t l0 = age_totals(sim).made[size_t(Good::Coal)];
  for (int i = 0; i < 18000; ++i) sim.step();  // ten game minutes
  const int64_t busy10 = train_fuel(sim, busy).burnt - b0, waits10 = train_fuel(sim, waits).burnt - w0;
  const int64_t load10 = age_totals(sim).made[size_t(Good::Coal)] - l0;
  CHECK(busy10 >= 10 * rate - 1 && busy10 <= 10 * rate + 1);
  CHECK(waits10 >= 10 * rate - 1 && waits10 <= 10 * rate + 1);
  CHECK_EQ(fuel(sim).burn_per_minute, 2 * rate);
  CHECK_EQ(fuel(sim).in_steam, 2);
  // one pit's train keeps two tender engines in steam with a little to spare; a third would not be kept
  CHECK(load10 >= 2 * 10 * rate && load10 <= 2 * 10 * rate + 60);
  CHECK(load10 < 3 * 10 * rate);
  // a normal stock, about 300; the coal train stops
  set_stock(sim, Good::Coal, 300);
  for (int i = 0; i < 30; ++i) sim.step();
  CHECK(!fuel(sim).low);
  CHECK(fuel(sim).minutes_left >= 15 && fuel(sim).minutes_left <= 17);
  CHECK(sim.exec(StartStopTrain{coal, true}).ok);
  int low_at = -1, crawl_busy = -1, crawl_waits = -1;
  for (int i = 0; i < 54000 && (crawl_busy < 0 || crawl_waits < 0); ++i) {
    sim.step();
    if (low_at < 0 && fuel(sim).low) low_at = i;
    if (crawl_busy < 0 && train_fuel(sim, busy).crawling) crawl_busy = i;
    if (crawl_waits < 0 && train_fuel(sim, waits).crawling) crawl_waits = i;
  }
  // the warning after ten to fifteen minutes, the crawl a few minutes later, for the waiting train as for the working one
  CHECK(low_at >= 10 * 1800 && low_at <= 15 * 1800);
  CHECK(crawl_busy >= low_at + 3 * 1800 && crawl_busy <= low_at + 6 * 1800);
  CHECK(crawl_waits >= low_at + 3 * 1800 && crawl_waits <= low_at + 6 * 1800);
  CHECK(has_event(sim, ChainEventKind::CoalLow) && has_event(sim, ChainEventKind::CoalOut));
  CHECK(stock_strip(sim)[1].low && fuel(sim).out && fuel(sim).minutes_left == 0);
  // it never stops: the crawling train still reaches its stations
  const uint32_t stops = sim.train(busy).stops;
  for (int i = 0; i < 9000; ++i) sim.step();
  CHECK(sim.train(busy).stops > stops);
  CHECK_EQ(stock(sim, Good::Coal), 0);
  // the coal train runs again: the crawl ends with its next load
  CHECK(sim.exec(StartStopTrain{coal, false}).ok);
  CHECK(run_until(sim, 9000, [&] {
    return !train_fuel(sim, busy).crawling && !train_fuel(sim, waits).crawling && has_event(sim, ChainEventKind::CoalBack);
  }));
  // stopped by the player, or in its depot, an engine burns nothing
  set_stock(sim, Good::Coal, 500);
  CHECK(sim.exec(StartStopTrain{waits, true}).ok);
  CHECK(sim.exec(StartStopTrain{coal, true}).ok);
  CHECK(!train_fuel(sim, waits).in_steam);
  const int64_t w1 = train_fuel(sim, waits).burnt;
  CHECK(sim.exec(SendToDepot{busy}).ok);
  CHECK(run_until(sim, 9000, [&] { return sim.train(busy).depot != 0; }));
  const int64_t b1 = train_fuel(sim, busy).burnt, c1 = stock(sim, Good::Coal);
  for (int i = 0; i < 3600; ++i) sim.step();
  CHECK_EQ(train_fuel(sim, waits).burnt, w1);
  CHECK_EQ(train_fuel(sim, busy).burnt, b1);
  CHECK_EQ(stock(sim, Good::Coal), c1);
  CHECK(fuel(sim).in_steam == 0 && fuel(sim).burn_per_minute == 0 && fuel(sim).minutes_left == -1 && !fuel(sim).low);
  // the tank engine on the coal line never burnt a thing
  CHECK_EQ(train_fuel(sim, coal).burnt, 0);
  // a save in the middle of it all loads to the same game
  CHECK(sim.exec(StartStopTrain{waits, false}).ok);
  for (int i = 0; i < 777; ++i) sim.step();
  Sim other;
  CHECK(other.load(sim.save()));
  CHECK_EQ(other.state_hash(), sim.state_hash());
  for (int i = 0; i < 3000; ++i) {
    sim.step();
    other.step();
  }
  CHECK_EQ(other.state_hash(), sim.state_hash());
}

// ---- round 2: no dead ends, and the next step (docs/rules/17-research.md) ----

TEST(age_no_deed_asks_for_more_than_the_map_has) {
  // a map with one camp, no towns, no pit, no mine: every deed can still be met (those that cannot be are not asked)
  Sim sim = flat(40, 2);
  make_age(sim);
  place_source(sim, WorksKind::Camp, {5, 12});
  for (const NodeView& n : research_nodes(sim)) {
    if (n.state == NodeState::Later) continue;
    for (const DeedView& d : n.deeds) {
      if (d.kind == DeedKind::SourcesServed) CHECK_EQ(d.target, 1);  // one camp is all there is
      if (d.kind == DeedKind::Carried || d.kind == DeedKind::TownsServed || d.kind == DeedKind::TownHouses ||
          d.kind == DeedKind::TownsLinked)
        CHECK(d.target == 0 && d.done);  // no towns: no passengers to ask for
      if (d.kind == DeedKind::Made && (d.good == Good::Coal || d.good == Good::Iron)) CHECK(d.target == 0 && d.done);
    }
  }
  // with one town alone passengers have nowhere to get off: still not asked
  add_town(sim, {25, 25}, 3, {{24, 24}, {26, 24}});
  CHECK(node(sim, kNodePassengerService).deeds[0].done);
  CHECK_EQ(node(sim, kNodeStrongerEngine).deeds[1].target, 1);  // one town to link
  // two towns: asked
  add_town(sim, {12, 30}, 2, {{11, 29}, {13, 29}});
  CHECK(!node(sim, kNodePassengerService).deeds[0].done);
  CHECK_EQ(node(sim, kNodeTownSupplies).deeds[1].target, 2);
  // on the game's maps everything is asked in full
  MapOptions o;
  o.towns = o.rivers = o.fields = o.camps = o.mines = true;
  Sim real;
  real.new_game(1, 128, 128, o);
  CHECK_EQ(node(real, kNodeCoal).deeds[1].target, kDeedCoalCamps);
  CHECK_EQ(node(real, kNodeIron).deeds[0].target, kDeedIronCoal);
  CHECK_EQ(node(real, kNodeNextAge).deeds[1].target, int64_t(kCityHouses));
}

TEST(age_next_step_points_at_the_nearest_thing_to_do) {
  MapOptions o;
  o.towns = o.rivers = o.fields = o.camps = o.mines = true;
  Sim sim;
  sim.new_game(1, 128, 128, o);
  // a fresh game: Signalling wants timber: no sawmill yet
  NextStep st = next_step(sim, kNodeSignalling);
  CHECK(st.kind == StepKind::PlaceWorks && st.works_kind == WorksKind::Sawmill && st.deed == 0);
  CHECK(std::strcmp(step_key(st.kind), "step_place_works") == 0);
  std::vector<NextStep> all = next_steps(sim, kNodeSignalling);
  CHECK(all.size() == 2 && all[1].kind == StepKind::BuyTrain && all[1].need == 2);
  // Coal: timber, and two camps to serve: the nearest camp to the middle of the map
  all = next_steps(sim, kNodeCoal);
  CHECK(all.size() == 2 && all[1].kind == StepKind::ServeSource && all[1].works_kind == WorksKind::Camp);
  CHECK(sim.tile(all[1].tile).kind == TileKind::Works);
  // the engine's coal: the pits sleep: first the Coal node
  st = next_step(sim, kNodeStrongerEngine);
  CHECK(st.kind == StepKind::OpenNode && st.other_node == kNodeCoal);
  // passengers: no town has a station: the nearest town
  st = next_step(sim, kNodePassengerService);
  CHECK(st.kind == StepKind::LinkTown && st.town != 0 && st.tile == sim.town(st.town)->centre);
  // the first line of the pace model: a station by camp 1, a sawmill, a train: the camp is reached, then served
  CHECK(sim.exec(BuildStation{{61, 88}, {64, 88}, Axis::X}).ok);
  CHECK(build(sim, 65, 88, Piece::WE, 82, 88).ok);
  CHECK(sim.exec(BuildStation{{83, 88}, {86, 88}, Axis::X}).ok);
  all = next_steps(sim, kNodeCoal);
  CHECK(all.size() == 2 && all[1].kind == StepKind::RunTrain && all[1].works == 1);  // a station reaches camp 1
  CHECK(sim.exec(BuildWorks{{82, 89}, WorksKind::Sawmill, false}).ok);
  st = next_step(sim, kNodeSignalling);
  CHECK(st.kind == StepKind::RunTrain && st.works == 1);  // a sawmill stands; no camp is served yet
  const uint32_t dep = sim.exec(BuildDepot{{67, 89}, Edge::S}).depots_added.front().id;
  const uint32_t t = sim.exec(BuyVehicle{dep, VehicleKind::TankEngine}).train;
  for (int i = 0; i < 3; ++i) CHECK(sim.exec(BuyVehicle{dep, VehicleKind::LogWagon}).train == t);
  CHECK(sim.exec(AddOrder{t, -1, OrderKind::Station, 1}).ok);
  CHECK(sim.exec(AddOrder{t, -1, OrderKind::Station, 2}).ok);
  CHECK(sim.exec(StartStopTrain{t, false}).ok);
  for (int i = 0; i < 3000; ++i) sim.step();
  st = next_step(sim, kNodeSignalling);
  CHECK(st.kind == StepKind::Wait && st.good == Good::Timber && st.have > 0 && st.need == kDeedSignallingTimber);
  CHECK(st.works != 0 && st.works_kind == WorksKind::Camp);  // another camp would speed it up: the nearest unserved
  // Coal's second deed now points at the next camp, not the one served
  all = next_steps(sim, kNodeCoal);
  CHECK(all.back().kind == StepKind::ServeSource && all.back().works != 1 && all.back().have == 1);
  // the gate: the nodes before it
  all = next_steps(sim, kNodeNextAge);
  bool nodes = false;
  for (const NextStep& x : all) nodes = nodes || (x.kind == StepKind::OpenNode && x.other_node != 0);
  CHECK(nodes);
  // an open node and a sandbox have no next step
  CHECK(sim.exec(SetSandbox{true}).ok);
  CHECK(next_steps(sim, kNodeCoal).empty());
  CHECK(next_step(sim, kNodeCoal).kind == StepKind::None);
}
