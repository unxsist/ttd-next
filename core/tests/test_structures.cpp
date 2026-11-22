// Bridges and tunnels.
#include "helpers.h"

using namespace wb;
using namespace wbt;

namespace {
// A flat map at level 2 with a water channel at level 0 along x = 14..17 (tiles), all y.
Sim channel() {
  Sim sim = flat(32, 2);
  for (int y = 0; y <= 32; ++y) {
    set_point(sim, 13, y, 1);
    for (int x = 14; x <= 18; ++x) set_point(sim, x, y, 0);
    set_point(sim, 19, y, 1);
  }
  return sim;
}

// A ridge along y: tiles x = 10..19 rise to a top at level 5 (points x 13..16) from level 2.
Sim ridge() {
  Sim sim = flat(40, 2);
  for (int y = 0; y <= 40; ++y) {
    const int prof[] = {2, 3, 4, 5, 5, 5, 5, 4, 3, 2};  // points x = 10..19
    for (int i = 0; i < 10; ++i) set_point(sim, 10 + i, y, prof[i]);
  }
  return sim;
}
}  // namespace

TEST(bridge_over_water_with_ramp_heads) {
  Sim sim = channel();
  CHECK(one_level_rule(sim));
  // heads at x = 11 and 20 (flat at 2): deck 3
  Outcome o = sim.exec(BuildBridge{{20, 10}, {11, 10}});
  CHECK(o.ok);
  CHECK_EQ(int(o.bridges_added.size()), 1);
  const Bridge& b = o.bridges_added[0];
  CHECK(b.a == (TileXY{11, 10}));
  CHECK_EQ(int(b.deck), 3);
  CHECK(b.ramp_a && b.ramp_b);
  CHECK(sim.tile({11, 10}).kind == TileKind::BridgeHead);
  CHECK(has_piece(sim.tile({11, 10}).pieces, Piece::WE));
  CHECK_EQ(sim.tile({15, 10}).bridge_over[0], b.id);
  CHECK(o.price.bridge == 1000 + 300 * 8 + 15 * 64);
  // track joins the heads at their outer edges only
  CHECK(build(sim, 8, 10, Piece::WE, 10, 10).ok);
  std::vector<detail::Seg> c;
  detail::continuations(sim.state(), {10, 10}, Edge::E, Dir8::E, c);
  CHECK_EQ(int(c.size()), 1);
  // a head cannot take other pieces
  CHECK(build(sim, 11, 10, Piece::SN, 11, 10).reason == Reason::BridgeInWay);
  // heads cannot be on track, under bridges, or at different heights
  CHECK(sim.exec(BuildBridge{{9, 10}, {9, 14}}).reason == Reason::TrackInWay);
  // land under the deck may not come up to it; heads may not change
  CHECK(sim.exec(Terraform{{{15, 10}}, 1}).ok);  // 0 -> 1 is still below 3
  CHECK(sim.exec(Terraform{{{15, 10}}, 1}).ok);  // -> 2
  CHECK(sim.exec(Terraform{{{15, 10}}, 1}).reason == Reason::UnderBridge);
  CHECK(sim.exec(Terraform{{{12, 11}}, 1}).reason == Reason::BridgeInWay);  // the head's NE corner
  // remove by a head; refused while a train is on it
  CHECK(build(sim, 21, 10, Piece::WE, 24, 10).ok);
  CHECK(sim.exec(PlaceTrain{{12 - 1, 10}, Piece::WE, false}).ok);
  CHECK(sim.exec(RemoveBridge{{20, 10}}).reason == Reason::TrainInWay);
  const uint32_t tid = sim.trains().front().id;
  CHECK(sim.exec(RemoveTrain{tid}).ok);
  o = sim.exec(RemoveBridge{{20, 10}});
  CHECK(o.ok);
  CHECK(sim.tile({11, 10}).kind == TileKind::Land);
  CHECK_EQ(sim.tile({15, 10}).bridge_over[0], 0u);
}

