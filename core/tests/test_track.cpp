// Track: the edge rule on every shape, water and edge refusals, foundations, joins, the 90-degree setting, drags,
// removal, prices.
#include <cstdlib>

#include "helpers.h"

using namespace wb;
using namespace wbt;

TEST(track_edge_rule_on_all_shapes) {
  int checked = 0;
  for (int sw = 0; sw <= 2; ++sw)
    for (int se = 0; se <= 2; ++se)
      for (int nw = 0; nw <= 2; ++nw)
        for (int ne = 0; ne <= 2; ++ne) {
          if (std::min(std::min(sw, se), std::min(nw, ne)) != 0) continue;
          if (std::abs(sw - se) > 1 || std::abs(sw - nw) > 1 || std::abs(se - ne) > 1 || std::abs(nw - ne) > 1) continue;
          const int c[4] = {3 + sw, 3 + se, 3 + nw, 3 + ne};  // SW SE NW NE
          for (int p = 0; p < kPieceCount; ++p) {
            Sim sim = flat(16, 3);
            no_adjust(sim);  // TTD's rule: foundations and refusals (land adjusts: test_adjust.cpp)
            const TileXY t{6, 6};
            // the neighbours follow so the one-level rule holds round the tile: set the ring of points too
            set_tile(sim, t, c[0], c[1], c[2], c[3]);
            for (int y = 5; y <= 8; ++y)
              for (int x = 5; x <= 8; ++x)
                if (x < 6 || x > 7 || y < 6 || y > 7) set_point(sim, x, y, 4);
            const Piece pc = Piece(p);
            const auto edge_h = [&](Edge e) {
              const int a = c[uint8_t(edge_corner(e, 0))], b = c[uint8_t(edge_corner(e, 1))];
              return a > b ? a : b;
            };
            const int ha = edge_h(piece_from(pc)), hb = edge_h(piece_to(pc));
            const bool want_ok = is_straight(pc) ? std::abs(ha - hb) <= 1 : ha == hb;
            const Outcome o = build(sim, t.x, t.y, pc, t.x, t.y);
            CHECK_EQ(o.ok, want_ok);
            if (!want_ok) CHECK(o.reason == Reason::WrongSlope);
            if (o.ok) {
              // on the natural ground exactly when both edges are level
              const auto level = [&](Edge e) { return c[uint8_t(edge_corner(e, 0))] == c[uint8_t(edge_corner(e, 1))]; };
              const bool ground = level(piece_from(pc)) && level(piece_to(pc));
              CHECK_EQ(sim.tile(t).foundation, !ground);
              CHECK_EQ(o.price.foundation, ground ? 0 : 250);
              int za, zb;
              detail::piece_heights(sim.state(), t, pc, za, zb);
              CHECK_EQ(za, ha);
              CHECK_EQ(zb, hb);
            }
            ++checked;
          }
        }
  CHECK_EQ(checked, 19 * 6);
}

TEST(track_hand_checked_incline) {
  // an incline rising to the east: WE is a ramp on the ground; SN needs a foundation; the upper corner pieces are
  // level (foundation), the lower ones slope the wrong way
  Sim sim = flat(16, 2);
  set_tile(sim, {6, 6}, 2, 3, 2, 3);
  for (int y = 5; y <= 8; ++y) set_point(sim, 8, y, 3);
  set_point(sim, 7, 5, 3);
  set_point(sim, 7, 8, 3);
  CHECK(one_level_rule(sim));
  Outcome o = build(sim, 6, 6, Piece::WE, 6, 6);
  CHECK(o.ok && o.price.foundation == 0);
  Sim s2 = sim;
  CHECK(build(s2, 6, 6, Piece::SN, 6, 6).ok);
  CHECK(s2.tile({6, 6}).foundation);
  CHECK(build(sim, 6, 6, Piece::SE, 6, 6).ok);
  CHECK(build(sim, 6, 6, Piece::NE, 6, 6).ok);
  CHECK(build(sim, 6, 6, Piece::SW, 6, 6).reason == Reason::WrongSlope);
  CHECK(build(sim, 6, 6, Piece::NW, 6, 6).reason == Reason::WrongSlope);
}

