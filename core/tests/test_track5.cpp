// Night 5, deterministic building (docs/mechanics/02 "Night 5: deterministic building"): the player's track drag. Curves
// in three sizes (and a guideway's free end running on until its curve fits), no kinks closer than a tile and no 90
// degree corners, a join that never runs along the track it joins, a second track beside a line, roads bridged unless a
// level crossing is asked for, a new piece held up only by a reserved piece it touches, and the stations along a line.
#include "test_util.h"
#include "wb/road.h"
#include "wb/tool.h"
using namespace wb;
namespace {
tool::Node wn(i32 x, i32 y) { return tool::Node{2 * x, 2 * y + 1}; } // the west edge's midpoint of tile (x, y)

World flat_world(const ContentPtr& content) {
    World w;
    w.init(content, 256, 256, 20, 7);
    w.tier = static_cast<u8>(content->find_tier("medium"));
    w.companies[0].active = true;
    w.companies[0].money = 1000000000;
    w.cal.year = 2035; // the guideway is on sale
    return w;
}

tool::DragOptions player() {
    tool::DragOptions o;
    o.curve_radius_m = 0;
    o.curve_size = 0;
    o.player = true;
    o.bridge_roads = true;
    return o;
}

bool has_problem(const Plan& p, Err e) {
    for (const PlanProblem& pr : p.problems)
        if (pr.code == e) return true;
    return false;
}

void print_problems(const char* what, const Plan& p) {
    std::printf("  %s: ok %d, %zu items", what, p.ok() ? 1 : 0, p.items.size());
    for (const PlanProblem& pr : p.problems) std::printf(" [%s at %d,%d n1 %d]", err_text(pr.code), pr.x, pr.y, pr.n1);
    std::printf("\n");
}
} // namespace

WB_TEST(track5_curves_come_in_three_sizes) {
    const ContentPtr content = wbt::game_content();
    for (const int size : {0, 1, 2, 3}) {
        World w = flat_world(content);
        tool::DragOptions o = player();
        o.curve_size = size;
        // East 60 tiles, then 60 pieces at 45 degrees: room for the widest (166 m of tangent each side).
        tool::Node end = wn(200, 200);
        const tool::Node from = wn(20, 140);
        const Command c = tool::drag_track(w.map, *content, from, tool::Node{from.hx + 120 + 60, from.hy - 60}, o, &end);
        std::vector<TrackCurve> cv;
        track_curves_of(c, cv);
        const Plan p = w.plan(c);
        print_problems(size == 0 ? "widest" : size == 1 ? "tight" : size == 2 ? "normal" : "wide", p);
        WB_EXPECT(p.ok());
        WB_EXPECT_EQ(cv.size(), 1u);
        if (!cv.empty()) WB_EXPECT_EQ(cv[0].radius_mm / 1000, size == 0 ? 400 : tool::curve_size_m(false, size));
    }
}

WB_TEST(track5_guideway_runs_on_until_its_curve_fits) {
    const ContentPtr content = wbt::game_content();
    World w = flat_world(content);
    tool::DragOptions o = player();
    o.rail = kRailMaglev;
    o.elevated = true;
    // 40 tiles east, then 6 tiles north-east: far too short a leg for a 400 m curve (166 m of tangent each side).
    const tool::Node from = wn(40, 120), to{2 * 80 + 6, 2 * 120 + 1 - 6};
    tool::Node end = to;
    const Command c = tool::drag_track(w.map, *content, from, to, o, &end);
    std::vector<TrackCurve> cv;
    track_curves_of(c, cv);
    const Plan p = w.plan(c);
    print_problems("guideway", p);
    std::printf("  asked for %d,%d, ended at %d,%d\n", to.hx, to.hy, end.hx, end.hy);
    WB_EXPECT(p.ok());
    WB_EXPECT_EQ(cv.size(), 1u);
    if (!cv.empty()) WB_EXPECT(cv[0].radius_mm >= 400000);
    WB_EXPECT(end.hx != to.hx || end.hy != to.hy); // it ran on
}

