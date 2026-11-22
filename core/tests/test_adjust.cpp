// Land adjusts (docs/rules/13-land-adjusts.md): track, corner pieces, held land, the steep stop, bridges, stations,
// depots, tunnels, undo and test == exec, the setting.
#include <cstdlib>

#include "helpers.h"

using namespace wb;
using namespace wbt;

namespace {
bool same_outcome(const Outcome& a, const Outcome& b) {
  if (a.ok != b.ok || a.reason != b.reason || a.price.total() != b.price.total() || a.price.land != b.price.land) return false;
  if (a.points_moved.size() != b.points_moved.size() || a.pieces_added.size() != b.pieces_added.size()) return false;
  for (size_t i = 0; i < a.points_moved.size(); ++i)
    if (a.points_moved[i].point != b.points_moved[i].point || a.points_moved[i].to != b.points_moved[i].to) return false;
  return true;
}
// exec after test: the same outcome; then undo puts the hash back, redo gives the same hash again.
void exec_undo_redo(Sim& sim, const Command& c, Outcome* out = nullptr) {
  const uint64_t h0 = sim.state_hash();
  const Outcome t = sim.test(c);
  CHECK_EQ(sim.state_hash(), h0);  // test changes nothing
  const Outcome o = sim.exec(c);
  CHECK(same_outcome(t, o));
  CHECK(one_level_rule(sim));
  const uint64_t h1 = sim.state_hash();
  if (o.ok) {
    CHECK(sim.undo().ok);
    CHECK_EQ(sim.state_hash(), h0);
    CHECK(sim.redo().ok);
    CHECK_EQ(sim.state_hash(), h1);
  }
  if (out) *out = o;
}
}  // namespace

TEST(adjust_straight_piece_raises_the_low_corner) {
  // one corner up (NW): WE becomes a ramp on the land, not on a foundation; the track heights are as on a foundation
  Sim sim = flat(16, 2);
  set_tile(sim, {6, 6}, 2, 2, 3, 2);
  Outcome o;
  exec_undo_redo(sim, BuildTrack{{6, 6}, Piece::WE, {6, 6}}, &o);
  CHECK(o.ok);
  CHECK_EQ(int(o.points_moved.size()), 1);
  CHECK(o.points_moved[0].point == (PointXY{6, 6}));
  CHECK_EQ(int(o.points_moved[0].to), 3);
  CHECK_EQ(o.price.land, 150);
  CHECK_EQ(o.price.foundation, 0);
  CHECK(!sim.tile({6, 6}).foundation);
  CHECK_EQ(sim.edge_height({6, 6}, Edge::W), 3);
  CHECK_EQ(sim.edge_height({6, 6}, Edge::E), 2);
}

TEST(adjust_corner_piece_level_edges) {
  // SW piece (S->W) on a tile with NE up: already on the ground; with SE up the three corners come to 3
  Sim sim = flat(16, 2);
  set_tile(sim, {6, 6}, 2, 3, 3, 3);  // three up: S edge 3, W edge 3, SW corner low
  Outcome o;
  exec_undo_redo(sim, BuildTrack{{6, 6}, Piece::SW, {6, 6}}, &o);
  CHECK(o.ok);
  CHECK_EQ(sim.corner_height({6, 6}, Corner::SW), 3);
  CHECK(!sim.tile({6, 6}).foundation);
}

TEST(adjust_corner_piece_wrong_slope_is_shaped) {
  // the incline rising east: SW (S->W) has S edge 3 and W edge 2: refused before, now shaped
  Sim sim = flat(16, 2);
  for (int y = 0; y <= 16; ++y)
    for (int x = 7; x <= 16; ++x) set_point(sim, x, y, 3);
  CHECK(one_level_rule(sim));
  Outcome o;
  exec_undo_redo(sim, BuildTrack{{6, 6}, Piece::SW, {6, 6}}, &o);
  CHECK(o.ok);
  CHECK(!sim.tile({6, 6}).foundation);
  // both edges at one height now
  CHECK_EQ(sim.edge_height({6, 6}, Edge::S), sim.edge_height({6, 6}, Edge::W));
  // the setting off: as before
  Sim old = flat(16, 2);
  for (int y = 0; y <= 16; ++y)
    for (int x = 7; x <= 16; ++x) set_point(old, x, y, 3);
  no_adjust(old);
  const Outcome r = old.exec(BuildTrack{{6, 6}, Piece::SW, {6, 6}});
  CHECK(!r.ok);
  CHECK(r.reason == Reason::WrongSlope);
}

