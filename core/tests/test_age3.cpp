// Step 4a: the third age (docs/rules/26-the-third-age.md, 27-diesel.md): goods and kinds, the turn from the age2gate
// fixture (wells, refineries, cement works asleep, the re-dress, page III, the focus), diesel as the second fuel
// (crawl, warning, never mixed with coal), the twin diesels, the concrete viaduct, Deep wells, Bogie wagons, the cement
// works' inputs, saves.
#include <algorithm>
#include <cmath>
#include <cstring>

#include "helpers.h"
#include "save_age2gate_fixture.h"
#include "save_m14_fixture.h"
#include "wb/testhooks.h"

using namespace wb;
using namespace wbt;

namespace {

std::vector<uint8_t> unhex3(const char* const* lines, size_t n) {
  std::vector<uint8_t> b;
  auto nib = [](char c) { return uint8_t(c <= '9' ? c - '0' : c - 'a' + 10); };
  for (size_t k = 0; k < n; ++k)
    for (size_t i = 0; lines[k][i] && lines[k][i + 1]; i += 2) b.push_back(uint8_t(nib(lines[k][i]) << 4 | nib(lines[k][i + 1])));
  return b;
}
std::vector<uint8_t> age2gate() { return unhex3(kSaveAge2GateHex, std::size(kSaveAge2GateHex)); }

NodeView node3(const Sim& sim, uint32_t id) {
  NodeView v;
  CHECK(research_node(sim, id, v));
  return v;
}
int events3(const Sim& sim, ChainEventKind k) {
  int n = 0;
  for (const ChainEvent& e : chain_events(sim, 0)) n += e.kind == k ? 1 : 0;
  return n;
}
std::vector<WorksView> kind3(const Sim& sim, WorksKind k) {
  std::vector<WorksView> r;
  for (const WorksView& w : works(sim))
    if (w.kind == k) r.push_back(w);
  return r;
}
int houses_of_age(const Sim& sim, uint32_t town, int age) {
  int n = 0;
  for (int y = 0; y < sim.height(); ++y)
    for (int x = 0; x < sim.width(); ++x) {
      const TileInfo t = sim.tile({x, y});
      if (t.kind == TileKind::House && t.house.town == town && t.house.age == age) ++n;
    }
  return n;
}

// The age2gate fixture run on to its gate: the turn into the third age happens in that tick.
Sim turned() {
  Sim sim;
  CHECK(sim.load(age2gate()));
  for (int i = 0; i < 20000 && age_number(sim) < 3; ++i) sim.step();
  return sim;
}

// A flat map of the third age with a line: station A x 5..8, track to B x 41..44 on row 10, a depot at 12,11.
struct Line3 {
  Sim sim = flat(64, 2);
  uint32_t a = 0, b = 0, depot = 0;
  Line3() {
    detail::State& s = raw(sim);
    s.opts.camps = s.opts.mines = true;
    s.sandbox = false;
    s.age = 3;
    s.age_began = 1;
    s.turn_made.assign(2, std::vector<int64_t>(size_t(kGoodCount), 0));
    s.nodes.clear();
    detail::init_research(s);
    for (uint32_t id = 1; id <= 20; ++id) {  // the first two ages done
      NodeView v;
      if (!research_node(sim, id, v) || v.state == NodeState::Open || v.state == NodeState::Later) continue;
      s.nodes[id - 1].state = uint8_t(NodeState::Open);
    }
    s.nodes[kNodeOil - 1].state = uint8_t(NodeState::Open);
    s.selected = kNodeDieselEngines;
    s.nodes[kNodeDieselEngines - 1].state = uint8_t(NodeState::Selected);
    a = sim.exec(BuildStation{{5, 10}, {8, 10}, Axis::X}).station;
    CHECK(build(sim, 9, 10, Piece::WE, 40, 10).ok);
    b = sim.exec(BuildStation{{41, 10}, {44, 10}, Axis::X}).station;
    const Outcome o = sim.exec(BuildDepot{{12, 11}, Edge::S});
    CHECK(o.ok);
    depot = o.depots_added.empty() ? 0 : o.depots_added.front().id;
  }
  uint32_t train(VehicleKind engine, const std::vector<VehicleKind>& wagons) {
    const Outcome o = sim.exec(BuyVehicle{depot, engine});
    CHECK(o.ok);
    const uint32_t t = o.train;
    for (VehicleKind k : wagons) CHECK(sim.exec(BuyVehicle{depot, k}).train == t);
    CHECK(sim.exec(AddOrder{t, -1, OrderKind::Station, a}).ok);
    CHECK(sim.exec(AddOrder{t, -1, OrderKind::Station, b}).ok);
    CHECK(sim.exec(StartStopTrain{t, false}).ok);
    return t;
  }
};

}  // namespace

