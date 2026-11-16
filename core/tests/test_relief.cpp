// Building over relief (docs/mechanics/19-building-over-relief.md): the drag always comes back
// with a line, chooses earthworks and structures itself, names them, and says plainly what it
// cannot do.
#include <algorithm>
#include <map>

#include "test_util.h"
#include "wb/balance.h"
#include "wb/plan.h"
#include "wb/present/track_geom.h"
#include "wb/present/why.h"
#include "wb/tool.h"

using namespace wb;

namespace {

constexpr i32 kBase = 20;

// A plain at kBase, 128 x 64 tiles, a company with money enough.
void plain(World& w, const ContentPtr& content) {
    w.init(content, 128, 64, kBase, 7);
    w.tier = static_cast<u8>(content->find_tier("medium"));
    w.companies[0].active = true;
    w.companies[0].name = "Test Railway";
    w.companies[0].money = 10000000;
}

// Sets every corner of columns x0..x1 (all rows) to h.
void column(World& w, i32 x0, i32 x1, i32 h) {
    for (i32 y = 0; y <= w.map.height(); ++y)
        for (i32 x = x0; x <= x1; ++x) w.map.set_corner(x, y, h);
}

// A ridge or valley running north-south: rises (or falls) 4 m a tile from kBase to `top` and back.
void ridge(World& w, i32 x_mid, i32 top, i32 flat_half) {
    const i32 rise = abs_of(top - kBase);
    const i32 ramp = (rise + 3) / 4;
    for (i32 d = 0; d <= ramp; ++d) {
        const i32 h = top + (top > kBase ? -1 : 1) * min_of(rise, 4 * d);
        column(w, x_mid - flat_half - d, x_mid - flat_half - d, h);
        column(w, x_mid + flat_half + d, x_mid + flat_half + d, h);
    }
    column(w, x_mid - flat_half, x_mid + flat_half, top);
}

tool::Node west_node(i32 x, i32 y) { return tool::Node{2 * x, 2 * y + 1}; }
tool::Node south_node(i32 x, i32 y) { return tool::Node{2 * x + 1, 2 * y}; }

bool has_part(const Plan& p, PartKind k) {
    return std::any_of(p.parts.begin(), p.parts.end(), [&](const PlanPart& q) { return q.kind == k; });
}

void show(const Plan& p) {
    for (const PlanProblem& pr : p.problems) std::printf("    problem %s at %d,%d n1 %d n2 %d\n", err_text(pr.code), pr.x, pr.y, pr.n1, pr.n2);
}

// The parts cover the items in order, without gaps; the profile has a point per node and runs on.
void parts_cover(const Plan& p) {
    WB_EXPECT(!p.parts.empty());
    WB_EXPECT_EQ(p.profile.size(), p.items.size() + 1);
    i32 next = 0;
    i64 cost = 0;
    for (const PlanPart& q : p.parts) {
        WB_EXPECT_EQ(q.first_item, next);
        WB_EXPECT(q.last_item >= q.first_item);
        WB_EXPECT_EQ(q.tiles, q.last_item - q.first_item + 1);
        next = q.last_item + 1;
        cost += q.cost;
    }
    WB_EXPECT_EQ(next, static_cast<i32>(p.items.size()));
    WB_EXPECT_EQ(cost, p.cost_track + p.cost_earth + p.cost_bridge + p.cost_tunnel);
    for (std::size_t k = 1; k < p.profile.size(); ++k) WB_EXPECT(p.profile[k].dist_mm > p.profile[k - 1].dist_mm);
}

} // namespace

WB_TEST(relief_a_ridge_too_high_to_cut_is_tunnelled) {
    const ContentPtr content = wbt::game_content();
    World w;
    plain(w, content);
    ridge(w, 64, kBase + 30, 4);
    WB_EXPECT(w.map.heights_valid());
    const Command c = tool::drag_track(w.map, *content, west_node(30, 30), west_node(100, 30), tool::DragOptions{});
    const Plan p = w.plan(c);
    show(p);
    WB_EXPECT(p.ok());
    WB_EXPECT(has_part(p, PartKind::Tunnel));
    WB_EXPECT(p.cost_tunnel > 0);
    parts_cover(p);
    for (const PlanPart& q : p.parts)
        if (q.kind == PartKind::Tunnel) {
            WB_EXPECT(q.extent_m >= balance::kCutMax);
            WB_EXPECT(q.why == Err::GroundTooHigh);
        }
    WB_EXPECT(w.execute(c).ok());
}

WB_TEST(relief_a_valley_too_deep_to_bank_is_bridged) {
    const ContentPtr content = wbt::game_content();
    World w;
    plain(w, content);
    ridge(w, 64, kBase - 18, 5);
    const Command c = tool::drag_track(w.map, *content, west_node(30, 30), west_node(100, 30), tool::DragOptions{});
    const Plan p = w.plan(c);
    show(p);
    WB_EXPECT(p.ok());
    WB_EXPECT(has_part(p, PartKind::Bridge));
    parts_cover(p);
    for (const PlanPart& q : p.parts)
        if (q.kind == PartKind::Bridge) {
            WB_EXPECT(q.extent_m > balance::kFillMax);
            WB_EXPECT(q.why == Err::GroundTooLow);
        }
    // The profile shows the land falling away under the line.
    i32 lowest = 1 << 30;
    for (const ProfilePoint& pt : p.profile) lowest = min_of(lowest, pt.ground_mm);
    WB_EXPECT(lowest <= (kBase - 18) * kLevelMm);
    WB_EXPECT(w.execute(c).ok());
}

WB_TEST(relief_a_shallow_dip_is_an_embankment_up_to_six_metres) {
    const ContentPtr content = wbt::game_content();
    World w;
    plain(w, content);
    ridge(w, 64, kBase - 5, 6);
    tool::DragOptions opt;
    opt.profile = tool::Profile::StayLevel;
    const Plan p = w.plan(tool::drag_track(w.map, *content, west_node(40, 30), west_node(90, 30), opt));
    show(p);
    WB_EXPECT(p.ok());
    WB_EXPECT(has_part(p, PartKind::Embankment));
    WB_EXPECT(!has_part(p, PartKind::Bridge));
    for (const PlanPart& q : p.parts)
        if (q.kind == PartKind::Embankment) WB_EXPECT_EQ(q.extent_m, 5);
}

WB_TEST(relief_level_land_costs_only_its_pieces) {
    const ContentPtr content = wbt::game_content();
    World w;
    plain(w, content);
    // Half a metre of noise is not earthworks: a corner a metre up under a level line costs the
    // half metre beyond the free half.
    const Plan p = w.plan(tool::drag_track(w.map, *content, west_node(10, 10), west_node(30, 10), tool::DragOptions{}));
    WB_EXPECT(p.ok());
    WB_EXPECT_EQ(p.cost_earth, 0);
    WB_EXPECT_EQ(p.parts.size(), 1);
    WB_EXPECT(p.parts[0].kind == PartKind::Ground);
    WB_EXPECT_EQ(p.parts[0].length_m, 160);
}

