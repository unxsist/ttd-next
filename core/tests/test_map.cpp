// Terrain, slopes, terraforming, objects and track building rules.
#include "test_util.h"

#include "wb/mapfile.h"
#include "wb/present/object.h"

using namespace wb;

namespace {
World flat_world(i32 size = 16, i32 level = 5) {
    World w;
    w.init(wbt::test_content(), size, size, level, 7);
    return w;
}
} // namespace

WB_TEST(slope_classification) {
    World w = flat_world();
    Map& m = w.map;
    WB_EXPECT(m.slope(3, 3).kind == SlopeKind::Flat);
    m.set_corner(3, 4, 6);
    m.set_corner(4, 4, 6);
    WB_EXPECT(m.slope(3, 3).kind == SlopeKind::RampN);
    WB_EXPECT(m.slope(3, 4).kind == SlopeKind::RampS);
    WB_EXPECT_EQ(m.slope(3, 3).low, 5);
    WB_EXPECT_EQ(m.slope(3, 3).high, 6);
    WB_EXPECT(m.slope(2, 3).kind == SlopeKind::Uneven); // one raised corner
    m.set_corner(4, 3, 6);
    WB_EXPECT(m.slope(3, 3).kind == SlopeKind::Uneven); // three raised corners
    i32 level = 0;
    WB_EXPECT(m.edge_level(3, 3, kEdgeN, level) && level == 6);
    WB_EXPECT(!m.edge_level(3, 3, kEdgeS, level));
    WB_EXPECT(m.heights_valid());
    m.set_corner(8, 8, 5 + kMaxCornerStep + 1);
    WB_EXPECT(!m.heights_valid());
}

WB_TEST(terraform_keeps_the_slope_rule) {
    World w = flat_world(24, 5);
    // Raise one corner far above its surroundings: the neighbours must follow.
    for (int i = 0; i < 12; ++i) WB_MUST(w, cmd::terraform(12, 12, 1));
    WB_EXPECT_EQ(w.map.corner(12, 12), 17);
    WB_EXPECT_EQ(w.map.corner(13, 12), 13);
    WB_EXPECT_EQ(w.map.corner(14, 12), 9);
    WB_EXPECT_EQ(w.map.corner(15, 12), 5);
    WB_EXPECT(w.map.heights_valid());
    // Lowering works the same way, and stops at level 0.
    World v = flat_world(24, 2);
    WB_MUST(v, cmd::terraform(5, 5, -1));
    WB_MUST(v, cmd::terraform(5, 5, -1));
    WB_EXPECT_EQ(v.map.corner(5, 5), 0);
    WB_EXPECT(v.validate(cmd::terraform(5, 5, -1)).err == Err::HeightLimit);
    WB_EXPECT(v.validate(cmd::terraform(99, 5, 1)).err == Err::OutOfMap);
    // The cost counts every corner that moves.
    World c = flat_world(24, 5);
    for (int i = 0; i < 4; ++i) WB_MUST(c, cmd::terraform(12, 12, 1));
    const CmdResult r = c.validate(cmd::terraform(12, 12, 1)); // the four neighbours must follow now
    WB_EXPECT(r.ok());
    WB_EXPECT_EQ(r.cost, 5 * 60);
}

WB_TEST(terraform_respects_what_is_built) {
    World w = flat_world();
    WB_MUST(w, cmd::build_track(4, 4, piece_bit(kPieceNS)));
    const u64 before = w.hash();
    WB_EXPECT(w.validate(cmd::terraform(4, 4, 1)).err == Err::TrackInTheWay);
    WB_EXPECT(w.execute(cmd::terraform(5, 5, -1)).err == Err::TrackInTheWay);
    WB_EXPECT(w.hash() == before);
    const int house = w.content->find_object("house_cottage_a");
    WB_MUST(w, cmd::place_object(house, 10 * kTileMm + 4000, 10 * kTileMm + 4000, 0, 1));
    WB_EXPECT(w.validate(cmd::terraform(10, 10, 1)).err == Err::ObjectInTheWay);
    // A far corner whose cascade would reach the house is refused as well.
    for (int i = 0; i < 4; ++i) WB_MUST(w, cmd::terraform(13, 10, 1));
    WB_EXPECT(w.validate(cmd::terraform(13, 10, 1)).ok());           // reaches (12,10): fine
    for (int i = 0; i < 4; ++i) WB_MUST(w, cmd::terraform(13, 10, 1));
    WB_EXPECT(w.validate(cmd::terraform(13, 10, 1)).err == Err::ObjectInTheWay); // would lift (11,10)
}

