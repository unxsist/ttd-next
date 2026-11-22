// The 1a scenario on a generated map (plan section 14): a new map from a fixed seed, raise and lower, a track drag
// with a bend, a bridge over water, a tunnel through a hill, a train dropped and seen moving through them, and undo
// of each back to the very first state.
#include "../tools/sites.h"
#include "helpers.h"

using namespace wb;
using namespace wbt;

namespace {
// Track outward from a head or mouth along its axis, away from the structure: n tiles.
Outcome track_out(Sim& sim, TileXY head, Axis axis, int dir, int n) {
  const TileXY start = axis == Axis::X ? TileXY{head.x + dir, head.y} : TileXY{head.x, head.y + dir};
  const TileXY end = axis == Axis::X ? TileXY{head.x + dir * n, head.y} : TileXY{head.x, head.y + dir * n};
  return sim.exec(BuildTrack{start, axis_piece(axis), end});
}
}  // namespace

TEST(scenario_seed_map) {
  for (uint64_t seed : {1ull, 2ull, 3ull}) {
    Sim sim;
    sim.new_game(seed, 128, 128);
    const uint64_t h0 = sim.state_hash();
    int steps = 0;

    // raise and lower on land
    const TileXY fb = wbsites::flat_block(sim, 6, 6);
    CHECK(fb.x >= 0);
    if (fb.x < 0) continue;
    const PointXY p{fb.x + 3, fb.y + 3};
    const int lv = sim.point_height(p);
    CHECK(sim.exec(Terraform{{p}, 1}).ok);
    ++steps;
    CHECK_EQ(sim.point_height(p), lv + 1);
    CHECK(sim.exec(Terraform{{p}, -1}).ok);
    ++steps;
    CHECK_EQ(sim.point_height(p), lv);

    // a track drag with a bend on the flat block: a straight run, then a diagonal from its end
    CHECK(sim.exec(BuildTrack{{fb.x, fb.y + 1}, Piece::WE, {fb.x + 2, fb.y + 1}}).ok);
    ++steps;
    CHECK(sim.exec(BuildTrack{{fb.x + 3, fb.y + 1}, Piece::NW, {fb.x + 5, fb.y + 3}}).ok);
    ++steps;
    std::vector<detail::Seg> c;
    detail::continuations(sim.state(), {fb.x + 2, fb.y + 1}, Edge::E, Dir8::E, c);
    CHECK_EQ(int(c.size()), 1);  // the 45-degree bend joins

    // a bridge over water with track off both ends
    const auto bridges = wbsites::bridge_sites(sim);
    CHECK(!bridges.empty());
    if (bridges.empty()) continue;
    const wbsites::BridgeSite bs = bridges.front();
    const Outcome ob = sim.exec(BuildBridge{bs.a, bs.b});
    CHECK(ob.ok);
    ++steps;
    const Bridge br = ob.bridges_added.front();
    const Outcome t1 = track_out(sim, br.a, br.axis, -1, 6), t2 = track_out(sim, br.b, br.axis, +1, 6);
    steps += t1.ok + t2.ok;
    CHECK(t1.ok && t2.ok);

    // a tunnel with track off both mouths
    const auto tunnels = wbsites::tunnel_sites(sim);
    CHECK(!tunnels.empty());
    if (tunnels.empty()) continue;
    const Outcome ot = sim.exec(BuildTunnel{tunnels.front().entrance});
    CHECK(ot.ok);
    ++steps;
    const Tunnel tu = ot.tunnels_added.front();
    const Outcome t3 = track_out(sim, tu.a, tu.axis, -1, 5), t4 = track_out(sim, tu.b, tu.axis, +1, 5);
    steps += t3.ok + t4.ok;

    // a train on the bridge line: it crosses the bridge (its head reaches the far side) within a minute
    const TileXY on = br.axis == Axis::X ? TileXY{br.a.x - 1, br.a.y} : TileXY{br.a.x, br.a.y - 1};
    const Outcome otr = sim.exec(PlaceTrain{on, axis_piece(br.axis), false});
    CHECK(otr.ok);
    if (!otr.ok) {
      std::printf("seed %llu: bridge (%d,%d)-(%d,%d) track out %s/%s\n", (unsigned long long)seed, br.a.x, br.a.y, br.b.x,
                  br.b.y, key(t1), key(t2));
      continue;
    }
    ++steps;
    bool crossed = false, moved = false;
    const TileXY start_head = sim.trains().front().head_tile;
    for (int i = 0; i < 30 * 60 && !crossed; ++i) {
      sim.step();
      const TileXY h = sim.trains().front().head_tile;
      if (h != start_head) moved = true;
      if (br.axis == Axis::X ? h.x > br.b.x : h.y > br.b.y) crossed = true;
    }
    CHECK(moved);
    CHECK(crossed);
    // the tunnel line, if it got track at both ends: a second train through it
    if (t3.ok && t4.ok) {
      const TileXY on2 = tu.axis == Axis::X ? TileXY{tu.a.x - 1, tu.a.y} : TileXY{tu.a.x, tu.a.y - 1};
      const bool placed = sim.exec(PlaceTrain{on2, axis_piece(tu.axis), false}).ok;
      CHECK(placed);
      steps += placed;
      bool through = false;
      for (int i = 0; i < 30 * 60 && !through; ++i) {
        sim.step();
        for (const TrainInfo& t : sim.trains())
          if (t.id == sim.trains().back().id && (tu.axis == Axis::X ? t.head_tile.x > tu.b.x : t.head_tile.y > tu.b.y))
            through = true;
      }
      CHECK(through);
    }

    // undo everything: the trains go with their drops, then the rest, back to the first hash
    int undone = 0;
    while (sim.can_undo()) {
      const Outcome u = sim.undo();
      if (!u.ok) break;
      ++undone;
    }
    CHECK_EQ(undone, steps);
    // the tick count moved on; everything else is as it was
    detail::State& s = raw(sim);
    const uint64_t ticks = s.tick;
    const detail::Rng rng = s.rng;
    Sim fresh;
    fresh.new_game(seed, 128, 128);
    raw(fresh).tick = ticks;
    raw(fresh).rng = rng;
    CHECK(sim.state_hash() == fresh.state_hash());
    (void)h0;
  }
}

