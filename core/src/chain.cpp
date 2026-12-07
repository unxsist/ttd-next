// The first chain (step 2a): goods and the company stock, sources and works, a station's reach, goods waiting at
// stations and on wagons, loading and unloading, costs in goods, research nodes and their deeds, sandbox.
// The rules: docs/rules/16-goods-and-stock.md and 17-research.md. All integer, deterministic, no unordered iteration.
#include "wb/chain.h"
#include "wb/age.h"
#include "wb/demand.h"

#include <algorithm>
#include <cstdlib>
#include <map>
#include <utility>

#include "state.h"

namespace wb {

using namespace detail;

// ---- tables ----

namespace {
constexpr uint64_t kWorkingTicks = 150;  // "working" for 5 seconds after a unit is made (longer than a camp's beat)
constexpr size_t kEventsKept = 64;

const GoodInfo kGoods[kGoodCount] = {
    // good, key, name, raw, spent (a chip of the stock strip), people
    {Good::Logs, "logs", "Logs", true, false, false},
    {Good::Timber, "timber", "Timber", false, true, false},
    {Good::Coal, "coal", "Coal", true, true, false},
    {Good::IronOre, "iron_ore", "Iron ore", true, false, false},
    {Good::Iron, "iron", "Iron", false, true, false},
    {Good::Passengers, "passengers", "Passengers", false, false, true},
    // 3 (docs/rules/24-the-second-age.md)
    {Good::Clay, "clay", "Clay", true, false, false},
    {Good::Bricks, "bricks", "Bricks", false, true, false},
    {Good::Steel, "steel", "Steel", false, true, false},
    // 4a (docs/rules/26-the-third-age.md)
    {Good::Oil, "oil", "Oil", true, false, false},
    {Good::Diesel, "diesel", "Diesel", false, true, false},
    {Good::Cement, "cement", "Cement", false, true, false},
};

const std::vector<WorksKindInfo>& kinds() {
  static const std::vector<WorksKindInfo> k = {
      {WorksKind::Camp, "camp", "Woodcutters' camp", true, 2, 2, {}, {{Good::Logs, 1}}, kCampTicksPerLog, kCampPile},
      {WorksKind::Sawmill, "sawmill", "Sawmill", false, 3, 2, {{Good::Logs, 1}}, {{Good::Timber, 1}},
       kSawTicksPerTimber, kSawPile},
      // 2b (docs/rules/20-the-first-age.md)
      {WorksKind::CoalPit, "coal_pit", "Coal pit", true, 2, 2, {}, {{Good::Coal, 1}}, kPitTicksPerCoal, kPitPile},
      {WorksKind::OreMine, "ore_mine", "Ore mine", true, 2, 2, {}, {{Good::IronOre, 1}}, kMineTicksPerOre, kMinePile},
      {WorksKind::Ironworks, "ironworks", "Ironworks", false, 4, 3, {{Good::IronOre, 1}, {Good::Coal, 1}},
       {{Good::Iron, 1}}, kIronTicksPerIron, kIronPile},
      // 3 (docs/rules/24-the-second-age.md)
      {WorksKind::ClayPit, "clay_pit", "Clay pit", true, 2, 2, {}, {{Good::Clay, 1}}, kClayTicksPerClay, kClayPile},
      {WorksKind::Brickworks, "brickworks", "Brickworks", false, 3, 3, {{Good::Clay, 1}}, {{Good::Bricks, 1}},
       kBrickTicksPerBrick, kBrickPile},
      {WorksKind::Steelworks, "steelworks", "Steelworks", false, 4, 3, {{Good::Iron, 1}, {Good::Coal, 1}},
       {{Good::Steel, 1}}, kSteelTicksPerSteel, kSteelPile},
      // 4a (docs/rules/26-the-third-age.md)
      {WorksKind::OilWell, "oil_well", "Oil well", true, 2, 2, {}, {{Good::Oil, 1}}, kOilTicksPerOil, kOilPile},
      {WorksKind::Refinery, "refinery", "Refinery", false, 4, 3, {{Good::Oil, 1}}, {{Good::Diesel, 1}},
       kDieselTicksPerDiesel, kDieselPile},
      {WorksKind::CementWorks, "cement_works", "Cement works", false, 3, 4, {{Good::Clay, 1}, {Good::Coal, 1}},
       {{Good::Cement, 1}}, kCementTicksPerCement, kCementPile},
  };
  return k;
}

struct DeedDef {
  DeedKind kind;
  Good good;
  int64_t target;
  WorksKind works = WorksKind::Camp;  // SourcesServed
};
struct NodeDef {
  uint32_t id;
  const char* key;
  const char* name;
  bool later;
  int8_t col, row;
  std::vector<uint32_t> after;
  std::vector<Unlock> opens;
  std::vector<DeedDef> deeds;
  uint8_t age = 1;
  bool gate = false;
};
// The first age's research (a map with MapOptions::mines; docs/rules/17-research.md, 20-the-first-age.md): ten nodes
// and the Later node beyond the gate. Ids are stable; the vector is in id order.
const std::vector<NodeDef>& age_node_defs() {
  const Good T = Good::Timber, C = Good::Coal, I = Good::Iron, P = Good::Passengers;
  static const std::vector<NodeDef> n = {
      {kNodeSignalling, "node_signalling", "Signalling", false, 0, 0, {}, {Unlock::Signals},
       {{DeedKind::Made, T, kDeedSignallingTimber}, {DeedKind::TrainsOwned, T, kDeedSignallingTrains}}},
      {kNodeStrongerEngine, "node_stronger_engine", "A stronger engine", false, 1, 1, {kNodeCoal},
       {Unlock::TenderEngine}, {{DeedKind::Made, C, kDeedEngineCoal}, {DeedKind::TownsLinked, T, kDeedEngineTowns}}},
      {kNodeBridgesTunnels, "node_bridges_tunnels", "Bridges and tunnels", false, 1, 0, {kNodeSignalling},
       {Unlock::LongBridges, Unlock::Tunnels},
       {{DeedKind::Made, T, kDeedBridgesTimberAge}, {DeedKind::Stations, T, kDeedBridgesStations}}},
      {kNodeBrickStone, "node_brick_stone", "Brick and stone", true, 5, 1, {kNodeNextAge}, {}, {}, 2},
      {kNodeNextAge, "node_next_age", "The next age", false, 4, 1,
       {kNodeGoodsEngine, kNodeGrand, kNodeTownSupplies}, {Unlock::NextAge},
       {{DeedKind::Made, I, kDeedGateIron}, {DeedKind::TownHouses, T, int64_t(kCityHouses)},
        {DeedKind::NodesOpen, T, 9}},
       1, true},
      {kNodeCoal, "node_coal", "Coal", false, 0, 1, {}, {Unlock::CoalPits, Unlock::CoalWagon},
       {{DeedKind::Made, T, kDeedCoalTimber}, {DeedKind::SourcesServed, T, kDeedCoalCamps, WorksKind::Camp}}},
      {kNodePassengerService, "node_passenger_service", "Passenger service", false, 0, 2, {}, {Unlock::BigStations},
       {{DeedKind::Carried, P, kDeedPassengerCarried}, {DeedKind::TownHouses, T, kDeedPassengerHouses}}},
      {kNodeTownSupplies, "node_town_supplies", "Town supplies", false, 1, 2, {kNodePassengerService},
       {Unlock::TownSupplies},
       {{DeedKind::Carried, P, kDeedSuppliesCarried}, {DeedKind::TownsServed, T, kDeedSuppliesTowns}}},
      {kNodeIron, "node_iron", "Iron", false, 2, 1, {kNodeStrongerEngine},
       {Unlock::OreMines, Unlock::Ironworks, Unlock::OreWagon, Unlock::FlatWagon},
       {{DeedKind::Made, C, kDeedIronCoal}, {DeedKind::TrainsOwned, T, kDeedIronTrains}}},
      {kNodeGoodsEngine, "node_goods_engine", "A goods engine", false, 3, 1, {kNodeIron},
       {Unlock::GoodsEngine, Unlock::LongTrains},
       {{DeedKind::Made, I, kDeedGoodsIron}, {DeedKind::TownHouses, T, kDeedGoodsHouses}}},
      {kNodeGrand, "node_grand", "Iron bridges and big stations", false, 3, 0, {kNodeIron, kNodeBridgesTunnels},
       {Unlock::IronBridges, Unlock::GrandStations},
       {{DeedKind::Made, I, kDeedGrandIron}, {DeedKind::Stations, T, kDeedGrandStations}}},
  };
  return n;
}
// 3: the research once the first age has turned (docs/rules/24-the-second-age.md): the first age's nodes as they
// were, Brick and stone moved to the head of page II, the second age's nine nodes and its gate, Oil beyond. Ids are
// stable; the vector is in id order. Its locks hold on a map of the ages before the turn too (unlock_locked_by), so
// nothing of the second age is open in the first.
const std::vector<NodeDef>& age2_node_defs() {
  const Good B = Good::Bricks, C = Good::Coal, S = Good::Steel, P = Good::Passengers, T = Good::Timber;
  static const std::vector<NodeDef> n = [&] {
    std::vector<NodeDef> v = age_node_defs();
    v[kNodeBrickStone - 1] = {kNodeBrickStone, "node_brick_stone", "Brick and stone", false, 0, 1, {},
                              {Unlock::ClayPits, Unlock::Brickworks, Unlock::ClayWagon, Unlock::BrickVan}, {}, 2};
    const std::vector<NodeDef> more = {
        {kNodeBrickTowns, "node_brick_towns", "Brick towns", false, 1, 0, {kNodeBrickStone}, {Unlock::TownBricks},
         {{DeedKind::Made, B, kDeedBrickTownsBricks}, {DeedKind::TownsServed, T, kDeedBrickTownsTowns}}, 2},
        {kNodeSteel, "node_steel", "Steel", false, 1, 1, {kNodeBrickStone}, {Unlock::Steelworks, Unlock::IronRides},
         {{DeedKind::Made, B, kDeedSteelBricks}, {DeedKind::SourcesServed, T, kDeedSteelPits, WorksKind::ClayPit}}, 2},
        {kNodeDeepPits, "node_deep_pits", "Deep pits", false, 1, 2, {kNodeBrickStone}, {Unlock::DeepPits},
         {{DeedKind::Made, C, kDeedDeepCoal}, {DeedKind::TrainsOwned, T, kDeedDeepTrains}}, 2},
        {kNodeViaducts, "node_viaducts", "Viaducts", false, 2, 0, {kNodeBrickTowns}, {Unlock::Viaducts},
         {{DeedKind::Made, B, kDeedViaductBricks}, {DeedKind::Stations, T, kDeedViaductStations}}, 2},
        {kNodeExpress, "node_express", "Express engine", false, 2, 1, {kNodeSteel}, {Unlock::ExpressEngine},
         {{DeedKind::Carried, P, kDeedExpressPassengers}, {DeedKind::Made, S, kDeedExpressSteel}}, 2},
        {kNodeHeavy, "node_heavy", "Heavy goods engine", false, 2, 2, {kNodeSteel, kNodeDeepPits},
         {Unlock::HeavyEngine},
         {{DeedKind::Made, S, kDeedHeavySteel}, {DeedKind::SourcesServed, T, kDeedHeavyPits, WorksKind::CoalPit}}, 2},
        {kNodeSteelWagons, "node_steel_wagons", "Steel wagons", false, 3, 1, {kNodeViaducts, kNodeExpress},
         {Unlock::SteelWagons},
         {{DeedKind::Made, S, kDeedWagonsSteel}, {DeedKind::TownsServed, T, kDeedWagonsTowns}}, 2},
        {kNodeLongTrains2, "node_long_trains2", "Long trains", false, 3, 2, {kNodeHeavy}, {Unlock::VeryLongTrains},
         {{DeedKind::Made, S, kDeedLongSteel}, {DeedKind::SourcesServed, T, kDeedLongMines, WorksKind::OreMine}}, 2},
        {kNodeThirdAge, "node_age3", "The third age", false, 4, 1, {kNodeSteelWagons, kNodeLongTrains2},
         {Unlock::NextAge2},
         {{DeedKind::Made, S, kDeedGate2Steel}, {DeedKind::ServedCities, T, kDeedGate2Cities},
          {DeedKind::NodesOpen, T, 9}},
         2, true},
        {kNodeOil, "node_oil", "Oil", true, 5, 1, {kNodeThirdAge}, {}, {}, 3},
    };
    v.insert(v.end(), more.begin(), more.end());
    return v;
  }();
  return n;
}
// 4a: the research once the second age has turned (docs/rules/26-the-third-age.md): the first two ages' nodes as
// they were, Oil (21) moved to the head of page III and opened in the turn, page III's nine nodes and its gate,
// Electricity beyond. In id order (22, Founding, only on a works map: the caller adds it).
const std::vector<NodeDef>& age3_node_defs() {
  const Good D = Good::Diesel, O = Good::Oil, C = Good::Cement, P = Good::Passengers, T = Good::Timber;
  static const std::vector<NodeDef> n = [&] {
    std::vector<NodeDef> v = age2_node_defs();
    v[kNodeOil - 1] = {kNodeOil, "node_oil", "Oil", false, 0, 1, {},
                       {Unlock::OilWells, Unlock::Refinery, Unlock::TankWagon}, {}, 3};
    const std::vector<NodeDef> more = {
        {kNodeDieselEngines, "node_diesel_engines", "Diesel engines", false, 1, 0, {kNodeOil}, {Unlock::Wagtail},
         {{DeedKind::Made, D, kDeedDieselEnginesDiesel}, {DeedKind::TrainsRunning, T, kDeedDieselEnginesRunning}}, 3},
        {kNodeCement, "node_cement", "Cement", false, 1, 1, {kNodeOil}, {Unlock::CementWorks},
         {{DeedKind::Made, D, kDeedCementDiesel}, {DeedKind::SourcesServed, T, kDeedCementWells, WorksKind::OilWell}}, 3},
        {kNodeDeepWells, "node_deep_wells", "Deep wells", false, 1, 2, {kNodeOil}, {Unlock::DeepWells},
         {{DeedKind::Made, O, kDeedDeepWellsOil}, {DeedKind::TrainsOwned, T, kDeedDeepWellsTrains}}, 3},
        {kNodeModernTowns, "node_modern_towns", "Modern towns", false, 2, 1, {kNodeCement},
         {Unlock::TownCement, Unlock::CementHopper},
         {{DeedKind::Made, C, kDeedModernCement}, {DeedKind::TownHouses, T, kDeedModernHouses}}, 3},
        {kNodeMainlineDiesel, "node_mainline_diesel", "Mainline diesel", false, 2, 0, {kNodeDieselEngines},
         {Unlock::Swift},
         {{DeedKind::Carried, P, kDeedMainlinePassengers}, {DeedKind::Made, D, kDeedMainlineDiesel}}, 3},
        {kNodeHeavyDiesel, "node_heavy_diesel", "Heavy diesel", false, 2, 2, {kNodeDieselEngines, kNodeDeepWells},
         {Unlock::Godwit},
         {{DeedKind::Made, D, kDeedHeavyDiesel}, {DeedKind::SourcesServed, T, kDeedHeavyWells, WorksKind::OilWell}}, 3},
        {kNodeConcreteViaducts, "node_concrete_viaducts", "Concrete viaducts", false, 3, 1, {kNodeModernTowns},
         {Unlock::ConcreteViaducts},
         {{DeedKind::Made, C, kDeedConcreteCement}, {DeedKind::Stations, T, kDeedConcreteStations}}, 3},
        {kNodeBogieWagons, "node_bogie_wagons", "Bogie wagons", false, 3, 0, {kNodeMainlineDiesel},
         {Unlock::BogieWagons},
         {{DeedKind::Made, C, kDeedBogieCement}, {DeedKind::TownsServed, T, kDeedBogieTowns}}, 3},
        {kNodeFourthAge, "node_age4", "The fourth age", false, 4, 1,
         {kNodeBogieWagons, kNodeConcreteViaducts, kNodeHeavyDiesel}, {Unlock::NextAge3},
         {{DeedKind::Made, D, kDeedGate3Diesel}, {DeedKind::ServedCities, T, kDeedGate3Cities},
          {DeedKind::NodesOpen, T, 9}},
         3, true},
        {kNodeElectricity, "node_electricity", "Electricity", true, 5, 1, {kNodeFourthAge}, {}, {}, 4},
    };
    v.insert(v.end(), more.begin(), more.end());
    return v;
  }();
  return n;
}
// Step 2a's research: a map without mines keeps it exactly.
const std::vector<NodeDef>& chain_node_defs() {
  static const std::vector<NodeDef> n = {
      {kNodeSignalling, "node_signalling", "Signalling", false, 0, 0, {}, {Unlock::Signals},
       {{DeedKind::Made, Good::Timber, kDeedSignallingTimber},
        {DeedKind::TrainsOwned, Good::Timber, kDeedSignallingTrains}}},
      {kNodeStrongerEngine, "node_stronger_engine", "A stronger engine", false, 0, 1, {}, {Unlock::TenderEngine},
       {{DeedKind::Made, Good::Timber, kDeedEngineTimber}, {DeedKind::TownsLinked, Good::Timber, kDeedEngineTowns}}},
      {kNodeBridgesTunnels, "node_bridges_tunnels", "Bridges and tunnels", false, 0, 2, {},
       {Unlock::LongBridges, Unlock::Tunnels},
       {{DeedKind::Made, Good::Timber, kDeedBridgesTimber}, {DeedKind::Stations, Good::Timber, kDeedBridgesStations}}},
      {kNodeBrickStone, "node_brick_stone", "Brick and stone", true, 1, 1,
       {kNodeSignalling, kNodeStrongerEngine, kNodeBridgesTunnels}, {}, {}},
      {kNodeNextAge, "node_next_age", "The next age", true, 2, 1, {kNodeBrickStone}, {}, {}},
  };
  return n;
}
// 3b: on a works map (MapOptions::works; docs/rules/25-works-on-the-map.md) the first age has Founding too (id 22,
// col 3 row 2, after Iron), and its gate waits for it. These lists are in id order but no longer one entry per id
// (the first age's skips 12 to 21): look a node up by id (node_def), never by index.
NodeDef founding_def() {
  return {kNodeFounding, "node_founding", "Founding", false, 3, 2, {kNodeIron}, {Unlock::Founding},
          {{DeedKind::Made, Good::Iron, kDeedFoundingIron}, {DeedKind::TrainsOwned, Good::Timber, kDeedFoundingTrains}}};
}
const std::vector<NodeDef>& works_age_node_defs() {
  static const std::vector<NodeDef> n = [] {
    std::vector<NodeDef> v = age_node_defs();
    v[kNodeNextAge - 1].after.push_back(kNodeFounding);
    v.push_back(founding_def());
    return v;
  }();
  return n;
}
const std::vector<NodeDef>& works_age2_node_defs() {
  static const std::vector<NodeDef> n = [] {
    std::vector<NodeDef> v = age2_node_defs();
    v[kNodeNextAge - 1].after.push_back(kNodeFounding);
    v.push_back(founding_def());
    return v;
  }();
  return n;
}
// 4a: the third age's lists, in id order: 1 to 21, Founding (22) on a works map, 23 to 32
const std::vector<NodeDef>& age3_list(bool works) {
  static const std::vector<NodeDef> with = [] {
    std::vector<NodeDef> v = age3_node_defs();
    v[kNodeNextAge - 1].after.push_back(kNodeFounding);
    v.insert(v.begin() + kNodeOil, founding_def());
    return v;
  }();
  return works ? with : age3_node_defs();
}
// 3d (docs/rules/28-demand.md): on a demand map the first age's nodes that counted goods made count asks met (the
// first node, Signalling, keeps its deeds: the first line plays as before). The second and third ages' are as they are.
std::vector<NodeDef> demand_patch(std::vector<NodeDef> v) {
  for (NodeDef& d : v) {
    int64_t asks = 0;
    switch (d.id) {
      case kNodeCoal: asks = kDeedCoalAsks; break;
      case kNodeTownSupplies: asks = kDeedSuppliesAsks; break;
      case kNodeBridgesTunnels: asks = kDeedBridgesAsks; break;
      case kNodeIron: asks = kDeedIronAsks; break;
      case kNodeFounding: asks = kDeedFoundingAsks; break;
      case kNodeNextAge: asks = kDeedGateAsks; break;
      default: break;
    }
    if (asks && !d.deeds.empty()) d.deeds[0] = {DeedKind::AsksMet, Good::Timber, asks};
  }
  return v;
}
const std::vector<NodeDef>& demand_defs(uint8_t age) {
  static const std::vector<NodeDef> a1 = demand_patch(works_age_node_defs());
  static const std::vector<NodeDef> a2 = demand_patch(works_age2_node_defs());
  static const std::vector<NodeDef> a3 = demand_patch(age3_list(true));
  return age >= 3 ? a3 : age >= 2 ? a2 : a1;
}
const std::vector<NodeDef>& defs_for(const MapOptions& o, uint8_t age) {
  if (!o.mines) return chain_node_defs();
  if (o.demand && o.works) return demand_defs(age);
  if (age >= 3) return age3_list(o.works);
  if (o.works) return age >= 2 ? works_age2_node_defs() : works_age_node_defs();
  return age >= 2 ? age2_node_defs() : age_node_defs();
}
const std::vector<NodeDef>& node_defs(const State& s) { return defs_for(s.opts, s.age); }
// Every node whose opening a lock may wait for (3: on a map of the ages the second age's are known before the turn).
const std::vector<NodeDef>& lock_defs(const State& s) { return defs_for(s.opts, 3); }
const NodeDef* node_def(const State& s, uint32_t id) {
  for (const NodeDef& d : node_defs(s))
    if (d.id == id) return &d;
  return nullptr;
}
// The node slots the state keeps (State::nodes is by id - 1): the highest id of the list.
size_t node_slots(const std::vector<NodeDef>& defs) {
  size_t n = 0;
  for (const NodeDef& d : defs) n = std::max<size_t>(n, d.id);
  return n;
}

const State& st(const Sim& sim) { return sim.state(); }

// What a wagon carries on this map: on a map without the first age (no mines) only step 2a's wagons carry anything
// (a coach nothing), so older games load, wait for full loads and leave exactly as they did.
// 3: the covered van carries bricks from Brick and stone on; goods wagons carry kWagonCapacitySteel with Steel wagons.
bool carries(const State& s, VehicleKind k, Good& g, int32_t& cap) {
  if (k == VehicleKind::CoveredVan && age2_open(s, Unlock::BrickVan)) {
    g = Good::Bricks;
    cap = kWagonCapacity;
  } else if (!vehicle_carries(k, g, cap)) {
    return false;
  }
  if (!(s.opts.mines || k == VehicleKind::LogWagon || k == VehicleKind::OpenWagon)) return false;
  if (g != Good::Passengers && age2_open(s, Unlock::SteelWagons)) cap = kWagonCapacitySteel;
  if (g != Good::Passengers && age3_open(s, Unlock::BogieWagons)) cap = kWagonCapacityBogie;  // 4a
  return true;
}

TileXY works_hi(const WorksData& w) { return {w.tile.x + w.w() - 1, w.tile.y + w.h() - 1}; }

// Distance (the larger of x and y) from tile t to the rectangle lo..hi (0 inside).
int rect_dist(TileXY t, TileXY lo, TileXY hi) {
  const int dx = std::max({lo.x - t.x, 0, t.x - hi.x});
  const int dy = std::max({lo.y - t.y, 0, t.y - hi.y});
  return std::max(dx, dy);
}

// The distance from a station's nearest platform tile to a works' footprint (-1: none of its tiles reach).
int station_reach(const State& s, uint32_t station, const WorksData& w) {
  auto it = s.station_tiles.find(station);
  if (it == s.station_tiles.end()) return -1;
  int best = -1;
  const TileXY hi = works_hi(w);
  for (uint32_t ti : it->second) {
    const int d = rect_dist(s.txy(ti), w.tile, hi);
    if (d <= kReach && (best < 0 || d < best)) best = d;
  }
  return best;
}

// Stations that reach a works, nearest first (ties: the lower id).
std::vector<uint32_t> reaching(const State& s, const WorksData& w) {
  std::vector<std::pair<int, uint32_t>> v;
  for (const auto& [id, tiles] : s.station_tiles) {
    (void)tiles;
    const int d = station_reach(s, id, w);
    if (d >= 0) v.push_back({d, id});
  }
  std::sort(v.begin(), v.end());
  std::vector<uint32_t> r;
  for (const auto& p : v) r.push_back(p.second);
  return r;
}

bool kind_takes(const WorksKindInfo& k, Good g) {
  for (const GoodAmount& a : k.takes)
    if (a.good == g) return true;
  return false;
}
// Does any works kind take this good (then a works that makes it hands it on to a station)? 2b: towns take timber
// once they want it (Unlock::TownSupplies).
// 3 (docs/rules/22): only a kind open to the player counts (iron rides once Steel is open, not before), and towns
// take bricks from Brick towns on.
bool good_wanted(const State& s, Good g) {
  if (good_askable(s, g)) return true;  // 3d: a works hands on what an ask may name now (rule 28)
  for (const WorksKindInfo& k : kinds()) {
    if (!kind_takes(k, g)) continue;
    if (age_of_kind(k.kind) < 2) return true;
    if (k.kind == WorksKind::Refinery) {  // 4a: oil is raw (a source hands it on); nothing else to say
      if (age3_open(s, Unlock::Refinery)) return true;
      continue;
    }
    if (k.kind == WorksKind::CementWorks) {
      if (age3_open(s, Unlock::CementWorks)) return true;
      continue;
    }
    if (k.kind == WorksKind::Steelworks ? age2_open(s, Unlock::IronRides) || (g != Good::Iron && age2_open(s, Unlock::Steelworks))
                                        : age2_open(s, Unlock::Brickworks))
      return true;
  }
  if (g == Good::Bricks) return age2_open(s, Unlock::TownBricks);
  if (g == Good::Cement) return age3_open(s, Unlock::TownCement);  // 4a: towns from Modern towns
  if (s.opts.demand) return false;  // 3d: towns take only what they ask (good_askable above)
  return s.opts.mines && g == Good::Timber && !unlock_locked_by(s, Unlock::TownSupplies);
}

// The works a station hands `g` to when a train unloads it there: the nearest it reaches that takes it (ties: the
// lower id); 0 when none.
uint32_t taker_at(const State& s, uint32_t station, Good g) {
  uint32_t best = 0;
  int bd = 0;
  for (const WorksData& w : s.works) {
    if (!kind_takes(works_kind_info(WorksKind(w.kind)), g)) continue;
    if (w.map_age && works_asleep(s, w)) continue;  // 3b: a works of the map asleep takes nothing
    const int d = station_reach(s, station, w);
    if (d >= 0 && (!best || d < bd)) best = w.id, bd = d;
  }
  return best;
}

std::vector<int32_t>& waiting_of(State& s, uint32_t station) {
  std::vector<int32_t>& v = s.waiting[station];
  if (v.size() != size_t(kGoodCount) + 1) v.resize(size_t(kGoodCount) + 1, 0);
  return v;
}
int32_t waiting_get(const State& s, uint32_t station, Good g) {
  auto it = s.waiting.find(station);
  if (it == s.waiting.end() || it->second.size() <= size_t(g)) return 0;
  return it->second[size_t(g)];
}

void push_event(State& s, ChainEvent ev) {
  ev.seq = ++s.event_seq;
  ev.tick = s.tick;
  s.events.push_back(ev);
  if (s.events.size() > kEventsKept) s.events.erase(s.events.begin());
}

TileXY station_first_tile(const State& s, uint32_t station) {
  auto it = s.station_tiles.find(station);
  return it == s.station_tiles.end() || it->second.empty() ? TileXY{} : s.txy(it->second.front());
}

// The first time a good is loaded or unloaded at a station.
void note_arrival(State& s, uint32_t station, Good g, uint32_t train) {
  std::vector<int32_t>& v = waiting_of(s, station);
  int32_t& seen = v[size_t(kGoodCount)];
  if (seen & (1 << int(g))) return;
  seen |= 1 << int(g);
  ChainEvent ev;
  ev.kind = ChainEventKind::FirstArrival;
  ev.good = g;
  ev.station = station;
  ev.train = train;
  ev.tile = station_first_tile(s, station);
  push_event(s, ev);
}

// Credit the stock and the total made since the game began (every node's Made deeds read it) with n of g.
void credit(State& s, Good g, int64_t n) {
  if (n <= 0) return;
  s.stock[size_t(g)] += n;
  s.made[size_t(g)] += n;
  if (g == Good::Diesel) s.diesel_made_recent.add(s.tick, int32_t(n));  // 4a: the diesel view's "made lately"
  ++s.stock_rev;
  if (s.owes_sent) stock_changed(s, g);  // 3d: what works make fills a hole first
  if (!s.sandbox) ++s.research_rev;
}

bool company_has_engine(const State& s) {
  for (const Train& tr : s.trains)
    if (!tr.vehicles.empty() && is_engine(VehicleKind(tr.vehicles[0])) && !tr.wreck) return true;
  return false;
}

// ---- research conditions ----

// Trains the company owns: an engine at the front and at least one wagon, in a depot or out, not wrecked.
int64_t trains_owned(const State& s) {
  int64_t n = 0;
  for (const Train& tr : s.trains)
    if (wagons_in(tr) >= 1 && is_engine(VehicleKind(tr.vehicles[0])) && !tr.wreck) ++n;  // 3: a tender is no wagon
  return n;
}

int64_t trains_running(const State& s) {
  int64_t n = 0;
  for (const Train& tr : s.trains)
    if (!tr.vehicles.empty() && is_engine(VehicleKind(tr.vehicles[0])) && !tr.depot && !tr.stopped && !tr.wreck &&
        !tr.path.empty())
      ++n;
  return n;
}

// Union-find over track pieces: the most towns joined by track in one piece of network (a town counts when a
// station lies within kTownLinkReach of its centre). Cached by the network hash.
int64_t towns_linked(const State& s) {
  // 2b: on an age map a station that serves the town counts too (the town with most houses in its reach), so the
  // cache also follows the houses (State::revision)
  const uint64_t stamp = s.opts.mines ? s.revision : 0;
  if (s.link_net == s.net_hash && s.link_stations == stamp) return s.link_count;
  s.link_net = s.net_hash;
  s.link_stations = stamp;
  std::vector<uint64_t> keys;  // ti * 8 + piece, sorted
  for (uint32_t i = 0; i < uint32_t(s.tiles.size()); ++i)
    for (int p = 0; p < kPieceCount; ++p)
      if (has_piece(s.tiles[i].pieces, Piece(p))) keys.push_back(uint64_t(i) * 8 + uint64_t(p));
  std::vector<uint32_t> parent(keys.size());
  for (uint32_t i = 0; i < uint32_t(parent.size()); ++i) parent[i] = i;
  auto find = [&](uint32_t x) {
    while (parent[x] != x) x = parent[x] = parent[parent[x]];
    return x;
  };
  auto unite = [&](uint32_t a, uint32_t b) {
    a = find(a), b = find(b);
    if (a != b) parent[std::max(a, b)] = std::min(a, b);
  };
  auto index = [&](uint32_t ti, int p) -> int64_t {
    const uint64_t k = uint64_t(ti) * 8 + uint64_t(p);
    auto it = std::lower_bound(keys.begin(), keys.end(), k);
    return it != keys.end() && *it == k ? int64_t(it - keys.begin()) : -1;
  };
  for (uint32_t k = 0; k < uint32_t(keys.size()); ++k) {
    const uint32_t ti = uint32_t(keys[k] / 8);
    const Piece p = Piece(keys[k] % 8);
    const TileXY t = s.txy(ti);
    const TileData& d = s.tiles[ti];
    for (Edge e : {piece_from(p), piece_to(p)}) {
      for (int q = 0; q < kPieceCount; ++q)  // pieces on the same tile meeting at this edge
        if (q != int(p) && has_piece(d.pieces, Piece(q)) && piece_touches(Piece(q), e)) unite(k, uint32_t(index(ti, q)));
      if (!edge_joins(s, t, e)) continue;
      const TileXY n = across(t, e);
      if (!s.in_map(n)) continue;
      const uint32_t ni = s.ti(n);
      for (int q = 0; q < kPieceCount; ++q)
        if (has_piece(s.tiles[ni].pieces, Piece(q)) && piece_touches(Piece(q), opposite(e)) && edge_joins(s, n, opposite(e)))
          unite(k, uint32_t(index(ni, q)));
    }
  }
  for (const Bridge& b : s.bridges) {
    const int64_t a = index(s.ti(b.a), int(axis_piece(b.axis))), c = index(s.ti(b.b), int(axis_piece(b.axis)));
    if (a >= 0 && c >= 0) unite(uint32_t(a), uint32_t(c));
  }
  for (const Tunnel& tu : s.tunnels) {
    const int64_t a = index(s.ti(tu.a), int(axis_piece(tu.axis))), c = index(s.ti(tu.b), int(axis_piece(tu.axis)));
    if (a >= 0 && c >= 0) unite(uint32_t(a), uint32_t(c));
  }
  // component -> towns
  std::map<uint32_t, std::vector<uint32_t>> comp_towns;
  for (const Town& tw : s.towns)
    for (const auto& [sid, tiles] : s.station_tiles) {
      bool near = s.opts.mines && station_town(s, sid).first == tw.id;
      for (uint32_t ti : tiles) {
        if (near) break;
        const TileXY t = s.txy(ti);
        if (std::max(std::abs(t.x - tw.centre.x), std::abs(t.y - tw.centre.y)) <= kTownLinkReach) {
          near = true;
          break;
        }
      }
      if (!near) continue;
      const uint32_t ti = tiles.front();
      const int64_t k = index(ti, int(axis_piece(Axis::X))) >= 0 ? index(ti, int(axis_piece(Axis::X)))
                                                                    : index(ti, int(axis_piece(Axis::Y)));
      if (k < 0) continue;
      std::vector<uint32_t>& v = comp_towns[find(uint32_t(k))];
      if (std::find(v.begin(), v.end(), tw.id) == v.end()) v.push_back(tw.id);
    }
  int64_t best = 0;
  for (const auto& [c, v] : comp_towns) {
    (void)c;
    best = std::max(best, int64_t(v.size()));
  }
  s.link_count = best;
  return best;
}

// 3: what a node of age `age` counts its amounts from (the totals written down at its age's turn; 0 for the first)
int64_t made_at_turn(const State& s, uint8_t age, Good g) {
  if (age < 2 || size_t(age - 2) >= s.turn_made.size()) return 0;
  const std::vector<int64_t>& t = s.turn_made[size_t(age - 2)];
  return size_t(g) < t.size() ? t[size_t(g)] : 0;
}
int64_t served_cities(const State& s) {  // served as towns_served says (s3d-core-b: a station, on a demand map)
  const std::vector<uint8_t> sv = s.opts.demand ? demand_served(s) : std::vector<uint8_t>{};
  int64_t n = 0;
  for (size_t i = 0; i < s.towns.size() && i < s.grow.size(); ++i)
    if (deed_served(s, i, sv) && s.towns[i].houses >= kCityHouses) ++n;
  return n;
}

int64_t deed_now(const State& s, const DeedDef& d, const NodeData* nd, size_t i, uint8_t age = 1) {
  (void)nd;  // per-node counts are no longer kept
  (void)i;
  switch (d.kind) {
    // since the game began, for every node at once; 3: a node of a later age counts since its age began
    case DeedKind::Made: return s.made[size_t(d.good)] - made_at_turn(s, age, d.good);
    case DeedKind::TrainsRunning: return trains_running(s);
    case DeedKind::TownsLinked: return towns_linked(s);
    case DeedKind::Stations: return int64_t(s.stations.size());
    case DeedKind::TrainsOwned: return trains_owned(s);
    // 2b (age.cpp)
    case DeedKind::Carried: return s.made[size_t(d.good)] - made_at_turn(s, age, d.good);  // passengers set down
    case DeedKind::TownsServed: return towns_served(s);
    case DeedKind::TownHouses: return largest_town_houses(s);
    case DeedKind::SourcesServed: return sources_served(s, d.works);
    case DeedKind::NodesOpen: {  // the other nodes of the gate's own age
      int64_t n = 0;
      for (const NodeDef& o : node_defs(s))
        if (!o.later && !o.gate && o.age == age && s.nodes.size() >= o.id &&
            s.nodes[o.id - 1].state == uint8_t(NodeState::Open))
          ++n;
      return n;
    }
    case DeedKind::ServedCities: return served_cities(s);
    case DeedKind::AsksMet: return asks_met_since(s, age);  // 3d: since its age began
  }
  return 0;
}
int64_t deed_target(const State& s, const DeedDef& d, uint8_t age = 1) {
  // No dead ends (docs/rules/17-research.md): a deed never asks for more than the map can give.
  // towns: no more than the map has; passengers need two towns (they only get off in another town)
  if (d.kind == DeedKind::TownsLinked) return std::min<int64_t>(d.target, int64_t(s.towns.size()));
  if (d.kind == DeedKind::ServedCities) return s.towns.size() < 2 ? 0 : std::min<int64_t>(d.target, int64_t(s.towns.size()));
  if (d.kind == DeedKind::TownsServed || d.kind == DeedKind::Carried || d.kind == DeedKind::TownHouses) {
    if (s.towns.size() < 2) return 0;
    if (d.kind == DeedKind::TownsServed) return std::min<int64_t>(d.target, int64_t(s.towns.size()));
    return d.target;
  }
  // sources: no more than the map has of that kind; a good with no source on the map is not asked for
  auto count = [&](WorksKind k) {
    int64_t n = 0;
    for (const WorksData& w : s.works) n += WorksKind(w.kind) == k ? 1 : 0;
    return n;
  };
  if (d.kind == DeedKind::SourcesServed) {
    const int64_t n = count(d.works);
    if (!n && (d.works == WorksKind::ClayPit || d.works == WorksKind::OilWell)) return 0;  // 3, 4a: no place (rule 23)
    return n ? std::min<int64_t>(d.target, n) : d.target;
  }
  // (only on a map with camps: a map the map maker made. Should its pass have found no place for a pit or a mine,
  // the deeds that need coal or iron are not asked.)
  if (d.kind == DeedKind::Made && s.opts.mines && count(WorksKind::Camp)) {
    if (d.good == Good::Coal && !count(WorksKind::CoalPit)) return 0;
    if (d.good == Good::Iron && (!count(WorksKind::CoalPit) || !count(WorksKind::OreMine))) return 0;
    // 3: bricks need a clay pit, steel bricks (for the steelworks), iron and coal (rule 23: no dead ends)
    if ((d.good == Good::Bricks || d.good == Good::Clay) && !count(WorksKind::ClayPit)) return 0;
    if (d.good == Good::Steel &&
        (!count(WorksKind::ClayPit) || !count(WorksKind::CoalPit) || !count(WorksKind::OreMine)))
      return 0;
    // 4a: oil and diesel need a well; cement a clay pit and a coal pit (rule 26: no dead ends)
    if ((d.good == Good::Oil || d.good == Good::Diesel) && !count(WorksKind::OilWell)) return 0;
    if (d.good == Good::Cement && (!count(WorksKind::ClayPit) || !count(WorksKind::CoalPit))) return 0;
  }
  if (d.kind == DeedKind::TownHouses && s.towns.empty()) return 0;  // a map without towns
  if (d.kind == DeedKind::AsksMet && s.towns.empty()) return 0;     // 3d: nobody to ask (every town asks again and again)
  if (d.kind == DeedKind::NodesOpen) {  // all the age's other nodes
    int64_t n = 0;
    for (const NodeDef& o : node_defs(s)) n += (!o.later && !o.gate && o.age == age) ? 1 : 0;
    return n;
  }
  return d.target;
}

void open_node(State& s, uint32_t id) {
  NodeData& nd = s.nodes[id - 1];
  nd.state = uint8_t(NodeState::Open);
  nd.opened_tick = s.tick + 1;
  ++s.research_rev;
  ChainEvent ev;
  ev.kind = ChainEventKind::NodeOpened;
  ev.node = id;
  push_event(s, ev);
  node_opened(s, id);  // 2b: sources wake, the age closes (age.cpp)
  settle_all_flats(s);  // 4a: Modern towns brings flats (rule 26)
  if (s.selected == id) {
    s.selected = 0;
    const NodeDef* next = nullptr;  // the next one waiting, in tree order: columns left to right, rows top to bottom
    for (const NodeDef& d : node_defs(s))
      if (!d.later && s.nodes[d.id - 1].state == uint8_t(NodeState::Waiting) &&
          (!next || d.col < next->col || (d.col == next->col && (d.row < next->row || (d.row == next->row && d.id < next->id)))))
        next = &d;
    if (next) {
      s.selected = next->id;
      s.nodes[next->id - 1].state = uint8_t(NodeState::Selected);
    }
  }
  // 3: the first age's gate turns the age in this same tick, after its NodeOpened and AgeClosed (rule 23)
  if (id == kNodeNextAge && s.opts.mines && s.age < 2 && !s.sandbox) run_turn(s);
  if (id == kNodeThirdAge && s.opts.mines && s.age == 2 && !s.sandbox) run_turn(s);  // 4a: into the third age
}

// Every node that is not open opens the moment all its deeds hold, selected or not (selection only says which node
// the goal card shows; when the selected node opens, selection moves on).
void research_tick(State& s) {
  if (s.sandbox || s.nodes.empty()) return;
  const uint8_t age = s.age;
  for (const NodeDef& def : node_defs(s)) {
    if (def.later || s.nodes.size() < def.id) continue;
    const NodeData& nd = s.nodes[def.id - 1];
    if (nd.state == uint8_t(NodeState::Open) || nd.state == uint8_t(NodeState::Later)) continue;
    bool all = true;
    for (size_t i = 0; i < def.deeds.size() && all; ++i)
      all = deed_now(s, def.deeds[i], &nd, i, def.age) >= deed_target(s, def.deeds[i], def.age);
    if (all) open_node(s, def.id);
    if (s.age != age) return;  // 3: the age turned (this list is the old age's); the new one counts from the next step
  }
}

// ---- sources and works ----

void works_tick(State& s) {
  const bool step = s.tick % uint64_t(kLoadStepTicks) == 0;
  bool changed = false;
  for (WorksData& w : s.works) {
    const WorksKindInfo& k = works_kind_info(WorksKind(w.kind));
    if (k.source && s.opts.mines && source_asleep(s, w)) continue;  // 2b: a pit or mine whose node is not open
    if (w.map_age && works_asleep(s, w)) continue;                   // 3b: a works of the map before its node
    bool have = true;
    for (size_t i = 0; i < k.takes.size(); ++i)
      if (i >= w.in.size() || w.in[i] < k.takes[i].amount) have = false;
    const bool pile_room = k.source ? (!w.out.empty() && w.out[0] < k.pile_cap) : true;
    // 3: Deep pits: every coal pit digs faster
    const int32_t every = (WorksKind(w.kind) == WorksKind::CoalPit && age2_open(s, Unlock::DeepPits)) ? kDeepPitTicksPerCoal
                          : (WorksKind(w.kind) == WorksKind::OilWell && age3_open(s, Unlock::DeepWells))
                              ? kDeepWellTicksPerOil : k.ticks_per_unit;
    if (have && pile_room) {
      if (++w.timer >= every) {
        w.timer = 0;
        for (size_t i = 0; i < k.takes.size(); ++i) w.in[i] -= int32_t(k.takes[i].amount);
        for (size_t i = 0; i < k.makes.size() && i < w.out.size(); ++i) {
          w.out[i] = std::min<int32_t>(k.pile_cap, w.out[i] + int32_t(k.makes[i].amount));
          if (!k.source) credit(s, k.makes[i].good, k.makes[i].amount);  // made goods count at once
        }
        if (!w.made && !k.source) {  // a works' first unit (the first timber); a camp's first log is no news
          ChainEvent ev;
          ev.kind = ChainEventKind::FirstMade;
          ev.good = k.makes.empty() ? Good::Logs : k.makes[0].good;
          ev.works = w.id;
          ev.tile = w.tile;
          push_event(s, ev);
        }
        ++w.made;
        w.last_made = s.tick + 1;
        changed = true;
      }
    }
    // hand goods on to the nearest station that reaches it (sources always; works only goods another works takes)
    if (step) {
      for (size_t i = 0; i < k.makes.size() && i < w.out.size(); ++i) {
        const Good g = k.makes[i].good;
        if (w.out[i] <= 0 || (!k.source && !good_wanted(s, g))) continue;
        const std::vector<uint32_t> r = reaching(s, w);
        if (r.empty()) continue;
        if ((!k.source || s.opts.works) && r.size() > 1) {
          // 2b: a works shares what it makes among every station that reaches it: one each in turn (the turn moves
          // on with the clock), as far as each station has room. 3b: on a works map a source shares its pile too
          // (rule 25, "Sources share")
          // 3b: on a works map the turn follows the units it has made, so a source whose beat is a multiple of the
          // step does not hand every unit to the same station (the clock's turn did: M14 keeps it, old saves too)
          const size_t first = s.opts.works ? size_t(uint64_t(w.made) % r.size())
                                            : size_t((s.tick / uint64_t(kLoadStepTicks)) % r.size());
          for (bool moved = true; moved && w.out[i] > 0;) {
            moved = false;
            for (size_t q = 0; q < r.size() && w.out[i] > 0; ++q) {
              std::vector<int32_t>& v = waiting_of(s, r[(first + q) % r.size()]);
              if (v[size_t(g)] >= kStationWaitCap) continue;
              --w.out[i];
              ++v[size_t(g)];
              moved = changed = true;
            }
          }
          continue;
        }
        std::vector<int32_t>& v = waiting_of(s, r.front());
        const int32_t n = std::min(w.out[i], kStationWaitCap - v[size_t(g)]);
        if (n <= 0) continue;
        w.out[i] -= n;
        v[size_t(g)] += n;
        changed = true;
      }
    }
  }
  if (changed) ++s.works_rev;
}

std::vector<WorksAt> works_at_list(const WorksData& w) {
  WorksAt a;
  a.id = w.id;
  a.kind = WorksKind(w.kind);
  a.tile = w.tile;
  a.w = w.w();
  a.h = w.h();
  a.rotated = w.rotated != 0;
  return {a};
}

void add_cost(std::vector<GoodAmount>& c, Good g, int64_t n) {
  if (n == 0) return;
  for (GoodAmount& a : c)
    if (a.good == g) {
      a.amount += n;
      return;
    }
  c.push_back({g, n});
}
}  // namespace

// ---- public reading ----

const GoodInfo& good_info(Good g) { return kGoods[size_t(g) < size_t(kGoodCount) ? size_t(g) : 0]; }
const char* good_key(Good g) { return good_info(g).key; }
const char* good_name(Good g) { return good_info(g).name; }

int64_t stock(const Sim& sim, Good g) {
  const State& s = st(sim);
  return size_t(g) < s.stock.size() ? s.stock[size_t(g)] : 0;
}
std::vector<GoodAmount> stock(const Sim& sim) {
  std::vector<GoodAmount> r;
  for (Good g : goods_in_play(sim)) r.push_back({g, stock(sim, g)});
  return r;
}
std::vector<Good> goods_in_play(const Sim& sim) {
  const State& s = st(sim);
  std::vector<Good> r{Good::Logs, Good::Timber};
  if (!s.opts.mines) return r;  // step 2a's two
  // 2b: coal once the pits are awake, ore and iron once the mines are, passengers always
  if (!unlock_locked_by(s, Unlock::CoalPits)) r.push_back(Good::Coal);
  if (!unlock_locked_by(s, Unlock::OreMines)) {
    r.push_back(Good::IronOre);
    r.push_back(Good::Iron);
  }
  r.push_back(Good::Passengers);
  // 3: clay and bricks from the turn (Brick and stone), steel once Steel is open
  if (s.age >= 2 || s.sandbox) {
    if (age2_open(s, Unlock::ClayPits)) {
      r.push_back(Good::Clay);
      r.push_back(Good::Bricks);
    }
    if (age2_open(s, Unlock::Steelworks)) r.push_back(Good::Steel);
  }
  // 4a: oil and diesel from the turn (Oil), cement once Cement is open
  if (age3_open(s, Unlock::OilWells)) {
    r.push_back(Good::Oil);
    r.push_back(Good::Diesel);
  }
  if (age3_open(s, Unlock::CementWorks)) r.push_back(Good::Cement);
  return r;
}
uint64_t stock_revision(const Sim& sim) { return st(sim).stock_rev; }

const WorksKindInfo& works_kind_info(WorksKind k) {
  const std::vector<WorksKindInfo>& v = kinds();
  return v[size_t(k) < v.size() ? size_t(k) : 0];
}
std::vector<WorksKind> placeable_works(const Sim& sim) {
  const State& s = st(sim);
  std::vector<WorksKind> r;
  for (const WorksKindInfo& k : kinds()) {
    if (k.source) continue;
    if (k.kind == WorksKind::Ironworks && (!s.opts.mines || unlock_locked_by(s, Unlock::Ironworks))) continue;
    if (k.kind == WorksKind::Brickworks && !age2_open(s, Unlock::Brickworks)) continue;  // 3
    if (k.kind == WorksKind::Steelworks && !age2_open(s, Unlock::Steelworks)) continue;
    if (k.kind == WorksKind::Refinery && !age3_open(s, Unlock::Refinery)) continue;  // 4a
    if (k.kind == WorksKind::CementWorks && !age3_open(s, Unlock::CementWorks)) continue;
    if (founding_lock(s, k.kind)) continue;  // 3b: a works map: Founding opens the Works tool
    r.push_back(k.kind);
  }
  return r;
}

namespace {
WorksView make_view(const State& s, const WorksData& w) {
  WorksView v;
  const WorksKindInfo& k = works_kind_info(WorksKind(w.kind));
  v.id = w.id;
  v.kind = WorksKind(w.kind);
  v.tile = w.tile;
  v.w = w.w();
  v.h = w.h();
  v.rotated = w.rotated != 0;
  v.level = w.level;
  for (size_t i = 0; i < k.takes.size(); ++i) v.input.push_back({k.takes[i].good, i < w.in.size() ? w.in[i] : 0});
  for (size_t i = 0; i < k.makes.size(); ++i) v.output.push_back({k.makes[i].good, i < w.out.size() ? w.out[i] : 0});
  v.working = w.last_made && s.tick + 1 - w.last_made < kWorkingTicks;
  v.made = w.made;
  v.stations = reaching(s, w);
  const int32_t every = (WorksKind(w.kind) == WorksKind::CoalPit && age2_open(s, Unlock::DeepPits)) ? kDeepPitTicksPerCoal
                        : (WorksKind(w.kind) == WorksKind::OilWell && age3_open(s, Unlock::DeepWells))
                            ? kDeepWellTicksPerOil : k.ticks_per_unit;
  v.per_minute = every > 0 ? kTicksPerSecond * 60 / every : 0;
  v.served = w.served != 0;
  // 3 (docs/rules/22): every input's well, and whether what it makes goes on to stations
  v.age = age_of_kind(WorksKind(w.kind));
  for (size_t i = 0; i < k.takes.size(); ++i) {
    InputView in;
    in.good = k.takes[i].good;
    in.pile = i < w.in.size() ? w.in[i] : 0;
    in.lacking = in.pile < k.takes[i].amount;
    in.recent = i < w.in_tick.size() && w.in_tick[i] && s.tick + 1 - w.in_tick[i] <= uint64_t(kInputRecentTicks);
    v.inputs.push_back(in);
  }
  v.hands_on = !k.source && !k.makes.empty() && good_wanted(s, k.makes[0].good);
  if (k.source && !v.stations.empty()) v.sends_to = v.stations.front();
  // 3b (docs/rules/25-works-on-the-map.md): a works of the map or one the player founded; quiet until fed
  v.founded = !k.source && !w.map_age;
  v.placed_age = w.map_age;
  v.quiet = works_quiet(w);
  if (k.source && source_asleep(s, w, &v.locked_by)) {
    v.stall = Stall::Asleep;
    return v;
  }
  if (w.map_age && works_asleep(s, w, &v.locked_by)) {
    v.stall = Stall::Asleep;
    v.hands_on = false;
    return v;
  }
  if (!k.source && k.takes.size() > 1) {
    bool any = false;
    for (size_t i = 0; i < k.takes.size(); ++i) {
      const int32_t have = i < w.in.size() ? w.in[i] : 0;
      if (have < k.takes[i].amount) v.lacks.push_back(k.takes[i].good);
      else any = true;
    }
    if (any && !v.lacks.empty() && !v.stations.empty()) {
      v.stall = Stall::LacksInput;
      return v;
    }
  }
  if (v.stations.empty()) v.stall = Stall::NoStation;
  else if (k.source && !w.out.empty() && w.out[0] >= k.pile_cap && !k.makes.empty() &&
           waiting_get(s, v.sends_to, k.makes[0].good) >= kStationWaitCap)
    v.stall = Stall::PileFull;  // its station is full too: no train takes the goods away
  else if (!k.source && !v.working) {
    bool any = false;
    for (int32_t x : w.in) any = any || x > 0;
    if (!any) v.stall = Stall::NoInput;
  }
  return v;
}
}  // namespace

std::vector<WorksView> works(const Sim& sim) {
  std::vector<WorksView> r;
  for (const WorksData& w : st(sim).works) r.push_back(make_view(st(sim), w));
  return r;
}
bool works_view(const Sim& sim, uint32_t id, WorksView& out) {
  const WorksData* w = st(sim).find_works(id);
  if (!w) return false;
  out = make_view(st(sim), *w);
  return true;
}
uint32_t works_at(const Sim& sim, TileXY t) {
  const State& s = st(sim);
  if (!s.in_map(t)) return 0;
  const TileData& d = s.td(t);
  return d.structure == Structure::Works ? d.structure_id : 0;
}
uint64_t works_revision(const Sim& sim) { return st(sim).works_rev; }

StationGoods station_goods(const Sim& sim, uint32_t station) {
  const State& s = st(sim);
  StationGoods r;
  r.station = station;
  if (!s.find_station(station)) return r;
  for (int g = 0; g < kGoodCount; ++g)
    if (const int32_t n = waiting_get(s, station, Good(g)); n > 0) r.waiting.push_back({Good(g), n});
  for (const WorksData& w : s.works) {
    if (station_reach(s, station, w) < 0) continue;
    r.reaches.push_back(w.id);
    const WorksKindInfo& k = works_kind_info(WorksKind(w.kind));
    const bool asleep = w.map_age && works_asleep(s, w);  // 3b: a works of the map before its node takes nothing
    for (const GoodAmount& a : k.takes)
      if (!asleep && std::find(r.takes.begin(), r.takes.end(), a.good) == r.takes.end()) r.takes.push_back(a.good);
    const std::vector<uint32_t> rr = reaching(s, w);
    // a source sends its goods to the nearest station; a works shares what it makes among all that reach it (2b)
    if (!rr.empty() && (rr.front() == station || !k.source || s.opts.works))
      for (const GoodAmount& a : k.makes)
        if ((k.source ? !source_asleep(s, w) : good_wanted(s, a.good)) &&
            std::find(r.gives.begin(), r.gives.end(), a.good) == r.gives.end())
          r.gives.push_back(a.good);
  }
  bool town = false;
  if (s.opts.mines) {  // 2b: its town gives passengers and takes them, and timber and coal once towns want them
    const auto [tw, houses] = station_town(s, station);
    if (houses > 0) r.gives.push_back(Good::Passengers);
    if (tw) {
      town = true;
      r.takes.push_back(Good::Passengers);
      if (demand_on(s)) {  // 3d: its town takes what it asks for, nothing else (coal still goes to the store)
        for (Good g : {Good::Timber, Good::Iron, Good::Bricks, Good::Steel, Good::Cement})
          if (town_asks_for(s, tw, g)) r.takes.push_back(g);
      } else if (!unlock_locked_by(s, Unlock::TownSupplies))
        for (Good g : {Good::Timber, Good::Coal})
          if (std::find(r.takes.begin(), r.takes.end(), g) == r.takes.end()) r.takes.push_back(g);
      if (!demand_on(s) && age2_open(s, Unlock::TownBricks) &&
          std::find(r.takes.begin(), r.takes.end(), Good::Bricks) == r.takes.end())
        r.takes.push_back(Good::Bricks);  // 3
      if (!demand_on(s) && age3_open(s, Unlock::TownCement) &&
          std::find(r.takes.begin(), r.takes.end(), Good::Cement) == r.takes.end())
        r.takes.push_back(Good::Cement);  // 4a
    }
  }
  // 4a: coal is set down at any station but the one it was loaded at (rule 18): every station of an age map takes it
  // once coal is in play (a coal train to a plain station is a fuel line, not a train with nowhere to unload)
  if (s.opts.mines && !unlock_locked_by(s, Unlock::CoalPits) &&
      std::find(r.takes.begin(), r.takes.end(), Good::Coal) == r.takes.end())
    r.takes.push_back(Good::Coal);
  std::sort(r.takes.begin(), r.takes.end());
  r.takes.erase(std::unique(r.takes.begin(), r.takes.end()), r.takes.end());
  std::sort(r.gives.begin(), r.gives.end());
  if (r.reaches.empty() && !town && r.gives.empty()) r.stall = Stall::ReachesNothing;
  return r;
}

std::vector<uint32_t> works_in_reach(const Sim& sim, TileXY a, TileXY b) {
  const State& s = st(sim);
  const TileXY lo{std::min(a.x, b.x), std::min(a.y, b.y)}, hi{std::max(a.x, b.x), std::max(a.y, b.y)};
  // the station it would join (a tile next to the rectangle's edge that is a platform)
  uint32_t join = 0;
  for (int y = lo.y - 1; y <= hi.y + 1 && !join; ++y)
    for (int x = lo.x - 1; x <= hi.x + 1; ++x) {
      const bool corner = (x < lo.x || x > hi.x) && (y < lo.y || y > hi.y);
      if (corner || !s.in_map({x, y})) continue;
      const TileData& d = s.td({x, y});
      if (d.structure == Structure::Station) {
        join = d.structure_id;
        break;
      }
    }
  std::vector<uint32_t> r;
  for (const WorksData& w : s.works) {
    const TileXY whi = works_hi(w);
    bool in = false;
    for (int y = lo.y; y <= hi.y && !in; ++y)
      for (int x = lo.x; x <= hi.x; ++x)
        if (rect_dist({x, y}, w.tile, whi) <= kReach) {
          in = true;
          break;
        }
    if (!in && join) in = station_reach(s, join, w) >= 0;
    if (in) r.push_back(w.id);
  }
  return r;
}

bool vehicle_carries(VehicleKind k, Good& good, int32_t& capacity) {
  switch (k) {
    case VehicleKind::LogWagon: good = Good::Logs, capacity = kWagonCapacity; return true;
    case VehicleKind::OpenWagon: good = Good::Timber, capacity = kWagonCapacity; return true;
    // 2b
    case VehicleKind::CoalWagon: good = Good::Coal, capacity = kWagonCapacity; return true;
    case VehicleKind::OreWagon: good = Good::IronOre, capacity = kWagonCapacity; return true;
    case VehicleKind::FlatWagon: good = Good::Iron, capacity = kWagonCapacity; return true;
    case VehicleKind::Coach: good = Good::Passengers, capacity = kCoachSeats; return true;
    // 3 (the covered van's bricks and Steel wagons' 30 depend on the game: the Sim overload below)
    case VehicleKind::ClayWagon: good = Good::Clay, capacity = kWagonCapacity; return true;
    // 4a
    case VehicleKind::TankWagon: good = Good::Oil, capacity = kWagonCapacity; return true;
    case VehicleKind::CementHopper: good = Good::Cement, capacity = kWagonCapacity; return true;
    default: return false;
  }
}
bool vehicle_carries(const Sim& sim, VehicleKind k, Good& good, int32_t& capacity) {
  return carries(st(sim), k, good, capacity);
}

TrainCargo train_cargo(const Sim& sim, uint32_t train) {
  TrainCargo r;
  const Train* tr = st(sim).find_train(train);
  if (!tr) return r;
  for (size_t i = 0; i < tr->vehicles.size(); ++i) {
    VehicleLoad v;
    v.kind = VehicleKind(tr->vehicles[i]);
    v.carries = carries(st(sim), v.kind, v.good, v.capacity);
    v.amount = i < tr->load.size() ? tr->load[i] : 0;
    v.from = v.amount && i < tr->load_from.size() ? tr->load_from[i] : 0;
    r.vehicles.push_back(v);
  }
  if (tr->stand <= 0 || !tr->at_station) return r;  // the flags say what it does standing at a station
  r.unloading = (tr->load_state & kLoadUnloading) != 0;
  r.loading = (tr->load_state & kLoadLoading) != 0;
  r.waiting_full_load = (tr->load_state & kLoadWaitFull) != 0;
  r.waiting_turn = (tr->load_state & kLoadWaitTurn) != 0;
  if (r.waiting_turn) {
    r.stall = Stall::WaitsTurn;
  } else if (!r.unloading && !r.loading) {
    // goods wait here but none fits; or it waits for a full load of goods that never come here
    const State& s = st(sim);
    const StationGoods g = station_goods(sim, tr->at_station);
    bool fits_waiting = false, fits_coming = false, carries = false;
    bool coach = false, freight_waits = false;
    for (const VehicleLoad& v : r.vehicles) {
      if (!v.carries) continue;
      carries = true;
      coach = coach || v.good == Good::Passengers;
      fits_waiting = fits_waiting || waiting_get(s, tr->at_station, v.good) > 0;
      fits_coming = fits_coming || std::find(g.gives.begin(), g.gives.end(), v.good) != g.gives.end();
    }
    // 2b: passengers on the platform are nothing to a goods train (and goods nothing to a passenger train)
    for (const GoodAmount& a : g.waiting) freight_waits = freight_waits || (a.good == Good::Passengers) == coach;
    if ((freight_waits && !fits_waiting) || (r.waiting_full_load && (!carries || !fits_coming)))
      r.stall = Stall::NothingFits;
  }
  return r;
}

const char* stall_key(Stall x) {
  switch (x) {
    case Stall::None: return "";
    case Stall::NoStation: return "stall_no_station";
    case Stall::PileFull: return "stall_pile_full";
    case Stall::NoInput: return "stall_no_input";
    case Stall::ReachesNothing: return "stall_reaches_nothing";
    case Stall::NothingFits: return "stall_nothing_fits";
    case Stall::WaitsTurn: return "stall_waits_turn";
    case Stall::Asleep: return "stall_asleep";
    case Stall::LacksInput: return "stall_lacks_input";
    case Stall::NoCoal: return "stall_no_coal";
    case Stall::NoDiesel: return "stall_no_diesel";
  }
  return "";
}

const char* unlock_key(Unlock u) {
  switch (u) {
    case Unlock::Signals: return "signals";
    case Unlock::TenderEngine: return "tender_engine";
    case Unlock::LongBridges: return "long_bridges";
    case Unlock::Tunnels: return "tunnels";
    case Unlock::CoalPits: return "coal_pits";
    case Unlock::CoalWagon: return "coal_wagon";
    case Unlock::BigStations: return "big_stations";
    case Unlock::TownSupplies: return "town_supplies";
    case Unlock::OreMines: return "ore_mines";
    case Unlock::Ironworks: return "ironworks";
    case Unlock::OreWagon: return "ore_wagon";
    case Unlock::FlatWagon: return "flat_wagon";
    case Unlock::GoodsEngine: return "goods_engine";
    case Unlock::LongTrains: return "long_trains";
    case Unlock::IronBridges: return "iron_bridges";
    case Unlock::GrandStations: return "grand_stations";
    case Unlock::NextAge: return "next_age";
    case Unlock::ClayPits: return "clay_pits";
    case Unlock::Brickworks: return "brickworks";
    case Unlock::ClayWagon: return "clay_wagon";
    case Unlock::BrickVan: return "brick_van";
    case Unlock::TownBricks: return "town_bricks";
    case Unlock::Steelworks: return "steelworks";
    case Unlock::IronRides: return "iron_rides";
    case Unlock::DeepPits: return "deep_pits";
    case Unlock::Viaducts: return "viaducts";
    case Unlock::ExpressEngine: return "express_engine";
    case Unlock::HeavyEngine: return "heavy_engine";
    case Unlock::SteelWagons: return "steel_wagons";
    case Unlock::VeryLongTrains: return "very_long_trains";
    case Unlock::NextAge2: return "next_age2";
    case Unlock::Founding: return "founding";
    case Unlock::OilWells: return "oil_wells";
    case Unlock::Refinery: return "refinery";
    case Unlock::TankWagon: return "tank_wagon";
    case Unlock::Wagtail: return "wagtail";
    case Unlock::CementWorks: return "cement_works";
    case Unlock::DeepWells: return "deep_wells";
    case Unlock::TownCement: return "town_cement";
    case Unlock::CementHopper: return "cement_hopper";
    case Unlock::Swift: return "swift";
    case Unlock::Godwit: return "godwit";
    case Unlock::ConcreteViaducts: return "concrete_viaducts";
    case Unlock::BogieWagons: return "bogie_wagons";
    case Unlock::NextAge3: return "next_age3";
  }
  return "";
}
const char* deed_key(DeedKind k) {
  switch (k) {
    case DeedKind::Made: return "deed_made";
    case DeedKind::TrainsRunning: return "deed_trains_running";
    case DeedKind::TownsLinked: return "deed_towns_linked";
    case DeedKind::Stations: return "deed_stations";
    case DeedKind::TrainsOwned: return "deed_trains_owned";
    case DeedKind::Carried: return "deed_carried";
    case DeedKind::TownsServed: return "deed_towns_served";
    case DeedKind::TownHouses: return "deed_town_houses";
    case DeedKind::SourcesServed: return "deed_sources_served";
    case DeedKind::NodesOpen: return "deed_nodes_open";
    case DeedKind::ServedCities: return "deed_served_cities";
    case DeedKind::AsksMet: return "deed_asks_met";
  }
  return "";
}

namespace {
NodeView make_node(const State& s, const NodeDef& d) {
  NodeView v;
  v.id = d.id;
  v.key = d.key;
  v.name = d.name;
  const NodeData* nd = s.nodes.size() >= d.id ? &s.nodes[d.id - 1] : nullptr;
  v.state = d.later ? NodeState::Later : nd ? NodeState(nd->state) : NodeState::Waiting;
  v.col = d.col;
  v.row = d.row;
  v.after = d.after;
  v.opens = d.opens;
  v.opened_tick = nd ? nd->opened_tick : 0;
  v.age = d.age;
  v.gate = d.gate;
  for (size_t i = 0; i < d.deeds.size(); ++i) {
    DeedView dv;
    dv.kind = d.deeds[i].kind;
    dv.good = d.deeds[i].good;
    dv.works = d.deeds[i].works;
    if (dv.kind == DeedKind::TownHouses) dv.tier = town_tier(uint32_t(d.deeds[i].target));
    dv.target = deed_target(s, d.deeds[i], d.age);
    dv.progress = v.state == NodeState::Open ? dv.target
                                             : std::clamp<int64_t>(deed_now(s, d.deeds[i], nd, i, d.age), 0, dv.target);
    dv.done = dv.progress >= dv.target;
    dv.since_age = (d.age >= 2 && (dv.kind == DeedKind::Made || dv.kind == DeedKind::Carried)) ||
                   dv.kind == DeedKind::AsksMet;  // 3d
    v.deeds.push_back(dv);
  }
  return v;
}
}  // namespace

std::vector<NodeView> research_nodes(const Sim& sim) {
  std::vector<NodeView> r;
  for (const NodeDef& d : node_defs(st(sim))) r.push_back(make_node(st(sim), d));
  return r;
}
bool research_node(const Sim& sim, uint32_t id, NodeView& out) {
  const NodeDef* d = node_def(st(sim), id);
  if (!d) return false;
  out = make_node(st(sim), *d);
  return true;
}
uint32_t selected_node(const Sim& sim) { return st(sim).selected; }

uint32_t locked_by(const Sim& sim, Unlock u) { return unlock_locked_by(st(sim), u); }
uint32_t vehicle_locked_by(const Sim& sim, VehicleKind k) {
  switch (k) {
    case VehicleKind::TenderEngine: return locked_by(sim, Unlock::TenderEngine);
    case VehicleKind::CoalWagon: return locked_by(sim, Unlock::CoalWagon);
    case VehicleKind::OreWagon: return locked_by(sim, Unlock::OreWagon);
    case VehicleKind::FlatWagon: return locked_by(sim, Unlock::FlatWagon);
    case VehicleKind::GoodsEngine: return locked_by(sim, Unlock::GoodsEngine);
    case VehicleKind::ClayWagon: return locked_by(sim, Unlock::ClayWagon);  // 3
    case VehicleKind::ExpressEngine: return locked_by(sim, Unlock::ExpressEngine);
    case VehicleKind::HeavyEngine: return locked_by(sim, Unlock::HeavyEngine);
    case VehicleKind::ExpressTender: return locked_by(sim, Unlock::ExpressEngine);
    case VehicleKind::HeavyTender: return locked_by(sim, Unlock::HeavyEngine);
    // 4a
    case VehicleKind::Wagtail: return locked_by(sim, Unlock::Wagtail);
    case VehicleKind::Swift:
    case VehicleKind::SwiftRear: return locked_by(sim, Unlock::Swift);
    case VehicleKind::Godwit:
    case VehicleKind::GodwitRear: return locked_by(sim, Unlock::Godwit);
    case VehicleKind::TankWagon: return locked_by(sim, Unlock::TankWagon);
    case VehicleKind::CementHopper: return locked_by(sim, Unlock::CementHopper);
    default: return 0;
  }
}
uint64_t research_revision(const Sim& sim) { return st(sim).research_rev; }

std::vector<GoodAmount> vehicle_cost(const Sim& sim, VehicleKind k) {
  const State& s = st(sim);
  std::vector<GoodAmount> c;
  if (s.sandbox) return c;
  if (k == VehicleKind::TankEngine && company_has_engine(s)) c.push_back({Good::Timber, kCostTankEngine});
  if (k == VehicleKind::TenderEngine) c.push_back({Good::Timber, s.opts.mines ? kCostTenderEngineAge : kCostTenderEngine});
  if (k == VehicleKind::GoodsEngine) c.push_back({Good::Iron, kCostGoodsEngine});
  if (k == VehicleKind::ExpressEngine) c.push_back({Good::Steel, kCostExpressEngine});  // 3: the tender with it
  if (k == VehicleKind::HeavyEngine) c.push_back({Good::Steel, kCostHeavyEngine});
  if (k == VehicleKind::Wagtail) c.push_back({Good::Steel, kCostWagtail});  // 4a; the rear half with its engine
  if (k == VehicleKind::Swift) c.push_back({Good::Steel, kCostSwift});
  if (k == VehicleKind::Godwit) c.push_back({Good::Steel, kCostGodwit});
  return c;
}

std::vector<ChainEvent> chain_events(const Sim& sim, uint64_t after_seq) {
  std::vector<ChainEvent> r;
  for (const ChainEvent& e : st(sim).events)
    if (e.seq > after_seq) r.push_back(e);
  return r;
}

bool sandbox(const Sim& sim) { return st(sim).sandbox; }

namespace detail {

uint8_t WorksData::w() const {
  const WorksKindInfo& k = works_kind_info(WorksKind(kind));
  return rotated ? k.h : k.w;
}
uint8_t WorksData::h() const {
  const WorksKindInfo& k = works_kind_info(WorksKind(kind));
  return rotated ? k.w : k.h;
}

const WorksData* State::find_works(uint32_t id) const {
  auto it = std::lower_bound(works.begin(), works.end(), id, [](const WorksData& b, uint32_t v) { return b.id < v; });
  return it != works.end() && it->id == id ? &*it : nullptr;
}

void init_research(State& s) {
  s.nodes.assign(node_slots(node_defs(s)), NodeData{});  // 3b: slots no node of this list uses stay Later
  for (const NodeDef& d : node_defs(s)) {
    NodeData& nd = s.nodes[d.id - 1];
    nd.state = uint8_t(d.later ? NodeState::Later : NodeState::Waiting);
    nd.counted.assign(d.deeds.size(), 0);
  }
  s.selected = kNodeSignalling;
  s.nodes[kNodeSignalling - 1].state = uint8_t(NodeState::Selected);
}

void vehicle_loads_resize(Train& tr) {
  if (tr.load.size() > tr.vehicles.size()) tr.load.resize(tr.vehicles.size());
  if (tr.load_from.size() > tr.load.size()) tr.load_from.resize(tr.load.size());
  bool any = false;
  for (int32_t v : tr.load) any = any || v != 0;
  if (!any) {
    tr.load.clear();
    tr.load_from.clear();
  }
}

void chain_tick(State& s) {
  if (s.opts.mines) age2_tick(s);  // 3: a loaded save whose gate is open turns its age first (age2.cpp)
  if (!s.works.empty()) works_tick(s);
  if (s.opts.mines) age_tick(s);  // 2b: passengers gather, towns grow (age.cpp)
  if (!s.sandbox && s.tick % uint64_t(kLoadStepTicks) == 0) {
    research_tick(s);
    // the live deeds (trains under way, towns linked, stations) for the game's redraw: not game state
    uint64_t sig = hash64(uint64_t(trains_running(s)) ^ (uint64_t(towns_linked(s)) << 20) ^
                          (uint64_t(s.stations.size()) << 40) ^ (uint64_t(trains_owned(s)) << 52));
    if (s.opts.mines)  // 2b: towns served, the largest town, sources served
      sig = hash64(sig ^ uint64_t(towns_served(s)) ^ (uint64_t(largest_town_houses(s)) << 8) ^
                   (uint64_t(sources_served(s, WorksKind::Camp)) << 24));
    if (sig != s.deed_sig) {
      s.deed_sig = sig;
      ++s.research_rev;
    }
  }
  // goods waiting at a station that is gone (an undo took it away)
  if (!s.waiting.empty() && s.tick % uint64_t(kLoadStepTicks) == 0)
    for (auto it = s.waiting.begin(); it != s.waiting.end();)
      it = s.find_station(it->first) ? std::next(it) : s.waiting.erase(it);
}

// ---- loading at a station (docs/rules/16-goods-and-stock.md, "Trains at stations") ----

void train_arrived(State& s, Train& tr) {
  tr.load_state = 0;
  tr.arrived = s.tick + 1;  // first come, first loaded
}

namespace {
bool wants(const State& s, const Train& u, Good g) {
  for (size_t i = 0; i < u.vehicles.size(); ++i) {
    Good ug;
    int32_t cap;
    if (carries(s, VehicleKind(u.vehicles[i]), ug, cap) && ug == g && (i < u.load.size() ? u.load[i] : 0) < cap)
      return true;
  }
  return false;
}
}  // namespace

// Is another train standing at this station, there before `tr`, that still has room for g? Then it loads first.
bool turn_blocked(const State& s, const Train& tr, uint32_t station, Good g) {
  for (const Train& u : s.trains) {
    if (u.id == tr.id || u.at_station != station || u.stand <= 0 || u.wreck) continue;
    const bool before = u.arrived < tr.arrived || (u.arrived == tr.arrived && u.id < tr.id);
    if (before && wants(s, u, g)) return true;
  }
  return false;
}

bool station_work(State& s, Train& tr) {
  const uint32_t station = tr.at_station;
  if (!station) return false;
  // a step every kLoadStepTicks; between steps the train keeps what the last step said
  if ((s.tick + tr.id) % uint64_t(kLoadStepTicks) != 0) return (tr.load_state & kLoadBusy) != 0;
  bool full = false;
  if (!tr.orders.empty()) {
    const Order& o = tr.orders[size_t(tr.cur) < tr.orders.size() ? size_t(tr.cur) : 0];
    full = o.kind == OrderKind::Station && o.target == station && o.full_load;
  }
  if (tr.load_from.size() < tr.load.size()) tr.load_from.resize(tr.load.size(), 0);
  uint8_t state = 0;
  // unload: goods a works reached by this station takes, never at the station they were loaded at
  for (size_t i = 0; i < tr.vehicles.size() && i < tr.load.size(); ++i) {
    if (tr.load[i] <= 0 || tr.load_from[i] == station) continue;
    Good g;
    int32_t cap;
    if (!carries(s, VehicleKind(tr.vehicles[i]), g, cap)) continue;
    const uint32_t taker = taker_at(s, station, g);
    if (!taker) {
      if (!s.opts.mines) continue;
      // 2b: the station's town takes it (passengers from another town; timber and coal once towns want them);
      // coal alone is set down anywhere else too: into the company's store, which already counts it
      const int32_t want = std::min(tr.load[i], kLoadPerStep);
      int32_t n = town_takes(s, station, g, tr.load_from[i], want, false);
      if (!n && g == Good::Coal) n = want;
      if (!n) continue;
      tr.load[i] -= n;
      if (!tr.load[i]) tr.load_from[i] = 0;
      state |= kLoadUnloading;
      note_arrival(s, station, g, tr.id);
      ++s.works_rev;
      continue;
    }
    auto it = std::lower_bound(s.works.begin(), s.works.end(), taker,
                               [](const WorksData& w, uint32_t v) { return w.id < v; });
    const WorksKindInfo& k = works_kind_info(WorksKind(it->kind));
    for (size_t j = 0; j < k.takes.size() && j < it->in.size(); ++j)
      if (k.takes[j].good == g) {
        const int32_t n = std::min(tr.load[i], kLoadPerStep);
        tr.load[i] -= n;
        if (!tr.load[i]) tr.load_from[i] = 0;
        it->in[j] += n;
        if (it->in_tick.size() < it->in.size()) it->in_tick.resize(it->in.size(), 0);
        it->in_tick[j] = s.tick + 1;  // 3: the view's "lately" (not game state)
        state |= kLoadUnloading;
        note_arrival(s, station, g, tr.id);
        ++s.works_rev;
        break;
      }
  }
  bool waits_turn = false;
  if (!state) {
    // load what waits, first come first loaded
    for (size_t i = 0; i < tr.vehicles.size(); ++i) {
      Good g;
      int32_t cap;
      if (!carries(s, VehicleKind(tr.vehicles[i]), g, cap)) continue;
      const int32_t have = waiting_get(s, station, g);
      const int32_t cur = i < tr.load.size() ? tr.load[i] : 0;
      const int32_t n = std::min({have, cap - cur, kLoadPerStep});
      if (n <= 0) continue;
      if (turn_blocked(s, tr, station, g)) {
        waits_turn = true;
        continue;
      }
      if (tr.load.size() < tr.vehicles.size()) {
        tr.load.resize(tr.vehicles.size(), 0);
        tr.load_from.resize(tr.vehicles.size(), 0);
      }
      tr.load[i] += n;
      tr.load_from[i] = station;  // the station it was (last) loaded at: it never unloads there
      waiting_of(s, station)[size_t(g)] -= n;
      state |= kLoadLoading;
      if (good_info(g).raw) credit(s, g, n);  // a raw good counts in the stock when a train takes it
      if (s.opts.mines) goods_taken(s, station, g, n);  // 2b: its sources are served (age.cpp)
      note_arrival(s, station, g, tr.id);
      ++s.works_rev;
    }
  }
  if (!state && full) {
    for (size_t i = 0; i < tr.vehicles.size(); ++i) {
      Good g;
      int32_t cap;
      if (carries(s, VehicleKind(tr.vehicles[i]), g, cap) && (i < tr.load.size() ? tr.load[i] : 0) < cap)
        state |= kLoadWaitFull;
    }
  }
  if (waits_turn) state |= kLoadWaitTurn;  // goods it could take wait here, but a train that came first takes them
  tr.load_state = state;
  vehicle_loads_resize(tr);
  return (state & kLoadBusy) != 0;
}

// ---- costs and locks ----

uint32_t unlock_locked_by(const State& s, Unlock u) {
  if (s.sandbox) return 0;
  for (const NodeDef& d : lock_defs(s))
    for (Unlock o : d.opens)
      if (o == u) {
        const NodeData* nd = s.nodes.size() >= d.id ? &s.nodes[d.id - 1] : nullptr;
        return nd && nd->state == uint8_t(NodeState::Open) ? 0 : d.id;
      }
  return 0;
}
void push_chain_event(State& s, ChainEvent ev) { push_event(s, ev); }

// 3 (rule 23, steps 5 and 6): the new age's nodes wait, its first node opens, the next node beyond its gate is shown
// Later, and the first waiting node of the new age (tree order) is selected.
void turn_research(State& s) {
  const std::vector<NodeDef>& defs = node_defs(s);  // the new age's list (s.age is already the new age)
  const std::vector<NodeDef>& old = defs_for(s.opts, uint8_t(s.age - 1));
  s.nodes.resize(std::max(s.nodes.size(), node_slots(defs)));
  for (const NodeDef& d : defs) {  // every node the old age's list did not have
    bool had = false;
    for (const NodeDef& o : old) had = had || o.id == d.id;
    if (had) continue;
    NodeData& nd = s.nodes[d.id - 1];
    nd = NodeData{};
    nd.state = uint8_t(d.later ? NodeState::Later : NodeState::Waiting);
    nd.counted.assign(d.deeds.size(), 0);
  }
  for (const NodeDef& d : defs)  // the age's first node (Brick and stone was Later beyond the old gate)
    if (d.age == s.age && !d.later && d.deeds.empty() && s.nodes[d.id - 1].state != uint8_t(NodeState::Open)) {
      s.nodes[d.id - 1].state = uint8_t(NodeState::Waiting);
      open_node(s, d.id);
    }
  if (s.selected && s.nodes[s.selected - 1].state == uint8_t(NodeState::Selected))
    s.nodes[s.selected - 1].state = uint8_t(NodeState::Waiting);
  s.selected = 0;
  const NodeDef* next = nullptr;
  for (const NodeDef& d : defs)
    if (d.age == s.age && !d.later && s.nodes[d.id - 1].state == uint8_t(NodeState::Waiting) &&
        (!next || d.col < next->col || (d.col == next->col && (d.row < next->row || (d.row == next->row && d.id < next->id)))))
      next = &d;
  if (next) {
    s.selected = next->id;
    s.nodes[next->id - 1].state = uint8_t(NodeState::Selected);
  }
  ++s.research_rev;
}
size_t research_node_count(const State& s) { return node_slots(node_defs(s)); }
// testhook::open_node (testhooks.h): never reachable in play
bool test_open_node(State& s, uint32_t id) {
  const NodeDef* d = node_def(s, id);
  if (s.sandbox || !d || d->later || s.nodes.size() < id) return false;
  const uint8_t st0 = s.nodes[id - 1].state;
  if (st0 == uint8_t(NodeState::Open) || st0 == uint8_t(NodeState::Later)) return false;
  open_node(s, id);
  return true;
}
int32_t waiting_at(const State& s, uint32_t station, Good g) { return waiting_get(s, station, g); }
void waiting_add(State& s, uint32_t station, Good g, int32_t n) { waiting_of(s, station)[size_t(g)] += n; }
void credit_stock(State& s, Good g, int64_t n) { credit(s, g, n); }
namespace {
uint32_t unlock_node(const State& s, Unlock u) { return unlock_locked_by(s, u); }
// A vehicle's lock and cost (buying one, or each vehicle of a clone).
void vehicle_price(const State& s, VehicleKind k, bool has_engine, uint32_t& lock, std::vector<GoodAmount>& cost) {
  uint32_t l = 0;
  switch (k) {
    case VehicleKind::TankEngine:
      if (has_engine) add_cost(cost, Good::Timber, kCostTankEngine);
      break;
    case VehicleKind::TenderEngine:
      l = unlock_node(s, Unlock::TenderEngine);
      add_cost(cost, Good::Timber, s.opts.mines ? kCostTenderEngineAge : kCostTenderEngine);
      break;
    // 2b
    case VehicleKind::GoodsEngine:
      l = unlock_node(s, Unlock::GoodsEngine);
      add_cost(cost, Good::Iron, kCostGoodsEngine);
      break;
    case VehicleKind::CoalWagon: l = unlock_node(s, Unlock::CoalWagon); break;
    case VehicleKind::OreWagon: l = unlock_node(s, Unlock::OreWagon); break;
    case VehicleKind::FlatWagon: l = unlock_node(s, Unlock::FlatWagon); break;
    // 3: the engines with tenders (the tender is part of the engine's price); a map without the age has no node that
    // opens them: they stay behind its last node
    case VehicleKind::ClayWagon: l = s.opts.mines ? unlock_node(s, Unlock::ClayWagon) : (s.sandbox ? 0 : kNodeNextAge); break;
    case VehicleKind::ExpressEngine:
      l = s.opts.mines ? unlock_node(s, Unlock::ExpressEngine) : (s.sandbox ? 0 : kNodeNextAge);
      add_cost(cost, Good::Steel, kCostExpressEngine);
      break;
    case VehicleKind::HeavyEngine:
      l = s.opts.mines ? unlock_node(s, Unlock::HeavyEngine) : (s.sandbox ? 0 : kNodeNextAge);
      add_cost(cost, Good::Steel, kCostHeavyEngine);
      break;
    // 4a: the diesels (a map without the ages: behind its last node), the tank wagon and the cement hopper
    case VehicleKind::Wagtail:
      l = s.opts.mines ? unlock_node(s, Unlock::Wagtail) : (s.sandbox ? 0 : kNodeNextAge);
      add_cost(cost, Good::Steel, kCostWagtail);
      break;
    case VehicleKind::Swift:
      l = s.opts.mines ? unlock_node(s, Unlock::Swift) : (s.sandbox ? 0 : kNodeNextAge);
      add_cost(cost, Good::Steel, kCostSwift);
      break;
    case VehicleKind::Godwit:
      l = s.opts.mines ? unlock_node(s, Unlock::Godwit) : (s.sandbox ? 0 : kNodeNextAge);
      add_cost(cost, Good::Steel, kCostGodwit);
      break;
    case VehicleKind::TankWagon: l = s.opts.mines ? unlock_node(s, Unlock::TankWagon) : (s.sandbox ? 0 : kNodeNextAge); break;
    case VehicleKind::CementHopper:
      l = s.opts.mines ? unlock_node(s, Unlock::CementHopper) : (s.sandbox ? 0 : kNodeNextAge);
      break;
    default: break;
  }
  if (!lock) lock = l;
}
}  // namespace

void chain_price(const State& s, const Command& cmd, Outcome& o, UndoEntry* e) {
  if (!o.ok) return;
  // a station that goes takes its waiting goods along (an undo brings them back)
  if (e)
    for (const Station& gone : o.stations_removed)
      if (s.waiting.count(gone.id)) e->waiting.push_back({gone.id, std::vector<int32_t>{}});
  if (s.sandbox) return;
  uint32_t lock = 0;
  std::vector<GoodAmount> cost;
  if (std::holds_alternative<BuildSignal>(cmd) || std::holds_alternative<BuildSignals>(cmd) ||
      std::holds_alternative<PlaceSuggested>(cmd)) {
    lock = unlock_node(s, Unlock::Signals);
    int64_t fresh = 0;
    for (const SignalAt& a : o.signals_added)
      if (!sig_on(s, a.tile, a.piece)) ++fresh;
    add_cost(cost, Good::Timber, fresh * kCostSignal);
    // signals-2 (2b): a proposal's platform tiles (PlaceSuggested) are priced as a BuildStation's: free up to eight
    if (!o.platforms_added.empty()) {
      int64_t before = 0;
      if (auto it = s.station_tiles.find(o.station); it != s.station_tiles.end()) before = int64_t(it->second.size());
      const int64_t after = before + int64_t(o.platforms_added.size());
      add_cost(cost, Good::Timber,
               (std::max<int64_t>(0, after - kFreeStationTiles) - std::max<int64_t>(0, before - kFreeStationTiles)) *
                   kCostStationTile);
    }
  } else if (auto* bb = std::get_if<BuildBridge>(&cmd)) {
    (void)bb;
    for (const Bridge& b : o.bridges_added) {
      const int len = std::abs(b.b.x - b.a.x) + std::abs(b.b.y - b.a.y) + 1;  // head to head
      if (b.kind == BridgeKind::Concrete) {  // 4a: cement a tile between its heads, any length
        if (!lock) lock = s.opts.mines ? unlock_node(s, Unlock::ConcreteViaducts) : kNodeNextAge;
        add_cost(cost, Good::Cement, int64_t(len - 2) * kCostConcreteSpan);
        continue;
      }
      if (b.kind == BridgeKind::Viaduct) {  // 3: bricks a tile between its heads, any length
        if (!lock) lock = s.opts.mines ? unlock_node(s, Unlock::Viaducts) : kNodeNextAge;
        add_cost(cost, Good::Bricks, int64_t(len - 2) * kCostViaductSpan);
        continue;
      }
      if (s.opts.mines && len > kLongBridgeMax) {  // 2b: an iron bridge, paid in iron
        if (!lock) lock = unlock_node(s, Unlock::IronBridges);
        add_cost(cost, Good::Iron, int64_t(len - 2) * kCostIronBridgeSpan);
        continue;
      }
      if (len > kShortBridge && !lock) lock = unlock_node(s, Unlock::LongBridges);
      add_cost(cost, Good::Timber, int64_t(len - 2) * (len > kShortBridge ? kCostLongBridgeSpan : kCostBridgeSpan));
    }
  } else if (std::holds_alternative<BuildTunnel>(cmd)) {
    lock = unlock_node(s, Unlock::Tunnels);
    for (const Tunnel& t : o.tunnels_added) {
      const int len = std::abs(t.b.x - t.a.x) + std::abs(t.b.y - t.a.y) + 1;
      add_cost(cost, Good::Timber, int64_t(len) * kCostTunnelTile);
    }
  } else if (std::holds_alternative<BuildStation>(cmd)) {
    int64_t before = 0;
    if (auto it = s.station_tiles.find(o.station); it != s.station_tiles.end()) before = int64_t(it->second.size());
    const int64_t after = before + int64_t(o.platforms_added.size());
    // timber for the tiles past the free ones; 2b: iron for the tiles past kStationTilesBig, and the size locks
    const int64_t top = s.opts.mines ? kStationTilesBig : INT64_MAX;
    auto band = [](int64_t n, int64_t lo, int64_t hi) { return std::clamp<int64_t>(n, lo, hi) - lo; };
    add_cost(cost, Good::Timber,
             (band(after, kFreeStationTiles, top) - band(before, kFreeStationTiles, top)) * kCostStationTile);
    if (s.opts.mines) {
      add_cost(cost, Good::Iron, (std::max<int64_t>(0, after - top) - std::max<int64_t>(0, before - top)) *
                                     kCostGrandStationTile);
      if (after > before && after > kStationTilesStart) lock = unlock_node(s, Unlock::BigStations);
      if (after > before && after > kStationTilesBig && !lock) lock = unlock_node(s, Unlock::GrandStations);
    }
  } else if (auto* bv = std::get_if<BuyVehicle>(&cmd)) {
    vehicle_price(s, bv->kind, company_has_engine(s), lock, cost);
    if (s.opts.mines && is_wagon(bv->kind)) {  // 2b: long trains come with a node; 3: tenders are no wagons
      const Train* tr = s.find_train(o.train);
      const int wagons = tr ? int(wagons_in(*tr)) + 1 : 1;
      if (wagons > kWagonsStart && !lock) lock = unlock_node(s, Unlock::LongTrains);
      if (wagons > kMaxWagons && !lock) lock = unlock_node(s, Unlock::VeryLongTrains);
    }
  } else if (auto* ct = std::get_if<CloneTrain>(&cmd)) {
    if (const Train* tr = s.find_train(ct->train)) {
      for (uint8_t v : tr->vehicles)
        vehicle_price(s, VehicleKind(v), true, lock, cost);  // the original is an engine: never the first
      const int wagons = int(wagons_in(*tr));
      if (s.opts.mines && wagons > kWagonsStart && !lock) lock = unlock_node(s, Unlock::LongTrains);
      if (s.opts.mines && wagons > kMaxWagons && !lock) lock = unlock_node(s, Unlock::VeryLongTrains);
    }
  } else if (auto* bw = std::get_if<BuildWorks>(&cmd); bw && s.opts.works) {
    // 3b (docs/rules/25-works-on-the-map.md): the kind's own node, then Founding; a founding price, free while no
    // works of its kind stands
    lock = bw->kind == WorksKind::Ironworks ? unlock_node(s, Unlock::Ironworks)
           : bw->kind == WorksKind::Brickworks ? unlock_node(s, Unlock::Brickworks)
           : bw->kind == WorksKind::Steelworks ? unlock_node(s, Unlock::Steelworks)
           : bw->kind == WorksKind::Refinery ? unlock_node(s, Unlock::Refinery)
           : bw->kind == WorksKind::CementWorks ? unlock_node(s, Unlock::CementWorks) : 0;
    if (!lock) lock = founding_lock(s, bw->kind);
    for (const GoodAmount& a : founding_price(s, bw->kind)) add_cost(cost, a.good, a.amount);
  } else if (auto* bw2 = std::get_if<BuildWorks>(&cmd)) {  // M14's rules (no works on the map)
    if (bw2->kind == WorksKind::Ironworks) {  // 2b; round 2: it costs timber
      lock = unlock_node(s, Unlock::Ironworks);
      add_cost(cost, Good::Timber, kCostIronworks);
    } else if (bw2->kind == WorksKind::Brickworks) {  // 3: free in its age
      lock = unlock_node(s, Unlock::Brickworks);
    } else if (bw2->kind == WorksKind::Refinery) {  // 4a: as the brickworks, free in its age
      lock = unlock_node(s, Unlock::Refinery);
    } else if (bw2->kind == WorksKind::CementWorks) {  // as the steelworks
      lock = unlock_node(s, Unlock::CementWorks);
      add_cost(cost, Good::Bricks, kCostFoundCementWorks);
    } else if (bw2->kind == WorksKind::Steelworks) {
      lock = unlock_node(s, Unlock::Steelworks);
      add_cost(cost, Good::Bricks, kCostSteelworks);
    }
  }
  o.cost = cost;
  if (lock) {
    o.ok = false;
    o.reason = Reason::Locked;
    o.locked_by = lock;
    return;
  }
  // 3d: only what it spends is checked: goods given back (a negative amount) never refuse it, also while the stock
  // owes (below nothing, a demand map); with a stock that never went below nothing that was always so
  for (const GoodAmount& a : cost)
    if (a.amount > 0 && a.amount > s.stock[size_t(a.good)])
      o.missing.push_back({a.good, a.amount, s.stock[size_t(a.good)]});
  if (!o.missing.empty()) {
    o.ok = false;
    o.reason = Reason::NotEnoughGoods;
    return;
  }
  if (e) e->spend = cost;
}

void apply_chain(State& s, UndoEntry& e) {
  if (!e.tiles.empty()) ++s.works_rev;  // stations may have come or gone: what reaches a works changes
  if (!e.works.empty()) {
    for (auto& [id, w] : e.works) {
      auto it = std::lower_bound(s.works.begin(), s.works.end(), id,
                                 [](const WorksData& a, uint32_t v) { return a.id < v; });
      const bool present = it != s.works.end() && it->id == id;
      std::optional<WorksData> cur;
      if (present) cur = *it;
      if (w) {
        if (present) *it = *w;
        else s.works.insert(it, *w);
      } else if (present) {
        s.works.erase(it);
      }
      w = std::move(cur);
    }
    ++s.works_rev;
  }
  if (e.next_works) std::swap(s.next_works, e.next_works);
  for (auto& [id, v] : e.waiting) {
    std::vector<int32_t>& cur = s.waiting[id];
    std::swap(cur, v);
    if (cur.empty()) s.waiting.erase(id);
  }
  if (!e.spend.empty()) {
    for (GoodAmount& a : e.spend) {
      s.stock[size_t(a.good)] -= a.amount;
      a.amount = -a.amount;
      if (s.owes_sent) stock_changed(s, a.good);  // 3d: an undo gave goods back
    }
    ++s.stock_rev;
  }
}

// ---- commands ----

namespace {
Outcome refused_r(Reason r) {
  Outcome o;
  o.reason = r;
  return o;
}
}  // namespace

Outcome plan_place_works(const State& s, WorksKind kind, TileXY tile, bool rotated, bool by_map, UndoEntry* e) {
  if (size_t(kind) >= kinds().size()) return refused_r(Reason::BadCommand);
  const WorksKindInfo& k = works_kind_info(kind);
  if (k.source && !by_map) return refused_r(Reason::NotPlaceable);
  const int w = rotated ? k.h : k.w, h = rotated ? k.w : k.h;
  if (!s.in_map(tile)) return refused_r(Reason::OutsideMap);
  Outcome o;
  for (int y = tile.y; y < tile.y + h; ++y)
    for (int x = tile.x; x < tile.x + w; ++x) {
      const TileXY t{x, y};
      Reason r = Reason::None;
      if (!s.in_inner(t)) r = s.in_map(t) ? Reason::MapEdge : Reason::OutsideMap;
      else {
        const TileData& d = s.td(t);
        if (d.structure == Structure::BridgeHead) r = Reason::BridgeInWay;
        else if (d.structure == Structure::TunnelMouth) r = Reason::TunnelInWay;
        else if (d.structure == Structure::Station) r = Reason::StationInWay;
        else if (d.structure == Structure::Depot) r = Reason::DepotInWay;
        else if (Reason wr = world_in_way(s, t); wr != Reason::None) r = wr;
        else if (d.pieces) r = Reason::TrackInWay;
        else if (s.is_water(t)) r = Reason::OnWater;
        else if (!s.over_x.empty() && (s.over_x[s.ti(t)] || s.over_y[s.ti(t)])) r = Reason::BridgeInWay;
      }
      if (r != Reason::None) {
        if (o.reason == Reason::None) o.reason = r;
        o.tiles_refused.push_back(t);
      }
    }
  if (o.reason != Reason::None) return o;
  // the ground: every corner at one level, above the water
  const int lv = s.ph({tile.x, tile.y});
  for (int y = tile.y; y <= tile.y + h; ++y)
    for (int x = tile.x; x <= tile.x + w; ++x)
      if (s.ph({x, y}) != lv) {
        o.reason = Reason::WrongSlope;
        o.tiles_refused.push_back({std::min(x, tile.x + w - 1), std::min(y, tile.y + h - 1)});
        return o;
      }
  if (lv < 1) {
    o.reason = Reason::WaterEdge;
    o.tiles_refused.push_back(tile);
    return o;
  }
  WorksData wd;
  wd.id = s.next_works;
  wd.kind = uint8_t(kind);
  wd.tile = tile;
  wd.rotated = rotated ? 1 : 0;
  wd.level = int8_t(lv);
  wd.in.assign(k.takes.size(), 0);
  wd.out.assign(k.makes.size(), 0);
  if (k.source && by_map)
    for (int32_t& v : wd.out) v = k.pile_cap;  // the map starts with the camps' piles full
  o.ok = true;
  for (int y = tile.y; y < tile.y + h; ++y)
    for (int x = tile.x; x < tile.x + w; ++x) {
      const TileXY t{x, y};
      TileData nd = s.td(t);
      if (nd.trees) {
        o.trees_cleared.push_back(t);
        o.price.trees += 20 * nd.trees;
        nd.trees = 0;
        nd.tree_kind = 0;
      }
      if (nd.rocks) {
        o.rocks_cleared.push_back(t);
        o.price.rocks += kPriceRocks;
        nd.rocks = 0;
      }
      if (nd.field) clear_field(s, t, nd, o);
      nd.structure = Structure::Works;
      nd.structure_id = wd.id;
      o.tiles_changed.push_back(t);
      if (e) e->tiles.push_back({s.ti(t), nd});
    }
  WorksAt a;
  a.id = wd.id;
  a.kind = kind;
  a.tile = tile;
  a.w = uint8_t(w);
  a.h = uint8_t(h);
  a.rotated = rotated;
  o.works_added.push_back(a);
  if (e) {
    e->works.push_back({wd.id, wd});
    e->next_works = s.next_works + 1;
  }
  return o;
}

Outcome plan_build_works(const State& s, const BuildWorks& c, UndoEntry* e) {
  if (c.kind == WorksKind::Ironworks && !s.opts.mines) return refused_r(Reason::NotPlaceable);  // 2b: the first age
  if (age_of_kind(c.kind) >= 2 && !s.opts.mines) return refused_r(Reason::NotPlaceable);      // 3: the second age
  return plan_place_works(s, c.kind, c.tile, c.rotated, false, e);
}

Outcome plan_remove_works(const State& s, const RemoveWorks& c, UndoEntry* e) {
  if (!s.in_map(c.tile)) return refused_r(Reason::OutsideMap);
  const TileData& d = s.td(c.tile);
  if (d.structure != Structure::Works) return refused_r(Reason::NoWorks);
  const WorksData* w = s.find_works(d.structure_id);
  if (!w) return refused_r(Reason::NoWorks);
  if (works_kind_info(WorksKind(w->kind)).source) {
    Outcome o = refused_r(Reason::SourceNotRemovable);
    o.tiles_refused.push_back(c.tile);
    return o;
  }
  if (w->map_age) {  // 3b: a works of the map stays
    Outcome o = refused_r(Reason::WorksOfMap);
    o.tiles_refused.push_back(c.tile);
    return o;
  }
  Outcome o;
  o.ok = true;
  for (int y = w->tile.y; y < w->tile.y + w->h(); ++y)
    for (int x = w->tile.x; x < w->tile.x + w->w(); ++x) {
      const TileXY t{x, y};
      TileData nd = s.td(t);
      nd.structure = Structure::None;
      nd.structure_id = 0;
      o.tiles_changed.push_back(t);
      if (e) e->tiles.push_back({s.ti(t), nd});
    }
  o.works_removed = works_at_list(*w);
  if (e) e->works.push_back({w->id, std::nullopt});
  return o;
}

Outcome plan_select_node(const State& s, const SelectNode& c, UndoEntry* e) {
  (void)e;
  Outcome o;
  if (c.node == 0) {
    o.ok = true;
    return o;
  }
  const NodeDef* d = node_def(s, c.node);
  if (!d) return refused_r(Reason::NoSuchNode);
  if (d->later) return refused_r(Reason::NodeLater);
  if (s.nodes.size() >= c.node && s.nodes[c.node - 1].state == uint8_t(NodeState::Open)) return refused_r(Reason::NodeOpen);
  o.ok = true;
  return o;
}

Outcome plan_set_full_load(const State& s, const SetOrderFullLoad& c, UndoEntry* e) {
  const Train* tr = s.find_train(c.train);
  if (!tr) return refused_r(Reason::NoTrain);
  if (c.index < 0 || c.index >= int32_t(tr->orders.size())) return refused_r(Reason::NoSuchOrder);
  if (tr->orders[size_t(c.index)].kind != OrderKind::Station) return refused_r(Reason::NotAStationOrder);
  Train n = *tr;
  n.orders[size_t(c.index)].full_load = c.full_load;
  if (e) e->trains.push_back({n.id, n});
  Outcome o;
  o.ok = true;
  o.train = n.id;
  return o;
}

// SelectNode and SetSandbox change the state directly (Sim::exec): not undo steps.
void exec_select_node(State& s, uint32_t node) {
  if (s.nodes.empty()) init_research(s);
  if (s.selected && s.nodes[s.selected - 1].state == uint8_t(NodeState::Selected))
    s.nodes[s.selected - 1].state = uint8_t(NodeState::Waiting);
  s.selected = node;
  if (node) s.nodes[node - 1].state = uint8_t(NodeState::Selected);
  ++s.research_rev;
}
void exec_set_sandbox(State& s, bool on) {
  s.sandbox = on;
  if (!on && s.nodes.empty()) init_research(s);
  if (on) sandbox_ages(s);  // 3b: a works map: every later age's sources and works, once (mapworks.cpp)
  ++s.research_rev;
  ++s.stock_rev;
}

// ---- saving: the CHN1 block (only when anything is not default) ----

namespace {
void w8(std::vector<uint8_t>& b, uint32_t v) { b.push_back(uint8_t(v)); }
void w32(std::vector<uint8_t>& b, uint32_t v) {
  for (int i = 0; i < 4; ++i) b.push_back(uint8_t(v >> (8 * i)));
}
void w64(std::vector<uint8_t>& b, uint64_t v) {
  for (int i = 0; i < 8; ++i) b.push_back(uint8_t(v >> (8 * i)));
}
struct Rd {
  const uint8_t* p;
  size_t n;
  size_t& at;
  bool bad = false;
  bool need(size_t k) {
    if (at + k > n) bad = true;
    return !bad;
  }
  uint32_t u8() { return need(1) ? p[at++] : 0; }
  uint32_t u32() {
    if (!need(4)) return 0;
    uint32_t v = 0;
    for (int i = 0; i < 4; ++i) v |= uint32_t(p[at++]) << (8 * i);
    return v;
  }
  uint64_t u64() {
    if (!need(8)) return 0;
    uint64_t v = 0;
    for (int i = 0; i < 8; ++i) v |= uint64_t(p[at++]) << (8 * i);
    return v;
  }
};
bool chain_default(const State& s) {
  if (!s.sandbox || s.opts.camps || !s.works.empty() || !s.waiting.empty() || !s.nodes.empty() || s.selected)
    return false;
  for (int64_t v : s.stock)
    if (v) return false;
  for (int64_t v : s.made)
    if (v) return false;
  for (const Train& tr : s.trains) {
    if (!tr.chain_default()) return false;
    for (const Order& o : tr.orders)
      if (o.full_load) return false;
  }
  return true;
}
}  // namespace

void save_chain(const State& s, std::vector<uint8_t>& b) {
  if (chain_default(s)) return;
  w8(b, 'C');
  w8(b, 'H');
  w8(b, 'N');
  w8(b, '3');  // 2: each wagon's station of origin and the trains' arrival ticks; 3: made since the game began
               // (CHN1 and CHN2 are still read)
  w8(b, (s.sandbox ? 1u : 0u) | (s.opts.camps ? 2u : 0u));  // bit 1: the map was made with camps
  w32(b, uint32_t(kGoodCount));
  for (int64_t v : s.stock) w64(b, uint64_t(v));
  w32(b, uint32_t(s.works.size()));
  for (const WorksData& w : s.works) {
    w32(b, w.id);
    w8(b, w.kind);
    w32(b, uint32_t(w.tile.x));
    w32(b, uint32_t(w.tile.y));
    w8(b, w.rotated);
    w8(b, uint8_t(w.level));
    w8(b, uint32_t(w.in.size()));
    for (int32_t v : w.in) w32(b, uint32_t(v));
    w8(b, uint32_t(w.out.size()));
    for (int32_t v : w.out) w32(b, uint32_t(v));
    w32(b, uint32_t(w.timer));
    w64(b, uint64_t(w.made));
    w64(b, w.last_made);
  }
  w32(b, s.next_works);
  w32(b, uint32_t(s.waiting.size()));
  for (const auto& [id, v] : s.waiting) {
    w32(b, id);
    w8(b, uint32_t(v.size()));
    for (int32_t x : v) w32(b, uint32_t(x));
  }
  w32(b, uint32_t(s.nodes.size()));
  for (const NodeData& nd : s.nodes) {
    w8(b, nd.state);
    w8(b, uint32_t(nd.counted.size()));
    for (int64_t v : nd.counted) w64(b, uint64_t(v));
    w64(b, nd.opened_tick);
  }
  w32(b, s.selected);
  // trains: loads, loading state and full-load flags, for those that have any
  auto listed = [](const Train& tr) {
    bool any = !tr.chain_default() || tr.arrived != 0;
    for (const Order& o : tr.orders) any = any || o.full_load;
    return any;
  };
  uint32_t n = 0;
  for (const Train& tr : s.trains) n += listed(tr) ? 1u : 0u;
  w32(b, n);
  for (const Train& tr : s.trains) {
    if (!listed(tr)) continue;
    w32(b, tr.id);
    w8(b, uint32_t(tr.load.size()));
    for (size_t k = 0; k < tr.load.size(); ++k) {
      w32(b, uint32_t(tr.load[k]));
      w32(b, k < tr.load_from.size() ? tr.load_from[k] : 0u);
    }
    w32(b, uint32_t(tr.load_timer));
    w8(b, tr.load_state);
    w64(b, tr.arrived);
    w8(b, uint32_t(tr.orders.size()));
    uint64_t bits = 0;
    for (size_t i = 0; i < tr.orders.size(); ++i)
      if (tr.orders[i].full_load) bits |= uint64_t(1) << i;
    w64(b, bits);
  }
  w32(b, uint32_t(kGoodCount));  // CHN3: made since the game began
  for (int64_t v : s.made) w64(b, uint64_t(v));
}

bool load_chain(State& s, const uint8_t* p, size_t n, size_t& at) {
  Rd r{p, n, at};
  if (r.u8() != 'C' || r.u8() != 'H' || r.u8() != 'N') return false;
  const uint32_t ver = r.u8();
  if (ver != '1' && ver != '2' && ver != '3') return false;
  const uint32_t flags = r.u8();
  s.sandbox = (flags & 1) != 0;
  s.opts.camps = (flags & 2) != 0;
  const uint32_t ng = r.u32();
  if (r.bad || ng > 256) return false;
  s.stock.assign(size_t(kGoodCount), 0);
  for (uint32_t i = 0; i < ng; ++i) {
    const int64_t v = int64_t(r.u64());
    if (i < uint32_t(kGoodCount)) s.stock[i] = v;
  }
  const uint32_t nw = r.u32();
  if (r.bad || nw > uint32_t(s.w) * uint32_t(s.h)) return false;
  s.works.clear();
  for (uint32_t i = 0; i < nw && !r.bad; ++i) {
    WorksData w;
    w.id = r.u32();
    w.kind = uint8_t(r.u8());
    w.tile.x = int32_t(r.u32());
    w.tile.y = int32_t(r.u32());
    w.rotated = uint8_t(r.u8());
    w.level = int8_t(r.u8());
    const uint32_t ni = r.u8();
    for (uint32_t k = 0; k < ni; ++k) w.in.push_back(int32_t(r.u32()));
    const uint32_t no = r.u8();
    for (uint32_t k = 0; k < no; ++k) w.out.push_back(int32_t(r.u32()));
    w.timer = int32_t(r.u32());
    w.made = int64_t(r.u64());
    w.last_made = r.u64();
    if (w.kind >= kinds().size() || !s.in_map(w.tile)) return false;
    s.works.push_back(std::move(w));
  }
  s.next_works = r.u32();
  const uint32_t nwt = r.u32();
  if (r.bad || nwt > 1u << 20) return false;
  s.waiting.clear();
  for (uint32_t i = 0; i < nwt && !r.bad; ++i) {
    const uint32_t id = r.u32();
    const uint32_t k = r.u8();
    std::vector<int32_t> in;
    for (uint32_t j = 0; j < k; ++j) in.push_back(int32_t(r.u32()));
    // a list holds one count per good of its build, then the goods seen there (bits): a block from a build with
    // fewer goods keeps both in place
    std::vector<int32_t> v(size_t(kGoodCount) + 1, 0);
    const size_t goods = in.empty() ? 0 : std::min(in.size() - 1, size_t(ng));
    for (size_t j = 0; j < goods && j < size_t(kGoodCount); ++j) v[j] = in[j];
    if (!in.empty()) v[size_t(kGoodCount)] = in.back();
    s.waiting[id] = std::move(v);
  }
  const uint32_t nn = r.u32();
  if (r.bad || nn > 1024) return false;
  s.nodes.clear();
  for (uint32_t i = 0; i < nn && !r.bad; ++i) {
    NodeData nd;
    nd.state = uint8_t(r.u8());
    const uint32_t k = r.u8();
    for (uint32_t j = 0; j < k; ++j) nd.counted.push_back(int64_t(r.u64()));
    nd.opened_tick = r.u64();
    s.nodes.push_back(std::move(nd));
  }
  s.selected = r.u32();
  const uint32_t nt = r.u32();
  if (r.bad || nt > 4096) return false;
  for (uint32_t i = 0; i < nt && !r.bad; ++i) {
    const uint32_t id = r.u32();
    Train* tr = s.find_train(id);
    if (!tr) return false;
    const uint32_t nl = r.u8();
    tr->load.clear();
    tr->load_from.clear();
    for (uint32_t k = 0; k < nl; ++k) {
      tr->load.push_back(int32_t(r.u32()));
      tr->load_from.push_back(ver >= '2' ? r.u32() : 0u);
    }
    tr->load_timer = int32_t(r.u32());
    tr->load_state = uint8_t(r.u8());
    if (ver >= '2') tr->arrived = r.u64();
    const uint32_t no = r.u8();
    const uint64_t bits = r.u64();
    if (no != tr->orders.size()) return false;
    for (size_t k = 0; k < tr->orders.size(); ++k) tr->orders[k].full_load = ((bits >> k) & 1) != 0;
  }
  s.made.assign(size_t(kGoodCount), 0);
  if (ver >= '3') {
    const uint32_t nm = r.u32();
    if (r.bad || nm > 256) return false;
    for (uint32_t i = 0; i < nm; ++i) {
      const int64_t v = int64_t(r.u64());
      if (i < uint32_t(kGoodCount)) s.made[i] = v;
    }
  } else {
    // older blocks: raw goods are never spent (made = the stock); a made good is what the works have made
    for (int g = 0; g < kGoodCount; ++g) {
      if (good_info(Good(g)).raw) {
        s.made[size_t(g)] = s.stock[size_t(g)];
        continue;
      }
      int64_t sum = 0;
      for (const WorksData& w : s.works) {
        const WorksKindInfo& k = works_kind_info(WorksKind(w.kind));
        if (!k.source && !k.makes.empty() && k.makes[0].good == Good(g)) sum += w.made;
      }
      s.made[size_t(g)] = std::max(sum, s.stock[size_t(g)]);
    }
  }
  return !r.bad;
}

}  // namespace detail
}  // namespace wb
