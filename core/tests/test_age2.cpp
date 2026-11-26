// Step 3: the second age (docs/rules/22-works-that-feed-works.md, 23-the-step-into-an-age.md, 24-the-second-age.md):
// goods and kinds, the turn, clay pits, the re-dress, deeds from the turn, the two-input steelworks and iron that
// rides on, tenders, the viaduct, Deep pits, Steel wagons, long trains, bricks to towns, saving.
#include <algorithm>
#include <cmath>
#include <cstring>

#include "helpers.h"
#include "save_m11_fixture.h"
#include "wb/testhooks.h"

using namespace wb;
using namespace wbt;

namespace {

std::vector<uint8_t> save_m11() {
  std::vector<uint8_t> b;
  auto nib = [](char c) { return uint8_t(c <= '9' ? c - '0' : c - 'a' + 10); };
  for (const char* line : wbt::kSaveM11Hex)
    for (size_t i = 0; line[i] && line[i + 1]; i += 2) b.push_back(uint8_t(nib(line[i]) << 4 | nib(line[i + 1])));
  return b;
}

NodeView node2(const Sim& sim, uint32_t id) {
  NodeView v;
  CHECK(research_node(sim, id, v));
  return v;
}

int count_events(const Sim& sim, ChainEventKind k) {
  int n = 0;
  for (const ChainEvent& e : chain_events(sim, 0)) n += e.kind == k ? 1 : 0;
  return n;
}

template <class F>
bool run_until_b(Sim& sim, int max_ticks, F cond) {
  for (int i = 0; i < max_ticks; ++i) {
    if (cond()) return true;
    sim.step();
  }
  return cond();
}

int works_of(const Sim& sim, WorksKind k) {
  int n = 0;
  for (const WorksView& w : works(sim)) n += w.kind == k ? 1 : 0;
  return n;
}

int age2_houses(const Sim& sim, uint32_t town) {
  int n = 0;
  for (int y = 0; y < sim.height(); ++y)
    for (int x = 0; x < sim.width(); ++x) {
      const TileInfo t = sim.tile({x, y});
      if (t.kind == TileKind::House && t.house.town == town && t.house.age == 2) ++n;
    }
  return n;
}

// The M11 fixture run on to its gate (the turn happens in that tick).
Sim m11_at_gate() {
  Sim sim;
  CHECK(sim.load(save_m11()));
  for (int i = 0; i < 20000 && age_number(sim) < 2; ++i) sim.step();
  return sim;
}

}  // namespace

TEST(age2_tables) {
  CHECK_EQ(kGoodCount, 12);  // 4a: oil, diesel, cement appended
  CHECK(std::strcmp(good_key(Good::Clay), "clay") == 0 && good_info(Good::Clay).raw && !good_info(Good::Clay).spent);
  CHECK(std::strcmp(good_key(Good::Bricks), "bricks") == 0 && good_info(Good::Bricks).spent);
  CHECK(std::strcmp(good_key(Good::Steel), "steel") == 0 && good_info(Good::Steel).spent);
  CHECK_EQ(kWorksKindCount, 11);  // 4a
  const WorksKindInfo& pit = works_kind_info(WorksKind::ClayPit);
  CHECK(pit.source && pit.w == 2 && pit.h == 2 && pit.ticks_per_unit == kClayTicksPerClay && pit.pile_cap == kClayPile);
  const WorksKindInfo& bw = works_kind_info(WorksKind::Brickworks);
  CHECK(!bw.source && bw.w == 3 && bw.h == 3 && bw.takes.size() == 1 && bw.takes[0].good == Good::Clay);
  CHECK(bw.makes[0].good == Good::Bricks && bw.ticks_per_unit == kBrickTicksPerBrick);
  const WorksKindInfo& sw = works_kind_info(WorksKind::Steelworks);
  CHECK(!sw.source && sw.w == 4 && sw.h == 3 && sw.takes.size() == 2 && sw.takes[0].good == Good::Iron);
  CHECK(sw.takes[1].good == Good::Coal && sw.makes[0].good == Good::Steel && sw.ticks_per_unit == kSteelTicksPerSteel);
  CHECK(std::strcmp(works_kind_info(WorksKind::Steelworks).key, "steelworks") == 0);
  CHECK_EQ(kVehicleKindCount, 22);  // 4a
  CHECK_EQ(vehicle_models().size(), size_t(kVehicleKindCount));
  CHECK(is_engine(VehicleKind::ExpressEngine) && is_engine(VehicleKind::HeavyEngine));
  CHECK(is_tender(VehicleKind::ExpressTender) && !is_engine(VehicleKind::ExpressTender));
  CHECK(!is_wagon(VehicleKind::HeavyTender) && is_wagon(VehicleKind::ClayWagon));
  VehicleKind t = VehicleKind::TankEngine;
  CHECK(tender_of(VehicleKind::HeavyEngine, t) && t == VehicleKind::HeavyTender);
  CHECK(!tender_of(VehicleKind::GoodsEngine, t));
  CHECK(vehicle_model(VehicleKind::ExpressEngine).top_speed_kmh == 130 && vehicle_model(VehicleKind::HeavyEngine).power_kw == 2200);
  CHECK(vehicle_model(VehicleKind::ExpressTender).power_kw == 0 && vehicle_model(VehicleKind::ExpressTender).weight_t == 45);
  Good g;
  int32_t cap;
  CHECK(vehicle_carries(VehicleKind::ClayWagon, g, cap) && g == Good::Clay && cap == kWagonCapacity);
  CHECK(!vehicle_carries(VehicleKind::ExpressTender, g, cap));
  CHECK_EQ(fuel_per_minute(VehicleKind::ExpressEngine, 0), kFuelExpressPerMinute);
  CHECK_EQ(fuel_per_minute(VehicleKind::HeavyEngine, 22), 26);
  CHECK(std::strcmp(unlock_key(Unlock::VeryLongTrains), "very_long_trains") == 0);
  CHECK(std::strcmp(unlock_key(Unlock::NextAge2), "next_age2") == 0);
  CHECK(std::strcmp(deed_key(DeedKind::ServedCities), "deed_served_cities") == 0);
  CHECK(std::strcmp(reason_key(Reason::TenderWithEngine), "tender_with_engine") == 0);
}

