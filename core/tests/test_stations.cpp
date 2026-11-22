// Step 1b: stations and depots (docs/rules/07-stations.md, 08-depots-and-vehicles.md).
#include "helpers.h"

using namespace wb;
using namespace wbt;

TEST(station_build_and_name) {
  Sim sim = flat(32, 2);
  const Outcome t = sim.test(BuildStation{{9, 11}, {5, 10}, Axis::X});
  CHECK(t.ok);
  CHECK_EQ(int(t.platforms_added.size()), 10);
  CHECK_EQ(int(t.stations_added.size()), 1);
  CHECK(!t.stations_added[0].name.empty());
  CHECK_EQ(t.price.station, 10 * 300);
  const Outcome o = sim.exec(BuildStation{{9, 11}, {5, 10}, Axis::X});
  CHECK(o.ok);
  CHECK(o.stations_added[0].name == t.stations_added[0].name);  // the preview shows the name the build gives
  CHECK_EQ(int(sim.stations().size()), 1);
  const uint32_t id = sim.stations()[0].id;
  CHECK_EQ(o.station, id);
  CHECK_EQ(int(sim.station_tiles(id).size()), 10);
  const TileInfo ti = sim.tile({7, 10});
  CHECK(ti.kind == TileKind::Station);
  CHECK_EQ(ti.structure, id);
  CHECK_EQ(int(ti.pieces), int(piece_bit(Piece::WE)));
  CHECK_EQ(sim.station_at({7, 11}), id);
  CHECK_EQ(sim.station_at({7, 12}), 0u);
  // the same rectangle again: nothing new
  CHECK(sim.test(BuildStation{{5, 10}, {9, 11}, Axis::X}).reason == Reason::NothingToBuild);
  // the other direction over it: a station is in the way
  CHECK(sim.test(BuildStation{{5, 10}, {5, 10}, Axis::Y}).reason == Reason::StationInWay);
  // names are unique: a second station gets another name
  const Outcome o2 = sim.exec(BuildStation{{20, 20}, {22, 20}, Axis::X});
  CHECK(o2.ok);
  CHECK(o2.stations_added[0].name != o.stations_added[0].name);
  // rename
  CHECK(sim.exec(RenameStation{id, "  Elmbridge "}).ok);
  CHECK(sim.station(id)->name == "Elmbridge");
  CHECK(sim.test(RenameStation{o2.station, "Elmbridge"}).reason == Reason::NameTaken);
  CHECK(sim.test(RenameStation{o2.station, "   "}).reason == Reason::BadName);
  CHECK(sim.test(RenameStation{o2.station, std::string(40, 'x')}).reason == Reason::BadName);
  CHECK(sim.test(RenameStation{999, "x"}).reason == Reason::NoStation);
  CHECK(!sim.can_redo());
  CHECK(sim.undo().ok);  // undoes the second station, not the rename
  CHECK(sim.station(id)->name == "Elmbridge");
}

TEST(station_ground_rules) {
  Sim sim = flat(32, 2);
  no_adjust(sim);  // TTD's rule (land adjusts: test_adjust.cpp)
  // a slope rising along the direction: refused
  set_tile(sim, {10, 10}, 2, 3, 2, 3);  // E side up
  set_point(sim, 11, 9, 3);
  set_point(sim, 11, 12, 3);
  CHECK(one_level_rule(sim));
  Outcome o = sim.test(BuildStation{{10, 10}, {10, 10}, Axis::X});
  CHECK(o.reason == Reason::WrongSlope);
  CHECK_EQ(int(o.tiles_refused.size()), 1);
  // across the direction: on a foundation
  o = sim.test(BuildStation{{10, 10}, {10, 10}, Axis::Y});
  CHECK(o.ok);
  CHECK_EQ(int(o.foundations_added.size()), 1);
  CHECK(sim.exec(BuildStation{{10, 10}, {10, 10}, Axis::Y}).ok);
  CHECK(sim.tile({10, 10}).foundation);
  // all or nothing: one bad tile refuses the rectangle and every bad tile is listed
  Sim s2 = flat(32, 2);
  CHECK(build(s2, 14, 5, Piece::SN, 14, 5).ok);
  CHECK(build(s2, 16, 5, Piece::NE, 16, 5).ok);
  o = s2.test(BuildStation{{12, 5}, {17, 5}, Axis::X});
  CHECK(o.reason == Reason::TrackInWay);
  CHECK_EQ(int(o.tiles_refused.size()), 2);
  CHECK(o.platforms_added.empty());
  // a straight piece along the direction is taken over
  CHECK(build(s2, 4, 8, Piece::WE, 6, 8).ok);
  o = s2.exec(BuildStation{{3, 8}, {7, 8}, Axis::X});
  CHECK(o.ok);
  CHECK_EQ(int(o.platforms_added.size()), 5);
  CHECK_EQ(int(o.pieces_added.size()), 2);  // only the new tiles get new track
  // water (a level platform can never end at the water's edge: both its ends would be at 0, which is water)
  Sim s4 = flat(32, 0);
  for (int y = 9; y <= 13; ++y)
    for (int x = 9; x <= 13; ++x) set_point(s4, x, y, 1);
  CHECK(s4.test(BuildStation{{4, 4}, {4, 4}, Axis::X}).reason == Reason::OnWater);
  CHECK(s4.test(BuildStation{{8, 10}, {8, 10}, Axis::Y}).ok);  // a corner side at 0, the platform at 1
  // the map's edge
  CHECK(sim.test(BuildStation{{0, 5}, {2, 5}, Axis::X}).reason == Reason::MapEdge);
}

