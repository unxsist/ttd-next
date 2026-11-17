// night 5 (roads tool): the lane through a roundabout (wb/present/road_pose.h road_roundabout_len_m, road_lane_at).
#include <cmath>

#include "test_util.h"
#include "wb/present/road_pose.h"
#include "wb/road.h"

using namespace wb;

namespace {
// An arterial crossroads at (20, 20) with straight arms two tiles long each way and its four corner tiles free.
void roundabout_map(Map& m) {
    m.reset(40, 40, 10);
    const u16 ns = make_road(kRoadArterial, 1 | 4, kSurfaceMarked), ew = make_road(kRoadArterial, 2 | 8, kSurfaceMarked);
    for (i32 k = 16; k <= 24; ++k) {
        m.tile(20, k).road = ns;
        m.tile(k, 20).road = ew;
    }
    m.tile(20, 20).road = make_road(kRoadArterial, 15, kSurfaceMarked);
}
RoadStep step_at(const Map& m, i32 x, i32 y, u8 entry, u8 exit) {
    RoadStep s;
    s.tile = m.tile_index(x, y);
    s.entry = entry;
    s.exit = exit;
    s.move = road_move_of(entry, exit);
    s.len = kMoveLenMm[s.move];
    return s;
}
} // namespace

WB_TEST(a_roundabout_lane_is_joined_up_and_runs_clockwise_round_the_island) {
    Map m;
    roundabout_map(m);
    WB_EXPECT(road_junction_kind(m, 20, 20) == RoadJunctionKind::Roundabout);
    const double lane = present::road_lane_offset_m(kSurfaceMarked, kRoadArterial, 2000);
    const double cx = 20 * 8 + 4.0, cy = 20 * 8 + 4.0;
    // Every way in (S, E, N, W) to every way out, turning round too: approach, ring, exit, each joined to the next.
    for (u8 in = 0; in < 4; ++in)
        for (u8 out = 0; out < 4; ++out) {
            const i32 ax = 20 + kEdgeDx[in], ay = 20 + kEdgeDy[in], bx = 20 + kEdgeDx[out], by = 20 + kEdgeDy[out];
            const RoadStep before = step_at(m, 20 + 2 * kEdgeDx[in], 20 + 2 * kEdgeDy[in], static_cast<u8>(in), static_cast<u8>((in + 2) & 3));
            const RoadStep a = step_at(m, ax, ay, in, static_cast<u8>((in + 2) & 3));
            const RoadStep r = step_at(m, 20, 20, in, out);
            const RoadStep b = step_at(m, bx, by, static_cast<u8>((out + 2) & 3), out);
            WB_EXPECT(present::road_roundabout_len_m(m, before, lane) < 0);   // two tiles out: an ordinary straight
            WB_EXPECT(present::road_roundabout_len_m(m, a, lane) > 4.0);
            WB_EXPECT(present::road_roundabout_len_m(m, r, lane) > 3.0);
            WB_EXPECT(present::road_roundabout_len_m(m, b, lane) > 4.0);
            // The simulation measures them as the ring is drawn (road_fill_step, integer millimetres): within 5 %.
            for (const RoadStep* st : {&a, &r, &b}) {
                RoadStep f = *st;
                road_fill_step(m, nullptr, f, nullptr, 1500);
                const double drawn = present::road_roundabout_len_m(m, *st, 1.5) * 1000.0;
                WB_EXPECT(std::abs(f.len - drawn) < drawn * 0.05);
            }
            const RoadStep chain[4] = {before, a, r, b};
            present::RoadLanePoint last;
            for (int k = 0; k < 4; ++k) {
                present::RoadLanePoint p0, p;
                present::road_lane_at(m, nullptr, chain[k], 0, lane, p0);
                if (k > 0) {
                    WB_EXPECT(std::hypot(p0.x - last.x, p0.y - last.y) < 0.05);            // no jump between steps
                    WB_EXPECT(p0.hx * last.hx + p0.hy * last.hy > 0.995);                  // no kink
                }
                // along the step: smooth, and round the ring at 7.5 m from the middle, clockwise
                present::RoadLanePoint prev = p0;
                for (int i = 1; i <= 40; ++i) {
                    present::road_lane_at(m, nullptr, chain[k], chain[k].len * i / 40.0, lane, p);
                    WB_EXPECT(std::hypot(p.x - prev.x, p.y - prev.y) < 1.6);
                    WB_EXPECT(p.hx * prev.hx + p.hy * prev.hy > 0.97);
                    if (k == 2) {
                        WB_EXPECT(std::abs(std::hypot(p.x - cx, p.y - cy) - 7.5) < 0.01);
                        const double rx = prev.x - cx, ry = prev.y - cy;
                        WB_EXPECT(rx * p.hy - ry * p.hx < 0);   // turning right about the middle: clockwise from above
                    }
                    WB_EXPECT(std::hypot(p.x - cx, p.y - cy) > 6.0);   // never on the island (4 m) or its edge
                    prev = p;
                }
                last = p;
            }
        }
}

