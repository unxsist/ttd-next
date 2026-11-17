// Night 5: towns and trees keep off the track. A big curve's staircase follows its arc only roughly, so the arc
// and the trains on it pass over tiles that hold no piece of it (track.h: curve_cover); no town builds there, no
// forest stays there, and a game saved before this rule loses what stood there when it is loaded.
#include <algorithm>
#include <cmath>
#include <cstdlib>

#include "test_util.h"
#include "wb/api.h"
#include "wb/balance.h"
#include "wb/tool.h"
#include "wb/track.h"
#include "wb/present/track_geom.h"

using namespace wb;

namespace {

constexpr i32 kPlain = 4;

std::vector<u32> sorted_unique(std::vector<u32> v) {
    std::sort(v.begin(), v.end());
    v.erase(std::unique(v.begin(), v.end()), v.end());
    return v;
}

bool has(const std::vector<u32>& sorted, u32 v) { return std::binary_search(sorted.begin(), sorted.end(), v); }

// The tiles of a town building's footprint.
bool house_tiles(const World& w, u32 object, std::vector<u32>& out) {
    out.clear();
    const MapObject* o = w.map.objects.get(object);
    if (o == nullptr) return false;
    const ObjectType& ot = w.content->objects[o->type];
    const i32 fw = (o->rot & 1) != 0 ? ot.fp_h : ot.fp_w;
    const i32 fh = (o->rot & 1) != 0 ? ot.fp_w : ot.fp_h;
    if (fw <= 0 || fh <= 0) return false;
    const i32 x0 = (o->x_mm - fw * kHalfTileMm) / kTileMm;
    const i32 y0 = (o->y_mm - fh * kHalfTileMm) / kTileMm;
    for (i32 y = y0; y < y0 + fh; ++y)
        for (i32 x = x0; x < x0 + fw; ++x)
            if (w.map.has_tile(x, y)) out.push_back(w.map.tile_index(x, y));
    return true;
}

u32 town_houses(const World& w) {
    u32 n = 0;
    for (u32 s = 0; s < w.towns.slot_count(); ++s)
        if (w.towns.alive_at(s)) n += static_cast<u32>(w.towns.at(s).houses.size());
    return n;
}

} // namespace