WB_TEST(track5_no_corners_of_two_kinks) {
    const ContentPtr content = wbt::game_content();
    for (const int diagonals : {1, 3, 5}) { // (odd: from a west edge, a run at 45 degrees ends on a north edge)
        World w = flat_world(content);
        tool::DragOptions o = player();
        o.curve_size = -1;
        o.curve_radius_m = -1; // kinks only
        WB_MUST(w, tool::drag_track(w.map, *content, wn(20, 100), wn(60, 100), o));
        // From the line's end: `diagonals` pieces at 45 degrees, then straight on at 90 degrees to the line.
        const tool::Node a = wn(60, 100);
        const tool::Node b{a.hx + diagonals, a.hy - diagonals - 2 * 20};
        tool::DragOptions o2 = o;
        o2.bend_late = true; // the slant first
        // The corner as drawn (drag_track lays the dogleg as it is): refused.
        const Command c = tool::drag_track(w.map, *content, a, b, o2);
        const Plan p = w.plan(c);
        print_problems(diagonals == 1 ? "one diagonal" : diagonals == 3 ? "three" : "five", p);
        WB_EXPECT(!c.ext.empty());
        WB_EXPECT_EQ(has_problem(p, Err::KinkTooClose), diagonals < 4);
        if (diagonals > 4) WB_EXPECT(p.ok());
        // The game's drag (drag_join, night 5 trackfix): out of the line's end it leads on until the kinks are spaced,
        // so it builds, and without the corner.
        const Plan pj = w.plan(tool::drag_join(w.map, *content, a, b, o2));
        print_problems("  joined", pj);
        WB_EXPECT(pj.ok());
        // The scripted builder (no player rules) still lays it.
        tool::DragOptions plain;
        plain.curve_radius_m = -1;
        plain.bend_late = true;
        if (diagonals < 4) WB_EXPECT(!has_problem(w.plan(tool::drag_join(w.map, *content, a, b, plain)), Err::KinkTooClose));
    }
}

WB_TEST(track5_a_drag_beside_a_line_never_runs_along_it) {
    const ContentPtr content = wbt::game_content();
    World w = flat_world(content);
    tool::DragOptions o = player();
    WB_MUST(w, tool::drag_track(w.map, *content, wn(20, 100), wn(90, 100), o));
    // Pressed and released half a tile beside the line (both ends within a tile of it).
    const tool::Node a = tool::nearest_node(30 * kTileMm + 4000, 101 * kTileMm + 2000), b = tool::nearest_node(70 * kTileMm + 4000, 101 * kTileMm + 2000);
    const Command c = tool::drag_join(w.map, *content, a, b, o);
    std::vector<TrackItem> items;
    track_items_of(c, items);
    int along = 0;
    for (const TrackItem& it : items) along += (w.map.tile(it.x, it.y).track & piece_bit(static_cast<Piece>(it.piece))) != 0 ? 1 : 0;
    std::printf("  %zu items, %d on the line's own pieces\n", items.size(), along);
    WB_EXPECT_EQ(along, 0);
}

WB_TEST(track5_a_second_track_beside_a_line) {
    const ContentPtr content = wbt::game_content();
    for (const int shape : {0, 1}) { // 0 straight, 1 with a big curve
        World w = flat_world(content);
        tool::DragOptions o = player();
        const tool::Node to = shape == 0 ? wn(120, 100) : tool::Node{2 * 160, 2 * 100 + 1 - 140};
        tool::Node end = to;
        WB_MUST(w, tool::drag_track(w.map, *content, wn(20, 100), to, o, &end));
        const PieceRef a = make_ref(w.map.tile_index(25, 100), kLayerSurface, kPieceEW, 0);
        // The other end: the line's last piece.
        std::vector<TrackItem> items;
        PieceRef b = 0;
        for (i32 y = 0; y < 256 && b == 0; ++y)
            for (i32 x = 150; x < 256 && b == 0; ++x)
                if (w.map.tile(x, y).track != 0 && shape == 1) {
                    for (int pc = 0; pc < kPieceCount; ++pc)
                        if ((w.map.tile(x, y).track & (1u << pc)) != 0) b = make_ref(w.map.tile_index(x, y), kLayerSurface, static_cast<Piece>(pc), 0);
                }
        if (shape == 0) b = make_ref(w.map.tile_index(110, 100), kLayerSurface, kPieceEW, 0);
        for (const bool left : {true, false}) {
            std::string why;
            const Command c = tool::parallel_track(w.map, *content, a, b, left, o, &why);
            std::vector<TrackCurve> cv;
            track_curves_of(c, cv);
            const Plan p = w.plan(c);
            std::printf("  shape %d %s: %s, %zu curves\n", shape, left ? "left" : "right", why.c_str(), cv.size());
            print_problems("second track", p);
            if (shape == 0) {
                WB_EXPECT(p.ok());
                if (left && p.ok()) WB_MUST(w, c);
            } else WB_EXPECT(c.ext.empty() && !why.empty()); // a big curve keeps its tiles: refused, saying why
            WB_EXPECT_EQ(cv.size(), 0u);
        }
    }
}

