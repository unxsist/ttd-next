// Night 5, deterministic building (docs/mechanics/02 "Night 5"): a drag that starts at a track end (or ends on track) and
// turns more sharply than the kink rules allow at that joint still plans a legal line: it leads out of the end, then turns
// by kinks with the required spacing (or a curve), and joins. Found on the first-line smoke (tools/integration/v05/
// first_haul_v05.txt): out of Madderbridge east, then a quarter turn north: the second drag was refused (KinkTooClose)
// and the line had a gap ("the track does not connect").
#include "test_util.h"
#include "wb/tool.h"
#include <chrono>
#include <tuple>
using namespace wb;
namespace {
tool::Node wn(i32 x, i32 y) { return tool::Node{2 * x, 2 * y + 1}; } // the west edge's midpoint of tile (x, y)

World flat_world(const ContentPtr& content) {
    World w;
    w.init(content, 256, 256, 20, 7);
    w.tier = static_cast<u8>(content->find_tier("medium"));
    w.companies[0].active = true;
    w.companies[0].money = 1000000000;
    w.cal.year = 1900;
    return w;
}

// The game's track tool (WbBuild.cpp TrackOptions, a plain single-track drag).
tool::DragOptions game_options() {
    tool::DragOptions o;
    o.curve_radius_m = 0;
    o.curve_size = 0;
    o.player = true;
    o.bridge_roads = true;
    o.station_throat = true;
    return o;
}

// The game's plan of a drag (WbBuild.cpp PlanTrack): drag_join; refused, the same drag with kinks only.
struct GamePlan {
    Command c;
    Plan p;
    tool::Node reached;
};
GamePlan game_drag(World& w, tool::Node a, tool::Node b, const tool::DragOptions& o) {
    GamePlan g;
    g.reached = b;
    g.c = tool::drag_join(w.map, *w.content, a, b, o, &g.reached);
    g.p = w.plan(g.c);
    if (!g.p.ok()) {
        tool::DragOptions k = o;
        k.curve_radius_m = -1;
        k.curve_size = -1;
        tool::Node r = b;
        Command kc = tool::drag_track(w.map, *w.content, a, b, k, &r);
        Plan kp = w.plan(kc);
        if (kp.ok()) {
            g.c = std::move(kc);
            g.p = std::move(kp);
            g.reached = r;
        }
    }
    return g;
}

void print_plan(const char* what, const GamePlan& g, tool::Node b) {
    std::printf("  %s: ok %d, cost %lld, %zu items, reached %d,%d of %d,%d", what, g.p.ok() ? 1 : 0, static_cast<long long>(g.p.cost), g.p.items.size(), g.reached.hx, g.reached.hy, b.hx, b.hy);
    for (const PlanProblem& pr : g.p.problems) std::printf(" [%s at %d,%d]", err_text(pr.code), pr.x, pr.y);
    std::printf("\n");
}

// Track ends at node n (on either tile beside it).
bool track_at(const Map& map, tool::Node n) {
    const bool ns = (n.hx & 1) != 0; // a north or south edge
    const i32 ax = ns ? (n.hx - 1) / 2 : n.hx / 2 - 1, ay = ns ? n.hy / 2 - 1 : (n.hy - 1) / 2; // the tile south (west) of it
    const i32 bx = ns ? (n.hx - 1) / 2 : n.hx / 2, by = ns ? n.hy / 2 : (n.hy - 1) / 2;         // north (east)
    const Edge ea = ns ? kEdgeN : kEdgeE, eb = ns ? kEdgeS : kEdgeW; // (y runs north)
    const auto has = [&](i32 x, i32 y, Edge e) {
        if (!map.has_tile(x, y)) return false;
        const u8 axis = (e == kEdgeN || e == kEdgeS) ? kAxisNS : kAxisEW; // a tunnel or a bridge deck through that edge
        if (map.tile(x, y).tunnel == axis || map.tile(x, y).bridge == axis) return true;
        const u16 t = map.tile(x, y).track;
        for (u32 p = 0; p < kPieceCount; ++p)
            if ((t & piece_bit(static_cast<Piece>(p))) != 0 && (kPieceEndA[p] == e || kPieceEndB[p] == e)) return true;
        return false;
    };
    return has(ax, ay, ea) || has(bx, by, eb);
}
// A surface piece with an end at node n (0: none).
PieceRef piece_at(const Map& map, tool::Node n) {
    const bool ns = (n.hx & 1) != 0;
    const i32 ax = ns ? (n.hx - 1) / 2 : n.hx / 2 - 1, ay = ns ? n.hy / 2 - 1 : (n.hy - 1) / 2;
    const i32 bx = ns ? (n.hx - 1) / 2 : n.hx / 2, by = ns ? n.hy / 2 : (n.hy - 1) / 2;
    const Edge ea = ns ? kEdgeN : kEdgeE, eb = ns ? kEdgeS : kEdgeW;
    for (const auto& [x, y, e] : {std::tuple<i32, i32, Edge>{ax, ay, ea}, std::tuple<i32, i32, Edge>{bx, by, eb}}) {
        if (!map.has_tile(x, y)) continue;
        for (u32 p = 0; p < kPieceCount; ++p)
            if ((map.tile(x, y).track & piece_bit(static_cast<Piece>(p))) != 0 && (kPieceEndA[p] == e || kPieceEndB[p] == e))
                return make_ref(map.tile_index(x, y), kLayerSurface, static_cast<Piece>(p), 0);
    }
    return 0;
}

// Whether the track joins piece `a` to node `n` (one line, both ways round).
bool joined(const Map& map, PieceRef a, tool::Node n) {
    const PieceRef b = piece_at(map, n);
    return b != 0 && !tool::track_path(map, a, b).empty();
}

// A line east along row 120 to the west edge of tile 100, then (as the first-line smoke's first drag) two tiles on and one
// piece at 45 degrees north-east: its end is a single diagonal piece after a kink. Returns that end.
tool::Node line_with_a_stub(World& w) {
    const tool::DragOptions o = game_options();
    WB_MUST(w, tool::drag_track(w.map, *w.content, wn(40, 120), wn(100, 120), o));
    const tool::Node end{2 * 102 + 1, 2 * 121}; // the north edge of tile (102, 120)
    tool::Node r = end;
    const Command c = tool::drag_join(w.map, *w.content, wn(100, 120), end, o, &r);
    WB_EXPECT(w.plan(c).ok());
    WB_EXPECT(r.hx == end.hx && r.hy == end.hy);
    WB_MUST(w, c);
    return end;
}
} // namespace