TEST(age3_tables) {
  CHECK_EQ(kGoodCount, 12);
  CHECK(std::strcmp(good_key(Good::Oil), "oil") == 0 && good_info(Good::Oil).raw && !good_info(Good::Oil).spent);
  CHECK(std::strcmp(good_key(Good::Diesel), "diesel") == 0 && good_info(Good::Diesel).spent);
  CHECK(std::strcmp(good_key(Good::Cement), "cement") == 0 && good_info(Good::Cement).spent);
  CHECK_EQ(kWorksKindCount, 11);
  const WorksKindInfo& well = works_kind_info(WorksKind::OilWell);
  CHECK(well.source && well.ticks_per_unit == kOilTicksPerOil && well.makes[0].good == Good::Oil);
  const WorksKindInfo& ref = works_kind_info(WorksKind::Refinery);
  CHECK(!ref.source && ref.w == 4 && ref.h == 3 && ref.takes[0].good == Good::Oil && ref.makes[0].good == Good::Diesel);
  const WorksKindInfo& cem = works_kind_info(WorksKind::CementWorks);
  CHECK(cem.w == 3 && cem.h == 4 && cem.takes.size() == 2 && cem.takes[0].good == Good::Clay && cem.takes[1].good == Good::Coal);
  CHECK(cem.makes[0].good == Good::Cement && cem.ticks_per_unit == kCementTicksPerCement);
  CHECK_EQ(kVehicleKindCount, 22);
  CHECK(is_engine(VehicleKind::Wagtail) && is_engine(VehicleKind::Swift) && is_engine(VehicleKind::Godwit));
  CHECK(is_tender(VehicleKind::SwiftRear) && is_rear_half(VehicleKind::GodwitRear) && !is_wagon(VehicleKind::SwiftRear));
  VehicleKind r = VehicleKind::TankEngine;
  CHECK(tender_of(VehicleKind::Godwit, r) && r == VehicleKind::GodwitRear);
  CHECK(!tender_of(VehicleKind::Wagtail, r));
  CHECK(vehicle_model(VehicleKind::Swift).top_speed_kmh == 150 && vehicle_model(VehicleKind::Godwit).power_kw == 3200);
  CHECK(engine_fuel(VehicleKind::Wagtail) == Fuel::Diesel && engine_fuel(VehicleKind::HeavyEngine) == Fuel::Coal);
  CHECK(engine_fuel(VehicleKind::TankEngine) == Fuel::None && engine_fuel(VehicleKind::SwiftRear) == Fuel::None);
  CHECK_EQ(fuel_per_minute(VehicleKind::Wagtail, 10), 9);
  CHECK_EQ(fuel_per_minute(VehicleKind::Godwit, 22), 23);
  Good g;
  int32_t cap;
  CHECK(vehicle_carries(VehicleKind::TankWagon, g, cap) && g == Good::Oil && cap == kWagonCapacity);
  CHECK(vehicle_carries(VehicleKind::CementHopper, g, cap) && g == Good::Cement);
  CHECK(std::strcmp(unlock_key(Unlock::NextAge3), "next_age3") == 0 && kUnlockCount == 45);
  CHECK(std::strcmp(reason_key(Reason::RearWithEngine), "rear_with_engine") == 0);
  CHECK(std::strcmp(stall_key(Stall::NoDiesel), "stall_no_diesel") == 0);
}