TEST(station_join_and_spread) {
  Sim sim = flat(48, 2);
  const uint32_t a = sim.exec(BuildStation{{10, 10}, {13, 10}, Axis::X}).station;
  CHECK(a != 0);
  // touching by an edge: joins
  Outcome o = sim.exec(BuildStation{{10, 11}, {13, 11}, Axis::X});
  CHECK(o.ok);
  CHECK_EQ(o.station, a);
  CHECK(o.stations_added.empty());
  CHECK_EQ(int(sim.stations().size()), 1);
  CHECK_EQ(int(sim.station_tiles(a).size()), 8);
  // a part of the other direction joins too (direction is per tile)
  CHECK(sim.exec(BuildStation{{14, 10}, {14, 11}, Axis::Y}).station == a);
  // only diagonal: a new station
  const uint32_t b = sim.exec(BuildStation{{15, 12}, {16, 12}, Axis::X}).station;
  CHECK(b != a);
  // touching both: refused
  o = sim.test(BuildStation{{14, 12}, {14, 12}, Axis::X});
  CHECK(o.reason == Reason::JoinTwoStations);
  CHECK(!o.tiles_refused.empty());
  // at most 16 x 16
  CHECK(sim.test(BuildStation{{20, 20}, {36, 20}, Axis::X}).reason == Reason::StationTooLarge);
  CHECK(sim.test(BuildStation{{20, 20}, {35, 20}, Axis::X}).ok);
  CHECK(sim.test(BuildStation{{4, 10}, {9, 10}, Axis::X}).ok);   // joined spread 4..14: 11
  CHECK(sim.test(BuildStation{{10, 12}, {10, 26}, Axis::Y}).reason == Reason::StationTooLarge);  // 10..26: 17 rows
}

TEST(station_blocks_other_building) {
  Sim sim = flat(32, 2);
  CHECK(sim.exec(BuildStation{{10, 10}, {12, 10}, Axis::X}).ok);
  CHECK(sim.test(BuildTrack{{11, 10}, Piece::SN, {11, 10}}).reason == Reason::StationInWay);
  CHECK(sim.test(BuildTrack{{11, 10}, Piece::WE, {11, 10}}).reason == Reason::NothingToBuild);
  CHECK(sim.test(RemoveTrack{{10, 10}, Piece::WE, {12, 10}}).reason == Reason::NothingToRemove);
  CHECK(sim.test(Terraform{{{11, 10}}, 1}).points_refused.front().reason == Reason::StationInWay);
  // a bridge over a platform: refused; a platform under a bridge: refused
  CHECK(sim.test(BuildBridge{{11, 7}, {11, 13}}).reason == Reason::StationInWay);
  CHECK(sim.exec(BuildBridge{{20, 7}, {20, 13}}).ok);
  CHECK(sim.test(BuildStation{{19, 10}, {21, 10}, Axis::X}).reason == Reason::BridgeInWay);
  // a tunnel mouth or bridge head on a platform: refused
  CHECK(sim.test(BuildBridge{{10, 10}, {10, 14}}).reason == Reason::StationInWay);
}