WB_TEST(relief_a_road_that_cannot_be_crossed_on_the_level_is_bridged) {
    const ContentPtr content = wbt::game_content();
    World w;
    plain(w, content);
    // A dip with a road along its floor, running east-west under an east-west line: no crossing
    // is possible (the road is not at right angles), so the line bridges it with 6 m of headroom.
    ridge(w, 64, kBase - 8, 2);
    for (i32 x = 50; x <= 78; ++x) w.map.tile(x, 30).road = make_road(kRoadStreet, (1 << kEdgeE) | (1 << kEdgeW), 1);
    const Plan p = w.plan(tool::drag_track(w.map, *content, west_node(30, 30), west_node(100, 30), tool::DragOptions{}));
    show(p);
    WB_EXPECT(p.ok());
    bool over_road = false;
    for (const PlanItem& it : p.items)
        if (w.map.tile(it.x, it.y).road != 0) {
            WB_EXPECT(it.layer == kLayerBridge);
            WB_EXPECT(it.level - w.map.tile_high(it.x, it.y) >= balance::kUnderRoad);
            over_road = true;
        }
    WB_EXPECT(over_road);
    // A deck lower over a road is refused, also when it does not come from the tool.
    TrackItem low;
    low.x = 64;
    low.y = 30;
    low.layer = kLayerBridge;
    low.piece = kPieceEW;
    low.level = static_cast<i8>(kBase - 8 + 4);
    const Plan q = w.plan(cmd::lay_track({low}));
    WB_EXPECT(q.first_error() == Err::NoClearance);
    WB_EXPECT(!q.problems.empty() && q.problems[0].n2 == balance::kUnderRoad);
}

WB_TEST(relief_houses_on_a_hill_are_not_tunnelled_under_unless_asked) {
    const ContentPtr content = wbt::game_content();
    World w;
    plain(w, content);
    ridge(w, 64, kBase + 20, 6);
    for (i32 x = 62; x <= 66; ++x) w.map.tile(x, 30).flags |= kTileBlocked;
    // Houses on the hill: the drag says they are in the way (a tunnel under a village is the player's call).
    const Plan p = w.plan(tool::drag_track(w.map, *content, west_node(30, 30), west_node(100, 30), tool::DragOptions{}));
    WB_EXPECT(p.first_error() == Err::ObjectInTheWay);
    for (const PlanItem& it : p.items)
        if ((w.map.tile(it.x, it.y).flags & kTileBlocked) != 0) WB_EXPECT(it.layer != kLayerTunnel);
    // Asked for, it is built: under them with 7 m of cover.
    tool::DragOptions t;
    t.force.push_back({58, 30, 70, 30, tool::Force::Tunnel});
    const Plan q = w.plan(tool::drag_track(w.map, *content, west_node(30, 30), west_node(100, 30), t));
    show(q);
    WB_EXPECT(q.ok());
    for (const PlanItem& it : q.items)
        if ((w.map.tile(it.x, it.y).flags & kTileBlocked) != 0) {
            WB_EXPECT(it.layer == kLayerTunnel);
            WB_EXPECT(w.map.tile_low(it.x, it.y) - it.level >= balance::kBoreHeadroom);
        }
    // On the plain there is no room for a tunnel under them: the plan says a building is in the way.
    for (i32 x = 20; x <= 22; ++x) w.map.tile(x, 10).flags |= kTileBlocked;
    const Plan r = w.plan(tool::drag_track(w.map, *content, west_node(10, 10), west_node(30, 10), tool::DragOptions{}));
    WB_EXPECT(!r.items.empty());
    WB_EXPECT(r.first_error() == Err::ObjectInTheWay);
}

WB_TEST(relief_a_diagonal_bends_to_cross_a_river_on_a_straight) {
    const ContentPtr content = wbt::game_content();
    World w;
    plain(w, content);
    // A river 3 tiles wide running north-south, its bed 2 m below the plain's water level.
    column(w, 61, 64, kBase - 3);
    WB_EXPECT(w.map.heights_valid());
    WB_MUST(w, cmd::set_water(60, 0, 64, 63, kBase - 1));
    const tool::Node a = south_node(40, 10);
    const tool::Node b = south_node(84, 54);
    tool::Node reached;
    const Command c = tool::drag_track(w.map, *content, a, b, tool::DragOptions{}, &reached);
    const Plan p = w.plan(c);
    show(p);
    WB_EXPECT(reached.hx == b.hx && reached.hy == b.hy);
    WB_EXPECT(p.ok());
    WB_EXPECT(has_part(p, PartKind::Bridge));
    for (const PlanPart& q : p.parts)
        if (q.kind == PartKind::Bridge) WB_EXPECT(q.why == Err::WaterInTheWay);
    WB_EXPECT(w.execute(c).ok());
}

WB_TEST(relief_ends_too_far_apart_still_give_a_line_and_say_why) {
    const ContentPtr content = wbt::game_content();
    World w;
    plain(w, content);
    tool::DragOptions opt;
    opt.start_level = kBase;
    opt.end_level = kBase + 30;
    const Command c = tool::drag_track(w.map, *content, west_node(10, 10), west_node(20, 10), opt);
    std::vector<TrackItem> items;
    track_items_of(c, items);
    WB_EXPECT_EQ(items.size(), 10);
    const Plan p = w.plan(c);
    WB_EXPECT(p.first_error() == Err::ClimbTooSteep);
    WB_EXPECT(!p.problems.empty() && p.problems[0].n1 == 30 && p.problems[0].n2 == 10);
    // Reachable: no complaint.
    opt.end_level = kBase + 5;
    const Plan q = w.plan(tool::drag_track(w.map, *content, west_node(10, 10), west_node(20, 10), opt));
    show(q);
    WB_EXPECT(q.ok());
    WB_EXPECT_EQ(q.profile.back().track_mm, (kBase + 5) * kLevelMm);
}

WB_TEST(relief_a_gentler_gradient_spaces_the_climbs) {
    const ContentPtr content = wbt::game_content();
    World w;
    plain(w, content);
    tool::DragOptions opt;
    opt.grade_tiles = 3;
    opt.start_level = kBase;
    opt.end_level = kBase + 4;
    const Plan p = w.plan(tool::drag_track(w.map, *content, west_node(10, 10), west_node(30, 10), opt));
    show(p);
    WB_EXPECT(p.ok());
    i32 last = -100;
    i32 climbs = 0;
    for (std::size_t i = 0; i < p.items.size(); ++i) {
        if (p.items[i].formation == kFormFlat) continue;
        ++climbs;
        WB_EXPECT(static_cast<i32>(i) - last >= 3);
        last = static_cast<i32>(i);
    }
    WB_EXPECT_EQ(climbs, 4);
    // At 1 in 8 the same climb is free to bunch up; at 1 in 24 a climb of 8 m over 20 tiles is too steep.
    opt.end_level = kBase + 8;
    const Plan q = w.plan(tool::drag_track(w.map, *content, west_node(10, 10), west_node(30, 10), opt));
    WB_EXPECT(q.first_error() == Err::ClimbTooSteep);
}

WB_TEST(relief_a_forced_stretch_is_built_that_way_or_says_why) {
    const ContentPtr content = wbt::game_content();
    World w;
    plain(w, content);
    ridge(w, 64, kBase - 4, 4); // a dip a bank would fill
    tool::DragOptions opt;
    opt.profile = tool::Profile::StayLevel;
    opt.force.push_back({60, 30, 67, 30, tool::Force::Bridge});
    const Plan p = w.plan(tool::drag_track(w.map, *content, west_node(40, 30), west_node(90, 30), opt));
    show(p);
    WB_EXPECT(p.ok());
    for (const PlanItem& it : p.items)
        if (it.x >= 60 && it.x <= 67) WB_EXPECT(it.layer == kLayerBridge);
    // Forcing a tunnel through a plain: the line goes down into a cutting and under 3 m of cover.
    tool::DragOptions t;
    t.force.push_back({15, 10, 18, 10, tool::Force::Tunnel});
    const Plan q = w.plan(tool::drag_track(w.map, *content, west_node(10, 10), west_node(30, 10), t));
    show(q);
    WB_EXPECT(q.ok());
    for (const PlanItem& it : q.items)
        if (it.x >= 15 && it.x <= 18) WB_EXPECT(it.layer == kLayerTunnel && kBase - it.level >= balance::kBoreCoverMin);
    // Forcing one under a road there: 7 m of cover, out of reach in 5 tiles, so each says why.
    for (i32 x = 15; x <= 18; ++x) w.map.tile(x, 10).road = make_road(kRoadStreet, (1 << kEdgeN) | (1 << kEdgeS), 1);
    tool::DragOptions u = t;
    u.start_level = kBase;
    const Plan r = w.plan(tool::drag_track(w.map, *content, west_node(12, 10), west_node(22, 10), u));
    WB_EXPECT(r.first_error() == Err::NoCover);
    WB_EXPECT(!r.problems.empty() && r.problems[0].n2 == balance::kBoreHeadroom);
}