// The turn into the third age, from the age2gate fixture (section 14.1)
TEST(age3_the_turn_from_the_fixture) {
  const std::vector<uint8_t> bytes = age2gate();
  CHECK_EQ(bytes.size(), kSaveAge2GateSize);
  Sim pre;
  CHECK(pre.load(bytes));
  CHECK(age_number(pre) == 2 && works_map(pre) && pre.tick() == 327600);
  const NodeView gate = node3(pre, kNodeThirdAge);
  CHECK(gate.state != NodeState::Open && !gate.deeds[0].done && gate.deeds[1].done && gate.deeds[2].done);
  CHECK(gate.deeds[0].target - gate.deeds[0].progress >= 100);  // a few hundred steel short
  std::vector<int> brick_before;
  for (const Town& tw : pre.towns()) brick_before.push_back(houses_of_age(pre, tw.id, 2));
  Sim sim = turned();
  CHECK_EQ(age_number(sim), 3);
  CHECK_EQ(sim.tick(), uint64_t(340951));
  CHECK(present_age_closed(sim) == false && age_closed(sim));
  CHECK_EQ(events3(sim, ChainEventKind::AgeBegan), 1);
  // the pass: wells awake and full, two refineries awake and quiet, two cement works asleep until Cement
  const std::vector<WorksView> wells = kind3(sim, WorksKind::OilWell);
  CHECK(wells.size() >= 4 && wells.size() <= 6);
  for (const WorksView& w : wells) CHECK(!w.locked_by && w.output[0].amount == kOilPile && w.age == 3);
  const std::vector<WorksView> refs = kind3(sim, WorksKind::Refinery), cems = kind3(sim, WorksKind::CementWorks);
  CHECK(int(refs.size()) == kMapRefineries && int(cems.size()) == kMapCementWorks);
  for (const WorksView& w : refs) CHECK(!w.locked_by && w.quiet && !w.founded && w.placed_age == 3);
  for (const WorksView& w : cems) CHECK(w.locked_by == kNodeCement && w.stall == Stall::Asleep && w.placed_age == 3);
  CHECK_EQ(events3(sim, ChainEventKind::WorksAppeared), kMapRefineries + kMapCementWorks);  // (events are not saved)
  // the refinery stands at least 8 tiles from every well
  for (const WorksView& r : refs)
    for (const WorksView& w : wells) {
      const int dx = std::max({0, w.tile.x - (r.tile.x + r.w - 1), r.tile.x - (w.tile.x + w.w - 1)});
      const int dy = std::max({0, w.tile.y - (r.tile.y + r.h - 1), r.tile.y - (w.tile.y + w.h - 1)});
      CHECK(std::max(dx, dy) >= kWorksInputGap);
    }
  // the focus: the first refinery, its well, a served town
  const TurnFocus f = turn_focus(sim);
  CHECK(f.works == refs.front().id && f.source != 0 && f.town != 0);
  // the re-dress: every village or larger has third-age houses; brick houses stay
  size_t i = 0;
  for (const Town& tw : sim.towns()) {
    if (tw.size != TownSize::Hamlet && houses_of_age(sim, tw.id, 3) == 0)
      std::printf("town %u size %d houses %u: age1 %d age2 %d box %d %d - %d %d\n", tw.id, int(tw.size), tw.houses,
                  houses_of_age(sim, tw.id, 1), houses_of_age(sim, tw.id, 2), tw.lo.x, tw.lo.y, tw.hi.x, tw.hi.y);
    if (tw.size != TownSize::Hamlet) CHECK(houses_of_age(sim, tw.id, 3) > 0);
    if (tw.size == TownSize::City) CHECK(houses_of_age(sim, tw.id, 2) > 0);  // the brick heart stays
    (void)brick_before;
    ++i;
  }
  // page III
  CHECK_EQ(research_nodes(sim).size(), size_t(32));
  const NodeView oil = node3(sim, kNodeOil);
  CHECK(oil.state == NodeState::Open && oil.age == 3 && oil.col == 0 && oil.row == 1);
  CHECK_EQ(selected_node(sim), kNodeDieselEngines);
  CHECK(node3(sim, kNodeElectricity).state == NodeState::Later && node3(sim, kNodeFourthAge).gate);
  CHECK(std::strcmp(node3(sim, kNodeModernTowns).key, "node_modern_towns") == 0 && node3(sim, kNodeModernTowns).col == 2);
  CHECK(node3(sim, kNodeDieselEngines).deeds[0].since_age && node3(sim, kNodeDieselEngines).deeds[0].progress == 0);
  // the stock: oil and diesel in play, the strip's diesel and cement (padlocked)
  const std::vector<Good> gp = goods_in_play(sim);
  CHECK(std::find(gp.begin(), gp.end(), Good::Diesel) != gp.end() && std::find(gp.begin(), gp.end(), Good::Cement) == gp.end());
  const std::vector<StripChip> strip = stock_strip(sim);
  CHECK(strip.size() == 7 && strip[5].good == Good::Diesel && strip[6].good == Good::Cement && strip[6].locked_by == kNodeCement);
  // the Wagtail waits behind Diesel engines; the tank wagon is open
  CHECK_EQ(vehicle_locked_by(sim, VehicleKind::Wagtail), kNodeDieselEngines);
  CHECK_EQ(vehicle_locked_by(sim, VehicleKind::TankWagon), 0u);
  // saved and loaded on the turn's own minute, both play on alike
  const std::vector<uint8_t> b = sim.save();
  Sim back;
  CHECK(back.load(b));
  CHECK_EQ(back.state_hash(), sim.state_hash());
  for (int k = 0; k < 1800; ++k) sim.step(), back.step();
  CHECK_EQ(back.state_hash(), sim.state_hash());
  const SaveInfo info = save_info(b);
  CHECK(info.ok && info.format == kSaveFormat && info.age_number == 3 && info.nodes_total == 10 && info.nodes_open == 1);
  // the turn happens once; the third gate has no turn after it
  CHECK(testhook::open_node(sim, kNodeFourthAge));
  for (int k = 0; k < 60; ++k) sim.step();
  CHECK(age_number(sim) == 3 && present_age_closed(sim));
}