TEST(track_water_and_edge_refusals) {
  Sim sim = flat(16, 1);
  // a water tile
  set_tile(sim, {6, 6}, 0, 0, 0, 0);
  CHECK(build(sim, 6, 6, Piece::WE, 6, 6).reason == Reason::OnWater);
  // a shore tile: the piece ending on the edge at 0 is refused, one keeping off it is fine
  // tile (7,6): W edge corners (7,6) and (7,7) are 0 -> W edge at 0
  CHECK(build(sim, 7, 6, Piece::WE, 7, 6).reason == Reason::WaterEdge);
  CHECK(build(sim, 7, 6, Piece::NE, 7, 6).ok);  // E and N edges are at 1
  // the map's outer ring
  Sim s2 = flat(16, 2);
  CHECK(build(s2, 0, 5, Piece::WE, 0, 5).reason == Reason::MapEdge);
  CHECK(build(s2, 15, 5, Piece::WE, 15, 5).reason == Reason::MapEdge);
  CHECK(build(s2, 20, 5, Piece::WE, 20, 5).reason == Reason::OutsideMap);
}

TEST(track_drag_straight_and_partial) {
  Sim sim = flat(32, 2);
  Outcome o = build(sim, 5, 10, Piece::WE, 14, 12);  // the end is projected onto the row
  CHECK(o.ok);
  CHECK_EQ(int(o.pieces_added.size()), 10);
  CHECK_EQ(o.price.track, 1000);
  CHECK(o.pieces_refused.empty());
  for (int x = 5; x <= 14; ++x) CHECK(has_piece(sim.tile({x, 10}).pieces, Piece::WE));
  // again: nothing to build
  o = build(sim, 5, 10, Piece::WE, 14, 10);
  CHECK(!o.ok && o.reason == Reason::NothingToBuild);
  // a line running into a lake stops before it; the rest is listed as not built
  set_tile(sim, {20, 20}, 0, 0, 0, 0);
  for (int x = 19; x <= 22; ++x) {
    set_point(sim, x, 19, 1);
    set_point(sim, x, 22, 1);
  }
  set_point(sim, 19, 20, 1);
  set_point(sim, 19, 21, 1);
  set_point(sim, 22, 20, 1);
  set_point(sim, 22, 21, 1);
  CHECK(one_level_rule(sim));
  o = build(sim, 14, 20, Piece::WE, 25, 20);
  CHECK(o.ok);
  CHECK(o.reason == Reason::WaterEdge);  // the first refused piece: (19,20) ends on the water's edge? no: its E edge
  CHECK(!o.pieces_refused.empty());
  CHECK(o.pieces_refused.front().reason != Reason::None);
  CHECK_EQ(int(o.pieces_added.size() + o.pieces_refused.size()), 12);
}

TEST(track_drag_diagonal_zigzag) {
  Sim sim = flat(32, 2);
  // SW-NE diagonal from (10,10) to (13,13): SE, NW alternate, 7 pieces
  Outcome o = build(sim, 10, 10, Piece::SE, 13, 13);
  CHECK(o.ok);
  CHECK_EQ(int(o.pieces_added.size()), 7);
  CHECK(has_piece(sim.tile({10, 10}).pieces, Piece::SE));
  CHECK(has_piece(sim.tile({11, 10}).pieces, Piece::NW));
  CHECK(has_piece(sim.tile({11, 11}).pieces, Piece::SE));
  CHECK(has_piece(sim.tile({13, 13}).pieces, Piece::SE));
  // backwards along the same diagonal starting with NW
  Sim s2 = flat(32, 2);
  o = build(s2, 13, 13, Piece::NW, 10, 10);
  CHECK(o.ok);
  CHECK_EQ(int(o.pieces_added.size()), 7);
  CHECK(has_piece(s2.tile({12, 13}).pieces, Piece::SE));
  // the other diagonal: NW-SE from (10,13) to (13,10) with SW and NE
  Sim s3 = flat(32, 2);
  o = build(s3, 13, 10, Piece::NE, 10, 13);
  CHECK(o.ok);
  CHECK_EQ(int(o.pieces_added.size()), 7);
  CHECK(has_piece(s3.tile({13, 11}).pieces, Piece::SW));
  // the drag piece helper
  CHECK(track_drag_piece({5, 5}, 128, 128, {9, 5}) == Piece::WE);
  CHECK(track_drag_piece({5, 5}, 128, 128, {5, 1}) == Piece::SN);
  CHECK(track_drag_piece({5, 5}, 200, 60, {9, 9}) == Piece::SE);
  CHECK(track_drag_piece({5, 5}, 60, 200, {9, 9}) == Piece::NW);
  CHECK(track_drag_piece({5, 5}, 30, 30, {5, 5}) == Piece::SW);
  CHECK(track_drag_piece({5, 5}, 128, 20, {5, 5}) == Piece::SN);
  CHECK(track_drag_piece({5, 5}, 20, 140, {5, 5}) == Piece::WE);
}