WB_TEST(validation_never_changes_state) {
    World w;
    wbt::make_loop_world(w, wbt::test_content(), 3);
    const u64 before = w.hash();
    const Command probes[] = {
        cmd::terraform(40, 40, 1),
        cmd::build_track(2, 2, 63),
        cmd::build_track(20, 6, piece_bit(kPieceNS)),
        cmd::remove_track(20, 6, piece_bit(kPieceEW)),
        cmd::build_bridge(2, 2, 6, 2, 12),
        cmd::build_station(2, 20, kAxisNS, 5, kTilePlatformA),
        cmd::place_object(w.content->find_object("church_a"), 40 * kTileMm, 41 * kTileMm + 4000, 0, 9),
        cmd::create_line(),
        cmd::create_train(),
        cmd::set_water(40, 40, 42, 42, 9),
        cmd::set_calendar_pace(1000),
        cmd::set_name(0, 0, "X"),
    };
    for (const Command& c : probes) {
        const CmdResult a = w.validate(c);
        WB_EXPECT(w.hash() == before);
        World copy = w;
        const CmdResult b = copy.execute(c);
        WB_EXPECT(a.err == b.err); // validation predicts execution
        WB_EXPECT_EQ(a.cost, b.cost);
    }
}

WB_TEST(money_is_checked_and_charged) {
    World w = flat_world();
    w.companies[0].unlimited = false;
    w.companies[0].money = 200;
    const CmdResult r = w.validate(cmd::build_track(3, 3, piece_bit(kPieceNS)));
    WB_EXPECT(r.ok() && r.cost == 120);
    WB_MUST(w, cmd::build_track(3, 3, piece_bit(kPieceNS)));
    WB_EXPECT_EQ(w.companies[0].money, 80);
    WB_EXPECT(w.execute(cmd::build_track(3, 4, piece_bit(kPieceNS))).err == Err::NotEnoughMoney);
    WB_EXPECT_EQ(w.map.tile(3, 4).track, 0);
    Command other = cmd::build_track(3, 5, piece_bit(kPieceNS));
    other.company = 3; // not an active company
    WB_EXPECT(w.execute(other).err == Err::BadArgument);
}

WB_TEST(track_needs_level_land_or_a_ramp) {
    World w = flat_world();
    Map& m = w.map;
    // A one-level ramp rising to the north on tile (4, 4).
    m.set_corner(4, 5, 6);
    m.set_corner(5, 5, 6);
    WB_EXPECT(m.slope(4, 4).kind == SlopeKind::RampN);
    WB_EXPECT(w.validate(cmd::build_track(4, 4, piece_bit(kPieceNS))).ok());
    WB_EXPECT(w.validate(cmd::build_track(4, 4, piece_bit(kPieceEW))).err == Err::SlopeNotAllowed);
    WB_EXPECT(w.validate(cmd::build_track(4, 4, piece_bit(kPieceSE))).err == Err::SlopeNotAllowed);
    WB_EXPECT(w.validate(cmd::build_track(4, 4, piece_bit(kPieceNS) | piece_bit(kPieceEW))).err == Err::SlopeNotAllowed);
    WB_EXPECT(w.validate(cmd::build_track(3, 4, piece_bit(kPieceNS))).err == Err::SlopeNotAllowed); // uneven
    WB_EXPECT(w.validate(cmd::build_track(8, 8, 63)).ok());                                         // flat: anything
    WB_MUST(w, cmd::build_track(4, 4, piece_bit(kPieceNS)));
    WB_EXPECT(w.validate(cmd::build_track(4, 4, piece_bit(kPieceNS))).err == Err::AlreadyBuilt);
    // The ramp's nodes sit at whole levels.
    const PieceRef up = make_ref(m.tile_index(4, 4), kLayerSurface, kPieceNS, 0);
    WB_EXPECT_EQ(ref_entry_level(m, up), 5);
    WB_EXPECT_EQ(ref_exit_level(m, up), 6);
    // Water and buildings refuse track.
    m.set_corner(10, 10, 3);
    WB_MUST(w, cmd::set_water(10, 10, 10, 10, 5));
    WB_EXPECT(w.validate(cmd::build_track(10, 10, piece_bit(kPieceNS))).err != Err::Ok);
}