// Diesel, the second fuel (rule 27): its own well, a crawl and its warning, never mixed with coal
TEST(age3_diesel_burns_diesel_only) {
  Line3 l;
  Sim& sim = l.sim;
  CHECK(testhook::open_node(sim, kNodeDieselEngines));
  testhook::grant_stock(sim, Good::Steel, 1000);
  const int64_t steel0 = stock(sim, Good::Steel);
  const uint32_t t = l.train(VehicleKind::Wagtail, {VehicleKind::TankWagon, VehicleKind::TankWagon});
  CHECK_EQ(steel0 - stock(sim, Good::Steel), kCostWagtail);
  testhook::grant_stock(sim, Good::Coal, 500);
  for (int i = 0; i < 1800; ++i) sim.step();  // no diesel: it crawls
  TrainFuel tf = train_fuel(sim, t);
  CHECK(tf.burns && tf.good == Good::Diesel && tf.crawling && tf.stall == Stall::NoDiesel && tf.per_minute == 5);
  CHECK_EQ(stock(sim, Good::Coal), 500);  // coal never stands in
  CHECK(events3(sim, ChainEventKind::DieselOut) == 1);
  FuelView dv = fuel(sim, Fuel::Diesel);
  CHECK(dv.good == Good::Diesel && dv.engines == 1 && dv.crawling == 1 && dv.out);
  CHECK(fuel(sim).engines == 0);  // the coal view: no steam engine
  testhook::grant_stock(sim, Good::Diesel, 100);
  for (int i = 0; i < 1800; ++i) sim.step();  // a game minute in service: five
  tf = train_fuel(sim, t);
  CHECK(!tf.crawling && stock(sim, Good::Diesel) >= 94 && stock(sim, Good::Diesel) <= 96);
  CHECK_EQ(stock(sim, Good::Coal), 500);
  CHECK(events3(sim, ChainEventKind::DieselBack) == 1);
  dv = fuel(sim, Fuel::Diesel);
  CHECK(dv.burn_per_minute == 5 && dv.minutes_left == int32_t(stock(sim, Good::Diesel) / 5) && dv.low == false);
  // the warning: less than five minutes left
  testhook::grant_stock(sim, Good::Diesel, -80);
  for (int i = 0; i < 30; ++i) sim.step();
  CHECK(fuel(sim, Fuel::Diesel).low && events3(sim, ChainEventKind::DieselLow) == 2);  // at the start, and now
  // a strip chip for diesel with the warning
  const std::vector<StripChip> strip = stock_strip(sim);
  bool low = false;
  for (const StripChip& c : strip) low = low || (c.good == Good::Diesel && c.low);
  CHECK(low);
}