// The track drags of the first-line smoke (first_haul_v05.txt) on Marlvale, each from where the last one was released,
// planned as the game's track tool plans them. The second turns square off the first drag's one-piece diagonal: refused
// before (KinkTooClose), so the line had a gap. Its last three legs are those of
// tools/building/night5/first_haul_n5_reroute.txt: since the maps were made again (17 Nov) a refinery stands on tiles
// 181..185, 124..128, in the old legs' way (they went round the flour mill), and the old leg ended on the main road along
// row 130, which needs a bridge it had no room for. Every drag builds, and it is one line from Madderbridge's platform to where Long Lingholt's begins.
WB_TEST(track5_join_first_line_drags_on_marlvale) {
    std::string text, err;
    WB_EXPECT(read_file(wbt::content_path("maps/marlvale.wbmap").c_str(), text));
    World w;
    WB_EXPECT(map_load_text(w, wbt::game_content(), text, &err));
    // Madderbridge's platform (the station drag 900,708 -> 948,708: tiles 112..118 on row 88, east-west).
    WB_MUST(w, tool::platform(w.map, 112, 88, kAxisEW, 7));
    for (u32 i = 0; i < w.industries.slot_count(); ++i)
        if (w.industries.alive_at(i) && w.industries.at(i).x >= 176 && w.industries.at(i).x <= 190 && w.industries.at(i).y >= 118 && w.industries.at(i).y <= 132)
            std::printf("  industry %s at %d,%d\n", w.content->industries[w.industries.at(i).type].id.c_str(), w.industries.at(i).x, w.industries.at(i).y);
    const i32 drags[][4] = {{952, 708, 972, 704},    {972, 704, 972, 664},     {972, 664, 1416, 652},   {1416, 652, 1420, 968},
                            {1420, 968, 1452, 1108}, {1452, 1108, 1528, 1140}, {1528, 1140, 1688, 1140}};
    const tool::DragOptions o = game_options();
    tool::Node last{};
    for (const auto& d : drags) {
        const tool::Node a = tool::nearest_node(d[0] * 1000, d[1] * 1000), b = tool::nearest_node(d[2] * 1000, d[3] * 1000);
        const GamePlan g = game_drag(w, a, b, o);
        char what[64];
        std::snprintf(what, sizeof what, "%d,%d -> %d,%d", d[0], d[1], d[2], d[3]);
        print_plan(what, g, b);
        WB_EXPECT(g.p.ok());
        if (!g.p.ok()) return;
        WB_MUST(w, g.c);
        WB_EXPECT(track_at(w.map, g.reached));
        last = g.reached;
    }
    const tool::Node lingholt = tool::nearest_node(1688000, 1140000);
    WB_EXPECT(last.hx == lingholt.hx && last.hy == lingholt.hy);
    const PieceRef platform_end = make_ref(w.map.tile_index(118, 88), kLayerSurface, kPieceEW, 0);
    WB_EXPECT(joined(w.map, platform_end, last));
    const PieceRef b = piece_at(w.map, last);
    std::printf("  Madderbridge to Long Lingholt: %zu pieces of track\n", b != 0 ? tool::track_path(w.map, platform_end, b).size() : std::size_t(0));
}

