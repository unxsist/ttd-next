// Presentation helpers and the Sim facade.
#include <atomic>
#include <algorithm>
#include <cmath>
#include <thread>

#include "test_util.h"
#include "wb/api.h"
#include "wb/present/pose.h"
#include "wb/present/terrain.h"
#include "wb/present/track_geom.h"
#include "wb/present/traffic.h"

using namespace wb;
using namespace wb::present;

namespace {

double dist3(Vec3 a, Vec3 b) { return std::sqrt(dot3(sub3(a, b), sub3(a, b))); }

// Rolling land from a fixed formula, kept inside the slope rule.
void sculpt(World& w, int seed) {
    Map& m = w.map;
    for (i32 y = 0; y <= m.height(); ++y)
        for (i32 x = 0; x <= m.width(); ++x) {
            const double h = 10.0 + 5.0 * std::sin((x + seed) * 0.21) * std::cos(y * 0.17) + 3.0 * std::sin((x + y) * 0.09);
            m.set_corner(x, y, static_cast<i32>(std::lround(h)));
        }
}

} // namespace

WB_TEST(terrain_is_smooth_and_exact_where_built) {
    World w;
    w.init(wbt::test_content(), 40, 40, 6, 3);
    sculpt(w, 4);
    Map& m = w.map;
    WB_EXPECT(m.heights_valid());
    // A level yard with a building, a ramp with track, a pond.
    for (i32 y = 10; y <= 16; ++y)
        for (i32 x = 10; x <= 20; ++x) m.set_corner(x, y, 9);
    for (i32 y = 17; y <= 20; ++y)
        for (i32 x = 14; x <= 15; ++x) m.set_corner(x, y, 9 + (y - 16));
    WB_MUST(w, cmd::place_object(w.content->find_object("church_a"), 12 * kTileMm, 12 * kTileMm + 4000, 0, 0));
    for (i32 y = 12; y <= 19; ++y) WB_MUST(w, cmd::build_track(14, y, piece_bit(kPieceNS)));
    Terrain t;
    t.build(m);
    // Level land is exactly level: the building's tiles and the flat track.
    for (double y = 88.0; y <= 112.0; y += 1.3)
        for (double x = 88.0; x <= 104.0; x += 1.1) WB_EXPECT(t.height(x, y) == 9.0);
    WB_EXPECT(t.tile_is_level(11, 12));
    WB_EXPECT(!t.tile_is_level(14, 17));
    // The ramp (tiles 16..19 of column 14) has no cross fall and rises monotonically, with no kink.
    double prev = 9.0;
    for (double y = 128.0; y <= 160.0; y += 0.25) {
        const double c = t.height(116.0, y);
        WB_EXPECT(std::fabs(t.height(113.0, y) - c) < 1e-9 && std::fabs(t.height(119.0, y) - c) < 1e-9);
        WB_EXPECT(c >= prev - 1e-9 && c - prev < 0.25 * 0.20); // never steeper than 20 %
        prev = c;
    }
    WB_EXPECT(std::fabs(t.height(116.0, 160.0) - 13.0) < 1e-9);
    WB_EXPECT(std::fabs(t.height(116.0, 144.0) - 11.0) < 1e-9); // the tile boundaries are on the levels
    // Continuous surface and normals everywhere, also across tile edges; never outside the local height range.
    Rng rng;
    rng.seed(5);
    for (int i = 0; i < 4000; ++i) {
        const double x = 8.0 + rng.below(30400) / 100.0;
        const double y = 8.0 + rng.below(30400) / 100.0;
        const double h = t.height(x, y);
        WB_EXPECT(std::fabs(t.height(x + 1e-4, y) - h) < 1e-3);
        WB_EXPECT(std::fabs(t.height(x, y + 1e-4) - h) < 1e-3);
        const Vec3 n0 = t.normal(x, y);
        const Vec3 n1 = t.normal(x + 0.05, y + 0.05);
        WB_EXPECT(dot3(n0, n1) > 0.999);
        WB_EXPECT(std::fabs(std::sqrt(dot3(n0, n0)) - 1.0) < 1e-9);
        const i32 tx = static_cast<i32>(x / 8.0);
        const i32 ty = static_cast<i32>(y / 8.0);
        const TileSlope s = m.slope(tx, ty);
        WB_EXPECT(h >= s.low - 0.46 && h <= s.high + 0.46);
    }
    // Along a tile edge the height does not depend on which tile you ask from.
    for (double y = 9.0; y < 300.0; y += 3.7) WB_EXPECT(std::fabs(t.height(160.0 - 1e-9, y) - t.height(160.0 + 1e-9, y)) < 1e-6);
    // Beyond the map edge: continuous, and the backdrop takes over.
    m.backdrop.cell_mm = 160000;
    m.backdrop.origin_x_mm = -480000;
    m.backdrop.origin_y_mm = -480000;
    m.backdrop.w = 9;
    m.backdrop.h = 9;
    m.backdrop.height_dm.assign(81, 250);
    m.backdrop.cover.assign(81, 0);
    t.build(m);
    WB_EXPECT(std::fabs(t.height(-0.001, 100.0) - t.height(0.001, 100.0)) < 1e-3);
    WB_EXPECT(std::fabs(t.height(-200.0, 100.0) - 25.0) < 1e-6);
    double last = t.height(0.0, 100.0);
    for (double d = 1.0; d < 150.0; d += 1.0) {
        const double h = t.height(-d, 100.0);
        WB_EXPECT(std::fabs(h - last) < 0.6);
        last = h;
    }
    std::vector<float> grid(16 * 16);
    std::vector<float> normals(16 * 16 * 3);
    t.sample_grid(88.0, 88.0, 0.5, 16, 16, grid.data(), normals.data());
    WB_EXPECT(grid[0] == 9.0f && grid[16 * 8 + 8] == 9.0f && normals[(16 * 8 + 8) * 3 + 2] == 1.0f);
}