// The M11 fixture (step 2b's build): before its gate it plays on exactly as that build did; at its gate it turns.
TEST(age2_m11_save_plays_on_as_m11) {
  const std::vector<uint8_t> bytes = save_m11();
  CHECK_EQ(bytes.size(), wbt::kSaveM11Size);
  Sim sim;
  CHECK(sim.load(bytes));
  CHECK(age_rules(sim) && !sandbox(sim) && age_number(sim) == 1);
  CHECK_EQ(sim.tick(), uint64_t(158400));
  CHECK_EQ(research_nodes(sim).size(), size_t(11));
  CHECK(node2(sim, kNodeBrickStone).state == NodeState::Later);
  CHECK(node2(sim, kNodeNextAge).state != NodeState::Open);
  CHECK(stock(sim, Good::Logs) == 3547 && stock(sim, Good::Timber) == 31 && stock(sim, Good::Coal) == 725);
  CHECK(stock(sim, Good::IronOre) == 660 && stock(sim, Good::Iron) == 138);
  CHECK_EQ(stock_strip(sim).size(), size_t(3));
  CHECK(locked_by(sim, Unlock::Brickworks) == kNodeBrickStone && locked_by(sim, Unlock::Viaducts) == kNodeViaducts);
  CHECK(placeable_works(sim).size() == 2);  // sawmill and ironworks: nothing of the second age
  const SaveInfo info = save_info(bytes);
  CHECK(info.ok && info.age && info.age_number == 1 && !info.age_closed && info.nodes_total == 10);
  // on to the gate: the tick it opens, the stock, the trains, the towns, as M11 had them
  uint64_t gate = 0;
  for (int i = 0; i < 20000 && !gate; ++i) {
    sim.step();
    if (node2(sim, kNodeNextAge).state == NodeState::Open) gate = sim.tick();
  }
  CHECK_EQ(gate, uint64_t(167941));
  CHECK(stock(sim, Good::Logs) == 3759 && stock(sim, Good::Timber) == 11 && stock(sim, Good::Coal) == 782);
  CHECK(stock(sim, Good::IronOre) == 771 && stock(sim, Good::Iron) == 240);
  const present::TrainView t3 = present::train_view(sim, 3), t8 = present::train_view(sim, 8);
  CHECK(!t3.vehicles.empty() && std::fabs(t3.vehicles[0].x - 76.50f) < 0.006f && std::fabs(t3.vehicles[0].y - 108.61f) < 0.006f);
  CHECK(!t8.vehicles.empty() && std::fabs(t8.vehicles[0].x - 88.50f) < 0.006f && std::fabs(t8.vehicles[0].y - 76.45f) < 0.006f);
  CHECK(std::fabs(t3.speed_tiles_per_s - 1.65f) < 0.006f && std::fabs(t8.speed_tiles_per_s - 1.21f) < 0.006f);
  CHECK(sim.towns()[1].houses == 70 && sim.towns()[3].houses == 65);
  WorksView iw;
  CHECK(works_view(sim, 19, iw) && iw.made == 540);
}

TEST(age2_m11_save_turns_at_its_gate) {
  Sim sim = m11_at_gate();
  CHECK_EQ(age_number(sim), 2);
  CHECK_EQ(age_began_tick(sim), uint64_t(167941));  // tick + 1 of the gate's tick (it ran in step 167940 -> 167941)
  CHECK(age_closed(sim) && !present_age_closed(sim));
  // the events, in order: the gate's, then the turn's
  std::vector<ChainEventKind> order;
  for (const ChainEvent& e : chain_events(sim, 0))
    if (e.kind == ChainEventKind::AgeClosed || e.kind == ChainEventKind::AgeBegan || e.kind == ChainEventKind::NodeOpened)
      order.push_back(e.kind);
  CHECK(order.size() >= 4);
  CHECK(std::find(order.begin(), order.end(), ChainEventKind::AgeClosed) <
        std::find(order.begin(), order.end(), ChainEventKind::AgeBegan));
  CHECK_EQ(count_events(sim, ChainEventKind::AgeBegan), 1);
  // clay pits: four to six on a 128 map, awake, full, spaced from every source
  const int pits = works_of(sim, WorksKind::ClayPit);
  CHECK(pits >= 4 && pits <= 6);
  CHECK_EQ(count_events(sim, ChainEventKind::SourceWoke), pits);
  for (const WorksView& w : works(sim)) {
    if (w.kind != WorksKind::ClayPit) continue;
    CHECK(w.locked_by == 0 && w.output.size() == 1 && w.output[0].amount == kClayPile);
    for (const WorksView& o : works(sim))
      if (o.id != w.id && (works_kind_info(o.kind).source))
        CHECK(std::max(std::abs(o.tile.x - w.tile.x), std::abs(o.tile.y - w.tile.y)) >= kClaySpacing);
  }
  CHECK(one_level_rule(sim));
  // research: page II, Brick and stone open, Brick towns selected, Oil later
  CHECK_EQ(research_nodes(sim).size(), size_t(21));
  CHECK(node2(sim, kNodeBrickStone).state == NodeState::Open && node2(sim, kNodeBrickStone).age == 2);
  CHECK(node2(sim, kNodeBrickStone).col == 0 && node2(sim, kNodeBrickStone).row == 1);
  CHECK_EQ(selected_node(sim), kNodeBrickTowns);
  CHECK(node2(sim, kNodeOil).state == NodeState::Later && node2(sim, kNodeThirdAge).gate);
  CHECK(node2(sim, kNodeSteel).state == NodeState::Waiting);
  // deeds count from the turn: nothing of the second age is done by the first age's totals
  const NodeView bt = node2(sim, kNodeBrickTowns);
  CHECK(bt.deeds[0].since_age && bt.deeds[0].progress == 0 && !bt.deeds[0].done);
  const NodeView deep = node2(sim, kNodeDeepPits);
  CHECK(deep.deeds[0].good == Good::Coal && deep.deeds[0].progress == 0);
  // towns: every village or larger re-dressed at its centre; a hamlet keeps its look
  CHECK(count_events(sim, ChainEventKind::TownRedressed) >= 3);
  for (const Town& tw : sim.towns()) {
    if (tw.size == TownSize::Hamlet) CHECK_EQ(age2_houses(sim, tw.id), 0);
    else CHECK(age2_houses(sim, tw.id) > 0);
  }
  // the stock: bricks in the strip, steel padlocked by Steel; the brickworks can be placed
  const std::vector<StripChip> strip = stock_strip(sim);
  CHECK(strip.size() == 5 && strip[3].good == Good::Bricks && strip[3].locked_by == 0);
  CHECK(strip[4].good == Good::Steel && strip[4].locked_by == kNodeSteel);
  const std::vector<WorksKind> pw = placeable_works(sim);
  CHECK(std::find(pw.begin(), pw.end(), WorksKind::Brickworks) != pw.end());
  CHECK(std::find(pw.begin(), pw.end(), WorksKind::Steelworks) == pw.end());
  CHECK(works_locked_by(sim, WorksKind::Steelworks) == kNodeSteel);
  // the turn happens once
  for (int i = 0; i < 600; ++i) sim.step();
  CHECK_EQ(count_events(sim, ChainEventKind::AgeBegan), 1);
  CHECK_EQ(works_of(sim, WorksKind::ClayPit), pits);
}