TEST(adjust_corner_piece_keeps_the_track_end) {
  // track ends on the S edge at 3 (a WE ramp south of it ends there): the W edge comes up, the S edge stays
  Sim sim = flat(16, 2);
  for (int y = 0; y <= 16; ++y)
    for (int x = 7; x <= 16; ++x) set_point(sim, x, y, 3);
  // existing track below on tile (6,5): SN piece ends at the S edge of (6,6) at height 3
  CHECK(build(sim, 6, 5, Piece::SN, 6, 5).ok);
  const int s_edge = sim.edge_height({6, 6}, Edge::S);
  const Outcome o = build(sim, 6, 6, Piece::SW, 6, 6);
  CHECK(o.ok);
  CHECK_EQ(sim.edge_height({6, 6}, Edge::S), s_edge);
  CHECK_EQ(sim.edge_height({6, 6}, Edge::W), s_edge);
  CHECK(one_level_rule(sim));
}

TEST(adjust_held_by_houses_names_it) {
  // houses on both sides hold the land: a straight piece keeps its foundation and the plan names the houses; a corner
  // piece whose edges differ is refused with them named
  Sim sim = flat(16, 2);
  set_tile(sim, {6, 6}, 2, 2, 3, 2);
  for (int y = 4; y <= 8; ++y) raw(sim).td({5, y}).house = 1;
  Outcome o = build(sim, 6, 6, Piece::WE, 6, 6);
  CHECK(o.ok);
  CHECK(o.points_moved.empty());
  CHECK(sim.tile({6, 6}).foundation);
  CHECK(o.reason == Reason::LandHeldHouse);  // the hint says why the land did not move
  CHECK(o.pieces_refused.empty());
  Sim s2 = flat(16, 2);
  for (int y = 0; y <= 16; ++y)
    for (int x = 7; x <= 16; ++x) set_point(s2, x, y, 3);
  for (int y = 4; y <= 8; ++y) raw(s2).td({5, y}).house = 1;
  for (int y = 4; y <= 8; ++y) raw(s2).td({7, y}).house = 1;
  const Outcome r = build(s2, 6, 6, Piece::SW, 6, 6);
  CHECK(!r.ok);
  CHECK(r.reason == Reason::LandHeldHouse);
}

TEST(adjust_straight_piece_cut_when_the_raise_is_held) {
  // houses south of the tile hold its south corners: the high corner is cut instead, the piece lies on its land
  Sim sim = flat(16, 2);
  set_tile(sim, {6, 6}, 2, 2, 3, 2);  // NW up
  for (int x = 4; x <= 8; ++x) raw(sim).td({x, 5}).house = 1;
  Outcome o;
  exec_undo_redo(sim, BuildTrack{{6, 6}, Piece::WE, {6, 6}}, &o);
  CHECK(o.ok);
  CHECK(!sim.tile({6, 6}).foundation);
  CHECK_EQ(sim.point_height({6, 7}), 2);  // cut
  CHECK(o.reason == Reason::None);
}

TEST(adjust_roads_follow_their_rule) {
  // straight S-N roads either side of the tile: the land moves under them and they stay straight roads on flat land or
  // on a plain slope along them
  Sim sim = flat(16, 2);
  for (int y = 0; y <= 16; ++y)
    for (int x = 7; x <= 16; ++x) set_point(sim, x, y, 3);
  const uint8_t sn = uint8_t(1u << uint8_t(Edge::S)) | uint8_t(1u << uint8_t(Edge::N));
  for (int y = 3; y <= 9; ++y) raw(sim).td({5, y}).road = sn;
  for (int y = 3; y <= 9; ++y) raw(sim).td({8, y}).road = sn;
  Outcome o;
  exec_undo_redo(sim, BuildTrack{{6, 6}, Piece::SW, {6, 6}}, &o);
  CHECK(o.ok);
  CHECK(!sim.tile({6, 6}).foundation);
  for (int y = 3; y <= 9; ++y)
    for (int x : {5, 8}) {
      const TileXY t{x, y};
      const int sw = sim.corner_height(t, Corner::SW), se = sim.corner_height(t, Corner::SE);
      const int nw = sim.corner_height(t, Corner::NW), ne = sim.corner_height(t, Corner::NE);
      CHECK(sw == se && nw == ne);  // flat or a plain slope along the road
    }
}