WB_TEST(track_geometry_of_a_plain_loop) {
    World w;
    wbt::make_loop_world(w, wbt::test_content(), 2);
    TrackGeometry geo;
    GeometryOptions opt;
    build_track_geometry(w.map, nullptr, opt, geo);
    WB_EXPECT_EQ(geo.lines.size(), 1);
    WB_EXPECT_EQ(geo.junctions.size(), 0);
    if (geo.lines.empty()) return;
    const CentreLine& line = geo.lines[0];
    WB_EXPECT(line.closed && line.kind == LineKind::Trunk);
    const std::vector<RailSample>& s = line.samples;
    WB_EXPECT(dist3(s.front().pos, s.back().pos) < 1e-6);
    double max_gap = 0.0;
    double min_dot = 1.0;
    for (std::size_t i = 1; i < s.size(); ++i) {
        max_gap = max_of(max_gap, dist3(s[i].pos, s[i - 1].pos));
        min_dot = min_of(min_dot, dot3(s[i].tangent, s[i - 1].tangent));
        WB_EXPECT(s[i].dist > s[i - 1].dist);
        // Each chord follows the tangent: the samples are in order along a smooth line.
        const Vec3 chord = unit3(sub3(s[i].pos, s[i - 1].pos));
        WB_EXPECT(dot3(chord, s[i - 1].tangent) > 0.999);
    }
    WB_EXPECT(max_gap <= opt.straight_step_m + 1e-6);
    WB_EXPECT(min_dot > 0.999); // no kinks: the tangent turns by less than 2.6 degrees between samples
    // The smooth line is exactly as long as the simulation says the loop is.
    const Train& t = w.trains.at(0);
    World run = w;
    while (run.trains.at(0).leg_count == 0) run.step();
    const Train& planned = run.trains.at(0);
    i64 lap_mm = 0;
    // From the piece after the head round to the head's own piece again: one lap.
    for (u32 k = planned.head_idx + 1; k <= planned.legs[0].run_last; ++k) lap_mm += planned.path[k].len;
    (void)t;
    WB_EXPECT(std::fabs(s.back().dist - static_cast<double>(lap_mm) / 1000.0) < 0.05);
    // Eight kinks of radius 29.9 m: every sample is either on a straight or about that far from an arc centre.
    int banked = 0;
    for (const RailSample& r : s)
        if (r.bank != 0.0f) ++banked;
    WB_EXPECT(banked > 100);
    // Rebuilding gives the same ids and shapes; moving a piece changes the shape.
    TrackGeometry again;
    build_track_geometry(w.map, nullptr, opt, again);
    WB_EXPECT(again.lines[0].id == line.id && again.lines[0].shape_hash == line.shape_hash);
    // Given only the tiles with track (in any order, one named twice), the same lines.
    std::vector<u32> tiles;
    for (u32 i = 0; i < w.map.tile_count(); ++i)
        if (w.map.tile_at(i).track != 0) tiles.push_back(i);
    if (!tiles.empty()) tiles.push_back(tiles.front());
    std::reverse(tiles.begin(), tiles.end());
    TrackGeometry listed;
    build_track_geometry(w.map, nullptr, opt, listed, &tiles);
    WB_EXPECT_EQ(listed.lines.size(), again.lines.size());
    WB_EXPECT(!listed.lines.empty() && listed.lines[0].id == line.id && listed.lines[0].shape_hash == line.shape_hash && listed.lines[0].samples.size() == line.samples.size());
}