WB_TEST(relief_a_second_track_keeps_level_with_the_first) {
    const ContentPtr content = wbt::game_content();
    World w;
    plain(w, content);
    // Gently rolling land: a corner a metre up here and there along the rows.
    for (i32 x = 10; x <= 60; ++x)
        for (i32 y = 9; y <= 12; ++y) w.map.set_corner(x, y, kBase + ((x * 7 + y * 3) % 5 == 0 ? 2 : ((x * 3) % 4 == 0 ? 1 : 0)));
    WB_EXPECT(w.map.heights_valid());
    WB_MUST(w, tool::drag_track(w.map, *content, west_node(10, 10), west_node(60, 10), tool::DragOptions{}));
    const Plan p = w.plan(tool::drag_track(w.map, *content, west_node(10, 11), west_node(60, 11), tool::DragOptions{}));
    WB_EXPECT(p.ok());
    i32 same = 0;
    for (const PlanItem& it : p.items) same += it.formation == w.map.tile(it.x, 10).formation && it.level == w.map.tile(it.x, 10).formation_level;
    WB_EXPECT(same >= static_cast<i32>(p.items.size()) - 2);
}

WB_TEST(relief_continue_branch_and_join_existing_track) {
    const ContentPtr content = wbt::game_content();
    World w;
    plain(w, content);
    ridge(w, 40, kBase + 3, 3); // a low hump: the first line climbs over or cuts through it
    WB_MUST(w, tool::drag_track(w.map, *content, west_node(20, 20), west_node(60, 20), tool::DragOptions{}));
    // Continuing from its end: the new line starts at its level.
    const Plan cont = w.plan(tool::drag_track(w.map, *content, west_node(60, 20), west_node(80, 20), tool::DragOptions{}));
    WB_EXPECT(cont.ok());
    WB_EXPECT_EQ(cont.profile.front().track_mm, formation_edge_mm(w.map.tile(59, 20).formation, w.map.tile(59, 20).formation_level, kEdgeE));
    WB_MUST(w, tool::drag_track(w.map, *content, west_node(60, 20), west_node(80, 20), tool::DragOptions{}));
    // Branching off a level tile in the middle, diagonally away, and joining it again further on.
    const Plan branch = w.plan(tool::drag_track(w.map, *content, west_node(66, 20), south_node(80, 34), tool::DragOptions{}));
    show(branch);
    WB_EXPECT(branch.ok());
    const Plan join = w.plan(tool::drag_track(w.map, *content, south_node(70, 4), west_node(76, 20), tool::DragOptions{}));
    show(join);
    WB_EXPECT(join.ok());
    WB_EXPECT_EQ(join.profile.back().track_mm, kBase * kLevelMm);
}

WB_TEST(relief_a_platform_on_a_slope_is_levelled_where_it_moves_least_earth) {
    const ContentPtr content = wbt::game_content();
    World w;
    plain(w, content);
    // A slope rising 4 m over ten tiles along the platform.
    for (i32 x = 30; x <= 60; ++x) column(w, x, x, kBase + clamp_of((x - 40) * 4 / 10, 0, 4));
    WB_EXPECT(w.map.heights_valid());
    const Command c = tool::platform(w.map, 40, 20, kAxisEW, 10);
    WB_EXPECT_EQ(c.a[4], kBase + 2); // the middle of the slope: two metres of cut and two of fill
    const Plan p = w.plan(c);
    show(p);
    WB_EXPECT(p.ok());
    WB_EXPECT(p.cost_earth > 0);
    WB_EXPECT(p.parts.size() == 1 && p.parts[0].kind == PartKind::Site && p.parts[0].tiles == 10 && p.parts[0].extent_m == 2);
    WB_EXPECT(w.execute(c).ok());
    // A depot on a slope too.
    const Plan d = w.plan(tool::depot(w.map, 45, 22, kEdgeS));
    WB_EXPECT(d.ok());
    WB_EXPECT(d.parts.size() == 1 && d.parts[0].kind == PartKind::Site);
}

WB_TEST(relief_crossing_and_branching_off_a_line_on_a_bank) {
    const ContentPtr content = wbt::game_content();
    World w;
    plain(w, content);
    // A dip 5 m deep across the middle; an east-west line crosses it level, on a bank.
    ridge(w, 64, kBase - 5, 8);
    tool::DragOptions level;
    level.profile = tool::Profile::StayLevel;
    WB_MUST(w, tool::drag_track(w.map, *content, west_node(40, 30), west_node(90, 30), level));
    // Crossing it north-south down in the dip, with a bend near the crossing: a bridge with room
    // for its abutments, or a level crossing, never a refusal.
    for (const i32 bend_y : {28, 31, 33, 36}) {
        const Plan p = w.plan(tool::drag_track(w.map, *content, south_node(64, 10), tool::Node{2 * 64 + 1 + 2 * (bend_y - 30), 2 * 50}, tool::DragOptions{}));
        show(p);
        WB_EXPECT(p.ok());
    }
    // Branching off it from a node beside the line (the side of one of its tiles): the branch takes
    // the line's level there.
    const Plan b = w.plan(tool::drag_track(w.map, *content, south_node(70, 30), south_node(80, 46), tool::DragOptions{}));
    show(b);
    WB_EXPECT(b.ok());
    WB_EXPECT_EQ(b.profile.front().track_mm, (kBase) * kLevelMm);
}

WB_TEST(relief_a_line_passes_under_a_viaduct_on_the_land) {
    const ContentPtr content = wbt::game_content();
    World w;
    plain(w, content);
    // An east-west viaduct 7 m over the floor of a north-south dip.
    ridge(w, 64, kBase - 7, 8);
    tool::DragOptions level;
    level.profile = tool::Profile::StayLevel;
    WB_MUST(w, tool::drag_track(w.map, *content, west_node(40, 30), west_node(90, 30), level));
    i32 first = -1, last = -1;
    for (i32 x = 40; x < 90; ++x)
        if (w.map.tile(x, 30).bridge != kAxisNone) {
            if (first < 0) first = x;
            last = x;
        }
    WB_EXPECT(first > 0);
    // A north-south line along the dip's floor, under it: on the land, no tunnel.
    const Plan p = w.plan(tool::drag_track(w.map, *content, south_node(64, 10), south_node(64, 50), tool::DragOptions{}));
    show(p);
    WB_EXPECT(p.ok());
    WB_EXPECT(!has_part(p, PartKind::Tunnel));
    WB_EXPECT_EQ(p.cost_tunnel, 0);
    // Lines that end beside the viaduct's ends, and beside its abutments: never refused for the abutment.
    for (const i32 x : {first - 3, first - 2, first - 1, first, last, last + 1, last + 2, last + 3})
        for (const i32 y : {29, 31}) {
            const i32 y0 = y < 30 ? 15 : 45;
            const Plan q = w.plan(tool::drag_track(w.map, *content, south_node(x, y0), south_node(x, y < 30 ? 30 : 31), tool::DragOptions{}));
            show(q);
            WB_EXPECT(q.first_error() != Err::BridgeNeedsStraight);
        }
}

