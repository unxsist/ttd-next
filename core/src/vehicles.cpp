// The vehicles on sale and the train status keys (docs/rules/08-depots-and-vehicles.md). Our own names and
// placeholder numbers.
#include "wb/sim.h"

namespace wb {

const std::vector<VehicleModel>& vehicle_models() {
  // kind, key, name, engine, price, top speed km/h, power kW, weight t
  static const std::vector<VehicleModel> models = {
      {VehicleKind::TankEngine, "vehicle_tank_engine", "Linnet tank engine", true, 4200, 70, 400, 45},
      {VehicleKind::OpenWagon, "vehicle_open_wagon", "Open wagon", false, 600, 0, 0, 12},
      {VehicleKind::Coach, "vehicle_coach", "Four-wheel coach", false, 900, 0, 0, 16},
      {VehicleKind::TenderEngine, "vehicle_tender_engine", "Kestrel tender engine", true, 7800, 95, 750, 82},
      {VehicleKind::CoveredVan, "vehicle_covered_van", "Covered van", false, 700, 0, 0, 13},
      {VehicleKind::LogWagon, "vehicle_log_wagon", "Log wagon", false, 650, 0, 0, 11},  // 2a
      // 2b (docs/rules/20-the-first-age.md): our own names and numbers
      {VehicleKind::CoalWagon, "vehicle_coal_wagon", "Coal wagon", false, 650, 0, 0, 12},
      {VehicleKind::OreWagon, "vehicle_ore_wagon", "Ore wagon", false, 700, 0, 0, 13},
      {VehicleKind::FlatWagon, "vehicle_flat_wagon", "Flat wagon", false, 600, 0, 0, 10},
      {VehicleKind::GoodsEngine, "vehicle_goods_engine", "Bittern goods engine", true, 12500, 80, 1300, 104},
      // 3 (docs/rules/24-the-second-age.md): the engines and their tenders (a tender: no power, never bought alone)
      {VehicleKind::ClayWagon, "vehicle_clay_wagon", "Clay wagon", false, 600, 0, 0, 12},
      {VehicleKind::ExpressEngine, "vehicle_express_engine", "Lapwing express engine", true, 15000, 130, 1100, 70},
      {VehicleKind::ExpressTender, "vehicle_express_tender", "Lapwing's tender", false, 0, 0, 0, 45},
      {VehicleKind::HeavyEngine, "vehicle_heavy_engine", "Heron heavy goods engine", true, 18000, 90, 2200, 100},
      {VehicleKind::HeavyTender, "vehicle_heavy_tender", "Heron's tender", false, 0, 0, 0, 60},
      // 4a (docs/rules/26-the-third-age.md): the diesels (a big one's rear half: no power, never bought alone), wagons
      {VehicleKind::Wagtail, "vehicle_wagtail", "Wagtail diesel", true, 10000, 100, 900, 40},
      {VehicleKind::Swift, "vehicle_swift", "Swift mainline diesel", true, 20000, 150, 2000, 45},
      {VehicleKind::SwiftRear, "vehicle_swift_rear", "Swift's rear half", false, 0, 0, 0, 45},
      {VehicleKind::Godwit, "vehicle_godwit", "Godwit heavy diesel", true, 24000, 110, 3200, 60},
      {VehicleKind::GodwitRear, "vehicle_godwit_rear", "Godwit's rear half", false, 0, 0, 0, 60},
      {VehicleKind::TankWagon, "vehicle_tank_wagon", "Tank wagon", false, 700, 0, 0, 14},
      {VehicleKind::CementHopper, "vehicle_cement_hopper", "Cement hopper", false, 700, 0, 0, 14},
  };
  return models;
}

const VehicleModel& vehicle_model(VehicleKind k) {
  const std::vector<VehicleModel>& m = vehicle_models();
  return m[uint8_t(k) < m.size() ? uint8_t(k) : 0];
}

const char* train_status_key(TrainStatus k) {
  switch (k) {
    case TrainStatus::NoOrders: return "train_no_orders";
    case TrainStatus::Heading: return "train_heading";
    case TrainStatus::Standing: return "train_standing";
    case TrainStatus::Stopped: return "train_stopped";
    case TrainStatus::InDepot: return "train_in_depot";
    case TrainStatus::NoWay: return "train_no_way";
    case TrainStatus::HeadingDepot: return "train_heading_depot";
    case TrainStatus::NoWayDepot: return "train_no_way_depot";
  }
  return "";
}

}  // namespace wb