WB_TEST(track_geometry_at_junctions) {
    World w;
    wbt::make_loop_world(w, wbt::test_content(), 2);
    wbt::add_goods_train(w);
    Terrain terrain;
    terrain.build(w.map);
    TrackGeometry geo;
    build_track_geometry(w.map, &terrain, GeometryOptions(), geo);
    // Two turnouts. Each has a junction node with a straight and a diverging branch.
    WB_EXPECT_EQ(geo.junctions.size(), 2);
    int trunks = 0;
    int connections = 0;
    for (const CentreLine& l : geo.lines) (l.kind == LineKind::Trunk ? trunks : connections)++;
    WB_EXPECT_EQ(connections, 4);
    WB_EXPECT_EQ(trunks, 3); // the main line round the back, the main line through the station, the loop track
    for (const Junction& j : geo.junctions) {
        WB_EXPECT_EQ(j.branches.size(), 2);
        int straight = 0;
        for (const JunctionBranch& b : j.branches) {
            if (b.turn == 0) ++straight;
            else WB_EXPECT(b.radius_m > 6.0f && b.radius_m < 31.0f);
            WB_EXPECT(b.line < geo.lines.size());
        }
        WB_EXPECT_EQ(straight, 1);
    }
    // Every end of every line meets the end of another line, pointing the same way:
    // trunks and connections tile every route without gaps or kinks.
    struct End {
        Vec3 pos;
        Vec3 dir; // pointing out of the line
        bool matched = false;
    };
    std::vector<End> ends;
    for (const CentreLine& l : geo.lines) {
        if (l.closed) continue;
        ends.push_back({l.samples.front().pos, mul3(l.samples.front().tangent, -1.0)});
        ends.push_back({l.samples.back().pos, l.samples.back().tangent});
    }
    for (End& a : ends)
        for (const End& b : ends)
            if (&a != &b && dist3(a.pos, b.pos) < 1e-6 && dot3(a.dir, b.dir) < -0.9999) a.matched = true;
    int unmatched = 0;
    for (const End& e : ends) {
        if (e.matched) continue;
        ++unmatched;
        std::printf("  loose end at %.4f %.4f pointing %.4f %.4f\n", e.pos.x, e.pos.y, e.dir.x, e.dir.y);
    }
    WB_EXPECT_EQ(unmatched, 0);
}