TEST(adjust_diagonal_up_a_steep_hill_stops) {
  // a hill rising one level a tile to the north: a diagonal zigzag heading NE cuts deeper each tile and stops when a
  // point would move more than two levels
  Sim sim = flat(48, 2);
  for (int y = 0; y <= 48; ++y)
    for (int x = 0; x <= 48; ++x) set_point(sim, x, y, std::min(14, 2 + std::max(0, y - 10)));
  CHECK(one_level_rule(sim));
  const Outcome o = build(sim, 10, 10, Piece::SE, 30, 30);
  CHECK(o.ok);
  CHECK(o.reason == Reason::TooSteepToShape);
  CHECK(!o.pieces_refused.empty());
  for (const PointMove& m : o.points_moved) CHECK(std::abs(int(m.to) - int(m.from)) <= 2);
  CHECK(one_level_rule(sim));
}

TEST(adjust_gentle_diagonal_is_built_whole) {
  // a gentle hill (one level over several tiles, as round Merrstad): the whole diagonal is built on the land
  Sim sim = flat(48, 2);
  for (int y = 0; y <= 48; ++y)
    for (int x = 0; x <= 48; ++x) set_point(sim, x, y, (x / 5) % 2 == 0 ? 2 : 3);
  // make it legal (smooth): the pattern above differs by at most one between neighbours
  CHECK(one_level_rule(sim));
  Outcome o;
  exec_undo_redo(sim, BuildTrack{{8, 30}, Piece::SW, {28, 10}}, &o);
  CHECK(o.ok);
  CHECK(o.pieces_refused.empty());
  CHECK_EQ(o.price.foundation, 0);
  for (const PieceAt& p : o.pieces_added) CHECK(!sim.tile(p.tile).foundation);
}

TEST(adjust_bridge_heads_are_shaped) {
  // a valley at 2 between rims at 5; one head has a corner up: built from either end
  for (int from_a = 0; from_a < 2; ++from_a) {
    Sim sim = flat(32, 5);
    for (int y = 0; y <= 32; ++y) {
      const int prof[] = {5, 4, 3, 2, 2, 2, 2, 3, 4, 5};  // points x = 10..19
      for (int i = 0; i < 10; ++i) set_point(sim, 10 + i, y, prof[i]);
    }
    set_point(sim, 9, 11, 6);  // head (8,10): NE corner up (the rim)
    CHECK(one_level_rule(sim));
    const Command c = from_a ? Command{BuildBridge{{8, 10}, {20, 10}}} : Command{BuildBridge{{20, 10}, {8, 10}}};
    Outcome o;
    exec_undo_redo(sim, c, &o);
    CHECK(o.ok);
    CHECK_EQ(int(o.bridges_added.size()), 1);
    if (!o.bridges_added.empty()) CHECK_EQ(int(o.bridges_added[0].deck), 6);
  }
  // ends one level apart: the higher becomes a level head, the lower ramps up
  Sim sim = flat(32, 5);
  for (int y = 0; y <= 32; ++y) {
    const int prof[] = {5, 4, 3, 2, 2, 2, 2, 2, 3, 4, 4, 4};  // points x = 9..20
    for (int i = 0; i < 12; ++i) set_point(sim, 9 + i, y, prof[i]);
    for (int x = 20; x <= 32; ++x) set_point(sim, x, y, 4);
  }
  CHECK(one_level_rule(sim));
  Outcome o;
  exec_undo_redo(sim, BuildBridge{{8, 10}, {20, 10}}, &o);
  CHECK(o.ok);
  // ends two apart: refused
  Sim far = flat(32, 5);
  for (int y = 0; y <= 32; ++y) {
    const int prof[] = {5, 4, 3, 2, 2, 2, 2, 3, 3, 3};
    for (int i = 0; i < 10; ++i) set_point(far, 10 + i, y, prof[i]);
    for (int x = 20; x <= 32; ++x) set_point(far, x, y, 3);
  }
  CHECK(one_level_rule(far));
  const Outcome r = far.exec(BuildBridge{{8, 10}, {20, 10}});
  CHECK(!r.ok);
  CHECK(r.reason == Reason::BridgeEndsDiffer);
}

TEST(adjust_bridge_cuts_land_touching_the_deck) {
  // flat heads at 2 (deck 3) over a bump at 3: cut to 2; a bump at 4 still refuses
  Sim sim = flat(32, 2);
  set_point(sim, 8, 10, 3);
  set_point(sim, 8, 11, 3);
  Outcome o;
  exec_undo_redo(sim, BuildBridge{{5, 10}, {10, 10}}, &o);
  CHECK(o.ok);
  CHECK_EQ(int(o.points_moved.size()), 2);
  Sim hi = flat(32, 2);
  set_point(hi, 8, 10, 3);
  set_point(hi, 8, 11, 4);
  set_point(hi, 8, 12, 3);
  set_point(hi, 7, 11, 3);
  set_point(hi, 9, 11, 3);
  CHECK(one_level_rule(hi));
  const Outcome r = hi.exec(BuildBridge{{5, 10}, {10, 10}});
  CHECK(!r.ok);
  CHECK(r.reason == Reason::BridgeLandTooHigh);
}