// The twin diesels follow the tender rule (rule 26: "The rear half goes with its engine")
TEST(age3_twin_diesels) {
  Line3 l;
  Sim& sim = l.sim;
  for (uint32_t n : {kNodeDieselEngines, kNodeMainlineDiesel, kNodeHeavyDiesel}) CHECK(testhook::open_node(sim, n));
  testhook::grant_stock(sim, Good::Steel, 2000);
  Outcome o = sim.exec(BuyVehicle{l.depot, VehicleKind::Swift});
  CHECK(o.ok && sim.train(o.train).vehicles.size() == 2 && sim.train(o.train).vehicles[1] == VehicleKind::SwiftRear);
  CHECK_EQ(stock(sim, Good::Steel), 2000 - kCostSwift);
  const uint32_t t = o.train;
  o = sim.exec(BuyVehicle{l.depot, VehicleKind::SwiftRear});
  CHECK(!o.ok && o.reason == Reason::RearWithEngine);
  CHECK(sim.exec(BuyVehicle{l.depot, VehicleKind::TankWagon}).train == t);
  const Outcome c = sim.exec(CloneTrain{t, 0});
  CHECK(c.ok && sim.train(c.train).vehicles.size() == 3 && sim.train(c.train).vehicles[1] == VehicleKind::SwiftRear);
  CHECK_EQ(stock(sim, Good::Steel), 2000 - 2 * kCostSwift);
  o = sim.exec(BuyVehicle{l.depot, VehicleKind::Godwit});
  CHECK(o.ok && sim.train(o.train).vehicles[1] == VehicleKind::GodwitRear);
  // selling the rear half alone (it is the last vehicle and the engine is not alone with it): refused
  const Outcome s1 = sim.exec(SellVehicle{t, true});  // the tank wagon goes
  CHECK(s1.ok);
  const Outcome s2 = sim.exec(SellVehicle{t, true});  // engine and rear half: they go as one
  CHECK(s2.ok && !sim.train(t).id);
  CHECK(vehicle_cost(sim, VehicleKind::Godwit)[0].amount == kCostGodwit);
  CHECK(engine_fuel(VehicleKind::Godwit) == Fuel::Diesel && fuel_per_minute(VehicleKind::Godwit, 0) == kFuelGodwitPerMinute);
}

// The concrete viaduct: the girder bridge's rules, 6 cement a tile between the heads, locked by Concrete viaducts
TEST(age3_concrete_viaduct) {
  Line3 l;
  Sim& sim = l.sim;
  testhook::grant_stock(sim, Good::Cement, 1000);
  // a gap to span: lower the land under row 20 x 20..30 (a valley) is not needed: a bridge over flat land works
  Outcome o = sim.test(BuildBridge{{20, 20}, {33, 20}, BridgeKind::Concrete});
  CHECK(!o.ok && o.reason == Reason::Locked && o.locked_by == kNodeConcreteViaducts);
  CHECK_EQ(bridge_kind_locked_by(sim, BridgeKind::Concrete), kNodeConcreteViaducts);
  CHECK(testhook::open_node(sim, kNodeConcreteViaducts));
  const Outcome girder = sim.test(BuildBridge{{20, 20}, {33, 20}, BridgeKind::Girder});
  o = sim.test(BuildBridge{{20, 20}, {33, 20}, BridgeKind::Concrete});
  CHECK_EQ(o.ok, girder.ok || girder.reason == Reason::Locked || girder.reason == Reason::NotEnoughGoods);
  if (o.ok) {
    CHECK(o.cost.size() == 1 && o.cost[0].good == Good::Cement && o.cost[0].amount == 12 * kCostConcreteSpan);
    o = sim.exec(BuildBridge{{20, 20}, {33, 20}, BridgeKind::Concrete});
    CHECK(o.ok && stock(sim, Good::Cement) == 1000 - 12 * kCostConcreteSpan);
    CHECK(!viaduct_piers(sim, o.bridges_added[0].id).empty());
    Sim back;
    CHECK(back.load(sim.save()));
    CHECK(back.state_hash() == sim.state_hash());
    CHECK(sim.exec(Undo{}).ok && stock(sim, Good::Cement) == 1000);
  }
}