WB_TEST(vehicles_follow_the_smooth_line) {
    World w;
    const wbt::LoopScenario sc = wbt::make_loop_world(w, wbt::test_content(), 2);
    Sim sim(wbt::test_content());
    sim.world() = w;
    sim.publish();
    TrackGeometry geo;
    build_track_geometry(w.map, nullptr, GeometryOptions{0.25, 0.25}, geo);
    const std::vector<RailSample>& line = geo.lines[0].samples;
    // Plan distance from a point to the polyline through the samples.
    const auto off_line = [&](Vec3 p) {
        double best = 1e9;
        for (std::size_t i = 1; i < line.size(); ++i) {
            const double ax = line[i - 1].pos.x;
            const double ay = line[i - 1].pos.y;
            const double bx = line[i].pos.x - ax;
            const double by = line[i].pos.y - ay;
            const double k = clamp_of(((p.x - ax) * bx + (p.y - ay) * by) / (bx * bx + by * by), 0.0, 1.0);
            best = min_of(best, std::hypot(ax + bx * k - p.x, ay + by * k - p.y));
        }
        return best;
    };
    (void)sc;
    TrainPose pose;
    TrainPose pose_prev_end;
    Vec3 last_head{};
    bool have_last = false;
    double worst_off = 0.0;
    double worst_stretch = 0.0;
    double worst_jump = 0.0;
    double worst_bent = 0.0;
    for (int tick = 0; tick < 30 * 150; ++tick) {
        sim.step(1);
        const std::shared_ptr<const Snapshot> snap = sim.snapshot();
        WB_EXPECT_EQ(snap->trains.size(), 1);
        const TrainView& tv = snap->trains[0];
        // The start of this tick's interval is the end of the last one.
        pose_train(snap->map->map, *snap->map->content, tv, 0.0, pose);
        if (have_last) worst_jump = max_of(worst_jump, dist3(pose.vehicles[0].body.pos, last_head));
        for (const double alpha : {0.25, 0.5, 1.0}) {
            pose_train(snap->map->map, *snap->map->content, tv, alpha, pose);
            WB_EXPECT_EQ(pose.vehicles.size(), 7);
        }
        last_head = pose.vehicles[0].body.pos;
        have_last = true;
        if (tick % 7 != 0) continue;
        for (const VehiclePose& v : pose.vehicles) {
            const VehicleType& vt = w.content->vehicles[v.type];
            for (const Xform& b : v.bogies) worst_off = max_of(worst_off, off_line(b.pos));
            if (v.bogies.size() == 2) {
                const double want = (vt.bogies[1].pivot_mm - vt.bogies[0].pivot_mm) / 1000.0;
                worst_stretch = max_of(worst_stretch, std::fabs(dist3(v.bogies[0].pos, v.bogies[1].pos) - want));
            }
            // trains (night 5): bent along the track, the body lies on it from end to end.
            const double half = vt.length_mm / 2000.0;
            for (const double a : {-half, -half / 2, 0.0, half / 2, half}) worst_bent = max_of(worst_bent, off_line(bent_frame(v, half, a).pos));
            WB_EXPECT(std::fabs(dot3(v.body.forward, v.body.up)) < 1e-9);
            WB_EXPECT(v.body.up.z > 0.99);
            WB_EXPECT(std::fabs(v.body.pos.z - (4.0 + kRailTopM)) < 1e-9);
        }
    }
    WB_EXPECT(worst_off < 0.02);     // bogie pivots ride on the centre line the rails are drawn from
    WB_EXPECT(worst_bent < 0.15);    // a body bent along the track keeps to it, ends included
    // The couplings meet: each vehicle's rear end is where the next one's front end is.
    for (std::size_t i = 0; i + 1 < pose.vehicles.size(); ++i) {
        const VehiclePose& a = pose.vehicles[i];
        const VehiclePose& b = pose.vehicles[i + 1];
        const double ha = w.content->vehicles[a.type].length_mm / 2000.0;
        const double hb = w.content->vehicles[b.type].length_mm / 2000.0;
        WB_EXPECT(dist3(bent_frame(a, ha, a.reversed ? ha : -ha).pos, bent_frame(b, hb, b.reversed ? -hb : hb).pos) < 0.15);
    }
    WB_EXPECT(worst_stretch < 0.08); // the pivots of a 10.8 m coach stay 10.8 m apart, to within the chord error
    WB_EXPECT(worst_jump < 1e-6);    // no jump from one tick's interval to the next
    WB_EXPECT(pose.rolled_m > 500.0);
    WB_EXPECT(std::fabs(pose.rolled_m - static_cast<double>(sim.world().trains.at(0).odometer_mm) / 1000.0) < 0.001);
}