// Synthetic: a straight line ending at a node, then a drag from its end square to it (a quarter turn), left and right,
// short and long, both dogleg shapes. Each builds as one legal line from the end: no KinkTooClose, no gap.
WB_TEST(track5_join_quarter_turn_from_a_track_end) {
    const ContentPtr content = wbt::game_content();
    for (const int side : {-1, 1})
        for (const int len : {3, 5, 8, 20})
            for (const bool late : {false, true}) {
                World w = flat_world(content);
                tool::DragOptions o = game_options();
                WB_MUST(w, tool::drag_track(w.map, *content, wn(40, 120), wn(100, 120), o));
                const tool::Node a = wn(100, 120);
                // From the west edge of tile (100,120), `len` tiles north (side -1) or south (1), half a tile east: the
                // node on the north (south) edge of tile (100 + (len>>?)...): a square turn from the end.
                const tool::Node b{2 * 102 + 1, side < 0 ? 2 * (120 - len) : 2 * (120 + len + 1)};
                o.bend_late = late;
                const GamePlan g = game_drag(w, a, b, o);
                char what[64];
                std::snprintf(what, sizeof what, "%s %d tiles%s", side < 0 ? "north" : "south", len, late ? ", slant first" : "");
                print_plan(what, g, b);
                WB_EXPECT(g.p.ok());
                if (!g.p.ok()) continue;
                WB_MUST(w, g.c);
                WB_EXPECT(track_at(w.map, a));
                WB_EXPECT(track_at(w.map, g.reached));
            }
}