WB_TEST(objects_block_and_need_flat_land) {
    World w = flat_world();
    const int church = w.content->find_object("church_a"); // 2 x 3 tiles
    const int oak = w.content->find_object("tree_oak_a");
    const int hedge = w.content->find_object("hedge_straight");
    WB_EXPECT(church >= 0 && oak >= 0 && hedge >= 0);
    WB_EXPECT(w.validate(cmd::place_object(church, 4 * kTileMm + 1, 5 * kTileMm + 4000, 0, 0)).err == Err::NotAligned);
    const CmdResult r = WB_MUST(w, cmd::place_object(church, 4 * kTileMm, 5 * kTileMm + 4000, 0, 0)); // tiles 3..4, 4..6
    WB_EXPECT((w.map.tile(3, 4).flags & kTileBlocked) != 0);
    WB_EXPECT((w.map.tile(4, 6).flags & kTileBlocked) != 0);
    WB_EXPECT((w.map.tile(5, 6).flags & kTileBlocked) == 0);
    WB_EXPECT(w.validate(cmd::build_track(4, 5, piece_bit(kPieceNS))).err == Err::ObjectInTheWay);
    WB_EXPECT(w.validate(cmd::place_object(church, 5 * kTileMm, 5 * kTileMm + 4000, 0, 0)).err == Err::ObjectInTheWay);
    // Turned a quarter, the footprint is 3 x 2.
    WB_EXPECT(w.validate(cmd::place_object(church, 10 * kTileMm + 4000, 10 * kTileMm, 1, 0)).ok());
    WB_EXPECT(w.validate(cmd::place_object(church, 10 * kTileMm, 10 * kTileMm, 1, 0)).err == Err::NotAligned);
    // On a foundation up to 2 m out of level, not more.
    const i32 base = w.map.corner(12, 3);
    w.map.set_corner(12, 3, base + 2);
    WB_EXPECT(w.validate(cmd::place_object(church, 12 * kTileMm, 3 * kTileMm + 4000, 0, 0)).ok());
    w.map.set_corner(12, 3, base + 3);
    WB_EXPECT(w.validate(cmd::place_object(church, 12 * kTileMm, 3 * kTileMm + 4000, 0, 0)).err == Err::NeedsFlatLand);
    // Trees stand anywhere on land. So do lengths of hedge: along a tile edge, or across country.
    WB_MUST(w, cmd::place_object(oak, 12345, 54321, 2, 77));
    WB_EXPECT(w.validate(cmd::place_object(hedge, 8000 + 4000, 8000, 0, 0)).ok());
    WB_EXPECT(w.validate(cmd::place_object(hedge, 8000, 8000 + 4000, 1, 0)).ok());
    WB_EXPECT(w.validate(cmd::place_object(hedge, 8000 + 4000, 8000 + 4000, 0, 0)).ok());
    WB_EXPECT(w.validate(cmd::place_object(hedge, 13370, 9210, 1, 0, 23)).ok());
    WB_EXPECT((w.map.tile(1, 1).flags & kTileBlocked) == 0);
    WB_MUST(w, cmd::remove_object(r.id));
    WB_EXPECT((w.map.tile(3, 4).flags & kTileBlocked) == 0);
    WB_EXPECT(w.validate(cmd::remove_object(r.id)).err == Err::NoSuchEntity);
}