WB_TEST(relief_a_line_passes_under_a_low_viaduct_in_a_shallow_cutting) {
    const ContentPtr content = wbt::game_content();
    World w;
    plain(w, content);
    // A viaduct only 6 m over the meadow (built as a bridge on purpose): a line under it needs 7 m.
    ridge(w, 64, kBase - 6, 8);
    tool::DragOptions level;
    level.profile = tool::Profile::StayLevel;
    level.force.push_back({56, 30, 72, 30, tool::Force::Bridge});
    WB_MUST(w, tool::drag_track(w.map, *content, west_node(40, 30), west_node(90, 30), level));
    const Plan p = w.plan(tool::drag_track(w.map, *content, south_node(64, 10), south_node(64, 50), tool::DragOptions{}));
    show(p);
    WB_EXPECT(p.ok());
    WB_EXPECT(!has_part(p, PartKind::Tunnel));
    for (const PlanItem& it : p.items)
        if (it.y == 30) WB_EXPECT(it.layer == kLayerSurface && w.map.tile(64, 30).bridge_level - it.level >= balance::kUnderRail);
}

WB_TEST(relief_a_bridge_the_tool_chooses_never_ends_against_other_track) {
    const ContentPtr content = wbt::game_content();
    World w;
    plain(w, content);
    // A deep dip west of a north-south line on the plain: an east-west drag across the dip that ends
    // right beside the line. Its bridge may not end against the line's tile (no room for the abutment).
    for (i32 x = 50; x <= 63; ++x) column(w, x, x, kBase - min_of(12, min_of(4 * (x - 49), 4 * (64 - x))));
    WB_EXPECT(w.map.heights_valid());
    WB_MUST(w, tool::drag_track(w.map, *content, south_node(64, 10), south_node(64, 50), tool::DragOptions{}));
    for (const i32 end_x : {62, 63, 64}) {
        const Plan p = w.plan(tool::drag_track(w.map, *content, west_node(40, 30), west_node(end_x, 30), tool::DragOptions{}));
        show(p);
        WB_EXPECT(p.first_error() != Err::BridgeNeedsStraight);
    }
}

WB_TEST(relief_a_line_does_not_cross_a_bridges_abutment_on_the_level) {
    const ContentPtr content = wbt::game_content();
    World w;
    plain(w, content);
    ridge(w, 64, kBase - 9, 8);
    tool::DragOptions level;
    level.profile = tool::Profile::StayLevel;
    WB_MUST(w, tool::drag_track(w.map, *content, west_node(30, 30), west_node(100, 30), level));
    i32 first = -1, last = -1;
    for (i32 x = 30; x < 100; ++x)
        if (w.map.tile(x, 30).bridge != kAxisNone) {
            if (first < 0) first = x;
            last = x;
        }
    WB_EXPECT(first > 0);
    for (const i32 x : {first - 1, last + 1}) {
        const Plan p = w.plan(tool::drag_track(w.map, *content, south_node(x, 10), south_node(x, 50), tool::DragOptions{}));
        show(p);
        WB_EXPECT(p.first_error() != Err::BridgeNeedsStraight);
    }
}

namespace {
// A line east-west along row `row` from x 20 to 100 over land that rises 1 m a tile from x 50 to 56,
// so the line climbs 6 m there and is level either side.
void climbing_line(World& w, const ContentPtr& content, i32 row) {
    for (i32 x = 0; x <= 128; ++x) column(w, x, x, kBase + clamp_of(x - 50, 0, 6));
    WB_EXPECT(w.map.heights_valid());
    WB_MUST(w, tool::drag_track(w.map, *content, west_node(20, row), west_node(100, row), tool::DragOptions{}));
    i32 climbing = 0;
    for (i32 x = 20; x < 100; ++x) climbing += form_kind(w.map.tile(x, row).formation) != kFormFlat;
    WB_EXPECT(climbing >= 4);
}
} // namespace

WB_TEST(relief_a_station_on_climbing_track_relays_it_level) {
    const ContentPtr content = wbt::game_content();
    World w;
    plain(w, content);
    climbing_line(w, content, 30);
    // A four-tile platform over the climb: the track under it is laid level, the ramps either side
    // re-profiled, in one command.
    const Command c = tool::platform(w.map, 51, 30, kAxisEW, 4);
    const Plan p = w.plan(c);
    show(p);
    WB_EXPECT(p.ok());
    WB_EXPECT(has_part(p, PartKind::Site));
    WB_EXPECT(has_part(p, PartKind::Relaid));
    const u64 before = w.hash();
    WB_EXPECT(w.execute(c).ok());
    for (i32 x = 51; x <= 54; ++x) WB_EXPECT(w.map.tile(x, 30).formation == kFormFlat && w.map.tile(x, 30).station != 0);
    // The line still runs end to end: every joint meets.
    WB_EXPECT(w.plan(tool::drag_track(w.map, *content, west_node(20, 30), west_node(100, 30), tool::DragOptions{})).ok());
    WB_MUST(w, cmd::undo());
    WB_EXPECT(w.hash() == before);
}

WB_TEST(relief_a_branch_from_a_climbing_tile_levels_it) {
    const ContentPtr content = wbt::game_content();
    World w;
    plain(w, content);
    climbing_line(w, content, 30);
    // A branch off the middle of the climb, diagonally away to the north-east.
    const Command c = tool::drag_track(w.map, *content, west_node(53, 30), south_node(70, 46), tool::DragOptions{});
    const Plan p = w.plan(c);
    show(p);
    WB_EXPECT(p.ok());
    WB_EXPECT(has_part(p, PartKind::Relaid));
    WB_EXPECT(w.execute(c).ok());
    i32 turnouts = 0; // the tile where the branch leaves the line: two pieces, on level track
    for (i32 x = 50; x <= 60; ++x) {
        const Tile& t = w.map.tile(x, 30);
        if ((t.track & (t.track - 1)) == 0) continue;
        ++turnouts;
        WB_EXPECT(t.formation == kFormFlat);
    }
    WB_EXPECT_EQ(turnouts, 1);
    WB_EXPECT(w.plan(tool::drag_track(w.map, *content, west_node(20, 30), west_node(100, 30), tool::DragOptions{})).ok());
}

WB_TEST(relief_route_track_goes_round_houses_and_ends_beside_them) {
    const ContentPtr content = wbt::game_content();
    World w;
    plain(w, content);
    // Nothing in the way: the route is the drawn line, the same as drag_track's.
    {
        const Command a = tool::route_track(w.map, *content, west_node(10, 10), west_node(60, 20), tool::DragOptions{});
        const Command b = tool::drag_track(w.map, *content, west_node(10, 10), west_node(60, 20), tool::DragOptions{});
        WB_EXPECT(a.ext == b.ext);
    }
    // A row of houses across the line: the route goes round them, all of it buildable, to the pointer.
    for (i32 y = 26; y <= 34; ++y)
        for (i32 x = 60; x <= 62; ++x) w.map.tile(x, y).flags |= kTileBlocked;
    WB_EXPECT(w.plan(tool::drag_track(w.map, *content, west_node(30, 30), west_node(90, 30), tool::DragOptions{})).first_error() == Err::ObjectInTheWay);
    tool::Node reached;
    const Command c = tool::route_track(w.map, *content, west_node(30, 30), west_node(90, 30), tool::DragOptions{}, &reached);
    const Plan p = w.plan(c);
    show(p);
    WB_EXPECT(p.ok());
    WB_EXPECT(reached.hx == 2 * 90 && reached.hy == 2 * 30 + 1);
    for (const PlanItem& it : p.items) WB_EXPECT((w.map.tile(it.x, it.y).flags & kTileBlocked) == 0);
    // The same twice: the search is deterministic.
    WB_EXPECT(tool::route_track(w.map, *content, west_node(30, 30), west_node(90, 30), tool::DragOptions{}).ext == c.ext);
    // Ending on a house: the route ends at the nearest node it can reach, buildable.
    const Plan q = w.plan(tool::route_track(w.map, *content, west_node(30, 30), west_node(61, 30), tool::DragOptions{}, &reached));
    WB_EXPECT(q.ok());
    WB_EXPECT(!(reached.hx == 2 * 61 && reached.hy == 2 * 30 + 1));
    WB_EXPECT(abs_of(reached.hx - 2 * 61) + abs_of(reached.hy - (2 * 30 + 1)) <= 6);
}