// From the end of a one-piece diagonal stub, a drag square to the line (a quarter turn north, and back round south):
// the old tool laid a 90 degree corner (two kinks a piece apart) and the plan refused it. Now the line leads on along the
// diagonal until the kinks are spaced, then turns, and joins the stub.
WB_TEST(track5_join_quarter_turn_off_a_diagonal_stub) {
    const ContentPtr content = wbt::game_content();
    for (const int len : {6, 12, 25, 100})
        for (const bool south : {false, true})
            for (const bool late : {false, true}) {
                World w = flat_world(content);
                const tool::Node a = line_with_a_stub(w);
                // North: square to the line, left of the stub. South-east: square to the stub's diagonal, to its right.
                const tool::Node b = south ? tool::Node{a.hx + 2 * len + 8, a.hy - 2 * len} : tool::Node{a.hx, a.hy + 2 * len};
                tool::DragOptions o = game_options();
                o.bend_late = late;
                const auto t0 = std::chrono::steady_clock::now();
                const GamePlan g = game_drag(w, a, b, o);
                const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
                std::printf("  (planned in %.1f ms)\n", ms);
                WB_EXPECT(ms < 400.0); // the game plans a drag while the pointer moves
                char what[64];
                std::snprintf(what, sizeof what, "%s %d tiles%s", south ? "south-east" : "north", len, late ? ", slant first" : "");
                print_plan(what, g, b);
                WB_EXPECT(g.p.ok());
                if (!g.p.ok()) continue;
                // Near the target: within three tiles (a free end the kink rules move).
                const i64 dx = g.reached.hx - b.hx, dy = g.reached.hy - b.hy;
                WB_EXPECT(dx * dx + dy * dy <= 36);
                WB_MUST(w, g.c);
                WB_EXPECT(joined(w.map, make_ref(w.map.tile_index(60, 120), kLayerSurface, kPieceEW, 0), g.reached));
            }
}

// A drag that ends on the end of a one-piece stub, arriving square to it (from due north) or along it: it leads in along
// the stub's diagonal. (From some places no legal line arrives at all, a one-piece jog the only way: refused, KinkTooClose.)
WB_TEST(track5_join_into_a_stub_end) {
    const ContentPtr content = wbt::game_content();
    for (const int len : {10, 20})
        for (const bool late : {false, true}) {
            World w = flat_world(content);
            const tool::Node end = line_with_a_stub(w);
            const tool::Node a{end.hx + 2 * len, end.hy + 2 * len + 6}; // north-east of it: three tiles south, then the diagonal in
            tool::DragOptions o = game_options();
            o.bend_late = late;
            const tool::Node from{end.hx, end.hy + 2 * len}; // due north of the end
            for (const tool::Node f : {from, a}) {
                World v = w;
                const GamePlan g = game_drag(v, f, end, o);
                char what[64];
                std::snprintf(what, sizeof what, "from %d,%d%s", f.hx - end.hx, f.hy - end.hy, late ? ", slant first" : "");
                print_plan(what, g, end);
                WB_EXPECT(g.p.ok());
                if (!g.p.ok()) continue;
                WB_EXPECT(g.reached.hx == end.hx && g.reached.hy == end.hy);
                WB_MUST(v, g.c);
                WB_EXPECT(joined(v.map, make_ref(v.map.tile_index(60, 120), kLayerSurface, kPieceEW, 0), f));
            }
        }
}

// A drag pressed a tile or two beside a line's free end, going on ahead of it, continues the line from that end.
WB_TEST(track5_join_a_drag_near_a_free_end_continues_it) {
    const ContentPtr content = wbt::game_content();
    World w = flat_world(content);
    const tool::DragOptions o = game_options();
    WB_MUST(w, tool::drag_track(w.map, *content, wn(40, 120), wn(100, 120), o));
    for (const tool::Node press : {tool::Node{2 * 101, 2 * 121 + 1}, tool::Node{2 * 101 + 1, 2 * 121}, tool::Node{2 * 102, 2 * 120 + 1}}) {
        World v = w;
        const tool::Node b = wn(140, 124);
        const GamePlan g = game_drag(v, press, b, o);
        print_plan("near the end", g, b);
        WB_EXPECT(g.p.ok());
        if (!g.p.ok()) continue;
        WB_MUST(v, g.c);
        WB_EXPECT(joined(v.map, make_ref(v.map.tile_index(60, 120), kLayerSurface, kPieceEW, 0), g.reached));
    }
    // Behind the end (the drag goes back west): not joined to it.
    World v = w;
    const GamePlan g = game_drag(v, tool::Node{2 * 101, 2 * 122 + 1}, wn(70, 126), o);
    print_plan("behind the end", g, wn(70, 126));
    if (g.p.ok()) {
        WB_MUST(v, g.c);
        WB_EXPECT(!joined(v.map, make_ref(v.map.tile_index(60, 120), kLayerSurface, kPieceEW, 0), g.reached));
    }
}