// A wide bend through woods, with a town's cottage standing beside its staircase where the arc passes: the line
// drawn on screen lies on the curve's tiles, the cottage must be bought (or the curve is refused), and the forest
// under the line goes; an undo brings the forest back. A game from before the rule loses such a cottage on load.
WB_TEST(a_big_curve_keeps_its_line_clear_of_buildings_and_trees) {
    const ContentPtr content = wbt::game_content();
    World w;
    w.init(content, 160, 160, kPlain, 7);
    w.tier = static_cast<u8>(content->find_tier("medium"));
    w.companies[0].active = true;
    w.companies[0].money = 1000000000;
    w.companies[0].unlimited = true;
    WB_MUST(w, cmd::set_calendar_date(1990, 10));
    const int oak = content->find_object("tree_oak_a");
    WB_MUST(w, cmd::set_forest(2, 2, 157, 157, oak, 200));
    tool::DragOptions opt;
    opt.curve_radius_m = 0;
    const Command drag = tool::drag_track(w.map, *content, tool::Node{2 * 20 + 1, 2 * 10}, tool::Node{2 * 20 + 1 + 60, 2 * 10 + 200}, opt);
    const Plan ghost = w.plan(drag);
    WB_EXPECT(ghost.ok());
    WB_EXPECT_EQ(ghost.curves.size(), 1);
    if (ghost.curves.empty()) return;
    const TrackCurve cv = ghost.curves[0];
    CurveInfo info;
    WB_EXPECT(curve_walk(w.map, cv, info));
    std::vector<u32> cover;
    curve_cover(w.map, cv, info, cover);
    cover = sorted_unique(cover);
    std::vector<TrackItem> items;
    track_items_of(drag, items);
    std::vector<u32> pieces;
    for (const TrackItem& in : items) pieces.push_back(w.map.tile_index(in.x, in.y));
    pieces = sorted_unique(pieces);
    // The line the screen draws (and the trains follow) lies on the curve's tiles, all of it.
    std::vector<present::Vec2> line;
    WB_EXPECT(present::curve_line(w.map, cv, 0.5, line) && line.size() > 50);
    int off_cover = 0;
    for (const present::Vec2& p : line) {
        const i32 tx = static_cast<i32>(std::floor(p.x / 8.0));
        const i32 ty = static_cast<i32>(std::floor(p.y / 8.0));
        if (!w.map.has_tile(tx, ty) || !has(cover, w.map.tile_index(tx, ty))) ++off_cover;
    }
    WB_EXPECT_EQ(off_cover, 0);
    // ... and over tiles its staircase leaves empty: the tiles the towns built on before.
    std::vector<u32> bare;
    for (const u32 ti : cover)
        if (!has(pieces, ti)) bare.push_back(ti);
    std::printf("  a bend of %d m: %zu pieces' tiles, %zu tiles under its line, %zu of them with no piece\n", cv.radius_mm / 1000, pieces.size(), cover.size(), bare.size());
    WB_EXPECT(bare.size() >= 4);
    // Where it runs straight, it keeps only its own tiles: none beside its end piece on the straight side.
    {
        const PieceRef end = (ref_piece(info.pieces.front()) == kPieceNS || ref_piece(info.pieces.front()) == kPieceEW) ? info.pieces.front() : info.pieces.back();
        const u32 first = ref_tile(end);
        const i32 fx = w.map.tile_x(first);
        const i32 fy = w.map.tile_y(first);
        const bool ns = ref_piece(end) == kPieceNS;
        WB_EXPECT(ns || ref_piece(end) == kPieceEW);
        const i32 sx = ns ? 1 : 0;
        const i32 sy = ns ? 0 : 1;
        WB_EXPECT(has(cover, first) && !has(cover, w.map.tile_index(fx + sx, fy + sy)) && !has(cover, w.map.tile_index(fx - sx, fy - sy)));
    }
    if (bare.size() < 2) return;

    // A town nearby; one of its cottages stands on a tile under the arc that holds no piece.
    const u32 hut = bare[bare.size() / 2];
    const i32 hx = w.map.tile_x(hut);
    const i32 hy = w.map.tile_y(hut);
    i32 tx = -1;
    for (i32 d = 6; d <= 20 && tx < 0; ++d)
        for (const i32 sx : {hx + d, hx - d})
            if (tx < 0 && w.map.has_tile(sx, hy) && !has(cover, w.map.tile_index(sx, hy)) && !has(pieces, w.map.tile_index(sx, hy))) tx = sx;
    WB_EXPECT(tx >= 0);
    if (tx < 0) return;
    WB_MUST(w, cmd::create_town(tx, hy, "Curvebury"));
    const int cottage = content->find_object("house_cottage_a");
    WB_MUST(w, cmd::place_object(cottage, hx * kTileMm + kHalfTileMm, hy * kTileMm + kHalfTileMm, 0, 1));
    WB_EXPECT_EQ(town_houses(w), 1);
    w.companies[0].unlimited = false;
    // Without buying, the curve is refused there; buying, the cottage goes with the rest.
    const Plan refused = w.plan(drag);
    bool named = false;
    for (const PlanProblem& pr : refused.problems) named = named || (pr.code == Err::ObjectInTheWay && pr.x == hx && pr.y == hy);
    WB_EXPECT(!refused.ok() && named);
    Command buy = drag;
    buy.a[4] |= 1;
    const Plan bought = w.plan(buy);
    WB_EXPECT(bought.ok());
    const u64 before = w.hash();
    WB_MUST(w, buy);
    WB_EXPECT_EQ(town_houses(w), 0);
    WB_EXPECT_EQ(w.map.tile(hx, hy).flags & kTileBlocked, 0);
    WB_EXPECT_EQ(w.map.curves.size(), 1);
    WB_EXPECT(w.map.curve_cover_tiles == cover);
    // No forest under the line or on the track; the wood round it stands.
    int forest_left = 0;
    for (const u32 ti : cover) forest_left += w.map.tile_at(ti).forest_type != 0 ? 1 : 0;
    for (const u32 ti : pieces) forest_left += w.map.tile_at(ti).forest_type != 0 ? 1 : 0;
    WB_EXPECT_EQ(forest_left, 0);
    WB_EXPECT_EQ(w.map.tile(130, 130).forest_density, 200);
    // Undo: the forest and the cottage come back.
    WB_MUST(w, cmd::undo());
    WB_EXPECT(w.map.tile_at(bare[0]).forest_type != 0);
    WB_EXPECT_EQ(town_houses(w), 1);
    WB_EXPECT(w.map.curves.empty() && w.map.curve_cover_tiles.empty());
    WB_EXPECT(w.hash() == before);

    // A game from before the rule: the curve laid, then a cottage and forest under its line (as the towns and the
    // old track tool left them). Loaded, they are gone, the same on every load.
    WB_MUST(w, buy);
    w.companies[0].unlimited = true;
    const u32 other = bare[bare.size() / 2 + 1 < bare.size() ? bare.size() / 2 + 1 : 0];
    const i32 ox = w.map.tile_x(other);
    const i32 oy = w.map.tile_y(other);
    WB_MUST(w, cmd::place_object(cottage, ox * kTileMm + kHalfTileMm, oy * kTileMm + kHalfTileMm, 0, 2));
    WB_EXPECT_EQ(town_houses(w), 1);
    {
        Tile& t = w.map.tile(w.map.tile_x(bare[0]), w.map.tile_y(bare[0])); // (no command lays forest under a curve)
        t.forest_type = static_cast<u8>(oak + 1);
        t.forest_density = 150;
    }
    const u32 people = w.towns.at(0).population;
    std::vector<u8> old_save;
    w.save_snapshot(old_save);
    World loaded;
    std::string err;
    WB_EXPECT(loaded.load_snapshot(old_save.data(), old_save.size(), content, &err));
    WB_EXPECT_EQ(town_houses(loaded), 0);
    WB_EXPECT_EQ(loaded.towns.at(0).population + 5, people);
    WB_EXPECT_EQ(loaded.map.tile(ox, oy).flags & kTileBlocked, 0);
    WB_EXPECT_EQ(loaded.map.tile_at(bare[0]).forest_type, 0);
    World again;
    WB_EXPECT(again.load_snapshot(old_save.data(), old_save.size(), content, &err));
    WB_EXPECT(again.hash() == loaded.hash());
    // A game saved under the rule loads as it was.
    std::vector<u8> new_save;
    loaded.save_snapshot(new_save);
    World third;
    WB_EXPECT(third.load_snapshot(new_save.data(), new_save.size(), content, &err));
    WB_EXPECT(third.hash() == loaded.hash());
}