WB_TEST(relief_route_track_crosses_a_river_and_a_road_square) {
    const ContentPtr content = wbt::game_content();
    World w;
    plain(w, content);
    column(w, 61, 64, kBase - 3);
    WB_MUST(w, cmd::set_water(60, 0, 64, 63, kBase - 1));
    for (i32 y = 0; y < 64; ++y) w.map.tile(40, y).road = make_road(kRoadStreet, (1 << kEdgeN) | (1 << kEdgeS), 1);
    // A diagonal drag across both: crossed on straights (a level crossing, a bridge).
    const Plan p = w.plan(tool::route_track(w.map, *content, south_node(20, 4), south_node(84, 60), tool::DragOptions{}));
    show(p);
    WB_EXPECT(p.ok());
    WB_EXPECT(has_part(p, PartKind::Bridge));
    WB_EXPECT(has_part(p, PartKind::Crossing));
}

WB_TEST(relief_no_cutting_on_level_land_to_tunnel_under_something_built) {
    const ContentPtr content = wbt::game_content();
    World w;
    plain(w, content);
    // A line on a 2 m bank across the plain; a house beside it.
    tool::DragOptions bank;
    bank.profile = tool::Profile::StayLevel;
    bank.start_level = kBase + 2;
    WB_MUST(w, tool::drag_track(w.map, *content, west_node(10, 30), west_node(110, 30), bank));
    w.map.tile(80, 20).flags |= kTileBlocked;
    // Crossing the line: on the level (a diamond on the bank's level), never under it in a tunnel.
    const Plan p = w.plan(tool::drag_track(w.map, *content, south_node(60, 5), south_node(60, 55), tool::DragOptions{}));
    show(p);
    WB_EXPECT(p.ok());
    WB_EXPECT(!has_part(p, PartKind::Tunnel));
    // Through the house on level land: refused (go round: route_track does), not tunnelled under.
    const Plan q = w.plan(tool::drag_track(w.map, *content, south_node(80, 5), south_node(80, 25), tool::DragOptions{}));
    WB_EXPECT(q.first_error() == Err::ObjectInTheWay);
    WB_EXPECT(!has_part(q, PartKind::Tunnel));
    const Plan r = w.plan(tool::route_track(w.map, *content, south_node(80, 5), south_node(80, 25), tool::DragOptions{}));
    WB_EXPECT(r.ok());
    // The player may still ask for the tunnel.
    tool::DragOptions t;
    t.force.push_back({80, 18, 80, 22, tool::Force::Tunnel});
    const Plan s = w.plan(tool::drag_track(w.map, *content, south_node(80, 5), south_node(80, 40), t));
    WB_EXPECT(has_part(s, PartKind::Tunnel));
}

WB_TEST(relief_houses_in_the_way_can_be_bought) {
    const ContentPtr content = wbt::game_content();
    World w;
    plain(w, content);
    // A real house of the town's in the line's way.
    WB_MUST(w, cmd::create_town(40, 40, "Ashby"));
    i32 house = -1;
    for (std::size_t k = 0; k < content->objects.size(); ++k)
        if (content->objects[k].population > 0 && content->objects[k].fp_w == 1 && content->objects[k].fp_h == 1 && !content->objects[k].keep &&
            content->objects[k].category == ObjCategory::Building && content->objects[k].per_people == 0) {
            house = static_cast<i32>(k);
            break;
        }
    WB_EXPECT(house >= 0);
    WB_MUST(w, cmd::place_object(house, 40 * kTileMm + kHalfTileMm, 30 * kTileMm + kHalfTileMm, 0, 1));
    WB_EXPECT((w.map.tile(40, 30).flags & kTileBlocked) != 0);
    const Plan no = w.plan(tool::drag_track(w.map, *content, west_node(30, 30), west_node(50, 30), tool::DragOptions{}));
    WB_EXPECT(no.first_error() == Err::ObjectInTheWay);
    tool::DragOptions buy;
    buy.buy_buildings = true;
    const Command c = tool::drag_track(w.map, *content, west_node(30, 30), west_node(50, 30), buy);
    const Plan p = w.plan(c);
    show(p);
    WB_EXPECT(p.ok());
    WB_EXPECT(has_part(p, PartKind::Cleared));
    const u64 before = w.hash();
    const u32 objects = w.map.objects.live_count();
    WB_EXPECT(w.execute(c).ok());
    WB_EXPECT_EQ(w.map.objects.live_count(), objects - 1);
    WB_MUST(w, cmd::undo());
    WB_EXPECT(w.hash() == before);
}

WB_TEST(relief_double_track_in_one_drag_with_signals) {
    const ContentPtr content = wbt::game_content();
    World w;
    plain(w, content);
    ridge(w, 64, kBase - 20, 2); // a deep, steep valley: both lines on twin decks
    tool::DragOptions o;
    o.tracks = 2;
    o.signal_every = 6;
    // A straight run east, then a bend to the north-east, over rolling land and the valley.
    const Command c = tool::drag_track(w.map, *content, west_node(30, 20), tool::Node{2 * 100, 2 * 40 + 1}, o);
    const Plan p = w.plan(c);
    show(p);
    WB_EXPECT(p.ok());
    WB_EXPECT(c.a[5] > 0);
    // The second line runs a tile to the left (north) of the first on the straight, at the same level.
    std::vector<TrackItem> items;
    track_items_of(c, items);
    const std::size_t n = static_cast<std::size_t>(c.a[3]);
    i32 beside = 0, decks = 0;
    for (std::size_t i = n; i < n + static_cast<std::size_t>(c.a[5]); ++i) {
        const TrackItem& t = items[i];
        if (t.layer == kLayerBridge) ++decks;
        for (std::size_t j = 0; j < n; ++j)
            if (items[j].piece == t.piece && items[j].x == t.x && items[j].y == t.y - 1 && piece_is_straight(static_cast<Piece>(t.piece))) {
                ++beside;
                WB_EXPECT_EQ(items[j].level, t.level);
                WB_EXPECT_EQ(items[j].layer, t.layer);
            }
    }
    WB_EXPECT(beside > 20);
    i32 main_decks = 0;
    for (std::size_t j = 0; j < n; ++j) main_decks += items[j].layer == kLayerBridge;
    WB_EXPECT(main_decks > 3);
    WB_EXPECT_EQ(decks, main_decks);
    // Signals: each line one-way, left-hand running.
    i32 sig_main = 0, sig_twin = 0;
    for (std::size_t i = 0; i < items.size(); ++i) {
        if (items[i].signals == 0) continue;
        WB_EXPECT(items[i].signals == 1 || items[i].signals == 2);
        (i < n ? sig_main : sig_twin)++;
    }
    WB_EXPECT(sig_main >= 5 && sig_twin >= 5);
    WB_EXPECT(w.execute(c).ok());
    // The two lines are joined nowhere: two tracks. A single drag with signals keeps the track two-way.
    tool::DragOptions single;
    single.signal_every = 8;
    const Command s1 = tool::drag_track(w.map, *content, west_node(30, 50), west_node(90, 50), single);
    const Plan q = w.plan(s1);
    WB_EXPECT(q.ok());
    std::vector<TrackItem> si;
    track_items_of(s1, si);
    i32 pairs = 0;
    for (const TrackItem& t : si) pairs += t.signals == 3;
    WB_EXPECT(pairs >= 6);
}