TEST(bridge_head_shapes) {
  Sim sim = channel();
  no_adjust(sim);  // TTD's rule (land adjusts: test_adjust.cpp)
  // too short, not straight
  CHECK(sim.exec(BuildBridge{{10, 10}, {11, 10}}).reason == Reason::BridgeTooShort);
  CHECK(sim.exec(BuildBridge{{10, 10}, {12, 11}}).reason == Reason::BridgeNotStraight);
  // an incline falling towards the span from D: head at x = 13 (points 13 at 1, 14 at 0) falls east; with D = 1
  // the other head must also give 1: an incline at x = 18 rising east (points 18 at 0, 19 at 1)
  Outcome o = sim.exec(BuildBridge{{13, 5}, {18, 5}});
  CHECK(o.ok);
  CHECK_EQ(int(o.bridges_added[0].deck), 1);
  CHECK(!o.bridges_added[0].ramp_a);
  // different heights: head at 11 (flat 2, D 3) and 18 (incline, D 1)
  CHECK(sim.exec(BuildBridge{{11, 7}, {18, 7}}).reason == Reason::BridgeEndsDiffer);
  // a head on water
  CHECK(sim.exec(BuildBridge{{15, 8}, {20, 8}}).reason == Reason::OnWater);
  // a head on a sideways slope stands on a foundation, as in TTD (playtest 2026-11-22): a ramp on its top, deck 4,
  // so the other end (flat at 2, deck 3) differs
  set_point(sim, 6, 20, 3);
  CHECK(sim.exec(BuildBridge{{5, 19}, {9, 19}}).reason == Reason::BridgeEndsDiffer);
  // land too high under the span
  Sim s2 = flat(32, 2);
  no_adjust(s2);  // land adjusts would cut it (test_adjust.cpp)
  set_point(s2, 8, 10, 3);
  set_point(s2, 8, 11, 3);
  const Outcome high = s2.exec(BuildBridge{{5, 10}, {10, 10}});
  CHECK(high.reason == Reason::BridgeLandTooHigh);
  CHECK(high.tiles_refused.size() == 1 && high.tiles_refused[0] == (TileXY{7, 10}));
}

TEST(bridge_crossings) {
  Sim sim = channel();
  // one along X at deck 3 (ramp heads at 2)
  CHECK(sim.exec(BuildBridge{{11, 10}, {20, 10}}).ok);
  // a Y bridge crossing an X bridge's span at the same deck height is refused
  Sim s2 = flat(32, 2);
  CHECK(s2.exec(BuildBridge{{5, 10}, {15, 10}}).ok);   // X, deck 3
  CHECK(s2.exec(BuildBridge{{10, 5}, {10, 15}}).reason == Reason::BridgeCrossing);  // Y, deck 3 too
  // raise the Y heads to make its deck 4: two raised flat head tiles at 3
  for (int y : {5, 6, 15, 16})
    for (int x : {10, 11}) set_point(s2, x, y, 3);
  CHECK(one_level_rule(s2));
  const Outcome o = s2.exec(BuildBridge{{10, 5}, {10, 15}});
  CHECK(o.ok);
  CHECK_EQ(int(o.bridges_added[0].deck), 4);
  CHECK(s2.tile({10, 10}).bridge_over[0] && s2.tile({10, 10}).bridge_over[1]);
  // a head under a bridge
  CHECK(s2.exec(BuildBridge{{8, 10}, {8, 14}}).reason == Reason::BridgeInWay);
  // a bridge on the same axis whose span passes over the other's heads
  CHECK(s2.exec(BuildBridge{{4, 10}, {16, 10}}).reason == Reason::BridgeCrossing);
}

TEST(tunnel_through_a_ridge) {
  Sim sim = ridge();
  CHECK(one_level_rule(sim));
  // entrance at tile x = 10 (points 10 at 2, 11 at 3): rises east, level 2; exit at tile 18 (points 18 at 3, 19 at 2)
  Outcome o = sim.exec(BuildTunnel{{10, 20}});
  CHECK(o.ok);
  CHECK_EQ(int(o.tunnels_added.size()), 1);
  const Tunnel t = o.tunnels_added[0];
  CHECK(t.a == (TileXY{10, 20}));
  CHECK(t.b == (TileXY{18, 20}));
  CHECK_EQ(int(t.level), 2);
  CHECK(sim.tile({10, 20}).kind == TileKind::TunnelMouth);
  CHECK(sim.tile({14, 20}).tunnel_under);
  // the price compounds
  int64_t want = 0;
  for (int k = 0; k < 9; ++k) want += 400 + 50 * k;
  CHECK_EQ(o.price.tunnel, want);
  // from the other side the same tunnel cannot be built again (its mouth is taken)
  CHECK(sim.exec(BuildTunnel{{18, 20}}).reason == Reason::TunnelInWay);
  // land above may change but not come down to the tunnel's level
  CHECK(sim.exec(Terraform{{{14, 20}}, -1}).ok);   // 5 -> 4
  CHECK(sim.exec(Terraform{{{12, 21}}, -1}).ok);   // 4 -> 3
  CHECK(sim.exec(Terraform{{{12, 21}}, -1}).reason == Reason::DigIntoTunnel);  // tiles over it must stay >= 3
  // mouths cannot change
  CHECK(sim.exec(Terraform{{{11, 20}}, 1}).reason == Reason::TunnelInWay);
  // track joins at the low outer edge
  CHECK(build(sim, 7, 20, Piece::WE, 9, 20).ok);
  CHECK(build(sim, 19, 20, Piece::WE, 22, 20).ok);
  std::vector<detail::Seg> c;
  detail::continuations(sim.state(), {9, 20}, Edge::E, Dir8::E, c);
  CHECK_EQ(int(c.size()), 1);
  // remove
  CHECK(sim.exec(RemoveTunnel{{18, 20}}).ok);
  CHECK(sim.tile({10, 20}).kind == TileKind::Land);
}