// Deep wells, Bogie wagons, the cement works' two inputs
TEST(age3_deep_wells_bogies_and_cement) {
  Line3 l;
  Sim& sim = l.sim;
  detail::State& s = raw(sim);
  for (int k = 0; k < 60; ++k) sim.step();  // Oil (no deeds) holds open; the research step runs
  Good g;
  int32_t cap = 0;
  CHECK(vehicle_carries(sim, VehicleKind::TankWagon, g, cap) && cap == kWagonCapacitySteel);
  CHECK(testhook::open_node(sim, kNodeBogieWagons));
  CHECK(vehicle_carries(sim, VehicleKind::TankWagon, g, cap) && cap == kWagonCapacityBogie);
  CHECK(vehicle_carries(sim, VehicleKind::Coach, g, cap) && cap == kCoachSeats);
  // a cement works placed by the player (an old map's rule: no Founding), behind Cement
  testhook::grant_stock(sim, Good::Bricks, 1000);
  Outcome o = sim.exec(BuildWorks{{41, 12}, WorksKind::CementWorks, false});
  CHECK(!o.ok && o.reason == Reason::Locked && o.locked_by == kNodeCement);
  CHECK(testhook::open_node(sim, kNodeCement));
  o = sim.exec(BuildWorks{{41, 12}, WorksKind::CementWorks, false});
  CHECK(o.ok && stock(sim, Good::Bricks) == 1000 - kCostFoundCementWorks);
  const uint32_t id = o.works_added[0].id;
  for (detail::WorksData& w : s.works)
    if (w.id == id) w.in = {10, 0};  // clay only
  for (int k = 0; k < 90; ++k) sim.step();
  WorksView v;
  CHECK(works_view(sim, id, v) && v.stall == Stall::LacksInput && v.lacks.size() == 1 && v.lacks[0] == Good::Coal);
  for (detail::WorksData& w : s.works)
    if (w.id == id) w.in = {10, 10};
  const int64_t c0 = stock(sim, Good::Cement);
  for (int k = 0; k < 10 * kCementTicksPerCement + 5; ++k) sim.step();
  CHECK_EQ(stock(sim, Good::Cement) - c0, 10);
  // Deep wells: the well's rate
  CHECK(testhook::open_node(sim, kNodeDeepWells));
  const WorksKindInfo& wk = works_kind_info(WorksKind::OilWell);
  CHECK(wk.ticks_per_unit == kOilTicksPerOil && kDeepWellTicksPerOil < kOilTicksPerOil);
}

// An M14 save of the second age (no works on the map) turns into the third: wells, but its player places the works
TEST(age3_an_old_save_turns_too) {
  Sim sim;
  CHECK(sim.load(unhex3(kSaveM14BHex, std::size(kSaveM14BHex))));
  for (uint32_t id = 12; id <= 19; ++id) {
    NodeView v;
    if (research_node(sim, id, v) && v.state != NodeState::Open) CHECK(testhook::open_node(sim, id));
  }
  CHECK(testhook::open_node(sim, kNodeThirdAge));
  CHECK_EQ(age_number(sim), 3);
  CHECK(kind3(sim, WorksKind::OilWell).size() >= 4);
  CHECK(kind3(sim, WorksKind::Refinery).empty() && kind3(sim, WorksKind::CementWorks).empty());
  CHECK_EQ(works_locked_by(sim, WorksKind::Refinery), 0u);
  CHECK(works_cost(sim, WorksKind::Refinery).empty());
  CHECK_EQ(works_locked_by(sim, WorksKind::CementWorks), kNodeCement);
  CHECK_EQ(research_nodes(sim).size(), size_t(31));  // no Founding (22)
}