WB_TEST(track5_roads_are_bridged_unless_a_crossing_is_asked_for) {
    const ContentPtr content = wbt::game_content();
    World w = flat_world(content);
    std::vector<RoadItem> road;
    for (i32 y = 60; y <= 140; ++y) road.push_back(RoadItem{120, y, static_cast<u8>((1u << kEdgeN) | (1u << kEdgeS)), false});
    WB_MUST(w, cmd::build_road(road, kRoadMain));
    tool::DragOptions o = player();
    // Room either side: a bridge.
    const Command c = tool::drag_track(w.map, *content, wn(60, 100), wn(180, 100), o);
    std::vector<TrackItem> items;
    track_items_of(c, items);
    int deck = 0;
    for (const TrackItem& it : items) deck += it.layer == kLayerBridge ? 1 : 0;
    const Plan p = w.plan(c);
    print_problems("long drag over the road", p);
    WB_EXPECT(p.ok());
    WB_EXPECT(deck > 0);
    // No room: refused with the reason, and builds as a level crossing when asked.
    const Command s = tool::drag_track(w.map, *content, wn(116, 100), wn(124, 100), o);
    const Plan ps = w.plan(s);
    print_problems("short drag over the road", ps);
    WB_EXPECT(has_problem(ps, Err::RoadNeedsBridge));
    tool::DragOptions lx = o;
    lx.level_crossing = true;
    const Plan pl = w.plan(tool::drag_track(w.map, *content, wn(116, 100), wn(124, 100), lx));
    print_problems("level crossing asked for", pl);
    WB_EXPECT(pl.ok());
}

WB_TEST(track5_stations_along_a_line) {
    const ContentPtr content = wbt::game_content();
    World w = flat_world(content);
    const u32 st = WB_MUST(w, tool::platform(w.map, 12, 100, kAxisEW, 4)).id;
    WB_MUST(w, tool::drag_track(w.map, *content, wn(16, 100), wn(60, 100), player()));
    const std::vector<u32> slots = tool::stations_along(w.map, 50, 100);
    std::printf("  %zu stations along (station id %u)\n", slots.size(), st);
    WB_EXPECT_EQ(slots.size(), 1u);
    if (!slots.empty()) WB_EXPECT_EQ(w.stations.id_at(slots[0]), st);
    WB_EXPECT(tool::stations_along(w.map, 200, 200).empty());
}

WB_TEST(track5_a_reserved_diagonal_does_not_hold_up_its_parallel) {
    //: the second track's diagonal shares each tile with the line's; a train that has reserved the line holds
    // nothing the parallel diagonal touches. A piece that joins the reserved one (points) is still held up.
    const ContentPtr content = wbt::game_content();
    World w = flat_world(content);
    tool::DragOptions o = player();
    WB_MUST(w, tool::drag_track(w.map, *content, wn(20, 100), tool::Node{2 * 20 + 40, 2 * 100 + 1 - 40}, o)); // 40 pieces at 45 degrees
    std::vector<TrackItem> line;
    for (i32 y = 60; y <= 101; ++y)
        for (i32 x = 20; x <= 61; ++x)
            for (int pc = 0; pc < kPieceCount; ++pc)
                if ((w.map.tile(x, y).track & (1u << pc)) != 0) {
                    WB_EXPECT(w.res.try_reserve(make_ref(w.map.tile_index(x, y), kLayerSurface, static_cast<Piece>(pc), 0), 0));
                    TrackItem it;
                    it.x = x;
                    it.y = y;
                    it.piece = static_cast<u8>(pc);
                    line.push_back(it);
                }
    WB_EXPECT(line.size() >= 30u);
    const TrackItem& mid = line[line.size() / 2];
    const PieceRef a = make_ref(w.map.tile_index(line[4].x, line[4].y), kLayerSurface, static_cast<Piece>(line[4].piece), 0);
    const PieceRef b = make_ref(w.map.tile_index(line[line.size() - 5].x, line[line.size() - 5].y), kLayerSurface, static_cast<Piece>(line[line.size() - 5].piece), 0);
    std::string why;
    const Command twin = tool::parallel_track(w.map, *content, a, b, true, o, &why);
    const Plan p = w.plan(twin);
    print_problems("second track beside a reserved line", p);
    WB_EXPECT(p.ok());
    // Points on the reserved line: held up.
    Piece other = kPieceNS;
    for (int pc = 0; pc < kPieceCount; ++pc)
        if (pc != mid.piece && pieces_conflict(static_cast<Piece>(mid.piece), static_cast<Piece>(pc))) other = static_cast<Piece>(pc);
    TrackItem pt = mid;
    pt.piece = static_cast<u8>(other);
    pt.formation = w.map.tile(mid.x, mid.y).formation;
    pt.level = static_cast<i8>(w.map.tile(mid.x, mid.y).formation_level);
    const Plan pp = w.plan(cmd::lay_track({pt}));
    print_problems("points on the reserved line", pp);
    WB_EXPECT(has_problem(pp, Err::TrainInTheWay));
}