TEST(adjust_station_levelled) {
  Sim sim = flat(32, 2);
  set_tile(sim, {10, 10}, 2, 2, 3, 3);  // one row of the footprint on a slope across
  set_point(sim, 12, 11, 3);
  CHECK(one_level_rule(sim));
  Outcome o;
  exec_undo_redo(sim, BuildStation{{9, 10}, {12, 11}, Axis::X}, &o);
  CHECK(o.ok);
  CHECK_EQ(o.price.foundation, 0);
  int lv = sim.point_height({9, 10});
  for (int y = 10; y <= 12; ++y)
    for (int x = 9; x <= 13; ++x) CHECK_EQ(sim.point_height({x, y}), lv);
  CHECK_EQ(lv, 2);  // three points up against two moves down? least earth: down
}

TEST(adjust_depot_levelled) {
  Sim sim = flat(32, 2);
  set_tile(sim, {10, 10}, 2, 3, 2, 2);
  CHECK(one_level_rule(sim));
  Outcome o;
  exec_undo_redo(sim, BuildDepot{{10, 10}, Edge::W}, &o);
  CHECK(o.ok);
  CHECK(!sim.tile({10, 10}).foundation);
  CHECK_EQ(o.price.foundation, 0);
  // one point up: lowering it is one level, raising three is three: lowered
  CHECK_EQ(sim.corner_height({10, 10}, Corner::SE), 2);
}

TEST(adjust_tunnel_entrance_shaped) {
  // a ridge whose entrance tile has one corner low: shaped into the plain incline
  Sim sim = flat(40, 2);
  for (int y = 0; y <= 40; ++y) {
    const int prof[] = {2, 3, 4, 5, 5, 5, 5, 4, 3, 2};
    for (int i = 0; i < 10; ++i) set_point(sim, 10 + i, y, prof[i]);
  }
  set_point(sim, 11, 10, 2);  // tile (10,10): SE corner down: three corners... not an incline
  set_point(sim, 12, 10, 3);
  set_point(sim, 13, 10, 4);
  CHECK(one_level_rule(sim));
  Outcome o;
  exec_undo_redo(sim, BuildTunnel{{10, 10}}, &o);
  CHECK(o.ok);
}

TEST(adjust_tunnel_far_mouth_shaped) {
  // the ridge's far side has one corner out of line: the far mouth is shaped into the mirrored incline
  Sim sim = flat(40, 2);
  for (int y = 0; y <= 40; ++y) {
    const int prof[] = {2, 3, 4, 5, 5, 5, 5, 4, 3, 2};
    for (int i = 0; i < 10; ++i) set_point(sim, 10 + i, y, prof[i]);
  }
  set_point(sim, 18, 10, 2);  // tile (18,10), the far mouth of a tunnel from (10,10) at level 2: SW corner down
  set_point(sim, 17, 10, 3);
  set_point(sim, 16, 10, 4);
  CHECK(one_level_rule(sim));
  Sim old = sim;
  no_adjust(old);
  CHECK(old.exec(BuildTunnel{{10, 10}}).reason == Reason::TunnelUnevenExit);
  Outcome o;
  exec_undo_redo(sim, BuildTunnel{{10, 10}}, &o);
  CHECK(o.ok);
  CHECK(!o.points_moved.empty());
}

TEST(adjust_setting_saved) {
  Sim sim = flat(16, 2);
  CHECK(sim.settings().adjust_land);
  const uint64_t h_on = sim.state_hash();
  no_adjust(sim);
  CHECK(!sim.settings().adjust_land);
  const std::vector<uint8_t> b = sim.save();
  Sim back;
  CHECK(back.load(b));
  CHECK(!back.settings().adjust_land);
  Settings st = back.settings();
  st.adjust_land = true;
  back.exec(SetSettings{st});
  CHECK_EQ(back.state_hash(), h_on);  // on saves as before (no format change)
}

// ---- playtest 2026-11-22: bridge heads on foundations, a bridge from a line's end (docs/rules/04, 13 Bridges 5-6) ----