WB_TEST(relief_a_platform_sizes_itself_for_the_longest_train) {
    const ContentPtr content = wbt::game_content();
    World w;
    plain(w, content);
    WB_MUST(w, tool::drag_track(w.map, *content, west_node(10, 20), west_node(60, 20), tool::DragOptions{}));
    // A branch near x 40 (a turnout there): the platform keeps clear of it.
    WB_MUST(w, tool::drag_track(w.map, *content, west_node(40, 20), south_node(46, 26), tool::DragOptions{}));
    // A 90 m train: 12 tiles; pointed at x 38, it slides west off the turnout.
    const Command c = tool::platform_for(w.map, 38, 20, kAxisNS, 90000);
    WB_EXPECT_EQ(c.a[3], 12);
    WB_EXPECT_EQ(c.a[2] & 15, kAxisEW);
    const i32 x0 = c.a[0];
    for (i32 x = x0; x < x0 + 12; ++x) WB_EXPECT(w.map.tile(x, 20).track == piece_bit(kPieceEW)); // no turnout under it
    WB_EXPECT(x0 + 11 >= 36); // as near the pointer as that allows
    const Plan p = w.plan(c);
    show(p);
    WB_EXPECT(p.ok());
    // No train yet: five tiles, centred.
    const Command d = tool::platform_for(w.map, 20, 20, kAxisEW, 0);
    WB_EXPECT_EQ(d.a[3], 5);
    WB_EXPECT_EQ(d.a[0], 18);
}

WB_TEST(relief_a_drag_onto_a_platform_end_lays_the_throat) {
    const ContentPtr content = wbt::game_content();
    World w;
    plain(w, content);
    // A station of three platform tracks (rows 29, 30, 31), x 60 to 67.
    for (const i32 row : {29, 30, 31}) WB_MUST(w, tool::platform(w.map, 60, row, kAxisEW, 8));
    // The line arrives on the middle track's west end: the throat joins all three.
    tool::DragOptions o;
    o.station_throat = true;
    const Command c = tool::drag_track(w.map, *content, west_node(30, 30), west_node(60, 30), o);
    const Plan p = w.plan(c);
    show(p);
    WB_EXPECT(p.ok());
    WB_EXPECT(w.execute(c).ok());
    // Every platform track's west end has track leading on; and from each, the line can be reached.
    for (const i32 row : {29, 31}) WB_EXPECT(w.map.tile(59, row).track == piece_bit(kPieceEW) || (w.map.tile(59, row).track & piece_bit(kPieceEW)) != 0);
    i32 turnouts = 0;
    for (i32 x = 50; x < 60; ++x)
        for (i32 y = 28; y <= 32; ++y) {
            const u8 t = w.map.tile(x, y).track;
            if ((t & (t - 1)) != 0) ++turnouts;
        }
    WB_EXPECT(turnouts >= 1);
    // Following the track west from each outer platform reaches the line (row 30, x 40).
    for (const i32 row : {29, 31}) {
        PieceRef r = make_ref(w.map.tile_index(60, row), kLayerSurface, kPieceEW, 1); // running west
        bool reached = false;
        for (int k = 0; k < 64 && !reached; ++k) {
            RefList next;
            successors(w.map, r, next);
            if (next.n == 0) break;
            r = next.v[0];
            reached = w.map.tile_y(ref_tile(r)) == 30 && w.map.tile_x(ref_tile(r)) <= 50;
        }
        WB_EXPECT(reached);
    }
}

// docs/core/api.md 25.10: a click anywhere on the drawn rails (big curves too) gives a signal that places.
WB_TEST(relief_a_signal_goes_where_the_player_points) {
    const ContentPtr content = wbt::game_content();
    World w;
    plain(w, content);
    tool::DragOptions o;
    o.curve_radius_m = 0; // big curves, as the game lays them
    WB_EXPECT(w.execute(tool::drag_track(w.map, *content, west_node(10, 10), tool::Node{2 * 60, 2 * 40 + 1}, o)).ok());
    WB_EXPECT(!w.map.curves.empty());
    // On every big curve, clicks along its drawn arc each give a piece of that curve, and the signal places.
    i32 on_curves = 0;
    for (std::size_t k = 0; k < w.map.curves.size(); ++k) {
        std::vector<present::Vec2> pts;
        WB_EXPECT(present::curve_line(w.map, w.map.curves[k], 0.5, pts));
        for (std::size_t i = 2; i + 2 < pts.size(); i += 3) {
            const tool::SignalPick s = tool::signal_at(w.map, static_cast<i32>(pts[i].x * 1000), static_cast<i32>(pts[i].y * 1000), false);
            WB_EXPECT(s.ok);
            if (!s.ok) continue;
            WB_EXPECT(s.off_mm < 1000);
            WB_EXPECT(w.plan(cmd::set_signals({s.item})).ok());
            on_curves += curve_at(w.map, s.ref) >= 0;
        }
    }
    WB_EXPECT(on_curves > 10);
    // On a straight piece: the end nearer the click, facing trains running towards it; a click in the
    // other half gives the other direction; together a pair.
    WB_EXPECT(w.execute(tool::drag_track(w.map, *content, west_node(10, 50), west_node(50, 50), o)).ok());
    const i32 x = 14, y = 50;
    WB_EXPECT((w.map.tile(x, y).track & piece_bit(kPieceEW)) != 0);
    const tool::SignalPick east = tool::signal_at(w.map, x * 8000 + 6500, y * 8000 + 4300, false);
    WB_EXPECT(east.ok && ref_piece(east.ref) == kPieceEW && ref_dir(east.ref) == 0 && east.item.directions == 1);
    WB_EXPECT(east.at_x_mm == (x + 1) * 8000);
    WB_EXPECT(east.room_mm > 8000);
    WB_EXPECT(w.execute(cmd::set_signals({east.item})).ok());
    const tool::SignalPick west = tool::signal_at(w.map, x * 8000 + 1500, y * 8000 + 3800, false);
    WB_EXPECT(west.ok && ref_dir(west.ref) == 1 && west.has == 1 && west.item.directions == 3);
    // Off the track, and someone else's track: sentences.
    const tool::SignalPick none = tool::signal_at(w.map, 100 * 8000, 30 * 8000, false);
    WB_EXPECT(!none.ok && none.why == Err::NothingThere && !none.reason.empty());
    WB_EXPECT(!tool::signal_at(w.map, x * 8000 + 4000, y * 8000 + 4000, false, 1).ok);
    // Points: a branch off the line; a click on the turnout tile gives a plain piece next to it, never the points.
    tool::DragOptions kinks;
    WB_EXPECT(w.execute(tool::drag_track(w.map, *content, west_node(24, 50), tool::Node{2 * 40, 2 * 60 + 1}, kinks)).ok());
    i32 turnouts = 0;
    for (i32 tx = 10; tx < 50; ++tx) {
        if (!surface_piece_in_conflict(w.map.tile(tx, y).track, kPieceEW)) continue;
        ++turnouts;
        const tool::SignalPick s = tool::signal_at(w.map, tx * 8000 + 4000, y * 8000 + 4000, false);
        WB_EXPECT(s.ok);
        WB_EXPECT(!piece_in_conflict(w.map, s.ref));
        WB_EXPECT(w.plan(cmd::set_signals({s.item})).ok());
    }
    WB_EXPECT(turnouts >= 1);
    // A row of signals along the curved line from one click to another: every one places, all facing the
    // way of the drag.
    std::vector<present::Vec2> arc;
    present::curve_line(w.map, w.map.curves.front(), 0.5, arc);
    WB_EXPECT(arc.size() > 4);
    const tool::SignalPick a = tool::signal_at(w.map, static_cast<i32>(arc[1].x * 1000), static_cast<i32>(arc[1].y * 1000), false);
    const tool::SignalPick b = tool::signal_at(w.map, static_cast<i32>(arc[arc.size() - 2].x * 1000), static_cast<i32>(arc[arc.size() - 2].y * 1000), false);
    WB_EXPECT(a.ok && b.ok);
    const Command row = tool::signals_between(w.map, a, b, 6, false);
    std::vector<SignalItem> items;
    signal_items_of(row, items);
    WB_EXPECT(items.size() >= 5);
    const Plan rp = w.plan(row);
    show(rp);
    WB_EXPECT(rp.ok());
    WB_EXPECT(w.execute(row).ok());
    // One-way, all the same way: no piece is left signalled both ways.
    for (const SignalItem& it : items) WB_EXPECT(it.directions == 1 || it.directions == 2);
}