TEST(station_remove_and_orders) {
  Sim sim = flat(40, 2);
  const uint32_t a = sim.exec(BuildStation{{5, 10}, {8, 10}, Axis::X}).station;
  CHECK(build(sim, 9, 10, Piece::WE, 20, 10).ok);
  const uint32_t b = sim.exec(BuildStation{{21, 10}, {24, 10}, Axis::X}).station;
  const uint32_t d = sim.exec(BuildDepot{{12, 11}, Edge::S}).depots_added.front().id;
  const uint32_t tr = sim.exec(BuyVehicle{d, VehicleKind::TankEngine}).train;
  CHECK(sim.exec(AddOrder{tr, -1, OrderKind::Station, a}).ok);
  CHECK(sim.exec(AddOrder{tr, -1, OrderKind::Station, b}).ok);
  CHECK(sim.exec(AddOrder{tr, -1, OrderKind::Depot, d}).ok);
  CHECK(sim.exec(SkipOrder{tr, 1}).ok);  // current: b
  CHECK_EQ(int(sim.trains_calling_at(b).size()), 1);
  // part of b: the station stays, the orders too
  Outcome o = sim.exec(RemoveStation{{24, 10}, {24, 10}});
  CHECK(o.ok);
  CHECK(o.stations_removed.empty());
  CHECK_EQ(int(sim.orders(tr).size()), 3);
  // undo of b's build is refused while orders name it
  const uint64_t h1 = sim.state_hash();
  // the rest of b: gone, and its order with it; the current order moves to the next (the depot)
  o = sim.exec(RemoveStation{{19, 9}, {24, 11}});
  CHECK(o.ok);
  CHECK_EQ(int(o.stations_removed.size()), 1);
  CHECK(sim.station(b) == nullptr);
  CHECK_EQ(int(sim.orders(tr).size()), 2);
  CHECK_EQ(sim.train(tr).current_order, 1);
  CHECK(sim.orders(tr)[1].kind == OrderKind::Depot);
  // undo brings the station and the orders back exactly
  CHECK(sim.undo().ok);
  CHECK(sim.state_hash() == h1);
  CHECK_EQ(int(sim.orders(tr).size()), 3);
  CHECK(sim.redo().ok);
  CHECK(sim.station(b) == nullptr);
  // nothing here
  CHECK(sim.test(RemoveStation{{30, 30}, {31, 31}}).reason == Reason::NothingToRemoveHere);
  // a depot with orders for it: removing deletes them
  CHECK(sim.exec(SellVehicle{tr, false}).ok);
  CHECK(sim.exec(RemoveDepot{{12, 11}}).ok);
  CHECK(sim.depot(d) == nullptr);
}

TEST(station_undo_restores_hash) {
  Sim sim = flat(40, 2);
  const uint64_t h0 = sim.state_hash();
  CHECK(build(sim, 9, 10, Piece::WE, 20, 10).ok);
  const uint64_t h1 = sim.state_hash();
  CHECK(sim.exec(BuildStation{{5, 10}, {10, 11}, Axis::X}).ok);  // takes over (9,10) and (10,10)
  const uint64_t h2 = sim.state_hash();
  CHECK(sim.exec(BuildDepot{{14, 11}, Edge::S}).ok);  // with joining pieces on (14,10)
  const uint64_t h3 = sim.state_hash();
  CHECK(sim.exec(RemoveStation{{5, 10}, {6, 11}}).ok);
  const uint64_t h4 = sim.state_hash();
  CHECK(sim.undo().ok);
  CHECK(sim.state_hash() == h3);
  CHECK(sim.undo().ok);
  CHECK(sim.state_hash() == h2);
  CHECK(sim.undo().ok);
  CHECK(sim.state_hash() == h1);
  CHECK(sim.tile({9, 10}).kind == TileKind::Track);  // the taken-over track is plain track again
  CHECK(sim.undo().ok);
  CHECK(sim.state_hash() == h0);
  for (uint64_t h : {h1, h2, h3, h4}) {
    CHECK(sim.redo().ok);
    CHECK(sim.state_hash() == h);
  }
}