TEST(tunnel_refusals) {
  Sim sim = ridge();
  no_adjust(sim);  // TTD's rule (land adjusts: test_adjust.cpp)
  // not an incline
  CHECK(sim.exec(BuildTunnel{{5, 20}}).reason == Reason::TunnelNotIncline);
  // uneven exit: make the far side a three-corner shape
  Sim s2 = ridge();
  no_adjust(s2);  // land adjusts would shape the far mouth (test_adjust.cpp)
  set_point(s2, 19, 21, 3);
  CHECK(one_level_rule(s2));
  const Outcome uneven = s2.exec(BuildTunnel{{10, 20}});
  CHECK(uneven.reason == Reason::TunnelUnevenExit);
  CHECK(uneven.tiles_refused.size() == 1 && uneven.tiles_refused[0] == (TileXY{18, 20}));
  // at the water's edge
  Sim s3 = flat(32, 1);
  for (int y = 0; y <= 32; ++y) set_point(s3, 10, y, 0);
  for (int y = 0; y <= 32; ++y) set_point(s3, 9, y, 0);
  for (int y = 0; y <= 32; ++y) set_point(s3, 11, y, 1);
  CHECK(s3.exec(BuildTunnel{{10, 5}}).reason == Reason::TunnelAtWater);
  // too long: a plateau 45 tiles wide
  Sim s4 = flat(64, 2);
  for (int y = 0; y <= 64; ++y)
    for (int x = 6; x <= 56; ++x) set_point(s4, x, y, 3);
  CHECK(one_level_rule(s4));
  CHECK(s4.exec(BuildTunnel{{5, 30}}).reason == Reason::TunnelTooLong);
  // leaves the map: a plateau to the edge
  Sim s5 = flat(32, 2);
  for (int y = 0; y <= 32; ++y)
    for (int x = 6; x <= 32; ++x) set_point(s5, x, y, 3);
  CHECK(s5.exec(BuildTunnel{{5, 10}}).reason == Reason::TunnelLeavesMap);
  // crossing at the same level is refused, at another level allowed
  Sim s6 = flat(48, 2);
  for (int y = 0; y <= 48; ++y)
    for (int x = 0; x <= 48; ++x) {
      const int dx = std::max(0, std::abs(2 * x - 48) - 2) / 2, dy = std::max(0, std::abs(2 * y - 48) - 2) / 2;
      set_point(s6, x, y, std::max(2, 8 - std::max(dx, dy)));
    }
  CHECK(one_level_rule(s6));
  // a pyramid: plain inclines in its middle rows; level 2 tunnels along X and along Y through the middle
  const Outcome ox = s6.exec(BuildTunnel{{18, 24}});
  CHECK(ox.ok);
  const Outcome oy = s6.exec(BuildTunnel{{24, 18}});
  CHECK(!oy.ok);
  CHECK(oy.reason == Reason::TunnelCrossing);
  const Outcome oy2 = s6.exec(BuildTunnel{{24, 19}});  // one level higher
  CHECK(oy2.ok);
}

TEST(train_through_bridge_and_tunnel) {
  // a line: track, tunnel through the ridge, track, and run a train through it both ways
  Sim sim = ridge();
  CHECK(sim.exec(BuildTunnel{{10, 20}}).ok);
  CHECK(build(sim, 3, 20, Piece::WE, 9, 20).ok);
  CHECK(build(sim, 19, 20, Piece::WE, 30, 20).ok);
  CHECK(sim.exec(PlaceTrain{{5, 20}, Piece::WE, false}).ok);
  bool far_side = false, back_home = false;
  for (int i = 0; i < 30 * 120 && !back_home; ++i) {
    sim.step();
    const TileXY h = sim.trains().front().head_tile;
    if (h.x >= 25) far_side = true;
    if (far_side && h.x <= 6) back_home = true;
  }
  CHECK(far_side);
  CHECK(back_home);
}