// The 1b scenario on generated maps (plan section 11): two stations and a line, a depot, a train of an engine and
// three wagons with two orders, running A to B to A; a clone; undo of the builds once the trains are gone.
TEST(scenario_1b_seed_maps) {
  for (uint64_t seed : {1ull, 2ull, 3ull}) {
    Sim sim;
    sim.new_game(seed, 128, 128);
    const wbsites::LineSite ls = wbsites::line_site(sim, 24);
    CHECK(ls.y >= 0);
    if (ls.y < 0) continue;
    const int y = ls.y;
    // both stations first, then the track between them (land adjusts: a station built after the track meets land the
    // track's ends already hold)
    const uint32_t a = sim.exec(BuildStation{{ls.x0, y}, {ls.x0 + 3, y}, Axis::X}).station;
    const uint32_t b = sim.exec(BuildStation{{ls.x1 - 3, y}, {ls.x1, y}, Axis::X}).station;
    CHECK(sim.exec(BuildTrack{{ls.x0 + 4, y}, Piece::WE, {ls.x1 - 4, y}}).ok);
    const Outcome od = sim.exec(BuildDepot{{ls.x0 + 6, y + ls.depot_dy}, ls.depot_dy > 0 ? Edge::S : Edge::N});
    CHECK(a && b && od.ok);
    if (!od.ok) continue;
    // both joining pieces on the site's flat front tile; with land adjusts a station's levelling may have tilted that
    // tile (seed 2): then the depot joins the way the land allows
    CHECK(int(od.pieces_added.size()) >= 1);
    const uint32_t d = od.depots_added.front().id;
    const uint32_t t = sim.exec(BuyVehicle{d, VehicleKind::TankEngine}).train;
    for (VehicleKind k : {VehicleKind::Coach, VehicleKind::Coach, VehicleKind::OpenWagon})
      CHECK(sim.exec(BuyVehicle{d, k}).train == t);
    CHECK(sim.exec(AddOrder{t, -1, OrderKind::Station, a}).ok);
    CHECK(sim.exec(AddOrder{t, -1, OrderKind::Station, b}).ok);
    CHECK(sim.exec(StartStopTrain{t, false}).ok);
    std::vector<uint32_t> visits;
    uint32_t last_stops = 0;
    for (int i = 0; i < 6000 && visits.size() < 3; ++i) {
      sim.step();
      const TrainInfo ti = sim.train(t);
      if (ti.stops != last_stops) {
        last_stops = ti.stops;
        visits.push_back(ti.status.station);
        // the head at the platform's far end
        CHECK(ti.head_tile == (TileXY{ti.status.station == a ? ls.x0 : ls.x1, y}));
      }
    }
    CHECK_EQ(int(visits.size()), 3);
    if (visits.size() == 3) {
      CHECK_EQ(visits[0], a);
      CHECK_EQ(visits[1], b);
      CHECK_EQ(visits[2], a);
    }
    detail::set_crashes(sim, false);  // 1c: two trains on one unsignalled line (1b's rules)
    const uint32_t c = sim.exec(CloneTrain{t, d}).train;
    CHECK(c != 0);
    CHECK(sim.orders(c) == sim.orders(t));
    for (uint32_t tr : {t, c}) {
      CHECK(sim.exec(StartStopTrain{tr, false}).ok);
      for (int i = 0; i < 200; ++i) sim.step();
      CHECK(sim.exec(SendToDepot{tr}).ok || sim.train(tr).depot != 0);
    }
    for (int i = 0; i < 4000 && (sim.train(t).depot == 0 || sim.train(c).depot == 0); ++i) sim.step();
    CHECK(sim.exec(SellVehicle{t, false}).ok);
    CHECK(sim.exec(SellVehicle{c, false}).ok);
    for (int k = 0; k < 4; ++k) CHECK(sim.undo().ok);
    CHECK_EQ(int(sim.stations().size()), 0);
    CHECK_EQ(int(sim.depots().size()), 0);
  }
}