WB_TEST(track5_a_curve_keeps_clear_of_the_kink_it_joins) {
    //: a drag that turns and ends on a line which turns away at its end: its curve stops short of the kink
    // (it ended on it: "a curve is in the way").
    const ContentPtr content = wbt::game_content();
    World w = flat_world(content);
    tool::DragOptions o = player();
    o.curve_size = -1;
    o.curve_radius_m = -1;
    // The line: from the west edge of tile (100, 100), 30 pieces at 45 degrees.
    const tool::Node end = wn(100, 100);
    WB_MUST(w, tool::drag_track(w.map, *content, end, tool::Node{end.hx + 30, end.hy - 30}, o));
    // The new drag arrives there heading east (so the line turns away at the join) after its own turn: 30 pieces at 45
    // degrees the other way, then 11 tiles straight; room for a curve of about 200 m, which would end on the kink.
    const tool::Node start{end.hx - 22 - 30, end.hy - 30};
    tool::DragOptions n = player();
    n.bend_late = true; // the slant first, then straight on to the join
    const Command c = tool::drag_join(w.map, *content, start, end, n);
    std::vector<TrackCurve> cv;
    track_curves_of(c, cv);
    const Plan p = w.plan(c);
    print_problems("a curve ending on a straight join", p);
    WB_EXPECT(p.ok());
    WB_EXPECT_EQ(cv.size(), 1u);
}

WB_TEST(track5_a_station_throat_is_not_a_corner) {
    // The kink rule must not refuse a ladder: points where the line goes on straight are not kinks of a line.
    const ContentPtr content = wbt::game_content();
    World w = flat_world(content);
    for (const i32 row : {99, 100, 101}) WB_MUST(w, tool::platform(w.map, 60, row, kAxisEW, 8));
    tool::DragOptions o = player();
    o.station_throat = true;
    const Command c = tool::drag_join(w.map, *content, wn(30, 100), wn(60, 100), o);
    const Plan p = w.plan(c);
    print_problems("throat with the player's rules", p);
    WB_EXPECT(p.ok());
    WB_EXPECT(!has_problem(p, Err::KinkTooClose));
}

WB_TEST(track5_a_second_track_stops_short_of_a_bend) {
    //: a drag along a line that ends where the line bends: the second track on the inside of the bend would run
    // over the line; it ends a few pieces sooner instead (and on the outside it simply follows).
    const ContentPtr content = wbt::game_content();
    World w = flat_world(content);
    tool::DragOptions o = player();
    o.curve_size = -1;
    o.curve_radius_m = -1; // a kink
    WB_MUST(w, tool::drag_track(w.map, *content, wn(20, 100), tool::Node{2 * 60 + 30, 2 * 100 + 1 - 30}, o));
    const PieceRef a = make_ref(w.map.tile_index(25, 100), kLayerSurface, kPieceEW, 0);
    PieceRef b = 0;
    for (int pc = 0; pc < kPieceCount; ++pc)
        if ((w.map.tile(60, 100).track & (1u << pc)) != 0) b = make_ref(w.map.tile_index(60, 100), kLayerSurface, static_cast<Piece>(pc), 0);
    WB_EXPECT(b != 0);
    for (const bool left : {true, false}) {
        std::string why;
        const Command c = tool::parallel_track(w.map, *content, a, b, left, o, &why);
        const Plan p = w.plan(c);
        std::printf("  %s: %s\n", left ? "left" : "right", why.c_str());
        print_problems("second track up to a bend", p);
        WB_EXPECT(p.ok());
        WB_EXPECT(p.items.size() >= 30u);
    }
}