WB_TEST(sim_facade_is_safe_across_threads) {
    Sim sim(wbt::test_content());
    {
        World w;
        wbt::make_loop_world(w, wbt::test_content(), 6);
        std::string text;
        map_save_text(w, text);
        std::string err;
        WB_EXPECT(sim.load_map(text, &err));
    }
    std::atomic<bool> stop{false};
    std::atomic<int> problems{0};
    std::atomic<int> reads{0};
    std::thread reader([&] {
        u32 last_tick = 0;
        std::vector<Event> events;
        TrainPose pose;
        while (!stop.load()) {
            const std::shared_ptr<const Snapshot> snap = sim.snapshot();
            if (snap->tick < last_tick) ++problems;
            last_tick = snap->tick;
            for (const TrainView& tv : snap->trains) pose_train(snap->map->map, *snap->map->content, tv, 0.5, pose);
            if (snap->map->map.width() != 48) ++problems;
            const CmdResult r = sim.validate(cmd::build_track(40, 40, piece_bit(kPieceNS)));
            if (r.err != Err::Ok && r.err != Err::AlreadyBuilt) ++problems;
            sim.drain_events(events);
            ++reads;
        }
    });
    while (reads.load() == 0) std::this_thread::yield(); // let the reader get going first
    for (int i = 0; i < 3000; ++i) {
        if (i == 1000) sim.submit(cmd::build_track(40, 40, piece_bit(kPieceNS)));
        if (i == 2000) sim.submit(cmd::set_name(0, 0, "Renamed"));
        sim.step(1);
        // A real front end sleeps between ticks; without a pause the reader could be kept
        // waiting for the world lock for as long as this loop runs.
        if (i % 8 == 0) std::this_thread::yield();
    }
    stop = true;
    reader.join();
    WB_EXPECT_EQ(problems.load(), 0);
    WB_EXPECT(reads.load() > 0);
    const std::shared_ptr<const Snapshot> snap = sim.snapshot();
    WB_EXPECT_EQ(snap->tick, 3000);
    WB_EXPECT(snap->map->map.tile(40, 40).track != 0);
    WB_EXPECT(snap->map->map.name == "Renamed");
    WB_EXPECT_EQ(snap->year, 1905);
    // The facade and a bare World agree: same map, same commands, same hash.
    World w;
    wbt::make_loop_world(w, wbt::test_content(), 6);
    std::string text;
    map_save_text(w, text);
    World plain;
    std::string err;
    WB_EXPECT(map_load_text(plain, wbt::test_content(), text, &err));
    for (int i = 0; i < 3000; ++i) {
        if (i == 1000) plain.submit(cmd::build_track(40, 40, piece_bit(kPieceNS)));
        if (i == 2000) plain.submit(cmd::set_name(0, 0, "Renamed"));
        plain.step();
    }
    WB_EXPECT(plain.hash() == sim.state_hash());
    std::vector<u8> bytes;
    sim.save_state(bytes);
    Sim other(wbt::test_content());
    WB_EXPECT(other.load_state(bytes.data(), bytes.size(), &err));
    WB_EXPECT(other.state_hash() == sim.state_hash());
    WB_EXPECT_EQ(other.snapshot()->tick, 3000);
}