TEST(track_joins_and_90_setting) {
  Sim sim = flat(32, 2);
  // a straight and a corner piece: 45 degrees
  CHECK(build(sim, 10, 10, Piece::WE, 10, 10).ok);
  CHECK(build(sim, 11, 10, Piece::NW, 11, 10).ok);  // W -> N
  std::vector<detail::Seg> c;
  detail::continuations(sim.state(), {10, 10}, Edge::E, Dir8::E, c);
  CHECK_EQ(int(c.size()), 1);
  // a 90-degree pair: NW at (11,10) leaves N heading NE; at (11,11) the piece SW (S -> W) turns to NW... that is
  // 90 degrees from NE
  CHECK(build(sim, 11, 11, Piece::SW, 11, 11).ok);
  c.clear();
  detail::continuations(sim.state(), {11, 10}, Edge::N, Dir8::NE, c);
  CHECK_EQ(int(c.size()), 1);
  Settings st;
  st.allow_90 = false;
  CHECK(sim.exec(SetSettings{st}).ok);
  c.clear();
  detail::continuations(sim.state(), {11, 10}, Edge::N, Dir8::NE, c);
  CHECK_EQ(int(c.size()), 0);
  // the 45-degree one is unaffected
  c.clear();
  detail::continuations(sim.state(), {10, 10}, Edge::E, Dir8::E, c);
  CHECK_EQ(int(c.size()), 1);
  // pieces of the same tile sharing an edge do not lead into each other; a junction offers both
  CHECK(build(sim, 11, 10, Piece::WE, 11, 10).ok);
  c.clear();
  detail::continuations(sim.state(), {10, 10}, Edge::E, Dir8::E, c);
  CHECK_EQ(int(c.size()), 2);
}

TEST(track_trees_and_remove) {
  Sim sim = flat(32, 2);
  raw(sim).td({12, 10}).trees = 4;
  Outcome o = build(sim, 10, 10, Piece::WE, 14, 10);
  CHECK(o.ok);
  CHECK_EQ(o.price.trees, 80);
  CHECK_EQ(int(sim.tile({12, 10}).trees), 0);
  // remove part of it
  o = sim.exec(RemoveTrack{{11, 10}, Piece::WE, {12, 10}});
  CHECK(o.ok);
  CHECK_EQ(int(o.pieces_removed.size()), 2);
  CHECK(o.price.removal < 0);
  CHECK(!sim.tile({11, 10}).pieces);
  CHECK(sim.tile({10, 10}).pieces);
  o = sim.exec(RemoveTrack{{11, 10}, Piece::WE, {12, 10}});
  CHECK(!o.ok && o.reason == Reason::NothingToRemove);
  // undo brings it back exactly
  CHECK(sim.undo().ok);
  CHECK(has_piece(sim.tile({11, 10}).pieces, Piece::WE));
}

TEST(track_test_equals_exec) {
  Sim sim;
  sim.new_game(5, 64, 64);
  detail::Rng rng;
  rng.seed(5);
  for (int i = 0; i < 300; ++i) {
    Command cmd;
    const int k = int(rng.below(4));
    const TileXY a{int(rng.below(64)), int(rng.below(64))};
    const TileXY b{a.x + int(rng.below(9)) - 4, a.y + int(rng.below(9)) - 4};
    const Piece p = Piece(rng.below(6));
    if (k == 0) cmd = BuildTrack{a, p, b};
    else if (k == 1) cmd = RemoveTrack{a, p, b};
    else if (k == 2) cmd = Terraform{{{a.x, a.y}, {b.x, b.y}}, int8_t(rng.below(2) ? 1 : -1)};
    else cmd = BuildBridge{a, {a.x + int(rng.below(8)), a.y}};
    const Outcome t = sim.test(cmd);
    const uint64_t before = sim.state_hash();
    CHECK(sim.state_hash() == before);  // test changes nothing
    const Outcome e = sim.exec(cmd);
    CHECK_EQ(t.ok, e.ok);
    CHECK(t.reason == e.reason);
    CHECK_EQ(t.price.total(), e.price.total());
    CHECK_EQ(t.pieces_added.size(), e.pieces_added.size());
    CHECK_EQ(t.pieces_removed.size(), e.pieces_removed.size());
    CHECK_EQ(t.pieces_refused.size(), e.pieces_refused.size());
    CHECK_EQ(t.points_moved.size(), e.points_moved.size());
    CHECK_EQ(t.trees_cleared.size(), e.trees_cleared.size());
    CHECK_EQ(t.bridges_added.size(), e.bridges_added.size());
    if (!e.ok) CHECK(sim.state_hash() == before);
  }
}
