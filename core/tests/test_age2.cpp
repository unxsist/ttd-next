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
  CHECK_EQ(kGoodCount, 9);
  CHECK(std::strcmp(good_key(Good::Clay), "clay") == 0 && good_info(Good::Clay).raw && !good_info(Good::Clay).spent);
  CHECK(std::strcmp(good_key(Good::Bricks), "bricks") == 0 && good_info(Good::Bricks).spent);
  CHECK(std::strcmp(good_key(Good::Steel), "steel") == 0 && good_info(Good::Steel).spent);
  CHECK_EQ(kWorksKindCount, 8);
  const WorksKindInfo& pit = works_kind_info(WorksKind::ClayPit);
  CHECK(pit.source && pit.w == 2 && pit.h == 2 && pit.ticks_per_unit == kClayTicksPerClay && pit.pile_cap == kClayPile);
  const WorksKindInfo& bw = works_kind_info(WorksKind::Brickworks);
  CHECK(!bw.source && bw.w == 3 && bw.h == 3 && bw.takes.size() == 1 && bw.takes[0].good == Good::Clay);
  CHECK(bw.makes[0].good == Good::Bricks && bw.ticks_per_unit == kBrickTicksPerBrick);
  const WorksKindInfo& sw = works_kind_info(WorksKind::Steelworks);
  CHECK(!sw.source && sw.w == 4 && sw.h == 3 && sw.takes.size() == 2 && sw.takes[0].good == Good::Iron);
  CHECK(sw.takes[1].good == Good::Coal && sw.makes[0].good == Good::Steel && sw.ticks_per_unit == kSteelTicksPerSteel);
  CHECK(std::strcmp(works_kind_info(WorksKind::Steelworks).key, "steelworks") == 0);
  CHECK_EQ(kVehicleKindCount, 15);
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
  CHECK(info.ok && info.format == kSaveFormat && info.age_number == 2 && info.nodes_total == 10 && info.nodes_open == 1);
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