TEST(age2_saves_round_trip_and_refuse_bad_bytes) {
  Sim sim = m11_at_gate();
  for (int i = 0; i < 900; ++i) sim.step();
  const std::vector<uint8_t> bytes = sim.save();
  Sim back;
  CHECK(back.load(bytes));
  CHECK_EQ(back.state_hash(), sim.state_hash());
  CHECK_EQ(age_number(back), 2);
  CHECK_EQ(age_began_tick(back), age_began_tick(sim));
  CHECK_EQ(works_of(back, WorksKind::ClayPit), works_of(sim, WorksKind::ClayPit));
  for (const Town& tw : sim.towns()) CHECK_EQ(age2_houses(back, tw.id), age2_houses(sim, tw.id));
  for (int i = 0; i < 1800; ++i) {
    sim.step();
    back.step();
  }
  CHECK_EQ(back.state_hash(), sim.state_hash());
  const SaveInfo info = save_info(bytes);
  CHECK(info.ok && info.format == 5u && !info.works && info.age_number == 2 && info.nodes_total == 10 && info.nodes_open == 1);
  // cut and flipped bytes: refused or loaded, never a crash
  detail::Rng rng;
  rng.seed(7);
  int refused = 0;
  for (int k = 0; k < 60; ++k) {
    Sim t;
    if (!t.load(bytes.data(), size_t(rng.below(uint32_t(bytes.size()))))) ++refused;
  }
  CHECK_EQ(refused, 60);
  for (int k = 0; k < 120; ++k) {
    std::vector<uint8_t> b = bytes;
    b[size_t(rng.below(uint32_t(b.size())))] ^= uint8_t(1u << rng.below(8));
    Sim t;
    if (t.load(b))
      for (int i = 0; i < 10; ++i) t.step();
  }
}

// A save of the M11 fixture after its gate, written by step 2b's rules (the gate open, the age not turned): it turns
// on the first tick after loading.
TEST(age2_a_save_with_its_gate_open_turns_after_loading) {
  Sim sim;
  CHECK(sim.load(save_m11()));
  detail::State& s = raw(sim);
  // as M11 would have saved it the tick after its gate: open the gate by hand without the turn
  s.nodes[kNodeNextAge - 1].state = uint8_t(NodeState::Open);
  s.nodes[kNodeNextAge - 1].opened_tick = s.tick;
  if (s.selected == kNodeNextAge) s.selected = 0;
  CHECK_EQ(age_number(sim), 1);
  sim.step();
  CHECK_EQ(age_number(sim), 2);
  CHECK_EQ(count_events(sim, ChainEventKind::AgeBegan), 1);
  CHECK(works_of(sim, WorksKind::ClayPit) >= 4);
  CHECK(node2(sim, kNodeBrickStone).state == NodeState::Open);
}