namespace {
Sim lake36(bool adjust) {
  Sim sim;
  MapOptions mo;
  mo.towns = mo.rivers = mo.fields = true;
  sim.new_game(36, 128, 128, mo);
  if (!adjust) no_adjust(sim);
  return sim;
}
}  // namespace

TEST(bridge_across_a_lake_from_any_shore_pair) {
  // the round lake east of Sallia on seed 36: its shore is all corner and steep slopes, held by the water's edge
  const BuildBridge pairs[] = {{{53, 65}, {66, 65}}, {{52, 65}, {66, 65}}, {{52, 64}, {66, 64}},
                               {{53, 63}, {66, 63}}, {{53, 67}, {65, 67}}};
  for (int adjust = 0; adjust < 2; ++adjust)
    for (const BuildBridge& p : pairs)
      for (int rev = 0; rev < 2; ++rev) {
        Sim sim = lake36(adjust != 0);
        const BuildBridge c = rev ? BuildBridge{p.b, p.a} : p;
        Outcome o;
        exec_undo_redo(sim, c, &o);
        CHECK(o.ok);
        CHECK_EQ(int(o.bridges_added.size()), 1);
        if (!o.ok) std::printf("  lake bridge (%d,%d)-(%d,%d) adjust %d: %s\n", c.a.x, c.a.y, c.b.x, c.b.y, adjust, key(o));
      }
}

TEST(bridge_heads_on_foundations_shapes) {
  // a trench at 0 (points x 13..18: water tiles 13..17) in land at 2; the west head (11,10) gets each awkward shape,
  // the east head (19,10) is an incline falling towards the span; land adjust off: TTD's foundations
  struct Case { const char* name; int sw, se, nw, ne; };
  const Case cases[] = {{"one corner up", 2, 1, 1, 1}, {"three corners up", 1, 1, 1, 0},
                        {"steep", 2, 1, 1, 0}};
  for (const Case& k : cases) {
    Sim sim = flat(32, 2);
    for (int y = 0; y <= 32; ++y)
      for (int x = 12; x <= 19; ++x) set_point(sim, x, y, x == 12 || x == 19 ? 1 : 0);
    no_adjust(sim);
    set_tile(sim, {11, 10}, k.sw, k.se, k.nw, k.ne);
    Outcome o;
    exec_undo_redo(sim, BuildBridge{{11, 10}, {19, 10}}, &o);
    CHECK(o.ok);
    if (!o.ok) std::printf("  head %s: %s\n", k.name, key(o));
    CHECK(!o.foundations_added.empty());
    CHECK(sim.tile({11, 10}).foundation);
  }
}

TEST(bridge_heads_one_level_apart_on_foundations) {
  // west head an incline at 2 falling towards the span (a level head, deck 2), east head flat at 2 (deck 3): the
  // level head becomes a ramp on a foundation, deck 3
  Sim sim = flat(32, 2);
  for (int y = 0; y <= 32; ++y)
    for (int x = 12; x <= 18; ++x) set_point(sim, x, y, 1);
  no_adjust(sim);
  Outcome o;
  exec_undo_redo(sim, BuildBridge{{11, 10}, {19, 10}}, &o);
  CHECK(o.ok);
  if (!o.bridges_added.empty()) CHECK_EQ(int(o.bridges_added[0].deck), 3);
}

TEST(bridge_from_a_line_end) {
  // track up to the river, then the bridge from the track's last tile: the head takes the piece's place; undo puts it
  // back; a signal on it or a crossing piece still refuses
  for (int adjust = 0; adjust < 2; ++adjust) {
    Sim sim = flat(32, 2);
    for (int y = 0; y <= 32; ++y)
      for (int x = 12; x <= 14; ++x) set_point(sim, x, y, x == 13 ? 0 : 1);
    if (!adjust) no_adjust(sim);
    CHECK(build(sim, 5, 10, Piece::WE, 11, 10).ok);
    const uint64_t h0 = sim.state_hash();
    Outcome o;
    exec_undo_redo(sim, BuildBridge{{11, 10}, {15, 10}}, &o);
    CHECK(o.ok);
    if (!o.ok) std::printf("  line end, adjust %d: %s\n", adjust, key(o));
    CHECK(sim.undo().ok);
    CHECK_EQ(sim.state_hash(), h0);
    CHECK(sim.tile({11, 10}).pieces == piece_bit(Piece::WE));
    CHECK(sim.exec(BuildSignal{{11, 10}, Piece::WE, SignalKind::Path, SignalFacing::Forward}).ok);
    const Outcome r = sim.exec(BuildBridge{{11, 10}, {15, 10}});
    CHECK(!r.ok);
  }
}