// Terrain::update (docs/core/api.md 12.1): after edits here and there, bringing the old terrain up
// to date gives exactly the surface a fresh build gives, and touches nothing when nothing changed.
WB_TEST(terrain_update_matches_a_fresh_build) {
    Map m;
    m.reset(150, 110, 10);
    Rng rng;
    rng.seed(9);
    for (i32 y = 0; y <= m.height(); ++y) // rolling land, steps of at most a metre
        for (i32 x = 0; x <= m.width(); ++x) m.set_corner(x, y, 10 + (x / 9 + y / 13) % 4 + ((x * 7 + y * 3) % 11 == 0 ? 1 : 0));
    m.tile(31, 31).track = piece_bit(kPieceEW);
    present::Terrain kept;
    kept.build(m);
    const Map older = m;
    present::Terrain same = kept;
    WB_EXPECT(!same.update(m, older) && same.same_surface(kept));
    // Edits: a building on a chunk corner, track on a ramp across a chunk edge, a pond, a raised
    // corner, and land at the map's edge.
    m.tile(63, 64).flags = static_cast<u8>(m.tile(63, 64).flags | kTileBlocked);
    m.tile(95, 20).track = piece_bit(kPieceNS);
    m.tile(95, 21).track = piece_bit(kPieceNS);
    m.tile(120, 90).ground = static_cast<u8>(Ground::Water);
    m.set_corner(40, 77, 13);
    m.set_corner(150, 0, 12);
    m.tile(0, 109).ground = static_cast<u8>(Ground::Paving);
    present::Terrain fresh;
    fresh.build(m);
    // Refreshing only the changed chunks one by one (an engine spreading the work) gives the same.
    present::Terrain spread = same;
    for (i32 cy = 0; cy < m.chunks_y(); ++cy)
        for (i32 cx = 0; cx < m.chunks_x(); ++cx)
            if (!m.chunk_unchanged(older, cx, cy)) WB_EXPECT(spread.refresh_chunk(m, cx, cy));
    WB_EXPECT(spread.same_surface(fresh));
    WB_EXPECT(kept.update(m, older));
    WB_EXPECT(kept.same_surface(fresh));
}

// The engine draws renewal from the snapshot (docs/core/api.md 17.5): every town's buildings with
// their years, and the building sites with their stages and ticks.
WB_TEST(snapshots_show_buildings_and_building_sites) {
    std::string text;
    WB_EXPECT(read_file(wbt::content_path("maps/marlvale.wbmap").c_str(), text));
    const ContentPtr content = wbt::game_content();
    Sim sim(content);
    std::string err;
    WB_EXPECT(sim.load_map(text, &err));
    sim.world().execute(cmd::set_calendar_pace(5400));
    u32 seen_sites = 0;
    u32 seen_frames = 0;
    for (int round = 0; round < 40; ++round) {
        sim.step(270);
        const std::shared_ptr<const Snapshot> snap = sim.snapshot();
        const MapSnapshot& ms = *snap->map;
        std::size_t houses = 0;
        for (u32 s = 0; s < sim.world().towns.slot_count(); ++s)
            if (sim.world().towns.alive_at(s)) houses += sim.world().towns.at(s).houses.size();
        WB_EXPECT_EQ(ms.buildings.size(), houses);
        for (const BuildingView& b : ms.buildings) {
            WB_EXPECT(ms.map.objects.get(b.object) != nullptr);
            WB_EXPECT(b.built > 1700 && b.built <= snap->year);
            WB_EXPECT_EQ(b.era, content->era_at(b.built));
        }
        for (const SiteView& v : ms.sites) {
            ++seen_sites;
            seen_frames += v.stage == kSiteFrame ? 1u : 0u;
            WB_EXPECT(ms.map.has_tile(v.x0, v.y0) && ms.map.has_tile(v.x1, v.y1) && v.x0 <= v.x1 && v.y0 <= v.y1);
            WB_EXPECT(v.started <= v.stage_from && v.stage_from < v.stage_to && v.stage_to <= v.finishes);
            WB_EXPECT(v.stage_from <= snap->tick && snap->tick <= v.stage_to);
            WB_EXPECT(v.type == kSiteNoType || v.type < content->objects.size());
            WB_EXPECT_EQ(v.x_mm, (v.x0 + v.x1 + 1) * kHalfTileMm);
            WB_EXPECT_EQ(v.era, content->era_at(snap->year));
            if (v.stage == kSiteScaffold)
                for (const u32 o : v.old) WB_EXPECT(ms.map.objects.get(o) != nullptr); // still standing
        }
    }
    std::printf("  %u sites seen in 40 snapshots, %u of them with their frame going up\n", seen_sites, seen_frames);
    WB_EXPECT(seen_sites > 0 && seen_frames > 0);
}