// docs/core/api.md 25.11: a passing loop beside existing track in one command.
WB_TEST(relief_a_passing_loop_beside_existing_track) {
    const ContentPtr content = wbt::game_content();
    World w;
    plain(w, content);
    tool::DragOptions o;
    WB_EXPECT(w.execute(tool::drag_track(w.map, *content, west_node(10, 30), west_node(70, 30), o)).ok());
    const auto ew = [&](i32 x, i32 y) { return make_ref(w.map.tile_index(x, y), kLayerSurface, kPieceEW, 0); };
    for (const bool left : {true, false}) {
        std::string why;
        const Command c = tool::passing_loop(w.map, *content, ew(20, 30), ew(45, 30), left, o, &why);
        if (!why.empty()) std::printf("    why: %s\n", why.c_str());
        WB_EXPECT(!c.ext.empty());
        const Plan p = w.plan(c);
        show(p);
        WB_EXPECT(p.ok());
        const u32 undo_before = w.undo_seq;
        WB_EXPECT(w.execute(c).ok());
        WB_EXPECT_EQ(w.undo_seq, undo_before + 1);
        // Points at both ends, a track beside (left of east is north: y + 1), one-way signals on each track.
        const i32 side = left ? 1 : -1;
        i32 turnouts = 0, beside = 0, sig_loop = 0, sig_main = 0;
        for (i32 x = 15; x < 55; ++x) {
            turnouts += surface_piece_in_conflict(w.map.tile(x, 30).track, kPieceEW);
            beside += (w.map.tile(x, 30 + side).track & piece_bit(kPieceEW)) != 0;
            // Each signal faces trains running east on the left track, west on the right one.
            for (const i32 yy : {30 + side, 30}) {
                const u16 sg = w.map.tile(x, yy).signals;
                for (int pc = 0; pc < kPieceCount; ++pc)
                    for (u32 d = 0; d < 2; ++d) {
                        if (((sg >> (2 * pc)) & (1u << d)) == 0) continue;
                        const u32 h = ref_heading(make_ref(w.map.tile_index(x, yy), kLayerSurface, static_cast<Piece>(pc), d));
                        const bool east = h >= 1 && h <= 3;
                        const bool on_loop = yy != 30;
                        WB_EXPECT_EQ(east, on_loop == left);
                        (on_loop ? sig_loop : sig_main)++;
                    }
            }
        }
        WB_EXPECT_EQ(turnouts, 2);
        WB_EXPECT(beside >= 18);
        WB_EXPECT_EQ(sig_loop, 1);
        WB_EXPECT_EQ(sig_main, 1);
        // One undo takes it all away.
        WB_EXPECT(w.execute(cmd::undo()).ok());
        i32 left_over = 0;
        for (i32 x = 15; x < 55; ++x) left_over += w.map.tile(x, 30 + side).track != 0 || w.map.tile(x, 30).signals != 0 || surface_piece_in_conflict(w.map.tile(x, 30).track, kPieceEW);
        WB_EXPECT_EQ(left_over, 0);
    }
    // On a diagonal line (kinks): loops along it; beside a big curve: a sentence.
    WB_EXPECT(w.execute(tool::drag_track(w.map, *content, west_node(10, 40), tool::Node{2 * 40 + 1, 2 * 62}, o)).ok());
    std::vector<PieceRef> whole;
    for (int pc = 0; pc < kPieceCount && whole.empty(); ++pc)
        if ((w.map.tile(39, 61).track & (1u << pc)) != 0) whole = tool::track_path(w.map, make_ref(w.map.tile_index(10, 40), kLayerSurface, kPieceEW, 0), make_ref(w.map.tile_index(39, 61), kLayerSurface, static_cast<Piece>(pc), 0));
    WB_EXPECT(whole.size() > 40);
    i32 made = 0, diagonal = 0;
    for (std::size_t from = 2; from + 26 < whole.size(); from += 5) {
        for (const bool left : {true, false}) {
            std::string why;
            const Command c = tool::passing_loop(w.map, *content, whole[from], whole[from + 24], left, o, &why);
            if (c.ext.empty() || !w.plan(c).ok()) continue;
            ++made;
            diagonal += !piece_is_straight(ref_piece(whole[from + 12]));
        }
    }
    std::printf("    loops along the bent line: %d (%d on the diagonal)\n", made, diagonal);
    WB_EXPECT(made >= 4 && diagonal >= 2);
    {
        World w2;
        plain(w2, content);
        tool::DragOptions curvy;
        curvy.curve_radius_m = 0;
        WB_EXPECT(w2.execute(tool::drag_track(w2.map, *content, west_node(10, 10), tool::Node{2 * 60, 2 * 40 + 1}, curvy)).ok());
        WB_EXPECT(!w2.map.curves.empty());
        CurveInfo ci;
        WB_EXPECT(curve_walk(w2.map, w2.map.curves.back(), ci));
        std::string why;
        WB_EXPECT(!ci.pieces.empty() && tool::passing_loop(w2.map, *content, ci.pieces.front(), ci.pieces.back(), true, o, &why).ext.empty() && !why.empty());
    }
    // Too short, and two places not joined: sentences.
    std::string why;
    WB_EXPECT(tool::passing_loop(w.map, *content, ew(20, 30), ew(24, 30), true, o, &why).ext.empty() && !why.empty());
    WB_EXPECT(tool::passing_loop(w.map, *content, ew(20, 30), whole.back(), true, o, &why).ext.empty() && !why.empty());
}

// docs/core/api.md 25.11: a drag that ends beside a line joins it with points.
WB_TEST(relief_a_drag_ending_beside_a_line_joins_it) {
    const ContentPtr content = wbt::game_content();
    World w;
    plain(w, content);
    tool::DragOptions o;
    WB_EXPECT(w.execute(tool::drag_track(w.map, *content, west_node(10, 30), west_node(80, 30), o)).ok());
    i32 joins = 0, tried = 0;
    // From the north and the south, at an angle and square on, ending a little off the line.
    for (const i32 sy : {10, 50})
        for (const i32 sx : {20, 40, 60}) {
            for (const i32 off : {1, -1, 2}) {
                ++tried;
                const tool::Node from = south_node(sx, sy);
                const tool::Node to{2 * (sx + 8) + 1 + off, 2 * 30 + (sy < 30 ? 2 : 0) + (sy < 30 ? 1 : -1) * 1};
                tool::Node end;
                bool joined = false;
                const Command c = tool::drag_join(w.map, *content, from, to, o, &end, &joined);
                if (!joined) continue;
                const Plan p = w.plan(c);
                if (!p.ok()) {
                    show(p);
                    continue;
                }
                World copy = w;
                WB_EXPECT(copy.execute(c).ok());
                // Points on the line where it joins: one of the tiles at the end node has crossing or joining pieces.
                bool points = false;
                for (i32 x = 0; x < w.map.width(); ++x)
                    for (const i32 y : {29, 30, 31}) points = points || (surface_piece_in_conflict(copy.map.tile(x, y).track, kPieceEW) && !surface_piece_in_conflict(w.map.tile(x, y).track, kPieceEW));
                WB_EXPECT(points);
                ++joins;
            }
        }
    std::printf("    joined %d of %d\n", joins, tried);
    WB_EXPECT(joins * 3 >= tried * 2);
    // A drag that starts beside the line (and ends in open country) joins it at its start.
    i32 starts = 0;
    for (const i32 sx : {20, 40, 60}) {
        tool::Node end;
        bool joined = false;
        const Command c = tool::drag_join(w.map, *content, tool::Node{2 * sx + 1, 2 * 30 + 3}, south_node(sx + 5, 55), o, &end, &joined);
        if (joined && w.plan(c).ok()) ++starts;
    }
    WB_EXPECT_EQ(starts, 3);
}