// A step keeps its big curve by index (RoadStep::curve). Replacing a curve used to move every later one down, so a step
// planned before could name another road's curve and be drawn there (cars across a field).
// The lane is the curve's only while the curve's piece at cpos is on the step's own tile.
WB_TEST(a_step_naming_another_roads_curve_is_drawn_on_its_own_tile) {
    Map m;
    m.reset(96, 96, 10);
    TrackCurve curve;
    curve.layer = kRoadCurveLayer;
    curve.heading = 1;
    curve.turn = 1;
    curve.hx = 8 + 24 + 30;
    curve.hy = 21 + 30;
    curve.radius_mm = 60000;
    CurveInfo info;
    {
        Map full = m;
        for (i32 y = 0; y < full.height(); ++y)
            for (i32 x = 0; x < full.width(); ++x) full.tile(x, y).road = make_road(kRoadMain, 15, kSurfaceMarked);
        WB_EXPECT(road_curve_walk(full, curve, info));
    }
    for (const PieceRef r : info.pieces) {
        const u32 t = ref_tile(r);
        Tile& tile = m.tile(m.tile_x(t), m.tile_y(t));
        tile.road = make_road(kRoadMain, road_edges(tile.road) | (1 << kPieceEndA[ref_piece(r)]) | (1 << kPieceEndB[ref_piece(r)]), kSurfaceMarked);
    }
    m.road_curves.push_back(curve);
    m.rebuild_road_curves();
    WB_EXPECT(m.road_curve_info.size() == 1 && m.road_curve_info[0].ok);
    // A plain east-west road far from it, and a step on it that names the curve (as a stale index would).
    for (i32 x = 2; x <= 8; ++x) m.tile(x, 80).road = make_road(kRoadMain, 2 | 8, kSurfaceMarked);
    RoadStep s;
    WB_EXPECT(present::road_step_start(m, 5, 80, kPieceEW, 0, s));
    road_fill_step(m, nullptr, s, nullptr, 1500);
    s.curve = 1;
    s.cpos = 0;
    for (int i = 0; i <= 8; ++i) {
        present::RoadLanePoint p;
        present::road_lane_at(m, nullptr, s, s.len * i / 8.0, 1.5, p);
        WB_EXPECT(p.x >= 5 * 8.0 - 0.01 && p.x <= 6 * 8.0 + 0.01 && std::abs(p.y - (80 * 8 + 4.0)) < 2.0);
    }
    // A step on the curve itself keeps it.
    const PieceRef r0 = info.pieces[info.pieces.size() / 2];
    RoadStep c;
    c.tile = ref_tile(r0);
    c.entry = static_cast<u8>(ref_dir(r0) == 0 ? kPieceEndA[ref_piece(r0)] : kPieceEndB[ref_piece(r0)]);
    c.exit = static_cast<u8>(ref_dir(r0) == 0 ? kPieceEndB[ref_piece(r0)] : kPieceEndA[ref_piece(r0)]);
    c.move = road_move_of(c.entry, c.exit);
    road_fill_step(m, nullptr, c, nullptr, 1500);
    WB_EXPECT(c.curve == 1);
}
