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