// docs/core/api.md 25.12: platforms never overlap a big curve; a diagonal says why it will not turn.
WB_TEST(relief_platforms_keep_off_curves_and_say_why_not_diagonal) {
    const ContentPtr content = wbt::game_content();
    World w;
    plain(w, content);
    tool::DragOptions curvy;
    curvy.curve_radius_m = 0;
    // East along row 20, then a wide bend to the north-east.
    WB_EXPECT(w.execute(tool::drag_track(w.map, *content, west_node(10, 20), tool::Node{2 * 80, 2 * 50 + 1}, curvy)).ok());
    WB_EXPECT(!w.map.curves.empty());
    CurveInfo ci;
    WB_EXPECT(curve_walk(w.map, w.map.curves.front(), ci));
    // A platform on the curve's straight-looking tiles is refused with its own reason.
    i32 straight_on_curve = 0;
    for (const u32 r : ci.pieces) {
        if (ref_piece(r) != kPieceEW) continue;
        ++straight_on_curve;
        const Plan p = w.plan(tool::platform(w.map, w.map.tile_x(ref_tile(r)), w.map.tile_y(ref_tile(r)), kAxisEW, 1));
        WB_EXPECT(!p.ok() && p.problems[0].code == Err::PlatformOnCurve);
    }
    WB_EXPECT(straight_on_curve > 0);
    // platform_for pointed at the curve's start slides back onto the straight, clear of it.
    const u32 first = ref_tile(ci.pieces.front());
    const Command pf = tool::platform_for(w.map, w.map.tile_x(first) + 1, w.map.tile_y(first), kAxisEW, 60000);
    const Plan pp = w.plan(pf);
    show(pp);
    WB_EXPECT(pp.ok());
    WB_EXPECT(w.execute(pf).ok());
    for (const u32 r : ci.pieces) WB_EXPECT(w.map.tile_at(ref_tile(r)).station == 0);
    // A drag through a platform keeps its kink there: no curve across the platform.
    WB_EXPECT(w.execute(tool::platform(w.map, 20, 40, kAxisEW, 6)).ok());
    const Command through = tool::drag_track(w.map, *content, west_node(10, 40), tool::Node{2 * 40, 2 * 60 + 1}, curvy);
    std::vector<TrackCurve> cvs;
    track_curves_of(through, cvs);
    for (const TrackCurve& cv : cvs) {
        CurveInfo info;
        if (!curve_walk(w.map, cv, info)) continue;
        for (const u32 r : info.pieces) WB_EXPECT(w.map.tile_at(ref_tile(r)).station == 0);
    }
    // On diagonal track: the reason says platforms run north-south or east-west.
    tool::DragOptions kinks;
    WB_EXPECT(w.execute(tool::drag_track(w.map, *content, west_node(90, 5), tool::Node{2 * 110 + 1, 2 * 25}, kinks)).ok());
    i32 diag_x = -1, diag_y = -1;
    for (i32 y = 6; y < 24 && diag_x < 0; ++y)
        for (i32 x = 91; x < 110 && diag_x < 0; ++x)
            if (w.map.tile(x, y).track != 0 && (w.map.tile(x, y).track & (piece_bit(kPieceNS) | piece_bit(kPieceEW))) == 0) {
                diag_x = x;
                diag_y = y;
            }
    WB_EXPECT(diag_x >= 0);
    const Plan pd = w.plan(tool::platform(w.map, diag_x, diag_y, kAxisEW, 1));
    WB_EXPECT(!pd.ok() && pd.problems[0].code == Err::PlatformNotStraight);
    WB_EXPECT(why_problem(Err::PlatformNotStraight).find("north-south or east-west") != std::string::npos);
}

// docs/core/api.md 25.13: a depot faces the nearest track and lays its own stub.
WB_TEST(relief_a_depot_faces_the_track_and_lays_its_stub) {
    const ContentPtr content = wbt::game_content();
    World w;
    plain(w, content);
    tool::DragOptions o;
    WB_EXPECT(w.execute(tool::drag_track(w.map, *content, west_node(10, 30), west_node(80, 30), o)).ok());
    i32 good = 0, tried = 0;
    // Depots one to three tiles off the line, north and south, the pointer on any edge.
    for (const i32 dy : {-3, -2, 2, 3})
        for (const i32 xx : {20, 35, 50})
            for (int pe = 0; pe < 4; ++pe) {
                ++tried;
                const tool::DepotPick d = tool::depot_facing(w.map, *content, xx, 30 + dy, static_cast<Edge>(pe), o);
                WB_EXPECT(d.joined);
                World copy = w;
                const CmdResult a = copy.execute(d.depot);
                const CmdResult b = d.stub.ext.empty() ? CmdResult{} : copy.execute(d.stub);
                if (!a.ok() || (!d.stub.ext.empty() && !b.ok())) {
                    std::printf("    depot at %d,%d edge %d: %s / %s\n", xx, 30 + dy, d.entry, a.ok() ? "ok" : err_text(a.err), b.ok() ? "ok" : err_text(b.err));
                    continue;
                }
                // The door faces the line (north of it: the south edge).
                WB_EXPECT_EQ(d.entry, dy > 0 ? kEdgeS : kEdgeN);
                // Track goes on from its door.
                WB_EXPECT(copy.map.tile(xx + kEdgeDx[d.entry], 30 + dy + kEdgeDy[d.entry]).track != 0);
                ++good;
            }
    std::printf("    depots joined %d of %d\n", good, tried);
    WB_EXPECT_EQ(good, tried);
    // On a slope 3 m above the line (Marlvale, build-lead): the stub runs level from the line and the depot
    // stands at its level, in a cutting; it plans before the depot is built, and after.
    {
        World h;
        plain(h, content);
        for (i32 y = 31; y <= h.map.height(); ++y)
            for (i32 x = 0; x <= h.map.width(); ++x) h.map.set_corner(x, y, kBase + min_of(3, y - 30));
        WB_EXPECT(h.execute(tool::drag_track(h.map, *content, west_node(10, 29), west_node(80, 29), o)).ok());
        for (const i32 xx : {30, 45, 60}) {
            const tool::DepotPick d = tool::depot_facing(h.map, *content, xx, 32, kEdgeE, o);
            WB_EXPECT(d.joined && !d.stub.ext.empty());
            const Plan ps = h.plan(d.stub);
            show(ps);
            WB_EXPECT(ps.ok());
            World copy = h;
            WB_EXPECT(copy.execute(d.depot).ok() && copy.execute(d.stub).ok());
        }
    }
    // Beside the line: the door is on the line's side, no stub needed beyond its own tile... and with no
    // track in reach it faces the pointer.
    const tool::DepotPick far = tool::depot_facing(w.map, *content, 40, 50, kEdgeE, o);
    WB_EXPECT(!far.joined && far.entry == kEdgeE && far.stub.ext.empty());
}