WB_TEST(free_standing_objects_turn_freely) {
    World w = flat_world();
    const int church = w.content->find_object("church_a");
    const int oak = w.content->find_object("tree_oak_a");
    const int hedge = w.content->find_object("hedge_straight");
    // A fine turn is 0..63 sixty-fourths of a quarter turn, for anything without a footprint.
    WB_EXPECT(w.validate(cmd::place_object(oak, 20500, 30250, 1, 5, 64)).err == Err::BadArgument);
    WB_EXPECT(w.validate(cmd::place_object(oak, 20500, 30250, 1, 5, -1)).err == Err::BadArgument);
    WB_EXPECT(w.validate(cmd::place_object(church, 4 * kTileMm, 5 * kTileMm + 4000, 0, 0, 9)).err == Err::NotAligned);
    // A length of hedge laid at an angle: it runs east-west at rotation 0, so this one runs
    // 12.7 degrees round from there, and an asset built along its Y axis is turned 90 more.
    const CmdResult laid = WB_MUST(w, cmd::place_object(hedge, 8000 + 4000, 8000, 0, 0, 9));
    const double hedge_yaw = present::object_yaw_deg(*w.map.objects.get(laid.id), w.content->objects[static_cast<std::size_t>(hedge)]);
    WB_EXPECT(hedge_yaw == 9 * 90.0 / 64.0 || hedge_yaw == 90.0 + 9 * 90.0 / 64.0);
    const u64 before = w.hash();
    const CmdResult r = WB_MUST(w, cmd::place_object(oak, 20500, 30250, 3, 5, 41));
    const MapObject* o = w.map.objects.get(r.id);
    WB_EXPECT(o != nullptr && o->rot == 3 && o->fine == 41 && o->x_mm == 20500 && o->y_mm == 30250);
    WB_EXPECT(w.hash() != before);
    WB_EXPECT(present::object_yaw_deg(*o, w.content->objects[static_cast<std::size_t>(oak)]) == 270.0 + 41 * 90.0 / 64.0);
    // The same object with no fine turn hashes differently: the turn is state.
    World plain = flat_world();
    WB_MUST(plain, cmd::place_object(oak, 20500, 30250, 3, 5));
    WB_EXPECT(plain.hash() != w.hash());
    // It survives the map file and the snapshot.
    std::string text;
    map_save_text(w, text);
    WB_EXPECT(text.find(" 3+41 ") != std::string::npos);
    World again;
    std::string err;
    WB_EXPECT(map_load_text(again, w.content, text, &err));
    WB_EXPECT(again.hash() == w.hash());
    std::vector<u8> bytes;
    w.save_snapshot(bytes);
    World loaded;
    WB_EXPECT(loaded.load_snapshot(bytes.data(), bytes.size(), w.content, &err));
    WB_EXPECT(loaded.hash() == w.hash());
    bool found = false;
    for (u32 i = 0; i < loaded.map.objects.slot_count(); ++i)
        if (loaded.map.objects.alive_at(i) && loaded.map.objects.at(i).fine == 41 && loaded.map.objects.at(i).rot == 3) found = true;
    WB_EXPECT(found);
}

WB_TEST(bridges_and_tunnels) {
    World w = flat_world(24, 8);
    Map& m = w.map;
    // A valley across x = 8..12: the land drops to level 4.
    for (i32 y = 0; y <= 24; ++y) {
        const i32 depth[7] = {8, 4, 4, 4, 4, 4, 8};
        for (i32 i = 0; i < 7; ++i) m.set_corner(7 + i, y, depth[i]);
    }
    WB_EXPECT(m.heights_valid());
    WB_EXPECT(w.validate(cmd::build_bridge(7, 10, 12, 10, 7)).err == Err::NoClearance); // below the banks
    WB_EXPECT(w.validate(cmd::build_bridge(7, 10, 12, 11, 8)).err == Err::NotStraight);
    WB_MUST(w, cmd::build_bridge(7, 10, 12, 10, 8));
    WB_EXPECT(w.validate(cmd::build_bridge(9, 10, 9, 10, 9, kAxisNS)).err == Err::AlreadyBuilt);
    // The approach track joins the deck because the levels match.
    WB_MUST(w, cmd::build_track(6, 10, piece_bit(kPieceEW)));
    WB_MUST(w, cmd::build_track(13, 10, piece_bit(kPieceEW)));
    RefList next;
    successors(m, make_ref(m.tile_index(6, 10), kLayerSurface, kPieceEW, 0), next);
    WB_EXPECT_EQ(next.n, 1);
    WB_EXPECT(next.n == 1 && ref_layer(next.v[0]) == kLayerBridge);
    // Track under the bridge needs clearance: the valley floor is only 4 below.
    WB_EXPECT(w.validate(cmd::build_track(9, 10, piece_bit(kPieceNS))).err == Err::NoClearance);
    WB_EXPECT(w.validate(cmd::terraform(9, 10, 1)).ok());
    // A second deck two levels up is a different node: it does not connect to the first.
    World v = flat_world(24, 8);
    for (i32 y = 0; y <= 24; ++y)
        for (i32 x = 8; x <= 12; ++x) v.map.set_corner(x, y, 16);
    WB_EXPECT(!v.map.heights_valid()); // an 8 m wall: steeper than the rule allows
    for (i32 y = 0; y <= 24; ++y) {
        v.map.set_corner(7, y, 12);
        v.map.set_corner(13, y, 12);
    }
    WB_EXPECT(v.map.heights_valid());
    // The hill: level 8 up to x = 6, rising to 12 at x = 7 and 16 from x = 8 to 12, and down again.
    WB_EXPECT(v.validate(cmd::build_tunnel(5, 10, 13, 10, 8)).err == Err::NoCover); // tile 5 is level with the track
    WB_MUST(v, cmd::build_tunnel(6, 10, 13, 10, 8));
    WB_MUST(v, cmd::build_track(5, 10, piece_bit(kPieceEW)));
    next = RefList();
    successors(v.map, make_ref(v.map.tile_index(5, 10), kLayerSurface, kPieceEW, 0), next);
    WB_EXPECT(next.n == 1 && ref_layer(next.v[0]) == kLayerTunnel);
    // Track over the tunnel needs 6 levels of ground between: there are 8 in the middle, 4 at the mouth.
    WB_EXPECT(v.validate(cmd::build_track(10, 10, piece_bit(kPieceNS))).ok());
    WB_EXPECT(v.validate(cmd::terraform(10, 10, -1)).ok());
    WB_MUST(v, cmd::remove_tunnel(6, 10, 13, 10));
    WB_EXPECT_EQ(v.map.tile(9, 10).tunnel, kAxisNone);
}