// A town grown forty years round a wide bend, with lanes running along both sides of the curve's line so that
// the tiles under the arc beside the staircase have a street in front of them (the land a town builds on first):
// never a building on a tile of the track or under the line, while it does build along the lanes beside it.
WB_TEST(a_town_grows_round_a_big_curve_never_over_it) {
    const ContentPtr content = wbt::game_content();
    World w;
    w.init(content, 160, 160, kPlain, 7);
    w.tier = static_cast<u8>(content->find_tier("medium"));
    w.companies[0].active = true;
    w.companies[0].money = 1000000000;
    w.companies[0].unlimited = true;
    WB_MUST(w, cmd::set_calendar_date(1950, 10));
    tool::DragOptions opt;
    opt.curve_radius_m = 0;
    WB_MUST(w, tool::drag_track(w.map, *content, tool::Node{2 * 20 + 1, 2 * 10}, tool::Node{2 * 20 + 1 + 60, 2 * 10 + 200}, opt));
    WB_EXPECT_EQ(w.map.curves.size(), 1);
    const std::vector<u32> cover = w.map.curve_cover_tiles;
    std::vector<u32> bare;
    for (const u32 ti : cover)
        if (w.map.tile_at(ti).track == 0) bare.push_back(ti);
    WB_EXPECT(bare.size() >= 4);
    if (bare.size() < 4) return;
    // Lanes on the tiles beside the bare ones, off the line: their fronts face the curve's tiles.
    int lanes = 0;
    for (const u32 ti : bare)
        for (int e = 0; e < 4; ++e) {
            const i32 nx = w.map.tile_x(ti) + kEdgeDx[e];
            const i32 ny = w.map.tile_y(ti) + kEdgeDy[e];
            if (!w.map.has_tile(nx, ny) || w.map.under_curve(w.map.tile_index(nx, ny)) || w.map.tile(nx, ny).track != 0) continue;
            Tile& t = w.map.tile(nx, ny);
            if (t.ground == static_cast<u8>(Ground::LaneDirt)) continue;
            t.ground = static_cast<u8>(Ground::LaneDirt);
            ++lanes;
        }
    // The town: its centre beside the middle of the arc, a few cottages to start it.
    const u32 mid = bare[bare.size() / 2];
    i32 cx = -1;
    const i32 cy = w.map.tile_y(mid);
    for (i32 d = 3; d <= 12 && cx < 0; ++d) {
        const i32 x = w.map.tile_x(mid) + d;
        if (w.map.has_tile(x, cy) && !w.map.under_curve(w.map.tile_index(x, cy)) && w.map.tile(x, cy).track == 0 && w.map.tile(x, cy).ground != static_cast<u8>(Ground::LaneDirt)) cx = x;
    }
    WB_EXPECT(cx >= 0);
    if (cx < 0) return;
    WB_MUST(w, cmd::create_town(cx, cy, "Bendham"));
    const int cottage = content->find_object("house_cottage_a");
    int placed = 0;
    for (i32 y = cy - 6; y <= cy + 6; y += 3)
        for (i32 x = cx + 4; x <= cx + 10; x += 3) {
            const Command c = cmd::place_object(cottage, x * kTileMm + kHalfTileMm, y * kTileMm + kHalfTileMm, 0, placed);
            if (w.map.has_tile(x, y) && !w.map.under_curve(w.map.tile_index(x, y)) && w.plan(c).ok() && w.execute(c).ok()) ++placed;
        }
    w.companies[0].unlimited = false;
    const u32 start = town_houses(w);
    advance_towns(w, 1990, 900);
    // Nothing the town built stands on the track or under the line.
    int on_track = 0;
    int under = 0;
    int beside = 0;
    std::vector<u32> tiles;
    for (u32 s = 0; s < w.towns.slot_count(); ++s) {
        if (!w.towns.alive_at(s)) continue;
        for (const House& h : w.towns.at(s).houses) {
            if (!house_tiles(w, h.object, tiles)) continue;
            bool close = false;
            for (const u32 ti : tiles) {
                const Tile& t = w.map.tile_at(ti);
                on_track += (t.track != 0 || t.station != 0 || t.depot != 0) ? 1 : 0;
                under += w.map.under_curve(ti) ? 1 : 0;
                for (int e = 0; e < 4 && !close; ++e) {
                    const i32 nx = w.map.tile_x(ti) + kEdgeDx[e];
                    const i32 ny = w.map.tile_y(ti) + kEdgeDy[e];
                    close = w.map.has_tile(nx, ny) && w.map.tile(nx, ny).ground == static_cast<u8>(Ground::LaneDirt);
                }
            }
            beside += close ? 1 : 0;
        }
    }
    std::printf("  %d lane tiles along the line; %u buildings to start, %u in %d; %d on a lane beside the curve, %d tiles under its line, %d on track\n", lanes, start, town_houses(w),
                w.cal.year, beside, under, on_track);
    WB_EXPECT_EQ(on_track, 0);
    WB_EXPECT_EQ(under, 0);
    WB_EXPECT(beside >= 3);
}