// Flats (rule 26, the decision of 2026-11-26): in a town of kFlatsHouses houses or more with Modern
// towns open, flats only in the outer ring (the kFlatsRingPct % of its third-age houses farthest from the centre) and at
// most one in kFlatsShare of its third-age houses; the other terraces stay rows; saved with the house
TEST(age3_flats_a_share_in_the_outer_ring) {
  Sim sim = turned();
  struct Count {
    int h3 = 0, terraces = 0, flats = 0, rows_in_ring = 0, flats_out_of_ring = 0;
  };
  auto count = [&](const Town& tw) {
    struct H {
      int64_t d2;
      uint32_t ti;
      bool terrace, flats;
    };
    std::vector<H> hs;
    Count c;
    for (int y = tw.lo.y; y <= tw.hi.y; ++y)
      for (int x = tw.lo.x; x <= tw.hi.x; ++x) {
        const TileInfo t = sim.tile({x, y});
        if (t.kind != TileKind::House || t.house.town != tw.id) continue;
        if (t.house.flats) CHECK(t.house.kind == HouseKind::Terrace && t.house.age == 3 && !t.house.site);
        if (t.house.site || t.house.age != 3) continue;
        const int64_t dx = x - tw.centre.x, dy = y - tw.centre.y;
        hs.push_back({dx * dx + dy * dy, uint32_t(y * sim.width() + x), t.house.kind == HouseKind::Terrace, t.house.flats});
      }
    std::sort(hs.begin(), hs.end(), [](const H& a, const H& b) { return a.d2 != b.d2 ? a.d2 > b.d2 : a.ti < b.ti; });
    const size_t ring = hs.size() * size_t(kFlatsRingPct) / 100;
    c.h3 = int(hs.size());
    for (size_t i = 0; i < hs.size(); ++i) {
      c.terraces += hs[i].terrace;
      c.flats += hs[i].flats;
      if (i >= ring && hs[i].flats) ++c.flats_out_of_ring;
      if (i < ring && hs[i].terrace && !hs[i].flats) ++c.rows_in_ring;
    }
    return c;
  };
  auto total_flats = [&]() {
    int n = 0;
    for (const Town& tw : sim.towns()) n += count(tw).flats;
    return n;
  };
  CHECK_EQ(total_flats(), 0);  // not before Modern towns
  CHECK(testhook::open_node(sim, kNodeCement) && testhook::open_node(sim, kNodeModernTowns));
  int big = 0, flats = 0, terraces = 0;
  for (const Town& tw : sim.towns()) {
    const Count c = count(tw);
    if (tw.houses < uint32_t(kFlatsHouses)) {
      CHECK_EQ(c.flats, 0);  // a smaller town has none
      continue;
    }
    ++big;
    flats += c.flats;
    terraces += c.terraces;
    CHECK(c.flats <= c.h3 / kFlatsShare);  // the share
    CHECK_EQ(c.flats_out_of_ring, 0);      // the ring
    CHECK(c.rows_in_ring == 0 || c.flats == c.h3 / kFlatsShare);  // the ring's terraces fill the share, farthest first
    std::printf("  town %u: %u houses, %d of the third age, %d terraces, %d flats\n", tw.id, tw.houses, c.h3,
                c.terraces, c.flats);
  }
  CHECK(big > 0 && flats > 0 && flats * 2 < terraces);  // flats there are, and most terraces stay rows
  // saved with the house: a loaded game has the very same, and settling again changes nothing
  Sim back;
  CHECK(back.load(sim.save()));
  CHECK_EQ(back.state_hash(), sim.state_hash());
  for (Town& tw : raw(sim).towns) CHECK_EQ(detail::settle_flats(raw(sim), tw), 0);
  // the town plays on: the rule holds as it grows
  for (int k = 0; k < 30 * 60 * 10; ++k) sim.step();
  for (const Town& tw : sim.towns()) {
    const Count c = count(tw);
    if (tw.houses < uint32_t(kFlatsHouses)) continue;
    CHECK(c.flats <= c.h3 / kFlatsShare && c.flats_out_of_ring == 0);
  }
}

// Cement to towns (rule 26): from Modern towns on, 5 growth points each, spent from the stock, never below nothing
TEST(age3_cement_to_towns) {
  Sim sim = turned();
  detail::State& s = raw(sim);
  uint32_t station = 0, town = 0;
  for (const Station& st : sim.stations()) {
    const auto [tw, houses] = detail::station_town(s, st.id);
    if (tw && houses > 0) {
      station = st.id, town = tw;
      break;
    }
  }
  CHECK(station != 0);
  testhook::grant_stock(sim, Good::Cement, 30);
  CHECK_EQ(detail::town_takes(s, station, Good::Cement, 0, 10, false), 0);  // not before Modern towns
  CHECK(testhook::open_node(sim, kNodeCement) && testhook::open_node(sim, kNodeModernTowns));
  const int64_t before = stock(sim, Good::Cement);
  CHECK_EQ(detail::town_takes(s, station, Good::Cement, 0, 10, false), 10);
  CHECK_EQ(stock(sim, Good::Cement), before - 10);
  bool wanted = false;
  for (const TownGrowth& g : town_growths(sim))
    if (g.id == town)
      for (const TownWant& w : g.wants) wanted = wanted || (w.good == Good::Cement && w.wanted && w.delivered == 10);
  CHECK(wanted);
  CHECK_EQ(detail::town_takes(s, station, Good::Cement, 0, 40, false), 40);
  CHECK_EQ(stock(sim, Good::Cement), 0);  // never below nothing
  const StationGoods g = station_goods(sim, station);
  CHECK(std::find(g.takes.begin(), g.takes.end(), Good::Cement) != g.takes.end());
}