TEST(depot_build_and_joining_pieces) {
  Sim sim = flat(32, 2);
  CHECK(build(sim, 5, 10, Piece::WE, 20, 10).ok);
  Outcome o = sim.test(BuildDepot{{12, 11}, Edge::S});
  CHECK(o.ok);
  CHECK_EQ(int(o.pieces_added.size()), 2);  // NW and NE on (12, 10) join the exit to both ways
  CHECK_EQ(o.price.depot, 800);
  CHECK_EQ(o.price.track, 200);
  o = sim.exec(BuildDepot{{12, 11}, Edge::S});
  CHECK(o.ok);
  const Depot dp = o.depots_added.front();
  CHECK(sim.tile({12, 11}).kind == TileKind::Depot);
  CHECK_EQ(sim.depot_at({12, 11}), dp.id);
  CHECK(has_piece(sim.tile({12, 10}).pieces, Piece::NW));
  CHECK(has_piece(sim.tile({12, 10}).pieces, Piece::NE));
  const present::DepotView dv = present::depot_view(sim, dp);
  CHECK(dv.exit == Edge::S);
  CHECK(std::abs(dv.yaw_deg - 270.0f) < 0.01f);
  CHECK(std::abs(dv.z - 2.0f) < 0.01f);
  // no track on the depot tile, no building beside or over it
  CHECK(sim.test(BuildTrack{{12, 11}, Piece::SN, {12, 11}}).reason == Reason::DepotInWay);
  CHECK(sim.test(BuildDepot{{12, 11}, Edge::N}).reason == Reason::DepotInWay);
  CHECK(sim.test(BuildDepot{{14, 10}, Edge::N}).reason == Reason::TrackInWay);
  CHECK(sim.test(BuildStation{{12, 11}, {12, 11}, Axis::X}).reason == Reason::DepotInWay);
  // a depot with no track in front lays nothing
  o = sim.test(BuildDepot{{25, 25}, Edge::W});
  CHECK(o.ok && o.pieces_added.empty());
  // the depot's track: its piece joins at the exit only; the back end has no buffer
  int buffers = 0;
  for (const present::Part& p : present::track_parts(sim, {12, 11})) buffers += p.kind == present::PartKind::Buffer;
  CHECK_EQ(buffers, 0);
  // remove: refused with a vehicle inside
  const uint32_t tr = sim.exec(BuyVehicle{dp.id, VehicleKind::TankEngine}).train;
  CHECK(sim.test(RemoveDepot{{12, 11}}).reason == Reason::VehiclesInDepot);
  CHECK(sim.exec(SellVehicle{tr, false}).ok);
  CHECK(sim.exec(RemoveDepot{{12, 11}}).ok);
  CHECK(sim.test(RemoveDepot{{12, 11}}).reason == Reason::NoDepot);
  CHECK(sim.tile({12, 11}).kind == TileKind::Land);
  CHECK(has_piece(sim.tile({12, 10}).pieces, Piece::NW));  // the joining pieces stay
}

TEST(platform_and_station_views) {
  Sim sim = flat(32, 2);
  const uint32_t id = sim.exec(BuildStation{{10, 10}, {14, 12}, Axis::X}).station;
  const present::PlatformView a = present::platform_view(sim, {10, 11});
  CHECK_EQ(a.station, id);
  CHECK(a.axis == Axis::X);
  CHECK(a.end_back && !a.end_front);
  CHECK(a.side_lo && a.side_hi);
  CHECK_EQ(a.row, 1);
  CHECK_EQ(a.rows, 3);
  CHECK_EQ(a.pos, 0);
  CHECK_EQ(a.length, 5);
  const present::PlatformView b = present::platform_view(sim, {14, 12});
  CHECK(!b.end_back && b.end_front);
  CHECK(b.side_lo && !b.side_hi);
  CHECK_EQ(b.row, 2);
  CHECK_EQ(b.pos, 4);
  const present::StationView v = present::station_view(sim, id);
  CHECK_EQ(int(v.tiles.size()), 15);
  CHECK(v.lo == (TileXY{10, 10}) && v.hi == (TileXY{14, 12}));
  CHECK(std::abs(v.sign_x - 12.5f) < 0.01f);
  CHECK(std::abs(v.sign_y - 11.5f) < 0.01f);
  CHECK_EQ(present::platform_view(sim, {5, 5}).station, 0u);
}

TEST(save_load_keeps_stations_and_depots) {
  Sim sim = flat(32, 2);
  CHECK(sim.exec(BuildStation{{10, 10}, {14, 11}, Axis::X}).ok);
  CHECK(sim.exec(BuildDepot{{20, 20}, Edge::W}).ok);
  CHECK(sim.exec(RenameStation{1, "Oakhollow Junction"}).ok);
  const uint32_t t = sim.exec(BuyVehicle{1, VehicleKind::TenderEngine}).train;
  CHECK(sim.exec(BuyVehicle{1, VehicleKind::Coach}).ok);
  CHECK(sim.exec(AddOrder{t, -1, OrderKind::Station, 1}).ok);
  const std::vector<uint8_t> bytes = sim.save();
  Sim other;
  CHECK(other.load(bytes));
  CHECK(other.state_hash() == sim.state_hash());
  CHECK(other.station(1)->name == "Oakhollow Junction");
  CHECK_EQ(int(other.station_tiles(1).size()), 10);
  CHECK_EQ(int(other.train(t).vehicles.size()), 2);
  CHECK_EQ(int(other.orders(t).size()), 1);
  // a broken save is refused
  std::vector<uint8_t> bad = bytes;
  bad.resize(bad.size() - 3);
  CHECK(!other.load(bad));
}