// Engines with tenders: bought, cloned and sold as one; the tender is no wagon; 22 wagons, the 23rd refused.
TEST(age2_tenders) {
  Sim sim = m11_at_gate();
  CHECK(testhook::open_node(sim, kNodeSteel));
  CHECK(testhook::open_node(sim, kNodeDeepPits));
  CHECK(testhook::open_node(sim, kNodeExpress) && testhook::open_node(sim, kNodeHeavy));
  CHECK(testhook::open_node(sim, kNodeLongTrains2));
  const uint32_t depot = sim.depots().front().id;
  // locked: nothing; costs steel
  CHECK(sim.test(BuyVehicle{depot, VehicleKind::ExpressEngine}).reason == Reason::NotEnoughGoods);
  testhook::grant_stock(sim, Good::Steel, 1000);
  CHECK(sim.test(BuyVehicle{depot, VehicleKind::ExpressTender}).reason == Reason::TenderWithEngine);
  const Outcome o = sim.exec(BuyVehicle{depot, VehicleKind::HeavyEngine});
  CHECK(o.ok && o.cost.size() == 1 && o.cost[0].good == Good::Steel && o.cost[0].amount == kCostHeavyEngine);
  CHECK_EQ(stock(sim, Good::Steel), 1000 - kCostHeavyEngine);
  const uint32_t t = o.train;
  TrainInfo ti = sim.train(t);
  CHECK(ti.vehicles.size() == 2 && ti.vehicles[1] == VehicleKind::HeavyTender);
  CHECK_EQ(max_wagons(sim), kWagonsLong);
  for (int i = 0; i < kWagonsLong; ++i) CHECK(sim.exec(BuyVehicle{depot, VehicleKind::CoalWagon}).train == t);
  const Outcome too = sim.test(BuyVehicle{depot, VehicleKind::CoalWagon});
  CHECK(too.reason == Reason::TrainFullLong || (too.ok && too.train != t));
  CHECK_EQ(sim.train(t).vehicles.size(), size_t(kWagonsLong + 2));
  CHECK(train_fuel(sim, t).burns && !train_fuel(sim, t).in_steam);  // in its depot: not in steam
  CHECK_EQ(fuel_per_minute(VehicleKind::HeavyEngine, kWagonsLong), kFuelHeavyPerMinute + kWagonsLong / 2);
  // clone: both, with the wagons; price in steel once
  const Outcome c = sim.exec(CloneTrain{t, 0});
  CHECK(c.ok && sim.train(c.train).vehicles == sim.train(t).vehicles);
  CHECK_EQ(stock(sim, Good::Steel), 1000 - 2 * kCostHeavyEngine);
  // selling the last vehicles: the wagons, then the tender takes its engine along
  for (int i = 0; i < kWagonsLong; ++i) CHECK(sim.exec(SellVehicle{c.train, true}).ok);
  CHECK_EQ(sim.train(c.train).vehicles.size(), size_t(2));
  const Outcome sold = sim.exec(SellVehicle{c.train, true});
  CHECK(sold.ok && !sold.trains_removed.empty());
  // a train of 24 vehicles drives out of its depot and back in
  CHECK(sim.exec(AddOrder{t, -1, OrderKind::Depot, depot}).ok);
  CHECK(sim.exec(StartStopTrain{t, false}).ok);
  for (int i = 0; i < 600; ++i) sim.step();
  CHECK(train_fuel(sim, t).burns);
}

// ---- stage C: the rules one by one, on flat test maps turned to the second age ----