WB_TEST(connections_and_curves) {
    World w = flat_world(32, 5);
    Map& m = w.map;
    // East along row 4, then a corner of five diagonals, then north.
    Turtle t = Turtle::at(2, 4, kEdgeW, 2);
    std::vector<TurtleStep> steps;
    WB_EXPECT(wbt::lay(w, t, 10, &steps));
    t.turn_left();
    WB_EXPECT(wbt::lay(w, t, 5, &steps));
    t.turn_left();
    WB_EXPECT(wbt::lay(w, t, 10, &steps));
    std::vector<PathStep> path(steps.size());
    for (std::size_t i = 0; i < steps.size(); ++i)
        path[i].ref = make_ref(m.tile_index(steps[i].x, steps[i].y), kLayerSurface, steps[i].piece, steps[i].dir);
    for (std::size_t i = 1; i < path.size(); ++i) {
        RefList next;
        successors(m, path[i - 1].ref, next);
        WB_EXPECT_EQ(next.n, 1);
        WB_EXPECT(next.n == 1 && next.v[0] == path[i].ref);
    }
    finish_path_steps(m, path, 0, 0);
    // Two kinks, each with the five diagonals (28.3 m) as its shorter side.
    WB_EXPECT_EQ(path[10].kink, 5 * kDiagonalMm);
    WB_EXPECT_EQ(path[15].kink, 5 * kDiagonalMm);
    WB_EXPECT_EQ(path[5].kink, 0);
    WB_EXPECT_EQ(kink_tangent_mm(path[10].kink), kKinkTangentCapMm);
    // The smooth line is shorter than the pieces: each fillet cuts 5.19 % of its two tangents.
    i64 total = 0;
    i64 base = 0;
    for (const PathStep& s : path) {
        total += s.len;
        base += ref_base_len(s.ref);
    }
    const i64 cut = base - total;
    WB_EXPECT(cut >= 2 * 1288 - 4 && cut <= 2 * 1288 + 4); // 2 fillets x 24.8 m x 5.1941 %
    WB_EXPECT_EQ(path[0].len, kStraightMm);                 // far from any curve
    WB_EXPECT(path[9].len < kStraightMm && path[8].len < kStraightMm);
    // A tighter corner: one diagonal only.
    World v = flat_world(32, 5);
    Turtle u = Turtle::at(2, 4, kEdgeW, 2);
    steps.clear();
    wbt::lay(v, u, 6, &steps);
    u.turn_left();
    wbt::lay(v, u, 1, &steps);
    u.turn_left();
    wbt::lay(v, u, 6, &steps);
    std::vector<PathStep> tight(steps.size());
    for (std::size_t i = 0; i < steps.size(); ++i)
        tight[i].ref = make_ref(v.map.tile_index(steps[i].x, steps[i].y), kLayerSurface, steps[i].piece, steps[i].dir);
    finish_path_steps(v.map, tight, 0, 0);
    WB_EXPECT_EQ(tight[6].kink, kDiagonalMm);
    WB_EXPECT_EQ(tight[7].kink, kDiagonalMm);
    WB_EXPECT(kink_speed_limit_mm_s(tight[6].kink) < kink_speed_limit_mm_s(path[10].kink));
    WB_EXPECT_EQ(kink_speed_limit_mm_s(kDiagonalMm), 5959);
    WB_EXPECT_EQ(kink_speed_limit_mm_s(kKinkSpacingCapMm), 20046);
    // Right angles do not connect: NE then SW... make an L of two diagonals meeting at 90 degrees.
    World z = flat_world(16, 5);
    WB_MUST(z, cmd::build_track(4, 4, piece_bit(kPieceSE)));  // heading NE, leaves by the east edge
    WB_MUST(z, cmd::build_track(5, 4, piece_bit(kPieceSW)));  // from the west edge heading SE: a right angle
    RefList none;
    successors(z.map, make_ref(z.map.tile_index(4, 4), kLayerSurface, kPieceSE, 0), none);
    WB_EXPECT_EQ(none.n, 0);
    WB_MUST(z, cmd::build_track(5, 4, piece_bit(kPieceNW) | piece_bit(kPieceEW)));
    successors(z.map, make_ref(z.map.tile_index(4, 4), kLayerSurface, kPieceSE, 0), none);
    WB_EXPECT_EQ(none.n, 2); // straight on along the diagonal, or a 45 degree turn onto the straight
    // A junction next to a curve makes it sharper: runs stop at junctions.
    WB_EXPECT_EQ(kink_spacing(z.map, make_ref(z.map.tile_index(4, 4), kLayerSurface, kPieceSE, 0),
                              make_ref(z.map.tile_index(5, 4), kLayerSurface, kPieceEW, 0)),
                 kDiagonalMm);
}