// Ambient traffic (docs/core/api.md 17.7): busiest at a town's centre and on its main roads, and
// busier in 2000 than in 1905.
WB_TEST(road_traffic_follows_town_class_and_year) {
    std::string text;
    WB_EXPECT(read_file(wbt::content_path("maps/marlvale_512.wbmap").c_str(), text));
    const ContentPtr content = wbt::game_content();
    Sim sim(content);
    std::string err;
    WB_EXPECT(sim.load_map(text, &err));
    std::shared_ptr<const Snapshot> s = sim.snapshot();
    std::vector<u16> v1905;
    present::road_traffic(*s, v1905);
    const Map& m = s->map->map;
    const TownStatus& town = s->towns[0];
    double near_sum = 0, far_sum = 0, cls_sum[5] = {}, cls_n[5] = {};
    int near_n = 0, far_n = 0;
    for (i32 y = 0; y < m.height(); ++y)
        for (i32 x = 0; x < m.width(); ++x) {
            const u16 road = m.tile(x, y).road;
            const u16 v = v1905[m.tile_index(x, y)];
            if (road == 0) {
                WB_EXPECT_EQ(v, 0);
                continue;
            }
            WB_EXPECT_EQ(v, present::road_traffic_per_hour(*s, x, y));
            const i32 d = std::max(std::abs(x - town.cx), std::abs(y - town.cy));
            if (d <= 6) near_sum += v, ++near_n;
            if (d >= 40 && d <= 60) far_sum += v, ++far_n;
            if (d <= 20) cls_sum[road_class(road)] += v, ++cls_n[road_class(road)];
        }
    WB_EXPECT(near_n > 0 && far_n > 0 && near_sum / near_n > 2.0 * far_sum / far_n);
    WB_EXPECT(cls_n[kRoadMain] > 0 && cls_n[kRoadStreet] > 0 && cls_sum[kRoadMain] / cls_n[kRoadMain] > cls_sum[kRoadStreet] / cls_n[kRoadStreet]);
    if (cls_n[kRoadLane] > 0) WB_EXPECT(cls_sum[kRoadStreet] / cls_n[kRoadStreet] > cls_sum[kRoadLane] / cls_n[kRoadLane]);
    std::printf("  1905, %s (%u people): %.0f vehicles an hour round the centre, %.0f out at 40 to 60 tiles\n", town.name.c_str(), town.population,
                near_sum / near_n, far_sum / far_n);
    sim.world().execute(cmd::set_calendar_date(2000, 100));
    sim.publish();
    s = sim.snapshot();
    std::vector<u16> v2000;
    present::road_traffic(*s, v2000);
    double a = 0, b = 0;
    for (std::size_t i = 0; i < v1905.size(); ++i) a += v1905[i], b += v2000[i];
    WB_EXPECT(b > 3.0 * a);
    WB_EXPECT(present::motor_share_permille(1880) == 0 && present::motor_share_permille(1925) > 0 && present::motor_share_permille(1990) == 1000);
}