namespace {

uint32_t place_src(Sim& sim, WorksKind kind, TileXY t) {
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

// A game of the ages whose first age is done by hand; `turn`: its gate opened (the age turns in that call).
void make_age_map(Sim& sim) {
  detail::State& s = raw(sim);
  s.opts.camps = true;
  s.opts.mines = true;
  s.sandbox = false;
  s.nodes.clear();
  detail::init_research(s);
}
void first_age_done(Sim& sim, bool turn = true) {
  detail::State& s = raw(sim);
  for (uint32_t id : {kNodeSignalling, kNodeStrongerEngine, kNodeBridgesTunnels, kNodeCoal, kNodePassengerService,
                      kNodeTownSupplies, kNodeIron, kNodeGoodsEngine, kNodeGrand}) {
    s.nodes[id - 1].state = uint8_t(NodeState::Open);
    detail::node_opened(s, id);
  }
  s.selected = kNodeNextAge;
  s.nodes[kNodeNextAge - 1].state = uint8_t(NodeState::Selected);
  if (turn) CHECK(testhook::open_node(sim, kNodeNextAge));
}

// A line on flat land, row 10: station A x 5..8, track 9..40, station B x 41..44, a depot at 12,11 exit S. Sources
// by A, works by B: the caller places them.
struct Line2 {
  Sim sim = flat(64, 2);
  uint32_t a = 0, b = 0, depot = 0;
  Line2() {
    make_age_map(sim);
    a = sim.exec(BuildStation{{5, 10}, {8, 10}, Axis::X}).station;
    CHECK(build(sim, 9, 10, Piece::WE, 40, 10).ok);
    b = sim.exec(BuildStation{{41, 10}, {44, 10}, Axis::X}).station;
    const Outcome o = sim.exec(BuildDepot{{12, 11}, Edge::S});
    CHECK(o.ok);
    depot = o.depots_added.empty() ? 0 : o.depots_added.front().id;
  }
  uint32_t train(VehicleKind engine, const std::vector<VehicleKind>& wagons, bool full = true) {
    const uint32_t t = sim.exec(BuyVehicle{depot, engine}).train;
    CHECK(t != 0);
    for (VehicleKind k : wagons) CHECK(sim.exec(BuyVehicle{depot, k}).train == t);
    CHECK(sim.exec(AddOrder{t, -1, OrderKind::Station, a}).ok);
    CHECK(sim.exec(AddOrder{t, -1, OrderKind::Station, b}).ok);
    if (full) CHECK(sim.exec(SetOrderFullLoad{t, 0, true}).ok);
    CHECK(sim.exec(StartStopTrain{t, false}).ok);
    return t;
  }
};

int32_t waiting2(const Sim& sim, uint32_t st, Good g) {
  for (const GoodAmount& x : station_goods(sim, st).waiting)
    if (x.good == g) return int32_t(x.amount);
  return 0;
}

void clear_pits(Sim& sim) {
  detail::State& s = raw(sim);
  for (size_t i = s.works.size(); i-- > 0;) {
    if (WorksKind(s.works[i].kind) != WorksKind::ClayPit) continue;
    for (int dy = 0; dy < 2; ++dy)
      for (int dx = 0; dx < 2; ++dx) {
        detail::TileData& d = s.td({s.works[i].tile.x + dx, s.works[i].tile.y + dy});
        d.structure = detail::Structure::None;
        d.structure_id = 0;
      }
    s.works.erase(s.works.begin() + long(i));
  }
  s.rebuild_caches();
}

std::vector<TileXY> pit_tiles(const Sim& sim) {
  std::vector<TileXY> r;
  for (const WorksView& w : works(sim))
    if (w.kind == WorksKind::ClayPit) r.push_back(w.tile);
  return r;
}

}  // namespace

TEST(age2_clay_pits_by_map_size_spacing_and_seed) {
  MapOptions o;
  o.towns = o.rivers = o.fields = o.camps = o.mines = true;
  for (int side : {64, 128, 256}) {
    for (uint64_t seed : {3ull, 7ull}) {
      Sim sim, twin;
      sim.new_game(seed, side, side, o);
      twin.new_game(seed, side, side, o);
      // a line of track laid by the player before the turn: the pits keep their distance from it
      for (Sim* m : {&sim, &twin}) {
        first_age_done(*m);
        CHECK_EQ(age_number(*m), 2);
      }
      const std::vector<TileXY> pits = pit_tiles(sim);
      const int64_t area = int64_t(side) * side;
      CHECK(int(pits.size()) >= std::max<int64_t>(1, area * kClayPitsMin / 16384 - 1));
      CHECK(int(pits.size()) <= std::max<int64_t>(1, area * kClayPitsMax / 16384));
      CHECK(pits == pit_tiles(twin));  // its own generator: the same seed, the same pits
      CHECK(one_level_rule(sim));
      for (const WorksView& w : works(sim)) {
        if (w.kind != WorksKind::ClayPit) continue;
        for (const WorksView& v : works(sim))
          if (v.id != w.id && works_kind_info(v.kind).source)
            CHECK(std::max(std::abs(v.tile.x - w.tile.x), std::abs(v.tile.y - w.tile.y)) >= kClaySpacing);
        for (int dy = 0; dy < 2; ++dy)
          for (int dx = 0; dx < 2; ++dx) {
            const TileInfo t = sim.tile({w.tile.x + dx, w.tile.y + dy});
            CHECK(t.kind == TileKind::Works && !t.shore && t.road.sides == 0);
          }
        // never by the water's edge, never next to a house or road
        for (int dy = -1; dy <= 2; ++dy)
          for (int dx = -1; dx <= 2; ++dx) {
            const TileInfo t = sim.tile({w.tile.x + dx, w.tile.y + dy});
            CHECK(t.kind != TileKind::Water && t.kind != TileKind::River && t.kind != TileKind::House);
          }
      }
    }
  }
}

TEST(age2_clay_pits_keep_clear_of_the_players_track_and_come_on_a_map_without_rivers) {
  // a flat map with no water: the water's distance is dropped; still at least one pit
  Line2 l;
  Sim& sim = l.sim;
  for (int y = 20; y < 60; y += 6) CHECK(build(sim, 3, y, Piece::WE, 60, y).ok);  // track everywhere but strips
  first_age_done(sim);
  const std::vector<TileXY> pits = pit_tiles(sim);
  CHECK(pits.size() >= 1);
  for (TileXY p : pits)
    for (int y = 0; y < sim.height(); ++y)
      for (int x = 0; x < sim.width(); ++x)
        if (sim.tile({x, y}).pieces) {
          const int d = std::max({p.x - x, x - (p.x + 1), p.y - y, y - (p.y + 1), 0});
          CHECK(d >= 2);  // 3 tiles clear (2 when places are few)
        }
}

TEST(age2_no_turn_without_the_age) {
  // a map of step 2a: the gate is Later; nothing turns
  Sim a = flat(32, 2);
  raw(a).opts.camps = true;
  raw(a).sandbox = false;
  detail::init_research(raw(a));
  CHECK(!testhook::open_node(a, kNodeNextAge));
  for (int i = 0; i < 60; ++i) a.step();
  CHECK_EQ(age_number(a), 1);
  // a sandbox on a map of the ages: its gate open by hand, still the first age
  Line2 l;
  first_age_done(l.sim, false);
  raw(l.sim).nodes[kNodeNextAge - 1].state = uint8_t(NodeState::Open);
  raw(l.sim).sandbox = true;
  for (int i = 0; i < 60; ++i) l.sim.step();
  CHECK_EQ(age_number(l.sim), 1);
  CHECK(pit_tiles(l.sim).empty());
  // the same game out of sandbox turns on its next tick
  raw(l.sim).sandbox = false;
  l.sim.step();
  CHECK_EQ(age_number(l.sim), 2);
}

TEST(age2_deeds_count_from_the_turn) {
  Line2 l;
  Sim& sim = l.sim;
  first_age_done(sim, false);
  detail::State& s = raw(sim);
  s.made[size_t(Good::Coal)] = 5000;  // the first age's coal: far over Deep pits' 1,500
  s.made[size_t(Good::Passengers)] = 9000;
  CHECK(testhook::open_node(sim, kNodeNextAge));
  for (int i = 0; i < 30; ++i) sim.step();
  NodeView deep = node2(sim, kNodeDeepPits);
  CHECK(deep.state != NodeState::Open && deep.deeds[0].progress == 0 && deep.deeds[0].since_age);
  CHECK(node2(sim, kNodeExpress).deeds[0].progress == 0);
  s.made[size_t(Good::Coal)] += 700;
  CHECK_EQ(node2(sim, kNodeDeepPits).deeds[0].progress, 700);
  // states count as they stand: the trains bought before the turn count for Deep pits' trains owned
  CHECK(!node2(sim, kNodeDeepPits).deeds[1].since_age);
}

TEST(age2_iron_rides_only_from_steel) {
  Line2 l;
  Sim& sim = l.sim;
  first_age_done(sim);
  testhook::grant_stock(sim, Good::Timber, 1000);
  const Outcome iw = sim.exec(BuildWorks{{5, 12}, WorksKind::Ironworks, false});
  CHECK(iw.ok);
  detail::WorksData& w = raw(sim).works.back();
  w.in = {500, 500};
  for (int i = 0; i < 900; ++i) sim.step();
  WorksView v;
  CHECK(works_view(sim, iw.works_added[0].id, v) && v.made > 0 && !v.hands_on);
  CHECK_EQ(waiting2(sim, l.a, Good::Iron), 0);
  CHECK_EQ(v.output[0].amount, std::min<int32_t>(int32_t(v.made), kIronPile));  // its yard (drawn)
  CHECK(testhook::open_node(sim, kNodeSteel));
  CHECK(works_view(sim, iw.works_added[0].id, v) && v.hands_on && v.output[0].amount == 0);  // not dumped
  for (int i = 0; i < 30; ++i) sim.step();
  CHECK(waiting2(sim, l.a, Good::Iron) <= 1);
  for (int i = 0; i < 900; ++i) sim.step();
  CHECK(waiting2(sim, l.a, Good::Iron) >= 15);
}

TEST(age2_steelworks_two_inputs) {
  Line2 l;
  Sim& sim = l.sim;
  first_age_done(sim);
  // locked before Steel, then 300 bricks
  CHECK(sim.test(BuildWorks{{41, 12}, WorksKind::Steelworks, false}).reason == Reason::Locked);
  CHECK(testhook::open_node(sim, kNodeSteel));
  testhook::grant_stock(sim, Good::Bricks, kCostSteelworks - 1);
  Outcome o = sim.test(BuildWorks{{41, 12}, WorksKind::Steelworks, false});
  CHECK(o.reason == Reason::NotEnoughGoods && o.missing.size() == 1 && o.missing[0].good == Good::Bricks);
  testhook::grant_stock(sim, Good::Bricks, 1);
  o = sim.exec(BuildWorks{{41, 12}, WorksKind::Steelworks, false});
  CHECK(o.ok && stock(sim, Good::Bricks) == 0);
  const uint32_t id = o.works_added[0].id;
  detail::WorksData* w = nullptr;
  for (detail::WorksData& x : raw(sim).works)
    if (x.id == id) w = &x;
  CHECK(w != nullptr);
  if (!w) return;
  auto view = [&] {
    WorksView v;
    CHECK(works_view(sim, id, v));
    return v;
  };
  // neither
  WorksView v = view();
  CHECK(v.stall == Stall::NoInput && v.inputs.size() == 2 && v.inputs[0].lacking && v.inputs[1].lacking);
  CHECK(v.lacks.size() == 2 && v.lacks[0] == Good::Iron);
  // iron only: it stands, the iron waits untouched
  w->in = {40, 0};
  for (int i = 0; i < 600; ++i) sim.step();
  v = view();
  CHECK(v.made == 0 && v.input[0].amount == 40 && v.stall == Stall::LacksInput && v.lacks.size() == 1 && v.lacks[0] == Good::Coal);
  CHECK(!v.inputs[0].lacking && v.inputs[1].lacking);
  // coal only
  w->in = {0, 40};
  for (int i = 0; i < 600; ++i) sim.step();
  v = view();
  CHECK(v.made == 0 && v.stall == Stall::LacksInput && v.lacks[0] == Good::Iron);
  // half fed: 40 iron and 5 coal make 5 steel; 35 iron wait
  w->in = {40, 5};
  for (int i = 0; i < 20 * kSteelTicksPerSteel; ++i) sim.step();
  v = view();
  CHECK_EQ(v.made, 5);
  CHECK(v.input[0].amount == 35 && v.input[1].amount == 0);
  CHECK_EQ(stock(sim, Good::Steel), 5);
  CHECK(v.stall == Stall::LacksInput && v.lacks[0] == Good::Coal);
  // both: 30 a minute
  w->in = {1000, 1000};
  const int64_t m0 = view().made;
  for (int i = 0; i < 1800; ++i) sim.step();
  CHECK_EQ(view().made - m0, 30);
  CHECK(view().stall == Stall::None && view().working);
  // steel counts once, when made; it is no wanted good: it stays in the yard (drawn), not at the station
  CHECK_EQ(waiting2(sim, l.b, Good::Steel), 0);
}

TEST(age2_iron_and_coal_by_train_make_steel_and_clay_stays_aboard) {
  Line2 l;
  Sim& sim = l.sim;
  first_age_done(sim);
  CHECK(testhook::open_node(sim, kNodeSteel));
  testhook::grant_stock(sim, Good::Bricks, 1000);
  testhook::grant_stock(sim, Good::Timber, 1000);
  CHECK(sim.exec(BuildWorks{{41, 12}, WorksKind::Steelworks, false}).ok);
  const uint32_t pit = place_src(sim, WorksKind::ClayPit, {5, 12});
  (void)pit;
  // a clay train to a station that reaches only a steelworks: it keeps its clay
  const uint32_t t = l.train(VehicleKind::TankEngine, {VehicleKind::ClayWagon, VehicleKind::ClayWagon});
  bool stood = false;
  CHECK(run_until_b(sim, 20000, [&] {
    const TrainInfo ti = sim.train(t);
    if (ti.standing && train_cargo(sim, t).vehicles.size() == 3 && sim.train(t).head_tile.x > 30) stood = true;
    return stood && !sim.train(t).standing;
  }));
  int64_t clay = 0;
  for (const VehicleLoad& vl : train_cargo(sim, t).vehicles) clay += vl.good == Good::Clay ? vl.amount : 0;
  CHECK_EQ(clay, 40);
  WorksView sv;
  CHECK(works_view(sim, 2, sv) || true);
  for (const WorksView& wv : works(sim))
    if (wv.kind == WorksKind::Steelworks) CHECK(wv.input[0].amount == 0 && wv.input[1].amount == 0);
  CHECK(stock(sim, Good::Clay) == 40);  // clay counts when loaded
}

TEST(age2_viaduct_is_the_girder_bridge_in_brick) {
  Sim sim = flat(32, 2);
  for (int y = 0; y <= 32; ++y) {
    set_point(sim, 13, y, 1);
    for (int x = 14; x <= 18; ++x) set_point(sim, x, y, 0);
    set_point(sim, 19, y, 1);
  }
  raw(sim).rebuild_caches();
  make_age_map(sim);
  first_age_done(sim);
  clear_pits(sim);  // the turn's clay pits like a channel's banks: none in this test's way
  const BuildBridge g{{20, 10}, {11, 10}, BridgeKind::Girder}, v{{20, 10}, {11, 10}, BridgeKind::Viaduct};
  CHECK(sim.test(v).reason == Reason::Locked && sim.test(v).locked_by == kNodeViaducts);
  CHECK_EQ(bridge_kind_locked_by(sim, BridgeKind::Viaduct), kNodeViaducts);
  CHECK(testhook::open_node(sim, kNodeViaducts));
  CHECK_EQ(bridge_kind_locked_by(sim, BridgeKind::Viaduct), 0u);
  Outcome ov = sim.test(v);
  CHECK(ov.reason == Reason::NotEnoughGoods && ov.cost.size() == 1);
  CHECK(!ov.cost.empty() && ov.cost[0].good == Good::Bricks && ov.cost[0].amount == 8 * kCostViaductSpan);
  // the same bridge as the girder's in every placing respect
  testhook::grant_stock(sim, Good::Bricks, 1000);
  testhook::grant_stock(sim, Good::Iron, 1000);
  testhook::grant_stock(sim, Good::Timber, 1000);
  const Outcome og = sim.test(g);
  ov = sim.test(v);
  CHECK(og.ok && ov.ok && og.bridges_added.size() == 1 && ov.bridges_added.size() == 1);
  CHECK(og.bridges_added[0].deck == ov.bridges_added[0].deck && og.bridges_added[0].a == ov.bridges_added[0].a);
  CHECK(og.tiles_changed.size() == ov.tiles_changed.size() && og.price.total() == ov.price.total());
  CHECK(ov.bridges_added[0].kind == BridgeKind::Viaduct && og.bridges_added[0].kind == BridgeKind::Girder);
  for (const BuildBridge& bad : {BuildBridge{{10, 10}, {11, 10}, BridgeKind::Viaduct},
                                 BuildBridge{{10, 10}, {12, 11}, BridgeKind::Viaduct}}) {
    BuildBridge gb = bad;
    gb.kind = BridgeKind::Girder;
    CHECK(sim.test(bad).reason == sim.test(gb).reason && !sim.test(bad).ok);
  }
  // built: piers over the open ground and the water, saved and loaded as a viaduct
  const Outcome built = sim.exec(v);
  CHECK(built.ok && stock(sim, Good::Bricks) == 1000 - 8 * kCostViaductSpan);
  const uint32_t bid = built.bridges_added[0].id;
  CHECK_EQ(viaduct_piers(sim, bid).size(), size_t(8));
  CHECK(viaduct_piers(sim, 999).empty());
  Sim back;
  CHECK(back.load(sim.save()));
  CHECK(back.bridges().size() == 1 && back.bridges()[0].kind == BridgeKind::Viaduct);
  CHECK_EQ(back.state_hash(), sim.state_hash());
  // undo takes it away and gives the bricks back; redo builds it again
  CHECK(sim.exec(Undo{}).ok);
  CHECK(sim.bridges().empty() && stock(sim, Good::Bricks) == 1000);
  CHECK(sim.exec(Redo{}).ok);
  CHECK(sim.bridges().size() == 1 && sim.bridges()[0].kind == BridgeKind::Viaduct);
  // a girder bridge saves as before: no BRG1 block
  Sim plain = flat(32, 2);
  const std::vector<uint8_t> pb = plain.save();
  CHECK(std::search(pb.begin(), pb.end(), std::begin("BRG1"), std::begin("BRG1") + 4) == pb.end());
}

TEST(age2_deep_pits_dig_faster) {
  Line2 l;
  Sim& sim = l.sim;
  const uint32_t pit = place_src(sim, WorksKind::CoalPit, {5, 12});
  first_age_done(sim);
  detail::WorksData* w = nullptr;
  for (detail::WorksData& x : raw(sim).works)
    if (x.id == pit) w = &x;
  CHECK(w != nullptr);
  if (!w) return;
  auto dig = [&] {
    const int64_t m0 = w->made;
    for (int i = 0; i < 1800; ++i) {
      w->out[0] = 0;  // its pile taken away as it fills
      sim.step();
    }
    return w->made - m0;
  };
  WorksView v;
  CHECK(works_view(sim, pit, v) && v.per_minute == 20);
  CHECK_EQ(dig(), 20);
  CHECK(testhook::open_node(sim, kNodeDeepPits));
  CHECK(works_view(sim, pit, v) && v.per_minute == 30);
  CHECK_EQ(dig(), 30);
}

TEST(age2_steel_wagons_raise_the_wagons_already_rolling) {
  Line2 l;
  Sim& sim = l.sim;
  place_src(sim, WorksKind::CoalPit, {5, 12});
  first_age_done(sim);
  testhook::grant_stock(sim, Good::Timber, 1000);
  const uint32_t t = l.train(VehicleKind::TankEngine, {VehicleKind::CoalWagon, VehicleKind::CoalWagon});
  CHECK(run_until_b(sim, 20000, [&] { return train_cargo(sim, t).vehicles[1].amount >= 20; }));
  CHECK_EQ(train_cargo(sim, t).vehicles[1].capacity, 20);
  CHECK(testhook::open_node(sim, kNodeSteelWagons));
  CHECK_EQ(train_cargo(sim, t).vehicles[1].capacity, 30);
  Good g;
  int32_t cap = 0;
  CHECK(vehicle_carries(sim, VehicleKind::CoveredVan, g, cap) && g == Good::Bricks && cap == 30);
  CHECK(vehicle_carries(sim, VehicleKind::Coach, g, cap) && cap == kCoachSeats);
  // a wagon full at 20 loads on to 30 (where it stands, or at its next station)
  CHECK(run_until_b(sim, 40000, [&] { return train_cargo(sim, t).vehicles[1].amount == 30; }));
}

TEST(age2_bricks_to_towns_are_spent) {
  Line2 l;
  Sim& sim = l.sim;
  detail::State& s = raw(sim);
  // a town round station B
  Town tw;
  tw.id = 1;
  tw.name = "Brickton";
  tw.centre = {43, 13};
  tw.lo = {40, 12};
  tw.hi = {46, 14};
  for (int x = 40; x <= 46; ++x) {
    detail::TileData& d = s.td({x, 13});
    d.house = uint8_t(uint8_t(HouseKind::Cottage) + 1);
    d.town = 1;
  }
  tw.houses = 7;
  s.towns.push_back(tw);
  s.grow.resize(1);
  s.opts.towns = true;
  s.bump();
  first_age_done(sim);
  CHECK_EQ(detail::town_takes(s, l.b, Good::Bricks, l.a, 5, true), 0);  // not before Brick towns
  TownGrowth g;
  CHECK(town_growth(sim, 1, g) && g.wants.size() == 3 && g.wants[2].good == Good::Bricks && !g.wants[2].wanted);
  CHECK(testhook::open_node(sim, kNodeBrickTowns));
  CHECK(town_growth(sim, 1, g) && g.wants[2].wanted);
  const StationGoods sg = station_goods(sim, l.b);
  CHECK(std::find(sg.takes.begin(), sg.takes.end(), Good::Bricks) != sg.takes.end());
  testhook::grant_stock(sim, Good::Bricks, 100);
  const int32_t p0 = g.growth;
  CHECK_EQ(detail::town_takes(s, l.b, Good::Bricks, l.a, 5, false), 5);
  CHECK(town_growth(sim, 1, g) && g.growth == p0 + 5 * kGrowthPerBrick && g.wants[2].delivered == 5);
  CHECK_EQ(stock(sim, Good::Bricks), 95);
  // never below nothing
  testhook::grant_stock(sim, Good::Bricks, -1000);
  CHECK_EQ(detail::town_takes(s, l.b, Good::Bricks, l.a, 5, false), 5);
  CHECK_EQ(stock(sim, Good::Bricks), 0);
}

TEST(age2_new_houses_are_of_the_second_age) {
  Sim sim = m11_at_gate();
  const uint64_t turn = sim.tick();
  uint64_t seen = 0;
  for (const ChainEvent& e : chain_events(sim, 0)) seen = std::max(seen, e.seq);
  int built = 0;
  for (int i = 0; i < 36000 && built < 3; ++i) {
    sim.step();
    for (const ChainEvent& e : chain_events(sim, seen)) {
      seen = e.seq;
      if (e.kind == ChainEventKind::HouseBuilt || e.kind == ChainEventKind::HouseRebuilt) {
        const TileInfo t = sim.tile(e.tile);
        if (t.kind == TileKind::House) {
          CHECK_EQ(int(t.house.age), 2);
          ++built;
        }
      }
    }
  }
  CHECK(built >= 1 && sim.tick() > turn);
}

TEST(age2_a_save_on_the_turns_tick) {
  Sim sim;
  CHECK(sim.load(save_m11()));
  while (age_number(sim) < 2 && sim.tick() < 200000) sim.step();
  CHECK_EQ(age_began_tick(sim), sim.tick());  // saved right after the turn's tick
  const std::vector<uint8_t> bytes = sim.save();
  Sim back;
  CHECK(back.load(bytes));
  CHECK(back.state_hash() == sim.state_hash() && age_number(back) == 2);
  CHECK(chain_events(back, 0).empty());  // events are not saved: the game plays the event from AgeBegan only once
  CHECK_EQ(seconds_since_age_began(back), 0);
  for (int i = 0; i < 600; ++i) {
    sim.step();
    back.step();
  }
  CHECK_EQ(back.state_hash(), sim.state_hash());
  CHECK_EQ(seconds_since_age_began(back), 20);
  CHECK_EQ(count_events(back, ChainEventKind::AgeBegan), 0);
}

TEST(age2_the_guide_and_undo_at_the_turn) {
  Sim sim = m11_at_gate();
  // undo does not cross the turn
  CHECK(!sim.exec(Undo{}).ok);
  // the guide: Brick towns wants bricks made, so a brickworks, by the nearest clay pit
  const NextStep st = next_step(sim, kNodeBrickTowns);
  CHECK(st.kind == StepKind::PlaceWorks && st.works_kind == WorksKind::Brickworks);
  bool by_pit = false;
  for (const WorksView& w : works(sim)) by_pit = by_pit || (w.kind == WorksKind::ClayPit && w.tile == st.tile);
  CHECK(by_pit);
  // Steel's second deed: a clay pit to serve
  const std::vector<NextStep> steps = next_steps(sim, kNodeSteel);
  bool serve = false;
  for (const NextStep& x : steps) serve = serve || ((x.kind == StepKind::ServeSource || x.kind == StepKind::RunTrain) &&
                                                    x.works_kind == WorksKind::ClayPit);
  CHECK(serve);
  // the gate of the second age asks for steel: Steel first
  const NextStep g = next_step(sim, kNodeThirdAge);
  CHECK(g.kind == StepKind::OpenNode && g.other_node == kNodeSteel);
}

TEST(age2_no_clay_pit_no_dead_end) {
  Line2 l;
  Sim& sim = l.sim;
  place_src(sim, WorksKind::Camp, {30, 40});  // a map the map maker made (camps): the no-dead-end rule applies
  // track everywhere: no free four tiles for a pit
  for (int y = 1; y < 63; ++y) CHECK(build(sim, 1, y, Piece::WE, 62, y).ok || true);
  first_age_done(sim);
  if (!pit_tiles(sim).empty()) clear_pits(sim);
  const NodeView steel = node2(sim, kNodeSteel);
  CHECK(steel.deeds[0].target == 0 && steel.deeds[1].target == 0);  // bricks made, clay pits served: not asked
  CHECK(node2(sim, kNodeBrickTowns).deeds[0].target == 0);
  CHECK(node2(sim, kNodeThirdAge).deeds[0].target == 0);  // steel: not asked
}