WB_TEST(track_graph_matches_the_map) {
    World w;
    wbt::make_loop_world(w, wbt::test_content(), 1);
    const TrackGraph& g = w.track_graph();
    // 24 + 20 + 24 + 20 straights and 4 x 5 diagonals.
    WB_EXPECT_EQ(g.piece_count(), 88 + 20);
    for (u32 d = 0; d < g.directed_count(); ++d) {
        WB_EXPECT_EQ(g.succ_end(d) - g.succ_first(d), 1); // a plain loop: one way on from everywhere
        WB_EXPECT_EQ(g.find(g.ref_at(d)), static_cast<i32>(d));
    }
    WB_EXPECT_EQ(g.find(make_ref(0, kLayerSurface, kPieceNS, 0)), -1);
}

WB_TEST(reservations_exclude_touching_pieces) {
    Reservations r;
    r.reset(16);
    const PieceRef ns = make_ref(3, kLayerSurface, kPieceNS, 0);
    const PieceRef ew = make_ref(3, kLayerSurface, kPieceEW, 1);
    const PieceRef ne = make_ref(3, kLayerSurface, kPieceNE, 0);
    const PieceRef sw = make_ref(3, kLayerSurface, kPieceSW, 0);
    const PieceRef deck = make_ref(3, kLayerBridge, kPieceEW, 0);
    WB_EXPECT(r.try_reserve(ne, 1));
    WB_EXPECT(!r.try_reserve(ns, 2));  // shares the north edge with NE
    WB_EXPECT(!r.try_reserve(ew, 2));  // shares the east edge
    WB_EXPECT(!r.try_reserve(ne, 1));  // even the same train cannot take a piece twice
    WB_EXPECT(r.try_reserve(sw, 2));   // the opposite diagonal never touches it
    WB_EXPECT(r.try_reserve(deck, 3)); // another layer
    WB_EXPECT_EQ(r.holder(ne), 1);
    WB_EXPECT_EQ(r.holder(ref_reverse(sw)), 2);
    WB_EXPECT(r.holder(ns) == kNoId);
    r.release(ne, 1);
    WB_EXPECT(!r.try_reserve(ns, 4)); // SW is still there
    r.release(sw, 2);
    WB_EXPECT(r.try_reserve(ns, 4));
}
